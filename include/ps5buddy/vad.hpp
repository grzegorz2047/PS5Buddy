#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace ps5buddy {

struct VadResult {
    bool  speech_active = false;  // True during active speech or hangover tail
    bool  raw_triggered = false;  // True if current frame itself exceeded threshold
    float rms = 0.0f;             // Normalized RMS amplitude [0.0 .. 1.0]
    float noise_floor = 0.0f;     // Adaptive ambient noise estimate
    float zcr = 0.0f;             // Zero-crossing rate [0.0 .. 1.0]
};

// Low-CPU energy + zero-crossing-rate Voice Activity Detector with adaptive noise floor
// and echo-guard barge-in multiplier for full-duplex DualSense mic/speaker use.
class VoiceActivityDetector {
public:
    VoiceActivityDetector(float base_threshold = 0.015f,
                          float barge_in_multiplier = 2.5f,
                          int hangover_frames = 4);

    // Thread-safe live threshold update (safe to call from HTTP config thread)
    void configure(float base_threshold, float barge_in_multiplier);

    // Analyzes one mono PCM16 frame (3200 samples = 133.3 ms at 24 kHz).
    // `ai_speaking` raises the threshold to reject speaker echo while keeping
    // clear human barge-in responsive.
    VadResult process(const int16_t* pcm, size_t sample_count, bool ai_speaking);

    void reset();

private:
    std::atomic<float> base_threshold_;
    std::atomic<float> barge_in_multiplier_;
    int   hangover_frames_;

    float noise_floor_;
    int   hangover_remaining_ = 0;
};

} // namespace ps5buddy
