---
name: drivers
description: Reuse proven open-source IOKit/BSD hardware drivers instead of reinventing bare-metal NIC/Wi-Fi quirks
metadata:
  type: policy
---
Writing bare-metal hardware drivers from scratch is slow and quirk-heavy. Where battle-tested, license-compatible open-source IOKit or BSD drivers exist, port/adapt them to EdenOS's `IONetworkingFamily` / `IO80211Family` instead of reinventing the wheel.
**Why:** user ruling (2026-12-17) — accelerate real bare-metal hardware support (Ethernet, Wi-Fi, GPU, NVMe, USB) without duplicating years of hardware-errata work.
**How to apply:**
- **Ethernet:** Port/adapt proven open-source IOKit/BSD drivers (e.g., Acidanthera `IntelMausi` for Intel `e1000e`/I219, BSD `re`/`rge` or clean Realtek `r8168`/`r8169`/`r8125` register logic) onto `IONetworkingFamily` (supporting both `arm64` and `x86_64`).
- **Wi-Fi:** Build `IO80211Family` + `CoreWLAN` + `airportd` cleanly to host BSD `net80211` / OpenBSD `iwm`/`iwx` (Intel Wi-Fi 5/6/6E/7, ISC/BSD-licensed — avoid GPL contamination in MPL/APSL kexts per `eden-license.md`) and `IO80211VirtualRadio` for VM testing.
- **NVMe & USB xHCI:** Build/harden directly in-tree (`IONVMEFamily`, `RavynXHCIPort` + `IOUSBFamily`).
- **GPU & 3D stack (NEVER write a 3D GPU driver or shader compiler from scratch, user 2026-12-17):**
  - Keep `IOVirtIOGPU.kext` (VirtIO-GPU 2D scanout, modesetting, hardware cursor, 3D command transport) + `Metal.framework` ABI surface thin in-tree.
  - For real 3D rendering, reuse open-source stacks: **Mesa `lavapipe`/`llvmpipe`** (CPU Vulkan/OpenGL fallback), **Mesa `venus`/`virgl`** over `IOVirtIOGPU` (VM 3D acceleration), **Metal-over-Vulkan** (translating Metal commands/AIR shaders onto Vulkan), and **FreeBSD `drm-kmod`** (`amdgpu`/`i915` via a thin DRM shim) for bare-metal GPUs later.
- **Licensing:** Keep `eden-license.md` clean — prefer BSD/ISC/MIT/APSL/MPL-2.0 upstream sources (OpenBSD `if_em`/`if_re`/`if_rge`/`if_iwm`/`if_iwx`/`net80211`, FreeBSD, Acidanthera BSD kexts) over GPL-only code.
