# Track: Run the ten reference applications

Branch `track/apps`. Rules: `AGENTS.md`, section "Tracks". Details of the tickets are in `Docs/fleet/HARD-BLOCKERS.md`; the state of each application is in `Docs/fleet/APP-SCOREBOARD.md`, which is updated on this branch.

Makes the ten unmodified Mac applications of the scoreboard start, do their main job, run for ten minutes and draw correctly.

## Current defects
- Three of the ten applications pass all four checks.
- Transmission starts but does not transfer a file. VLC starts but fails to load its interface. Firefox runs without a visible window.
- VSCodium, iTerm2 and CotEditor have no launch result yet.
- Finished AppKit changes for several applications are not committed.

## Work items
| # | Ticket | Problem | Required work | Status |
|---|---|---|---|---|
| 1 | `APP-WIP-1` | Finished changes for `APP-TRANSMISSION-6` to `-9`, `APP-VLC-2`, `APP-SUBLIME-TEXT-12`, `APP-VSCODIUM-1`, `APP-ITERM2-1` and `APP-SHARED-NSPROCESSINFO-1` are uncommitted in the main checkout | Copy them to this branch one ticket at a time, without changing the main checkout; run the test of each ticket and commit it separately. Leave the changes of `P1-LIVE-62` and `P2-LIVE-63` to the track `desktop` | REVIEW FAILED (slice 1 `APP-TRANSMISSION-6`; remaining WIP OPEN) |
| 2 | `APP-VLC-11` | `+[NSColor currentControlTint]` and `+[NSColor colorForControlTint:]` are missing, so VLC does not load its interface | Add both methods with the macOS behavior and repeat the playback job | READY FOR REVIEW |
| 3 | `APP-FIREFOX-9` | Firefox runs without a visible window | Find why the window is not shown and fix the cause | WAITING (current work on `main`) |
| 4 | `APP-COTEDITOR-1` | 126 symbols are missing: 105 Swift symbols that exist in `libswiftAppKit.dylib` and 21 Objective-C symbols | Export the Swift symbols through `AppKit.framework` and add the Objective-C symbols | OPEN |
| 5 | `APP-VSCODIUM-2` | No launch result | Run the launch check after item 1 and fix the first failure | OPEN |
| 6 | `APP-TRANSMISSION-12` | A torrent is accepted but no data is transferred | Find why no peer is contacted and fix the cause, after item 1 | OPEN |
| 7 | `APP-ITERM2-2` | No launch result | Run the launch check after item 1 and fix the first failure | OPEN |
| 8 | `APP-SCORE-1` | Sublime Text and Transmission have no complete ten-minute run | Run `app-score.sh` with `--soak-s 600` for both and record the results | OPEN |
| 9 | `APP-SUBLIME-TEXT-12` | Compositor draws opaque black outside the rounded titlebar corners | Restore transparent rounded corners, judged by `render_review.py` | IN PROGRESS |

New items are added in scoreboard order, one for each failing step.

## Out of scope
- Desktop defects listed in "Refine the desktop"
- Changes to an application, and code that checks for one application
- New first-party applications

## Acceptance criteria
- At least six of the ten applications pass launch, job, ten-minute run and drawing check on this branch.
- The three applications that pass today do not regress.
- `HB-GUI-interact-gate.sh --arch arm64` passes at 1x and 2x with `main` merged in.

## Dependencies
`track/desktop` also changes AppKit. The branch that is merged second resolves the conflicts.

## Log
One entry for each ticket: commit, test log before the change, test log after it, review result, manual check.
- `APP-VLC-11` (READY FOR REVIEW): implemented `NSControlTint` enum constants, `+[NSColor currentControlTint]`, and `+[NSColor colorForControlTint:]` in `Frameworks/AppKit/NSColor.subproj/NSColor.{h,m}` matching host macOS sRGB catalog colors. Before: `../build/evidence/app-vlc-11-before-arm64.log` (host 54/54 PASS, arm64 HVF FAIL `FAILS=2` on missing selectors). After: `../build/evidence/app-vlc-11-after-arm64.log` (host + arm64 HVF parity PASS `matched=54/54 mismatches=0`, 0 panics/corpses). Live VLC 3.0.24 re-run: `../build/evidence/app-vlc-11-vlc-job-arm64.log` (`LAUNCH=PASS`, `VLCMainWindow` NIB loads with zero `currentControlTint` exceptions; next playback blocker: `JOB=FAIL` static video frames `diff=0.000000 < 0.002`, with unimplemented `-[VLCMainWindow setRepresentedURL:]` / `setContentMinSize:` warnings). Review: pending. Manual check: pending.
- `APP-WIP-1` slice 1 (`APP-TRANSMISSION-6`, `NSSegmentedControl`/`NSSegmentedCell` `trackingMode` & selection parity): commit `97dc51d0c` on `track/apps` (`[APPKIT] Add NSSegmentedControl trackingMode and selection parity`); before log: `../build/evidence/app-transmission-6-before-arm64.log` (host 66/66 PASS, unmodified arm64 HVF FAIL `FAILS=4`); after log: `../build/evidence/app-transmission-6-after-arm64.log` (host vs arm64 HVF 66/66 PASS, `FAILS=0`, 0 crashes); review: `REVIEW FAILED` (`51c9dbd48..97dc51d0c`): (1) `Frameworks/AppKit/NSSegmentedControl/NSSegmentedCell.m:154,642` — momentary/momentary-accelerator `stopTracking:` clears `_selectedSegment = -1` before `NSControl -mouseDown:` dispatches the action and `-selectedSegment` unconditionally returns `-1` in momentary modes, so `[sender selectedSegment]`/`indexOfSelectedItem`/`selectedTag` return `-1` inside the action callback instead of the clicked segment; (2) `Frameworks/AppKit/NSSegmentedControl/NSSegmentedControl.m:125` — `doubleValueForSelectedSegment` is a constant `0.0` stub instead of tracking accelerator/pressure value for `NSSegmentSwitchTrackingMomentaryAccelerator`; (3) `Frameworks/AppKit/NSSegmentedControl/NSSegmentedControl.m:21-37` — redundant `@"NSCell"` encode and dead `@"NSControl cell"` decode fallback that should be removed once `NSControl -encodeWithCoder:` encodes `@"NSCell"`. Manual check: pending.
- `APP-WIP-1` slice 3 (`APP-TRANSMISSION-7`, `NSCell`/`NSControl` `sendActionOn:` parity for `transmission` 4.1.5): commit `39b3236fa` on `track/apps` (`[APPKIT] Add NSCell and NSControl sendActionOn: parity`); before log: `../build/evidence/app-transmission-7-before-arm64.log` (host 49/49 PASS, unmodified arm64 HVF FAIL `FAILS=6`); after log: `../build/evidence/app-transmission-7-after-arm64.log` (host vs arm64 HVF 49/49 PASS, `FAILS=0`, 0 crashes); intended tier1 registration for `tools/tests/regress-manifest.txt` once the manifest is free of other slots' pending entries: `tier1 | APP-TRANSMISSION-7-sendaction | arm64 | sh tools/tests/HB-APP-transmission-7-sendaction-gate.sh --arch {ARCH}`; review: `READY FOR REVIEW`; manual check: pending.
- `APP-WIP-1` slice 2 (`APP-SHARED-NSPROCESSINFO-1`, `NSProcessInfo` activity assertions, thermal/power state, and sudden/automatic termination parity): pending commit on `track/apps`; before log: `../build/evidence/app-shared-nsprocessinfo-1-before-arm64.log` (host 52/52 PASS, unmodified arm64 HVF FAIL on missing `thermalState`/`isLowPowerModeEnabled` selectors); after log: `../build/evidence/app-shared-nsprocessinfo-1-after-arm64.log` (host vs arm64 HVF `diff-oracle` 52/52 PASS, `FAILS=0`, 0 panics/crashes/corpses); review: `READY FOR REVIEW`; manual check: pending.
- `APP-WIP-1` slice 4 (`APP-TRANSMISSION-8`, `CoreAutoLayout` `__weak` constraint items and `NSView` ancestor constraint teardown pruning for `transmission` 4.1.5): pending commit on `track/apps`; before log: `../build/evidence/app-transmission-8-before-arm64.log` (host 45/45 PASS, unmodified arm64 HVF FAIL `FAILS=21`); after log: `../build/evidence/app-transmission-8-after-arm64.log` (host vs arm64 HVF `diff-oracle` 45/45 PASS, `FAILS=0`, 0 panics/crashes/corpses); review: `READY FOR REVIEW`; manual check: pending.
