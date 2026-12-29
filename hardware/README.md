# Remote14 hardware specification

[Implementation plan](../docs/plan.md) · [Display and input checks](https://github.com/smith3v/remote14/issues/5) · [Power checks](https://github.com/smith3v/remote14/issues/6)

The first prototype uses a battery-free Waveshare kit and a separately
ordered protected pouch cell. The electrical interface is documented.
**Fit, plug compatibility, polarity, charging and runtime remain unverified
on the purchased units.** Start development over USB-C with the cell disconnected.

## Target board

[Waveshare ESP32-C6-Touch-AMOLED-2.16-EN](https://www.amazon.nl/dp/B0GV4GJBS4)
is the expected battery-free version (ASIN B0GV4GJBS4). Confirm the label,
PCB revision and detected chip before flashing. Stop on a mismatch.

| Component | Manufacturer specification | Relevance to Remote14 |
| --- | --- | --- |
| MCU | ESP32-C6, one 160 MHz RISC-V application core | ESP-IDF target `esp32c6` |
| Memory | 512 KiB HP SRAM, 16 KiB LP SRAM, no PSRAM, 16 MB NOR flash | Budget display buffers separately from OTA slots, settings and the journal |
| Display | 2.16-inch 480 × 480 AMOLED, CO5300 over QSPI | Check rotation and clipping on the square display |
| Touch | CST9220, I²C with interrupt and reset | Verify coordinates against the selected display rotation |
| Controls | KEY user button, PWR and BOOT | Keep boot and recovery available. Validate PWR behavior before assigning gestures |
| Power | AXP2101, USB-C and two-pin MX1.25 for a 3.7 V cell | Read power status and confirm the charge configuration |
| Radio | 2.4 GHz Wi-Fi 6, Bluetooth LE 5 | Use 2.4 GHz for hotspots. BLE is outside v1 |
| Other peripherals | RTC, six-axis IMU, microSD slot, dual microphones and audio codec | No SD card or microphone required for scoring |

Use the [manufacturer's pin map](https://docs.waveshare.com/ESP32-C6-Touch-AMOLED-2.16)
and [schematic](https://files.waveshare.com/wiki/ESP32-C6-Touch-AMOLED-2.16/ESP32-C6-Touch-AMOLED-2.16-Schematic.pdf)
for the actual PCB revision. Touch, power management and other peripherals
share I²C on GPIO7 (SCL) and GPIO8 (SDA). Touch uses GPIO5 for interrupt
and GPIO11 for reset. The display uses GPIO15 for CS, GPIO0 for clock
and GPIO1–4 for D0–D3. Check the PMIC display power sequence and KEY
wiring against the received revision. Keep pin assignments, shared bus
ownership and recovery controls in the board support layer.

The [C6 reference implementation](https://github.com/waveshareteam/ESP32-C6-Touch-AMOLED-2.16/tree/955fffd9c1c352094706761b416807d871d6a7ba/examples/arduino/libraries/board_config/src)
calls the display and touch drivers SH8601 and CST9217. For the advertised
CO5300 and CST9220 we use its board-specific QSPI commands and I²C report
layout directly with ESP-IDF 5.4.2. No floating board packages. Check these
assumptions against the received unit before considering it supported.

- Check AXP2101 at 0x34 (100 kHz) for ID 0x4a before any PMIC write.
  Configure SPI2 at 40 MHz and CS on GPIO15 before resetting the panel.
  Keep SD deselected on GPIO6.
- J4 LCD_RESET runs through R16 to ALDO3. Use the schematic table value
  of 3.0 V (0x94 bits 4–0 = 25). The example uses 3.3 V. Toggle 0x90
  bit 2 on, off and on with a 100 ms delay after each verified write.
  Preserve the other bits and compare the entire register after each
  write to 0x94 or 0x90. Abort on a bus error or mismatch. Leave
  charging, other rails and shutdown policy unchanged. No cell.
- Send CO5300 sleep out, wait 600 ms, configure RGB565 and the full
  window, send display on and wait 100 ms before starting touch.
  Brightness register 0x51 starts at 0x60. The panel is write-only here.
  Successful transmission alone cannot establish display operation.
- Touch at 0x5a is polled at 400 kHz on the shared bus. GPIO5 interrupt is unused.
  Check all corners, drag cancellation and axis direction. The first USB trace showed
  blank reports before the first touch, then byte 0 changing from 0x06 to
  0x00 on lift with count 1 and marker 0xab. Accept zero-contact reports
  with the same marker too. Malformed frames cancel taps.
- Key3 on GPIO10 is active low. Key2 drives PWRON and reaches GPIO18
  through T1, active high. Both use a provisional 30 ms debounce. KEY
  release enters Offline or undoes one change. PWR release within 800 ms
  requests touch lock or unlock. Leave GPIO9 BOOT available for recovery.

## Display memory

A 480 × 480 RGB565 frame costs 460,800 bytes (450 KiB). The HP SRAM
figure includes memory needed by the system and application. Use LVGL
partial rendering. Start with two 480 × 32 RGB565 strips (60 KiB total).
This estimate excludes alignment, DMA descriptors and any conversion
buffers. Verify the panel transfer format, buffer lifetime through DMA
completion and available contiguous heap on the board. Adjust strip size
or count using [#24](https://github.com/smith3v/remote14/issues/24).

## Selected battery

[HXJNLDC 103030 on Amazon.nl](https://www.amazon.nl/dp/B0CP26BLS2)
(ASIN B0CP26BLS2). These are seller claims from the product label and
dimension drawing. They are not bench results or guaranteed charging limits.

| Property | Listed value |
| --- | --- |
| Chemistry and arrangement | Rechargeable LiPo, one cell (1S), two leads, protection circuit |
| Nominal voltage and capacity | 3.7 V, 1000 mAh, 3.7 Wh |
| Full charge voltage | 4.2 V |
| Pack dimensions | 31 × 30 × 10 mm including the listed pack assembly |
| Connector | Seller describes a 1.25 mm pitch two-pin JST plug |
| Leads | Seller identifies red as positive and black as negative |

The C6 enclosure clearance is unverified. Account for the protection
circuit, insulation and wire exit. The listing also contains a
conflicting 230 mAh text entry. Its photo and 3.7 Wh rating support the
1000 mAh identification. Verify the received label and cell specifications.

## Before battery operation

1. Record the board SKU, PCB revision and cell marking. Check for damage,
   swelling and missing insulation. Stop if anything is suspect.
2. With power removed, compare the plug housing, keying and contact order
   with the board's **BAT** header. Equal pitch alone does not establish
   compatibility. Verify polarity against the PCB markings and schematic
   using a suitable meter without bridging contacts. Never rely on wire
   color alone. Do not force a plug or connect an uncertain pack.
3. Check clearance without compressing the pouch or pinching leads. Verify
   insulation between the cell and PCB. Check the supplied hardware and
   [C6 drawings](https://docs.waveshare.com/ESP32-C6-Touch-AMOLED-2.16/Resources-And-Documents)
   before assembly.
4. Confirm the cell's permitted charge current and voltage against the
   AXP2101 configuration before charging. A discharge rating is not a
   charging specification. Stay on USB with the cell disconnected if any
   compatibility question remains open.
5. Record battery startup, USB removal, charging indication and shutdown
   in issue #6. In [#17](https://github.com/smith3v/remote14/issues/17),
   measure Offline and Online runtime separately. Include firmware commit,
   brightness, sleep policy, network conditions, activity and elapsed time.
   Publish only anonymized results. Do not infer runtime from capacity alone.
