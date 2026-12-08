#!/usr/bin/env python3
"""Run local RR/sharding and slow-reader comparisons with verified RESP2 replies."""
import argparse
import concurrent.futures
import contextlib
import json
import math
import pathlib
import re
import shutil
import statistics
import subprocess
import sys
import threading
import time

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / "tests"))
from observekv_integration import client, expect, request, serve
from observekv_limits import metrics, wait_metrics

CLIENTS = 16
PIPELINE = 8
KEYS = 256
WARMUP = 160
REQUESTS = 1600
VALUE = b"v" * 64
SLOW_VALUE = b"s" * 32768
SLOW_REQUESTS = 24
SET_REQUESTS = KEYS + 1


def preload(port):
    with client(port) as (sock, stream):
        requests = b"".join(request("SET", f"{key:012d}", VALUE) for key in range(KEYS))
        sock.sendall(requests + request("SET", "slow-value", SLOW_VALUE))
        expect(stream, b"+OK\r\n" * SET_REQUESTS)


def percentile(samples, percent):
    return sorted(samples)[math.ceil(len(samples) * percent / 100) - 1]


def run_load(port, count):
    started = 0.0

    def start_clock():
        nonlocal started
        started = time.perf_counter()

    barrier = threading.Barrier(CLIENTS + 1, action=start_clock, timeout=5)
    batch_reply = (b"$64\r\n" + VALUE + b"\r\n") * PIPELINE

    def execute(worker):
        batches = [
            b"".join(request("GET", f"{(i * 17 + worker * 13) % KEYS:012d}")
                     for i in range(start, start + PIPELINE))
            for start in range(0, count, PIPELINE)
        ]
        latency = []
        with client(port) as (sock, stream):
            barrier.wait()
            for batch in batches:
                started = time.perf_counter_ns()
                sock.sendall(batch)
                expect(stream, batch_reply)
                latency.append((time.perf_counter_ns() - started) / 1000)
        return latency

    with concurrent.futures.ThreadPoolExecutor(CLIENTS) as executor:
        futures = [executor.submit(execute, worker) for worker in range(CLIENTS)]
        barrier.wait()
        samples = [latency for result in futures for latency in result.result(timeout=15)]
        elapsed = time.perf_counter() - started
    return {
        "requests": CLIENTS * count,
        "qps": round(CLIENTS * count / elapsed, 1),
        **{f"p{p}_us": round(percentile(samples, p), 1) for p in (50, 95, 99)},
    }


@contextlib.contextmanager
def slow_reader(port, process, mode):
    if mode not in ("slow", "slow_relaxed"):
        yield
        return
    with client(port, receive_buffer=8192) as (sock, _):
        sock.sendall(request("GET", "slow-value") * SLOW_REQUESTS)
        if mode == "slow":
            wait_metrics(process, lambda s: s["global"]["read_pauses"] > s["global"]["read_resumes"])
        else:
            wait_metrics(process, lambda s: s["global"]["requests"]["samples"] == SET_REQUESTS + SLOW_REQUESTS)
        yield


def trial(binary, workers, shards, mode):
    args = ("--workers", str(workers), "--shards", str(shards))
    if mode:
        high_water, low_water = ("1048576", "524288") if mode == "slow_relaxed" else ("16384", "4096")
        args += ("--send-buffer", "8192", "--high-water", high_water, "--low-water", low_water)
    with serve(binary, *args) as (port, process):
        preload(port)
        with slow_reader(port, process, mode):
            run_load(port, WARMUP)
            result = run_load(port, REQUESTS)
            during = metrics(process)
        final = metrics(process, closing=True)
    expected = SET_REQUESTS + CLIENTS * (WARMUP + REQUESTS)
    slow_executed = during["global"]["requests"]["samples"] - expected
    if mode == "slow":
        expected_slow = range(1, SLOW_REQUESTS)
    elif mode == "slow_relaxed":
        expected_slow = (SLOW_REQUESTS,)
    else:
        expected_slow = (0,)
    if slow_executed not in expected_slow:
        raise AssertionError(f"request count mismatch: {during}")
    if final["buffer_bytes"] or final["allocation_denials"] or final["connection_rejections"]:
        raise AssertionError(f"unexpected resource failure: {final}")
    return {
        **result,
        "slow_replies_read_by_client": 0,
        "slow_requests_executed_at_sample": slow_executed,
        "pauses": during["global"]["read_pauses"],
        "resumes": during["global"]["read_resumes"],
        "sampled_buffer_bytes": during["buffer_bytes"],
        "service_us": during["global"]["requests"],
        "loop_lag_us": during["global"]["loop_lag"],
    }


def redis_tool(binary):
    executable = shutil.which("redis-benchmark")
    if not executable:
        raise RuntimeError("redis-benchmark is required for interop trial")
    count = CLIENTS * REQUESTS
    with serve(binary, "--workers", "4", "--shards", "16") as (port, process):
        preload(port)
        run_load(port, WARMUP)
        command = [
            executable, "-h", "127.0.0.1", "-p", str(port),
            "-c", str(CLIENTS), "-n", str(count), "-P", str(PIPELINE), "-d", str(len(VALUE)),
            "-r", str(KEYS), "-e", "--precision", "3", "GET", "__rand_int__",
        ]
        output = subprocess.check_output(command, text=True, stderr=subprocess.STDOUT, timeout=30)
        snapshot = metrics(process, closing=True)
    config_errors = [
        "ERROR: ERR unknown command",
        f"ERROR: failed to fetch CONFIG from 127.0.0.1:{port}",
        "WARN: could not fetch server CONFIG",
    ]
    diagnostics = [line for line in output.splitlines() if line.startswith(("ERROR:", "WARN:"))]
    config_probes = int(diagnostics == config_errors)
    completed_match = re.search(r"(\d+) requests completed", output)
    rate_match = re.search(r"([\d.]+) requests per second", output)
    completed = int(completed_match[1]) if completed_match else 0
    warm_count = CLIENTS * WARMUP
    global_metrics = snapshot["global"]
    executed = global_metrics["requests"]["samples"] - SET_REQUESTS - warm_count - config_probes
    fixed_bytes = SET_REQUESTS * 5 + warm_count * 71 + config_probes * len(b"-ERR unknown command\r\n")
    if ((diagnostics and not config_probes) or not rate_match or
            not count <= completed <= executed <= count + CLIENTS * PIPELINE or
            not fixed_bytes + completed * 71 <= global_metrics["bytes_written"] <= fixed_bytes + executed * 71):
        raise AssertionError(f"Unexpected redis-benchmark result (completed={completed}, executed={executed}, "
                             f"written={global_metrics['bytes_written']}, diagnostics={diagnostics})")
    return {"command": command[1:], "output": output, "qps": float(rate_match[1]),
            "completed": completed, "executed": executed, "config_probes_failed": config_probes,
            "service_us": global_metrics["requests"]}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    parser.add_argument("--repetitions", type=int, default=3)
    parser.add_argument("--skip-redis-benchmark", action="store_true")
    options = parser.parse_args()
    if options.repetitions < 1:
        parser.error("--repetitions must be positive")
    for name, workers, shards, mode in [
        ("single_global", 0, 1, None),
        ("single_sharded", 0, 16, None),
        ("rr4_global", 4, 1, None),
        ("rr4_sharded", 4, 16, None),
        ("baseline_for_slow", 4, 16, "baseline"),
        ("with_slow", 4, 16, "slow"),
        ("with_slow_relaxed", 4, 16, "slow_relaxed"),
    ]:
        trials = []
        for i in range(options.repetitions):
            result = trial(options.binary, workers, shards, mode)
            trials.append(result)
            print(json.dumps({"case": name, "run": i + 1, **result}), flush=True)
        keys = ("qps", "p50_us", "p95_us", "p99_us")
        print(json.dumps({"case": name, "median": {key: statistics.median(t[key] for t in trials)
                                                   for key in keys}}), flush=True)
    if not options.skip_redis_benchmark:
        print(json.dumps({"case": "redis_benchmark", **redis_tool(options.binary)}), flush=True)


if __name__ == "__main__":
    main()
