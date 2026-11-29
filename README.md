# PS5Buddy

Lekki, wieloplatformowy demon głosowy **C++17** (*full-duplex*, 7,5 Hz / 133 ms) łączący mikrofon i przycisk wyciszenia pada **DualSense** z konwersacyjnym modelem głosowym **Haru-4B** (`speech.cpp`).

Zaprojektowany pod rygorystyczny budżet pamięci i pracę w tle:
- **Zero ciężkich zależności** (czysty C++17, wbudowany klient RFC 6455 WebSocket z SHA-1/Base64, bezalokacyjne bufory kołowe SPSC na ścieżce audio, ~256 KB buforów audio).
- **Pięć przełączalnych trybów działania (`--mode`):**
  1. **`embedded` (Haru-4B bezpośrednio na PS5 pod `prospero-win` / TrinityXSX RADV Vulkan — 8160 MiB VRAM):** Jednoprocesowy runtime (zero `CreateProcess`) ładujący dynamicznie `speech.dll` (`libspeech` C API v4.3) oraz plik `Haru-4B.gguf` (np. `Q8_0` 6,62 GB lub `Q6_K` 5,61 GB) bezpośrednio na GPU konsoli PS5 (`Vulkan0`). Audio wyjściowe trafia natywnie przez WinMM `waveOut` → `wineps5.prx` → PS5 `libSceAudioOut`, a mikrofon pada DualSense trafia po UDP (`--mic-udp 24001`, protokół `PS5M` v1) z lekkiego mostka natywnego `ps5_mic_bridge.elf` (`libSceAudioIn.sprx`).
  2. **`cascade` (zalecany dla języka polskiego na PC z GPU 6 GB VRAM, klient <15 MB RAM):** DualSense VAD (z pre-roll 400 ms i przerywaniem *barge-in*) → **`qwen3-asr-1.7b:q5_k`** (1,41 GB, pełne wsparcie polskiego) → lokalny **LLM w Ollama** (`gemma3:4b`, `num_ctx=4096`) → **TTS** (`/v1/audio/speech`, lokalny mostek Windows SAPI5 `Microsoft Paulina` / Piper, 0 MB VRAM).
  3. **`remote` (Haru-4B full-duplex w tle, <10 MB RAM):** Cienki demon przechwytuje mikrofon z pada DualSense (48 kHz), dekymuje z filtrem FIR do natywnego formatu Haru-4B (**24 kHz mono PCM16, 3200 próbek / 133,3 ms**) i strumieniuje przez WebSocket (`/v1/dialogue`) do `speech serve haru-4b` w sieci LAN.
  4. **`local` (tryb samodzielny / Linux z Vulkanem na 16 GB RAM):** Uruchamia `speech worker <Haru-4B.gguf>` bezpośrednio lokalnie z **watchdogiem pamięci RAM** (`--min-free-mb`, `--idle-unload`).
  5. **`loopback` (diagnostyka offline):** Testuje pełny łańcuch mikrofon DualSense → resampler → VAD/Mute → wyjście audio bez modelu AI.

## Architektura

```text
DualSense Mic (48 kHz)
   │  [WinMM / ALSA / FreeBSD OSS]
   ▼
SPSC RingBuffer (lock-free, 128 KB)
   │
   ▼
AudioResampler (5-tap FIR 48→24 kHz mono)
   │
   ▼
VoiceActivityDetector (RMS + ZCR + adaptive noise floor + echo-guard barge-in)
   │  ◀── DualSense HID (przycisk Mute buttons[2] & 0x04 ⇄ pomarańczowa dioda LED 0x02)
   ▼
7.5 Hz Frame Dispatcher (3200 próbek = 133.3 ms)
   ├── --mode remote   ──► RFC 6455 WebSocket ──► speech serve haru-4b (/v1/dialogue)
   ├── --mode local    ──► speech worker (Vulkan/CPU) + MemoryWatchdog auto-unload
   └── --mode loopback ──► lokalne echo diagnostyczne
   │
   ▼
AudioResampler (24→48 kHz) ─► SPSC RingBuffer ─► Głośnik pada / Słuchawki
```

## Budowanie

### Windows (MSVC / Visual Studio Build Tools)

```powershell
# W powłoce z zainicjalizowanym vcvars64.bat:
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

### Linux (PC lub Linux na konsoli z Vulkanem)

```bash
# Opcjonalnie dla natywnego ALSA: sudo apt install libasound2-dev
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

### FreeBSD / POSIX

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

## Szybki start

### 1. Test pełnego łańcucha audio i DualSense (bez modelu AI)

```powershell
.\build\Release\ps5buddy.exe --mode loopback --verbose
```

### 2. Test trybu LAN z wbudowanym mock-serwerem WebSocket

Terminal 1 (serwer mock):
```powershell
python scripts/mock_haru_server.py --host 127.0.0.1 --port 8080 --mode echo
```

Terminal 2 (demon PS5Buddy):
```powershell
.\build\Release\ps5buddy.exe --mode remote --host 127.0.0.1 --port 8080 --verbose
```

### 3. Tryb produkcyjny LAN z prawdziwym Haru-4B (`speech.cpp`)

Na komputerze z GPU (Vulkan/CUDA/Metal) w sieci lokalnej:
```powershell
.\scripts\run_haru_lan_server.ps1 -Model haru-4b:q8_0 -Port 8080
```

Na urządzeniu z padem DualSense (zużycie RAM <20 MB):
```bash
./ps5buddy --mode remote --host 192.168.1.50 --port 8080 --lang pl --max-rss-mb 32
```

### 4. Tryb w pełni lokalny (`speech.cpp` z Vulkanem i strażnikiem pamięci)

```bash
./ps5buddy --mode local \
  --speech-bin /usr/local/bin/speech \
  --model /models/Haru-4B-Q4_K_M.gguf \
  --min-free-mb 2048 \
  --idle-unload 120 \
  --max-rss-mb 6144
```

### 5. Uruchamianie Haru-4B bezpośrednio na konsoli PS5 (`prospero-win` / TrinityXSX)

`ps5buddy.exe` jest budowane ze statycznym CRT (`/MT`) i zawiera wbudowany **Vulkan IAT shim** (omijający bug `VK_KHR_internally_synchronized_queues` / `memcmp` paddingu `VkDeviceQueueInfo2` w `win32u/vulkan.c` na RADV 26.2.0).

**Zmierzone wyniki na żywej konsoli PS5 (`Vulkan0 igpu PS5 — 12.00 GB total, 11.80 GB free`):**
- **`Haru-4B-Q8_0.gguf` (pełne 6,62 GB):** ładowanie **5,31 s**, inferencja **`avg = 44,7 ms/ramkę`** (budżet real-time **133,3 ms** — **3× szybciej niż czas rzeczywisty**), wyjście audio natywnie przez `libSceAudioOut`, RSS hosta **213 MB**.
- **`Haru-4B-Q5_K.gguf` (4,70 GiB):** ładowanie **5,94 s**, inferencja **`avg = 36,7 ms/ramkę`** (`max = 36,9 ms`).

1. **Przygotowanie paczki i wysyłka na PS5 przez FTP (wykorzystuje `D:\TrinityXSX\tools\ftp_put_tree.py`):**
   ```powershell
   # Wysyłka pełnego Q8_0 + profili na PS5 po FTP (port 2121):
   .\scripts\deploy_to_ps5.ps1 -Action Deploy -Ps5Host <IP_PS5> -Quant q8_0
   ```
2. **Profile `prospero-win`:** `ps5/ps5buddy-haru.profile` (ciągła rozmowa) oraz `ps5/ps5buddy-haru-bench.profile` (60-ramkowy benchmark wydajności) trafiają do `/data/prospero-win/profiles/`.
3. **Mikrofon na PS5 (dwie opcje):**
   - **Natywny DualSense na PS5 (100% bez PC):** `ps5/ps5_mic_bridge/ps5_mic_bridge.elf` (<1 MB RAM, `libSceAudioIn.sprx` → UDP `127.0.0.1:24001`, budowany automatycznie przez GitHub Actions z `ps5-payload-sdk v0.50`). Wysyłka na PS5 (`elfldr:9021`):
     ```powershell
     python scripts/send_elf_to_ps5.py --host <IP_PS5> --elf ps5_mic_bridge.elf
     ```
   - **Żywy mikrofon z PC / DualSense USB → PS5 (`--mode forward`):** uruchom `PS5Buddy (Haru-4B)` na PS5 i odpal na PC `scripts\run_pc_mic_to_ps5.bat <IP_PS5>` (lub `ps5buddy.exe --mode forward --host <IP_PS5> --port 24001`).
4. **Odczyt logów wydajności z konsoli po uruchomieniu:**
   ```powershell
   .\scripts\deploy_to_ps5.ps1 -Action FetchLog -Ps5Host <IP_PS5>
   ```

## Obsługa pada DualSense

- **Przycisk wyciszenia mikrofonu (pod przyciskiem PS):** wykrywany przez raporty HID (`0x01` USB / `0x31` Bluetooth, bit `0x04` w `buttons[2]`). Przełącza wyciszenie w locie.
- **Pomarańczowa dioda LED na przycisku Mute (raport USB `0x02`, bajt `0x09`):**
  - **Wyłączona (`0x00`):** mikrofon aktywny, połączenie z backendem gotowe.
  - **Ciągłe pomarańczowe światło (`0x01`):** mikrofon wyciszony.
  - **Pulsujące światło (`0x02`):** ponowne łączenie z serwerem LAN lub tryb oszczędzania RAM (`STANDBY_LOW_MEM`).
- Na Windows dodatkowo działają klawisze w konsoli: `[m]` wyciszenie, `[s]` statystyki (RAM / ramki / VAD), `[q]` wyjście.

## Struktura projektu

- `include/ps5buddy/` — publiczne nagłówki modułów (konfiguracja, SPSC ring buffer, resampler, VAD, DualSense HID, Audio HAL, WebSocket, backendy, watchdog, demon).
- `src/` — implementacja C++17 (WinMM / ALSA / FreeBSD OSS, Windows HID / Linux `hidraw`, WinSock2 / POSIX sockets).
- `tests/unit_tests.cpp` — testy jednostkowe i test integracyjny pełnego dupleksu przez lokalny serwer WebSocket z weryfikacją budżetu RSS.
- `scripts/` — `mock_haru_server.py` (testowy serwer `/v1/dialogue`) oraz `run_haru_lan_server.ps1`.
