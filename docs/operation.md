# Operation and firmware

[Remote14](../README.md) · [Connectivity](connectivity.md) · [Recovery](synchronization.md)

## At the court

Show **Offline**, **Online** and **Settings** on startup. If an interrupted
Dash14 session exists, first offer to resume it with its match identity,
last known score and pending count. Keep the queue if recovery is deferred.
Never attach it to a new match or mix it with Offline.

### Settings

Auto starts in the background after Offline is ready if any saved network
allows it. **Off** stops Auto until reboot or manual restart. Settings
opens saved profiles first. **+ Add network** starts a scan, which also
starts on entry when no profiles exist. Choose a network, enter its password and
select **Remember** or **Use once**. Show the result on the touchscreen.
Keep setup accessible outside play. Connection loss never opens Settings.
Future BLE pairing will use the same screen for selection and confirmation.

### Offline counter

Always show **OFFLINE**, **Home** and **Away** in text. Start a new counter
at 0–0. Each team scores independently from 0 to 99. Disable subtraction
at 0 and addition at 99. The −1 button still works at 99.
Ask before clearing both scores. There are no sets, winners, team setup,
match history or later server uploads. Joining Wi-Fi changes nothing.
A future linked board could mirror both totals and submit button presses.
Leaving a counter must make clear that its totals will be discarded.

Offline Undo restores the previous score of the last team whose total
changed, once. It reverses either +1 or −1. A second Undo does nothing.
Locking, canceling a dialog and attempts to exceed either limit preserve
Undo. Confirming reset or exit clears it.

### Online match

Keep **ONLINE** and the last confirmed score visible during outages. Report
network status and any saved request separately. Dash14 owns the match
rules. Online controls and scores follow its latest confirmed response.

1. Plan the match in Telegram. Select Online, connect to the configured
   Dash14 instance and preview the current teams, set and score. If no match exists,
   direct the operator to the bot. Pairing alone grants no control.
2. Choose **Take control**. Enable scoring only after the server confirms the
   claim and supplies a baseline. Show the device name in Telegram.
3. Follow the actions supplied by Dash14 for the current phase. Confirm
   starting a match or set, finishing a set or match, and switching sides.
   Map Away to Dash14's guest team regardless of its position on screen.
4. The tapped control shows a spinner while the request is in flight.
   Dash14's receipt updates the score and available controls. An interrupted
   request can be retried from Online after reconnecting or restarting.
5. Choose **Release** to return control to Telegram when there is no
   outstanding request. If the device is unavailable, the owner can
   explicitly disconnect it from the bot. See [handover](synchronization.md#handover).

### Display and controls to prototype

Use two large score targets on the 480 × 480 display. Keep the mode, battery,
Wi-Fi, server sync and BLE status distinct. Show set number and sets won in
Online mode. Use text as well as color for failures. A linked board can be
current even while the stream is behind.

| Input | Proposed result |
| --- | --- |
| Tap a team's score | Add one point to that team |
| Tap a team's −1 button | Subtract one point from that team |
| User button (KEY) | Undo the latest Offline score change |
| Swipe in any direction | Cancel the tap without triggering an action |
| Short power press | Lock or unlock touch input, subject to hardware testing |

An enabled control changes shade on contact. Its action runs once on
release. Leaving the control or moving more than 24 pixels from the
starting point on either axis cancels the tap permanently for that contact.
Locked controls and score changes blocked by the 0–99 limits stay inactive.

Use the team’s −1 control to correct an Online score when Dash14 allows it. Verify button behavior, accidental touches,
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
