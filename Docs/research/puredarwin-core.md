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

<!-- SECTION-MARKER -->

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
  found; no `kmutil` use is documented anywhere in the cloned material.
  - Sources: `PD-web`, `src/archive/developers/Halting-the-system.md` and
    `src/archive/users/PureDarwinBoot.md`.
  - Licence: no per-file header; website repo has no licence file.
  - Applies to ravynOS: if we adopt a userland kext server we inherit a
    shutdown dependency; if we link kexts at boot time we avoid it.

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
`kextd` explicitly identified as the cause of failed shutdown when absent. No
note on `kmutil` was found. Current PureDarwin does not load kexts from disk at
boot at all: it links them into a kernel collection, so none of the old
runtime mechanisms are part of its current answer.

### INFO_NEEDED (question 1)

- `INFO_NEEDED: whether any PureDarwin release ever loaded an Apple kext taken
  directly from a macOS install (as opposed to a MacOSForge/ISO root) into a
  kernel collection, and with which KC tool version (sources tried: PD-web
  handbook and archive kext/versions/binary-driver pages, PD-main
  `nix/lib/kc-kexts.nix`, kc-tools README and fileset.c, PD_Patches, PD-Code).`
- `INFO_NEEDED: the exact KPI / OSBundleLibraries version set of a macOS
  10.15 (XNU 19.6.0) kext set and which of those KPI bundles ravynOS exports
  today (sources tried: PureDarwin material above; SDK/host side not in this
  lane's scope).`

<!-- SECTION-MARKER -->
