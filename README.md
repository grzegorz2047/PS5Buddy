# PS5Buddy (`PPSA83602`)

**Samodzielna aplikacja na PlayStation 5 (Title ID `PPSA83602`)** oraz wieloplatformowy demon głosowy **C++17** (*full-duplex*, 7,5 Hz / 133 ms), który uruchamia konwersacyjny model głosowy **Haru-4B** + transkrypcję na żywo **Qwen3-ASR-0.6B** w 100% lokalnie na **PS5 RADV Vulkan GPU** (lub PC) — z ekranem TV HUD, kreatorem QR, rozmowami jak przez telefon w przeglądarce smartfona oraz wbudowanym **menedżerem modeli i języków**.

---

## Najważniejsze funkcje

- **Samodzielna aplikacja PS5 (`PPSA83602`) — własny kafelek na ekranie głównym PS5:**
  - Nie wymaga osobnej instalacji `prospero-win` — zawiera własny natywny launcher MIT (`eboot.bin`), zaktualizowany runtime Wine/RADV (`pw_runner.bin` + `wineserver.prx` + `lapy.elf`), `ps5buddy.exe`, `speech.dll` (`speech.cpp v0.11.2` Vulkan) oraz OpenSSL 3.
  - Budowana reprodukowalnie w GitHub Actions jako **ProsperoStore `PPSA83602.zip`** oraz zweryfikowany przez `fsck_ufs` obraz UFS2 **`PPSA83602.ffpkg`**.
- **Rozmowa jak przez telefon w przeglądarce (iPhone Safari / Android Chrome):**
  - Wbudowany natywny serwer **HTTPS/WSS (`:8443`) + HTTP (`:8765`)** z automatycznym generowaniem certyfikatu Apple-iOS Local CA (`ca.cer`) bezpośrednio na konsoli PS5 pod aktualny adres IP w sieci Wi-Fi.
  - Pełny dupleks 24 kHz PCM16, transkrypcja na żywo („Ty:” + „Haru-4B:”), przyciski wyciszenia, głośnika i dźwięku z TV.
- **Ekran TV 1920×1080 + kreator QR dla początkujących:**
  - Kod QR ISO/IEC 18004 wyświetlany bezpośrednio na ekranie telewizora — wystarczy zeskanować telefonem, aby zainstalować certyfikat i pobrać/wskazać modele.
- **Wbudowany Menedżer Modeli (`Haru-4B` i `Qwen3-ASR-0.6B`) + wybór języka na żywo:**
  - **Pobieranie prosto z internetu na PS5** (HuggingFace HTTPS z paskiem postępu na telefonie i TV — `Q8_0` lub mniejszy `Q4_K` dla obu modeli).
  - **Pobieranie z własnego adresu `ftp://` lub `https://`** bezpośrednio na konsolę.
  - **Wskazanie istniejącej ścieżki na PS5 / FTP / USB** (`/data/...`, `/mnt/usb0/...`, `/mnt/ext1/...`) + 1-klik **auto-skan plików `.gguf`** ze wszystkich dysków konsoli.
  - **Zmiana języka modelu w locie** bez restartu konsoli spośród wszystkich dostępnych natywnych języków Haru-4B (`auto`, `en`, `de`, `es`, `fr`, `ja`, `ko`, `pt`, `ru`, `zh`) z zapisem w `models.cfg`.
- **Zmierzona wydajność na prawdziwym PS5 (`Vulkan0 igpu PS5`):**
  - **`Haru-4B-Q8_0.gguf`:** ładowanie **5,3–5,5 s**, inferencja **`~42–46 ms / ramkę`** (budżet real-time **133,3 ms** — **~3× szybciej niż czas rzeczywisty**).
  - **`Qwen3-ASR-0.6B` (CPU, 4 wątki o niskim priorytecie):** ładowanie **1,06 s**, zero spowalniania ramek GPU Haru-4B.

---

## Instalacja samodzielnej aplikacji na PS5 (`PPSA83602`)

1. Pobierz gotowy artefakt **`PS5Buddy-PPSA83602-standalone`** z zakładki **Actions → Standalone PS5 App (PPSA83602)**:
   - **`PPSA83602.zip`** — instalacja przez **ProsperoStore** lub rozpakowanie do `/data/homebrew/PPSA83602` / katalogu aplikacji, **lub**
   - **`PPSA83602.ffpkg.zip`** — rozpakuj `PPSA83602.ffpkg` i zainstaluj jako obraz UFS2.
2. Uruchom kafelek **PS5Buddy** z ekranu głównego PS5.
   - Przy pierwszym uruchomieniu launcher automatycznie przygotuje `/data/homebrew/PPSA83602/`, wygeneruje certyfikat HTTPS pod IP Twojego PS5 i wyświetli **kod QR** na ekranie TV.
   - Przyszłe aktualizacje aplikacji nadpisują wyłącznie binaria (`runtime-stamp.txt`) — **pobrane modele `.gguf`, konfiguracja `models.cfg` oraz certyfikat iPhone'a zostają nietknięte!**
3. Zeskanuj **kod QR** telefonem (w tej samej sieci Wi-Fi):
   - W zakładce **📦 Modele** pobierz **`Haru-4B`** (oraz opcjonalnie **`Qwen3-ASR-0.6B`**) bezpośrednio z internetu na PS5, pobierz z `ftp://...`, albo wgraj pliki przez FTP do `/data/ps5buddy/models/` (lub `/data/homebrew/PPSA83602/prefix/drive_c/PS5Buddy/`) i kliknij **🔍 Szukaj plików .gguf na PS5**.
   - Wybierz preferowany **język modelu** (np. `en`, `de`, `es`, `fr`, `ja`, `ko`, `pt`, `ru`, `zh` lub `auto`).
   - W zakładce **📱 iPhone** lub **🤖 Android** dokończ 1-minutową konfigurację HTTPS i kliknij **📞 Otwórz telefon i zadzwoń**!

---

## Tryby działania (`--mode`)

| Tryb | Zastosowanie |
|---|---|
| `embedded` | **Domyślny na PS5 (`PPSA83602`):** jednoprocesowy `speech.dll` (`Vulkan0`) + `Haru-4B` + opcjonalny `Qwen3-ASR-0.6B` + TV HUD + serwer rozmów telefonicznych HTTPS/WSS + Menedżer Modeli. |
| `cascade` | Tryb PC z obsługą **języka polskiego** (`qwen3-asr` → Ollama LLM → TTS SAPI5/Piper, mieści się w 6 GB VRAM). |
| `remote` | Lekki klient (<10 MB RAM) strumieniujący mikrofon DualSense przez RFC 6455 WebSocket (`/v1/dialogue`) do `speech serve haru-4b` w sieci LAN. |
| `local` | Samodzielny tryb PC/Linux z lokalnym procesem `speech worker` i watchdogiem RAM (`--min-free-mb`, `--idle-unload`). |
| `forward` | Przekazuje mikrofon z PC / DualSense USB po UDP (`PS5M` v1) bezpośrednio do PS5Buddy na PS5. |
| `loopback` | Diagnostyka offline łańcucha audio + przycisku Mute i diody LED pada DualSense. |

---

## Budowanie ze źródeł

### 1. Windows (`ps5buddy.exe` + 17 testów C++17)

```powershell
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
.\build\Release\ps5buddy_tests.exe
```

### 2. Samodzielna paczka PS5 (`PPSA83602.zip` + `PPSA83602.ffpkg`) na Linux (Ubuntu 24.04)

Szczegóły w [standalone/README.md](standalone/README.md). Po zbudowaniu `ps5buddy.exe` i umieszczeniu go z `libssl-3-x64.dll` i `libcrypto-3-x64.dll` w katalogu `runtime/`:

```bash
bash tools/build-standalone-ffpkg.sh \
  --runtime ./runtime \
  --content-version 01.000.001 \
  --output dist/PPSA83602.ffpkg \
  --zip-output dist/PPSA83602.zip
```

Skrypt automatycznie weryfikuje SHA-256 przypiętych zależności z [`pins.env`](pins.env) (`prospero-win v0.3.0`, `speech.cpp v0.11.2`, `ps5-payload-sdk v0.50`, `PS5-Lapy-JB-Daemon`, `UFS2Tool`, `Wine`), buduje `wineserver.prx`, `lapy.elf`, natywny launcher MIT `eboot.bin`, `pw_runner.bin` oraz weryfikuje końcowy obraz UFS2 przez `fsck_ufs -n`.

### 3. Linux / FreeBSD (daemon PC)

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

---

## Struktura projektu

- `include/ps5buddy/`, `src/` — rdzeń C++17: `ModelManager` (HTTPS/HTTP/FTP streaming + skanowanie `.gguf` + języki + `models.cfg`), `WebCallServer` (HTTPS/WSS + auto-generacja Local CA OpenSSL 3 + `/api/models*`), `QrCode` (ISO/IEC 18004), `HudWindow` (1920×1080 TV HUD), `EmbeddedSpeechBackend` (Vulkan IAT shim + Haru-4B + Qwen3-ASR), `DualSenseHid`, SPSC RingBuffer, FIR Resampler, VAD.
- `standalone/` — samodzielna paczka PS5 `PPSA83602`: natywny launcher MIT (`native/launcher.c`, `prefix_seed.c`, `crt0.c`), builder `pw_runner.bin`, `stage.py`, `image.py` (`PPSA83602.zip` + `PPSA83602.ffpkg`), testy `test_standalone.py`, ikona `assets/icon0.png` oraz patche `wineserver.prx` (`0997..0999`).
- `patches/prospero-win/` — minimalny, weryfikowany w CI zestaw 3 patchy na `prospero-win v0.3.0`.
- `sce_sys/` — metadane PS5 (`param.json`, 512×512 `icon0.png`) dla `PPSA83602`.
- `ps5/` — profil `ps5buddy-haru.profile`, plik flag `ps5buddy.args` oraz natywny mostek mikrofonu DualSense `ps5_mic_bridge.elf`.
- `tests/unit_tests.cpp` — 17 testów jednostkowych i integracyjnych (audio, WS, QR RS, ModelManager HTTPS/language/persistence, OpenSSL 3 auto-TLS).
