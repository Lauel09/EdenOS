# Research Track #52: XNU Kernel & `IOKit` Hardware Floor Architecture (`arm64` + `amd64`)

**Unified `ACPI`/`DeviceTree` Discovery, `IOPCIFamily` MSI-X/ECAM, Interrupts (`GICv3`/`x2APIC`), `IOMapper`/IOMMU-DMA, Kernel Power Management (`IOPMrootDomain`/Sleep/Battery/Thermal/DVFS) & `kxld`**

- **Status:** Read-Only Research Specification (Director Review Pending)
- **Target Architectures:** `arm64` (Apple Silicon / UEFI+DT / UEFI+ACPI SBSA / QEMU HVF) & `amd64` (`x86_64` ACPI laptops/desktops / QEMU TCG/KVM)
- **Scope Boundary (Zero Overlap):** Strictly covers the **XNU kernel & `IOKit` hardware/bus/interrupt/DMA/power/kxld floor**. Does **not** duplicate:
  - `Docs/research/baremetal-boot-installer-oobe-ota-architecture.md` (`P8-HW-*`: UEFI boot stub, installer, OOBE, OTA, leaf NIC/storage/Wi-Fi/BT/touchpad drivers)
  - `Docs/research/system-performance-boot-memory-compositor-architecture.md` (`P8-PERF-*`: `launchd` cold boot, `vm_compressor`/Jetsam, `SkyLightServer`, `dyld_shared_cache`)
  - `Docs/research/desktop-services-pboard-notifications-a11y-cups-power-architecture.md` (`P8-DSK-4`: userland `powerd`, `pmset`, `caffeinate`, `IOPMLib`)

---

## 1. Executive Summary

EdenOS's XNU kernel and `IOKit` tree already contain substantial Apple OSS (`APSL-2.0`) infrastructure—including `IOPCIFamily`'s `IOPCIMessagedInterruptController` (MSI/MSI-X), `IOPCIDevice::setPCIPowerState()` (`D0`–`D3`), `AppleVTD` (`vtd.c` Intel VT-d DMAR), `IOMapper`, `IODMACommand` (64-bit DMA + 32-bit bounce buffers), `IOPMrootDomain`, `IOPMPowerSource`, and `OSKext`/`kxld`. However, our `file:line` audit revealed **ten concrete, high-impact defects** that currently keep bare-metal portability, MSI-X, IOMMU, sleep/wake, battery reporting, and `arm64` dynamic kext loading broken or QEMU-bound:

1. **Zero AML Interpreter + Infinite Recursion in `IOACPIFamily`:** No ACPICA or uACPI exists in-tree. `ACPIPlatformExpert::validateObject()` and `evaluateObject()` (`Kernel/Extensions/IOACPIFamily/ACPIPlatformExpert.cpp:898-941`) contain a direct mutual recursion bug (`const OSSymbol*` → `const char*` → `const OSSymbol*`) that stack-overflows the kernel on any AML evaluation.
2. **1024-Byte ACPI Table Truncation:** `ACPIPlatformExpert::parseACPI()` (`ACPIPlatformExpert.cpp:526-592`) caps root table length and every SDT mapping to `1024` bytes (`:560, 573, 585`), silently dropping real-world `DSDT`, `SSDT`, `DMAR`, `MADT`, and `IORT` tables (>1 KiB), and rejects ACPI 1.0 `RSDT` (`:553`).
3. **Hard `i386`-Only Lock-In in `IOACPIFamily`:** `ACPIPlatformExpert.cpp`, `ACPICPU.cpp`, `ACPIRTC.cpp`, `EFINVRAM.cpp`, `IOACPIPlatformDevice.cpp`, and `util.cpp` directly include `<i386/...>` headers, execute raw x86 `inb`/`outb`/`lock cmpxchgl` inline assembly, hardcode QEMU/Bochs shutdown ports (`0x604`/`0xB004`/`0x4004`) instead of FADT `PM1a_CNT_BLK`, hardcode `"io-apic@0"`, and omit ARM64 MADT entries (`GICC`/`GICD`/`GICR`/`ITS`), `GTDT`, and `IORT`.
4. **Broken Multi-Segment ECAM & `MCFG` Plumbing:** `util.cpp:253-286` reads only `MCFG` entry 0, discards `segmentGroup`/`baseAddress`, and emits legacy `pci-bus-info` instead of `acpi-mcfg-base`/`start-bus`/`end-bus` expected by `ACPIPCIBridge.cpp:32-35`. `ACPIPCIBridge.cpp:54-92` maps/unmaps 4 KiB per config access and truncates offsets to `UInt8` (blocking PCIe extended config `0x100..0xFFF`).
5. **Inert `arm64` PCIe Capabilities, Bridges & MSI-X:** `EdenPCIECAMBridge.cpp:355-359, 414-419` scans only Bus 0 and leaves `IOPCIDevice::reserved` zeroed (disabling PCIe PM, MSI/MSI-X, ASPM, and secondary bridges). Meanwhile, `IOPCIMessagedInterruptController.cpp:461` calls `gIOPlatformGetMessagedInterruptAddressKey`, which is unimplemented on both `amd64` (`ACPIPlatformExpert.cpp:740-764`) and `arm64`, and caps MSI vectors to 1 unless `SUPPORT_MULTIPLE_MSI` is defined (`:433`).
6. **`arm64` GICv3 Drops All Device SPIs & Lacks ITS/GICv2:** `Kernel/xnu/pexpert/arm/pe_gicv3.c:215-239` dispatches only timer PPI and SGIs; every SPI (`intid >= 32`) is counted and EOI'd with zero `IOInterruptController` dispatch. `pe_gicv3_map_from_dt()` (`:242-282`) parses DT only (no ACPI MADT GICD/GICR/ITS).
7. **IOMMU (`IOMapper`) Unreachable / Incomplete:** Apple's `AppleVTD` (`Kernel/Extensions/IOPCIFamily/vtd.c`) is compiled into `IOPCIBridge.cpp:204`, but fails to activate because `DMAR` (>1 KiB) is dropped by `ACPIPlatformExpert`, `vtd.c:697` requires CPUID `SMEP|SMAP` (failing on default QEMU TCG), and `vtd.c:314` rejects caching-mode vIOMMUs. Neither `AMD-Vi` (`IVRS`) nor `ARM SMMUv3` (`IORT`/DT) exists.
8. **Missing Sleep/Battery/Thermal/DVFS Hardware Backing:** `IOPMrootDomain` and `IOPMPowerSource` are present in XNU, but zero hardware battery/AC/thermal/CPPC kexts exist. `ACPICPU.cpp:166-178` has empty `startCPU()`/`quiesceCPU()`/`haltCPU()` stubs; `pe_psci.c:26-29, 77-115` implements only `PSCI_VERSION`/`FEATURES`/`CPU_ON` (missing `CPU_SUSPEND`, `SYSTEM_SUSPEND`, `SYSTEM_OFF`, `SYSTEM_RESET`, and ACPI FADT PSCI conduit discovery).
9. **Broken `arm64` Runtime `kxld` Linking:** `MASTER.arm64.qemu_virt` omits `CONFIG_KXLD` (panicking in `kxld_stubs.c:55-68`), `OSKext.cpp:981` `#error`s if `CONFIG_KXLD` is enabled on `arm64`, and `kxld_reloc.c:1720-1765` only implements `ARM64_RELOC_BRANCH26` and `ARM64_RELOC_UNSIGNED`—missing `PAGE21`, `PAGEOFF12`, `GOT_LOAD_PAGE21`, `GOT_LOAD_PAGEOFF12`, `POINTER_TO_GOT`, `ADDEND`, `SUBTRACTOR`, and `BRANCH26` veneer/trampoline islands (>128 MiB overflow).
10. **FREEDOM Entitlement Gate on Owner Kexts:** `OSKext::loadExecutable()` and `IOUserClient.cpp:5587-5593` (`is_io_catalog_send_data`) gate non-kernel callers on `kOSKextManagementEntitlement` (silently faking success in `is_io_catalog_send_data` if missing), and `OSKext::resolveDependencies()` restricts `com.apple.kpi.private` to `com.apple.`/`com.edenos.` prefixes—requiring explicit root/owner-permissive FREEDOM alignment so unsigned owner kexts always load cleanly.

### Recommended Architecture
Adopt a **Unified Platform Discovery + Permissive Upstream Floor**:
- **ACPI Engine:** Integrate upstream **uACPI (`MIT`)** or **ACPICA (`20260930` / `20261217`, dual `BSD-3-Clause`)** (see Director Decision #1) into `IOACPIFamily` behind a portable OSAL (`uacpi_kernel_*` / `AcpiOs*`), cleanly split into arch-neutral ACPI core + `i386` and `arm64` platform backends so `arm64` natively supports both **DeviceTree** (QEMU/Apple Silicon/SBCs) and **ACPI 6.4+ SBSA** (ARM64 laptops/servers) without duplicating leaf drivers.
- **PCIe & Interrupts:** Unify `arm64` (`EdenPCIECAMBridge` → full `IOPCIBridge`/`IOPCIConfigurator` bridge) and `amd64` (`ACPIPCIBridge`) on persistent multi-segment ECAM mappings, full 64-bit BAR + bridge window allocation, `SUPPORT_MULTIPLE_MSI=1`, and platform MSI address providers backed by **GICv3-ITS / GICv2m** (`arm64`) and **x2APIC / LAPIC** (`amd64`). Expose a real `AppleARM64GICInterruptController` (`IOInterruptController`) for SPI/LPI dispatch.
- **DMA / IOMMU:** Keep `IODMACommand` 64-bit + 32-bit bounce buffers as the universal safe baseline; unblock `AppleVTD` (`DMAR`) on `amd64` with passthrough fallback when no hardware IOMMU is present, followed by `AMD-Vi` (`IVRS`) and `ARM SMMUv3` (`IORT`/DT) subclasses of `IOMapper`.
- **Power / Battery / Thermal / DVFS:** Wire `IOPMrootDomain` directly to ACPI `S3`/FADT (`amd64`) and `PSCI` (`arm64`), add a thin `EdenACPIPowerSource` (`IOPMPowerSource` subclass) publishing exact Apple IORegistry keys for `powerd`/`pmset`, and add local-only ACPI Thermal Zone + CPPC/HWP/SCMI frequency control.
- **Dynamic Kexts (`kxld`):** Enable `CONFIG_KXLD` on `arm64`, complete the missing AArch64 Mach-O relocations + `BRANCH26` stub islands in `kxld_reloc.c`, and enforce FREEDOM-compliant root-owner kext loading (zero SIP/AMFI/notarization kills).

### Key Director Decisions Needed
1. **AML Interpreter Selection (`P8-KERN-1`):** Choose **uACPI (`MIT`, pure C99, ~35 KLOC)** vs. **ACPICA (`20260930` / `20261217`, dual `BSD-3-Clause` / `GPL-2.0-only`, ~250 KLOC)**. *Recommendation:* **uACPI (`MIT`)** for `P8-KERN-1` speed, minimal kernel footprint, and clean license hygiene (avoids ACPICA Issue #1285 legacy Intel-BSD header cleanup on 14 files), with an `IOACPIFamily` internal boundary that keeps ACPICA as an easy drop-in if exotic OEM AML ever demands it.
2. **Default IOMMU Policy (`P8-KERN-3`):** **Strict DMA isolation on real hardware with automatic passthrough fallback on QEMU/no-IOMMU** (recommended), vs. opt-in via boot-arg `iommu=1` during Phase 8 bring-up.
3. **ARM64 `kxld` Scope (`P8-KERN-5`):** Enable full runtime `kextload` (`CONFIG_KXLD=1` + `VM_MAPPED_KEXTS=1` on `arm64`) alongside prelinked `kernelcache` (recommended for FREEDOM & developer ergonomics), vs. prelinked-only `arm64` kernelcache.
4. **`S0ix` Modern Standby Timing (`P8-KERN-4`):** Ship **ACPI `S3` (`amd64`) + `PSCI SYSTEM_SUSPEND` (`arm64`) + `S0` idle-suspend** first in `P8-KERN-4`, deferring full `S0ix` LPS0 (`_DSM` UUID `c4eb40a0-6cd2-11e2-bcfd-0800200c9a66`) to post-Phase-8 bare-metal laptop tuning.

---

## 2. Codebase Audit (`file:line` Grounding)

### Pillar 1: Unified `ACPI` (`IOACPIFamily`) & `DeviceTree` (`IOPlatformExpert`)

| File & Lines | Observed State / Defect | Impact (`arm64` / `amd64`) |
| :--- | :--- | :--- |
| `Kernel/Extensions/IOACPIFamily/ACPIPlatformExpert.cpp:40,45-46` | Unconditional `#include <pexpert/i386/boot.h>`, `<i386/cpuid.h>`, `<pexpert/i386/protos.h>`. | Blocks compiling `IOACPIFamily` on `arm64`. |
| `ACPIPlatformExpert.cpp:85-103, 128-145` | `e5ReadNative`/`e5WriteNative` execute raw x86 `inb`/`outb`/`inw`/`outw` port I/O. | `amd64`-only; fatal on `arm64` (MMIO-only). |
| `ACPIPlatformExpert.cpp:192-196` | `e5FindSMBIOS()` scans hardcoded OVMF 2 GiB physical window `0x7f000000..0x80000000` and legacy `0xf0000..0x100000`. | Violates zero-hardcoding rule; fails on real UEFI systems where SMBIOS sits anywhere in RAM (should read UEFI `EFI_SMBIOS3_TABLE_GUID`). |
| `ACPIPlatformExpert.cpp:432-437, 454-458` | Inline x86 asm `outb $0x21`/`$0xa1` disabling 8259 PIC; hardcodes `rtc`, `nvram`, `ps2controller` nubs. | `arm64` incompatible; creates phantom PS/2 devices on modern laptops/ARM64. |
| `ACPIPlatformExpert.cpp:526-592` | `parseACPI()` checks `memcmp(xsdt->signature, "XSDT", 4)` (`:553`, rejecting ACPI 1.0 `RSDT`), caps `rootLength <= 1024` (`:560`), maps every SDT as `1024` bytes (`:573-586`), and drops any table with `p->length > 1024` (`:585`). | **Critical:** Silently drops `DSDT`, `SSDT`, `DMAR`, `IORT`, and multi-CPU `MADT` tables on real hardware and QEMU. |
| `ACPIPlatformExpert.cpp:645-652` | `e5CompareAndSwap32()` uses x86 inline asm `lock; cmpxchgl`. | Unnecessary; XNU provides `OSCompareAndSwap()`. |
| `ACPIPlatformExpert.cpp:898-941` | `validateObject(dev, const OSSymbol*)` calls `validateObject(dev, const char*)` which converts back to `OSSymbol` and calls `validateObject(dev, const OSSymbol*)`. Identical mutual recursion in `evaluateObject()` (`:918-941`). | **Critical:** Instant kernel stack overflow whenever any driver (e.g., `IOPCIDevice::_PS0`/`_PS3`, `_PRT`, `_CRS`) evaluates AML. |
| `ACPIPlatformExpert.cpp:1098-1119` | `setDevicePowerState()` and `setDeviceWakeEnable()` return `kIOReturnUnsupported`; `getDevicePowerState()` hardcodes `kIOACPIDevicePowerStateD0`. | Breaks ACPI device power transitions and wake GPE arming. |
| `ACPIPlatformExpert.cpp:1135-1155` | `handleInterrupt()` hardcodes `"io-apic@0"` and calls `lapic_end_of_interrupt()`. | Breaks multi-IOAPIC `amd64` systems and `arm64` GIC. |
| `ACPIPlatformExpert.cpp:1314-1370` | `getMachineName()` returns `"x86"`; `handlePEHaltRestart()` uses x86 port `0xCF9` for reboot and hardcoded QEMU/Bochs/VBox ports `0x604`/`0xB004`/`0x4004` for halt, ignoring FADT `PM1a_CNT_BLK` & `RESET_REG`. | Fails to power off real `amd64` bare metal; completely unusable on `arm64`. |
| `Kernel/Extensions/IOACPIFamily/util.cpp:150-247` | `parseAPIC()` parses MADT types `0` (LAPIC), `1` (IOAPIC, hardcoding `Destination APIC ID = 0`, `Base Vector = gsi_base + 0x40`), `2` (ISO), `4` (NMI), `9` (x2APIC). Zero ARM64 types `11`–`15` (`GICC`/`GICD`/`GIC MSI`/`GICR`/`ITS`), zero `GTDT`/`IORT`/`SPCR`. | Cannot discover `arm64` GICv3/ITS/timers via ACPI; pins all `amd64` IRQs to CPU 0. |
| `Kernel/Extensions/IOACPIFamily/util.cpp:253-286` | `parseMCFG()` reads only `entry[0]` (`// FIXME: handle multiple entries`), discards `segmentGroup`/`baseAddress`, and publishes legacy `pci-bus-info` (`configMethod1/2=true`) instead of `acpi-mcfg-base`/`start-bus`/`end-bus`. | Breaks PCIe ECAM on `amd64` (mismatch with `ACPIPCIBridge.cpp:32-35`). |
| `Kernel/Extensions/IOACPIFamily/ACPIPCIBridge.cpp:54-92, 114-118` | Maps/unmaps a 4 KiB `IOMemoryDescriptor` on every single config read/write; `UInt8 offset` blocks extended config (`0x100..0xFFF`); ignores PCI segment; `ioDeviceMemory()` returns `NULL`. | Severe latency + breaks PCIe extended capabilities (AER, SR-IOV, LTR, ACS). |
| `ACPICPU.cpp:28-29, 166-178`, `ACPIRTC.cpp:9, 71-86`, `EFINVRAM.cpp:11-13, 127-196`, `IOACPIPlatformDevice.cpp:474-514` | Direct `<i386/...>` / `<architecture/i386/pio.h>` includes; CMOS `0x70`/`0x71`; x64 MS-ABI `pal_efi_call_in_64bit_mode`; `ACPICPU::startCPU()` returns `KERN_FAILURE`, `quiesceCPU()`/`haltCPU()` empty. | `i386`-only lock-in across all leaf ACPI nubs; no CPU power/state control. |
| Tree-wide (`*acpixf*`, `*uacpi*`) | **0 matches** in `/Users/ariya/eden-os/EdenOS`. | No AML interpreter or ACPI namespace manager exists in-tree. |

### Pillar 2: `IOPCIFamily` — ECAM, 64-Bit BARs, MSI / MSI-X, Bridges & Power States

| File & Lines | Observed State / Defect | Impact (`arm64` / `amd64`) |
| :--- | :--- | :--- |
| `Kernel/Extensions/IOPCIFamily/Makefile:11-18, 53-71` | Compiles Apple `IOPCIBridge`, `IOPCIDevice`, `IOPCIConfigurator`, `IOPCIRange`, `IOPCIMessagedInterruptController`; compiles `EdenPCIECAMBridge.cpp` on `arm64` only. | Divergent root-bridge implementations between `arm64` and `amd64`. |
| `Kernel/Extensions/IOPCIFamily/EdenPCIECAMBridge.cpp:355-359` | `probeBus()` scans Bus 0 only (`// Secondary buses behind PCIe bridges are not rescanned`). | Any device behind a PCIe Root Port / switch (NVMe, USB4, GPU on real boards) is invisible on `arm64`. |
| `EdenPCIECAMBridge.cpp:414-419` | Explicitly leaves `IOPCIDevice::reserved` (`headerType`, `powerCapability`, `msi`, `expressCapability`) zeroed ("PM, MSI and PCIe ASPM stay inert"). | Disables MSI/MSI-X, PCIe `D0`–`D3`, and ASPM on `arm64`. |
| `EdenPCIECAMBridge.cpp:421-452` | INTx only via DT `interrupt-map`; notes SPI enable/routing requires arm64 `IOInterruptController` + `pe_gicv3` SPI API. | PCIe interrupts cannot fire on `arm64` without GIC SPI + MSI-X wiring. |
| `Kernel/Extensions/IOPCIFamily/IOPCIMessagedInterruptController.cpp:371-600` | Full Apple MSI + MSI-X table/PBA mapping and vector allocator is in-tree. **Two blockers:** (1) `:433` `#if !defined(SUPPORT_MULTIPLE_MSI)` caps per-function vectors to 1; (2) `:461` calls `gIOPlatformGetMessagedInterruptAddressKey`, which is **unimplemented** on both `amd64` (`ACPIPlatformExpert.cpp:740-764`) and `arm64`. | Multi-queue NVMe, VirtIO-net/blk, and modern NICs cannot allocate MSI-X vectors. |
| `Kernel/Extensions/IOPCIFamily/IOPCIDevice.cpp:178-246, 370-505` | Full Apple `IOPCIDevice::attach()` (`PMinit` → `joinPMtree`), `powerStateWillChangeTo()`, and `setPCIPowerState()` (ACPI `_PS0`–`_PS3` + PMCSR `D0`–`D3` + PME wake reason) are in-tree and functional. | Blocked solely by `EdenPCIECAMBridge` zeroing `reserved->powerCapability` (`arm64`) and `ACPIPlatformExpert::evaluateObject` infinite recursion (`amd64`). |
| `Kernel/Extensions/IOPCIFamily/IOPCIBridge.cpp:204, 414, 500` | `#include "vtd.c"` compiles Apple's `AppleVTD` directly into `IOPCIBridge` when `ACPI_SUPPORT=1`, calling `AppleVTD::install()`. | Blocked by `ACPIPlatformExpert` 1024-byte `DMAR` truncation and `vtd.c` CPUID/caching-mode checks (see Pillar 3). |

### Pillar 3: Interrupt Controllers, Timers & `IOMapper` / DMA-IOMMU Safety

| File & Lines | Observed State / Defect | Impact (`arm64` / `amd64`) |
| :--- | :--- | :--- |
| `Kernel/xnu/pexpert/arm/pe_gicv3.c:215-239` | `pe_gicv3_irq_handler()` routes timer PPI (`gGicTimerPpi`, default 30) → `rtclock_intr` and SGI (`<= 15`) → `cpu_signal_handler`, but **every SPI (`intid >= 32`)** only increments `gGicSpiCount` and EOIs. | **Critical:** Zero device interrupts (PCIe, VirtIO, UART, USB) can be dispatched to `IOKit` drivers on `arm64`. Zero GICv3-ITS (LPIs `>= 8192`), zero GICv2m, zero GICv2 fallback. |
| `Kernel/xnu/pexpert/arm/pe_gicv3.c:242-282` | `pe_gicv3_map_from_dt()` discovers GICD/GICR strictly from DeviceTree `arm,gic-v3`. | Fails on UEFI+ACPI `arm64` systems (must parse MADT GICD/GICR/GICC/ITS). |
| `Kernel/xnu/osfmk/arm64/machine_routines.c:1907, 1944` | Uses ARM Generic Timer `CNTP_TVAL_EL0` (physical one-shot decrementer). | Good tickless baseline; needs `GTDT` (ACPI) + DT `arm,armv8-timer` PPI discovery (EL1 phys vs virt timer `CNTV_TVAL_EL0` under hypervisors). |
| `Kernel/Extensions/AppleAPIC/AppleAPIC.cpp:538` | `if (apicID > 255) return kIOReturnBadArgument;` (8-bit physical APIC ID cap); `util.cpp:200` pins all IOAPIC entries to LAPIC 0. | Breaks >255-ID x2APIC systems and prevents SMP IRQ balancing. |
| `Kernel/xnu/osfmk/i386/lapic_native.c:260-280`, `rtclock_native.c:153-178`, `hpet.c:205` | XNU already includes `x2apic_ops` (gated by `-x2apic` unless firmware pre-enabled), `rtc_timer_tsc_deadline` (auto-enabled via CPUID), and `hpet_init()` fallback. | Solid `amd64` timer/LAPIC foundation; needs x2APIC auto-enable when CPUID + MADT type 9 present and `IOAPIC` destination routing via `x2APIC` / interrupt remapping. |
| `Kernel/xnu/iokit/Kernel/IOMapper.cpp:47, 91-196` & `IODMACommand.cpp:333-340, 478, 630-634, 845-944` | Full Apple `IOMapper` base class (`gSystem`, `copyMapperForDevice`, `iovmMapMemory`/`iovmInsert`) and `IODMACommand` 64-bit DMA walker + 32-bit bounce-buffer double-buffering (`!fMapper && fNumAddressBits < 64`). | Production-ready DMA abstraction; only needs hardware `IOMapper` subclasses wired up. |
| `Kernel/Extensions/IOPCIFamily/vtd.c:314, 697` & `dmar.h` | Apple's `AppleVTD` (Intel VT-d DMAR + Queued Invalidation + Interrupt Remapping) is in-tree, but `:697` requires CPUID `SMEP|SMAP` (aborting on default QEMU TCG) and `:314` rejects `unit->caching || !unit->qi` (aborting on QEMU `intel-iommu,caching-mode=on`). Zero `AMD-Vi` (`IVRS`) and zero `ARM SMMUv3` (`IORT`/DT). | Hardware IOMMU never activates today on QEMU or AMD/ARM64 platforms. |

### Pillar 4: Kernel Power Management (`IOPMrootDomain`, Sleep/Wake, Battery, Thermal, DVFS)

| File & Lines | Observed State / Defect | Impact (`arm64` / `amd64`) |
| :--- | :--- | :--- |
| `Kernel/xnu/iokit/Kernel/IOPMrootDomain.cpp:2723, 3253-3307, 3513-3566, 6517-6522, 7543-7595` | Full Apple `IOPMrootDomain` power-tree state machine (`kIOMessageCanSystemSleep`, `kIOMessageSystemWillSleep`, `kIOMessageSystemHasPoweredOn`, `IOAllowPowerChange`, `kIOPMThermalLevelWarningKey`) is in-tree. | Ready to couple to userland `powerd` (`P8-DSK-4`), but has no working platform sleep/wake/thermal/battery providers underneath it. |
| `Kernel/xnu/iokit/Kernel/IOPMPowerSource.cpp:44-295` | Full Apple `IOPMPowerSource` base class is in-tree, publishing all macOS battery keys and calling `messageClients(kIOPMMessageBatteryStatusHasChanged)` (`:192`). | **Zero** hardware subclasses exist in `Kernel/Extensions/` (no ACPI CMBAT/AC adapter, no ARM64 DT/EC battery). |
| `Kernel/xnu/pexpert/arm/pe_psci.c:26-29, 77-115` | Only implements `PSCI_VERSION` (`0x84000000`), `PSCI_FEATURES` (`0x8400000A`), and `PSCI_CPU_ON` (`0xC4000003`) via DT `/psci` node. `pe_init.c` has no `PE_halt_restart` hook. | `arm64` cannot cleanly `SYSTEM_OFF`, `SYSTEM_RESET`, `CPU_SUSPEND`, or `SYSTEM_SUSPEND`, nor discover PSCI conduit (`HVC` vs `SMC`) from ACPI FADT `ARM_BOOT_ARCH`. |
| `Kernel/Extensions/IOACPIFamily/ACPICPU.cpp:166-178` | `startCPU()` returns `KERN_FAILURE`; `quiesceCPU()`/`haltCPU()` empty; zero `_PSS`/`_PCT`/`_CPC` (CPPC), Intel HWP, AMD CPPC, or ACPI Thermal Zone (`_TZ_`/`_TMP`/`_CRT`) parsing. | No CPU frequency scaling (DVFS), no C-state/P-state management, and no thermal pressure feed to `IOPMrootDomain`. |

### Pillar 5: `kxld` / `OSKext`, `IOUserClient` IPC & FREEDOM Compliance

| File & Lines | Observed State / Defect | Impact (`arm64` / `amd64`) |
| :--- | :--- | :--- |
| `Kernel/xnu/libkern/kxld/kxld_reloc.c:1665-1780` | `arm64_reloc_has_got()` (`:1685-1689`) returns `TRUE` for `GOT_LOAD_PAGE21`/`PAGEOFF12`, **yet `arm64_process_reloc()` (`:1720-1765`) ONLY implements `ARM64_RELOC_BRANCH26` and `ARM64_RELOC_UNSIGNED`**. Missing `PAGE21`, `PAGEOFF12`, `GOT_LOAD_PAGE21`, `GOT_LOAD_PAGEOFF12`, `POINTER_TO_GOT`, `ADDEND`, `SUBTRACTOR`, and `BRANCH26` veneer/trampoline generation (`:1727-1729` hard-fails with `kKxldLogRelocationOverflow` if `|target - pc| >= 128 MiB`). | **Critical:** Any real `arm64` kext fails to link at runtime. |
| `Kernel/xnu/config/MASTER:523`, `MASTER.x86_64:43`, `MASTER.arm64.qemu_virt` & `kxld_stubs.c:55-68` | `CONFIG_KXLD` is enabled on `x86_64` but omitted on `arm64`, causing `kxld_stubs.c` to `panic("called in kernel without kxld support")`. | Runtime `kextload` panics on `arm64`. |
| `Kernel/xnu/libkern/c++/OSKext.cpp:981` | `#if CONFIG_KXLD` has `#if (__arm__ || __arm64__) #error CONFIG_KXLD not expected for this arch #endif`; `VM_MAPPED_KEXTS` is `0` on `arm64` (`:101`). | Prevents enabling `CONFIG_KXLD` on `arm64` until `removeKextBootstrap()` and `OSKext_protect`/`OSKext_wire` support VM-mapped kexts on `arm64`. |
| `OSKext.cpp` (`loadExecutable`, `resolveDependencies`, `:3460, 3651, 4860`) & `IOUserClient.cpp:5587-5593` | Zero `csr_check` or code-signing kills in `OSKext.cpp` (good). However: (1) `loadExecutable()` and `is_io_catalog_send_data()` (`IOUserClient.cpp:5587-5593`) require `kOSKextManagementEntitlement` for non-kernel callers (silently returning fake success in `is_io_catalog_send_data` if unentitled); (2) `resolveDependencies()` restricts `com.apple.kpi.private` to `com.apple.`/`com.edenos.` prefixes; (3) `CONFIG_MACF` hooks `mac_kext_check_{load,unload,query}`. | Must allow `uid == 0` (root owner) to load/unload unsigned kexts without Apple entitlements (FREEDOM policy), while keeping `OSKext`/IOKit ABI intact. |
| `Kernel/xnu/iokit/Kernel/IOUserClient.cpp:5859-5900` | Modern `externalMethod()` validates `checkScalarInputCount`/`checkStructureInputSize`/`checkScalarOutputCount`/`checkStructureOutputSize` against `IOExternalMethodDispatch`; legacy `shim_io_connect_method_*` truncates 64-bit scalars via `ARG32()`/`SCALAR32()`. | Clean modern ABI; new drivers/userclients must exclusively use `IOExternalMethodDispatch` with explicit bounds checks. |

---

## 3. Apple/macOS Mechanism Analysis

### 3.1 Unified `IOPlatformExpert` Registry Contract (`ACPI` + `DeviceTree`)
macOS drivers do not care whether a machine booted from DeviceTree (`IODTPlane`) or ACPI (`IOACPIPlane`)—they match against normalized `IOService` nubs and standard `IORegistry` properties:
- **Platform Root:** `IOPlatformExpertDevice` exposes `model`, `compatible`, `serial-number` (local SMBIOS/DT only), `IOPlatformUUID`, and `IOPlatformArgs`.
- **Dual-Mode `arm64` Discovery Rule:** At early boot (`PE_init_platform` / `IOPlatformExpert::configure`), check UEFI Configuration Tables for `EFI_ACPI_20_TABLE_GUID` (RSDP) vs. flattened DeviceTree (`DTB` / `EFI_DTB_TABLE_GUID`):
  - If **DTB is present** (QEMU `virt`, Apple Silicon, ARM64 SBCs): populate `gIODTPlane` via `IODeviceTreeSupport`, discover GICv3/v2, Generic Timer, PSCI, and `pci-host-ecam-generic` from DT.
  - If **ACPI 6.4+ is present** (SBSA ARM64 laptops/servers, all `amd64` UEFI machines): instantiate `EdenACPIPlatformExpert` (`IOACPIPlatformExpert` subclass), parse `XSDT`/`RSDT` without arbitrary size caps, and populate `gIOACPIPlane` + synthesized `gIODTPlane` properties (`pci-bus-number`, `interrupt-controller`, `reg`) so `IOPCIFamily` and leaf drivers work identically on both paths.
  - **Fallback order:** Firmware table (ACPI or DT) → documented QEMU default fallback *only* when firmware provides neither, with an explicit boot-log warning.

### 3.2 `IOPCIFamily` Multi-Segment ECAM, 64-Bit BARs & MSI-X Contract
- **ECAM (`MCFG` / DT `pci-host-ecam-generic`):** Each host bridge represents one PCI segment (`segmentGroup`, `startBus..endBus`, `ecamBase`). Map the ECAM window (`(endBus - startBus + 1) * 1 MiB`) **once** during bridge `start()` as `kIOMapInhibitCache` (Device-nGnRnE on `arm64`, UC on `amd64`) so `configRead`/`configWrite` and `extendedConfigRead`/`extendedConfigWrite` (`0x000..0xFFF`) are single pointer accesses with zero per-call VM churn.
- **64-Bit Prefetchable BARs & Bridges:** Route `EdenPCIECAMBridge` (`arm64`) through Apple's existing `IOPCIConfigurator` (`IOPCIConfigurator.cpp`) by providing host bridge `IOPCIRange` windows (32-bit MMIO, 64-bit prefetchable MMIO, and I/O on `amd64` only) parsed from ACPI `_CRS` (`QWordMemory`/`DWordMemory`) or DT `ranges`. `IOPCIConfigurator` already handles recursive PCI-to-PCI bridge enumeration, secondary/subordinate bus numbering, and 64-bit BAR sizing/alignment.
- **MSI / MSI-X Platform Contract:** `IOPCIMessagedInterruptController::allocateDeviceInterrupts()` (`IOPCIMessagedInterruptController.cpp:461`) queries `callPlatformFunction(gIOPlatformGetMessagedInterruptAddressKey, ...)` to obtain `(msiAddress64, msiDataBase)`:
  - **`amd64`:** `msiAddress = 0xFEE00000 | (destApicID << 12)` (or Interrupt Remapping Handle format when `AppleVTD` IR is active); `msiData = vector | edge-trigger`.
  - **`arm64` (GICv3-ITS):** Allocate DeviceID (`(segment << 16) | (bus << 8) | (dev << 3) | func`) via `IORT` or DT `msi-map`, issue ITS `MAPD`/`MAPTI`/`INV`/`SYNC` commands, return `msiAddress = GITS_TRANSLATER` PA, `msiData = eventID`.
  - **`arm64` (GICv2m fallback, e.g., QEMU `virt` without ITS):** Return `msiAddress = MSI_SETSPI_NS` PA, `msiData = allocatedSPI`.

### 3.3 `IOPMrootDomain` State Machine & `IOPMPowerSource` IORegistry ABI
To couple cleanly with userland `powerd` / `pmset` (`P8-DSK-4`) and the Harmony menu bar battery widget:
1. **Sleep/Wake State Machine (`IOPMrootDomain`):**
   - `powerd` calls `IOPMSleepSystem()` → `IOPMrootDomain::receivePowerNotification()` broadcasts `kIOMessageCanSystemSleep` (clients may veto via `IOCancelPowerChange`) → broadcasts `kIOMessageSystemWillSleep` (clients ack via `IOAllowPowerChange`) → walks power tree calling `powerStateWillChangeTo:` / `setPowerState:` down to `kIOPCIDeviceOffState` (`D3hot`/`D3cold` via `IOPCIDevice::setPCIPowerState`) → invokes platform sleep hook:
     - **`amd64`:** Evaluate ACPI `_PTS(3)`, flush caches, write `SLP_TYPa | SLP_EN` to FADT `PM1a_CNT_BLK` (and `PM1b_CNT_BLK`); on resume from FACS waking vector, re-enable LAPIC/IOAPIC/timers, evaluate `_WAK(3)`.
     - **`arm64`:** Quiesce secondary CPUs via `PSCI_CPU_OFF`, save GICv3 distributor/redistributor state, invoke `PSCI_SYSTEM_SUSPEND(entry_pa, context_id)`; on resume, restore GICv3 + Generic Timer + bring up secondary CPUs via `PSCI_CPU_ON`.
   - Post-resume: walk power tree back to `On` → broadcast `kIOMessageSystemWillPowerOn` → `kIOMessageSystemHasPoweredOn`.
2. **Exact `IOPMPowerSource` IORegistry Keys (`IOPMPowerSource.cpp:44-295`):**
   Every battery/AC driver (`EdenACPIPowerSource` on ACPI `PNP0C0A`/`ACPI0003`; `EdenDTPowerSource` on ARM64 DT/EC) subclasses `IOPMPowerSource` and updates these exact keys, then calls `updateStatus()`:
   - `ExternalConnected` (`bool`), `ExternalChargeCapable` (`bool`), `BatteryInstalled` (`bool`), `IsCharging` (`bool`), `FullyCharged` (`bool`)
   - `CurrentCapacity` (`int`, mAh or mWh normalized), `MaxCapacity` (`int`), `DesignCapacity` (`int`), `TimeRemaining` (`int`, minutes; `-1` if calculating)
   - `Voltage` (`int`, mV), `InstantAmperage` (`int`, signed mA), `Amperage` (`int`, mA), `CycleCount` (`int`), `Temperature` (`int`, 0.01 K or decikelvin)
   - `AtWarnLevel` (`bool`), `AtCriticalLevel` (`bool`), `AdapterInfo` (`int`), `Manufacturer` / `Model` / `Serial` (`OSString`)
3. **Thermal & DVFS (Local-Only, User-Controlled):**
   - ACPI Thermal Zones (`_TMP`, `_CRT`, `_HOT`, `_PSV`) and ARM64 DT `thermal-zones` publish `kIOPMThermalLevelNormal`/`Warning`/`Trap`/`Critical` via `IOPMrootDomain::setProperty(kIOPMThermalLevelWarningKey, ...)` and `BSD` `notify_post("com.apple.system.thermalpressurelevel")`—strictly local, zero telemetry upload.
   - CPUFreq/DVFS exposes user-selectable governor profiles (`performance`, `balanced`, `powersave`) via `sysctl kern.cpufreq.*` backed by ACPI `_CPC`/Intel HWP/AMD CPPC (`amd64`) and ARM SCMI / ACPI CPPC (`arm64`), honoring explicit user choice.

### 3.4 `kxld` / `OSKext` Relocations & FREEDOM Policy
- **Missing `arm64` Mach-O Relocations in `kxld_reloc.c:1720-1765`:**
  - `ARM64_RELOC_PAGE21` (`ADRP` PC-relative 4 KiB page delta `(target_page - pc_page) >> 12`, split into `immlo[30:29]` and `immhi[23:5]`)
  - `ARM64_RELOC_PAGEOFF12` (`ADD`/`LDR`/`STR` 12-bit page offset shifted by access width `0..4`)
  - `ARM64_RELOC_GOT_LOAD_PAGE21` & `ARM64_RELOC_GOT_LOAD_PAGEOFF12` (resolve through synthesized `__DATA,__got` slot)
  - `ARM64_RELOC_POINTER_TO_GOT` (32-bit PC-relative or 64-bit absolute GOT pointer)
  - `ARM64_RELOC_ADDEND` (carries 24-bit signed addend for the immediately following relocation)
  - `ARM64_RELOC_SUBTRACTOR` (paired with `ARM64_RELOC_UNSIGNED` for `symA - symB` jump tables / C++ vtables)
  - **`ARM64_RELOC_BRANCH26` Veneer/Trampoline Islands:** When `|target - pc| >= 128 MiB`, allocate a 16-byte island stub (`ADRP x16, target@PAGE; ADD x16, x16, target@PAGEOFF; BR x16` or `LDR x16, .+8; BR x16; .quad target`) within the kext's `__TEXT,__stubs` section and redirect the `B`/`BL` instruction to the stub.
- **FREEDOM-Compliant `OSKext` Loading:** Root (`uid == 0` / `host_priv_t`) may load and unload any owner-supplied unsigned kext via `kextload`/`OSKext::loadFromMkext()` without Apple code-signing, notarization, SIP, or `com.apple.private.security.kext-management` entitlement gates. Keep `OSKext` binary ABI (`kmod_info_t`, `OSMetaClass`, `IOUserClient::externalMethod`) 100% macOS-compatible.

---

## 4. Upstream-First Component & Reference Matrix

| Domain | Recommended Upstream Component / Reference | Version / Snapshot | License (Permissive Only) | Integration Strategy (`arm64` + `amd64`) |
| :--- | :--- | :--- | :--- | :--- |
| **ACPI / AML Interpreter (Primary Rec.)** | **uACPI** (upstream C99 ACPI implementation) | `v3.0+` | `MIT` | Pure C99, zero external deps (~35 KLOC). Vendor under `Kernel/Extensions/IOACPIFamily/uacpi/` and implement ~25 `uacpi_kernel_*` OSAL hooks on XNU (`IOMemoryDescriptor`, `IOSimpleLock`, `IOPCIBridge`). Supports ACPI 6.5 AML, `_CRS`/`_PRT`/`_BIF`/`_BIX`/`_BST`/`_TMP`/`_PTS`/`_WAK`, `MADT`/`MCFG`/`FADT`/`GTDT`/`IORT`/`DMAR`/`IVRS`. |
| **ACPI / AML Interpreter (Alt.)** | **ACPICA** (`open-acpica/acpica`) | `20260930` / `20261217` | Dual `BSD-3-Clause` / `GPL-2.0-only` (use `BSD-3-Clause`) | Full ACPI 6.6 spec (~250 KLOC). Note upstream Issue #1285: 14 files in `20261217` still carry legacy Intel-BSD header text pending cleanup. Use only if Director prefers full ACPICA over uACPI. |
| **PCIe / VT-d / MSI-X** | **Apple OSS `IOPCIFamily`** (already in-tree) + **FreeBSD `sys/dev/pci/`** reference | In-tree + FreeBSD 14/15 ref | `APSL-2.0` / `BSD-2-Clause` | Reuse Apple's `IOPCIConfigurator`, `IOPCIMessagedInterruptController`, `IOPCIDevice`, `vtd.c`; fix `MCFG`/ECAM plumbing, enable `SUPPORT_MULTIPLE_MSI=1`, and relax `vtd.c` QEMU constraints. |
| **GICv3 / ITS / GICv2m / SMMUv3** | **FreeBSD `sys/arm64/arm64/gic_v3*.c` & `sys/arm64/iommu/smmu.c`** (reference/port) | FreeBSD 14/15 | `BSD-2-Clause` | Clean BSD-2-Clause C implementations of GICv3-ITS (`MAPD`/`MAPTI`/`SYNC`), GICv2m, and ARM SMMUv3 command/event queues + STE/CD tables. Wrap behind XNU `IOInterruptController` and `IOMapper`. |
| **AMD-Vi (`IVRS`) IOMMU** | **FreeBSD `sys/x86/iommu/amdvi_*.c`** (reference/port) | FreeBSD 14/15 | `BSD-2-Clause` | Clean BSD-2-Clause C implementation of IVRS parsing, Device Table Entries, and 4-level I/O page tables; subclass XNU `IOMapper`. |
| **PSCI / SCMI / CPPC / Battery** | **FreeBSD `sys/dev/psci/`, `sys/dev/acpi_support/`, `sys/dev/acpica/acpi_battery.c` & `acpi_thermal.c`** | FreeBSD 14/15 | `BSD-2-Clause` | Reference/port state machines for PSCI 1.1 (`CPU_SUSPEND`/`SYSTEM_SUSPEND`/`SYSTEM_OFF`/`SYSTEM_RESET`), ACPI CMBAT (`_BIF`/`_BIX`/`_BST`), and ACPI thermal zones directly into `IOPMPowerSource` and `IOPMrootDomain`. |
| **`kxld` `arm64` Relocations** | **Apple OSS `xnu/libkern/kxld`** + **LLVM `lld/MachO/Arch/ARM64.cpp`** (encoding reference) | In-tree + LLVM 19+ ref | `APSL-2.0` / `Apache-2.0 WITH LLVM-exception` | Complete `arm64_process_reloc()` + `BRANCH26` veneer island synthesis in `Kernel/xnu/libkern/kxld/kxld_reloc.c` (pure C). |

### Explicitly Rejected (Non-Permissive / Policy-Violating)
- **Linux kernel** (`drivers/acpi`, `drivers/irqchip/irq-gic-v3-its.c`, `drivers/iommu/arm-smmu-v3.c`, `drivers/cpufreq`) — **REJECTED (`GPL-2.0-only`)**.
- **Linux `acpica` fork / `systemd-logind` / `upower` (`LGPL-2.1`)** — **REJECTED (`GPL`/`LGPL`)**.
- **Rust-based ACPI/IOMMU crates (`acpi-rs`, `rsdp`)** — **REJECTED** (violates EdenOS compiled-languages policy: C, C++, ObjC, Swift, Denim, asm only).

---

## 5. Proposed Phased, Strictly File-Disjoint Work Packages (`P8-KERN-1` .. `P8-KERN-5`)

All 5 packages are strictly file-disjoint from each other and from `P8-HW-*`, `P8-PERF-*`, and `P8-DSK-*`.

### `P8-KERN-1`: Unified Dual-Arch `IOACPIFamily` + AML Engine (`uACPI`/`ACPICA`) & `arm64` DT/ACPI Coexistence
- **Dependencies:** None (Foundation).
- **Owned File Paths:**
  - `Kernel/Extensions/IOACPIFamily/**` (including new `uacpi/` or `acpica/` vendor dir, `arch/i386/` and `arch/arm64/` split)
  - `Kernel/xnu/iokit/Kernel/IOPlatformExpert.cpp` (only platform-agnostic ACPI/DT dispatch hook if needed)
- **Key Deliverables:**
  1. Remove all unconditional `<i386/...>` includes, x86 `inb`/`outb` asm, and `lock cmpxchgl` from common `IOACPIFamily` code; move x86 port I/O, CMOS RTC, and `pal_efi_call` into `arch/i386/`.
  2. Eliminate the 1024-byte ACPI table truncation (`ACPIPlatformExpert.cpp:560-586`), support both `XSDT` and `RSDT`, and fix the infinite recursion in `validateObject()`/`evaluateObject()` (`:898-941`) by wiring them to the AML engine.
  3. Replace hardcoded OVMF SMBIOS scan (`:192-196`) with UEFI `EFI_SMBIOS3_TABLE_GUID`; replace hardcoded QEMU shutdown ports (`:1337-1370`) with FADT `PM1a_CNT_BLK` + `RESET_REG` (`amd64`) and `PE_halt_restart` (`arm64`).
  4. Parse full MADT (`LAPIC`/`IOAPIC`/`ISO`/`x2APIC` on `amd64`; `GICC`/`GICD`/`GICR`/`ITS`/`GIC MSI` on `arm64`), full multi-entry `MCFG` (`segment`, `base`, `startBus`, `endBus`), `GTDT`, `IORT`, `DMAR`, and `IVRS`.
- **Dual-Arch Verification Gate (Headless Serial/Shell):**
  - `arm64` HVF (DT mode + ACPI mode if UEFI/EDK2 available) & `amd64` TCG: `0` panics, `0` AVX/FMA faults on `amd64`.
  - Serial/shell test harness asserts: `ioreg -l | grep -E "IOACPIPlatformExpert|MCFG|MADT"` shows full >1 KiB `DSDT`/`MADT`/`MCFG` tables cached; `validateObject`/`evaluateObject` returns cleanly without stack overflow; `FAILS=0`.

### `P8-KERN-2`: `IOPCIFamily` Multi-Segment ECAM, 64-Bit BARs, Bridges, MSI-X & `D0`–`D3` Power States
- **Dependencies:** `P8-KERN-1` (full `MCFG` & `_CRS`/`_PRT`), `P8-KERN-3` (platform MSI address provider & GIC SPI/ITS).
- **Owned File Paths:**
  - `Kernel/Extensions/IOPCIFamily/EdenPCIECAMBridge.{h,cpp}`
  - `Kernel/Extensions/IOPCIFamily/IOPCIBridge.cpp` (ECAM + MSI-X hookup; excludes `vtd.c` owned by `P8-KERN-3`)
  - `Kernel/Extensions/IOPCIFamily/IOPCIConfigurator.cpp`
  - `Kernel/Extensions/IOPCIFamily/IOPCIDevice.cpp`
  - `Kernel/Extensions/IOPCIFamily/IOPCIMessagedInterruptController.cpp`
  - `Kernel/Extensions/IOPCIFamily/Makefile`
- **Key Deliverables:**
  1. Persistent single-mapping multi-segment ECAM in both `ACPIPCIBridge` (`amd64`) and `EdenPCIECAMBridge` (`arm64`) supporting full 4 KiB extended config space (`0x000..0xFFF`).
  2. Wire `EdenPCIECAMBridge` to `IOPCIConfigurator` (recursive PCI-to-PCI bridge discovery, 64-bit prefetchable BARs, and populated `IOPCIDevice::reserved` capability offsets for PM, MSI, MSI-X, and PCIe Express).
  3. Enable `SUPPORT_MULTIPLE_MSI=1` in `IOPCIFamily/Makefile` and wire `IOPCIMessagedInterruptController` to `gIOPlatformGetMessagedInterruptAddressKey` on both `arm64` (ITS/GICv2m) and `amd64` (LAPIC/x2APIC).
  4. Verify PCIe `D0` ↔ `D3hot` transitions via `IOPCIDevice::setPCIPowerState()` on both arches.
- **Dual-Arch Verification Gate (Headless Serial/Shell):**
  - `arm64` HVF & `amd64` TCG with PCIe root port + VirtIO-blk/NVMe + VirtIO-net behind a bridge: `0` panics, `0` AVX/FMA on `amd64`.
  - Shell gate asserts: secondary bus device enumerated, 64-bit BAR mapped, `>1` MSI-X vector allocated & firing (`IOInterruptSpecifiers` MSI-X type), `FAILS=0`.

### `P8-KERN-3`: Interrupt Controllers (`GICv3`/`ITS`/`x2APIC`), Tickless Timers & `IOMapper` (VT-d / AMD-Vi / SMMUv3)
- **Dependencies:** `P8-KERN-1` (MADT/GTDT/IORT/DMAR/IVRS table delivery).
- **Owned File Paths:**
  - `Kernel/xnu/pexpert/arm/pe_gicv3.c` (plus new `pe_gic_its.c`, `pe_gicv2.c` if needed)
  - `Kernel/Extensions/AppleARM64GIC/**` (new `IOInterruptController` kext for `arm64` SPI/LPI/MSI-X)
  - `Kernel/Extensions/AppleAPIC/**` (x2APIC >255 ID + SMP IRQ routing + MSI address provider)
  - `Kernel/xnu/osfmk/i386/{lapic_native.c,rtclock_native.c}` (x2APIC auto-enable + HPET fallback verification)
  - `Kernel/xnu/iokit/Kernel/{IOMapper.cpp,IODMACommand.cpp}`
  - `Kernel/Extensions/IOPCIFamily/{vtd.c,dmar.h}` + new `Kernel/Extensions/EdenIOMMU/**` (`AMD-Vi` + `ARM SMMUv3` `IOMapper` subclasses)
- **Key Deliverables:**
  1. Replace `pe_gicv3_irq_handler()` SPI stub with full `IOInterruptController` dispatch (SPIs `32..1019`, LPIs `>= 8192` via GICv3-ITS, plus GICv2m MSI frame fallback and ACPI MADT GICD/GICR/ITS discovery).
  2. Remove 8-bit APIC ID cap in `AppleAPIC.cpp:538`, implement `gIOPlatformGetMessagedInterruptAddressKey` on both arches, and distribute IOAPIC/MSI IRQs across online CPUs (no hardcoded CPU 0).
  3. Unblock `AppleVTD` (`vtd.c`) on `amd64` (relax QEMU TCG `SMEP|SMAP`/caching-mode rejection with safe passthrough fallback when no hardware IOMMU is present); add `EdenSMMUv3Mapper` (`arm64`, `IORT`/DT) and `EdenAMDViMapper` (`amd64`, `IVRS`) subclassing `IOMapper`; verify `IODMACommand` 32-bit bounce buffers + 64-bit DMA.
- **Dual-Arch Verification Gate (Headless Serial/Shell):**
  - `arm64` HVF & `amd64` TCG (with and without QEMU vIOMMU): `0` panics, `0` AVX/FMA on `amd64`.
  - Shell gate asserts: SPI & MSI-X interrupts increment per-device counters (not dropped), SMP IPIs across `>=2` vCPUs succeed, DMA read/write checksum passes both with `IOMapper` passthrough and with `IOMapper` active, `FAILS=0`.

### `P8-KERN-4`: Kernel Power Management (`IOPMrootDomain`), Sleep/Wake (`S3`/`PSCI`), Battery (`IOPMPowerSource`), Thermal & DVFS
- **Dependencies:** `P8-KERN-1` (AML `_BIF`/`_BIX`/`_BST`/`_TMP`/`_PTS`/`_WAK`/`_CPC`), `P8-KERN-2` (PCIe `D0`–`D3`).
- **Owned File Paths:**
  - `Kernel/xnu/pexpert/arm/{pe_psci.c,pe_init.c}` (add `PSCI_CPU_SUSPEND`, `SYSTEM_SUSPEND`, `SYSTEM_OFF`, `SYSTEM_RESET`, ACPI FADT PSCI conduit, `PE_halt_restart`)
  - `Kernel/xnu/iokit/Kernel/{IOPMrootDomain.cpp,IOPMPowerSource.cpp}` (platform sleep/wake hookups only)
  - `Kernel/Extensions/EdenPowerManagement/**` (new kext: `EdenACPIPowerSource`, `EdenDTPowerSource`, `EdenThermalZone`, `EdenCPUFreq` for CPPC/HWP/SCMI)
- **Key Deliverables:**
  1. Complete `PSCI 1.1` on `arm64` (`SYSTEM_OFF`, `SYSTEM_RESET`, `CPU_SUSPEND`, `SYSTEM_SUSPEND`) and FADT `PM1_CNT` `S3` sleep/wake + shutdown/reboot on `amd64`, wired into `IOPMrootDomain` and `PE_halt_restart`.
  2. Implement `EdenACPIPowerSource` (`PNP0C0A`/`ACPI0003`) and `EdenDTPowerSource` subclassing `IOPMPowerSource`, publishing all Apple IORegistry battery keys (`CurrentCapacity`, `MaxCapacity`, `IsCharging`, `ExternalConnected`, `TimeRemaining`, `CycleCount`, `Voltage`, `InstantAmperage`) for `P8-DSK-4` `powerd`/`pmset`.
  3. Implement local-only ACPI Thermal Zone (`_TMP`/`_CRT`) → `IOPMrootDomain` thermal pressure level, and user-controllable DVFS (`sysctl kern.cpufreq.profile`) via CPPC/HWP (`amd64`) and SCMI/CPPC (`arm64`).
- **Dual-Arch Verification Gate (Headless Serial/Shell):**
  - `arm64` HVF & `amd64` TCG: `0` panics, `0` AVX/FMA on `amd64`.
  - Shell gate asserts: `ioreg -rn IOPMPowerSource` (or synthetic ACPI/DT test battery) exposes valid Apple keys; `IOPMrootDomain` sleep/wake cycle completes (`kIOMessageSystemWillSleep` → `kIOMessageSystemHasPoweredOn`); clean `shutdown -h now` / `reboot` via PSCI (`arm64`) and FADT (`amd64`) exits QEMU cleanly with zero hang; `FAILS=0`.

### `P8-KERN-5`: `kxld` / `OSKext` `arm64` Dynamic Linking, FREEDOM Owner-Kext Policy & `IOUserClient` Hygiene
- **Dependencies:** None (can run in parallel with `P8-KERN-1..4`).
- **Owned File Paths:**
  - `Kernel/xnu/libkern/kxld/{kxld_reloc.c,kxld_stubs.c,kxld_object.c,kxld_sect.c}`
  - `Kernel/xnu/libkern/c++/OSKext.cpp`
  - `Kernel/xnu/config/MASTER.arm64.qemu_virt` (and any `arm64` kernel config enabling `CONFIG_KXLD`)
  - `Kernel/xnu/iokit/Kernel/IOUserClient.cpp` (only `is_io_catalog_send_data` FREEDOM root-owner check)
- **Key Deliverables:**
  1. Enable `CONFIG_KXLD` and `VM_MAPPED_KEXTS` on `arm64`; remove `#error CONFIG_KXLD not expected for this arch` in `OSKext.cpp:981` and wire `OSKext_protect`/`OSKext_wire` to `vm_map_protect`/`vm_map_wire_kernel` for runtime-loaded `arm64` kexts (preserving `ml_static_protect` for prelinked segments).
  2. Implement all missing `arm64` Mach-O relocations in `kxld_reloc.c` (`PAGE21`, `PAGEOFF12`, `GOT_LOAD_PAGE21`, `GOT_LOAD_PAGEOFF12`, `POINTER_TO_GOT`, `ADDEND`, `SUBTRACTOR`) plus `ARM64_RELOC_BRANCH26` veneer/trampoline stub islands for >128 MiB branches.
  3. Enforce FREEDOM policy in `OSKext.cpp` and `IOUserClient.cpp:5587-5593`: allow `uid == 0` (root owner) to load, link, and unload unsigned owner kexts (including `com.apple.kpi.private` if requested by owner) without entitlement/SIP/AMFI rejection, while keeping `IOExternalMethodDispatch` bounds validation intact.
- **Dual-Arch Verification Gate (Headless Serial/Shell):**
  - `arm64` HVF & `amd64` TCG: `0` panics, `0` AVX/FMA on `amd64`.
  - Shell gate compiles and dynamically loads an unsigned test kext (exercising `ADRP`/`PAGEOFF12`, GOT loads, C++ `OSObject`/`IOService` subclassing, and a >128 MiB branch to kernel text on `arm64`) via `kextload`, verifies `kextstat` + `IOUserClient` `externalMethod` round-trip, and cleanly `kextunload`s it with `0` leaked `OSMetaClass` instances; `FAILS=0`.

---

## 6. Explicit "Do NOT Build / Defer" List

To protect Phase 8 velocity and uphold EdenOS's FREEDOM and upstream-first policies, do **not** build the following:

1. **Kernel Lockdown / Anti-Owner Gates (NEVER BUILD):** Zero SIP (`csr_check` kext blocks), zero KEXT code-signing/notarization kills, zero AMFI enforcement, zero Secure Boot kext rejection, zero locked-down kernel debugging (`KTRR`/kernel-debug disable against the machine owner).
2. **Apple Proprietary Closed-Hardware Protocols (DEFER / DO NOT EMULATE):** Apple Secure Enclave Processor (`AppleSEP`), closed `AppleSMC` proprietary key encryption, Apple-proprietary `AppleM1`/`AppleT81xx` PMGR/DART silicon-specific drivers (defer to dedicated Apple Silicon bare-metal port after standard ACPI/DT/SMMUv3/PSCI floor is solid).
3. **Cloud Power/Thermal Telemetry & Forced Background Wakeups (NEVER BUILD):** Zero Power Nap cloud polling, zero Apple-style crash/power analytics upload, zero unsolicited RTC wake alarms without explicit user opt-in.
4. **Exotic Enterprise/Server-Only Hardware Features (DEFER):** PCIe SR-IOV / VFIO / nested IOMMU virtualization, NUMA multi-socket `SRAT`/`SLIT` topology balancing, ACPI hot-plug CPU/RAM (`_EJ0`/`_OST`), and full Windows-style `S0ix` LPS0 (`_DSM`) deep sleep (defer `S0ix` until post-Phase-8 bare-metal laptop tuning; ship `S3` + `PSCI SYSTEM_SUSPEND` first).
5. **Custom From-Scratch AML Interpreter or Linux GPLv2 Driver Ports (NEVER BUILD):** Never hand-roll an AML bytecode VM when `uACPI` (`MIT`) / `ACPICA` (`BSD-3-Clause`) exist, and never port GPLv2 Linux kernel drivers.
