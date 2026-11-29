#pragma once

#include <string>

namespace ps5buddy {

struct ConsoleLangResult {
    std::string code;          // Normalized 2-letter UI language ("en", "pl", "de", "es", "fr", "it", "pt", "ru", "ja", "ko", "zh") or "" if unknown
    bool authoritative = false;// True when read from PS5 sceSystemServiceParamGetInt / console_lang.txt / native OS locale
};

// Maps Sony PS5/PS4 SCE_SYSTEM_SERVICE_PARAM_ID_LANG integer (0..30) to a normalized 2-letter code.
std::string map_ps5_system_lang_id(int ps5_lang_id);

// Normalizes BCP-47 / locale strings ("pl-PL", "zh_CN.UTF-8", "pt-BR", "en_GB") to a supported UI code, or "".
std::string normalize_ui_lang(const std::string& raw);

// Detects console / host OS language:
//  1) PS5BUDDY_CONSOLE_LANG env var (exported by pw_runner.bin from sceSystemServiceParamGetInt(1))
//  2) <storage_dir>/console_lang.txt or <exe_dir>/console_lang.txt (written by pw_runner.bin on PS5)
//  3) Native Windows GetUserDefaultUILanguage() (skipped under Wine unless console_lang is present)
//  4) POSIX LC_ALL / LC_MESSAGES / LANG
ConsoleLangResult detect_console_language(const std::string& storage_dir = {});

// Picks the best initial Haru-4B model language for a given console language.
// Returns console_lang if Haru-4B natively supports it (en, de, es, fr, ja, ko, pt, ru, zh); otherwise "en".
std::string default_haru_language_for_console(const std::string& console_lang);

// Localized TV HUD & daemon status strings (UTF-8; Latin/Cyrillic console languages localize TV HUD,
// while CJK falls back cleanly to English on TV HUD to avoid missing-glyph boxes in Wine GDI fonts).
struct HudStrings {
    const char* waiting_model;
    const char* state_disconnected;
    const char* state_loading;
    const char* state_ready;
    const char* state_standby;
    const char* state_unknown;
    const char* phone_call_live;
    const char* mic_muted;
    const char* mic_voice;
    const char* mic_idle;
    const char* mic_label_phone;
    const char* mic_label_udp;
    const char* ai_speaking;
    const char* ai_listening;
    const char* ai_output_label;
    const char* live_transcription;
    const char* qr_phone_connected;
    const char* qr_call_from_phone;
    const char* qr_steps;
    const char* qr_wifi_ready;
    const char* footer_phone_call;
    const char* status_loading_vulkan;
    const char* status_standby_ram;
    const char* status_disconnected;
    const char* status_ready_udp;
    const char* status_ready_phone_pfx;
    const char* status_phone_connected_pfx;
    const char* status_dl_haru_pfx;
    const char* status_dl_asr_pfx;
    const char* status_missing_haru;
};

const HudStrings& hud_strings_for(const std::string& lang_code);

} // namespace ps5buddy
