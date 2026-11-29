#include "ps5buddy/local_llm.hpp"
#include "ps5buddy/vk_shim.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <mutex>

#if defined(_WIN32)
#include <windows.h>
#endif

namespace ps5buddy {

namespace {

// Exact llama.cpp b12847 C ABI definitions (verified against ggml-org/llama.cpp@b12847 include/llama.h)
using llama_token = int32_t;
using llama_pos = int32_t;
using llama_seq_id = int32_t;

struct llama_model;
struct llama_context;
struct llama_vocab;
struct llama_sampler;
struct llama_memory_i;
using llama_memory_t = llama_memory_i*;

struct llama_batch {
    int32_t n_tokens;
    llama_token* token;
    float* embd;
    llama_pos* pos;
    int32_t* n_seq_id;
    llama_seq_id** seq_id;
    int8_t* logits;
};

struct llama_model_params {
    void** devices;
    const void* tensor_buft_overrides;
    int32_t n_gpu_layers;
    int32_t split_mode;
    int32_t load_mode;
    int32_t lazy_mode;
    int32_t main_gpu;
    const float* tensor_split;
    bool (*progress_callback)(float, void*);
    void* progress_callback_user_data;
    const void* kv_overrides;
    bool vocab_only;
    bool check_tensors;
    bool use_extra_bufts;
    bool no_host;
    bool no_alloc;
    bool load_mtp;
};

struct llama_context_params {
    uint32_t n_ctx;
    uint32_t n_batch;
    uint32_t n_ubatch;
    uint32_t n_seq_max;
    uint32_t n_rs_seq;
    uint32_t n_outputs_max;
    uint32_t n_outputs_max_per_seq;
    int32_t n_threads;
    int32_t n_threads_batch;

    int32_t ctx_type;
    int32_t rope_scaling_type;
    int32_t pooling_type;
    int32_t attention_type;
    int32_t flash_attn_type;

    float rope_freq_base;
    float rope_freq_scale;
    float yarn_ext_factor;
    float yarn_attn_factor;
    float yarn_beta_fast;
    float yarn_beta_slow;
    uint32_t yarn_orig_ctx;

    void* cb_eval;
    void* cb_eval_user_data;

    int32_t type_k;
    int32_t type_v;

    size_t moe_cache_size;
    float moe_cache_cpu_share;

    void* abort_callback;
    void* abort_callback_data;

    bool embeddings;
    bool offload_kqv;
    bool no_perf;
    bool op_offload;
    bool swa_full;
    bool kv_unified;

    void* samplers;
    size_t n_samplers;
    void* ctx_other;
};

struct llama_sampler_chain_params {
    bool no_perf;
};

struct llama_chat_message {
    const char* role;
    const char* content;
};

struct LlamaDynApi {
    void* h_ggml_base = nullptr;
    void* h_ggml = nullptr;
    void* h_ggml_vk = nullptr;
    void* h_llama = nullptr;
    bool initialized = false;

    void (*ggml_backend_load_all_from_path)(const char*) = nullptr;
    void (*ggml_backend_load_all)(void) = nullptr;
    void* (*ggml_backend_load)(const char*) = nullptr;

    void (*backend_init)(void) = nullptr;
    const char* (*version)(void) = nullptr;
    llama_model_params (*model_default_params)(void) = nullptr;
    llama_context_params (*context_default_params)(void) = nullptr;
    llama_sampler_chain_params (*sampler_chain_default_params)(void) = nullptr;

    llama_model* (*model_load_from_file)(const char*, llama_model_params) = nullptr;
    void (*model_free)(llama_model*) = nullptr;
    llama_context* (*init_from_model)(llama_model*, llama_context_params) = nullptr;
    void (*free_ctx)(llama_context*) = nullptr;
    const llama_vocab* (*model_get_vocab)(const llama_model*) = nullptr;
    const char* (*model_chat_template)(const llama_model*, const char*) = nullptr;
    llama_memory_t (*get_memory)(const llama_context*) = nullptr;
    void (*memory_clear)(llama_memory_t, bool) = nullptr;

    llama_batch (*batch_get_one)(llama_token*, int32_t) = nullptr;
    int32_t (*decode)(llama_context*, llama_batch) = nullptr;
    bool (*vocab_is_eog)(const llama_vocab*, llama_token) = nullptr;
    int32_t (*tokenize)(const llama_vocab*, const char*, int32_t, llama_token*, int32_t, bool, bool) = nullptr;
    int32_t (*token_to_piece)(const llama_vocab*, llama_token, char*, int32_t, int32_t, bool) = nullptr;
    int32_t (*chat_apply_template)(const char*, const llama_chat_message*, size_t, bool, char*, int32_t) = nullptr;

    llama_sampler* (*sampler_chain_init)(llama_sampler_chain_params) = nullptr;
    void (*sampler_chain_add)(llama_sampler*, llama_sampler*) = nullptr;
    llama_sampler* (*sampler_init_top_k)(int32_t) = nullptr;
    llama_sampler* (*sampler_init_top_p)(float, size_t) = nullptr;
    llama_sampler* (*sampler_init_temp)(float) = nullptr;
    llama_sampler* (*sampler_init_dist)(uint32_t) = nullptr;
    llama_sampler* (*sampler_init_penalties)(int32_t, float, float, float) = nullptr;
    llama_token (*sampler_sample)(llama_sampler*, llama_context*, int32_t) = nullptr;
    void (*sampler_free)(llama_sampler*) = nullptr;

    std::string exe_dir() const {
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
        if (initialized) return true;
#if !defined(_WIN32)
        if (err) *err = "Local llama.dll backend is only supported on Windows / PS5 Wine";
        return false;
#else
        const std::string dir = exe_dir();
        auto load_dll = [&](const std::string& name) -> HMODULE {
            const std::string full = dir + "\\" + name;
            HMODULE h = LoadLibraryExA(full.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
            if (!h) h = LoadLibraryA(name.c_str());
            return h;
        };

        // Load core ggml libraries first so dependency resolution stays inside exe_dir
        h_ggml_base = load_dll("ggml-base.dll");
        h_ggml = load_dll("ggml.dll");

        // Pre-load ggml-vulkan.dll and patch its IAT with PS5 RADV vk_shim BEFORE backend init!
        HMODULE hvk = load_dll("ggml-vulkan.dll");
        if (hvk) {
            h_ggml_vk = hvk;
            (void)install_ps5_vkshim(hvk, "ggml-vulkan.dll");
        }

        HMODULE hllama = load_dll("llama.dll");
        if (!hllama) {
            if (err) {
                *err = "llama.dll not found next to ps5buddy.exe (install PS5Buddy Cascade runtime DLLs)";
            }
            return false;
        }
        h_llama = hllama;

        auto sym_ggml = [&](const char* name) -> void* {
            return h_ggml ? reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(h_ggml), name)) : nullptr;
        };
        auto sym = [&](const char* name) -> void* {
            return reinterpret_cast<void*>(GetProcAddress(hllama, name));
        };

        ggml_backend_load_all_from_path = reinterpret_cast<decltype(ggml_backend_load_all_from_path)>(
            sym_ggml("ggml_backend_load_all_from_path"));
        ggml_backend_load_all = reinterpret_cast<decltype(ggml_backend_load_all)>(
            sym_ggml("ggml_backend_load_all"));
        ggml_backend_load = reinterpret_cast<decltype(ggml_backend_load)>(
            sym_ggml("ggml_backend_load"));

        backend_init = reinterpret_cast<decltype(backend_init)>(sym("llama_backend_init"));
        version = reinterpret_cast<decltype(version)>(sym("llama_version"));
        model_default_params = reinterpret_cast<decltype(model_default_params)>(sym("llama_model_default_params"));
        context_default_params = reinterpret_cast<decltype(context_default_params)>(sym("llama_context_default_params"));
        sampler_chain_default_params = reinterpret_cast<decltype(sampler_chain_default_params)>(sym("llama_sampler_chain_default_params"));

        model_load_from_file = reinterpret_cast<decltype(model_load_from_file)>(sym("llama_model_load_from_file"));
        model_free = reinterpret_cast<decltype(model_free)>(sym("llama_model_free"));
        init_from_model = reinterpret_cast<decltype(init_from_model)>(sym("llama_init_from_model"));
        free_ctx = reinterpret_cast<decltype(free_ctx)>(sym("llama_free"));
        model_get_vocab = reinterpret_cast<decltype(model_get_vocab)>(sym("llama_model_get_vocab"));
        model_chat_template = reinterpret_cast<decltype(model_chat_template)>(sym("llama_model_chat_template"));
        get_memory = reinterpret_cast<decltype(get_memory)>(sym("llama_get_memory"));
        memory_clear = reinterpret_cast<decltype(memory_clear)>(sym("llama_memory_clear"));

        batch_get_one = reinterpret_cast<decltype(batch_get_one)>(sym("llama_batch_get_one"));
        decode = reinterpret_cast<decltype(decode)>(sym("llama_decode"));
        vocab_is_eog = reinterpret_cast<decltype(vocab_is_eog)>(sym("llama_vocab_is_eog"));
        tokenize = reinterpret_cast<decltype(tokenize)>(sym("llama_tokenize"));
        token_to_piece = reinterpret_cast<decltype(token_to_piece)>(sym("llama_token_to_piece"));
        chat_apply_template = reinterpret_cast<decltype(chat_apply_template)>(sym("llama_chat_apply_template"));

        sampler_chain_init = reinterpret_cast<decltype(sampler_chain_init)>(sym("llama_sampler_chain_init"));
        sampler_chain_add = reinterpret_cast<decltype(sampler_chain_add)>(sym("llama_sampler_chain_add"));
        sampler_init_top_k = reinterpret_cast<decltype(sampler_init_top_k)>(sym("llama_sampler_init_top_k"));
        sampler_init_top_p = reinterpret_cast<decltype(sampler_init_top_p)>(sym("llama_sampler_init_top_p"));
        sampler_init_temp = reinterpret_cast<decltype(sampler_init_temp)>(sym("llama_sampler_init_temp"));
        sampler_init_dist = reinterpret_cast<decltype(sampler_init_dist)>(sym("llama_sampler_init_dist"));
        sampler_init_penalties = reinterpret_cast<decltype(sampler_init_penalties)>(sym("llama_sampler_init_penalties"));
        sampler_sample = reinterpret_cast<decltype(sampler_sample)>(sym("llama_sampler_sample"));
        sampler_free = reinterpret_cast<decltype(sampler_free)>(sym("llama_sampler_free"));

        if (!backend_init || !model_default_params || !context_default_params || !model_load_from_file ||
            !model_free || !init_from_model || !free_ctx || !model_get_vocab || !batch_get_one ||
            !decode || !vocab_is_eog || !tokenize || !token_to_piece || !sampler_chain_default_params ||
            !sampler_chain_init || !sampler_chain_add || !sampler_init_dist || !sampler_sample || !sampler_free) {
            if (err) *err = "llama.dll is missing required C API symbols (expected llama.cpp b12847+)";
            return false;
        }

        // Load ggml dynamic backends (ggml-vulkan.dll + ggml-cpu-*.dll) from exe_dir
        if (ggml_backend_load_all_from_path) {
            ggml_backend_load_all_from_path(dir.c_str());
        } else if (ggml_backend_load_all) {
            ggml_backend_load_all();
        }
        backend_init();

        std::printf("[PS5Buddy][LLM] Loaded llama.dll (%s, vulkan_dll=%s)\n",
                    version ? version() : "unknown",
                    h_ggml_vk ? "yes" : "no");
        std::fflush(stdout);
        initialized = true;
        return true;
#endif
    }
};

// Shared process-wide llama.dll singleton (ggml backends initialize once cleanly)
std::mutex g_api_mutex;
LlamaDynApi g_api;

std::string trim_ws(std::string s) {
    while (!s.empty() && static_cast<unsigned char>(s.front()) <= ' ') s.erase(s.begin());
    while (!s.empty() && static_cast<unsigned char>(s.back()) <= ' ') s.pop_back();
    return s;
}

} // namespace

struct LocalLlmEngine::Impl {
    std::mutex mutex;
    llama_model* model = nullptr;
    llama_context* ctx = nullptr;
    std::string path;
    int n_ctx = 4096;
};

LocalLlmEngine::LocalLlmEngine() : impl_(std::make_unique<Impl>()) {}

LocalLlmEngine::~LocalLlmEngine() {
    unload();
}

bool LocalLlmEngine::runtime_available() const {
#if defined(_WIN32)
    std::lock_guard<std::mutex> lk(g_api_mutex);
    if (g_api.initialized) return true;
    const std::string p = g_api.exe_dir() + "\\llama.dll";
    std::error_code ec;
    return std::filesystem::exists(p, ec);
#else
    return false;
#endif
}

bool LocalLlmEngine::load(const std::string& gguf_path,
                          int n_gpu_layers,
                          int n_ctx,
                          std::string* error_out) {
    std::lock_guard<std::mutex> lk(impl_->mutex);
    if (gguf_path.empty()) {
        if (error_out) *error_out = "Empty LLM GGUF path";
        return false;
    }

    {
        std::lock_guard<std::mutex> api_lk(g_api_mutex);
        if (!g_api.ensure_loaded(error_out)) {
            return false;
        }
    }

    // Release any previously loaded model first so PS5 VRAM is freed before allocating new weights
    if (impl_->ctx) {
        g_api.free_ctx(impl_->ctx);
        impl_->ctx = nullptr;
    }
    if (impl_->model) {
        g_api.model_free(impl_->model);
        impl_->model = nullptr;
    }
    impl_->path.clear();

    const int safe_ctx = std::clamp(n_ctx, 1024, 8192);
    llama_model_params mparams = g_api.model_default_params();
    mparams.n_gpu_layers = (g_api.h_ggml_vk && n_gpu_layers != 0) ? (n_gpu_layers < 0 ? 999 : n_gpu_layers) : 0;

    std::printf("[PS5Buddy][LLM] Loading '%s' (n_gpu_layers=%d, n_ctx=%d) ...\n",
                gguf_path.c_str(), mparams.n_gpu_layers, safe_ctx);
    std::fflush(stdout);

    const auto t0 = std::chrono::steady_clock::now();
    llama_model* m = g_api.model_load_from_file(gguf_path.c_str(), mparams);
    if (!m && mparams.n_gpu_layers > 0) {
        std::fprintf(stderr, "[PS5Buddy][LLM] Vulkan offload load failed; retrying on CPU...\n");
        std::fflush(stderr);
        mparams.n_gpu_layers = 0;
        m = g_api.model_load_from_file(gguf_path.c_str(), mparams);
    }
    if (!m) {
        if (error_out) *error_out = "llama_model_load_from_file failed for: " + gguf_path;
        return false;
    }

    llama_context_params cparams = g_api.context_default_params();
    cparams.n_ctx = static_cast<uint32_t>(safe_ctx);
    cparams.n_batch = 512;
    cparams.n_ubatch = 512;
    cparams.n_threads = 6;
    cparams.n_threads_batch = 6;
    cparams.offload_kqv = (mparams.n_gpu_layers > 0);
    cparams.no_perf = true;

    llama_context* c = g_api.init_from_model(m, cparams);
    if (!c) {
        g_api.model_free(m);
        if (error_out) *error_out = "llama_init_from_model failed (insufficient RAM/VRAM)";
        return false;
    }

    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now() - t0).count();
    std::printf("[PS5Buddy][LLM] Ready in %.2f s (gpu_layers=%d, ctx=%d)\n",
                static_cast<double>(ms) / 1000.0, mparams.n_gpu_layers, safe_ctx);
    std::fflush(stdout);

    impl_->model = m;
    impl_->ctx = c;
    impl_->path = gguf_path;
    impl_->n_ctx = safe_ctx;
    return true;
}

void LocalLlmEngine::unload() {
    std::lock_guard<std::mutex> lk(impl_->mutex);
    if (impl_->ctx && g_api.free_ctx) {
        g_api.free_ctx(impl_->ctx);
    }
    impl_->ctx = nullptr;
    if (impl_->model && g_api.model_free) {
        g_api.model_free(impl_->model);
    }
    impl_->model = nullptr;
    impl_->path.clear();
}

bool LocalLlmEngine::is_loaded() const noexcept {
    std::lock_guard<std::mutex> lk(impl_->mutex);
    return impl_->model != nullptr && impl_->ctx != nullptr;
}

std::string LocalLlmEngine::loaded_path() const {
    std::lock_guard<std::mutex> lk(impl_->mutex);
    return impl_->path;
}

std::string LocalLlmEngine::format_chatml_fallback(const std::string& system_prompt,
                                                   const std::vector<LlmChatTurn>& history) {
    std::string out;
    if (!system_prompt.empty()) {
        out += "<|im_start|>system\n" + system_prompt + "<|im_end|>\n";
    }
    for (const auto& turn : history) {
        out += "<|im_start|>" + turn.role + "\n" + turn.content + "<|im_end|>\n";
    }
    out += "<|im_start|>assistant\n";
    return out;
}

std::string LocalLlmEngine::strip_think_and_markdown(const std::string& text) {
    std::string s = text;
    while (true) {
        const size_t a = s.find("<think>");
        if (a == std::string::npos) break;
        const size_t b = s.find("</think>", a + 7);
        if (b == std::string::npos) {
            s.erase(a);
            break;
        }
        s.erase(a, (b + 8) - a);
    }
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if (c == '*' || c == '`' || c == '#' || c == '_') continue;
        if (c == '\r' || c == '\n') {
            if (!out.empty() && out.back() != ' ') out.push_back(' ');
        } else {
            out.push_back(c);
        }
    }
    return trim_ws(out);
}

std::string LocalLlmEngine::generate_reply(const std::string& system_prompt,
                                           const std::vector<LlmChatTurn>& history,
                                           double temperature,
                                           int top_k,
                                           double top_p,
                                           int max_tokens,
                                           int64_t seed,
                                           const std::atomic<bool>* cancel_flag,
                                           std::function<bool(const std::string& piece)> on_piece,
                                           std::string* error_out) {
    std::lock_guard<std::mutex> lk(impl_->mutex);
    if (!impl_->model || !impl_->ctx) {
        if (error_out) *error_out = "LLM model not loaded";
        return {};
    }

    // 1. Format prompt via model's embedded GGUF chat template (Bielik, Qwen3, Gemma 3, Llama 3...)
    std::vector<llama_chat_message> msgs;
    msgs.reserve(history.size() + 1);
    if (!system_prompt.empty()) {
        msgs.push_back({"system", system_prompt.c_str()});
    }
    for (const auto& t : history) {
        msgs.push_back({t.role.c_str(), t.content.c_str()});
    }

    std::string prompt;
    if (g_api.chat_apply_template && g_api.model_chat_template) {
        const char* tmpl = g_api.model_chat_template(impl_->model, nullptr);
        if (tmpl && *tmpl) {
            std::vector<char> buf(std::max<size_t>(4096, system_prompt.size() * 2 + 2048));
            int32_t n = g_api.chat_apply_template(tmpl, msgs.data(), msgs.size(), true, buf.data(),
                                                  static_cast<int32_t>(buf.size()));
            if (n > static_cast<int32_t>(buf.size())) {
                buf.resize(static_cast<size_t>(n) + 64);
                n = g_api.chat_apply_template(tmpl, msgs.data(), msgs.size(), true, buf.data(),
                                              static_cast<int32_t>(buf.size()));
            }
            if (n > 0) {
                prompt.assign(buf.data(), static_cast<size_t>(n));
            }
        }
    }
    if (prompt.empty()) {
        prompt = format_chatml_fallback(system_prompt, history);
    }

    // 2. Tokenize prompt
    const llama_vocab* vocab = g_api.model_get_vocab(impl_->model);
    if (!vocab) {
        if (error_out) *error_out = "llama_model_get_vocab returned null";
        return {};
    }

    const int32_t est = g_api.tokenize(vocab, prompt.c_str(), static_cast<int32_t>(prompt.size()),
                                       nullptr, 0, true, true);
    const int32_t n_prompt = (est < 0) ? -est : est;
    if (n_prompt <= 0) {
        if (error_out) *error_out = "Tokenization failed";
        return {};
    }

    std::vector<llama_token> tokens(static_cast<size_t>(n_prompt));
    const int32_t actual = g_api.tokenize(vocab, prompt.c_str(), static_cast<int32_t>(prompt.size()),
                                          tokens.data(), n_prompt, true, true);
    if (actual <= 0) {
        if (error_out) *error_out = "Tokenization pass 2 failed";
        return {};
    }
    tokens.resize(static_cast<size_t>(actual));

    // Keep prompt well inside n_ctx so generation always has room
    const int safe_max_tok = std::clamp(max_tokens, 32, 512);
    const size_t max_prompt = static_cast<size_t>(std::max(256, impl_->n_ctx - safe_max_tok - 32));
    if (tokens.size() > max_prompt) {
        tokens.erase(tokens.begin(), tokens.begin() + static_cast<ptrdiff_t>(tokens.size() - max_prompt));
    }

    // 3. Clear KV memory & prefill prompt in chunks <= n_batch (512)
    if (g_api.get_memory && g_api.memory_clear) {
        llama_memory_t mem = g_api.get_memory(impl_->ctx);
        if (mem) g_api.memory_clear(mem, true);
    }

    constexpr size_t kChunk = 512;
    for (size_t off = 0; off < tokens.size(); off += kChunk) {
        if (cancel_flag && cancel_flag->load(std::memory_order_relaxed)) return {};
        const int32_t n = static_cast<int32_t>(std::min(kChunk, tokens.size() - off));
        llama_batch batch = g_api.batch_get_one(tokens.data() + off, n);
        if (g_api.decode(impl_->ctx, batch) != 0) {
            if (error_out) *error_out = "llama_decode prefill failed";
            return {};
        }
    }

    // 4. Build sampler chain (top_k -> top_p -> temp -> dist)
    llama_sampler* smpl = g_api.sampler_chain_init(g_api.sampler_chain_default_params());
    if (g_api.sampler_init_top_k && top_k > 0) {
        g_api.sampler_chain_add(smpl, g_api.sampler_init_top_k(top_k));
    }
    if (g_api.sampler_init_top_p && top_p > 0.0 && top_p < 1.0) {
        g_api.sampler_chain_add(smpl, g_api.sampler_init_top_p(static_cast<float>(top_p), 1));
    }
    if (g_api.sampler_init_temp) {
        g_api.sampler_chain_add(smpl, g_api.sampler_init_temp(static_cast<float>(std::clamp(temperature, 0.05, 1.5))));
    }
    const uint32_t eff_seed = (seed >= 0) ? static_cast<uint32_t>(seed & 0xFFFFFFFFu) : 0xFFFFFFFFu;
    g_api.sampler_chain_add(smpl, g_api.sampler_init_dist(eff_seed));

    // 5. Autoregressive token decode loop with live <think> filtering and cancellation
    std::string raw_all;
    std::string emitted_clean;
    bool in_think = false;
    std::string pending;

    for (int step = 0; step < safe_max_tok; ++step) {
        if (cancel_flag && cancel_flag->load(std::memory_order_relaxed)) break;

        llama_token tok = g_api.sampler_sample(smpl, impl_->ctx, -1);
        if (g_api.vocab_is_eog(vocab, tok)) break;

        char piece_buf[256];
        const int32_t plen = g_api.token_to_piece(vocab, tok, piece_buf, sizeof(piece_buf), 0, false);
        if (plen > 0) {
            const std::string piece(piece_buf, static_cast<size_t>(std::min<int32_t>(plen, sizeof(piece_buf))));
            raw_all += piece;
            pending += piece;

            // Filter <think>...</think> blocks live so reasoning is never spoken
            while (!pending.empty()) {
                if (in_think) {
                    const size_t end_pos = pending.find("</think>");
                    if (end_pos == std::string::npos) {
                        if (pending.size() > 16) pending.erase(0, pending.size() - 16);
                        break;
                    }
                    pending.erase(0, end_pos + 8);
                    in_think = false;
                } else {
                    const size_t st_pos = pending.find("<think>");
                    if (st_pos != std::string::npos) {
                        if (st_pos > 0) {
                            const std::string chunk = pending.substr(0, st_pos);
                            emitted_clean += chunk;
                            if (on_piece && !on_piece(chunk)) {
                                g_api.sampler_free(smpl);
                                return strip_think_and_markdown(emitted_clean);
                            }
                        }
                        pending.erase(0, st_pos + 7);
                        in_think = true;
                    } else if (pending.size() >= 7 && pending.find('<') == std::string::npos) {
                        emitted_clean += pending;
                        if (on_piece && !on_piece(pending)) {
                            g_api.sampler_free(smpl);
                            return strip_think_and_markdown(emitted_clean);
                        }
                        pending.clear();
                    } else if (pending.size() > 12) {
                        const size_t flush_n = pending.size() - 8;
                        const std::string chunk = pending.substr(0, flush_n);
                        emitted_clean += chunk;
                        if (on_piece && !on_piece(chunk)) {
                            g_api.sampler_free(smpl);
                            return strip_think_and_markdown(emitted_clean);
                        }
                        pending.erase(0, flush_n);
                        break;
                    } else {
                        break;
                    }
                }
            }
        }

        llama_batch next_batch = g_api.batch_get_one(&tok, 1);
        if (g_api.decode(impl_->ctx, next_batch) != 0) break;
    }

    if (!in_think && !pending.empty()) {
        emitted_clean += pending;
        if (on_piece) (void)on_piece(pending);
    }

    g_api.sampler_free(smpl);
    return strip_think_and_markdown(raw_all);
}

} // namespace ps5buddy
