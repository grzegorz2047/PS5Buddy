# PS5Buddy Standalone PS5 App (`PPSA83602`)

Self-contained PlayStation 5 Home Screen application (**Title ID `PPSA83602`**) that runs **PS5Buddy** (`Haru-4B` on PS5 RADV Vulkan + optional `Qwen3-ASR-0.6B` + native TV HUD + QR setup + smartphone browser phone calls + built-in Model Manager) with **no separate `prospero-win` installation required**.

## Architecture

1. **MIT Native PS5 Launcher (`eboot.bin`)** — compiled from `standalone/native/{crt0.c,launcher.c,prefix_seed.c,launcher.ld}`:
   - Seeds `/data/homebrew/PPSA83602/{prefix,profiles}` from `/app0/data-seed` on first launch.
   - Refreshes only `prefix/drive_c/PS5Buddy` binaries when an update ships a newer `runtime-stamp.txt`, keeping user-downloaded `*.gguf` models, `models.cfg`, and trusted iPhone Local CA certificates untouched.
   - Transfers control to `/app0/runtime/pw_runner.bin` with `profile=ps5buddy-haru`.
2. **Patched PS5 Wine Runner (`runtime/pw_runner.bin` + `wineserver.prx` + `lapy.elf`)**:
   - Built from pinned `prospero-win v0.3.0` (`404cac6e`) with `patches/prospero-win/*.patch` and `standalone/prospero-win-overlay/wine/patches/0997..0999` (UID 0 elevation via `lapy.elf`, descriptor-based `wineserver.prx` directory inspection on `/data`, and `D:/E:/F:` PS5 storage drive mappings).
3. **PS5Buddy Runtime (`data-seed/prefix/drive_c/PS5Buddy/`)**:
   - `ps5buddy.exe` (static `/MT`, zero CRT DLL deps), `speech.dll` (`speech.cpp v0.11.2` Vulkan), `libssl-3-x64.dll` + `libcrypto-3-x64.dll` (dynamic OpenSSL 3 for native HTTPS/WSS + on-console Apple-iOS CA cert minting + HuggingFace HTTPS model downloads), and `ps5buddy.args` (`--model auto --asr-model auto`).

## Packaging Outputs

`tools/build-standalone-ffpkg.sh` produces both:
- **`PPSA83602.zip`** — ProsperoStore / folder-install archive with Unix executable bits (`0755`)
- **`PPSA83602.ffpkg`** — `fsck_ufs`-verified read-only UFS2 image (via `UFS2Tool`)

## Installing Models on First Launch

Models (`Haru-4B.gguf` and optional `Qwen3-ASR-0.6B.gguf`) are **not** bundled inside the app package (they are ~5.5 GB combined). On first launch:
1. Scan the **QR code** shown on the PS5 TV screen with your phone.
2. Open the **📦 Modele** tab to:
   - Download `Haru-4B` (`Q8_0` or `Q4_K`) and `Qwen3-ASR-0.6B` directly from HuggingFace onto the PS5, **or**
   - Pull from an `ftp://` / `https://` URL, **or**
   - Point to any existing `.gguf` on PS5 (`/data/ps5buddy/models/`, `/mnt/usb0/`, `/mnt/ext1/`, `/data/homebrew/PPSA83602/prefix/drive_c/PS5Buddy/`) — or click **Szukaj plików .gguf na PS5** to auto-detect!
   - Pick the active model language (`auto`, `en`, `de`, `es`, `fr`, `ja`, `ko`, `pt`, `ru`, `zh`) live without restarting!
