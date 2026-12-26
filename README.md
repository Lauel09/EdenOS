# EdenOS

![EdenOS desktop with System Settings open](Docs/assets/desktop-screenshot.png)
*The Harmony desktop running on EdenOS (development build).*

<p>
  <img src="Docs/assets/menu-popovers-light.png" width="49%" alt="Sound, Wi-Fi, Date and Time, and Appearance popovers in light mode">
  <img src="Docs/assets/menu-popovers-dark.png" width="49%" alt="Sound, Wi-Fi, Date and Time, and Appearance popovers in dark mode">
</p>

*New menu bar popovers in light and dark mode (in development, rendered with sample data).*

EdenOS is an open-source desktop operating system built on Apple's XNU kernel.
Its goal is to run unmodified Mac apps, on `arm64` and `x86_64`, without the
lockdown that comes with macOS.

It is in active development and not ready for daily use.

## Principles

- **Your computer, your rules.** No Gatekeeper or notarization blocks, no
  sealed system, no code-signing kills, no permission walls against the owner.
- **Private by default.** AI, location, cloud sync and similar features are
  available but off until you turn them on. No telemetry, no silent downloads.
- **Real apps decide the work.** An API is built when a real app needs it, and
  its behaviour is tested on macOS first, then on EdenOS.
- **Upstream first.** Proven open-source libraries are used instead of
  rewriting them.

## Status

EdenOS boots to the Harmony desktop in QEMU. Progress is measured with ten
unmodified Mac apps, which must launch, do their main job and stay stable for
ten minutes. **1 of 10** passes today (Alacritty); see the
[app scoreboard](Docs/fleet/APP-SCOREBOARD.md) for the rest.

`arm64` is the main development target. `x86_64` is built alongside it and
tested less often.

## Written in Denim

Part of EdenOS is written in [Denim](Docs/fleet/notes/denim.md), a compiled
language whose compiler proves bounds, overflow and similar checks at build
time. It is used where code reads files it cannot trust, and in daemons and
binary tools. The desktop, frameworks and kernel stay in Objective-C, Swift,
C and C++.

| Part | Written in Denim |
|---|---|
| Runs from boot | `logd`, the system log daemon (its kqueue layer is C) |
| Command-line tools | `plutil`, `dmg`, `codesign`, `lipo`, `install_name_tool`, `nm`, `otool`, `size`, `strip`, `strings`, `ar`, `ranlib`, `xcrun`, `xcode-select` |
| Builds the disk images | `disk`, `fat`, `iso9660`, `pe`, `elf`, `verify` in `tools/image/` (default when `denim` is installed, Python otherwise) |

All 34 Denim packages build with `unproved = "error"`: 13,064 checks proved,
none left to run time (December 2026). Check one with
`denim check tools/image/dmg`.

An example of what that buys: `tools/image/dmg` decodes LZFSE. On 600
deliberately corrupted streams it never crashed, while a hand-written C decoder
of the same format, since removed from CoreUI, crashed on 4. Apple's own C
decoder did not crash either; CoreUI now uses that one.

## Quick start

On an Apple Silicon Mac with the Command Line Tools installed:

```sh
brew install bmake cmake ninja ccache make openssl@3 qemu

# Build the system into ../build/sysroot-arm64
cmake --preset arm64
cmake --build --preset arm64 --target sysroot

# Start the desktop in QEMU
sh tools/qemu/eden-desktop.sh
```

Log in as `eden` with the password `eden`.

The first build needs a host toolchain, whose LLVM source is not in this
repository; [restore it first](Docs/SLIM-SNAPSHOT.md).
[Building EdenOS](Docs/BUILDING.md) covers the toolchain, Linux hosts, `x86_64`
and build options. The
[desktop quickstart](Docs/DESKTOP-QUICKSTART.md) covers display, storage and
audio options.

To test only the disk image tools, without building the system:

```sh
tools/pipeline-selftest.sh --no-qemu
```

## Repository layout

| Path | Contents |
|---|---|
| `Kernel/` | XNU kernel and drivers |
| `Libraries/`, `BSD/` | System libraries and Unix userland |
| `Frameworks/`, `PrivateFrameworks/` | AppKit, Foundation, CoreGraphics, SwiftUI and other frameworks |
| `CoreServices/`, `Applications/` | Desktop, window server, system services and apps |
| `Developer/` | Host toolchain and SDK |
| `contrib/` | Third-party libraries |
| `tools/` | Build scripts, disk image tools, QEMU launchers and tests |
| `Docs/` | Documentation |

## Contributing

Read [CONTRIBUTING.md](CONTRIBUTING.md) first, then [AGENTS.md](AGENTS.md) for
the project rules. Contributions are accepted under the
[contributor terms](CONTRIBUTOR-TERMS.md). Compiled code is C, C++, Objective-C, Swift or Denim.

## License

Files written for EdenOS are under the
[Mozilla Public License 2.0](LICENSES/MPL-2.0.txt). You may use, test, change,
share and sell them. If you distribute them, changed or not, you must make the
source of those files available under the same license. [LICENSE](LICENSE)
explains this in plain words. Three applications, Atlas, Pulse and Beacon,
are under the [GNU GPL 3.0](LICENSES/GPL-3.0.txt) with an
[exception](LICENSES/EdenOS-app-exception.txt) for system libraries. Imported components keep
their own licenses, listed in [LICENSES.md](LICENSES.md). The EdenOS and
Harmony names and the logo are covered by the [trademark policy](TRADEMARK.md).
