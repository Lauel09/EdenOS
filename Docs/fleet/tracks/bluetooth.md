# Track: Bluetooth support

Branch `track/bluetooth`. Rules: `AGENTS.md`, section "Tracks". Tickets with a `P` number are described in `Docs/fleet/HARD-BLOCKERS.md`.

Adds Bluetooth from the USB transport to the existing frameworks.

## Current defects
- EdenOS has no Bluetooth driver and no Bluetooth daemon.
- `IOBluetooth` and `CoreBluetooth` provide the programming interfaces, but no hardware stands behind them. `IOBluetooth` reports that no controller is present.

## Work items
| # | Ticket | Problem | Required work | Status |
|---|---|---|---|---|
| 1 | `BT-1` | No transport | Port the FreeBSD `ng_ubt` USB transport (BSD-2-Clause) to `IOUSBFamily` | OPEN |
| 2 | `BT-2` | No Bluetooth host stack | Add a `bluetoothd` daemon based on Apache NimBLE (Apache-2.0) for Bluetooth Low Energy | OPEN |
| 3 | `BT-3` | The frameworks are not connected | Connect `CoreBluetooth` and `IOBluetooth` to `bluetoothd` | OPEN |
| 4 | `BT-4` | No support for keyboards and mice | Add pairing, stored keys and input devices | OPEN |
| 5 | `BT-5` | No result from hardware | Test with the controller of the reference laptop, including its firmware | WAITING (hardware test) |

## Out of scope
- Bluetooth audio (later)
- BlueZ (GPL-2.0) and BTstack (non-commercial licence)

## Acceptance criteria
- A virtual controller test covers scan, connect, read and write in a VM.
- A keyboard and a mouse pair, work and reconnect after a restart on the reference laptop.
- Bluetooth can be switched off completely.

## Dependencies
Hardware tests need "Boot EdenOS on amd64 hardware".

## Log
One entry for each ticket: commit, test log before the change, test log after it, review result, manual check.
