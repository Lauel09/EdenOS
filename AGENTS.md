# AGENTS.md

Canonical rules for all EdenOS contributors and AI agents. Subdirectory `AGENTS.md` files (`Kernel/`, `CoreServices/SkyLightServer/`, `Frameworks/AppKit/`, `Libraries/Libsystem/CommonCrypto/`) add subtree-specific rules.
**Fast navigation:** Read `Docs/fleet/SUBSYSTEM-MAP.md`, `Docs/fleet/ACTIVE-QUEUE.md`, and `Docs/fleet/HARD-BLOCKERS.md` instead of scanning the repo or reading legacy onboarding docs.

## Core Mission & Non-Negotiables
- **Dual-arch parity & architecture neutrality (`arm64` + `amd64`):** Every feature, fix, driver, and verification gate targets **both `arm64` (HVF) and `amd64` (`x86_64`, TCG `-cpu Penryn`, zero AVX/AVX2/FMA)**. Keep `../build/sysroot-arm64` and `../build/sysroot-amd64` strictly isolated. Keep common code free of `#ifdef __aarch64__`/`__x86_64__` hacks (route arch differences through explicit arch hooks), use explicit acquire/release atomics/barriers for ARM64 weak memory ordering, and never hardcode QEMU-only addresses/IRQs/RAM sizes (discover from DT/ACPI/PCI).
- **Compiled languages only:** C, C++, Swift, Denim, Objective-C (+ required asm/shaders). Never add Rust, Go, Zig, or Nim toolchains. Shell/Python are fine for build, glue, and test scripts (never port `.sh` scripts to Denim).
- **Freedom, Privacy & Opt-In-by-Default:**
  1. **No macOS lockdown:** Never enforce Gatekeeper/quarantine blocks, notarization, SIP/sealed-system, AMFI/code-signing kills, entitlement denials, or TCC blocks against the owner. Keep APIs/ABI so unmodified macOS binaries run and answer valid/allowed (record intentional host-vs-Eden differences as `FREEDOM`).
  2. **Privacy-first & opt-in by default:** Keep full power available (AI/`FoundationModels`/local LLMs, Location Services, cloud sync, telemetry, background indexing, heavy Gaussian backdrop blur), but **every such feature MUST be strictly OFF by default** — zero cloud phone-home, zero silent downloads, zero nagging.
- **Upstream-First (zero toy reimplementations):** Never reimplement commodity engines, protocols, codecs, crypto/auth stacks, or math/DSP libraries from scratch when a permissively licensed upstream exists (`MIT`/`BSD`/`Apache-2.0`/`MPL-2.0`/`ISC`/dynamic `LGPL-2.1` where approved; **never GPL/AGPL**). Link existing `Libraries/` or `contrib/` copies; never vendor duplicates.
- **Harmony Brand & Performance-First UI:**
  - Names: DE = **Harmony**, File Manager = **Atlas**, Global Search = **Beacon**, System Monitor = **Pulse**, Settings = **Settings**, emblem = minimal Eden leaf/prism (zero Apple trademarks, traffic-light clones, SF Symbols bitmaps, or GPL icons).
  - Palette & Themes: Lively Eden palette (Emerald/Jade `#1F7A63`/`#34B391`, Amber `#C88A2E`, Indigo `#4A6FA5`, Coral `#C94A4A` on warm alabaster `#F6F5F1` / forest-basalt `#141716`), supporting **Harmony Modern** (default, Phosphor `MIT` icons) and **Harmony Classic** via shared `NSAppearance`/AppKit/CoreUI tokens. Heavy backdrop blur stays **OFF by default** (opt-in toggle in Settings).
  - **Resolution & HiDPI contract:** All Harmony UI/shell/AppKit geometry uses logical points and `include/eden/HarmonyMetrics.h` (`hm_pt_to_px`, `hm_pixel_align`, `hm_work_area_pt`, `hm_dock_icon_size_pt`) — zero hardcoded raw pixel coordinates.

## Code Zones & Clean-Room Hygiene
| Zone | Trees | Rule |
|---|---|---|
| Eden-original | `tools/`, `ISO/`, `Kernel/ravynkern/`, `CoreServices/`, `Applications/`, new glue in `Frameworks/` | First line: `SPDX-License-Identifier: MPL-2.0`; fix Eden code when it conflicts with Apple-faithful code |
| Apple imports (`APSL-2.0`) | `Kernel/xnu`, `Kernel/Extensions`, `Libraries/Libsystem`, `dyld`, `libdispatch`, `Developer/{cctools,mig,ld64}` | Never reformat or bend; smallest guarded fix only; keep license headers |
| Vendored 3P / FreeBSD | `Developer/Default.xctoolchain/llvm`, `contrib/`, `Libraries/{ICU,zlib,libxml2,...}`, `BSD/` | Minimal delta; build glue in component `Makefile` |

- **Match Apple ABI/behavior (zero guessing — `INFO_NEEDED` rule):** Verify struct sizes, field offsets, and constants against Apple's host `MacOSX.sdk` via `sh tools/tests/abi-check.sh --arch both` and host probes (`tools/tests/diff-oracle.sh`). Never invent a Darwin/Mach/Framework constant, struct layout, or offset — if the SDK, Apple OSS, and host probes do not answer, stop and report `INFO_NEEDED`. Never use leaked source, GPL code, or Apple `corecrypto` source.
- **Formatting & concise diffs:** Follow root `.clang-format` / `.editorconfig` on Eden-owned C/C++/ObjC code (`sh tools/fleet/check-format.sh --staged`, never reformat vendored Apple/FreeBSD/LLVM trees). Keep comments concise (*why*, not *what*). Make the smallest correct change for the ticket.
- **Recursive bug fixing & zero dual-stack rot:** Fix real bugs discovered in adjacent code in place rather than working around them. If an approach fails, revert it cleanly instead of stacking speculative workarounds. Delete superseded legacy files/paths in the same milestone — never leave dead parallel stacks.
- **Concurrency, error-path & invariant rigor:** Trace concurrent readers/writers, lock ordering, teardown races, and OOM/error paths before finishing. Use `include/eden/EdenDiag.h` (`EDEN_LOG_*`, `EDEN_ASSERT`, `EDEN_STATIC_ASSERT`) so corruption fails loudly on serial logs.

## Build, Verification & Fast-Command Rules
- **Always use `ccache`** (`../build/ccache`). Include `tools/build/eden-toolchain.mk` in new Makefiles or use CMake+Ninja (`cmake --build --preset <arm64|x86_64> --target <T>`). Stamp builds via `tools/build/gen-buildstamp.sh` (`include/eden/buildstamp.h`). Never leave build products in source directories.
- **Clean-clone build wiring & zero hardcoding (NON-NEGOTIABLE):** Whenever you download/vendor an upstream dependency or add a new library, framework, app, or script, you MUST wire it into the parameterized dual-arch build pipeline (`CMakeLists.txt`, `Makefile`, `tools/build-*.sh`, `tools/mkimage.sh`) so a fresh clone on any machine reproduces it cleanly for both `arm64` and `amd64`. **Never hardcode** `/Users/<user>`, `/home/<user>`, unguarded `/opt/homebrew` or `/usr/local/opt`, or literal host/target arches/sysroot paths — always derive repo/build/sysroot/toolchain/arch from variables (`ROOT`, `BUILD`, `TARGET_ARCH`, `SYSROOT`, or `brew --prefix` probe) and check build scripts with `python3 tools/macbuild-audit.py`.
- **Per-slot sysroot isolation:** For parallel builds touching shared sysroot artifacts, snapshot via `sh tools/fleet/slot-sysroot.sh create <slot> <arm64|amd64>` (instant APFS CoW `cp -cR`) and `promote` only after gates pass.
- **Compdb static analysis, formatting & binary hygiene:** Run `sh tools/fleet/verify-code.sh <changed-files>` (auto-uses `tools/build/gen-compdb.py` `cppcheck --project=`; add `--asan <test.c>` for host ASan/UBSan unit tests), `sh tools/fleet/check-format.sh --staged`, and `sh tools/fleet/verify-bin.sh <arm64|amd64> <binary>` (verifies arch, install name, zero host/Homebrew/`@rpath` leaks, zero AVX/AVX2/FMA on `amd64`).
- **Strict `apitests/` vs `unittests/` & differential parity:**
  - `tools/tests/apitests/` is **strictly macOS-clean** (must compile & pass identically against host `MacOSX.sdk` / macOS runtime; zero `FREEDOM` overrides).
  - `tools/tests/unittests/` holds EdenOS-only internals, Harmony UI metrics/themes, and `FREEDOM` no-lockdown / opt-in-privacy tests.
  - Source `tools/tests/lib/gate-common.sh` in new gates (zero committed `.txt`/`.log`/`.qmp`/`.png` outputs). Emit `CHECK <key>: <val>` lines and compare via `sh tools/tests/diff-oracle.sh` against both `arm64` HVF and `amd64` TCG (`FAILS=0`, `0` panics/`SIGSEGV`/corpses).
- **Permanent regression registration:** Register every new gate or bug-fix regression in `tools/tests/regress-manifest.txt` and verify via `sh tools/tests/eden-regress.sh --tier <tier0|tier1|tier2> --arch both`.
- **Live debugging (no blind reruns):** On kernel panics, hangs, or user crashes, inspect via `sh tools/qemu/eden-debug.sh` (LLDB `-gdb tcp::PORT` attach + backtrace or JSON `.ips` crash summary) instead of guessing.
- **Interactive GUI Verification (`earzu-qemu-mcp`):** For all GUI, compositor, AppKit/SwiftUI, or Harmony shell work:
  1. Stage & print args: `sh tools/qemu/eden-desktop.sh --arch <arm64|amd64> --autologin --reuse-img --prepare-img --print-mcp-args`
  2. Drive live VM: `qemu_boot` (`auto_tablet: false`, `max_runtime_s: 300`) → `qemu_wait_serial` → `qemu_screenshot(wait_stable: true)` (2x Retina Light + Dark + multi-res `1280x800`/`1920x1080`/`2560x1600`) → real `qemu_click`/`qemu_drag`/`qemu_scroll`/`qemu_type` → `qemu_serial` (`0` panics/`SIGSEGV`) → `>= 2` visual critique-and-fix passes → `qemu_stop(force: true)` on exit.
- **Fast commands:** Search with `rg` or `git grep` on exact target directories (never `grep -r` over `out/` or `/`). Wrap boots/gates in hard timeouts (`timeout 900 ...`), poll for terminal markers instead of blind `sleep N`, and cap log reads (`grep`/`tail`).

## Git Hygiene
- Install strict hooks via `sh tools/fleet/install-hooks.sh` (mechanically blocks forbidden languages, missing SPDX, scratch logs/build artifacts, `STATE.md`, static-analysis errors, and `Co-Authored-By` trailers).
- Fleet build/QA/research workers **MUST NOT** run `git commit` or `git push`, and **MUST NOT** touch `/Users/ariya/eden-os/fleet/gemini-desk`.
- Coordinator/Director commits cleanly on `main` only after gates pass, with **no `Co-Authored-By` or AI signatures**, and never commits `out/`, build products, images, or screenshots.
