.PHONY: build-selftest flash-selftest test-device test-selftest-qemu
.PHONY: help setup setup-device test test-sim sim build probe backup flash monitor clean verify-bundle flash-bundle setup-qemu test-qemu sim-qemu
.NOTPARALLEL:

help:
	@echo "make setup         Install host tools and LVGL"
	@echo "make test          Run native tests without SDL"
	@echo "make test-sim      Run the headless simulator scenario"
	@echo "make sim           Iterate on the UI natively on Mac"
	@echo "make setup-device  Install host tools and ESP-IDF for ESP32-C6"
	@echo "make setup-qemu    Set up device tools and optional Espressif QEMU"
	@echo "make test-qemu     Run the isolated ESP32-C6 Offline smoke test"
	@echo "make sim-qemu      Try the firmware on an emulated ESP32-C6"
	@echo "make build         Build and check the C6 image"
	@echo "make build TOUCH_TRACE=1  Build with CST9220 USB diagnostics"
	@echo "make build-selftest   Build the isolated C6 hardware test image"
	@echo "make flash-selftest PORT=...  Build and write the test image"
	@echo "make test-device PORT=...  Collect three USB power cycles"
	@echo "make test-selftest-qemu  Exercise the accelerated scenario without hardware"
	@echo "make probe   PORT=...  Identify the chip and flash"
	@echo "make backup  PORT=...  Read 16 MiB twice and save a verified flash copy"
	@echo "make flash   PORT=...  Build and flash the C6 image"
	@echo "make verify-bundle BUNDLE=...  Check an extracted CI bundle"
	@echo "make flash-bundle BUNDLE=... PORT=...  Verify and write without rebuilding"
	@echo "make monitor PORT=...  Open the serial monitor"
	@echo "make clean         Remove generated host, sim, C6 and QEMU builds"

setup:
	@bash firmware/scripts/tools.sh setup

setup-device: setup
	@bash firmware/scripts/tools.sh setup-device

setup-qemu: setup-device
	@bash firmware/scripts/tools.sh setup-qemu

flash-selftest test-device probe backup flash flash-bundle monitor: check-port

.PHONY: check-port check-bundle
verify-bundle flash-bundle: check-bundle
check-bundle:
	@test "$(origin BUNDLE)" = "command line" && test -n "$$BUNDLE" || { echo "Pass BUNDLE=path-to-extracted-directory on the make command line" >&2; exit 1; }

check-port:
	@test "$(origin PORT)" = "command line" && test -n "$$PORT" || { echo "Pass PORT=/dev/cu.usbmodemXXXX on the make command line" >&2; exit 1; }

build-selftest flash-selftest test-device test-selftest-qemu test test-sim test-qemu sim-qemu sim build probe backup flash monitor verify-bundle flash-bundle:
	@bash firmware/scripts/tools.sh $@

clean:
	rm -rf firmware/build/host firmware/build/sim firmware/build/c6 firmware/build/qemu firmware/build/qemu-ui firmware/build/selftest-c6 firmware/build/qemu-selftest
