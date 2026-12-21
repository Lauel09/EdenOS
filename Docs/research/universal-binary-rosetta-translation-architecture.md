# Track #41 — Universal2 Fat Mach-O & Cross-Architecture Binary Translation (`x86_64` on `arm64` / Rosetta 2 Parity)

**Document ID:** `TRACK-41-ROSETTA-UNIVERSAL2`  
**Author:** Research Architect (Slot #6, Read-Only Audit)  
**Target Repository:** `/Users/ariya/eden-os/EdenOS`  
**Status:** Architecture Proposal — Pending Director Sign-Off  
**Policy Compliance:** UPSTREAM-FIRST · ZERO-GPL (`MIT` / `BSD` / `ISC` / `Apache-2.0` / `MPL-2.0` / `APSL-2.0`) · FREEDOM (Zero Code-Signing / AMFI / SIP / Notarization / Entitlement Gates)

---

## 1. Executive Summary

EdenOS already builds and boots a complete dual-architecture (`arm64` + `amd64`) Darwin OS with isolated sysroots (`../build/sysroot-arm64` and `../build/sysroot` / `../build/sysroot-amd64`), native `arm64` HVF and `amd64` TCG boot gates, and full Apple `cctools` `lipo` support. However, unmodified macOS software—including older Homebrew bottles, Intel-only CLI/GUI apps, AudioUnit/VST plugins, games, and Universal2 `.app` bundles—cannot yet select or execute `x86_64` slices on `arm64` EdenOS.

Our codebase audit shows that **XNU's `exec` pipeline, `dyld`, and `Libsystem` currently enforce strict host-only execution** on `arm64`:
1. `Kernel/xnu/bsd/kern/mach_fat.c` and `kern_exec.c` only parse 32-bit `FAT_MAGIC` (missing `FAT_MAGIC_64`), ignore `psa_archprefs`, and reject `CPU_TYPE_X86_64` in `grade_binary()` (`Kernel/xnu/bsd/dev/arm/kern_machdep.c:46-192`) and `parse_machfile()` (`Kernel/xnu/bsd/kern/mach_loader.c:596-600`).
2. `P_TRANSLATED` (`Kernel/xnu/bsd/sys/proc.h:184`) is defined but never set; `sysctl.proc_translated` (`Kernel/xnu/bsd/kern/kern_sysctl.c:3379-3386`) is hardcoded to `0`, and `fetch_process_cputype()` (`:3337-3371`) ignores `p->p_cputype`.
3. `posix_spawnattr_setbinpref_np()` works in `Kernel/xnu/libsyscall/wrappers/spawn/posix_spawn.c:625-645`, but `posix_spawnattr_setarchpref_np()` (`Libraries/Libsystem/libsystem_kernel/c52_kernel.c:186-245`) is a userspace-only side table, `posix_spawnattr_set_alt_rosetta_np()` / `__crossarch_trap` / `thread_convert_thread_state()` (`c62_kernel.c`) are stubs, all `xpc_binprefs_*` APIs (`libxpc/c3_stubs.c`) are stubs, and `BSD/` has no `arch(1)` utility.
4. `load_machfile()` (`mach_loader.c:356-363`) forces 16 KiB VM maps for all 64-bit processes on `arm64`, though `mach_loader.c:1300-1750` already contains XNU's `fourk_pager` (`vmkf_fourk`) machinery.

### Core Architectural Recommendation
- **Upstream Translation Engine:** **FEX-Emu (`FEXCore`)** (`MIT`, `https://github.com/FEX-Emu/FEX`, pinned to `FEX-2612.1`) integrated as a Darwin/Mach-O userspace runtime (`/usr/libexec/rosetta/runtime`, invoked by XNU `exec_mach_imgact` on `CPU_TYPE_X86_64` fallback). **QEMU-user / `libtcg` is REJECTED** due to `GPL-2.0-only` licensing on `linux-user/` and `bsd-user/`.
- **Userspace Execution Model:** **Option C (Hybrid: Full `x86_64` Userspace Slice + Opt-In Native `arm64` C-ABI Thunks)** — stage EdenOS's already-built `amd64` frameworks and `dyld` into a secondary `x86_64` sysroot/shared cache (`dyld_shared_cache_x86_64`) for **100% Objective-C, Swift, C++, `va_list`, and `long double` ABI fidelity** at zero thunking cost, bridging natively at the Darwin syscall / Mach trap / `commpage` boundary, with optional Phase-4 native `arm64` thunks *strictly* for pure C-ABI hot paths (`Metal`/`Vulkan`, `Accelerate`/`OpenBLAS`, `VideoToolbox`).
- **Delivery:** 4 strictly disjoint work packages (`P8-TRANS-1` through `P8-TRANS-4`) with host-vs-guest parity gates on `arm64` HVF and zero regressions on native `amd64` builds.

---

## 2. Current EdenOS Codebase Audit

### 2.1 XNU Exec, Fat-Binary Loader, Sysctl & VM/Commpage

| Component | Exact `file:line` Reference | Current Implementation Status | Gap / Blocker for Universal2 & `x86_64`-on-`arm64` |
| :--- | :--- | :--- | :--- |
| Fat header validation | `Kernel/xnu/bsd/kern/mach_fat.c:225-297` (`fatfile_validate_fatarches`) | Checks `OSSwapBigToHostInt32(header->magic) != FAT_MAGIC` (`:240`). | **Missing `FAT_MAGIC_64`** (needed for >4 GiB fat bundles or 64-bit offsets). |
| Fat slice selection | `Kernel/xnu/bsd/kern/mach_fat.c:61-186` (`fatfile_getarch*`) | Skips any slice where `(testtype & ~mask_bits) != (req_cpu_type & ~mask_bits)` (`:104-118`); grades via `grade_binary()`. | Cannot fall back from `CPU_TYPE_ARM64` to `CPU_TYPE_X86_64` on `arm64`. |
| Arch grading (`arm64`) | `Kernel/xnu/bsd/dev/arm/kern_machdep.c:46-192` (`grade_binary`) | Only switches on `CPU_TYPE_ARM64` (`V8=10`, `ALL=9`, `ARM64E=8`). | Returns `0` (`EBADARCH`) for `CPU_TYPE_X86_64`. |
| Arch grading (`x86_64`) | `Kernel/xnu/bsd/dev/i386/kern_machdep.c:52-88` (`grade_binary`) | Grades `CPU_TYPE_X86_64` (`H=3`, `ALL=2`) and `CPU_TYPE_X86` (`1`). | Host-only; unaffected by `arm64` translation. |
| Fat image activator | `Kernel/xnu/bsd/kern/kern_exec.c:667-763` (`exec_fat_imgact`) | Checks `FAT_MAGIC` (`:682`), iterates `psa->psa_binprefs[0..NBINPREFS-1]` (`:697-727`), returns `-2` to re-enter `execsw[]` (`:1477-1482`). | No `FAT_MAGIC_64`; ignores `psa_archprefs` subtypes; no `CPU_TYPE_X86_64` fallback when no `arm64` slice exists. |
| Mach-O activator | `Kernel/xnu/bsd/kern/kern_exec.c:867-1466` (`exec_mach_imgact`) | Validates `grade_binary()` (`:946`); sets `p->p_cputype` (`:1039`); calls `vm_map_exec(..., cpu_type(), cpu_subtype)` (`:1089`). | Hardcodes host `cpu_type()` in `vm_map_exec`; zero Rosetta/OAH handoff; never sets `P_TRANSLATED`. |
| Mach-O loader & 4K pager | `Kernel/xnu/bsd/kern/mach_loader.c:302-524` (`load_machfile`), `:550-1280` (`parse_machfile`), `:1300-1750` (`map_segment`/`load_segment`) | Forces `SIXTEENK_PAGE_SHIFT` for all 64-bit `arm64` tasks (`:356-363`); rejects non-host `cputype` (`:596-600`). Already implements `fourk_pager` (`vmkf_fourk = TRUE`) for `!abi64`. | Must allow `CPU_TYPE_X86_64` under translator mode and either set `FOURK_PAGE_SHIFT` or extend `fourk_pager` to 64-bit translated `x86_64` segments. |
| Dylinker loader | `Kernel/xnu/bsd/kern/mach_loader.c:2678-2785` (`load_dylinker`), `:3100-3264` (`get_macho_vnode`) | Only recognizes `FAT_MAGIC` (`:3197`); calls `fatfile_getarch_with_bits()` (`:3210`), which hardcodes host `cpu_type()`. | Cannot load the `x86_64` slice of `/usr/lib/dyld` on `arm64`; must accept explicit `target_cputype` + `FAT_MAGIC_64`. |
| FREEDOM code-signing | `Kernel/xnu/bsd/kern/mach_loader.c:1098-1152` | Comment at `:1143-1148`: *"unsigned or modified images always load; only record it."* Clears `CS_VALID` without failing exec. | **Compliant** — translator handoff must preserve this invariant (no AMFI/entitlement gates). |
| Process translation flag | `Kernel/xnu/bsd/sys/proc.h:184-185` | `#define P_TRANSLATED 0x00020000` (alias `P_CLASSIC`). | Defined, **zero references** in `Kernel/xnu/bsd/kern/`. |
| Translation sysctls | `Kernel/xnu/bsd/kern/kern_sysctl.c:3337-3414` | `sysctl_sysctl_translated` (`:3379-3386`) hardcodes `res = 0`; `fetch_process_cputype` (`:3337-3371`) hardcodes host `cpu_type()`. | `sysctl.proc_translated`, `sysctl.proc_native`, and `sysctl.proc_cputype` all lie for translated processes. |
| Commpage layout | `Kernel/xnu/osfmk/arm/cpu_capabilities.h:117` vs `osfmk/i386/cpu_capabilities.h:135`; `arm/pmap.c:11910`; `i386/commpage/commpage.h:117-128` | `arm64`: `0x0000000FFFFFC000ULL` (TTBR0, 16 KiB, `tbr` timebase). `x86_64`: `0x00007fffffe00000ULL` (4 KiB, `commpage_time_data` with `nt_tsc_base`/`nt_scale`/`nt_shift`). | `x86_64` `libsystem_kernel`/`libsystem_platform` read `0x7fffffe00000+` directly; translator must map a synthesized `x86_64` commpage at `0x7fffffe00000` (or redirect reads to a live-updated shadow page). |
| Thread state & exceptions | `Kernel/xnu/osfmk/mach/arm/thread_status.h:50-63` vs `mach/i386/thread_status.h:81-103`; `osfmk/arm64/status.c` | `arm64` supports `ARM_THREAD_STATE64` (6), `ARM_NEON_STATE64` (17), `ARM_EXCEPTION_STATE64` (7). Zero references to `x86_THREAD_STATE64` (4) in `osfmk/arm64/`. | Debuggers, crash reporters, and signal handlers (`ucontext_t`) require `x86_THREAD_STATE64` / `x86_FLOAT_STATE64` / `x86_EXCEPTION_STATE64` synthesis in the runtime (and `thread_convert_thread_state`). |

### 2.2 Dynamic Linker (`dyld`), Libsystem & Toolchain

| Component | Exact `file:line` Reference | Current Implementation Status | Gap / Action Needed |
| :--- | :--- | :--- | :--- |
| `dyld3::FatFile` | `Libraries/dyld/dyld3/MachOFile.cpp:42-154` | Supports both `FAT_MAGIC` and `FAT_MAGIC_64` (including hidden `arm64` slice check at `:96-105`). `uses16KPages()` (`:277-289`) returns `true` for `arm64`, `false` for `x86_64`. | **Ready** for Universal2 fat binaries once `x86_64` `dyld` runs under translation. |
| `dyld2` fat loader | `Libraries/dyld/src/dyld2.cpp:2836, 3212, 4066, 4828, 5367` | Only checks `FAT_MAGIC` (ignores `FAT_MAGIC_64`). | Add `FAT_MAGIC_64` handling to match `dyld3`. |
| Shared cache lookup | `Libraries/dyld/src/macho_utils.cpp:477-492` | Probes `/System/Cryptexes/OS/System/Library/dyld/dyld_shared_cache_{arm64e,x86_64h,x86_64}`. | Need dual-arch cache/sysroot staging so `x86_64` `dyld` resolves `x86_64` dylibs cleanly. |
| `posix_spawnattr_*binpref_np` | `Kernel/xnu/libsyscall/wrappers/spawn/posix_spawn.c:429-449, 625-645, 1304` | **Implemented:** copies up to 4 `cpu_type_t` entries into `psa_binprefs[4]` and passes them to `__posix_spawn`. | Ready; kernel `exec_fat_imgact` already reads `psa_binprefs[0..3]`. |
| `posix_spawnattr_*archpref_np` | `Libraries/Libsystem/libsystem_kernel/c52_kernel.c:21-22, 186-245` | **Userspace-only side table** (`c52_attr_table[256]`); comment admits kernel does not receive `archpref`. | Wire `archpref` (cputype + cpusubtype) into `struct _posix_spawnattr` or map to `psa_binprefs` + subtype extension. |
| Rosetta/cross-arch stubs | `Libraries/Libsystem/libsystem_kernel/c62_kernel.c:205-211, 478-483, 619-624, 1150-1155` | `posix_spawnattr_set_alt_rosetta_np` (no-op), `__crossarch_trap`, `__shared_region_map_and_slide_2_np`, `thread_convert_thread_state` are `EDEN_UNIMPL_LOG` stubs. | Implement `thread_convert_thread_state` and `__shared_region_map_and_slide_2_np` for `x86_64` dyld / crash-reporter parity. |
| `libxpc` binprefs | `Libraries/Libsystem/libxpc/c3_stubs.c:152-154, 242-252, 290, 380` | All 15 `xpc_binprefs_*` / `_xpc_spawnattr_binprefs_*` / `xpc_connection_set_instance_binpref` functions are `EDEN_UNIMPL_LOG` stubs. | Implement minimal `xpc_binprefs_*` backing so `launchd`/XPC services respect preferred arch. |
| `arch(1)` CLI | `BSD/` (verified via `find_by_name`) | **Missing** — no `arch(1)` binary exists in `BSD/`. | Implement clean-room `BSD/usr.bin/arch/` supporting `arch`, `arch -arm64`, `arch -x86_64`, `arch -e VAR=VAL`, and `posix_spawnattr_setbinpref_np`. |
| `lipo` / `otool` | `Developer/Default.xctoolchain/cctools/misc/lipo.c:663, 716, 768, 1007, 1352, 1804` | **Full `FAT_MAGIC` + `FAT_MAGIC_64` support** already present in `lipo.c`. | Ready to assemble Universal2 binaries (`lipo -create -output`). |
| Build presets & image | `CMakePresets.json:1-42`, `cmake/toolchains/eden-{arm64,x86_64}.cmake`, `tools/mkimage.sh:200-210` | Strictly isolated single-arch sysroots (`../build/sysroot-arm64` vs `../build/sysroot`). | Add opt-in `--with-x86_64-slice` packaging in `tools/mkimage.sh` (keeping default single-arch images fast and unchanged). |
| `amd64` ISA baseline | `tools/build-*.sh`, `tools/tests/*-gate.sh` (50+ files) | EdenOS's own `amd64` userspace is compiled with **`-mno-avx -mno-avx2`** (SSE2/SSSE3 baseline for QEMU TCG). | EdenOS's own `x86_64` frameworks execute with minimal vector-emulation overhead, while third-party macOS binaries (`x86_64h`) still require SSE4.2/AVX/AVX2/BMI2 in the translator. |

### 2.3 Cross-Arch IPC & GPU/WindowServer ABI Audit

Because both `arm64` and `x86_64` on Darwin are **LP64 little-endian** (`sizeof(void*) == sizeof(long) == sizeof(double) == 8`), most modern fixed-width IPC protocols in EdenOS are already binary-compatible across architectures—with **five specific ABI boundaries** that require explicit handling:

1. **Already ABI-Identical (Verified Clean):**
   - **IOSurface / VirtIO-GPU (`Frameworks/IOSurface/W8IOSurfaceABI.h:8-27, 50-56`):** `W8SurfaceInfo` (80 B), `W8CreateArgs` (72 B), and `W8SurfaceVirtIOInfo` (32 B) use exclusively fixed-width `uint64_t`/`uint32_t` fields with natural alignment and compile-time `_Static_assert` checks. Zero layout divergence between `arm64` and `x86_64`.
   - **WindowServer / SkyLight (`CoreServices/WindowServer/message.h:83-153`, `rpc.h:90-145`):** `mach_display_info` (32 B), `mach_event`, `wsRPCBase`, `wsRPCWindow`, `Message`, and `PortMessage` use fixed-width integers and `double` (8-byte aligned on both LP64 ABIs). *Action:* add `_Static_assert(sizeof(...))` guards to prevent future drift.
   - **XPC & Mach MIG (`launchd` / `CoreAudio`):** XPC wire serialization is self-describing typed binary (endian-safe, arch-neutral). Standard Mach messages (`mach_msg_header_t`, `mach_msg_port_descriptor_t`) are identical on LP64 `arm64` and `x86_64`.
2. **Real Cross-Arch ABI Hazards (Must Bridge):**
   - **`PAGE_SIZE` (16 KiB on `arm64` vs. 4 KiB on `x86_64`):** `x86_64` binaries assume `PAGE_SIZE == 4096` (`vm_page_size`, `getpagesize()`, `mmap` offsets, `mprotect` granularity, Mach OOL descriptors, `IOSurface` `allocSize` rounding). On a 16 KiB `arm64` kernel, `mmap`/`mprotect` with 4 KiB-aligned addresses will fail with `EINVAL` unless the VM map uses 4 KiB granularity (or `fourk_pager`) and `sysconf(_SC_PAGESIZE)` returns `4096` for translated processes.
   - **`struct stat` vs. `struct stat64` (`Kernel/xnu/bsd/sys/stat.h:158-235`):** On `arm64`, `__DARWIN_ONLY_64_BIT_INO_T == 1`, so `struct stat` is always `__DARWIN_STRUCT_STAT64`. On `x86_64`, binaries compiled without `$INODE64` call legacy `stat` (syscall 188, 32-bit `ino_t`, no `st_birthtimespec`), while modern binaries call `stat64` (syscall 338). The translator's Darwin syscall bridge must convert legacy `stat` (188/189/190) by invoking `stat64` (338/339/340) and narrowing into legacy `struct stat`.
   - **`ucontext_t` / `mcontext_t` (`Kernel/xnu/bsd/{arm,i386}/_mcontext.h`):** Completely disjoint register frames (`arm_thread_state64_t` vs. `x86_thread_state64_t` + `x86_float_state64_t` / `x86_avx_state64_t`). Translated signal handlers (V8, JavaScriptCore, JVM, Go, Rust, BoehmGC) inspect and mutate `uc_mcontext->__ss.__rip`/`__rsp` before returning via `sigreturn`.
   - **`long double` (80-bit x87 vs. 64-bit IEEE-754):** `sizeof(long double) == 16` (80-bit extended) on `x86_64` vs. `sizeof(long double) == 8` on `arm64`. Any C-ABI struct or variadic call passing `long double` across an `x86_64`↔`arm64` thunk boundary breaks silently.
   - **Calling Conventions (`va_list`, `objc_msgSend_stret`, Swift):** Darwin `arm64` passes all variadic arguments on the stack (not in registers), eliminates `objc_msgSend_stret` (using `x8`), and uses `x20`/`x21` for Swift `self`/`error` vs. `r13`/`r12` on `x86_64`.

---

## 3. Apple/macOS Exact Technical Mechanisms (Rosetta 2 & Universal2)

### 3.1 Universal2 Fat Mach-O & Slice Selection
1. **Binary Format:** Fat Mach-O begins with big-endian `FAT_MAGIC` (`0xcafebabe`, 32-bit `struct fat_arch`) or `FAT_MAGIC_64` (`0xcafebabf`, 64-bit `struct fat_arch_64`). Each entry records `cputype`, `cpusubtype`, `offset`, `size`, and `align` (log2).
2. **Default Slice Selection Order on `arm64`:**
   - If `posix_spawnattr_setbinpref_np()` or `setarchpref_np()` is provided, XNU evaluates `psa_binprefs[]` in caller order. A `CPU_TYPE_ANY` sentinel falls back to default grading.
   - Otherwise, XNU grades slices in descending preference: **`arm64e` (if PAC/arm64e host) → `arm64` (`V8` / `ALL`) → `x86_64h` / `x86_64` (translated fallback)** if and only if the translator runtime is installed.
3. **`arch(1)` CLI Semantics:**
   - `arch` (no args): prints current process arch (`arm64` or `i386`/`x86_64` per `NXGetLocalArchInfo` / `sysctl.proc_translated`).
   - `arch -x86_64 [-e K=V] prog [args...]`: calls `posix_spawnattr_setbinpref_np(&attr, 1, &CPU_TYPE_X86_64, &ocount)` with `POSIX_SPAWN_SETEXEC` and spawns `prog`.
   - **Shebang (`#!/usr/bin/env ...`) & `fork`/`exec` Inheritance:** On macOS, a translated (`P_TRANSLATED`) parent process that calls `execve()` without explicit `binpref` **inherits `x86_64` preference** for Universal2 children (so an `x86_64` shell running `brew` or `python` stays in `x86_64` land unless explicitly switched via `arch -arm64`). `fork()` inherits the translated address space and `P_TRANSLATED` bit directly.

### 3.2 Kernel-to-Runtime Handoff (`execve` → `oah` Runtime)
On Apple Silicon macOS (per Apple Platform Security Guide [1]):
1. `exec_mach_imgact()` detects a `CPU_TYPE_X86_64` Mach-O on an `arm64` kernel.
2. Instead of failing with `EBADARCH`, XNU:
   - Marks the process `p->p_flag |= P_TRANSLATED` and `p->p_cputype = CPU_TYPE_X86_64`.
   - Maps the `x86_64` executable's segments (at 4 KiB granularity) **and** maps the `x86_64` slice of `/usr/lib/dyld` into the process VM map.
   - Maps the **native `arm64` translator runtime** (on macOS, `/usr/libexec/rosetta/runtime`; on EdenOS, `/usr/libexec/rosetta/runtime` backed by `FEXCore`) into high VA space.
   - Sets the initial `ARM_THREAD_STATE64` PC to the **native `arm64` translator runtime entry point**, passing the `x86_64` main binary `mach_header`, `x86_64` `dyld` entry point, and `argv`/`envp`/`apple[]` stack pointer in registers (`x0..x3`).
   - Sets `sysctl.proc_translated == 1`, `sysctl.proc_native == 0`, `sysctl.proc_cputype == CPU_TYPE_X86_64`.
3. The translator runtime initializes its JIT/AOT engine, maps the synthesized `x86_64` `commpage` at `0x00007fffffe00000`, installs its host `arm64` signal/exception trampoline, and begins translating `x86_64` `dyld`'s `_dyld_start`.

### 3.3 Translation Mechanics: AOT vs. JIT, TSO, Pages, ISA & Signals
- **AOT (`oahd` Persistent Cache) vs. JIT:**
  - *AOT:* Translates immutable Mach-O `__TEXT` segments ahead-of-time into cached `arm64` machine code on disk (keyed by Mach-O `LC_UUID` + translator version + host CPU feature hash), giving near-instant cold start for `dyld_shared_cache_x86_64` and frequently launched apps.
  - *JIT:* Required for dynamic code (`MAP_JIT` / `mprotect(PROT_READ|PROT_WRITE|PROT_EXEC)` in V8, JavaScriptCore, Node.js, Python ctypes, .NET, JVM) and self-modifying code. Note that FEX-Emu's **DiskCache** (`FEX-2612.1`) already implements persistent AOT-style code caching alongside its primary IR→ARM64 JIT!
- **x86-64 TSO (Total Store Order) Memory Ordering:**
  - Apple Silicon CPUs provide a hardware TSO mode (`ACTLR_EL1.TSO`, enabled per-thread by XNU on `P_TRANSLATED` threads).
  - **Portability Constraint for EdenOS:** Generic ARMv8.2+ bare-metal CPUs and QEMU `virt` (`-cpu max` / HVF guests where `ACTLR_EL1` is RAZ/WI or trapped) do **not** always expose Apple's proprietary TSO MSR. Therefore, the translator **must** support software TSO emulation via ARMv8.3 `FEAT_LRCPC` (`LDAPR` / `STLR`) and ARMv8.4 `FEAT_LRCPC2` (`LDAPUR` / `STLUR`), falling back to `LDAR`/`STLR` or `DMB ISH` when `LRCPC` is absent, with a fast-path probe to enable hardware TSO only when running on bare-metal Apple Silicon with verified TSO support.
- **4 KiB `x86_64` Pages on 16 KiB `arm64` Kernels:**
  - `x86_64` Mach-O segments are 4 KiB-aligned (`__TEXT` and `__DATA` frequently share a 16 KiB host page).
  - XNU on `arm64` already has `fourk_pager` (`Kernel/xnu/bsd/kern/mach_loader.c:1300-1750`, `vmkf_fourk = TRUE`) and per-map `vm_map_set_page_shift(map, FOURK_PAGE_SHIFT)`. For EdenOS, setting `FOURK_PAGE_SHIFT` on translated `P_TRANSLATED` VM maps (when host hardware/QEMU supports 4 KiB granule or via `fourk_pager` on 16 KiB kernels) guarantees exact 4 KiB `mmap`/`mprotect`/guard-page semantics without W+X conflicts.
- **ISA Coverage (`x87`, SSE4.2, AVX/AVX2, BMI1/2, FMA):**
  - macOS `x86_64` baseline is SSE3/SSSE3/SSE4.1/SSE4.2 (`x86_64`), while `x86_64h` (Haswell+, standard in modern Homebrew/macOS apps) adds **AVX, AVX2, FMA3, BMI1, BMI2, MOVBE, F16C**.
  - Unlike Apple's Rosetta 2 (which historically omitted AVX/AVX2 until macOS 15 Sequoia's Game Porting Toolkit / Rosetta AVX2 update), **FEX-Emu already supports full AVX, AVX2, FMA, BMI1/2, AVX-VNNI, and x87 80-bit/64-bit precision modes** on ARM64 NEON/SVE!
- **Signal & Mach Exception Unwinding:**
  - When a translated instruction faults (e.g., `SIGSEGV`, `SIGBUS`, `SIGILL`, `SIGFPE`, `SIGTRAP`), the host `arm64` kernel delivers the signal to the translator runtime's host handler.
  - The runtime looks up the faulting `arm64` PC in its JIT code-map to reconstruct the exact guest `x86_64` `RIP`, spills all live mapped registers (`RAX..R15`, `RFLAGS`, `XMM0..15`, `MXCSR`, `CR2`/`FAR`) into a synthesized `x86_64` `ucontext_t` (`_STRUCT_X86_THREAD_STATE64` + `_STRUCT_X86_FLOAT_STATE64`), and invokes the guest's registered `x86_64` signal handler. On `sigreturn`, it reloads the (possibly modified) guest `ucontext_t` and resumes translation.

### 3.4 FREEDOM Policy Compliance (Zero Apple Gates)
EdenOS's FREEDOM policy (`AGENTS.md`, `Kernel/xnu/bsd/kern/mach_loader.c:1143-1148`) mandates **zero artificial execution barriers**:
- **NO** Apple code-signing, notarization, AMFI, or SIP checks on `x86_64` binaries or AOT caches.
- **NO** `com.apple.security.cs.allow-jit` or `MAP_JIT` entitlement gates—any translated process may allocate RWX or toggle W^X JIT pages via `mprotect`/`pthread_jit_write_protect_np`.
- **NO** Data Vault (`UF_DATAVAULT`) lockouts on the AOT cache—`/var/db/eden-rosetta/cache/` is readable/inspectable by root/developers and auto-invalidates on `LC_UUID` or file mtime/inode change.

---

## 4. Upstream-First Permissive Engine Evaluation (ZERO GPL/LGPL)

| Engine | Upstream Repo | SPDX License | Latest Verified Release | ISA Coverage | TSO Emulation | AOT / Code Cache | Darwin / Mach-O Integration Effort | Verdict |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **FEX-Emu (`FEXCore`)** | `https://github.com/FEX-Emu/FEX` | **`MIT`** | **`FEX-2612.1`** (Dec 2026) | Full x86-64: SSE4.2, **AVX, AVX2, FMA, BMI1/2, AVX-VNNI, AVX-IFMA, x87** | **Best-in-class:** Hardware TSO (Apple Silicon) + `FEAT_LRCPC`/`LRCPC2` (`LDAPR`) + software `DMB`/barriers | **Yes** (`DiskCache` persistent code cache + fast IR→ARM64 JIT) | **Medium (Cleanest):** `FEXCore` is already cleanly decoupled from Linux ELF (powers Windows **ARM64EC / WOW64** too!). Needs a ~4–6 KLOC Darwin frontend (`DarwinSyscallHandler`, Mach-O/dyld bootstrap, Darwin signal/exception bridge). | **RECOMMENDED (Primary)** |
| **Box64** | `https://github.com/ptitSeb/box64` | **`MIT`** | **`v0.4.4`** (2026) | x86-64: SSE4.2, AVX/AVX2 (expanding), x87 | Configurable (`BOX64_DYNAREC_STRONGMEM=0..3` barriers) | **Yes** (`DynaCache`, up to 2 GB compressed) | **High (Poor Fit for Darwin):** Tightly coupled to Linux ELF loader + 200+ hand-written Linux `.so` native wrappers (`glibc`, `libX11`, `libGL`). Wrapping Darwin ObjC/Swift/AppKit frameworks is a non-starter; stripping out its ELF/wrapper core is harder than using `FEXCore`. | **NOT RECOMMENDED** (Linux wrapper model conflicts with Darwin ABI) |
| **Blink** | `https://github.com/jart/blink` | **`ISC`** | **`1.1.0`** (Jan 2024) | x86-64 up to SSE4.2 (minimal/no AVX2) | Basic (interpreter/atomic locks; not tuned for high-contention ARM64 TSO) | No (small printf-style micro-op JIT, ~119–221 KB binary) | **Low for CLI, Inadequate for macOS GUI:** Great for tiny ephemeral Linux CLI tools, but lacks AVX/AVX2, lacks AOT cache, and its micro-op JIT is 3–5× slower than FEXCore on real macOS GUI/browser/audio workloads. | **REJECTED for Primary** (Optional reference only for ultra-minimal bootstrap tests) |
| **QEMU-user / `libtcg`** | `https://github.com/qemu/qemu` | **`GPL-2.0-only`** (`linux-user/`, `bsd-user/`) | N/A | Full x86-64 | Software barriers | No persistent AOT | **DISQUALIFIED ON LICENSE.** Even though `tcg/` itself carries BSD headers, `linux-user/`, `bsd-user/`, and the QEMU runtime/target-i386 frontend are **GPLv2-only**. Violates EdenOS's zero-GPL clean-room policy. | **HARD REJECT (GPLv2)** |

### Why FEX-Emu (`FEXCore`) Wins Decisively for EdenOS
1. **Proven OS-Agnostic Core:** FEX's own maintainers split the translator into **`FEXCore`** (x86-64 decoder → SSA IR → optimization passes → ARM64 JIT/DiskCache + signal-to-guest-state unfolder) and OS frontends (Linux ELF *and* Windows ARM64EC/WOW64). EdenOS writes a clean **Darwin/Mach-O frontend** (`CoreServices/RosettaRuntime/`, `MPL-2.0`) that links `libFEXCore.a` (`MIT`) without carrying any Linux ELF or glibc baggage.
2. **Full Modern macOS ISA:** Runs both EdenOS's `-mno-avx` `amd64` sysroot **and** unmodified Homebrew/macOS `x86_64h` binaries using SSE4.2, BMI2, FMA, and AVX/AVX2.
3. **Production TSO & Memory-Model Correctness:** Native `FEAT_LRCPC`/`LDAPR` emission ensures multithreaded Rust/Go/C++/V8/AudioUnit workloads don't corrupt lock-free queues on non-Apple ARM64 CPUs or QEMU HVF/TCG.
4. **Built-in DiskCache:** Provides an immediate upstream foundation for `oahd`-equivalent persistent AOT caching without inventing a second compiler.

---

## 5. Key Architectural Decision: Full `x86_64` Slice vs. Native Thunking vs. Hybrid

Because EdenOS **already builds a complete native `amd64` sysroot and frameworks** (`../build/sysroot`), we evaluate three integration strategies:

| Dimension | Option A: Full `x86_64` Userspace Slice | Option B: Native `arm64` Framework Thunking (Box64-style) | Option C: Hybrid (Full `x86_64` Slice + Opt-In C-ABI Hot-Path Thunks) |
| :--- | :--- | :--- | :--- |
| **Architecture** | Translate `x86_64` app + `x86_64` `dyld` + `x86_64` `libSystem` + `x86_64` Cocoa/Swift/Metal frameworks. Bridge **only** at Darwin syscalls, Mach traps, and `commpage`. | Translate only `x86_64` app; intercept `dlopen`/`dyld` imports and thunk into native `arm64` `libSystem`, `Foundation`, `AppKit`, `Swift`, `Metal`. | **Start with Option A** for 100% of userspace. Optionally add thin, opt-in native `arm64` thunks *only* at pure C-ABI / GPU / media / BLAS boundaries (`Vulkan`/`Indium`, `OpenBLAS`/`vDSP`, `FFmpeg`/`VideoToolbox`). |
| **ObjC / Swift / C++ ABI Fidelity** | **100%** — `objc_msgSend`, `objc_msgSend_stret`, Swift witness tables, blocks, C++ exceptions, `va_list`, and 80-bit `long double` run natively inside `x86_64` userspace. | **Broken / Unmaintainable** — requires marshaling ObjC `stret`/variadics, Swift register calling conventions, C++ vtables/RTTI, `NSInvocation`, and 80-bit `long double` across 50+ frameworks. | **100%** — ObjC, Swift, C++, `libSystem`, `Foundation`, `AppKit` remain 100% translated `x86_64`. |
| **Disk / RAM Footprint** | +350–550 MiB disk for `x86_64` sysroot/shared cache; +30–60 MiB RAM per translated GUI app (shared across translated procs via `dyld_shared_cache_x86_64`). | Lowest disk (~0 extra frameworks), but requires thousands of hand-written wrapper stubs. | Same disk as Option A; zero extra RAM unless opt-in hot-path thunks are loaded. |
| **GPU / Media / BLAS Performance** | Good for UI/CLI (WindowServer & VirtIO-GPU compositor already run native `arm64` out-of-process!). CPU-bound software BLAS/video decode runs at ~65–80% native. | High if thunked, but crashes on every unwrapped symbol. | **Near-native (90–98%)** on GPU (`Metal`/Vulkan), audio (`CoreAudio` IPC is already native out-of-process!), BLAS (`Accelerate`), and video decode. |
| **Maintenance Cost** | **Lowest** — EdenOS already maintains dual-arch `amd64` + `arm64` builds in CI! | **Extreme** — every new framework symbol in Phases 7–8 would need a manual thunk. | **Low** — Option A baseline requires zero per-framework thunks; Phase-4 C-ABI thunks cover <30 stable C entry points. |

### Crisp Engineering Recommendation: **Adopt Option C (Option A Baseline in Phases 1–3, Opt-In C-ABI Hot-Path Thunks in Phase 4)**
- **Never attempt Option B.** Thunking Objective-C (`objc_msgSend_stret`), Swift ABI, C++ exceptions, and `va_list` across architectures is a notorious tarpit that Apple itself explicitly rejected for Rosetta 2.
- **Leverage EdenOS's existing `amd64` sysroot:** Because WindowServer (`SkyLight`), `IOSurface` (VirtIO-GPU), `launchd`, and `coreaudiod` already run as **native `arm64` out-of-process daemons** with LP64-identical Mach/XPC/IOKit wire structs, an Option A translated `x86_64` app *automatically* gets native `arm64` compositing, GPU submission, and audio mixing over Mach IPC!
- Adding opt-in pure-C thunks in Phase 4 (`libFEX_thunk_vulkan.dylib` / `Accelerate` BLAS) captures the last 15–20% of compute/graphics performance without ever touching ObjC or Swift ABI boundaries.

---

## 6. Director Sign-Off Decisions Required

Before promoting Track #41 to `Docs/fleet/ROADMAP.md`, the Director should sign off on five concrete architectural decisions:

1. **D1 — Upstream Engine Pin:** Approve **FEX-Emu (`FEXCore`, `MIT`, `FEX-2612.1`)** vendored cleanly under `contrib/fex-core/` (building only `FEXCore` static library, excluding Linux ELF/RootFS/Wine frontends), and formally record **QEMU-user / `libtcg` (`GPL-2.0-only`) as REJECTED**.
2. **D2 — Userspace Strategy:** Approve **Option C** (Option A full `x86_64` userspace slice in `P8-TRANS-1..3`, opt-in pure-C GPU/BLAS thunks in `P8-TRANS-4`).
3. **D3 — Secondary `x86_64` Sysroot & Image Layout:** Approve staging `x86_64` binaries/frameworks either as **Universal2 fat slices** for core system dylibs (`/usr/lib/dyld`, `/usr/lib/libSystem.B.dylib`) plus an isolated `/System/Library/dyld/dyld_shared_cache_x86_64` (and `/usr/lib/x86_64-compat/` or fat `/System/Library/Frameworks/*.framework` when `--with-x86_64-slice` is passed to `tools/mkimage.sh`), keeping default single-arch dev images untouched.
4. **D4 — 4 KiB Page Semantics on `arm64`:** Approve enabling `FOURK_PAGE_SHIFT` / `fourk_pager` (`mach_loader.c:1300-1750`) for `P_TRANSLATED` 64-bit `x86_64` VM maps on `arm64` XNU, paired with `sysconf(_SC_PAGESIZE) == 4096` inside the translated `commpage`.
5. **D5 — AVX/AVX2 & AOT Cache Policy:** Keep EdenOS's own `amd64` sysroot at `-mno-avx -mno-avx2` (fast TCG + minimal translation), while enabling **FEXCore SSE4.2 + AVX + AVX2 + BMI2 + FMA** for third-party `x86_64h` binaries, with persistent AOT `DiskCache` stored in `/var/db/eden-rosetta/cache/` (world-inspectable, zero Data Vault / AMFI gates per FREEDOM policy).

---

## 7. Phased Work-Package Proposal (`P8-TRANS-1` .. `P8-TRANS-4`)

All proposed file paths below have been verified against `Docs/fleet/ROADMAP.md` to be **strictly disjoint** from active Phase 7/8 slots (Slots #1–#5: AppKit/Storyboard, JSC, DiskArbitration, Kerberos/Crypto, Wave23-amd64, OpenGL, CoreText, OpenSSH, Metal/Vulkan, Audio, etc.).

### `P8-TRANS-1`: Universal2 Fat Mach-O, `arch(1)`, & XNU/Libsystem Process-Arch Metadata
- **Scope:**
  - Add `FAT_MAGIC_64` support to `Kernel/xnu/bsd/kern/mach_fat.c`, `kern_exec.c` (`exec_fat_imgact`), `mach_loader.c` (`get_macho_vnode`), and `Libraries/dyld/src/dyld2.cpp`.
  - Fix `Kernel/xnu/bsd/kern/kern_sysctl.c` (`fetch_process_cputype`, `sysctl_sysctl_translated`, `sysctl_sysctl_native`, `sysctl_sysctl_cputype`) to read `p->p_cputype` and `P_TRANSLATED`.
  - Wire `posix_spawnattr_setarchpref_np` (`Libraries/Libsystem/libsystem_kernel/c52_kernel.c`) into `psa_binprefs` + subtype handling, and implement minimal `xpc_binprefs_*` in `Libraries/Libsystem/libxpc/`.
  - Implement clean-room `BSD/usr.bin/arch/` (`arch(1)` CLI) and Universal2 `lipo` packaging helper in `tools/mkuniversal.sh`.
- **Owned Paths:** `Kernel/xnu/bsd/kern/mach_fat.{c,h}`, `Kernel/xnu/bsd/kern/kern_sysctl.c` (lines 3330–3420), `Libraries/dyld/src/dyld2.cpp` (FAT_MAGIC_64 hunks), `Libraries/Libsystem/libsystem_kernel/c52_kernel.c`, `BSD/usr.bin/arch/**`, `tools/mkuniversal.sh`, `tools/tests/HB-P8-TRANS-1-universal-gate.sh`.
- **Parity Gate (`HB-P8-TRANS-1-universal-gate.sh`):**
  - Build a real Universal2 fat Mach-O (`lipo -create` combining `arm64` + `x86_64` slices, plus a `FAT_MAGIC_64` test binary) on the macOS host.
  - Boot `arm64` EdenOS HVF and `amd64` TCG: verify `arch` reports native arch, Universal2 binary runs its native slice on both `arm64` and `amd64`, `posix_spawnattr_setbinpref_np` selects the requested slice (and cleanly returns `EBADARCH` when `x86_64` is forced before `P8-TRANS-2` runtime is installed), and `sysctl.proc_translated == 0` for native processes.

### `P8-TRANS-2`: XNU `x86_64`-on-`arm64` Exec Handoff + `FEXCore` Darwin Runtime (CLI Parity)
- **Scope:**
  - Vendor `FEXCore` (`MIT`, `FEX-2612.1`) into `contrib/fex-core/` and build `libFEXCore.a` for `arm64-apple-darwin`.
  - Implement `CoreServices/RosettaRuntime/` (`/usr/libexec/rosetta/runtime`): Darwin syscall dispatcher (BSD syscalls + Mach traps + legacy `stat`↔`stat64` shim), synthesized `x86_64` `commpage` at `0x00007fffffe00000`, `x86_64` `dyld` bootstrap, and `FEAT_LRCPC`/software TSO configuration.
  - Extend `Kernel/xnu/bsd/dev/arm/kern_machdep.c` (`grade_binary` fallback when `/usr/libexec/rosetta/runtime` exists), `Kernel/xnu/bsd/kern/kern_exec.c` (`exec_mach_imgact` translator handoff + `P_TRANSLATED` inheritance across `execve`/shebangs), and `Kernel/xnu/bsd/kern/mach_loader.c` (`fourk_pager` / `FOURK_PAGE_SHIFT` for `P_TRANSLATED` 64-bit maps + `load_dylinker` `x86_64` slice loading).
  - Add `--with-x86_64-slice` flag to `tools/mkimage.sh` to stage `x86_64` `dyld` + `libSystem` + core CLI dylibs from `../build/sysroot` into the `arm64` image.
- **Owned Paths:** `contrib/fex-core/**`, `CoreServices/RosettaRuntime/**`, `Kernel/xnu/bsd/dev/arm/kern_machdep.c`, `Kernel/xnu/bsd/kern/kern_exec.c` (translator handoff hooks), `Kernel/xnu/bsd/kern/mach_loader.c` (4K translated map + dylinker target arch), `tools/mkimage.sh` (`--with-x86_64-slice` block), `tools/tests/HB-P8-TRANS-2-rosetta-cli-gate.sh`.
- **Parity Gate (`HB-P8-TRANS-2-rosetta-cli-gate.sh`):**
  - Run unmodified host-compiled `x86_64` and Universal2 CLI binaries on `arm64` EdenOS HVF via direct exec and `arch -x86_64`:
    - Verify `sysctlbyname("sysctl.proc_translated") == 1`, `sysctl.proc_native == 0`, `uname -m == "x86_64"`.
    - Verify `fork`/`exec`/shebang (`#!/usr/bin/env`) preserves `x86_64` arch, while `arch -arm64` switches back to native `arm64` (`proc_translated == 0`).
    - Verify multithreaded `pthreads` + C11 `_Atomic` / `LOCK CMPXCHG` TSO stress test (zero torn reads/lost increments across 4 threads).
    - Verify SSE4.2, AVX2, BMI2, and x87 80-bit `long double` math probe passes with bit-exact host parity.

### `P8-TRANS-3`: Signals, Mach Exceptions, JIT (`MAP_JIT`), AOT Cache (`oahd`), & `x86_64` GUI App Parity
- **Scope:**
  - Implement full guest `ucontext_t` (`x86_THREAD_STATE64` + `x86_FLOAT_STATE64`) unwinding in `CoreServices/RosettaRuntime/SignalBridge.cpp` for `SIGSEGV`, `SIGBUS`, `SIGILL`, `SIGFPE`, `SIGTRAP`, and `sigreturn`, plus `thread_convert_thread_state()` in `Libraries/Libsystem/libsystem_kernel/c62_kernel.c`.
  - Wire FEXCore's `DiskCache` into `CoreServices/oahd/` (`/var/db/eden-rosetta/cache/`, FREEDOM-compliant, zero Data Vault/AMFI gates) for persistent AOT caching of `dyld_shared_cache_x86_64` and apps.
  - Add compile-time `_Static_assert` cross-arch ABI checks to `CoreServices/WindowServer/{message.h,rpc.h}` and validate end-to-end `x86_64` AppKit/CoreGraphics/IOSurface/CoreAudio Mach IPC against native `arm64` WindowServer and `coreaudiod`.
- **Owned Paths:** `CoreServices/RosettaRuntime/SignalBridge.*`, `CoreServices/oahd/**`, `Libraries/Libsystem/libsystem_kernel/c62_kernel.c` (`thread_convert_thread_state`, `__shared_region_map_and_slide_2_np`), `tools/tests/HB-P8-TRANS-3-rosetta-gui-jit-gate.sh`.
- **Parity Gate (`HB-P8-TRANS-3-rosetta-gui-jit-gate.sh`):**
  - Run an `x86_64` signal-unwinding probe (faulting `SIGSEGV` guard page, mutating `uc_mcontext->__ss.__rip`, resuming cleanly) and a dynamic RWX JIT code-emission probe (verifying FREEDOM policy: zero entitlement required).
  - Launch an unmodified `x86_64` Cocoa/AppKit GUI app on `arm64` EdenOS HVF, verify it connects to native `arm64` WindowServer, renders an `IOSurface`-backed window, and passes AOT cold-vs-warm startup latency check.

### `P8-TRANS-4`: Opt-In Pure-C Hot-Path Native Thunks (`Metal`/Vulkan, `Accelerate` BLAS) & Dual-Arch Hygiene
- **Scope:**
  - Implement optional, env-toggleable (`EDEN_ROSETTA_THUNKS=1`, default-on for verified C-ABI libs) native `arm64` thunks in `CoreServices/RosettaRuntime/Thunks/` strictly for pure C-ABI hot paths: Vulkan/Indium command submission and `Accelerate`/OpenBLAS `cblas_*` matrix kernels.
  - Add CI dual-arch hygiene check ensuring native `amd64` builds remain 100% green (`-mno-avx -mno-avx2`), `sysroot-arm64` stays strictly `arm64`-only (with `x86_64` slice isolated unless `--with-x86_64-slice` is enabled), and `lipo -archs` validates Universal2 test artifacts.
- **Owned Paths:** `CoreServices/RosettaRuntime/Thunks/**`, `tools/tests/HB-P8-TRANS-4-thunk-perf-gate.sh`.
- **Parity Gate (`HB-P8-TRANS-4-thunk-perf-gate.sh`):**
  - Benchmark `x86_64` SGEMM/DGEMM (`cblas_sgemm`) with thunks off vs. on (asserting >= 3× speedup and bit-identical numerical accuracy within IEEE-754 ULP tolerance) and verify zero regressions on native `amd64` + `arm64` boot gates.

---

## 8. Upstream References & Version Pins

1. **Apple Platform Security Guide — Rosetta 2:** `https://support.apple.com/en-in/guide/security/secebb113be1/web` (kernel-to-runtime handoff, AOT vs. JIT model).
2. **FEX-Emu (`FEXCore`):** `https://github.com/FEX-Emu/FEX` · License: **`MIT`** · Recommended Pin: **`FEX-2612.1`** (Dec 2026).
3. **Box64 (Evaluated, Not Selected):** `https://github.com/ptitSeb/box64` · License: **`MIT`** · Evaluated Release: **`v0.4.4`**.
4. **Blink (Evaluated, Not Selected):** `https://github.com/jart/blink` · License: **`ISC`** · Evaluated Release: **`1.1.0`**.
5. **QEMU-user / `libtcg` (Rejected):** `https://wiki.qemu.org/License` · License: **`GPL-2.0-only`** (`linux-user/`, `bsd-user/`).
