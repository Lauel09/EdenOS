# Building EdenOS From Source

This guide covers the Darwin-based EdenOS tree. The primary build system is a
**unified CMake + Ninja + `ccache` build graph** (`CMakeLists.txt` + `CMakePresets.json`)
that drives native CMake targets for Eden-owned components and wraps untouched
Apple/BSD subtrees (`Kernel/xnu`, `Libraries/Libsystem`, `dyld`, etc.) with
explicit file-level dependencies. `tools/macbuild.sh` remains supported as the
staged BSD-make driver.

The build creates (or consumes) a host toolchain first, then builds the kernel,
the ravynOS SDK, userland, frameworks, `QEMU_VIRT` arm64 kernel, and coalesced
`kernelcache` into `../build/sysroot-arm64` in one command.

The build directory is `../build` relative to the source checkout (shared across
isolated fleet worktrees, including the shared `../build/ccache` cache).

## Host requirements

* clang 17 or newer
* cmake 3.24+ and ninja
* `ccache` (strongly recommended; auto-enabled and shared across worktrees)
* GNU make (`gmake`)
* BSD make (`bmake`)
* Python 3
* OpenSSL development headers
* libxml2, zlib

### macOS & Linux Quick Start (From Scratch)

Bootstrap host prerequisites once on either macOS (Homebrew + Command Line Tools)
or Linux (`apt`/`dnf` + official `swift.org` Swift toolchain):

```sh
cd /path/to/EdenOS
tools/setup-host.sh --install    # installs missing host tools
tools/setup-host.sh --check      # verifies host environment
```

#### Unified CMake + Ninja + `ccache` build (arm64 or x86_64)

`cmake --preset` automatically runs `tools/build/bootstrap-toolchain.sh`, which
fetches the CI-published `Default.xctoolchain` bundle for your host (`macos-arm64`
or `linux-x86_64`) from GitHub Releases before falling back to a source build:

```sh
cmake --preset arm64
cmake --build --preset arm64 --target sysroot   # core bootable OS (kernel + libc + core FW + BSD)
cmake --build --preset arm64 --target desktop   # full desktop + SwiftUI + upstream monoliths (uses prebuilt-cache)
cmake --build --preset arm64 --target boot-gate # arm64 QEMU boot gate (R1-R9)
```

For `x86_64` (`amd64`):

```sh
cmake --preset x86_64
cmake --build --preset x86_64 --target sysroot
cmake --build --preset x86_64 --target desktop
```

One-command cold-build + boot gate (wipes `../build/sysroot-arm64`,
`ravynOS-arm64.sdk`, and `ninja-arm64` while keeping `../build/ccache` and the
toolchain bundle, builds everything, and runs `tools/tests/A64-ladder.sh`):

```sh
tools/cold-build-gate.sh
```

Targeted rebuilds (per-framework Ninja nodes, native `WindowServer`, and guest
probes — no ad-hoc side scripts needed):

```sh
cmake --build --preset arm64 --target AppKit
cmake --build --preset arm64 --target WindowServer WindowServer-app
cmake --build --preset arm64 --target B2-targets A12-targets A13-targets A14-targets
cmake --build --preset arm64 --target boot-gate
```

#### CI-Published Toolchain & Prebuilt Monolith Releases

Heavy upstream monoliths (`prebuilt-deps`) and host toolchains (`toolchain-<rev>`)
are compiled directly on GitHub Actions CI and published to GitHub Releases on
`Lauel09/EdenOS`:
- `.github/workflows/toolchain.yml` — builds and publishes `macos-arm64` and `linux-x86_64` `Default.xctoolchain` bundles.
- `.github/workflows/prebuilt-deps.yml` — builds and publishes `arm64` and `amd64` `.tar.zst` + `.sha256` monolith archives consumed automatically by `tools/lib/prebuilt-cache.sh`.

#### Legacy / staged `macbuild.sh` driver

`tools/macbuild.sh --target-arch arm64` automatically enables `ccache`, skips
already-completed stages on resume (`--fresh` forces a full rebuild), and builds
the `QEMU_VIRT` arm64 kernel + `kernelcache`:

```sh
tools/macbuild.sh --target-arch arm64          # resume / single-command arm64 build
tools/macbuild.sh --target-arch arm64 --fresh  # full rebuild ignoring stage state
```

#### Prebuilt toolchain bundle (recommended)

The first `Developer` build compiles the vendored LLVM fork — on Apple
Silicon that is a multi-hour toll. Once a machine has paid it, the
installed toolchain can be shipped as a versioned bundle (the same
model LiberNT’s RosBE toolchain uses) and fetched by every other
machine in minutes. The bundle is per host (`macos-arm64`,
`linux-x86_64`, …) and per source revision — CI keys its toolchain
cache on `Developer/**` for the same reason — but serves both target
architectures, because the LLVM build includes the X86 and AArch64
backends.

Produce a bundle from a completed Developer build:

```sh
tools/package-toolchain.sh
# writes ../build/dist/eden-toolchain-<rev>-<host>.tar.xz
#        (+ .sha256 sidecar and .manifest.txt)
```

Consume one on a fresh machine:

```sh
tools/fetch-toolchain.sh     # download, SHA256-verify, install, touch
bmake world                  # or tools/macbuild.sh
```

`fetch-toolchain.sh` installs into
`../build/Developer/Platforms/ravynOS.platform/Developer/Toolchains/`
and touches the installed files newer than the checkout (migcom before
the LLVM recipe targets), so the existing `MK_TOOLCHAIN=no` path kicks
in and bmake never reruns the LLVM recipe against the bundle. It
refuses to overwrite an installed toolchain unless `--force` is given.

Building from source remains fully supported and is proven nightly
(an uncached `bmake world`); the bundle is a cache of that build, not
a replacement for it. Bundles are published as release assets under
the tag `toolchain-<rev>`; `--file` installs a locally packaged
bundle without any download.

#### Build knobs

Every option that changes the build, in one place:

| Knob | Values | Where |
|---|---|---|
| `TARGET_ARCH` | `x86_64` (default), `arm64` | `bmake TARGET_ARCH=…`, or `tools/macbuild.sh --target-arch` |
| `ROOT_BINARY_DIR` | path | bmake variable; default `../build`. Per-arch side-by-side builds need one per arch — `macbuild.sh` hardcodes `../build` today, so use bmake directly for the second arch |
| `MK_TOOLCHAIN` | `yes`/`no` | `no` consumes an existing toolchain (automatic when the in-tree toolchain or a fetched bundle exists) |
| `TOOLCHAIN` | path | Toolchain bundle to consume; default derived in `BSD/share/mk/sys.mk` |
| `--jobs N` | integer | `tools/macbuild.sh --jobs`; propagated to the LLVM build as `.MAKE.JOBS` |
| `MACBUILD_STAGE` | `version\|Developer\|Kernel\|Libraries\|BSD\|world` | CI environment variable (`build.yml`) |
| `EDEN_TOOLCHAIN_BASE_URL` | URL | `tools/fetch-toolchain.sh` bundle download base |
| `TMPDIR` | short path | Long TMPDIR breaks some CMake steps on macOS (see `Docs/macOS-Host.md`) |
| `SOURCE_DATE_EPOCH` | epoch | Reproducible image timestamps in the pipeline (`tools/lib/common.sh`) |
| `NO_COLOR`, `QUIET` | presence / `1` | Pipeline script output |

### Linux

The Linux host path uses the same BSD make entry point:

```sh
cd /path/to/ravynos
bmake world
```

Install `bmake`, `cmake`, `ninja`, `gmake`, `bison`, `flex`, `csh`, `binutils`,
`libdispatch`, `libxml2`, `openssl`, `zlib` and `lld`. Make `cc`/`c++` point at
clang to avoid accidentally using gcc. The Linux path is kept working as an
invariant; report regressions rather than papering over them with
Darwin-specific changes.

## Portable image pipeline

The FreeBSD-only `ISO/build.sh` is not used on macOS or Linux. The replacement
pipeline is root-free, mount-free and host-neutral:

```sh
tools/mkimage.sh --stub -o stub.iso        # loader-only smoke-test image
tools/mkimage.sh --stub --format both      # ISO + dd-able disk image
tools/bootcheck.sh stub.iso                # QEMU boot verdict
tools/pipeline-selftest.sh                 # the whole loop, end to end
tools/tests/run-tests.sh                   # unit tests, CLI contract, syntax
```

`mkimage.sh` prefers `xorriso` (ISO) and `mtools` (FAT ESP) but ships
dependency-free Python backends, so a host with only Python 3 can still build
and verify images.  `bootcheck.sh` uses `qemu-system-x86_64`.  No mounts,
chroot, `mdconfig`, `zpool` or root privileges are involved — the pipeline
refuses to run as root on purpose.

Full reference: [`Docs/Pipeline.md`](Pipeline.md).  Real-image mode
(`--root DIR`, plus the bootloader decision) is described there and in
[`Docs/BootLoader.md`](BootLoader.md).

## Building on macOS

`bmake world` works directly, but the driver adds host checks, logging, resume
state and a portability audit:

```sh
tools/macbuild.sh --audit            # preflight + static portability audit
tools/macbuild.sh                    # bmake TARGET_ARCH=x86_64 world, logged
tools/macbuild.sh --stage Developer  # one stage
tools/macbuild.sh --dry-run          # parse the makefiles, build nothing
```

See [`Docs/macOS-Host.md`](macOS-Host.md) for prerequisites, the failure
taxonomy and the fix conventions (`macbuild:` commits, host guards, Linux
stays green).

## Troubleshooting

* If the host `yacc`/`lex` shims refuse to run with Command Line Tools, install
  `bison` and `flex` with Homebrew; the top-level Makefile picks them up.
* `xar` needs OpenSSL headers, which the macOS SDK no longer ships. The
  Makefile asks Homebrew for `openssl@3` automatically.
* To start over on the toolchain only, remove
  `<build_dir>/Developer/Platforms/ravynOS.platform/Developer/Toolchains` and
  the matching CMake build directory under `<build_dir>`; a full LLVM rebuild
  is expensive, so keep it cached when possible.
