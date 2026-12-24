# Track: Vulkan rendering

Branch `track/vulkan`. Rules: `AGENTS.md`, section "Tracks". Tickets with a `P` number are described in `Docs/fleet/HARD-BLOCKERS.md`.

Enables hardware-accelerated drawing through Vulkan, first in the VM and then on hardware.

## Current defects
- The desktop is drawn entirely by the CPU. Compositor logs in the current test evidence report `backend=cpu`.
- The compositor has a Vulkan backend, but selects it by default only when a Venus GPU device is present. The installed QEMU offers no such device.
- The only Vulkan driver built from the tree is SwiftShader, which runs on the CPU.

## Work items
| # | Ticket | Problem | Required work | Status |
|---|---|---|---|---|
| 1 | `VK-1` | The development QEMU has no Venus device | Build or select a QEMU with Venus support on macOS and document the launch options | OPEN |
| 2 | `VK-2` | The guest has no Venus driver | Add the Mesa Venus driver and complete its path through `IOVirtIOGPU` | OPEN |
| 3 | `VK-3` | The Vulkan compositor is not covered by the desktop tests | Compare its output with the CPU backend and fix the differences | OPEN |
| 4 | `VK-4` | The gain is unknown | Measure frame times against the CPU backend for drag, resize, menus and scrolling | OPEN |
| 5 | `VK-5` | No Vulkan driver for hardware | Add the Mesa Intel driver | WAITING (GPU drivers) |

## Out of scope
- Kernel GPU drivers (separate pull request)

## Acceptance criteria
- The desktop runs on the Vulkan backend in the VM and passes the full desktop gate.
- The picture matches the CPU backend.
- Frame times are better than with the CPU backend, which remains available as a fallback.

## Dependencies
Hardware rendering needs "GPU drivers".

## Log
One entry for each ticket: commit, test log before the change, test log after it, review result, manual check.
