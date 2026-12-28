"""Package the verified ESP-IDF output from one clean CI checkout."""

import hashlib
import json
from pathlib import Path
import re
import shutil
import sys

build = Path("build/c6")
commit, = sys.argv[1:]
if not re.fullmatch("[0-9a-f]{40}", commit):
    sys.exit("Expected a full Git commit")
project = json.loads((build / "project_description.json").read_text())
if project["target"] != "esp32c6" or project["project_version"] != commit[:12]:
    sys.exit("Unexpected target or application version")
if re.search(r"(?i)libSDL|simulator\.cpp|qemu", (build / "remote14.map").read_text()):
    sys.exit("Unexpected host or emulator code in C6 map")

images = {
    "0x0": "bootloader/bootloader.bin",
    "0x8000": "partition_table/partition-table.bin",
    "0xe000": "ota_data_initial.bin",
    "0x10000": "remote14.bin",
}
flash = json.loads((build / "flasher_args.json").read_text())
args = (build / "flash_args").read_text().splitlines()
if (flash["flash_files"] != images or len(args) != 5
        or args[0].split() != "--flash_mode dio --flash_freq 80m --flash_size 16MB".split()
        or set(args[1:]) != {f"{offset} {name}" for offset, name in images.items()}):
    sys.exit("Review changed flash arguments before publishing")

out = build / "bundle"
out.mkdir()
for name in [*images.values(), "flash_args", "flasher_args.json", "size.txt"]:
    if not (build / name).stat().st_size:
        sys.exit(f"Empty bundle member: {name}")
    (out / name).parent.mkdir(exist_ok=True)
    shutil.copyfile(build / name, out / name)
shutil.copyfile("USB.md", out / "USB.md")
(out / "COMMIT").write_text(commit + "\n")
with (out / "SHA256SUMS").open("w") as sums:
    for path in sorted(out.rglob("*")):
        if path.is_file() and path.name != "SHA256SUMS":
            digest = hashlib.sha256(path.read_bytes()).hexdigest()
            print(digest, path.relative_to(out), sep="  ", file=sums)
