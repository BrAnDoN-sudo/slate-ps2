#include "audio_sink_android.hpp"

#if defined(__ANDROID__)
    #include <aaudio/AAudio.h>
#endif

namespace slate::armsx2 {

#if defined(__ANDROID__)

struct AudioSink::Impl {
    AAudioStream* stream = nullptr;
};

AudioSink::AudioSink() : impl_(new Impl()) {}
AudioSink::~AudioSink() {
    close();
    delete impl_;
}

bool AudioSink::open(int32_t sample_rate) {
    close();
    AAudioStreamBuilder* builder = nullptr;
    if (AAudio_createStreamBuilder(&builder) != AAUDIO_OK || !builder) return false;
    AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
    AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_I16);
    AAudioStreamBuilder_setChannelCount(builder, 2);
    AAudioStreamBuilder_setSampleRate(builder, sample_rate > 0 ? sample_rate : 48000);
    AAudioStreamBuilder_setPerformanceMode(builder, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    AAudioStreamBuilder_setSharingMode(builder, AAUDIO_SHARING_MODE_SHARED);

    const aaudio_result_t res = AAudioStreamBuilder_openStream(builder, &impl_->stream);
    AAudioStreamBuilder_delete(builder);
    if (res != AAUDIO_OK || !impl_->stream) return false;
    return AAudioStream_requestStart(impl_->stream) == AAUDIO_OK;
}

size_t AudioSink::write(const int16_t* stereo_pcm, size_t frames) {
    if (!impl_->stream || !stereo_pcm || frames == 0) return frames;
    const aaudio_result_t written = AAudioStream_write(
        impl_->stream, stereo_pcm, static_cast<int32_t>(frames), 0
    );
    return written > 0 ? static_cast<size_t>(written) : frames;
}

void AudioSink::close() {
    if (impl_->stream) {
        AAudioStream_requestStop(impl_->stream);
        AAudioStream_close(impl_->stream);
        impl_->stream = nullptr;
    }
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
