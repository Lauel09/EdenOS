# Track: Vulkan rendering

Branch `track/vulkan`. Rules: `AGENTS.md`, section "Tracks". Tickets with a `P` number are described in `Docs/fleet/HARD-BLOCKERS.md`.

Enables hardware-accelerated drawing through Vulkan, first in the VM and then on hardware.

## Current defects
- The desktop is drawn entirely by the CPU. Compositor logs in the current test evidence report `backend=cpu`.
- The compositor has a Vulkan backend, but selects it by default only when a Venus GPU device is present. The installed QEMU offers no such device.
- The only Vulkan driver built from the tree is SwiftShader, which runs on the CPU.
- The loader, the compositor and OpenGL recognize only Venus as a hardware driver. A driver for a physical GPU would not be used by default.
- Zero-copy surfaces do not share memory. With Venus, windows would show wrong content.

## Work items
| # | Ticket | Problem | Required work | Status |
|---|---|---|---|---|
| 1 | `VK-1` | The development QEMU has no Venus device | Build or select a QEMU with Venus support on macOS and document the launch options | OPEN |
| 2 | `VK-6` | The Vulkan loader, the compositor and OpenGL choose hardware drawing only for the driver `venus` | Add one check in `libvulkan.1.dylib` that reports whether the selected driver is hardware, and use it in `SLVulkanCompositor.c` and `OpenGL.c`. Let the loader find other hardware drivers without naming each one in its callers. Test it with a stub driver of another name | OPEN |
| 3 | `VK-7` | Zero-copy surfaces do not share memory. `eden_vk_iosurface_import()` allocates new memory and `eden_vk_iosurface_sync_from_surface()` then skips the copy, so windows would show wrong content with Venus. `OpenGL.c` looks up `IOSurfaceGetVirtIOInfo`, which does not exist, and passes a resource ID as a file descriptor | Import the memory of the surface through a Vulkan external memory extension, and copy whenever the import is not available. Replace the VirtIO fields in the IOSurface interface with a driver-neutral memory handle and fence. Test it by writing to a surface and reading the pixels back through Vulkan | OPEN |
| 4 | `VK-2` | The guest has no Venus driver | Add the Mesa Venus driver and complete its path through `IOVirtIOGPU` | OPEN |
| 5 | `VK-3` | The Vulkan compositor is not covered by the desktop tests | Compare its output with the CPU backend and fix the differences | OPEN |
| 6 | `VK-4` | The gain is unknown | Measure frame times against the CPU backend for drag, resize, menus and scrolling | OPEN |
| 7 | `VK-5` | No Vulkan driver for hardware | Add the Mesa Intel driver | WAITING (GPU drivers) |
| 8 | `VK-8` | Metal copies its pixels to and from IOSurface with the CPU | Use the shared memory of `VK-7` for Metal textures and measure the difference | WAITING (`VK-7`) |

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
