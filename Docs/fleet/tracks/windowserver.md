# Track: Simplify the WindowServer

Branch `track/windowserver`. Rules: `AGENTS.md`, section "Tracks". Tickets with a `P` number are described in `Docs/fleet/HARD-BLOCKERS.md`.

Reduces the window server to one source for each piece of window state, without changing its appearance.

## Current defects
- `CoreServices/SkyLightServer` has about 18,000 lines. `SkyLightServer.c` has 5,037, `CARenderServerCore.c` has 3,932 and the header `CARenderServerCore.h` has 2,643.
- Window size, minimum size and title bar hover state are kept in both the server and AppKit, and the copies can differ. This caused `P1-LIVE-72` and `P2-LIVE-73`.
- Title bars are drawn by two paths: the server for some applications and AppKit for others.
- Speed changes in the drawing code altered the picture: the Dock, its tooltips and the Applications popup lost their rounded corners (`P2-LIVE-68`).

## Work items
| # | Ticket | Problem | Required work | Status |
|---|---|---|---|---|
| 1 | `WS-1` | No reference exists for a safe restructuring | Record reference images and event traces for move, resize, menus, Dock and lock at 1x and 2x | OPEN |
| 2 | `P2-LIVE-68` | Rounded corners are missing | Restore them and add a pixel check | OPEN |
| 3 | `WS-2` | Window geometry is stored in two places | Define one source and one update path for geometry, limits and state | OPEN |
| 4 | `WS-3` | Title bars have two drawing paths | Share one implementation for drawing and hit testing | OPEN |
| 5 | `WS-4` | `CARenderServerCore.h` contains implementation code | Move it to source files split by function: windows, input, compositing, menu bar | OPEN |
| 6 | `WS-5` | Unused and duplicate code | Remove it after the steps above | OPEN |

## Out of scope
- New visual features
- GPU rendering

## Acceptance criteria
- Reference images and event traces are identical before and after each step, except for listed fixes.
- `P1-LIVE-67-cpu-perf` shows no loss of speed.
- The full desktop gate passes at 1x and 2x.

## Dependencies
Starts after "Refine the desktop" is merged, because both change the same files.

## Log
One entry for each ticket: commit, test log before the change, test log after it, review result, manual check.
