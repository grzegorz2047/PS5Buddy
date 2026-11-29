#!/usr/bin/env python3
"""
Zero-dependency OpenAI-compatible TTS HTTP server (`POST /v1/audio/speech`) for PS5Buddy cascade mode.
Uses 0 MB GPU VRAM!

Engines:
  1. Optional Piper neural TTS (`--piper-model path/to/pl_PL-gosia-medium.onnx`) if installed.
  2. Default on Windows: persistent Windows SAPI5 worker (`Microsoft Paulina Desktop - Polish` /
     `Microsoft Zira Desktop - English`), synthesizing 24 kHz mono PCM16 WAV in ~40-80 ms.

Usage:
    python scripts/tts_bridge_server.py --host 0.0.0.0 --port 8081
"""

import argparse
import base64
import json
import os
import subprocess
import sys
import tempfile
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer


PS_SAPI_WORKER = r"""
[Console]::InputEncoding  = [System.Text.Encoding]::UTF8
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
$OutputEncoding = [System.Text.Encoding]::UTF8

$voice = New-Object -ComObject SAPI.SpVoice
$voices = $voice.GetVoices()

function Select-Voice([string]$hint, [string]$lang) {
    $preferred = $hint
    if (-not $preferred) {
        if ($lang -like 'pl*') { $preferred = 'Paulina' }
        else { $preferred = 'Zira' }
    }
    foreach ($v in $voices) {
        if ($v.GetDescription() -like "*$preferred*") {
            $voice.Voice = $v
            return
        }
    }
    if ($lang -like 'pl*') {
        foreach ($v in $voices) {
            if ($v.GetDescription() -like '*Polish*') { $voice.Voice = $v; return }
        }
    }
}

Write-Output "READY"
[Console]::Out.Flush()

while ($true) {
    $line = [Console]::In.ReadLine()
    if ($null -eq $line) { break }
    if ($line -eq "__QUIT__") { break }
    try {
        $req = $line | ConvertFrom-Json
        $text = [string]$req.text
        $hint = [string]$req.voice
        $lang = [string]$req.language
        $outPath = [string]$req.out_path

        Select-Voice $hint $lang
        $voice.Rate = 1

        $stream = New-Object -ComObject SAPI.SpFileStream
        $fmt = New-Object -ComObject SAPI.SpAudioFormat
        $fmt.Type = 22  # SAFT22kHz16BitMono (supported by all SAPI5 voices; PS5Buddy resamples to 24kHz)
        $stream.Format = $fmt
        $stream.Open($outPath, 3, $false) # SSFMCreateForWrite = 3
        $voice.AudioOutputStream = $stream
        $voice.Speak($text, 0) | Out-Null
        $stream.Close()
        Write-Output "OK"
    } catch {
        Write-Output ("ERR:" + $_.Exception.Message)
    }
    [Console]::Out.Flush()
}
"""


class WindowsSapiEngine:
    def __init__(self) -> None:
        self._lock = threading.Lock()
        self._proc = None
        self._start_worker()

    def _start_worker(self) -> None:
        encoded = base64.b64encode(PS_SAPI_WORKER.encode("utf-16-le")).decode("ascii")
        self._proc = subprocess.Popen(
            ["powershell.exe", "-NoProfile", "-EncodedCommand", encoded],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            encoding="utf-8",
            errors="replace",
        )
        ready = self._proc.stdout.readline().strip()
        if ready != "READY":
            err = self._proc.stderr.read() if self._proc.stderr else ""
            raise RuntimeError(f"SAPI worker failed to initialize: {ready} {err}")

    def synthesize_wav(self, text: str, voice: str, language: str) -> bytes:
        with self._lock:
            if self._proc is None or self._proc.poll() is not None:
                self._start_worker()

            fd, wav_path = tempfile.mkstemp(prefix="ps5buddy_tts_", suffix=".wav")
            os.close(fd)
            try:
                req = json.dumps(
                    {"text": text, "voice": voice, "language": language, "out_path": wav_path},
                    ensure_ascii=False,
                )
                self._proc.stdin.write(req + "\n")
                self._proc.stdin.flush()
                resp = self._proc.stdout.readline().strip()
                if resp != "OK":
                    raise RuntimeError(f"SAPI synth failed: {resp}")
                with open(wav_path, "rb") as f:
                    return f.read()
            finally:
                try:
                    os.remove(wav_path)
                except OSError:
                    pass

    def close(self) -> None:
        with self._lock:
            if self._proc and self._proc.poll() is None:
                try:
                    self._proc.stdin.write("__QUIT__\n")
                    self._proc.stdin.flush()
                    self._proc.wait(timeout=2)
                except Exception:
                    self._proc.kill()
            self._proc = None


class PiperEngine:
    def __init__(self, piper_bin: str, model_path: str) -> None:
        self._piper_bin = piper_bin
        self._model_path = model_path
        self._lock = threading.Lock()

    def synthesize_wav(self, text: str, _voice: str, _language: str) -> bytes:
        with self._lock:
            fd, wav_path = tempfile.mkstemp(prefix="ps5buddy_piper_", suffix=".wav")
            os.close(fd)
            try:
                p = subprocess.run(
                    [self._piper_bin, "--model", self._model_path, "--output_file", wav_path],
                    input=text.encode("utf-8"),
                    stdout=subprocess.PIPE,
                    stderr=subprocess.PIPE,
                    timeout=20,
                    check=True,
                )
                _ = p
                with open(wav_path, "rb") as f:
                    return f.read()
            finally:
                try:
                    os.remove(wav_path)
                except OSError:
                    pass

    def close(self) -> None:
        pass


def make_handler(engine):
    class TtsHandler(BaseHTTPRequestHandler):
        def log_message(self, fmt, *args):
            pass

        def do_GET(self):
            if self.path == "/health":
                payload = b'{"status":"ok","engine":"ps5buddy-tts"}'
                self.send_response(200)
                self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(payload)))
                self.end_headers()
                self.wfile.write(payload)
            else:
                self.send_response(404)
                self.end_headers()

        def do_POST(self):
            if self.path != "/v1/audio/speech":
                self.send_response(404)
                self.end_headers()
                return
            try:
                length = int(self.headers.get("Content-Length", "0"))
                raw = self.rfile.read(length)
                req = json.loads(raw.decode("utf-8"))
                text = str(req.get("input", "")).strip()
                voice = str(req.get("voice", ""))
                lang = str(req.get("language", "pl"))
                if not text:
                    self.send_response(400)
                    self.end_headers()
                    return

                wav_bytes = engine.synthesize_wav(text, voice, lang)
                self.send_response(200)
                self.send_header("Content-Type", "audio/wav")
                self.send_header("Content-Length", str(len(wav_bytes)))
                self.end_headers()
                self.wfile.write(wav_bytes)
            except Exception as exc:
                err = json.dumps({"error": str(exc)}).encode("utf-8")
                self.send_response(500)
                self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(err)))
                self.end_headers()
                self.wfile.write(err)

    return TtsHandler


def main() -> None:
    parser = argparse.ArgumentParser(description="PS5Buddy local TTS HTTP bridge (/v1/audio/speech)")
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=8081)
    parser.add_argument("--piper-bin", default="piper")
    parser.add_argument("--piper-model", default="")
    args = parser.parse_args()

    if args.piper_model:
        engine = PiperEngine(args.piper_bin, args.piper_model)
        engine_desc = f"Piper ({args.piper_model})"
    elif os.name == "nt":
        engine = WindowsSapiEngine()
        engine_desc = "Windows SAPI5 (Paulina PL / Zira EN, 0 MB VRAM)"
    else:
        print("[TTS] On Linux/FreeBSD pass --piper-model <voice.onnx> or use speech.cpp qwen3-tts.", flush=True)
        sys.exit(1)

    srv = ThreadingHTTPServer((args.host, args.port), make_handler(engine))
    print(f"[TTS] Listening on http://{args.host}:{args.port}/v1/audio/speech ({engine_desc})", flush=True)
    try:
        srv.serve_forever(poll_interval=0.5)
    except KeyboardInterrupt:
        print("\n[TTS] Shutting down.", flush=True)
    finally:
        srv.server_close()
        engine.close()


if __name__ == "__main__":
    main()
