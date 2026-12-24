# Track: Wi-Fi driver

Branch `track/wifi`. Rules: `AGENTS.md`, section "Tracks". Tickets with a `P` number are described in `Docs/fleet/HARD-BLOCKERS.md`.

Adds a hardware driver for Intel Wi-Fi 6 AX201 (`8086:34F0`).

## Current defects
- EdenOS has no driver for physical Wi-Fi hardware. `IO80211Family` contains only a simulated radio.

## Work items
| # | Ticket | Problem | Required work | Status |
|---|---|---|---|---|
| 1 | `P2-HW-4`, step 1 | It is not defined how the driver connects to `IO80211Family` and `airportd` | Write a design of at most two pages, including the required parts of `net80211` | OPEN |
| 2 | `P2-HW-4`, licences | The current firmware licence has not been read | Read `LICENCE.iwlwifi_firmware` and check the header of every file to be imported | OPEN |
| 3 | `P2-HW-4`, step 2 | No driver | Port OpenBSD `if_iwx`, load the firmware, scan, join a WPA2 network and obtain an address | OPEN |
| 4 | `P2-HW-4`, step 3 | Speed is unknown | Measure with `iperf3` and compare with a Mac mini on the same network | WAITING (hardware test) |

## Out of scope
- WPA3 on hardware
- Code from Linux `mac80211` or `itlwm` (GPL-2.0)

## Acceptance criteria
- The reference laptop joins a WPA2 network and obtains an address.
- Median `iperf3` speed is at least 90% of the Mac mini in both directions. If not, the driver is replaced with a port of `iwlwifi` (BSD-3-Clause).
- The firmware is unmodified, stored separately and accompanied by its licence.

## Dependencies
Hardware tests need "Boot EdenOS on amd64 hardware".

## Log
One entry for each ticket: commit, test log before the change, test log after it, review result, manual check.
