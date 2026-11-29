# PS5Buddy — User Guide (English)

> 🇵🇱 Szukasz polskiej wersji poradnika? **[Kliknij tutaj: Poradnik po polsku (`GUIDE_PL.md`)](GUIDE_PL.md)** · **[← Back to README](../README.md)**

Welcome! This guide walks you through installing and using **PS5Buddy (`PPSA83602`)** on your PlayStation 5 step by step — no programming or terminal experience needed.

---

## What You Need

1. **A jailbroken PlayStation 5** (capable of installing homebrew apps via ProsperoStore or UFS2 `.ffpkg`).
2. **A smartphone (iPhone or Android)** connected to the **same home Wi-Fi network** as your PS5.
3. **~6 GB of free storage on your PS5** (internal `/data` SSD, M.2 `/mnt/ext1`, or USB drive `/mnt/usb0`) for the AI voice models.

> **Privacy note:** Everything runs 100% locally on your PS5 GPU. Your voice never leaves your home Wi-Fi network.

---

## Step 1: Install PS5Buddy on Your PS5

1. Download the latest **`PS5Buddy-PPSA83602-standalone`** build from [GitHub Actions](https://github.com/grzegorz2047/PS5Buddy/actions/workflows/standalone-ps5-app.yml).
2. Inside the download you will find two formats — choose whichever you prefer:
   - **`PPSA83602.zip`** — install directly via **ProsperoStore** (or extract the `PPSA83602` app folder to your PS5).
   - **`PPSA83602.ffpkg.zip`** — unzip it to get `PPSA83602.ffpkg` and install it as a UFS2 homebrew app image.
3. You will now see a **PS5Buddy** tile on your PS5 Home Screen. You do **not** need to install `prospero-win` separately.

---

## Step 2: Launch PS5Buddy and Scan the QR Code

1. Open **PS5Buddy** on your PS5.
   - The very first launch takes a few seconds longer while it prepares `/data/homebrew/PPSA83602/` and generates a private HTTPS certificate for your PS5's IP address.
2. Once the PS5Buddy screen appears on your TV, you will see a **QR code** on the right side (plus your PS5's local address, e.g. `http://192.168.1.170:8765/`).
3. Point your **phone's camera** at the QR code and open the link.
   - **iPhone tip:** Open the link in **Safari** (not Chrome or an in-app QR browser), because iOS only allows installing certificates from Safari.

---

## Step 3: Install the AI Models (`Haru-4B` & `Qwen3-ASR`)

The app installer itself is small because it does not bundle the multi-gigabyte AI model files. On your phone, tap the **📦 Modele** tab to set up both models:

- **`Haru-4B` (Required):** The main real-time voice AI companion running on your PS5 GPU.
- **`Qwen3-ASR-0.6B` (Optional, recommended):** Transcribes what *you* say live onto the TV and phone screen (`You: ...`).

You have **three easy ways** to get each model (mix and match however you like):

### Option A — Download Straight from the Internet onto PS5 (Easiest)
1. Under **🧠 Haru-4B**, tap:
   - **⬇️ Q8_0 (4.7 GB · Best quality)** — recommended on PS5, runs ~3× faster than real-time!
   - or **⬇️ Q4_K (2.8 GB · Smaller)** — faster download, uses less disk space.
2. Optionally, under **🎙️ Qwen3-ASR-0.6B**, tap **⬇️ Q8_0 (803 MB)** or **⬇️ Q4_K (480 MB)**.
3. Watch the live progress bar & MB/s speed right on your phone (and on your TV screen!). As soon as a download finishes, PS5Buddy automatically loads the model — no restart required.

### Option B — Download from Your Own FTP or HTTP Server (`ftp://` / `https://`)
If you already have the `.gguf` files hosted on a NAS or local PC FTP/HTTP server:
1. Paste the URL into the path field of `Haru-4B` or `Qwen3-ASR-0.6B`, for example:
   - `ftp://192.168.1.10/models/Haru-4B-Q8_0.gguf`
   - `ftp://user:pass@192.168.1.10:21/Qwen3-ASR-0.6B-Q8_0.gguf`
   - `https://example.com/Haru-4B-Q8_0.gguf`
2. Tap **Ustaw** — PS5Buddy streams the file directly to your PS5 and loads it automatically.

### Option C — Upload via PS5 FTP or Use a USB / M.2 Drive
If you prefer copying files from your computer to your PS5 via FTP (FileZilla / WinSCP, port `2121`) or plugging in a USB drive:
1. Copy `Haru-4B.gguf` and/or `Qwen3-ASR-0.6B.gguf` to any of these folders:
   - `/data/ps5buddy/models/` *(recommended shared folder)*
   - `/data/homebrew/PPSA83602/prefix/drive_c/PS5Buddy/`
   - `/mnt/usb0/ps5buddy/models/` *(USB drive)*
   - `/mnt/ext1/ps5buddy/models/` *(internal M.2 SSD)*
2. Tap **🔍 Szukaj plików .gguf na PS5** at the bottom of the **📦 Modele** tab, then tap **Ustaw jako Haru-4B** or **Ustaw jako ASR** next to each found file!
3. If your `.gguf` file is in any other custom folder on the PS5 (for example `/data/my_models/Haru.gguf`), just type that full `/data/...` path into the text box and tap **Ustaw**.

> **Saved permanently:** Your chosen paths and language are saved in `models.cfg` and are **kept intact** even when you install a newer version of PS5Buddy.

---

## Step 4: Choose the AI Model Language

At the top of the **📦 Modele** tab you will find **🌍 Język modelu (Haru-4B & ASR)**:

1. Open the dropdown and select any native language supported by `Haru-4B`:
   - `Auto` (automatic detection)
   - `English (en)`, `Deutsch (de)`, `Español (es)`, `Français (fr)`, `Japanese (ja)`, `Korean (ko)`, `Português (pt)`, `Russian (ru)`, `Chinese (zh)`
2. Tap **Zastosuj**.
3. The change takes effect **immediately** (PS5Buddy resets the dialogue session in ~50 ms without reloading the 4.7 GB model) and is remembered across restarts.

---

## Step 5: One-Time Phone Setup (Enable Microphone over HTTPS)

Modern phones require an encrypted **HTTPS** connection to let a web page use your microphone. PS5Buddy creates a private certificate on your PS5 automatically — here is how to trust it once:

### On iPhone / iPad (Safari)
1. Tap the **📱 iPhone** tab on the setup page (make sure you are in **Safari**).
2. Tap **⬇️ Pobierz certyfikat dla iPhone** → tap **Allow** → **Close**.
3. Open the iPhone **Settings** app:
   - **Step 2a:** Tap **Profile Downloaded** (near the top) → **Install** → enter your passcode → **Install** → **Done**.
   - **Step 2b:** Go to **General → About → Certificate Trust Settings** → turn **ON** the switch for **PS5Buddy Local CA** → **Continue**.
4. Switch back to Safari! A green banner (**✅ Certyfikat działa!**) will appear automatically — tap **📞 Otwórz telefon i zadzwoń**.
   - *Tip:* In Safari, tap **Share → Add to Home Screen** to pin the PS5Buddy phone dialer like a native iOS app!

### On Android (Chrome)
1. Tap the **🤖 Android** tab and press **📞 Otwórz telefon (HTTPS)**.
2. Chrome will show a warning about the local PS5 certificate. Tap **Advanced** → **Proceed to `<PS5 IP>`**.
3. Allow microphone access when prompted — you are ready to talk!

---

## Step 6: Calling & Talking to Haru-4B

On the **Phone Call screen** (`https://<PS5-IP>:8443/`):
- **Green Phone Button:** Start a call. Haru-4B starts a fresh conversation session and greets you automatically.
- **Red Phone Button:** Hang up cleanly.
- **Mute Button:** Temporarily mute your phone's microphone.
- **TV Audio Button:** Choose whether Haru-4B's voice plays only on your phone (private call) or **also** through your PS5 TV speakers.
- **Live Transcript:** Watch both **`You:`** (from `Qwen3-ASR-0.6B`) and **`Haru-4B:`** appear live on your phone and on your PS5 TV screen!
- **Top-right `🎛️ Strojenie`, `Modele`, `QR` pills:** Jump straight to live Model Tuning, Model Manager, Language Picker, or QR codes anytime.
- **`Reset` button (next to Subtitles):** Starts a fresh conversation (~50 ms, no model reload) whenever you want to clear context.

---

## Step 7: Live Model Tuning (`🎛️ Strój` tab / `/setup#tuning`)

Fine-tune Haru-4B live from your phone or PC browser (persisted in `models.cfg` across restarts):

- **⚡ 1-Tap Presets:** `🎯 Stable (Recommended)`, `💬 Gaming Buddy`, `🤫 Quiet Listener`, and `⚡ Lively`.
- **🛡️ Longer Context & Anti-Self-Talk:**
  - **Context window (`max_seconds`):** defaults to **10 minutes** (`600 s`, tunable `1–30 min`), with automatic silence-reset **disabled** by default so context is never wiped unexpectedly.
  - **Turn-taking eagerness (`eop_bias`):** defaults to `0.00` (official Haru-4B baseline). Lower it (`-0.35`) if the AI interrupts or talks to itself; raise it for faster replies.
  - **Noise Gate & Echo Guard (`gate_silence_when_idle`, `VAD`, `Barge-in`, `AGC`):** blocks ambient room noise and phone speakerphone echo from looping back into Haru-4B.
- **🎤 Voice Lock (Prevents Voice Drift):**
  - Record a **6-second reference voice sample** straight in your phone browser (over HTTPS), upload any `.wav`, or point to a `.wav` / `.voice.gguf` file on PS5, combined with a **fixed `Seed`** and higher **`Guidance CFG` (`1.70–1.90`)** so Haru-4B stays locked to one consistent voice.
- **🎭 Character Card & Sampling:** Live language, AI name, gender, your name, relationship, situation, persona prompt, speak-first toggle, temperature, Top-K, and Top-P.
- **🌐 Automatic Console UI Language:** PS5Buddy reads your PS5 system language automatically (`EN`, `PL`, `DE`, `ES`, `FR`, `IT`, `PT`, `RU`, `JA`, `KO`, `ZH`) for both the TV HUD and smartphone web UI (with a manual `🌐 Auto (PS5)` selector in the header).

> **Alternative (No Phone Needed):** You can also talk using a PS5 DualSense controller directly by sending `ps5_mic_bridge.elf` to your PS5 (`elfldr:9021`), or stream a PC microphone to the PS5 using `ps5buddy.exe --mode forward --host <PS5-IP> --port 24001`.

---

## Troubleshooting

- **iPhone says "cannot download profile" or nothing happens:** Make sure you opened the setup page in **Safari** (not Chrome, Firefox, or the camera preview). Use the **Copy URL** button and paste it into Safari.
- **Green banner doesn't show on iPhone after installing profile:** Double-check **Step 2b** (*Settings → General → About → Certificate Trust Settings → enable PS5Buddy Local CA*). Both steps 2a and 2b are required by iOS.
- **"Missing Haru-4B model" warning:** Open the **📦 Modele** tab and either tap **⬇️ Q8_0** to download directly onto PS5 or tap **🔍 Szukaj plików .gguf na PS5** to point to an existing file.
- **My PS5 got a new IP address from my router:** Just scan the new QR code on your TV! PS5Buddy automatically reuses your existing **PS5Buddy Local CA** and signs a new certificate for the new IP, so **you do NOT need to reinstall the certificate on iPhone**.
- **Will updating PS5Buddy erase my models?** No! Updates only replace the app binaries (`ps5buddy.exe`, `speech.dll`, OpenSSL DLLs) and leave all `.gguf` models, `models.cfg`, and certificates untouched.
