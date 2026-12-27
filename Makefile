.PHONY: help setup setup-device test test-sim sim build probe flash monitor clean
.NOTPARALLEL:

help:
	@echo "make setup         Install host tools and LVGL"
	@echo "make test          Run native tests without SDL"
	@echo "make test-sim      Run the headless simulator scenario"
	@echo "make sim           Launch the Mac simulator"
	@echo "make setup-device  Install host tools and ESP-IDF for ESP32-C6"
	@echo "make build         Build and check the C6 image"
	@echo "make probe   PORT=...  Identify the chip and flash"
	@echo "make flash   PORT=...  Build and flash the C6 image"
	@echo "make monitor PORT=...  Open the serial monitor"
	@echo "make clean         Remove generated host, sim and C6 builds"

setup:
	@bash firmware/scripts/tools.sh setup

setup-device: setup
	@bash firmware/scripts/tools.sh setup-device

probe flash monitor: check-port

.PHONY: check-port
check-port:
	@test "$(origin PORT)" = "command line" && test -n "$$PORT" || { echo "Pass PORT=/dev/cu.usbmodemXXXX on the make command line" >&2; exit 1; }

test test-sim sim build probe flash monitor:
	@bash firmware/scripts/tools.sh $@

clean:
	rm -rf firmware/build/host firmware/build/sim firmware/build/c6
