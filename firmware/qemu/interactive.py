"""Connect a private, full-duplex UART1 to the SDL window."""

import fcntl
import os
import tempfile
from pathlib import Path
import socket
import subprocess
import sys


def boot(tools, out, window, flash, phase=0):
    guest, host = socket.socketpair()
    with guest, host:
        cmd = [tools / "qemu/bin/qemu-system-riscv32", "-M", "esp32c6",
               "-nographic", "-no-reboot", "-monitor", "none", "-serial", "file:uart.log",
               "-chardev", f"socket,id=ui,fd={guest.fileno()}", "-serial", "chardev:ui",
               "-drive", f"file={flash.relative_to(out)},if=mtd,format=raw"]
        env = dict(os.environ, DYLD_LIBRARY_PATH=str(tools / "lib"))
        with subprocess.Popen(cmd, cwd=out, env=env, stdin=subprocess.DEVNULL,
                              pass_fds=(guest.fileno(),)) as emulator:
            guest.close()
            try:
                args = [window, str(host.fileno())]
                if phase:
                    args.append(str(phase))
                return subprocess.call(args, pass_fds=(host.fileno(),))
            finally:
                emulator.terminate()
                try:
                    emulator.wait(timeout=2)
                except subprocess.TimeoutExpired:
                    emulator.kill()
                    emulator.wait()


# Existing C6 layout: nvs_keys followed by settings, up to journal.
SETTINGS = slice(0xE10000, 0xE20000)


def run(tools, out, window):
    image = (out / "interactive.bin").read_bytes()
    if len(image) != 16 * 1024 * 1024:
        raise SystemExit("Expected a 16 MiB C6 image")
    bench = os.getenv("BENCH")
    if bench and bench not in ("1", "wifi", "nvs"):
        raise SystemExit("Expected BENCH=1, wifi or nvs")
    if bench:
        with tempfile.TemporaryDirectory(dir=out) as directory:
            flash = Path(directory) / "test.bin"
            flash.write_bytes(image)
            if bench != "nvs":
                return boot(tools, out, window, flash)
            for phase in range(1, 5):
                before = flash.read_bytes()
                if boot(tools, out, window, flash, phase):
                    return 1
                after = flash.read_bytes()
                if phase in (2, 4):
                    if before != after:
                        raise SystemExit(f"Unexpected flash change on boot {phase}")
                elif before[SETTINGS] == after[SETTINGS]:
                    raise SystemExit(f"Missing NVS update on boot {phase}")
                if any(value in after[SETTINGS] for value in (b"Borrowed", b"synthetic")):
                    raise SystemExit("Plaintext Wi-Fi fixture found in settings")
                print(f"NVS boot {phase} passed", flush=True)
            return 0

    # Keep manual runs separate from tests. Refresh code without resetting NVS.
    flash = out / "session.bin"
    with (out / "session.lock").open("a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        if flash.exists():
            previous = flash.read_bytes()
            if len(previous) != len(image) or previous[0x8000:0x9000] != image[0x8000:0x9000]:
                raise SystemExit("Incompatible QEMU session image or partition table")
            image = bytearray(image)
            image[SETTINGS] = previous[SETTINGS]
        temp = out / "session.new"
        temp.write_bytes(image)
        temp.replace(flash)
        return boot(tools, out, window, flash)


if __name__ == "__main__":
    sys.exit(run(*(Path(arg) for arg in sys.argv[1:])))
