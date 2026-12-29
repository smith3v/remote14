"""Read a fresh Remote14 board twice in one ESP-IDF esptool 4 session."""

from datetime import datetime, timezone
import hashlib
import os
from pathlib import Path
import sys
import tempfile

import esptool

SIZE = 16 * 1024 * 1024


def read_image(stub, number):
    print(f"Reading 16 MiB ({number}/2)...", flush=True)
    data = stub.read_flash(0, SIZE)
    if len(data) != SIZE:
        raise ValueError(f"Incomplete flash read {number}: {len(data)} bytes")
    return data


def backup(port, directory):
    if not port.startswith("/dev/"):
        raise ValueError("Expected a local serial device under /dev/")
    directory.mkdir(mode=0o700, parents=True, exist_ok=True)
    rom = esptool.detect_chip(port=port)
    try:
        if rom.CHIP_NAME != "ESP32-C6" or rom.secure_download_mode:
            raise ValueError("Expected ESP32-C6 without secure download mode")
        # Keep the application stopped between reads, including any NVS writes.
        stub = rom.run_stub()
        if esptool.detect_flash_size(stub) != "16MB":
            raise ValueError("Expected 16 MB flash")
        stub.flash_set_parameters(SIZE)
        stamp = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%SZ")
        with tempfile.NamedTemporaryFile(
            dir=directory, prefix=f"remote14-{stamp}-", suffix=".part"
        ) as out:
            out.write(read_image(stub, 1))
            out.flush()
            os.fsync(out.fileno())
            second = read_image(stub, 2)
            partial = Path(out.name)
            if partial.read_bytes() != second:
                raise ValueError("Flash reads differ; do not flash the board")
            digest = hashlib.sha256(second).hexdigest()
            stub.hard_reset()
            # Publish atomically without replacing an earlier backup.
            final = partial.with_suffix(".bin")
            os.link(partial, final)
            return final, digest
    finally:
        rom._port.close()


if __name__ == "__main__":
    try:
        path, checksum = backup(sys.argv[1], Path.home() / "remote14-backups")
    except (esptool.FatalError, OSError, ValueError) as error:
        sys.exit(f"Backup failed: {error}. Reconnect USB before retrying.")
    print(f"Verified {SIZE} bytes: {path}\nSHA-256: {checksum}")
