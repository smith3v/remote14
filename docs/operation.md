# Operation and firmware

[Remote14](../README.md) · [Connectivity](connectivity.md) · [Recovery](synchronization.md)

## At the court

Show **Local**, **Dash14** and **Settings** on startup. If an interrupted
Dash14 session exists, first offer to resume it with its match identity,
last known score and pending count. Keep the queue if recovery is deferred.
Never attach it to a new match or mix it with Local.

### Local counter

Always show **LOCAL**, **Home** and **Away** in text. Start a new counter
at 0–0. Each team has increment and decrement controls with a floor of zero.
Ask before clearing both scores. There are no sets, winners, team setup,
match history or later server uploads. Joining Wi-Fi changes nothing.
A future linked board could mirror both totals and submit button presses.
Leaving a counter must make clear that its totals will be discarded.

Local undo corrects only the most recent increment, once. A successful
manual correction, confirmed reset or exit clears eligibility. Locking,
canceling a dialog and attempts to go below zero preserve it.

### Dash14 match

1. Plan the match in Telegram. Select Dash14, connect to the configured
   instance and preview the current teams, set and score. If no match exists,
   direct the operator to the bot. Pairing alone grants no control.
2. Choose **Take control**. Enable scoring only after the server confirms the
   claim and supplies a baseline. Show the device name in Telegram.
3. Follow Dash14's current match phases. Start a planned game, add or correct
   a point, confirm a set finish when eligible, start the next set, and
   confirm match finish. Confirm side changes. Preserve logical team identity
   across display swaps. Map Away to Dash14's guest team at the API boundary.
4. To return to Telegram, drain pending events and release control. Wait for
   confirmation. If the device is unavailable, the owner can explicitly
   disconnect it from the bot. See [handover](synchronization.md#handover).

### Display and controls to prototype

Use two large score targets on the 480 × 480 display. Keep the mode, battery,
Wi-Fi, server sync and BLE status distinct. Show set number and sets won in
Dash14 mode. Use text as well as color for failures. A linked board can be
current even while the stream is behind.

| Input | Proposed result |
| --- | --- |
| Tap a team's score | Add one point to that team |
| Swipe down within a team | Subtract one point, without also firing a tap |
| User button (KEY) | Undo the last eligible point in the current set |
| Swipe up | Open actions appropriate to the current mode |
| Short power press | Lock or unlock touch input, subject to hardware testing |

Represent undo as a correction. Never erase a confirmed event. Disable undo
when the target is ambiguous. Verify button behavior, accidental touches,
screen dimming and readability in a gym before finalizing gestures.

## Firmware boundaries

Target ESP-IDF, C++ and LVGL. Keep one coordinator responsible for score
transitions. Serialize touch, debounced buttons, board events and server
responses through its input queue. A view renders immutable state. The board
support layer owns display, touch, buttons and AXP2101 battery reporting.
Network workers handle setup, HTTPS and retries. A separate BLE adapter
exchanges events and snapshots. No network round trip may block UI input.

Keep secrets in encrypted storage, separate from the durable event journal.
Leave microphones disabled. Audio feedback is optional. Validate USB operation,
battery polarity, insulation and charging on the actual board before field use.
Record hardware revision, power source, brightness and radio activity with any
runtime measurement. No battery life or latency has been measured yet.

## Delivery sequence and checks

Use the [implementation plan](plan.md) for scope, issue dependencies and
milestone exit criteria. See the [hardware specification](../hardware/README.md)
for the selected board, battery and checks before battery operation.
