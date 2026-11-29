#pragma once

#include "ps5buddy/config.hpp"

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace ps5buddy {

enum class ModelSlot {
    Haru, // Main full-duplex voice model (Haru-4B GGUF)
    Asr,  // Speech recognition (Qwen3-ASR 0.6B/1.7B or Parakeet-TDT-v3 GGUF)
    Llm,  // Local Cascade LLM (Bielik / Qwen3 / Gemma 3 GGUF via llama.dll)
    Tts,  // Local Cascade TTS (Piper .onnx via sherpa-onnx OR Qwen3-TTS .gguf via speech.dll)
};

struct ModelSlotStatus {
    std::string slot_id;          // "haru" or "asr"
    std::string display_name;     // "Haru-4B" or "Qwen3-ASR-0.6B"
    bool installed = false;
    bool loaded = false;
    std::string active_path;
    std::string custom_path;
    double size_mb = 0.0;

    bool downloading = false;
    uint64_t download_bytes = 0;
    uint64_t download_total = 0;
    double download_pct = 0.0;
    double speed_mbps = 0.0;
    std::string download_source;
    std::string last_error;
};

struct DiscoveredGguf {
    std::string path;
    std::string ps5_path;     // Human-readable /data/... or Windows path
    std::string filename;
    double size_mb = 0.0;
    std::string guessed_slot; // "haru", "asr", or "other"
};

struct LanguageOption {
    std::string code;  // "auto", "en", "de", "es", "fr", "ja", "ko", "pt", "ru", "zh"
    std::string label; // Friendly display label
};

// Manages both Haru-4B and Qwen3-ASR-0.6B models on standalone PS5 (PPSA83602) and PC:
//  - Auto-discovers GGUF models across C:\PS5Buddy, /data/ps5buddy/models, /mnt/ext1, /mnt/usb0, /data/prospero-win
//  - Persists user-specified custom paths & active language in models.cfg
//  - Streams GGUF downloads directly onto console over HTTPS (via dynamic OpenSSL 3), HTTP, or Passive FTP
class ModelManager {
public:
    using ReloadCallback = std::function<void(ModelSlot slot, const std::string& resolved_path)>;
    using LanguageCallback = std::function<void(const std::string& lang_code)>;
    using TuningCallback = std::function<void(const ModelTuningConfig& tuning)>;

    explicit ModelManager(std::string storage_dir = {}, std::string default_language = "en");
    ModelManager(std::string storage_dir, const ModelTuningConfig& default_tuning);
    ~ModelManager();

    ModelManager(const ModelManager&) = delete;
    ModelManager& operator=(const ModelManager&) = delete;

    void set_reload_callback(ReloadCallback cb);
    void set_language_callback(LanguageCallback cb);
    void set_tuning_callback(TuningCallback cb);
    void set_loaded_state(ModelSlot slot, bool loaded, const std::string& active_path = {});

    std::string language() const;
    std::string console_language() const;
    bool set_language(const std::string& lang_code, std::string& message_out);
    static const std::vector<LanguageOption>& supported_languages();
    static bool is_supported_language(const std::string& lang_code);

    // Live model tuning (persisted in models.cfg, applied immediately to Haru-4B & VAD/AGC)
    ModelTuningConfig tuning() const;
    bool set_tuning(const ModelTuningConfig& next, std::string& message_out);
    bool apply_tuning_preset(const std::string& preset_id, std::string& message_out);
    bool set_voice_path(const std::string& path_or_empty, std::string& message_out);
    bool save_voice_reference_wav(const uint8_t* wav_data, size_t len, std::string& message_out);
    bool clear_voice_reference(std::string& message_out);
    std::string tuning_json() const;
    static ModelTuningConfig sanitize_tuning(ModelTuningConfig t);
    static bool is_valid_voice_file(const std::string& path, uint64_t* out_size = nullptr);

    // Resolves best available GGUF path for `slot` (custom config -> explicit CLI path -> auto-discovery).
    std::string resolve_model_path(ModelSlot slot, const std::string& configured_path = "auto") const;

    // Points `slot` to an existing local/PS5 path (accepts /data/..., /mnt/ext1/..., /mnt/usb0/..., or C:\...)
    // OR starts an async download if `path_or_url` starts with https://, http://, or ftp://.
    bool set_path_or_url(ModelSlot slot, const std::string& path_or_url, std::string& message_out);

    // Starts an official HuggingFace preset download ("q8_0", "q6_k", "q4_k") or custom URL directly onto PS5.
    bool start_preset_download(ModelSlot slot, const std::string& quant, std::string& message_out);
    bool start_url_download(ModelSlot slot, const std::string& url, std::string& message_out);
    void cancel_download(ModelSlot slot);

    ModelSlotStatus status(ModelSlot slot) const;
    std::string status_json() const;
    std::vector<DiscoveredGguf> scan_gguf_files() const;
    std::string scan_json() const;

    // Pure helpers (also unit-tested directly)
    static std::string translate_ps5_path(const std::string& input);
    static bool is_valid_gguf_file(const std::string& path, uint64_t* out_size = nullptr);
    static bool is_valid_model_file(ModelSlot slot, const std::string& path, uint64_t* out_size = nullptr);
    static std::string preset_url(ModelSlot slot, const std::string& quant);
    static std::string default_filename(ModelSlot slot);
    static bool parse_slot(const std::string& slot_str, ModelSlot& out);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace ps5buddy
