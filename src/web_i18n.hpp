#pragma once

#include <string>

namespace ps5buddy {
namespace web_ui {

// Split into small chunks (<= 10 KB each) to stay safely under MSVC's 16,380-byte literal limit (C2026).

inline const char* kI18nPartEn = R"PS5I18N((() => {
const L = {};
L.en = {
  call_title: "PS5Buddy — Voice Call",
  pill_tuning: "🎛️ Tuning", pill_models: "Models", pill_qr: "QR",
  https_req: "HTTPS is required for smartphone microphone.",
  https_ios_hint: "On iPhone download the PS5 cert once (Safari → Settings → Trust), then open HTTPS:",
  https_btn_cert: "1. Download cert (iPhone)", https_btn_open: "2. Open HTTPS", https_go: "Switch to HTTPS (:{port})",
  ready_to_call: "PS5Buddy · Ready to call", live_transcript: "Live Transcript",
  audio_hint: "Phone · 24 kHz Full-Duplex",
  t_empty: "Tap the green call button below to call Haru-4B on your PS5.",
  t_reset: "New conversation — context cleared.",
  btn_mute: "Mute", btn_muted: "Muted", tv_off: "TV: OFF", tv_on: "TV: ON",
  subs_on: "Subtitles", subs_big: "Large", subs_off: "Hidden", btn_reset: "Reset",
  btn_call: "Call", btn_cancel: "Cancel", btn_hangup: "Hang up",
  dialing: "Calling PS5...", connected: "Connected", speaking: "{name} speaking...",
  hearing: "Listening to you...", call_ended: "Call ended · {dur}",
  srv_ready: "PS5 · Ready", srv_loading: "Loading model...", srv_off: "Disconnected", srv_noconn: "No connection",
  you: "You",
  err_no_mic: "This browser does not support microphone (getUserMedia).",
  err_https_mic: "Microphone requires HTTPS! Tap the amber HTTPS button above.",
  err_ws: "WebSocket connection error to PS5.",
  err_denied: "Microphone permission denied. Please allow mic access.",
  err_conn: "Could not connect: ", err_audio: "Audio error: ",
  setup_title: "PS5Buddy — Setup & Models", setup_h1: "Connect your phone",
  setup_sub: "One-time HTTPS setup, live tuning, and model management for Haru-4B & Qwen3-ASR on PS5.",
  miss_title: "⚠️ Haru-4B voice model missing on PS5.",
  miss_desc: "Download it directly onto the console, pull via ftp://, or point to an existing .gguf file.",
  miss_btn: "📦 Open Model Manager",
  ready_title: "✅ Certificate trusted! Ready to call",
  ready_sub: "Your device trusts the HTTPS connection to PS5.",
  ready_btn: "📞 Open Phone & Call",
  ios_safari_warn: "On iPhone: open this page in Safari (not Chrome or QR scanner), otherwise iOS cannot download the profile.",
  copy_url: "📋 Copy page URL", copied_url: "✅ Copied! Paste in Safari",
  tab_ios: "📱 iOS", tab_android: "🤖 Andr", tab_models: "📦 Models", tab_tuning: "🎛️ Tune", tab_qr: "📷 QR",
  ios_s1_t: "Download PS5 certificate (once)",
  ios_s1_d: "Tap the button below in Safari, then choose Allow and Close.",
  ios_s1_btn: "⬇️ Download certificate for iPhone",
  ios_s2_t: "Trust in iPhone Settings", ios_s2_d: "Complete these 2 quick taps in Settings:",
  ios_s2a: "2a. Settings → Profile Downloaded → Install (enter passcode)",
  ios_s2b: "2b. Settings → General → About → Certificate Trust Settings → enable PS5Buddy Local CA",
  ios_s3_t: "Call {bot}",
  ios_s3_d: "Return to Safari and tap below — you can also Add to Home Screen like a native app!",
  and_s1_t: "Open secure phone dialer",
  and_s1_d: "On Android (Chrome) no profile install is needed. Simply tap the green button below:",
  and_s1_btn: "📞 Open Phone (HTTPS)",
  and_s2_t: "Accept local Chrome warning", and_s2_d: "When Chrome shows the local PS5 cert notice, tap:",
  and_s2_p: "Advanced → Proceed to {ip}",
  and_s3_t: "Tap the green call button & talk!",
  and_s3_d: "Allow microphone access — hold your phone like a real call or use speakerphone.",
  and_s3_btn: "Optional: download CA certificate (.cer)",
  mode_card_t: "⚡ Voice Engine Mode",
  mode_card_s: "Switch live between Haru-4B full-duplex and Cascade (Polish/EN LLM + TTS)",
  mode_haru: "🧠 Haru-4B", mode_haru_s: "Full-duplex · ultra low latency",
  mode_casc: "🔗 Cascade (PL/EN)", mode_casc_s: "ASR → LLM → TTS · deep memory",
  lang_card_t: "🌍 Model Language (Haru-4B / Cascade)",
  lang_card_s: "Pick conversation language (Polski works in Cascade mode!) — switches instantly",
  btn_apply: "Apply",
  haru_sub: "Full-duplex voice AI model (PS5 Vulkan GPU)",
  asr_title: "🎙️ ASR · Speech Recognition",
  asr_sub: "Required for Cascade mode & live 'You:' captions (30 langs incl. Polish, CPU)",
  llm_title: "🤖 Cascade LLM (llama.cpp Vulkan)",
  llm_sub: "Local conversational brain on PS5 GPU — zero context loss, native Polish & EN",
  tts_title: "🔊 Cascade TTS (Voice Output)",
  tts_sub: "Piper .onnx (60 MB · Polish/EN CPU) or Qwen3-TTS .gguf (10 languages, 9 voices)",
  dl_from_hf: "1. Download directly onto PS5 (HuggingFace):",
  haru_q8: "⬇️ Q8_0 (4.7 GB · Best)", haru_q4: "⬇️ Q4_K (2.8 GB · Lighter)",
  asr_q8: "⬇️ Qwen3 0.6B Q8 (803 MB)", asr_q4: "⬇️ Qwen3 0.6B Q4 (480 MB)",
  path_or_url: "2. Point to a PS5/FTP path or pull from ftp:// / https://:",
  btn_set: "Set", btn_cancel_dl: "✖ Cancel download",
  ftp_title: "📂 Uploading via FTP or USB?",
  ftp_desc1: "Upload .gguf / .onnx files from PC via FTP (port 2121) into the app folder or shared models folder:",
  ftp_desc2: "Supported locations: /data/ps5buddy/models/, /data/homebrew/PPSA83602/prefix/drive_c/PS5Buddy/, /mnt/ext1/, /mnt/usb0/.",
  btn_scan: "🔍 Scan PS5 for .gguf / .onnx files", scanning: "Scanning PS5 storage (/data, /mnt/ext1, /mnt/usb0)...",
  scan_none: "No .gguf/.onnx files found in default folders. Enter a full path above or download online.",
  set_as_haru: "Haru-4B", set_as_asr: "ASR", set_as_llm: "LLM", set_as_tts: "TTS",
  badge_check: "Checking...", badge_dl: "⏳ Downloading {pct}%", badge_loaded: "✅ Loaded ({mb} MB)",
  badge_disk: "📦 On disk ({mb} MB)", badge_miss: "⚠️ Missing",
  path_pfx: "Path: ", path_none: "Path: no .gguf file found",
  qr_cap_setup: "Point your phone camera (on the same Wi-Fi) at this QR code for step-by-step setup.",
  qr_cap_call: "For phones that already trust the cert — opens the HTTPS voice dialer directly.",
  qr_btn_setup: "QR: First setup", qr_btn_call: "QR: Direct call", qr_open_here: "📞 Open Phone on this device",
  foot_local: "PS5Buddy runs 100% locally on your Wi-Fi (PS5: {ip}).",
  foot_priv: "No voice recordings ever leave your home.",
  t_presets_t: "⚡ Quick Tuning Presets", t_presets_s: "1-tap acoustics & sampling — keeps your character & voice lock",
  pre_stable: "🎯 Stable", pre_stable_s: "Balanced · 10m · anti-echo",
  pre_loud_tv: "📺 Loud TV", pre_loud_tv_s: "Strong echo & TV noise block",
  pre_headset: "🎧 Headset", pre_headset_s: "Fast replies · easy barge-in",
  pre_marathon: "🧠 Long Memory", pre_marathon_s: "20 min context · steady voice",
  pre_concise: "📌 Crisp Q&A", pre_concise_s: "Low temp · focused answers",
  pre_buddy: "💬 Gaming Buddy", pre_buddy_s: "Casual banter · natural tone",
  pre_listener: "🤫 Quiet Listener", pre_listener_s: "Patient · zero interruptions",
  pre_lively: "⚡ Lively", pre_lively_s: "Expressive · speaks first",
  t_chars_t: "🎭 Character Presets", t_chars_s: "1-tap companion personality, voice seed & tuned defaults",
  ch_gamer: "🎮 Alex · Wingman", ch_gamer_s: "Co-op PS5 buddy & tips",
  ch_guide: "🧭 Maya · Guide", ch_guide_s: "Calm walkthrough & bosses",
  ch_chill: "🌙 Sora · Chill", ch_chill_s: "Warm late-night conversation",
  ch_coach: "🗣️ Liam · Coach", ch_coach_s: "Spoken English tutor",
  ch_trivia: "🎲 Max · Trivia", ch_trivia_s: "Voice quiz & gaming trivia",
  ch_lore: "📜 Elena · RPG", ch_lore_s: "Interactive voice adventure",
  btn_reset_ctx: "🔄 Clear context (start fresh conversation)",
  t_ctx_t: "🛡️ Context & Anti-Self-Talk", t_ctx_s: "Controls conversation memory, turn-taking, and noise/echo gating",
  lbl_eop: "Speaking eagerness (EOP bias)", hint_eop: "Lower (-0.5..0.0) = stops self-talk & interruptions; higher (+0.3..+0.9) = faster replies.",
  lbl_bc: "Backchannels ('uh-huh / mhm')", bc_low: "Low (recommended, less chatter)", bc_mid: "Medium", bc_high: "High",
  lbl_maxsec: "Conversation memory", hint_maxsec: "How long full context stays in VRAM (10 min ≈ 0.3 GB of 12 GB PS5).",
  lbl_idle: "Auto-reset after silence", idle_off: "Disabled — keep context (Recommended)",
  idle_60: "After 60 s silence", idle_120: "After 2 min silence", idle_300: "After 5 min silence", idle_600: "After 10 min silence",
  lbl_gate: "Silence & Anti-Echo Gate (Noise Gate)", hint_gate: "Replaces idle room noise / speakerphone echo with clean silence.",
  lbl_vad: "Mic threshold (VAD)", hint_vad: "Raise if AI reacts to TV audio, fan, or background noise.",
  lbl_barge: "AI echo guard (Barge-in)", hint_barge: "Higher (2.5–3.5×) prevents AI from answering its own speakerphone echo.",
  lbl_agc: "Max mic boost (AGC)", hint_agc: "Lower (1.5–2.5×) prevents amplifying quiet room hiss into fake speech.",
  t_voice_t: "🎤 Voice Lock (Stop Voice Drift)", t_voice_s: "Reference sample + fixed seed anchor Haru-4B's timbre",
  v_default: "Default", v_locked: "🔒 Locked ({kb} KB)", v_none: "Reference voice: none (default Haru-4B voice)", v_pfx: "Reference voice: ",
  btn_rec: "🎙️ Record 6s sample", btn_rec_stop: "⏹ Recording ({s}s)...", btn_up_wav: "📁 Upload .wav",
  lbl_seed: "Fixed Voice Seed (-1 = random)", btn_rand: "🎲 Random",
  lbl_guid: "Voice adherence (Guidance CFG)", hint_guid: "Higher (1.70–1.95) keeps voice timbre much steadier.",
  t_card_t: "🎭 Personality & Character Card", t_card_s: "Sets language, name, gender, and style (requires language ≠ auto)",
  lbl_lang: "Conversation language", warn_auto_card: "⚠️ In 'auto' mode Haru-4B skips the character card. Choose a specific language for persona/gender.",
  lbl_botname: "AI Name", lbl_gender: "Voice Gender", g_male: "Male", g_female: "Female",
  lbl_other: "Your name (opt.)", lbl_rel: "Relationship (opt.)", lbl_sit: "Situation / context", lbl_persona: "Persona description",
  lbl_speakfirst: "AI speaks first on connect", hint_speakfirst: "When enabled, AI greets automatically on call start.",
  t_samp_t: "🧪 Sampling (Advanced)", t_samp_s: "Controls creativity and response consistency",
  lbl_temp: "Temperature", hint_temp: "Lower (0.45–0.60) = more coherent; higher (0.8+) = more varied.",
  lbl_topk: "Top-K (0 = all tokens)", lbl_topp: "Top-P (Nucleus)",
  t_casc_t: "🔗 Cascade LLM & TTS Controls", t_casc_s: "Voice speaker, speech speed, and reply length for Cascade mode",
  lbl_ttsvoice: "Qwen3-TTS Speaker", lbl_llmctx: "LLM Context", lbl_ttsspd: "TTS Speech Speed", lbl_llmtok: "Max Reply Length (tokens)",
  btn_save_tune: "💾 Save & Apply on PS5", btn_def_tune: "↩️ Defaults", btn_back_call: "📞 Back to Call",
  ui_lang_lbl: "UI",
  msg_rec_https: "Mic recording requires HTTPS. Open HTTPS (:{port}/setup#tuning) or upload a .wav file.",
  msg_rec_talk: "Speak clearly for 4–6 s (locks Haru-4B voice timbre)...",
  msg_wav_up: "Uploading voice sample to PS5...", msg_conn_err: "PS5 connection error: ",
  msg_saved: "Saved!", msg_reset_ok: "Conversation context reset."
};
)PS5I18N";

inline const char* kI18nPartPl = R"PS5I18N(
L.pl = {
  call_title: "PS5Buddy — Połączenie głosowe",
  pill_tuning: "🎛️ Strojenie", pill_models: "Modele", pill_qr: "QR",
  https_req: "Wymagane HTTPS dla mikrofonu w telefonie.",
  https_ios_hint: "Na iPhonie pobierz jednorazowo certyfikat PS5 (Safari → Ustawienia → Zaufaj), a potem otwórz HTTPS:",
  https_btn_cert: "1. Pobierz certyfikat (iPhone)", https_btn_open: "2. Otwórz HTTPS", https_go: "Przejdź na HTTPS (:{port})",
  ready_to_call: "PS5Buddy · Gotowy do połączenia", live_transcript: "Transkrypcja na żywo",
  audio_hint: "Telefon · 24 kHz Full-Duplex",
  t_empty: "Naciśnij zieloną słuchawkę poniżej, aby zadzwonić do Haru-4B na Twoim PS5.",
  t_reset: "Nowa rozmowa — kontekst wyczyszczony.",
  btn_mute: "Wycisz", btn_muted: "Wyciszony", tv_off: "TV: WYŁ", tv_on: "TV: WŁ",
  subs_on: "Napisy", subs_big: "Duże", subs_off: "Ukryte", btn_reset: "Reset",
  btn_call: "Zadzwoń", btn_cancel: "Anuluj", btn_hangup: "Rozłącz",
  dialing: "Dzwonienie do PS5...", connected: "Połączono", speaking: "{name} mówi...",
  hearing: "Słyszę Cię...", call_ended: "Rozmowa zakończona · {dur}",
  srv_ready: "PS5 · Gotowy", srv_loading: "Ładowanie modelu...", srv_off: "Rozłączony", srv_noconn: "Brak połączenia",
  you: "Ty",
  err_no_mic: "Ta przeglądarka nie obsługuje mikrofonu (getUserMedia).",
  err_https_mic: "Mikrofon wymaga HTTPS! Kliknij żółty przycisk HTTPS powyżej.",
  err_ws: "Błąd połączenia WebSocket z PS5.",
  err_denied: "Odmówiono dostępu do mikrofonu. Zezwól przeglądarce na mikrofon.",
  err_conn: "Nie udało się połączyć: ", err_audio: "Błąd audio: ",
  setup_title: "PS5Buddy — Konfiguracja i Modele", setup_h1: "Podłącz swój telefon",
  setup_sub: "Jednorazowa konfiguracja HTTPS, strojenie na żywo i zarządzanie modelami Haru-4B oraz Qwen3-ASR na PS5.",
  miss_title: "⚠️ Brak modelu głosowego Haru-4B na PS5.",
  miss_desc: "Pobierz go prosto z internetu na konsolę, z serwera ftp:// albo wskaż istniejący plik .gguf.",
  miss_btn: "📦 Otwórz menedżer modeli",
  ready_title: "✅ Certyfikat działa! Możesz już dzwonić",
  ready_sub: "Twoje urządzenie ufa połączeniu HTTPS z PS5.",
  ready_btn: "📞 Otwórz telefon i zadzwoń",
  ios_safari_warn: "Uwaga na iPhonie: otwórz tę stronę w Safari (nie w Chrome ani w skanerze), inaczej iPhone nie pobierze profilu.",
  copy_url: "📋 Skopiuj adres strony", copied_url: "✅ Skopiowano! Wklej w Safari",
  tab_ios: "📱 iOS", tab_android: "🤖 Andr", tab_models: "📦 Modele", tab_tuning: "🎛️ Strój", tab_qr: "📷 QR",
  ios_s1_t: "Pobierz certyfikat PS5 (tylko raz)",
  ios_s1_d: "Kliknij przycisk poniżej w Safari, następnie wybierz Pozwól i Zamknij.",
  ios_s1_btn: "⬇️ Pobierz certyfikat dla iPhone",
  ios_s2_t: "Zatwierdź w Ustawieniach iPhone'a", ios_s2_d: "Wykonaj te 2 kliknięcia w aplikacji Ustawienia:",
  ios_s2a: "2a. Ustawienia → Pobrano profil → Zainstaluj (wpisz kod ekranu)",
  ios_s2b: "2b. Ustawienia → Ogólne → To urządzenie → Zaufane certyfikaty → włącz PS5Buddy Local CA",
  ios_s3_t: "Zadzwoń do {bot}",
  ios_s3_d: "Wróć do Safari i kliknij poniżej — możesz też dodać stronę do ekranu głównego jak aplikację!",
  and_s1_t: "Otwórz bezpieczny ekran telefonu",
  and_s1_d: "Na Androidzie (Chrome) nie musisz instalować profilu. Po prostu kliknij zielony przycisk:",
  and_s1_btn: "📞 Otwórz telefon (HTTPS)",
  and_s2_t: "Zaakceptuj lokalny ekran Chrome", and_s2_d: "Gdy Chrome pokaże informację o certyfikacie PS5, kliknij:",
  and_s2_p: "Zaawansowane → Przejdź do {ip}",
  and_s3_t: "Kliknij zieloną słuchawkę i mów!",
  and_s3_d: "Zezwól przeglądarce na mikrofon — możesz rozmawiać przy uchu lub na głośniku.",
  and_s3_btn: "Opcjonalnie: pobierz certyfikat CA (.cer)",
  mode_card_t: "⚡ Tryb silnika głosowego",
  mode_card_s: "Przełączaj na żywo między Haru-4B (full-duplex) a trybem kaskadowym (Polski/EN LLM + TTS)",
  mode_haru: "🧠 Haru-4B", mode_haru_s: "Pełny dupleks · minimalne opóźnienia",
  mode_casc: "🔗 Kaskada (PL/EN)", mode_casc_s: "ASR → LLM → TTS · pamięć i polski",
  lang_card_t: "🌍 Język rozmowy (Haru-4B / Kaskada)",
  lang_card_s: "Wybierz język rozmowy (Polski działa w trybie Kaskady!) — zmiana na żywo",
  btn_apply: "Zastosuj",
  haru_sub: "Model full-duplex audio-do-audio (PS5 Vulkan GPU)",
  asr_title: "🎙️ ASR · Rozpoznawanie mowy",
  asr_sub: "Wymagane do Kaskady i napisów „Ty:” (30 języków w tym polski, CPU)",
  llm_title: "🤖 Kaskada LLM (llama.cpp Vulkan)",
  llm_sub: "Lokalny mózg na GPU PS5 — zero gubienia kontekstu, pełny polski (Bielik/Qwen3/Gemma)",
  tts_title: "🔊 Kaskada TTS (Synteza głosu)",
  tts_sub: "Piper .onnx (60 MB · polski/EN na CPU) albo Qwen3-TTS .gguf (10 języków, 9 głosów)",
  dl_from_hf: "1. Pobierz z internetu prosto na PS5 (HuggingFace):",
  haru_q8: "⬇️ Q8_0 (4.7 GB · Najlepszy)", haru_q4: "⬇️ Q4_K (2.8 GB · Lżejszy)",
  asr_q8: "⬇️ Qwen3 0.6B Q8 (803 MB)", asr_q4: "⬇️ Qwen3 0.6B Q4 (480 MB)",
  path_or_url: "2. Wskaż ścieżkę na PS5/FTP lub pobierz z ftp:// / https://:",
  btn_set: "Ustaw", btn_cancel_dl: "✖ Anuluj pobieranie",
  ftp_title: "📂 Wgrywasz przez FTP lub dysk USB?",
  ftp_desc1: "Wgraj pliki .gguf / .onnx z PC przez FTP (port 2121) do folderu aplikacji lub folderu modeli:",
  ftp_desc2: "Obsługiwane lokalizacje: /data/ps5buddy/models/, /data/homebrew/PPSA83602/prefix/drive_c/PS5Buddy/, /mnt/ext1/, /mnt/usb0/.",
  btn_scan: "🔍 Szukaj plików .gguf / .onnx na PS5", scanning: "Skanowanie dysków PS5 (/data, /mnt/ext1, /mnt/usb0)...",
  scan_none: "Nie znaleziono plików .gguf/.onnx w domyślnych katalogach. Wpisz ścieżkę powyżej lub pobierz z internetu.",
  set_as_haru: "Haru-4B", set_as_asr: "ASR", set_as_llm: "LLM", set_as_tts: "TTS",
  badge_check: "Sprawdzanie...", badge_dl: "⏳ Pobieranie {pct}%", badge_loaded: "✅ Załadowany ({mb} MB)",
  badge_disk: "📦 Na dysku ({mb} MB)", badge_miss: "⚠️ Brak modelu",
  path_pfx: "Ścieżka: ", path_none: "Ścieżka: nie znaleziono pliku .gguf",
  qr_cap_setup: "Skieruj aparat w telefonie (w tej samej sieci Wi-Fi) na ten kod QR, aby otworzyć konfigurację.",
  qr_cap_call: "Dla telefonu z zainstalowanym certyfikatem — otwiera od razu ekran dzwonienia HTTPS.",
  qr_btn_setup: "QR: Pierwszy start", qr_btn_call: "QR: Od razu telefon", qr_open_here: "📞 Otwórz telefon na tym urządzeniu",
  foot_local: "PS5Buddy działa w 100% lokalnie w Twojej sieci Wi-Fi (PS5: {ip}).",
  foot_priv: "Żadne nagrania głosu nie opuszczają Twojego domu.",
  t_presets_t: "⚡ Szybkie profile strojenia", t_presets_s: "1 kliknięcie ustawia akustykę i sampling — zachowuje Twoją postać i głos",
  pre_stable: "🎯 Stabilny", pre_stable_s: "Balans · 10 min · anty-echo",
  pre_loud_tv: "📺 Głośny TV", pre_loud_tv_s: "Mocna blokada echa i hałasu",
  pre_headset: "🎧 Słuchawki", pre_headset_s: "Szybkie odpowiedzi i wtrącenia",
  pre_marathon: "🧠 Długa pamięć", pre_marathon_s: "20 min kontekstu · stały głos",
  pre_concise: "📌 Konkretny Q&A", pre_concise_s: "Niska temp. · zwięzłe fakty",
  pre_buddy: "💬 Kumpel do gry", pre_buddy_s: "Luźna rozmowa i naturalny ton",
  pre_listener: "🤫 Cichy słuchacz", pre_listener_s: "Cierpliwy · nie przerywa",
  pre_lively: "⚡ Żywiołowy", pre_lively_s: "Ekspresyjny · zaczyna pierwszy",
  t_chars_t: "🎭 Gotowe postacie (Presety)", t_chars_s: "1 kliknięcie ładuje osobowość, seed głosu i dopasowane strojenie",
  ch_gamer: "🎮 Alex · Kumpel", ch_gamer_s: "Współgracz PS5 i krótkie porady",
  ch_guide: "🧭 Maya · Przewodnik", ch_guide_s: "Spokojne solucje, bossy i trofea",
  ch_chill: "🌙 Sora · Wieczór", ch_chill_s: "Ciepła, spokojna rozmowa nocą",
  ch_coach: "🗣️ Liam · Angielski", ch_coach_s: "Konwersacje i korekta po angielsku",
  ch_trivia: "🎲 Max · Quiz", ch_trivia_s: "Głosowy quiz o grach i wiedzy",
  ch_lore: "📜 Elena · RPG", ch_lore_s: "Interaktywna przygoda głosowa",
  btn_reset_ctx: "🔄 Wyczyść kontekst (zacznij nową rozmowę)",
  t_ctx_t: "🛡️ Kontekst i ochrona przed „mówieniem do siebie”", t_ctx_s: "Kontroluje pamięć rozmowy, wtrącenia AI oraz bramkę szumu / echa",
  lbl_eop: "Chęć zabierania głosu (EOP bias)", hint_eop: "Niżej (-0.5..0.0) = AI nie gada samo do siebie; wyżej (+0.3..+0.9) = odpowiada szybciej.",
  lbl_bc: "Wtrącenia „uh-huh / mhm” (Backchannel)", bc_low: "Rzadko (zalecane, mniej samogadania)", bc_mid: "Średnio", bc_high: "Często",
  lbl_maxsec: "Długość pamięci rozmowy", hint_maxsec: "Ile czasu model trzyma kontekst w VRAM (10 min ≈ 0.3 GB z 12 GB PS5).",
  lbl_idle: "Auto-reset po długiej ciszy", idle_off: "Wyłączony — nie kasuj kontekstu (Zalecane)",
  idle_60: "Po 60 s ciszy", idle_120: "Po 2 min ciszy", idle_300: "Po 5 min ciszy", idle_600: "Po 10 min ciszy",
  lbl_gate: "Bramka ciszy i anty-echo (Noise Gate)", hint_gate: "Gdy nie mówisz, wysyła czystą ciszę zamiast szumu tła lub echa z głośnika.",
  lbl_vad: "Próg mikrofonu (VAD)", hint_vad: "Podnieś, jeśli AI reaguje na dźwięk z TV, wentylator albo szum pokoju.",
  lbl_barge: "Blokada echa gdy AI mówi (Barge-in)", hint_barge: "Wyżej (2.5–3.5×) = AI nie słyszy własnego echa z głośnika telefonu.",
  lbl_agc: "Maks. wzmocnienie mikrofonu (AGC)", hint_agc: "Niżej (1.5–2.5×) zapobiega podbijaniu cichych szumów tła do poziomu mowy.",
  t_voice_t: "🎤 Blokada głosu (przeciw zmianie barwy)", t_voice_s: "Próbka głosu + stały seed kotwiczą barwę Haru-4B",
  v_default: "Domyślny", v_locked: "🔒 Zablokowany ({kb} KB)", v_none: "Głos referencyjny: brak (domyślny głos Haru-4B)", v_pfx: "Głos referencyjny: ",
  btn_rec: "🎙️ Nagraj 6 s próbkę", btn_rec_stop: "⏹ Nagrywanie ({s} s)...", btn_up_wav: "📁 Wgraj .wav",
  lbl_seed: "Stały Seed głosu (-1 = losowy)", btn_rand: "🎲 Losuj",
  lbl_guid: "Trzymanie barwy głosu (Guidance CFG)", hint_guid: "Wyżej (1.70–1.95) = głos stabilniej trzyma jedną barwę.",
  t_card_t: "🎭 Osobowość i karta postaci", t_card_s: "Określa język, imię, płeć i styl (wymaga języka ≠ auto)",
  lbl_lang: "Język rozmowy", warn_auto_card: "⚠️ W trybie „auto” Haru-4B pomija kartę postaci. Wybierz konkretny język.",
  lbl_botname: "Imię AI", lbl_gender: "Płeć głosu", g_male: "Męski (male)", g_female: "Żeński (female)",
  lbl_other: "Twoje imię (opcj.)", lbl_rel: "Relacja (opcj.)", lbl_sit: "Sytuacja / kontekst", lbl_persona: "Opis osobowości (Persona)",
  lbl_speakfirst: "AI zaczyna rozmowę jako pierwsze", hint_speakfirst: "Gdy włączone, model przywita się sam po połączeniu.",
  t_samp_t: "🧪 Parametry próbkowania (Zaawansowane)", t_samp_s: "Kontrolują kreatywność i spójność wypowiedzi",
  lbl_temp: "Temperatura", hint_temp: "Niżej (0.45–0.60) = bardziej logiczne odpowiedzi; wyżej (0.8+) = większa losowość.",
  lbl_topk: "Top-K (0 = wszystkie tokeny)", lbl_topp: "Top-P (Nucleus)",
  t_casc_t: "🔗 Ustawienia Kaskady (LLM & TTS)", t_casc_s: "Lektor Qwen3-TTS, tempo mowy i długość odpowiedzi modelu LLM",
  lbl_ttsvoice: "Głos Qwen3-TTS", lbl_llmctx: "Kontekst LLM", lbl_ttsspd: "Prędkość mowy TTS", lbl_llmtok: "Maks. długość odpowiedzi (tokeny)",
  btn_save_tune: "💾 Zapisz i zastosuj na PS5", btn_def_tune: "↩️ Przywróć domyślne", btn_back_call: "📞 Wróć do rozmowy",
  ui_lang_lbl: "Język",
  msg_rec_https: "Nagrywanie wymaga HTTPS. Otwórz HTTPS (:{port}/setup#tuning) albo wgraj plik .wav.",
  msg_rec_talk: "Mów wyraźnie przez 4–6 s (próbka zablokuje barwę głosu Haru-4B)...",
  msg_wav_up: "Wysyłanie próbki głosu na PS5...", msg_conn_err: "Błąd połączenia z PS5: ",
  msg_saved: "Zapisano!", msg_reset_ok: "Zresetowano kontekst rozmowy."
};
)PS5I18N";

inline const char* kI18nPartDeEsFr = R"PS5I18N(
L.de = {
  call_title: "PS5Buddy — Sprachanruf", pill_tuning: "🎛️ Tuning", pill_models: "Modelle", pill_qr: "QR",
  https_req: "HTTPS ist für das Smartphone-Mikrofon erforderlich.",
  https_ios_hint: "Auf dem iPhone einmalig das PS5-Zertifikat laden (Safari → Einstellungen → Vertrauen), dann HTTPS öffnen:",
  https_btn_cert: "1. Zertifikat laden (iPhone)", https_btn_open: "2. HTTPS öffnen", https_go: "Zu HTTPS (:{port})",
  ready_to_call: "PS5Buddy · Bereit zum Anrufen", live_transcript: "Live-Transkription",
  t_empty: "Tippe unten auf den grünen Hörer, um Haru-4B auf deiner PS5 anzurufen.",
  t_reset: "Neues Gespräch — Kontext geleert.",
  btn_mute: "Stumm", btn_muted: "Stumm", tv_off: "TV: AUS", tv_on: "TV: AN",
  subs_on: "Untertitel", subs_big: "Groß", subs_off: "Aus", btn_reset: "Reset",
  btn_call: "Anrufen", btn_cancel: "Abbrechen", btn_hangup: "Auflegen",
  dialing: "Rufe PS5 an...", connected: "Verbunden", speaking: "{name} spricht...",
  hearing: "Höre dich...", call_ended: "Anruf beendet · {dur}",
  srv_ready: "PS5 · Bereit", srv_loading: "Lade Modell...", srv_off: "Getrennt", srv_noconn: "Keine Verbindung", you: "Du",
  setup_title: "PS5Buddy — Einrichtung & Modelle", setup_h1: "Telefon verbinden",
  setup_sub: "Einmalige HTTPS-Einrichtung, Live-Tuning und Modellverwaltung für Haru-4B & Qwen3-ASR auf PS5.",
  miss_title: "⚠️ Haru-4B Sprachmodell fehlt auf der PS5.", miss_btn: "📦 Modell-Manager öffnen",
  ready_title: "✅ Zertifikat vertraut! Bereit zum Anrufen", ready_sub: "Dein Gerät vertraut der HTTPS-Verbindung zur PS5.",
  ready_btn: "📞 Telefon öffnen & anrufen",
  tab_ios: "📱 iOS", tab_android: "🤖 Andr", tab_models: "📦 Modelle", tab_tuning: "🎛️ Tuning", tab_qr: "📷 QR",
  ios_s1_t: "PS5-Zertifikat laden (einmalig)", ios_s1_btn: "⬇️ Zertifikat für iPhone laden",
  ios_s2_t: "In iPhone-Einstellungen vertrauen", ios_s3_t: "{bot} anrufen",
  and_s1_t: "Sicheres Telefon öffnen", and_s1_btn: "📞 Telefon öffnen (HTTPS)",
  lang_card_t: "🌍 Modellsprache (Haru-4B & ASR)", btn_apply: "Übernehmen",
  btn_set: "Setzen", btn_cancel_dl: "✖ Download abbrechen", btn_scan: "🔍 .gguf-Dateien auf PS5 suchen",
  qr_btn_setup: "QR: Einrichtung", qr_btn_call: "QR: Direkt anrufen", qr_open_here: "📞 Telefon hier öffnen",
  t_presets_t: "⚡ Schnell-Profile", pre_stable: "🎯 Stabil", pre_loud_tv: "📺 Lauter TV", pre_headset: "🎧 Headset",
  pre_marathon: "🧠 Langer Kontext", pre_concise: "📌 Präzise Q&A", pre_buddy: "💬 Gaming-Kumpel",
  pre_listener: "🤫 Ruhiger Zuhörer", pre_lively: "⚡ Lebhaft", t_chars_t: "🎭 Charakter-Vorlagen",
  btn_reset_ctx: "🔄 Kontext leeren (neues Gespräch)",
  t_ctx_t: "🛡️ Kontext & Anti-Selbstgespräch", lbl_eop: "Sprechbereitschaft (EOP-Bias)", lbl_maxsec: "Gesprächsspeicher",
  lbl_gate: "Rausch- & Anti-Echo-Sperre (Noise Gate)", lbl_vad: "Mikrofon-Schwelle (VAD)", lbl_barge: "Echo-Schutz (Barge-in)",
  lbl_agc: "Max. Mikrofon-Verstärkung (AGC)", t_voice_t: "🎤 Stimmensperre (Voice Lock)",
  v_default: "Standard", v_locked: "🔒 Gesperrt ({kb} KB)", btn_rec: "🎙️ 6s Probe aufnehmen", btn_up_wav: "📁 .wav hochladen",
  lbl_seed: "Fester Stimm-Seed (-1 = zufällig)", btn_rand: "🎲 Zufall", lbl_guid: "Stimmstabilität (Guidance CFG)",
  t_card_t: "🎭 Persönlichkeit & Charakterkarte", lbl_lang: "Gesprächssprache", lbl_botname: "KI-Name", lbl_gender: "Stimme",
  g_male: "Männlich", g_female: "Weiblich", lbl_other: "Dein Name", lbl_rel: "Beziehung", lbl_sit: "Situation",
  lbl_persona: "Persönlichkeit", lbl_speakfirst: "KI spricht zuerst", t_samp_t: "🧪 Sampling (Erweitert)", lbl_temp: "Temperatur",
  btn_save_tune: "💾 Speichern & auf PS5 anwenden", btn_def_tune: "↩️ Standard", btn_back_call: "📞 Zurück zum Anruf", ui_lang_lbl: "Sprache"
};
L.es = {
  call_title: "PS5Buddy — Llamada de voz", pill_tuning: "🎛️ Ajustes", pill_models: "Modelos", pill_qr: "QR",
  https_req: "Se requiere HTTPS para usar el micrófono.",
  https_btn_cert: "1. Descargar cert (iPhone)", https_btn_open: "2. Abrir HTTPS", https_go: "Ir a HTTPS (:{port})",
  ready_to_call: "PS5Buddy · Listo para llamar", live_transcript: "Transcripción en vivo",
  t_empty: "Pulsa el botón verde abajo para llamar a Haru-4B en tu PS5.",
  t_reset: "Nueva conversación — contexto limpiado.",
  btn_mute: "Silenciar", btn_muted: "Silenciado", tv_off: "TV: NO", tv_on: "TV: SÍ",
  subs_on: "Subtítulos", subs_big: "Grande", subs_off: "Oculto", btn_reset: "Reiniciar",
  btn_call: "Llamar", btn_cancel: "Cancelar", btn_hangup: "Colgar",
  dialing: "Llamando a PS5...", connected: "Conectado", speaking: "{name} hablando...",
  hearing: "Escuchándote...", call_ended: "Llamada terminada · {dur}",
  srv_ready: "PS5 · Listo", srv_loading: "Cargando modelo...", srv_off: "Desconectado", srv_noconn: "Sin conexión", you: "Tú",
  setup_title: "PS5Buddy — Configuración y Modelos", setup_h1: "Conecta tu teléfono",
  setup_sub: "Configuración HTTPS única, ajuste en vivo y gestión de Haru-4B y Qwen3-ASR en PS5.",
  miss_title: "⚠️ Falta el modelo de voz Haru-4B en PS5.", miss_btn: "📦 Abrir gestor de modelos",
  ready_title: "✅ ¡Certificado activo! Listo para llamar", ready_btn: "📞 Abrir teléfono y llamar",
  tab_ios: "📱 iOS", tab_android: "🤖 Andr", tab_models: "📦 Modelos", tab_tuning: "🎛️ Ajuste", tab_qr: "📷 QR",
  ios_s1_t: "Descargar certificado PS5 (una vez)", ios_s1_btn: "⬇️ Descargar cert para iPhone",
  and_s1_btn: "📞 Abrir teléfono (HTTPS)", lang_card_t: "🌍 Idioma del modelo (Haru-4B & ASR)", btn_apply: "Aplicar",
  btn_set: "Fijar", btn_cancel_dl: "✖ Cancelar descarga", btn_scan: "🔍 Buscar archivos .gguf en PS5",
  qr_btn_setup: "QR: Configuración", qr_btn_call: "QR: Llamada directa", qr_open_here: "📞 Abrir teléfono aquí",
  t_presets_t: "⚡ Perfiles rápidos", pre_stable: "🎯 Estable", pre_loud_tv: "📺 TV alta", pre_headset: "🎧 Auriculares",
  pre_marathon: "🧠 Memoria larga", pre_concise: "📌 Conciso", pre_buddy: "💬 Amigo gamer",
  pre_listener: "🤫 Oyente tranquilo", pre_lively: "⚡ Animado", t_chars_t: "🎭 Personajes listos",
  btn_reset_ctx: "🔄 Limpiar contexto (nueva charla)",
  t_ctx_t: "🛡️ Contexto y anti-eco", lbl_eop: "Ganas de hablar (EOP bias)", lbl_maxsec: "Memoria de conversación",
  lbl_gate: "Puerta de silencio y anti-eco", lbl_vad: "Umbral de micrófono (VAD)", lbl_barge: "Bloqueo de eco (Barge-in)",
  lbl_agc: "Ganancia máx. mic (AGC)", t_voice_t: "🎤 Bloqueo de voz (Voice Lock)",
  v_default: "Por defecto", v_locked: "🔒 Bloqueada ({kb} KB)", btn_rec: "🎙️ Grabar muestra 6s", btn_up_wav: "📁 Subir .wav",
  lbl_seed: "Semilla fija de voz (-1 = azar)", btn_rand: "🎲 Azar", lbl_guid: "Estabilidad de voz (Guidance CFG)",
  t_card_t: "🎭 Personalidad y ficha", lbl_lang: "Idioma", lbl_botname: "Nombre IA", lbl_gender: "Voz",
  g_male: "Masculina", g_female: "Femenina", lbl_other: "Tu nombre", lbl_rel: "Relación", lbl_sit: "Situación",
  lbl_persona: "Personalidad", lbl_speakfirst: "La IA habla primero", t_samp_t: "🧪 Muestreo (Avanzado)", lbl_temp: "Temperatura",
  btn_save_tune: "💾 Guardar y aplicar en PS5", btn_def_tune: "↩️ Restablecer", btn_back_call: "📞 Volver a llamada", ui_lang_lbl: "Idioma"
};
L.fr = {
  call_title: "PS5Buddy — Appel vocal", pill_tuning: "🎛️ Réglages", pill_models: "Modèles", pill_qr: "QR",
  https_req: "HTTPS requis pour le microphone du téléphone.",
  https_btn_cert: "1. Certificat (iPhone)", https_btn_open: "2. Ouvrir HTTPS", https_go: "Passer en HTTPS (:{port})",
  ready_to_call: "PS5Buddy · Prêt à appeler", live_transcript: "Transcription en direct",
  t_empty: "Touchez le bouton vert ci-dessous pour appeler Haru-4B sur votre PS5.",
  t_reset: "Nouvelle conversation — contexte effacé.",
  btn_mute: "Muet", btn_muted: "Muet", tv_off: "TV : OFF", tv_on: "TV : ON",
  subs_on: "Sous-titres", subs_big: "Grand", subs_off: "Caché", btn_reset: "Reset",
  btn_call: "Appeler", btn_cancel: "Annuler", btn_hangup: "Raccrocher",
  dialing: "Appel vers PS5...", connected: "Connecté", speaking: "{name} parle...",
  hearing: "Vous écoute...", call_ended: "Appel terminé · {dur}",
  srv_ready: "PS5 · Prêt", srv_loading: "Chargement...", srv_off: "Déconnecté", srv_noconn: "Hors ligne", you: "Vous",
  setup_title: "PS5Buddy — Configuration et Modèles", setup_h1: "Connectez votre téléphone",
  setup_sub: "Configuration HTTPS unique, réglage en direct et gestion de Haru-4B et Qwen3-ASR sur PS5.",
  miss_title: "⚠️ Modèle vocal Haru-4B manquant sur PS5.", miss_btn: "📦 Ouvrir les modèles",
  ready_title: "✅ Certificat approuvé ! Prêt à appeler", ready_btn: "📞 Ouvrir et appeler",
  tab_ios: "📱 iOS", tab_android: "🤖 Andr", tab_models: "📦 Modèles", tab_tuning: "🎛️ Réglage", tab_qr: "📷 QR",
  ios_s1_btn: "⬇️ Télécharger cert iPhone", and_s1_btn: "📞 Ouvrir le téléphone (HTTPS)",
  lang_card_t: "🌍 Langue du modèle (Haru-4B & ASR)", btn_apply: "Appliquer",
  btn_set: "Définir", btn_cancel_dl: "✖ Annuler", btn_scan: "🔍 Scanner .gguf sur PS5",
  t_presets_t: "⚡ Profils rapides", pre_stable: "🎯 Stable", pre_loud_tv: "📺 TV forte", pre_headset: "🎧 Casque",
  pre_marathon: "🧠 Mémoire 20m", pre_concise: "📌 Précis", pre_buddy: "💬 Compagnon jeu",
  pre_listener: "🤫 Auditeur calme", pre_lively: "⚡ Vif", t_chars_t: "🎭 Personnages prêts",
  btn_reset_ctx: "🔄 Effacer le contexte",
  t_ctx_t: "🛡️ Contexte & anti-écho", lbl_eop: "Réactivité vocale (EOP bias)", lbl_maxsec: "Mémoire de conversation",
  lbl_gate: "Porte de silence & anti-écho", lbl_vad: "Seuil micro (VAD)", lbl_barge: "Anti-écho IA (Barge-in)",
  lbl_agc: "Gain micro max (AGC)", t_voice_t: "🎤 Verrouillage de voix",
  v_default: "Par défaut", v_locked: "🔒 Verrouillée ({kb} Ko)", btn_rec: "🎙️ Enregistrer 6s", btn_up_wav: "📁 Importer .wav",
  lbl_seed: "Seed fixe (-1 = aléatoire)", btn_rand: "🎲 Hasard", lbl_guid: "Stabilité vocale (CFG)",
  t_card_t: "🎭 Personnalité", lbl_lang: "Langue", lbl_botname: "Nom IA", lbl_gender: "Voix",
  g_male: "Masculine", g_female: "Féminine", lbl_other: "Votre nom", lbl_rel: "Relation", lbl_sit: "Situation",
  lbl_persona: "Personnalité", lbl_speakfirst: "L'IA parle en premier", t_samp_t: "🧪 Échantillonnage", lbl_temp: "Température",
  btn_save_tune: "💾 Enregistrer sur PS5", btn_def_tune: "↩️ Défaut", btn_back_call: "📞 Retour à l'appel", ui_lang_lbl: "Langue"
};
)PS5I18N";

inline const char* kI18nPartItPtRu = R"PS5I18N(
L.it = {
  call_title: "PS5Buddy — Chiamata vocale", pill_tuning: "🎛️ Taratura", pill_models: "Modelli", pill_qr: "QR",
  ready_to_call: "PS5Buddy · Pronto", live_transcript: "Trascrizione live",
  t_empty: "Tocca il pulsante verde qui sotto per chiamare Haru-4B sulla tua PS5.",
  t_reset: "Nuova conversazione — contesto azzerato.",
  btn_mute: "Muto", btn_muted: "Muto", tv_off: "TV: OFF", tv_on: "TV: ON",
  subs_on: "Sottotitoli", subs_big: "Grandi", subs_off: "Nascosti", btn_reset: "Reset",
  btn_call: "Chiama", btn_cancel: "Annulla", btn_hangup: "Chiudi",
  dialing: "Chiamata PS5...", connected: "Connesso", speaking: "{name} parla...",
  hearing: "Ti ascolto...", call_ended: "Chiamata terminata · {dur}",
  srv_ready: "PS5 · Pronto", srv_loading: "Caricamento...", srv_off: "Disconnesso", you: "Tu",
  setup_h1: "Collega il telefono", ready_title: "✅ Certificato attivo! Pronto", ready_btn: "📞 Apri e chiama",
  tab_models: "📦 Modelli", tab_tuning: "🎛️ Tara", btn_apply: "Applica", btn_set: "Imposta",
  t_presets_t: "⚡ Profili rapidi", pre_stable: "🎯 Stabile", pre_loud_tv: "📺 TV alta", pre_headset: "🎧 Cuffie",
  pre_marathon: "🧠 Memoria 20m", pre_concise: "📌 Conciso", pre_buddy: "💬 Compagno di gioco",
  pre_listener: "🤫 Ascoltatore calmo", pre_lively: "⚡ Vivace", t_chars_t: "🎭 Personaggi pronti",
  btn_reset_ctx: "🔄 Azzera contesto",
  t_ctx_t: "🛡️ Contesto e anti-eco", t_voice_t: "🎤 Blocco voce", v_default: "Predefinita", v_locked: "🔒 Bloccata ({kb} KB)",
  btn_rec: "🎙️ Registra 6s", btn_up_wav: "📁 Carica .wav", t_card_t: "🎭 Personalità",
  btn_save_tune: "💾 Salva e applica su PS5", btn_def_tune: "↩️ Predefiniti", btn_back_call: "📞 Torna alla chiamata", ui_lang_lbl: "Lingua"
};
L.pt = {
  call_title: "PS5Buddy — Chamada de voz", pill_tuning: "🎛️ Ajustes", pill_models: "Modelos", pill_qr: "QR",
  ready_to_call: "PS5Buddy · Pronto para ligar", live_transcript: "Transcrição ao vivo",
  t_empty: "Toque no botão verde abaixo para ligar para o Haru-4B no seu PS5.",
  t_reset: "Nova conversa — contexto limpo.",
  btn_mute: "Mudo", btn_muted: "Mudo", tv_off: "TV: OFF", tv_on: "TV: ON",
  subs_on: "Legendas", subs_big: "Grande", subs_off: "Ocultas", btn_reset: "Reset",
  btn_call: "Ligar", btn_cancel: "Cancelar", btn_hangup: "Desligar",
  dialing: "Ligando para PS5...", connected: "Conectado", speaking: "{name} falando...",
  hearing: "Ouvindo você...", call_ended: "Chamada encerrada · {dur}",
  srv_ready: "PS5 · Pronto", srv_loading: "Carregando...", srv_off: "Desconectado", you: "Você",
  setup_h1: "Conecte seu celular", ready_title: "✅ Certificado ativo! Pronto", ready_btn: "📞 Abrir e ligar",
  tab_models: "📦 Modelos", tab_tuning: "🎛️ Ajuste", btn_apply: "Aplicar", btn_set: "Definir",
  t_presets_t: "⚡ Perfis rápidos", pre_stable: "🎯 Estável", pre_loud_tv: "📺 TV alta", pre_headset: "🎧 Fone",
  pre_marathon: "🧠 Memória 20m", pre_concise: "📌 Direto", pre_buddy: "💬 Parceiro gamer",
  pre_listener: "🤫 Ouvinte calmo", pre_lively: "⚡ Animado", t_chars_t: "🎭 Personagens prontos",
  btn_reset_ctx: "🔄 Limpar contexto",
  t_ctx_t: "🛡️ Contexto e anti-eco", t_voice_t: "🎤 Trava de voz", v_default: "Padrão", v_locked: "🔒 Travada ({kb} KB)",
  btn_rec: "🎙️ Gravar 6s", btn_up_wav: "📁 Enviar .wav", t_card_t: "🎭 Personalidade",
  btn_save_tune: "💾 Salvar e aplicar no PS5", btn_def_tune: "↩️ Padrão", btn_back_call: "📞 Voltar à chamada", ui_lang_lbl: "Idioma"
};
L.ru = {
  call_title: "PS5Buddy — Голосовой звонок", pill_tuning: "🎛️ Настройка", pill_models: "Модели", pill_qr: "QR",
  ready_to_call: "PS5Buddy · Готов к звонку", live_transcript: "Живая расшифровка",
  t_empty: "Нажмите зелёную кнопку ниже, чтобы позвонить Haru-4B на вашей PS5.",
  t_reset: "Новый разговор — контекст очищен.",
  btn_mute: "Микр.", btn_muted: "Выкл.", tv_off: "ТВ: ВЫКЛ", tv_on: "ТВ: ВКЛ",
  subs_on: "Субтитры", subs_big: "Крупно", subs_off: "Скрыто", btn_reset: "Сброс",
  btn_call: "Позвонить", btn_cancel: "Отмена", btn_hangup: "Завершить",
  dialing: "Звоним на PS5...", connected: "На связи", speaking: "{name} говорит...",
  hearing: "Слышу вас...", call_ended: "Звонок завершён · {dur}",
  srv_ready: "PS5 · Готов", srv_loading: "Загрузка...", srv_off: "Отключён", you: "Вы",
  setup_h1: "Подключите телефон", ready_title: "✅ Сертификат принят! Можно звонить", ready_btn: "📞 Открыть и позвонить",
  tab_models: "📦 Модели", tab_tuning: "🎛️ Тюн.", btn_apply: "Применить", btn_set: "Задать",
  t_presets_t: "⚡ Быстрые профили", pre_stable: "🎯 Стабильный", pre_loud_tv: "📺 Громкий ТВ", pre_headset: "🎧 Гарнитура",
  pre_marathon: "🧠 Память 20м", pre_concise: "📌 Кратко", pre_buddy: "💬 Игровой друг",
  pre_listener: "🤫 Тихий слушатель", pre_lively: "⚡ Живой", t_chars_t: "🎭 Готовые персонажи",
  btn_reset_ctx: "🔄 Очистить контекст",
  t_ctx_t: "🛡️ Контекст и защита от эха", t_voice_t: "🎤 Фиксация голоса", v_default: "По умолч.", v_locked: "🔒 Зафикс. ({kb} КБ)",
  btn_rec: "🎙️ Записать 6 с", btn_up_wav: "📁 Загрузить .wav", t_card_t: "🎭 Персонаж",
  btn_save_tune: "💾 Сохранить и применить", btn_def_tune: "↩️ Сброс", btn_back_call: "📞 К звонку", ui_lang_lbl: "Язык"
};
)PS5I18N";

inline const char* kI18nPartCjkCore = R"PS5I18N(
L.ja = {
  call_title: "PS5Buddy — 音声通話", pill_tuning: "🎛️ 調整", pill_models: "モデル", pill_qr: "QR",
  ready_to_call: "PS5Buddy · 通話準備完了", live_transcript: "ライブ文字起こし",
  t_empty: "下の緑のボタンを押してPS5のHaru-4Bに通話しましょう。",
  t_reset: "新しい会話 — コンテキストをリセットしました。",
  btn_mute: "ミュート", btn_muted: "ミュート中", tv_off: "TV: OFF", tv_on: "TV: ON",
  subs_on: "字幕", subs_big: "大", subs_off: "非表示", btn_reset: "リセット",
  btn_call: "通話", btn_cancel: "キャンセル", btn_hangup: "終了",
  dialing: "PS5へ発信中...", connected: "通話中", speaking: "{name} 発話中...",
  hearing: "聞き取り中...", call_ended: "通話終了 · {dur}",
  srv_ready: "PS5 · 準備完了", srv_loading: "読込中...", srv_off: "未接続", you: "あなた",
  setup_h1: "スマホを接続", ready_title: "✅ 証明書OK！通話できます", ready_btn: "📞 通話画面を開く",
  tab_models: "📦 モデル", tab_tuning: "🎛️ 調整", btn_apply: "適用", btn_set: "設定",
  t_presets_t: "⚡ クイックプリセット", pre_stable: "🎯 安定", pre_loud_tv: "📺 TV大音量", pre_headset: "🎧 ヘッドセット",
  pre_marathon: "🧠 長期記憶20分", pre_concise: "📌 簡潔Q&A", pre_buddy: "💬 ゲーム仲間",
  pre_listener: "🤫 聞き役", pre_lively: "⚡ 活発", t_chars_t: "🎭 キャラクタープリセット",
  btn_reset_ctx: "🔄 会話コンテキストをリセット",
  t_ctx_t: "🛡️ コンテキストとエコー対策", t_voice_t: "🎤 声の固定 (Voice Lock)", v_default: "標準", v_locked: "🔒 固定済 ({kb} KB)",
  btn_rec: "🎙️ 6秒録音", btn_up_wav: "📁 .wav選択", t_card_t: "🎭 キャラクター設定",
  btn_save_tune: "💾 PS5に保存して適用", btn_def_tune: "↩️ 初期値", btn_back_call: "📞 通話へ戻る", ui_lang_lbl: "言語"
};
L.ko = {
  call_title: "PS5Buddy — 음성 통화", pill_tuning: "🎛️ 튜닝", pill_models: "모델", pill_qr: "QR",
  ready_to_call: "PS5Buddy · 통화 준비 완료", live_transcript: "실시간 자막",
  t_empty: "아래 녹색 통화 버튼을 눌러 PS5의 Haru-4B와 통화하세요.",
  t_reset: "새 대화 — 컨텍스트가 초기화되었습니다.",
  btn_mute: "음소거", btn_muted: "음소거됨", tv_off: "TV: 끔", tv_on: "TV: 켬",
  subs_on: "자막", subs_big: "크게", subs_off: "숨김", btn_reset: "초기화",
  btn_call: "통화", btn_cancel: "취소", btn_hangup: "종료",
  dialing: "PS5 연결 중...", connected: "통화 중", speaking: "{name} 말하는 중...",
  hearing: "듣는 중...", call_ended: "통화 종료 · {dur}",
  srv_ready: "PS5 · 준비됨", srv_loading: "로딩 중...", srv_off: "연결 끊김", you: "나",
  setup_h1: "휴대폰 연결", ready_title: "✅ 인증서 신뢰됨! 통화 가능", ready_btn: "📞 통화 열기",
  tab_models: "📦 모델", tab_tuning: "🎛️ 튜닝", btn_apply: "적용", btn_set: "설정",
  t_presets_t: "⚡ 빠른 프리셋", pre_stable: "🎯 안정적", pre_loud_tv: "📺 큰 TV 소리", pre_headset: "🎧 헤드셋",
  pre_marathon: "🧠 긴 기억 20분", pre_concise: "📌 핵심 Q&A", pre_buddy: "💬 게임 친구",
  pre_listener: "🤫 조용한 청취", pre_lively: "⚡ 활발함", t_chars_t: "🎭 캐릭터 프리셋",
  btn_reset_ctx: "🔄 대화 컨텍스트 초기화",
  t_ctx_t: "🛡️ 컨텍스트 및 에코 방지", t_voice_t: "🎤 목소리 고정 (Voice Lock)", v_default: "기본", v_locked: "🔒 고정됨 ({kb} KB)",
  btn_rec: "🎙️ 6초 녹음", btn_up_wav: "📁 .wav 업로드", t_card_t: "🎭 캐릭터 설정",
  btn_save_tune: "💾 PS5에 저장 및 적용", btn_def_tune: "↩️ 기본값", btn_back_call: "📞 통화로 돌아가기", ui_lang_lbl: "언어"
};
L.zh = {
  call_title: "PS5Buddy — 语音通话", pill_tuning: "🎛️ 调优", pill_models: "模型", pill_qr: "二维码",
  ready_to_call: "PS5Buddy · 准备就绪", live_transcript: "实时字幕",
  t_empty: "点击下方绿色通话按钮，与 PS5 上的 Haru-4B 开始语音通话。",
  t_reset: "新对话 — 上下文已清除。",
  btn_mute: "静音", btn_muted: "已静音", tv_off: "电视: 关", tv_on: "电视: 开",
  subs_on: "字幕", subs_big: "大号", subs_off: "隐藏", btn_reset: "重置",
  btn_call: "呼叫", btn_cancel: "取消", btn_hangup: "挂断",
  dialing: "正在呼叫 PS5...", connected: "已接通", speaking: "{name} 正在说话...",
  hearing: "正在听您说...", call_ended: "通话结束 · {dur}",
  srv_ready: "PS5 · 就绪", srv_loading: "加载模型中...", srv_off: "已断开", you: "我",
  setup_h1: "连接手机", ready_title: "✅ 证书已信任！可以通话", ready_btn: "📞 打开通话",
  tab_models: "📦 模型", tab_tuning: "🎛️ 调优", btn_apply: "应用", btn_set: "设置",
  t_presets_t: "⚡ 快捷预设", pre_stable: "🎯 稳定", pre_loud_tv: "📺 电视外放", pre_headset: "🎧 耳机低延迟",
  pre_marathon: "🧠 20分钟记忆", pre_concise: "📌 简洁问答", pre_buddy: "💬 游戏搭档",
  pre_listener: "🤫 安静倾听", pre_lively: "⚡ 活泼", t_chars_t: "🎭 角色预设",
  btn_reset_ctx: "🔄 清除上下文 (重新开始)",
  t_ctx_t: "🛡️ 上下文与防回声", t_voice_t: "🎤 音色锁定 (Voice Lock)", v_default: "默认", v_locked: "🔒 已锁定 ({kb} KB)",
  btn_rec: "🎙️ 录制 6 秒样本", btn_up_wav: "📁 上传 .wav", t_card_t: "🎭 角色设定",
  btn_save_tune: "💾 保存并应用到 PS5", btn_def_tune: "↩️ 恢复默认", btn_back_call: "📞 返回通话", ui_lang_lbl: "语言"
};

const SUPPORTED = Object.keys(L);
const LABELS = [
  { code: "auto", label: "Auto (PS5)" },
  { code: "en", label: "English" },
  { code: "pl", label: "Polski" },
  { code: "de", label: "Deutsch" },
  { code: "es", label: "Español" },
  { code: "fr", label: "Français" },
  { code: "it", label: "Italiano" },
  { code: "pt", label: "Português" },
  { code: "ru", label: "Русский" },
  { code: "ja", label: "日本語" },
  { code: "ko", label: "한국어" },
  { code: "zh", label: "中文" }
];
const norm = raw => {
  if (!raw) return "";
  const s = String(raw).toLowerCase().trim().split(/[-_., ]/)[0];
  return SUPPORTED.includes(s) ? s : "";
};
const listeners = [];
function resolveLang() {
  try {
    const saved = localStorage.getItem("ps5buddy_ui_lang");
    if (saved && saved !== "auto" && SUPPORTED.includes(saved)) return saved;
  } catch (_) {}
  const fromConsole = norm(window.__PS5_CONSOLE_LANG__);
  if (fromConsole) return fromConsole;
  const nav = norm((navigator.languages && navigator.languages[0]) || navigator.language || "");
  return nav || "en";
}
let cur = resolveLang();
function t(key, vars) {
  let s = (L[cur] && L[cur][key]) || (L.en && L.en[key]) || key;
  if (vars) {
    Object.keys(vars).forEach(k => { s = s.split("{" + k + "}").join(String(vars[k])); });
  }
  return s;
}
function applyDom(vars) {
  document.documentElement.lang = cur;
  document.querySelectorAll("[data-i18n]").forEach(el => {
    const k = el.getAttribute("data-i18n");
    if (k) el.textContent = t(k, vars);
  });
  document.querySelectorAll("[data-i18n-title]").forEach(el => {
    const k = el.getAttribute("data-i18n-title");
    if (k) el.title = t(k, vars);
  });
}
function setLang(code) {
  try {
    if (!code || code === "auto") localStorage.removeItem("ps5buddy_ui_lang");
    else if (SUPPORTED.includes(code)) localStorage.setItem("ps5buddy_ui_lang", code);
  } catch (_) {}
  cur = resolveLang();
  applyDom();
  listeners.forEach(fn => { try { fn(cur); } catch (_) {} });
}
window.PS5_I18N = {
  t, applyDom, setLang,
  getLang: () => cur,
  getStored: () => { try { return localStorage.getItem("ps5buddy_ui_lang") || "auto"; } catch (_) { return "auto"; } },
  labels: LABELS,
  onChange: fn => listeners.push(fn)
};
})();
)PS5I18N";

inline std::string build_web_i18n_js() {
    std::string js;
    js.reserve(46000);
    js += kI18nPartEn;
    js += kI18nPartPl;
    js += kI18nPartDeEsFr;
    js += kI18nPartItPtRu;
    js += kI18nPartCjkCore;
    return js;
}

} // namespace web_ui
} // namespace ps5buddy
