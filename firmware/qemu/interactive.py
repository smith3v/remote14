"""Connect a private, full-duplex UART1 to the SDL window."""

from contextlib import ExitStack
import fcntl
import os
import tempfile
from pathlib import Path
import socket
import subprocess
import sys


def boot(tools, out, window, flash, phase=0):
    guest, host = socket.socketpair()
    with guest, host, ExitStack() as stack:
        bench = os.getenv("BENCH")
        console = ["-serial", "file:uart.log"]
        fds = [guest.fileno()]
        if bench not in ("1", "wifi", "nvs"):
            from setup_bridge import serve
            serial, uart = socket.socketpair()
            stack.enter_context(serial)
            stack.enter_context(uart)
            fds.append(serial.fileno())
            console = ["-chardev", f"socket,id=setup,fd={serial.fileno()}", "-serial", "chardev:setup"]
            url = stack.enter_context(serve(uart, out / "uart.log", 0 if bench == "web" else 1414))
        cmd = [tools / "qemu/bin/qemu-system-riscv32", "-M", "esp32c6",
               "-nographic", "-no-reboot", "-monitor", "none", *console,
               "-chardev", f"socket,id=ui,fd={guest.fileno()}", "-serial", "chardev:ui",
               "-drive", f"file={flash.relative_to(out)},if=mtd,format=raw"]
        env = dict(os.environ, DYLD_LIBRARY_PATH=str(tools / "lib"))
        with subprocess.Popen(cmd, cwd=out, env=env, stdin=subprocess.DEVNULL,
                              pass_fds=tuple(fds)) as emulator:
            guest.close()
            if len(fds) > 1:
                serial.close()
            try:
                if bench == "web":
                    from test_setup_bridge import exercise
                    exercise(host, url, phase)
                    return 0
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
    if bench in ("1", "wifi", "nvs", "web"):
        with tempfile.TemporaryDirectory(dir=out) as directory:
            flash = Path(directory) / "test.bin"
            flash.write_bytes(image)
            if bench == "web":
                for phase in (1, 2, 3):
                    before = flash.read_bytes()
                    boot(tools, out, window, flash, phase)
                    after = flash.read_bytes()
                    if (before == after) != (phase > 1):
                        raise SystemExit(f"Unexpected web setup flash change on boot {phase}")
                    print(f"Web setup boot {phase} passed", flush=True)
                return 0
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
