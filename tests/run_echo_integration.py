#!/usr/bin/env python3
"""Start the real Echo binary, run existing regressions, and always reap it."""
import argparse
import pathlib
import subprocess
import sys
import tempfile
import threading
import time


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--server", required=True, type=pathlib.Path)
    args = parser.parse_args()
    regression = pathlib.Path(__file__).with_name("echo_integration.py")
    ready = threading.Event()
    process = None
    reader = None
    failure = None
    with tempfile.TemporaryDirectory(prefix="aegisio-echo-test-") as directory:
        log_path = pathlib.Path(directory) / "server.log"
        with log_path.open("w", encoding="utf-8") as log:
            try:
                process = subprocess.Popen(
                    [str(args.server.resolve())], stdout=subprocess.PIPE,
                    stderr=subprocess.STDOUT, text=True, bufsize=1,
                )

                def drain_output():
                    for line in process.stdout:
                        log.write(line)
                        log.flush()
                        if line.strip() == "listening on 127.0.0.1:19090":
                            ready.set()

                reader = threading.Thread(target=drain_output, daemon=True)
                reader.start()
                deadline = time.monotonic() + 5
                while not ready.is_set():
                    if process.poll() is not None:
                        raise RuntimeError(f"server exited before readiness: {process.returncode}")
                    remaining = deadline - time.monotonic()
                    if remaining <= 0:
                        raise RuntimeError("server readiness deadline exceeded")
                    ready.wait(min(remaining, 0.05))
                result = subprocess.run(
                    [sys.executable, str(regression)], capture_output=True,
                    text=True, timeout=15,
                )
                print(result.stdout, end="")
                print(result.stderr, end="", file=sys.stderr)
                if result.returncode != 0:
                    raise RuntimeError(f"regression exited {result.returncode}")
                if process.poll() is not None:
                    raise RuntimeError("server exited during successful regression")
            except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
                failure = str(error)
            finally:
                if process is not None:
                    if process.poll() is None:
                        process.terminate()
                    try:
                        process.wait(timeout=3)
                    except subprocess.TimeoutExpired:
                        process.kill()
                        process.wait(timeout=3)
                    if reader is not None:
                        reader.join(timeout=3)
                    if process.stdout is not None:
                        process.stdout.close()
        if failure is not None:
            print(f"FAIL: {failure}", file=sys.stderr)
            print(log_path.read_text(encoding="utf-8"), file=sys.stderr)
            return 1
    print("echo process lifecycle checks passed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
