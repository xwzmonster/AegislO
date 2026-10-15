#!/usr/bin/env python3
"""Independent G2-04 Echo regression; NOT the original task patch script.

Run: python3 AegisIO_g204_echo_smoke_reference.py path/to/echo_server
"""
import argparse
import os
import select
import socket
import subprocess
import time

HOST, PORT = "127.0.0.1", 19090


def connect():
    s = socket.create_connection((HOST, PORT), timeout=5)
    s.settimeout(5)
    return s


def read_n(s, n):
    out = bytearray()
    while len(out) < n:
        piece = s.recv(min(8192, n-len(out)))
        if not piece:
            raise AssertionError(f"premature EOF: got {len(out)} of {n}")
        out.extend(piece)
    return bytes(out)


def read_until_eof(s):
    out = bytearray()
    while True:
        piece = s.recv(8192)
        if not piece:
            return bytes(out)
        out.extend(piece)


def echo_once(payload):
    with connect() as s:
        s.sendall(payload)
        assert read_n(s, len(payload)) == payload


def run_regression():
    binary = bytes(range(256)) * 4 + b"\x00\xff\x80\r\n"
    with connect() as s:
        for payload in [b"hello", binary, b"another exchange", b"final"]:
            s.sendall(payload)
            assert read_n(s, len(payload)) == payload
    print("PASS: binary and repeated exchange on same connection")

    big = bytes(range(256)) * 256  # 65536 bytes
    with connect() as s:
        for i in range(0, len(big), 137):
            s.sendall(big[i:i+137])
        s.shutdown(socket.SHUT_WR)
        assert read_until_eof(s) == big
    print("PASS: 64 KiB segmented send and half-close")

    with connect() as idle:
        with connect() as active:
            payload = b"active while other connection stays idle" * 200
            active.sendall(payload)
            assert read_n(active, len(payload)) == payload
    print("PASS: active connection unaffected by idle connection")

    for i in range(100):
        echo_once(bytes([i % 256]) * (i % 257 + 1))
    echo_once(b"still alive after 100 reconnects")
    print("PASS: 100 reconnects and server remains available")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("echo_server")
    args = parser.parse_args()
    server = subprocess.Popen([args.echo_server], stdout=subprocess.PIPE,
                              stderr=subprocess.PIPE, text=True)
    try:
        deadline = time.monotonic() + 5
        while time.monotonic() < deadline:
            if server.poll() is not None:
                raise RuntimeError("server exited before starting: " + server.stderr.read())
            ready, _, _ = select.select([server.stdout], [], [], 0.05)
            if ready:
                line = server.stdout.readline()
                if "listening on" in line:
                    break
        else:
            raise TimeoutError("echo_server did not announce listening")
        run_regression()
    finally:
        if server.poll() is None:
            server.terminate()
        try:
            stdout, stderr = server.communicate(timeout=3)
        except subprocess.TimeoutExpired:
            server.kill()
            stdout, stderr = server.communicate()
        if server.returncode not in (-15, 0) and stderr.strip():
            print("server stderr:", stderr[-2000:])


if __name__ == "__main__":
    main()
