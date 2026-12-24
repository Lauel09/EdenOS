# Track: Boot EdenOS on amd64 hardware

Branch `track/amd64-boot`. Rules: `AGENTS.md`, section "Tracks". Tickets with a `P` number are described in `Docs/fleet/HARD-BLOCKERS.md`.

Brings EdenOS from a USB stick to the `login:` prompt on a physical amd64 laptop.

## Current defects
- EdenOS has no recorded boot on physical amd64 hardware. The last `L1-laptop` pass was in QEMU on 2026-11-27 and is older than the loader rewrite of 2026-12-20.
- The current USB image builds and passes its image checks, but it has not been started on a laptop.
- Touchpads connected over I2C have no driver on `main`.

## Work items
| # | Ticket | Problem | Required work | Status |
|---|---|---|---|---|
| 1 | `P1-HW-1`, step 2 | The USB image is untested on hardware | Boot the reference laptop (Intel Ice Lake, i5-1035G1) and collect `loader.log` and the last screen | WAITING (hardware test) |
| 2 | `P1-HW-1`, loader port | There is no fallback if the EdenOS loader fails on hardware | Review and integrate the x86_64 port of the PureDarwin loader (local branch `pd-import`), with a licence check of each file | OPEN |
| 3 | `P1-HW-1`, touchpad | No I2C touchpad support | Review and integrate the HID-over-I2C stack (local branch `pd-import`), with a licence check of each file | OPEN |
| 4 | `P1-HW-1`, step 3 | Failures found on hardware | Fix the first reported failure, add a check for it and repeat | WAITING (result of step 2) |
| 5 | `P1-HW-1`, follow-up | The desktop is untested on a UEFI framebuffer | Start the desktop on the framebuffer provided by the firmware | WAITING (`login:` reached) |

## Out of scope
- Wi-Fi, Ethernet, audio, Bluetooth and GPU drivers (separate pull requests)
- Installation to the internal disk. Tests must not write to it.

## Acceptance criteria
- The reference laptop reaches `login:` from the USB stick, with `loader.log` and a photo as evidence.
- The USB image is reproducible from a clean checkout and `HB-P1-HW-1-laptop-usb-build-gate.sh` passes.
- Imported files keep their licence headers. No GPL or AGPL code is added.

## Dependencies
Hardware tests need the reference laptop.

## Log
One entry for each ticket: commit, test log before the change, test log after it, review result, manual check.
