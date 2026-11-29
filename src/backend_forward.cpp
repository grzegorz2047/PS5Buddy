#include "ps5buddy/audio_device.hpp"
#include "ps5buddy/backend.hpp"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace ps5buddy {

namespace {

// Streams captured 24 kHz mono PCM16 frames from a PC microphone (DualSense or headset)
// directly to a PS5 running `ps5buddy.exe --mode embedded --mic-udp 24001` using the
// fragmentation-free PS5M v1 UDP packet format (320 samples = 656 B per datagram).
class UdpForwardBackend final : public IDialogueBackend {
public:
    explicit UdpForwardBackend(DaemonConfig cfg) : cfg_(std::move(cfg)) {}
    ~UdpForwardBackend() override { stop(); }

    bool start(AudioOutputCallback /*on_audio_out*/,
               TextTranscriptCallback /*on_text_out*/,
               StateChangeCallback on_state_change) override {
        stop();
        on_state_change_ = std::move(on_state_change);

#if defined(_WIN32)
        static std::once_flag wsa_once;
        std::call_once(wsa_once, []() {
            WSADATA wsa{};
            (void)WSAStartup(MAKEWORD(2, 2), &wsa);
        });
#endif

        std::memset(&dst_, 0, sizeof(dst_));
        dst_.sin_family = AF_INET;
        dst_.sin_port = htons(cfg_.remote_port);
        if (::inet_pton(AF_INET, cfg_.remote_host.c_str(), &dst_.sin_addr) != 1) {
            addrinfo hints{};
            hints.ai_family = AF_INET;
            hints.ai_socktype = SOCK_DGRAM;
            addrinfo* res = nullptr;
            if (::getaddrinfo(cfg_.remote_host.c_str(), nullptr, &hints, &res) != 0 || !res) {
                std::fprintf(stderr, "[PS5Buddy][Forward] Failed to resolve host: %s\n", cfg_.remote_host.c_str());
                return false;
            }
            dst_.sin_addr = reinterpret_cast<sockaddr_in*>(res->ai_addr)->sin_addr;
            ::freeaddrinfo(res);
        }

        sock_ = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (sock_ == kInvalidSock) {
            std::fprintf(stderr, "[PS5Buddy][Forward] Failed to open UDP socket\n");
            return false;
        }

        seq_ = 0;
        state_.store(BackendState::Ready);
        if (on_state_change_) on_state_change_(BackendState::Ready);
        return true;
    }

    void stop() override {
        if (sock_ != kInvalidSock) {
#if defined(_WIN32)
            closesocket(sock_);
#else
            ::close(sock_);
#endif
            sock_ = kInvalidSock;
        }
        const BackendState prev = state_.exchange(BackendState::Disconnected);
        if (prev != BackendState::Disconnected && on_state_change_) {
            on_state_change_(BackendState::Disconnected);
        }
    }

    bool push_audio_frame(const int16_t* pcm24k_mono,
                          size_t sample_count,
                          bool /*speech_detected*/) override {
        if (!pcm24k_mono || sample_count == 0 || sock_ == kInvalidSock || state_.load() != BackendState::Ready) {
            return false;
        }

        // Send in <= 320-sample (13.3 ms / 656 B) UDP chunks to avoid Ethernet/Wi-Fi MTU fragmentation
        constexpr size_t kChunkSamples = 320;
        std::vector<uint8_t> pkt(sizeof(Ps5MicUdpHeader) + kChunkSamples * sizeof(int16_t));

        size_t offset = 0;
        while (offset < sample_count) {
            const size_t n = std::min<size_t>(kChunkSamples, sample_count - offset);
            Ps5MicUdpHeader hdr{};
            std::memcpy(hdr.magic, "PS5M", 4);
            hdr.seq = seq_++;
            hdr.flags = 0;
            hdr.sample_rate = kHaruSampleRate;
            hdr.channels = kHaruChannels;
            hdr.frame_count = static_cast<uint16_t>(n);

            const size_t payload_bytes = n * sizeof(int16_t);
            std::memcpy(pkt.data(), &hdr, sizeof(hdr));
            std::memcpy(pkt.data() + sizeof(hdr), pcm24k_mono + offset, payload_bytes);
            (void)::sendto(sock_, reinterpret_cast<const char*>(pkt.data()),
                           static_cast<int>(sizeof(hdr) + payload_bytes), 0,
                           reinterpret_cast<const sockaddr*>(&dst_), sizeof(dst_));
            offset += n;
        }
        return true;
    }

    void on_memory_pressure(bool /*low_memory*/) override {}
    BackendState state() const noexcept override { return state_.load(); }

    std::string name() const override {
        return "udp-forward (PS5M -> " + cfg_.remote_host + ":" + std::to_string(cfg_.remote_port) + ")";
    }

private:
#if defined(_WIN32)
    using SockT = SOCKET;
    static constexpr SockT kInvalidSock = INVALID_SOCKET;
#else
    using SockT = int;
    static constexpr SockT kInvalidSock = -1;
#endif

    DaemonConfig cfg_;
    StateChangeCallback on_state_change_;
    SockT sock_ = kInvalidSock;
    sockaddr_in dst_{};
    uint16_t seq_ = 0;
    std::atomic<BackendState> state_{BackendState::Disconnected};
};

} // namespace

std::unique_ptr<IDialogueBackend> create_udp_forward_backend(const DaemonConfig& cfg) {
    return std::make_unique<UdpForwardBackend>(cfg);
}

} // namespace ps5buddy
