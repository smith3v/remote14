# Offline hardware self-test

[#44](https://github.com/smith3v/remote14/issues/44) supplies a separate
diagnostic image for the USB measurements in [#5](https://github.com/smith3v/remote14/issues/5).
A normal build and the CI bundle exclude the script.

## Without a board

From the repository root on Apple Silicon, after `make setup-device`:

```sh
make test test-sim
make build-selftest
make setup-qemu
make test-selftest-qemu
```

These commands do not access a board. SDL runs the shared scenario.
QEMU accelerates one boot, replaces the peripherals and verifies the serial
protocol. Its EMULATED marker cannot start a hardware report.

## Optional physical run

Only for an unprovisioned Waveshare ESP32-C6-Touch-AMOLED-2.16 with
**no battery or SD card**. Follow the [USB checklist](../USB.md) first.
Confirm the board revision, C6 and 16 MB flash. Preserve the verified factory
backup and prepare a verified normal bundle for recovery. Use a clean
checkout and a stable USB data cable. Close the serial monitor.

The following **writes flash**, including bootloader, partition table,
OTA selection and application. Substitute the actual port. Keep USB connected
until flashing finishes. The test image runs automatically on each boot.

```sh
make flash-selftest PORT=/dev/cu.usbmodemXXXX
```

Then start the collector on the same port. This reads serial data only.
It replaces both reports on each run. Copy earlier results first.

```sh
make test-device PORT=/dev/cu.usbmodemXXXX
```

1. Disconnect USB when prompted. Wait for the reconnect prompt, then
   reconnect to the same Mac port. The start immediately after flashing
   does not count. The firmware waits eight seconds for USB enumeration.
2. Leave buttons and screen untouched. Look for SELF-TEST in the header.
   Expect about five minutes per boot, including an initial 30-second
   idle baseline. Wait for the collector before unplugging again.
3. Repeat for three starts. The collector requires port disappearance,
   the same image and a consistent USB serial number when reported.
   The firmware requires a power-on reset. Confirm actual removal of
   power yourself. A reset button or software reboot is insufficient.
4. After completion or failure, restore the verified normal firmware using
   [flash-bundle](../USB.md). Check normal startup, visible pixels,
   touch corners, real taps, KEY and PWR separately.

On timeout, unexpected reset, peripheral error or interference, inspect
the failure and repeat the whole run after correcting it. The collector
allows three minutes per unplug/reconnect step, 30 seconds for the first
record and 90 seconds between records. The test image stops on failure
or completion until power is cycled.

## Evidence and limits

Each start runs five cycles. Each cycle sends 100 alternating presses and
releases directly to the shared view, checking every total and redraw.
Additional actions cover single Undo, correction, lock, drag cancellation,
reset, exit, reentry and zero. The first cycle also checks the 99 limit.
After each cycle the menu stays idle for 30 seconds. The AXP2101 and
CST9220 remain polled. Synthetic events bypass physical touch detection.

- `firmware/build/selftest/results.json` contains startup, display, menu,
  baseline and per-cycle active, reset, menu and idle samples in bytes.
- `firmware/build/selftest/report.md` summarizes idle memory including
  cycle zero (baseline), lifetime minima, revision, ELF digest and maximum
  latencies for the 100 scoring taps per cycle. Action time measures
  release through view dispatch. Frame time includes rendering and SPI
  completion. Neither measures touch acquisition or visible pixel latency.
- COMPLETE means all 1,500 scoring taps and additional checks finished.
  FAIL or INCOMPLETE is unusable as a completed run. Reports omit raw
  logs, USB paths and serial numbers. Record board revision, power source
  and manual observations separately.

Review declining idle free bytes, shrinking largest blocks, DMA and
stack headroom using the [memory guidance](../README.md#usb-memory-measurements).
No pass thresholds are established. The diagnostic image changes timing
and memory use. Confirm margins on the intended production image.
