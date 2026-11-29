# PS5Buddy (`PPSA83602`)

> **📖 User Guides / Poradniki:**
> **[🇬🇧 Beginner's Guide (English)](docs/GUIDE_EN.md)** · **[🇵🇱 Poradnik krok po kroku (Polski)](docs/GUIDE_PL.md)** · **[⚙️ Standalone PS5 Architecture](standalone/README.md)** · **[⬇️ Latest PS5 Builds (Actions)](https://github.com/grzegorz2047/PS5Buddy/actions/workflows/standalone-ps5-app.yml)**

**PS5Buddy** is a standalone **PlayStation 5 application (`PPSA83602`)** and lightweight cross-platform **C++17** full-duplex voice AI companion (7.5 Hz / 133 ms frames) that runs **[Haru-4B](https://huggingface.co/sakasegawa/Haru-4B-GGUF)** + live **[Qwen3-ASR-0.6B](https://huggingface.co/sakasegawa/Qwen3-ASR-0.6B-GGUF)** speech transcription **100% locally on your PS5's RADV Vulkan GPU** (or PC) — with a 1080p TV HUD, QR code setup wizard, smartphone browser phone calls, and a built-in Model & Language Manager.

No cloud accounts, no subscriptions, and no voice data ever leaves your local Wi-Fi network.

---

## Key Features

- **Standalone PS5 Home Screen App (`PPSA83602`) — No Separate `prospero-win` Required**
  - Ships with its own 512×512 PS5 Home Screen tile, MIT-licensed native PS5 launcher (`eboot.bin`), patched `prospero-win v0.3.0` Wine/RADV runner (`pw_runner.bin` + `wineserver.prx` + `lapy.elf`), `ps5buddy.exe`, `speech.dll` (`speech.cpp v0.11.3` Vulkan), and OpenSSL 3.
  - Built reproducibly in GitHub Actions as both a **ProsperoStore `PPSA83602.zip`** archive and an `fsck_ufs`-verified read-only UFS2 **`PPSA83602.ffpkg`** image.
  - Non-destructive updates via `runtime-stamp.txt`: upgrading the app refreshes only the runtime binaries while preserving your downloaded `.gguf` models, `models.cfg`, and trusted phone CA certificate.
- **Browser Phone Call Mode (iPhone Safari & Android Chrome)**
  - Call your AI companion straight from your smartphone's web browser like a real phone call — full-duplex 24 kHz PCM16 audio, live dual-speaker transcript (`You:` & `Haru-4B:`), mute, speaker, and TV audio toggle.
  - Built-in native **TLS 1.3 HTTPS/WSS (`:8443`) + HTTP (`:8765`)** server that automatically mints an Apple-iOS-compliant Local CA (`ca.cer`) and SAN leaf certificate on-console for whatever LAN IP your PS5 receives.
- **1080p TV HUD + ISO/IEC 18004 QR Code Setup Wizard**
  - Renders a live conversation HUD and scannable QR code directly on your TV so beginners can connect a phone in under a minute without typing IP addresses.
- **Built-in Model & Language Manager (for Both `Haru-4B` and `Qwen3-ASR-0.6B`)**
  - **Direct Internet Download onto PS5:** 1-tap HTTPS streaming download from HuggingFace (`Q8_0` recommended or lighter `Q4_K`) with live progress & speed on both phone and TV HUD.
  - **FTP / Custom URL Pull:** paste any `ftp://...` or `https://...` URL to pull models straight onto the console.
  - **Custom PS5 Path & Auto-Scan:** point to models anywhere on PS5 storage (`/data/...`, `/mnt/usb0/...`, `/mnt/ext1/...`) or tap **Scan PS5** to auto-detect all `.gguf` files.
  - **Live Language Switcher:** switch between all supported native `Haru-4B` languages (`auto`, `en`, `de`, `es`, `fr`, `ja`, `ko`, `pt`, `ru`, `zh`) live without restarting the console or reloading the 4.7 GB model.
- **Live Model Tuning & Voice Lock (`/setup#tuning`):**
  - **1-Tap Presets:** *Stable (Recommended)*, *Gaming Buddy*, *Quiet Listener*, and *Lively*, plus instant manual conversation reset.
  - **Voice Lock (Prevents Voice Drift):** record a 6-second reference voice directly from your phone browser (or upload a `.wav` / `.voice.gguf`), pin a fixed sampling `seed`, and adjust `guidance_scale` (`1.0–2.0`).
  - **Longer Context & Anti-Self-Talk:** 10-minute default KV-cache window (`max_seconds` tunable `1–30 min`), disabled silent auto-reset, tunable `eop_bias`, `backchannel`, Noise Gate, VAD threshold, AI echo-guard (`barge-in`), and AGC gain cap — plus full character card & sampling controls (`temperature`, `top_k`, `top_p`), all persisted in `models.cfg`.
- **Automatic PS5 Console Language Localization (11 UI Languages):**
  - Reads the PS5 system language natively via `sceSystemServiceParamGetInt(SCE_SYSTEM_SERVICE_PARAM_ID_LANG)` in `pw_runner.bin` (and `GetUserDefaultUILanguage()` on Windows PC), automatically adapting the **TV HUD**, **Phone Setup / Models / Tuning / QR UI**, **Phone Call dialer** (`EN`, `PL`, `DE`, `ES`, `FR`, `IT`, `PT`, `RU`, `JA`, `KO`, `ZH`), and initial `Haru-4B` model language on first launch.
- **Measured Performance on Real PlayStation 5 Hardware (`Vulkan0 igpu PS5`)**
  - **`Haru-4B-Q8_0.gguf`:** loads in **~5.3–5.5 s**, runs at **`~42–46 ms/frame`** (real-time budget is **133.3 ms** — **~3× faster than real-time**).
  - **`Qwen3-ASR-0.6B` (CPU, 4 low-priority threads):** loads in **1.06 s** with zero GPU contention against Haru-4B.

---

## Quick Start

Want a friendly, step-by-step walkthrough with zero technical jargon?
- 👉 **[Read the English User Guide (`docs/GUIDE_EN.md`)](docs/GUIDE_EN.md)**
- 👉 **[Przeczytaj polski poradnik krok po kroku (`docs/GUIDE_PL.md`)](docs/GUIDE_PL.md)**

In short:
1. Download **`PS5Buddy-PPSA83602-standalone`** from [GitHub Actions](https://github.com/grzegorz2047/PS5Buddy/actions/workflows/standalone-ps5-app.yml) and install `PPSA83602.zip` (ProsperoStore) or `PPSA83602.ffpkg` (UFS2).
2. Open **PS5Buddy** on your PS5 Home Screen and scan the **QR code** on your TV with your phone.
3. Open the **📦 Modele** tab to download `Haru-4B` (and optional `Qwen3-ASR-0.6B`) straight to the PS5 — or point to existing `.gguf` files via FTP/USB — and choose your preferred language.
4. Complete the one-time HTTPS setup on your phone (**📱 iPhone** or **🤖 Android** tab) and press the **green call button** to start talking!

---

## Architecture & Operating Modes (`--mode`)

```text
Phone Browser (HTTPS/WSS :8443)  ──┐
DualSense Mic / PS5M UDP (:24001) ─┴──► VoiceDaemon (24 kHz mono, 133.3 ms frames, SPSC RingBuffers, VAD)
                                             │
                                             ├── --mode embedded ──► speech.dll (Vulkan0 Haru-4B + CPU Qwen3-ASR)
                                             │                         └── ModelManager (HTTPS/FTP/Scan/Lang)
                                             │                         └── 1920x1080 TV HUD + QR + WinMM -> libSceAudioOut
                                             ├── --mode cascade  ──► Qwen3-ASR -> Ollama LLM -> SAPI5/Piper TTS (Polish/6GB VRAM)
                                             ├── --mode remote   ──► RFC 6455 WebSocket -> LAN speech serve haru-4b (<10 MB RAM)
                                             ├── --mode local    ──► Local speech worker + MemoryWatchdog auto-unload
                                             ├── --mode forward  ──► Forward PC/DualSense mic over LAN UDP (PS5M v1) to PS5
                                             └── --mode loopback ──► Offline audio + DualSense Mute/LED diagnostic
```

| Mode | Purpose |
|---|---|
| `embedded` | **Default on PS5 (`PPSA83602`):** single-process `speech.dll` (`Vulkan0` with built-in RADV IAT shim) + `Haru-4B` + companion `Qwen3-ASR-0.6B` + TV HUD + Browser Phone Call HTTPS/WSS server + Model Manager. |
| `cascade` | PC mode supporting **Polish & other languages** (`qwen3-asr` → Ollama LLM → SAPI5/Piper TTS; fits in 6 GB VRAM). |
| `remote` | Ultra-lightweight (<10 MB RAM) DualSense mic/speaker client streaming over WebSocket to a LAN `speech serve haru-4b` host. |
| `local` | Standalone PC/Linux mode managing a local `speech worker` process with automatic RAM pressure standby (`--min-free-mb`, `--idle-unload`). |
| `forward` | Streams your PC / USB DualSense microphone to PS5Buddy running on your PS5 via low-latency UDP (`PS5M` v1). |
| `loopback` | Offline diagnostic verifying DualSense mic, resampler, VAD, Mute button, and orange LED without loading an AI model. |

---

## DualSense Hardware Controls (PC & USB)

- **Mute Button (below the PS button):** read via HID input reports (`0x01` USB / `0x31` Bluetooth, bit `0x04` in `buttons[2]`) to toggle mic mute live.
- **Orange Mute LED (USB report `0x02`, byte `0x09`):** Off = active, Solid = muted, Pulsing = reconnecting or low-RAM standby.
- **Optional native PS5 mic bridge:** `ps5/ps5_mic_bridge/ps5_mic_bridge.elf` (<1 MB RAM, `libSceAudioIn.sprx` → UDP `127.0.0.1:24001`) lets you speak into your PS5 DualSense controller without a phone or PC.

---

## Building from Source

### Windows (`ps5buddy.exe` + 19 C++17 unit & integration tests)

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
.\build\Release\ps5buddy_tests.exe
```

`ps5buddy.exe` links with static CRT (`/MT`) and imports only 7 standard Windows/Wine DLLs (`WS2_32`, `WINMM`, `HID`, `SETUPAPI`, `USER32`, `GDI32`, `KERNEL32`). `speech.dll`, `libssl-3-x64.dll`, and `libcrypto-3-x64.dll` are loaded dynamically at runtime.

### Standalone PS5 Package (`PPSA83602.zip` & `PPSA83602.ffpkg` on Ubuntu 24.04)

See [standalone/README.md](standalone/README.md). Place `ps5buddy.exe`, `libssl-3-x64.dll`, and `libcrypto-3-x64.dll` into `./runtime` and run:

```bash
bash tools/build-standalone-ffpkg.sh \
  --runtime ./runtime \
  --content-version 01.000.001 \
  --output dist/PPSA83602.ffpkg \
  --zip-output dist/PPSA83602.zip
```

The script verifies SHA-256 checksums for every pinned upstream dependency in [`pins.env`](pins.env) (`prospero-win v0.3.0`, `speech.cpp v0.11.3`, `ps5-payload-sdk v0.50`, `PS5-Lapy-JB-Daemon`, `UFS2Tool`, `Wine`), builds `wineserver.prx`, `lapy.elf`, the MIT native launcher `eboot.bin`, `pw_runner.bin`, and verifies the final UFS2 image with `fsck_ufs -n`.

### Linux / FreeBSD (PC daemon)

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

---

## Repository Layout

- `docs/` — User guides in [English (`GUIDE_EN.md`)](docs/GUIDE_EN.md) and [Polish (`GUIDE_PL.md`)](docs/GUIDE_PL.md).
- `include/ps5buddy/`, `src/` — C++17 core: `ModelManager` (HTTPS/HTTP/FTP downloader, `.gguf` scanner, live language config), `WebCallServer` (HTTPS/WSS + on-console OpenSSL 3 CA minting + REST API), `QrCode` (ISO/IEC 18004), `HudWindow` (1920×1080 TV HUD), `EmbeddedSpeechBackend` (Vulkan IAT shim + Haru-4B + Qwen3-ASR), `DualSenseHid`, SPSC RingBuffer, FIR Resampler, and VAD.
- `standalone/` — Self-contained PS5 `PPSA83602` packaging: MIT native launcher (`native/launcher.c`, `prefix_seed.c`, `crt0.c`), `build_runner.py`, `stage.py`, `image.py`, unit tests (`test_standalone.py`), 512×512 icon, and PS5 `wineserver.prx` patches (`0997..0999`).
- `patches/prospero-win/` — Minimal, CI-verified 3-patch series for pinned `prospero-win v0.3.0`.
- `sce_sys/` — PlayStation 5 title metadata (`param.json` & `icon0.png` for `PPSA83602`).
- `ps5/` — Default profile (`ps5buddy-haru.profile`), runtime flags (`ps5buddy.args`), and native DualSense mic bridge (`ps5_mic_bridge/`).
- `tests/unit_tests.cpp` — 17 automated C++ unit & integration tests.
