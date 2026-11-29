#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace ps5buddy {

// RFC 3174 SHA-1 & RFC 4648 Base64 helpers (zero external crypto/TLS libraries needed for LAN WS)
std::array<uint8_t, 20> sha1_digest(const uint8_t* data, size_t len);
std::string base64_encode(const uint8_t* data, size_t len);
bool base64_decode(const std::string& input, std::vector<uint8_t>& out);
std::string compute_ws_accept_key(const std::string& client_key_b64);

enum class WsOpcode : uint8_t {
    Continuation = 0x0,
    Text         = 0x1,
    Binary       = 0x2,
    Close        = 0x8,
    Ping         = 0x9,
    Pong         = 0xA,
};

struct WsFrame {
    bool fin = true;
    WsOpcode opcode = WsOpcode::Binary;
    std::vector<uint8_t> payload;
};

// Pure RFC 6455 framing encoder/decoder (unit-testable independently of sockets)
std::vector<uint8_t> encode_ws_client_frame(WsOpcode opcode,
                                            const uint8_t* payload,
                                            size_t len,
                                            uint32_t mask_key);

// Unmasked server-to-client RFC 6455 frame encoder (FIN=1, MASK=0)
std::vector<uint8_t> encode_ws_server_frame(WsOpcode opcode,
                                            const uint8_t* payload,
                                            size_t len);

// Attempts to parse one complete frame from `buffer`.
// Returns > 0 (number of bytes consumed from `buffer`) on success, 0 if more bytes needed, -1 on protocol error.
int parse_ws_frame(const uint8_t* buffer, size_t len, WsFrame& out_frame);

// Self-contained RFC 6455 WebSocket client over POSIX / WinSock2 TCP sockets.
class WebSocketClient {
public:
    WebSocketClient();
    ~WebSocketClient();

    WebSocketClient(const WebSocketClient&) = delete;
    WebSocketClient& operator=(const WebSocketClient&) = delete;

    bool connect(const std::string& host, uint16_t port, const std::string& path, int timeout_ms = 3000);
    void disconnect();
    bool is_connected() const noexcept;

    bool send_binary(const uint8_t* data, size_t len);
    bool send_text(const std::string& text);
    bool send_pong(const std::vector<uint8_t>& payload);

    // Polls for incoming frame up to `timeout_ms`.
    // Returns 1 if a frame was received into `out_frame`, 0 on timeout, -1 on disconnect/error.
    int recv_frame(WsFrame& out_frame, int timeout_ms);

private:
    bool send_all(const uint8_t* data, size_t len);
    int  recv_some(uint8_t* buf, size_t max_len, int timeout_ms);

    intptr_t sock_ = -1;
    std::vector<uint8_t> rx_buf_;
    uint32_t rng_state_ = 0x13579BDFu;
};

} // namespace ps5buddy
