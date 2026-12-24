# Track: Stabilize the OS

Branch `track/stability`. Rules: `AGENTS.md`, section "Tracks". Tickets with a `P` number are described in `Docs/fleet/HARD-BLOCKERS.md`.

Removes the boot failure, returns the nightly test suite to green and makes a clean build work.

## Current defects
- One of three boots of `desktop-fleet-20261224` stopped with `cannot mount root, errno = 19` (`P1-LIVE-41`).
- The nightly arm64 suite is red: 90 gates failed in the run of 2026-12-24.
- A fresh clone cannot build SwiftUI or the full desktop, because some Swift overlay sources and objects are not in the repository (`P1-LIVE-71`).

## Work items
| # | Ticket | Problem | Required work | Status |
|---|---|---|---|---|
| 1 | `P1-LIVE-41` | The root file system sometimes fails to mount | Find the cause, fix it and run at least 20 consecutive cold boots with the desktop device set | DONE ON MAIN (`dfe08cab8`, 20 of 20 cold boots passed) |
| 2 | `STAB-1` | 90 nightly gates fail | Group the failures by cause, separate system faults from test faults and list the result in the log | OPEN |
| 3 | `STAB-2` | System faults found in `STAB-1` | Fix each cause, with one ticket for each | OPEN |
| 4 | `P1-LIVE-71` | A fresh clone does not build the desktop | Add the missing sources, generate the missing objects and remove the circular dependency | WAITING (current work on `main`) |
| 5 | `STAB-3` | No long-run test of the complete desktop | Add a one-hour run that checks crashes, memory growth and zombie processes | OPEN |

## Out of scope
- Desktop defects listed in "Refine the desktop"
- New features

## Acceptance criteria
- 20 consecutive cold boots without a failure.
- Three consecutive green nightly runs, without weakened or removed gates.
- A fresh clone builds `--target desktop` and the image starts.

## Dependencies
The clean build uses the published prebuilt packages.

## Log
One entry for each ticket: commit, test log before the change, test log after it, review result, manual check.
