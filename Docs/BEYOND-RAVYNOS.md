# Beyond ravynOS

EdenOS began as a continuation of [ravynOS](https://github.com/ravynsoft/ravynos), and we are grateful to its authors for laying the initial groundwork. Over time, EdenOS has grown far beyond its starting point into a bootable desktop operating system targeting unmodified Mac apps on `arm64` and `x86_64`.

This page summarizes what was inherited and what EdenOS has built on top.

---

## Codebase Scale

Measuring tracked source code (C, C++, Objective-C, Swift, assembly, Python, shell, and build files; excluding documentation, assets, and binaries):

- **ravynOS:** ~25.8M lines of code — the vast majority of which is upstream base code (~16.1M lines in the LLVM/Clang toolchain and SDK, plus Apple XNU, BSD userland, GNU tools, and Apple's `Security` framework).
- **EdenOS:** ~29.5M lines of code — with **~4.36M lines added or modified** since ravynOS (~4.19M in new files and ~174K changed lines in existing files), while ~750K lines of unused or superseded ravynOS code were removed.

Of that ~4.36M lines of new and modified code:

- **~1.5M+ lines** are EdenOS engineering across the desktop shell, frameworks, drivers, native apps, daemons, bootloader, and test suite.
- **~2.8M lines** are newly integrated upstream libraries (`curl`, `sqlite3`, `HarfBuzz`, `libxml2`, `libarchive`, `ggml`, `pcre`, `lcms2`, etc.) and the `SwiftUICore` stack.

Excluding the untouched LLVM toolchain, roughly **one-third (31.5%)** of the remaining operating system is new or modified since ravynOS — and in the user-facing desktop, app, private framework, and testing layers, **85% to 100%** was built for EdenOS.

---

## What EdenOS Built

### 1. The Harmony Desktop Shell (`CoreServices/`)
ravynOS shipped a vendored Wayland compositor (`WindowServer`) and a minimal Dock (~260 lines). EdenOS built the Harmony desktop stack from the ground up (+130K lines):

- `SkyLightServer` (window server and compositor)
- `SystemUIServer` (menu bar, status items, popovers, OSD)
- `Dock`, `loginwindow`, `SystemSettings`, `HarmonyShellUI`
- `Atlas` (`Filer`, file manager) and `DiskImageMounter`

### 2. Native Applications and System Services (`Applications/`, `SysApps/`, `Services/`)
ravynOS had no applications in `Applications/` and no daemons in `Services/`. EdenOS added:

- **Apps:** `Pulse` (Activity Monitor), `Beacon` (Spotlight), `Console`, `Disk Utility`, `System Information`, and `Terminal` (`EdenTerminal`).
- **Services & system daemons:** `coreaudiod`, `securityd`, `configd`, `ipconfigd`, `scutil`, and `dscacheutil`.

### 3. macOS Frameworks and Private Frameworks (`Frameworks/`, `PrivateFrameworks/`)
Over **750K lines** were added or modified across the framework stack (outside `Security`):

- **Heavily expanded core frameworks:** `AppKit`, `Onyx2D`, `Foundation`, `CoreFoundation`, `CoreGraphics`, `QuartzCore`, `CoreText`, and `CoreData`.
- **New frameworks:** `SwiftUI` / `SwiftUICore`, `Combine`, `AttributeGraph`, `ImageIO`, `Accelerate`, `AudioToolbox`, `AVFoundation`, `WebKit`, and `ColorSync`.
- **New private frameworks (88% new):** `UIFoundation`, `CoreUI`, `PackageKit`, `CoreAutoLayout`, `CoreSymbolication`, and `ktrace`.

### 4. Kernel, Drivers, and Core Runtime (`Kernel/`, `Libraries/`)
- **Kernel & drivers (+130K lines):** `arm64` and `x86_64` XNU bring-up, VirtIO-GPU, HID, backlight, audio, and network drivers, plus `edenkern`.
- **Runtime & system libraries:** Extensive parity fixes in `Libsystem`, `dyld`, and `objc4`, alongside new libraries including `SwiftOverlays`, `libapfs`, `VulkanMetal`, `libfuse`, and `libcompression`.

### 5. macOS-Parity Testing and Build Pipeline (`tools/`)
ravynOS had ~1,900 lines in `tools/`. EdenOS built **~580K lines** of infrastructure, including:

- **~507K lines of macOS-parity tests and gates** (verified against real macOS first, then compared check-by-check on EdenOS).
- Custom bootloader (~12K lines), disk image pipeline (~9K lines, including Denim-verified image tools), and automated QEMU/VM test harnesses.
