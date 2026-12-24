# Track: Refine the desktop

Branch `track/desktop`. Rules: `AGENTS.md`, section "Tracks". Tickets with a `P` number are described in `Docs/fleet/HARD-BLOCKERS.md`.

Fixes the window, title bar, Dock and menu defects found in the desktop check of 2026-12-24.

## Current defects
- Windows can be resized below the minimum size of their application. The content is then scaled, text is damaged and clicks land on the wrong control.
- Switching the theme family to Classic crashes open applications.
- Title bar buttons, minimized windows, window titles and two `Window` menu commands do not behave correctly.
- Dragging leaves visible remains, applications can start twice, and exited applications remain as zombie processes.

## Work items
| # | Ticket | Problem | Required work | Status |
|---|---|---|---|---|
| 1 | `P1-LIVE-72`, `P1-LIVE-61`, `P2-LIVE-41` | Small windows are scaled and clicks are offset | Send minimum and maximum sizes from AppKit to the window server and enforce them there | READY FOR REVIEW |
| 2 | `P1-LIVE-60` | Changing to Classic crashes `Atlas` and `System Settings` | Find and fix the memory error during the appearance change | OPEN |
| 3 | `P2-LIVE-73` | The wrong title bar button is highlighted | Track the pointer for each button | READY FOR REVIEW |
| 4 | `P2-LIVE-69` | Window titles and labels are cut off | Make measured and drawn text widths equal | OPEN |
| 5 | `P2-LIVE-76` | Opening a running application starts a second copy | Activate the running instance | OPEN |
| 6 | `P2-LIVE-62` | Exited applications remain as zombies | Reap every child process of the Dock | OPEN |
| 7 | `P2-LIVE-74` | Minimized windows show a generic icon and the name "Window" | Pass the title and application icon to the Dock | OPEN |
| 8 | `P2-LIVE-75` | `Zoom` and `Bring All to Front` have no effect | Send menu commands to the active application as actions | OPEN |
| 9 | `P1-LIVE-67` | Dragging a window flickers and leaves remains | Correct the damage regions and meet the frame time limits | OPEN |
| 10 | `P2-LIVE-78` | Locking the screen is slow | Measure in a windowed run, then remove the delay | OPEN |
| 11 | `P2-LIVE-63` | 5-10% CPU use while idle and high memory use per window | Measure for 10 minutes, then fix the largest causes | OPEN |
| 12 | `P2-LIVE-77` | `Atlas` list columns cannot be resized | Add resizing, fit on double-click and saved widths | OPEN |

## Out of scope
- Restructuring of the window server (separate pull request)
- GPU rendering

## Acceptance criteria
- Every ticket has a test that fails before the fix and passes after it.
- `HB-GUI-interact-gate.sh --arch arm64` passes at 1x and 2x with `main` merged in.
- The desktop check is repeated without these defects.

## Dependencies
None.

## Log
One entry for each ticket: commit, test log before the change, test log after it, review result, manual check.
- `P1-LIVE-72` (+ reopens `P1-LIVE-61`, `P2-LIVE-41`): commit `44d499b35` on `track/desktop` (slot #7); before `../build/evidence/p1-live-72-minmax-before-arm64.log` (host 13/13 PASS, unmodified arm64 `FAILS=5` + real-pointer FAIL); after `../build/evidence/p1-live-72-minmax-after-arm64.log` (host + arm64 `DIFF-ORACLE 13/13`, real-pointer `System Settings` drag clamped to `780x540`, drawn Zoom button click zooms to `1280x774` and second click restores `(210,84,780,540)`, `FAILS=0`, 0 panics/SIGSEGV/corpses); review: READY FOR REVIEW; manual check: pending.
- `P2-LIVE-73`: uncommitted on `track/desktop` (slot #7); before `../build/evidence/p2-live-73-button-hover-before-arm64.log` (host 7/7 PASS, unmodified arm64 `FAILS=3` + all 5 real-pointer hover/press checks FAIL); after `../build/evidence/p2-live-73-button-hover-after-arm64.log` (host + arm64 `DIFF-ORACLE 7/7`, real-pointer `System Settings` hover/press reads `close=1`, `zoom=3`, `minimize=2`, `press_zoom=3/3`, `release_outside=0/0`, `FAILS=0`, 0 panics/corpses; `P1-LIVE-72` regression gate `13/13` PASS; `verify-bin` arm64+amd64 PASS 0 leaks/0 AVX; `HB-GUI-interact-gate.sh --arch arm64 --build-only` PASS); review: READY FOR REVIEW; manual check: pending.
