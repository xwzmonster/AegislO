#!/usr/bin/env python3
"""Verify memory limits and slow-client isolation using real TCP sockets."""
import json
import selectors
import signal
import sys
import time

from observekv_integration import client, expect, request, serve


def metrics(process, closing=False):
    process.send_signal(signal.SIGTERM if closing else signal.SIGUSR1)
    with selectors.DefaultSelector() as selector:
        selector.register(process.stdout, selectors.EVENT_READ)
        if not selector.select(3):
            raise AssertionError("no metrics received")
    line = process.stdout.readline()
    prefix = "metrics "
    if not line.startswith(prefix):
        raise AssertionError(f"unexpected metrics response {line!r}")
    return json.loads(line[len(prefix):])


def wait_metrics(process, predicate):
    deadline = time.monotonic() + 2
    while True:
        snapshot = metrics(process)
        if predicate(snapshot):
            return snapshot
        if time.monotonic() >= deadline:
            raise AssertionError(f"metrics condition was not reached: {snapshot}")
        time.sleep(0.01)


def check_backpressure(binary):
    config = ("--workers", "2", "--send-buffer", "8192", "--high-water", "16384",
              "--low-water", "4096", "--buffer-budget", "524288")
    with serve(binary, *config) as (port, process):
        value = b"x" * 32768
        with client(port) as (sock, stream):
            sock.sendall(request("SET", "blob", value))
            expect(stream, b"+OK\r\n")
        with client(port, receive_buffer=8192) as (slow, stream):
            slow.sendall(request("GET", "blob") * 32)
            slow.shutdown(1)
            before = wait_metrics(process, lambda m: m["global"]["read_pauses"] > m["global"]["read_resumes"])
            assert 1 < before["global"]["requests"]["samples"] < 33
            assert before["buffer_bytes"] <= 524288
            with client(port) as (sock, healthy):
                sock.sendall(request("PING"))
                expect(healthy, b"+PONG\r\n")
            expect(stream, (b"$32768\r\n" + value + b"\r\n") * 32)
            assert stream.read(1) == b""
        final = metrics(process, closing=True)
        global_metrics = final["global"]
        assert final["buffer_bytes"] == 0
        assert global_metrics["connections_active"] == 0
        assert global_metrics["connections_opened"] == 3
        assert global_metrics["requests"]["samples"] == 34
        assert global_metrics["read_pauses"] == global_metrics["read_resumes"] >= 32
        assert global_metrics["bytes_written"] == 5 + 7 + 32 * (32768 + 10)
        expected_reads = len(request("SET", "blob", value)) + 32 * len(request("GET", "blob")) + len(request("PING"))
        assert global_metrics["bytes_read"] == expected_reads
        for counter in ("bytes_read", "bytes_written", "connections_opened", "read_pauses"):
            assert global_metrics[counter] == sum(loop[counter] for loop in final["loops"])


def check_hard_limits(binary):
    config = ("--workers", "2", "--max-connections", "2", "--frame-limit", "16384",
              "--buffer-limit", "16384", "--buffer-budget", "15000")
    with serve(binary, *config) as (port, process):
        pending = b"*2\r\n$4\r\nPING\r\n$12000\r\n" + b"x" * 8192
        with client(port) as (first, _):
            first.sendall(pending)
            wait_metrics(process, lambda m: m["buffer_bytes"] > 8000)
            with client(port) as (second, stream):
                second.sendall(request("PING"))
                expect(stream, b"+PONG\r\n")
                with client(port) as (_, third):
                    assert third.read(1) == b""
                second.sendall(pending)
                wait_metrics(process, lambda m: m["allocation_denials"] >= 1)
                try:
                    assert stream.read(1) == b""
                except ConnectionResetError:
                    pass
            wait_metrics(process, lambda m: m["global"]["connections_active"] == 1)
        wait_metrics(process, lambda m: m["buffer_bytes"] == 0)
        with client(port) as (sock, stream):
            sock.sendall(request("PING", b"a" * 4800))
            expect(stream, b"$4800\r\n" + b"a" * 4800 + b"\r\n")
        final = metrics(process, closing=True)
        assert final["connection_rejections"] == 1 and final["allocation_denials"] >= 1
        assert final["buffer_bytes"] == 0


if __name__ == "__main__":
    check_backpressure(sys.argv[1])
    check_hard_limits(sys.argv[1])
