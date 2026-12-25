# Track: Ethernet drivers

Branch `track/ethernet`. Rules: `AGENTS.md`, section "Tracks". Tickets with a `P` number are described in `Docs/fleet/HARD-BLOCKERS.md`.

Verifies and completes wired networking on physical hardware.

## Current defects
- `EdenRealtek8169` lists the controller of the reference laptop (`10EC:8168`) but has not been tested on it.
- The installed QEMU has no RTL8168/8169 device, so that driver cannot be exercised in a VM. `EdenIntelE1000e` can be tested with the `e1000e` device.

## Work items
| # | Ticket | Problem | Required work | Status |
|---|---|---|---|---|
| 1 | `ETH-1` | The Realtek start-up sequence is unverified | Compare chip detection, PHY setup and reset with OpenBSD `re` and add the missing steps | OPEN |
| 2 | `ETH-2` | The driver logic has no hardware-independent test | Add host tests for descriptor rings, wrap-around, link changes and error recovery in both drivers | OPEN |
| 3 | `ETH-3` | `EdenIntelE1000e` has no sustained load test | Add a transfer test with link loss and recovery in QEMU | OPEN |
| 4 | `ETH-4` | No result from the reference laptop | Test link, DHCP, transfer in both directions and cable removal | WAITING (hardware test) |

## Out of scope
- Wi-Fi
- Controllers faster than 1 Gbit/s

## Acceptance criteria
- The reference laptop obtains an address and transfers data in both directions for 10 minutes without errors.
- Removing and reconnecting the cable restores the connection.
- Transfer speed on a 1 Gbit/s link is at least 900 Mbit/s.

## Dependencies
Hardware tests need "Boot EdenOS on amd64 hardware".

## Log
One entry for each ticket: commit, test log before the change, test log after it, review result, manual check.
