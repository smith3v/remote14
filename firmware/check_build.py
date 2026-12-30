"""Check the generated C6 artifacts from the firmware directory."""

import json
from pathlib import Path
import struct
import sys

build = Path(sys.argv[1]) if len(sys.argv) > 1 else Path("build/c6")
config = json.loads((build / "config/sdkconfig.json").read_text())
if (config["IDF_TARGET"] != "esp32c6" or config.get("SPIRAM")
        or config["ESPTOOLPY_FLASHSIZE"] != "16MB"):
    sys.exit("Expected ESP32-C6, 16 MB flash and no PSRAM")

# ESP-IDF partition records: type, subtype, offset, length, flags.
expected = {
    "nvs":      (1, 2,    0x009000, 0x005000, 0),
    "otadata":  (1, 0,    0x00E000, 0x002000, 0),
    "ota_0":    (0, 0x10, 0x010000, 0x700000, 0),
    "ota_1":    (0, 0x11, 0x710000, 0x700000, 0),
    "nvs_keys": (1, 4,    0xE10000, 0x001000, 1),
    "settings": (1, 2,    0xE11000, 0x00F000, 0),
    "journal":  (1, 0x40, 0xE20000, 0x1E0000, 1),
}
table = (build / "partition_table/partition-table.bin").read_bytes()
records = struct.iter_unpack("<HBBII16sI", table)
for name, layout in expected.items():
    magic, kind, subtype, offset, size, label, flags = next(records)
    if (magic != 0x50AA or label.rstrip(b"\0").decode() != name
            or (kind, subtype, offset, size, flags) != layout):
        sys.exit(f"Unexpected partition at {name}. Review the storage and rollback plan.")
if next(records)[0] != 0xEBEB:
    sys.exit("Expected the partition table MD5 record")

image = (build / "remote14.bin").stat().st_size
remaining = min(expected[key][3] for key in ("ota_0", "ota_1")) - image
print(f"Application: {image} bytes, free per OTA slot: {remaining} bytes")
if not image or remaining < 0:
    sys.exit("Invalid application size")

layout = json.loads((build / "size.json").read_text())["layout"]
ram, = (entry for entry in layout if entry["name"] == "DIRAM")
strips = 2 * 480 * 32 * 2
if not 0 < ram["used"] < ram["total"] <= 512 * 1024:
    sys.exit("Unexpected C6 static SRAM usage or capacity")
if ram["free"] < strips + config["ESP_MAIN_TASK_STACK_SIZE"]:
    sys.exit("Insufficient linker headroom even before allocator and driver overhead")
print(f"Static DIRAM: {ram['used']} bytes, dynamic RGB565 strips: {strips} bytes")
