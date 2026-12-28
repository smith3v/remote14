# Scoring and recovery

[Remote14](../README.md) · [Operation](operation.md) · [Connectivity](connectivity.md)

## Three distinct responsibilities

Dash14 stores confirmed match history and authorizes one controller at a
time. Remote14 orders local inputs and displays a provisional score while
it has pending work. Score14 displays the coordinator's latest snapshot and
reports physical presses. In Offline mode only the last two roles apply.

Keep three counters separate. A board sequence identifies a press in a BLE
session. A local revision orders display snapshots in that session. A server
revision orders committed game changes. They can diverge during an outage.

## Follow one point

```mermaid
sequenceDiagram
    participant B as Score14
    participant R as Remote14
    participant D as Dash14
    B->>R: Away +1, board session A, sequence 73
    R->>R: Validate and journal once
    R->>B: Acknowledge 73 and show 17–15
    R->>D: Submit event E at revision 148
    D->>D: Commit E as revision 149
    D--xR: Response lost
    R->>D: Retry E with the same payload
    D-->>R: Original receipt for 149
    R->>R: Retire E and retain later local inputs
```

A touchscreen action enters the same path without a board sequence. Offline
mode updates only the counter and optional board. No server event is created.

1. Serialize both inputs and validate the logical team and allowed action.
   Two distinct presses count twice, even if close together. A retransmitted
   press counts once. Keep the mapping from board session and sequence to
   the local action through reconnects.
2. In Online mode, durably record the action and deduplication identity before
   acknowledging it or showing success. If storage is full or fails, stop
   accepting actions, show the error and keep existing entries. Never drop
   the oldest unconfirmed point.
3. Refresh the display and send a full versioned snapshot to the linked board
   without waiting for HTTPS. A BLE acknowledgement means locally accepted.
   Server confirmation is a separate status.
4. Send one event at a time in capture order. Include game, control session,
   stable event ID, action, logical team where applicable, set, input source,
   capture time and expected revision. Assign the expected revision from
   the last confirmed baseline before first transmission and persist the
   request unchanged for retries. Timestamps never decide event order.
5. On success, advance the confirmed baseline and reapply only later pending
   actions to render the display. An old response cannot roll the screen back.
   On timeout retry the same ID. On conflict pause and reconcile.

## Losing connectivity

**Wi-Fi or server outage.** Remain in Online mode. Keep the teams and match
identity visible with a Disconnected indicator and pending count. A baseline of
15–12 followed by Home, Away, Home, Home, Away produces 18–14 locally.
The stream remains at 15–12 until replay. Preserve all five actions and
their capture times. A final total cannot reproduce the game log.

**Power loss.** Recover the game, instance, control session, last confirmed
baseline, event journal and any unresolved request. Rebuild the local view
once. Verify the session before replay. If an event may already have committed,
obtain its receipt before assuming a newer revision represents a conflict.
Never claim a replacement session just to flush a queue.

**BLE loss.** Remote14 continues. The board keeps its last score, marks it
stale and blocks linked input. Switching BLE off explicitly enables independent
scoring from the visible totals. On return, compare before overwriting manual
changes. Offer the remote score, an explicit correction to the board's totals
where permitted, or cancellation. Never infer rallies from a difference.

## Handover

The owner is a Dash14 admin. The controller is Telegram or one claimed
device. While claimed, Telegram remains read-only for match actions even
after missed heartbeats. Proposed timing is a heartbeat every 15 seconds
and a stale warning after 45 seconds. Silence never releases control.

A confirmed bot disconnect returns control to the same owner. An authorized
takeover can also change the owner. Both invalidate the previous session.
On discovering a lost session, stop submitting and accepting linked match
actions, mark the board stale, and show both scores and pending events.
Keep unresolved work for review. The current controller can issue explicit
corrections or accept the server state. Never merge by time or replay old
events under a new session.

## Integration checks

- Drop the response to a committed point, restart both peers and retry.
  Verify the game log, overlay, bot and both displays converge exactly once.
- Race a takeover against an in-flight event. The point either precedes the
  handover or is rejected. A later retry cannot change the new owner's score.
- Drop a BLE acknowledgement, retry the same press and deliver snapshots out
  of order. Expect one increment and no display rollback.
- Measure press-to-both-displays latency with healthy BLE, with Wi-Fi scanning
  and with Dash14 unreachable. The proposed healthy-link target is p95 below
  100 ms. Report actual results separately.

Before implementation, agree on queue capacity, clock uncertainty, permitted
phase transitions during outages, reconciliation UI and the versioned wire formats.
