; PS5Buddy — In-process Haru-4B running directly on PS5 RADV Vulkan (8160 MiB VRAM)
; under prospero-win / TrinityXSX (single-process Wine runtime).
;
; Audio out: WinMM waveOut -> wineps5.prx -> PS5 libSceAudioOut (HDMI / DualSense headset)
; Audio in:  PS5M UDP (:24001) <- ps5_mic_bridge.elf (libSceAudioIn DualSense mic) or PC sender
; Log file:  C:\PS5Buddy\ps5buddy.log (readable over FTP from prefix/drive_c/PS5Buddy/)
[application]
id = ps5buddy-haru
name = PS5Buddy (Haru-4B)
executable = C:\PS5Buddy\ps5buddy.exe
working_directory = C:\PS5Buddy
arguments = --mode embedded --speech-lib C:\PS5Buddy\speech.dll --model C:\PS5Buddy\Haru-4B.gguf --compute-device Vulkan0 --asr-model C:\PS5Buddy\Qwen3-ASR-0.6B.gguf --asr-device cpu --mic-udp 24001 --web-port 8765 --web-tls-port 8443 --vad-threshold 0.008 --no-hid --hud --hud-fullscreen --speak-first --lang en --eop-bias 0.45 --max-seconds 180 --max-rss-mb 10240 --min-free-mb 512 --log-file C:\PS5Buddy\ps5buddy.log --verbose
prefix = default
runtime = wine-wow64
architecture = pe64
graphics = auto

[display]
desktop = 1920x1080

[input]
mode = xinput

[debug]
winedebug = err+all,+loaddll
