#!/usr/bin/env python3
"""
Sends a compiled PS5 payload ELF (such as ps5_mic_bridge.elf) to elfldr on PS5 (TCP port 9021).

Usage:
    python scripts/send_elf_to_ps5.py --host 192.168.1.170 --elf ps5_mic_bridge.elf
"""

import argparse
import pathlib
import socket
import sys


def main() -> None:
    parser = argparse.ArgumentParser(description="Upload and launch a PS5 ELF payload via elfldr (port 9021)")
    parser.add_argument("--host", default="192.168.1.170", help="PS5 LAN IP address")
    parser.add_argument("--port", type=int, default=9021, help="elfldr TCP port (default: 9021)")
    parser.add_argument("--elf", required=True, help="Path to ps5_mic_bridge.elf")
    args = parser.parse_args()

    elf_path = pathlib.Path(args.elf)
    if not elf_path.is_file():
        sys.exit(f"[PS5Buddy] ELF file not found: {elf_path}")
    data = elf_path.read_bytes()
    if not data.startswith(b"\x7fELF"):
        sys.exit(f"[PS5Buddy] File does not look like an ELF binary: {elf_path}")

    print(f"[PS5Buddy] Sending {elf_path.name} ({len(data)} bytes) to {args.host}:{args.port} ...")
    with socket.create_connection((args.host, args.port), timeout=10) as sock:
        sock.sendall(data)
    print("[PS5Buddy] Payload sent! Check /data/ps5buddy/mic_bridge.log on PS5 over FTP.")


if __name__ == "__main__":
    main()
