# Scoring and recovery

[Remote14](../README.md) · [Operation](operation.md) · [Connectivity](connectivity.md)

## Three distinct responsibilities

Dash14 owns match rules, confirmed history and control handover. Remote14
orders inputs and renders the scores and permitted actions returned by the
server. A future linked Score14 board will mirror the coordinator's
snapshot and report physical presses.

## Follow one point

```mermaid
sequenceDiagram
    participant R as Remote14
    participant D as Dash14
    R->>R: Save event E and show a spinner on the tapped control
    R->>D: Submit E at revision 148
    D->>D: Commit E as revision 149
    D--xR: Response lost
    R->>D: Retry E with the same payload
    D-->>R: Original receipt for 149
    R->>D: Verify the current session and revision
    R->>R: Render the confirmed state and permitted controls
```

The connected-match firmware keeps one outstanding request in encrypted
NVS and accepts another score input after the previous server response.
A failed storage write stops submission. The display keeps the last
confirmed score while a request is pending. Dash14 supplies the next
allowed actions and each team's correction eligibility. Offline mode
updates only its own counter.

## Losing connectivity

**Wi-Fi or server outage.** Remain in Online mode. Keep the last confirmed
teams and score visible, with a connection status and any saved request.
Retry an unanswered action with the same event ID and payload. Use a fresh
GET after recovering a receipt, because an old receipt can survive handover.

**Power loss.** Reopen Online to preview the current match and retry a
saved request. The record is bound to the original pairing and contains the
original request. Dash14 conflicts, rejected actions and lost control pause
the saved request across restarts. Check the match in Telegram before
explicitly clearing a paused request from Online. Resolve the saved request
before changing the pairing. A future journal will retain the confirmed baseline
across a restart and support ordered replay of multiple queued actions.

**BLE loss.** Remote14 continues. The board keeps its last score, marks it
stale and blocks linked input. Switching BLE off explicitly enables independent
scoring from the visible totals. On return, compare before overwriting manual
changes. Offer the remote score, an explicit correction to the board's totals
where permitted, or cancellation. Never infer rallies from a difference.

## Handover

The owner is a Dash14 admin. The controller is Telegram or one claimed
device. While claimed, Telegram remains read-only for match actions even
after missed heartbeats. The connected screen sends a heartbeat every 15 seconds. Dash14 reports
a stale link after 45 seconds. Silence never releases control.

A confirmed bot disconnect returns control to the same owner. An authorized
takeover can also change the owner. Both invalidate the previous session.
On discovering a lost session, stop submitting and accepting linked match
actions, show lost control and retain the last visible score. A future linked board
will mark its own display stale.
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
