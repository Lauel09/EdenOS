<!--
SPDX-License-Identifier: MPL-2.0
Contributor name: Siddharth Upadhyay
Contributor email: siddharthu333@gmail.com
Year: 2026
-->

# Intel GPU & Common DRM Driver Licence Audit (`GPU-1`)

This document records the file-by-file licence provenance audit for the EdenOS
common GPU driver interface (`EdenDRMKPI`) and Intel integrated graphics driver
(`EdenIntelGfx`, targeting Gen11 Ice Lake PCI ID `8086:8A56` and siblings).

## 1. Policy & Compatibility Rules

Per [LICENSES.md](../../LICENSES.md) and `AGENTS.md`:

- **Allowed upstream licences for reference or import into kernel extensions:**
  - `MIT` (X11 / Expat)
  - `ISC`
  - `BSD-2-Clause`, `BSD-3-Clause`
  - `Apache-2.0` (with or without LLVM exception, compatible with APSL/MPL kernel tree)
  - `MPL-2.0` (Eden-original code)
- **Strictly forbidden in EdenOS kernel drivers and headers:**
  - `GPL-2.0-only`, `GPL-2.0-or-later`, `GPL-3.0-only`, `LGPL-*` (Linux DRM/i915 files that are NOT dual-licensed MIT/BSD, Linux `dma-buf`/`dma-fence`/`sync_file` GPL helpers, `MODULE_LICENSE("GPL")` shims)
  - Proprietary or non-redistributable binary firmware blobs (Intel GuC/HuC/DMC firmware images without explicit redistribution rights — Ice Lake display + execlist RCS0 rendering operates without requiring GuC/DMC firmware)
  - `PureDarwin` (`PD-1.0`) or reverse-engineered Apple private headers

## 2. File-by-File Audit of OpenBSD `sys/dev/pci/drm` and `sys/dev/pci/drm/i915`

OpenBSD's `sys/dev/pci/drm/` tree ports the upstream MIT-licensed DRM/i915 core
and replaces Linux GPL infrastructure with ISC/BSD-licensed OpenBSD kernel shims.
Each candidate subsystem and file group was audited for licence purity before
designing `EdenDRMKPI` and `EdenIntelGfx`.

### 2.1 OpenBSD `sys/dev/pci/drm/` Core & Compatibility Layer

| Upstream Path (OpenBSD `sys/dev/pci/drm/`) | Upstream Licence(s) | Audit Result | EdenOS Disposition |
|---|---|---|---|
| `drm_drv.c`, `drm_file.c`, `drm_ioctl.c` | `MIT` | **PASS** (MIT / X11) | Reference only; EdenOS exposes IOKit `IOUserClient` + `EdenDRMKPI` (`MPL-2.0`) |
| `drm_gem.c`, `drm_mm.c`, `drm_vma_manager.c` | `MIT` | **PASS** (MIT) | Reference for handle/range semantics; clean-room `EdenDRMKPI` + `intel_gem_exec.c` (`MPL-2.0`) |
| `drm_modes.c`, `drm_modeset_helper.c`, `drm_edid.c` | `MIT` | **PASS** (MIT) | Reference for CVT/EDID timing math; clean-room implementation (`MPL-2.0`) |
| `drm_atomic.c`, `drm_atomic_helper.c`, `drm_plane.c`, `drm_crtc.c` | `MIT` | **PASS** (MIT) | Reference for atomic plane/CRTC state transitions; clean-room `EdenDRMKPI` (`MPL-2.0`) |
| `drm_dp_helper.c`, `drm_dp_mst_topology.c` | `MIT` | **PASS** (MIT) | Reference for eDP/DP AUX channel & DPCD constants |
| `drm_linux.c`, `drm_linux.h`, `include/linux/*` | `ISC` / `BSD-2-Clause` / `MIT` (OpenBSD rewrites) | **PASS** (ISC/BSD) | **NOT imported** — EdenOS targets native XNU/IOKit KPIs directly, avoiding LinuxKPI bloat |
| `drm_syncobj.c`, `drm_sched/*` | `MIT` | **PASS** (MIT) | Reference for timeline/fence semantics in `EdenGPUInterface.h` |
| Linux upstream `drivers/dma-buf/dma-fence.c`, `dma-resv.c` (reference check) | `GPL-2.0-only` (in Linux; reimplemented ISC in OpenBSD `drm_linux.c`) | **EXCLUDED (Linux)** | **NEVER copy Linux `dma-buf/*`**; EdenOS implements native MPL-2.0 fence seqno objects |

### 2.2 OpenBSD `sys/dev/pci/drm/i915/` Display & Gen11 Ice Lake (`8086:8A56`)

| Upstream Path (OpenBSD `sys/dev/pci/drm/i915/`) | Upstream Licence(s) | Audit Result | EdenOS Disposition |
|---|---|---|---|
| `i915_reg.h`, `display/intel_display_reg_defs.h`, `display/intel_psr_regs.h`, `display/intel_dp_aux_regs.h` | `MIT` | **PASS** (MIT) | Cross-checked against Intel Gen11 PRM Vol 2c (Registers) for `intel_icl_regs.h` (`MPL-2.0`) |
| `intel_pci_config.h`, `include/drm/i915_pciids.h` | `MIT` | **PASS** (MIT) | PCI device IDs (`8086:8A56` ICL-U GT1 and Ice Lake family) verified against Intel PRM & PCI-SIG |
| `intel_uncore.c`, `intel_uncore.h` | `MIT` | **PASS** (MIT) | Reference for Gen11 Multi-Threaded Forcewake (`FORCEWAKE_RENDER_GEN9`, `FORCEWAKE_ACK_RENDER_GEN9`) |
| `display/intel_bios.c`, `display/intel_vbt_defs.h` | `MIT` | **PASS** (MIT) | Reference for VBT/BDB header & LFP panel timing block structure |
| `display/intel_display.c`, `display/skl_universal_plane.c`, `display/intel_ddi.c`, `display/intel_dpll_mgr.c` | `MIT` | **PASS** (MIT) | Reference for Gen11 Pipe A/B/C, Universal Plane 1 (`PLANE_CTL`/`PLANE_SURF`/`PLANE_STRIDE`), and GOP scanout readout |
| `display/intel_backlight.c`, `display/intel_backlight_regs.h` | `MIT` | **PASS** (MIT) | Reference for Ice Lake PCH (ICP/CNP/TGP) South Display PWM backlight (`SBLC_PWM_CTL1`, `SBLC_PWM_FREQ`, `SBLC_PWM_DUTY`) |
| `soc/intel_pch.c`, `soc/intel_pch.h` | `MIT` | **PASS** (MIT) | Reference for ISA bridge (`00:1f.0`) Ice Lake PCH ID matching (`0x3480` ICP, `0xA300` CNP, `0xA080` TGP) |
| `display/intel_dmc.c` + binary `icl_dmc_ver1_09.bin` | Code `MIT`; **binary blob proprietary Intel firmware licence** | **BINARY EXCLUDED** | DMC firmware blob is **NOT** bundled; driver keeps display power wells awake without DMC |

### 2.3 OpenBSD `sys/dev/pci/drm/i915/` GEM, GGTT & Execlist Command Submission

| Upstream Path (OpenBSD `sys/dev/pci/drm/i915/`) | Upstream Licence(s) | Audit Result | EdenOS Disposition |
|---|---|---|---|
| `gt/intel_ggtt.c`, `gt/intel_gtt.h`, `gt/intel_ppgtt.c` | `MIT` | **PASS** (MIT) | Reference for Gen11 64-bit GGTT PTE encoding (`GEN8_PAGE_PRESENT | PPAT_LLC`) |
| `gem/i915_gem_object.c`, `gem/i915_gem_execbuffer.c` | `MIT` | **PASS** (MIT) | Reference for GEM BO lifecycle, GGTT pin/unpin, and `execbuf` validation |
| `gt/intel_gpu_commands.h`, `gt/intel_engine_regs.h` | `MIT` | **PASS** (MIT) | Cross-checked against Intel Gen11 PRM Vol 2a (Command Reference) for `MI_NOOP`, `MI_BATCH_BUFFER_START`, `PIPE_CONTROL`, `MI_USER_INTERRUPT` |
| `gt/intel_execlists_submission.c`, `gt/intel_lrc.c` | `MIT` | **PASS** (MIT) | Reference for Gen11 RCS0 ring & Execlist Submit Port (ELSP / `EXECLIST_SUBMITPORT`) submission |
| `gt/intel_reset.c` | `MIT` | **PASS** (MIT) | Reference for `GEN6_GDRST` (`0x941C`) full/render engine reset on GPU hang |
| `gt/uc/intel_guc*.c`, `gt/uc/intel_huc*.c` + firmware blobs | Code `MIT`; **binary blobs proprietary Intel firmware licence** | **BINARY EXCLUDED** | Execlist submission operates natively on Gen11 without GuC/HuC firmware |
| `i915_perf.c`, `i915_pmu.c`, `i915_debugfs.c`, `selftests/*` | Mixed `MIT` / `GPL-2.0` in Linux | **EXCLUDED** | Not needed; excluded wholesale to avoid any GPL-only debugfs/perf dependencies |

### 2.4 Mesa Userspace Driver Reference (`ANV` Vulkan ICD)

| Upstream Component | Licence | Audit Result | EdenOS Disposition |
|---|---|---|---|
| Mesa 24.3.4 `src/intel/vulkan/` (ANV) & `src/intel/dev/` | `MIT` | **PASS** (MIT) | Compatible with EdenOS Mesa 24.3.4 port; consumes `EdenGPUInterface.h` GEM + `execbuf` + `wait_fence` ioctls |
| Khronos Vulkan C Headers | `Apache-2.0` / `MIT` | **PASS** | Already tracked in [LICENSES.md](../../LICENSES.md) |

## 3. Clean-Room Implementation Summary

Rather than importing LinuxKPI compatibility layers or bulk-copying hundreds of
Linux/OpenBSD files, EdenOS implements a lean, dual-arch (`x86_64` + `arm64`)
native IOKit stack written from scratch under `MPL-2.0`, cross-referenced
against Intel's public **Gen11 (Ice Lake) Programmer's Reference Manual (PRM)**
and the MIT-licensed register definitions audited above:

1. `include/eden/EdenGPUInterface.h` (`MPL-2.0`) — common kernel/userspace GPU ABI for display, memory (GEM), command submission, synchronization, and backlight across Intel, VirtIO, GOP, and future Nvidia/Apple GPUs.
2. `Kernel/Extensions/EdenDRMKPI/` (`MPL-2.0`) — hardware-independent GPU provider registry, fallback coordinator, GEM handle table, and fence manager.
3. `CoreServices/SkyLightServer/SLDisplayBackend.{h,c}` (`MPL-2.0`) — display backend abstraction decoupling `CARenderServerCore.c` from `IOVirtIOGPU` with automatic firmware framebuffer fallback.
4. `Kernel/Extensions/EdenIntelGfx/` (`MPL-2.0`) — Intel Gen11 Ice Lake (`8086:8A56`) PCI display, Forcewake, VBT/GOP readout, PWM backlight, GGTT, GEM, and RCS0 execlist engine driver.

## 4. Automated Verification

Run `sh tools/tests/unittests/gpu/gpu1_licence_audit.sh` to enforce:
- Every Eden GPU driver/header/backend file carries a valid `SPDX-License-Identifier` header (`MPL-2.0` or permissive `MIT`/`BSD`/`ISC`).
- Zero GPL-only (`GPL-2.0`, `GPL-3.0`, `GPLv2`, `MODULE_LICENSE("GPL")`) or `PureDarwin` (`PD-1.0`) contamination enters the GPU driver tree.
- `LICENSES.md` and this audit table stay in sync.
