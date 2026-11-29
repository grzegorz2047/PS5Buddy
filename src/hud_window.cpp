#include "ps5buddy/hud_window.hpp"
#include "ps5buddy/i18n.hpp"
#include "ps5buddy/qr_code.hpp"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#endif

namespace ps5buddy {

#if defined(_WIN32)

namespace {

std::wstring utf8_to_wide(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
    return out;
}

const char* state_label_utf8(BackendState st, const HudStrings& tr) {
    switch (st) {
        case BackendState::Disconnected:     return tr.state_disconnected;
        case BackendState::Connecting:       return tr.state_loading;
        case BackendState::Ready:            return tr.state_ready;
        case BackendState::StandbyLowMemory: return tr.state_standby;
    }
    return tr.state_unknown;
}

COLORREF state_color(BackendState st) {
    switch (st) {
        case BackendState::Ready:            return RGB(46, 204, 113);
        case BackendState::Connecting:       return RGB(241, 196, 15);
        case BackendState::StandbyLowMemory: return RGB(230, 126, 34);
        case BackendState::Disconnected:     return RGB(231, 76, 60);
    }
    return RGB(160, 160, 160);
}

void fill_rounded_panel(HDC dc, const RECT& r, COLORREF fill, COLORREF border, int radius = 16) {
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 2, border);
    HGDIOBJ old_br = SelectObject(dc, br);
    HGDIOBJ old_pen = SelectObject(dc, pen);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, radius, radius);
    SelectObject(dc, old_br);
    SelectObject(dc, old_pen);
    DeleteObject(br);
    DeleteObject(pen);
}

void draw_meter(HDC dc, const RECT& r, float rms, COLORREF bar_col,
                HFONT font, const wchar_t* label, const wchar_t* badge) {
    fill_rounded_panel(dc, r, RGB(24, 30, 44), RGB(46, 58, 82), 12);

    RECT lbl_r = {r.left + 16, r.top + 8, r.right - 16, r.top + 38};
    SetTextColor(dc, RGB(210, 222, 240));
    SelectObject(dc, font);
    DrawTextW(dc, label, -1, &lbl_r, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    DrawTextW(dc, badge, -1, &lbl_r, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

    const int bar_left = r.left + 16;
    const int bar_right = r.right - 16;
    const int bar_top = r.top + 44;
    const int bar_bottom = r.bottom - 14;
    RECT track = {bar_left, bar_top, bar_right, bar_bottom};
    fill_rounded_panel(dc, track, RGB(12, 16, 26), RGB(38, 48, 68), 8);

    // Map RMS [0.0 .. 0.15] onto [0% .. 100%] smoothly
    const float norm = std::clamp(rms / 0.12f, 0.0f, 1.0f);
    const int fill_w = static_cast<int>(static_cast<float>(bar_right - bar_left - 4) * norm);
    if (fill_w > 4) {
        RECT fill_r = {bar_left + 2, bar_top + 2, bar_left + 2 + fill_w, bar_bottom - 2};
        HBRUSH br = CreateSolidBrush(bar_col);
        FillRect(dc, &fill_r, br);
        DeleteObject(br);
    }
}

} // namespace

struct HudWindow::Impl {
    std::mutex mu;
    HudSnapshot snap{};
    std::deque<std::string> lines;
    std::string active_speaker;
    std::string active_line;
    std::string ui_lang = detect_console_language().code;
    std::string status_line = hud_strings_for(ui_lang).waiting_model;
    uint64_t last_token_tick_ms = 0;

    bool fullscreen = false;
    std::string title = "PS5Buddy - Haru-4B Live";
    std::atomic<bool> running{false};
    std::atomic<bool> close_req{false};
    HWND hwnd = nullptr;
    std::thread ui_thread;

    // Cached GDI fonts (created on UI thread)
    HFONT font_title = nullptr;
    HFONT font_badge = nullptr;
    HFONT font_meta = nullptr;
    HFONT font_transcript = nullptr;
    HFONT font_qr_step = nullptr;

    // Cached QR code for TV setup card (re-encoded only when setup_url changes)
    std::string cached_qr_url;
    QrCode cached_qr;

    void create_fonts() {
        font_title = CreateFontW(38, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                                 DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                 CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
        font_badge = CreateFontW(26, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                 DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                 CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
        font_meta = CreateFontW(22, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Consolas");
        font_transcript = CreateFontW(40, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                      DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                      CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
        font_qr_step = CreateFontW(24, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                   DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                   CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    }

    void destroy_fonts() {
        if (font_title) { DeleteObject(font_title); font_title = nullptr; }
        if (font_badge) { DeleteObject(font_badge); font_badge = nullptr; }
        if (font_meta) { DeleteObject(font_meta); font_meta = nullptr; }
        if (font_transcript) { DeleteObject(font_transcript); font_transcript = nullptr; }
        if (font_qr_step) { DeleteObject(font_qr_step); font_qr_step = nullptr; }
    }

    void paint(HWND wnd) {
        PAINTSTRUCT ps{};
        HDC screen_dc = BeginPaint(wnd, &ps);
        RECT rc{};
        GetClientRect(wnd, &rc);
        const int w = std::max<int>(1, rc.right - rc.left);
        const int h = std::max<int>(1, rc.bottom - rc.top);

        // Double-buffer in offscreen DIB/bitmap to eliminate any flicker on PS5 VideoOut
        HDC dc = CreateCompatibleDC(screen_dc);
        HBITMAP bmp = CreateCompatibleBitmap(screen_dc, w, h);
        HGDIOBJ old_bmp = SelectObject(dc, bmp);

        HBRUSH bg = CreateSolidBrush(RGB(11, 15, 25));
        FillRect(dc, &rc, bg);
        DeleteObject(bg);
        SetBkMode(dc, TRANSPARENT);

        HudSnapshot s;
        std::vector<std::string> recent;
        std::string cur_line;
        std::string status_msg;
        std::string lang_snap;
        {
            std::lock_guard<std::mutex> lk(mu);
            s = snap;
            recent.assign(lines.begin(), lines.end());
            cur_line = active_line;
            status_msg = status_line;
            lang_snap = ui_lang;
        }
        const HudStrings& tr = hud_strings_for(lang_snap);
        if (!cur_line.empty()) {
            recent.push_back(cur_line);
        }

        const int pad = 32;

        // 1. Header bar
        RECT hdr = {pad, pad, w - pad, pad + 88};
        fill_rounded_panel(dc, hdr, RGB(18, 24, 38), RGB(52, 72, 110), 16);

        SelectObject(dc, font_title);
        SetTextColor(dc, RGB(240, 246, 255));
        RECT title_r = {hdr.left + 24, hdr.top + 14, hdr.right - 360, hdr.bottom - 14};
        const std::wstring wtitle = utf8_to_wide(
            s.model_label.empty() ? "PS5Buddy \xC2\xB7 Haru-4B (PS5 RADV Vulkan)" : ("PS5Buddy \xC2\xB7 " + s.model_label));
        DrawTextW(dc, wtitle.c_str(), -1, &title_r, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        // Status pill on top-right
        RECT pill = {hdr.right - 330, hdr.top + 18, hdr.right - 20, hdr.bottom - 18};
        const COLORREF scol = s.phone_call_active ? RGB(34, 197, 94) : state_color(s.state);
        fill_rounded_panel(dc, pill, RGB(16, 22, 34), scol, 24);
        SelectObject(dc, font_badge);
        SetTextColor(dc, scol);
        const std::wstring wstate = utf8_to_wide(s.phone_call_active ? tr.phone_call_live : state_label_utf8(s.state, tr));
        DrawTextW(dc, wstate.c_str(), -1, &pill, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        // 2. Audio Meters row (MIC IN | HARU-4B OUT)
        const int meters_top = hdr.bottom + 20;
        const int meters_h = 84;
        const int half_w = (w - pad * 2 - 20) / 2;
        RECT mic_r = {pad, meters_top, pad + half_w, meters_top + meters_h};
        RECT ai_r = {pad + half_w + 20, meters_top, w - pad, meters_top + meters_h};

        const std::wstring wmic_state = utf8_to_wide(s.muted ? tr.mic_muted : (s.mic_voice ? tr.mic_voice : tr.mic_idle));
        wchar_t mic_badge[96];
        std::swprintf(mic_badge, 96, L"%ls  (%.3f)", wmic_state.c_str(), s.mic_rms);
        const std::wstring wmic_lbl = utf8_to_wide(s.phone_call_active ? tr.mic_label_phone : tr.mic_label_udp);
        draw_meter(dc, mic_r, s.muted ? 0.0f : s.mic_rms,
                   s.muted ? RGB(231, 76, 60) : (s.mic_voice ? RGB(46, 204, 113) : RGB(52, 152, 219)),
                   font_badge, wmic_lbl.c_str(), mic_badge);

        const std::wstring wai_state = utf8_to_wide(s.ai_speaking ? tr.ai_speaking : tr.ai_listening);
        wchar_t ai_badge[96];
        std::swprintf(ai_badge, 96, L"%ls  (%.3f)", wai_state.c_str(), s.ai_rms);
        const std::wstring wai_lbl = utf8_to_wide(tr.ai_output_label);
        draw_meter(dc, ai_r, s.ai_rms,
                   s.ai_speaking ? RGB(155, 89, 182) : RGB(80, 110, 160),
                   font_badge, wai_lbl.c_str(), ai_badge);

        // 3. Large Live Transcript Panel (+ right-side Phone Setup QR Card when web call server is enabled)
        const int footer_h = 56;
        const int main_top = meters_top + meters_h + 20;
        const int main_bottom = h - pad - footer_h - 14;
        const bool show_qr_panel = (!s.setup_url.empty() && w >= 960);
        const int qr_panel_w = show_qr_panel ? std::min<int>(430, (w - pad * 2) / 3) : 0;
        const int trans_right = show_qr_panel ? (w - pad - qr_panel_w - 20) : (w - pad);

        RECT trans_r = {pad, main_top, trans_right, main_bottom};
        fill_rounded_panel(dc, trans_r, RGB(15, 20, 32), RGB(44, 58, 86), 16);

        RECT trans_hdr = {trans_r.left + 24, trans_r.top + 14, trans_r.right - 24, trans_r.top + 50};
        SelectObject(dc, font_badge);
        SetTextColor(dc, RGB(126, 178, 255));
        const std::wstring wtrans_hdr = utf8_to_wide(tr.live_transcription);
        DrawTextW(dc, wtrans_hdr.c_str(), -1, &trans_hdr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        RECT text_box = {trans_r.left + 28, trans_r.top + 58, trans_r.right - 28, trans_r.bottom - 20};
        SelectObject(dc, font_transcript);
        if (recent.empty()) {
            SetTextColor(dc, RGB(130, 146, 175));
            const std::wstring wwait = utf8_to_wide(status_msg);
            DrawTextW(dc, wwait.c_str(), -1, &text_box, DT_LEFT | DT_TOP | DT_WORDBREAK);
        } else {
            // Measure paragraphs from newest backwards so the latest conversation always fits cleanly
            const int avail_h = text_box.bottom - text_box.top;
            const int box_w = text_box.right - text_box.left;
            constexpr int kParaGap = 18;

            struct MeasuredPara {
                std::wstring text;
                COLORREF color;
                int height;
            };
            std::vector<MeasuredPara> visible;
            int total_h = 0;

            for (size_t idx = recent.size(); idx > 0; --idx) {
                const std::string& raw = recent[idx - 1];
                const bool is_user = (raw.rfind("You:", 0) == 0);
                std::wstring wtxt = utf8_to_wide(raw);
                RECT calc = {0, 0, box_w, 0};
                DrawTextW(dc, wtxt.c_str(), -1, &calc, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_CALCRECT);
                const int ph = std::max<int>(40, calc.bottom - calc.top);
                const int next_h = total_h + ph + (visible.empty() ? 0 : kParaGap);
                if (!visible.empty() && next_h > avail_h) {
                    break;
                }
                visible.push_back({std::move(wtxt),
                                   is_user ? RGB(96, 245, 175) : RGB(238, 244, 255),
                                   ph});
                total_h = next_h;
                if (visible.size() >= 12) break;
            }

            int y = text_box.top;
            for (size_t i = visible.size(); i > 0; --i) {
                const auto& p = visible[i - 1];
                RECT pr = {text_box.left, y, text_box.right, std::min<int>(text_box.bottom, y + p.height + 4)};
                SetTextColor(dc, p.color);
                DrawTextW(dc, p.text.c_str(), -1, &pr, DT_LEFT | DT_TOP | DT_WORDBREAK);
                y += p.height + kParaGap;
            }
        }

        // Right-side Beginner Phone QR Setup Card (scannable directly from the couch!)
        if (show_qr_panel) {
            if (cached_qr_url != s.setup_url) {
                cached_qr_url = s.setup_url;
                cached_qr = encode_qr_code(s.setup_url);
            }

            RECT qr_card = {trans_right + 20, main_top, w - pad, main_bottom};
            const COLORREF card_border = s.phone_call_active ? RGB(34, 197, 94) : RGB(62, 118, 210);
            fill_rounded_panel(dc, qr_card, RGB(17, 24, 40), card_border, 16);

            RECT qr_hdr = {qr_card.left + 20, qr_card.top + 16, qr_card.right - 20, qr_card.top + 52};
            SelectObject(dc, font_badge);
            SetTextColor(dc, s.phone_call_active ? RGB(96, 245, 175) : RGB(147, 197, 253));
            const std::wstring wqr_hdr = utf8_to_wide(s.phone_call_active ? tr.qr_phone_connected : tr.qr_call_from_phone);
            DrawTextW(dc, wqr_hdr.c_str(), -1, &qr_hdr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

            const int card_inner_w = (qr_card.right - qr_card.left) - 44;
            const int card_avail_h = (qr_card.bottom - qr_card.top) - 270;
            const int box_side = std::max<int>(160, std::min<int>(336, std::min<int>(card_inner_w, card_avail_h)));
            const int box_x = qr_card.left + ((qr_card.right - qr_card.left) - box_side) / 2;
            const int box_y = qr_hdr.bottom + 14;
            RECT white_box = {box_x, box_y, box_x + box_side, box_y + box_side};
            fill_rounded_panel(dc, white_box, RGB(255, 255, 255), RGB(255, 255, 255), 16);

            if (cached_qr.valid()) {
                constexpr int kQuiet = 3;
                const int grid = cached_qr.size + kQuiet * 2;
                const int mod_px = std::max<int>(2, (box_side - 16) / grid);
                const int qr_px = mod_px * cached_qr.size;
                const int ox = box_x + (box_side - qr_px) / 2;
                const int oy = box_y + (box_side - qr_px) / 2;
                HBRUSH dark_br = CreateSolidBrush(RGB(11, 17, 32));
                for (int my = 0; my < cached_qr.size; ++my) {
                    for (int mx = 0; mx < cached_qr.size; ++mx) {
                        if (cached_qr.at(mx, my)) {
                            RECT mr = {ox + mx * mod_px, oy + my * mod_px,
                                       ox + (mx + 1) * mod_px, oy + (my + 1) * mod_px};
                            FillRect(dc, &mr, dark_br);
                        }
                    }
                }
                DeleteObject(dark_br);
            }

            // URL pill below QR code
            RECT url_r = {qr_card.left + 16, white_box.bottom + 14, qr_card.right - 16, white_box.bottom + 46};
            SelectObject(dc, font_meta);
            SetTextColor(dc, RGB(125, 211, 252));
            const std::wstring wurl = utf8_to_wide(s.setup_url);
            DrawTextW(dc, wurl.c_str(), -1, &url_r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

            // Friendly 3-step instructions for beginners
            RECT steps_r = {qr_card.left + 24, url_r.bottom + 12, qr_card.right - 24, qr_card.bottom - 60};
            SelectObject(dc, font_qr_step);
            SetTextColor(dc, RGB(215, 226, 242));
            const std::wstring wsteps = utf8_to_wide(tr.qr_steps);
            DrawTextW(dc, wsteps.c_str(), -1, &steps_r, DT_LEFT | DT_TOP | DT_WORDBREAK);

            // Bottom status strip inside QR card
            RECT qr_stat = {qr_card.left + 20, qr_card.bottom - 52, qr_card.right - 20, qr_card.bottom - 16};
            fill_rounded_panel(dc, qr_stat, RGB(12, 18, 30), card_border, 12);
            SelectObject(dc, font_meta);
            SetTextColor(dc, s.phone_call_active ? RGB(96, 245, 175) : RGB(165, 185, 215));
            const std::wstring stat_txt = s.phone_call_active
                ? utf8_to_wide("LIVE: " + s.phone_peer)
                : utf8_to_wide(tr.qr_wifi_ready);
            DrawTextW(dc, stat_txt.c_str(), -1, &qr_stat, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }

        // 4. Footer telemetry bar
        RECT foot = {pad, h - pad - footer_h, w - pad, h - pad};
        fill_rounded_panel(dc, foot, RGB(18, 24, 38), RGB(40, 52, 76), 12);
        SelectObject(dc, font_meta);
        SetTextColor(dc, RGB(165, 185, 215));
        wchar_t footer_txt[320];
        const std::string right_info = !s.phone_url.empty()
            ? (s.phone_call_active
                   ? (std::string(tr.footer_phone_call) + ": " + s.phone_peer + "  (" + s.phone_url + ")")
                   : (std::string(tr.footer_phone_call) + ": " + s.phone_url))
            : status_msg;
        std::swprintf(footer_txt, 320,
                      L"Frames tx=%llu  rx=%llu   |   GPU %.1f ms/frame   |   RSS %.1f MB   |   %ls",
                      static_cast<unsigned long long>(s.frames_sent),
                      static_cast<unsigned long long>(s.frames_received),
                      s.avg_ms_per_frame,
                      s.rss_mb,
                      utf8_to_wide(right_info).c_str());
        RECT foot_in = {foot.left + 20, foot.top + 8, foot.right - 20, foot.bottom - 8};
        DrawTextW(dc, footer_txt, -1, &foot_in, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        BitBlt(screen_dc, 0, 0, w, h, dc, 0, 0, SRCCOPY);
        SelectObject(dc, old_bmp);
        DeleteObject(bmp);
        DeleteDC(dc);
        EndPaint(wnd, &ps);
    }

    static LRESULT CALLBACK wnd_proc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp) {
        auto* self = reinterpret_cast<Impl*>(GetWindowLongPtrW(wnd, GWLP_USERDATA));
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            SetWindowLongPtrW(wnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
            return TRUE;
        }
        if (!self) return DefWindowProcW(wnd, msg, wp, lp);

        switch (msg) {
            case WM_PAINT:
                self->paint(wnd);
                return 0;
            case WM_ERASEBKGND:
                return 1; // Double-buffered; skip background erase to prevent flicker
            case WM_TIMER:
                InvalidateRect(wnd, nullptr, FALSE);
                return 0;
            case WM_KEYDOWN:
                if (wp == VK_ESCAPE) {
                    self->close_req.store(true);
                    DestroyWindow(wnd);
                    return 0;
                }
                break;
            case WM_CLOSE:
                self->close_req.store(true);
                DestroyWindow(wnd);
                return 0;
            case WM_DESTROY:
                PostQuitMessage(0);
                return 0;
        }
        return DefWindowProcW(wnd, msg, wp, lp);
    }

    void run_ui_loop() {
        HINSTANCE hinst = GetModuleHandleW(nullptr);
        constexpr wchar_t kClassName[] = L"PS5BuddyHudWindowClass";
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = &Impl::wnd_proc;
        wc.hInstance = hinst;
        wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
        wc.lpszClassName = kClassName;
        RegisterClassExW(&wc);

        create_fonts();

        const int scr_w = GetSystemMetrics(SM_CXSCREEN);
        const int scr_h = GetSystemMetrics(SM_CYSCREEN);
        const DWORD style = fullscreen
            ? (WS_POPUP | WS_VISIBLE)
            : (WS_OVERLAPPEDWINDOW | WS_VISIBLE);
        const int win_w = fullscreen ? (scr_w > 0 ? scr_w : 1920) : 1280;
        const int win_h = fullscreen ? (scr_h > 0 ? scr_h : 1080) : 720;
        const int win_x = fullscreen ? 0 : CW_USEDEFAULT;
        const int win_y = fullscreen ? 0 : CW_USEDEFAULT;

        const std::wstring wtitle = utf8_to_wide(title);
        hwnd = CreateWindowExW(0, kClassName, wtitle.c_str(), style,
                               win_x, win_y, win_w, win_h,
                               nullptr, nullptr, hinst, this);
        if (!hwnd) {
            destroy_fonts();
            return;
        }

        ShowWindow(hwnd, SW_SHOW);
        UpdateWindow(hwnd);
        SetTimer(hwnd, 1, 66, nullptr); // ~15 FPS smooth TV redraw

        MSG msg{};
        while (running.load() && GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }

        if (hwnd) {
            KillTimer(hwnd, 1);
            DestroyWindow(hwnd);
            hwnd = nullptr;
        }
        destroy_fonts();
    }
};

HudWindow::HudWindow() : impl_(std::make_unique<Impl>()) {}
HudWindow::~HudWindow() { stop(); }

bool HudWindow::start(bool fullscreen, const std::string& title) {
    stop();
    impl_->fullscreen = fullscreen;
    if (!title.empty()) impl_->title = title;
    impl_->close_req.store(false);
    impl_->running.store(true);
    impl_->ui_thread = std::thread([this]() { impl_->run_ui_loop(); });
    return true;
}

void HudWindow::stop() {
    impl_->running.store(false);
    if (impl_->hwnd) {
        PostMessageW(impl_->hwnd, WM_CLOSE, 0, 0);
    }
    if (impl_->ui_thread.joinable()) {
        impl_->ui_thread.join();
    }
}

bool HudWindow::close_requested() const noexcept {
    return impl_->close_req.load();
}

void HudWindow::update_metrics(const HudSnapshot& snap) {
    std::lock_guard<std::mutex> lk(impl_->mu);
    impl_->snap = snap;
}

void HudWindow::append_transcript_token(const std::string& speaker, const std::string& token) {
    if (token.empty() || token == " " || token == ".") return;
    const uint64_t now_ms = GetTickCount64();
    std::lock_guard<std::mutex> lk(impl_->mu);

    // Start a fresh paragraph when speaker changes, for every complete "You" utterance, or after a >2.2s pause
    const bool pause_break = (impl_->last_token_tick_ms != 0 && (now_ms - impl_->last_token_tick_ms) > 2200);
    const bool speaker_changed = (!impl_->active_speaker.empty() && impl_->active_speaker != speaker);
    const bool whole_utterance = (speaker == "You");

    if ((!impl_->active_line.empty()) &&
        (whole_utterance || pause_break || speaker_changed || impl_->active_line.size() > 260)) {
        impl_->lines.push_back(impl_->active_line);
        while (impl_->lines.size() > 40) {
            impl_->lines.pop_front();
        }
        impl_->active_line.clear();
    }

    if (impl_->active_line.empty()) {
        impl_->active_speaker = speaker;
        impl_->active_line = speaker + ": ";
        // Trim leading space on first token of a new line
        size_t pos = 0;
        while (pos < token.size() && token[pos] == ' ') ++pos;
        impl_->active_line += token.substr(pos);
    } else {
        impl_->active_line += token;
    }
    impl_->last_token_tick_ms = now_ms;
}

void HudWindow::set_status_line(const std::string& line) {
    std::lock_guard<std::mutex> lk(impl_->mu);
    impl_->status_line = line;
}

void HudWindow::set_ui_language(const std::string& lang_code) {
    std::lock_guard<std::mutex> lk(impl_->mu);
    impl_->ui_lang = normalize_ui_lang(lang_code);
}

#else

struct HudWindow::Impl {};
HudWindow::HudWindow() : impl_(std::make_unique<Impl>()) {}
HudWindow::~HudWindow() = default;
bool HudWindow::start(bool, const std::string&) { return false; }
void HudWindow::stop() {}
bool HudWindow::close_requested() const noexcept { return false; }
void HudWindow::update_metrics(const HudSnapshot&) {}
void HudWindow::append_transcript_token(const std::string&, const std::string&) {}
void HudWindow::set_status_line(const std::string&) {}
void HudWindow::set_ui_language(const std::string&) {}

#endif

} // namespace ps5buddy
