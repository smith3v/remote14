# Remote14

Remote14 is a dedicated handheld volleyball scoring remote for the
[Waveshare ESP32-C6-Touch-AMOLED-2.16](https://docs.waveshare.com/ESP32-C6-Touch-AMOLED-2.16).
Run `make help` for build commands or see the [firmware guide](firmware/README.md).
The handheld supports Offline scoring and 2.4 GHz Wi-Fi connections in
Settings. Saving profiles requires a provisioned device key. Online scoring is still unavailable.

## Choose a mode

- **Offline** starts a Home vs Away counter at 0–0. No account, phone, network
  or planned match is required. Offline scores stay local.
- **Online** controls an existing Dash14 match over Wi-Fi. Plan it in
  Telegram, then claim it on the remote. Telegram shows the confirmed score
  and lets the owner take control back.

Configure Wi-Fi directly in **Settings** on the touchscreen. Server configuration
and pairing are planned.

A future extension could connect either mode to a [Score14](https://github.com/smith3v/score14)
board. Start and confirm BLE pairing on the Remote14 screen. Board buttons
and the touchscreen would feed the same scoring logic. A phone can provide
a hotspot but is optional.

```mermaid
flowchart TD
    T["Telegram"] <-->|"Plan and hand over control"| D["Dash14"]
    D --> O["Stream overlay and game log"]
    R["Remote14"] <-->|"HTTPS over Wi-Fi"| D
    B["Score14"] -->|"BLE button events"| R
    R -->|"BLE score snapshots"| B
```

## Project guide

- [Choose a simulator on Mac](firmware/README.md#choose-a-simulator). Use `make sim`
  for quick layout changes and `make sim-qemu` to try the firmware on an emulated ESP32-C6.
- [Implementation plan](docs/plan.md) defines v1 scope, dependencies and exit criteria.
- [Hardware specification](hardware/README.md) records the board, battery and compatibility checks.
- [Repository guide](AGENTS.md) covers development and verification.

## Design guide

1. [Operation and firmware](docs/operation.md) covers controls, mode boundaries,
   hardware bring-up and firmware boundaries.
2. [Network setup](docs/connectivity.md) walks through home Wi-Fi, gym networks,
   phone hotspots and device registration.
3. [Scoring and recovery](docs/synchronization.md) follows a point from either
   device to [Dash14](https://github.com/smith3v/dash14) and explains what
   happens if a message, connection or device is lost.

The product decisions apply across repositories. API paths, BLE message
formats, gestures, timeouts and performance targets are proposals until
validated. Dash14 owns the HTTP contract. Score14 owns the BLE contract.
Voice assistants and other applications use separate firmware.
