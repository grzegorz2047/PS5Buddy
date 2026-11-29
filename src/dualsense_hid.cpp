#include "ps5buddy/dualsense_hid.hpp"

#include <cstring>

#if defined(_WIN32)
#include <windows.h>
#include <hidsdi.h>
#include <setupapi.h>
#elif defined(__linux__)
#include <errno.h>
#include <fcntl.h>
#include <linux/hidraw.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <cstdio>
#elif defined(__FreeBSD__)
#include <fcntl.h>
#include <unistd.h>
#endif

namespace ps5buddy {

DualSenseInputState parse_dualsense_input_report(const uint8_t* data, size_t len) {
    DualSenseInputState st{};
    if (!data || len < 11) {
        return st;
    }

    uint8_t buttons2 = 0;
    if (data[0] == kDsUsbInputReportId && len >= 11) {
        // USB Report 0x01: [0]=ID, [1..4]=sticks, [5..6]=triggers, [7]=seq, [8..10]=buttons[0..2]
        buttons2 = data[10];
        st.valid = true;
    } else if (data[0] == kDsBtInputReportId && len >= 12) {
        // Bluetooth Report 0x31: [0]=ID, [1]=BT header, [2..11]=same layout shifted by +1 byte
        buttons2 = data[11];
        st.valid = true;
    } else {
        return st;
    }

    st.ps_button = (buttons2 & kDsButtons2PsHome) != 0;
    st.touchpad_click = (buttons2 & kDsButtons2Touchpad) != 0;
    st.mute_button_pressed = (buttons2 & kDsButtons2MicMute) != 0;
    return st;
}

std::array<uint8_t, 48> build_dualsense_usb_mute_led_report(DualSenseMuteLed led, bool /*hw_mic_mute*/) {
    // Only set valid_flag1 BIT(0) (mute LED); leave power_save_control untouched so Windows
    // usbaudio.sys retains full control over the DualSense microphone hardware endpoint.
    std::array<uint8_t, 48> report{};
    report[0] = kDsUsbOutputReportId;          // 0x02: USB Output Report
    report[1] = 0x00;                          // valid_flag0: leave rumble/triggers untouched
    report[2] = kDsValidFlag1MicMuteLedEnable; // valid_flag1 BIT(0): apply mute LED byte only
    report[9] = static_cast<uint8_t>(led);     // 0x00=Off, 0x01=Solid Orange, 0x02=Pulsing
    return report;
}

#if defined(_WIN32)

struct DualSenseHid::Impl {
    HANDLE handle = INVALID_HANDLE_VALUE;
    HANDLE read_event = nullptr;
    OVERLAPPED read_ov{};
    uint8_t read_buf[128]{};
    DWORD input_report_len = 64;
    DWORD output_report_len = 48;
    bool read_pending = false;

    void start_async_read() {
        if (handle == INVALID_HANDLE_VALUE || read_pending) {
            return;
        }
        std::memset(&read_ov, 0, sizeof(read_ov));
        read_ov.hEvent = read_event;
        ResetEvent(read_event);
        DWORD bytes_read = 0;
        const DWORD req = (input_report_len <= sizeof(read_buf)) ? input_report_len : sizeof(read_buf);
        const BOOL ok = ReadFile(handle, read_buf, req, &bytes_read, &read_ov);
        if (ok) {
            // Completed immediately; signal event so poll picks it up cleanly
            SetEvent(read_event);
            read_pending = true;
        } else if (GetLastError() == ERROR_IO_PENDING) {
            read_pending = true;
        }
    }

    void close() {
        if (handle != INVALID_HANDLE_VALUE) {
            CancelIo(handle);
            CloseHandle(handle);
            handle = INVALID_HANDLE_VALUE;
        }
        if (read_event != nullptr) {
            CloseHandle(read_event);
            read_event = nullptr;
        }
        read_pending = false;
    }

    ~Impl() { close(); }
};

DualSenseHid::DualSenseHid() : impl_(std::make_unique<Impl>()) {}
DualSenseHid::~DualSenseHid() = default;

bool DualSenseHid::open() {
    close();

    GUID hid_guid{};
    HidD_GetHidGuid(&hid_guid);

    HDEVINFO dev_info = SetupDiGetClassDevsA(
        &hid_guid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (dev_info == INVALID_HANDLE_VALUE) {
        return false;
    }

    SP_DEVICE_INTERFACE_DATA if_data{};
    if_data.cbSize = sizeof(if_data);

    bool found = false;
    for (DWORD idx = 0; SetupDiEnumDeviceInterfaces(dev_info, nullptr, &hid_guid, idx, &if_data); ++idx) {
        DWORD required_size = 0;
        SetupDiGetDeviceInterfaceDetailA(dev_info, &if_data, nullptr, 0, &required_size, nullptr);
        if (required_size == 0) {
            continue;
        }

        std::array<uint8_t, 1024> detail_storage{};
        if (required_size > detail_storage.size()) {
            continue;
        }
        auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_A*>(detail_storage.data());
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_A);
        if (!SetupDiGetDeviceInterfaceDetailA(dev_info, &if_data, detail, required_size, nullptr, nullptr)) {
            continue;
        }

        HANDLE h = CreateFileA(
            detail->DevicePath,
            GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr,
            OPEN_EXISTING,
            FILE_FLAG_OVERLAPPED,
            nullptr);
        if (h == INVALID_HANDLE_VALUE) {
            continue;
        }

        HIDD_ATTRIBUTES attrs{};
        attrs.Size = sizeof(attrs);
        if (HidD_GetAttributes(h, &attrs) &&
            attrs.VendorID == kSonyVendorId &&
            (attrs.ProductID == kDualSenseProductId || attrs.ProductID == kDualSenseEdgeProductId)) {
            PHIDP_PREPARSED_DATA preparsed = nullptr;
            if (HidD_GetPreparsedData(h, &preparsed)) {
                HIDP_CAPS caps{};
                if (HidP_GetCaps(preparsed, &caps) == HIDP_STATUS_SUCCESS) {
                    impl_->input_report_len = caps.InputReportByteLength;
                    impl_->output_report_len = caps.OutputReportByteLength;
                }
                HidD_FreePreparsedData(preparsed);
            }
            impl_->handle = h;
            impl_->read_event = CreateEventA(nullptr, TRUE, FALSE, nullptr);
            impl_->start_async_read();
            found = true;
            break;
        }
        CloseHandle(h);
    }

    SetupDiDestroyDeviceInfoList(dev_info);
    prev_mute_pressed_ = false;
    return found;
}

void DualSenseHid::close() {
    if (impl_) {
        impl_->close();
    }
    prev_mute_pressed_ = false;
}

bool DualSenseHid::is_open() const noexcept {
    return impl_ && impl_->handle != INVALID_HANDLE_VALUE;
}

bool DualSenseHid::poll_mute_toggle_pressed() {
    if (!is_open()) {
        return false;
    }

    bool toggled = false;
    for (int iter = 0; iter < 8 && impl_->read_pending; ++iter) {
        if (WaitForSingleObject(impl_->read_event, 0) != WAIT_OBJECT_0) {
            break;
        }
        DWORD transferred = 0;
        const BOOL ok = GetOverlappedResult(impl_->handle, &impl_->read_ov, &transferred, FALSE);
        impl_->read_pending = false;
        if (ok && transferred >= 11) {
            const auto st = parse_dualsense_input_report(impl_->read_buf, transferred);
            if (st.valid) {
                if (st.mute_button_pressed && !prev_mute_pressed_) {
                    toggled = true;
                }
                prev_mute_pressed_ = st.mute_button_pressed;
            }
        }
        impl_->start_async_read();
    }
    return toggled;
}

bool DualSenseHid::set_mute_led(DualSenseMuteLed led, bool hw_mic_mute) {
    if (!is_open()) {
        return false;
    }
    const auto report = build_dualsense_usb_mute_led_report(led, hw_mic_mute);
    // Windows HID requires WriteFile length to equal OutputReportByteLength
    std::array<uint8_t, 128> out{};
    const DWORD write_len = (impl_->output_report_len >= report.size() && impl_->output_report_len <= out.size())
                                ? impl_->output_report_len
                                : static_cast<DWORD>(report.size());
    std::memcpy(out.data(), report.data(), report.size());

    OVERLAPPED ov{};
    ov.hEvent = CreateEventA(nullptr, TRUE, FALSE, nullptr);
    DWORD written = 0;
    BOOL ok = WriteFile(impl_->handle, out.data(), write_len, &written, &ov);
    if (!ok && GetLastError() == ERROR_IO_PENDING) {
        if (WaitForSingleObject(ov.hEvent, 50) == WAIT_OBJECT_0) {
            ok = GetOverlappedResult(impl_->handle, &ov, &written, FALSE);
        } else {
            CancelIo(impl_->handle);
        }
    }
    if (ov.hEvent) {
        CloseHandle(ov.hEvent);
    }
    return ok != FALSE;
}

#elif defined(__linux__)

struct DualSenseHid::Impl {
    int fd = -1;
    void close() {
        if (fd >= 0) {
            ::close(fd);
            fd = -1;
        }
    }
    ~Impl() { close(); }
};

DualSenseHid::DualSenseHid() : impl_(std::make_unique<Impl>()) {}
DualSenseHid::~DualSenseHid() = default;

bool DualSenseHid::open() {
    close();
    for (int i = 0; i < 32; ++i) {
        char path[32];
        std::snprintf(path, sizeof(path), "/dev/hidraw%d", i);
        int fd = ::open(path, O_RDWR | O_NONBLOCK);
        if (fd < 0) {
            continue;
        }
        hidraw_devinfo info{};
        if (::ioctl(fd, HIDIOCGRAWINFO, &info) == 0 &&
            static_cast<uint16_t>(info.vendor) == kSonyVendorId &&
            (static_cast<uint16_t>(info.product) == kDualSenseProductId ||
             static_cast<uint16_t>(info.product) == kDualSenseEdgeProductId)) {
            impl_->fd = fd;
            prev_mute_pressed_ = false;
            return true;
        }
        ::close(fd);
    }
    return false;
}

void DualSenseHid::close() {
    if (impl_) {
        impl_->close();
    }
    prev_mute_pressed_ = false;
}

bool DualSenseHid::is_open() const noexcept {
    return impl_ && impl_->fd >= 0;
}

bool DualSenseHid::poll_mute_toggle_pressed() {
    if (!is_open()) {
        return false;
    }
    uint8_t buf[128];
    bool toggled = false;
    for (int iter = 0; iter < 16; ++iter) {
        const ssize_t n = ::read(impl_->fd, buf, sizeof(buf));
        if (n <= 0) {
            break;
        }
        const auto st = parse_dualsense_input_report(buf, static_cast<size_t>(n));
        if (st.valid) {
            if (st.mute_button_pressed && !prev_mute_pressed_) {
                toggled = true;
            }
            prev_mute_pressed_ = st.mute_button_pressed;
        }
    }
    return toggled;
}

bool DualSenseHid::set_mute_led(DualSenseMuteLed led, bool hw_mic_mute) {
    if (!is_open()) {
        return false;
    }
    const auto report = build_dualsense_usb_mute_led_report(led, hw_mic_mute);
    const ssize_t n = ::write(impl_->fd, report.data(), report.size());
    return n == static_cast<ssize_t>(report.size());
}

#else

// Portable POSIX/FreeBSD fallback (platform-specific HID can be wired to /dev/uhid* or SDK pad API)
struct DualSenseHid::Impl {};

DualSenseHid::DualSenseHid() : impl_(std::make_unique<Impl>()) {}
DualSenseHid::~DualSenseHid() = default;
bool DualSenseHid::open() { return false; }
void DualSenseHid::close() {}
bool DualSenseHid::is_open() const noexcept { return false; }
bool DualSenseHid::poll_mute_toggle_pressed() { return false; }
bool DualSenseHid::set_mute_led(DualSenseMuteLed, bool) { return false; }

#endif

} // namespace ps5buddy
