#include "ps5buddy/resampler.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace ps5buddy {

namespace {

inline int16_t clamp_pcm16(float v) noexcept {
    if (v > 32767.0f) return 32767;
    if (v < -32768.0f) return -32768;
    return static_cast<int16_t>(std::lrintf(v));
}

inline float read_mono_sample(const int16_t* interleaved, size_t frame_idx, uint16_t channels) noexcept {
    if (channels == 1) {
        return static_cast<float>(interleaved[frame_idx]);
    }
    float sum = 0.0f;
    const size_t base = frame_idx * channels;
    for (uint16_t c = 0; c < channels; ++c) {
        sum += static_cast<float>(interleaved[base + c]);
    }
    return sum / static_cast<float>(channels);
}

inline void write_mono_to_channels(int16_t* out, size_t frame_idx, uint16_t channels, int16_t sample) noexcept {
    const size_t base = frame_idx * channels;
    for (uint16_t c = 0; c < channels; ++c) {
        out[base + c] = sample;
    }
}

} // namespace

AudioResampler::AudioResampler(uint32_t in_rate, uint16_t in_channels, uint32_t out_rate, uint16_t out_channels)
    : in_rate_(in_rate ? in_rate : 24000)
    , in_channels_(in_channels ? in_channels : 1)
    , out_rate_(out_rate ? out_rate : 24000)
    , out_channels_(out_channels ? out_channels : 1) {}

void AudioResampler::reset() {
    std::memset(fir_hist_, 0, sizeof(fir_hist_));
    prev_sample_ = 0.0f;
    phase_ = 0.0;
}

size_t AudioResampler::process(const int16_t* in, size_t in_frames, int16_t* out, size_t max_out_frames) {
    if (!in || !out || in_frames == 0 || max_out_frames == 0) {
        return 0;
    }

    // Fast path 1: same sample rate (channel remix only)
    if (in_rate_ == out_rate_) {
        const size_t n = std::min(in_frames, max_out_frames);
        if (in_channels_ == out_channels_) {
            std::memcpy(out, in, n * in_channels_ * sizeof(int16_t));
            return n;
        }
        for (size_t i = 0; i < n; ++i) {
            const int16_t s = clamp_pcm16(read_mono_sample(in, i, in_channels_));
            write_mono_to_channels(out, i, out_channels_, s);
        }
        return n;
    }

    // Fast path 2: 2:1 decimation (e.g., DualSense 48 kHz -> Haru-4B 24 kHz)
    // Uses 5-tap binomial low-pass FIR [1, 4, 6, 4, 1] / 16 to suppress aliasing near Nyquist.
    if (in_rate_ == out_rate_ * 2) {
        size_t produced = 0;
        for (size_t i = 0; i < in_frames; ++i) {
            const float x = read_mono_sample(in, i, in_channels_);
            const float y = 0.0625f * fir_hist_[0]
                          + 0.2500f * fir_hist_[1]
                          + 0.3750f * fir_hist_[2]
                          + 0.2500f * fir_hist_[3]
                          + 0.0625f * x;

            fir_hist_[0] = fir_hist_[1];
            fir_hist_[1] = fir_hist_[2];
            fir_hist_[2] = fir_hist_[3];
            fir_hist_[3] = x;

            if ((i & 1u) == 1u && produced < max_out_frames) {
                write_mono_to_channels(out, produced++, out_channels_, clamp_pcm16(y));
            }
        }
        return produced;
    }

    // Fast path 3: 1:2 linear upsampling (e.g., Haru-4B 24 kHz -> DualSense 48 kHz)
    if (out_rate_ == in_rate_ * 2) {
        size_t produced = 0;
        for (size_t i = 0; i < in_frames && produced + 1 < max_out_frames; ++i) {
            const float cur = read_mono_sample(in, i, in_channels_);
            const float mid = 0.5f * (prev_sample_ + cur);
            write_mono_to_channels(out, produced++, out_channels_, clamp_pcm16(mid));
            write_mono_to_channels(out, produced++, out_channels_, clamp_pcm16(cur));
            prev_sample_ = cur;
        }
        return produced;
    }

    // General fractional linear resampler (e.g., 44.1 kHz or 16 kHz <-> 24 kHz)
    const double step = static_cast<double>(in_rate_) / static_cast<double>(out_rate_);
    size_t produced = 0;
    while (produced < max_out_frames) {
        const size_t idx0 = static_cast<size_t>(phase_);
        if (idx0 >= in_frames) {
            break;
        }
        const double frac = phase_ - static_cast<double>(idx0);
        const float s0 = (idx0 == 0) ? prev_sample_ : read_mono_sample(in, idx0 - 1, in_channels_);
        const float s1 = read_mono_sample(in, idx0, in_channels_);
        const float interp = static_cast<float>(s0 + (s1 - s0) * frac);
        write_mono_to_channels(out, produced++, out_channels_, clamp_pcm16(interp));
        phase_ += step;
    }

    prev_sample_ = read_mono_sample(in, in_frames - 1, in_channels_);
    phase_ -= static_cast<double>(in_frames);
    if (phase_ < 0.0) {
        phase_ = 0.0;
    }
    return produced;
}

} // namespace ps5buddy
