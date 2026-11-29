#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace ps5buddy {

struct LlmChatTurn {
    std::string role;    // "user" or "assistant"
    std::string content;
};

// In-process local GGUF LLM inference engine backed by dynamically loaded llama.dll (Vulkan + CPU).
// Designed for PS5 prospero-win RADV Vulkan (patches ggml-vulkan.dll via vk_shim before init)
// and native Windows x64, with zero compile-time dependency on llama.dll.
class LocalLlmEngine {
public:
    LocalLlmEngine();
    ~LocalLlmEngine();

    LocalLlmEngine(const LocalLlmEngine&) = delete;
    LocalLlmEngine& operator=(const LocalLlmEngine&) = delete;

    // Loads llama.dll + ggml backends (once per process) and loads the requested GGUF model.
    // `n_gpu_layers < 0` offloads all layers to Vulkan GPU when available.
    bool load(const std::string& gguf_path,
              int n_gpu_layers = -1,
              int n_ctx = 4096,
              std::string* error_out = nullptr);

    void unload();
    bool is_loaded() const noexcept;
    std::string loaded_path() const;
    bool runtime_available() const;

    // Generates a single assistant reply from `system_prompt` + `history`.
    // Streams clean token pieces (outside <think>...</think>) to `on_piece`.
    // Returning false from `on_piece` (or setting `cancel_flag`) aborts generation cleanly.
    std::string generate_reply(const std::string& system_prompt,
                               const std::vector<LlmChatTurn>& history,
                               double temperature,
                               int top_k,
                               double top_p,
                               int max_tokens,
                               int64_t seed,
                               const std::atomic<bool>* cancel_flag,
                               std::function<bool(const std::string& piece)> on_piece,
                               std::string* error_out = nullptr);

    // Pure helpers (unit-tested directly)
    static std::string strip_think_and_markdown(const std::string& text);
    static std::string format_chatml_fallback(const std::string& system_prompt,
                                              const std::vector<LlmChatTurn>& history);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace ps5buddy
