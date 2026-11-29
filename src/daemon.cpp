#include "ps5buddy/daemon.hpp"
#include "ps5buddy/memory_watchdog.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace ps5buddy {

namespace {

size_t compute_ring_samples(uint32_t sample_rate, uint16_t channels, uint32_t tenths_sec) {
    const size_t raw = (static_cast<size_t>(sample_rate) * channels * tenths_sec) / 10;
    return std::max<size_t>(raw, kHaruFrameSamples * 4);
}

float compute_pcm_rms(const int16_t* pcm, size_t count) {
    if (!pcm || count == 0) return 0.0f;
    double sum_sq = 0.0;
    for (size_t i = 0; i < count; ++i) {
        const double s = static_cast<double>(pcm[i]);
        sum_sq += s * s;
    }
    return static_cast<float>(std::sqrt(sum_sq / static_cast<double>(count)) / 32768.0);
}

const char* backend_state_str(BackendState st) {
    switch (st) {
        case BackendState::Disconnected:     return "DISCONNECTED";
        case BackendState::Connecting:       return "CONNECTING";
        case BackendState::Ready:            return "READY";
        case BackendState::StandbyLowMemory: return "STANDBY_LOW_MEM";
    }
    return "UNKNOWN";
}

} // namespace

VoiceDaemon::VoiceDaemon(DaemonConfig cfg)
    : cfg_(std::move(cfg))
    , capture_ring_(compute_ring_samples(cfg_.hw_sample_rate, cfg_.hw_capture_channels, 8))
    , playback_ring_(compute_ring_samples(cfg_.hw_sample_rate, cfg_.hw_playback_channels, 20))
    , capture_resampler_(cfg_.hw_sample_rate, cfg_.hw_capture_channels, kHaruSampleRate, kHaruChannels)
    , playback_resampler_(kHaruSampleRate, kHaruChannels, cfg_.hw_sample_rate, cfg_.hw_playback_channels)
    , vad_(cfg_.vad_energy_threshold, cfg_.vad_barge_in_multiplier, cfg_.vad_hangover_frames) {
    muted_.store(cfg_.start_muted);
}

VoiceDaemon::~VoiceDaemon() {
    stop();
}

void VoiceDaemon::set_audio_device(std::unique_ptr<IAudioDevice> dev) {
    audio_ = std::move(dev);
}

void VoiceDaemon::set_backend(std::unique_ptr<IDialogueBackend> backend) {
    backend_ = std::move(backend);
}

bool VoiceDaemon::start() {
    if (running_.exchange(true)) {
        return true;
    }

    if (!audio_) {
        audio_ = create_audio_device(cfg_.use_null_audio, cfg_.mic_udp_port);
    }
    if (!backend_) {
        backend_ = create_backend(cfg_);
    }

    capture_ring_.clear();
    playback_ring_.clear();
    playback_primed_.store(false);
    playback_empty_streak_ = 0;
    last_play_sample_ = 0;
    capture_resampler_.reset();
    playback_resampler_.reset();
    vad_.reset();

    if (cfg_.enable_dualsense_hid) {
        if (dualsense_.open()) {
            std::printf("[PS5Buddy] DualSense HID connected (Mute button + orange LED active)\n");
            sync_dualsense_led();
        } else if (cfg_.verbose) {
            std::printf("[PS5Buddy] DualSense HID not detected; running with software mute toggle\n");
        }
    }

    const bool backend_ok = backend_->start(
        [this](const int16_t* pcm, size_t n) { on_backend_audio(pcm, n); },
        [this](const std::string& txt) { on_backend_text(txt); },
        [this](BackendState st) { on_backend_state(st); });
    if (!backend_ok) {
        running_.store(false);
        return false;
    }

    AudioDeviceConfig acfg{};
    acfg.sample_rate = cfg_.hw_sample_rate;
    acfg.capture_channels = cfg_.hw_capture_channels;
    acfg.playback_channels = cfg_.hw_playback_channels;
    acfg.period_frames = std::max<size_t>(240, cfg_.hw_sample_rate / 50); // 20 ms
    acfg.input_device_hint = cfg_.input_device_hint;
    acfg.output_device_hint = cfg_.output_device_hint;
    acfg.mic_udp_port = cfg_.mic_udp_port;

    if (!audio_->start(
            acfg,
            [this](const int16_t* frames, size_t count) { on_hw_capture(frames, count); },
            [this](int16_t* frames, size_t count) { on_hw_playback(frames, count); })) {
        backend_->stop();
        running_.store(false);
        return false;
    }

    std::printf("[PS5Buddy] Started | audio=%s (%u Hz) | backend=%s | muted=%s\n",
                audio_->backend_name().c_str(),
                cfg_.hw_sample_rate,
                backend_->name().c_str(),
                muted_.load() ? "yes" : "no");

    worker_thread_ = std::thread([this]() { worker_loop(); });
    return true;
}

void VoiceDaemon::stop() {
    if (!running_.exchange(false)) {
        return;
    }
    if (worker_thread_.joinable()) {
        worker_thread_.join();
    }
    if (audio_) {
        audio_->stop();
    }
    if (backend_) {
        backend_->stop();
    }
    if (dualsense_.is_open()) {
        (void)dualsense_.set_mute_led(DualSenseMuteLed::Off, false);
        dualsense_.close();
    }
}

void VoiceDaemon::set_muted(bool muted) {
    const bool prev = muted_.exchange(muted);
    if (prev != muted) {
        std::printf("[PS5Buddy] Microphone %s\n", muted ? "MUTED" : "ACTIVE");
        sync_dualsense_led();
    }
}

void VoiceDaemon::toggle_mute() {
    set_muted(!muted_.load());
}

DaemonStats VoiceDaemon::stats() const noexcept {
    DaemonStats s{};
    s.frames_sent = frames_sent_.load(std::memory_order_relaxed);
    s.frames_received = frames_received_.load(std::memory_order_relaxed);
    s.vad_active_frames = vad_active_frames_.load(std::memory_order_relaxed);
    s.capture_overflows = capture_ring_.overflow_count();
    s.playback_overflows = playback_ring_.overflow_count();
    s.last_rss_mb = static_cast<double>(last_rss_bytes_.load(std::memory_order_relaxed)) / (1024.0 * 1024.0);
    s.last_free_ram_mb = static_cast<double>(last_free_bytes_.load(std::memory_order_relaxed)) / (1024.0 * 1024.0);
    s.avg_ms_per_frame = backend_ ? backend_->last_avg_ms() : 0.0;
    s.last_mic_rms = last_mic_rms_.load(std::memory_order_relaxed);
    s.last_ai_rms = last_ai_rms_.load(std::memory_order_relaxed);
    s.ai_speaking = ai_speaking_.load(std::memory_order_relaxed);
    s.muted = muted_.load(std::memory_order_relaxed);
    s.backend_state = backend_state_.load(std::memory_order_relaxed);
    return s;
}

void VoiceDaemon::on_hw_capture(const int16_t* frames, size_t frame_count) {
    if (!frames || frame_count == 0) return;
    capture_ring_.push(frames, frame_count * cfg_.hw_capture_channels);
}

void VoiceDaemon::on_hw_playback(int16_t* frames, size_t frame_count) {
    if (!frames || frame_count == 0) return;
    const size_t wanted = frame_count * cfg_.hw_playback_channels;

    // Jitter prebuffer (~180 ms) ONLY on initial start or after >=10 consecutive empty callbacks (~200 ms stall).
    // Never reset playback_primed_ on a single tiny PC<->PS5 clock-drift dip, which caused 200 ms silent holes!
    const size_t prime_threshold =
        (static_cast<size_t>(cfg_.hw_sample_rate) * cfg_.hw_playback_channels * 18) / 100;
    if (!playback_primed_.load(std::memory_order_relaxed)) {
        if (playback_ring_.available_read() < prime_threshold) {
            std::memset(frames, 0, wanted * sizeof(int16_t));
            return;
        }
        playback_primed_.store(true, std::memory_order_relaxed);
        playback_empty_streak_ = 0;
    }

    const size_t got = playback_ring_.pop(frames, wanted);
    if (got == wanted) {
        playback_empty_streak_ = 0;
        last_play_sample_ = frames[got - 1];
    } else if (got > 0) {
        // Tiny clock-drift underrun: gently fade last sample over 16 samples to avoid audible click
        playback_empty_streak_ = 0;
        const int16_t tail = frames[got - 1];
        const size_t rem = wanted - got;
        const size_t fade = std::min<size_t>(rem, 16);
        for (size_t i = 0; i < fade; ++i) {
            frames[got + i] = static_cast<int16_t>((static_cast<int32_t>(tail) * static_cast<int32_t>(fade - 1 - i)) /
                                                   static_cast<int32_t>(fade));
        }
        if (rem > fade) {
            std::memset(frames + got + fade, 0, (rem - fade) * sizeof(int16_t));
        }
        last_play_sample_ = 0;
    } else {
        std::memset(frames, 0, wanted * sizeof(int16_t));
        last_play_sample_ = 0;
        if (++playback_empty_streak_ >= 10) {
            playback_primed_.store(false, std::memory_order_relaxed);
            playback_empty_streak_ = 0;
        }
    }

    if (playback_ring_.available_read() == 0) {
        ai_speaking_.store(false, std::memory_order_relaxed);
    }
}

void VoiceDaemon::on_backend_audio(const int16_t* pcm24k_mono, size_t sample_count) {
    if (!pcm24k_mono || sample_count == 0) return;
    frames_received_.fetch_add(1, std::memory_order_relaxed);

    const float rms = compute_pcm_rms(pcm24k_mono, sample_count);
    last_ai_rms_.store(rms, std::memory_order_relaxed);
    if (rms > 0.004f) {
        ai_speaking_.store(true, std::memory_order_relaxed);
    }

    const size_t max_out_frames =
        (sample_count * static_cast<size_t>(cfg_.hw_sample_rate) + kHaruSampleRate - 1) / kHaruSampleRate + 16;
    std::vector<int16_t> resampled(max_out_frames * cfg_.hw_playback_channels, 0);
    const size_t out_frames = playback_resampler_.process(
        pcm24k_mono, sample_count, resampled.data(), max_out_frames);

    if (out_frames > 0) {
        playback_ring_.push(resampled.data(), out_frames * cfg_.hw_playback_channels);
    }
}

void VoiceDaemon::on_backend_text(const std::string& text) {
    // Companion ASR user utterance tagged with "\x01YOU\x01"
    if (text.size() > 5 && text.compare(0, 5, "\x01YOU\x01") == 0) {
        const std::string user_txt = text.substr(5);
        std::printf("[You] %s\n", user_txt.c_str());
        std::fflush(stdout);
        if (hud_) {
            hud_->append_transcript_token("You", user_txt);
        }
        return;
    }
    // speech.cpp emits " " or "." on silent/pause frames; print actual spoken tokens cleanly
    if (!text.empty() && text != " " && text != ".") {
        const char* tag = (cfg_.backend_mode == BackendMode::Cascade) ? "[PS5Buddy]" : "[Haru-4B]";
        std::printf("%s%s\n", tag, text.c_str());
        std::fflush(stdout);
        if (hud_) {
            hud_->append_transcript_token(
                (cfg_.backend_mode == BackendMode::Cascade) ? "PS5Buddy" : "Haru-4B", text);
        }
    }
}

void VoiceDaemon::on_backend_state(BackendState st) {
    backend_state_.store(st, std::memory_order_relaxed);
    if (cfg_.verbose) {
        std::printf("[PS5Buddy] Backend state -> %s\n", backend_state_str(st));
    }
    if (hud_) {
        if (st == BackendState::Connecting) hud_->set_status_line("Loading Haru-4B onto PS5 RADV Vulkan0...");
        else if (st == BackendState::Ready) hud_->set_status_line("Listening on UDP :24001 - speak naturally in English!");
        else if (st == BackendState::StandbyLowMemory) hud_->set_status_line("Standby (low system RAM)");
        else hud_->set_status_line("Backend disconnected");
    }
    sync_dualsense_led();
}

void VoiceDaemon::sync_dualsense_led() {
    if (!dualsense_.is_open()) return;
    const bool is_muted = muted_.load();
    const BackendState st = backend_state_.load();

    DualSenseMuteLed led = DualSenseMuteLed::Off;
    if (is_muted) {
        led = DualSenseMuteLed::On;
    } else if (st != BackendState::Ready) {
        led = DualSenseMuteLed::Pulsing;
    }
    (void)dualsense_.set_mute_led(led, is_muted);
}

void VoiceDaemon::worker_loop() {
    // Preallocate all DSP scratch buffers once -> zero per-frame heap churn
    const size_t chunk_hw_frames = std::max<size_t>(256, cfg_.hw_sample_rate / 50); // 20 ms chunks
    std::vector<int16_t> hw_scratch(chunk_hw_frames * cfg_.hw_capture_channels, 0);
    std::vector<int16_t> mono24_scratch(chunk_hw_frames * 2 + 64, 0);
    std::vector<int16_t> haru_accum;
    haru_accum.reserve(kHaruFrameSamples * 3);
    const std::vector<int16_t> silence_frame(kHaruFrameSamples, 0);

    auto last_watchdog = std::chrono::steady_clock::now();
    auto last_telemetry = last_watchdog;
    auto last_hud_sync = last_watchdog;
    bool low_mem_reported = false;

    while (running_.load()) {
        // 1. Poll physical DualSense Mute button (rising-edge debounced)
        if (dualsense_.is_open() && dualsense_.poll_mute_toggle_pressed()) {
            toggle_mute();
        }

        // 2. Drain captured hardware audio & resample to Haru-4B native 24 kHz mono
        bool did_work = false;
        const size_t avail_samples = capture_ring_.available_read();
        const size_t avail_frames = avail_samples / cfg_.hw_capture_channels;
        if (avail_frames > 0) {
            const size_t take_frames = std::min(avail_frames, chunk_hw_frames);
            const size_t popped = capture_ring_.pop(hw_scratch.data(), take_frames * cfg_.hw_capture_channels);
            const size_t actual_frames = popped / cfg_.hw_capture_channels;
            if (actual_frames > 0) {
                const size_t out_24k = capture_resampler_.process(
                    hw_scratch.data(), actual_frames, mono24_scratch.data(), mono24_scratch.size());
                if (out_24k > 0) {
                    haru_accum.insert(haru_accum.end(),
                                      mono24_scratch.begin(),
                                      mono24_scratch.begin() + static_cast<std::ptrdiff_t>(out_24k));
                }
                did_work = true;
            }
        }

        // 3. Emit complete 7.5 Hz frames (3200 samples = 133.3 ms) to the active Haru-4B backend
        while (haru_accum.size() >= kHaruFrameSamples) {
            const bool is_muted = muted_.load(std::memory_order_relaxed);
            const VadResult vr = is_muted
                ? VadResult{}
                : vad_.process(haru_accum.data(), kHaruFrameSamples, ai_speaking_.load(std::memory_order_relaxed));
            last_mic_rms_.store(vr.rms, std::memory_order_relaxed);

            if (vr.speech_active) {
                vad_active_frames_.fetch_add(1, std::memory_order_relaxed);
            }

            const bool send_silence = is_muted || (cfg_.gate_silence_when_idle && !vr.speech_active);
            const int16_t* tx_ptr = send_silence ? silence_frame.data() : haru_accum.data();

            if (backend_ && backend_->push_audio_frame(tx_ptr, kHaruFrameSamples, vr.speech_active)) {
                frames_sent_.fetch_add(1, std::memory_order_relaxed);
            }

            haru_accum.erase(haru_accum.begin(),
                             haru_accum.begin() + static_cast<std::ptrdiff_t>(kHaruFrameSamples));
            did_work = true;
        }

        // 4. Periodic Memory Budget Watchdog
        const auto now = std::chrono::steady_clock::now();
        const auto elapsed_ms =
            std::chrono::duration_cast<std::chrono::milliseconds>(now - last_watchdog).count();
        if (elapsed_ms >= cfg_.watchdog_interval_ms) {
            last_watchdog = now;
            const MemorySnapshot snap = sample_memory_usage();
            last_rss_bytes_.store(snap.process_rss_bytes, std::memory_order_relaxed);
            last_free_bytes_.store(snap.system_available_bytes, std::memory_order_relaxed);

            const MemoryBudgetVerdict verdict = evaluate_memory_budget(
                snap, cfg_.max_daemon_rss_mb, cfg_.min_system_free_mb);

            if (backend_) {
                backend_->on_memory_pressure(verdict.system_memory_low);
            }

            if (verdict.system_memory_low && !low_mem_reported) {
                low_mem_reported = true;
                std::printf("[PS5Buddy][Watchdog] Low system RAM (%.1f MB free < %llu MB) -> entering standby\n",
                            snap.system_available_mb(),
                            static_cast<unsigned long long>(cfg_.min_system_free_mb));
            } else if (!verdict.system_memory_low && low_mem_reported) {
                low_mem_reported = false;
                std::printf("[PS5Buddy][Watchdog] System RAM recovered (%.1f MB free)\n",
                            snap.system_available_mb());
            }

            if (verdict.rss_exceeded && cfg_.verbose) {
                std::printf("[PS5Buddy][Watchdog] Daemon RSS %.2f MB exceeds soft budget %llu MB\n",
                            snap.process_rss_mb(),
                            static_cast<unsigned long long>(cfg_.max_daemon_rss_mb));
            }
        }

        if (hud_) {
            const auto hud_ms =
                std::chrono::duration_cast<std::chrono::milliseconds>(now - last_hud_sync).count();
            if (hud_ms >= 80) {
                last_hud_sync = now;
                HudSnapshot hs{};
                hs.state = backend_state_.load(std::memory_order_relaxed);
                hs.model_label = (cfg_.backend_mode == BackendMode::Embedded)
                                     ? "Haru-4B-Q8_0 (PS5 RADV Vulkan)"
                                     : (backend_ ? backend_->name() : "PS5Buddy");
                hs.mic_rms = last_mic_rms_.load(std::memory_order_relaxed);
                hs.ai_rms = last_ai_rms_.load(std::memory_order_relaxed);
                hs.mic_voice = (!muted_.load(std::memory_order_relaxed) && hs.mic_rms >= cfg_.vad_energy_threshold);
                hs.ai_speaking = (hs.ai_rms > 0.004f);
                hs.muted = muted_.load(std::memory_order_relaxed);
                hs.frames_sent = frames_sent_.load(std::memory_order_relaxed);
                hs.frames_received = frames_received_.load(std::memory_order_relaxed);
                hs.rss_mb = static_cast<double>(last_rss_bytes_.load(std::memory_order_relaxed)) / (1024.0 * 1024.0);
                hs.avg_ms_per_frame = backend_ ? backend_->last_avg_ms() : 0.0;
                hud_->update_metrics(hs);
            }
        }

        if (cfg_.verbose) {
            const auto tel_ms =
                std::chrono::duration_cast<std::chrono::milliseconds>(now - last_telemetry).count();
            if (tel_ms >= 2000) {
                last_telemetry = now;
                const float m_rms = last_mic_rms_.load(std::memory_order_relaxed);
                const float a_rms = last_ai_rms_.load(std::memory_order_relaxed);
                std::printf("[Live] state=%s | tx=%llu rx=%llu | mic=%.3f%s | ai=%.3f%s | rss=%.1fMB\n",
                            backend_state_str(backend_state_.load(std::memory_order_relaxed)),
                            static_cast<unsigned long long>(frames_sent_.load(std::memory_order_relaxed)),
                            static_cast<unsigned long long>(frames_received_.load(std::memory_order_relaxed)),
                            m_rms,
                            muted_.load() ? " (MUTED)" : (m_rms >= cfg_.vad_energy_threshold ? " (VOICE)" : ""),
                            a_rms,
                            a_rms > 0.004f ? " (SPEAKING)" : "",
                            static_cast<double>(last_rss_bytes_.load(std::memory_order_relaxed)) / (1024.0 * 1024.0));
                std::fflush(stdout);
            }
        }

        if (!did_work) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
}

} // namespace ps5buddy
