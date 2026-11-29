#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>

namespace ps5buddy {

// Sony Interactive Entertainment USB IDs
constexpr uint16_t kSonyVendorId = 0x054C;
constexpr uint16_t kDualSenseProductId = 0x0CE6;
constexpr uint16_t kDualSenseEdgeProductId = 0x0DF2;

// DualSense HID report IDs (matching Linux drivers/hid/hid-playstation.c)
constexpr uint8_t kDsUsbInputReportId = 0x01;
constexpr uint8_t kDsBtInputReportId = 0x31;
constexpr uint8_t kDsUsbOutputReportId = 0x02;

// buttons[2] bitmasks in dualsense_input_report
constexpr uint8_t kDsButtons2PsHome = 0x01;
constexpr uint8_t kDsButtons2Touchpad = 0x02;
constexpr uint8_t kDsButtons2MicMute = 0x04; // BIT(2)

// Output report valid_flag1 bitmasks
constexpr uint8_t kDsValidFlag1MicMuteLedEnable = 0x01; // BIT(0)

enum class DualSenseMuteLed : uint8_t {
    Off     = 0x00, // Mic active (listening)
    On      = 0x01, // Solid orange (muted)
    Pulsing = 0x02, // Pulsing orange (reconnecting / standby / low-RAM guard)
};

struct DualSenseInputState {
    bool valid = false;
    bool ps_button = false;
    bool touchpad_click = false;
    bool mute_button_pressed = false;
};

// Pure protocol helpers (deterministically unit-testable without physical hardware)
DualSenseInputState parse_dualsense_input_report(const uint8_t* data, size_t len);
std::array<uint8_t, 48> build_dualsense_usb_mute_led_report(DualSenseMuteLed led, bool hw_mic_mute);

// Cross-platform DualSense HID controller interface for Mute button polling & orange LED feedback.
class DualSenseHid {
public:
    DualSenseHid();
    ~DualSenseHid();

    DualSenseHid(const DualSenseHid&) = delete;
    DualSenseHid& operator=(const DualSenseHid&) = delete;

    // Attempts to open a connected DualSense / DualSense Edge controller.
    // Returns false cleanly if no controller is attached.
    bool open();
    void close();
    bool is_open() const noexcept;

    // Non-blocking poll; returns true once per physical press of the Mute button (rising edge).
    bool poll_mute_toggle_pressed();

    // Updates the orange microphone mute LED on the controller (USB Report 0x02).
    bool set_mute_led(DualSenseMuteLed led, bool hw_mic_mute);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    bool prev_mute_pressed_ = false;
};

} // namespace ps5buddy
