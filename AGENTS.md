# Remote14 repository guide

Use English for documentation, diagrams, code comments, commit messages,
issues, pull requests and GitHub reviews. Prefer small, focused commits.

## Scope and sources

- Read the [implementation plan](docs/plan.md) and the relevant issue
  before changing scope. Update the plan and affected design documents
  together when a decision changes. Keep implementation status in issues.
- Preserve the dedicated scoring firmware. Offline must work on a fresh
  device without pairing, Wi-Fi, a phone or another board. Keep Score14
  integration deferred. Leave microphones disabled.
- Use [operation](docs/operation.md), [connectivity](docs/connectivity.md)
  and [recovery](docs/synchronization.md) for behavior. Treat proposed
  gestures, timings and API examples as provisional. Check Dash14's
  actual contract before implementing a client. Flag mismatches explicitly.

## Firmware and data

- Keep ESP-IDF firmware and host tests under `firmware/`. Isolate LVGL,
  board drivers, storage and networking from the scoring core. Use one
  coordinator to order inputs and publish read-only snapshots. Keep
  blocking work out of the UI and input callbacks.
- Preserve Home and Away identity when sides swap. Offline totals never
  enter the Dash14 journal. A disconnected match retains its instance,
  game, session, confirmed baseline and pending events.
- Persist an accepted Dash14 action before showing success. Retry the
  same request with the same ID. Stop replay on lost control. Never
  silently discard pending actions or move them to another session.
- Use encrypted storage for saved credentials. Keep temporary credentials
  in RAM, including driver settings. Validate HTTPS peers. Do not log or
  commit passwords, tokens, pairing codes, signing keys, private game data,
  personal screenshots or real device dumps. Use synthetic fixtures.
- Keep generated build products and firmware binaries out of Git. Publish
  release artifacts separately. Check image sizes, OTA slots, settings,
  journal compatibility and rollback when changing the flash layout.

## ESP32-C6 constraints

- Build the device image for `esp32c6` with the ESP-IDF RISC-V toolchain.
  Verify wiring against the [C6 hardware specification](hardware/README.md).
  Keep host, optional emulator and device artifacts separate.
- Assume no PSRAM. Use partial LVGL rendering and bounded queues. Account
  for DMA and network allocations. Avoid full-screen buffers. Report size
  changes and compare heap and stack headroom on device using
  [#24](https://github.com/smith3v/remote14/issues/24) when changing memory-intensive paths.
- Keep CI host tests, SDL scenarios and the C6 cross-build independent
  of QEMU. Never treat another chip's boot as C6 evidence.

## Verification

- Follow the pinned build and test commands once established in
  [#4](https://github.com/smith3v/remote14/issues/4). Until then, distinguish
  planned targets from runnable commands. For documentation changes, check
  links, scope and issue references.
- Test scoring on the host with deterministic inputs. Cover zero floor,
  independent totals, reset cancellation, duplicate actions, stale replies,
  failed journal writes, restart, replay order and takeover as applicable.
  Inject clock, storage and transport failures without production credentials.
- Verify display, touch, button debounce, sleep and power separately on
  the target board. Follow the [hardware checks](hardware/README.md)
  before connecting a battery. Keep hardware specifications there.
- Separate manufacturer limits, seller claims, design targets and measured
  results. For bench or field evidence record board revision, firmware
  commit, power source, workload, brightness and radio conditions.
- In the PR, link the issue, describe user-visible effects, report commands
  and results, and list unverified hardware or integration paths. A passing
  host test alone cannot establish device behavior.
