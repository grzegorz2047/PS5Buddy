#include "ps5buddy/backend.hpp"
#include "ps5buddy/local_llm.hpp"
#include "ps5buddy/local_tts.hpp"
#include "ps5buddy/model_manager.hpp"
#include "ps5buddy/vk_shim.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace ps5buddy {

namespace {

bool ends_with_ci(const std::string& s, const char* suf) {
    const size_t n = std::strlen(suf);
    if (s.size() < n) return false;
    for (size_t i = 0; i < n; ++i) {
        char a = s[s.size() - n + i];
        char b = suf[i];
        if (a >= 'A' && a <= 'Z') a = static_cast<char>(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = static_cast<char>(b - 'A' + 'a');
        if (a != b) return false;
    }
    return true;
}

std::string build_cascade_system_prompt(const ModelTuningConfig& snap) {
    const bool is_pl = (snap.language == "pl");
    std::string sp;
    if (is_pl) {
        sp = "Jestes " + snap.bot_name + " - pomocnym, naturalnym towarzyszem rozmowy glosowej na konsoli PS5.";
        if (!snap.other_name.empty()) sp += " Uzytkownik ma na imie " + snap.other_name + ".";
        if (!snap.relationship.empty()) sp += " Wasza relacja: " + snap.relationship + ".";
        if (!snap.situation.empty()) sp += " Kontekst: " + snap.situation + ".";
        if (!snap.persona_prompt.empty()) sp += " Charakter: " + snap.persona_prompt + ".";
        sp += " Odpowiadaj zawsze po polsku, naturalnie i zwiezle (1-3 krotkie zdania do przeczytania na glos), "
              "bez markdownu, gwiazdek, wypunktowan ani emotikon.";
    } else {
        sp = "You are " + snap.bot_name + ", a natural spoken voice companion on PlayStation 5.";
        if (!snap.other_name.empty()) sp += " The user's name is " + snap.other_name + ".";
        if (!snap.relationship.empty()) sp += " Relationship: " + snap.relationship + ".";
        if (!snap.situation.empty()) sp += " Situation: " + snap.situation + ".";
        if (!snap.persona_prompt.empty()) sp += " Persona: " + snap.persona_prompt + ".";
        if (!snap.language.empty() && snap.language != "auto") {
            sp += " Always reply in language code '" + snap.language + "'.";
        }
        sp += " Keep every reply spoken, concise (1-3 short natural sentences), with no markdown, bullet points, or emojis.";
    }
    return sp;
}

// Exact C API v4.2/v4.3 definitions from nyosegawa/speech.cpp `speech.h`.
// Loaded dynamically at runtime from `speech.dll` (Windows / PS5 prospero-win Wine) or `libspeech.so` (Linux)
// so PS5Buddy has zero link-time dependency and works single-process on PS5 (where CreateProcess is off).
using speech_status = int;
constexpr speech_status kSpeechOk = 0;
constexpr speech_status kSpeechCancelled = 1;
constexpr speech_status kSpeechErrOutOfRange = -3;

// speech_device_kind
constexpr int kSpeechDevCpu  = 0;
constexpr int kSpeechDevGpu  = 1;
constexpr int kSpeechDevIgpu = 2;

// speech_option values from speech.h v4.3
constexpr int kOptVoice         = 0;
constexpr int kOptLanguage      = 1;
constexpr int kOptSeed          = 2;
constexpr int kOptSpeed         = 3;
constexpr int kOptMaxSeconds    = 7;
constexpr int kOptTopK          = 12;
constexpr int kOptTopP          = 13;
constexpr int kOptTemperature   = 14;
constexpr int kOptPersona       = 66;
constexpr int kOptName          = 67;
constexpr int kOptGender        = 68;
constexpr int kOptBackchannel   = 69;
constexpr int kOptOtherName     = 70;
constexpr int kOptRelationship  = 71;
constexpr int kOptSituation     = 72;
constexpr int kOptGuidanceScale = 73;
constexpr int kOptEopBias       = 74;
constexpr int kOptSpeakFirst    = 75;

struct speech_load_params;
struct speech_model;
struct speech_request;
struct speech_dialogue;
struct speech_result;

using speech_dialogue_callback = int (*)(const float* samples, size_t n_samples, const char* text, void* user_data);
using speech_audio_callback = int (*)(const float* samples, size_t n_samples, void* user_data);

struct SpeechApi {
    const char* (*version)(void) = nullptr;
    const char* (*last_error)(void) = nullptr;
    const char* (*status_name)(speech_status) = nullptr;

    size_t (*device_count)(void) = nullptr;
    const char* (*device_name)(size_t) = nullptr;
    const char* (*device_description)(size_t) = nullptr;
    speech_status (*device_get_kind)(size_t, int*) = nullptr;
    speech_status (*device_memory)(size_t, uint64_t*, uint64_t*) = nullptr;

    speech_status (*load_params_new)(speech_load_params**) = nullptr;
    void (*load_params_free)(speech_load_params*) = nullptr;
    speech_status (*load_params_set_device)(speech_load_params*, const char*) = nullptr;
    speech_status (*load_params_set_threads)(speech_load_params*, int) = nullptr;
    speech_status (*load_params_set_warmup)(speech_load_params*, int) = nullptr;

    speech_status (*model_load)(const char*, const speech_load_params*, speech_model**) = nullptr;
    void (*model_free)(speech_model*) = nullptr;
    speech_status (*voice_add)(speech_model*, const char*, const char*) = nullptr;

    speech_status (*request_new)(speech_model*, speech_request**) = nullptr;
    void (*request_free)(speech_request*) = nullptr;
    speech_status (*request_set_text)(speech_request*, const char*) = nullptr;
    speech_status (*request_set_audio)(speech_request*, const float*, size_t, int) = nullptr;
    speech_status (*request_set_string)(speech_request*, int, const char*) = nullptr;
    speech_status (*request_set_int)(speech_request*, int, int64_t) = nullptr;
    speech_status (*request_set_float)(speech_request*, int, double) = nullptr;
    speech_status (*request_set_bool)(speech_request*, int, int) = nullptr;
    void (*request_cancel)(speech_request*) = nullptr;
    speech_status (*synthesize)(speech_request*, speech_audio_callback, void*) = nullptr;
    speech_status (*transcribe)(speech_request*) = nullptr;
    const speech_result* (*request_result)(const speech_request*) = nullptr;
    const char* (*result_text)(const speech_result*) = nullptr;

    speech_status (*dialogue_start)(const speech_request*, int, speech_dialogue_callback, void*, speech_dialogue**) = nullptr;
    void (*dialogue_free)(speech_dialogue*) = nullptr;
    speech_status (*dialogue_push)(speech_dialogue*, const float*, size_t) = nullptr;

#if defined(_WIN32)
    HMODULE lib = nullptr;
#else
    void* lib = nullptr;
#endif

    template <typename Fn>
    bool load_sym(const char* sym, Fn& out) {
#if defined(_WIN32)
        out = reinterpret_cast<Fn>(GetProcAddress(lib, sym));
#else
        out = reinterpret_cast<Fn>(dlsym(lib, sym));
#endif
        if (!out) {
            std::fprintf(stderr, "[PS5Buddy][Embedded] Missing symbol in speech library: %s\n", sym);
            return false;
        }
        return true;
    }

    bool open(const std::string& explicit_path) {
        close();
        std::vector<std::string> candidates;
        if (!explicit_path.empty()) candidates.push_back(explicit_path);
#if defined(_WIN32)
        // 1. Directory next to ps5buddy.exe (PS5 prospero-win C:\PS5Buddy\speech.dll)
        char exe_path[MAX_PATH]{};
        if (GetModuleFileNameA(nullptr, exe_path, MAX_PATH) > 0) {
            std::string dir(exe_path);
            const size_t slash = dir.find_last_of("\\/");
            if (slash != std::string::npos) {
                candidates.push_back(dir.substr(0, slash + 1) + "speech.dll");
            }
        }
        // 2. Standard speech.cpp Windows install folder
        const char* local_app = std::getenv("LOCALAPPDATA");
        if (local_app && *local_app) {
            candidates.push_back(std::string(local_app) + "\\Programs\\speech.cpp\\current\\speech.dll");
        }
        candidates.push_back("speech.dll");
        for (const auto& p : candidates) {
            lib = LoadLibraryA(p.c_str());
            if (lib) {
                std::printf("[PS5Buddy][Embedded] Loaded %s\n", p.c_str());
                (void)install_ps5_vkshim(lib, "speech.dll");
                break;
            }
        }
#else
        candidates.push_back("./libspeech.so");
        candidates.push_back("libspeech.so");
        for (const auto& p : candidates) {
            lib = dlopen(p.c_str(), RTLD_NOW);
            if (lib) {
                std::printf("[PS5Buddy][Embedded] Loaded %s\n", p.c_str());
                break;
            }
        }
#endif
        if (!lib) {
            std::fprintf(stderr, "[PS5Buddy][Embedded] Failed to load speech.dll / libspeech.so\n");
            return false;
        }

        const bool ok =
            load_sym("speech_version", version) &&
            load_sym("speech_last_error", last_error) &&
            load_sym("speech_status_name", status_name) &&
            load_sym("speech_device_count", device_count) &&
            load_sym("speech_device_name", device_name) &&
            load_sym("speech_device_description", device_description) &&
            load_sym("speech_device_get_kind", device_get_kind) &&
            load_sym("speech_device_memory", device_memory) &&
            load_sym("speech_load_params_new", load_params_new) &&
            load_sym("speech_load_params_free", load_params_free) &&
            load_sym("speech_load_params_set_device", load_params_set_device) &&
            load_sym("speech_load_params_set_warmup", load_params_set_warmup) &&
            load_sym("speech_model_load", model_load) &&
            load_sym("speech_model_free", model_free) &&
            load_sym("speech_request_new", request_new) &&
            load_sym("speech_request_free", request_free) &&
            load_sym("speech_request_set_string", request_set_string) &&
            load_sym("speech_request_set_int", request_set_int) &&
            load_sym("speech_request_set_float", request_set_float) &&
            load_sym("speech_request_set_bool", request_set_bool) &&
            load_sym("speech_dialogue_start", dialogue_start) &&
            load_sym("speech_dialogue_free", dialogue_free) &&
            load_sym("speech_dialogue_push", dialogue_push);

        // Optional ASR, TTS, voice-cloning & threading symbols
        (void)load_sym("speech_load_params_set_threads", load_params_set_threads);
        (void)load_sym("speech_voice_add", voice_add);
        (void)load_sym("speech_request_set_text", request_set_text);
        (void)load_sym("speech_request_set_audio", request_set_audio);
        (void)load_sym("speech_request_cancel", request_cancel);
        (void)load_sym("speech_synthesize", synthesize);
        (void)load_sym("speech_transcribe", transcribe);
        (void)load_sym("speech_request_result", request_result);
        (void)load_sym("speech_result_text", result_text);

        if (!ok) {
            close();
            return false;
        }
        return true;
    }

    void close() {
        if (lib) {
#if defined(_WIN32)
            FreeLibrary(lib);
#else
            dlclose(lib);
#endif
            lib = nullptr;
        }
    }

    ~SpeechApi() { close(); }
};

class EmbeddedSpeechBackend final : public IDialogueBackend {
public:
    explicit EmbeddedSpeechBackend(DaemonConfig cfg) : cfg_(std::move(cfg)) {
        cascade_mode_.store(cfg_.engine_mode == "cascade", std::memory_order_relaxed);
        mic_agc_max_gain_.store(std::clamp(cfg_.mic_agc_max_gain, 1.0f, 6.5f), std::memory_order_relaxed);
        idle_reset_seconds_.store(std::max(0, cfg_.idle_reset_seconds), std::memory_order_relaxed);
        vad_energy_threshold_.store(std::max(0.003f, cfg_.vad_energy_threshold), std::memory_order_relaxed);
    }
    ~EmbeddedSpeechBackend() override { stop(); }

    bool start(AudioOutputCallback on_audio_out,
               TextTranscriptCallback on_text_out,
               StateChangeCallback on_state_change) override {
        stop();
        on_audio_out_ = std::move(on_audio_out);
        on_text_out_ = std::move(on_text_out);
        on_state_change_ = std::move(on_state_change);

        if (!api_.open(cfg_.speech_lib_path)) {
            set_state(BackendState::Disconnected);
            return false;
        }

        std::printf("[PS5Buddy][Embedded] speech.cpp version: %s\n", api_.version());
        chosen_device_ = pick_best_device();

        running_.store(true);
        low_memory_.store(false);
        set_state(BackendState::Connecting);
        worker_ = std::thread([this]() { inference_loop(); });
        if ((!cfg_.asr_model_path.empty() || model_mgr_ != nullptr) &&
            api_.transcribe && api_.request_set_audio && api_.request_result && api_.result_text) {
            asr_worker_ = std::thread([this]() { asr_loop(); });
        }
        return true;
    }

    void stop() override {
        running_.store(false);
        cascade_cancel_.store(true, std::memory_order_release);
        queue_cv_.notify_all();
        asr_cv_.notify_all();
        if (asr_worker_.joinable()) {
            asr_worker_.join();
        }
        if (worker_.joinable()) {
            worker_.join();
        }
        unload_model_and_dialogue();
        unload_cascade_models();
        if (asr_model_) {
            api_.model_free(asr_model_);
            asr_model_ = nullptr;
        }
        api_.close();
        set_state(BackendState::Disconnected);
    }

    bool push_audio_frame(const int16_t* pcm24k_mono,
                          size_t sample_count,
                          bool speech_detected) override {
        if (!pcm24k_mono || sample_count == 0 || state_.load() != BackendState::Ready) {
            return false;
        }
        std::vector<float> f32(sample_count);
        constexpr float kScale = 1.0f / 32768.0f;
        double sum_sq = 0.0;
        for (size_t i = 0; i < sample_count; ++i) {
            const float v = static_cast<float>(pcm24k_mono[i]) * kScale;
            f32[i] = v;
            sum_sq += static_cast<double>(v) * v;
        }
        // Adaptive speech AGC + soft limiter: brings quiet DualSense/PC mics cleanly into Haru-4B & Qwen3-ASR's
        // sweet spot (~0.11 RMS) ONLY when actual speech energy is present (never amplifies quiet room noise).
        const float rms = static_cast<float>(std::sqrt(sum_sq / static_cast<double>(sample_count)));
        const float max_agc = mic_agc_max_gain_.load(std::memory_order_relaxed);
        const float agc_floor = std::max(0.008f, vad_energy_threshold_.load(std::memory_order_relaxed) * 0.6f);
        if (max_agc > 1.02f && rms >= agc_floor) {
            const float desired = std::clamp(0.11f / rms, 1.0f, max_agc);
            const float alpha = (desired < agc_gain_) ? 0.50f : 0.30f;
            agc_gain_ += alpha * (desired - agc_gain_);
        } else {
            agc_gain_ += 0.08f * (1.0f - agc_gain_);
        }
        if (max_agc > 1.02f && agc_gain_ > 1.05f) {
            for (float& s : f32) {
                s = std::tanh(s * agc_gain_ * 1.05f) * 0.94f;
            }
        }
        // Chrome's WebRTC noiseSuppression and our silence gate emit exact 0.000000; add imperceptible -66 dB
        // natural room-floor dither so Haru-4B's audio encoder never locks onto synthetic digital-zero vectors.
        if (rms < 0.0003f) {
            for (float& s : f32) {
                dither_rng_ = dither_rng_ * 1664525u + 1013904223u;
                const float r = (static_cast<float>(dither_rng_ >> 9) * (1.0f / 8388608.0f)) - 0.5f;
                s += r * 0.0005f;
            }
        }

        // Barge-in cancellation in Cascade mode: if user speaks while AI is generating/speaking, stop immediately
        if (cascade_mode_.load(std::memory_order_relaxed)) {
            if (speech_detected && cascade_busy_.load(std::memory_order_relaxed)) {
                cascade_cancel_.store(true, std::memory_order_release);
            }
            if (asr_ready_.load(std::memory_order_relaxed)) {
                feed_asr_vad_frame(f32, speech_detected || rms >= std::max(0.008f, agc_floor));
            }
            return true;
        }

        // Feed optional companion Qwen3-ASR utterance buffer for live "You:" HUD transcription
        if (asr_ready_.load(std::memory_order_relaxed)) {
            feed_asr_vad_frame(f32, speech_detected || rms >= std::max(0.008f, agc_floor));
        }

        // Optional idle-silence context reset (DISABLED by default so context & voice are never silently lost).
        const int idle_rst_sec = idle_reset_seconds_.load(std::memory_order_relaxed);
        if (idle_rst_sec > 0) {
            const uint64_t threshold_frames = static_cast<uint64_t>(idle_rst_sec * 15 / 2); // 7.5 Hz
            if (speech_detected || rms >= 0.012f) {
                if (idle_quiet_frames_.load(std::memory_order_relaxed) >= threshold_frames) {
                    idle_quiet_frames_.store(0, std::memory_order_relaxed);
                    reset_session();
                } else {
                    idle_quiet_frames_.store(0, std::memory_order_relaxed);
                }
            } else {
                idle_quiet_frames_.fetch_add(1, std::memory_order_relaxed);
            }
        } else {
            idle_quiet_frames_.store(0, std::memory_order_relaxed);
        }

        {
            std::lock_guard<std::mutex> lock(queue_mutex_);
            // Keep bounded queue (~1.0s max) so PS5 audio never falls arbitrarily behind
            while (in_queue_.size() >= 8) {
                in_queue_.pop_front();
            }
            in_queue_.push_back(std::move(f32));
        }
        queue_cv_.notify_one();
        return true;
    }

    void reset_session() override {
        cascade_cancel_.store(true, std::memory_order_release);
        reset_requested_.store(true, std::memory_order_release);
        queue_cv_.notify_all();
    }

    void set_model_manager(ModelManager* mgr) override {
        model_mgr_ = mgr;
        if (model_mgr_) {
            const ModelTuningConfig saved = model_mgr_->tuning();
            std::lock_guard<std::mutex> lk(path_mutex_);
            cfg_.apply_tuning(saved);
            cascade_mode_.store(saved.engine_mode == "cascade", std::memory_order_release);
            mic_agc_max_gain_.store(saved.mic_agc_max_gain, std::memory_order_relaxed);
            idle_reset_seconds_.store(saved.idle_reset_seconds, std::memory_order_relaxed);
            vad_energy_threshold_.store(saved.vad_energy_threshold, std::memory_order_relaxed);
            if (!saved.voice_path.empty()) voice_dirty_.store(true, std::memory_order_release);
        }
    }

    void set_language(const std::string& lang_code) override {
        {
            std::lock_guard<std::mutex> lk(path_mutex_);
            cfg_.language = lang_code;
        }
        std::printf("[PS5Buddy][Embedded] Language changed -> '%s'; updating dialogue session...\n",
                    lang_code.c_str());
        std::fflush(stdout);
        reset_session();
    }

    void apply_tuning(const ModelTuningConfig& t) override {
        mic_agc_max_gain_.store(t.mic_agc_max_gain, std::memory_order_relaxed);
        idle_reset_seconds_.store(t.idle_reset_seconds, std::memory_order_relaxed);
        vad_energy_threshold_.store(t.vad_energy_threshold, std::memory_order_relaxed);

        bool need_session_restart = false;
        bool mode_changed = false;
        bool llm_ctx_changed = false;
        {
            std::lock_guard<std::mutex> lk(path_mutex_);
            mode_changed = (cfg_.engine_mode != t.engine_mode);
            llm_ctx_changed = (cfg_.llm_ctx_size != t.llm_ctx_size);
            const bool voice_changed =
                (cfg_.voice_path != t.voice_path) ||
                (!t.voice_path.empty() && last_voice_revision_ != t.voice_revision);
            need_session_restart =
                (cfg_.language != t.language) ||
                (cfg_.bot_name != t.bot_name) ||
                (cfg_.bot_gender != t.bot_gender) ||
                (cfg_.other_name != t.other_name) ||
                (cfg_.relationship != t.relationship) ||
                (cfg_.situation != t.situation) ||
                (cfg_.persona_prompt != t.persona_prompt) ||
                (cfg_.backchannel != t.backchannel) ||
                (std::fabs(cfg_.temperature - t.temperature) > 1e-4) ||
                (cfg_.top_k != t.top_k) ||
                (std::fabs(cfg_.top_p - t.top_p) > 1e-4) ||
                (std::fabs(cfg_.guidance_scale - t.guidance_scale) > 1e-4) ||
                (std::fabs(cfg_.eop_bias - t.eop_bias) > 1e-4) ||
                (cfg_.seed != t.seed) ||
                (cfg_.max_seconds != t.max_seconds) ||
                (cfg_.speak_first != t.speak_first) ||
                voice_changed;
            cfg_.apply_tuning(t);
            last_voice_revision_ = t.voice_revision;
            if (voice_changed) {
                voice_dirty_.store(true, std::memory_order_release);
            }
        }
        if (mode_changed) {
            const bool to_cascade = (t.engine_mode == "cascade");
            std::printf("[PS5Buddy][Embedded] Switching engine mode -> %s\n",
                        to_cascade ? "CASCADE (ASR -> LLM -> TTS)" : "HARU-4B (Full-Duplex)");
            std::fflush(stdout);
            cascade_mode_.store(to_cascade, std::memory_order_release);
            cascade_cancel_.store(true, std::memory_order_release);
            mode_switch_requested_.store(true, std::memory_order_release);
            queue_cv_.notify_all();
            asr_cv_.notify_all();
        } else if (llm_ctx_changed && cascade_mode_.load(std::memory_order_acquire)) {
            llm_reload_requested_.store(true, std::memory_order_release);
            queue_cv_.notify_all();
        } else if (need_session_restart && !cascade_mode_.load(std::memory_order_acquire)) {
            std::printf("[PS5Buddy][Embedded] Tuning updated; restarting Haru-4B dialogue session...\n");
            std::fflush(stdout);
            reset_session();
        }
    }

    void reload_model(ModelSlot slot, const std::string& resolved_path) override {
        if (slot == ModelSlot::Haru) {
            {
                std::lock_guard<std::mutex> lk(path_mutex_);
                if (!resolved_path.empty()) cfg_.model_path = resolved_path;
            }
            haru_reload_requested_.store(true, std::memory_order_release);
            queue_cv_.notify_all();
        } else if (slot == ModelSlot::Asr) {
            {
                std::lock_guard<std::mutex> lk(path_mutex_);
                if (!resolved_path.empty()) cfg_.asr_model_path = resolved_path;
            }
            asr_reload_requested_.store(true, std::memory_order_release);
            asr_cv_.notify_all();
        } else if (slot == ModelSlot::Llm) {
            {
                std::lock_guard<std::mutex> lk(path_mutex_);
                if (!resolved_path.empty()) cfg_.llm_model_path = resolved_path;
            }
            llm_reload_requested_.store(true, std::memory_order_release);
            queue_cv_.notify_all();
        } else if (slot == ModelSlot::Tts) {
            {
                std::lock_guard<std::mutex> lk(path_mutex_);
                if (!resolved_path.empty()) cfg_.tts_model_path = resolved_path;
            }
            tts_reload_requested_.store(true, std::memory_order_release);
            queue_cv_.notify_all();
        }
    }

    void on_memory_pressure(bool low_memory) override {
        const bool prev = low_memory_.exchange(low_memory);
        if (low_memory && !prev) {
            queue_cv_.notify_all();
        }
    }

    BackendState state() const noexcept override { return state_.load(); }
    double last_avg_ms() const noexcept override { return avg_ms_.load(std::memory_order_relaxed); }

    std::string name() const override {
        return "embedded-libspeech (" + cfg_.model_path + ", dev=" + chosen_device_ + ")";
    }

private:
    void set_state(BackendState st) {
        const BackendState prev = state_.exchange(st);
        if (prev != st && on_state_change_) {
            on_state_change_(st);
        }
    }

    std::string pick_best_device() {
        const size_t n = api_.device_count();
        std::printf("[PS5Buddy][Embedded] Detected %zu ggml compute device(s):\n", n);
        std::string best_gpu;
        uint64_t best_gpu_free = 0;
        std::string first_any = "auto";

        for (size_t i = 0; i < n; ++i) {
            const char* dev_name = api_.device_name(i);
            const char* dev_desc = api_.device_description(i);
            int kind = kSpeechDevCpu;
            uint64_t total = 0, free_b = 0;
            (void)api_.device_get_kind(i, &kind);
            (void)api_.device_memory(i, &total, &free_b);
            const char* kind_str = (kind == kSpeechDevGpu) ? "gpu" : (kind == kSpeechDevIgpu ? "igpu" : "cpu");
            std::printf("  [%zu] %-8s %-4s %s (%.2f GB total, %.2f GB free)\n",
                        i, dev_name ? dev_name : "?", kind_str, dev_desc ? dev_desc : "?",
                        static_cast<double>(total) / (1024.0 * 1024.0 * 1024.0),
                        static_cast<double>(free_b) / (1024.0 * 1024.0 * 1024.0));
            if (i == 0 && dev_name) first_any = dev_name;
            if (kind == kSpeechDevGpu && dev_name && free_b >= best_gpu_free) {
                best_gpu = dev_name;
                best_gpu_free = free_b;
            }
        }
        std::fflush(stdout);

        if (!cfg_.prefer_vulkan) {
            return "cpu";
        }
        if (!cfg_.compute_device.empty() && cfg_.compute_device != "auto") {
            return cfg_.compute_device;
        }
        return !best_gpu.empty() ? best_gpu : first_any;
    }

    static int on_dialogue_frame_trampoline(const float* samples, size_t n_samples,
                                            const char* text, void* user_data) {
        auto* self = static_cast<EmbeddedSpeechBackend*>(user_data);
        if (!self || !self->running_.load()) {
            return 1; // Cancel
        }
        if (text && *text && self->on_text_out_) {
            if (text[0] != ' ' || text[1] != '\0') {
                self->idle_quiet_frames_.store(0, std::memory_order_relaxed);
            }
            self->on_text_out_(std::string(text));
        }
        if (samples && n_samples > 0 && self->on_audio_out_) {
            self->pcm_out_scratch_.resize(n_samples);
            for (size_t i = 0; i < n_samples; ++i) {
                const float clamped = std::clamp(samples[i], -1.0f, 1.0f);
                self->pcm_out_scratch_[i] = static_cast<int16_t>(std::lrintf(clamped * 32767.0f));
            }
            self->on_audio_out_(self->pcm_out_scratch_.data(), self->pcm_out_scratch_.size());
        }
        return 0;
    }

    std::string resolve_effective_path(ModelSlot slot) {
        std::string configured;
        {
            std::lock_guard<std::mutex> lk(path_mutex_);
            if (slot == ModelSlot::Haru) configured = cfg_.model_path;
            else if (slot == ModelSlot::Asr) configured = cfg_.asr_model_path;
            else if (slot == ModelSlot::Llm) configured = cfg_.llm_model_path;
            else configured = cfg_.tts_model_path;
        }
        if (model_mgr_) {
            return model_mgr_->resolve_model_path(slot, configured.empty() ? "auto" : configured);
        }
        return configured;
    }

    bool load_model() {
        const std::string resolved = resolve_effective_path(ModelSlot::Haru);
        if (resolved.empty()) {
            return false;
        }
        speech_load_params* params = nullptr;
        if (api_.load_params_new(&params) != kSpeechOk) {
            return false;
        }
        (void)api_.load_params_set_device(params, chosen_device_.c_str());
        (void)api_.load_params_set_warmup(params, 1);

        std::printf("[PS5Buddy][Embedded] Loading '%s' on %s ...\n",
                    resolved.c_str(), chosen_device_.c_str());
        std::fflush(stdout);

        const auto t0 = std::chrono::steady_clock::now();
        const speech_status st = api_.model_load(resolved.c_str(), params, &model_);
        api_.load_params_free(params);

        if (st != kSpeechOk || !model_) {
            std::fprintf(stderr, "[PS5Buddy][Embedded] speech_model_load failed (%s): %s\n",
                         api_.status_name(st), api_.last_error());
            model_ = nullptr;
            if (model_mgr_) model_mgr_->set_loaded_state(ModelSlot::Haru, false);
            return false;
        }
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                            std::chrono::steady_clock::now() - t0).count();
        std::printf("[PS5Buddy][Embedded] Haru-4B loaded on %s in %.2f s!\n",
                    chosen_device_.c_str(), static_cast<double>(ms) / 1000.0);
        std::fflush(stdout);
        if (model_mgr_) model_mgr_->set_loaded_state(ModelSlot::Haru, true, resolved);
        return true;
    }

    bool start_dialogue_session() {
        if (!model_) return false;
        if (dialogue_) {
            api_.dialogue_free(dialogue_);
            dialogue_ = nullptr;
        }

        speech_request* req = nullptr;
        if (api_.request_new(model_, &req) != kSpeechOk || !req) {
            return false;
        }

        ModelTuningConfig snap;
        {
            std::lock_guard<std::mutex> lk(path_mutex_);
            snap = cfg_.to_tuning();
        }

        // Load / register reference voice sample (.wav or .voice.gguf) on demand to lock Haru-4B speaker timbre
        std::string active_voice_name;
        if (!snap.voice_path.empty() && api_.voice_add) {
            const bool need_add = voice_dirty_.exchange(false, std::memory_order_acq_rel) ||
                                  (loaded_voice_path_ != snap.voice_path) ||
                                  loaded_voice_name_.empty();
            if (need_add) {
                const std::string vname = "user_v" + std::to_string(++voice_counter_);
                const speech_status vst = api_.voice_add(model_, vname.c_str(), snap.voice_path.c_str());
                if (vst == kSpeechOk) {
                    loaded_voice_path_ = snap.voice_path;
                    loaded_voice_name_ = vname;
                    std::printf("[PS5Buddy][Embedded] Locked Haru-4B voice '%s' from %s\n",
                                vname.c_str(), snap.voice_path.c_str());
                    std::fflush(stdout);
                } else {
                    std::fprintf(stderr, "[PS5Buddy][Embedded] speech_voice_add failed (%s): %s\n",
                                 api_.status_name(vst), api_.last_error());
                    std::fflush(stderr);
                    loaded_voice_path_.clear();
                    loaded_voice_name_.clear();
                }
            }
            active_voice_name = loaded_voice_name_;
        } else {
            voice_dirty_.store(false, std::memory_order_relaxed);
            loaded_voice_path_.clear();
            loaded_voice_name_.clear();
        }

        auto opt_str = [&](int opt, const std::string& v) {
            if (!v.empty()) (void)api_.request_set_string(req, opt, v.c_str());
        };
        if (!active_voice_name.empty()) {
            opt_str(kOptVoice, active_voice_name);
        }
        // Haru-4B does not declare Polish ("pl"); fall back safely to English when user switches back from Cascade PL.
        const std::string haru_lang = (snap.language == "pl") ? "en" : snap.language;
        opt_str(kOptLanguage, haru_lang);

        // Haru-4B requires an explicit language whenever character card fields are passed;
        // sending card fields alongside language="auto" is rejected by speech.cpp with InvalidArgument.
        const bool card_allowed = (!haru_lang.empty() && haru_lang != "auto");
        if (card_allowed) {
            opt_str(kOptName, snap.bot_name);
            opt_str(kOptGender, snap.bot_gender);
            opt_str(kOptBackchannel, snap.backchannel);
            opt_str(kOptOtherName, snap.other_name);
            opt_str(kOptRelationship, snap.relationship);
            opt_str(kOptSituation, snap.situation);
            opt_str(kOptPersona, snap.persona_prompt);
        }

        if (snap.max_seconds > 0) {
            (void)api_.request_set_float(req, kOptMaxSeconds, static_cast<double>(snap.max_seconds));
        }
        if (snap.temperature >= 0.0) {
            (void)api_.request_set_float(req, kOptTemperature, snap.temperature);
        }
        if (snap.top_k >= 0) {
            (void)api_.request_set_int(req, kOptTopK, snap.top_k);
        }
        if (snap.top_p > 0.0 && snap.top_p <= 1.0) {
            (void)api_.request_set_float(req, kOptTopP, snap.top_p);
        }
        if (snap.guidance_scale >= 1.0 && snap.guidance_scale <= 2.0) {
            (void)api_.request_set_float(req, kOptGuidanceScale, snap.guidance_scale);
        }
        (void)api_.request_set_float(req, kOptEopBias, snap.eop_bias);
        if (snap.seed >= 0) {
            (void)api_.request_set_int(req, kOptSeed, snap.seed);
        }
        (void)api_.request_set_bool(req, kOptSpeakFirst, snap.speak_first ? 1 : 0);

        std::printf("[PS5Buddy][Embedded] Dialogue start: lang=%s card=%s voice=%s seed=%lld "
                    "temp=%.2f top_k=%d top_p=%.2f guid=%.2f eop=%.2f max_s=%d bc=%s\n",
                    snap.language.c_str(), card_allowed ? "on" : "off(auto)",
                    active_voice_name.empty() ? "default" : active_voice_name.c_str(),
                    static_cast<long long>(snap.seed), snap.temperature, snap.top_k, snap.top_p,
                    snap.guidance_scale, snap.eop_bias, snap.max_seconds, snap.backchannel.c_str());
        std::fflush(stdout);

        const speech_status st = api_.dialogue_start(
            req, static_cast<int>(kHaruSampleRate), &EmbeddedSpeechBackend::on_dialogue_frame_trampoline,
            this, &dialogue_);
        api_.request_free(req);

        if (st != kSpeechOk || !dialogue_) {
            std::fprintf(stderr, "[PS5Buddy][Embedded] speech_dialogue_start failed (%s): %s\n",
                         api_.status_name(st), api_.last_error());
            dialogue_ = nullptr;
            return false;
        }
        return true;
    }

    void unload_model_and_dialogue() {
        if (dialogue_) {
            api_.dialogue_free(dialogue_);
            dialogue_ = nullptr;
        }
        if (model_) {
            api_.model_free(model_);
            model_ = nullptr;
        }
        loaded_voice_path_.clear();
        loaded_voice_name_.clear();
        if (model_mgr_) {
            model_mgr_->set_loaded_state(ModelSlot::Haru, false);
        }
    }

    void unload_cascade_tts() {
        piper_tts_.unload();
        if (speech_tts_model_) {
            api_.model_free(speech_tts_model_);
            speech_tts_model_ = nullptr;
        }
        loaded_tts_path_.clear();
        if (model_mgr_) {
            model_mgr_->set_loaded_state(ModelSlot::Tts, false);
        }
    }

    void unload_cascade_models() {
        llm_engine_.unload();
        if (model_mgr_) {
            model_mgr_->set_loaded_state(ModelSlot::Llm, false);
        }
        unload_cascade_tts();
    }

    bool load_cascade_llm() {
        const std::string path = resolve_effective_path(ModelSlot::Llm);
        if (path.empty()) return false;
        int ctx_size = 4096;
        bool use_gpu = true;
        {
            std::lock_guard<std::mutex> lk(path_mutex_);
            ctx_size = cfg_.llm_ctx_size;
            use_gpu = cfg_.prefer_vulkan;
        }
        std::string err;
        if (!llm_engine_.load(path, use_gpu ? -1 : 0, ctx_size, &err)) {
            std::fprintf(stderr, "[PS5Buddy][Cascade] LLM load failed: %s\n", err.c_str());
            std::fflush(stderr);
            if (model_mgr_) model_mgr_->set_loaded_state(ModelSlot::Llm, false);
            return false;
        }
        if (model_mgr_) model_mgr_->set_loaded_state(ModelSlot::Llm, true, path);
        return true;
    }

    bool load_cascade_tts() {
        const std::string path = resolve_effective_path(ModelSlot::Tts);
        if (path.empty()) return false;
        unload_cascade_tts();

        if (ends_with_ci(path, ".onnx")) {
            std::string err;
            if (!piper_tts_.load(path, &err)) {
                std::fprintf(stderr, "[PS5Buddy][Cascade] Piper TTS load failed: %s\n", err.c_str());
                std::fflush(stderr);
                return false;
            }
            loaded_tts_path_ = path;
            if (model_mgr_) model_mgr_->set_loaded_state(ModelSlot::Tts, true, path);
            return true;
        }

        // GGUF TTS (e.g. Qwen3-TTS-0.6B/1.7B) via speech.dll (runs on CPU so GPU stays 100% free for LLM)
        if (!api_.synthesize || !api_.request_set_text) {
            std::fprintf(stderr, "[PS5Buddy][Cascade] speech.dll missing speech_synthesize for GGUF TTS\n");
            std::fflush(stderr);
            return false;
        }
        speech_load_params* params = nullptr;
        if (api_.load_params_new(&params) != kSpeechOk) return false;
        (void)api_.load_params_set_device(params, "cpu");
        if (api_.load_params_set_threads) (void)api_.load_params_set_threads(params, 6);
        (void)api_.load_params_set_warmup(params, 0);

        std::printf("[PS5Buddy][Cascade] Loading Qwen3-TTS '%s' on cpu ...\n", path.c_str());
        std::fflush(stdout);
        const auto t0 = std::chrono::steady_clock::now();
        const speech_status st = api_.model_load(path.c_str(), params, &speech_tts_model_);
        api_.load_params_free(params);
        if (st != kSpeechOk || !speech_tts_model_) {
            std::fprintf(stderr, "[PS5Buddy][Cascade] Qwen3-TTS load failed (%s): %s\n",
                         api_.status_name(st), api_.last_error());
            speech_tts_model_ = nullptr;
            return false;
        }
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                            std::chrono::steady_clock::now() - t0).count();
        std::printf("[PS5Buddy][Cascade] Qwen3-TTS ready in %.2f s!\n", static_cast<double>(ms) / 1000.0);
        std::fflush(stdout);
        loaded_tts_path_ = path;
        if (model_mgr_) model_mgr_->set_loaded_state(ModelSlot::Tts, true, path);
        return true;
    }

    static int on_speech_tts_chunk(const float* samples, size_t n_samples, void* user_data) {
        auto* self = static_cast<EmbeddedSpeechBackend*>(user_data);
        if (!self || !self->running_.load() || self->cascade_cancel_.load(std::memory_order_acquire)) {
            return 1; // Cancel immediately on barge-in or stop
        }
        if (samples && n_samples > 0 && self->on_audio_out_) {
            self->pcm_out_scratch_.resize(n_samples);
            for (size_t i = 0; i < n_samples; ++i) {
                const float clamped = std::clamp(samples[i], -1.0f, 1.0f);
                self->pcm_out_scratch_[i] = static_cast<int16_t>(std::lrintf(clamped * 32767.0f));
            }
            self->on_audio_out_(self->pcm_out_scratch_.data(), self->pcm_out_scratch_.size());
        }
        return 0;
    }

    void speak_cascade_sentence(const std::string& sentence, const ModelTuningConfig& snap) {
        const std::string clean = LocalLlmEngine::strip_think_and_markdown(sentence);
        if (clean.empty() || cascade_cancel_.load(std::memory_order_acquire)) return;

        if (piper_tts_.is_loaded()) {
            std::string err;
            (void)piper_tts_.synthesize(
                clean, snap.tts_speed, &cascade_cancel_,
                [this](const int16_t* pcm, size_t n) {
                    if (on_audio_out_) on_audio_out_(pcm, n);
                },
                &err);
            return;
        }

        if (speech_tts_model_ && api_.synthesize && api_.request_set_text) {
            speech_request* req = nullptr;
            if (api_.request_new(speech_tts_model_, &req) != kSpeechOk || !req) return;
            (void)api_.request_set_text(req, clean.c_str());
            if (!snap.tts_voice.empty()) {
                (void)api_.request_set_string(req, kOptVoice, snap.tts_voice.c_str());
            }
            // Qwen3-TTS supports de, en, es, fr, it, ja, ko, pt, ru, zh (not pl -> pass auto)
            if (!snap.language.empty() && snap.language != "auto" && snap.language != "pl") {
                (void)api_.request_set_string(req, kOptLanguage, snap.language.c_str());
            }
            (void)api_.request_set_float(req, kOptSpeed, static_cast<double>(snap.tts_speed));
            (void)api_.synthesize(req, &EmbeddedSpeechBackend::on_speech_tts_chunk, this);
            api_.request_free(req);
        }
    }

    void run_cascade_mode_loop() {
        unload_model_and_dialogue();
        bool warned_llm = false;
        bool warned_tts = false;

        auto ensure_cascade_ready = [&]() -> bool {
            while (running_.load() && !mode_switch_requested_.load(std::memory_order_acquire)) {
                llm_reload_requested_.store(false, std::memory_order_relaxed);
                if (load_cascade_llm()) {
                    if (!load_cascade_tts() && !warned_tts) {
                        warned_tts = true;
                        std::printf("[PS5Buddy][Cascade] TTS model not installed yet (text replies work; download Piper PL or Qwen3-TTS in Modele for voice!)\n");
                        std::fflush(stdout);
                    }
                    return true;
                }
                if (!warned_llm) {
                    warned_llm = true;
                    std::printf("[PS5Buddy][Cascade] Waiting for Cascade LLM GGUF (download Bielik / Qwen3 / Gemma 3 via Phone -> Modele)...\n");
                    std::fflush(stdout);
                }
                set_state(BackendState::Connecting);
                std::unique_lock<std::mutex> lock(queue_mutex_);
                queue_cv_.wait_for(lock, std::chrono::milliseconds(1500), [this]() {
                    return !running_.load() ||
                           mode_switch_requested_.load(std::memory_order_acquire) ||
                           llm_reload_requested_.load(std::memory_order_acquire);
                });
            }
            return false;
        };

        if (!ensure_cascade_ready()) {
            unload_cascade_models();
            return;
        }
        set_state(BackendState::Ready);

        while (running_.load() && !mode_switch_requested_.load(std::memory_order_acquire)) {
            if (low_memory_.load()) {
                unload_cascade_models();
                set_state(BackendState::StandbyLowMemory);
                while (running_.load() && low_memory_.load() && !mode_switch_requested_.load(std::memory_order_acquire)) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(200));
                }
                if (!running_.load() || mode_switch_requested_.load(std::memory_order_acquire)) break;
                set_state(BackendState::Connecting);
                if (!ensure_cascade_ready()) break;
                set_state(BackendState::Ready);
                continue;
            }

            if (llm_reload_requested_.exchange(false, std::memory_order_acq_rel)) {
                set_state(BackendState::Connecting);
                if (!ensure_cascade_ready()) break;
                set_state(BackendState::Ready);
                continue;
            }

            if (tts_reload_requested_.exchange(false, std::memory_order_acq_rel) ||
                (!piper_tts_.is_loaded() && !speech_tts_model_ && !resolve_effective_path(ModelSlot::Tts).empty())) {
                (void)load_cascade_tts();
            }

            if (reset_requested_.exchange(false, std::memory_order_acq_rel)) {
                cascade_history_.clear();
                {
                    std::lock_guard<std::mutex> lk(queue_mutex_);
                    cascade_text_queue_.clear();
                }
                std::printf("[PS5Buddy][Cascade] Conversation history cleared.\n");
                std::fflush(stdout);
                continue;
            }

            std::string user_text;
            {
                std::unique_lock<std::mutex> lock(queue_mutex_);
                queue_cv_.wait_for(lock, std::chrono::milliseconds(150), [this]() {
                    return !running_.load() || low_memory_.load() ||
                           mode_switch_requested_.load(std::memory_order_acquire) ||
                           llm_reload_requested_.load(std::memory_order_acquire) ||
                           tts_reload_requested_.load(std::memory_order_acquire) ||
                           reset_requested_.load(std::memory_order_acquire) ||
                           !cascade_text_queue_.empty();
                });
                if (!running_.load() || low_memory_.load() ||
                    mode_switch_requested_.load(std::memory_order_acquire) ||
                    llm_reload_requested_.load(std::memory_order_acquire) ||
                    reset_requested_.load(std::memory_order_acquire)) {
                    continue;
                }
                if (cascade_text_queue_.empty()) continue;
                user_text = std::move(cascade_text_queue_.front());
                cascade_text_queue_.pop_front();
            }

            if (user_text.size() < 2) continue;

            ModelTuningConfig snap;
            {
                std::lock_guard<std::mutex> lk(path_mutex_);
                snap = cfg_.to_tuning();
            }
            cascade_history_.push_back({"user", user_text});
            while (cascade_history_.size() > 24) {
                cascade_history_.erase(cascade_history_.begin());
            }

            const std::string sys_prompt = build_cascade_system_prompt(snap);
            cascade_cancel_.store(false, std::memory_order_release);
            cascade_busy_.store(true, std::memory_order_release);

            const auto t0 = std::chrono::steady_clock::now();
            std::string sentence_buf;
            std::string spoken_acc;
            std::string llm_err;

            const std::string full_reply = llm_engine_.generate_reply(
                sys_prompt, cascade_history_,
                snap.temperature, snap.top_k, snap.top_p, snap.llm_max_tokens, snap.seed,
                &cascade_cancel_,
                [&](const std::string& piece) -> bool {
                    if (!running_.load() || cascade_cancel_.load(std::memory_order_acquire)) return false;
                    sentence_buf += piece;
                    // Flush complete sentence early for low-latency streaming voice replies!
                    const size_t n = sentence_buf.size();
                    if (n >= 24) {
                        const char last = sentence_buf.back();
                        if (last == '.' || last == '!' || last == '?' || last == '\n') {
                            const std::string clean_s = LocalLlmEngine::strip_think_and_markdown(sentence_buf);
                            sentence_buf.clear();
                            if (!clean_s.empty()) {
                                if (!spoken_acc.empty()) spoken_acc.push_back(' ');
                                spoken_acc += clean_s;
                                if (on_text_out_) on_text_out_(" " + clean_s);
                                speak_cascade_sentence(clean_s, snap);
                            }
                        }
                    }
                    return !cascade_cancel_.load(std::memory_order_acquire);
                },
                &llm_err);

            if (!sentence_buf.empty() && !cascade_cancel_.load(std::memory_order_acquire)) {
                const std::string clean_tail = LocalLlmEngine::strip_think_and_markdown(sentence_buf);
                if (!clean_tail.empty()) {
                    if (!spoken_acc.empty()) spoken_acc.push_back(' ');
                    spoken_acc += clean_tail;
                    if (on_text_out_) on_text_out_(" " + clean_tail);
                    speak_cascade_sentence(clean_tail, snap);
                }
            } else if (spoken_acc.empty() && !full_reply.empty() && !cascade_cancel_.load(std::memory_order_acquire)) {
                spoken_acc = full_reply;
                if (on_text_out_) on_text_out_(" " + full_reply);
                speak_cascade_sentence(full_reply, snap);
            }

            cascade_busy_.store(false, std::memory_order_release);
            const double ms = std::chrono::duration<double, std::milli>(
                                  std::chrono::steady_clock::now() - t0).count();
            avg_ms_.store(ms, std::memory_order_relaxed);

            if (!llm_err.empty()) {
                std::fprintf(stderr, "[PS5Buddy][Cascade] LLM error: %s\n", llm_err.c_str());
                std::fflush(stderr);
            } else if (!spoken_acc.empty()) {
                cascade_history_.push_back({"assistant", spoken_acc});
                std::printf("[PS5Buddy][Cascade] Turn done in %.0f ms: %s\n", ms, spoken_acc.c_str());
                std::fflush(stdout);
            }
        }

        unload_cascade_models();
    }

    void run_haru_mode_loop() {
        unload_cascade_models();
        auto wait_and_load_haru = [&]() -> bool {
            bool warned_missing = false;
            while (running_.load() && !mode_switch_requested_.load(std::memory_order_acquire)) {
                haru_reload_requested_.store(false, std::memory_order_relaxed);
                const std::string path = resolve_effective_path(ModelSlot::Haru);
                if (!path.empty()) {
                    if (load_model() && start_dialogue_session()) {
                        return true;
                    }
                    unload_model_and_dialogue();
                } else if (!warned_missing) {
                    warned_missing = true;
                    std::printf("[PS5Buddy][Embedded] Waiting for Haru-4B.gguf (download via Phone QR -> Modele, or copy to /data/ps5buddy/models/)\n");
                    std::fflush(stdout);
                }
                set_state(BackendState::Connecting);
                std::unique_lock<std::mutex> lock(queue_mutex_);
                queue_cv_.wait_for(lock, std::chrono::milliseconds(1500), [this]() {
                    return !running_.load() ||
                           mode_switch_requested_.load(std::memory_order_acquire) ||
                           haru_reload_requested_.load(std::memory_order_acquire);
                });
            }
            return false;
        };

        if (!wait_and_load_haru()) {
            unload_model_and_dialogue();
            return;
        }
        set_state(BackendState::Ready);

        uint64_t pushed_frames = 0;
        double sum_ms = 0.0;
        double max_ms = 0.0;

        while (running_.load() && !mode_switch_requested_.load(std::memory_order_acquire)) {
            if (haru_reload_requested_.exchange(false, std::memory_order_acq_rel)) {
                {
                    std::lock_guard<std::mutex> lock(queue_mutex_);
                    in_queue_.clear();
                }
                set_state(BackendState::Connecting);
                unload_model_and_dialogue();
                if (!wait_and_load_haru()) break;
                set_state(BackendState::Ready);
                continue;
            }

            if (low_memory_.load()) {
                unload_model_and_dialogue();
                set_state(BackendState::StandbyLowMemory);
                while (running_.load() && low_memory_.load() && !mode_switch_requested_.load(std::memory_order_acquire)) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(200));
                }
                if (!running_.load() || mode_switch_requested_.load(std::memory_order_acquire)) break;
                set_state(BackendState::Connecting);
                if (!wait_and_load_haru()) break;
                set_state(BackendState::Ready);
                continue;
            }

            if (reset_requested_.exchange(false, std::memory_order_acq_rel)) {
                {
                    std::lock_guard<std::mutex> lock(queue_mutex_);
                    in_queue_.clear();
                }
                agc_gain_ = 1.0f;
                idle_quiet_frames_.store(0, std::memory_order_relaxed);
                std::printf("[PS5Buddy][Embedded] Starting fresh Haru-4B dialogue session...\n");
                std::fflush(stdout);
                if (!start_dialogue_session()) {
                    set_state(BackendState::Disconnected);
                    break;
                }
                continue;
            }

            std::vector<float> frame;
            {
                std::unique_lock<std::mutex> lock(queue_mutex_);
                queue_cv_.wait_for(lock, std::chrono::milliseconds(50), [this]() {
                    return !running_.load() || low_memory_.load() ||
                           mode_switch_requested_.load(std::memory_order_acquire) ||
                           haru_reload_requested_.load(std::memory_order_acquire) ||
                           reset_requested_.load(std::memory_order_acquire) || !in_queue_.empty();
                });
                if (!running_.load() || low_memory_.load() ||
                    mode_switch_requested_.load(std::memory_order_acquire) ||
                    haru_reload_requested_.load(std::memory_order_acquire) ||
                    reset_requested_.load(std::memory_order_acquire)) continue;
                if (in_queue_.empty()) continue;
                frame = std::move(in_queue_.front());
                in_queue_.pop_front();
            }

            const auto t0 = std::chrono::steady_clock::now();
            const speech_status st = api_.dialogue_push(dialogue_, frame.data(), frame.size());
            const double ms = std::chrono::duration<double, std::milli>(
                                  std::chrono::steady_clock::now() - t0).count();

            if (st == kSpeechOk) {
                ++pushed_frames;
                sum_ms += ms;
                if (ms > max_ms) max_ms = ms;
                avg_ms_.store(sum_ms / static_cast<double>(pushed_frames), std::memory_order_relaxed);
                if (cfg_.verbose && (pushed_frames % 15 == 0)) {
                    std::printf("[PS5Buddy][Perf] frames=%llu | avg=%.1f ms/frame | max=%.1f ms (budget 133.3 ms)\n",
                                static_cast<unsigned long long>(pushed_frames),
                                sum_ms / static_cast<double>(pushed_frames), max_ms);
                    std::fflush(stdout);
                }
            } else if (st == kSpeechErrOutOfRange) {
                std::printf("[PS5Buddy][Embedded] Session hit max_seconds=%d; rotating fresh dialogue\n",
                            cfg_.max_seconds);
                if (!start_dialogue_session()) {
                    set_state(BackendState::Disconnected);
                    break;
                }
            } else if (st != kSpeechCancelled) {
                std::fprintf(stderr, "[PS5Buddy][Embedded] speech_dialogue_push error (%s): %s\n",
                             api_.status_name(st), api_.last_error());
                set_state(BackendState::Disconnected);
                break;
            }
        }

        if (pushed_frames > 0) {
            std::printf("[PS5Buddy][Perf] Final: %llu frames | avg=%.1f ms/frame | max=%.1f ms\n",
                        static_cast<unsigned long long>(pushed_frames),
                        sum_ms / static_cast<double>(pushed_frames), max_ms);
            std::fflush(stdout);
        }
        unload_model_and_dialogue();
    }

    void inference_loop() {
        while (running_.load()) {
            mode_switch_requested_.store(false, std::memory_order_acq_rel);
            if (cascade_mode_.load(std::memory_order_acquire)) {
                run_cascade_mode_loop();
            } else {
                run_haru_mode_loop();
            }
            if (!running_.load()) break;
            if (!mode_switch_requested_.load(std::memory_order_acquire)) {
                // Fatal error in active mode; wait briefly before exiting or switching
                break;
            }
        }
        set_state(BackendState::Disconnected);
    }

    void feed_asr_vad_frame(const std::vector<float>& f32, bool active) {
        if (active) {
            if (!asr_in_speech_) {
                asr_in_speech_ = true;
                asr_utterance_.clear();
                for (const auto& pre : asr_preroll_) {
                    asr_utterance_.insert(asr_utterance_.end(), pre.begin(), pre.end());
                }
                asr_preroll_.clear();
            }
            asr_silence_frames_ = 0;
            asr_utterance_.insert(asr_utterance_.end(), f32.begin(), f32.end());
            if (asr_utterance_.size() >= kHaruSampleRate * 10) {
                flush_asr_utterance();
            }
        } else if (asr_in_speech_) {
            asr_utterance_.insert(asr_utterance_.end(), f32.begin(), f32.end());
            if (++asr_silence_frames_ >= 5) { // ~667 ms trailing silence ends user phrase
                flush_asr_utterance();
            }
        } else {
            asr_preroll_.push_back(f32);
            while (asr_preroll_.size() > 4) {
                asr_preroll_.pop_front();
            }
        }
    }

    void flush_asr_utterance() {
        asr_in_speech_ = false;
        asr_silence_frames_ = 0;
        if (asr_utterance_.size() < kHaruFrameSamples * 3) { // Ignore tiny <400ms clicks
            asr_utterance_.clear();
            return;
        }
        {
            std::lock_guard<std::mutex> lk(asr_mutex_);
            while (asr_queue_.size() >= 3) asr_queue_.pop_front();
            asr_queue_.push_back(std::move(asr_utterance_));
        }
        asr_utterance_.clear();
        asr_cv_.notify_one();
    }

    void asr_loop() {
        // Keep companion CPU ASR at lower thread count & priority so it never starves Haru-4B Vulkan frames
#if defined(_WIN32)
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#endif
        const std::string dev = cfg_.asr_device.empty() ? "cpu" : cfg_.asr_device;
        bool logged_missing = false;

        auto try_load_asr = [&]() -> bool {
            asr_reload_requested_.store(false, std::memory_order_relaxed);
            const std::string path = resolve_effective_path(ModelSlot::Asr);
            if (path.empty()) {
                if (!logged_missing) {
                    logged_missing = true;
                    std::printf("[PS5Buddy][ASR] Companion Qwen3-ASR-0.6B.gguf not present yet (optional; install via Phone QR -> Modele).\n");
                    std::fflush(stdout);
                }
                return false;
            }

            if (asr_model_) {
                asr_ready_.store(false);
                api_.model_free(asr_model_);
                asr_model_ = nullptr;
                if (model_mgr_) model_mgr_->set_loaded_state(ModelSlot::Asr, false);
            }

            speech_load_params* params = nullptr;
            if (api_.load_params_new(&params) != kSpeechOk) return false;
            (void)api_.load_params_set_device(params, dev.c_str());
            if (api_.load_params_set_threads) {
                (void)api_.load_params_set_threads(params, 4);
            }
            (void)api_.load_params_set_warmup(params, 0);

            std::printf("[PS5Buddy][ASR] Loading companion '%s' on %s for live user transcription...\n",
                        path.c_str(), dev.c_str());
            std::fflush(stdout);

            const auto t0 = std::chrono::steady_clock::now();
            const speech_status st = api_.model_load(path.c_str(), params, &asr_model_);
            api_.load_params_free(params);
            if (st != kSpeechOk || !asr_model_) {
                std::fprintf(stderr, "[PS5Buddy][ASR] Companion ASR load failed (%s): %s\n",
                             api_.status_name(st), api_.last_error());
                asr_model_ = nullptr;
                if (model_mgr_) model_mgr_->set_loaded_state(ModelSlot::Asr, false);
                return false;
            }
            const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                                std::chrono::steady_clock::now() - t0).count();
            std::printf("[PS5Buddy][ASR] Companion ASR ready on %s in %.2f s!\n",
                        dev.c_str(), static_cast<double>(ms) / 1000.0);
            std::fflush(stdout);
            if (model_mgr_) model_mgr_->set_loaded_state(ModelSlot::Asr, true, path);
            asr_ready_.store(true);
            return true;
        };

        // Wait briefly so Haru-4B finishes its Vulkan load first without I/O contention (skip in Cascade mode)
        for (int i = 0; i < 120 && running_.load() && !cascade_mode_.load(std::memory_order_acquire) &&
                        state_.load() != BackendState::Ready; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        if (!running_.load()) return;

        (void)try_load_asr();

        while (running_.load()) {
            if (!asr_model_ || asr_reload_requested_.load(std::memory_order_acquire)) {
                if (asr_reload_requested_.load(std::memory_order_acquire) || !asr_model_) {
                    if (try_load_asr()) continue;
                }
                std::unique_lock<std::mutex> lk(asr_mutex_);
                asr_cv_.wait_for(lk, std::chrono::milliseconds(2000), [this]() {
                    return !running_.load() || asr_reload_requested_.load(std::memory_order_acquire);
                });
                continue;
            }

            std::vector<float> utt;
            {
                std::unique_lock<std::mutex> lk(asr_mutex_);
                asr_cv_.wait_for(lk, std::chrono::milliseconds(100), [this]() {
                    return !running_.load() || asr_reload_requested_.load(std::memory_order_acquire) || !asr_queue_.empty();
                });
                if (!running_.load()) break;
                if (asr_reload_requested_.load(std::memory_order_acquire)) continue;
                if (asr_queue_.empty()) continue;
                utt = std::move(asr_queue_.front());
                asr_queue_.pop_front();
            }

            speech_request* req = nullptr;
            if (api_.request_new(asr_model_, &req) != kSpeechOk || !req) continue;
            if (api_.request_set_audio(req, utt.data(), utt.size(), static_cast<int>(kHaruSampleRate)) == kSpeechOk) {
                std::string asr_lang;
                {
                    std::lock_guard<std::mutex> lk(path_mutex_);
                    asr_lang = cfg_.language;
                }
                if (!asr_lang.empty() && asr_lang != "auto") {
                    (void)api_.request_set_string(req, kOptLanguage, asr_lang.c_str());
                }
                if (api_.transcribe(req) == kSpeechOk) {
                    const speech_result* res = api_.request_result(req);
                    const char* txt = res ? api_.result_text(res) : nullptr;
                    if (txt && *txt) {
                        std::string clean(txt);
                        while (!clean.empty() && (clean.front() == ' ' || clean.front() == '\n' || clean.front() == '\r')) {
                            clean.erase(clean.begin());
                        }
                        while (!clean.empty() && (clean.back() == ' ' || clean.back() == '\n' || clean.back() == '\r')) {
                            clean.pop_back();
                        }
                        if (!clean.empty()) {
                            if (on_text_out_) {
                                on_text_out_(std::string("\x01YOU\x01") + clean);
                            }
                            if (cascade_mode_.load(std::memory_order_acquire)) {
                                {
                                    std::lock_guard<std::mutex> qlk(queue_mutex_);
                                    while (cascade_text_queue_.size() >= 2) {
                                        cascade_text_queue_.pop_front();
                                    }
                                    cascade_text_queue_.push_back(clean);
                                }
                                queue_cv_.notify_one();
                            }
                        }
                    }
                }
            }
            api_.request_free(req);
        }

        asr_ready_.store(false);
        if (asr_model_) {
            api_.model_free(asr_model_);
            asr_model_ = nullptr;
        }
        if (model_mgr_) {
            model_mgr_->set_loaded_state(ModelSlot::Asr, false);
        }
    }

    DaemonConfig cfg_;
    SpeechApi api_;
    ModelManager* model_mgr_ = nullptr;
    std::mutex path_mutex_;
    std::string chosen_device_ = "auto";
    speech_model* model_ = nullptr;
    speech_dialogue* dialogue_ = nullptr;
    speech_model* asr_model_ = nullptr;
    speech_model* speech_tts_model_ = nullptr;
    LocalLlmEngine llm_engine_;
    LocalPiperTtsEngine piper_tts_;
    std::string loaded_tts_path_;
    std::vector<LlmChatTurn> cascade_history_;
    std::deque<std::string> cascade_text_queue_;

    AudioOutputCallback on_audio_out_;
    TextTranscriptCallback on_text_out_;
    StateChangeCallback on_state_change_;

    std::atomic<bool> running_{false};
    std::atomic<bool> low_memory_{false};
    std::atomic<bool> reset_requested_{false};
    std::atomic<bool> haru_reload_requested_{false};
    std::atomic<bool> asr_reload_requested_{false};
    std::atomic<bool> llm_reload_requested_{false};
    std::atomic<bool> tts_reload_requested_{false};
    std::atomic<bool> cascade_mode_{false};
    std::atomic<bool> mode_switch_requested_{false};
    std::atomic<bool> cascade_cancel_{false};
    std::atomic<bool> cascade_busy_{false};
    std::atomic<bool> asr_ready_{false};
    std::atomic<uint64_t> idle_quiet_frames_{0};
    std::atomic<BackendState> state_{BackendState::Disconnected};
    std::atomic<double> avg_ms_{0.0};
    std::atomic<float> mic_agc_max_gain_{2.5f};
    std::atomic<int> idle_reset_seconds_{0};
    std::atomic<float> vad_energy_threshold_{0.015f};
    std::atomic<bool> voice_dirty_{false};
    uint64_t last_voice_revision_ = 0;
    uint64_t voice_counter_ = 0;
    std::string loaded_voice_path_;
    std::string loaded_voice_name_;
    float agc_gain_ = 1.0f;
    uint32_t dither_rng_ = 0x9E3779B9u;

    std::mutex queue_mutex_;
    std::condition_variable queue_cv_;
    std::deque<std::vector<float>> in_queue_;
    std::vector<int16_t> pcm_out_scratch_;
    std::thread worker_;

    // Companion ASR utterance capture & worker
    std::deque<std::vector<float>> asr_preroll_;
    std::vector<float> asr_utterance_;
    bool asr_in_speech_ = false;
    int asr_silence_frames_ = 0;
    std::mutex asr_mutex_;
    std::condition_variable asr_cv_;
    std::deque<std::vector<float>> asr_queue_;
    std::thread asr_worker_;
};

} // namespace

std::unique_ptr<IDialogueBackend> create_embedded_speech_backend(const DaemonConfig& cfg) {
    return std::make_unique<EmbeddedSpeechBackend>(cfg);
}

} // namespace ps5buddy
