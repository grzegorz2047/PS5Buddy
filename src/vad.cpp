#include "ps5buddy/vad.hpp"

#include <algorithm>
#include <cmath>

namespace ps5buddy {

VoiceActivityDetector::VoiceActivityDetector(float base_threshold,
                                             float barge_in_multiplier,
                                             int hangover_frames)
    : base_threshold_(std::max(0.0005f, base_threshold))
    , barge_in_multiplier_(std::max(1.0f, barge_in_multiplier))
    , hangover_frames_(std::max(0, hangover_frames))
    , noise_floor_(std::max(0.0005f, base_threshold) * 0.35f) {}

void VoiceActivityDetector::configure(float base_threshold, float barge_in_multiplier) {
    base_threshold_.store(std::max(0.0005f, base_threshold), std::memory_order_relaxed);
    barge_in_multiplier_.store(std::max(1.0f, barge_in_multiplier), std::memory_order_relaxed);
}

void VoiceActivityDetector::reset() {
    noise_floor_ = base_threshold_.load(std::memory_order_relaxed) * 0.35f;
    hangover_remaining_ = 0;
}

VadResult VoiceActivityDetector::process(const int16_t* pcm, size_t sample_count, bool ai_speaking) {
    VadResult res{};
    if (!pcm || sample_count < 2) {
        res.noise_floor = noise_floor_;
        return res;
    }

    double sum_sq = 0.0;
    size_t zero_crossings = 0;
    int16_t prev = pcm[0];
    sum_sq += static_cast<double>(prev) * static_cast<double>(prev);

    for (size_t i = 1; i < sample_count; ++i) {
        const int16_t cur = pcm[i];
        sum_sq += static_cast<double>(cur) * static_cast<double>(cur);
        if ((prev >= 0 && cur < 0) || (prev < 0 && cur >= 0)) {
            ++zero_crossings;
        }
        prev = cur;
    }

    constexpr float kNorm = 1.0f / 32768.0f;
    const float rms = static_cast<float>(std::sqrt(sum_sq / static_cast<double>(sample_count))) * kNorm;
    const float zcr = static_cast<float>(zero_crossings) / static_cast<float>(sample_count - 1);

    const float base_thr = base_threshold_.load(std::memory_order_relaxed);
    const float barge_mul = barge_in_multiplier_.load(std::memory_order_relaxed);

    float effective_threshold = std::max(base_thr, noise_floor_ * 2.8f);
    if (ai_speaking) {
        effective_threshold *= barge_mul;
    }

    // Human speech at 24 kHz has moderate ZCR; reject pure ultra-high-frequency click/static bursts
    // unless energy is clearly dominant.
    const bool plausible_speech_spectrum = (zcr <= 0.65f) || (rms >= effective_threshold * 2.5f);
    const bool triggered = (rms >= effective_threshold) && plausible_speech_spectrum;

    if (triggered) {
        hangover_remaining_ = hangover_frames_;
    } else {
        if (hangover_remaining_ > 0) {
            --hangover_remaining_;
        }
        // Slowly track ambient noise floor only when not in active speech and AI isn't playing
        if (!ai_speaking && hangover_remaining_ == 0 && rms < effective_threshold * 1.25f) {
            noise_floor_ = 0.94f * noise_floor_ + 0.06f * rms;
            noise_floor_ = std::clamp(noise_floor_, 0.0005f, base_thr * 1.8f);
        }
    }

    res.rms = rms;
    res.zcr = zcr;
    res.noise_floor = noise_floor_;
    res.raw_triggered = triggered;
    res.speech_active = triggered || (hangover_remaining_ > 0);
    return res;
}

} // namespace ps5buddy
