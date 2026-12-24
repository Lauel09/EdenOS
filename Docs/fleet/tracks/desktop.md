# Track: Refine the desktop

Branch `track/desktop`. Rules: `AGENTS.md`, section "Tracks". Details and exit checks of each ticket: `Docs/fleet/HARD-BLOCKERS.md`.

Goal: the desktop feels finished to someone who uses it every day. Take the first ticket that is not done.

| # | Ticket | What the user sees | Status |
|---|---|---|---|
| 1 | `P1-LIVE-72` (with `P1-LIVE-61`, `P2-LIVE-41`) | Small windows squash, letters look bitten, clicks land in the wrong place | OPEN |
| 2 | `P1-LIVE-60` | Switching to Classic crashes open apps | OPEN |
| 3 | `P2-LIVE-73` | The wrong title bar button lights up | OPEN |
| 4 | `P2-LIVE-69` | Window titles and some labels are cut off | OPEN |
| 5 | `P2-LIVE-76` | Opening a running app starts a second copy | OPEN |
| 6 | `P2-LIVE-62` | Closed or crashed apps stay as zombies | OPEN |
| 7 | `P2-LIVE-74` | Minimized windows show a grey icon and the name "Window" | OPEN |
| 8 | `P2-LIVE-75` | `Zoom` and `Bring All to Front` do nothing | OPEN |
| 9 | `P1-LIVE-67` | Dragging a window flickers and leaves remains | OPEN |
| 10 | `P2-LIVE-78` | Locking the screen lags | OPEN |
| 11 | `P2-LIVE-63` | 5-10% CPU while idle, too much memory per `Atlas` | OPEN |
| 12 | `P2-LIVE-77` | `Atlas` columns cannot be resized | OPEN |

`P1-LIVE-79` (tests that do what the user does) applies to every ticket above.

## Log

One entry per ticket: commit, log of the test failing before the fix, log of it passing after, review result, user result.
