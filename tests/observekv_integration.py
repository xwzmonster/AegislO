#!/usr/bin/env python3
"""Byte-exact RESP2 and interoperability checks against a real ObserveKV process."""
import concurrent.futures
import contextlib
import pathlib
import selectors
import shutil
import socket
import subprocess
import sys
import time


def request(*fields):
    fields = [value if isinstance(value, bytes) else str(value).encode() for value in fields]
    return b"*%d\r\n" % len(fields) + b"".join(b"$%d\r\n" % len(v) + v + b"\r\n" for v in fields)


@contextlib.contextmanager
def serve(binary, *args):
    with subprocess.Popen(
        [str(pathlib.Path(binary).resolve()), "--port", "0", *args],
        stdout=subprocess.PIPE, text=True,
    ) as process:
        try:
            with selectors.DefaultSelector() as selector:
                selector.register(process.stdout, selectors.EVENT_READ)
                if not selector.select(5):
                    raise RuntimeError("server startup deadline")
            ready = process.stdout.readline()
            if not ready.startswith("listening on 127.0.0.1:"):
                raise RuntimeError(f"server failed to start: {ready!r}")
            yield int(ready.rsplit(":", 1)[1]), process
        finally:
            if process.poll() is None:
                process.terminate()
            try:
                status = process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait(timeout=5)
                raise
            if status != 0:
                raise RuntimeError(f"server exited with {status}")


@contextlib.contextmanager
def client(port, receive_buffer=None):
    with socket.socket() as sock:
        sock.settimeout(3)
        if receive_buffer:
            sock.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, receive_buffer)
        sock.connect(("127.0.0.1", port))
        with sock.makefile("rb") as stream:
            yield sock, stream


def expect(stream, expected):
    got = stream.read(len(expected))
    if got != expected:
        raise AssertionError(f"Expected {expected[:100]!r}, got {got[:100]!r}")


def protocol_and_threads(binary):
    with serve(binary, "--workers", "4", "--frame-limit", "8192", "--buffer-limit", "16384") as (port, _):
        blob = b"\0x\r\n"
        with client(port) as (sock, stream):
            for byte in request("SeT", b"k\0", blob):
                sock.sendall(bytes([byte]))
            expect(stream, b"+OK\r\n")
            sock.sendall(request("GET", b"k\0") + request("EXISTS", b"k\0", b"k\0") +
                         request("DEL", b"k\0", b"k\0") + request("GET", b"k\0"))
            expect(stream, b"$4\r\n" + blob + b"\r\n:2\r\n:1\r\n$-1\r\n")
            sock.sendall(request("SET", "short", "value", "PX", 50) + request("GET", "short"))
            expect(stream, b"+OK\r\n$5\r\nvalue\r\n")
            deadline = time.monotonic() + 2
            while True:
                sock.sendall(request("GET", "short"))
                response = stream.readline()
                if response == b"$-1\r\n":
                    break
                if response != b"$5\r\n" or time.monotonic() >= deadline:
                    raise AssertionError("TTL expired too late or invalid reply")
                expect(stream, b"value\r\n")
                time.sleep(0.01)
            sock.sendall(request("PING") * 400)
            sock.shutdown(socket.SHUT_WR)
            expect(stream, b"+PONG\r\n" * 400)
            if stream.read(1):
                raise AssertionError("expected EOF after pipeline")
        for invalid in (b"*1\r\n$99999999999999\r\n", b"*1\r\n$8192\r\n", b"*1\r\n$4\r\nPI"):
            with client(port) as (sock, stream):
                sock.sendall(invalid)
                sock.shutdown(socket.SHUT_WR)
                expect(stream, b"-ERR Protocol error\r\n")
                if stream.read(1):
                    raise AssertionError("expected EOF after protocol error")

        def increment(_):
            with client(port) as (sock, stream):
                sock.sendall(request("INCR", "counter") * 200)
                values = []
                for _ in range(200):
                    reply = stream.readline()
                    if not reply.startswith(b":"):
                        raise AssertionError(f"invalid increment: {reply!r}")
                    values.append(int(reply[1:]))
                if values != sorted(set(values)):
                    raise AssertionError("pipeline order")
                return values

        with concurrent.futures.ThreadPoolExecutor(8) as executor:
            values = sorted(v for batch in executor.map(increment, range(8)) for v in batch)
        if values != list(range(1, 1601)):
            raise AssertionError("INCR lost a concurrent update")
        if shutil.which("redis-cli"):
            for fields, expected in [(("PING",), "PONG"), (("SET", "cli", "hello"), "OK"),
                                     (("GET", "cli"), "hello"), (("DEL", "cli"), "1")]:
                result = subprocess.check_output(
                    ["redis-cli", "-h", "127.0.0.1", "-p", str(port), "--raw", *fields],
                    text=True, timeout=3,
                )
                if result.strip() != expected:
                    raise AssertionError(f"redis-cli {fields}: {result!r}")
            print("redis-cli RESP2 PING/SET/GET/DEL passed")
        else:
            print("redis-cli interoperability skipped: command missing")


if __name__ == "__main__":
    protocol_and_threads(sys.argv[1])
