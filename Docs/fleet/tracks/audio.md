# Track: Audio driver

Branch `track/audio`. Rules: `AGENTS.md`, section "Tracks". Tickets with a `P` number are described in `Docs/fleet/HARD-BLOCKERS.md`.

Completes Intel HD Audio support for speakers, headphones and microphone.

## Current defects
- `EdenIntelHDA` on `main` has only basic codec setup. The controller (`8086:34C8`) and codec (ALC256) of the reference laptop have not been tested.
- A port of the FreeBSD codec code passes its tests in a VM but is not yet committed (`P1-HW-3`).

## Work items
| # | Ticket | Problem | Required work | Status |
|---|---|---|---|---|
| 1 | `P1-HW-3`, port | The FreeBSD codec port is not on a branch | Review it, check its licences and commit it with its tests | WAITING (current work on `main`) |
| 2 | `AUD-1` | Recording is not verified | Test the input path from the driver to CoreAudio and fix defects | OPEN |
| 3 | `AUD-2` | Behaviour under load is not measured | Add a playback test that detects gaps while the system is busy | OPEN |
| 4 | `P1-HW-3`, hardware | No result from the reference laptop | Test speakers, headphones, automatic switching, volume and microphone | WAITING (hardware test) |

## Out of scope
- Bluetooth audio
- USB audio
- HDMI audio

## Acceptance criteria
- Speakers, headphones and microphone work on the reference laptop.
- Connecting headphones switches the output automatically.
- Ten minutes of playback has no audible gaps.

## Dependencies
Hardware tests need "Boot EdenOS on amd64 hardware".

## Log
One entry for each ticket: commit, test log before the change, test log after it, review result, manual check.
