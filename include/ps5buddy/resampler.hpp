#pragma once

#include <cstddef>
#include <cstdint>

namespace ps5buddy {

// Lightweight, zero-allocation PCM16 resampler + channel converter.
// Optimized fast paths for DualSense 48 kHz <-> Haru-4B 24 kHz (2:1 decimation with
// 5-tap anti-aliasing low-pass FIR and 1:2 linear interpolation), plus general linear fallback.
class AudioResampler {
public:
    AudioResampler(uint32_t in_rate, uint16_t in_channels, uint32_t out_rate, uint16_t out_channels);

    // Converts interleaved PCM16 input frames into interleaved PCM16 output frames.
    // Returns number of output frames written into `out` (up to `max_out_frames`).
    size_t process(const int16_t* in, size_t in_frames, int16_t* out, size_t max_out_frames);

    void reset();

    uint32_t in_rate() const noexcept { return in_rate_; }
    uint32_t out_rate() const noexcept { return out_rate_; }
    uint16_t in_channels() const noexcept { return in_channels_; }
    uint16_t out_channels() const noexcept { return out_channels_; }

private:
    uint32_t in_rate_;
    uint16_t in_channels_;
    uint32_t out_rate_;
    uint16_t out_channels_;

    float fir_hist_[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    float prev_sample_ = 0.0f;
    double phase_ = 0.0;
};

} // namespace ps5buddy
