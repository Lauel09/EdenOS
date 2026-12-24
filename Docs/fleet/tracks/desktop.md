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
| 1 | `P1-LIVE-72`, `P1-LIVE-61`, `P2-LIVE-41` | Small windows are scaled and clicks are offset | Send minimum and maximum sizes from AppKit to the window server and enforce them there | PASSED USER CHECK |
| 2 | `P1-LIVE-60` | Changing to Classic crashes `Atlas` and `System Settings` | Find and fix the memory error during the appearance change | READY FOR REVIEW |
| 3 | `P2-LIVE-73` | The wrong title bar button is highlighted | Track the pointer for each button | PASSED USER CHECK |
| 4 | `P2-LIVE-69` | Window titles and labels are cut off | Make measured and drawn text widths equal | PASSED USER CHECK |
| 5 | `P2-LIVE-76` | Opening a running application starts a second copy | Activate the running instance | REOPENED, see `P1-LIVE-82` |
| 6 | `P2-LIVE-62` | Exited applications remain as zombies | Reap every child process of the Dock | READY FOR REVIEW |
| 7 | `P2-LIVE-74` | Minimized windows show a generic icon and the name "Window" | Pass the title and application icon to the Dock | READY FOR REVIEW |
| 8 | `P2-LIVE-75` | `Zoom` and `Bring All to Front` have no effect | Send menu commands to the active application as actions | READY FOR REVIEW |
| 9 | `P1-LIVE-67` | Dragging a window flickers and leaves remains | Correct the damage regions and meet the frame time limits | PASSED USER CHECK |
| 10 | `P2-LIVE-78` | Locking the screen is slow | Measure in a windowed run, then remove the delay | PASSED USER CHECK |
| 11 | `P2-LIVE-63` | 5-10% CPU use while idle and high memory use per window | Measure for 10 minutes, then fix the largest causes | OPEN |
| 12 | `P2-LIVE-77` | `Atlas` list columns cannot be resized | Add resizing, fit on double-click and saved widths | OPEN |
| 13 | `P2-LIVE-70` | Gradients at negative angles are drawn wrongly: the `General` emblem is slanted, and the avatar colours run in the wrong direction | In `Frameworks/AppKit/NSGradient.m`, add 360 to a negative angle remainder in `drawInRect:angle:`, and pass the before/after options of `drawFromPoint:toPoint:options:` as the extend flags. Compare pixels with macOS at 0, 30, -65, 295, -90, 270 and 135 degrees in square and non-square paths, and with each option. Cause confirmed on the macOS host: `../build/evidence/nsgradient-angle-1224/result.txt` | OPEN |
| 14 | `P1-LIVE-81` | Centred button and segment titles are blank | Keep the alignment of truncated text inside its rect | OPEN |
| 15 | `P1-LIVE-82` | A Dock click on a running application without a window does nothing | Send the reopen event; match applications by exact path | OPEN |
| 16 | `P1-LIVE-83` | The window jumps to the top-left of the screen during a resize | Change size and position in one request | OPEN |
| 17 | `P2-LIVE-84` | Window corners are black outside the rounded edge | Draw the desktop behind transparent corner pixels | OPEN |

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
- `P2-LIVE-73`: commit `1e49fb7d6` on `track/desktop` (slot #7); before `../build/evidence/p2-live-73-button-hover-before-arm64.log` (host 7/7 PASS, unmodified arm64 `FAILS=3` + all 5 real-pointer hover/press checks FAIL); after `../build/evidence/p2-live-73-button-hover-after-arm64.log` (host + arm64 `DIFF-ORACLE 7/7`, real-pointer `System Settings` hover/press reads `close=1`, `zoom=3`, `minimize=2`, `press_zoom=3/3`, `release_outside=0/0`, `FAILS=0`, 0 panics/corpses; `P1-LIVE-72` regression gate `13/13` PASS; `verify-bin` arm64+amd64 PASS 0 leaks/0 AVX; `HB-GUI-interact-gate.sh --arch arm64 --build-only` PASS); review: READY FOR REVIEW; manual check: pending.
- `P1-LIVE-60`: commit `3e1f93e92` on `track/desktop` (slot #7); root cause: `_edenAppearanceChangedCallback` ran `[NSWindow display]` directly on a background XPC dispatch worker thread concurrently with main-thread AppKit/Onyx2D rendering (fixed by coalescing and hopping to `dispatch_get_main_queue()` + guarding `_notifyEffectiveAppearanceChanged` with `[NSThread isMainThread]` and `sWindowsLock`); host `../build/evidence/p1-live-60-classic-host.log` (PASS, `FAILS=0`); before `../build/evidence/p1-live-60-classic-before-arm64.log` (real `System Settings` `SIGSEGV` + `.ips` on toggle 1/10 showing Thread 0 + Thread 3 concurrent `O2Context` draw); after `../build/evidence/p1-live-60-classic-after-arm64.log` (host + arm64 `DIFF-ORACLE 5/5`, real-pointer `System Settings` + `Atlas` Modern<->Classic x10 toggles 10/10 alive, `crash_reports=0`, `FAILS=0`, 0 panics/corpses; `verify-bin` arm64+amd64 PASS 0 leaks/0 AVX); review: READY FOR REVIEW; manual check: pending.
- `P2-LIVE-69`, `P2-LIVE-74`, `P2-LIVE-75`: commit `becd88e77` on `track/desktop` (slot #7); before `/Users/ariya/eden-os/tracks/desktop/build/evidence/p2-live-69-text-batch-before-arm64.log` (host 9/9 PASS; unmodified arm64 `FAILS=2` on `-69` boundingRect/tail-truncation + real-pointer `System Settings` FAIL on `-74` `name='Window' pid=0 icon_src=0` and `-75` `Window > Zoom` no-op); after `/Users/ariya/eden-os/tracks/desktop/build/evidence/p2-live-69-text-batch-after-arm64.log` (host + arm64 `DIFF-ORACLE 9/9` `FAILS=0`, real-pointer `System Settings` `Window > Zoom` zooms `(210,84,860,632)->(0,26,1280,774)` & unzooms cleanly, real-pointer minimize Dock tile shows `name='System Settings' pid=28 icon_src=4` & restores cleanly, 0 panics/SIGSEGV/corpses; `P1-LIVE-72` regression gate `/Users/ariya/eden-os/tracks/desktop/build/evidence/p1-live-72-minmax-regress-arm64.log` `13/13` PASS `titled=0`; `verify-bin` arm64 PASS 0 leaks/0 AVX on all 5 binaries; `verify-code` PASS 11/11); review: READY FOR REVIEW; manual check: pending.
- `P2-LIVE-76`, `P2-LIVE-62`, `P2-LIVE-78`: commit `e083365d8` on `track/desktop` (slot #7); host `/Users/ariya/eden-os/tracks/desktop/build/evidence/p2-live-76-batch/host-oracle.log` (5/5 PASS); before `/Users/ariya/eden-os/tracks/desktop/build/evidence/p2-live-76-batch/before-arm64.log` (`live_76_dock_single_instance: FAIL` duplicate PIDs `[41, 42]`; 2560x1600 lock latency `lock1_ms=97`, `lock2_ms=96`); after `/Users/ariya/eden-os/tracks/desktop/build/evidence/p2-live-76-batch/after-arm64.log` (`DIFF-ORACLE 5/5`, `FAILS=0`, 0 panics/SIGSEGV/corpses; `-76` Dock single-instance PASS `[41]`; `-62` 5 exits + 5 crashes via Dock PASS `dock_zombies=0 total_zombies=0`; `-78` 2560x1600 lock latency `lock1_ms=70` / `lock2_ms=13` after single-pass zero-transcendental scrim bake + cached lock `lw_render_ctx_t`/`IOSurfaceRef`); `P1-LIVE-72` regression `/Users/ariya/eden-os/tracks/desktop/build/evidence/p2-live-76-batch/p1-live-72-regress-arm64.log` (`13/13` PASS); `HB-GUI-interact-gate.sh --arch arm64 --build-only` `/Users/ariya/eden-os/tracks/desktop/build/evidence/p2-live-76-batch/gui-interact-build-only.log` (PASS); `verify-bin` arm64+amd64 PASS (0 leaks/0 AVX); `verify-code` PASS. Note: `P2-LIVE-76` row stays `IN PROGRESS` because `Frameworks/AppKit/NSWorkspace.m:451` and `:515` (unconditional `NSTask` launch ignoring `options`/`createsNewApplicationInstance`) are off-limits for this slice; `P2-LIVE-62` and `P2-LIVE-78` are READY FOR REVIEW.
- `P1-LIVE-67`: commit `17d52000d` on `track/desktop` (slot #7); root cause: `handle_30006`, `handle_30242`, `handle_win_set_surface`, `handle_win_wm_action` and `hid_event_cb` (move and resize) called `mark_win_dirty_locked()` twice around the geometry mutation, letting the 60 Hz compositor drain only the old rect between the two calls and composite the moved window clipped to the old bounds; fixed by the new `mark_win_move_dirty_locked()`, which damages the union of the old and new visual bounds (titlebar + shadow margins included) in a single call at all five sites, including the pre-clamp `old_y` rect in `handle_win_set_surface`; host probe self-test `../build/evidence/p1-live-67-drag-remains/host-baseline.log` (clean drag PASS, injected stale-damage and frame-budget faults detected, `FAILS=0`); before `../build/evidence/p1-live-67-drag-remains/before-arm64.log` (2560x1600 arm64 HVF, real-pointer `System Settings` drag, `FAILS=8`: 6 of 10 steps mismatched up to 143,981 px, frame budget `p99_ms=22.622` over the 16.7 ms limit); after `../build/evidence/p1-live-67-drag-remains/after-arm64.log` (`FAILS=0`, all 10 steps `mismatched=0 max_diff=0`, frame budget `avg_ms=3.663` / `p99_ms=5.790` PASS); regressions `../build/evidence/p1-live-67-drag-remains/p1-live-72-regress2-arm64.log` (`13/13` PASS) and `../build/evidence/p1-live-67-drag-remains/p2-live-76-batch-regress2-arm64.log` (`5/5` PASS); gate `HB-SKYLIGHT-drag-damage-gate.sh` registered as `SKYLIGHT-drag-damage` tier1 arm64 in `tools/tests/regress-manifest.txt`; `verify-bin` arm64+amd64 PASS (0 leaks/0 AVX); review: READY FOR REVIEW; manual check: pending.
