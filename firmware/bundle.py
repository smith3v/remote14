"""Create, verify and flash Remote14 CI artifacts without rebuilding them."""

import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

IMAGES = {
    "0x0": "bootloader/bootloader.bin",
    "0x8000": "partition_table/partition-table.bin",
    "0xe000": "ota_data_initial.bin",
    "0x10000": "remote14.bin",
}
GENERATED = (*IMAGES.values(), "flash_args", "flasher_args.json", "size.txt")
MEMBERS = (*GENERATED, "COMMIT", "USB.md")


def check_commit(commit):
    if not re.fullmatch("[0-9a-f]{40}", commit):
        raise ValueError("Expected a full Git commit")


def check_layout(directory):
    flash = json.loads((directory / "flasher_args.json").read_text())
    args = (directory / "flash_args").read_text().splitlines()
    if (not isinstance(flash, dict) or flash.get("flash_files") != IMAGES
            or len(args) != len(IMAGES) + 1
            or args[0].split() != "--flash_mode dio --flash_freq 80m --flash_size 16MB".split()
            or set(args[1:]) != {f"{offset} {name}" for offset, name in IMAGES.items()}):
        raise ValueError("Unexpected flash arguments")


def manifest(directory):
    # Derive the entire expected manifest locally. Never follow paths supplied by SHA256SUMS.
    lines = []
    for name in sorted(MEMBERS):
        path = directory / name
        if not path.is_file() or not path.stat().st_size:
            raise ValueError(f"Missing or empty bundle member: {name}")
        digest = hashlib.sha256(path.read_bytes()).hexdigest()
        lines.append(f"{digest}  {name}\n")
    return "".join(lines)


def package(build, commit):
    check_commit(commit)
    project = json.loads((build / "project_description.json").read_text())
    if project["target"] != "esp32c6" or project["project_version"] != commit[:12]:
        raise ValueError("Unexpected target or application version")
    if re.search(r"(?i)libSDL|simulator\.cpp|qemu", (build / "remote14.map").read_text()):
        raise ValueError("Unexpected host or emulator code in C6 map")
    check_layout(build)
    out = build / "bundle"
    out.mkdir()
    for name in GENERATED:
        (out / name).parent.mkdir(exist_ok=True)
        shutil.copyfile(build / name, out / name)
    shutil.copyfile(Path(__file__).with_name("USB.md"), out / "USB.md")
    (out / "COMMIT").write_text(commit + "\n")
    (out / "SHA256SUMS").write_text(manifest(out))


def verify(directory):
    if manifest(directory) != (directory / "SHA256SUMS").read_text():
        raise ValueError("SHA256SUMS mismatch or incomplete manifest")
    commit = (directory / "COMMIT").read_text().strip()
    check_commit(commit)
    check_layout(directory)
    print(f"Verified {len(MEMBERS)} files for Remote14 ESP32-C6 commit {commit}", flush=True)


def flash(directory, port):
    # Verify a private snapshot so the files cannot change between verification
    # and esptool opening them. Exclude unrelated files from its working directory.
    with tempfile.TemporaryDirectory() as temp:
        stage = Path(temp)
        for name in (*MEMBERS, "SHA256SUMS"):
            (stage / name).parent.mkdir(exist_ok=True)
            shutil.copyfile(directory / name, stage / name)
        verify(stage)
        subprocess.run([sys.executable, "-I", "-m", "esptool", "--chip", "esp32c6",
                        "--port", port, "write_flash", "@flash_args"], cwd=stage, check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="action", required=True)
    commands.add_parser("package").add_argument("commit")
    commands.add_parser("verify").add_argument("directory", type=Path)
    writer = commands.add_parser("flash")
    writer.add_argument("directory", type=Path)
    writer.add_argument("port")
    args = parser.parse_args()
    if args.action == "package":
        package(Path("build/c6"), args.commit)
    elif args.action == "verify":
        verify(args.directory)
    else:
        flash(args.directory, args.port)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        sys.exit(f"Bundle {error}")
