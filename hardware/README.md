# Remote14 hardware specification

[Implementation plan](../docs/plan.md) · [Display and input checks](https://github.com/smith3v/remote14/issues/5) · [Power checks](https://github.com/smith3v/remote14/issues/6)

The first prototype uses a battery-free Waveshare kit and a separately
ordered protected pouch cell. The electrical interface is documented.
**Fit, plug compatibility, polarity, charging and runtime remain unverified
on the purchased units.** Start development over USB-C with the cell disconnected.

## Target board

[Waveshare ESP32-S3-Touch-AMOLED-2.16-EN](https://www.amazon.nl/dp/B0HC6QDQDN)
is the expected battery-free variant (SKU 33970, ASIN B0HC6QDQDN). Check
the label on arrival. SKU 33969 is the battery bundle. The similarly named
ESP32-C6 is a different target.

| Component | Manufacturer specification | Relevance to Remote14 |
| --- | --- | --- |
| MCU | ESP32-S3R8, dual core, up to 240 MHz | Build for ESP32-S3 |
| Memory | 8 MB PSRAM, 16 MB NOR flash | Budget display buffers separately from OTA slots, settings and the journal |
| Display | 2.16-inch 480 × 480 AMOLED, CO5300 over QSPI | Check rotation and clipping on the square display |
| Touch | CST9220, I²C with interrupt and reset | Verify coordinates against the selected display rotation |
| Controls | GPIO18 user button, PWR and BOOT | Keep boot and recovery available. Validate PWR behavior before assigning gestures |
| Power | AXP2101, USB-C and two-pin MX1.25 for a 3.7 V cell | Read power status and confirm the charge configuration |
| Radio | 2.4 GHz Wi-Fi 802.11 b/g/n, Bluetooth LE 5 | Use 2.4 GHz for hotspots. BLE is outside v1 |
| Other peripherals | RTC, six-axis IMU, microSD slot, dual microphones and audio codec | No SD card or microphone required for scoring |

Use the [manufacturer's pin map](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-2.16)
and [schematic](https://files.waveshare.com/wiki/ESP32-S3-Touch-AMOLED-2.16/ESP32-S3-Touch-AMOLED-2.16-Schematic.pdf)
for the actual PCB revision. Touch, power management and other peripherals
share I²C. Keep bus ownership in the board support layer.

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

The [SpotPear discussion](https://spotpear.com/ESP32-S3-2.16-inch-AMOLED-Display-Capacitive-TouchScreen/forum-answer/14929.html)
suggests 103030 at 30 × 30 × 10 mm. This is a community reference, not a
Waveshare clearance drawing. Allow for the extra millimetre, wire exit,
protection circuit and insulating sheet. The listing also contains a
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
3. Check clearance without compressing the pouch or pinching leads. Install
   the PC insulating sheet between PCB and battery as shown in the
   [Waveshare assembly guide](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-2.16/Instructions-For-Use).
4. Confirm the cell's permitted charge current and voltage against the
   AXP2101 configuration before charging. A discharge rating is not a
   charging specification. Stay on USB with the cell disconnected if any
   compatibility question remains open.
5. Record battery startup, USB removal, charging indication and shutdown
   in issue #6. In [#17](https://github.com/smith3v/remote14/issues/17),
   measure Local and connected runtime separately. Include firmware commit,
   brightness, sleep policy, network conditions, activity and elapsed time.
   Publish only anonymized results. Do not infer runtime from capacity alone.
