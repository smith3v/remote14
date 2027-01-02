# Implementation plan

This document defines the scope and exit criteria for Remote14 v1.0.
Issues track execution. The [operator flows](operation.md),
[network setup](connectivity.md) and [recovery design](synchronization.md)
explain the behavior. A milestone is complete when its checks have evidence.

## 1. Standalone handheld (v0.1–v0.2)

[Tracking epic #1](https://github.com/smith3v/remote14/issues/1) · [Hardware and battery checks](../hardware/README.md)

**First deliverable:** a flashable ESP32-C6 build of the Offline counter before
the board arrives. Use the same scoring core and LVGL screens on the Mac
and on the device. Only the adapters change. Keep test images and the board
artifact clearly separated.

### v0.1 · Before the board arrives

1. [#4](https://github.com/smith3v/remote14/issues/4) Pin ESP-IDF, the RISC-V toolchain for `esp32c6` and LVGL. Document Apple
   Silicon setup. Build a minimal target from a clean checkout and run native
   tests in CI. Reserve flash for two OTA images, settings and a journal.
2. Start [#7](https://github.com/smith3v/remote14/issues/7) and [#21](https://github.com/smith3v/remote14/issues/21) in parallel. Exercise the C++ coordinator
   on the host without ESP-IDF or a display. Run LVGL in a 480 × 480 SDL
   window with mouse, keyboard, simulated time and fake power readings.
   Begin integrating the real board adapters for [#23](https://github.com/smith3v/remote14/issues/23) in parallel.
3. [#8](https://github.com/smith3v/remote14/issues/8) Connect the shared screens to the coordinator. Show Offline,
   Online and Settings with unavailable actions visibly disabled. From a
   fresh start, select Offline without setup. Show OFFLINE, Home and Away at
   0–0. Exercise independent scoring within 0–99, correction, one-step
   undo of additions and subtractions, rapid input, lock, exit warning
   and reset cancellation. A tap acts once on release. Swipes do nothing. Offline never
   creates sets, match history or pending uploads.
4. [#24](https://github.com/smith3v/remote14/issues/24) Start the SRAM budget after #4. Use partial rendering without
   PSRAM, record static memory use and integrate heap and stack diagnostics
   into #23. Defer runtime measurements to #5.
5. [#23](https://github.com/smith3v/remote14/issues/23) Cross-compile the actual Waveshare target with CO5300,
   CST9220, GPIO and AXP2101 adapters. Support USB-only startup with no
   cell, SD card, Wi-Fi or pairing. Show unavailable battery data honestly.

**Optional emulator test** [#22](https://github.com/smith3v/remote14/issues/22) Use the
[separate QEMU project](../firmware/README.md#optional-esp32-c6-smoke-test)
for C6 startup and Offline scoring with synthetic input. Use the optional
[interactive prototype](../firmware/README.md#interactive-c6-prototype)
from [#35](https://github.com/smith3v/remote14/issues/35) to try the same
guest UI with a mouse and keyboard. Keep the emulator
independent of CI, release packaging and the physical USB checks.

**Done when** host tests and simulator scenarios pass and CI produces a
board-specific bundle from the same commit. Include all required images,
generated flash arguments, checksums and instructions for flashing,
serial monitoring and recovery. Keep binaries out of Git. Include the memory report. Mark the candidate **hardware unverified**.

| Environment | Evidence it provides | Limits |
| --- | --- | --- |
| Native C++ tests | State transitions and deterministic failure cases | No rendering or device timing |
| [LVGL with SDL](https://github.com/lvgl/lvgl/blob/master/docs/src/integration/pc/macos.mdx) | Shared UI, hit targets, navigation and gesture handling | Pointer input approximates touch |
| [Espressif QEMU](https://github.com/espressif/esp-toolchain-docs/blob/main/qemu/README.md) (optional) | ESP32-C6 startup, synthetic or interactive input and serial assertions | A different RISC-V machine cannot validate C6 firmware |
| ESP32-C6 cross-build | Target code links and fits the partition layout | Only hardware establishes actual operation |

### v0.2 · First session with the board, over USB-C

[#5](https://github.com/smith3v/remote14/issues/5) closed with manual
Offline scoring over USB-C and a [partial memory run](https://github.com/smith3v/remote14/issues/5#issuecomment-8213972126).
The owner accepted the remaining verification gaps. The diagnostic source
is archived at [719e10b](https://github.com/smith3v/remote14/tree/719e10bcb723/firmware/selftest).

Repeat memory measurements during setup, HTTPS reconnects and OTA as
those features land.

### Independent battery check · When the cell arrives

[#6](https://github.com/smith3v/remote14/issues/6) After a successful USB baseline, follow the hardware checklist
before connecting or charging the cell. Verify battery readings, USB removal,
shutdown and restart on battery. Record actual results separately from
seller claims. If compatibility is uncertain, continue on USB.

This check gates [#17](https://github.com/smith3v/remote14/issues/17) and field readiness. It does not block v0.1,
v0.2, provisioning, pairing, staged match control or recovery development.

## 2. Connectivity and registration (v0.3–v0.4)

[Tracking epic #2](https://github.com/smith3v/remote14/issues/2)

### v0.3 · Wi-Fi

Start profile and failover policy tests on the Mac with fake scan results,
clock, storage and API responses once their dependencies are ready. Verify
actual Wi-Fi, encrypted storage and touchscreen setup on USB after #5. Keep the
initial Offline image independent of network initialization.

1. [#9](https://github.com/smith3v/remote14/issues/9) Show saved profiles in connection order
   (1 first, manual profiles last). Keep **Use once** credentials in RAM.
   Support known open networks by explicit approval. Use the
   ESP32-C6 HMAC provider with a separately provisioned KEY4 for encrypted
   profile storage. Never provision eFuses on boot.
2. [#10](https://github.com/smith3v/remote14/issues/10) Configure Wi-Fi entirely on the touchscreen. Show saved
   profiles first. Support scanned and manual networks, hidden SSIDs and a
   hotspot that is still starting. Show progress, retry and errors on screen.
3. [#11](https://github.com/smith3v/remote14/issues/11) After rendering Offline, start Auto in
   the background if any profile permits it. Recover from link loss using
   approved profiles. Check the configured service over
   HTTPS. Try another approved profile if the check fails, bound retries and
   keep a healthy link during play. Detect captive portals separately in
   [#52](https://github.com/smith3v/remote14/issues/52).

**Done when** a scorekeeper can configure Wi-Fi on the handheld alone.
Test fallback to a phone hotspot when Dash14 is unreachable and verify that
scoring input stays responsive.
Reboot and verify temporary credentials are gone. Use a test endpoint
until the server contract is available.

### v0.4 · Device pairing

[#12](https://github.com/smith3v/remote14/issues/12) Enter the server URL and device name on the touchscreen.
Pair through the admin's Telegram bot using [Dash14 #68](https://github.com/smith3v/dash14/issues/68).

**Done when** approval, expiry, revocation and re-pairing work. A network
change retains pairing. A server change cannot leak credentials or queued
events to another instance. Pairing alone never claims a game.

## 3. Match control and release (v0.5–v1.0)

[Tracking epic #3](https://github.com/smith3v/remote14/issues/3) · [Dash14 dependencies](https://github.com/smith3v/dash14/issues/66)

### v0.5 · Connected match in staging

1. [#13](https://github.com/smith3v/remote14/issues/13) Preview an existing match, claim exclusive control,
   maintain presence and release it. Coordinate with [Dash14 #69](https://github.com/smith3v/dash14/issues/69)
   and [#70](https://github.com/smith3v/dash14/issues/70). Planning stays in Telegram.
2. [#14](https://github.com/smith3v/remote14/issues/14) Exercise the [event API](https://github.com/smith3v/dash14/issues/71) through a complete staged
   match. Render Dash14's confirmed score, phase and allowed actions.
   Save one request before sending it and retry with the same payload.
   Preserve team identity across side changes and confirm set and match
   transitions.

**Done when** Telegram shows the active remote and confirmed score. Old bot
buttons and Mini App actions cannot mutate the match. Explicit disconnect
restores the owner's controls. Missing heartbeats alone never release them.

### v0.6 · Recovery before live use

1. [#15](https://github.com/smith3v/remote14/issues/15) Extend the single saved
   request to a durable journal with the confirmed baseline. Offer interrupted-session
   recovery before the main menu.
2. [#16](https://github.com/smith3v/remote14/issues/16) Replay in order against the original session. Align receipt
   handling and conflicts with [Dash14 #72](https://github.com/smith3v/dash14/issues/72).

**Done when** a power cut after a lost response produces one recorded point
on retry. Five pending actions from 15–12 converge to 18–14 in the documented
rehearsal once queued inputs are supported. Repeat with takeover midway.
Stop on lost authority and retain the unresolved suffix. Keep the confirmed
score visible during an interruption and show connection status separately.

### v0.7 · Operational readiness

- [#17](https://github.com/smith3v/remote14/issues/17) Measure battery life and expose actionable, redacted
  diagnostics for power, connectivity and pending updates.
- [#18](https://github.com/smith3v/remote14/issues/18) Verify update authenticity and compatibility. Block OTA
  during control or recovery. Document rollback and wired rescue.

**Done when** low battery and interrupted updates have been rehearsed
without losing settings or pending work. Report the measured conditions.

### v0.8 · Field validation

[#19](https://github.com/smith3v/remote14/issues/19) Rehearse the fallback procedure, then conduct real match trials
with a backup scorer. Compare confirmed totals and event history with the
official score. Record defects and release risks without personal data.

**Done when** trial evidence is available and release blockers are identified.

### v1.0 · Release

[#20](https://github.com/smith3v/remote14/issues/20) Review field results, resolve blockers and document residual
risks. Publish versioned firmware, verification steps, compatibility notes
and an operator guide.

**Done when** a fresh device can run Offline and complete an Online game on Dash14
using the guide, without a development environment or external scoreboard.

## Deferred decisions

Keep Score14 integration in the [design discussion](https://github.com/smith3v/score14/pull/4).
Start and confirm BLE pairing on the Remote14 touchscreen when Score14
integration begins. The BLE protocol and delivery dates remain open.
No v1 task requires a board, phone relay or iOS app. Voice assistants and other
applications belong in separate firmware. Revisit this plan if scope changes.
