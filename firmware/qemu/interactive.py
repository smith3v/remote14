"""Connect a private, full-duplex UART1 to the SDL window."""

import os
from pathlib import Path
import socket
import subprocess
import sys


def run(tools, out, window):
    guest, host = socket.socketpair()
    with guest, host:
        cmd = [tools / "qemu/bin/qemu-system-riscv32", "-M", "esp32c6",
               "-nographic", "-no-reboot", "-monitor", "none", "-serial", "file:uart.log",
               "-chardev", f"socket,id=ui,fd={guest.fileno()}", "-serial", "chardev:ui",
               "-drive", "file=interactive.bin,if=mtd,format=raw,snapshot=on"]
        env = dict(os.environ, DYLD_LIBRARY_PATH=str(tools / "lib"))
        with subprocess.Popen(cmd, cwd=out, env=env, stdin=subprocess.DEVNULL,
                              pass_fds=(guest.fileno(),)) as emulator:
            guest.close()
            try:
                return subprocess.call([window, str(host.fileno())], pass_fds=(host.fileno(),))
            finally:
                emulator.terminate()
                try:
                    emulator.wait(timeout=2)
                except subprocess.TimeoutExpired:
                    emulator.kill()


if __name__ == "__main__":
    sys.exit(run(*(Path(arg) for arg in sys.argv[1:])))
