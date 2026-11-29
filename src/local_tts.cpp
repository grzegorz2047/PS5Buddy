#include "ps5buddy/local_tts.hpp"
#include "ps5buddy/config.hpp"
#include "ps5buddy/resampler.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <mutex>

#if defined(_WIN32)
#include <windows.h>
#endif

namespace ps5buddy {

namespace {

// Exact sherpa-onnx v1.13.8 C ABI structs (verified against k2-fsa/sherpa-onnx@v1.13.8 c-api.h)
struct SherpaOnnxOfflineTtsVitsModelConfig {
    const char* model;
    const char* lexicon;
    const char* tokens;
    const char* data_dir;
    float noise_scale;
    float noise_scale_w;
    float length_scale;
    const char* dict_dir;
};

struct SherpaOnnxOfflineTtsMatchaModelConfig {
    const char* acoustic_model;
    const char* vocoder;
    const char* lexicon;
    const char* tokens;
    const char* data_dir;
    float noise_scale;
    float length_scale;
    const char* dict_dir;
};

struct SherpaOnnxOfflineTtsKokoroModelConfig {
    const char* model;
    const char* voices;
    const char* tokens;
    const char* data_dir;
    float length_scale;
    const char* dict_dir;
    const char* lexicon;
    const char* lang;
};

struct SherpaOnnxOfflineTtsKittenModelConfig {
    const char* model;
    const char* voices;
    const char* tokens;
    const char* data_dir;
    float length_scale;
};

struct SherpaOnnxOfflineTtsZipvoiceModelConfig {
    const char* tokens;
    const char* encoder;
    const char* decoder;
    const char* vocoder;
    const char* data_dir;
    const char* lexicon;
    float feat_scale;
    float t_shift;
    float target_rms;
    float guidance_scale;
};

struct SherpaOnnxOfflineTtsPocketModelConfig {
    const char* lm_flow;
    const char* lm_main;
    const char* encoder;
    const char* decoder;
    const char* text_conditioner;
    const char* vocab_json;
    const char* token_scores_json;
    int32_t voice_embedding_cache_capacity;
};

struct SherpaOnnxOfflineTtsSupertonicModelConfig {
    const char* duration_predictor;
    const char* text_encoder;
    const char* vector_estimator;
    const char* vocoder;
    const char* tts_json;
    const char* unicode_indexer;
    const char* voice_style;
};

struct SherpaOnnxOfflineTtsModelConfig {
    SherpaOnnxOfflineTtsVitsModelConfig vits;
    int32_t num_threads;
    int32_t debug;
    const char* provider;
    SherpaOnnxOfflineTtsMatchaModelConfig matcha;
    SherpaOnnxOfflineTtsKokoroModelConfig kokoro;
    SherpaOnnxOfflineTtsKittenModelConfig kitten;
    SherpaOnnxOfflineTtsZipvoiceModelConfig zipvoice;
    SherpaOnnxOfflineTtsPocketModelConfig pocket;
    SherpaOnnxOfflineTtsSupertonicModelConfig supertonic;
};

struct SherpaOnnxOfflineTtsConfig {
    SherpaOnnxOfflineTtsModelConfig model;
    const char* rule_fsts;
    int32_t max_num_sentences;
    const char* rule_fars;
    float silence_scale;
};

struct SherpaOnnxGeneratedAudio {
    const float* samples;
    int32_t n;
    int32_t sample_rate;
};

struct SherpaOnnxOfflineTts;

struct SherpaDynApi {
    void* h_ort = nullptr;
    void* h_sherpa = nullptr;
    bool loaded = false;

    const char* (*get_version)(void) = nullptr;
    const SherpaOnnxOfflineTts* (*create_tts)(const SherpaOnnxOfflineTtsConfig*) = nullptr;
    void (*destroy_tts)(const SherpaOnnxOfflineTts*) = nullptr;
    int32_t (*sample_rate)(const SherpaOnnxOfflineTts*) = nullptr;
    const SherpaOnnxGeneratedAudio* (*generate)(const SherpaOnnxOfflineTts*, const char*, int32_t, float) = nullptr;
    void (*destroy_audio)(const SherpaOnnxGeneratedAudio*) = nullptr;

    static std::string exe_dir() {
#if defined(_WIN32)
        char buf[MAX_PATH] = {};
        DWORD n = GetModuleFileNameA(nullptr, buf, MAX_PATH);
        if (n > 0 && n < MAX_PATH) {
            std::string s(buf, n);
            const size_t sep = s.find_last_of("\\/");
            if (sep != std::string::npos) return s.substr(0, sep);
        }
#endif
        return ".";
    }

    bool ensure_loaded(std::string* err) {
        if (loaded) return true;
#if !defined(_WIN32)
        if (err) *err = "Local sherpa-onnx Piper TTS is only supported on Windows / PS5 Wine";
        return false;
#else
        const std::string dir = exe_dir();
        auto load_dll = [&](const std::string& name) -> HMODULE {
            const std::string full = dir + "\\" + name;
            HMODULE h = LoadLibraryExA(full.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
            if (!h) h = LoadLibraryA(name.c_str());
            return h;
        };

        h_ort = load_dll("onnxruntime.dll");
        HMODULE hs = load_dll("sherpa-onnx-c-api.dll");
        if (!hs) {
            if (err) *err = "sherpa-onnx-c-api.dll not found next to ps5buddy.exe";
            return false;
        }
        h_sherpa = hs;

        auto sym = [&](const char* name) -> void* {
            return reinterpret_cast<void*>(GetProcAddress(hs, name));
        };
        get_version = reinterpret_cast<decltype(get_version)>(sym("SherpaOnnxGetVersionStr"));
        create_tts = reinterpret_cast<decltype(create_tts)>(sym("SherpaOnnxCreateOfflineTts"));
        destroy_tts = reinterpret_cast<decltype(destroy_tts)>(sym("SherpaOnnxDestroyOfflineTts"));
        sample_rate = reinterpret_cast<decltype(sample_rate)>(sym("SherpaOnnxOfflineTtsSampleRate"));
        generate = reinterpret_cast<decltype(generate)>(sym("SherpaOnnxOfflineTtsGenerate"));
        destroy_audio = reinterpret_cast<decltype(destroy_audio)>(sym("SherpaOnnxDestroyOfflineTtsGeneratedAudio"));

        if (!create_tts || !destroy_tts || !generate || !destroy_audio) {
            if (err) *err = "sherpa-onnx-c-api.dll is missing OfflineTts symbols";
            return false;
        }
        std::printf("[PS5Buddy][PiperTTS] Loaded sherpa-onnx-c-api.dll (v%s)\n",
                    get_version ? get_version() : "unknown");
        std::fflush(stdout);
        loaded = true;
        return true;
#endif
    }
};

std::mutex g_sherpa_mutex;
SherpaDynApi g_sherpa;

std::string trim_s(std::string s) {
    while (!s.empty() && static_cast<unsigned char>(s.front()) <= ' ') s.erase(s.begin());
    while (!s.empty() && static_cast<unsigned char>(s.back()) <= ' ') s.pop_back();
    return s;
}

} // namespace

struct LocalPiperTtsEngine::Impl {
    std::mutex mutex;
    const SherpaOnnxOfflineTts* tts = nullptr;
    std::string path;
    int32_t rate = 22050;
};

LocalPiperTtsEngine::LocalPiperTtsEngine() : impl_(std::make_unique<Impl>()) {}

LocalPiperTtsEngine::~LocalPiperTtsEngine() {
    unload();
}

bool LocalPiperTtsEngine::runtime_available() const {
#if defined(_WIN32)
    std::lock_guard<std::mutex> lk(g_sherpa_mutex);
    if (g_sherpa.loaded) return true;
    const std::string p = SherpaDynApi::exe_dir() + "\\sherpa-onnx-c-api.dll";
    std::error_code ec;
    return std::filesystem::exists(p, ec);
#else
    return false;
#endif
}

std::string LocalPiperTtsEngine::resolve_tokens_path(const std::string& onnx_path) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path p(onnx_path);
    const fs::path dir = p.parent_path();
    const std::string stem = p.stem().string();
    for (const fs::path& cand : {
             dir / (stem + ".tokens.txt"),
             fs::path(onnx_path + ".tokens.txt"),
             dir / "tokens.txt",
         }) {
        if (fs::is_regular_file(cand, ec)) {
            return cand.string();
        }
    }
    return {};
}

std::string LocalPiperTtsEngine::resolve_espeak_data_dir(const std::string& onnx_path) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path p(onnx_path);
    const fs::path dir = p.parent_path();
    const fs::path exe_d(SherpaDynApi::exe_dir());
    for (const fs::path& cand : {
             dir / "espeak-ng-data",
             exe_d / "espeak-ng-data",
             fs::path("C:\\PS5Buddy\\espeak-ng-data"),
             fs::path("Z:\\data\\ps5buddy\\models\\espeak-ng-data"),
             fs::path("/data/ps5buddy/models/espeak-ng-data"),
         }) {
        if (fs::is_directory(cand, ec)) {
            return cand.string();
        }
    }
    return {};
}

bool LocalPiperTtsEngine::load(const std::string& onnx_path, std::string* error_out) {
    std::lock_guard<std::mutex> lk(impl_->mutex);
    if (onnx_path.empty()) {
        if (error_out) *error_out = "Empty Piper .onnx path";
        return false;
    }

    {
        std::lock_guard<std::mutex> api_lk(g_sherpa_mutex);
        if (!g_sherpa.ensure_loaded(error_out)) {
            return false;
        }
    }

    if (impl_->tts) {
        g_sherpa.destroy_tts(impl_->tts);
        impl_->tts = nullptr;
    }
    impl_->path.clear();

    const std::string tokens = resolve_tokens_path(onnx_path);
    const std::string data_dir = resolve_espeak_data_dir(onnx_path);
    if (tokens.empty()) {
        if (error_out) *error_out = "Missing sibling tokens.txt for Piper voice: " + onnx_path;
        return false;
    }
    if (data_dir.empty()) {
        if (error_out) *error_out = "Missing espeak-ng-data directory next to ps5buddy.exe or model";
        return false;
    }

    SherpaOnnxOfflineTtsConfig cfg{};
    std::memset(&cfg, 0, sizeof(cfg));
    cfg.model.vits.model = onnx_path.c_str();
    cfg.model.vits.lexicon = "";
    cfg.model.vits.tokens = tokens.c_str();
    cfg.model.vits.data_dir = data_dir.c_str();
    cfg.model.vits.noise_scale = 0.667f;
    cfg.model.vits.noise_scale_w = 0.8f;
    cfg.model.vits.length_scale = 1.0f;
    cfg.model.vits.dict_dir = "";
    cfg.model.num_threads = 4;
    cfg.model.debug = 0;
    cfg.model.provider = "cpu";
    cfg.rule_fsts = "";
    cfg.max_num_sentences = 2;
    cfg.rule_fars = "";
    cfg.silence_scale = 0.2f;

    std::printf("[PS5Buddy][PiperTTS] Loading '%s' (tokens=%s, espeak=%s) ...\n",
                onnx_path.c_str(), tokens.c_str(), data_dir.c_str());
    std::fflush(stdout);

    const auto t0 = std::chrono::steady_clock::now();
    const SherpaOnnxOfflineTts* engine = g_sherpa.create_tts(&cfg);
    if (!engine) {
        if (error_out) *error_out = "SherpaOnnxCreateOfflineTts failed for: " + onnx_path;
        return false;
    }

    impl_->tts = engine;
    impl_->path = onnx_path;
    impl_->rate = g_sherpa.sample_rate ? g_sherpa.sample_rate(engine) : 22050;
    if (impl_->rate <= 0) impl_->rate = 22050;

    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now() - t0).count();
    std::printf("[PS5Buddy][PiperTTS] Ready in %.2f s (sample_rate=%d Hz)\n",
                static_cast<double>(ms) / 1000.0, impl_->rate);
    std::fflush(stdout);
    return true;
}

void LocalPiperTtsEngine::unload() {
    std::lock_guard<std::mutex> lk(impl_->mutex);
    if (impl_->tts && g_sherpa.destroy_tts) {
        g_sherpa.destroy_tts(impl_->tts);
    }
    impl_->tts = nullptr;
    impl_->path.clear();
}

bool LocalPiperTtsEngine::is_loaded() const noexcept {
    std::lock_guard<std::mutex> lk(impl_->mutex);
    return impl_->tts != nullptr;
}

std::string LocalPiperTtsEngine::loaded_path() const {
    std::lock_guard<std::mutex> lk(impl_->mutex);
    return impl_->path;
}

std::vector<std::string> LocalPiperTtsEngine::split_into_sentences(const std::string& text) {
    std::vector<std::string> out;
    std::string cur;
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        cur.push_back(c);
        const bool is_end = (c == '.' || c == '!' || c == '?');
        const bool next_ws = (i + 1 == text.size()) || (text[i + 1] == ' ' || text[i + 1] == '\n');
        if (is_end && next_ws && cur.size() >= 12) {
            std::string trimmed = trim_s(cur);
            if (!trimmed.empty()) out.push_back(std::move(trimmed));
            cur.clear();
        }
    }
    std::string tail = trim_s(cur);
    if (!tail.empty()) out.push_back(std::move(tail));
    return out;
}

bool LocalPiperTtsEngine::synthesize(const std::string& text,
                                     float speed,
                                     const std::atomic<bool>* cancel_flag,
                                     const std::function<void(const int16_t*, size_t)>& on_pcm24k,
                                     std::string* error_out) {
    std::lock_guard<std::mutex> lk(impl_->mutex);
    if (!impl_->tts || !g_sherpa.generate || !g_sherpa.destroy_audio) {
        if (error_out) *error_out = "Piper TTS not loaded";
        return false;
    }
    const std::string clean = trim_s(text);
    if (clean.empty()) return true;
    if (cancel_flag && cancel_flag->load(std::memory_order_relaxed)) return false;

    const float clamped_speed = std::clamp(speed, 0.70f, 1.40f);
    const SherpaOnnxGeneratedAudio* audio = g_sherpa.generate(impl_->tts, clean.c_str(), 0, clamped_speed);
    if (!audio || !audio->samples || audio->n <= 0) {
        if (audio) g_sherpa.destroy_audio(audio);
        if (error_out) *error_out = "SherpaOnnxOfflineTtsGenerate returned empty audio";
        return false;
    }

    const uint32_t src_rate = static_cast<uint32_t>(audio->sample_rate > 0 ? audio->sample_rate : impl_->rate);
    std::vector<int16_t> pcm_src(static_cast<size_t>(audio->n));
    for (int32_t i = 0; i < audio->n; ++i) {
        const float s = std::clamp(audio->samples[i], -1.0f, 1.0f);
        pcm_src[static_cast<size_t>(i)] = static_cast<int16_t>(std::lrintf(s * 32767.0f));
    }
    g_sherpa.destroy_audio(audio);

    std::vector<int16_t> pcm24;
    if (src_rate == kHaruSampleRate) {
        pcm24 = std::move(pcm_src);
    } else {
        AudioResampler rs(src_rate, 1, kHaruSampleRate, 1);
        pcm24.resize(static_cast<size_t>(
                         static_cast<uint64_t>(pcm_src.size()) * kHaruSampleRate / src_rate) + 64);
        const size_t out_n = rs.process(pcm_src.data(), pcm_src.size(), pcm24.data(), pcm24.size());
        pcm24.resize(out_n);
    }

    // Stream in 24 kHz 133.3 ms frames (3200 samples) so barge-in can cancel cleanly mid-utterance
    size_t off = 0;
    while (off < pcm24.size()) {
        if (cancel_flag && cancel_flag->load(std::memory_order_relaxed)) {
            return false;
        }
        const size_t n = std::min<size_t>(kHaruFrameSamples, pcm24.size() - off);
        if (on_pcm24k) {
            on_pcm24k(pcm24.data() + off, n);
        }
        off += n;
    }
    return true;
}

} // namespace ps5buddy
