#!/usr/bin/env python3
"""Run byte-exact regressions against an already running local Echo server."""
import argparse
import socket


def connect(host, port):
    return socket.create_connection((host, port), timeout=5)


def receive_exact(sock, expected):
    result = bytearray()
    while len(result) < len(expected):
        chunk = sock.recv(min(4096, len(expected) - len(result)))
        if not chunk:
            raise RuntimeError(f"early EOF: received {len(result)} of {len(expected)} bytes")
        result.extend(chunk)
    if bytes(result) != expected:
        raise RuntimeError("echo bytes differ from sent bytes")


def exchange(sock, payload):
    sock.sendall(payload)
    receive_exact(sock, payload)


def run(host, port):
    payload = bytes(range(256)) * 256  # 64 KiB, including NUL and newline.
    with connect(host, port) as sock:
        exchange(sock, b"A\x00B\n123456789")
        exchange(sock, b"second message on the same connection")
    print("PASS binary bytes and repeated exchange", flush=True)

    with connect(host, port) as sock:
        for start, end in [(0, 1), (1, 19), (19, 1024), (1024, len(payload))]:
            sock.sendall(payload[start:end])
        receive_exact(sock, payload)
    print("PASS 64 KiB fragmented send", flush=True)

    with connect(host, port) as idle:
        with connect(host, port) as active:
            exchange(active, b"B works while A is idle")
        exchange(idle, b"A still works")
    print("PASS simultaneous idle and active connections", flush=True)

    with connect(host, port) as sock:
        sock.sendall(payload)
        sock.shutdown(socket.SHUT_WR)
        receive_exact(sock, payload)
        if sock.recv(1) != b"":
            raise RuntimeError("expected EOF after complete half-close reply")
    with connect(host, port) as sock:
        sock.shutdown(socket.SHUT_WR)
        if sock.recv(1) != b"":
            raise RuntimeError("expected EOF after empty half-close")
    print("PASS half-close with reply and empty half-close", flush=True)

    for i in range(100):
        with connect(host, port) as sock:
            exchange(sock, f"reconnect-{i}".encode())
    with connect(host, port) as sock:
        exchange(sock, b"server remains usable after reconnects")
    print("PASS 100 reconnects and subsequent exchange", flush=True)
    print("echo integration checks passed", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=19090)
    args = parser.parse_args()
    try:
        run(args.host, args.port)
    except (OSError, RuntimeError) as exc:
        parser.exit(1, f"FAIL: {exc}\n")


if __name__ == "__main__":
    main()
