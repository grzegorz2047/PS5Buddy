; PS5Buddy — 60-frame Vulkan benchmark of Haru-4B on PS5 RADV (12 GiB unified VRAM).
; Loads Haru-4B.gguf, runs 60 full-duplex frames (~8 s), writes exact ms/frame + VRAM
; telemetry to C:\PS5Buddy\ps5buddy-bench.log, and exits cleanly to the PS5 home screen.
[application]
id = ps5buddy-haru-bench
name = PS5Buddy Benchmark (Haru-4B)
executable = C:\PS5Buddy\ps5buddy.exe
working_directory = C:\PS5Buddy
arguments = --mode embedded --speech-lib C:\PS5Buddy\speech.dll --model C:\PS5Buddy\Haru-4B.gguf --compute-device Vulkan0 --mic-udp 24001 --no-hid --hud --hud-fullscreen --speak-first --lang en --eop-bias 0.45 --max-seconds 60 --benchmark-frames 60 --max-rss-mb 10240 --min-free-mb 512 --log-file C:\PS5Buddy\ps5buddy-bench.log --verbose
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
