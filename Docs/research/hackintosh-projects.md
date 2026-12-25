# What EdenOS can take from Hackintosh projects

- **Status:** Research note, 2026-12-25. No code has been imported.
- **Question:** Which parts of OpenCore and related projects help EdenOS run on Intel PCs?

## Result

OpenCore and many of its extensions exist to make a PC look like a Mac to Apple's closed system. EdenOS has its own kernel, loader and drivers and does not need that part. The knowledge about real Intel hardware is useful: firmware faults, audio routing, battery reading, brightness and GPU bring-up.

## Projects

Licences were read from GitHub or from each project's licence files on the date above. Check the licence of each file again before an import.

| Project | Commit | Use for EdenOS | Licence | Import |
|---|---|---|---|---|
| [OpenCorePkg](https://github.com/acidanthera/OpenCorePkg) | e1340b5896d2 | Firmware and memory map fixes for the boot loader | BSD-3-Clause | Yes |
| [VirtualSMC](https://github.com/acidanthera/VirtualSMC) | ebea72683642 | Battery and sensor reading. The SMC emulation is not needed | BSD-3-Clause | Parts |
| [AppleALC](https://github.com/acidanthera/AppleALC) | ff01db217492 | Speaker and microphone settings for many audio codecs | BSD-3-Clause | Data |
| [WhateverGreen](https://github.com/acidanthera/WhateverGreen) | 17a78749cde1 | Brightness and display faults. The patches to Apple drivers are not needed | BSD-3-Clause | Parts |
| [SSDTTime](https://github.com/corpnewt/SSDTTime) | c804115fead7 | List of common ACPI faults on laptops | MIT | Yes |
| [WTLIntelGfx](https://github.com/watchthelight-labs/WTLIntelGfx) | ae3cc3e12f42 | Linux i915 on XNU through FreeBSD drm-kmod | Mixed, see below | Parts |
| [VoodooI2C](https://github.com/VoodooI2C/VoodooI2C) | - | Touchpad behaviour, for reading only | GPL-3.0 | No |
| [itlwm](https://github.com/OpenIntelWireless/itlwm) | - | Intel Wi-Fi behaviour, for reading only | GPL-2.0 | No |
| [NullMoth](https://github.com/nullmoth/nvidia-macos-driver) | 9b26f2568be6 | Example of an Nvidia driver on XNU | GPL-3.0 since 2026-12-18, non-commercial before | No |

EdenOS does not copy GPL code (`AGENTS.md`, `LICENSES.md`).

## Intel graphics

WTLIntelGfx builds Linux i915 as a kernel extension for macOS. It uses FreeBSD drm-kmod and LinuxKPI, with a small layer that supplies the FreeBSD kernel interface on XNU. Its README reports an accelerated desktop on Arrow Lake and Meteor Lake. It is a test driver with one open kernel panic. Ice Lake (`8086:8A56`), the GPU of the reference laptop, is not in its list.

Its `NOTICE` gives these licences:

- `shim/`, `harness/`, `tools/`, `kext/`, `kexts/XeGfxIntelFB/`: BSD-2-Clause.
- `xkpi/`: per file. Some files are PolyForm Noncommercial and cannot be used.
- `plugin/`, `kexts/XeGfxAccel/`, `kexts/XeGfxAGDC/`, `kexts/NMIntelFB/`: PolyForm Noncommercial. Cannot be used.
- `translator/`: LGPL-3.0, written in Rust. Cannot be used.

The GPU track (#8) plans a port of the OpenBSD drm code. The comparison in [intel-gpu-port-routes.md](intel-gpu-port-routes.md) recommends the FreeBSD route instead, with OpenBSD as the fallback. Neither has been run on Ice Lake under XNU.

## Nvidia graphics

- NullMoth supports Turing and newer cards. The older Pascal card in the reference laptop is not supported.
- [pascal-macos](https://github.com/nerimoe/pascal-macos) runs an MX250 (Pascal) on one specific laptop. It is experimental and has no display output from the card.
- NullMoth builds on two parts that EdenOS could also use: Nvidia's [open kernel modules](https://github.com/NVIDIA/open-gpu-kernel-modules) (MIT, with GPL-2.0 alternatives where noted) and the NVK Vulkan driver in Mesa (MIT).
- The NVK shader compiler is written in Rust. EdenOS allows only C, C++, Swift, Denim and Objective-C. This must be decided before Nvidia work starts.

## Next steps

1. Boot EdenOS on the reference laptop (#10). The steps below depend on it.
2. Decide the route for Ice Lake graphics from [intel-gpu-port-routes.md](intel-gpu-port-routes.md). The first code is a small probe and backlight driver, which is needed on every route.
3. Add battery, brightness and lid support, with the BSD-licensed projects as the source.
4. Start one table of hardware faults and fixes, filled from tested machines.
