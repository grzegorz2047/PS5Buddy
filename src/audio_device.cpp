#include "ps5buddy/audio_device.hpp"
#include "ps5buddy/resampler.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>

#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <mmsystem.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#if defined(__linux__) && defined(PS5BUDDY_USE_ALSA)
#include <alsa/asoundlib.h>
#elif defined(__FreeBSD__)
#include <sys/ioctl.h>
#include <sys/soundcard.h>
#endif

namespace ps5buddy {

namespace {

bool contains_case_insensitive(const std::string& haystack, const std::string& needle) {
    if (needle.empty()) return true;
    auto to_low = [](unsigned char c) { return static_cast<char>(std::tolower(c)); };
    std::string h = haystack;
    std::string n = needle;
    std::transform(h.begin(), h.end(), h.begin(), to_low);
    std::transform(n.begin(), n.end(), n.begin(), to_low);
    return h.find(n) != std::string::npos;
}

// Headless paced null audio device (ideal for CI, automated tests, and profiling without hardware)
class NullAudioDevice final : public IAudioDevice {
public:
    ~NullAudioDevice() override { stop(); }

    bool start(const AudioDeviceConfig& cfg,
               CaptureCallback on_capture,
               PlaybackCallback on_playback) override {
        stop();
        cfg_ = cfg;
        on_capture_ = std::move(on_capture);
        on_playback_ = std::move(on_playback);
        running_.store(true);
        worker_ = std::thread([this]() { run_loop(); });
        return true;
    }

    void stop() override {
        running_.store(false);
        if (worker_.joinable()) {
            worker_.join();
        }
    }

    std::string backend_name() const override { return "null-paced"; }

private:
    void run_loop() {
        std::vector<int16_t> cap_buf(cfg_.period_frames * cfg_.capture_channels, 0);
        std::vector<int16_t> play_buf(cfg_.period_frames * cfg_.playback_channels, 0);
        const auto period = std::chrono::microseconds(
            (static_cast<int64_t>(cfg_.period_frames) * 1000000LL) /
            std::max<uint32_t>(1, cfg_.sample_rate));

        auto next_tick = std::chrono::steady_clock::now();
        while (running_.load()) {
            if (on_capture_) {
                on_capture_(cap_buf.data(), cfg_.period_frames);
            }
            if (on_playback_) {
                std::fill(play_buf.begin(), play_buf.end(), int16_t{0});
                on_playback_(play_buf.data(), cfg_.period_frames);
            }
            next_tick += period;
            std::this_thread::sleep_until(next_tick);
        }
    }

    AudioDeviceConfig cfg_{};
    CaptureCallback on_capture_;
    PlaybackCallback on_playback_;
    std::atomic<bool> running_{false};
    std::thread worker_;
};

#if defined(_WIN32)

// Native Windows WinMM audio backend using CALLBACK_EVENT (deadlock-free, zero extra DLLs).
// Automatically selects "Wireless Controller" (DualSense USB Audio) when connected.
class WinMmAudioDevice final : public IAudioDevice {
public:
    ~WinMmAudioDevice() override { stop(); }

    bool start(const AudioDeviceConfig& cfg,
               CaptureCallback on_capture,
               PlaybackCallback on_playback) override {
        stop();
        cfg_ = cfg;
        on_capture_ = std::move(on_capture);
        on_playback_ = std::move(on_playback);

        stop_event_ = CreateEventA(nullptr, TRUE, FALSE, nullptr);
        in_event_ = CreateEventA(nullptr, FALSE, FALSE, nullptr);
        out_event_ = CreateEventA(nullptr, FALSE, FALSE, nullptr);

        // Match capture device by substring hint (e.g. "DualSense"); fall back to OS default
        UINT in_dev_id = WAVE_MAPPER;
        matched_in_name_ = "WAVE_MAPPER (default)";
        if (!cfg.input_device_hint.empty()) {
            const UINT num_in = waveInGetNumDevs();
            for (UINT i = 0; i < num_in; ++i) {
                WAVEINCAPSA caps{};
                if (waveInGetDevCapsA(i, &caps, sizeof(caps)) == MMSYSERR_NOERROR) {
                    if (contains_case_insensitive(caps.szPname, cfg.input_device_hint)) {
                        in_dev_id = i;
                        matched_in_name_ = caps.szPname;
                        break;
                    }
                }
            }
        }

        // Match playback device by substring hint (empty = OS default speakers/headphones)
        UINT out_dev_id = WAVE_MAPPER;
        matched_out_name_ = "WAVE_MAPPER (default)";
        if (!cfg.output_device_hint.empty()) {
            const UINT num_out = waveOutGetNumDevs();
            for (UINT i = 0; i < num_out; ++i) {
                WAVEOUTCAPSA caps{};
                if (waveOutGetDevCapsA(i, &caps, sizeof(caps)) == MMSYSERR_NOERROR) {
                    if (contains_case_insensitive(caps.szPname, cfg.output_device_hint)) {
                        out_dev_id = i;
                        matched_out_name_ = caps.szPname;
                        break;
                    }
                }
            }
        }

        in_dev_id_ = in_dev_id;
        if (!open_capture_device(in_dev_id_)) {
            cleanup_handles();
            return false;
        }

        WAVEFORMATEX out_fmt{};
        out_fmt.wFormatTag = WAVE_FORMAT_PCM;
        out_fmt.nChannels = cfg.playback_channels;
        out_fmt.nSamplesPerSec = cfg.sample_rate;
        out_fmt.wBitsPerSample = 16;
        out_fmt.nBlockAlign = static_cast<WORD>(out_fmt.nChannels * (out_fmt.wBitsPerSample / 8));
        out_fmt.nAvgBytesPerSec = out_fmt.nSamplesPerSec * out_fmt.nBlockAlign;

        MMRESULT mr = waveOutOpen(&h_out_, out_dev_id, &out_fmt,
                                  reinterpret_cast<DWORD_PTR>(out_event_), 0, CALLBACK_EVENT);
        if (mr != MMSYSERR_NOERROR && out_dev_id != WAVE_MAPPER) {
            mr = waveOutOpen(&h_out_, WAVE_MAPPER, &out_fmt,
                             reinterpret_cast<DWORD_PTR>(out_event_), 0, CALLBACK_EVENT);
        }
        if (mr != MMSYSERR_NOERROR) {
            cleanup_handles();
            return false;
        }

        constexpr size_t kNumBuffers = 5;
        out_bufs_.assign(kNumBuffers, std::vector<int16_t>(cfg.period_frames * cfg.playback_channels, 0));
        out_hdrs_.assign(kNumBuffers, WAVEHDR{});
        for (size_t i = 0; i < kNumBuffers; ++i) {
            out_hdrs_[i].lpData = reinterpret_cast<LPSTR>(out_bufs_[i].data());
            out_hdrs_[i].dwBufferLength = static_cast<DWORD>(out_bufs_[i].size() * sizeof(int16_t));
            waveOutPrepareHeader(h_out_, &out_hdrs_[i], sizeof(WAVEHDR));
            waveOutWrite(h_out_, &out_hdrs_[i], sizeof(WAVEHDR));
        }

        running_.store(true);

        capture_thread_ = std::thread([this]() { capture_loop(); });
        playback_thread_ = std::thread([this]() { playback_loop(); });
        return true;
    }

    void stop() override {
        if (!running_.exchange(false)) {
            cleanup_handles();
            return;
        }
        if (stop_event_) {
            SetEvent(stop_event_);
        }
        if (capture_thread_.joinable()) {
            capture_thread_.join();
        }
        if (playback_thread_.joinable()) {
            playback_thread_.join();
        }
        cleanup_handles();
    }

    std::string backend_name() const override {
        std::string info = "winmm";
        if (!matched_in_name_.empty()) {
            info += " [in:" + matched_in_name_ + "]";
        }
        if (!matched_out_name_.empty()) {
            info += " [out:" + matched_out_name_ + "]";
        }
        return info;
    }

private:
    bool open_capture_device(UINT dev_id) {
        close_capture_device();

        WAVEFORMATEX in_fmt{};
        in_fmt.wFormatTag = WAVE_FORMAT_PCM;
        in_fmt.nChannels = cfg_.capture_channels;
        in_fmt.nSamplesPerSec = cfg_.sample_rate;
        in_fmt.wBitsPerSample = 16;
        in_fmt.nBlockAlign = static_cast<WORD>(in_fmt.nChannels * (in_fmt.wBitsPerSample / 8));
        in_fmt.nAvgBytesPerSec = in_fmt.nSamplesPerSec * in_fmt.nBlockAlign;

        MMRESULT mr = waveInOpen(&h_in_, dev_id, &in_fmt,
                                 reinterpret_cast<DWORD_PTR>(in_event_), 0, CALLBACK_EVENT);
        if (mr != MMSYSERR_NOERROR && dev_id != WAVE_MAPPER) {
            dev_id = WAVE_MAPPER;
            mr = waveInOpen(&h_in_, WAVE_MAPPER, &in_fmt,
                            reinterpret_cast<DWORD_PTR>(in_event_), 0, CALLBACK_EVENT);
        }
        if (mr != MMSYSERR_NOERROR) {
            return false;
        }

        constexpr size_t kNumBuffers = 5;
        in_bufs_.assign(kNumBuffers, std::vector<int16_t>(cfg_.period_frames * cfg_.capture_channels, 0));
        in_hdrs_.assign(kNumBuffers, WAVEHDR{});
        for (size_t i = 0; i < kNumBuffers; ++i) {
            in_hdrs_[i].lpData = reinterpret_cast<LPSTR>(in_bufs_[i].data());
            in_hdrs_[i].dwBufferLength = static_cast<DWORD>(in_bufs_[i].size() * sizeof(int16_t));
            waveInPrepareHeader(h_in_, &in_hdrs_[i], sizeof(WAVEHDR));
            waveInAddBuffer(h_in_, &in_hdrs_[i], sizeof(WAVEHDR));
        }

        if (waveInStart(h_in_) != MMSYSERR_NOERROR) {
            close_capture_device();
            return false;
        }
        in_dev_id_ = dev_id;
        return true;
    }

    void close_capture_device() {
        if (h_in_) {
            waveInReset(h_in_);
            for (auto& hdr : in_hdrs_) {
                waveInUnprepareHeader(h_in_, &hdr, sizeof(WAVEHDR));
            }
            waveInClose(h_in_);
            h_in_ = nullptr;
        }
        in_hdrs_.clear();
        in_bufs_.clear();
    }

    void capture_loop() {
        HANDLE waits[2] = {stop_event_, in_event_};
        auto start_tp = std::chrono::steady_clock::now();
        bool got_any_frames = false;
        bool tried_fallback = false;

        while (running_.load()) {
            const DWORD r = WaitForMultipleObjects(2, waits, FALSE, 200);
            if (r == WAIT_OBJECT_0 || !running_.load()) {
                break;
            }
            for (size_t i = 0; i < in_hdrs_.size(); ++i) {
                if (in_hdrs_[i].dwFlags & WHDR_DONE) {
                    const size_t bytes = in_hdrs_[i].dwBytesRecorded;
                    const size_t frames = bytes / (sizeof(int16_t) * cfg_.capture_channels);
                    if (frames > 0) {
                        got_any_frames = true;
                        if (on_capture_) {
                            on_capture_(in_bufs_[i].data(), frames);
                        }
                    }
                    if (running_.load() && h_in_) {
                        waveInAddBuffer(h_in_, &in_hdrs_[i], sizeof(WAVEHDR));
                    }
                }
            }

            // Detect Windows DualSense USB-Audio stall (0 frames after 2s) and fail over cleanly
            if (!got_any_frames && !tried_fallback) {
                const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - start_tp).count();
                if (elapsed >= 2000) {
                    tried_fallback = true;
                    std::printf(
                        "[PS5Buddy][WARN] Mikrofon '%s' nie dostarczyl probek przez 2s "
                        "(zawieszony sterownik USB Audio? Odlacz i podepnij kabel USB-C pada).\n",
                        matched_in_name_.c_str());

                    const UINT num_in = waveInGetNumDevs();
                    UINT alt_id = WAVE_MAPPER;
                    std::string alt_name = "WAVE_MAPPER";
                    for (UINT id = 0; id < num_in; ++id) {
                        if (id == in_dev_id_) continue;
                        WAVEINCAPSA caps{};
                        if (waveInGetDevCapsA(id, &caps, sizeof(caps)) == MMSYSERR_NOERROR) {
                            alt_id = id;
                            alt_name = caps.szPname;
                            break;
                        }
                    }
                    if (alt_id != in_dev_id_ && open_capture_device(alt_id)) {
                        matched_in_name_ = alt_name;
                        std::printf("[PS5Buddy][INFO] Automatyczne przelaczenie mikrofonu na: %s\n",
                                    alt_name.c_str());
                        std::fflush(stdout);
                    }
                }
            }
        }
    }

    void playback_loop() {
        HANDLE waits[2] = {stop_event_, out_event_};
        while (running_.load()) {
            const DWORD r = WaitForMultipleObjects(2, waits, FALSE, 200);
            if (r == WAIT_OBJECT_0 || !running_.load()) {
                break;
            }
            for (size_t i = 0; i < out_hdrs_.size(); ++i) {
                if (out_hdrs_[i].dwFlags & WHDR_DONE) {
                    std::fill(out_bufs_[i].begin(), out_bufs_[i].end(), int16_t{0});
                    if (on_playback_) {
                        on_playback_(out_bufs_[i].data(), cfg_.period_frames);
                    }
                    if (running_.load()) {
                        waveOutWrite(h_out_, &out_hdrs_[i], sizeof(WAVEHDR));
                    }
                }
            }
        }
    }

    void cleanup_handles() {
        close_capture_device();
        if (h_out_) {
            waveOutReset(h_out_);
            for (auto& hdr : out_hdrs_) {
                waveOutUnprepareHeader(h_out_, &hdr, sizeof(WAVEHDR));
            }
            waveOutClose(h_out_);
            h_out_ = nullptr;
        }
        if (stop_event_) { CloseHandle(stop_event_); stop_event_ = nullptr; }
        if (in_event_)   { CloseHandle(in_event_);   in_event_ = nullptr; }
        if (out_event_)  { CloseHandle(out_event_);  out_event_ = nullptr; }
        in_hdrs_.clear();
        in_bufs_.clear();
        out_hdrs_.clear();
        out_bufs_.clear();
    }

    AudioDeviceConfig cfg_{};
    CaptureCallback on_capture_;
    PlaybackCallback on_playback_;
    UINT in_dev_id_ = WAVE_MAPPER;
    HWAVEIN h_in_ = nullptr;
    HWAVEOUT h_out_ = nullptr;
    HANDLE stop_event_ = nullptr;
    HANDLE in_event_ = nullptr;
    HANDLE out_event_ = nullptr;
    std::vector<WAVEHDR> in_hdrs_;
    std::vector<std::vector<int16_t>> in_bufs_;
    std::vector<WAVEHDR> out_hdrs_;
    std::vector<std::vector<int16_t>> out_bufs_;
    std::atomic<bool> running_{false};
    std::thread capture_thread_;
    std::thread playback_thread_;
    std::string matched_in_name_;
    std::string matched_out_name_;
};

#elif defined(__linux__) && defined(PS5BUDDY_USE_ALSA)

class AlsaAudioDevice final : public IAudioDevice {
public:
    ~AlsaAudioDevice() override { stop(); }

    bool start(const AudioDeviceConfig& cfg,
               CaptureCallback on_capture,
               PlaybackCallback on_playback) override {
        stop();
        cfg_ = cfg;
        on_capture_ = std::move(on_capture);
        on_playback_ = std::move(on_playback);

        const char* dev = "default";
        if (snd_pcm_open(&cap_, dev, SND_PCM_STREAM_CAPTURE, 0) < 0) {
            return false;
        }
        if (snd_pcm_open(&play_, dev, SND_PCM_STREAM_PLAYBACK, 0) < 0) {
            snd_pcm_close(cap_);
            cap_ = nullptr;
            return false;
        }

        if (snd_pcm_set_params(cap_, SND_PCM_FORMAT_S16_LE, SND_PCM_ACCESS_RW_INTERLEAVED,
                               cfg.capture_channels, cfg.sample_rate, 1, 40000) < 0 ||
            snd_pcm_set_params(play_, SND_PCM_FORMAT_S16_LE, SND_PCM_ACCESS_RW_INTERLEAVED,
                               cfg.playback_channels, cfg.sample_rate, 1, 40000) < 0) {
            stop();
            return false;
        }

        running_.store(true);
        cap_thread_ = std::thread([this]() {
            std::vector<int16_t> buf(cfg_.period_frames * cfg_.capture_channels, 0);
            while (running_.load()) {
                snd_pcm_sframes_t n = snd_pcm_readi(cap_, buf.data(), cfg_.period_frames);
                if (n < 0) {
                    snd_pcm_recover(cap_, static_cast<int>(n), 1);
                } else if (n > 0 && on_capture_) {
                    on_capture_(buf.data(), static_cast<size_t>(n));
                }
            }
        });
        play_thread_ = std::thread([this]() {
            std::vector<int16_t> buf(cfg_.period_frames * cfg_.playback_channels, 0);
            while (running_.load()) {
                std::fill(buf.begin(), buf.end(), 0);
                if (on_playback_) {
                    on_playback_(buf.data(), cfg_.period_frames);
                }
                snd_pcm_sframes_t n = snd_pcm_writei(play_, buf.data(), cfg_.period_frames);
                if (n < 0) {
                    snd_pcm_recover(play_, static_cast<int>(n), 1);
                }
            }
        });
        return true;
    }

    void stop() override {
        running_.store(false);
        if (cap_thread_.joinable()) cap_thread_.join();
        if (play_thread_.joinable()) play_thread_.join();
        if (cap_) { snd_pcm_close(cap_); cap_ = nullptr; }
        if (play_) { snd_pcm_close(play_); play_ = nullptr; }
    }

    std::string backend_name() const override { return "alsa"; }

private:
    AudioDeviceConfig cfg_{};
    CaptureCallback on_capture_;
    PlaybackCallback on_playback_;
    snd_pcm_t* cap_ = nullptr;
    snd_pcm_t* play_ = nullptr;
    std::atomic<bool> running_{false};
    std::thread cap_thread_;
    std::thread play_thread_;
};

#elif defined(__FreeBSD__)

class OssAudioDevice final : public IAudioDevice {
public:
    ~OssAudioDevice() override { stop(); }

    bool start(const AudioDeviceConfig& cfg,
               CaptureCallback on_capture,
               PlaybackCallback on_playback) override {
        stop();
        cfg_ = cfg;
        on_capture_ = std::move(on_capture);
        on_playback_ = std::move(on_playback);

        fd_ = ::open("/dev/dsp", O_RDWR);
        if (fd_ < 0) {
            return false;
        }
        int fmt = AFMT_S16_LE;
        int ch = cfg.capture_channels;
        int rate = static_cast<int>(cfg.sample_rate);
        ::ioctl(fd_, SNDCTL_DSP_SETFMT, &fmt);
        ::ioctl(fd_, SNDCTL_DSP_CHANNELS, &ch);
        ::ioctl(fd_, SNDCTL_DSP_SPEED, &rate);

        running_.store(true);
        io_thread_ = std::thread([this]() {
            std::vector<int16_t> in_buf(cfg_.period_frames * cfg_.capture_channels, 0);
            std::vector<int16_t> out_buf(cfg_.period_frames * cfg_.playback_channels, 0);
            while (running_.load()) {
                const ssize_t r = ::read(fd_, in_buf.data(), in_buf.size() * sizeof(int16_t));
                if (r > 0 && on_capture_) {
                    on_capture_(in_buf.data(), static_cast<size_t>(r) / (sizeof(int16_t) * cfg_.capture_channels));
                }
                std::fill(out_buf.begin(), out_buf.end(), 0);
                if (on_playback_) {
                    on_playback_(out_buf.data(), cfg_.period_frames);
                }
                (void)::write(fd_, out_buf.data(), out_buf.size() * sizeof(int16_t));
            }
        });
        return true;
    }

    void stop() override {
        running_.store(false);
        if (io_thread_.joinable()) io_thread_.join();
        if (fd_ >= 0) { ::close(fd_); fd_ = -1; }
    }

    std::string backend_name() const override { return "freebsd-oss"; }

private:
    AudioDeviceConfig cfg_{};
    CaptureCallback on_capture_;
    PlaybackCallback on_playback_;
    int fd_ = -1;
    std::atomic<bool> running_{false};
    std::thread io_thread_;
};

#endif

// UDP Microphone Receiver + Native Playback Audio Device (designed for PS5 prospero-win, where
// wineps5.prx provides eRender playback via libSceAudioOut while capture arrives over UDP from
// native PS5 `ps5_mic_bridge.elf` / libSceAudioIn on 127.0.0.1:24001 or LAN test sender).
class UdpMicAudioDevice final : public IAudioDevice {
public:
    explicit UdpMicAudioDevice(uint16_t port) : port_(port) {}
    ~UdpMicAudioDevice() override { stop(); }

    bool start(const AudioDeviceConfig& cfg,
               CaptureCallback on_capture,
               PlaybackCallback on_playback) override {
        stop();
        cfg_ = cfg;
        if (cfg.mic_udp_port != 0) port_ = cfg.mic_udp_port;
        on_capture_ = std::move(on_capture);
        on_playback_ = std::move(on_playback);

#if defined(_WIN32)
        static std::once_flag wsa_once;
        std::call_once(wsa_once, []() {
            WSADATA wsa{};
            (void)WSAStartup(MAKEWORD(2, 2), &wsa);
        });
#endif

        sock_ = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (sock_ == kInvalidUdpSock) {
            return false;
        }
        int reuse = 1;
        setsockopt(sock_, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
        addr.sin_port = htons(port_);
        if (::bind(sock_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
            close_udp_sock();
            return false;
        }

        // Mark running BEFORE starting playback/capture threads so play_thread_ never exits immediately
        running_.store(true);

        // Open native playback (WinMM waveOut -> wineps5.prx -> PS5 libSceAudioOut) if available
        open_playback();

        udp_thread_ = std::thread([this]() { udp_capture_loop(); });
        if (!has_native_playback_) {
            null_play_thread_ = std::thread([this]() { null_playback_loop(); });
        }
        return true;
    }

    void stop() override {
        running_.store(false);
#if defined(_WIN32)
        if (stop_event_) SetEvent(stop_event_);
#endif
        close_udp_sock();
        if (udp_thread_.joinable()) udp_thread_.join();
        if (play_thread_.joinable()) play_thread_.join();
        if (null_play_thread_.joinable()) null_play_thread_.join();
        close_playback();
    }

    std::string backend_name() const override {
        return "udp-mic(:" + std::to_string(port_) + ") + " +
               (has_native_playback_ ? ("winmm-out[" + matched_out_name_ + "]") : "null-out");
    }

private:
#if defined(_WIN32)
    using UdpSock = SOCKET;
    static constexpr UdpSock kInvalidUdpSock = INVALID_SOCKET;
#else
    using UdpSock = int;
    static constexpr UdpSock kInvalidUdpSock = -1;
#endif

    void close_udp_sock() {
        if (sock_ != kInvalidUdpSock) {
#if defined(_WIN32)
            closesocket(sock_);
#else
            ::close(sock_);
#endif
            sock_ = kInvalidUdpSock;
        }
    }

    void open_playback() {
        has_native_playback_ = false;
#if defined(_WIN32)
        if (waveOutGetNumDevs() == 0) return;
        stop_event_ = CreateEventA(nullptr, TRUE, FALSE, nullptr);
        out_event_ = CreateEventA(nullptr, FALSE, FALSE, nullptr);

        UINT out_dev_id = WAVE_MAPPER;
        matched_out_name_ = "WAVE_MAPPER (PS5/default)";
        if (!cfg_.output_device_hint.empty()) {
            const UINT n = waveOutGetNumDevs();
            for (UINT i = 0; i < n; ++i) {
                WAVEOUTCAPSA caps{};
                if (waveOutGetDevCapsA(i, &caps, sizeof(caps)) == MMSYSERR_NOERROR &&
                    contains_case_insensitive(caps.szPname, cfg_.output_device_hint)) {
                    out_dev_id = i;
                    matched_out_name_ = caps.szPname;
                    break;
                }
            }
        }

        WAVEFORMATEX out_fmt{};
        out_fmt.wFormatTag = WAVE_FORMAT_PCM;
        out_fmt.nChannels = cfg_.playback_channels;
        out_fmt.nSamplesPerSec = cfg_.sample_rate;
        out_fmt.wBitsPerSample = 16;
        out_fmt.nBlockAlign = static_cast<WORD>(out_fmt.nChannels * 2);
        out_fmt.nAvgBytesPerSec = out_fmt.nSamplesPerSec * out_fmt.nBlockAlign;

        if (waveOutOpen(&h_out_, out_dev_id, &out_fmt,
                        reinterpret_cast<DWORD_PTR>(out_event_), 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
            if (out_dev_id == WAVE_MAPPER ||
                waveOutOpen(&h_out_, WAVE_MAPPER, &out_fmt,
                            reinterpret_cast<DWORD_PTR>(out_event_), 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
                close_playback();
                return;
            }
        }

        constexpr size_t kNumBufs = 5;
        out_bufs_.assign(kNumBufs, std::vector<int16_t>(cfg_.period_frames * cfg_.playback_channels, 0));
        out_hdrs_.assign(kNumBufs, WAVEHDR{});
        for (size_t i = 0; i < kNumBufs; ++i) {
            out_hdrs_[i].lpData = reinterpret_cast<LPSTR>(out_bufs_[i].data());
            out_hdrs_[i].dwBufferLength = static_cast<DWORD>(out_bufs_[i].size() * sizeof(int16_t));
            waveOutPrepareHeader(h_out_, &out_hdrs_[i], sizeof(WAVEHDR));
            waveOutWrite(h_out_, &out_hdrs_[i], sizeof(WAVEHDR));
        }

        has_native_playback_ = true;
        play_thread_ = std::thread([this]() {
            HANDLE waits[2] = {stop_event_, out_event_};
            while (running_.load()) {
                const DWORD r = WaitForMultipleObjects(2, waits, FALSE, 200);
                if (r == WAIT_OBJECT_0 || !running_.load()) break;
                for (size_t i = 0; i < out_hdrs_.size(); ++i) {
                    if (out_hdrs_[i].dwFlags & WHDR_DONE) {
                        std::fill(out_bufs_[i].begin(), out_bufs_[i].end(), int16_t{0});
                        if (on_playback_) on_playback_(out_bufs_[i].data(), cfg_.period_frames);
                        if (running_.load()) waveOutWrite(h_out_, &out_hdrs_[i], sizeof(WAVEHDR));
                    }
                }
            }
        });
#endif
    }

    void close_playback() {
#if defined(_WIN32)
        if (h_out_) {
            waveOutReset(h_out_);
            for (auto& hdr : out_hdrs_) waveOutUnprepareHeader(h_out_, &hdr, sizeof(WAVEHDR));
            waveOutClose(h_out_);
            h_out_ = nullptr;
        }
        if (stop_event_) { CloseHandle(stop_event_); stop_event_ = nullptr; }
        if (out_event_)  { CloseHandle(out_event_);  out_event_ = nullptr; }
        out_hdrs_.clear();
        out_bufs_.clear();
#endif
        has_native_playback_ = false;
    }

    void null_playback_loop() {
        std::vector<int16_t> buf(cfg_.period_frames * cfg_.playback_channels, 0);
        const auto period = std::chrono::microseconds(
            (static_cast<int64_t>(cfg_.period_frames) * 1000000LL) / std::max<uint32_t>(1, cfg_.sample_rate));
        auto next_tick = std::chrono::steady_clock::now();
        while (running_.load()) {
            std::fill(buf.begin(), buf.end(), int16_t{0});
            if (on_playback_) on_playback_(buf.data(), cfg_.period_frames);
            next_tick += period;
            std::this_thread::sleep_until(next_tick);
        }
    }

    void udp_capture_loop() {
        std::vector<uint8_t> pkt(8192);
        std::vector<int16_t> silence(cfg_.period_frames * cfg_.capture_channels, 0);
        std::vector<int16_t> converted(cfg_.period_frames * 8 * cfg_.capture_channels, 0);
        std::unique_ptr<AudioResampler> rs;
        uint32_t rs_in_rate = 0;
        uint16_t rs_in_ch = 0;

        const auto idle_period = std::chrono::microseconds(
            (static_cast<int64_t>(cfg_.period_frames) * 1000000LL) /
            std::max<uint32_t>(1, cfg_.sample_rate));
        auto last_rx = std::chrono::steady_clock::now() - std::chrono::seconds(1);
        auto next_idle_tick = std::chrono::steady_clock::now();

        while (running_.load()) {
            bool readable = false;
#if defined(_WIN32)
            WSAPOLLFD pfd{};
            pfd.fd = sock_;
            pfd.events = POLLIN;
            readable = (WSAPoll(&pfd, 1, 10) > 0 && (pfd.revents & POLLIN));
#else
            pollfd pfd{};
            pfd.fd = sock_;
            pfd.events = POLLIN;
            readable = (::poll(&pfd, 1, 10) > 0 && (pfd.revents & POLLIN));
#endif
            if (!running_.load()) break;

            if (readable) {
                const int n = ::recvfrom(sock_, reinterpret_cast<char*>(pkt.data()),
                                         static_cast<int>(pkt.size()), 0, nullptr, nullptr);
                if (n >= static_cast<int>(sizeof(Ps5MicUdpHeader)) &&
                    std::memcmp(pkt.data(), "PS5M", 4) == 0) {
                    Ps5MicUdpHeader hdr{};
                    std::memcpy(&hdr, pkt.data(), sizeof(hdr));
                    const size_t payload_bytes = static_cast<size_t>(n) - sizeof(hdr);
                    const uint16_t ch = std::clamp<uint16_t>(hdr.channels, 1, 2);
                    const uint32_t rate = (hdr.sample_rate >= 8000 && hdr.sample_rate <= 96000)
                                              ? hdr.sample_rate : 24000;
                    const size_t max_frames = payload_bytes / (sizeof(int16_t) * ch);
                    const size_t frames = std::min<size_t>(hdr.frame_count, max_frames);

                    if (frames > 0 && on_capture_) {
                        last_rx = std::chrono::steady_clock::now();
                        next_idle_tick = last_rx + std::chrono::milliseconds(300);
                        if (hdr.flags & kPs5MicFlagMuted) {
                            const size_t out_f = (frames * cfg_.sample_rate) / rate;
                            if (converted.size() < out_f * cfg_.capture_channels) {
                                converted.resize(out_f * cfg_.capture_channels, 0);
                            }
                            std::fill_n(converted.begin(), out_f * cfg_.capture_channels, int16_t{0});
                            on_capture_(converted.data(), out_f);
                        } else {
                            if (!rs || rs_in_rate != rate || rs_in_ch != ch) {
                                rs = std::make_unique<AudioResampler>(
                                    rate, ch, cfg_.sample_rate, cfg_.capture_channels);
                                rs_in_rate = rate;
                                rs_in_ch = ch;
                            }
                            const size_t est_out = (frames * cfg_.sample_rate) / rate + 32;
                            if (converted.size() < est_out * cfg_.capture_channels) {
                                converted.resize(est_out * cfg_.capture_channels, 0);
                            }
                            const auto* pcm = reinterpret_cast<const int16_t*>(pkt.data() + sizeof(hdr));
                            const size_t out_f = rs->process(pcm, frames, converted.data(), est_out);
                            if (out_f > 0) {
                                on_capture_(converted.data(), out_f);
                            }
                        }
                    }
                }
            } else {
                // Keep 7.5 Hz Haru-4B cadence ticking strictly at 1.0x real-time ONLY when no UDP sender is active
                // (>300 ms silence gap so 133.3 ms bursts from --mode forward never trigger fake silence injection!)
                const auto now = std::chrono::steady_clock::now();
                if (now - last_rx >= std::chrono::milliseconds(300) && now >= next_idle_tick) {
                    int emitted = 0;
                    while (now >= next_idle_tick && emitted < 2) {
                        if (on_capture_) {
                            on_capture_(silence.data(), cfg_.period_frames);
                        }
                        next_idle_tick += idle_period;
                        ++emitted;
                    }
                    if (now - next_idle_tick > std::chrono::milliseconds(100)) {
                        next_idle_tick = now + idle_period;
                    }
                }
            }
        }
    }

    uint16_t port_ = 24001;
    AudioDeviceConfig cfg_{};
    CaptureCallback on_capture_;
    PlaybackCallback on_playback_;
    UdpSock sock_ = kInvalidUdpSock;
    std::atomic<bool> running_{false};
    bool has_native_playback_ = false;
    std::thread udp_thread_;
    std::thread play_thread_;
    std::thread null_play_thread_;
    std::string matched_out_name_;
#if defined(_WIN32)
    HWAVEOUT h_out_ = nullptr;
    HANDLE stop_event_ = nullptr;
    HANDLE out_event_ = nullptr;
    std::vector<WAVEHDR> out_hdrs_;
    std::vector<std::vector<int16_t>> out_bufs_;
#endif
};

} // namespace

std::unique_ptr<IAudioDevice> create_audio_device(bool use_null_device, uint16_t mic_udp_port) {
    if (use_null_device) {
        return std::make_unique<NullAudioDevice>();
    }
    if (mic_udp_port > 0) {
        return std::make_unique<UdpMicAudioDevice>(mic_udp_port);
    }
#if defined(_WIN32)
    // On PS5 prospero-win, wineps5.prx exposes playback (eRender) with 0 capture devices:
    // automatically fall back to UDP mic (:24001) + native WinMM playback instead of failing startup!
    if (waveInGetNumDevs() == 0) {
        std::printf("[PS5Buddy] No WinMM capture devices detected (PS5 prospero-win?); "
                    "using UDP mic on :24001 + native playback\n");
        return std::make_unique<UdpMicAudioDevice>(uint16_t{24001});
    }
    return std::make_unique<WinMmAudioDevice>();
#elif defined(__linux__) && defined(PS5BUDDY_USE_ALSA)
    return std::make_unique<AlsaAudioDevice>();
#elif defined(__FreeBSD__)
    return std::make_unique<OssAudioDevice>();
#else
    return std::make_unique<NullAudioDevice>();
#endif
}

} // namespace ps5buddy
