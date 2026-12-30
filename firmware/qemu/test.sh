#!/usr/bin/env bash
# Called from firmware/ after activating the pinned IDF environment.
set -euo pipefail
tools=$1
emulator="$tools/qemu/bin/qemu-system-riscv32"
if [[ ! -x "$emulator" ]]; then
    echo "Run make setup-qemu first" >&2
    exit 1
fi
DYLD_LIBRARY_PATH="$tools/lib" "$emulator" --version | grep -F 'esp_develop_9.2.2_20261109'
DYLD_LIBRARY_PATH="$tools/lib" "$emulator" -machine help | grep -E '^esp32c6[[:space:]]'

out="$PWD/build/qemu"
mode=${2:-smoke}
if [[ "$mode" == interactive ]]; then out="$out-ui"; fi
if [[ "$mode" == selftest ]]; then out="$out-selftest"; fi
mkdir -p "$out"
# Share the device settings except for the UART console and relative CSV path.
sed -e 's/CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y/CONFIG_ESP_CONSOLE_UART_DEFAULT=y/' \
    -e 's|"partitions.csv"|"../partitions.csv"|' sdkconfig.defaults > "$out/defaults.new"
if ! cmp -s "$out/defaults.new" "$out/defaults"; then
    # IDF otherwise keeps old choices in the generated configuration.
    rm -f "$out/sdkconfig"
fi
mv "$out/defaults.new" "$out/defaults"
export IDF_COMPONENT_MANAGER=0
idf.py -C qemu -B "$out" -DIDF_TARGET=esp32c6 -DREMOTE14_MODE="$mode" -DSDKCONFIG="$out/sdkconfig" \
    -DSDKCONFIG_DEFAULTS="$out/defaults" build
(
    cd "$out"
    python -m esptool --chip esp32c6 merge_bin --fill-flash-size 16MB -o "$mode.bin" @flash_args
)
if [[ "$mode" == interactive ]]; then
    cmake -S host -B build/sim -DREMOTE14_SIM=ON
    cmake --build build/sim --target qemu_window --parallel
    python qemu/interactive.py "$tools" "$out" "$PWD/build/sim/qemu_window"
else
    python qemu/run.py "$tools" "$out" "$mode"
    if [[ "$mode" == selftest ]]; then
        python -I selftest/collect.py --emulated-log "$out/uart.log"
    fi
fi
