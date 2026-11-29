#!/usr/bin/env python3
"""
Zero-dependency RFC 6455 WebSocket mock server for PS5Buddy `/v1/dialogue`.
Allows testing DualSense microphone capture, resampling, VAD, mute LED, and
full-duplex LAN streaming before downloading Haru-4B weights / speech.cpp.

Usage:
    python scripts/mock_haru_server.py --host 0.0.0.0 --port 8080 --mode echo
    python scripts/mock_haru_server.py --host 0.0.0.0 --port 8080 --mode chime
"""

import argparse
import base64
import hashlib
import json
import math
import os
import socket
import struct
import sys
import threading

WS_GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"


def recv_exact(conn: socket.socket, n: int) -> bytes:
    buf = bytearray()
    while len(buf) < n:
        chunk = conn.recv(n - len(buf))
        if not chunk:
            return b""
        buf.extend(chunk)
    return bytes(buf)


def send_ws_frame(conn: socket.socket, opcode: int, payload: bytes) -> None:
    header = bytearray([0x80 | opcode])
    n = len(payload)
    if n < 126:
        header.append(n)
    elif n <= 0xFFFF:
        header.append(126)
        header.extend(struct.pack("!H", n))
    else:
        header.append(127)
        header.extend(struct.pack("!Q", n))
    conn.sendall(bytes(header) + payload)


def recv_ws_frame(conn: socket.socket):
    hdr = recv_exact(conn, 2)
    if not hdr:
        return None, b""
    b0, b1 = hdr[0], hdr[1]
    opcode = b0 & 0x0F
    masked = (b1 & 0x80) != 0
    length = b1 & 0x7F
    if length == 126:
        length = struct.unpack("!H", recv_exact(conn, 2))[0]
    elif length == 127:
        length = struct.unpack("!Q", recv_exact(conn, 8))[0]
    mask = recv_exact(conn, 4) if masked else b""
    payload = bytearray(recv_exact(conn, length))
    if masked:
        for i in range(length):
            payload[i] ^= mask[i & 3]
    return opcode, bytes(payload)


def make_chime_frame(frame_idx: int, samples: int = 3200, sr: int = 24000) -> bytes:
    freq = 523.25 if (frame_idx % 8) < 4 else 659.25
    out = bytearray()
    for i in range(samples):
        t = (frame_idx * samples + i) / sr
        val = int(math.sin(2.0 * math.pi * freq * t) * 4000.0)
        out.extend(struct.pack("<h", val))
    return bytes(out)


def handle_client(conn: socket.socket, addr, mode: str) -> None:
    print(f"[MockHaru] Client connected from {addr}", flush=True)
    try:
        req = b""
        while b"\r\n\r\n" not in req:
            chunk = conn.recv(1024)
            if not chunk:
                return
            req += chunk

        key = None
        for line in req.decode("utf-8", errors="ignore").split("\r\n"):
            if line.lower().startswith("sec-websocket-key:"):
                key = line.split(":", 1)[1].strip()
                break
        if not key:
            return

        accept = base64.b64encode(hashlib.sha1((key + WS_GUID).encode()).digest()).decode()
        resp = (
            "HTTP/1.1 101 Switching Protocols\r\n"
            "Upgrade: websocket\r\n"
            "Connection: Upgrade\r\n"
            f"Sec-WebSocket-Accept: {accept}\r\n\r\n"
        )
        conn.sendall(resp.encode())

        frame_idx = 0
        while True:
            opcode, payload = recv_ws_frame(conn)
            if opcode is None or opcode == 0x8:
                break
            if opcode == 0x9:  # Ping
                send_ws_frame(conn, 0xA, payload)
                continue
            if opcode == 0x1:  # Text JSON
                raw_txt = payload.decode("utf-8", errors="ignore")
                print(f"[MockHaru] Control: {raw_txt}", flush=True)
                try:
                    msg = json.loads(raw_txt)
                except Exception:
                    msg = {}
                mtype = msg.get("type", "")
                if mtype == "start":
                    send_ws_frame(
                        conn,
                        0x1,
                        json.dumps({"type": "started", "sample_rate": 24000, "frame_samples": 3200}).encode(),
                    )
                    send_ws_frame(conn, 0x1, json.dumps({"type": "text", "text": "Mock Haru-4B ready!"}).encode())
                    send_ws_frame(conn, 0x2, b"\x00" * (3200 * 2))
                elif mtype == "hang_up":
                    send_ws_frame(conn, 0x1, json.dumps({"type": "end"}).encode())
                    break
            elif opcode == 0x2:  # Binary PCM16 24kHz mono (6400 bytes)
                frame_idx += 1
                if mode == "chime":
                    send_ws_frame(conn, 0x2, make_chime_frame(frame_idx))
                else:
                    # Attenuated echo so mic/speaker tests don't howl
                    samples = struct.unpack(f"<{len(payload)//2}h", payload)
                    quiet = struct.pack(f"<{len(samples)}h", *(int(s * 0.45) for s in samples))
                    send_ws_frame(conn, 0x2, quiet)
    except Exception as exc:
        print(f"[MockHaru] Client {addr} error: {exc}", flush=True)
    finally:
        conn.close()
        print(f"[MockHaru] Client disconnected: {addr}", flush=True)


def main() -> None:
    parser = argparse.ArgumentParser(description="Mock Haru-4B /v1/dialogue WebSocket server")
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=8080)
    parser.add_argument("--mode", choices=["echo", "chime"], default="echo")
    args = parser.parse_args()

    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    try:
        srv.bind((args.host, args.port))
        srv.listen(4)
    except OSError as exc:
        print(f"[MockHaru] Nie udalo sie otworzyc portu {args.host}:{args.port}: {exc}", flush=True)
        print("[MockHaru] Sprobuj innego portu, np.: --port 8081", flush=True)
        if sys.stdin and sys.stdin.isatty() and not os.environ.get("PS5BUDDY_NO_PAUSE"):
            input("Nacisnij Enter, aby zamknac...")
        sys.exit(1)

    print(f"[MockHaru] Listening on ws://{args.host}:{args.port}/v1/dialogue (mode={args.mode})", flush=True)
    print("[MockHaru] Press Ctrl+C to stop.", flush=True)

    # Use short accept timeout so Ctrl+C is responsive on Windows
    srv.settimeout(0.5)
    try:
        while True:
            try:
                conn, addr = srv.accept()
            except socket.timeout:
                continue
            threading.Thread(target=handle_client, args=(conn, addr, args.mode), daemon=True).start()
    except KeyboardInterrupt:
        print("\n[MockHaru] Shutting down.", flush=True)
    finally:
        srv.close()


if __name__ == "__main__":
    main()
