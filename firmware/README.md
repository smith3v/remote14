# Firmware builds

The smoke image initializes LVGL and logs over USB Serial/JTAG. Expect a
blank panel. It does not start radios, microphones, scoring or storage.
**Hardware unverified.** See [#4](https://github.com/smith3v/remote14/issues/4)
and the [implementation plan](../docs/plan.md).

## Apple Silicon

Use a native arm64 terminal with Xcode Command Line Tools (`xcode-select --install`)
and Homebrew. Use paths without spaces for both checkouts. Start in a
fresh shell with no virtual environment active. Install Python once with
`brew install python@3.14` if missing. The C6 build was tested with 3.14.11.

Run this setup in each new build shell. It selects Python 3.14, excludes
user packages and makes pip refuse installs outside a virtual environment.

```sh
export PIP_REQUIRE_VIRTUALENV=true PYTHONNOUSERSITE=1
export IDF_TOOLS_PATH="$HOME/esp/remote14-tools"
export PATH="$(brew --prefix python@3.14)/libexec/bin:$IDF_TOOLS_PATH/build-tools/bin:$PATH"
python3 --version
```

Install the build tools once and clone the project. Leave the build-tools
environment unactivated so ESP-IDF can create its own environment.

```sh
python3 -m venv "$IDF_TOOLS_PATH/build-tools"
"$IDF_TOOLS_PATH/build-tools/bin/python" -m pip install cmake==3.31.6 ninja==1.13.2
git clone --recurse-submodules https://github.com/smith3v/remote14.git
cd remote14/firmware
```

For an existing checkout run `git submodule update --init` after switching
branches. Both builds use the LVGL v9.2.2 submodule at `7f07a129`.

### Native test

Run from `firmware/` with CMake 3.20 or newer. No ESP-IDF or SDL required.

```sh
cmake -S host -B build/host
cmake --build build/host --parallel
ctest --test-dir build/host --output-on-failure
```

The test creates a headless 480 × 480 RGB565 display and checks for an
active screen. It does not test rendering, input or device memory.

### ESP32-C6

Install [ESP-IDF](https://github.com/espressif/esp-idf/tree/v5.4.2)
v5.4.2 once. Its installer selects riscv32-esp-elf esp-14.2.0_20241119.
The installer creates an isolated Python environment under
`$IDF_TOOLS_PATH/python_env/` for the ESP-IDF dependencies.

```sh
mkdir -p ~/esp
git clone --recursive --branch v5.4.2 --depth 1 https://github.com/espressif/esp-idf.git ~/esp/esp-idf-v5.4.2
~/esp/esp-idf-v5.4.2/install.sh esp32c6
```

After the shell setup above, run these commands from `firmware/` in each
new build shell. Check that Python runs inside the ESP-IDF environment.

```sh
. ~/esp/esp-idf-v5.4.2/export.sh
python -c 'import sys; print(sys.executable); assert sys.prefix != sys.base_prefix and sys.version_info[:2] == (3, 14)'
python -m pip check
bash build-c6.sh
```

The script runs `idf.py -B build/c6 set-target esp32c6`, which regenerates
sdkconfig from defaults and clears the C6 build. Save local experiments
first. Keep any future emulator output in `build/qemu`. Pull requests and pushes
to main run the host tests on Ubuntu and the C6 script in
`espressif/idf:v5.4.2`. New runs supersede older runs on the same PR.

For a Mac check, open **Actions → Firmware → Run workflow** and leave
the workflow branch on `main`. Optionally enter a branch, tag or commit
in **ref** to test a different revision, even if it predates the workflow
change. The manual run skips the C6 build. For example, from the CLI run

```sh
gh workflow run firmware.yml --ref main -f ref=codex/local-ui
```

## Budgets

CI publishes `build/c6/size.txt` as **esp32c6-size**. Compare static RAM
and code in RAM with the 512 KiB HP SRAM ceiling. No PSRAM is available.
The report excludes runtime allocations such as stacks and DMA buffers.
See [#24](https://github.com/smith3v/remote14/issues/24) for device measurements.

The [16 MiB layout](partitions.csv) reserves the first 64 KiB for bootloader,
partition table, default NVS and OTA selection. Two equal 7 MiB slots allow
a replacement image while preserving the previous one. The final 1,984 KiB
hold 4 KiB of NVS keys, 60 KiB of settings and a 1,920 KiB raw journal.
The build checks the generated table and actual image length against both slots.

These are reservations only. Before storing credentials, protect the key
partition with flash encryption and initialize settings with
[encrypted NVS](https://docs.espressif.com/projects/esp-idf/en/v5.4.2/esp32c6/api-reference/storage/nvs_encryption.html).
The encrypted flags on keys and journal require flash encryption to take effect.
This build provisions no keys and burns no eFuses. Journal durability and
automatic OTA rollback still require implementation. Before changing offsets
or formats, verify both images can read settings and replay pending events
across upgrade and rollback.

## First USB flash and recovery

Use only a fresh development board. Follow the [hardware checks](../hardware/README.md)
and [#5](https://github.com/smith3v/remote14/issues/5). Leave the cell disconnected.
Confirm the board revision and USB data cable. Identify the new port with
`ls /dev/cu.usbmodem*`. Substitute it below and verify ESP32-C6 and 16 MB
before writing anything. Stop on mismatch.

```sh
PORT=/dev/cu.usbmodemXXXX
esptool.py --port "$PORT" flash_id
idf.py -B build/c6 -p "$PORT" flash monitor
```

Look for `LVGL initialized. Display and input unavailable.` Exit with Ctrl+].
If the application prevents connection, disconnect USB, hold BOOT while
reconnecting USB, then release BOOT. Recheck the port and chip. Flash the
last known good build with the same layout, then reconnect without BOOT.
A full flash rewrites OTA selection. Do not erase storage or use this
procedure on provisioned hardware with pending work.

## Local scoring core

After configuring the host build, run just the deterministic coordinator
tests with `cmake --build build/host --target local_test && build/host/local_test`.
This target neither builds nor links LVGL. The event loop posts commands
in order and drains them before rendering. A full queue rejects the new
command. The caller must handle rejection. The injected millisecond clock
timestamps accepted changes without imposing a scoring delay.

## Mac simulator

From `firmware/` in a native Apple Silicon shell run

```sh
brew install sdl2 node
cmake -S host -B build/sim -DREMOTE14_SIM=ON
cmake --build build/sim --parallel
ctest --test-dir build/sim --output-on-failure
build/sim/remote14_sim
```

Click Local or press Return (KEY) to start. Tap Home or Away to add
one. Swipe down at least 48 px inside a score or tap its minus control
to subtract one. Each score ranges from 0 to 99. At zero the minus
control is disabled. At 99 the card shows MAX and ignores taps but
still accepts downward swipes. Return reverses one successful +1 or −1,
even after a blocked attempt at a limit. Movement beyond 12 px cancels
a tap. These thresholds are provisional. The lock leaves only Unlock
active on the touchscreen.

| Key | Action |
| --- | --- |
| H / A | Add to Home / Away |
| J / S | Subtract from Home / Away |
| Return | Undo the last successful score change once |
| L | Lock or unlock |
| R / X | Request reset / exit |
| Escape / Y | Cancel / confirm the open dialog |
| W | Simulate Wi-Fi becoming available without leaving Local |

Keys 1, 2 and 3 simulate USB only, unknown power and a 72% battery.
Space pauses or resumes the LVGL clock. Period advances it by 100 ms
while paused. Input and redraws stay active. Close the window to quit.

The SDL adapter sends pointer coordinates and logical buttons to the
shared view. It copies partial RGB565 updates from one 480 × 32 strip
to a host texture. The hidden SDL test uses the dummy video driver
and checks partial redraws. Host memory use cannot validate the C6 budget.

The simulator needs Node.js (`brew install node` on macOS). CMake downloads
the checksum-pinned LVGL font converter into the build directory. It
rasterizes just digits 0–9 from the LVGL submodule’s Montserrat Bold
at 130 px and 4 bits per pixel. See the [font license](ui/Montserrat-OFL.txt).
The SDL test checks both cards for clipping and overlap from 0 to 99.
Native tests with the simulator disabled need no Node.js or converter.

GitHub Actions enables REMOTE14_SIM by default. When SDL2 is missing,
CMake builds the checksum-pinned SDL 2.32.10 source archive. Configure
with `-DREMOTE14_SIM=OFF` for the standalone native tests.
