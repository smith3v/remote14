# Implementation plan

This document defines the scope and exit criteria for Remote14 v1.0.
Issues track execution. The [operator flows](operation.md),
[network setup](connectivity.md) and [recovery design](synchronization.md)
explain the behavior. A milestone is complete when its checks have evidence.

## 1. Standalone handheld (v0.1–v0.2)

[Tracking epic #1](https://github.com/smith3v/remote14/issues/1)

### v0.1 · Hardware and build

1. [#4](https://github.com/smith3v/remote14/issues/4) Pin ESP-IDF, build for ESP32-S3 and run host tests on a Mac
   and in CI. Reserve flash space for two OTA images, settings and a journal.
2. [#5](https://github.com/smith3v/remote14/issues/5) Bring up LVGL over USB. Check display rotation, touch mapping,
   debounce, wake and recovery buttons on the [target board](../hardware/README.md).
3. [#6](https://github.com/smith3v/remote14/issues/6) Check the separate cell against the hardware specification
   before connecting it. Verify battery status, unplugging and power cycling.

**Done when** a clean checkout builds, host tests run and the actual device
passes input, display and power checks. Start the scoring core in parallel
with hardware bring-up.

### v0.2 · Local counter

1. [#7](https://github.com/smith3v/remote14/issues/7) Implement an I/O-independent counter with ordered actions,
   independent totals, a zero floor and confirmed reset.
2. [#8](https://github.com/smith3v/remote14/issues/8) Offer Local, Dash14 and Settings. Make Local usable immediately
   from a clean boot. Show LOCAL, Home and Away. Provide correction, lock
   and an exit warning. Keep unavailable actions visibly disabled.

**Done when** a new counter starts at 0–0 without provisioning. Each gesture
changes one intended total once. Canceling reset preserves both totals.
Local has no match history, set logic or upload path, even after Wi-Fi returns.

## 2. Connectivity and registration (v0.3–v0.4)

[Tracking epic #2](https://github.com/smith3v/remote14/issues/2)

### v0.3 · Wi-Fi

1. [#9](https://github.com/smith3v/remote14/issues/9) Manage prioritized saved profiles and RAM-only **Use once**
   credentials. Support known open networks by explicit approval.
2. [#10](https://github.com/smith3v/remote14/issues/10) Offer a temporary protected setup network, QR code and
   local web page. Accept a manually entered hotspot that is still off.
3. [#11](https://github.com/smith3v/remote14/issues/11) Check the configured service over HTTPS. Skip captive
   portals, bound retries and keep a healthy link during play.

**Done when** the same phone can configure the device and then provide
a hotspot. Rehearse venue login failure and fallback without blocking input.
Reboot and verify temporary credentials are gone. Use a test endpoint
until the server contract is available.

### v0.4 · Device pairing

[#12](https://github.com/smith3v/remote14/issues/12) Configure the server URL and device name without rebuilding.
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
   match. Preserve team identity across side changes and confirm set
   and match transitions.

**Done when** Telegram shows the active remote and confirmed score. Old bot
buttons and Mini App actions cannot mutate the match. Explicit disconnect
restores the owner's controls. Missing heartbeats alone never release them.

### v0.6 · Recovery before live use

1. [#15](https://github.com/smith3v/remote14/issues/15) Persist accepted actions and stable request identities before
   showing success. Offer interrupted-session recovery before the main menu.
2. [#16](https://github.com/smith3v/remote14/issues/16) Replay in order against the original session. Align receipt
   handling and conflicts with [Dash14 #72](https://github.com/smith3v/dash14/issues/72).

**Done when** a power cut after a lost response produces one recorded point
on retry. Five pending actions from 15–12 converge to 18–14 in the documented
rehearsal. Repeat with takeover midway. Stop on lost authority and retain
the unresolved suffix. Dash14 offline stays distinct from Local.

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

**Done when** a fresh device can run Local and complete a Dash14 game
using the guide, without a development environment or external scoreboard.

## Deferred decisions

Keep Score14 integration in the [design discussion](https://github.com/smith3v/score14/pull/4).
The BLE protocol, milestone numbers and delivery dates remain open. No v1
task requires a board, phone relay or iOS app. Voice assistants and other
applications belong in separate firmware. Revisit this plan if scope changes.
