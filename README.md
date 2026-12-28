<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="Docs/assets/edenos-banner-dark.svg">
    <img src="Docs/assets/edenos-banner-light.svg" width="480" alt="EdenOS">
  </picture>
</p>

> [!IMPORTANT]
> EdenOS is in active development and is not ready for daily use. The builds on the [Releases](https://github.com/Lauel09/EdenOS/releases) page are pre-releases for testing. Run them in a virtual machine.

<div align="center">

# EdenOS
### An open-source desktop operating system

**Built on Apple's XNU kernel. Made to run unmodified Mac apps, on arm64 and x86_64.**

[![Image pipeline](https://img.shields.io/github/actions/workflow/status/Lauel09/EdenOS/real-image.yml?branch=main&label=Image%20pipeline&style=for-the-badge&logo=githubactions&logoColor=white)](https://github.com/Lauel09/EdenOS/actions/workflows/real-image.yml)
[![License: MPL 2.0](https://img.shields.io/badge/License-MPL_2.0-0161B6?style=for-the-badge&logo=mozilla&logoColor=white)](#license)
[![Platform: arm64 and x86_64](https://img.shields.io/badge/Platform-arm64_%7C_x86__64-1F7A63?style=for-the-badge)](#supported-platforms)

<img src="https://img.shields.io/github/repo-size/Lauel09/EdenOS?style=flat-square&color=blue" alt="Repo Size">
<img src="https://img.shields.io/github/stars/Lauel09/EdenOS?style=flat-square&color=yellow" alt="Stars">
<img src="https://img.shields.io/github/forks/Lauel09/EdenOS?style=flat-square&color=lightgrey" alt="Forks">
<img src="https://img.shields.io/github/last-commit/Lauel09/EdenOS/main?style=flat-square&color=green" alt="Last Commit">
<img src="https://img.shields.io/github/issues/Lauel09/EdenOS?style=flat-square&color=orange" alt="Issues">

<br>

[![Download the arm64 development build](https://img.shields.io/badge/Download-arm64_development_build-0161B6?style=for-the-badge&logoColor=white)](https://github.com/Lauel09/EdenOS/releases/tag/desktop-fleet-20261224)

</div>

---

<p align="center">
  <img width="1000" alt="EdenOS desktop with the Applications stack open above the Dock" src="Docs/assets/desktop-screenshot.png">
</p>

<p align="center"><sub>The Harmony desktop running on EdenOS (development build)</sub></p>

---

EdenOS is an open-source desktop operating system built on Apple's XNU kernel. Its desktop is called **Harmony**.

The goal is to run unmodified Mac apps, on **arm64 and x86_64**, without the lockdown that comes with macOS.

Real apps decide the work. An API is built when a real app needs it. Its behaviour is tested on macOS first, then on EdenOS.

> [!NOTE]
> New to XNU? **XNU** is the kernel inside macOS. Apple publishes its source code. EdenOS builds its own system and desktop on it.

---

## Table of Contents

- [What EdenOS Includes](#what-edenos-includes)
- [Status](#status)
- [Written in Denim](#written-in-denim)
- [Supported Platforms](#supported-platforms)
- [Getting Started](#getting-started)
  - [Step 1: Download a Build](#step-1-download-a-build)
  - [Step 2: Boot It](#step-2-boot-it)
  - [Step 3: Use the Desktop](#step-3-use-the-desktop)
- [Building EdenOS Yourself](#building-edenos-yourself)
- [Build Hosts](#build-hosts)
- [Project Structure](#project-structure)
- [Contributing](#contributing)
- [Use of AI](#use-of-ai)
- [License](#license)
- [About](#about)

---

## What EdenOS Includes

These are the principles EdenOS is built on.

| Principle | What it means for you |
| --- | --- |
| **Your computer, your rules** | No Gatekeeper or notarization blocks, no sealed system, no code-signing kills, no permission walls against the owner. |
| **Private by default** | AI, location, cloud sync and similar features are off until you turn them on. No telemetry, no silent downloads. |
| **Real apps decide the work** | An API is built when a real app needs it. macOS decides what the correct behaviour is. |
| **Upstream first** | Proven open-source libraries are used instead of rewriting them. |

The Harmony desktop is in development. This is how the new menu bar popovers look.

<p align="center">
  <img src="Docs/assets/menu-popovers-light.png" width="49%" alt="Sound, Wi-Fi, Date and Time, and Appearance popovers in light mode">
  <img src="Docs/assets/menu-popovers-dark.png" width="49%" alt="Sound, Wi-Fi, Date and Time, and Appearance popovers in dark mode">
</p>

<p align="center"><sub>New menu bar popovers in light and dark mode (in development, rendered with sample data)</sub></p>

---

## Status

EdenOS boots to the Harmony desktop in VM, and runs on Acer Aspire 5 (tested by hand).

---

## Written in Denim

Part of EdenOS is written in [Denim](Docs/fleet/notes/denim.md), a compiled language whose compiler proves bounds, overflow and similar checks at build time. It is used where code reads files it cannot trust, and in daemons and binary tools. The desktop, frameworks and kernel stay in Objective-C, Swift, C and C++.

| Part | Written in Denim |
| --- | --- |
| Runs from boot | `logd`, the system log daemon (its kqueue layer is C) |
| Command-line tools | `plutil`, `dmg`, `codesign`, `lipo`, `install_name_tool`, `nm`, `otool`, `size`, `strip`, `strings`, `ar`, `ranlib`, `xcrun`, `xcode-select` |
| Builds the disk images | `disk`, `fat`, `iso9660`, `pe`, `elf`, `verify` in `tools/image/` (default when `denim` is installed, Python otherwise) |

All 34 Denim packages build with `unproved = "error"`: 13,064 checks proved, none left to run time (December 2026). With the Denim compiler installed, check one with `denim check tools/image/dmg`.

An example of what that buys: `tools/image/dmg` decodes LZFSE. On 600 deliberately corrupted streams it never crashed, while a hand-written C decoder of the same format, since removed from CoreUI, crashed on 4. Apple's own C decoder did not crash either. CoreUI now uses that one.

---

## Supported Platforms

| Architecture | Prebuilt images | Build from source | Notes |
| --- | :---: | :---: | --- |
| **arm64** | ✓ | ✓ | Main development target. The prebuilt desktop is for Apple Silicon Macs. |
| **x86_64** (amd64) | | ✓ | Built alongside arm64 and tested less often. |

> [!WARNING]
> EdenOS has no installer. I have proven it to run on my i5-10thGen Acer Aspire 5. 

---

## Getting Started

### Step 1: Download a Build

The [arm64 development build of 24 December 2026](https://github.com/Lauel09/EdenOS/releases/tag/desktop-fleet-20261224) is a pre-release for Apple Silicon Macs. It needs about 3 GB of free disk space. You also need [Homebrew](https://brew.sh).

| File | What it is |
| --- | --- |
| `desktop.esp.img.zst` | The compressed boot partition image |
| `desktop.hfs.img.zst` | The compressed system disk image |
| `SHA256SUMS` | Checksums for the download |

Get an EdenOS checkout first. The boot script is part of the source tree.

```sh
git clone https://github.com/Lauel09/EdenOS.git
cd EdenOS
```

Then install the tools, download the build and unpack it.

```sh
brew install qemu zstd gh
gh release download desktop-fleet-20261224 -R Lauel09/EdenOS -D ~/eden-desktop
(cd ~/eden-desktop && shasum -a 256 -c SHA256SUMS && zstd -d *.zst && printf '2560x1600@2x\n' > .display-mode)
```

> [!NOTE]
> The GitHub CLI (`gh`) asks you to sign in once, with `gh auth login`.

### Step 2: Boot It

Run this from your EdenOS checkout.

```sh
EDEN_SYSROOT_ARM64=~/eden-desktop tools/qemu/eden-desktop.sh --reuse-img --img-dir ~/eden-desktop --preset 2560x1600
```

Keep the `.display-mode` file and the `--preset` option. Without them the script tries to rebuild the image.

> [!CAUTION]
> Changes made inside EdenOS are discarded when you quit. Add `--persistent` to keep them.

### Step 3: Use the Desktop

The downloaded build logs in automatically. The user is `eden` and the password is `edenpass`.

This build leaves out third-party apps and has known problems. The [release page](https://github.com/Lauel09/EdenOS/releases/tag/desktop-fleet-20261224) lists them.

> [!TIP]
> The [desktop quickstart](Docs/DESKTOP-QUICKSTART.md) covers display, storage, audio, networking and shared folder options.

---

## Building EdenOS Yourself

The steps below are for an Apple Silicon Mac with the Command Line Tools and [Homebrew](https://brew.sh) installed. [Building EdenOS](Docs/BUILDING.md) is the full guide.

### 1. Get the source

```sh
git clone https://github.com/Lauel09/EdenOS.git
cd EdenOS
```

### 2. Install the tools

```sh
tools/setup-host.sh --install    # installs missing host tools
tools/setup-host.sh --check      # checks the host
```

### 3. Configure

```sh
cmake --preset arm64
```

For x86_64, use `--preset x86_64` here and in the next step.

> [!NOTE]
> The first configure looks for a prebuilt host toolchain on GitHub Releases. If none can be fetched, it builds LLVM from the source in this repository, which takes hours.

### 4. Build

```sh
cmake --build --preset arm64 --target sysroot
cmake --build --preset arm64 --target desktop
```

| Target | What it builds |
| --- | --- |
| `sysroot` | The core bootable system: kernel, C library, core frameworks and BSD tools. |
| `desktop` | The full desktop, SwiftUI and the large upstream libraries. |
| `boot-gate` | Runs the arm64 boot test in QEMU (arm64 preset only). |

The output goes to `../build`, next to your checkout.

### 5. Start the desktop

```sh
sh tools/qemu/eden-desktop.sh
```

Log in as `eden` with the password `edenpass`.

| Option | What it does |
| --- | --- |
| `--arch amd64` | Boots the x86_64 build. |
| `--preset 1280x800` | Sets the display size. `1920x1080` and `2560x1600` also work. |
| `--autologin` | Skips the login screen. |
| `--persistent` | Keeps changes to the disk image. |
| `--share DIR` | Shares a folder from your Mac with EdenOS. |
| `--ssh-port PORT` | Forwards a port on your Mac to SSH in EdenOS. |
| `--reuse-img` | Reuses the disk images from the last run. |

To test only the disk image tools, without building the system:

```sh
tools/pipeline-selftest.sh --no-qemu
```

---

## Build Hosts

| Host | State | Notes |
| --- | --- | --- |
| **macOS** on Apple Silicon | Used for development | The steps above. |
| **Linux** | Full build and boot not yet proven | The disk image tools run here. See [Building EdenOS](Docs/BUILDING.md) for the Linux build path. |

---

## Project Structure

```text
EdenOS/
├── Applications/        # Desktop apps, including Pulse and Beacon
├── BSD/                 # Unix userland and libraries
├── cmake/               # CMake modules, targets and toolchain files
├── contrib/             # Third-party libraries
├── CoreServices/        # Window server, Dock, Atlas file manager and system services
├── Developer/           # Host toolchain and SDK
├── Docs/                # Documentation
├── Frameworks/          # AppKit, Foundation, CoreGraphics, SwiftUI and other frameworks
├── Kernel/              # XNU kernel and drivers
├── Libraries/           # System libraries
├── PrivateFrameworks/   # Private frameworks
├── Services/            # Audio and security daemons
├── SysApps/             # System apps and daemons
├── SystemLibrary/       # Fonts, launch files and other system resources
├── tools/               # Build scripts, disk image tools, QEMU launchers and tests
├── CMakeLists.txt       # The top of the build
└── CMakePresets.json    # The arm64 and x86_64 build presets
```

---

## Contributing

Report bugs and suggest features in [Issues](https://github.com/Lauel09/EdenOS/issues).

Read [CONTRIBUTING.md](CONTRIBUTING.md) first, then [AGENTS.md](AGENTS.md) for the project rules. Contributions are accepted under the [contributor terms](CONTRIBUTOR-TERMS.md), and every commit is signed off with `git commit -s`. Compiled code is C, C++, Objective-C, Swift or Denim.

Every fix comes with a test. The test must pass on macOS first, then on EdenOS. If you do not have a Mac, [CONTRIBUTING.md](CONTRIBUTING.md) explains how to get macOS results for command-line tests.

> [!WARNING]
> Never use leaked source code, third-party GPL code or Apple `corecrypto` source.

---

## Use of AI

AI agents work on the EdenOS code. They follow the same rules as everyone else, set out in [AGENTS.md](AGENTS.md):

- macOS is the reference. A test of the behaviour passes on macOS first, then on EdenOS, compared check by check.
- A ticket is done only when there is a test log to show for it.
- Apple layouts and constants are never guessed. Each one needs a named source.
- Leaked source, third-party GPL code and Apple `corecrypto` source are never used.

> [!TIP]
> If an AI tool wrote or reviewed part of your change, you may say so in the pull request description. Do not add AI `Co-Authored-By` lines to commits.

---

## License

EdenOS is built by its community, for everyone. Anyone may use, study, change and share it. If you distribute a changed version of our files, their licenses require you to share the source of those changes too, so improvements stay open. Sending them back to EdenOS is not required, but it is very welcome.

Files written for EdenOS are under the [Mozilla Public License 2.0](LICENSES/MPL-2.0.txt). You may use, test, change, share and sell them. If you distribute them, changed or not, you must make the source of those files available under the same license. [LICENSE](LICENSE) explains this in plain words.

Three applications, Atlas, Pulse and Beacon, are under the [GNU GPL 3.0](LICENSES/GPL-3.0.txt) with an [exception](LICENSES/EdenOS-app-exception.txt) for system libraries.

Imported components keep their own licenses, listed in [LICENSES.md](LICENSES.md). The EdenOS and Harmony names and the logo are covered by the [trademark policy](TRADEMARK.md).

EdenOS is an independent project. It is not affiliated with, endorsed by or sponsored by Apple Inc. Mac and macOS are trademarks of Apple Inc.

---

## About

EdenOS is built by the **EdenOS contributors**. It is built on Apple's open-source XNU kernel and Darwin components. It began as a continuation of [ravynOS](https://github.com/ravynsoft/ravynos), and we are grateful to its authors. It also includes work from [PureDarwin](https://github.com/PureDarwin/PureDarwin): the NVMe and VirtIO block storage drivers, the VirtIO PCI transport and parts of the USB family, plus build tools that were imported through it. [LICENSES.md](LICENSES.md) lists the files. EdenOS is not endorsed by the ravynOS or PureDarwin projects.

- [Releases](https://github.com/Lauel09/EdenOS/releases)
- [Issues](https://github.com/Lauel09/EdenOS/issues)
- [Building EdenOS](Docs/BUILDING.md)
