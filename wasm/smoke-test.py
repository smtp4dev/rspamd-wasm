#!/usr/bin/env python3
"""Smoke-test the Rspamd WASI scanner through the Wasmtime HTTP host.

Starts RspamdWasmHost in serve mode, exercises /ping and /checkv2 with a benign
message and spam fixtures from the Rspamd test corpus, then validates the same
score/action/symbols fields smtp4dev's RspamdService consumes.
"""
import argparse
import json
import socket
import subprocess
import sys
import time
import urllib.error
import urllib.request
from pathlib import Path

HAM_MESSAGE = b"""From: "Test Sender" <sender@example.com>\r
To: recipient@example.com\r
Subject: Test message\r
Date: Tue, 24 Dec 2026 12:00:00 +0000\r
Message-ID: <wasi-smoke@example.com>\r
MIME-Version: 1.0\r
Content-Type: text/plain; charset=utf-8\r
\r
Hello, this is a benign test message.\r
"""

SPAM_FIXTURES = [
    "test/functional/messages/html_phishing.eml",
    "test/functional/messages/advance_fee_fraud.eml",
]


def free_port() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def post(url: str, data: bytes, headers: dict | None = None, timeout: float = 90.0):
    req = urllib.request.Request(url, data=data, method="POST")
    req.add_header("Content-Type", "application/octet-stream")
    if headers:
        for k, v in headers.items():
            req.add_header(k, v)
    with urllib.request.urlopen(req, timeout=timeout) as resp:
        body = resp.read()
        return resp.status, body


def scrape(body: bytes) -> dict:
    data = json.loads(body)
    assert isinstance(data, dict), "scan response is not a JSON object"
    for key in ("score", "required_score", "action", "is_skipped", "symbols"):
        assert key in data, f"missing key {key!r}"
    assert isinstance(data["symbols"], dict) and data["symbols"], "empty symbols"
    assert isinstance(data["score"], (int, float))
    assert isinstance(data["required_score"], (int, float))
    assert isinstance(data["action"], str)
    return data


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--host-dll", required=True, help="path to RspamdWasmHost.dll")
    ap.add_argument("--wasm", required=True, help="path to rspamd-wasi-scan.wasm")
    ap.add_argument("--runtime", required=True, help="path to staged runtime tree")
    ap.add_argument("--source-dir", required=True, help="Rspamd source checkout (for fixtures)")
    ap.add_argument("--dotnet", default="dotnet")
    args = ap.parse_args()

    source = Path(args.source_dir).resolve()
    wasm = Path(args.wasm).resolve()
    runtime = Path(args.runtime).resolve()
    for p in (wasm, runtime, source):
        assert p.exists(), f"missing test input: {p}"

    port = free_port()
    base = f"http://127.0.0.1:{port}"
    cmd = [
        args.dotnet, str(Path(args.host_dll).resolve()), "serve",
        "--wasm", str(wasm), "--runtime", str(runtime),
        "--listen", base,
    ]
    proc = subprocess.Popen(
        cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
    )
    try:
        deadline = time.time() + 45
        up = False
        while time.time() < deadline:
            if proc.poll() is not None:
                out, err = proc.communicate(timeout=5)
                raise RuntimeError(f"host exited early ({proc.returncode}): {out} {err}")
            try:
                with urllib.request.urlopen(base + "/ping", timeout=1) as r:
                    if r.status == 200:
                        up = True
                        break
            except Exception:
                time.sleep(0.2)
        if not up:
            raise RuntimeError("host did not become ready on /ping")

        envelope = {
            "From": "sender@example.com",
            "Rcpt": "recipient@example.com",
            "Helo": "mail.example.com",
            "Ip": "192.0.2.10",
        }

        status, body = post(base + "/checkv2", HAM_MESSAGE, envelope)
        assert status == 200, status
        ham = scrape(body)
        print(f"ham: score={ham['score']} action={ham['action']} "
              f"symbols={len(ham['symbols'])}")
        assert ham["action"] == "no action", f"benign message got action {ham['action']}"
        assert ham["score"] < ham["required_score"]

        # Match smtp4dev's minimal envelope headers (empty/absent values still work).
        status, body = post(base + "/checkv2", HAM_MESSAGE, {"Ip": "127.0.0.1"})
        assert status == 200, status
        ham_empty = scrape(body)
        print(f"ham(empty envelope): score={ham_empty['score']} action={ham_empty['action']}")
        assert ham_empty["action"] == "no action", ham_empty["action"]

        spam_results = []
        for fixture in SPAM_FIXTURES:
            path = source / fixture
            status, body = post(base + "/checkv2", path.read_bytes(), envelope)
            assert status == 200, status
            res = scrape(body)
            spam_results.append((fixture, res))
            print(f"spam {Path(fixture).name}: score={res['score']} action={res['action']} "
                  f"symbols={len(res['symbols'])}")
            assert res["action"] != "no action", f"{fixture} was not flagged"

        assert max(r["score"] for _, r in spam_results) > ham["score"], "spam did not outscore ham"
        print("OK: Rspamd WASI scanner through Wasmtime HTTP host")
        return 0
    finally:
        proc.terminate()
        try:
            proc.wait(timeout=10)
        except subprocess.TimeoutExpired:
            proc.kill()


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print(f"FAIL: {exc}", file=sys.stderr)
        sys.exit(1)
