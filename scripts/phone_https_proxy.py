#!/usr/bin/env python3
"""
PS5Buddy Phone Call HTTPS/WSS Gateway (zero external Python dependencies).
Terminates TLS (HTTPS + WSS) on this PC and transparently tunnels TCP/WebSocket
to PS5Buddy running on PS5 (or localhost), so any iOS Safari / Android Chrome
phone on the same Wi-Fi can open the Phone Call UI with microphone access.

Note: When libssl-3-x64.dll + server.crt/server.key are deployed directly onto
PS5, PS5Buddy already serves native HTTPS on https://192.168.1.170:8443/ without
needing this proxy at all. Use this script if you want a PC-hosted HTTPS URL or
are testing locally on PC.
"""

import argparse
import asyncio
import os
import socket
import ssl
import subprocess
import sys


def detect_lan_ip() -> str:
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        s.connect(("192.168.1.1", 53))
        return s.getsockname()[0]
    except OSError:
        try:
            s.connect(("8.8.8.8", 53))
            return s.getsockname()[0]
        except OSError:
            return "127.0.0.1"
    finally:
        s.close()


def ensure_cert(cert_dir: str, lan_ip: str, ps5_ip: str) -> tuple[str, str]:
    cert_path = os.path.join(cert_dir, "server.crt")
    key_path = os.path.join(cert_dir, "server.key")
    if os.path.isfile(cert_path) and os.path.isfile(key_path):
        return cert_path, key_path

    gen_script = os.path.join(os.path.dirname(os.path.abspath(__file__)), "generate_lan_cert.ps1")
    subprocess.run(
        [
            "powershell",
            "-NoProfile",
            "-ExecutionPolicy",
            "Bypass",
            "-File",
            gen_script,
            "-Ip",
            lan_ip,
            "-ExtraIp",
            ps5_ip,
            "-OutDir",
            cert_dir,
        ],
        check=True,
    )
    return cert_path, key_path


async def pipe_stream(reader: asyncio.StreamReader, writer: asyncio.StreamWriter) -> None:
    try:
        while True:
            data = await reader.read(16384)
            if not data:
                break
            writer.write(data)
            await writer.drain()
    except (OSError, asyncio.CancelledError):
        pass
    finally:
        try:
            writer.close()
        except OSError:
            pass


async def handle_client(
    client_reader: asyncio.StreamReader,
    client_writer: asyncio.StreamWriter,
    target_host: str,
    target_port: int,
) -> None:
    try:
        upstream_reader, upstream_writer = await asyncio.wait_for(
            asyncio.open_connection(target_host, target_port), timeout=5.0
        )
    except OSError:
        try:
            body = b"PS5Buddy backend unreachable. Start PS5Buddy on PS5 first."
            resp = (
                b"HTTP/1.1 502 Bad Gateway\r\n"
                b"Content-Type: text/plain; charset=utf-8\r\n"
                + f"Content-Length: {len(body)}\r\nConnection: close\r\n\r\n".encode()
                + body
            )
            client_writer.write(resp)
            await client_writer.drain()
        except OSError:
            pass
        client_writer.close()
        return

    t1 = asyncio.create_task(pipe_stream(client_reader, upstream_writer))
    t2 = asyncio.create_task(pipe_stream(upstream_reader, client_writer))
    await asyncio.gather(t1, t2, return_exceptions=True)


async def main() -> None:
    parser = argparse.ArgumentParser(description="PS5Buddy HTTPS/WSS Phone Call Proxy")
    parser.add_argument("--ps5-host", default="192.168.1.170", help="Target PS5Buddy HTTP/WS host")
    parser.add_argument("--ps5-port", type=int, default=8765, help="Target PS5Buddy HTTP/WS port")
    parser.add_argument("--listen-port", type=int, default=8443, help="Local HTTPS/WSS listen port")
    parser.add_argument(
        "--cert-dir",
        default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "dist", "pc-cert"),
        help="Directory to store generated self-signed TLS cert",
    )
    args = parser.parse_args()

    lan_ip = detect_lan_ip()
    cert_path, key_path = ensure_cert(os.path.abspath(args.cert_dir), lan_ip, args.ps5_host)

    ssl_ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ssl_ctx.load_cert_chain(certfile=cert_path, keyfile=key_path)

    server = await asyncio.start_server(
        lambda r, w: handle_client(r, w, args.ps5_host, args.ps5_port),
        host="0.0.0.0",
        port=args.listen_port,
        ssl=ssl_ctx,
    )

    print("=" * 64)
    print("  PS5Buddy — Rozmowa przez telefon w przegladarce (HTTPS/WSS)")
    print("=" * 64)
    print(f"  Otworz w przegladarce telefonu (ta sama siec Wi-Fi):")
    print(f"    -> https://{lan_ip}:{args.listen_port}/")
    print(f"  (albo bezposrednio z PS5 bez PC: https://{args.ps5_host}:8443/)")
    print()
    print("  Przy pierwszym wejsciu zaakceptuj ostrzezenie certyfikatu lokalnego")
    print("  (Zaawansowane -> Przejdz dalej), a potem kliknij zielona sluchawke.")
    print("=" * 64)
    sys.stdout.flush()

    async with server:
        await server.serve_forever()


if __name__ == "__main__":
    try:
        asyncio.run(main())
    except KeyboardInterrupt:
        print("\n[PS5Buddy] HTTPS proxy stopped.")
