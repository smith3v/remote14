# Firmware builds

The ESP32-C6 image runs the Offline interface with USB Serial/JTAG logging.
No network, phone, battery, SD card or pairing is required. Radios start
off. Microphones and BLE stay off. See the [board assumptions](../hardware/README.md)
before flashing.

## Wi-Fi on the handheld

**Settings** opens **Saved** when profiles exist. A check marks the active
network. Tap **+ Add network** to start a passive 2.4 GHz scan. With no
profiles, opening Settings starts the scan. **Back** returns to the saved
list without rescanning. **Nearby** shows up to 16
visible access points, four per page, with security, channel and signal in
dBm. **More** cycles through pages. Duplicate names can represent different
access points. Non-printable and non-ASCII bytes appear as question marks.

For a hidden network or a hotspot that is still starting, tap **Manual** on Nearby.
Enter the exact SSID (1–32 printable ASCII characters), tap **Next**, choose
Open, WPA2 or WPA3, then choose **Visible** (default) or **Hidden**
under **Network visibility**. The selected option is highlighted in mint.
Tap **Next** to confirm an open join or enter a password.

Select a WPA2 or WPA3 personal network. Enter 8–63 printable ASCII characters
on the handheld. Shift toggles case, #+= opens symbols, and More on the symbol
keyboard toggles the remaining symbols. Only the length is shown. Open networks
require explicit confirmation. New and legacy open profiles start in Manual.
To allow automatic joins, open Preferences, select **Auto-connect to open
Wi-Fi → On** and save. Versions without this approval marker clear it when
rewriting an open profile. Enterprise and other unsupported modes are
display-only. The driver receives the original SSID bytes.

- **Use once** keeps the key in RAM. It does not update a saved profile.
- **Remember** saves or replaces a profile only after association and IPv4
  assignment. A failed join leaves any previous profile intact. A successful
  join does not establish internet or server reachability.
- **Saved** lists up to 16 profiles, including absent networks. Select one to
  **Connect** or **Forget** with confirmation. Under **Preferences**, set
  **Connection order** with the up and down arrows, then tap **Save**.
  Auto tries 1 first. **Auto-connect → Off** moves a network below the
  numbered list. Manual networks have an outlined card with an amber pause
  icon. Turning Auto-connect on appends the network unless you move it.
  The initial list preserves the previous selection order, including ties.
  These settings persist without reconnecting. **Off** disconnects Wi-Fi.
- On every boot, Offline becomes available before profile loading. If at least
  one saved profile allows Auto-connect, **Auto** starts in the background.
  Otherwise the radio stays off until a scan or connection is requested.
  The station tries matching visible networks and configured hidden
  networks in list order, allowing up
  to eight seconds for each join. After link loss it retries the previous
  network twice, skipping further retries on authentication failure. It
  then tries alternatives and waits 30 seconds before a new scan if none
  work. The station keeps a working link when a preferred network returns.
- **Back** keeps Auto running during scoring. Reopen Settings to see
  the active network. **Off** stops after the current attempt and disconnects.
  Auto stays off until reboot or **Saved → Auto**. Manual joins take over
  for this session. A development build can also check Dash14 over HTTPS.
- **Retry** repeats a failed join with the same credentials and save choice.
  Turn the hotspot on first. Leaving the form, switching to Saved or Rescan,
  or two minutes of inactivity clears unsaved input. A submitted request can
  still finish in the background.
- **Back** and KEY allow returning to Offline while a request finishes. A
  successful connection stays up. Switching networks drops the previous link.

USB diagnostics report `auto slot=… order=… state=…` for each saved profile
and `auto join slot=… order=…` for each attempt. The slot stays with the
profile when it moves. Order 0 means manual. Neither line includes an SSID.

With no protected device key, **Remember** is unavailable. See the storage
requirements below. For a USB check, use a test hotspot. Confirm that Remember
survives a restart, Saved → Connect works without retyping the key, Forget
survives a second restart and Use once leaves no new profile. Compare the
[USB memory samples](USB.md) during scans, joins and Offline scoring. Do not
share passwords, network names or raw serial output.

### Test Dash14 reachability

Build with the development server's HTTPS origin.

```sh
make build DASH14_ORIGIN=https://dash14-dev.smith3v.com
```

Open a USB monitor after flashing the test build. With Auto enabled,
confirm Offline appears before the connection and Settings shows
**Dash14 reachable**. Test a hotspot as a fallback and check that scoring
stays responsive. Log the `auto probe` and memory samples for #24. A
regular build with no origin checks association and IPv4.

## Apple Silicon

Use a native arm64 terminal, Xcode Command Line Tools (`xcode-select --install`)
and Homebrew Python 3.14 (`brew install python@3.14` if missing).
For a fresh checkout, clone the repository and list the available targets.
Run all Make commands from the repository root.

```sh
git clone https://github.com/smith3v/remote14.git
cd remote14
make help
```

### Choose a simulator

Both windows show the same Offline interface and use the same scoring code.
Choose based on what you want to check.

| Task | One-time setup | Run |
| --- | --- | --- |
| Iterate on fonts, spacing, colors or gestures. Simulate power and Wi-Fi status or pause the UI clock. | `make setup` | [`make sim`](#mac-simulator) |
| Try a scoring session with the firmware running under ESP-IDF and FreeRTOS on an emulated ESP32-C6. | `make setup-qemu` | [`make sim-qemu`](#interactive-c6-prototype) |

The native simulator skips the firmware build. QEMU boots a separate
C6 image with simulated peripherals. To use both, run `make setup-qemu`
once. It includes `make setup`.

**Automated checks**

- `make test-sim` runs the native UI regression suite used in CI, including
  scoring, navigation and touchscreen Wi-Fi setup with synthetic networks.
- [`make test-qemu`](#optional-esp32-c6-smoke-test) boots the emulated C6
  and checks scoring and reset with scripted taps.
- `make sim-qemu BENCH=1` measures the interactive simulator's response
  to synthetic taps in a hidden window.

Use the [USB checklist](USB.md) for physical touch accuracy, button
debounce, display timing and actual memory headroom.

### Native tests and simulator

```sh
make setup
make test
make test-sim
make sim
```

`make setup` initializes the pinned LVGL v9.2.2 submodule and installs
CMake 3.31.6 and Ninja 1.13.2 in a Python virtual environment. It also
installs Node for generating the shared score font under the same tools directory. Repeat
after changing the LVGL or tool versions. No ESP-IDF, account or board
is required.

`make test` runs the scoring, Wi-Fi policy, board input, peripheral startup and headless
LVGL tests without SDL. The startup test exercises the firmware sequence
with simulated registers. It checks the AXP2101 ID, preserved rail bits,
write verification, reset delays and the order of QSPI, display and touch.
It injects transaction failures and mismatched readbacks to check that
startup stops at the failing step.

The simulator targets use an installed SDL2 or download the pinned
source on first use. `make test-sim` runs the [Offline scenario](#mac-simulator)
with the dummy video driver. `make sim` opens the interactive window.

### ESP32-C6

```sh
make setup-device
make build
```

`make setup-device` includes `make setup` and downloads several GB of
[ESP-IDF v5.4.2](https://github.com/espressif/esp-idf/tree/v5.4.2) and
tools for ESP32-C6, including riscv32-esp-elf esp-14.2.0_20241119.
Run setup once. Subsequent builds work from a fresh shell.

All setup targets use `~/esp/remote14-tools` by default. Override with
`REMOTE14_HOME=/absolute/path` on every Make invocation if needed.
Choose a tools path without spaces or colons. ESP-IDF manages its own
Python 3.14 environment under `python_env/`, separate from `build-tools/`.
The recipes disable user packages, require a virtual environment for pip
and limit PATH changes to the build process.

`make build` runs [build-c6.sh](build-c6.sh). It regenerates sdkconfig
from defaults and clears the C6 build. Save local experiments first.
`make clean` removes only `firmware/build/{host,sim,c6,qemu,qemu-ui}`. It preserves
installed tools.

For [CST9220 and tap decision logs](USB.md#diagnose-missing-touches), build with
`make build TOUCH_TRACE=1`. Standard builds omit the trace.

### Optional ESP32-C6 smoke test

On Apple Silicon, run these from the repository root.

```sh
make setup-qemu
make test-qemu
```

Setup includes `make setup-device`. It downloads the SHA-256 checked
[Espressif QEMU 9.2.2 release](https://github.com/espressif/qemu/releases/tag/esp-develop-9.2.2-20261109)
and unpacks Homebrew runtime bottles into a private tools directory.
Homebrew selects current bottles for your macOS version. No global
linking or additional Python packages are needed.

For [#22](https://github.com/smith3v/remote14/issues/22), we checked
`qemu-system-riscv32 --version` and `-machine help` on macOS arm64.
The [ESP-IDF 5.4.2 tool manifest](https://github.com/espressif/esp-idf/blob/v5.4.2/tools/tools.json#L940-L972)
pins `esp_develop_9.0.0_20240606`, which lists only `esp32c3` among
Espressif machines. The separate `esp_develop_9.2.2_20261109` binary
lists `esp32c6`. The test checks both the version and exact machine name.

The [headless project](qemu/CMakeLists.txt) uses the C6 toolchain and
shares the startup loop, LVGL view, memory diagnostics and scoring core.
Fake adapters supply USB status, inject touch coordinates and acknowledge
display flushes. Each tap must produce a redraw and the expected screen
and score. The scenario enters Offline at 0–0, scores Home and Away,
cancels reset at 1–1 and confirms reset back to 0–0.

Before the first tap, the guest runs the same [Wi-Fi scenario](tests/wifi_scenario.cpp)
as the native tests. It uses synthetic scans, an in-memory store, simulated
time and injected connection results. It checks profile lifetime, capacity,
open network approval, portal fallback to a phone and bounded retries.
Recreating the profile manager simulates a restart. This does not exercise
the radio, driver persistence, encrypted NVS or real HTTPS.

Inspect `firmware/build/qemu/uart.log` for `REMOTE14_WIFI_PASS` followed by
`REMOTE14_QEMU_PASS`.
The test fails on a scenario error, a repeated startup marker, an early
exit or a 20-second UART timeout after launch. Flash writes use a disposable
snapshot of the 16 MiB image. No USB port is opened.

Never flash this image to a board. It stays outside the USB bundle.
Neither CI nor the device build requires QEMU. QEMU replaces board startup and
does not exercise the AXP2101, CO5300 or CST9220 drivers. Their behavior,
timing and memory margins require [physical USB checks](USB.md).

### Interactive C6 prototype

After `make setup-qemu`, run `make sim-qemu` on Apple Silicon. The first
build may download SDL2. Wait for the Offline menu in the 480 × 480 window.

- Click Offline and either score. Click −1 to subtract.
  Hold to see the pressed color. Releasing commits the tap. Dragging
  outside the target or beyond the 24 px tolerance cancels it.
- Return simulates KEY (start or Undo). L simulates PWR (lock or unlock).
  Use the on-screen reset and exit confirmations. Close the window to
  stop QEMU. Offline scores and temporary networks reset on restart.

Open **Settings** for the Wi-Fi demo. **Auto-connect** tries the saved
Gym network, encounters a simulated login portal and falls back to Phone.
Tap a row to connect, disconnect, change automatic selection or cycle
priority (5 is highest). Forget requires confirmation. Try **Use once**
or **Save and join** on Guest (open, requires approval) or Borrowed
(simulated password). Only one temporary profile exists at a time.
All four networks and credentials are synthetic. The guest uses ESP-IDF
encrypted NVS on the settings partition. QEMU does not protect the key
partition with flash encryption. Never use real credentials in this image.

Close the window and run `make sim-qemu` again to restore saved profiles.
The launcher preserves the keys and settings in `build/qemu-ui/session.bin`
across builds with the same partition table. Gym and Phone are seeded once.
Deleting a profile persists. Removing the build directory (including with
`make clean`) clears the demo state. Benchmarks use separate temporary images.

#### Simulator checks

Run `make sim-qemu BENCH=nvs` for four cold boots of one test image.
The first saves Borrowed after forgetting Phone. The second uses Phone
once and disconnects. The third checks that Phone is unsaved, reconnects
to Borrowed with its stored credential and forgets it. The fourth checks
the deletion. The host checks the rendered labels and compares the entire
flash image byte for byte across the Use once and read-only boots.

Run `make sim-qemu BENCH=wifi` for a hidden-window replay. It sends taps
through UART1 and checks rendered network selections, cancellation,
disconnection and a return to Offline scoring.

Unlike `make sim`, this runs LVGL and scoring inside the C6 guest.
The SDL process displays RGB565 strips compressed by run length.
An inherited socket pair connects it to emulated UART1 for pixels and
input. QEMU writes UART0 diagnostics directly to
`firmware/build/qemu-ui/uart.log`. No physical serial port is used. The interactive image stays under
`build/qemu-ui`, separate from the unattended test and board bundle.

Run `make sim-qemu BENCH=1` for a hidden-window check. It queues 20
alternating taps, checks each resulting score and rendered pixels, then tests
dragging away and back on a score and the reset confirmation. Times
include the guest round trip, pixel readback, SDL presentation and acknowledgment.
They exclude human press duration and physical screen refresh. They do
not predict hardware latency.


### Continuous integration

Pull requests and pushes
to main run the host tests on Ubuntu and the C6 script in
`espressif/idf:v5.4.2`. New runs supersede older runs on the same PR.
Both jobs use the PR head commit or the pushed main commit. After host
and SDL checks pass, the C6 job publishes **remote14-esp32c6-<SHA>**.
Download it from the successful run and follow [USB.md](USB.md) to
verify and flash that exact build. A merge creates a new main candidate.

For a Mac check, open **Actions → Firmware → Run workflow** and leave
the workflow branch on `main`. Optionally enter a branch, tag or commit
in **ref** to test a different revision, even if it predates the workflow
change. The manual run skips the C6 build. For example, from the CLI run

```sh
gh workflow run firmware.yml --ref main -f ref=main
```

## Budgets

CI includes `build/c6/size.txt` in the USB bundle. Compare static RAM
and code in RAM with the 512 KiB HP SRAM ceiling. No PSRAM is available.
The report separates static usage from the dynamic display allocation.
See [#24](https://github.com/smith3v/remote14/issues/24) for device measurements.

The [16 MiB layout](partitions.csv) reserves the first 64 KiB for bootloader,
partition table, default NVS and OTA selection. Two equal 7 MiB slots allow
a replacement image while preserving the previous one. The final 1,984 KiB
hold 4 KiB of NVS keys, 60 KiB of settings and a 1,920 KiB raw journal.
The build checks the generated table and actual image length against both slots.

The handheld uses the ESP-IDF 5.4.2 HMAC provider and
[encrypted NVS](https://docs.espressif.com/projects/esp-idf/en/v5.4.2/esp32c6/api-reference/storage/nvs_encryption.html)
on `settings` (namespace `wifi`, record version 1). Reserve eFuse
`BLOCK_KEY4` for one device-specific random 256-bit `HMAC_UP` key, with read
and write protection. Provisioning is an irreversible, separate owner decision.
The firmware only reads the provider configuration. It never burns eFuses,
stores a raw key in `nvs_keys`, erases settings on error or falls back to
plaintext storage.

Keep the same HMAC block, provider, partition layout and record format across
updates. No key file is required. Flash erase loses profiles, not the eFuse.
Copying flash to a different device does not transfer the key. Any firmware
running on this development board can request HMAC operations with that slot.
Treat firmware as trusted. Secure Boot and flash encryption are not enabled.
The journal encryption flag alone provides no protection. Journal durability and
automatic OTA rollback still require implementation. Before changing offsets
or formats, verify both images can read settings and replay pending events
across upgrade and rollback.

## First USB flash and recovery

For the first test use the [CI bundle procedure](USB.md). From the repository
root, `make verify-bundle BUNDLE=path/to/extracted-directory` prints the SHA
and checks all nine files and the flash layout offline. After checking the
board and running `make probe`, [back up the factory image](USB.md#preserve-the-factory-image)
with `make backup PORT=...`. Wait for both reads to agree, then use `make flash-bundle BUNDLE=path/to/extracted-directory PORT=...`
to repeat verification and write that build. Relative paths start at the
repository root. `make monitor PORT=...` works without a local build.

### Flashing local source changes

Use only a fresh development board. Follow the [hardware checks](../hardware/README.md)
and [#5](https://github.com/smith3v/remote14/issues/5). Leave the cell disconnected.
Confirm the board revision and USB data cable. Identify the new port with
`ls /dev/cu.usbmodem*`. Substitute it below and verify ESP32-C6 and 16 MB
before writing anything. Stop on mismatch.

```sh
make probe PORT=/dev/cu.usbmodemXXXX
```

After confirming the probe output, back up the fresh board to your Mac.

```sh
make backup PORT=/dev/cu.usbmodemXXXX
```

Stop on any error or missing verification. Confirm `Verified 16777216 bytes`,
record the file path and SHA-256, then check the USB port again after reset.
Only then write the local build.

```sh
make flash PORT=/dev/cu.usbmodemXXXX
make monitor PORT=/dev/cu.usbmodemXXXX
```

Pass the port explicitly each time. `make flash` rebuilds and checks the image.
Look for `Offline ready. Radios off`. Exit with Ctrl+].
If the application prevents connection, disconnect USB, hold BOOT while
reconnecting USB, then release BOOT. Recheck the port and chip. Flash the
last known good build with the same layout, then reconnect without BOOT.
A full flash rewrites OTA selection. Do not erase storage or use this
procedure on provisioned hardware with pending work.

## Offline scoring core

After `make test`, rerun the coordinator test with `firmware/build/host/offline_test`.
The coordinator test does not link LVGL. The event loop posts commands
in order and drains them before rendering. A full queue rejects the new
command. The caller must handle rejection. The injected millisecond clock
timestamps accepted changes without imposing a scoring delay.

## Mac simulator

The shortcuts below apply to the native simulator. For QEMU, see
[interactive C6 controls](#interactive-c6-prototype).

Run `make sim` after [host setup](#native-tests-and-simulator).

Click Offline or press Return (KEY) to start. Tap Home or Away to add
one. Tap the team’s −1 button to subtract one. Scores range from 0 to 99.
At zero the minus button is disabled. At 99 the card shows MAX and ignores
taps. Return reverses one successful +1 or −1, even after a blocked attempt
at a limit. Enabled controls change shade on press. The score changes on
release. Stay inside the original control and within 24 px of the starting
point on each axis. Exceeding either boundary cancels the tap even if you
return. Swipes have no action. The lock leaves only Unlock active.

| Key | Action |
| --- | --- |
| H / A | Add to Home / Away |
| J / S | Subtract from Home / Away |
| Return | Undo the last successful score change once |
| L | Lock or unlock |
| R / X | Request reset / exit |
| Escape / Y | Cancel / confirm the open dialog |
| W | Simulate Wi-Fi becoming available without leaving Offline |

Keys 1, 2 and 3 simulate USB only, unknown power and a 72% battery.
Space pauses or resumes the LVGL clock. Period advances it by 100 ms
while paused. Input and redraws stay active. Close the window to quit.

The SDL adapter sends pointer coordinates and logical buttons to the
shared view. It copies partial RGB565 updates from one 480 × 32 strip
to a host texture. The hidden SDL test uses the dummy video driver
and checks totals and partial redraws for 100 alternating taps.
Host memory use cannot validate the C6 budget.

CMake downloads the checksum-pinned LVGL font converter into the build
directory. It rasterizes just digits 0–9 from the LVGL submodule’s
Montserrat Bold at 130 px and 4 bits per pixel.
See the [font license](ui/Montserrat-OFL.txt).
The SDL test checks both cards for clipping and overlap from 0 to 99.
Native tests with the simulator disabled skip font generation.

GitHub Actions enables REMOTE14_SIM by default. When SDL2 is missing,
CMake builds the checksum-pinned SDL 2.32.10 source archive. Configure
with `-DREMOTE14_SIM=OFF` for the standalone native tests.

## USB memory measurements

Run `make build` to reproduce the CI size report. The linker accounts for
code in RAM, initialized data and BSS together in DIRAM. Its usable region
can be smaller than 512 KiB due to cache and system reservations. The
build checks that even the smaller region has room for static usage,
the 8,192-byte main stack and two dynamically allocated, 16-byte aligned
480 × 32 RGB565 strips (61,440 bytes total, internal byte-addressable
DMA memory). This is a necessary lower bound. FreeRTOS tasks, allocator
metadata, driver queues and DMA descriptors also need space. LVGL uses
the system heap instead of reserving a separate static pool.

The [USB measurements for #5](https://github.com/smith3v/remote14/issues/5#issuecomment-8213972126)
cover 14 completed cycles across three starts on diagnostic build
`719e10bcb723`. The last cycle stopped on `touch-report`. The operator
reported no contact and the cause remains unknown. Idle internal free
memory held at 385,040 bytes and the largest block at 352,256 bytes
after every completed cycle.

Use `make monitor PORT=...` to capture normal firmware memory logs.
Compare startup, display, active and idle samples in bytes. DMA is a
subset of internal memory. The strips and task stacks already reduce
free memory. Minimum heap sums per-region low points. Main stack
minimum unused is the lifetime high-water reading for the UI task.
Investigate declining idle free bytes, shrinking largest blocks,
allocation failures or stack exhaustion. Keep only sanitized readings.

Repeat with touchscreen setup (#10), TLS reconnects (#11) and OTA (#18), adding
stack samples for new workers and recording network conditions.
