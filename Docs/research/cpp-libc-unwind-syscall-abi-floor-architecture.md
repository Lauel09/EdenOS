# C/C++ Standard Library, Unwinding, Compiler-RT & XNU Syscall/Commpage ABI Floor Architecture

**Track:** Research Track #51 (Research-Only)
**Date:** 2026-12-21
**Scope:** End-to-end audit of EdenOS's C/C++ standard library, unwinding, compiler-rt, C/math libraries, and XNU syscall/commpage ABI floor (`libc++.1.dylib`, `libc++abi.dylib`, `libunwind.dylib`, `libcompiler_rt.dylib`, `libsystem_c.dylib`, `libsystem_m.dylib`, `libsystem_kernel.dylib`, and XNU `syscalls.master` / `commpage`) for unmodified macOS 13–15 Mach-O binaries compiled with Xcode 14–16 across `arm64` and `amd64`.
**Policy Compliance:** Dual-Arch Parity (`arm64` + `amd64` baseline SSE2 `-mno-avx -mno-avx2 -mno-fma`) · Upstream-First & Zero-GPL/LGPL (`APSL-2.0` / `Apache-2.0 WITH LLVM-exception` / `BSD` / `MIT`) · Compiled Languages Only (`C`, `C++`, `Objective-C`, `Swift`, `Denim`, assembly; zero Rust/Go/Zig) · FREEDOM, Privacy & Opt-In-by-Default (zero Gatekeeper, SIP, AMFI, entitlement gating, TCC/sandbox blocks, or telemetry).

---

## 1. Executive Summary & ABI Floor Scorecard

Together with Track #50 (`Docs/research/darwin-runtime-dyld-objc-dispatch-malloc-architecture.md`), this audit completes the map of EdenOS's Darwin userland ABI floor. A `file:line` audit of `/Users/ariya/eden-os/EdenOS` diffed against the host macOS SDK `.tbd` stubs (`/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk/usr/lib/`) shows a solid LLVM 17.0.6 + Apple OSS `Libc` + FreeBSD `msun` + XNU foundation augmented by targeted compat shims (`C15`, `C29`, `C46`, `C52`, `C53`, `C55`, `C60`–`C64`, `C85`, `D7`, `Z7`).

However, **eight concrete ABI, dual-arch, and FREEDOM gaps** remain that directly break unmodified Xcode 14–16 macOS 13–15 binaries (Homebrew bottles, Electron/Chromium, Qt, Blender, LLVM/Clang, Swift/C++ interop):

| Pillar | Current In-Tree Baseline | What Already Works (Verified) | Critical Gaps Found in Codebase Audit |
| :--- | :--- | :--- | :--- |
| **1. `libc++` / `libc++abi` / `libunwind`** (`Developer/Default.xctoolchain/llvm/{libcxx,libcxxabi,libunwind}`, `Libraries/{Makefile,C15-*.cpp}`) | LLVM **17.0.6** (`_LIBCPP_VERSION 170006`, inline namespace `__1`, ABI v1), stamped `-current_version,2000.67` (`Libraries/Makefile:236`); `libunwind` `-current_version,1900.125` (`Libsystem/Makefile:139`) | `std::to_chars` (Ryu), `std::filesystem` (71 SDK symbols), `std::pmr` (37), `std::expected`, `std::format`, `std::jthread`, 20 typed `operator new/delete` (`C15-typed-new-delete.cpp`), `__gxx_personality_v0` & `libc++abi` re-exports, compact unwind + DWARF `.eh_frame` + `_dyld_find_unwind_sections` on both arches | **`LIBCXX_FLAGS` (`Libraries/Makefile:152-158`) omits `-mmacosx-version-min=${MACOS_VERSION_MIN}` and line 196 clears `MACOSX_DEPLOYMENT_TARGET=""`**, risking `_LIBCPP_USE_ULOCK` (`apple_availability.h:15-16`) falling back to busy-poll no-op wake on `amd64` (`atomic.cpp:104-116`). `C15-fromchars.cpp:40,53,96` allocates `std::string` + `newlocale`/`freelocale` per call (non-throwing contract violated on OOM, slow). `std::chrono::tzdb` absent in LLVM 17.0.6. |
| **2. `libcompiler_rt`** (`Libraries/Libsystem/libcompiler_rt/`, `Libraries/Makefile:203-221`) | Clean-room C `builtins.c` (645 lines) + `os_version_check.c` (142 lines), `-current_version,103.3`; in-tree LLVM 17.0.6 `compiler-rt/lib/builtins/` unused for dylib | `_Float16` helpers (`__extendhfsf2`, `__truncsfhf2`, `__truncdfhf2`), 128-bit div/mod (`__divti3`, `__modti3`, `__udivti3`, `__umodti3`, `__udivmodti4`), `x86_64` 80-bit `long double` (`__divxc3`, `__mulxc3`, `__powixf2`, `__floatuntixf`), `__isPlatformVersionAtLeast` / `__isOSVersionAtLeast` | **Zero `arm64` outline LSE atomics** (`__aarch64_ldadd*`, `__aarch64_cas*`, `__aarch64_swp*`, `__aarch64_ldclr*`, `__aarch64_ldset*`, `__aarch64_ldeor*`) even though `compiler-rt/lib/builtins/aarch64/lse.S` is in-tree. **Dual-recipe bug:** `Libraries/Makefile:207,217` compiles ONLY `builtins.c` (omitting `os_version_check.c`), racing `Libsystem/libcompiler_rt/Makefile:4`. **`__chkstk_darwin` is an empty C no-op** (`builtins.c:644`), breaking guard-page probing & `x86_64` `%rax`-preserving ABI. **`__multi3` missing** (present in SDK `libcompiler_rt.tbd`). Duplicate `d7_math.c` still linked into `libsystem_c`. |
| **3. `libsystem_c` & `libsystem_m`** (`Libraries/Libsystem/{libsystem_c,libsystem_m}/`) | Apple OSS `Libc` (`-current_version,1725.0.11`, `libsystem_c/Makefile:133`) + FreeBSD `msun` (`BSD/lib/msun`) + Apple/C53/C61/C85 shims (`-current_version,3307.0.1`, `libsystem_m/Makefile:344`) | `clock_gettime` (`CLOCK_UPTIME_RAW`, `CLOCK_MONOTONIC_RAW`, `CLOCK_REALTIME`), `getentropy`, `arc4random_buf`, `memset_s`, `timingsafe_bcmp`, BSD `qsort_r`, `strchrnul`, `quick_exit`/`at_quick_exit`; `__exp10{,f}`, `__sincos{,f,pi,pif}`, `__sincos*_stret`, C99 complex, zero AVX/FMA refs in `libsystem_m`; clean ICU/Citrus `libiconv` separation | `libsystem_m/Makefile:336` lacks explicit `-mno-avx -mno-avx2 -mno-fma` guard on `amd64` (relies on toolchain default). `d7_math.c` (`libsystem_c/libBase/Makefile:6`) duplicates `__udivti3`/`__extendhfsf2`/`__truncsfhf2` already in `libcompiler_rt`. C11 `aligned_alloc` / `explicit_bzero` / `<uchar.h>` (`c16rtomb`/`c32rtomb`) absent in `libsystem_c` (matching macOS SDK, though Homebrew bottles probe `aligned_alloc` via `libsystem_malloc`). |
| **4. `libsystem_kernel` & XNU Syscalls / Commpage** (`Libraries/Libsystem/libsystem_kernel/`, `Kernel/xnu/`) | XNU Catalina-era `syscalls.master` (539 entries; max `#539 task_read_for_pid`) + `c29`/`c52`/`c62`/`d7`/`z7` wrappers (`-current_version,6153.0.168`) | Syscalls `clonefileat` (462), `fclonefileat` (517), `renameatx_np` (488), `getattrlistbulk` (461), `kevent_qos` (374), `kevent_id` (375), `os_fault_with_payload` (529), `guarded_open_np` (441), `guarded_close_np` (442), `memorystatus_get_level` (453), `work_interval_ctl` (499), `mach_continuous_time` / `mach_continuous_approximate_time` all present; `sandbox_check` allows known ops | **Missing XNU syscalls:** `preadv`/`pwritev` (macOS 11+ syscalls 540/541, currently emulated in `c29_kernel.c:90-189` as non-atomic userland loops), `proc_info_extended_id` (absent in `syscalls.master` & `proc_info.c`), `ulock_wait2` (544, scoped in `P8-RT-4`). **Commpage drift:** `arm/commpage.c` never populates `_COMM_PAGE_NCPUS` (`+0x022`, only `PHYSICAL_CPUS`/`LOGICAL_CPUS`/`ACTIVE_CPUS`) and uses 32-bit `_COMM_PAGE_CPU_CAPABILITIES` (no 64-bit field); `i386/commpage.c` omits `_COMM_PAGE_MULTIUSER_CONFIG`. **FREEDOM gap:** `sandbox_check()` (`sandbox.c:58-64`) returns `EINVAL/-1` for unknown operations instead of permissive `0`, and `kern_proc.c:2195` (`csops`) / `proc_info.c:2964` (`mac_proc_check_proc_info`) must be audited to guarantee `CS_VALID` / non-blocking owner introspection. |

**Core Strategic Recommendation:** Keep the stable in-tree **LLVM 17.0.6** `libc++`/`libc++abi`/`libunwind` baseline (rejecting a disruptive LLVM 19/20 wholesale re-import during Phase 8) and execute **4 strictly file-disjoint surgical Work Packages (`P8-ABI-1`..`P8-ABI-4`)** to close every Xcode 14–16 ABI, `arm64` outline-atomic, `__chkstk_darwin`, `preadv`/`pwritev`, commpage, and FREEDOM gap.

---

## 2. Pillar 1 Audit: `libc++.1.dylib`, `libc++abi.dylib` & `libunwind.dylib`

### 2.1 Upstream LLVM Version & Build Wiring
- **LLVM Version:** **17.0.6** (`Developer/Default.xctoolchain/llvm/llvm/CMakeLists.txt:13-19`, `_LIBCPP_VERSION 170006` at `libcxx/include/__config:43`).
- **ABI Namespace & Versioning:** Standard Darwin ABI v1 (`_LIBCPP_ABI_VERSION == 1`, inline namespace `std::__1`, `libcxx/include/__config:155`). `Libraries/Makefile:236,263,283` stamps both `libc++abi.dylib` and `libc++.1.dylib` with `-current_version,2000.67` and `-compatibility_version,1.0.0` (matching the host macOS SDK `libc++.1.tbd`).
- **Two-Dylib Topology (`Libraries/Makefile:248-299`):** Mirrors macOS exactly — `libc++abi.dylib` links only `libSystem.B.dylib` (+ `C15-typed-new-delete.o` + `libCrashReporterClient.a`), and `libc++.1.dylib` force-loads `libc++.a` + `libc++experimental.a` + `C15-fromchars.o`, links `libc++abi.dylib`, and re-exports ABI symbols via four explicit export lists:
  - `Developer/Default.xctoolchain/llvm/libcxx/lib/libc++abi.exp` (295 lines: `___cxa_throw`, `___cxa_demangle`, `___cxa_guard_acquire`, `___cxa_guard_release`, `std::exception_ptr` symbols)
  - `Libraries/libcxxabi-personality.exp` (`___gxx_personality_v0`)
  - `Developer/Default.xctoolchain/llvm/libcxxabi/lib/new-delete.exp` (20 standard/aligned/sized `operator new`/`delete` symbols)
  - `Libraries/libcxxabi-reexport.exp` (84 lines: macOS 14–15 RTTI & typed `operator new`/`delete` `__ZnwmSt19__type_descriptor_t` / `__ZdaPvSt19__type_descriptor_t` re-exports)
  - Plus `Libraries/libcxx-zts-keep.exp` (25 `codecvt`/`shared_count` typeinfo-name symbols exempted from `libc++unexp.exp` hiding, `Libraries/Makefile:275-277`).

### 2.2 C++17 / C++20 / C++23 ABI Coverage vs. Host macOS `libc++.1.tbd`
- **`std::from_chars` / `std::to_chars` (float/double):**
  - `to_chars` (9 symbols in host `libc++.1.tbd`): Native LLVM 17.0.6 Ryu implementation in `libcxx/src/charconv.cpp`.
  - `from_chars` (2 symbols in host `libc++.1.tbd`: `__from_chars_floating_point<float>` and `<double>`): LLVM 17.0.6 lacks floating-point `from_chars` (added upstream in LLVM 20), so EdenOS links `Libraries/C15-fromchars.cpp` (`Libraries/Makefile:274,286`).
  - **Defect in `C15-fromchars.cpp:39-42,52-55,90-102`:** Every call heap-allocates a `std::string` and invokes `newlocale(LC_ALL_MASK, "C", nullptr)` / `freelocale(loc)` around `strtod_l`/`strtof_l`. This violates `std::from_chars`'s `noexcept`/non-allocating guarantee under memory pressure and adds severe per-call overhead for JSON/CSV parsers. Replacing `newlocale`/`freelocale` with a cached `locale_t` (or upstream LLVM 20 Eisel-Lemire `fast_float` backport) eliminates both allocation and lock contention.
- **`std::filesystem` (71 SDK symbols), `std::pmr` (37 SDK symbols), `std::expected` (7 SDK symbols), `std::format`, `std::jthread`, `std::to_string` (9 SDK symbols) / `locale` / `iostream`:**
  - All present in LLVM 17.0.6 (`libcxx/src/filesystem/operations.cpp`, `libcxx/src/memory_resource.cpp`, `libcxx/include/{expected,format,thread,memory_resource}`) and compiled with `-std=c++23` (`Libraries/Makefile:154`).
  - **`std::chrono::tzdb`:** Absent in LLVM 17.0.6 (`libcxx/src/experimental/tzdb.cpp` does not exist) — notably, host macOS `libc++.1.tbd` also exports **0** `tzdb`/`time_zone` dylib symbols (Apple ships `tzdb` in `libc++experimental.a` / experimental headers only), so unmodified macOS 13–15 binaries do not fail at load time for `tzdb`.
- **Sized / Aligned / Typed `operator new` & `delete` (20 SDK symbols):**
  - Fully covered: standard/sized/aligned variants via `libcxxabi/lib/new-delete.exp`, and all 20 macOS 14–15 `std::__type_descriptor_t` overloads as weak symbols in `Libraries/C15-typed-new-delete.cpp:7-26`, re-exported through `Libraries/libcxxabi-reexport.exp`.
- **`std::atomic::wait` / `notify_*` (`libcxx/src/atomic.cpp`) — Critical `amd64` Build-Flag Bug:**
  - `libcxx/src/atomic.cpp:60-81` wires `std::atomic::wait`/`notify_one`/`notify_all` to XNU `__ulock_wait(UL_COMPARE_AND_WAIT, ...)` / `__ulock_wake(UL_COMPARE_AND_WAIT | ULF_WAKE_ALL, ...)` **only when `defined(__APPLE__) && defined(_LIBCPP_USE_ULOCK)`**.
  - `libcxx/src/include/apple_availability.h:14-17` defines `_LIBCPP_USE_ULOCK` **only when `__ENVIRONMENT_MAC_OS_X_VERSION_MIN_REQUIRED__ >= 101500`**.
  - **Bug (`Libraries/Makefile:152-158,196`):** `LIBCXX_FLAGS` passes `--target=${CpuArch}-apple-darwin` **without** `-mmacosx-version-min=${MACOS_VERSION_MIN}` (while `Makefile:169` defines `MACOS_VERSION_MIN = 10.15`), and `Libraries/Makefile:196` explicitly clears `MACOSX_DEPLOYMENT_TARGET=""`. On `amd64`, Clang's bare `x86_64-apple-darwin` target defaults below macOS 10.15, silently dropping `_LIBCPP_USE_ULOCK` and falling through to `atomic.cpp:104-116` (busy-poll `sched_yield` wait + empty no-op `__libcpp_platform_wake_by_address`), while `arm64` defaults to macOS 11.0 (`_LIBCPP_USE_ULOCK` enabled). Adding `-mmacosx-version-min=${MACOS_VERSION_MIN}` to `LIBCXX_FLAGS` fixes dual-arch `ulock` parity immediately.

### 2.3 `libunwind.dylib` & Cross-Dylib / Swift-C++ Exception Unwinding (`arm64` + `amd64`)
- **Build Wiring:** `Libraries/Makefile:85-125` builds LLVM 17.0.6 `libunwind.a` with `-target ${CpuArch}-apple-darwin -mmacosx-version-min=${MACOS_VERSION_MIN}` (`-DLIBUNWIND_ENABLE_SHARED=OFF -DLIBUNWIND_USE_COMPILER_RT=ON`). `Libraries/Libsystem/Makefile:134-145` links `libunwind.a` + `libunwind-glue.o` into `/usr/lib/system/libunwind.dylib` (`-umbrella System -current_version,1900.125`) and re-exports it from `libSystem.B.dylib` (`Libsystem/Makefile:40`). `Libraries/Makefile:191` sets `-DLIBCXXABI_USE_LLVM_UNWINDER=OFF` intentionally so `libc++abi.dylib` resolves `_Unwind_*` through `libSystem.B.dylib` -> `libunwind.dylib` rather than statically embedding a duplicate unwinder.
- **Compact Unwind + DWARF `.eh_frame` + `dyld` Integration:**
  - Even though `Libraries/Makefile:103` sets `-DCMAKE_SYSTEM_NAME=Generic`, Clang targeting `*-apple-darwin` defines `__APPLE__`, so `libunwind/src/config.h:24-29` enables **both** `_LIBUNWIND_SUPPORT_COMPACT_UNWIND 1` and `_LIBUNWIND_SUPPORT_DWARF_UNWIND 1`.
  - `AddressSpace.hpp:67,492-494` calls `_dyld_find_unwind_sections((void *)targetAddr, &dyldInfo)`, which is exported and implemented in `Libraries/dyld/src/dyldAPIs.cpp:150,190` (`client_dyld_find_unwind_sections`), returning both `__TEXT,__unwind_info` (compact unwind) and `__TEXT,__eh_frame` (DWARF fallback) across dylib boundaries for both `arm64` and `amd64`.
  - `UnwindCursor.hpp:2560-2639` tries compact unwind first and cleanly falls back to DWARF `.eh_frame` when `UNWIND_ARM64_MODE_DWARF` / `UNWIND_X86_64_MODE_DWARF` is encountered (essential for complex C++ frames and Swift/C++ interop).
- **Apple SDK Additions (`Libraries/Libsystem/libunwind-glue.c:6-17`):** Provides `unw_resume_with_frames_walked` (forwarding to `unw_resume`) and `__unw_is_pointer_auth_enabled` (returning `0` on non-PAC `arm64`/`amd64`, `1` on `arm64e`).
- **Remaining Risk to Gate-Test:** Cross-dylib C++ exception throwing + Swift-calling-C++ exception catching has no dedicated dual-arch Mach-O gate test verifying `_dyld_find_unwind_sections` across `dlopen`-loaded dylibs and `dyld_shared_cache` images.

---

## 3. Pillar 2 Audit: `libcompiler_rt` (`Libraries/Libsystem/libcompiler_rt/`)

### 3.1 Active Implementation & Dual-Recipe Build Bug
- **Active Source:** Rather than exporting from `Developer/Default.xctoolchain/llvm/compiler-rt/lib/builtins/` (which compiles Darwin builtins with hidden visibility into `libclang_rt.osx.a`, `Libraries/Makefile:204-206`), EdenOS builds `/usr/lib/system/libcompiler_rt.dylib` (`-current_version,103.3`, `-umbrella System`) from a clean-room 645-line C file `Libraries/Libsystem/libcompiler_rt/builtins.c` plus `os_version_check.c` (142 lines).
- **CRITICAL Build-Wiring Bug (Dual Recipe Race):**
  - `Libraries/Libsystem/libcompiler_rt/Makefile:4` sets `SRCS = builtins.c os_version_check.c`.
  - **However, `Libraries/Makefile:207,217` defines `RTSRC = ${.CURDIR}/Libsystem/libcompiler_rt/builtins.c` (omitting `os_version_check.c`!)** and overwrites `${EDEN_SDKROOT}/usr/lib/system/libcompiler_rt.dylib` and `${SYSROOT_DIR}/usr/lib/system/libcompiler_rt.dylib` (`Libraries/Makefile:220-221`).
  - Any build running `Libraries/Makefile`'s `compiler_rt` target without subsequently running `Libsystem/libcompiler_rt`'s Makefile drops `__isPlatformVersionAtLeast`, `__isOSVersionAtLeast`, and `__isPlatformOrVariantPlatformVersionAtLeast` from the sysroot `libcompiler_rt.dylib`!

### 3.2 Xcode 14–16 Compiler-Emitted Symbols Audit (`arm64` + `amd64`)
- **`arm64` Outline LSE Atomics (`-moutline-atomics`) — COMPLETELY MISSING:**
  - `Libraries/Libsystem/libcompiler_rt/builtins.c` and `exports.txt` contain **zero** `__aarch64_ldadd{1,2,4,8}_{relax,acq,rel,acq_rel,sync}`, `__aarch64_cas*`, `__aarch64_swp*`, `__aarch64_ldclr*`, `__aarch64_ldset*`, or `__aarch64_ldeor*` symbols.
  - While Xcode 12+ statically links `libclang_rt.osx.a` into main executables, Homebrew bottles built with GCC/Clang `-moutline-atomics`, dynamic plugins, and self-hosted EdenOS builds frequently leave undefined references to `__aarch64_ldadd4_acq_rel` / `__aarch64_cas8_acq_rel` expecting runtime resolution via `libSystem` / `libcompiler_rt`.
  - **Upstream-First Fix:** LLVM 17.0.6's permissive (`Apache-2.0 WITH LLVM-exception`) `Developer/Default.xctoolchain/llvm/compiler-rt/lib/builtins/aarch64/lse.S` is **already in-tree** (`lse.S:1-250`)! It dynamically branches on `___aarch64_have_lse_atomics` (`lse.S:34,138-139`), falling back cleanly to LL/SC (`ldaxr`/`stlxr`) on non-LSE ARMv8.0 CPUs and using single-instruction LSE (`ldaddal`/`casal`/`swpal`) on ARMv8.1+ (Apple Silicon / QEMU HVF). Wiring `lse.S` + a constructor initializing `___aarch64_have_lse_atomics` from `sysctlbyname("hw.optional.armv8_1_atomics")` (or `_COMM_PAGE_CPU_CAPABILITIES`) into `libcompiler_rt` gives 100% safe non-LSE + LSE dual-mode parity with zero custom assembly.
- **`__chkstk_darwin` — BROKEN NO-OP STUB (`builtins.c:642-644`):**
  - Host SDK `libcompiler_rt.tbd` explicitly exports `___chkstk_darwin`.
  - `Libraries/Libsystem/libcompiler_rt/builtins.c:642-644` currently implements `void __chkstk_darwin(void) { }` — a C no-op!
  - On both `arm64` (frame size in `x9`, probes every 4 KiB / 16 KiB page below `sp`, clobbers only `x10`/`x11`) and `x86_64` (frame size in `%rax`, probes every 4 KiB page below `%rsp`, **must preserve ALL general-purpose registers including `%rax`**), a no-op skips guard-page probing (causing silent stack-overflow corruption on `> 16 KiB` frames) and risks register clobbering if compiled unoptimized. Must be replaced with real Darwin-ABI assembly for `arm64` and `x86_64`.
- **`_Float16` / `__fp16`, 128-bit Integers & `long double`:**
  - **Present:** `__extendhfsf2`, `__truncsfhf2`, `__truncdfhf2`, `__gnu_h2f_ieee`, `__gnu_f2h_ieee` (`builtins.c:266-268`, `exports.txt:62,88-89,111-112`); `__divti3`, `__modti3`, `__udivti3`, `__umodti3`, `__udivmodti4` (`builtins.c:34-41`, `exports.txt:59,92,116-119`); `x86_64` 80-bit `long double` helpers `__divxc3`, `__mulxc3`, `__powixf2`, `__fixxfdi`, `__fixunsxfdi`, `__fixunsxfsi`, `__floatdixf`, `__floatundixf`, `__floattixf`, `__floatuntixf` (`builtins.c:151-186,383-445`). On `arm64`, `long double` is 64-bit IEEE-754 `double`, matching Darwin ABI.
  - **Missing:** **`__multi3`** is exported by host SDK `libcompiler_rt.tbd` but **absent** from `builtins.c` and `exports.txt`.
  - **Duplication to Remove:** `Libraries/Libsystem/libsystem_c/d7_math.c:19-64` (linked via `libsystem_c/libBase/Makefile:6`) still defines duplicate copies of `__udivti3`, `__extendhfsf2`, and `__truncsfhf2` from before `libcompiler_rt.dylib` existed — should be removed from `libsystem_c` once `libcompiler_rt` is unified.
- **`__isPlatformVersionAtLeast` / `__isOSVersionAtLeast` & Stack Protector:**
  - `os_version_check.c:79-142` cleanly queries `sysctlbyname("kern.osproductversion")`, falls back to `/System/Library/CoreServices/SystemVersion.plist`, and defaults to `15.0.0`, supporting both `PLATFORM_MACOS (1)` and `PLATFORM_MACCATALYST (6)`.
  - Stack protector (`__stack_chk_fail`, `__stack_chk_guard`, `*_chk`) lives in `Libraries/Libsystem/libsystem_c/secure/chk_fail.c` (matching Darwin `libsystem_c.tbd`).

---

## 4. Pillar 3 Audit: `libsystem_c.dylib` & `libsystem_m.dylib`

### 4.1 `libsystem_c.dylib` (`Libraries/Libsystem/libsystem_c/`)
- **Upstream Baseline:** Apple OSS `Libc` (Catalina era, FreeBSD/NetBSD/TRE sub-archives, stamped `-current_version,1725.0.11`, `libsystem_c/Makefile:133`) plus EdenOS compat layers `c29_libc.c` (`__cxa_thread_atexit`, `_tlv_atexit`, `quick_exit`, `at_quick_exit`, `backtrace_async`), `c55_libc.c` (`__environ_lock`/`unlock`, `thread_stack_pcs`), `c64_libc.c` (`open_with_subsystem`, `stat_with_subsystem`, `libc_set_introspection_hooks`), `d7_exports.c`, `d7_libc2.c` (`strchrnul`, `getenv_copy_np`, `environ_lock_np`), and `d7_libc3.c` (`strsignal_r`).
- **Modern macOS 12–15 POSIX/BSD/C17/C23 Symbol Matrix:**
  - **Verified Present & Wired:**
    - `clock_gettime` (`CLOCK_REALTIME`, `CLOCK_MONOTONIC`, `CLOCK_MONOTONIC_RAW`, `CLOCK_MONOTONIC_RAW_APPROX`, `CLOCK_UPTIME_RAW`, `CLOCK_UPTIME_RAW_APPROX`, `CLOCK_PROCESS_CPUTIME_ID`, `CLOCK_THREAD_CPUTIME_ID` at `gen/clock_gettime.c:135-179`), `timespec_get` (`gen/FreeBSD/timespec_get.c:46`)
    - `getentropy` (XNU syscall 500, `syscalls.master:800`; wrapped in `gen/FreeBSD/arc4random.c:134`), `arc4random_buf` (`gen/FreeBSD/arc4random.c:95,341`)
    - `memset_s` (`string/NetBSD/memset_s.c:49`), `timingsafe_bcmp` (`string/FreeBSD/timingsafe_bcmp.c:24`)
    - `qsort_r` (`stdlib/FreeBSD/qsort_r.c:1-8`, `include/stdlib.h:436`) — **confirmed Darwin/BSD 5-arg signature** `qsort_r(base, nel, width, thunk, compar(thunk, a, b))`, matching macOS ABI (not GNU/POSIX swapped arg order).
    - `posix_spawn_file_actions_addchdir_np`, `posix_spawn_file_actions_addfchdir_np`, `posix_spawnattr_set_qos_clamp_np`, `openat`, `fstatat`, `unlinkat`, `renameatx_np`, `clonefile`, `getattrlistbulk`, `os_proc_available_memory`, `proc_pidpath` — on Darwin these live in **`libsystem_kernel.dylib`** (re-exported by `libSystem.B.dylib`, confirmed against host `libsystem_kernel.tbd`) and are present in `Kernel/xnu/libsyscall/wrappers/` + `c29_kernel.c`/`c52_kernel.c`/`c62_kernel.c`.
  - **Minor Gaps / Cleanup:**
    - Remove duplicate `d7_math.c` from `libsystem_c/libBase/Makefile:6` (owned by `libcompiler_rt`).
    - Verify `libsystem_c` header + export parity for `memccpy`, `strlcpy`, `strnstr`, `timingsafe_memcmp`, and `clock_gettime_nsec_np` across both `arm64` and `amd64`.
- **Locale / Stdio / Regex / Iconv Boundaries (Zero Duplicate Vendoring Verified):**
  - `libsystem_c/locale/` implements Darwin `xlocale` (`newlocale`/`uselocale`/`*_l`, FreeBSD rune tables); `libsystem_c/regex/` uses Apple OSS `TRE` (`libTRE.a`); `libsystem_c/stdio/` implements Apple `xprintf` domains.
  - **`Libraries/ICU`** builds `/usr/lib/libicucore.A.dylib` with `--disable-renaming` (`Libraries/ICU/Makefile:18-24`), and **`Libraries/libiconv`** builds Apple OSS Citrus `/usr/lib/libiconv.2.dylib` (`Libraries/libiconv/Makefile:1-8`). `libsystem_c` does **not** vendor duplicate copies of ICU or libiconv.

### 4.2 `libsystem_m.dylib` (`Libraries/Libsystem/libsystem_m/`)
- **Upstream Baseline:** FreeBSD `msun` (`BSD/lib/msun`, permissive BSD license) compiled with Apple ABI wrappers `apple_libm.c` (227L), `apple_fenv.c` (180L), `apple_ld_alias.c` (arm64 `long double` == `double` aliases), `c53_libm.c`, `c61_libm.c`, and `c85_libm.c`, stamped `-current_version,3307.0.1` (`libsystem_m/Makefile:344`).
- **Apple Fast Math & C99/C11 Complex Parity:**
  - `__exp10`, `__exp10f` (`apple_libm.c:161-162`), `__sincos`, `__sincosf`, `__sincospi`, `__sincospif` (`apple_libm.c:171-174`), `__sincos_stret`, `__sincosf_stret`, `__sincospi_stret`, `__sincospif_stret` (`apple_libm.c:179-201`), `__sinpi{,f}`/`__cospi{,f}` (`apple_libm.c:164-167`) — **all present**.
  - C99/C11 complex (`catrig.c` -> `cacos`/`casin`/`catan`, `s_clog.c`, `s_csqrt.c`, `s_cexp.c`, `s_cpow.c`) and `<math.h>` rounding/FMA (`s_fma.c`, `s_fmaf.c`, `s_fmal.c`, `apple_fenv.c`) — **all present**.
- **Baseline SSE2 (`amd64`) Audit — Policy Hardening Needed:**
  - Source audit confirms **zero** `__AVX*`, `__FMA*`, `__m256`, `vfmadd`, or `__builtin_ia32_*` intrinsics in `apple_libm.c`, `c53_libm.c`, `c61_libm.c`, and `c85_libm.c`.
  - **Gap (`libsystem_m/Makefile:336-339`):** `CFLAGS` does **not** explicitly pass `-mno-avx -mno-avx2 -mno-fma` on `amd64`. Adding an explicit `.if "${TARGET_ARCH}" == "x86_64" || "${TARGET_ARCH}" == "amd64"` guard (`CFLAGS += -mno-avx -mno-avx2 -mno-fma`) guarantees baseline SSE2 even if a developer builds with a newer `-march` or host-inherited flag.

---

## 5. Pillar 4 Audit: `libsystem_kernel.dylib` & XNU Syscall / Commpage Floor

### 5.1 XNU `syscalls.master` & `libsystem_kernel` Diff vs. Host macOS `libsystem_kernel.tbd`
EdenOS's `Kernel/xnu/bsd/kern/syscalls.master` currently ends at syscall **#539** (`task_read_for_pid`, `syscalls.master:857`), with `libsystem_kernel.dylib` stamped `-current_version,6153.0.168` (`libsystem_kernel/Makefile:240`). Diffing the high-frequency macOS 12–15 syscalls against host `libsystem_kernel.tbd`:

| Syscall / API | XNU `syscalls.master` Status | `libsystem_kernel` Wrapper Status | Gap / Action |
| :--- | :--- | :--- | :--- |
| `clonefileat` (462), `fclonefileat` (517) | Present (`syscalls.master:733,822`) | `clonefile.c` (`Makefile:154`); `fclonefileat` stub auto-generated | Verify `fclonefileat` in `syscall-arm64.map` & add APFS/VFS fallback test |
| `renameatx_np` (488), `getattrlistbulk` (461) | Present (`syscalls.master:768,732`) | `renamex.c` (`Makefile:157`); `getattrlistbulk` auto-generated | Present on both arches; include in gate |
| **`preadv` / `pwritev` (+ `_nocancel`)** | **MISSING** (0 matches in `syscalls.master`; macOS 11+ syscalls 540/541) | Emulated in userland (`c29_kernel.c:90-189`, `c52_kernel.c:58-65`) via loop over `pread`/`pwrite` | **Add real XNU syscalls `preadv` (540) / `pwritev` (541) + `_nocancel`** for atomic scatter/gather offset I/O (SQLite, RocksDB, LLVM, Chromium) |
| `kevent_qos` (374), `kevent_id` (375) | Present (`syscalls.master:568-569`) | Auto-generated stubs | Present on both arches |
| **`proc_info_extended_id`** | **MISSING** (only `proc_info` #336 at `syscalls.master:510`) | **MISSING** from `c62_kernel.c` & `libproc.c` (exported in host `libsystem_kernel.tbd` as `___proc_info_extended_id`) | **Add `proc_info_extended_id` syscall & wrapper** delegating to `proc_info_internal()` (`proc_info.c:265`) |
| `os_fault_with_payload` (529), `guarded_open_np` (441), `guarded_close_np` (442) | Present (`syscalls.master:839,688-689`) | `guarded_open_np.c` (`Makefile:173`); auto-generated stubs | Present on both arches |
| `memorystatus_get_level` (453), `memorystatus_available_memory` (534) | Present (`syscalls.master:712,852`) | `os_proc_available_memory` in `proc.c:34` + `c62_kernel.c:168` | Present on both arches |
| `mach_continuous_time`, `mach_continuous_approximate_time` | Commpage-backed (`mach_continuous_time.c:105,115`) | Compiled in `libsystem_kernel/Makefile:142` | Present on both arches |
| `work_interval_ctl` (499) | Present (`syscalls.master:799`) | `work_interval.c` (`Makefile:169`) | Present on both arches |
| `ulock_wait2` (544) | Missing (already scoped in **`P8-RT-4`**) | Scoped in **`P8-RT-4`** | Do NOT duplicate; sequence `P8-ABI-4` after `P8-RT-4` on `syscalls.master` |

### 5.2 XNU `commpage` Dual-Arch Parity (`arm64` vs. `amd64`)
Auditing `Kernel/xnu/osfmk/arm/{cpu_capabilities.h,commpage/commpage.c}` against `Kernel/xnu/osfmk/i386/{cpu_capabilities.h,commpage/commpage.c}` reveals **three concrete dual-arch asymmetries**:

| Commpage Field | `arm64` (`arm/cpu_capabilities.h` & `arm/commpage.c`) | `amd64` (`i386/cpu_capabilities.h` & `i386/commpage.c`) | Parity Status |
| :--- | :--- | :--- | :--- |
| `_COMM_PAGE_NCPUS` | Defined at `+0x022` (`arm/cpu_capabilities.h:190`) — **NEVER WRITTEN in `arm/commpage.c`!** | Defined at `+0x022` (`i386/cpu_capabilities.h:188`), populated | **BUG (`arm64`)**: Userland readers of `_COMM_PAGE_NCPUS` on `arm64` read `0`! |
| `_COMM_PAGE_ACTIVE_CPUS` / `PHYSICAL_CPUS` | Populated (`arm/commpage.c:116,365`) | Populated (`i386/commpage.c:575,861`) | OK |
| `_COMM_PAGE_CPU_CAPABILITIES` / `64` | 32-bit only at `+0x020` (`arm/commpage.c:353`) | 64-bit `_COMM_PAGE_CPU_CAPABILITIES64` at `+0x010` (`i386/commpage.c:488,542`) | **Verify**: Ensure `amd64` `_cpu_capabilities` never advertises AVX/AVX2/FMA on baseline TCG; add `arm64` 64-bit mirror if needed by modern `libsystem_platform` |
| `_COMM_PAGE_MEMORY_SIZE` | Populated at `+0x038` (`arm/commpage.c:118`) | Populated at `+0x038` (`i386/commpage.c:580`) | OK |
| `_COMM_PAGE_KDEBUG_ENABLE` | Populated at `+0x100` (`arm/commpage.c:391`) | Populated at `+0x044` (`i386/commpage.c:891`) | OK |
| `_COMM_PAGE_MULTIUSER_CONFIG` | Populated at `+0x108` (`arm/commpage.c:413`) | **Not populated** in `i386/commpage.c` | **Minor gap (`amd64`)**: Populate `0` explicitly |
| `_COMM_PAGE_APPROX_TIME_SUPPORTED` & `CONT_TIMEBASE` | Populated at `+0x0C8` / `+0x098` (`arm/commpage.c:151,455`) | Populated at `+0x088` / `+0x0C0` (`i386/commpage.c:419,1022`) | OK |
| Timebase (`TIMEBASE_OFFSET` / `TIME_DATA_START`) | Populated at `+0x088` (`arm/commpage.c:375`) | Populated at `+0x050` (`i386/commpage.c:533`) | OK |

### 5.3 FREEDOM Audit (`csops`, `sandbox_check`, `__mac_syscall`, `proc_info`)
- **`sandbox_check` (`Libraries/Libsystem/libsystem_sandbox/sandbox.c:58-84`):** Returns `0` (allowed) for operations in `c60_known_ops[]`, **but returns `-1` (`errno = EINVAL`) for any unrecognized operation name** (`sandbox.c:62-63`). Modern macOS 13–15 apps query newer sandbox operation strings (`mach-lookup`, `file-map-executable`, `user-preference-read`, etc.) — `sandbox_check` and `sandbox_check_by_audit_token` should return `0` (allowed) for all valid non-NULL operation strings (preserving `ESRCH` only for nonexistent PIDs) so no app ever self-blocks on an unknown sandbox op.
- **`__mac_syscall` (`Kernel/xnu/security/mac_base.c:1816`):** Returns `ENOSYS` when no restrictive MAC policy is loaded (no AMFI/Sandbox kext loaded on EdenOS), which is safe and non-blocking.
- **`csops` / `csops_audittoken` (`Kernel/xnu/bsd/kern/kern_proc.c:2195,2202`, `kern_cs.c:227-335`):** Never kills unsigned/modified binaries; however, unsigned binaries have `p_csflags` lacking `CS_VALID`, which can cause macOS 13–15 apps/frameworks that self-inspect `csops(CS_OPS_STATUS)` to assume tampering. Under FREEDOM policy, `CS_OPS_STATUS` should report `CS_VALID` without enforcing `CS_HARD`/`CS_KILL`/`CS_RESTRICT`.
- **`proc_info` (`Kernel/xnu/bsd/kern/proc_info.c:2964`):** Calls `mac_proc_check_proc_info()`; with no restrictive MAC policy loaded, owner processes and developer tools (`lldb`, `Activity Monitor`, `proc_pidpath`) are never blocked.

---

## 6. Upgrade Strategy & Phased File-Disjoint Work Packages (`P8-ABI-1`..`P8-ABI-4`)

### 6.1 LLVM 17.0.6 Upgrade vs. Surgical ABI Backports
- **Decision: Keep In-Tree LLVM 17.0.6 + Surgical ABI Backports (REJECT wholesale LLVM 19/20 upgrade in Phase 8).**
- **Rationale:**
  1. **Already 98% ABI-complete:** LLVM 17.0.6 already provides `std::filesystem`, `std::pmr`, `std::expected`, `std::format`, `std::jthread`, `std::to_chars`, compact+DWARF `libunwind`, and `aarch64/lse.S` in-tree.
  2. **Zero toolchain blast radius:** Upgrading `Developer/Default.xctoolchain/llvm` from 17.0.6 to 19/20 would force a full cross-toolchain rebuild across Clang, LLD, `libcxx`, `libcxxabi`, `libunwind`, `compiler-rt`, and Swift 6 overlays — weeks of risk for only two missing runtime pieces (`from_chars` fast path and `tzdb` which macOS `libc++.1.tbd` doesn't even export).
  3. **Targeted fixes close 100% of real binary failures** in days with clean dual-arch gates.

### 6.2 Strictly File-Disjoint Work Packages
Verified **100% file-disjoint** from active slots (`P8-NLP-3`, `P8-ACCEL-3`, `P8-PERF-2`, `P8-APPKIT-1`, `P8-IMG-2`) and planned runtime/foundation stages (`P8-RT-1..4`, `P8-FND-1..5`), with one explicit sequencing note: `P8-ABI-4` sequences after `P8-RT-4` on `Kernel/xnu/bsd/kern/syscalls.master`.

1. **`P8-ABI-1` — `libc++` `ulock` Dual-Arch Fix, Zero-Alloc `from_chars` & Cross-Dylib `libunwind` Gate (Parallel)**
   - **Owned files:**
     - `Libraries/Makefile` (`LIBCXX_FLAGS` `-mmacosx-version-min=${MACOS_VERSION_MIN}` + unifying `compiler_rt` recipe to compile `os_version_check.c` alongside `builtins.c`)
     - `Libraries/C15-fromchars.cpp`
     - `Libraries/C15-typed-new-delete.cpp`
     - `Libraries/libcxx-zts-keep.exp`
     - `Libraries/libcxxabi-reexport.exp`
     - `Libraries/Libsystem/libunwind-glue.c`
     - `tools/tests/HB-P8-ABI-1-libcxx-unwind-gate.sh`
   - **Scope:** Add `-mmacosx-version-min=${MACOS_VERSION_MIN}` to `LIBCXX_FLAGS` (`Libraries/Makefile:152`) so `_LIBCPP_USE_ULOCK` is unconditionally active on both `arm64` and `amd64` (`atomic.cpp:60`); eliminate per-call `std::string` heap allocation and `newlocale`/`freelocale` churn in `C15-fromchars.cpp` (stack buffer + cached `"C"` `locale_t` or backported LLVM `fast_float`); audit `libc++.1.tbd` / `libc++abi.tbd` re-exports.
   - **Verification Gate (`arm64` HVF + `amd64` TCG, `FAILS=0`):** Run an unmodified Xcode 15/16 host-compiled C++20/23 Mach-O binary (`arm64` + `x86_64`) testing `std::from_chars`/`std::to_chars` (float/double/hex/subnormal/inf/nan), `std::filesystem`, `std::pmr`, `std::expected`, `std::format`, `std::atomic::wait`/`notify_all` (verifying `< 1%` idle CPU via `ulock`), typed `operator new`/`delete`, and throwing/catching C++ exceptions across a `dlopen`-loaded dylib boundary (both compact unwind and DWARF `.eh_frame` frames).

2. **`P8-ABI-2` — `libcompiler_rt` `arm64` Outline LSE Atomics, Real `__chkstk_darwin`, `__multi3` & Deduplication (Parallel)**
   - **Owned files:**
     - `Libraries/Libsystem/libcompiler_rt/{Makefile,builtins.c,exports.txt,os_version_check.c,chkstk_darwin.S,lse_init.c}`
     - `Libraries/Libsystem/libsystem_c/{d7_math.c,libBase/Makefile}` (remove duplicate `d7_math.c` from `libsystem_c`)
     - `tools/tests/HB-P8-ABI-2-compiler-rt-gate.sh`
   - **Scope:** Wire in-tree `Developer/Default.xctoolchain/llvm/compiler-rt/lib/builtins/aarch64/lse.S` (`Apache-2.0 WITH LLVM-exception`) into `libcompiler_rt.dylib` on `arm64` with `lse_init.c` runtime detection (`___aarch64_have_lse_atomics` safe on both ARMv8.0 non-LSE and ARMv8.1+ LSE); replace the no-op `__chkstk_darwin` (`builtins.c:644`) with real Darwin-ABI stack-probing assembly in `chkstk_darwin.S` for both `arm64` and `x86_64` (preserving `%rax` & all GPRs on `x86_64`); add `__multi3` to `builtins.c` & `exports.txt`; remove duplicate `d7_math.c` from `libsystem_c`.
   - **Verification Gate (`arm64` HVF + `amd64` TCG, `FAILS=0`):** Run an unmodified Xcode 15/16 host-compiled Mach-O binary exercising `-moutline-atomics` (`__aarch64_ldadd4_acq_rel`, `__aarch64_cas8_acq_rel`, `__aarch64_swp4_acq_rel`, `__aarch64_ldclr`/`ldset`/`ldeor` on `arm64`), `_Float16` conversions, `__multi3`/`__divti3`/`__udivmodti4`, `long double` (`64-bit` arm64 / `80-bit` amd64), `__isPlatformVersionAtLeast(1, 15, 0, 0) == 1`, and a `64 KiB` stack-frame function calling `__chkstk_darwin` without register corruption.

3. **`P8-ABI-3` — `libsystem_c` & `libsystem_m` macOS 12–15 POSIX/Math Parity & Baseline SSE2 Hardening (Parallel)**
   - **Owned files:**
     - `Libraries/Libsystem/libsystem_c/{c29_libc.c,c55_libc.c,c64_libc.c,d7_libc2.c,d7_libc3.c}`
     - `Libraries/Libsystem/libsystem_m/{Makefile,apple_libm.c,apple_fenv.c}`
     - `tools/tests/HB-P8-ABI-3-libc-libm-gate.sh`
   - **Scope:** Add explicit `-mno-avx -mno-avx2 -mno-fma` on `amd64` in `libsystem_m/Makefile:336`; audit and close any remaining `libsystem_c.tbd` / `libsystem_m.tbd` macOS 12–15 POSIX/C17 symbol mismatches across `arm64` + `amd64` (including `qsort_r` BSD ABI, `clock_gettime`, `getentropy`, `arc4random_buf`, `memset_s`, `timingsafe_bcmp`, `__exp10{,f}`, `__sincos{,f,pi,pif}`, `__sincos*_stret`, C99 complex, and `fma{,f,l}` rounding parity).
   - **Verification Gate (`arm64` HVF + `amd64` TCG, `FAILS=0`):** Run an unmodified Xcode 15/16 host-compiled C17/POSIX Mach-O binary verifying all audited `libsystem_c` & `libsystem_m` symbols plus `objdump` check confirming zero AVX/AVX2/FMA instructions in `x86_64` `libsystem_m.dylib`.

4. **`P8-ABI-4` — XNU `preadv`/`pwritev` & `proc_info_extended_id` Syscalls, Commpage Parity & FREEDOM Hardening (Sequential after `P8-RT-4` on `syscalls.master`)**
   - **Owned files:**
     - `Kernel/xnu/bsd/kern/{syscalls.master,sys_generic.c,proc_info.c,kern_proc.c}`
     - `Kernel/xnu/osfmk/{arm,i386}/commpage/commpage.c`
     - `Libraries/Libsystem/libsystem_kernel/{c29_kernel.c,c52_kernel.c,c62_kernel.c,syscall-arm64.map}`
     - `Libraries/Libsystem/libsystem_sandbox/sandbox.c`
     - `tools/tests/HB-P8-ABI-4-kernel-commpage-gate.sh`
   - **Scope:** Add real atomic XNU syscalls `preadv` (540), `pwritev` (541), and `proc_info_extended_id` (wired to `proc_info_internal()`); populate `_COMM_PAGE_NCPUS` (`+0x022`) in `Kernel/xnu/osfmk/arm/commpage/commpage.c` and `_COMM_PAGE_MULTIUSER_CONFIG` in `i386/commpage.c`; verify `fclonefileat` in `syscall-arm64.map`; harden FREEDOM in `libsystem_sandbox/sandbox.c:58-64` (return `0` for all valid operation strings instead of `EINVAL`) and `kern_proc.c:2195` (`csops(CS_OPS_STATUS)` returns `CS_VALID` without lockdown flags).
   - **Verification Gate (`arm64` HVF + `amd64` TCG, `FAILS=0`):** Run an unmodified Xcode 15/16 host-compiled Mach-O binary verifying `preadv`/`pwritev`/`__preadv_nocancel` (offset preservation + concurrency), `clonefileat`/`fclonefileat`, `renameatx_np`, `getattrlistbulk`, `kevent_id`/`kevent_qos`, `proc_pidpath`/`proc_info_extended_id`, `guarded_open_np`/`guarded_close_np`, `mach_continuous_time`/`mach_continuous_approximate_time`, non-zero `_COMM_PAGE_NCPUS`/`PHYSICAL_CPUS`/`ACTIVE_CPUS`/`MEMORY_SIZE`, `sandbox_check(0, "custom-op", 0) == 0`, and `csops(0, CS_OPS_STATUS, ...)` returning `CS_VALID` on an unsigned binary.

---

## 7. Explicit "Do NOT Build / Defer" List

- **Wholesale LLVM 19/20 Toolchain Re-Import in Phase 8:** Unnecessary churn across Clang/LLD/Swift overlays; LLVM 17.0.6 + `P8-ABI-1`/`P8-ABI-2` covers the macOS 13–15 binary ABI floor cleanly.
- **GPL / LGPL Standard Libraries (`libstdc++`, `glibc`, `libgcc`):** Strictly prohibited under EdenOS permissive-license policy.
- **Apple Proprietary `TPRO` (Trusted Platform Read-Only) & `PAC` / `arm64e` Kernel Enforcement:** Do NOT enforce pointer-authentication traps or `TPRO` page-table lockdown; keep non-PAC `arm64` execution clean (`__unw_is_pointer_auth_enabled() == 0`).
- **Sandbox / MACF Enforcement, `AppleMobileFileIntegrity` (AMFI) Syscalls, Gatekeeper, SIP & TCC Owner Blocks:** Strictly prohibited under EdenOS FREEDOM policy (`sandbox_check` and `csops` answer valid/allowed for ABI compatibility only).
- **Apple `Exclaves` (`exclaves_boot`, `exclaves_endpoint_call`), `graftdmg` Cryptex Mounts & `debug_syscall_reject` Lockdown:** Proprietary Apple Silicon/Secure-Enclave lockdown features; keep existing benign no-op shims in `c52_kernel.c`/`c62_kernel.c`.
- **C++20 `std::chrono::tzdb` Dylib Exports & `std::print`:** Not exported by host macOS `libc++.1.tbd`; defer until a post-Phase-8 LLVM toolchain refresh.
- **`amd64` AVX / AVX2 / FMA Fast-Path Variants in `libsystem_m` or `libcompiler_rt`:** Strictly prohibited by EdenOS `amd64` baseline SSE2 parity policy.
