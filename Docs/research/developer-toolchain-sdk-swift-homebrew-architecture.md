# EdenOS Developer Toolchain, SDK, Swift 6.x & Homebrew Architecture

**Status:** Research Memo (Slot #6 — Dedicated Research Track)  
**Target:** Dual-Arch (`arm64` + `amd64`) Self-Hosted macOS-Grade Developer Platform  
**Cross-References:**
- `Docs/fleet/ROADMAP.md` (Layer 2 `[DONE — 100%]`, Layer 3 `BREW-GATE`, Phase 8 Stages 1–2)
- `Docs/research/swiftui-combine-attributegraph-architecture.md` (Swift overlays, `-module-alias`, `-enable-library-evolution`, `../build/swift-src`)
- `Docs/research/networking-bonjour-security-keychain-architecture.md` (OpenSSL 3.5 LTS, `libcurl`, `/etc/ssl/cert.pem`, `SecTrust`)

---

## 1. Executive Summary & Current-State Gap Audit

EdenOS has crossed the Layer 2 self-hosting threshold (`HB-L2-sdk-selfhost`, `HB-L2-swift6-dyld`, `D-cctools-finish` in `Docs/fleet/ROADMAP.md:35–44`) and achieved a 0-warning `BREW-GATE` pass for 6 prebuilt `arm64` bottles (`Docs/fleet/ROADMAP.md:49`). However, a deep audit of `Developer/`, `tools/clt/`, `Kernel/xnu/`, and the live staging sysroots (`../build/sysroot-arm64` vs `../build/sysroot-amd64`) reveals **five structural gaps** blocking a true macOS-grade, self-hosted, dual-arch developer platform:

1. **Severe `arm64` vs. `amd64` Toolchain & SDK Drift:** `arm64` ships real Apple `ld64` (linked against `libtapi.dylib` and leaked `/usr/local/lib/lib{ssl,crypto,zstd}` dylibs via `tools/clt/clt-install.sh:94–110`), native `/usr/bin/{ar,ranlib,nm,strip}`, `CLT/usr/bin/{install_name_tool,lipo,otool}`, 199 `.tbd` stubs, 30 `.modulemap` files, and `/opt/homebrew`. `amd64` ships shell-wrapped `ld64.lld` (no `libtapi`), POSIX shell `tool-proxy.sh` shims for `/usr/bin/{ar,ranlib,nm,strip}`, **zero** `install_name_tool`/`lipo`/`otool` binaries, 179 `.tbd` stubs, 27 `.modulemap` files, and **no** Homebrew prefix.
2. **GPL-3.0 License Violation in CLT (`gmake`):** `Developer/Default.xctoolchain/gmake/COPYING` is **GPL-3.0**, and `tools/clt/clt-install.sh:198–206` stages GNU Make into `/usr/bin/make`, `/usr/bin/gmake`, and `CLT/usr/bin/make` on both architectures. Additionally, `Developer/Default.xctoolchain/dtrace_ctf` (`_PROVENANCE:10–13`) carries `LGPL-2.0` / `CDDL-1.0` components (`libdwarf`/`libelf`/`libctf`).
3. **Host-Coupled SDK & Missing Swift Compiler/Interfaces:** `tools/clt/gen-guest-sdk.py:92–110` relies on host macOS `xcrun tapi stubify --filetype=tbd-v4`, omits `usr/include/module.modulemap` (`Darwin.modulemap`), omits versioned SDK symlinks (`MacOSX15.sdk`, `MacOSX26.sdk`, `MacOSX26.3.sdk`), omits `ProductBuildVersion` in `SDKSettings.json`, and ships **0 `.swiftinterface` / 0 `.swiftmodule` files** on both arches. `Developer/EdenOS.sdk/SDKSettings.json:1` still contains stale `ravynOS 0.7 (macOS 10.15 compatible)` metadata with `CODE_SIGNING_REQUIRED: "YES"` and `ENTITLEMENTS_REQUIRED: "YES"` (violating FREEDOM policy). Meanwhile, `tools/build-swift-overlays.sh:51,148–383` cross-compiles all 11 overlays on the macOS host against host SDK rather than self-hosting, and neither `swiftc`, `SwiftPM`, nor `sourcekit-lsp` is staged in guest sysroots.
4. **Zero Userland Debugger/Profiler Stack & XNU FREEDOM/DTrace Gaps:** `lldb` already exists in-tree at `Developer/Default.xctoolchain/llvm/lldb/` (`swift-6.0-RELEASE`), yet `Developer/Default.xctoolchain/llvm/Makefile:29–76` only enables `LLVM_ENABLE_PROJECTS="clang;tapi;lld"`. Neither `lldb`, `debugserver`, `dtrace`, `sample`, `vmmap`, `leaks`, `heap`, `atos`, nor `symbols` exists in either sysroot. In XNU, `task_for_pid()` (`Kernel/xnu/bsd/vm/vm_unix.c:871–905`) still upcalls to `taskgated` for non-root callers, `PT_DENY_ATTACH` (`Kernel/xnu/bsd/kern/mach_process.c:133–152,264`) still blocks/kills debuggers, `config_dtrace` is enabled in `RELEASE` on `x86_64` (`Kernel/xnu/config/MASTER.x86_64:47`) but **disabled** in `RELEASE` on `arm64` (`Kernel/xnu/config/MASTER.arm64.qemu_virt:55–58`), and `Kernel/Makefile:75,127` forces `DO_CTFMERGE=0`.
5. **Fragile Homebrew & Source-Build Ecosystem:** `tools/tests/HB-brew-gate.sh` only tests `arm64` with `--force-bottle`, relies on a 10-line `/usr/bin/git` shell shim pointing to `/tmp/hb-git-stage/bin/git`, requires `chmod 555 /opt/homebrew/bin/brew` (`HB-brew-gate.sh:105–108`), and has no source-build verification (`cmake`, `meson`, `pkg-config`, `python3`, `ruby`, `bmake`, `cargo`, `go`).

### Current-State Gap Matrix (EdenOS Today vs. macOS 15)

| Capability | macOS 15 Reference | EdenOS Current State (`file:line` & Live Sysroot) | Dual-Arch / Policy Gap |
| :--- | :--- | :--- | :--- |
| **CLT Path & Selectors** | `/Library/Developer/CommandLineTools`, native `xcode-select`, `xcrun` (v70+), `/usr/bin/*` `xcrun` stubs | Denim `xcode-select` (`tools/clt/xcode-select/src/main.den:1–507`) & `xcrun` (`tools/clt/xcrun/src/main.den:1–562`, `VERSION = 1`). `/usr/bin/{clang,ld,dsymutil}` use shell `tool-proxy.sh` (`tools/clt/clt-install.sh:163–196`). | `amd64` also uses shell `tool-proxy.sh` for `/usr/bin/{ar,ranlib,nm,strip}`; `arm64` has Mach-O binaries. |
| **SDK Layout & `SDKSettings.json`** | `MacOSX.sdk` + versioned symlinks (`MacOSX15.sdk`, `MacOSX15.x.sdk`), `tbd-v4`/`tbd-v5`, `Darwin.modulemap`, `.swiftinterface` | `Developer/EdenOS.sdk/SDKSettings.json:1` is stale (`10.15`, `CODE_SIGNING_REQUIRED: YES`). `tools/clt/gen-guest-sdk.py:92–110,332–363` uses host `tapi` (`tbd-v4`), writes `Version: "26.3.1"` without `ProductBuildVersion`, no versioned symlinks, no `Darwin.modulemap`, 0 `.swiftinterface`/`.swiftmodule`. | `arm64`: 199 `.tbd`, 30 `.modulemap`; `amd64`: 179 `.tbd`, 27 `.modulemap`. Host-coupled stub generation. |
| **Compiler (`clang`)** | Apple Clang 16/17 native driver, no wrapper, clean `/usr/lib` deps | `clang-17` (`swift-6.0-RELEASE` in `Developer/Default.xctoolchain/llvm`) wrapped by POSIX shell script `CLT/usr/bin/clang` (`tools/clt/clt-install.sh:113–153`) injecting `-arch`/`-isysroot` and `sed`-faking `--version`. | `arm64` `clang-17` links leaked `/usr/local/lib/libzstd.1.dylib` (`clt-install.sh:94–110`); `amd64` links only `/usr/lib/*`. |
| **Linker (`ld`)** | Apple `ld` (ld-prime / `ld64`) with `tbd-v5`, chained fixups, exports trie, `-reexport_*`, universal linking | `arm64`: Apple `ld64-609` (`libtapi.dylib`, `libxml2`, leaked `/usr/local/lib/lib{ssl,crypto}.3.dylib`). `amd64`: shell wrapper calling `ld64.lld` (no `libtapi.dylib`). | **Critical divergence:** two completely different linkers across arches; `ld64-609` predates `tbd-v5` & modern chained-fixup edge cases. |
| **Binary Tools (`cctools` / `macho-tools`)** | `ar`, `ranlib`, `nm`, `otool`, `lipo`, `install_name_tool`, `strip`, `dsymutil`, `codesign`, `tapi` | Denim `tools/clt/macho-tools/` implements 10 tools (`codesign`, `install_name_tool`, `lipo`, `otool`, `ar`, `ranlib`, `nm`, `size`, `strings`, `strip`). `llvm/Makefile` builds `dsymutil` + `libtapi.dylib` (no `tapi` CLI). | `amd64` sysroot is **missing** `install_name_tool`, `lipo`, `otool`. Denim `codesign` cannot sign fat binaries or embed `--entitlements`; `install_name_tool` does not refresh `LC_CODE_SIGNATURE`. |
| **Build Tool (`make`)** | BSD/POSIX `make` + `ninja` / `xcodebuild` | `Developer/Default.xctoolchain/gmake/` (**GPL-3.0**) staged into `/usr/bin/make` & `CLT/usr/bin/make` (`tools/clt/clt-install.sh:198–206`). `xcbuild` (`BSD-2/3-Clause`) in-tree but not staged. | **License violation (GPL-3.0)** on both arches; must replace with permissive `bmake` (BSD-3-Clause) + `ninja` (Apache-2.0). |
| **Swift 6.x & `SwiftPM`** | `swiftc`, `swift-driver`, `libswift*`, `swift-foundation`, SDK overlays + `.swiftinterface`, `swift build`/`SwiftPM`, `sourcekit-lsp` | `/usr/lib/swift/` has 19 `.dylib`s (core + 11 host-built overlays via `tools/build-swift-overlays.sh:51,148–383`). `../build/swift-src` has Swift 6 sources & build dirs. | **0** `swiftc`, `SwiftPM`, `sourcekit-lsp`, or `.swiftinterface` staged in either guest sysroot. |
| **Debugger (`lldb` + `debugserver`)** | `lldb` + `debugserver` over Mach exception ports, `task_for_pid`, `TASK_DYLD_INFO`, DWARF/dSYM | `llvm/lldb/` is in-tree (`swift-6.0-RELEASE`) but excluded from `LLVM_ENABLE_PROJECTS` (`llvm/Makefile:29–76`). XNU has `task_for_pid` (`vm_unix.c:730–925`), `ptrace` (`mach_process.c:210–272`), `TASK_DYLD_INFO` (`task.c:4737–4766`). | **0** `lldb`/`debugserver` binaries. XNU `task_for_pid` upcalls to `taskgated` (`vm_unix.c:881–905`) and `PT_DENY_ATTACH` kills debuggers (`mach_process.c:133–152,264`) — violates FREEDOM policy. |
| **DTrace & Diagnostics** | `/usr/sbin/dtrace`, `libdtrace`, `ctfconvert`/`ctfmerge`, `sample`, `vmmap`, `leaks`, `heap`, `atos`, `symbols` | XNU `Kernel/xnu/bsd/dev/dtrace/` exists. `dtrace_ctf` in-tree (`APSL-1.1/CDDL-1.0/LGPL-2.0`). `Kernel/Makefile:75,127` sets `DO_CTFMERGE=0`. | `config_dtrace` ON in `RELEASE` for `x86_64` (`MASTER.x86_64:47`), **OFF** in `RELEASE` for `arm64` (`MASTER.arm64.qemu_virt:55–58`). Zero userland `dtrace`/`sample`/`vmmap`/`atos`. |
| **Homebrew & Third-Party Ecosystem** | `/opt/homebrew` (`arm64`) / `/usr/local` (`amd64`), native `git`/`curl`/`ruby`, bottles + `--build-from-source` | `HB-brew-gate.sh` passes 6 bottles on `arm64` with `/tmp/hb-git-stage` shim, `chmod 555 brew`, `--force-bottle`. `BSD/usr.bin/sw_vers/sw_vers.c:1–150` reads `SystemVersion.plist`. | **No `amd64` Homebrew**, `/usr/bin/git` is a broken `/tmp` shim, no source-build gate, no native `ruby`/`python3`/`cmake`/`pkg-config`/`meson`. |

---

## 2. Apple/macOS Technical Mechanisms (First-Principles)

### 2.1 Command Line Tools (`CLT`) & SDK Layout Anatomy

On macOS, build systems (`cmake`, `meson`, `autoconf`, `SwiftPM`, `cargo`, `Homebrew`) never hardcode `/usr/include` or `/usr/lib` directly. Instead, they resolve the active developer directory and SDK through a strict 4-layer contract:

1. **Developer Directory Selection (`xcode-select`):**
   - `xcode-select -p` resolves in precedence order: `DEVELOPER_DIR` environment variable → `/var/db/xcode_select_link` symlink → `/Library/Developer/CommandLineTools` fallback.
   - `xcode-select --version` prints `xcode-select version <N>.` (Homebrew checks exit code 0 and non-empty `-p` path).
2. **Tool & SDK Resolution (`xcrun` + `/usr/bin/*` Shims):**
   - `/usr/bin/{clang,clang++,cc,c++,ld,ar,ranlib,nm,strip,otool,lipo,install_name_tool,dsymutil,codesign,swift,swiftc,lldb,git,make,xcodebuild}` on macOS are **hard-linked copies of a single tiny native binary** (`xcrun` shim / `ToolProxy`), NOT shell scripts. It inspects `argv[0]`, resolves `DEVELOPER_DIR` (or `TOOLCHAINS`), consults a per-UID binary/JSON cache (`xcrun_db`), injects `SDKROOT` if unset, and `execve()`s the target tool directly with zero shell fork/exec overhead and intact `argv[0]` / signal / PTY semantics.
   - `xcrun --show-sdk-path`, `--show-sdk-version`, `--show-sdk-build-version`, and `--show-sdk-platform-version` read `SDKSettings.json` from `<DEVELOPER_DIR>/SDKs/MacOSX.sdk/SDKSettings.json`.
3. **SDK Directory & `SDKSettings.json` Contract:**
   - Canonical layout under `/Library/Developer/CommandLineTools/SDKs/`:
     - `EdenOS.sdk/` (real directory)
     - `MacOSX.sdk -> EdenOS.sdk`
     - `MacOSX26.sdk -> EdenOS.sdk` and `MacOSX26.3.sdk -> EdenOS.sdk` (matching `SystemVersion.plist` major and major.minor — Homebrew, CMake, and Rust `cc-rs` probe both `MacOSX.sdk` and `MacOSX<Major>.sdk`).
   - `SDKSettings.json` MUST contain: `CanonicalName: "macosx"`, `Version` (e.g., `"26.3.1"`), `ProductBuildVersion` (required by `xcrun --show-sdk-build-version`), `MinimalDisplayName`, `MaximumDeploymentTarget`, `DefaultDeploymentTarget` (`"14.0"` or `"11.0"`), `SupportedTargets.macosx.Archs: ["arm64", "x86_64"]`, `DefaultProperties.CODE_SIGNING_REQUIRED: "NO"`, `ENTITLEMENTS_REQUIRED: "NO"` (FREEDOM policy).
4. **`.tbd` v4/v5 Stubs, Clang Module Maps & Swift Interfaces:**
   - **`.tbd` (Text-Based Stubs):** YAML (v1–v4) or JSON (v5, introduced in Xcode 15 / `tapi-1500+`) files describing exported symbols, `install-name`, `current-version`, `compatibility-version`, `reexported-libraries`, `swift-abi-version`, and `targets: [x86_64-macos, arm64-macos]`. Both `lld-macho` (LLVM 17+) and Apple `ld64` consume `tbd-v4`; `tbd-v5` (JSON) is parsed natively by LLVM 18+/19+ `llvm::MachO::TextAPI` and `tapi-1600.0.11.8` (already in-tree!). Generating **universal dual-arch `tbd-v4` (with optional `tbd-v5`)** using in-tree `llvm-tapi` eliminates host macOS coupling.
   - **Clang `module.modulemap` & `Darwin.modulemap`:** Swift (`import Darwin`, `import Foundation`, `import AppKit`) and Clang `-fmodules` require:
     - `SDK/usr/include/module.modulemap` defining `module Darwin [system] [extern_c]` (with submodules `Darwin.C`, `Darwin.POSIX`, `Darwin.Mach`, `Darwin.sys`, `Darwin.os`) plus `module _Builtin_stddef_max_align_t`, `module Dispatch`, `module ObjectiveC`, `module XPC`.
     - Per-framework `<Framework>.framework/Modules/module.modulemap` declaring `framework module <Name> [system] { umbrella header "<Name>.h" export * module * { export * } }`.
   - **Swift `.swiftinterface`:** Textual module interfaces under `<Framework>.framework/Modules/<Name>.swiftmodule/{arm64-apple-macos.swiftinterface, x86_64-apple-macos.swiftinterface}` (and `usr/lib/swift/*.swiftmodule/`). Compiled with `-enable-library-evolution -emit-module-interface-path`, they allow any Swift 6.x compiler to import EdenOS frameworks without ABI fragility.

### 2.2 Mach-O Linking, Binary Compatibility & Universal Fat Binaries

- **`lld-macho` (`ld64.lld`) vs. Apple `ld64-609`:**
  - In-tree `cctools/ld64` is tag `609` (2020, macOS 11 era) — it predates `tbd-v5`, modern `LC_DYLD_CHAINED_FIXUPS` edge cases, Swift 6 concurrency metadata sections, and `ld-prime` optimizations, and currently links `libxml2` + leaked Homebrew `libssl`/`libcrypto` on `arm64`.
  - In-tree `llvm/lld` (`swift-6.0-RELEASE`, LLVM 17+) provides `ld64.lld`, which is `Apache-2.0 WITH LLVM-exception`, natively parses `tbd-v4` (and `tbd-v5` via `TextAPI`), emits `LC_BUILD_VERSION`, `LC_DYLD_CHAINED_FIXUPS`, `LC_DYLD_EXPORTS_TRIE`, supports `@rpath`/`@loader_path`/`@executable_path`, weak linking (`-weak_framework`, `-weak_library`, `N_WEAK_REF`/`N_WEAK_DEF`), `-reexport_framework`/`-reexport_library`, `-dead_strip`, `-headerpad_max_install_names` (critical for Homebrew bottle relocation!), and compiles identically for both `arm64` and `amd64` with zero OpenSSL/libxml2 dependencies.
  - **Recommendation:** Standardize **both** `arm64` and `amd64` on `ld64.lld` as the primary `/Library/Developer/CommandLineTools/usr/bin/ld` (with `ld64-609` retired from the guest CLT or kept only as an opt-in fallback during migration).
- **Critical Mach-O Load Commands & Relocation Mechanics:**
  - `LC_BUILD_VERSION`: Encodes `platform = PLATFORM_MACOS (1)`, `minos` (e.g., `11.0.0` or `14.0.0`), `sdk` (e.g., `26.3.1`), and `LD` tool version. `dyld` and Swift runtime inspect `LC_BUILD_VERSION` to select ABI behaviors.
  - `LC_DYLD_CHAINED_FIXUPS` + `LC_DYLD_EXPORTS_TRIE`: Replaces legacy `LC_DYLD_INFO_ONLY` (opcode rebase/bind streams) on `arm64` (mandatory on Apple Silicon ABI) and modern `x86_64` (macOS 12+). Chained fixups encode rebase/bind pointers inline inside `__DATA`/`__DATA_CONST` pages, cutting dirty memory and launch time.
  - **`install_name_tool` + `codesign --sign -` Contract:** Homebrew bottles are built with placeholder install names (`@@HOMEBREW_PREFIX@@/...`) and `-headerpad_max_install_names`. When pouring a bottle, Homebrew runs `install_name_tool -id` / `-change` / `-add_rpath` and then **re-signs ad-hoc** with `codesign --force --sign - <binary>` (mandatory on macOS `arm64` where modified load commands invalidate the `LC_CODE_SIGNATURE` page hashes). Under EdenOS FREEDOM policy, XNU never kills binaries for invalid/missing signatures (`kern_cs.c:223–266`), **but** tools (`brew`, `swift`, `cargo`, `cmake`) still invoke `codesign -s -`, `codesign --verify`, and `install_name_tool` and expect exit code 0 and valid Mach-O `LC_CODE_SIGNATURE` structures (including on fat/universal binaries and with `--entitlements`).
  - **Universal Fat Binaries (`lipo`):** `FAT_MAGIC` (`0xcafebabe`) / `FAT_MAGIC_64` (`0xcafebabf`) header indexing `CPU_TYPE_ARM64` + `CPU_TYPE_X86_64` slices aligned to page size (`16384` bytes on `arm64`, `4096` on `x86_64`). `clang -arch arm64 -arch x86_64` invokes `lipo -create` automatically when multiple `-arch` flags are passed.

### 2.3 Swift 6.x Self-Hosted Toolchain, Overlays & `SwiftPM`

As established in `Docs/research/swiftui-combine-attributegraph-architecture.md`, EdenOS already has Swift 6 runtime binaries (`libswiftCore`, `libswift_Concurrency`, `libswift_StringProcessing`, `libswiftDarwin`, etc.) and 11 overlays in `/usr/lib/swift/`. Taking this from runtime-only to a **self-hosted Swift 6.x developer toolchain** requires four coordinated components:

1. **Compiler & Driver (`swift-frontend` + `swift-driver`):**
   - `swiftc` is a symlink to `swift-driver` (itself written in Swift, or `swift-frontend` in bootstrap mode), which parses `SDKSettings.json`, locates `Darwin.modulemap` and `<Framework>.swiftmodule/*.swiftinterface`, spawns `swift-frontend` jobs, and links via `clang` → `ld64.lld`.
   - Must be cross-compiled from `../build/swift-src` for both `arm64-apple-macosx` and `x86_64-apple-macosx` targets against `EdenOS.sdk` (using the in-tree `swift-6.0-RELEASE` LLVM/Clang).
2. **Core Libraries & `swift-foundation`:**
   - `libswiftCore.dylib`, `libswift_Concurrency.dylib` (using libdispatch cooperative executor), `libswift_StringProcessing.dylib`, `libswiftSynchronization.dylib`, and Apple's pure-Swift `swift-foundation` (`FoundationEssentials` + `FoundationInternationalization` + ObjC bridge in `Foundation.framework` overlay).
3. **Self-Hosted SDK Overlays & `.swiftinterface`:**
   - Replace host-coupled `tools/build-swift-overlays.sh` with a dual-arch build against `EdenOS.sdk` that emits both `/usr/lib/swift/libswift<Name>.dylib` and `EdenOS.sdk/System/Library/Frameworks/<Name>.framework/Modules/<Name>.swiftmodule/<arch>-apple-macos.swiftinterface` with `-enable-library-evolution`.
4. **`SwiftPM` (`swift package` / `swift build` / `swift test`) & `sourcekit-lsp`:**
   - `SwiftPM` compiles `Package.swift` manifests dynamically against `libPackageDescription.dylib`, resolves dependencies via `git`/`libcurl`, executes the build DAG via **`llbuild`** (`libllbuild.dylib`, Apache-2.0), and supports binary `.xcframework` slices (`Info.plist` mapping `macos-arm64_x86_64` / `macos-arm64` / `macos-x86_64` to `.framework` or `.a` + headers).
   - `sourcekit-lsp` (`Apache-2.0`) links `sourcekitd.framework` (built alongside `swift-frontend`) + `clangd` (built from in-tree `llvm/clang-tools-extra`) to provide full IDE completion, jump-to-definition, and diagnostics for Swift, C, C++, and ObjC.

### 2.4 Debugging (`lldb` + `debugserver`), DTrace & Diagnostics on XNU

1. **`lldb` + `debugserver` Architecture on XNU:**
   - On Darwin/XNU, `lldb` does **not** use Linux `lldb-server`; it spawns **`debugserver`** (located in `Developer/Default.xctoolchain/llvm/lldb/tools/darwin-debug` and `tools/debugserver/` — already in-tree!) over a local TCP/UNIX GDB Remote Serial Protocol (RSP) channel.
   - `debugserver` attaches via `task_for_pid()` (`Kernel/xnu/bsd/vm/vm_unix.c:730–925`) or spawns with `posix_spawnattr_setflags(POSIX_SPAWN_START_SUSPENDED)` + `ptrace(PT_ATTACHEXC)` (`Kernel/xnu/bsd/kern/mach_process.c:210–272`), installs a Mach exception port (`task_set_exception_ports` for `EXC_BREAKPOINT`, `EXC_BAD_ACCESS`, `EXC_SOFTWARE`), reads/writes target memory via `mach_vm_read_overwrite` / `mach_vm_write` / `mach_vm_protect`, reads/writes registers via `thread_get_state` / `thread_set_state` (`ARM_THREAD_STATE64` / `x86_THREAD_STATE64`), and discovers loaded images by querying `task_info(TASK_DYLD_INFO)` (`Kernel/xnu/osfmk/kern/task.c:4737–4766`) to read `dyld_all_image_infos`.
   - **Symbolication (`dsymutil` + DWARF):** On macOS, `ld` does not link DWARF into the final executable; it writes `N_OSO` stab entries pointing to `.o` files (for local `lldb` debugging) or `dsymutil` links DWARF into a `.dSYM` bundle (`Contents/Resources/DWARF/<binary>`).
   - **FREEDOM Policy Kernel Fixes Required:**
     - In `Kernel/xnu/bsd/vm/vm_unix.c:871–905`, allow `task_for_pid()` for same-UID (and root) processes without failing on missing/dead `taskgated` (`tfpport == IPC_PORT_DEAD`) or `com.apple.security.get-task-allow` entitlements.
     - In `Kernel/xnu/bsd/kern/mach_process.c:133–152,264`, make `PT_DENY_ATTACH` a benign no-op (return 0 without setting `P_LNOATTACH` or sending `SIGSEGV`) under FREEDOM policy so no binary can block `lldb` or `dtrace`.
2. **DTrace & Kernel CTF on `arm64` + `amd64`:**
   - XNU already contains the complete DTrace kernel subsystem (`Kernel/xnu/bsd/dev/dtrace/{dtrace,fasttrap,fbt,lockstat,profile_prvd,sdt,systrace}.c`), exposing `/dev/dtrace` and `/dev/dtracehelper`.
   - **Dual-Arch Fix:** `Kernel/xnu/config/MASTER.arm64.qemu_virt:55–58` must move `config_dtrace` into `PERF_DBG_BASE` (matching `MASTER.x86_64:47`) so DTrace is active in `RELEASE` kernels on both architectures.
   - **Userland `libdtrace` + `/usr/sbin/dtrace`:** Port Apple OSS `dtrace` (`APSL-2.0` / `CDDL-1.0` — see License Matrix in §3 for exact posture; avoid LGPL `libdwarf` by using LLVM `libObject`/DWARF or FreeBSD BSD-2-Clause `elftoolchain` for CTF). Enable `DO_CTFMERGE=1` in `Kernel/Makefile` once `ctfconvert`/`ctfmerge` are clean and permissive.
3. **Lightweight Mach Diagnostics (`sample`, `vmmap`, `leaks`, `heap`, `atos`, `symbols`):**
   - Unlike DTrace, Apple's `sample`, `vmmap`, `leaks`, `heap`, and `atos` are **closed-source** (built on private `Symbolication.framework` / `CoreSymbolication.framework`).
   - On EdenOS, they can be implemented cleanly and permissively using XNU's public Mach APIs + LLVM's `llvm-symbolizer` / `libLLVMDebugInfoDWARF`:
     - `vmmap`: `task_for_pid()` + `mach_vm_region_recurse()` + `proc_regionfilename()` (`libproc`).
     - `sample`: `task_for_pid()` + periodic `task_threads()` / `thread_suspend()` / `thread_get_state()` + frame-pointer unwind (`FP`/`LR` on `arm64`, `RBP`/`RIP` on `amd64`) + `TASK_DYLD_INFO` + DWARF symbolication.
     - `atos`: Thin native CLI over `llvm-symbolizer` / `libLLVMDebugInfoDWARF` + `libLLVMObject` supporting `-o <bin>`, `-arch`, `-l <load_addr>`, `-s <slide>`.
     - `heap` / `leaks`: `malloc_get_all_zones()` + zone enumerator callbacks via `task_for_pid()` + `mach_vm_read` (compatible with Apple `libmalloc` zone introspection).

### 2.5 Homebrew & Third-Party Package Ecosystem Contract

Homebrew (`brew`) performs a deterministic sequence of OS and toolchain probes on Darwin (`Library/Homebrew/os/mac.rb`, `extend/os/mac/development_tools.rb`, `os/mac/sdk.rb`, `utils/macho.rb`):

1. **OS & Arch Detection:**
   - `uname -s` (`Darwin`), `uname -m` (`arm64` or `x86_64`), `uname -r` (Darwin kernel major, e.g., `25.x`).
   - `/usr/bin/sw_vers -productVersion` (`26.3.1` from `/System/Library/CoreServices/SystemVersion.plist`, verified in `BSD/usr.bin/sw_vers/sw_vers.c:1–150`).
   - `sysctl -n hw.optional.arm64` (`1` on `arm64`), `sysctl -n hw.ncpu`, `sysctl -n machdep.cpu.brand_string` (`amd64`), `sysctl -n hw.memsize`.
   - **Prefix Contract:** `/opt/homebrew` on `arm64`, `/usr/local` on `amd64` (Homebrew enforces this split natively; both prefixes must be writable by the developer user without `sudo` and pre-populated with `/opt/homebrew` on `arm64` and `/usr/local/{bin,Cellar,Homebrew,etc,include,lib,opt,sbin,share,var}` on `amd64`).
2. **CLT & SDK Detection:**
   - `xcode-select -p` → `/Library/Developer/CommandLineTools`.
   - `xcrun --show-sdk-path` and `MacOSX<Major>.sdk` existence.
   - `clang --version` matching `Apple clang version <X.Y.Z> (clang-<N>)` (Homebrew's `DevelopmentTools.clang_build_version` regex parses `(clang-XXXX)` — currently faked via `sed` in `clt-install.sh:113–153`; should be compiled natively into Clang via `-DCLANG_VENDOR="Apple"` + `APPLE_CLANG_VERSION` or clean driver config!).
3. **Runtime Prerequisites:**
   - Native `/usr/bin/git` (built from upstream `git`, **NOT** `/tmp/hb-git-stage` shim), `/usr/bin/curl` (in-tree `libcurl` + OpenSSL 3.5 LTS + `/etc/ssl/cert.pem`, per `Docs/research/networking-bonjour-security-keychain-architecture.md`), `/usr/bin/tar` (`libarchive` `bsdtar`, BSD-2-Clause), `/usr/bin/unzip`, and Homebrew's portable Ruby (`ruby` 3.3/3.4, BSD-2-Clause).
   - `sandbox-exec`: Under FREEDOM policy, `/usr/bin/sandbox-exec` must be a transparent pass-through executor (ignore `-p`/`-f` Seatbelt profile and `execvp` the command directly) so `brew` never fails with sandbox permission errors or requires `chmod 555 /opt/homebrew/bin/brew`.
4. **Bottle Pouring vs. Source Builds (`--build-from-source`):**
   - **Bottle Pouring:** Extracts `.tar.gz` bottle into `Cellar/<pkg>/<ver>`, then Homebrew's `ruby-macho` + `/usr/bin/install_name_tool` rewrites `@@HOMEBREW_PREFIX@@` and `@@HOMEBREW_CELLAR@@` load commands and invokes `/usr/bin/codesign --force --sign -` on `arm64`.
   - **Source Builds & Ecosystems:** `cmake`, `meson`, `ninja`, `pkg-config` (`pkgconf`), `bmake`, `python3`, `cargo`/`rustup`, and `go` all rely on `xcrun --show-sdk-path`, `clang`, `ld`, `ar`, `ranlib`, `lipo`, `install_name_tool`, `dsymutil`, and `MACOSX_DEPLOYMENT_TARGET`. Rust (`cc-rs`) and Go (`cgo`) additionally probe `xcrun --show-sdk-path`, `lipo`, and `codesign --sign -`.

---

## 3. Upstream-First Selection & License Matrix

**Policy Enforcement:** Zero GPL/AGPL components in EdenOS base system or CLT. Reuse all existing in-tree upstreams (`Developer/Default.xctoolchain/`, `Libraries/`, `BSD/`). Explicitly flag every GPL/LGPL/CDDL component found in-tree or upstream.

| Component | Recommended Upstream | Version / Tag | License | In-Tree Status & Reuse | Dual-Arch (`arm64`+`amd64`) Build Notes |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **Compiler, Linker, Binary Utils, `tapi`, `dsymutil`, `clangd`** | `swiftlang/llvm-project` (`clang`, `lld`, `tapi`, `clang-tools-extra`, `compiler-rt`, `libcxx`) | `swift-6.0-RELEASE` (track `swift-6.1+`) | `Apache-2.0 WITH LLVM-Exception` | **Already in-tree** at `Developer/Default.xctoolchain/llvm/`. Reuse directly; enable `lld` (`ld64.lld`) on BOTH arches + build `tapi` CLI. | Cross-compile via CMake with `LLVM_TARGETS_TO_BUILD="AArch64;X86"`, static-link `zstd` (BSD-3) or link only `/usr/lib/libz.1.dylib` so zero `/usr/local/lib` leaks occur. |
| **Debugger (`lldb` + `debugserver`)** | `swiftlang/llvm-project` (`lldb` + `lldb/tools/debugserver`) | `swift-6.0-RELEASE` | `Apache-2.0 WITH LLVM-Exception` | **Already in-tree** at `Developer/Default.xctoolchain/llvm/lldb/`. Enable in `LLVM_ENABLE_PROJECTS`. | Build `lldb` + `debugserver` for both `arm64` and `amd64`; disable `codesign` entitlement requirement in `debugserver` CMake (`LLDB_USE_SYSTEM_DEBUGSERVER=OFF`, `LLDB_CODESIGN_IDENTITY="-"`). |
| **Swift 6.x Compiler, Driver, Stdlib, Concurrency, Foundation** | `swiftlang/swift`, `swift-driver`, `swift-foundation`, `swift-package-manager`, `swift-llbuild`, `sourcekit-lsp` | `swift-6.0.x-RELEASE` (track `6.1`) | `Apache-2.0` | **Partially staged** in `../build/swift-src`. Do NOT vendor duplicate LLVM; link against in-tree `llvm-project`. | Cross-compile `swift-frontend`, `swift-driver`, `swift-build`, `sourcekit-lsp` per arch; emit universal/per-arch `.swiftinterface` into `EdenOS.sdk`. |
| **Mach-O Tools & CLT Selectors** | EdenOS Denim (`tools/clt/{xcrun,xcode-select,macho-tools}`) | In-tree | `MIT` / EdenOS | **Already in-tree**. Genuine Denim logic (not thin wrappers). | Fix `amd64` staging parity (`install_name_tool`, `lipo`, `otool`); add fat signing + `--entitlements` to `codesign`, auto-resign to `install_name_tool`, native `xcrun` argv0 dispatcher for `/usr/bin/*`. |
| **`xcodebuild` / `xcbuild`** | `darlinghq/xcbuild` | In-tree | `BSD-2-Clause` / `BSD-3-Clause` | **Already in-tree** at `Developer/Default.xctoolchain/xcbuild/`. | Build & stage `xcodebuild` + `xcbuild` into `CLT/usr/bin/` on both arches. |
| **Make Replacement (REPLACES GPL-3.0 `gmake`!)** | NetBSD **`bmake`** + **`ninja`** | `bmake-20241111`, `ninja 1.12.1` | `BSD-3-Clause` (`bmake`), `Apache-2.0` (`ninja`) | **New small vendor** (replaces GPL-3.0 `Developer/Default.xctoolchain/gmake/`). | **MANDATORY LICENSE FIX:** Remove `gmake` from `Developer/Default.xctoolchain/` and `clt-install.sh`. Stage `bmake` as `/usr/bin/make` and `ninja` in `CLT/usr/bin/ninja`. Users needing GNU Make for legacy ports can `brew install make` (`gmake`) in user-space. |
| **DTrace Userland & CTF** | Apple OSS `dtrace` + FreeBSD `elftoolchain` (`libelf`/`libdwarf`/`libctf`) | `dtrace-384+`, `elftoolchain` | `APSL-2.0` + `CDDL-1.0` (DTrace), `BSD-2-Clause` (`elftoolchain`) | **FLAGGED:** In-tree `dtrace_ctf` contains `LGPL-2.0` (`libdwarf`) + `CDDL-1.0`. | **License Hygiene:** Replace LGPL `libdwarf` in `dtrace_ctf` with BSD-2-Clause `elftoolchain` or LLVM `libDebugInfoDWARF`. Note: `CDDL-1.0` is file-level weak copyleft (not GPL/AGPL) and standard in XNU/macOS DTrace; isolate userland `libdtrace` in its own dylib. |
| **Diagnostics (`atos`, `vmmap`, `sample`, `leaks`, `heap`)** | EdenOS native tools over `libLLVMDebugInfoDWARF` + XNU Mach/libproc | In-tree | `Apache-2.0` / EdenOS | **New thin native tools** (Apple's are closed-source). | Build identically for `arm64` (`ARM_THREAD_STATE64`) and `amd64` (`x86_THREAD_STATE64`). |
| **`git`, `curl`, `pkgconf`, `bsdtar`, `ruby`, `python3`, `cmake`, `meson`** | `git` (**FLAGGED: GPL-2.0**), `curl` (`MIT`-like), `pkgconf` (`ISC`), `libarchive` (`BSD-2`), `ruby` (`BSD-2`), `cpython` (`PSF-2.0`), `cmake` (`BSD-3`), `meson` (`Apache-2.0`) | Latest stable LTS | Permissive **EXCEPT `git` (`GPL-2.0`)** | `libcurl` + OpenSSL 3.5 LTS already in-tree (`networking-bonjour-security-keychain-architecture.md`). | **CRITICAL `git` LICENSE NOTE:** Upstream `git` is `GPL-2.0`. **Do NOT vendor `git` into EdenOS base git tree.** Instead: (a) ship permissive **`libgit2`** (`GPL-2.0-with-linking-exception`? No — check: `libgit2` has linking exception, or better, **`got` (Game of Trees, ISC)** / **`gitoxide` (`gix`, MIT/Apache-2.0)**) OR bootstrap `git` as a **user-installed Homebrew bottle** (`brew install git`) while using `curl` + `bsdtar` to download Homebrew's tarball during `brew` bootstrap (Homebrew's official installer already supports tarball bootstrap without preinstalled `git`, or `gitoxide` for read-only clone). |

**Explicitly Rejected GPL/AGPL Components (DO NOT VENDOR):**
- `Developer/Default.xctoolchain/gmake` (**GPL-3.0**) → **Remove from tree**; replace with `bmake` (`BSD-3-Clause`) + `ninja` (`Apache-2.0`).
- `gdb`, GNU `binutils`, `gcc` (**GPL-3.0**) → Never vendor; covered by `lldb` + `llvm` + `lld-macho` + Denim `macho-tools`.
- `pkg-config` (freedesktop, **GPL-2.0**) → Use **`pkgconf`** (`ISC` license, drop-in CLI-compatible replacement used by FreeBSD/Alpine/Homebrew).
- `dtrace_ctf` LGPL `libdwarf` (**LGPL-2.0**) → Replace with BSD-2-Clause `elftoolchain` or LLVM `libDebugInfoDWARF`.
- Upstream `git` (**GPL-2.0**) → Do not vendor into base OS; bootstrap Homebrew via HTTPS tarball (`curl` + `bsdtar`) and let users `brew install git` (or provide an ISC/MIT/Apache-2.0 `git`-compatible bootstrapper like `gitoxide` if clone-only is needed in CLT).

---

## 4. Target Architecture & Integration Design

### 4.1 Unified Dual-Arch CLT & SDK Filesystem Layout

Both `../build/sysroot-arm64` and `../build/sysroot-amd64` MUST expose an identical directory contract:

```text
/Library/Developer/CommandLineTools/
├── usr/
│   ├── bin/
│   │   ├── clang, clang++, cc, c++          # Native clang driver (NO shell wrapper; Clang config file for default sysroot/target)
│   │   ├── ld -> ld64.lld                   # Unified lld-macho on BOTH arm64 and amd64
│   │   ├── swift, swiftc, swift-driver      # Swift 6.x compiler + driver
│   │   ├── swift-package, swift-build, swift-test, sourcekit-lsp
│   │   ├── lldb, lldb-dap                   # From in-tree llvm/lldb
│   │   ├── dsymutil, tapi, clangd           # From in-tree llvm
│   │   ├── ar, ranlib, nm, otool, lipo, install_name_tool, strip, size, strings, codesign  # Denim macho-tools (native on BOTH arches)
│   │   ├── make -> bmake, ninja, pkg-config -> pkgconf, xcodebuild -> xcbuild
│   │   └── atos, sample, vmmap, leaks, heap # Mach + LLVM DWARF diagnostics
│   ├── lib/
│   │   ├── clang/17/include/                # Compiler builtins
│   │   ├── swift/macosx/                    # Swift compiler resource dir + libPackageDescription + libllbuild
│   │   ├── libtapi.dylib, liblldb.dylib, libLTO.dylib
│   └── share/
│       └── lldb/debugserver                 # debugserver helper spawned by lldb
└── SDKs/
    ├── EdenOS.sdk/
    │   ├── SDKSettings.json                 # CanonicalName=macosx, Version=26.3.1, ProductBuildVersion=..., CODE_SIGNING_REQUIRED=NO
    │   ├── System/Library/Frameworks/<F>.framework/
    │   │   ├── <F>.tbd                      # tbd-v4/v5 generated by in-tree tapi (dual-arch targets)
    │   │   ├── Headers/
    │   │   └── Modules/
    │   │       ├── module.modulemap
    │   │       └── <F>.swiftmodule/{arm64,x86_64}-apple-macos.swiftinterface
    │   └── usr/
    │       ├── include/
    │       │   ├── module.modulemap         # Darwin.modulemap (Darwin, POSIX, Mach, ObjectiveC, Dispatch, XPC)
    │       │   └── ...
    │       └── lib/
    │           ├── libSystem.tbd, libc++.tbd, libobjc.tbd, libz.tbd, ...
    │           └── swift/*.swiftmodule/{arm64,x86_64}-apple-macos.swiftinterface
    ├── MacOSX.sdk -> EdenOS.sdk
    ├── MacOSX26.sdk -> EdenOS.sdk
    └── MacOSX26.3.sdk -> EdenOS.sdk

/usr/bin/
├── xcode-select                             # Denim native binary
├── xcrun                                    # Denim native binary (also argv[0] dispatcher!)
├── clang, clang++, cc, c++, ld, ar, ranlib, nm, otool, lipo, install_name_tool, strip, dsymutil, codesign, swift, swiftc, lldb, make, xcodebuild  # Hardlinks to /usr/bin/xcrun (zero shell tool-proxy.sh!)
├── sw_vers                                  # Reads /System/Library/CoreServices/SystemVersion.plist
└── sandbox-exec                             # FREEDOM pass-through binary (execvp target)

/usr/sbin/dtrace                             # Userland DTrace CLI (links /usr/lib/libdtrace.dylib)
/opt/homebrew/                               # arm64 Homebrew prefix (user-writable)
/usr/local/                                  # amd64 Homebrew prefix (user-writable)
```

### 4.2 Denim vs. C/C++/Swift Ownership Boundaries

- **Build / Packaging / Verification Glue (POSIX Shell / Python):** `tools/clt/clt-install.sh`, `tools/clt/gen-guest-sdk.py`, `tools/build-swift-overlays.sh`, `tools/package-toolchain.sh`, and `tools/tests/HB-P8-DEV-*.sh` stay in shell/Python.
- **Denim Native Binaries (Genuine Internal Logic — Zero Thin Wrappers):**
  - `tools/clt/xcode-select/src/main.den`: Manages `/var/db/xcode_select_link`, versioned CLT installs, plist/JSON validation.
  - `tools/clt/xcrun/src/main.den`: Implements full `DEVELOPER_DIR`/`TOOLCHAINS`/`SDKROOT` resolution, `SDKSettings.json` parsing (`--show-sdk-path`, `--show-sdk-version`, `--show-sdk-build-version`, `--show-sdk-platform-version`), `xcrun_db` caching, **AND** `argv[0]` multi-call dispatch so `/usr/bin/clang`, `/usr/bin/ld`, etc. are hardlinks to `/usr/bin/xcrun` (eliminating `tool-proxy.sh` entirely). Bump reported version string to `xcrun version 70.` for Homebrew/CMake compatibility.
  - `tools/clt/macho-tools/`: Upgrade `codesign` (support fat/universal signing + `--entitlements` embedding into `CSSLOT_ENTITLEMENTS` + `-o`/`--options` parsing) and `install_name_tool` (auto-invalidate & ad-hoc re-sign `LC_CODE_SIGNATURE` after mutating load commands; validate `LC_DYLD_CHAINED_FIXUPS` offsets).
- **C/C++ / Swift Upstreams:** `clang`, `ld64.lld`, `tapi`, `dsymutil`, `lldb`, `debugserver`, `clangd`, `swift-frontend`, `swift-driver`, `SwiftPM`, `sourcekit-lsp`, `bmake`, `ninja`, `pkgconf`, `xcbuild`, `libdtrace`.

### 4.3 Exact Subsystem Fixes Required

1. **Eliminate `clang` Shell Wrapper & `/usr/local/lib` Leaks:**
   - Replace `tools/clt/clt-install.sh:113–153` shell wrapper with Clang's built-in **configuration file mechanism** (`clang.cfg` beside `clang-17` passing `--sysroot=/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk` and default `-mmacosx-version-min=14.0`, which user flags override cleanly) and set `-DCLANG_VENDOR="Apple"` in `Developer/Default.xctoolchain/llvm/Makefile` so `clang --version` natively emits `(clang-1700.0.0)` without `sed`.
   - Fix `LLVM` CMake flags (`-DLLVM_ENABLE_ZSTD=OFF` or static `libzstd.a`, `-DLLVM_ENABLE_LIBXML2=OFF` for `ld64.lld`) so **zero** CLT binaries link `/usr/local/lib/*` or `/opt/homebrew/*` on either arch.
2. **Self-Hosted SDK Generation (`gen-guest-sdk.py` & `Developer/EdenOS.sdk`):**
   - Update `Developer/EdenOS.sdk/SDKSettings.json` to match `26.3.1`, dual-arch `["arm64", "x86_64"]`, `CODE_SIGNING_REQUIRED: "NO"`, `ENTITLEMENTS_REQUIRED: "NO"`, and `ProductBuildVersion`.
   - Update `tools/clt/gen-guest-sdk.py` to invoke in-tree `tapi stubify` (never host macOS `xcrun tapi`), generate `usr/include/module.modulemap` (`Darwin.modulemap`), create versioned symlinks (`MacOSX26.sdk`, `MacOSX26.3.sdk`), and stage `.swiftinterface`/`.swiftmodule` files.
3. **XNU FREEDOM Policy & Dual-Arch DTrace Fixes:**
   - `Kernel/xnu/bsd/vm/vm_unix.c:871–905`: Under `#if EDENOS_FREEDOM` (default on), bypass `taskgated` upcall and `mac_proc_check_get_task` when caller UID matches target UID or caller is root (`euid == 0`), returning the task port directly.
   - `Kernel/xnu/bsd/kern/mach_process.c:133–152`: Under `#if EDENOS_FREEDOM`, `PT_DENY_ATTACH` returns `0` immediately without setting `P_LNOATTACH` or signaling `SIGSEGV`.
   - `Kernel/xnu/config/MASTER.arm64.qemu_virt:55–58`: Move `config_dtrace` to `PERF_DBG_BASE` (matching `MASTER.x86_64:47`) for dual-arch `RELEASE` DTrace parity.

---

## 5. Proposed Phase 8 Work Packages (`P8-DEV-1`..`P8-DEV-4`)

### Dependency DAG

```text
  P8-DEV-1 (Unified CLT, lld-macho, SDK, Darwin.modulemap, bmake/pkgconf, Denim macho-tools)
      │
      ├──────────────────────────────┬──────────────────────────────┐
      ▼                              ▼                              ▼
  P8-DEV-2                       P8-DEV-3                       P8-DEV-4
  (Swift 6.x Self-Hosted,        (XNU FREEDOM Debug/DTrace,     (Dual-Arch Homebrew,
   .swiftinterface, SwiftPM,      lldb + debugserver,            Bottle + Source Builds,
   sourcekit-lsp)                 libdtrace, atos/vmmap/sample)  cmake/meson/python3/rust/go)
```

`P8-DEV-2`, `P8-DEV-3`, and `P8-DEV-4` have **strictly disjoint file ownership** and can execute in parallel once `P8-DEV-1` lands.

### Package Breakdown & Disjoint File Ownership

| Package | Disjoint File Ownership | Concrete Deliverables | Acceptance Criteria & Dual-Arch Verification Gate |
| :--- | :--- | :--- | :--- |
| **`P8-DEV-1`: Unified Dual-Arch CLT, `lld-macho`, SDK & License Cleanup** | `Developer/Default.xctoolchain/{llvm/Makefile,gmake/**,bmake/**,ninja/**,pkgconf/**,xcbuild/**}`, `Developer/EdenOS.sdk/**`, `tools/clt/**`, `tools/tests/HB-P8-DEV-1-clt-sdk-gate.sh` | 1. Remove GPL-3.0 `gmake`; integrate `bmake` (`BSD-3`), `ninja` (`Apache-2.0`), `pkgconf` (`ISC`), `xcbuild` (`BSD-2/3`).<br>2. Unify `ld -> ld64.lld` + build `tapi` CLI on BOTH `arm64` and `amd64`; remove `/usr/local/lib` dylib leaks and `clang` shell wrapper (`clang.cfg` + `CLANG_VENDOR`).<br>3. Upgrade Denim `xcrun` (`argv[0]` dispatcher replacing `tool-proxy.sh`, `VERSION=70`), `codesign` (fat + `--entitlements`), `install_name_tool` (auto ad-hoc re-sign), and stage all 10 `macho-tools` on `amd64` too.<br>4. Fix `EdenOS.sdk/SDKSettings.json` + `gen-guest-sdk.py` (`ProductBuildVersion`, `Darwin.modulemap`, versioned `MacOSX*.sdk`, in-tree `tapi`). | **`HB-P8-DEV-1-clt-sdk-gate.sh` (QEMU `arm64` + `amd64`):**<br>- Zero GPL-3.0 binaries (`make --version` is `bmake`, not GNU Make); zero `/usr/local/lib` or `/opt/homebrew` `otool -L` deps in `CLT/usr/bin/*`.<br>- `xcrun --show-sdk-path`, `--show-sdk-version`, `--show-sdk-build-version` succeed; `MacOSX26.sdk` symlink valid.<br>- Compile C, C++, ObjC, and universal fat (`-arch arm64 -arch x86_64`) binaries using `clang -fmodules` (`@import Darwin; @import Foundation;`), mutate with `install_name_tool -add_rpath`, re-sign with `codesign --force --sign - --entitlements`, verify with `codesign --verify` and `dsymutil`, and execute cleanly on both arches. |
| **`P8-DEV-2`: Self-Hosted Swift 6.x Toolchain, Overlays & `SwiftPM`** | `tools/build-swift-toolchain.sh`, `tools/build-swift-overlays.sh`, `tools/package-toolchain.sh`, `Libraries/SwiftOverlays/**`, `tools/tests/HB-P8-DEV-2-swift-spm-gate.sh` | 1. Cross-compile & stage `swift-frontend`, `swift-driver`, `swiftc`, `swift-package`, `swift-build`, `swift-test`, `libllbuild`, `sourcekit-lsp` into `CLT/usr/bin` & `CLT/usr/lib/swift` for BOTH `arm64` and `amd64`.<br>2. Build `swift-foundation` + all 11 SDK overlays against `EdenOS.sdk` (no host SDK dependency), emitting `.swiftinterface`/`.swiftmodule` into `EdenOS.sdk`.<br>3. Verify `.xcframework` consumption in `SwiftPM`. | **`HB-P8-DEV-2-swift-spm-gate.sh` (QEMU `arm64` + `amd64`):**<br>- `swiftc --version` and `swift package --version` succeed natively inside guest.<br>- Compile & run a standalone Swift 6 `async`/`await` + `Foundation` + `AppKit` program with `swiftc` directly on guest.<br>- `swift package init --type executable && swift build && swift test` (including a multi-target package + `.xcframework` dependency) passes 100% on both `arm64` and `amd64`.<br>- `sourcekit-lsp` initializes and answers `textDocument/hover` over JSON-RPC. |
| **`P8-DEV-3`: XNU FREEDOM Debugging, `lldb`/`debugserver`, DTrace & Diagnostics** | `Kernel/xnu/bsd/vm/vm_unix.c`, `Kernel/xnu/bsd/kern/mach_process.c`, `Kernel/xnu/config/MASTER.arm64.qemu_virt`, `Kernel/Makefile`, `Developer/Default.xctoolchain/dtrace_ctf/**`, `BSD/usr.sbin/dtrace/**`, `BSD/usr.bin/{atos,sample,vmmap,leaks,heap}/**`, `tools/tests/HB-P8-DEV-3-debug-dtrace-gate.sh` | 1. XNU FREEDOM patches: non-root same-UID `task_for_pid()` without `taskgated` failure; `PT_DENY_ATTACH` benign no-op.<br>2. Enable `config_dtrace` in `MASTER.arm64.qemu_virt` `PERF_DBG_BASE` for `arm64` `RELEASE` parity; replace LGPL `libdwarf` in `dtrace_ctf` with BSD-2 `elftoolchain`/LLVM DWARF.<br>3. Enable `lldb` + `debugserver` in `llvm` build and stage on BOTH arches.<br>4. Stage `/usr/sbin/dtrace` + `libdtrace` and Mach+DWARF `atos`/`vmmap`/`sample`/`heap`/`leaks`. | **`HB-P8-DEV-3-debug-dtrace-gate.sh` (QEMU `arm64` + `amd64`):**<br>- `lldb -b -o "b main" -o "run" -o "bt" -o "c" ./test_bin` hits breakpoint, prints symbolized backtrace with line numbers, and exits 0 **as a non-root user** (including on a binary that calls `ptrace(PT_DENY_ATTACH, 0, 0, 0)`).<br>- `dtrace -n 'syscall::write:entry { @[execname] = count(); } tick-1s { exit(0); }'` runs cleanly on BOTH `arm64` and `amd64` `RELEASE` kernels.<br>- `vmmap $$`, `sample $$ 1`, and `atos -o ./test_bin -l <addr> <pc>` return valid regions, frames, and file:line symbols on both arches. |
| **`P8-DEV-4`: Dual-Arch Homebrew & Third-Party Source-Build Ecosystem** | `BSD/usr.bin/sandbox-exec/**`, `BSD/usr.bin/sw_vers/**`, `tools/clt/bootstrap-homebrew.sh`, `tools/tests/HB-P8-DEV-4-homebrew-ecosystem-gate.sh` | 1. Add FREEDOM pass-through `/usr/bin/sandbox-exec` (eliminating `chmod 555 brew`).<br>2. Remove broken `/tmp/hb-git-stage` `/usr/bin/git` shim; support clean HTTPS tarball bootstrap (`curl` + `bsdtar` + `/etc/ssl/cert.pem`) and `brew install git`.<br>3. Provision `/opt/homebrew` (`arm64`) and `/usr/local` (`amd64`) with portable Ruby and verified `sw_vers`/`sysctl`/`xcrun` probes.<br>4. Validate bottle pouring (with `install_name_tool` + `codesign` relocation) AND `--build-from-source` (`cmake`, `meson`, `pkg-config`, `python3`, `cargo`, `go`). | **`HB-P8-DEV-4-homebrew-ecosystem-gate.sh` (QEMU `arm64` + `amd64`):**<br>- `brew doctor` passes with 0 fatal errors on BOTH `/opt/homebrew` (`arm64`) and `/usr/local` (`amd64`).<br>- Bottle pour test: `brew install jq ripgrep git` succeeds without `--force-bottle` hacks or `/tmp` shims, and `otool -L` confirms relocated `@rpath`/prefix paths.<br>- Source-build test: `brew install --build-from-source` of a C/CMake package (e.g., `lz4` or `cjson`) compiles, links, relocates, ad-hoc signs, and runs cleanly on both `arm64` and `amd64`. |
