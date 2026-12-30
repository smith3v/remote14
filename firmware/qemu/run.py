"""Boot the C6 smoke image with disposable flash and a bounded UART test."""

import os
from pathlib import Path
import subprocess
import sys
import time


def wait_for_result(process, uart, timeout=20, automated=False):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        lines = uart.read_bytes().splitlines()
        if process.poll() is not None:
            raise SystemExit(f"QEMU exited early ({process.returncode})")
        if (b"REMOTE14_QEMU_FAIL" in lines or lines.count(b"REMOTE14_QEMU_START") > 1
                or sum(line.startswith(b"ESP-ROM:esp32c6") for line in lines) > 1):
            raise SystemExit("Failed C6 scenario or unexpected reboot")
        if any(line.startswith(b"R14ST FAIL") for line in lines):
            raise SystemExit("Failed accelerated self-test")
        if automated and b"R14ST DONE" in lines:
            return
        if not automated and b"REMOTE14_QEMU_PASS" in lines:
            if lines.count(b"REMOTE14_QEMU_START") != 1:
                raise SystemExit("Missing C6 startup marker")
            return
        time.sleep(0.1)
    raise SystemExit(f"No C6 pass marker within {timeout} seconds")


def run(tools, out, mode="smoke"):
    uart = out / "uart.log"
    uart.write_bytes(b"")
    cmd = [tools / "qemu/bin/qemu-system-riscv32", "-M", "esp32c6",
           "-nographic", "-no-reboot", "-monitor", "none", "-serial", "file:uart.log",
           "-drive", f"file={mode}.bin,if=mtd,format=raw,snapshot=on"]
    env = dict(os.environ, DYLD_LIBRARY_PATH=str(tools / "lib"))
    with subprocess.Popen(cmd, cwd=out, env=env, stdin=subprocess.DEVNULL) as process:
        try:
            wait_for_result(process, uart, 90 if mode == "selftest" else 20, mode == "selftest")
        finally:
            process.terminate()
            try:
                process.wait(timeout=2)
            except subprocess.TimeoutExpired:
                process.kill()
            print(uart.read_text(errors="replace")[-4096:], flush=True)


if __name__ == "__main__":
    run(Path(sys.argv[1]), Path(sys.argv[2]), *sys.argv[3:])
