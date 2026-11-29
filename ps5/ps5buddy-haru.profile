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
arguments = --args-file C:\PS5Buddy\ps5buddy.args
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
