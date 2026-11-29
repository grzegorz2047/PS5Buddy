#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace ps5buddy {

// In-process local Piper VITS ONNX Text-to-Speech engine backed by dynamically loaded
// sherpa-onnx-c-api.dll (v1.13.8 with built-in espeak-ng phonemization for Polish, English, etc.).
// Runs purely on CPU (~80 ms latency, 0 MB GPU VRAM) and outputs 24 kHz mono PCM16 frames.
class LocalPiperTtsEngine {
public:
    LocalPiperTtsEngine();
    ~LocalPiperTtsEngine();

    LocalPiperTtsEngine(const LocalPiperTtsEngine&) = delete;
    LocalPiperTtsEngine& operator=(const LocalPiperTtsEngine&) = delete;

    // Loads a Piper VITS .onnx voice model (auto-resolves sibling tokens.txt and espeak-ng-data).
    bool load(const std::string& onnx_path, std::string* error_out = nullptr);
    void unload();
    bool is_loaded() const noexcept;
    std::string loaded_path() const;
    bool runtime_available() const;

    // Synthesizes `text` into 24 kHz mono PCM16 audio and streams it in chunks to `on_pcm24k`.
    bool synthesize(const std::string& text,
                    float speed,
                    const std::atomic<bool>* cancel_flag,
                    const std::function<void(const int16_t*, size_t)>& on_pcm24k,
                    std::string* error_out = nullptr);

    // Pure helpers (unit-tested directly)
    static std::string resolve_tokens_path(const std::string& onnx_path);
    static std::string resolve_espeak_data_dir(const std::string& onnx_path);
    static std::vector<std::string> split_into_sentences(const std::string& text);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace ps5buddy
