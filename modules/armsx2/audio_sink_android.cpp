#include "audio_sink_android.hpp"

#include <algorithm>
#include <atomic>
#include <cstring>

#if defined(__ANDROID__)
    #include <aaudio/AAudio.h>
    #include <android/log.h>
#endif

namespace slate::armsx2 {

#if defined(__ANDROID__)

namespace {
constexpr size_t kChannels = 2;
// Power-of-two capacity (~341 ms at 48 kHz) keeps audio smooth across frame spikes.
constexpr size_t kRingFrames = 16384;
constexpr size_t kRingMask = kRingFrames - 1;
constexpr const char* kAudioTag = "SlateAudio";
} // namespace

struct AudioSink::Impl {
    AAudioStream* stream = nullptr;
    int32_t requested_rate = 48000;
    uint32_t reopen_cooldown = 0;
    std::atomic<bool> needs_reopen{false};

    // Single-producer (SlateEmu thread) / single-consumer (AAudio callback thread) ring.
    int16_t ring[kRingFrames * kChannels]{};
    std::atomic<size_t> read_pos{0};
    std::atomic<size_t> write_pos{0};

    static aaudio_data_callback_result_t on_data(
        AAudioStream*,
        void* user_data,
        void* audio_data,
        int32_t num_frames
    ) {
        auto* self = static_cast<Impl*>(user_data);
        auto* out = static_cast<int16_t*>(audio_data);
        if (!self || !out || num_frames <= 0) {
            return AAUDIO_CALLBACK_RESULT_CONTINUE;
        }

        const size_t wanted = static_cast<size_t>(num_frames);
        const size_t r = self->read_pos.load(std::memory_order_relaxed);
        const size_t w = self->write_pos.load(std::memory_order_acquire);
        const size_t avail = (w - r) & kRingMask;
        const size_t to_copy = std::min(wanted, avail);

        if (to_copy > 0) {
            const size_t first = std::min(to_copy, kRingFrames - r);
            std::memcpy(out, &self->ring[r * kChannels], first * kChannels * sizeof(int16_t));
            const size_t second = to_copy - first;
            if (second > 0) {
                std::memcpy(out + first * kChannels, self->ring, second * kChannels * sizeof(int16_t));
            }
            self->read_pos.store((r + to_copy) & kRingMask, std::memory_order_release);
        }

        if (to_copy < wanted) {
            std::memset(out + to_copy * kChannels, 0, (wanted - to_copy) * kChannels * sizeof(int16_t));
        }
        return AAUDIO_CALLBACK_RESULT_CONTINUE;
    }

    static void on_error(AAudioStream*, void* user_data, aaudio_result_t error) {
        auto* self = static_cast<Impl*>(user_data);
        __android_log_print(ANDROID_LOG_WARN, kAudioTag, "AAudio error callback: %s (%d)",
            AAudio_convertResultToText(error), static_cast<int>(error));
        if (self) {
            self->needs_reopen.store(true, std::memory_order_release);
        }
    }

    bool open_with_mode(int32_t rate, aaudio_performance_mode_t perf_mode) {
        AAudioStreamBuilder* builder = nullptr;
        if (AAudio_createStreamBuilder(&builder) != AAUDIO_OK || !builder) return false;
        AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
        AAudioStreamBuilder_setUsage(builder, AAUDIO_USAGE_GAME);
        AAudioStreamBuilder_setContentType(builder, AAUDIO_CONTENT_TYPE_MUSIC);
        AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_I16);
        AAudioStreamBuilder_setChannelCount(builder, static_cast<int32_t>(kChannels));
        AAudioStreamBuilder_setSampleRate(builder, rate);
        AAudioStreamBuilder_setSharingMode(builder, AAUDIO_SHARING_MODE_SHARED);
        AAudioStreamBuilder_setPerformanceMode(builder, perf_mode);
        AAudioStreamBuilder_setDataCallback(builder, on_data, this);
        AAudioStreamBuilder_setErrorCallback(builder, on_error, this);

        const aaudio_result_t open_res = AAudioStreamBuilder_openStream(builder, &stream);
        AAudioStreamBuilder_delete(builder);
        if (open_res != AAUDIO_OK || !stream) {
            __android_log_print(ANDROID_LOG_WARN, kAudioTag,
                "openStream failed (mode=%d): %s (%d)",
                static_cast<int>(perf_mode), AAudio_convertResultToText(open_res), static_cast<int>(open_res));
            stream = nullptr;
            return false;
        }

        const int32_t burst = AAudioStream_getFramesPerBurst(stream);
        if (burst > 0) {
            AAudioStream_setBufferSizeInFrames(stream, burst * 4);
        }

        const aaudio_result_t start_res = AAudioStream_requestStart(stream);
        if (start_res != AAUDIO_OK) {
            __android_log_print(ANDROID_LOG_ERROR, kAudioTag,
                "requestStart failed: %s (%d)", AAudio_convertResultToText(start_res), static_cast<int>(start_res));
            AAudioStream_close(stream);
            stream = nullptr;
            return false;
        }

        __android_log_print(ANDROID_LOG_INFO, kAudioTag,
            "AAudio started: rate=%d ch=%d burst=%d mode=%d",
            AAudioStream_getSampleRate(stream),
            AAudioStream_getChannelCount(stream),
            burst,
            static_cast<int>(perf_mode));
        return true;
    }
};

AudioSink::AudioSink() : impl_(new Impl()) {}
AudioSink::~AudioSink() {
    close();
    delete impl_;
}

bool AudioSink::open(int32_t sample_rate) {
    close();
    impl_->requested_rate = sample_rate > 0 ? sample_rate : 48000;
    impl_->read_pos.store(0, std::memory_order_relaxed);
    impl_->write_pos.store(0, std::memory_order_relaxed);
    impl_->needs_reopen.store(false, std::memory_order_relaxed);

    if (impl_->open_with_mode(impl_->requested_rate, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY)) {
        return true;
    }
    return impl_->open_with_mode(impl_->requested_rate, AAUDIO_PERFORMANCE_MODE_NONE);
}

size_t AudioSink::write(const int16_t* stereo_pcm, size_t frames) {
    if (!stereo_pcm || frames == 0) return frames;
    if (impl_->needs_reopen.exchange(false, std::memory_order_acq_rel) || !impl_->stream) {
        if (impl_->reopen_cooldown == 0) {
            if (!open(impl_->requested_rate)) {
                impl_->reopen_cooldown = 60;
            }
        } else {
            --impl_->reopen_cooldown;
        }
    }

    const size_t r = impl_->read_pos.load(std::memory_order_acquire);
    const size_t w = impl_->write_pos.load(std::memory_order_relaxed);
    // Keep 1 slot open to distinguish full vs empty.
    const size_t free_frames = (kRingFrames - 1) - ((w - r) & kRingMask);
    const size_t to_write = std::min(frames, free_frames);
    if (to_write > 0) {
        const size_t first = std::min(to_write, kRingFrames - w);
        std::memcpy(&impl_->ring[w * kChannels], stereo_pcm, first * kChannels * sizeof(int16_t));
        const size_t second = to_write - first;
        if (second > 0) {
            std::memcpy(impl_->ring, stereo_pcm + first * kChannels, second * kChannels * sizeof(int16_t));
        }
        impl_->write_pos.store((w + to_write) & kRingMask, std::memory_order_release);
    }
    // Always report consumed so ARMSX2 never spins stalling emulation if the buffer fills.
    return frames;
}

void AudioSink::close() {
    if (impl_->stream) {
        AAudioStream_requestStop(impl_->stream);
        AAudioStream_close(impl_->stream);
        impl_->stream = nullptr;
    }
    impl_->needs_reopen.store(false, std::memory_order_relaxed);
    impl_->read_pos.store(0, std::memory_order_relaxed);
    impl_->write_pos.store(0, std::memory_order_relaxed);
}

#else

struct AudioSink::Impl {};

AudioSink::AudioSink() : impl_(new Impl()) {}
AudioSink::~AudioSink() { delete impl_; }
bool AudioSink::open(int32_t) { return true; }
size_t AudioSink::write(const int16_t*, size_t frames) { return frames; }
void AudioSink::close() {}

#endif

} // namespace slate::armsx2
