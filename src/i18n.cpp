#include "ps5buddy/i18n.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#endif

namespace ps5buddy {

namespace {

std::string to_lower_ascii(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

std::string trim_ascii(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

#if defined(_WIN32)
std::string exe_dir_for_i18n() {
    char buf[MAX_PATH] = {};
    const DWORD n = GetModuleFileNameA(nullptr, buf, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return {};
    std::string p(buf, n);
    const size_t sl = p.find_last_of("\\/");
    return (sl == std::string::npos) ? std::string{} : p.substr(0, sl + 1);
}

bool running_under_wine() {
    HMODULE ntdll = GetModuleHandleA("ntdll.dll");
    return ntdll && GetProcAddress(ntdll, "wine_get_version") != nullptr;
}
#endif

std::string read_lang_file(const std::string& path) {
    if (path.empty()) return {};
    std::ifstream f(path);
    if (!f.good()) return {};
    std::string line;
    std::getline(f, line);
    return normalize_ui_lang(line);
}

} // namespace

std::string map_ps5_system_lang_id(int ps5_lang_id) {
    // Official Sony SCE_SYSTEM_SERVICE_PARAM_ID_LANG / OrbisSystemParamLanguage table
    switch (ps5_lang_id) {
        case 0:  return "ja"; // Japanese
        case 1:  return "en"; // English (US)
        case 2:  return "fr"; // French
        case 3:  return "es"; // Spanish
        case 4:  return "de"; // German
        case 5:  return "it"; // Italian
        case 7:  return "pt"; // Portuguese (PT)
        case 8:  return "ru"; // Russian
        case 9:  return "ko"; // Korean
        case 10: return "zh"; // Chinese (Traditional)
        case 11: return "zh"; // Chinese (Simplified)
        case 16: return "pl"; // Polish
        case 17: return "pt"; // Portuguese (BR)
        case 18: return "en"; // English (GB)
        case 20: return "es"; // Spanish (LA)
        case 22: return "fr"; // French (CA)
        default: return "en"; // Fallback for other console locales (nl, fi, sv, tr, ar, cs, hu, uk, ...)
    }
}

std::string normalize_ui_lang(const std::string& raw) {
    std::string s = to_lower_ascii(trim_ascii(raw));
    if (s.empty() || s == "c" || s == "posix") return {};

    // Strip encoding/region suffixes: "pl_PL.UTF-8" -> "pl", "zh-Hans" -> "zh"
    const size_t sep = s.find_first_of("_-.,@ ");
    if (sep != std::string::npos) {
        s.resize(sep);
    }

    static const char* kSupported[] = {
        "en", "pl", "de", "es", "fr", "it", "pt", "ru", "ja", "ko", "zh"
    };
    for (const char* code : kSupported) {
        if (s == code) return code;
    }
    return {};
}

ConsoleLangResult detect_console_language(const std::string& storage_dir) {
    // 1. Explicit console language env var exported by PS5 pw_runner.bin (or test/user override)
    if (const char* env = std::getenv("PS5BUDDY_CONSOLE_LANG")) {
        const std::string code = normalize_ui_lang(env);
        if (!code.empty()) return {code, true};
    }

    // 2. console_lang.txt written by PS5 pw_runner.bin into C:\PS5Buddy\ before launching Wine
    std::vector<std::string> candidates;
    if (!storage_dir.empty()) {
        const char back = storage_dir.back();
        const std::string sep = (back == '\\' || back == '/') ? "" :
#if defined(_WIN32)
            "\\";
#else
            "/";
#endif
        candidates.push_back(storage_dir + sep + "console_lang.txt");
    }
#if defined(_WIN32)
    const std::string ed = exe_dir_for_i18n();
    if (!ed.empty()) candidates.push_back(ed + "console_lang.txt");
#endif
    for (const auto& p : candidates) {
        const std::string code = read_lang_file(p);
        if (!code.empty()) return {code, true};
    }

    // 3. Native Windows OS UI language (skip under Wine where GetUserDefaultUILanguage defaults to en-US)
#if defined(_WIN32)
    if (!running_under_wine()) {
        const LANGID lid = GetUserDefaultUILanguage();
        switch (PRIMARYLANGID(lid)) {
            case LANG_POLISH:     return {"pl", true};
            case LANG_GERMAN:     return {"de", true};
            case LANG_SPANISH:    return {"es", true};
            case LANG_FRENCH:     return {"fr", true};
            case LANG_ITALIAN:    return {"it", true};
            case LANG_PORTUGUESE: return {"pt", true};
            case LANG_RUSSIAN:    return {"ru", true};
            case LANG_JAPANESE:   return {"ja", true};
            case LANG_KOREAN:     return {"ko", true};
            case LANG_CHINESE:    return {"zh", true};
            case LANG_ENGLISH:    return {"en", true};
            default:              return {"en", true};
        }
    }
#else
    for (const char* var : {"LC_ALL", "LC_MESSAGES", "LANG"}) {
        if (const char* val = std::getenv(var)) {
            const std::string code = normalize_ui_lang(val);
            if (!code.empty()) return {code, true};
        }
    }
#endif

    // Unknown (e.g. running under an older PS5 runner before console_lang export)
    return {"", false};
}

std::string default_haru_language_for_console(const std::string& console_lang) {
    const std::string norm = normalize_ui_lang(console_lang);
    static const char* kHaruNative[] = {"en", "de", "es", "fr", "ja", "ko", "pt", "ru", "zh"};
    for (const char* c : kHaruNative) {
        if (norm == c) return c;
    }
    return "en";
}

const HudStrings& hud_strings_for(const std::string& lang_code) {
    static const HudStrings kEn = {
        "Waiting for model...",
        "DISCONNECTED",
        "LOADING MODEL...",
        "READY (LIVE)",
        "STANDBY (LOW RAM)",
        "UNKNOWN",
        "PHONE CALL LIVE",
        "MUTED",
        "VOICE",
        "IDLE",
        "PHONE CALL MIC (BROWSER)",
        "MIC INPUT (UDP :24001)",
        "SPEAKING",
        "LISTENING",
        "HARU-4B OUTPUT (PS5 AudioOut)",
        "LIVE TRANSCRIPTION",
        "PHONE CONNECTED",
        "CALL FROM PHONE",
        "1. Scan QR with phone camera\n2. Trust local cert (once)\n3. Tap Call & start talking!",
        "Same Wi-Fi network \xC2\xB7 Ready",
        "Phone Call",
        "Loading Haru-4B onto PS5 RADV Vulkan0...",
        "Standby (low system RAM)",
        "Backend disconnected",
        "Listening on UDP :24001 - speak naturally!",
        "Ready | Phone call: ",
        "Phone call connected from ",
        "Downloading Haru-4B: ",
        "Downloading Qwen3-ASR: ",
        "Haru-4B.gguf missing - scan QR on right -> Models tab (download or set FTP path)!"
    };

    static const HudStrings kPl = {
        "Oczekiwanie na model...",
        "ROZ\xC5\x81\xC4\x84" "CZONY",
        "\xC5\x81" "ADOWANIE MODELU...",
        "GOTOWY (NA \xC5\xBBYWO)",
        "CZUWANIE (MA\xC5\x81O RAM)",
        "NIEZNANY",
        "ROZMOWA TELEFONICZNA",
        "WYCISZONY",
        "MOWA",
        "CISZA",
        "MIKROFON TELEFONU (PRZEGL\xC4\x84" "DARKA)",
        "WEJ\xC5\x9A" "CIE MIKROFONU (UDP :24001)",
        "M\xC3\x93WI",
        "S\xC5\x81UCHA",
        "WYJ\xC5\x9A" "CIE HARU-4B (PS5 AudioOut)",
        "TRANSKRYPCJA NA \xC5\xBBYWO",
        "TELEFON PO\xC5\x81\xC4\x84" "CZONY",
        "ZADZWO\xC5\x83 Z TELEFONU",
        "1. Zeskanuj QR aparatem telefonu\n2. Zatwierd\xC5\xBA profil (tylko raz)\n3. Kliknij Zadzwo\xC5\x84 i rozmawiaj!",
        "Ta sama sie\xC4\x87 Wi-Fi \xC2\xB7 Gotowy",
        "Telefon",
        "\xC5\x81" "adowanie Haru-4B na PS5 RADV Vulkan0...",
        "Czuwanie (ma\xC5\x82o wolnego RAM)",
        "Roz\xC5\x82\xC4\x85" "czono z modelem",
        "Nas\xC5\x82uch UDP :24001 - m\xC3\xB3w naturalnie!",
        "Gotowy | Telefon: ",
        "Po\xC5\x82\xC4\x85" "czono z telefonu ",
        "Pobieranie Haru-4B: ",
        "Pobieranie Qwen3-ASR: ",
        "Brak Haru-4B.gguf - zeskanuj kod QR obok -> zak\xC5\x82" "adka Modele (pobierz lub wska\xC5\xBC FTP)!"
    };

    static const HudStrings kDe = {
        "Warte auf Modell...",
        "GETRENNT",
        "MODELL WIRD GELADEN...",
        "BEREIT (LIVE)",
        "STANDBY (WENIG RAM)",
        "UNBEKANNT",
        "ANRUF AKTIV",
        "STUMM",
        "SPRACHE",
        "RUHIG",
        "TELEFON-MIKROFON (BROWSER)",
        "MIKROFON-EINGANG (UDP :24001)",
        "SPRICHT",
        "H\xC3\x96RT ZU",
        "HARU-4B AUSGABE (PS5 AudioOut)",
        "LIVE-TRANSKRIPTION",
        "TELEFON VERBUNDEN",
        "PER HANDY ANRUFEN",
        "1. QR-Code mit dem Handy scannen\n2. Zertifikat einmal vertrauen\n3. Anrufen tippen & sprechen!",
        "Gleiches WLAN \xC2\xB7 Bereit",
        "Telefon",
        "Lade Haru-4B auf PS5 RADV Vulkan0...",
        "Standby (wenig freier RAM)",
        "Backend getrennt",
        "H\xC3\xB6re auf UDP :24001 - sprich einfach los!",
        "Bereit | Telefon: ",
        "Anruf verbunden von ",
        "Lade Haru-4B herunter: ",
        "Lade Qwen3-ASR herunter: ",
        "Haru-4B.gguf fehlt - QR-Code scannen -> Modelle-Tab (Download oder FTP-Pfad)!"
    };

    static const HudStrings kEs = {
        "Esperando modelo...",
        "DESCONECTADO",
        "CARGANDO MODELO...",
        "LISTO (EN VIVO)",
        "ESPERA (POCA RAM)",
        "DESCONOCIDO",
        "LLAMADA EN VIVO",
        "SILENCIADO",
        "VOZ",
        "SILENCIO",
        "MICR\xC3\x93" "FONO DEL TEL\xC3\x89" "FONO",
        "ENTRADA MIC (UDP :24001)",
        "HABLANDO",
        "ESCUCHANDO",
        "SALIDA HARU-4B (PS5 AudioOut)",
        "TRANSCRIPCI\xC3\x93N EN VIVO",
        "TEL\xC3\x89" "FONO CONECTADO",
        "LLAMAR DESDE TEL\xC3\x89" "FONO",
        "1. Escanea el QR con tu tel\xC3\xA9" "fono\n2. Conf\xC3\xAD" "a en el cert (una vez)\n3. Pulsa Llamar y habla!",
        "Misma red Wi-Fi \xC2\xB7 Listo",
        "Llamada",
        "Cargando Haru-4B en PS5 RADV Vulkan0...",
        "Espera (poca RAM libre)",
        "Backend desconectado",
        "Escuchando UDP :24001 - habla con naturalidad!",
        "Listo | Llamada: ",
        "Llamada conectada desde ",
        "Descargando Haru-4B: ",
        "Descargando Qwen3-ASR: ",
        "Falta Haru-4B.gguf - escanea el QR -> pesta\xC3\xB1" "a Modelos (descarga o ruta FTP)!"
    };

    static const HudStrings kFr = {
        "En attente du mod\xC3\xA8le...",
        "D\xC3\x89" "CONNECT\xC3\x89",
        "CHARGEMENT DU MOD\xC3\x88LE...",
        "PR\xC3\x8AT (EN DIRECT)",
        "VEILLE (RAM FAIBLE)",
        "INCONNU",
        "APPEL EN DIRECT",
        "MUET",
        "VOIX",
        "CALME",
        "MICRO T\xC3\x89L\xC3\x89PHONE (NAVIGATEUR)",
        "ENTR\xC3\x89" "E MICRO (UDP :24001)",
        "PARLE",
        "\xC3\x89" "COUTE",
        "SORTIE HARU-4B (PS5 AudioOut)",
        "TRANSCRIPTION EN DIRECT",
        "T\xC3\x89L\xC3\x89PHONE CONNECT\xC3\x89",
        "APPELER DU T\xC3\x89L\xC3\x89PHONE",
        "1. Scannez le QR avec le t\xC3\xA9l\xC3\xA9phone\n2. Approuvez le cert (une fois)\n3. Touchez Appeler et parlez !",
        "M\xC3\xAAme r\xC3\xA9seau Wi-Fi \xC2\xB7 Pr\xC3\xAAt",
        "Appel",
        "Chargement de Haru-4B sur PS5 RADV Vulkan0...",
        "Veille (RAM syst\xC3\xA8me faible)",
        "Backend d\xC3\xA9" "connect\xC3\xA9",
        "\xC3\x89" "coute sur UDP :24001 - parlez naturellement !",
        "Pr\xC3\xAAt | Appel : ",
        "Appel connect\xC3\xA9 depuis ",
        "T\xC3\xA9l\xC3\xA9" "chargement Haru-4B : ",
        "T\xC3\xA9l\xC3\xA9" "chargement Qwen3-ASR : ",
        "Haru-4B.gguf manquant - scannez le QR -> onglet Mod\xC3\xA8les !"
    };

    static const HudStrings kIt = {
        "In attesa del modello...",
        "DISCONNESSO",
        "CARICAMENTO MODELLO...",
        "PRONTO (LIVE)",
        "STANDBY (POCA RAM)",
        "SCONOSCIUTO",
        "CHIAMATA LIVE",
        "MUTO",
        "VOCE",
        "SILENZIO",
        "MICROFONO TELEFONO (BROWSER)",
        "INGRESSO MIC (UDP :24001)",
        "PARLA",
        "ASCOLTA",
        "USCITA HARU-4B (PS5 AudioOut)",
        "TRASCRIZIONE LIVE",
        "TELEFONO CONNESSO",
        "CHIAMA DAL TELEFONO",
        "1. Scansiona il QR col telefono\n2. Approva il cert (una volta)\n3. Tocca Chiama e parla!",
        "Stessa rete Wi-Fi \xC2\xB7 Pronto",
        "Chiamata",
        "Caricamento Haru-4B su PS5 RADV Vulkan0...",
        "Standby (poca RAM libera)",
        "Backend disconnesso",
        "In ascolto su UDP :24001 - parla pure!",
        "Pronto | Chiamata: ",
        "Chiamata connessa da ",
        "Download Haru-4B: ",
        "Download Qwen3-ASR: ",
        "Haru-4B.gguf mancante - scansiona il QR -> scheda Modelli!"
    };

    static const HudStrings kPt = {
        "Aguardando modelo...",
        "DESCONECTADO",
        "CARREGANDO MODELO...",
        "PRONTO (AO VIVO)",
        "ESPERA (POUCA RAM)",
        "DESCONHECIDO",
        "CHAMADA AO VIVO",
        "MUDO",
        "VOZ",
        "SIL\xC3\x8ANCIO",
        "MIC DO CELULAR (NAVEGADOR)",
        "ENTRADA MIC (UDP :24001)",
        "FALANDO",
        "OUVINDO",
        "SA\xC3\x8D" "DA HARU-4B (PS5 AudioOut)",
        "TRANSCRI\xC3\x87\xC3\x83O AO VIVO",
        "CELULAR CONECTADO",
        "LIGAR DO CELULAR",
        "1. Escaneie o QR com o celular\n2. Confie no cert (uma vez)\n3. Toque em Ligar e fale!",
        "Mesma rede Wi-Fi \xC2\xB7 Pronto",
        "Chamada",
        "Carregando Haru-4B na PS5 RADV Vulkan0...",
        "Espera (pouca RAM livre)",
        "Backend desconectado",
        "Ouvindo UDP :24001 - fale naturalmente!",
        "Pronto | Chamada: ",
        "Chamada conectada de ",
        "Baixando Haru-4B: ",
        "Baixando Qwen3-ASR: ",
        "Haru-4B.gguf ausente - escaneie o QR -> aba Modelos!"
    };

    static const HudStrings kRu = {
        "\xD0\x9E\xD0\xB6\xD0\xB8\xD0\xB4\xD0\xB0\xD0\xBD\xD0\xB8\xD0\xB5 \xD0\xBC\xD0\xBE\xD0\xB4\xD0\xB5\xD0\xBB\xD0\xB8...",
        "\xD0\x9E\xD0\xA2\xD0\x9A\xD0\x9B\xD0\xAE\xD0\xA7\xD0\x95\xD0\x9D",
        "\xD0\x97\xD0\x90\xD0\x93\xD0\xA0\xD0\xA3\xD0\x97\xD0\x9A\xD0\x90 \xD0\x9C\xD0\x9E\xD0\x94\xD0\x95\xD0\x9B\xD0\x98...",
        "\xD0\x93\xD0\x9E\xD0\xA2\xD0\x9E\xD0\x92 (LIVE)",
        "\xD0\x9E\xD0\x96\xD0\x98\xD0\x94\xD0\x90\xD0\x9D\xD0\x98\xD0\x95 (RAM)",
        "\xD0\x9D\xD0\x95\xD0\x98\xD0\x97\xD0\x92\xD0\x95\xD0\xA1\xD0\xA2\xD0\x9D\xD0\x9E",
        "\xD0\x97\xD0\x92\xD0\x9E\xD0\x9D\xD0\x9E\xD0\x9A LIVE",
        "\xD0\x91\xD0\x95\xD0\x97 \xD0\x97\xD0\x92\xD0\xA3\xD0\x9A\xD0\x90",
        "\xD0\x93\xD0\x9E\xD0\x9B\xD0\x9E\xD0\xA1",
        "\xD0\xA2\xD0\x98\xD0\xA5\xD0\x9E",
        "\xD0\x9C\xD0\x98\xD0\x9A\xD0\xA0\xD0\x9E\xD0\xA4\xD0\x9E\xD0\x9D \xD0\xA2\xD0\x95\xD0\x9B\xD0\x95\xD0\xA4\xD0\x9E\xD0\x9D\xD0\x90",
        "\xD0\x9C\xD0\x98\xD0\x9A\xD0\xA0\xD0\x9E\xD0\xA4\xD0\x9E\xD0\x9D (UDP :24001)",
        "\xD0\x93\xD0\x9E\xD0\x92\xD0\x9E\xD0\xA0\xD0\x98\xD0\xA2",
        "\xD0\xA1\xD0\x9B\xD0\xA3\xD0\xA8\xD0\x90\xD0\x95\xD0\xA2",
        "\xD0\x92\xD0\xAB\xD0\xA5\xD0\x9E\xD0\x94 HARU-4B (PS5 AudioOut)",
        "\xD0\xA2\xD0\xA0\xD0\x90\xD0\x9D\xD0\xA1\xD0\x9A\xD0\xA0\xD0\x98\xD0\x9F\xD0\xA6\xD0\x98\xD0\xAF LIVE",
        "\xD0\xA2\xD0\x95\xD0\x9B\xD0\x95\xD0\xA4\xD0\x9E\xD0\x9D \xD0\x9F\xD0\x9E\xD0\x94\xD0\x9A\xD0\x9B\xD0\xAE\xD0\xA7\xD0\x81\xD0\x9D",
        "\xD0\x97\xD0\x92\xD0\x9E\xD0\x9D\xD0\x9E\xD0\x9A \xD0\xA1 \xD0\xA2\xD0\x95\xD0\x9B\xD0\x95\xD0\xA4\xD0\x9E\xD0\x9D\xD0\x90",
        "1. \xD0\xA1\xD0\xBA\xD0\xB0\xD0\xBD\xD0\xB8\xD1\x80\xD1\x83\xD0\xB9\xD1\x82\xD0\xB5 QR \xD1\x82\xD0\xB5\xD0\xBB\xD0\xB5\xD1\x84\xD0\xBE\xD0\xBD\xD0\xBE\xD0\xBC\n2. \xD0\x9F\xD1\x80\xD0\xB8\xD0\xBC\xD0\xB8\xD1\x82\xD0\xB5 \xD1\x81\xD0\xB5\xD1\x80\xD1\x82\xD0\xB8\xD1\x84\xD0\xB8\xD0\xBA\xD0\xB0\xD1\x82 (1 \xD1\x80\xD0\xB0\xD0\xB7)\n3. \xD0\x9D\xD0\xB0\xD0\xB6\xD0\xBC\xD0\xB8\xD1\x82\xD0\xB5 \xD0\x9F\xD0\xBE\xD0\xB7\xD0\xB2\xD0\xBE\xD0\xBD\xD0\xB8\xD1\x82\xD1\x8C!",
        "\xD0\xA2\xD0\xB0 \xD0\xB6\xD0\xB5 \xD1\x81\xD0\xB5\xD1\x82\xD1\x8C Wi-Fi \xC2\xB7 \xD0\x93\xD0\xBE\xD1\x82\xD0\xBE\xD0\xB2",
        "\xD0\x97\xD0\xB2\xD0\xBE\xD0\xBD\xD0\xBE\xD0\xBA",
        "\xD0\x97\xD0\xB0\xD0\xB3\xD1\x80\xD1\x83\xD0\xB7\xD0\xBA\xD0\xB0 Haru-4B \xD0\xBD\xD0\xB0 PS5 RADV Vulkan0...",
        "\xD0\x9E\xD0\xB6\xD0\xB8\xD0\xB4\xD0\xB0\xD0\xBD\xD0\xB8\xD0\xB5 (\xD0\xBC\xD0\xB0\xD0\xBB\xD0\xBE RAM)",
        "\xD0\x91\xD1\x8D\xD0\xBA\xD0\xB5\xD0\xBD\xD0\xB4 \xD0\xBE\xD1\x82\xD0\xBA\xD0\xBB\xD1\x8E\xD1\x87\xD0\xB5\xD0\xBD",
        "\xD0\x9E\xD0\xB6\xD0\xB8\xD0\xB4\xD0\xB0\xD0\xBD\xD0\xB8\xD0\xB5 UDP :24001 - \xD0\xB3\xD0\xBE\xD0\xB2\xD0\xBE\xD1\x80\xD0\xB8\xD1\x82\xD0\xB5!",
        "\xD0\x93\xD0\xBE\xD1\x82\xD0\xBE\xD0\xB2 | \xD0\x97\xD0\xB2\xD0\xBE\xD0\xBD\xD0\xBE\xD0\xBA: ",
        "\xD0\xA2\xD0\xB5\xD0\xBB\xD0\xB5\xD1\x84\xD0\xBE\xD0\xBD \xD0\xBF\xD0\xBE\xD0\xB4\xD0\xBA\xD0\xBB\xD1\x8E\xD1\x87\xD1\x91\xD0\xBD: ",
        "\xD0\x97\xD0\xB0\xD0\xB3\xD1\x80\xD1\x83\xD0\xB7\xD0\xBA\xD0\xB0 Haru-4B: ",
        "\xD0\x97\xD0\xB0\xD0\xB3\xD1\x80\xD1\x83\xD0\xB7\xD0\xBA\xD0\xB0 Qwen3-ASR: ",
        "\xD0\x9D\xD0\xB5\xD1\x82 Haru-4B.gguf - \xD1\x81\xD0\xBA\xD0\xB0\xD0\xBD\xD0\xB8\xD1\x80\xD1\x83\xD0\xB9\xD1\x82\xD0\xB5 QR -> \xD0\x9C\xD0\xBE\xD0\xB4\xD0\xB5\xD0\xBB\xD0\xB8!"
    };

    const std::string c = normalize_ui_lang(lang_code);
    if (c == "pl") return kPl;
    if (c == "de") return kDe;
    if (c == "es") return kEs;
    if (c == "fr") return kFr;
    if (c == "it") return kIt;
    if (c == "pt") return kPt;
    if (c == "ru") return kRu;
    return kEn; // Safe Latin fallback for en, ja, ko, zh on Wine GDI TV HUD
}

} // namespace ps5buddy
