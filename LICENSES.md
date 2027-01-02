# Licenses

EdenOS has **no single project license**. The tree is a mosaic of
Apple, FreeBSD, and third-party components, each under its own terms.
This file is the index; the per-component `_PROVENANCE` files and
per-file license headers govern where they differ. Keep every notice
when redistributing any part of this tree.

EdenOS is derived from [ravynOS](https://github.com/ravynsoft/ravynos),
imported at `b78040a57`. Files written by the ravynOS authors keep their
original names and attribution.

| Component | License (SPDX) | Evidence |
|---|---|---|
| Kernel/XNU, `Kernel/Extensions/*`, libkmod | APSL-2.0 (some APSL-1.1) | `Kernel/_PROVENANCE`; `@APPLE_OSREFERENCE_LICENSE_HEADER` in sources |
| `Kernel/Extensions/IOACPIFamily/arch/i386/ACPICPU.{cpp,h}`, ported from `AppleI386CPU.{cpp,h}` (apple-oss-distributions/AppleI386GenericPlatform, tag `AppleI386GenericPlatform-5`, commit `42c1844c6f2fb19a9f00053778946bf9ba57f20c`) | APSL-1.1 | `Kernel/_PROVENANCE`; per-file license headers |
| FreeBSD VirtIO split queue, modern PCI transport and block driver: `Kernel/Extensions/IOVirtIOFamily/freebsd`, `Kernel/Extensions/IOVirtIOBlock/freebsd` (freebsd-src `23ad750008374f8906f1afb68acc1d2a2a24a5c5`) | BSD-2-Clause | `Kernel/Extensions/IOVirtIOFamily/_PROVENANCE`, `Kernel/Extensions/IOVirtIOBlock/_PROVENANCE`, and per-file copyright/license headers |
| Eden VirtIO IOKit bridges and VirtIO device drivers: `Kernel/Extensions/IOVirtIOFamily`, `Kernel/Extensions/IOVirtIOBlock`, `Kernel/Extensions/IOVirtIOGPU`, `Kernel/Extensions/IOVirtIOFS`, `Kernel/Extensions/IOVirtIOSound` (non-`freebsd/` files) | MPL-2.0 | `Kernel/Extensions/IOVirtIOFamily/_PROVENANCE`, `Kernel/Extensions/IOVirtIOBlock/_PROVENANCE`, and `SPDX-License-Identifier` headers |
| FreeBSD NVMe port in `Kernel/Extensions/IONVMEFamily` (`nvme*.c`, `nvme*.h`) with EdenOS IOKit/compat layer | BSD-2-Clause (FreeBSD copies); MPL-2.0 (EdenOS layer) | `Kernel/Extensions/IONVMEFamily/_PROVENANCE`; `SPDX-License-Identifier` and copyright lines in sources |
| FreeBSD USB stack and xHCI driver: `Kernel/Extensions/IOUSBFamily/freebsd`, and the parts ported from `stand/kshim` in `compat/`, `glue/` (freebsd-src `23ad750008374f8906f1afb68acc1d2a2a24a5c5`) | BSD-2-Clause / BSD-3-Clause | `Kernel/Extensions/IOUSBFamily/_PROVENANCE` and per-file copyright/license headers |
| FreeBSD Intel graphics stolen memory quirk and 8254 TSC measurement: `Kernel/xnu/osfmk/i386/{intel_stolen.c,intel_stolen_decode.h,intel_gfx_ids.h,tsc_pit.c}` (freebsd-src `a2ed92a9b1aa97bf2b4f5c926096952f79041ae0`) | BSD-2-Clause / BSD-3-Clause | `Kernel/_PROVENANCE` and per-file copyright/license headers |
| FreeBSD Fortuna random generator: `Kernel/Extensions/corecrypto/algorithms/fortuna` (freebsd-src `a2ed92a9b1aa97bf2b4f5c926096952f79041ae0`) | BSD-2-Clause | `Kernel/_PROVENANCE` and per-file copyright/license headers |
| Apple IOUSBFamily files in `Kernel/Extensions/IOUSBFamily/include` and `src` (those with Apple's license header; `USB.h` and `IOUSBLog.h` from apple-oss-distributions/IOUSBFamily tag `IOUSBFamily-560.4.2`, commit `aa1bde6708ab287ab8d5098287a957f5d34df372`) | APSL-2.0 | `Kernel/Extensions/IOUSBFamily/_PROVENANCE` and per-file license headers |
| Libraries: Libsystem, libdispatch, dyld, libpthread, CommonCrypto, libplatform, libmalloc, libnotify, Libinfo | APSL-2.0 | `Libraries/_PROVENANCE` |
| ICU (`Libraries/ICU`) | Unicode-3.0 | `Libraries/_PROVENANCE`, `Libraries/ICU/LICENSE` |
| libxml2, zlib, libiconv (BSD variants), OpenBSM | MIT / Zlib / BSD-2/3-Clause (per file) | `Libraries/<name>/LICENSE` |
| Developer toolchain: ld64, mig (`apple-oss-distributions/bootstrap_cmds`, tag `bootstrap_cmds-138`, commit c71d2d72f48995baaea76148f61002e5299841de) | APSL-2.0 | `Developer/Default.xctoolchain/_PROVENANCE` |
| cctools (`cctools-1022.2`, commit `97e467d9a983e279f8a2caf107bf3a8ede52c009`) | APSL-2.0 | `Developer/Default.xctoolchain/_PROVENANCE`; `Developer/Default.xctoolchain/cctools/APPLE_LICENSE` |
| Vendored LLVM/clang/lld (swiftlang llvm-project) | Apache-2.0 **WITH LLVM-exception** | `Developer/Default.xctoolchain/_PROVENANCE` |
| tapi | NCSA | `Developer/Default.xctoolchain/_PROVENANCE` |
| dtrace_ctf (`apple-oss-distributions/dtrace`, tag `dtrace-413`, commit 4e57fe5c4dcf71e455817e7f26fc1f68e6eb4fe2) | APSL-2.0 / APSL-1.1 / CDDL-1.0 / LGPL-2.1 (per file) | `Developer/Default.xctoolchain/_PROVENANCE` |
| unifdef 2.12 (`developer_cmds-89`, commit `e8d73a44a7539cfa8fdc5aa4f5634aaea020661a`) | BSD-2-Clause | `Developer/Default.xctoolchain/_PROVENANCE`; `Developer/Default.xctoolchain/unifdef/unifdef.c` |
| xar (`apple-oss-distributions/xar`, tag `xar-503`, commit 3efbc308e3699a4ab8258fd769f5853bae91a2dc) | BSD-3-Clause | `Developer/Default.xctoolchain/_PROVENANCE` |
| ravynOS.sdk headers (copyfile, CarbonHeaders, availability.h) | APSL-2.0 / Apache-2.0 | `Developer/ravynOS.sdk/_PROVENANCE` |
| BSD userland & libraries (`BSD/`) | BSD-2-Clause (FreeBSD lineage, per-file headers govern) | `SPDX-License-Identifier` comments in sources |
| `GNU/bin/bash` (+ readline) | GPL-3.0 | `GNU/bin/bash/COPYING` |
| `GNU/bin/dmidecode` | GPL-2.0 | `GNU/bin/dmidecode/LICENSE` |
| `contrib/libarchive` | BSD-2-Clause | `contrib/libarchive/COPYING` |
| `contrib/indium` (`darlinghq/indium`, commit `22e1a913525af3359973ad7e68d82c57799b0815`) | 0BSD | `contrib/indium/_PROVENANCE`, `contrib/indium/LICENSE` |
| `contrib/mslc` (`darlinghq/mslc`, commit `62d7cb873abc8200fd6dec67282692e6903b3fd7`) | MIT | `contrib/mslc/_PROVENANCE`, `contrib/mslc/LICENSE` |
| `contrib/mandoc` | ISC-style (see file) | `contrib/mandoc/LICENSE` |
| `Frameworks/Onyx2D/freetype` (FreeType 2.14.3) | FTL | `Frameworks/Onyx2D/freetype/_PROVENANCE`, `Frameworks/Onyx2D/freetype/docs/FTL.TXT` |
| `Libraries/HarfBuzz` (HarfBuzz 14.4.0) | MIT | `Libraries/HarfBuzz/_PROVENANCE`, `Libraries/HarfBuzz/COPYING` |
| `Libraries/libpcap` (libpcap 1.11.1) | BSD-3-Clause | `Libraries/libpcap/_PROVENANCE`, `Libraries/libpcap/LICENSE` |
| `SystemLibrary/Fonts` (Inter Variable, JetBrains Mono Variable, Source Serif 4 Variable, Liberation 2.1.5, DejaVu 2.37, Noto Sans Symbols 2, Noto Color Emoji COLRv1) | SIL OFL-1.1 / Bitstream Vera & Arev | `SystemLibrary/Fonts/_PROVENANCE` |
| Mesa 24.3.4 (`Zink`, `Venus` Vulkan 1.3 ICD `libvulkan_virtio.dylib`) & Khronos Vulkan C headers | MIT / Apache-2.0 | `tools/build-upstream-opengl.sh`, `tools/patches/mesa-24.3.4/vn_renderer_eden.c` |
| `Frameworks/Foundation`, `Frameworks/CoreServices` | Copyright-notice lists; per-file headers govern | `<dir>/LICENSE.txt` |
| DesignWare I2C (`Kernel/Extensions/EdenDesignWareI2C`, `IOACPIFamily/EdenDesignWareI2CACPI.cpp`), from OpenBSD `sys/dev/ic/dwiic*`, `sys/dev/acpi/dwiic_acpi.c`, `sys/dev/pci/{dwiic_pci.c,lpssreg.h}`, commit `856edbca5f7bed896a9209757efa0ad078091b80` (joshua stein) | ISC (EdenOS-original glue files: MPL-2.0) | `Kernel/_PROVENANCE`; file headers |
| HID over I2C (`Kernel/Extensions/EdenI2CHID`), from OpenBSD `sys/dev/i2c/ihidev.*` (joshua stein, ISC) and `sys/dev/hid/{hid,hidms}*` (The NetBSD Foundation, BSD-2-Clause), commit `856edbca5f7bed896a9209757efa0ad078091b80` | ISC, BSD-2-Clause (EdenOS-original glue files: MPL-2.0) | `Kernel/_PROVENANCE`; file headers |
| I2C bus (`Kernel/Extensions/EdenI2C/{i2cvar.h,i2c_io.h,i2c_exec.c}`), from OpenBSD `sys/dev/i2c`, same commit (Wasabi Systems, Inc.). Advertising: this product includes software developed for the NetBSD Project by Wasabi Systems, Inc. | BSD-4-Clause (EdenOS-original glue files: MPL-2.0) | `Kernel/_PROVENANCE`; file headers |
| Eden applications: Atlas (`CoreServices/Filer`), `Applications/Pulse`, `Applications/Beacon` | GPL-3.0-only with the EdenOS app exception | `LICENSES/GPL-3.0.txt`, `LICENSES/EdenOS-app-exception.txt`; file headers |
| `CoreServices/Filer`: parts of `FilerMain.m` from the ravynOS Filer (Jack Davenport) | BSD-2-Clause | `LICENSES/BSD-2-Clause-Filer.txt` |
| `Resources/Wallpapers/Eden Meadow.jpg` (photograph by `r.nial.bradshaw`) | CC-BY-2.0 | Attribution watermark in image; `Resources/Wallpapers/Eden Meadow.jpg` |
| `CoreServices/Filer/filer.png` | Imported unchanged from ravynOS; upstream terms, not GPL-3.0 | ravynOS `CoreServices/Filer/filer.png` |
| Intel PWM/VBT/PCH rules and `pciids.h` in `Kernel/Extensions/EdenBacklight` (from OpenBSD `sys/dev/pci/drm/i915/display/{intel_backlight.c,intel_backlight_regs.h,intel_bios.c,intel_vbt_defs.h,intel_opregion.c,intel_pch.c,intel_pch.h}` and `include/drm/intel/pciids.h`, commit `856edbca5f7bed896a9209757efa0ad078091b80`) | MIT (Intel) | `Kernel/Extensions/EdenBacklight/EdenBacklightLogic.h`, `EdenIntelBackend.cpp`, `EdenIntelIds.h`, `pciids.h`; `LICENSES/MIT.txt` |
| ACPI video rules (from OpenBSD `sys/dev/acpi/acpivout.c` rev 1.26 2024/04/13, Paul Irofti) | ISC | `Kernel/Extensions/EdenBacklight/EdenBacklightLogic.h`, `EdenAcpiBackend.cpp` (ISC notice and copyright) |
| ACPI video rules (from FreeBSD `sys/dev/acpica/acpi_video.c`, commit `23ad750008374f8906f1afb68acc1d2a2a24a5c5`, Taku Yamamoto) | BSD-2-Clause | `Kernel/Extensions/EdenBacklight/EdenBacklightLogic.h`, `EdenAcpiBackend.cpp`; `LICENSES/BSD-2-Clause.txt` |
| Eden-original code (files written in this fork, e.g. `tools/`, new kexts, Eden frameworks and probes) | MPL-2.0 | `LICENSES/MPL-2.0.txt`; `SPDX-License-Identifier: MPL-2.0` header |
| Other Eden-original code (files written in this fork, e.g. `tools/`, new kexts, Eden frameworks and probes) | MPL-2.0 | `LICENSES/MPL-2.0.txt`; `SPDX-License-Identifier: MPL-2.0` header |

## What this means for redistribution and rebranding

- A modified or renamed distribution of this tree remains under the
  per-component terms above. Renaming the product does not relicense
  anyone else’s code, and no downstream recipient may apply a single
  license (GPLv3 included) to the whole tree: the APSL components in
  particular are not GPL-compatible and may not be relicensed by
  downstream redistributors at all.
- Permissive components (BSD, MIT, Zlib, NCSA, Apache-2.0-with-
  exception) may be included in works under other licenses, but their
  notices and conditions travel with the files.
- APSL components: keep the license header in every file; when
  distributing modifications, honor APSL’s source-availability terms.
- Except for the three applications above, Eden-original files are MPL-2.0
  (file-level copyleft): anyone may use,
  modify and ship them, in any product; a shipped modified Eden file
  must have its source made available under MPL-2.0. Their own separate
  files stay under their own terms. Without the "Incompatible With
  Secondary Licenses" notice, so GPL projects can use them too.
- The three Eden applications are GPL-3.0-only: whoever ships one of them
  must offer the source of the whole application. The exception lets them
  link and ship with system libraries under other licenses. Do not move
  code from them into MPL-2.0 files without the maintainer's approval.
- Outside those applications, every new Eden file starts with
  `SPDX-License-Identifier: MPL-2.0`,
  then the contributor's name, email and the year, in the
  file's comment syntax ([CONTRIBUTING.md](CONTRIBUTING.md), "File
  header"). Files edited inside Apple, FreeBSD or
  other imported code keep their original license; never add MPL there.
- Outside contributions carry a sign-off (`git commit -s`) and are made
  under the [contributor terms](CONTRIBUTOR-TERMS.md).
- Rebranding checklist: change product-name strings, installer/volume
  names, and logos freely; do **not** rename Apple-compatibility paths
  (`/System/Library/…`, install names, Mach-O identifiers) — those are
  functional ABI, not branding. Do not use contributor names or marks
  to imply endorsement (BSD-3-Clause §3 for the ISO code; keep all
  other notices intact).
- `AGENTS.md` additionally forbids copying third-party GPL-licensed code
  into this tree as a project rule, independent of the legal analysis above.

When adding an imported component, add its `_PROVENANCE` entry and a
row above in the same commit.
