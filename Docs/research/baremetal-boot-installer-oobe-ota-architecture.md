<!-- SPDX-License-Identifier: MPL-2.0 -->
# Research Track #12: Bare-Metal Hardware Bring-Up, Live-USB OS Installer, First-Boot OOBE & Atomic A/B OTA System Updates

**Status:** Read-Only Architectural Specification (Research Track #12)  
**Target Architectures:** `arm64` (`../build/sysroot-arm64`) and `amd64` / `x86_64` (`../build/sysroot-amd64`) — strict dual-arch parity  
**License Policy:** 100% permissive upstream (`MIT`, `BSD-2/3-Clause`, `ISC`, `Apache-2.0`, `MPL-2.0`, `APSL-2.0`). **Zero GPL/AGPL** (no Linux GPLv2 kernel code, no BlueZ, no GRUB2).  
**FREEDOM Policy:** Zero Secure Boot lockout, zero Signed System Volume (SSV) write-locks blocking the owner, zero SIP, zero signed-kext enforcement, zero Activation Lock/MDM, zero forced reboots, zero cloud-account requirements, zero telemetry.

---

## Executive Summary

EdenOS currently boots to a full Retina Harmony desktop on QEMU (`arm64` HVF and `amd64` TCG) and has first-principles Phase 8 specifications (#1–#11) covering fonts, GPU/Metal, SwiftUI, media, WebKit, Display/HID, Networking/Security, Storage/FUSE/Spotlight, Developer Toolchain, Desktop Services, and the Harmony Design System. However, our codebase audit proves that EdenOS is not yet deployable to bare-metal laptops, desktops, or ARM64 boards, nor does it have an OS installation, first-boot, or atomic update lifecycle:

1. **UEFI Bootloader Gaps:** `tools/bootloader/uefi_stub.c` (`x86_64`) writes a QEMU probe marker to raw physical address `0x6000` (`:2987`), zeroes `EFI_SYSTEM_TABLE_64` (`:3007-3012`, disabling UEFI Runtime Services / NVRAM), caps boot data below `0x3C000000` (`:927`), ignores GOP pixel formats (`RGBX`/`BGRX`/`BitMask`) and EDID (`:2465-2517`), and assumes `< 4 GiB` 32-bit handoff pointers (`xnu_handoff.S:29-39`). `tools/bootloader/uefi_stub_arm64.c` hardcodes `KERNEL_MIN_PHYS = 0x50000000ULL` (`:586`), caps CPUs at `cpu_mpidr[16]` (`:1212`), and **calls `AllocatePool`/`FreePool` inside the `ExitBootServices` retry loop** (`:3060-3095`), which violates UEFI 2.x §7.4 on real firmware. Neither loader supports GPT A/B slot selection, panic-safe rollback counters, SMBIOS, or an interactive boot picker.
2. **Bare-Metal Driver Gaps:** Core kexts (`IONVMEFamily`, `EdenAHCIPort`, `EdenXHCIPort`) already have strong foundations (4K LBA, MSI, xHCI BIOS handoff `USBLEGSUP`), but `EdenIntelE1000e`, `EdenRealtek8169`, `EdenIntelHDA`, `IO80211Family`, and `IOVirtIOGPU` are omitted from `Kernel/Extensions/Makefile:8-22`. Wired NICs lack MSI/MSI-X, Intel `igc`/`ixgbe`, Realtek RTL8125, and USB-Ethernet (`CDC-ECM`/`NCM`/`ASIX`). Wi-Fi (`IO80211Family` + `CoreServices/airportd`) is wired exclusively to the simulated `IO80211VirtualRadio` (`EdenOS-Lab-WPA2/WPA3`). **Bluetooth does not exist** anywhere in the tree. Real laptops also lack I2C-HID Precision Touchpads (`ApplePS2Controller` is i8042-only), ARM64 ACPI (`IOACPIFamily` includes `<i386/...>`), and bare-metal GPU acceleration beyond `IOGOPFramebuffer`.
3. **Installer, OOBE & OTA Gaps:** `tools/mkimage.sh` + `tools/image/disk.py:113-128` emit a 2-partition **MBR** disk (`0xAF` HFS+ in entry 1, `0x0B` FAT16 ESP in entry 2); `ISO/build.sh` is an obsolete root-only FreeBSD/ZFS script. `CoreServices/Installer/Installer.m` is a `.pkg` app installer only, `CoreServices/loginwindow/loginwindow.c` has no first-boot OOBE hook, and `System Settings.app` has no Software Update pane or `softwareupdated`/`softwareupdate` engine.

This specification defines the complete, upstream-first architecture to take EdenOS from QEMU dev images to **real bare-metal `arm64` + `amd64` hardware** with a unified **Live-USB Installer → First-Boot Setup Assistant (OOBE) → Atomic A/B OTA Update** lifecycle, broken into **5 file-disjoint work packages (`P8-HW-1`..`P8-HW-5`)**.

---

## 1. Codebase Audit (Concrete `file:line` Inventory)

### 1.1 UEFI Bootloaders (`tools/bootloader/**`) & `Kernel/xnu/` Early Boot

| Component | Exact `file:line` | Current Behavior | Bare-Metal / Multi-Slot Risk |
| :--- | :--- | :--- | :--- |
| **`x86_64` UART & Debug Marker** | `tools/bootloader/uefi_stub.c:381`, `uefi_stub.c:2987` | Hardcodes `COM1 0x3F8` (`:381`) and writes `*(volatile UINT64 *)0x6000ULL = ba_phys` (`:2987`) for QEMU no-UART CI probe. | On real UEFI laptops, physical `0x6000` may be reserved/unmapped or hold ACPI/SMM data; `0x3F8` I/O port hangs or no-ops without LPC UART. |
| **`x86_64` Boot-Data Ceiling & 32-bit Handoff** | `tools/bootloader/uefi_stub.c:927,2657`; `tools/bootloader/xnu_handoff.S:29-39` | Caps boot-data window at `XNU_BOOT_DATA_MAX_END = 0x3C000000ULL` (`< 960 MiB`); `xnu_handoff.S` uses 32-bit `movl` for `gHandoffRsp`, `gHandoffBootArgs`, `gHandoffEntry`; `kslide` (`uefi_stub.c:1764`) is always `0`. | Real PCs with large PCIe MMIO holes or fragmented low memory (< 1 GiB) can fail placement; no KASLR / arbitrary physical relocation. |
| **`x86_64` Runtime Services Stub** | `tools/bootloader/uefi_stub.c:3007-3012` | Passes a **zeroed** `EFI_SYSTEM_TABLE_64` page in `boot_args->efiSystemTable`, intentionally leaving `gPEEFIRuntimeServices = NULL`. | Disables XNU `EFINVRAM` (`GetVariable`/`SetVariable`) and `SetVirtualAddressMap`; blocks OS-side UEFI `BootOrder` and `EdenBootSlot` NVRAM updates. |
| **`x86_64` ExitBootServices** | `tools/bootloader/uefi_stub.c:3375-3421` | Pre-allocates `mapsize + 16 * descsize` once, runs 8-attempt `GetMemoryMap` + `ExitBootServices` retry loop with zero allocations inside the loop (even has `ravyn_ebs_test=1` fault injection). | Solid baseline; minor gap: if `GetMemoryMap` returns `EFI_BUFFER_TOO_SMALL` due to >16 new descriptors on AMI/Insyde firmware, loop breaks immediately instead of starting with `64 * descsize` slack. |
| **`arm64` Physical RAM Base & CPU Cap** | `tools/bootloader/uefi_stub_arm64.c:586,897,1212` | Hardcodes `KERNEL_MIN_PHYS = 0x50000000ULL` (`:586`, `:897`) assuming QEMU `virt` RAM starts at `0x40000000`; `cpu_mpidr[16]` (`:1212`) caps SMP at 16 cores. | Breaks Raspberry Pi 4/5 (RAM at `0x0`), Snapdragon X / Ampere Altra / HoneyComb (RAM at `0x80000000`+ or >16 cores). |
| **`arm64` ExitBootServices Violation** | `tools/bootloader/uefi_stub_arm64.c:3056-3098` | Retries only **twice** (`attempt < 2`) and calls `AllocatePool` / `FreePool` **inside** the retry loop (`:3070-3071, 3093`). | **UEFI 2.x §7.4 violation:** after the first failed `ExitBootServices`, calling memory allocation services is illegal and hangs real EDK2/Qualcomm/Ampere firmwares. |
| **`arm64` UART & Firmware Discovery** | `tools/bootloader/uefi_stub_arm64.c:168,175-180,1152-1215` | Discovers UART/GIC/Timer/PCIe from UEFI DeviceTreeTable (FDT) first, then ACPI (`MADT`/`GTDT`/`SPCR`/`MCFG`), with `PL011_BASE_FALLBACK = 0x09000000ULL` as logged fallback. | Strong foundation! Missing: non-PL011 16550/DW-APB UART early output, SMBIOS 3.x forwarding, and `EFI_SIMPLE_FILE_SYSTEM` multi-partition scanning. |
| **Dual-Arch GOP & EDID** | `tools/bootloader/uefi_stub.c:2465-2517`; `uefi_stub_arm64.c:545-580` | Picks the first non-`PixelBltOnly` GOP handle at firmware's current mode; never calls `QueryMode`/`SetMode`; hardcodes `v_depth = 32` RGBX (`uefi_stub.c:2500-2507`) without passing `PixelFormat` (`BGRX` vs `RGBX` vs `BitMask`) or `EFI_EDID_ACTIVE_PROTOCOL`. | Red/blue channel swap on `PixelRedGreenBlueReserved8BitPerColor` boards; boots at 800×600/1024×768 on firmwares that default to low-res POST mode; no physical DPI/EDID for HiDPI auto-scaling. |
| **Dual-Arch Boot Picker & Slot Metadata** | `tools/bootloader/uefi_stub.c:777-780`; `uefi_stub_arm64.c:589` | Loads hardcoded `\EFI\KERNEL` / `\EFI\KERNEL.ELF` / `\BOOT\KERNEL` from the boot ESP only; reads flat `\boot-args` text file. | Zero A/B slot selection, zero `tries_remaining` panic fallback, zero interactive boot menu, zero kernelcache path indirection. |
| **XNU Early Boot (`arm64` + `x86_64`)** | `Kernel/xnu/osfmk/arm64/start.s:121-136,881-882`; `osfmk/x86_64/start.s:145,233-289`; `tools/bootloader/handoff_layout.h:1-141` | `arm64/start.s:121-136` reads `ravyn_early_uart_pa` (falling back to `0x09000000`) and `:881-882` requires 2 MiB `virtBase`/`physBase` congruence. `x86_64/start.s:145,289` enters directly in 64-bit long mode with `%edi = boot_args`. `handoff_layout.h` static-asserts exact XNU 19.6.0 `boot_args_t` (4096 B) offsets. | `arm64` early boot is already relocatable if `physBase` is 2 MiB-aligned; `x86_64` `_pstart` needs 64-bit pointer safety if `boot_args` ever moves above 4 GiB, or keep `boot_args` < 4 GiB while allowing kernel/kexts anywhere via `kslide`. |

### 1.2 Existing Bare-Metal Kexts (`Kernel/Extensions/**`) & Daemons

> **Build-Graph Finding (`Kernel/Extensions/Makefile:8-22`):** `SUBDIR` currently builds 22 kexts on `arm64` and 27 on `x86_64`, but **omits `EdenIntelE1000e`, `EdenRealtek8169`, `EdenIntelHDA`, `IO80211Family`, and `IOVirtIOGPU`** (they are built via ad-hoc test/lane scripts rather than unified into the sysroot/kernelcache build). `IOACPIFamily` is explicitly `x86_64`-only (`Makefile:5-7`).

| Kext / Subsystem | Exact `file:line` | What Exists Today | Real Bare-Metal Gaps |
| :--- | :--- | :--- | :--- |
| **`IOPCIFamily`** | `Kernel/Extensions/IOPCIFamily/EdenPCIECAMBridge.cpp:11-36` | `arm64` ECAM bridge reads DT `pci` node (`pci-host-ecam-generic`) for ECAM base, bus range, MMIO32/64/PIO, INTx map; `x86_64` uses `AppleI386PCI` + `ACPIPCIBridge`. | `arm64` ECAM bridge needs ACPI MCFG + `_PRT` parity for ARM64 ACPI-only servers/laptops; MSI-X vector table support (`kIOInterruptTypePCIMessaged`) needs multi-vector allocation for NVMe/Wi-Fi/NICs; no IOMMU/SMMU/VT-d DMA remapping (requires safe `< 4 GiB` or 64-bit DMA mask enforcement). |
| **`IONVMEFamily`** | `Kernel/Extensions/IONVMEFamily/IONVMEController.cpp:232,273,430-441,479,511,682-692,737` | Real NVMe 1.4 PCIe driver: 64-bit BAR0, MSI + INTx (`:737`), dynamic LBA sector size `1U << lbads` supporting 512 B and 4 KiB (`:682-692`), PRP lists (`:511`), 64 KiB bounce buffer (`:479`), `CAP.TO` timeout (`:430-431`). | Single I/O queue pair (`createIOQueues` `:779`), no MSI-X per-CPU queues, no APST/power-state quirk table (Samsung PM9A1/WD SN850/Phison E18/Kioxia), no SGL, 64 KiB bounce copy caps throughput on unaligned transfers. |
| **`EdenAHCIPort`** | `Kernel/Extensions/EdenAHCIPort/EdenAHCIPort.cpp:169,333-337,555,962-1001` | Real AHCI SATA driver: 64-bit BAR5, `AHCI_CAP_S64A` 64-bit DMA check (`:555`), MSI with polling fallback (`:333-337`), LBA48 `READ_DMA_EXT`/`WRITE_DMA_EXT` (`:962-1001`), 128 KiB bounce DMA. | No NCQ (`READ_FPDMA_QUEUED`), no ATAPI optical/CD-ROM support (needed if booting live ISO from real SATA DVD), no hot-plug/FIS-based switching. |
| **`EdenXHCIPort` + `IOUSBFamily`** | `Kernel/Extensions/EdenXHCIPort/EdenXHCIPort.cpp:150-192,370-383,413-431,531-566`; `EdenXHCIHID.cpp:13-45`; `EdenXHCIMassStorageDisk.cpp:49-62`; `EdenXHCIUSBBus.h:21` | Real xHCI 1.0+ driver: **already implements `claimBIOSOwnership()` (`USBLEGSUP` BIOS→OS handoff + SMI disable at `:531-566`)**, MSI (`:413-431`), 64-bit context/DMA, USB HID keyboard/mouse/tablet (`EdenXHCIHID.cpp`), BOT Mass Storage (`EdenXHCIMassStorageDisk.cpp`). | **No external USB Hub support** (`EdenXHCIUSBBus.h:21` maps `USBDeviceAddress == slot ID` with flat root-port topology, no `RouteString`/TT hub enumeration — critical on laptops where internal camera/BT/keyboard sit behind root hubs!); no UAS (USB Attached SCSI), no isochronous transfers (USB audio/webcam), no Intel/AMD/ASMedia/VL805 controller quirks. |
| **`EdenIntelE1000e`** | `Kernel/Extensions/EdenIntelE1000e/EdenIntelE1000e.cpp:4-16,116,323` | Clean-room Intel 82571–82583 / ICH8–10 / PCH I217–I219 driver with EEPROM/MDIC PHY helpers and `RAL0`/`RAH0` MAC read (`:323`). | **Zero MSI/MSI-X** (0 hits; legacy INTx only — breaks on modern PCIe root ports where INTx is unrouted!), no Intel `igc` (I225-V/I226-V 2.5GbE on 2021+ motherboards) or `ixgbe`, no TSO/checksum offload, not in `Kernel/Extensions/Makefile`. |
| **`EdenRealtek8169`** | `Kernel/Extensions/EdenRealtek8169/EdenRealtek8169.cpp:4-16,295,831` | Clean-room RTL8168/8169/8111/8136 PCI/PCIe driver (`BAR2` PCIe MMIO at `:295`, C+ descriptor rings). | **Zero MSI/MSI-X** (legacy INTx only), no RTL8125/RTL8126 (2.5GbE/5GbE), no firmware/PHY microcode patch tables for bare-metal RTL8111H/G, not in `Kernel/Extensions/Makefile`. |
| **`EdenIntelHDA`** | `Kernel/Extensions/EdenIntelHDA/EdenIntelHDA.cpp:4-12,32-96` | PCIe BAR0 MMIO, CORB/RIRB + Immediate fallback, BDL DMA rings for OSS0/ISS0 (`QEMU -device intel-hda -device hda-duplex`). | Lacks real-codec (`ALC256`/`ALC295`/`ALC1220`) `GET_CONN_LIST` widget-graph routing, EAPD speaker-amp enable, jack-sense unsolicited responses, and has 30 ms IRQ-off spin (already slated for `P8-MEDIA-1`). |
| **`IOACPIFamily`** | `Kernel/Extensions/IOACPIFamily/ACPIPlatformExpert.cpp:40-46`; `ACPICPU.cpp:28-29,170-172` | `x86_64` ACPI table parser (`XSDT`/`MADT`/`FADT`/`MCFG`). `ACPICPU::startCPU()` is a stub (`ACPICPU.cpp:170-172`). | `x86_64`-only (`#include <i386/...>`), no AML interpreter (ACPICA/uACPI) for EC/Battery/Lid/Backlight/I2C-HID `_CRS` discovery (battery/lid/EC tracked in `P8-DSK-4`). |
| **`IO80211Family` + `airportd`** | `Kernel/Extensions/IO80211Family/IO80211Controller.cpp:4-5,171`; `IO80211VirtualRadio.cpp:4,518-532,626-781`; `CoreServices/airportd/main.c:1-380` | Full `SIOCGDRVSPEC`/`SIOCSDRVSPEC` ioctl contract, BSD `net80211` structures, real WPA2-PSK 4-way EAPOL + AES-CCMP + WPA3-SAE KDF in `airportd/main.c:115-260`. | **100% virtual radio only** (`IO80211VirtualRadio.cpp:518-532` simulates 3 hardcoded SSIDs: `EdenOS-Lab-WPA2`, `EdenOS-Guest-Open`, `EdenOS-Lab-WPA3`). Zero real PCIe/USB Wi-Fi NIC drivers; `airportd` hand-rolls a minimal EAPOL client instead of wrapping upstream `wpa_supplicant` (no WPA3-SAE Dragonfly commit/confirm frames, no 802.1X/Enterprise, no roaming/PMF). |
| **Bluetooth** | *(Repo-wide search: 0 kexts, 0 frameworks, 0 daemons)* | Only 4 legacy FreeBSD manpages (`BSD/share/man/man4/ng_bluetooth.4`, `man5/bluetooth.*.5`). | **100% missing:** no `IOBluetoothFamily`, no USB HCI (`BTUSB`), no `bluetoothd`, no `IOBluetooth.framework` / `CoreBluetooth.framework`. |
| **`ApplePS2Controller`** | `Kernel/Extensions/ApplePS2Controller/ApplePS2Controller.cpp:1-1521` | Legacy `x86_64` i8042 PS/2 keyboard & mouse (`0x60`/`0x64`). | **Zero I2C-HID Precision Touchpad** support (99% of post-2016 laptops use ACPI/PCI I2C-HID trackpads, not PS/2). |
| **`IOGraphics` (`IOGOPFramebuffer`)** | `Kernel/Extensions/IOGraphics/IOGOPFramebuffer.cpp:27-89,123-260` | Publishes UEFI GOP linear framebuffer from `PE_Video` (`v_baseAddr`, `v_width`, `v_height`, `v_rowBytes`, hardcoded 32-bpp `IO32BitDirectPixels`, `kPEScaleFactor1x`). | No pixel-format (`BGRX` vs `RGBX`) propagation to `SkyLightServer`, no EDID property publication, no write-combining (WC/PAT on `x86_64`, Normal-NC on `arm64`) mapping optimization (uncached UC framebuffer writes drop bare-metal CPU compositing to <5 FPS!). |

### 1.3 Image, Installer, OOBE & OTA Pipeline

| Subsystem | Exact `file:line` | Current State | Gap vs Production Lifecycle |
| :--- | :--- | :--- | :--- |
| **`tools/mkimage.sh` & `tools/image/disk.py`** | `tools/mkimage.sh:450-488`; `tools/image/disk.py:113-128` | `--format real` builds a **2-partition MBR** disk: entry 1 = `0xAF` Apple_HFS (because kernel `IOFindBSDRoot` only checked entry 1), entry 2 = `0x0B` FAT16 ESP. Emits two-drive sidecars because USB mass-storage isn't staged (`mkimage.sh:467-476`). | Must upgrade to **GPT** (required by UEFI spec for >2 TiB disks and multi-slot A/B layouts), **FAT32** 512 MiB ESP (FAT16 caps out and fails on many real UEFI firmwares), dual-arch (`BOOTX64.EFI` + `BOOTAA64.EFI`) Live-USB image, and `IOGUIDPartitionScheme` UUID root lookup (`root-uuid=`). |
| **`ISO/build.sh`** | `ISO/build.sh:1-155` | Obsolete ravynOS/FreeBSD host-only script requiring `root`, `mdconfig`, `gpart`, `zpool`, `mkuzip`, `makefs`. | Unusable on macOS/Linux/CI; superseded by portable, rootless `tools/mkimage.sh` + `tools/image/*.py`. |
| **`CoreServices/Installer/Installer.m`** | `CoreServices/Installer/Installer.m:1-16,530-590` | Polished 4-step AppKit wizard for `.pkg`/`.mpkg` software packages (`Introduction → Destination → Installation → Summary`). | Installs user apps only; no bare-metal OS disk partitioning, formatting, Live-to-target image streaming, or EFI boot registration. |
| **`CoreServices/loginwindow/loginwindow.c`** | `CoreServices/loginwindow/loginwindow.c:389-406,668-688` | Boots straight to Login Screen (or bypasses via `eden.autologin=1` for CI) using `/etc/eden-login-user` / `/etc/eden-passwd`. | Zero first-boot detection (`/var/db/.EdenSetupDone`); no `Setup Assistant.app` handoff before user session. |
| **`CoreServices/SystemSettings` & OTA** | `CoreServices/SystemSettings/SSAppController.m:230-295`; repo-wide `*softwareupdate*` search | 7 Settings panes (`General`, `Appearance`, `Displays`, `Sound`, `Network`, `Keyboard & Mouse`, `Users`). Only zsh completion `_softwareupdate` exists. | Zero `Software Update` pane, zero `softwareupdated` daemon, zero `/usr/sbin/softwareupdate` CLI, zero `edenslotctl` A/B slot manager. |

---

## 2. Bare-Metal UEFI Bootloader & Hardware Bring-Up Architecture (`arm64` + `amd64`)

### 2.1 Production `EdenBoot` (`BOOTX64.EFI` & `BOOTAA64.EFI`)

#### Upstream Strategy Evaluation

| Option | License | Pros | Cons | Verdict |
| :--- | :--- | :--- | :--- | :--- |
| **GRUB2** | GPLv3 | Broad hardware support | **Strictly banned (GPLv3)**; no native XNU Mach-O/kernelcache/Apple DT handoff | **REJECT** |
| **GNU-EFI** | BSD-3 / LGPL-2.1 | Familiar ELF-to-PE wrapper | Fragile `efi_callN` thunking, legacy build quirks on Apple Clang/LLD | **REJECT** |
| **Limine** | BSD-2-Clause | Battle-tested UEFI quirks handling | Uses Limine protocol (not XNU `boot_args` + Apple DT); porting XNU handoff is heavy | **Reference patterns only** |
| **EDK2 `MdePkg` + `OpenCorePkg`** | BSD-2-Clause-Patent / BSD-3-Clause | Industry-standard Apple XNU UEFI booter (`OpenCorePkg` solves AMI/Insyde/Phoenix quirks, Apple DT, GOP, NVRAM, `ExitBootServices`) | Full EDK2 build system is ~300 MB and heavyweight for dual-arch CI | **Adopt protocols/patterns & headers** |
| **Harden existing `tools/bootloader/` (`EdenBoot`)** | MPL-2.0 (+ BSD-3-Clause `OpenCorePkg` patterns) | Already boots XNU Mach-O + kexts/kernelcache on `arm64` & `amd64`, zero external toolchain deps (compiles in <2s with Clang/LLD to PE32+), ~38 KB binary | Needs real-firmware hardening checklist below | **SELECT (Primary)** |

**Decision:** Harden `tools/bootloader/{uefi_stub.c,uefi_stub_arm64.c}` into unified **`EdenBoot`** (sharing common `edenboot_common.{h,c}` for GPT/ESP/plist/GOP/boot-picker/A-B slot logic while keeping arch-specific handoff in `uefi_stub_{x64,arm64}.c` and `xnu_handoff{,_arm64}.S`), directly adopting proven UEFI protocol structures and firmware-quirk workarounds from **EDK2 `MdePkg` (`BSD-2-Clause-Patent`)** and **Acidanthera `OpenCorePkg` (`BSD-3-Clause`)**.

#### Mandatory Real-Firmware UEFI 2.10 Compliance Checklist (`arm64` + `amd64`)
1. **Zero-Allocation `ExitBootServices` Retry Loop (Fix `uefi_stub_arm64.c:3056-3098`):**
   - Pre-allocate `map_buf` **once** before the loop with `mapsize + 64 * descsize` slack (handling AMI/Insyde/Qualcomm timer allocations).
   - Silence ConOut (`gMirrorConOut = 0`) and flush blackbox logs *before* the loop.
   - Loop up to 8 attempts calling **only** `GetMemoryMap()` → `ExitBootServices(ImageHandle, MapKey)`. Zero `AllocatePool`/`FreePool`/`Print` calls between attempts.
2. **Arbitrary Physical RAM Base & Relocatable Load (`arm64` + `amd64`):**
   - **`arm64`:** Delete hardcoded `KERNEL_MIN_PHYS = 0x50000000ULL` (`uefi_stub_arm64.c:586`). Scan `EfiConventionalMemory` descriptors, pick the lowest 2 MiB-aligned region `>= ram_base + 32 MiB` with `>= kernel_span + 64 MiB` contiguous space (works on RPi4/5 `0x0`, QEMU `0x40000000`, Ampere/Snapdragon `0x80000000`+). Raise `cpu_mpidr[]` from `16` to `MAX_BOOT_CPUS = 128` (`uefi_stub_arm64.c:1212`).
   - **`amd64`:** Remove the `*(volatile UINT64 *)0x6000ULL` write (`uefi_stub.c:2987`) unless explicit `eden_ci_probe=1` boot-arg is set. Support dynamic `kslide` (2 MiB-aligned relocation via `AllocatePages(AllocateMaxAddress, ...)` below 4 GiB for `boot_args`/kernel, falling back across fragmented low-RAM holes on real UEFI PCs) and widen `xnu_handoff.S` pointers to 64-bit `movq`.
3. **Full GOP Mode Enumeration, Pixel Format & EDID:**
   - Enumerate all GOP modes via `QueryMode(0..MaxMode-1)`. Prefer the native EDID timing (from `EFI_EDID_ACTIVE_PROTOCOL` / `EFI_EDID_DISCOVERED_PROTOCOL`), else the highest-resolution 32-bpp linear mode (`PixelBlueGreenRedReserved8BitPerColor`, `PixelRedGreenBlueReserved8BitPerColor`, or 32-bit `PixelBitMask`), calling `SetMode()` if firmware booted in a smaller POST mode.
   - Record `pixel_format` (`BGRX`, `RGBX`, or `BitMask` masks) and raw 128/256-byte EDID blob in the Apple DeviceTree `/chosen/eden-display` node so `IOGOPFramebuffer` and `SkyLightServer` never swap R/B channels and can auto-enable `2x` HiDPI on `>= 2200px` laptop panels.
4. **ACPI 2.0 `RSDP`, `SMBIOS 3.x` & `arm64` Dual-Path FDT/ACPI:**
   - Forward `EFI_ACPI_20_TABLE_GUID` (`XSDT`, `MADT`, `MCFG`, `FADT`, `SPCR`, `GTDT`) and `EFI_SMBIOS3_TABLE_GUID` (falling back to `SMBIOS_TABLE_GUID`) into Apple DT `/efi/configuration-table` and `/chosen` (populating real hardware model/manufacturer/serial for System Settings → About).
   - On `arm64`, preserve FDT-first → ACPI-second discovery (`uefi_stub_arm64.c:1152-1215`), adding 16550/DW-APB MMIO UART detection from ACPI `SPCR` (`InterfaceType = 0x00/0x02/0x12`) alongside PL011 (`0x03`).
5. **UEFI Runtime Services & NVRAM Preservation:**
   - Replace the zeroed `EFI_SYSTEM_TABLE_64` stub (`uefi_stub.c:3007-3012`) with real `efiRuntimeServicesPageStart`/`Count` descriptors from the final `GetMemoryMap` (guarded by `eden_efi_rt=0` safe-mode escape hatch for buggy firmwares), enabling XNU `EFINVRAM` and `edenslotctl` to read/write `EdenBootSlot` and `BootOrder` UEFI NVRAM variables.
6. **GPT Partition Discovery & A/B Slot Loading:**
   - Enumerate `EFI_BLOCK_IO_PROTOCOL` / `EFI_SIMPLE_FILE_SYSTEM_PROTOCOL` handles to locate the ESP and match `EdenOS System A` / `EdenOS System B` GPT partition GUIDs, passing `root-uuid=<PARTUUID>` in `boot_args->CommandLine` so XNU `IOGUIDPartitionScheme` mounts the exact active slot rather than hardcoded MBR slice 1.

#### Boot Picker & Panic-Safe A/B Fallback State Machine
- **Metadata Store:** Dual-persisted in `\EFI\EDEN\EdenBoot.plist` on the FAT32 ESP (primary, works even on UEFI firmwares with broken/read-only NVRAM!) and mirrored to UEFI NVRAM variable `EdenBootState` (GUID `4544454E-4F53-424F-4F54-534C4F540001`):
  ```xml
  <!-- \EFI\EDEN\EdenBoot.plist -->
  <dict>
    <key>ActiveSlot</key><string>A</string>          <!-- "A" or "B" -->
    <key>PendingSlot</key><string>B</string>         <!-- "" when none -->
    <key>TriesRemaining</key><integer>2</integer>    <!-- decremented by EdenBoot before EBS -->
    <key>SlotAUUID</key><string>...</string>         <!-- GPT Partition GUID for p2 -->
    <key>SlotBUUID</key><string>...</string>         <!-- GPT Partition GUID for p3 -->
    <key>DataUUID</key><string>...</string>          <!-- GPT Partition GUID for p4 -->
    <key>DefaultBootArgs</key><string></string>
  </dict>
  ```
- **Zero-Delay Normal Boot & On-Demand Picker:** On boot, `EdenBoot` polls `SimpleTextInput` for 0 ms (checking if `Option`/`Alt`, `Esc`, or `Space` is already held, or if `BootMenuOnce=true`). If not held, it boots immediately with zero delay. If held, it renders a clean, minimal GOP/text **EdenBoot Picker** showing:
  1. `EdenOS (Slot A — Active)` / `EdenOS (Slot B — Previous / Pending)`
  2. `EdenOS Recovery / Single-User (-s)`
  3. `UEFI Firmware Settings` (`OsIndications` bit 0)
- **Panic-Safe Rollback Algorithm:**
  1. If `PendingSlot` is set (`"B"`) and `TriesRemaining > 0`: `EdenBoot` decrements `TriesRemaining` on the ESP (`\EFI\EDEN\EdenBoot.plist`, atomic write-temp + rename before `ExitBootServices`), appends `eden_slot=B eden_pending=1 root-uuid=<SlotBUUID>` to `CommandLine`, and boots `\EFI\EDEN\slot-B\kernelcache`.
  2. If Slot B panics or hangs before desktop health check, the user or watchdog reboots; after `TriesRemaining` hits `0`, `EdenBoot` clears `PendingSlot`, logs `LastFailedSlot=B`, and **automatically boots `ActiveSlot` (`A`)** with `eden_rollback_from=B` so `Settings.app` surfaces a clean rollback banner.
  3. If Slot B boots cleanly and `loginwindow` reaches healthy desktop (or headless multi-user target), `edenslotctl --mark-healthy` promotes `ActiveSlot = B`, clears `PendingSlot`, and resets `TriesRemaining = 0`.

---

### 2.2 Tier-1 Bare-Metal Driver Bring-Up Matrix (Zero GPL, Upstream-First)

Every driver below must compile cleanly for both `arm64` and `amd64` and be added to `Kernel/Extensions/Makefile` (unified dual-arch kext staging into `../build/sysroot-{arm64,amd64}/System/Library/Extensions`).

| Domain | Target Driver / Kext | Upstream Permissive Source & License | Concrete Bring-Up Plan (`arm64` + `amd64`) |
| :--- | :--- | :--- | :--- |
| **PCIe Bus & Interrupts** | `IOPCIFamily` + `EdenPCIECAMBridge` | Apple OSS `IOPCIFamily` (`APSL-2.0`) + FreeBSD `sys/dev/pci` (`BSD-2-Clause`) | Add ACPI `MCFG`/`_PRT` path to `EdenPCIECAMBridge` for ARM64 ACPI systems; add multi-vector MSI-X allocation (`allocateInterrupts`) and 64-bit BAR window programming on both arches; enforce DMA address masks cleanly for devices without IOMMU. |
| **NVMe Storage** | `IONVMEFamily` | Existing clean-room (`MPL-2.0`) + FreeBSD `sys/dev/nvme` quirk tables (`BSD-2-Clause`) | Add multi-queue MSI-X (1 I/O queue/CPU up to 8), scatter-gather PRP list direct DMA (bypassing 64 KiB bounce copy on page-aligned I/O), and FreeBSD-derived quirks (Samsung PM9A1/980/990, WD SN770/SN850, Kioxia, Phison E18/E26 APST/reset delays). |
| **SATA Storage** | `EdenAHCIPort` | Existing (`MPL-2.0`) + FreeBSD `sys/dev/ahci` (`BSD-2-Clause`) | Add NCQ (`READ/WRITE FPDMA QUEUED`) and ATAPI packet read for optical media. |
| **USB 3.x & Hubs** | `EdenXHCIPort` + `IOUSBFamily` | Existing (`MPL-2.0`) + FreeBSD `sys/dev/usb/controller/xhci.c` (`BSD-2-Clause`) | **Critical:** Implement **USB Hub class driver** + xHCI `RouteString` / Multi-TT / Hub Slot Context (`EdenXHCIPort.cpp`), UAS (USB Attached SCSI) for fast USB3 SSDs, and controller quirks (Intel Panther/Alder/Meteor Lake, AMD FCH, ASMedia ASM1042/3142, Raspberry Pi VL805). |
| **Wired Ethernet (PCIe)** | `EdenIntelE1000e`, `EdenIntelIGC`, `EdenRealtek8169` | FreeBSD `if_em`/`if_igc`/`if_re` (`BSD-2-Clause`) | Add **MSI/MSI-X** to `EdenIntelE1000e` and `EdenRealtek8169`; add `EdenIntelIGC` for Intel I225-V/I226-V 2.5GbE; add RTL8125/8126 2.5GbE + PHY microcode init to `EdenRealtek8169`; add all to `Kernel/Extensions/Makefile`. |
| **USB Ethernet (Lifeline)** | `EdenUSBEthernet` (`CDC-ECM`, `CDC-NCM`, `ASIX AX88179`) | FreeBSD `if_cdce` / `if_axge` / `if_ure` (`BSD-2-Clause`) | **High-value bare-metal lifeline:** Most modern thin laptops (ThinkPad/Framework/Mac-like ultrabooks) and ARM64 SBCs have USB-C/USB-A dongles; CDC-ECM/NCM + ASIX AX88179 + Realtek RTL8153 (`ure`) gives instant internet during bring-up even before native Wi-Fi is matched. |
| **Wi-Fi (802.11ac/ax + WPA2/WPA3)** | `IO80211Family` + `EdenIwlWifi` (`iwx`/`iwm`/`iwlwifi`) + `EdenRtw88` + `airportd` (`wpa_supplicant`) | OpenBSD `if_iwx`/`if_iwm` (`ISC`, ~12k LoC, ultra-clean!) + FreeBSD `net80211` (`BSD-2-Clause`) + `wpa_supplicant 2.11` (`BSD-3-Clause`) | **Architecture:** Port OpenBSD `if_iwx` (`ISC` — supports Intel AX200, AX201, AX210, AX211, BE200, covering >80% of x86/Framework/ThinkPad laptops!) behind `IO80211Controller` (keeping `IO80211VirtualRadio` enabled for QEMU CI when no PCIe Wi-Fi NIC is present). Stage `rtw88` (`BSD-2-Clause` via FreeBSD) as Tier-2 for Realtek laptops. Replace `airportd`'s minimal EAPOL loop with upstream **`wpa_supplicant` (`BSD-3-Clause`, linked against in-tree `OpenSSL 3.5` from `P8-NET-1`)** controlled over its Unix ctrl socket by `CoreServices/airportd` → `CoreWLAN.framework`, unlocking full WPA2-PSK, WPA3-SAE Dragonfly, 802.1X Enterprise, and PMF. |
| **Wi-Fi Firmware Blobs (License Hygiene)** | `/usr/lib/firmware/iwlwifi/` | Redistributable Intel/Realtek binary firmware (`WHENCE` permissive redistribution license, zero GPL) | Never check binary firmware blobs into EdenOS git. Ship an optional `eden-fw-fetch` CLI (and Installer/Live-USB opt-in firmware pack) that downloads verified SHA-256 Intel/Realtek `.ucode` blobs from upstream `linux-firmware` redistributable mirror directly into `/usr/lib/firmware/`. |
| **Bluetooth (HCI + Host Stack)** | `IOBluetoothFamily` (`EdenBTUSB`) + `bluetoothd` + `IOBluetooth.framework` / `CoreBluetooth.framework` | FreeBSD `ng_ubt` (`BSD-2-Clause`) + **Apache Mynewt `NimBLE` (`Apache-2.0`)** + FreeBSD `sdpd`/`libbluetooth` (`BSD-2-Clause`) | **Strictly reject `BlueZ` (GPLv2) and `BTstack` (non-commercial license requires paid commercial fee!).** Build a thin `EdenBTUSB` USB-HCI kext (from FreeBSD `ng_ubt`, `BSD-2-Clause`) exposing `/dev/btusb0` (HCI ACL/SCO/CMD/EVT packets) to userspace `bluetoothd`. Run **Apache `NimBLE` (`Apache-2.0`)** for BLE (GATT/GAP/SM — powers `CoreBluetooth.framework` and BLE mice/keyboards) alongside FreeBSD `BSD-2-Clause` L2CAP/SDP/HIDP host profile logic for Classic BT keyboards/mice/A2DP audio (`IOBluetooth.framework`), feeding HID events directly into `eden-hidd` (`P8-UX-3`) and A2DP audio into `coreaudiod` (`P8-MEDIA-2`). |
| **Bare-Metal GPU & Display** | `IOGOPFramebuffer` (Tier-0) + `EdenDRMBridge` / Mesa `ANV` & `RADV` (Tier-1) | Existing `IOGOPFramebuffer` (`MIT`) + Mainline **Mesa 24.3+** (`MIT` — `ANV` Intel, `RADV` AMD, `Panthor`/`Freedreno` ARM64) | **Tier-0 (Day 1, 100% of hardware):** Upgrade `IOGOPFramebuffer` to map VRAM as **Write-Combining (PAT WC on `x86_64`, Normal-NC on `arm64`)** (10–20× speedup over UC!), export exact `BGRX`/`RGBX` pixel format + EDID to `SkyLightServer` + `libdisplay-info` (`P8-UX-2`), and pair with `Lavapipe`/`SwiftShader` CPU Vulkan (`P8-GPU-2`). **Tier-1 (Real 3D):** Extend `P8-GPU-2`'s thin XNU accelerator userclient model (`IOAccelerator` / `EdenGPUGEM`) with minimal PCIe GEM buffer-object + command-submission kexts for Intel Gen11–Xe (`ANV`) and AMD RDNA2/3 (`RADV`), letting mainline Mesa Vulkan 1.3 (`MIT`) drive `SkyLightServer` (`P8-GPU-4`) and `Metal.framework` (`P8-GPU-3`) natively with zero Linux GPLv2 DRM kernel code copied. |
| **Laptop Essentials (ACPI, Touchpad, Audio)** | `EdenACPIPower` (`P8-DSK-4`), `EdenI2CHID`, `EdenIntelHDA` (`P8-MEDIA-1`) | **`uACPI` (`MIT`)** (embedded AML interpreter) + **`VoodooI2C` (`BSD-3-Clause`)** patterns + `P8-MEDIA-1` HDA codec graph | Embed **`uACPI` (`MIT`)** in `IOACPIFamily` (portable C99, works on `arm64` + `amd64`!) to evaluate `_CRS`, `_BIF`/`_BST` battery, `_LID`, and backlight `_BCM`/`_BQC` methods (`P8-DSK-4`). Port `VoodooI2C` (`BSD-3-Clause`) DesignWare I2C + I2C-HID Precision Touchpad kext feeding `ABS_MT_*` multitouch reports into `eden-hidd` (`P8-UX-3`). Complete `EdenIntelHDA` `GET_CONN_LIST` + EAPD + jack-sense (`P8-MEDIA-1`) for Realtek `ALC256`/`ALC295`/`ALC1220`. |

---

## 3. Live-USB / Hybrid ISO, Graphical OS Installer & First-Boot OOBE

### 3.1 Unified Bootable Live-USB Image Layout (`arm64` + `amd64`)

Replace the obsolete FreeBSD `ISO/build.sh` and MBR-only `tools/image/disk.py` with a **single rootless, reproducible GPT Live-USB `.img`** (`tools/mkimage.sh --format live-usb --arch arm64|amd64|universal`) flashable via `dd`, `balenaEtcher`, or Rufus onto any USB stick (and directly bootable in QEMU):

```text
GPT Live-USB Image (~1.4 GiB compressed, single-arch or ~2.2 GiB universal):
├── LBA 0..33         Protective MBR + Primary GPT Header & Table
├── p1 (512 MiB)      EFI System Partition (FAT32, GUID C12A7328-F81F-11D2-BA4B-00A0C93EC93B)
│   ├── EFI/BOOT/BOOTX64.EFI            (EdenBoot amd64)
│   ├── EFI/BOOT/BOOTAA64.EFI           (EdenBoot arm64)
│   ├── EFI/EDEN/EdenBoot.plist         (LiveMode=true, boot-args="eden_live=1")
│   ├── EFI/EDEN/live-amd64/kernelcache (x86_64 Mach-O + bare-metal kexts)
│   └── EFI/EDEN/live-arm64/kernelcache (arm64 coalesced kernelcache + bare-metal kexts)
├── p2 (1.0–1.8 GiB)  EdenOS Live Payload (HFS+ Read-Only, Label "EdenOS Live")
│   ├── LiveOS/system-arm64.tar.zst     (Streaming zstd-compressed System root for Installer)
│   ├── LiveOS/system-amd64.tar.zst     (Streaming zstd-compressed System root for Installer)
│   ├── LiveOS/system-*.sha256          (Integrity manifest)
│   └── <Live bootable root tree>       (Mounted R/O with writable RAM tmpfs/union over /var, /tmp, /Users/live)
└── LBA -33..-1       Backup GPT Table & Header
```

**Live Boot Flow:** `EdenBoot` boots with `eden_live=1`, XNU mounts `p2` read-only (`IOGUIDPartitionScheme` + `EdenXHCIPort` USB Mass Storage + `IONVMEFamily`/`EdenAHCIPort`), `launchd` mounts writable `tmpfs` over `/private/var`, `/private/tmp`, and `/Users/live`, and `loginwindow` auto-starts the Live Harmony desktop presenting a clean two-card welcome sheet: **"Try EdenOS"** (dismisses into full desktop) and **"Install EdenOS"** (launches `Install EdenOS.app`).

### 3.2 Target Disk Partition Layout (Dual-Slot A/B + Persistent User Data)

Every installed EdenOS disk (NVMe, SATA, or VirtIO-Blk) uses a clean **4-partition GPT layout** engineered for atomic A/B OTA updates and **100% FREEDOM compliance** (System A/B are standard writable HFS+ volumes — never SSV-locked — while user data lives on an independent Data volume):

| Partition | Name | Type GUID | Filesystem | Size | Purpose & Mount Point |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **`p1`** | `EFI` | `C12A7328-F81F-11D2-BA4B-00A0C93EC93B` | **FAT32** | **512 MiB** | `BOOTX64.EFI` / `BOOTAA64.EFI`, `\EFI\EDEN\EdenBoot.plist`, `slot-A/kernelcache`, `slot-B/kernelcache` |
| **`p2`** | `EdenOS System A` | `48465300-0000-11AA-AA11-00306543ECAC` | HFS+ *(future APFS)* | **16 GiB** | Base OS Slot A (`/System`, `/usr`, `/bin`, `/sbin`, `/Library` base). Root-writable per FREEDOM policy. |
| **`p3`** | `EdenOS System B` | `48465300-0000-11AA-AA11-00306543ECAC` | HFS+ *(future APFS)* | **16 GiB** | Inactive OTA target / Instant Rollback Slot B (exact mirror structure of `p2`). |
| **`p4`** | `EdenOS Data` | `48465300-0000-11AA-AA11-00306543ECAC` | HFS+ *(future APFS)* | **Remainder** | Persistent owner data mounted at `/System/Volumes/Data` and firmlinked/symlinked into `/Users`, `/Applications`, `/opt/homebrew`, `/usr/local`, `/private/var`, `/private/etc/eden-local`. **Never touched by A/B OS upgrades!** |

> **Why Firmlinks / Persistent Data Volume Matters:** Separating `p2`/`p3` (OS) from `p4` (Data) guarantees that an OTA upgrade writes a pristine new OS into inactive slot `p3` while preserving 100% of `/Users`, `/Applications`, `/opt/homebrew` (`arm64`), `/usr/local` (`amd64`), Keychains, and `/etc/eden-local` configs across upgrades and rollbacks. For small CI/QEMU test disks (< 40 GiB), the installer scales `p2`/`p3` down proportionally (minimum 4 GiB each).

### 3.3 Graphical Harmony OS Installer (`Install EdenOS.app`)

Location: `/System/Library/CoreServices/Install EdenOS.app` (distinct from `CoreServices/Installer.app` which remains the `.pkg` package installer). Built with shared **Harmony Design System** (`P8-HARM-1..3`, Light/Dark, Phosphor icons, Opt-In Blur OFF by default) over `DiskArbitration` (`P8-FS-2`), `diskutil`, and in-tree `contrib/libarchive` + `Libraries/libcompression` (`zstd`):

1. **Step 1 — Welcome & Disk Selection:** Enumerates physical disks via `DiskArbitration` (filtering out the booted Live-USB device!), displaying model, bus (`NVMe` / `SATA` / `USB`), capacity, and existing partitions.
2. **Step 2 — Partition Confirmation:** Explicit safe-erase confirmation modal showing exact target device (`/dev/diskN`), model, and the 4-partition GPT A/B+Data layout preview.
3. **Step 3 — Installing EdenOS (Live Progress):**
   - Writes GPT partition table (`p1` FAT32 512 MiB, `p2` 16 GiB, `p3` 16 GiB, `p4` remainder) via `diskutil` / `newfs_msdos` / `newfs_hfs`.
   - Streams `LiveOS/system-<arch>.tar.zst` directly into `p2` via `libarchive` + `zstd` while verifying SHA-256 on the fly.
   - Initializes `p4` (`Users/`, `Applications/`, `var/`, `etc/eden-local/`, `opt/homebrew/` or `usr/local/`) and creates root firmlinks/symlinks in `p2`.
   - Stages `BOOT{X64,AA64}.EFI`, `slot-A/kernelcache`, and `EdenBoot.plist` (with exact `SlotAUUID`/`SlotBUUID`/`DataUUID`) onto `p1`, and registers an `EdenOS` UEFI `BootXXXX` entry via `EFINVRAM` (when Runtime Services are available).
   - Leaves `/var/db/.EdenSetupDone` **absent** on `p4` so the installed system launches OOBE on first boot.
4. **Step 4 — Complete:** Clean unmount/sync of `p1`/`p2`/`p4` and **"Restart Now"** button.

### 3.4 First-Boot Setup Assistant (`Setup Assistant.app`, OOBE)

Triggered automatically by `CoreServices/loginwindow/loginwindow.c` before starting the Login Screen whenever `/var/db/.EdenSetupDone` is absent (and `eden.autologin=1` CI override is not set):

- **Window & Design:** Centered `680×500pt` Harmony card over the full-bleed EdenOS wallpaper (no menu bar clutter, Back/Continue footer, Light/Dark aware, zero cloud account prompts, zero telemetry):
  1. **Language & Keyboard Layout:** Populates live layouts from `P8-UX-3` `libxkbcommon` / `xkeyboard-config` (`US`, `UK`, `IN`, `DE`, `FR`, `JP`, etc.) with an instant test typing field.
  2. **Region & Timezone:** Searchable city/timezone selector wired to `/etc/localtime` (`tzdata` already in-tree).
  3. **Network / Wi-Fi (Skippable):** Live SSID list from `CoreServices/airportd` + `CoreWLAN.framework` (or Ethernet connected badge); includes **"Continue Without Internet"** button so offline installs always succeed.
  4. **Create Owner Account:** Full Name, Account Name, Password + Confirm (writes `/etc/eden-passwd` + `/etc/master.passwd` + `/etc/eden-login-user`, creates `/Users/<name>` on `p4`, initializes auto-unlocked `securityd` Keychain from `P8-NET-1`, grants `wheel`/`admin` membership).
  5. **Choose Your Look (Harmony):** Live-preview switcher for **Harmony Modern** (default) vs **Harmony Classic**, **Light** vs **Dark**, **Accent Color** (6 Eden accents), and **Translucent Blur** toggle (**OFF by default** per `P8-HARM-3`).
- **Handoff:** Touches `/var/db/.EdenSetupDone`, applies preferences via `cfprefsd`, emits `org.edenos.harmony.themeChanged`, and exits cleanly so `loginwindow` transitions directly into the newly created owner's desktop session without a reboot.

---

## 4. Atomic A/B OTA System Update Architecture

### 4.1 Update Manifest, Payload Format & Cryptographic Verification

#### Payload Delivery Comparison (Zero GPL)

| Approach | Typical Update Size | Bandwidth | Atomicity | Complexity | Verdict |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **Full `tar.zst` Image Stream** | ~1.2–1.5 GiB | High | 100% atomic into inactive slot | Very Low | **Baseline / Fallback** (always supported for major jumps or fresh recovery) |
| **Chunked Content-Addressed Delta (`zstd` chunks over HTTP Range / `libcurl` H2/H3)** | **~30–80 MiB** (typical point release) | **15–30× lower** | 100% atomic (assembles complete inactive slot from local active slot chunks + fetched missing chunks) | Moderate (~800 LoC C using in-tree `libcurl` + `zstd` + `OpenSSL 3.5` SHA-256) | **SELECT (Primary)** — inspired by `desync`/`casync` (MIT/BSD content-defined FastCDC chunking) |

**How Chunked Delta Works Without Extra Heavy Dependencies:**
- Release CI generates a signed JSON manifest (`update-manifest-v1.json`) + FastCDC (`64 KiB` average) content-defined chunk index (`eden-os-<ver>-<arch>.caidx`) and `zstd`-compressed chunks (`chunks/<sha256>.zst`) hosted on any static CDN / HTTP server.
- On the client, `softwareupdated` indexes the currently running active slot (`p2`), computes which chunk hashes already exist locally, downloads **only the missing/changed chunks** (~30–80 MiB) via parallel `libcurl` HTTP/2–3 (`P8-NET-4`), verifies every chunk's SHA-256, and writes the assembled new OS tree into inactive slot `p3` (plus `slot-B/kernelcache` onto `p1`).
- **Signature Verification & FREEDOM Policy:**
  - Every `update-manifest-v1.json` carries a detached **Ed25519 signature** (`update-manifest-v1.json.sig`) verified via in-tree **`OpenSSL 3.5` (`EVP_DigestVerify`, `P8-NET-1`)** against `/etc/eden-ota/release-pub.pem`.
  - **FREEDOM Escape Hatch:** Owners can point `softwareupdate --set-catalog <url>` to any self-hosted server, trust additional Ed25519 keys in `/etc/eden-local/ota-keys/`, or pass `--allow-unsigned` for local developer builds.

### 4.2 End-to-End Safe Rollback Lifecycle

```text
[Running Slot A (p2)]
   │
   ├─ 1. Background check/download: softwareupdated fetches manifest + Ed25519 verify
   ├─ 2. Stage into inactive Slot B (p3): assemble changed zstd chunks + verify root SHA-256
   ├─ 3. Stage kernelcache into ESP (p1): \EFI\EDEN\slot-B\kernelcache
   ├─ 4. Mark pending: edenslotctl --set-pending B --tries 2  (atomic update to EdenBoot.plist)
   ├─ 5. Notify user: Settings badge + "Restart to Update" (NEVER forced reboot!)
   │
   ▼  [User clicks Restart]
[EdenBoot (BOOTX64.EFI / BOOTAA64.EFI)]
   │
   ├─ Reads EdenBoot.plist: Active=A, Pending=B, Tries=2
   ├─ Decrements Tries -> 1 (atomic ESP write), boots slot-B/kernelcache + root-uuid=<SlotB>
   │
   ├──► [HAPPY PATH: Slot B boots cleanly]
   │       └─ loginwindow reaches healthy desktop -> runs `edenslotctl --mark-healthy`
   │          -> EdenBoot.plist: Active=B, Pending="", Tries=0. (Slot A stays intact for manual rollback!)
   │
   └──► [PANIC / HANG PATH: Slot B fails twice]
           └─ Reboot 1: Tries 1 -> 0, boots Slot B -> panics again
           └─ Reboot 2: Tries == 0 -> EdenBoot clears Pending=B, boots Active=A with `eden_rollback_from=B`
              -> Settings.app displays non-intrusive "Update to vX.Y rolled back safely" notice.
```

### 4.3 CLI & Settings UI Compatibility
- **Apple-Compatible CLI (`/usr/sbin/softwareupdate`):**
  - `softwareupdate -l` / `--list`: Checks catalog, displays available version, size (delta vs full), and release notes.
  - `softwareupdate -d -a` / `--download --all`: Downloads and stages into inactive slot without rebooting.
  - `softwareupdate -i -a` / `--install --all`: Stages, marks pending, and prompts (or `--restart` when explicitly requested).
  - `softwareupdate --rollback`: One-command owner rollback to the previous slot via `edenslotctl --switch-slot`.
- **Slot Manager CLI (`/usr/sbin/edenslotctl`):** `status`, `--set-pending <A|B> --tries N`, `--mark-healthy`, `--switch-slot <A|B>` (atomic `EdenBoot.plist` + optional UEFI NVRAM sync).
- **System Settings UI (`CoreServices/SystemSettings` → General → Software Update):** Shows current version/build/active slot (`Slot A`), checks for updates asynchronously via `softwareupdated`, displays progress bar + "Restart Now" button, and offers a clean "Previous Version Rollback" disclosure.

---

## 5. Concrete Staged Implementation Plan (`P8-HW-1` .. `P8-HW-5`)

All 5 work packages have **strictly disjoint file ownership** for parallel fleet execution, zero GPL/AGPL dependencies, and mandatory dual-arch (`arm64` + `amd64`) verification gates.

| Work Package | Owned Paths (Strictly Disjoint) | Upstream Libraries & Licenses | Phase 8 Dependencies | Dual-Arch Verification Gate (`arm64` + `amd64`) |
| :--- | :--- | :--- | :--- | :--- |
| **`P8-HW-1` — Production `EdenBoot` (UEFI 2.10, GOP/EDID, Relocatable RAM, A/B Slot Picker & Panic Rollback)** | `tools/bootloader/**`, `Kernel/xnu/osfmk/{arm64,x86_64}/start.s`, `BSD/usr.sbin/edenslotctl/**`, `tools/tests/HB-P8-HW-1-edenboot-ab-gate.sh` | EDK2 `MdePkg` (`BSD-2-Clause-Patent`) + `OpenCorePkg` (`BSD-3-Clause`) protocol/quirk patterns | Independent (starts immediately) | **`HB-P8-HW-1-edenboot-ab-gate.sh --arch both`:** (1) `ExitBootServices` stale-key stress test (`ravyn_ebs_test=1`, 0 allocations in retry loop); (2) Simulated A/B panic-rollback test: mark Slot B pending (`tries=2`) with a deliberate panic kernel → verify automatic fallback to Slot A on boot #3 with `eden_rollback_from=B`; (3) GOP `BGRX`/`RGBX` + EDID DT publication check; (4) `arm64` non-`0x40000000` RAM base boot test. |
| **`P8-HW-2` — Bare-Metal Tier-1 Storage, USB Hubs, Wired/USB-Ethernet & `IOGOPFramebuffer` WC** | `Kernel/Extensions/{IOPCIFamily,IONVMEFamily,EdenAHCIPort,EdenXHCIPort,EdenIntelE1000e,EdenIntelIGC,EdenRealtek8169,EdenUSBEthernet,IOGraphics,Makefile}/**`, `tools/tests/HB-P8-HW-2-baremetal-drivers-gate.sh` | FreeBSD `if_em`/`if_igc`/`if_re`/`if_cdce`/`if_axge`/`nvme`/`xhci` (`BSD-2-Clause`) | Independent (parallel with `P8-HW-1`) | **`HB-P8-HW-2-baremetal-drivers-gate.sh --arch both`:** Dual-arch QEMU matrix booting with `-device nvme`, `-device qemu-xhci` + `usb-hub` + `usb-storage` + `usb-kbd` + `usb-net` (`CDC-ECM`), `-device e1000e` (MSI), `-device rtl8139`/`r8169`; verify unified `Kernel/Extensions/Makefile` stages all kexts into both sysroots (`lipo -archs` clean), `IOGOPFramebuffer` WC mapping + EDID active, and bare-metal UEFI hardware smoke checklist (`Docs/tests/baremetal-smoke-checklist.md`) passes on real x86_64/arm64 hardware. |
| **`P8-HW-3` — Real Wi-Fi (`iwx`/`wpa_supplicant`), Bluetooth (`ng_ubt`/`NimBLE`), ACPI (`uACPI`) & I2C-HID Touchpad** | `Kernel/Extensions/{IO80211Family,EdenIwlWifi,IOBluetoothFamily,IOACPIFamily,EdenI2CHID}/**`, `CoreServices/{airportd,bluetoothd}/**`, `Frameworks/{IOBluetooth,CoreBluetooth}/**`, `contrib/{wpa_supplicant,nimble,uacpi}/**`, `tools/tests/HB-P8-HW-3-wifi-bt-laptop-gate.sh` | OpenBSD `if_iwx` (`ISC`), `wpa_supplicant 2.11` (`BSD-3-Clause`), FreeBSD `ng_ubt`/`sdpd` (`BSD-2-Clause`), Apache `NimBLE` (`Apache-2.0`), `uACPI` (`MIT`), `VoodooI2C` (`BSD-3-Clause`) | `P8-NET-1` (OpenSSL 3.5), `P8-UX-3` (`eden-hidd`), `P8-DSK-4` (`powerd`) | **`HB-P8-HW-3-wifi-bt-laptop-gate.sh --arch both`:** (1) `wpa_supplicant` + `airportd` WPA2/WPA3-SAE handshake against `IO80211VirtualRadio` (CI preserved) + `EdenIwlWifi` PCI probe unit test; (2) `bluetoothd` + `NimBLE` GATT/HID loopback over virtual HCI pipe injecting HID events to `eden-hidd`; (3) `uACPI` DSDT/battery/lid parse gate; (4) `0` GPL/AGPL symbols (`license-audit`). |
| **`P8-HW-4` — Unified GPT Live-USB Pipeline, `Install EdenOS.app` & First-Boot `Setup Assistant.app` (OOBE)** | `tools/mkimage.sh`, `tools/image/{gpt.py,liveusb.py}`, `CoreServices/{InstallEdenOS,SetupAssistant}/**`, `CoreServices/loginwindow/loginwindow.c` (OOBE hook), `tools/tests/HB-P8-HW-4-liveusb-installer-oobe-gate.sh` | In-tree `contrib/libarchive` (`BSD-2-Clause`), `Libraries/libcompression` (`zstd`, `BSD-3-Clause`), `libxkbcommon` (`P8-UX-3`) | `P8-HW-1`, `P8-FS-2` (`DiskArbitration`), `P8-UX-3`, `P8-HARM-1..3` | **`HB-P8-HW-4-liveusb-installer-oobe-gate.sh --arch both`:** (1) Boot GPT Live-USB `.img` in QEMU attached to blank 40 GiB NVMe target disk; (2) Run `Install EdenOS.app` → verify 4-partition GPT (`p1` FAT32 512 MiB, `p2`/`p3` HFS+ A/B, `p4` Data) + SHA-256; (3) Detach Live-USB, cold-boot target disk → verify `Setup Assistant.app` launches, creates owner account, writes `/var/db/.EdenSetupDone`, and enters desktop; (4) **Mandatory `2x` Retina Light + Dark QMP PNG visual critique (`>= 2` passes)** for Installer + OOBE. |
| **`P8-HW-5` — Atomic A/B OTA Engine (`softwareupdated`, `softwareupdate` CLI & Settings Software Update Pane)** | `Services/softwareupdated/**`, `BSD/usr.sbin/softwareupdate/**`, `CoreServices/SystemSettings/{SSSoftwareUpdatePane.*,SSAppController.m}`, `tools/build-ota-bundle.py`, `tools/tests/HB-P8-HW-5-ota-ab-gate.sh` | In-tree `OpenSSL 3.5` (`Apache-2.0`), `libcurl` (`MIT`), `zstd` (`BSD-3-Clause`), FastCDC (`MIT`) | `P8-HW-1`, `P8-HW-4`, `P8-NET-1`, `P8-NET-4`, `P8-HARM-1..3` | **`HB-P8-HW-5-ota-ab-gate.sh --arch both`:** Local HTTP OTA server hosting Ed25519-signed delta chunk bundle (`v1.0 → v1.1`): (1) `softwareupdate -l` + `-i -a` downloads only delta chunks (<15% of full root size), verifies Ed25519 signature (and rejects tampered signature!), stages Slot B, sets `tries=2`; (2) Reboot → boots Slot B (`v1.1`), `edenslotctl --mark-healthy` promotes B → verifies `/Users` & `/Applications` on `p4` untouched; (3) `softwareupdate --rollback` cleanly reverts to Slot A (`v1.0`); (4) Settings Software Update pane Light/Dark QMP visual check. |

### Bare-Metal Hardware Bring-Up Smoke Checklist (Reference Target Matrix)
Before declaring Bare-Metal Beta, validate the `P8-HW-1..5` Live-USB image on at least one machine per tier:
1. **`amd64` Laptop (e.g., ThinkPad X1/T14 or Framework 13/16):** UEFI POST → `EdenBoot` native GOP EDID → NVMe + xHCI Hub + I2C-HID Touchpad + Intel AX210/AX211 Wi-Fi (or USB-C Ethernet) + ALC256/ALC295 HDA + ACPI Battery/Lid → Install to NVMe → OOBE → OTA A/B cycle.
2. **`amd64` Desktop (Intel/AMD UEFI AMI/Insyde):** UEFI `ExitBootServices` retry → NVMe + SATA + Intel I225-V / Realtek RTL8125 → GOP WC fallback → Mesa `ANV`/`RADV` Vulkan 1.3 path.
3. **`arm64` Hardware (EDK2 UEFI on Apple Silicon VM / Ampere / Raspberry Pi 4–5 / Snapdragon X):** Non-`0x40000000` physical RAM relocation → FDT/ACPI dual-path → NVMe/USB3 → `EdenBoot` A/B slot switch → Harmony Retina desktop.
