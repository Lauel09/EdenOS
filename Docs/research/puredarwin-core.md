# PureDarwin study: what a kext-ready core can learn from it

Sprint 11, worker P1 (host-only research lane). Model: hy4-flash-free.

**Scope and method.** This is a read-only study. PureDarwin repositories were
shallow-cloned (`--depth 1`) to `$RT/research/puredarwin/`; nothing was built,
booted or installed. No code, pseudo-code or translated snippets from those
repositories are reproduced here: only facts, file paths, commit/URL references
and licences. Where a cited file has no per-file licence header, that is stated.
GPL code was not read beyond its file name (the Darling corecrypto copy in the
PureDarwin tree is named in `handbook/licensing.md` and was not opened).

**Headline finding.** PureDarwin's current answer to "load Apple kexts on a
non-Apple machine" is **not** to load Apple kexts. It builds kexts from source
and links them into a kernel collection (`MH_FILESET`) ahead of boot. The older
PureDarwin did use Apple *binary* kexts under the Apple Binary Driver License,
and recorded exactly where they hurt. That distinction drives the ranking in
section 5.

**Source keys used below.** `PD-web` = `PureDarwin/puredarwin.github.io`
(website/handbook; the repository has no `LICENSE` file and the cited `.md`
pages carry no per-file licence header — project documentation, quoted only as
facts); `PD-main` = `PureDarwin/PureDarwin` (repo licence `PUREDARWIN_LICENSE.txt`
= PD 1.0, a BSD-2-Clause derivative); `xnu-loader` = `PureDarwin/xnu-loader`
(BSD 3-Clause, `LICENSE`); `kc-tools` = `PureDarwin/kc-tools` (BSD 3-Clause,
`LICENSE`); `PDACPIPlatform` = `PureDarwin/PDACPIPlatform` (per-file
`@PUREDARWIN_LICENSE_HEADER_START@` = PD 1.0 on its `.cpp`/`.h`, ACPICA under
`PDACPIPlatform/ACPICA_LICENSE`); `AppleI386GenericPlatform` =
`PureDarwin/AppleI386GenericPlatform` (APSL 2.0, per-file header and `APPLE_LICENSE`).

## 1. Apple kexts on non-Apple machines

### 1.1 What the old PureDarwin actually loaded, and from where

- **Fact.** A minimal set of kexts was needed merely to boot Darwin 9 from USB:
  `AppleACPIPlatform.kext`, `AppleAPIC.kext`, `AppleFileSystemDriver.kext`,
  `AppleRTC.kext`, `AppleSMBIOS.kext`, `IOACPIFamily.kext`, `IOATAFamily.kext`,
  `IOHIDFamily.kext`, `IOPCIFamily.kext`, `IOSCSIArchitectureModelFamily.kext`,
  `IOStorageFamily.kext`, `IOUSBFamily.kext`, `IOUSBMassStorageClass.kext` and
  `System.kext`. Below that set the kernel crashes / never passes "Got boot
  device". Installing a kext meant copying it into
  `/System/Library/Extensions/` and fixing ownership to `root:wheel`, mode 755.
  - Source: `PD-web`, `src/archive/developers/KEXTs/kexts.md`,
    https://github.com/PureDarwin/puredarwin.github.io/blob/master/src/archive/developers/KEXTs/kexts.md
  - Licence: no per-file header; website repo has no licence file.
  - Applies to ravynOS: this is a concrete bottom set for a bootable kext core,
    and a warning that "kernel boots" is not the same as "kexts attach".

- **Fact.** Several of those kexts were **Apple binaries**, not source. The
  project recorded that Apple made drivers available in binary form under the
  *Apple Binary Driver License*, and that without them "not even the XNU kernel
  could boot". Named examples: Darwin 10 `AppleUSBAudio.root.tar.gz` and Darwin 9
  `AppleACPIPlatform.root.tar.gz`, `AppleRTC.root.tar.gz`, `efiboot.root.tar.gz`,
  `GraphicsDrivers.root.tar.gz` from MacOSForge; the Darwin 8 ISO's
  `/System/Installation/apple_binary` set (e.g. `AppleACPIPlatform-39.tar.bz2`,
  `IOATABlockStorage-141.0.3.tar.bz2`, `AppleSMU`, `ApplePMU`, graphics
  drivers). A third-party source replacement, `GenericPlatform-darwin10.zip`,
  is named as an alternative to the binary platform kext.
  - Source: `PD-web`, `src/archive/about/BinaryDrivers.md`,
    https://github.com/PureDarwin/puredarwin.github.io/blob/master/src/archive/about/BinaryDrivers.md
  - Licence: no per-file header; website repo has no licence file. The kexts
    themselves are described there as Apple Binary License / Apple Binary
    Driver License material — we did not obtain or read any of them.
  - Applies to ravynOS: the historical evidence is that *binary Apple kexts
    were treated as bootstrap material*, including the platform expert, but
    that this came with an Apple binary-licence dependency and a "generic"
    replacement was wanted almost immediately. This is directly relevant to
    the goal of loading unmodified Apple kexts: it has been done, but at the
    cost of exactly the closed platform layer we need to replace.

### 1.2 KPI versions, dependency discovery, caches

- **Fact.** Dependencies were resolved with Apple's `kextlibs` and `kextfind`.
  The documented example reports `AppleUSBCDC.kext` requiring bundle IDs
  `com.apple.kpi.libkern = 9.2.2`, `com.apple.kpi.iokit = 9.2.2` and
  `com.apple.iokit.IOUSBFamily = 3.0.8`; `kextfind -case-insensitive -bundle-id
  -substring ...` maps a bundle ID back to its provider kext. The KPI
  pseudo-kexts are `System.kext/PlugIns/Mach.kext`, `Libkern.kext`,
  `IOKit.kext`, `BSDKernel.kext` and `Unsupported.kext`, i.e. the
  `com.apple.kpi.*` bundle IDs. The dependency walk had to be recursive.
  - Sources: `PD-web`, `src/archive/developers/KEXTs/kexts.md` and
    `src/archive/developers/KEXTs/Visualize KEXTs dependencies.md` (same URLs as
    above / `.../KEXTs/Visualize%20KEXTs%20dependencies.md`).
  - Licence: no per-file header; website repo has no licence file.
  - Applies to ravynOS: an Apple kext's `OSBundleLibraries` / KPI version
    requirements are the first compatibility gate, before any driver code
    runs. A checker needs to resolve bundle IDs to providers and walk them
    recursively, and must model the KPI pseudo-kexts as providers.

- **Fact.** `Extensions.mkext` was a cache of installed kexts, unpacked with
  `mkextunpack`; its update was forced by touching
  `$VOLUME/System/Library/Extensions`.
  - Source: `PD-web`, `src/archive/developers/KEXTs/kexts.md` (as above).
  - Licence: as above.
  - Applies to ravynOS: the old "prelinked/mkext cache" path is a cache of
    *on-disk* kexts, a different mechanism from a kernel collection.

- **Fact.** The dependency visualiser flagged a kext as "impure" when its
  payload contained userland executables linked against AppKit, Cocoa,
  Foundation or CoreServices (examples in Apple's `IOSerialFamily.kext`).
  These are the "current blockers" it counts.
  - Source: `PD-web`, `src/archive/developers/KEXTs/Visualize KEXTs dependencies.md`.
  - Licence: as above.
  - Applies to ravynOS: a binary Apple kext may carry helper programs; those
    helpers pull userland frameworks into the dependency question, and a kext
    that matches in IOKit can still be unusable because a helper is missing.

### 1.3 `kextd` / `kmutil`: what PureDarwin records

- **Fact.** PureDarwin's old userland needed `kext_tools` for `halt`: `halt`
  calls `com.apple.KernelExtensionServer` and locks `kextd`; without a running
  `kextd`, shutdown fails with `WARNING: couldn't lock kext manager for reboot`.
  A separate old page records that shutdown did not work in the "Boot" flavour
  precisely because Boot did not run `kextd`. These are the only `kextd` notes
  documented there; the modern build replaces it with an offline kernel
  collection, not with a running `kextd`.
  - Sources: `PD-web`, `src/archive/developers/Halting-the-system.md` and
    `src/archive/users/PureDarwinBoot.md`.
  - Licence: no per-file header; website repo has no licence file.
  - Applies to ravynOS: if we adopt a userland kext server we inherit a
    shutdown dependency; if we link kexts at boot time we avoid it.

- **Fact (`kmutil`, two places).** Apple's XNU README as shipped in the
  PureDarwin tree documents `kmutil create -a x86_64 -Z -n boot sys -B
  BootKernelExtensions.kc -S SystemKernelExtensions.kc -k <kernel>
  --elide-identifier com.apple.driver.AppleIntelTGLGraphicsFramebuffer`,
  with the explicit note that that framebuffer driver "will not link against
  the open source XNU kernel". For arm64 it nests `kmutil inspect` to gather
  the driver list from the current collection and filters out
  `SEPHiber` because it also will not link with the open-source kernel.
  Booting a custom collection on a Mac uses `kmutil configure-boot -v <volume>
  -c <kc>` and Recovery Mode, and only works on the first macOS volume. Separately,
  PureDarwin's ext4 kext Makefile builds on an Intel Mac and installs to
  `/Library/Extensions`, then runs `kmutil load -p /Library/Extensions/ext4.kext`;
  its comment states plainly that **"kmutil refuses a kext without kmod_info"**
  and that `KMOD_EXPLICIT_DECL` / libkmod's `_start`/`_stop` supply what IOKit
  needs. This is the closest recorded material to "load a kext from a macOS
  install": it is PureDarwin's *own* kext, built against the macOS SDK, and
  the gate is a linkable `kmod_info` plus KPI compatibility.
  - Sources: `PD-main`, `src/Kernel/xnu/README.md` (Apple XNU README, no
    per-file licence header; the repo carries `APPLE_LICENSE.txt` and
    `PUREDARWIN_LICENSE.txt`), `src/Kernel/Extensions/ext4/macos/Makefile`
    (ext4 is PD 1.0 per `PD-web` `handbook/licensing.md`; the Makefile has no
    separate header), https://github.com/PureDarwin/PureDarwin.
  - Applies to ravynOS: when considering an Apple kext from a macOS install,
    check for a valid `kmod_info` and for symbols that only exist in Apple's
    closed kernel (the two drivers the README elides are exactly that class
    of problem). `kmutil` is a host-side tool here, not something PureDarwin
    runs in the guest.

- **Fact (modern).** "Modern Darwin does not load kexts from disk at boot."
  The kernel and its boot-time kexts are linked ahead of time into a single
  Mach-O of type `MH_FILESET`, the kernel collection; PureDarwin uses
  `kc-builder` from `kc-tools` for this. The 32-bit ARM target instead uses the
  older prelinked-kernel format via `prelink-builder`.
  - Sources: `PD-web`, `src/handbook/images/kernel-collections.md` (URL
    `https://github.com/PureDarwin/puredarwin.github.io/blob/master/src/handbook/images/kernel-collections.md`);
    `kc-tools`, `README.md`, `src/kc_builder.c`, `src/prelink_builder.c`,
    https://github.com/PureDarwin/kc-tools (BSD 3-Clause).
  - Licence: website doc as above; `kc-tools` BSD 3-Clause.
  - Applies to ravynOS: PureDarwin answers "kexts load reliably" by removing
    runtime kext loading from the critical path. It does **not** demonstrate
    that unmodified Apple kexts can be loaded from a macOS install into a
    fileset KC; that question is `INFO_NEEDED` below.

- **Fact (modern).** The kext list is shared between the image build and the
  guest's `pd-rebuild-kc` via `nix/lib/kc-kexts.nix` — "changing one kext in
  one place and not the other produces a KC that boots on one path and not the
  other". The x86_64 boot list is in **link order**, and includes
  `IOACPIFamily.kext`, `PDACPIPlatform.kext`, `AppleAPIC.kext`,
  `IOPCIFamily.kext`, storage and filesystem families, HID/USB families,
  `IOGOPFramebuffer.kext`, plus `PDFreeBSDKPI.kext` / `PDLinuxKPI.kext`
  compatibility KPIs. Every builder appends each
  `System.kext/PlugIns/*.kext` as a codeless entry to declare the KPI sets.
  - Source: `PD-main`, `nix/lib/kc-kexts.nix`, `nix/lib/kexts.nix`,
    https://github.com/PureDarwin/PureDarwin/blob/main/nix/lib/kc-kexts.nix
  - Licence: repo-level PD 1.0 (`PUREDARWIN_LICENSE.txt`); the cited file has
    no separate header.
  - Applies to ravynOS: link order and the codeless KPI entries are properties
    of the KC mechanism, not of PureDarwin's architecture. A ravynOS KC
    builder needs both, plus a single source of truth for the list.

- **Fact (modern).** Large drivers are split into an **auxiliary** kernel
  collection (`/Library/KernelCollections/AuxiliaryKernelExtensions.kc`)
  loaded once root is mounted; on ext4 roots it needs
  `csr-active-config=0x3` in the boot arguments, verified with
  `sysctl kern.bootargs`. `corecrypto` is required even on the smallest target
  because `read_random()` otherwise dereferences NULL early in boot.
  - Source: `PD-web`, `src/handbook/images/kernel-collections.md`.
  - Licence: no per-file header; website repo has no licence file.
  - Applies to ravynOS: a split boot/aux collection is a way to keep the boot
    collection small without giving up late-loading drivers; the CSR/AMFI
    side effects are part of the contract, not optional extras.

- **Fact (modern traps).** (a) `kc-tools` truncates a `<dict>` after an XML
  comment in a kext's `Info.plist`, so the kext silently loses properties such
  as `IOProviderClass` and never matches. (b) A kext in a collection can only
  call functions exported to it; inline functions from family headers can bind
  to a panic stub, so virtual methods or registry properties are used instead.
  (c) On arm64 the `__LINKINFO`/`__KLD` segment order in a fileset matters;
  wrong order double-faulted corecrypto.
  - Sources: `PD-web`, `src/handbook/images/kernel-collections.md`;
    `kc-tools`, `src/fileset.c` (BSD 3-Clause).
  - Licence: as above.
  - Applies to ravynOS: these are silent-failure modes to test for explicitly
    in any KC path (parse the raw image for the property, not just `ioreg`).

### 1.4 Answer to question 1

PureDarwin loaded a small set of **Apple binary kexts** on non-Apple hardware
in the Darwin 8/9/10 era, sourced from MacOSForge roots and Apple ISOs under
the Apple Binary Driver License; the platform expert
(`AppleACPIPlatform.kext`) was among them and was the least portable part. The
requirements recorded were: a minimal boot kext set, correct ownership/mode,
recursive KPI/family dependency resolution (`kextlibs`/`kextfind`, concrete
KPI versions such as `com.apple.kpi.iokit = 9.2.2`), an `Extensions.mkext`
cache, and a working `kextd` for userland operations such as shutdown — with
`kextd` explicitly identified as the cause of failed shutdown when absent.
`kmutil` does appear, but only as a host-side tool: `kmutil create`/`inspect`
to assemble a collection (eliding Apple drivers that will not link against
open-source XNU), `kmutil configure-boot` for a custom kernel on a Mac, and
`kmutil load` in a Makefile for a PureDarwin kext built with the macOS SDK —
which refuses a kext lacking `kmod_info`. Current PureDarwin does not load
kexts from disk at boot at all: it links them into a kernel collection, so
none of the old runtime mechanisms are part of its current answer.

### INFO_NEEDED (question 1)

- `INFO_NEEDED: whether any PureDarwin release ever loaded an Apple kext taken
  directly from a macOS install (as opposed to a MacOSForge/ISO root) into a
  kernel collection, and with which KC tool version (sources tried: PD-web
  handbook and archive kext/versions/binary-driver pages, PD-main
  `nix/lib/kc-kexts.nix`, kc-tools README and fileset.c, xnu README,
  ext4 `macos/Makefile`, PD_Patches, PD-Code).`
- `INFO_NEEDED: the exact KPI / OSBundleLibraries version set of a macOS
  10.15 (XNU 19.6.0) kext set and which of those KPI bundles ravynOS exports
  today (sources tried: PureDarwin material above; SDK/host side not in this
  lane's scope).`

## 2. Platform layer

### 2.1 What PureDarwin uses instead of Apple's closed platform kexts

- **Fact.** The closed `AppleACPIPlatform.kext` is the Apple platform expert for
  Intel machines; under the Apple Binary Driver License it is binary-only. Its
  described jobs: hardware abstraction ("driver for the logic board"), creates
  the root node of the I/O Registry, handles kernel flags such as `cpus=1`,
  registers interrupts, scans devices and drives the text console (XNU calls
  this layer `pexpert`). The project recorded that it assumes Apple-style ACPI
  tables (DSDT/SSDT) and became stricter over time; on non-Apple hardware this
  could make multi-core machines crash unless `cpus=1` was passed, and caused
  unpredictable power management. `platform=ACPI` selects a platform expert
  matching `IONameMatch` "ACPI"; the alternative `AppleI386GenericPlatform`
  was open source but only working up to Darwin 8.
  - Source: `PD-web`, `src/archive/developers/Platform-Expert.md`.
  - Licence: no per-file header; website repo has no licence file.
  - Applies to ravynOS: this is a direct explanation of why we cannot simply
    drop in Apple's platform expert — the ACPI assumptions are baked into it.

- **Fact.** An earlier community attempt paired `ClockRTC` with
  `Apple8259PIC-6`, `AppleI386GenericPlatform-5` and `AppleI386PCI-6`; it was
  "not a full ACPI platform kext" and likely only worked on QEMU. `AppleI386GenericPlatform`
  itself is APSL 2.0 source.
  - Sources: `PD-web`, `src/archive/news/Generic platform kext for PureDarwin.md`;
    `AppleI386GenericPlatform`, `README.md`, `AppleI386PlatformExpert.cpp`,
    `AppleI386CPU.cpp`, https://github.com/PureDarwin/AppleI386GenericPlatform.
  - Licence: website doc as above; `AppleI386GenericPlatform` APSL 2.0
    (per-file header and `APPLE_LICENSE`).
  - Applies to ravynOS: ravyn's own `Kernel/Extensions/IOACPIFamily` descends
    from this lineage (its `ACPICPU.cpp` header credits William Kent's 2017
    PureDarwin modification), so we share ancestry rather than needing to
    import anything.

- **Fact.** The current replacement is `PDACPIPlatform.kext`, an open-source
  platform expert "alternative to Apple's proprietary `AppleACPIPlatform.kext`",
  built on Intel's ACPICA. It initialises ACPICA
  (`AcpiInitializeTables(NULL, 0, FALSE)`, `AcpiLoadTables`,
  `AcpiEnableSubsystem`, `AcpiInitializeObjects`), catalogues ACPI tables,
  derives `system-type` from the FADT `PreferredProfile`, fetches PCI data,
  reads boot args `acpi_layer`/`acpi_level`, and performs S5 shutdown by
  evaluating `_S5` and writing the FADT `Pm1aControlBlock` (and `Pm1b` if
  present). It supplies an `IOACPIPlatformDevice`-based API (object
  validation/evaluation, address-space handlers, device power state, wake
  enable), a PCI root bridge, CPU nubs and CPU/power objects.
  - Source: `PDACPIPlatform`, `PDACPIPlatform/PDACPIPlatformExpert.cpp`,
    `.h`, `AcpiOsLayer.cpp`, `fadt_locator.cpp`, `PDACPICPU.cpp`,
    `PDACPICPUInterruptController.cpp`, `PDACPIPCIRootBridge.cpp`,
    https://github.com/PureDarwin/PDACPIPlatform.
  - Licence: PD 1.0 per-file header (`@PUREDARWIN_LICENSE_HEADER_START@`);
    bundled ACPICA under `PDACPIPlatform/ACPICA_LICENSE`.
  - Applies to ravynOS: the class shape is already close to ours (see 2.3),
    but FADT-driven power and ACPICA table handling are more complete there
    than in our tree.

- **Fact.** No `AppleSMC` or `AppleIntelCPUPowerManagement` kext appears in
  PureDarwin's kext list or extension sources; pure ACPI power management and a
  userland `pdpowerd` are used instead. `PDACPIRTC` exists as an `IORTC`
  subclass, but its `Info.plist` has empty `IOKitPersonalities` and empty
  `OSBundleLibraries`, and no RTC kext appears in the boot collection list.
  `AppleAPIC.kext` and its 8259 PIC variant are separate source kexts in the
  boot list; the source is described as "a modified version of AppleAPIC to
  support the 8259 PIC".
  - Sources: `PD-main`, `nix/lib/kc-kexts.nix`, `nix/lib/kexts.nix`,
    `src/Userspace/pdpowerd`; `PDACPIPlatform`, `PDACPIRTC/Info.plist`;
    `PureDarwin/AppleAPIC` (repo description; Apple-derived source).
  - Licence: `PD-main` PD 1.0; `PDACPIPlatform` PD 1.0; `AppleAPIC` is
    Apple-derived source (repo has no explicit licence file; per-file headers
    were not opened).
  - Applies to ravynOS: SMC and Apple's CPU power-management kext are not
    prerequisites in this design; RTC and interrupt controller can be small
    separate kexts. The incomplete `PDACPIRTC` is a reminder to verify that a
    kext actually has a matching personality before relying on it.

### 2.2 SMP bring-up and the CPU path

- **Fact.** In the current PureDarwin XNU, Apple's `AppleACPICPU` calls
  `ml_processor_register()` **twice per CPU**: once with `start == false` to
  register, then after topology sorting once with `start == true` to boot with
  the assigned CPU number. `ml_processor_register` sorts topology once with
  `cpu_topology_sort(num_registered)`, then per CPU allocates per-CPU
  structures, calls `cpu_topology_start_cpu()` and, when the last registered
  CPU number is reached, calls `ml_cpu_init_completed()` after asserting
  `max_cpus_initialized == MAX_CPUS_SET`. CPUs can be withheld either by XNU
  (`cpu_topology_start_cpu` refusing to call `processor_boot`) or by EFI
  populating an ACPI flag that makes `AppleACPICPU` skip registration
  (Apple support note 101870, `nvram SMTDisable=%01`). `cpus=` may leave more
  registrations than `max_cpus`.
  - Source: `PD-main`, `src/Kernel/xnu/osfmk/i386/machine_routines.c` around
    `ml_processor_register` (comments and function),
    https://github.com/PureDarwin/PureDarwin.
  - Licence: repo-level PD 1.0 / Apple-derived XNU; only documented behaviour
    was extracted.
  - Applies to ravynOS: this is the modern two-phase contract. Our tree uses
    the older path below.

- **Fact.** PureDarwin's own `PDACPICPU` (an `IOCPU` subclass) walks MADT CPU
  nubs via `createCPUNubs()` (declared as "walk MADT and enumerate the CPU
  devices/objects available"), reads `processor-lapic` / `processor-id`
  properties and calls `ml_processor_register(..., false, false)`. Its source
  itself records uncertainty about when a CPU is actually booted
  ("so when the hell do i 'boot' the CPU? when do i 'start' the CPU?").
  `PDACPICPUInterruptController` subclasses `IOCPUInterruptController`; the
  external `IOCPU.h` header in the repo declares the pure-virtual
  `initCPU`, `quiesceCPU`, `startCPU`, `haltCPU`, `getCPUName` contract and the
  CPU state enum (`kIOCPUStateUnregistered` … `kIOCPUStateRunning`).
  - Sources: `PDACPIPlatform`, `PDACPIPlatform/PDACPICPU.cpp`, `.h`,
    `PDACPICPUInterruptController.cpp`, `.h`,
    `PDACPIPlatformExpert.h`, `ExternalHeaders/IOKit/IOCPU.h`.
  - Licence: PD 1.0 per-file headers.
  - Applies to ravynOS: worth adopting as a *problem statement* — enumerate
    from MADT, then make the start path explicit. Do not copy this kext: its
    own comments say the start half is unresolved.

- **Fact (ravyn side, read for comparison).** Our
  `Kernel/Extensions/IOACPIFamily/` already has `ACPIPlatformExpert : IOPlatformExpert`,
  `IOACPIPlatformDevice : IOPlatformDevice`, `ACPICPU : IOCPU`,
  `ACPICPUInterruptController : IOCPUInterruptController`, `ACPIPCIBridge : IOPCIBridge`,
  `ACPIRTC : IORTC` (CMOS RTC) and `EFINVRAM : IOService`; the `Info.plist`
  matches `IONameMatch` "ACPI", "processor", "rtc" and "nvram" with
  `OSBundleLibraries` `com.apple.kpi.iokit 7.0`, `libkern 8.0.0`,
  `private 8.0.0`. Our `util.cpp` parses MADT records
  including x2APIC (type 9). But `ACPICPU::startCPU()` is an explicit stub
  returning `KERN_FAILURE`, `parseFADT()` is declared but noted "not
  implemented yet" (S5 writes a fixed QEMU q35 PM1a port 0x604), and the i386
  kernel's `IOCPU.cpp` calls `ml_init_max_cpus(numSources)` with
  `machine_info.max_cpus = MIN(max_cpus, max_ncpus)` in
  `osfmk/i386/machine_routines.c`.
  - Sources (ravynOS, cited for comparison only):
    `Kernel/Extensions/IOACPIFamily/ACPICPU.cpp`,
    `ACPIPlatformExpert.cpp`, `util.cpp`, `Info.plist`;
    `Kernel/xnu/iokit/Kernel/IOCPU.cpp`;
    `Kernel/xnu/osfmk/i386/machine_routines.c`.
  - Licence: ravynOS tree; `ACPICPU.cpp` header is APSL 2.0 with a 2017
    PureDarwin modification notice.
  - Applies to ravynOS: the class surface is already Apple/PureDarwin-shaped,
    so the missing pieces are behavioural (AP start, FADT, topology completion),
    not structural. That is a much smaller change than adopting an architecture.

### 2.3 Answer to question 2 (comparison)

PureDarwin replaces the closed platform layer with source kexts:
`PDACPIPlatform` (+ ACPICA) for `IOPlatformExpert`/`IOACPIPlatformDevice` and
ACPI power, `PDACPICPU`/`PDACPICPUInterruptController` for CPU objects and CPU
interrupts, `AppleAPIC` for the interrupt controller, a `PDACPIRTC` skeleton
for RTC, and no SMC or `AppleIntelCPUPowerManagement` at all. Its kernel uses
the two-call `ml_processor_register` topology contract. ravynOS already has the
same family of classes in `Kernel/Extensions/IOACPIFamily/`, plus `AppleAPIC`,
and already reads MADT including x2APIC; the differences are that our CPU start
is a stub, our FADT parsing is unimplemented (fixed-port S5), and our kernel
still uses `ml_init_max_cpus`. The PureDarwin platform kexts are WIP and their
licence is PD 1.0 / ACPICA, so they are useful as a specification of the roles,
not as code to import.

### INFO_NEEDED (question 2)

- `INFO_NEEDED: exact XNU version whose ml_processor_register two-phase contract
  PureDarwin implements, and whether that contract is present in our
  19.6.0-derived source under another name (sources tried: PD-main i386
  machine_routines.c, ravyn Kernel/xnu/iokit/Kernel/IOCPU.cpp and
  osfmk/i386/machine_routines.c).`

## 3. Boot loader to kernel handoff

### 3.1 PureDarwin `xnu-loader` facts

`xnu-loader` is a GNU-EFI UEFI application (`BOOTX64.EFI`) that reads the
kernel Mach-O or a `kc-tools` kernel collection from the ESP, builds the
`boot_args` structure XNU's `pstart` expects, exits boot services, copies
segments to their physical addresses and jumps to the kernel entry via a
64→32-bit mode switch. Its licence is BSD 3-Clause (`LICENSE`, Vali0004, 2026).

- **`boot_args` / `Boot_Video`.** The x86 struct is revision 1 / version 2;
  revision 1 adds `KC_hdrs_addr`. It carries both an old `Boot_VideoV1`
  (six 32-bit fields, `v_baseAddr` first, read at `boot_args+1048`) and a new
  `Boot_Video` (`v_display, v_rowBytes, v_width, v_height, v_depth, v_rotate,
  reserved[3], reserved[6]`, then a 64-bit `v_baseAddr`). The loader sets
  `Revision=1`, `Version=2`, `efiMode=64`, flags `kBootArgsFlagBlackBg |
  kBootArgsFlagLoginUI`, `MemoryMap*`, `PhysicalMemorySize`,
  `deviceTreeP/Length`, `kaddr`, `ksize`, `kslide`, `csrActiveConfig=0`,
  `FSBFrequency=100000000` ("Ivy Bridge-E (Mac Pro 6,1) uses 100 MHz BCLK;
  XNU's `tsc_init` reads this from boot_args if the DT is unavailable") and PCI
  config base/bus range from ACPI MCFG (allocation structure at +44, base at
  +44, segment at +52, start bus at +54, end bus at +55). `KC_hdrs_vaddr` is
  set to 0. The arm64 struct has a 64-bit `Boot_Video` with the same six fields
  in a different order (base first), and the kernel wants `v_display == 0`.
  - Sources: `xnu-loader`, `include/boot.h`, `src/boot.c` (BSD 3-Clause).
  - Applies to ravynOS: our `boot_args` is 4096 bytes with `Revision=0`, no
    `KC_hdrs_vaddr`, and `__reserved4[710]`; we set `FSBFrequency=100000000`
    too. The width/first-field difference between `Boot_Video` and
    `Boot_VideoV1` is a ABI trap — see the gap noted in 3.3.

- **GOP framebuffer.** The loader keeps the firmware's current GOP mode when
  it is linear (RGBX/BGRX) and only searches for the highest-resolution linear
  mode when the current mode is BltOnly/bitmask. No GOP (headless firmware, no
  display, UGA-only board) is *not* an error: `v_display` is left zero and the
  boot continues on the serial console (`serial=3`). Only protocol/mode errors
  after a GOP is found are fatal. It fills both `Video` and `VideoV1`, and
  warns when a framebuffer above 4 GiB is truncated into `VideoV1.v_baseAddr`.
  - Sources: `xnu-loader`, `src/boot.c` (`boot_probe_video`, `boot_fill_video`);
    `PD-web`, `src/handbook/images/boot-chain.md` (no per-file licence).
  - Applies to ravynOS: our loader walks all GOP handles (OVMF's first is often
    the console splitter with `PixelBltOnly` and base 0), sets `v_depth=32`,
    `v_rowBytes = pitch*4` and fills **only** `Video`, leaving `VideoV1` zero.
    That is a concrete difference from PureDarwin worth probing.

- **Device tree.** A flattened device tree is built in low memory with a
  `chosen` node carrying `name`, `boot-args`, `nvram-total-size = 0x2000`,
  explicit `boot-uuid` / `apfs-preboot-uuid` (else IOKitBSDInit publishes
  `boot-uuid-media` after verifying the volume), `root-matching`,
  `associated-volume-group`, `boot-objects-path`,
  `boot-file = "\EFI\BOOT\kernel"`, `boot-device-path`, `boot-file-path`,
  `boot-kernelcache-adler32`, a 64-byte `random-seed`, `booter-name = "boot.efi"`
  (9 bytes), `booter-build-info`, `machine-signature`, `IOScreenLockState`,
  `IOFDEUserMatched`, a `memory-map` child with an empty static TrustCache,
  and TSC/config-table/runtime-services/kernel-compatibility/efi/cpus/arm-io/pci
  nodes. The root node's `compatible` is `"ACPI"`; the PCI node is
  `"pci-host-ecam-generic"`. On arm64 the TSC estimate is written as
  `timebase-frequency` on `cpu@0`.
  - Source: `xnu-loader`, `src/devtree.c` (BSD 3-Clause).
  - Applies to ravynOS: our loader writes a much smaller tree — root
    `compatible = "ACPI"`, `/chosen` with only `random-seed`, `memory-map` with
    `Driver-<hex>` entries for staged kexts and `RAMDisk`, `efi`, `platform`
    with `FSBFrequency`, and `ACPI` with `RSDP`. There is no `boot-args`,
    `boot-uuid`, `boot-kernelcache-adler32`, config-table or `booter-name`
    property. PureDarwin's tree verifies root identity in the loader; ours
    leaves that to the kernel/userspace.

- **Memory map and the jump.** `boot_args.MemoryMap*` is a low-memory copy of
  the final EFI map, taken after `ExitBootServices` with retries and IRQ
  masking; the loader warns if XNU's 128-descriptor limit is exceeded. The
  runtime-services VA pack is placed at `0x3200000` and `ksize` is inflated so
  XNU's `physfree = kaddr + ksize` covers it; a VA cursor passing the NKPT edge
  `0x3E800000` is fatal. `kaddr` is staged high, then the image is copied to
  `0x100000 + kslide` after exiting boot services — XNU's `i386_vm_init`
  derives `vm_kernel_slide = kaddr - 0x100000` and panics "inconsistent slide"
  otherwise. The boot-info block sits at `0x2800000` (boot_args, EFI tables,
  device tree, TrustCache, memory map), with a guard page and a fatal check if
  the kernel overruns it. The x86 jump loads a runtime-built GDT, enters a
  32-bit compatibility segment, then jumps to the kernel; arm64 configures
  `HCR_EL2.RW=1` at EL2 and `ERET`s into EL1 with interrupts masked.
  - Sources: `xnu-loader`, `include/common.h`, `src/boot.c`, `src/main.c`,
    `src/jump.S`, `src/lowmem.c` (BSD 3-Clause).
  - Applies to ravynOS: we deliberately stay in 64-bit long mode with the
    firmware identity map alive (`tools/bootloader/xnu_handoff.S` cites
    `osfmk/x86_64/start.s`: "When entering from UEFI (i.e. ravynOS) we are
    already in 64bit long mode"); the old 32-bit trampoline caused a #GP at
    kernel entry + 0x39. So the jump contract is genuinely different, not a
    missing feature.

- **Kext list.** There is no kext list in `boot_args`. A kernel collection is a
  Mach-O `MH_FILESET` (`MH_DYLIB_IN_CACHE` flag `0x80000000`); `kc-builder`
  converts the kernel header in place and appends `LC_FILESET_ENTRY` and
  `LC_DYLD_CHAINED_FIXUPS`. The loader detects that flag and uses
  `kernel_collection_slide()` instead of a plain KASLR reloc pass. The only
  kext-related DT datum is `boot-kernelcache-adler32`.
  - Sources: `xnu-loader`, `include/macho.h`, `src/main.c`; `kc-tools`,
    `src/fileset.c` (both BSD 3-Clause).
  - Applies to ravynOS: our loader stages up to 64 kexts from
    `\System\Library\Extensions` into the boot-data window as
    `_BooterKextFileInfo` blobs (24-byte header: info dict, executable, bundle
    path physical/length pairs) and publishes them as `Driver-<hex>` entries in
    the device tree `memory-map`. `tools/bootloader/README.md` marks this as
    TODO Step D, but `uefi_stub.c` implements it; the README is stale. This
    older Apple-style staged-kext path is *closer* to loading unmodified Apple
    kexts than PureDarwin's source-only KC path.

- **Real-hardware issues recorded in the loader.** (a) GNU-EFI 4.x declares
  `CopyMem`/`SetMem` as `EFIAPI` (Win64 ABI) while the loader is compiled SysV;
  direct calls silently do nothing, so the loader overrides both with bytewise
  wrappers. (b) On some boards the firmware stack lies inside the kernel copy
  destination; a `pd_call_on_stack` helper moves to a stack we own and the
  copy is verified after the stores. (c) `ExitBootServices` needs a fresh map
  key and can be retried with IRQs masked; its teardown can leave the UART
  non-transmitting, so `serial_reinit()` is called afterwards, and post-EBS
  tracing uses raw port I/O because ConOut is gone. (d) `boot-args.txt` must be
  written under its long file name; an mtools-written `BOOT-A~1.TXT` makes the
  loader fall back to defaults silently.
  - Sources: `xnu-loader`, `include/common.h`, `include/serial.h`, `src/main.c`,
    `src/boot.c`; `PD-web`, `src/handbook/images/boot-chain.md`
    (licences as above).
  - Applies to ravynOS: (a) and (c) are already mirrored in our loader
    (`gSerial`, no console writes across EBS, final fresh `GetMemoryMap`,
    retry), and (b) is mirrored by our high boot stack. We do not currently
    fill `VideoV1` and do not expose a long-name `boot-args.txt` equivalent
    (ours reads `\boot-args`).

- **No UART.** With no serial port the handbook warns that a graphics-mode
  `v_display` disables the kernel's framebuffer text console and you get no
  output at all; `disable_serial_output` needs `debug=0x8`. For machines with
  no serial, the kernel paints progress bars on the framebuffer, and `gopconsole=1`
  / `serial_video_mirror=1` control console routing. The loader itself treats
  "no GOP" as headless-and-fine.
  - Sources: `PD-web`, `src/handbook/images/boot-chain.md`,
    `src/handbook/debugging.md`, `src/handbook/images/hardware.md`.
  - Applies to ravynOS: our loader suppresses `serial=3` unless firmware
    actually installed EFI Serial I/O (`gSerial`), because XNU's
    `pe_serial.c` finds no UART on a laptop and printf would go nowhere. We
    also stop mirroring to ConOut immediately before `ExitBootServices` —
    otherwise OVMF has pending console work and EBS never returns. This is a
    real-hardware/laptop lesson PureDarwin documents in the same shape.

### 3.2 Answer to question 3

PureDarwin's loader passes a revision-1 `boot_args` with both `Boot_Video`
forms, a rich flattened device tree, a low-memory EFI map, inflates `ksize`
for the runtime VA pack, and jumps through a 64→32 mode switch. It carries no
kext list: kexts are inside the `MH_FILESET` kernel collection. A missing GOP
or UART is explicitly a supported configuration. ravyn's loader already does
most of the equivalent plumbing but with a revision-0 `boot_args`, a much
smaller device tree, an Apple-style staged-kext mechanism instead of a fileset,
and a 64-bit handoff dictated by our XNU variant.

### INFO_NEEDED (question 3)

- `INFO_NEEDED: which Boot_Video form our XNU 19.6.0-derived pstart actually
  reads (VideoV1 at +1048 or the extended Video), given our loader fills only
  Video (sources tried: xnu-loader include/boot.h and src/boot.c,
  tools/bootloader/uefi_stub.c fill_video_from_gop).`

## 4. Real-hardware lessons

### 4.1 The recorded issue list and how it was found

- **Storage / AHCI.** The handbook records: AHCI "works on all hardware tried",
  NVMe works, xHCI "works on nearly all hardware", EHCI on most, UHCI device
  only. Firmware must be in AHCI mode; RAID and Intel RST are not supported.
  Two concrete causes of a hung disk:
  - **SATA disks stuck with `TFD 0x80`.** The driver comment explains why:
    real hardware with staggered spin-up (`CAP.SSS`) or cold-presence power
    switching (`PxCMD.CPD`) leaves the device unpowered until software sets
    `SUD`/`POD` and waits ~10 ms; then **FRE must be enabled before COMRESET**
    because the first D2H Register FIS carries the signature and clears BSY,
    and `PxTFD` is only updated while the FIS receive engine runs. With FRE
    off the FIS is dropped and TFD stays at its power-on `0x80`. Some Intel
    mobile SATA parts (an HM76-attached disk is named) keep BSY until
    COMRESET, so waiting for BSY *before* reset makes enumeration fail
    permanently. QEMU updates TFD regardless, so this only appears on real
    hardware. SERR/IS diagnostic bits must be cleared after COMRESET.
  - **Root disk not found** presents as `watching for ext4 boot volume` with
    no further progress; suggested causes are another USB port or SATA not in
    AHCI mode.
  - Sources: `PD-web`, `src/handbook/images/hardware.md` (no per-file licence);
    `PD-main`, `src/Kernel/Extensions/RavynAHCIPort/RavynAHCIPort.cpp`
    (MIT-style per-file header: Copyright (C) 2026 Zoe Knox, permission to
    use/copy/modify with notice retained).
  - Applies to ravynOS: these are exact, testable hardware conditions. They
    also show the diagnosis pattern: symptom on real hardware, then a QEMU
    comparison to prove the emulator masks the bug.

- **USB / xHCI.** Beyond the status table, PureDarwin has a polled xHCI Debug
  Capability console shared between loader and kernel: `pe_xhci_dbc.c`
  continues a DbC the EFI loader started, using a state block whose physical
  address is passed in the `pd_dbc` boot argument (`DBC_MAGIC "PDBC"`, version
  1); the kernel maps it and keeps transmitting on the bulk rings without
  reinitialising the controller. It is used beside the 16550 in `pe_serial.c`
  and is based on Hiroki Sato's FreeBSD `xhci_dbc.c`. In the FreeBSD
  compatibility USB glue there is a lock because "one control request at a
  time, the xhci pipe zero path does not take concurrent ones". VM images use
  `qemu-xhci` for keyboard/mouse because QEMU's default USB controller does
  not give the same input path.
  - Sources: `PD-main`, `src/Kernel/xnu/pexpert/i386/pe_xhci_dbc.c` and
    `xhci_dbc_core.h` (SPDX `MPL-2.0 OR BSD-2-Clause`, FreeBSD copyright to
    Hiroki Sato 2019-2024 and PureDarwin 2026);
    `src/Kernel/fbsdkpi/xnu/pd_fbsd_usb.cpp`; `PD-web`,
    `src/handbook/images/running.md`.
  - Applies to ravynOS: an xHCI DbC console is a way to get output on laptops
    with no UART, which is otherwise the hardest real-hardware debugging case.
    It is an *approach* to consider, not code to take (different licence, and
    it depends on the loader passing a state block we do not currently pass).

- **Timers (HPET / TSC / LAPIC).** PureDarwin's XNU `tsc.c` accepts a measured
  TSC frequency published by the bootloader through EFI (`EFI_get_frequency`
  with key `TSCFrequency`) and trusts it before reading `MSR_PLATFORM_INFO` or
  `MSR_FLEX_RATIO`, because "on Gemini Lake under KVM those MSR reads #GP
  during early boot". QEMU TCG is noted not to emulate those MSRs (reads
  return 0, writes are dropped). The loader separately estimates a TSC
  frequency into the device tree (`timebase-frequency` on arm64) and logs it,
  and supplies `FSBFrequency = 100000000` as a fallback because `tsc_init`
  reads it when the device tree is unavailable. `PDACPIPlatform` logs the
  HPET table along with FADT/MADT/MCFG. LAPIC bring-up uses INIT + two SIPIs
  (`mp_native.c`), and sleep/wake saves and restores the ACPI PM timer state
  and restarts `rtc_timer_start()` after re-enabling the local APIC.
  - Sources: `PD-main`, `src/Kernel/xnu/osfmk/i386/tsc.c`,
    `osfmk/i386/mp_native.c`, `osfmk/i386/acpi.c` (Apple-derived XNU; the
    repo-level licence is PD 1.0 for project additions, APSL for Apple
    originals); `PDACPIPlatform`'s main-repo copy
    `src/Kernel/Extensions/PDACPIPlatform/PDACPIPlatformExpert.cpp` (APSL 2.0
    per-file header, modified by William Kent in 2017); `xnu-loader`
    `src/devtree.c`, `src/boot.c` (BSD 3-Clause).
  - Applies to ravynOS: the actionable ideas are (a) let the loader publish a
    measured TSC frequency rather than deriving it from MSRs on firmware/VMs
    that fault, and (b) treat PM-timer save/restore and LAPIC re-init as part
    of sleep/wake, not just boot. No PureDarwin page records a distinct HPET
    *driver* bug — see INFO_NEEDED.

- **ACPI table quirks.** The old Apple platform expert assumed Apple-style
  DSDTs and crashed multi-core machines without `cpus=1`. The current
  main-tree `PDACPIPlatform` enumerates processors from MADT, then caps
  `fCPUCount` when `cpus=N` is present, with the note that `cpus=1` is the
  escape hatch for wrong topology while intermediate values still trip
  `x86_validate_topology()`. It initialises the boot CPU itself
  ("Hack: Initialize AppleI386CPU ourself because no one else will"), calls
  `ml_set_max_cpus()` from `initCPUInterruptController()` before later CPU
  setup because that is what `hw.ncpu` reports, and logs FADT, MADT, MCFG and
  HPET. The loader reads MCFG at fixed offsets for PCI config space and puts
  the RSDP/config tables into the device tree. On AMD Ryzen, boot-time PCI
  reallocation used to shrink the PFM64 window holding the EFI framebuffer
  and the display vanished; `pci=0x4000000` was the old workaround and is no
  longer needed. A closed PCI bridge window makes every MMIO read of the
  device behind it return `0xff` — an RTL8168 looked like a dead card; the
  driver opens and enables the bridge window.
  - Sources: `PD-web`, `src/archive/developers/Platform-Expert.md`,
    `src/handbook/images/hardware.md`, `src/handbook/debugging.md`;
    `PD-main`, `src/Kernel/Extensions/PDACPIPlatform/PDACPIPlatformExpert.cpp`,
    `src/Kernel/Extensions/PDRealtek8111/PDRealtek8111.cpp`; `xnu-loader`,
    `src/boot.c`, `src/devtree.c`. Licences as above (website no file header;
    `PDACPIPlatformExpert.cpp` APSL 2.0 header; `PDRealtek8111.cpp` derived
    from NetBSD `re(4)` with `LICENSE.re` in that directory; `xnu-loader`
    BSD 3-Clause).
  - Applies to ravynOS: a healthy boot log should show the table set and
    `MADT reports N enabled processors`; a `cpus=1` test isolates topology
    errors; `0xff` MMIO reads mean "look at the bridge", not "replace the card".

- **SMP on real laptops.** The handbook records multi-core crashes on
  non-Apple hardware under the old binary platform kext; `cpus=1` as the
  diagnostic; and "PS/2 controllers that are not there" — on laptops with no
  8042 an early PS/2 driver spun forever and held up IOKit for six minutes
  (now fixed). The healthy-boot sequence is `PDACPIPlatform` table list →
  `MADT reports N enabled processors` → `[processor_init] processor N belongs
  to processor set 0` → `Started cpu N` → drivers → `boot-uuid-media` → userland.
  "Everything stops during IOKit matching" is diagnosed as a driver spinning
  in `start()` and blocking quiesce; an `sleh_irq` NULL handler means
  interrupts were not quiesced before the loader's jump.
  - Sources: `PD-web`, `src/handbook/images/hardware.md`,
    `src/handbook/debugging.md`, `src/archive/developers/Platform-Expert.md`.
  - Applies to ravynOS: use the printed stage sequence as a gate, and use
    `cpus=1` / `pdapdbg=1` / per-driver disable flags to bisect. Our
    `ACPICPU::startCPU()` stub is exactly the sort of thing that makes APs
    absent from `ioreg` while the boot CPU still works.

- **How issues were diagnosed.** Always get a console first: `serial=` is a
  bitmask (1 read, 2 write, 3 both); verbose logging over a slow UART applies
  back-pressure that looks like a hang. Without serial, framebuffer progress
  bars work past the point where early UART/`printf` is useful; a shared-memory
  tracer writes into a DRAM ring that survives teardown of the identity map.
  Saved kernel logs in `/var/log/dmesg-boot.0.txt` and `.1.txt` survive a hang
  and can be read by mounting the root elsewhere. Panics should be photographed
  whole. A guest-side `ioreg` distinguishes "kext in collection" from "matched
  and attached". Booting `image-hfs` isolates ext4 bugs from everything else.
  QEMU TCG needs `-cpu IvyBridge`; named CPU models can omit CPUID details the
  kernel reads — `host` passthrough is preferred when available.
  - Sources: `PD-web`, `src/handbook/debugging.md`,
    `src/handbook/images/hardware.md`, `src/handbook/images/running.md`.
  - Applies to ravynOS: these are cheap, host-side-compatible techniques
    (log staging, saved logs, bisect with a known-good driver, explicit CPU
    model) that do not require adopting PureDarwin architecture.

### 4.2 Answer to question 4

The issues PureDarwin records are mostly *not* "the driver does not compile"
but firmware/real-hardware divergences: AHCI spin-up and FRE-before-COMRESET,
closed PCI bridge windows, an AMD PFM64 window, missing 8042 controllers,
laptop topology that needs `cpus=1`, GPU modes that black out the display,
and console setups that produce no output. Timers are handled through a
loader-published TSC frequency, ACPI PM timer save/restore and LAPIC re-init;
the documents do not record a dedicated HPET driver bug. Diagnosis is by a
stage-by-stage verbose boot log, serial/progress-bar consoles, saved dmesg,
driver-disable boot arguments, and comparison against QEMU with a known-good
CPU model.

### INFO_NEEDED (question 4)

- `INFO_NEEDED: whether PureDarwin has a separate HPET timer driver and any
  recorded HPET-specific real-hardware bug (sources tried: handbook
  debugging/hardware pages, xnu i386 tsc.c/mp_native.c/acpi.c, xnu-loader
  devtree.c/boot.c; only HPET table logging and TSC/LAPIC/PM-timer handling
  were found).`

## 5. What to adopt as an approach (not code), ranked

Ranking criterion: how directly each item removes a reason an unmodified Apple
Intel-era kext would fail to load or attach in ravynOS. Every item below is an
*approach*; nothing from PureDarwin was copied into the tree.

1. **Finish the Apple-shaped platform expert before touching kext loaders.**
   PureDarwin's whole hardware story is that the platform expert creates the
   IOKit root, handles `cpus=1`, registers interrupts and publishes ACPI
   objects; the closed Apple version was the least portable part. Our
   `IOACPIFamily` already has the right classes and personalities, so the
   highest-value work is behavioural: MADT/x2APIC enumeration, real AP start
   via the `ml_init_max_cpus` path, FADT-driven power instead of the fixed
   `0x604` S5 write, and `cpus=1` as a topology escape hatch. Apple kexts
   match on these registry objects; without them no amount of loader work
   helps. (Sources: `PD-web` Platform-Expert; `PDACPIPlatform`; ravyn
   `Kernel/Extensions/IOACPIFamily/`. Licences: website no file header;
   PD 1.0; ravyn APSL 2.0-derived.)

2. **Keep the Apple booter-staged-kext model, and borrow only the KC
   *discipline*.** PureDarwin links source-built kexts into `MH_FILESET`;
   that is the opposite of "unmodified Apple kexts". Our loader already
   stages `\System\Library\Extensions` kexts as `_BooterKextFileInfo` blobs
   and publishes them through `Driver-<hex>` device-tree entries — the older
   Apple boot.efi shape, which is the right substrate. Adopt the *habits*:
   one shared kext list, explicit link order, codeless `System.kext/PlugIns`
   KPI entries, a late/aux collection for drivers that need not be in the
   boot path, and a check that each kext's `Info.plist` survived parsing. Do
   not replace the staged path with a fileset KC. (Sources: `xnu-loader`
   `src/main.c`, `kc-tools` `src/fileset.c`, `PD-web`
   `handbook/images/kernel-collections.md`, ravyn `uefi_stub.c`. Licences:
   BSD 3-Clause; website no file header; ravynOS.)

3. **Build a `OSBundleLibraries` / KPI compatibility gate first, with a
   dependency walker.** The old PureDarwin flow resolved concrete bundle IDs
   and versions (`com.apple.kpi.iokit = 9.2.2`, `IOUSBFamily = 3.0.8`),
   recursively, and flagged kexts whose helpers need userland frameworks.
   For Catalina-era kexts this is the earliest possible failure point and
   the cheapest to check host-side; it also tells us which `com.apple.kpi.*`
   exports and family bundle IDs ravyn must provide. Add the `kmutil`-derived
   checks: a valid `kmod_info`, and no undefined symbols that only Apple's
   closed kernel supplies (the two drivers PureDarwin elides from its
   collection are the example). (Sources: `PD-web` `KEXTs/kexts.md`,
   `.../Visualize KEXTs dependencies.md` — website, no per-file licence;
   `PD-main` XNU README and ext4 `macos/Makefile` — Apple XNU README and
   PD 1.0 ext4.)

4. **Make the loader→kernel handoff byte-faithful.** Use PureDarwin's
   observations as a checklist: both `Boot_Video` forms, `boot-args` and
   `boot-uuid` in `/chosen`, `boot-kernelcache-adler32`, the RSDP/config
   tables, a post-EBS memory map within XNU's 128-descriptor limit, and a
   measured `TSCFrequency` the kernel trusts before faulting MSRs. Verify
   which video struct our pstart reads; our loader currently fills only
   `Video`. Keep our long-mode handoff — do not switch to their 32-bit one.
   (Sources: `xnu-loader` headers and `src/boot.c`, `src/devtree.c`,
   `PD-main` `tsc.c`, ravyn `xnu_handoff.S`. Licences: BSD 3-Clause;
   Apple-derived XNU; ravynOS.)

5. **Adopt the diagnostic discipline, not the drivers.** Stage-labelled
   verbose boots, `serial=3` only when a UART exists, framebuffer progress
   bars, saved `dmesg-boot.*`, `ioreg` to distinguish "present" from
   "matched", driver-disable flags for bisection, `cpus=1`, and a fixed
   known-good QEMU CPU model. Encode the AHCI/bridge/8042/PFM64 issues as a
   real-hardware test matrix and per-check probes. (Sources: `PD-web`
   `debugging.md`, `images/hardware.md`, `PD-main` `RavynAHCIPort.cpp`,
   `PDRealtek8111.cpp`. Licences: website no file header; `RavynAHCIPort.cpp`
   MIT-style, `PDRealtek8111.cpp` NetBSD `re(4)`/`LICENSE.re`.)

### What to avoid, and why

- **The FreeBSD/Linux compatibility layer** (`fbsdkpi`, `PDFBSD*`,
  `PDLinuxKPI`, drm-kmod, `elftrans`). PureDarwin's own README and handbook
  say this is how it runs FreeBSD and Linux drivers; the sprint direction is
  the opposite (Apple IOKit kexts). It adds a second driver ABI, extra
  licence surface (BSD/MIT, plus GPL components kept external) and a large
  maintenance target with no bearing on Apple kext matching. Adopting it
  would make "Apple kexts fall into place" less likely, not more.

- **Copying their platform kexts.** There are two generations (standalone
  ACPICA WIP and main-tree uACPI), both marked WIP/partial, under PD 1.0 and
  ACPICA/uACPI licences, and our tree already has APSL-derived equivalents.
  Use the class/role list as a spec; fix our own code. Copying would also
  breach the clean-room rule that ravyn-original code is fixed when it
  breaks against an Apple-faithful part.

- **Their `MH_FILESET` kernel collection as the kext mechanism.** It requires
  building every kext from source, has a 64 MiB boot-collection limit the
  loader enforces, needs newer-XNU fileset support, and has a silent
  `Info.plist` truncation bug. It solved PureDarwin's problem (no Apple
  binaries) but would defeat ours.

- **Their revision-1 `boot_args`, 64→32 jump and arm64 video rules in
  wholesale.** Our XNU variant uses revision 0 and enters from UEFI in long
  mode; the old trampoline faulted at kernel entry + 0x39. Copying these
  would reintroduce a known bug.

- **Any GPL or licence-unclear material.** PureDarwin's own licensing page
  names the Darling corecrypto copy as GPLv3 and Apple-published files with
  no grant as rewritten rather than reused; those were not read here and are
  not to be brought into ravynOS.

## Overall conclusion

PureDarwin is valuable as a record of *what breaks when Darwin meets PC
hardware*, and as proof that a source-built, Apple-shaped IOKit core can boot
on real machines. It is not a demonstration that unmodified Apple kexts load:
its modern design deliberately avoids them. For ravynOS the highest-value
path is to keep our Apple-style staged-kext handoff, complete our existing
ACPI/platform and SMP behaviour, gate kext dependencies and KPI versions
before boot, and adopt PureDarwin's diagnostic habits — while explicitly not
adopting its compatibility-layer driver architecture.

## Consolidated INFO_NEEDED

1. Whether any PureDarwin release loaded an Apple kext taken directly from a
   macOS install into a kernel collection, and with which KC tool version.
2. The exact `OSBundleLibraries`/KPI version set of a macOS 10.15 (XNU 19.6.0)
   kext set, and which `com.apple.kpi.*` bundles ravyn exports today.
3. The exact XNU version of PureDarwin's two-phase `ml_processor_register`
   contract, and whether it exists in our 19.6.0-derived source under another
   name.
4. Which `Boot_Video` form our pstart reads (`VideoV1` at +1048 or extended
   `Video`), given the loader fills only `Video`.
5. Whether PureDarwin has a dedicated HPET driver and a recorded HPET-specific
   hardware bug.
