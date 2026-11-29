#!/usr/bin/env python3
"""
Streams a WAV file (16-bit PCM mono/stereo) or test tone to PS5Buddy over UDP using
the PS5M v1 packet format (`--mic-udp 24001`), allowing immediate testing of Haru-4B
running ON PS5 (under prospero-win) before loading ps5_mic_bridge.elf.

Usage:
    python scripts/pc_udp_mic_sender.py --host <PS5_IP> --port 24001 --wav question.wav
    python scripts/pc_udp_mic_sender.py --host 127.0.0.1 --port 24001 --tone
"""

import argparse
import math
import socket
import struct
import time
import wave


def build_packet(seq: int, rate: int, channels: int, pcm_bytes: bytes, muted: bool = False) -> bytes:
    frames = len(pcm_bytes) // (2 * channels)
    flags = 1 if muted else 0
    hdr = struct.pack("<4sHHIHH", b"PS5M", seq & 0xFFFF, flags, rate, channels, frames)
    return hdr + pcm_bytes


def main() -> None:
    parser = argparse.ArgumentParser(description="Send PS5M v1 UDP audio stream to PS5Buddy")
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=24001)
    parser.add_argument("--wav", default="", help="Path to 16-bit PCM WAV file")
    parser.add_argument("--tone", action="store_true", help="Send a 3-second 440 Hz test tone")
    args = parser.parse_args()

    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    dst = (args.host, args.port)

    if args.wav:
        with wave.open(args.wav, "rb") as wf:
            rate = wf.getframerate()
            ch = wf.getnchannels()
            assert wf.getsampwidth() == 2, "Only 16-bit PCM WAV is supported"
            chunk_frames = max(128, rate // 50)  # 20 ms chunks
            seq = 0
            print(f"[PS5M] Streaming {args.wav} ({rate} Hz, {ch} ch) -> {dst}")
            while True:
                data = wf.readframes(chunk_frames)
                if not data:
                    break
                sock.sendto(build_packet(seq, rate, ch, data), dst)
                seq += 1
                time.sleep(len(data) / (2 * ch * rate))
            print(f"[PS5M] Done ({seq} packets sent).")
    else:
        rate = 24000
        chunk_frames = 480  # 20 ms
        print(f"[PS5M] Streaming 3s 440 Hz test tone (24 kHz mono) -> {dst}")
        for seq in range(150):
            samples = [
                int(math.sin(2.0 * math.pi * 440.0 * ((seq * chunk_frames + i) / rate)) * 10000.0)
                for i in range(chunk_frames)
            ]
            pcm = struct.pack(f"<{chunk_frames}h", *samples)
            sock.sendto(build_packet(seq, rate, 1, pcm), dst)
            time.sleep(0.02)
        print("[PS5M] Done.")


if __name__ == "__main__":
    main()
