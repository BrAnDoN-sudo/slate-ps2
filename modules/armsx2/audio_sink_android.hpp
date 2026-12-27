#pragma once

#include <cstddef>
#include <cstdint>

namespace slate::armsx2 {

class AudioSink {
public:
    AudioSink();
    ~AudioSink();

    AudioSink(const AudioSink&) = delete;
    AudioSink& operator=(const AudioSink&) = delete;

    bool open(int32_t sample_rate = 48000);
    size_t write(const int16_t* stereo_pcm, size_t frames);
    void close();

private:
    struct Impl;
    Impl* impl_ = nullptr;
};

} // namespace slate::armsx2
