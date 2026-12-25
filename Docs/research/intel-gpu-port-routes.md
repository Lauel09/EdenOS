# Which driver to port for Intel Ice Lake graphics (8086:8A56)

Sources read (2026-12-25): openbsd/src `856edbc` ("obsd"), freebsd/drm-kmod `649a5d1` ("dk"), freebsd/freebsd-src `23ad750` ("fbsd"),
watchthelight-labs/WTLIntelGfx `ae3cc3e` ("wtl"), Mesa `31ffcd5` (27.0.0-devel), EdenOS `85fcab7`. Nothing was built or run.

- **Status:** Research note. No code has been imported.
- **Checked again in the source:** device ID, GuC and DMC behaviour, licence tags, the Rust condition in Mesa, and the display and i2c parts that WTLIntelGfx leaves out. The line counts and the KPI comparison were not checked a second time.

## Recommendation
Port i915 by **route B** (drm-kmod + FreeBSD LinuxKPI + the BSD-2 shim of WTLIntelGfx), but **do not start with it**:
1. First, a very small Eden-original driver on top of the firmware framebuffer: find 8A56, map BAR0, read registers, set
   backlight PWM. It needs no DRM, firmware or compat layer (the C idea, cut down). Do not write a separate mode-setting driver.
2. Then B, with display off first (GT bring-up), then display.
3. Keep A as the fallback. This changes the GPU track plan, which assumes OpenBSD.

Confidence: moderate. B wins only because a compat layer that already runs i915 on XNU exists. A is better on licence
cleanliness, version and tree size. Nobody has run either on Ice Lake under XNU.

## Comparison
| | A: OpenBSD drm | B: drm-kmod + LinuxKPI + WTL shim | C: own display-only driver |
|---|---|---|---|
| 8A56 in ID table | yes | yes | written by us |
| Compat layer on XNU | none exists, must write | exists, run on real Intel GPUs (not Gen11) | none needed |
| Import (.c) | ~394 files, 378k lines | ~368 files, 348k lines, plus LinuxKPI 50 files, 33k, plus shim 16k | 20 display files are ~60k lines if taken from i915 |
| GPL-only files | none found | a few, replaceable | none if chosen carefully |
| Linux level | 6.18 LTS | 6.14 | any |
| Rendering | yes | yes | no |
| Relative effort | large | medium to large | small (backlight) / large (mode setting) |

## 1. Ice Lake support
- A: `sys/dev/pci/drm/include/drm/intel/pciids.h:588` lists 0x8A56 (INTEL_ICL_PORT_F_IDS); used by `i915/i915_pci.c:855` and
  `i915/display/intel_display_device.c:1480`.
- B: `include/drm/intel/pciids.h:590`, `drivers/gpu/drm/i915/i915_pci.c:856`, `display/intel_display_device.c:1438` (dk).
  WTL's README does not list Ice Lake. Whether its staged probe assumes Gen12+ is unverified.
- C: no source table needed.
- Display parts (same code in A and B): `intel_combo_phy.c`, `intel_ddi.c`, `intel_ddi_buf_trans.c`, `intel_dpll_mgr.c`,
  `intel_cdclk.c`, power wells, `intel_dp*.c`, `intel_pps.c`, `intel_backlight.c`, `intel_bios.c` (VBT), `intel_opregion.c`,
  and the PCH: `soc/intel_pch.c` finds it by walking ISA bridges (`pci_get_class`), so the compat layer must expose 00:1f.0.
  Backlight on this PCH is the `cnp_*` PWM code in `intel_backlight.c` (or DPCD AUX, depending on the panel's VBT).
- Render: Gen11 uses **execlists**. `gt/uc/intel_uc.c` sets `enable_guc = 0` below Gen12, in both trees. So GuC and HuC
  blobs are **not needed** by default (`icl_guc_70.1.1`, `icl_huc_9.0.0` are only used if enabled).
- DMC (`i915/icl_dmc_ver1_09.bin`, display power states) is **optional**: on failure the driver logs "Disabling runtime
  power management" and continues (`display/intel_dmc.c`, dk lines 1043-1120). Wanted for good battery life.
- Blob licence: redistributable, binary only, no reverse engineering (linux-firmware `LICENSE.i915`, gitlab kernel-firmware).

## 2. Size and kernel interfaces
Line counts are `wc`-style counts of source in the trees above.
- A (`sys/dev/pci/drm/files.drm`, without amd/radeon/apple): drm core 75 files/71k; i915 display 130/162k; other i915
  164/121k; ttm 13/8k; display helpers 7/14k; scheduler 3/2k. Headers: i915 453 files/57k; include 461/64k.
  Compat: `drm_linux.c` 4,186 lines and `include/linux` 280 files/13k, all calling OpenBSD APIs.
  - Heuristic count: that layer calls about 230 names not defined in the drm tree (some are compiler builtins).
  - Families: memory (uvm, `uao_*` for GEM, pmap, pool, malloc), bus_dma, bus_space, locks (mtx, rwlock), sleep/wakeup,
    taskq, timeouts, PCI config and interrupts, AML (`aml_evalnode`, notify), i2c (`iic_exec`), firmware load, file
    descriptors, wsdisplay/rasops console, backlight hooks.
  - dma-buf and fences live in `drm_linux.c` and `dma-resv.c`.
- B (module Makefiles; conditional debug files not counted): i915 273/261k; drm 75/77k; ttm 12/6k; dma-buf 8/3k.
  - LinuxKPI (fbsd `sys/compat/linuxkpi/common`): src 50 files/33k, include 310/41k; dk adds 18 files/3k.
  - It in turn needs FreeBSD kernel APIs: `docs/kpi-todo-baseline.txt` (398 lines of symbol names) shows the scale.
    wtl `shim/` supplies them (15.6k lines of code and headers, plus 6.3k generated).
  - **Gap:** `harness/score.py` skips LinuxKPI's `linux_i2c` and `linux_acpi` (LKPI_SKIP), and WTL boots i915 with display
    off (`docs/HOW-IT-WORKS.md`). i2c (EDID over DP AUX), ACPI/OpRegion and the whole display path are unproven in B too.
- C: PCI, BAR mapping, one interrupt, OpRegion/VBT read, DP AUX, IOFramebuffer. Cutting i915 display code out still
  drags in drm atomic state and `drm_i915_private`; the true minimum is **unverified** and probably not small.
  Intel's ICL PRMs are public (https://www.x.org/docs/intel/ICL/); their licence appears to be CC BY-ND (search result
  only, unverified). Write code from them, do not copy their text.

## 3. Reuse from WTLIntelGfx
| Path | Licence | Use |
|---|---|---|
| `shim/src/fbsd/*.c` (11 files), `shim/src/xnu/*.cpp` (6), `shim/include/**` | BSD-2 (top LICENSE, NOTICE; no per-file SPDX) | reuse; `xg_sched.c` also carries Concurrency Kit BSD-2 notice |
| `shim/gen/*.h` | FreeBSD BSD | reuse or regenerate |
| `harness/`, `tools/` | BSD-2 | reuse for compile and KPI checks |
| `xkpi/src/i915/*`, `xkpi/src/drm/xg_drm_nohelpers.c` | MIT | reuse: Linux bug fixes, GEM map ioctls, fence export |
| `xkpi/src/lkpi/linux_page.c`, `linux_schedule.c` | BSD-2 (as FreeBSD) | reuse; `linux_schedule.c` fixes a lost wake-up |
| `xkpi/include/uapi/linux/sync_file.h` | GPL-1.0+ with Linux-syscall-note | do not take |
| `xkpi/src/dmabuf/nmx_*.c`, `include/linux/{dma-buf,dma-fence-unwrap,sync_file}.h` | PolyForm NC | **exclude** |
| `userland/patches/*-macos.patch`, `tools/vkprobe.c`, `drmlist.c`, `fill.comp` | PolyForm NC (NullMoth) | **exclude** |
| `plugin/`, `kexts/XeGfxAccel`, `XeGfxAGDC`, `NMIntelFB` | PolyForm NC | **exclude** |
| `translator/` | LGPL-3.0, **Rust** | exclude |

**Functions missing after the exclusion:**
- `nmx_dma_buf.c`: dma_buf_{export, fd, get, put, attach, dynamic_attach, detach, pin, unpin, map_attachment(_unlocked),
  unmap_attachment(_unlocked), move_notify, begin_cpu_access, end_cpu_access, mmap, vmap(_unlocked), vunmap(_unlocked)},
  get_dma_buf, sync_file_{create, get_fence, get_name}.
- `nmx_dma_fence_unwrap.c`: dma_fence_unwrap_first, dma_fence_unwrap_next, __dma_fence_unwrap_merge.
- **All of these now exist under BSD text in current dk**: `drivers/dma-buf/{dma-buf,sync_file,dma-fence-unwrap}.c` and the
  `linuxkpi/bsd/include/linux` headers (Matt Macy; Beckhoff 2022-2026). WTL excluded the older GPL versions at its pinned
  `c16de0f`. So take current upstream, not WTL's replacements. Fit with WTL's shim is unverified.
- Userland: the Darwin port of Mesa and libdrm must be written by us. WTL's MIT `*-xegfx.patch` files apply on top of the
  excluded NullMoth patches, so they are a reference only.

## 4. macOS KPIs WTL uses, against EdenOS
- Kexts declared (`kext/Info.plist`): IOPCIFamily, AppleACPIPlatform 6.1, and kpi bsd/iokit/libkern/mach/unsupported.
- Symbol check (heuristic, shim sources against `Kernel/xnu/config/*.exports`): 42 of 52 wanted names are exported. The other
  10 are macros, inlines, method names or WTL's own helpers, plus `clock_get_calendar_absolute_and_microtime` (defined in
  xnu, not in the export lists). Covered: IOLib, IOLock, thread_call, devfs clone nodes, cdevsw, sysctl, select,
  OSKextRequestResource. A real link check is still needed.
- IOPCIFamily 2.9 is present, with MSI code (`IOPCIMessagedInterruptController.cpp`; EdenXHCIPort uses MSI).
- IOGraphics 576.1 and `IOGOPFramebuffer` are present. The new driver must hand over from IOGOPFramebuffer (not designed).
- IOACPIFamily is `com.apple.iokit.IOACPIFamily` (uACPI). There is **no AppleACPIPlatform** bundle: change the dependency.
- IOSurface is Eden's own 838-line `IOSurfaceRoot.cpp`. There is no IOAcceleratorFamily2 (only WTL's excluded Metal side
  needs it). Window server still opens IOVirtIOGPU directly (ticket GPU-6): needed for any route.
- `OSKextRequestResource` needs a user-space responder; whether EdenOS has one is unverified. Linking DMC into the kext
  avoids this (WTL does that for GuC).
- Since EdenOS owns the kernel, two WTL workarounds (no device mmap, no fd creation from kexts) could be fixed properly.

## 5. Licences
- A: a scan of every file under `sys/dev/pci/drm` found **no GPL-only file**. OpenBSD replaced GPL files with public-domain
  stubs (`display/drm_hdcp_helper.c`, `drm_panel_backlight_quirks.c`; no writeback or uncore_trace files). Many files are
  dual "GPL OR MIT" (ttm, some headers, apple/): take MIT. `drm_linux.c` is ISC. This helps `GPU-1`, but the scan only read
  SPDX lines and header text.
- B, GPL-only files in dk: `drm_gem_ttm_helper.c` and `.h` (GPL-2.0-or-later; in the ttm build), `drm_writeback.c`,
  `drm_panel_backlight_quirks.c`, `display/drm_hdcp_helper.c` (i915 calls its functions: needs stubs),
  `i915/intel_uncore_trace.c` (tracepoints), `include/drm/drm_format_helper.h`, i915 `selftests/*.h` (not built),
  `.gitignore`, two amd headers, `uapi/drm/amdxdna_accel.h`. OpenBSD's stubs or WTL's `xg_drm_nohelpers.c` can replace them.
- fbsd LinuxKPI: no GPL-only file found (a few are dual, take BSD).
- `drm/`, `ttm/`, `i915/`, `display/`, `scheduler/`, `include/` in both trees: mostly MIT (SPDX or full text), some ISC/HPND.
- Each import needs `_PROVENANCE` and a `LICENSES.md` row.
- `Docs/fleet/HARD-BLOCKERS.md:164` says drm-kmod is partly GPL-only: still true, but the set is now small.

## 6. User space: Mesa ANV and Rust
- ANV supports Gen11: `include/pci_ids/iris_pci_ids.h:131` has 0x8a56 (ICL GT1); `src/intel/vulkan/meson.build:172` still
  builds gfx "110"; `anv_physical_device.c:3075` rejects only Gen < 9.
- **ANV needs no Rust, at run time or build time.** `meson.build:942-950` adds the Rust language only for rusticl, nouveau
  Vulkan, panfrost, etnaviv tools and earthqaic. No `.rs` file under `src/intel`. (`rust_std` in `project()` is inert.)
- Build needs on the host: meson, ninja, Python, and `mesa_clc` with LLVM/Clang, libclc and SPIR-V tools (all C/C++).
  EdenOS's current Mesa 24.3.4 build uses `-Dllvm=disabled`; what ANV needs at that version is unverified.
- Rust appears only in WTL's `translator/` (Metal to SPIR-V; `userland` docs ask for rustup). Do not import it. No Rust was
  found in the kernel sources of A or B.
- ANV talks to i915 by ioctls on `/dev/dri`, so libdrm and Mesa need a Darwin port under any route.

## 7. Age and updates
- A: commits this month; tracks Linux 6.18 stable (commit log mentions 6.18.67/68, including reverts after crashes).
  Updates arrive merged and tested by OpenBSD; our cost is re-applying our XNU changes to one tree with inline `__OpenBSD__`
  edits (about 416 `#ifdef __linux__` / `#ifndef __linux__` / `#ifdef notyet` lines in i915). dk also edits i915:
  64 files mention `__FreeBSD__`.
- B: dk committed today but at Linux 6.14 (`linuxkpi_version.mk`: 61400). Three moving parts (dk, FreeBSD LinuxKPI, shim)
  that must match; WTL keeps whole-file copies (for example `intel_guc_submission.c`) that drift. WTL is young, mostly one
  author, "still a test driver", with one open panic. Fork the shim; do not depend on it.
- C: no upstream to follow; every new generation is our work.

## 8. Risks and first proof on the laptop
Common to all: the laptop has no recorded real boot yet (`P1-HW-1` open); ICL PCH and VBT handling; handover from the GOP
framebuffer; no serial port, so logs must survive a black screen. AGENTS.md requires drivers to compile for arm64 and
amd64, but both upstreams build i915 for x86 only: needs a stub on arm64 or a rule exception.

| Route | First proof that it works | Fails if | Effort |
|---|---|---|---|
| C-lite (do first) | From EdenOS on the laptop: read 8A56 config and registers, read OpRegion/VBT, change backlight; GOP picture stays | BAR or PWM access does not work | small |
| B | (host) compile drm+i915 for XNU with WTL's harness; (laptop) load with display off, run a store-dword batch on RCS0 by execlists, CPU reads it back, picture intact. No firmware needed | shim needs Gen12-only paths, or MSI/GGTT handling breaks on Gen11 | medium |
| A | (host) compile the same set against a new XNU backend; (laptop) same store-dword check | the backend (uvm objects, pmap, bus_dma) turns out to be a rewrite of GEM | large |
| C mode set | second modeset on the eDP panel from our code | link training, PLL or power-well sequence | large |

Decision gate before committing to B: the host compile plus display-off run. If the shim does not come up in a reasonable
medium effort, switch to A; the GT test is the same.

## Open questions
1. Do WTL's shim and its probe stages work with current dk (not the pinned `c16de0f`) and on Gen11?
2. Decision needed: is a fork of a young third-party shim acceptable as a base? (PolyForm parts are excluded either way.)
3. Can a LinuxKPI base also serve the later Nvidia and Apple work (`GPU-2`)? Likely helps, unverified.
4. Does the panel of the reference laptop use PWM or DPCD AUX backlight? Read the VBT on the laptop.
5. EdenOS kext loading of firmware, and IOGOPFramebuffer handover: not checked in detail.
