# Track: GPU drivers

Branch `track/gpu-drivers`. Rules: `AGENTS.md`, section "Tracks". Tickets with a `P` number are described in `Docs/fleet/HARD-BLOCKERS.md`.

Adds hardware graphics, starting with Intel integrated graphics.

## Current defects
- EdenOS has no driver for a physical GPU. On hardware it can only use the framebuffer provided by the firmware.
- Mode setting, brightness control and hardware rendering are therefore not available.
- The window server opens the VirtIO-GPU driver directly for display modes, screen updates and the cursor, so another display driver cannot replace it.

## Work items
| # | Ticket | Problem | Required work | Status |
|---|---|---|---|---|
| 1 | `GPU-1` | The licences of the possible source files are only partly checked | Audit every file to be imported for the PR #8 route: FreeBSD `drm-kmod` + FreeBSD `LinuxKPI` + BSD/MIT subset of `WTLIntelGfx` first (excluding GPL-only and PolyForm NC files), with OpenBSD `drm`/`i915` as fallback | OPEN (reopened: rewrite `intel-gpu-licences.md` and `gpu1_licence_audit.sh` against pinned `drm-kmod`, `freebsd-src` LinuxKPI, `WTLIntelGfx`, and `openbsd-src`) |
| 2 | `GPU-2` | No common kernel interface for GPU drivers | Design one for memory, command submission, synchronization and display, usable for Intel, Nvidia and Apple GPUs | OPEN |
| 3 | `GPU-6` | `CARenderServerCore.c` opens `IOVirtIOGPU` directly for display modes, screen updates and the hardware cursor | Move these calls behind the display part of the `GPU-2` interface, implement it in `IOVirtIOGPU` first, and keep the firmware framebuffer as a fallback. The desktop must behave as before in the VM | OPEN |
| 4 | `GPU-3` | No Intel display driver | Port mode setting for Ice Lake (`8086:8A56`), then brightness | OPEN |
| 5 | `GPU-4` | No Intel rendering | Add memory management and command submission for the Mesa Vulkan driver | OPEN |
| 6 | `GPU-5` | No result from hardware | Test display and rendering on the reference laptop | WAITING (hardware test) |

## Out of scope
- Nvidia and Apple GPUs (later, on the same interface)
- The Nvidia MX250 of the reference laptop, which has no suitable open driver

## Acceptance criteria
- The reference laptop runs the desktop at its native resolution on the Intel driver.
- Brightness control works.
- If the driver fails, the system falls back to the firmware framebuffer.

## Dependencies
Hardware tests need "Boot EdenOS on amd64 hardware". The driver is an optional package, not part of the base system.

## Log
One entry for each ticket: commit, test log before the change, test log after it, review result, manual check.
