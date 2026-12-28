# Remote14 USB candidate — hardware unverified

For the Waveshare ESP32-C6-Touch-AMOLED-2.16 only. Use a fresh development
board with **no battery or SD card**. Read hardware/README.md at the SHA
in COMMIT. Check board revision, cable and USB data connection. This
procedure rewrites the partition table, bootloader, application and OTA
selection. Never use on a provisioned device or one with pending actions.

Use the artifact from a successful Firmware run in smith3v/remote14.
Compare COMMIT to the intended GitHub revision. Checksums detect damaged
downloads, they do not authenticate the publisher. Keep directories intact.
On Apple Silicon run `make setup-device` once from the matching repository
checkout. Then in the extracted artifact directory use the ESP-IDF venv.

```sh
cat COMMIT
shasum -a 256 -c SHA256SUMS
ls /dev/cu.usbmodem*
PY="${REMOTE14_HOME:-$HOME/esp/remote14-tools}/python_env/idf5.4_py3.14_env/bin/python"
PORT=/dev/cu.usbmodemXXXX
"$PY" -m esptool --port "$PORT" flash_id
```

Replace the port with the newly attached device. Stop on any error or
mismatch. Verify ESP32-C6 and 16 MB before writing. Use the generated
arguments exactly. Do not rebuild or run make flash for this test.

```sh
"$PY" -m esptool --chip esp32c6 --port "$PORT" write_flash @flash_args
"$PY" -m esp_idf_monitor --target esp32c6 --port "$PORT" --baud 115200
```

Exit with Ctrl+]. For recovery disconnect USB, hold BOOT, reconnect,
release BOOT and identify the port again. Repeat the checks with a known
good bundle of the same layout. Reconnect without BOOT. Do not erase flash.

## First USB session (#5)

- Save sanitized boot output, including the 12-character version prefix,
  startup memory samples and "Local ready. Radios off". Record full SHA,
  revision, USB source, brightness (0x60) and radio state. Stop on errors.
- Check colors, orientation, clipping, touch corners and release. Start
  Local at 0–0. Alternate taps, swipe down, try minus at zero, KEY Undo,
  short PWR lock, blocked taps and unlock. Verify one action per release.
- Cancel and confirm reset and exit. Check USB status and recovery mode.
  Power cycle and verify a fresh 0–0 without provisioning.
- Follow USB memory measurements in firmware/README.md for repeated runs.
  Compare against size.txt. Record wake behavior separately. Sleep and
  battery operation are outside this candidate.
