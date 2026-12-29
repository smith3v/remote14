# Remote14 USB candidate — hardware unverified

For the Waveshare ESP32-C6-Touch-AMOLED-2.16 only. Use a fresh development
board with **no battery or SD card**. Read hardware/README.md at the SHA
in COMMIT. Check board revision, cable and USB data connection. This
procedure rewrites the partition table, bootloader, application and OTA
selection. Never use on a provisioned device or one with pending actions.

Use the artifact from a successful Firmware run in smith3v/remote14.
Extract the ZIP and keep the directories intact. Run these commands from
the repository root on Apple Silicon. Replace the sample directory and
port with your own. Quote paths containing spaces.

```sh
make verify-bundle BUNDLE="$HOME/Downloads/remote14-esp32c6-SHA"
```

Compare the printed commit to the intended GitHub revision. Checksums
detect damage, they do not authenticate the publisher. Verification
needs only Python 3.9+ with its standard library. For device access run
`make setup-device` once from the matching checkout, then connect USB.

```sh
ls /dev/cu.usbmodem*
make probe PORT=/dev/cu.usbmodemXXXX
```

Stop on any error or mismatch. Confirm ESP32-C6 and 16 MB before continuing.

## Preserve the factory image

Close the serial monitor and use stable USB power. Before the first write, run

```sh
make backup PORT=/dev/cu.usbmodemXXXX
```

The command uses the ESP-IDF Python environment from `make setup-device`.
It checks the chip and flash size, loads a helper into RAM and reads all
16 MiB twice in one bootloader session. Keep USB connected until it exits.
It sends no flash writes or erases. The board resets on success.

Wait for `Verified 16777216 bytes` and save the printed SHA-256 with the
board revision. The command compares the second read byte for byte with the
file on disk before publishing a new owner-only `.bin` in
`~/remote14-backups/`. Earlier backups survive reruns and `make clean`.
To check the file later, run `shasum -a 256 "/path/to/copy.bin"` and compare
the result with the saved digest.

Treat the raw image as private. It can contain credentials. Keep it out of
Git and issue attachments. It covers external flash only, excludes eFuses
and does not prove that the image can boot or be restored on another board.
If verification fails, stop before flashing. Reconnect USB, check the port
and retry. Ignore any leftover `.part` file after an abrupt shutdown.

## Write the verified CI bundle

Recheck the port after reset. Use the extracted CI bundle for this step.

```sh
make flash-bundle BUNDLE="$HOME/Downloads/remote14-esp32c6-SHA" PORT=/dev/cu.usbmodemXXXX
make monitor PORT=/dev/cu.usbmodemXXXX
```

`flash-bundle` verifies a private copy and writes its four images using
the generated arguments. It never rebuilds. `make flash` builds locally
and is unsuitable for testing a specific CI artifact. The serial monitor
runs at 115200 baud without a local build or ELF for symbol decoding.

Exit with Ctrl+]. For recovery disconnect USB, hold BOOT, reconnect,
release BOOT and identify the port again. Repeat the checks with a known
good bundle of the same layout. Reconnect without BOOT. Do not erase flash.

## Reading the USB startup log

On the physical board, look for these stages in order. If startup stops,
save the first error and the preceding stage before retrying.

| Log fragment | What it confirms |
| --- | --- |
| `Checking AXP2101` | GPIO and I²C setup completed. PMIC access uses 100 kHz. |
| `AXP2101 ID verified` | Register 0x03 returned 0x4a. QSPI setup starts next. |
| `QSPI ready` | SPI2 and panel CS are configured before reset. |
| `ALDO3 3000 mV and reset registers verified` | The voltage setting and all three enable writes matched on readback. |
| `Sending sleep out` → `Display on command sent` | The CO5300 command sequence completed on the host. Check the image visually. |
| `CST9220 detected` | Touch responded to the probe. Verify actual touches separately. |
| `Offline ready. Radios off` | The menu started. |

An AXP2101 mismatch logs the register, expected byte and actual byte.
Readback checks configuration only. It cannot measure voltage or pulse
width. A failed touch probe still prevents menu rendering even after the
display commands were sent. Check the log before diagnosing a blank panel.

## Diagnose missing touches

Use a local diagnostic build only on a backed-up development board. From
the source checkout, `make build TOUCH_TRACE=1` compiles without flashing.
After the checks above, `make flash TOUCH_TRACE=1 PORT=...` rebuilds and
writes it. For an already packaged diagnostic build, use `flash-bundle`
with that directory instead. The option is compiled in. Opening the monitor
cannot enable it on a normal image.

Run `make monitor PORT=...` and look for `CST9220: USB touch trace enabled`.
Wait three seconds, tap the center of Offline, wait, then hold for one
second and release. Capture both `CST9220` and `tap` lines.
No additional I²C transactions are issued.

- `raw` contains all ten bytes read from 0xd000 in wire order. `n` is the
  masked contact count and `code` the low nibble of byte 0.
- `press`, `move` and `release` include screen coordinates. A one-point release uses its final coordinates.
  A zero-contact release uses the last accepted point. `-1,-1` means no accepted point for this sample.
- `cancel-marker`, `cancel-count`, `cancel-code` and `cancel-range` identify
  rejected reports. `blocked` waits for a valid lift or zero-contact frame. A bus
  failure shows the ESP-IDF error name and omits the unread bytes.
- Identical idle samples repeat every two seconds. Changing samples of the
  same event are throttled to 100 ms. At most 20 raw reports per one-second window
  are printed. `skipped` counts omitted samples. Logging can affect timing.

The separate `tap` log reports the UI decision even when raw samples are
throttled. For example, a Home tap at 0–0 can produce these two lines.

```text
tap: pressed target=Home xy=110,150 score=0-0
tap: accepted target=Home xy=128,158 score=1-0
```

| Decision | Meaning |
| --- | --- |
| `pressed` | A control was hit and a visual update requested. The action is pending. |
| `accepted` | Release changed the score, lock state or page. |
| `movement` | Displacement from the start exceeded 24 px on either axis. |
| `outside` | The finger left the original control within the tolerance. |
| `limit`, `locked`, `unavailable`, `miss` | Scoring limit, touch lock, unavailable menu item or no target. |
| `button`, `report-error` | A hardware button or invalid touch report interrupted the tap. |
| `rejected` | The coordinator did not apply the requested action. |

Try ten taps with a fingertip and ten with a thumb on the same score
away from the limits. Compare attempts with decisions. If there is no
`tap` line for an attempt, inspect the raw reports for blocked contacts,
read errors or missing presses. A log alone cannot measure contact area
or the time until a frame is visible. Use a normal build after diagnosis
to stop logging touch coordinates.

## First USB session (#5)

- Save sanitized boot output, including the 12-character version prefix,
  startup memory samples and "Offline ready. Radios off". Record full SHA,
  revision, USB source, brightness (0x60) and radio state. Stop on errors.
- Check colors, orientation, clipping, touch corners and release. Start
  Offline at 0–0. Alternate taps, try minus at zero, KEY Undo, short PWR
  lock, blocked taps and unlock. Verify one action per tap on release.
- Hold an enabled score and check the shade changes before the score.
  Release inside it for one point. Move outside it and back before release
  to verify cancellation. Check that locked and disabled targets stay dim.
- With both scores above zero, swipe in each direction inside a score,
  across teams and over minus and the footer. Drag away and back. Verify
  no score or page changes, then check KEY still undoes the last tap.
- Cancel and confirm reset and exit. Check USB status and recovery mode.
  Power cycle and verify a fresh 0–0 without provisioning.
- Follow USB memory measurements in firmware/README.md for repeated runs.
  Compare against size.txt. Record wake behavior separately. Sleep and
  battery operation are outside this candidate.
