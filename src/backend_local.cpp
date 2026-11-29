#include "ps5buddy/backend.hpp"
#include "ps5buddy/ws_client.hpp"

#include <atomic>
#include <chrono>
#include <cstring>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#else
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#if defined(PS5BUDDY_WITH_LIBSPEECH)
#include "speech.h"
#endif

namespace ps5buddy {

namespace {

bool extract_json_str(const std::string& json, const char* key, std::string& out) {
    const std::string needle = std::string("\"") + key + "\"";
    size_t pos = json.find(needle);
    if (pos == std::string::npos) return false;
    pos = json.find(':', pos + needle.size());
    if (pos == std::string::npos) return false;
    pos = json.find('"', pos + 1);
    if (pos == std::string::npos) return false;
    const size_t start = pos + 1;
    const size_t end = json.find('"', start);
    if (end == std::string::npos) return false;
    out = json.substr(start, end - start);
    return true;
}

// Local `speech.cpp` backend running Haru-4B directly on the same host (Vulkan or CPU).
// Uses `speech worker <model_path>` via stdin/stdout JSON-Lines so that:
//   1. PS5Buddy has zero hard link dependency on libspeech at build time.
//   2. When memory pressure occurs (or idle timeout expires), terminating the worker process
//      guaranteedly returns all 4.5-7 GB of Haru-4B weights to the OS immediately.
// Optional direct C API (`PS5BUDDY_WITH_LIBSPEECH`) can be enabled via CMake for embedded builds.
class LocalSpeechBackend final : public IDialogueBackend {
public:
    explicit LocalSpeechBackend(DaemonConfig cfg) : cfg_(std::move(cfg)) {}
    ~LocalSpeechBackend() override { stop(); }

    bool start(AudioOutputCallback on_audio_out,
               TextTranscriptCallback on_text_out,
               StateChangeCallback on_state_change) override {
        stop();
        on_audio_out_ = std::move(on_audio_out);
        on_text_out_ = std::move(on_text_out);
        on_state_change_ = std::move(on_state_change);

        running_.store(true);
        low_memory_.store(false);
        last_activity_ = std::chrono::steady_clock::now();

        if (!spawn_worker()) {
            set_state(BackendState::Disconnected);
        }

        reader_thread_ = std::thread([this]() { reader_loop(); });
        return true;
    }

    void stop() override {
        running_.store(false);
        unload_worker();
        if (reader_thread_.joinable()) {
            reader_thread_.join();
        }
        set_state(BackendState::Disconnected);
    }

    bool push_audio_frame(const int16_t* pcm24k_mono,
                          size_t sample_count,
                          bool speech_detected) override {
        if (!pcm24k_mono || sample_count == 0 || !running_.load()) {
            return false;
        }

        if (low_memory_.load()) {
            return false;
        }

        const auto now = std::chrono::steady_clock::now();
        if (speech_detected) {
            last_activity_ = now;
        }

        // Lazy reload if worker was previously unloaded due to idle timeout or resolved memory pressure
        if (!worker_alive_.load()) {
            if (!speech_detected) {
                return false;
            }
            if (!spawn_worker()) {
                return false;
            }
        }

        // Optional idle unload to release 4.5-7 GB RAM when user isn't talking
        if (cfg_.local_idle_unload_sec > 0 && !speech_detected) {
            const auto idle_sec = std::chrono::duration_cast<std::chrono::seconds>(now - last_activity_).count();
            if (idle_sec >= cfg_.local_idle_unload_sec) {
                unload_worker();
                set_state(BackendState::StandbyLowMemory);
                return false;
            }
        }

        const std::string b64 = base64_encode(
            reinterpret_cast<const uint8_t*>(pcm24k_mono), sample_count * sizeof(int16_t));
        std::ostringstream line;
        line << "{\"task\":\"dialogue\",\"sample_rate\":" << kHaruSampleRate
             << ",\"pcm16_b64\":\"" << b64 << "\"}\n";
        const std::string payload = line.str();

        return write_to_worker(payload.data(), payload.size());
    }

    void on_memory_pressure(bool low_memory) override {
        const bool prev = low_memory_.exchange(low_memory);
        if (low_memory && !prev) {
            // Immediately release Haru-4B model memory so foreground apps/games do not OOM
            unload_worker();
            set_state(BackendState::StandbyLowMemory);
        } else if (!low_memory && prev && running_.load()) {
            // Stay lazy until next speech frame or reconnect cleanly
            set_state(BackendState::Disconnected);
        }
    }

    BackendState state() const noexcept override { return state_.load(); }

    std::string name() const override {
        return "local-speech.cpp (" + cfg_.model_path +
               (cfg_.prefer_vulkan ? ", vulkan)" : ", cpu)");
    }

private:
    void set_state(BackendState st) {
        const BackendState prev = state_.exchange(st);
        if (prev != st && on_state_change_) {
            on_state_change_(st);
        }
    }

    bool spawn_worker() {
        std::lock_guard<std::mutex> lock(proc_mutex_);
        if (worker_alive_.load()) {
            return true;
        }
        set_state(BackendState::Connecting);

#if defined(_WIN32)
        SECURITY_ATTRIBUTES sa{};
        sa.nLength = sizeof(sa);
        sa.bInheritHandle = TRUE;

        HANDLE stdin_rd = nullptr, stdin_wr = nullptr;
        HANDLE stdout_rd = nullptr, stdout_wr = nullptr;
        if (!CreatePipe(&stdin_rd, &stdin_wr, &sa, 0)) return false;
        if (!CreatePipe(&stdout_rd, &stdout_wr, &sa, 0)) {
            CloseHandle(stdin_rd); CloseHandle(stdin_wr);
            return false;
        }
        SetHandleInformation(stdin_wr, HANDLE_FLAG_INHERIT, 0);
        SetHandleInformation(stdout_rd, HANDLE_FLAG_INHERIT, 0);

        STARTUPINFOA si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = stdin_rd;
        si.hStdOutput = stdout_wr;
        si.hStdError = GetStdHandle(STD_ERROR_HANDLE);

        PROCESS_INFORMATION pi{};
        std::ostringstream cmd;
        cmd << "\"" << cfg_.speech_bin_path << "\" worker \"" << cfg_.model_path << "\"";
        if (!cfg_.prefer_vulkan) {
            cmd << " --cpu";
        }
        std::string cmd_str = cmd.str();
        std::vector<char> mutable_cmd(cmd_str.begin(), cmd_str.end());
        mutable_cmd.push_back('\0');

        const BOOL ok = CreateProcessA(
            nullptr, mutable_cmd.data(), nullptr, nullptr, TRUE,
            CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);

        CloseHandle(stdin_rd);
        CloseHandle(stdout_wr);

        if (!ok) {
            CloseHandle(stdin_wr);
            CloseHandle(stdout_rd);
            set_state(BackendState::Disconnected);
            return false;
        }

        CloseHandle(pi.hThread);
        proc_handle_ = pi.hProcess;
        stdin_wr_ = stdin_wr;
        stdout_rd_ = stdout_rd;
        worker_alive_.store(true);
        set_state(BackendState::Ready);
        return true;
#else
        int in_pipe[2]{-1, -1};
        int out_pipe[2]{-1, -1};
        if (::pipe(in_pipe) != 0) return false;
        if (::pipe(out_pipe) != 0) {
            ::close(in_pipe[0]); ::close(in_pipe[1]);
            return false;
        }

        const pid_t pid = ::fork();
        if (pid < 0) {
            ::close(in_pipe[0]); ::close(in_pipe[1]);
            ::close(out_pipe[0]); ::close(out_pipe[1]);
            return false;
        }

        if (pid == 0) {
            ::dup2(in_pipe[0], STDIN_FILENO);
            ::dup2(out_pipe[1], STDOUT_FILENO);
            ::close(in_pipe[0]); ::close(in_pipe[1]);
            ::close(out_pipe[0]); ::close(out_pipe[1]);

            std::vector<char*> argv;
            std::string arg0 = cfg_.speech_bin_path;
            std::string arg1 = "worker";
            std::string arg2 = cfg_.model_path;
            std::string arg3 = "--cpu";
            argv.push_back(arg0.data());
            argv.push_back(arg1.data());
            argv.push_back(arg2.data());
            if (!cfg_.prefer_vulkan) {
                argv.push_back(arg3.data());
            }
            argv.push_back(nullptr);
            ::execvp(arg0.c_str(), argv.data());
            ::_exit(127);
        }

        ::close(in_pipe[0]);
        ::close(out_pipe[1]);
        ::fcntl(out_pipe[0], F_SETFL, O_NONBLOCK);
        child_pid_ = pid;
        stdin_fd_ = in_pipe[1];
        stdout_fd_ = out_pipe[0];
        worker_alive_.store(true);
        set_state(BackendState::Ready);
        return true;
#endif
    }

    void unload_worker() {
        std::lock_guard<std::mutex> lock(proc_mutex_);
        worker_alive_.store(false);
#if defined(_WIN32)
        if (stdin_wr_) { CloseHandle(stdin_wr_); stdin_wr_ = nullptr; }
        if (stdout_rd_) { CloseHandle(stdout_rd_); stdout_rd_ = nullptr; }
        if (proc_handle_) {
            if (WaitForSingleObject(proc_handle_, 250) == WAIT_TIMEOUT) {
                TerminateProcess(proc_handle_, 0);
            }
            CloseHandle(proc_handle_);
            proc_handle_ = nullptr;
        }
#else
        if (stdin_fd_ >= 0) { ::close(stdin_fd_); stdin_fd_ = -1; }
        if (stdout_fd_ >= 0) { ::close(stdout_fd_); stdout_fd_ = -1; }
        if (child_pid_ > 0) {
            ::kill(child_pid_, SIGTERM);
            int status = 0;
            ::waitpid(child_pid_, &status, 0);
            child_pid_ = -1;
        }
#endif
    }

    bool write_to_worker(const char* data, size_t len) {
        std::lock_guard<std::mutex> lock(proc_mutex_);
        if (!worker_alive_.load()) return false;
#if defined(_WIN32)
        if (!stdin_wr_) return false;
        DWORD written = 0;
        const BOOL ok = WriteFile(stdin_wr_, data, static_cast<DWORD>(len), &written, nullptr);
        return ok && written == len;
#else
        if (stdin_fd_ < 0) return false;
        const ssize_t n = ::write(stdin_fd_, data, len);
        return n == static_cast<ssize_t>(len);
#endif
    }

    void handle_worker_line(const std::string& line) {
        std::string b64;
        if (extract_json_str(line, "pcm16_b64", b64) || extract_json_str(line, "audio", b64)) {
            std::vector<uint8_t> raw;
            if (base64_decode(b64, raw) && raw.size() >= sizeof(int16_t)) {
                const size_t n = raw.size() / sizeof(int16_t);
                std::vector<int16_t> pcm(n);
                std::memcpy(pcm.data(), raw.data(), n * sizeof(int16_t));
                if (on_audio_out_) {
                    on_audio_out_(pcm.data(), pcm.size());
                }
            }
        } else if (on_text_out_ && !line.empty()) {
            on_text_out_(line);
        }
    }

    void reader_loop() {
        std::string line_buf;
        char chunk[4096];

        while (running_.load()) {
            if (!worker_alive_.load()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                continue;
            }

            int bytes_read = 0;
#if defined(_WIN32)
            HANDLE h_rd = nullptr;
            {
                std::lock_guard<std::mutex> lock(proc_mutex_);
                h_rd = stdout_rd_;
            }
            if (!h_rd) {
                std::this_thread::sleep_for(std::chrono::milliseconds(25));
                continue;
            }
            DWORD avail = 0;
            if (!PeekNamedPipe(h_rd, nullptr, 0, nullptr, &avail, nullptr)) {
                unload_worker();
                set_state(BackendState::Disconnected);
                continue;
            }
            if (avail == 0) {
                std::this_thread::sleep_for(std::chrono::milliseconds(15));
                continue;
            }
            DWORD got = 0;
            if (ReadFile(h_rd, chunk, std::min<DWORD>(avail, sizeof(chunk)), &got, nullptr) && got > 0) {
                bytes_read = static_cast<int>(got);
            }
#else
            int fd = -1;
            {
                std::lock_guard<std::mutex> lock(proc_mutex_);
                fd = stdout_fd_;
            }
            if (fd < 0) {
                std::this_thread::sleep_for(std::chrono::milliseconds(25));
                continue;
            }
            pollfd pfd{};
            pfd.fd = fd;
            pfd.events = POLLIN;
            const int pr = ::poll(&pfd, 1, 25);
            if (pr > 0 && (pfd.revents & POLLIN)) {
                const ssize_t n = ::read(fd, chunk, sizeof(chunk));
                if (n <= 0) {
                    unload_worker();
                    set_state(BackendState::Disconnected);
                    continue;
                }
                bytes_read = static_cast<int>(n);
            }
#endif

            if (bytes_read > 0) {
                line_buf.append(chunk, static_cast<size_t>(bytes_read));
                size_t nl = 0;
                while ((nl = line_buf.find('\n')) != std::string::npos) {
                    std::string line = line_buf.substr(0, nl);
                    if (!line.empty() && line.back() == '\r') {
                        line.pop_back();
                    }
                    line_buf.erase(0, nl + 1);
                    handle_worker_line(line);
                }
            }
        }
    }

    DaemonConfig cfg_;
    AudioOutputCallback on_audio_out_;
    TextTranscriptCallback on_text_out_;
    StateChangeCallback on_state_change_;

    std::mutex proc_mutex_;
#if defined(_WIN32)
    HANDLE proc_handle_ = nullptr;
    HANDLE stdin_wr_ = nullptr;
    HANDLE stdout_rd_ = nullptr;
#else
    pid_t child_pid_ = -1;
    int stdin_fd_ = -1;
    int stdout_fd_ = -1;
#endif

    std::atomic<bool> running_{false};
    std::atomic<bool> worker_alive_{false};
    std::atomic<bool> low_memory_{false};
    std::atomic<BackendState> state_{BackendState::Disconnected};
    std::chrono::steady_clock::time_point last_activity_;
    std::thread reader_thread_;
};

} // namespace

std::unique_ptr<IDialogueBackend> create_local_speech_backend(const DaemonConfig& cfg) {
    return std::make_unique<LocalSpeechBackend>(cfg);
}

} // namespace ps5buddy
