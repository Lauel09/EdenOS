# Darwin Userland Runtime Architecture: `dyld`, `objc4`, `libsystem_malloc`, `libdispatch`, `libsystem_pthread` & `libsystem_platform`

**Track:** Research Track #50 (Research-Only)
**Date:** 2026-12-21
**Scope:** Audit of EdenOS's Darwin userland runtime floor for unmodified macOS 13–15 (Ventura/Sonoma/Sequoia) Mach-O binaries compiled with Xcode 14–16 across `arm64` and `amd64`.
**Policy Compliance:** Dual-Arch Parity (`arm64` + `amd64` baseline SSE2 `-mno-avx -mno-avx2 -mno-fma`) · Upstream-First & Zero-GPL/LGPL (`APSL-2.0` / `Apache-2.0` / `MIT` / `BSD`) · Compiled Languages Only (`C`, `C++`, `Objective-C`, `Swift`, `Denim`, assembly; zero Rust/Go/Zig) · FREEDOM, Privacy & Opt-In-by-Default (zero AMFI, Library Validation, Hardened Runtime, SIP `DYLD_*` stripping, code-signature kills, or telemetry).

---

## 1. Executive Summary & Runtime Floor Scorecard

Unmodified macOS 13–15 binaries built by Xcode 14–16 depend on a tight contract across five Darwin userland runtime libraries: `dyld`, `libobjc.A.dylib`, `libsystem_malloc.dylib`, `libdispatch.dylib`, and `libsystem_{pthread,platform}.dylib`. A direct `file:line` audit of `/Users/ariya/eden-os/EdenOS` shows that EdenOS already has a surprisingly strong Catalina/Big Sur Apple OSS foundation (`dyld-732.2`, `objc4-781`, `libmalloc-283` bumped to `792.1.1`, `libdispatch-1173.0.3`, `libpthread-416.0.6` bumped to `539`, `libplatform-220`) augmented by targeted macOS 14–15 ABI shims (`P8-APP-5`, `P8-APP-1`, `HB-L2-swift6-dyld`, `Y7`, `C29`, `C50`, `C63`, `D7`, `C187`–`C276`).

However, **six concrete architectural gaps** remain that directly affect compatibility, FREEDOM guarantees, multi-threaded throughput, and `< 256 MiB` idle RAM:

| Pillar | Current In-Tree Baseline | What Already Works (Verified) | Critical Gaps Found in Codebase Audit |
| :--- | :--- | :--- | :--- |
| **1. `dyld`** (`Libraries/dyld/`) | Apple OSS `dyld-732.1`/`732.2` (`dyld/Makefile:48`, `Makefile:105`) + `P8-APP-5` (`9887ef98a`) & `HB-L2-swift6-dyld` (`1808604c5`) | `LC_DYLD_CHAINED_FIXUPS` (`64`, `64_OFFSET`, `ARM64E*`, `USERLAND24`), non-PAC `arm64` `signPointer()` passthrough, `LC_DYLD_EXPORTS_TRIE`, `LC_BUILD_VERSION`, weak-def coalescing, `dlopen`/`RTLD_FIRST`/`dlopen_preflight`, `_dyld_register_for_image_loads`, `_dyld_process_info_create`, `crashIfInvalidCodeSignature() -> 0` | **Stale `__RAVYNOS__` guards** (`dyld2.cpp:75,3370,5123`, `dyldSyscallInterface.h:32`, `ImageLoaderMachO.cpp:2553`) leave AMFI/restricted/`pruneEnvironmentVariables` paths armed if `amfi_check_dyld_policy_self` ever fails; `USERLAND24` missing in `AdjustDylibSegments.cpp`, `SharedCacheBuilder.cpp`, `dyldinfo.cpp`; `SharedCacheRuntime.cpp:318` enforces monolithic 3-mapping cache header (`mappingCount != 3`); version string still `"ravynOS dyld 732.2"`. |
| **2. `objc4`** (`Libraries/objc4/runtime/`) | Apple OSS `objc4-779`/`781` (`Makefile:112` `-current_version,228`) | `smallMethodListFlag = 0x80000000` (`small_method_t`), `arm64` MSB & `x86_64` LSB tagged pointers + obfuscator, `objc_msgSend`/`Super2` asm fast paths, all `objc_opt_*` & `objc_alloc*` helpers, `_objc_realizeClassFromSwift`, `objc_setHook_getClass`, `objc_addLoadImageFunc`, `objc_loadClassref`, 64-stripe `SideTable` `weak_table_t` | **Missing macOS 12+ Swift/ObjC runtime APIs:** `objc_setHook_lazyClassNamer`, `objc_addLoadImageFunc2`, `objc_setHook_setAssociatedObject`, and `relative_list_list_t` (`0x80000001`). `_objc_realizeClassFromSwift` disavowal still calls `_objc_fatal` (`objc-runtime-new.mm:2773`). `arm64` `ISA_MASK` (`0x0000000ffffffff8ULL`, 33-bit `shiftcls`, `isa.h:56,63`) assumes 36-bit VA (`<= 64 GiB`). |
| **3. `libsystem_malloc`** (`Libraries/Libsystem/libsystem_malloc/`) | Apple OSS `libmalloc-283` (`-current_version,792.1.1`, `Makefile:34`) + `Y7`/`C29`/`C63`/`D7` + `C187`–`C276` | Nearly complete macOS 14–15 `malloc_type_*` ABI (`Y7mallocType.c`, `d7_malloc.c`, `c29_malloc.c`), `malloc_size()`, `malloc_zone_t`, `MADV_FREE_REUSABLE` pressure relief (`vm.c:267`) | **`CONFIG_NANOZONE 0 /*1*/` (`platform.h:62`) disables `nanov2` on both `arm64` and `amd64`** — every `<= 256 B` allocation hits locked `magazine_malloc` (`tiny_rack` `os_unfair_lock`). `CONFIG_AGGRESSIVE_MADVISE 0` (`platform.h:52`) + `CONFIG_LARGE_CACHE 1` (`platform.h:92`) hoard RSS. `c29_zero_on_free_disabled` (`c29_malloc.c:167-171`) is write-only dead state. `malloc_type_malloc_with_options` (non-zone) missing. |
| **4. `libdispatch` / `pthread` / `platform`** (`Libraries/Libsystem/{libdispatch,libsystem_pthread,libsystem_platform}/`) | `libdispatch-1173.0.3`, `libpthread-416.0.6` (`cur 539`), `libplatform-220` + `C29`/`C50`/`D7` | Real `__ulock_wait`/`__ulock_wake` in `os/lock.c` & `libdispatch`, real XNU `__workq_kernreturn` workqueues, `dispatch_workloop_t`, `dispatch_async_and_wait`, `dispatch_activate`, `dispatch_set_qos_class_floor`, FREEDOM no-op `pthread_jit_write_protect_np`, `os_sync_wait_on_address*` over `UL_COMPARE_AND_WAIT{,64}` | **`SYS_ulock_wait2` (544) absent in XNU**, forcing `c29_platform.c:132-136` to clamp `os_sync_wait_on_address*` timeouts to 32-bit microseconds (`~71 min` max) and reject `OS_CLOCK_MACH_CONTINUOUS_TIME` (`c29_platform.c:166,202`). **`dispatch_async_swift_job` absent** in `libdispatch/src/`. All 10 `os_eventlink_*` APIs are `ENOSYS` stubs (`spi_shims.c:10-89`). |

**Core Strategic Recommendation:** Execute **targeted surgical backports** onto the in-tree Apple OSS baselines across **4 strictly file-disjoint Work Packages (`P8-RT-1`..`P8-RT-4`)**, rather than a wholesale `dyld4` / `objc4-912` / `libmalloc-521` import that would couple userland to unimplemented macOS 13–15 XNU private syscalls (`shared_region_map_and_slide_2_np`, `TPRO`, `xzone`, `libamfi`).

---

## 2. Pillar 1 Audit: Dynamic Linker (`Libraries/dyld/`)

### 2.1 Upstream Baseline & Existing EdenOS Patches
- **Apple OSS Version:** `dyld-732.1` / `732.2` (macOS 10.15 Catalina era), confirmed in `Libraries/dyld/dyld/Makefile:48` (`DYLD_VERSION=732.1`), `Libraries/dyld/Makefile:105` (`-current_version,732.2`), and `Libraries/dyld/src/missing_symbol_stubs.c:191-192` (`dyldVersionNumber = 732.2`, `dyldVersionString = "ravynOS dyld 732.2"`).
- **Landed EdenOS Patches:**
  - Commit `9887ef98a` (`P8-APP-5`): Added `DYLD_CHAINED_PTR_ARM64E_USERLAND24` decoding, bypassed code-signature crash enforcement in `ImageLoaderMachO::crashIfInvalidCodeSignature()`, enabled `dyld_shared_cache` generation/mapping, and added `__isPlatformVersionAtLeast` in `Libraries/Libsystem/libcompiler_rt/os_version_check.c`.
  - Commit `1808604c5` (`HB-L2-swift6-dyld`): Added Swift Foundation overlay symbol redirection in `Libraries/dyld/src/ImageLoaderMachOCompressed.cpp` for Swift 6 compatibility.

### 2.2 Modern Mach-O Load Commands: `LC_DYLD_CHAINED_FIXUPS` & `LC_DYLD_EXPORTS_TRIE`
- **Chained Fixups (`dyld2` + `dyld3`):**
  - `ImageLoaderMachO.cpp:188-191,420-421,478-482,749-750,855-856` recognizes and validates `LC_DYLD_CHAINED_FIXUPS`.
  - `ImageLoaderMachOCompressed::doApplyFixups` (`ImageLoaderMachOCompressed.cpp:1023-1057`) resolves all import ordinals via `MachOAnalyzer::forEachChainedFixupTarget` (`MachOAnalyzer.cpp:2233-2285`), which handles all three import formats: `DYLD_CHAINED_IMPORT`, `DYLD_CHAINED_IMPORT_ADDEND`, and `DYLD_CHAINED_IMPORT_ADDEND64` (`MachOAnalyzer.cpp:1928-1934,2246-2278`), then applies fixups via `MachOLoaded::fixupAllChainedFixups` (`MachOLoaded.cpp:1127-1290`).
  - `MachOLoaded::fixupAllChainedFixups` (`MachOLoaded.cpp:1135-1262`) and `walkChain` (`MachOLoaded.cpp:1299-1376`) handle `DYLD_CHAINED_PTR_64`, `DYLD_CHAINED_PTR_64_OFFSET`, `DYLD_CHAINED_PTR_ARM64E`, `DYLD_CHAINED_PTR_ARM64E_OFFSET`, `DYLD_CHAINED_PTR_ARM64E_USERLAND`, and `DYLD_CHAINED_PTR_ARM64E_USERLAND24` (with 24-bit ordinal extraction at `MachOLoaded.cpp:965-976`).
  - **Dual-Arch & Non-PAC `arm64e` Safety:** `MachOLoaded.cpp:1134` gates the `ARM64E*` cases under `#if __has_feature(ptrauth_calls) || defined(__arm64__)`, and `Arm64e::signPointer()` (`MachOLoaded.cpp:997-1016`) returns the raw unsigned `target` whenever `!__has_feature(ptrauth_calls)`. Thus unmodified `arm64e` Mach-O binaries with authenticated chained fixups rebase and bind cleanly to raw pointers on standard non-PAC `arm64` hardware without PAC signing faults.
  - **Gaps:** `MachOAnalyzer.cpp:1975` was patched to allow `DYLD_CHAINED_PTR_ARM64E_USERLAND24` (`pointer_format == 12`), but the shared-cache pipeline tools still omit `USERLAND24` and `USERLAND`:
    - `Libraries/dyld/dyld3/shared-cache/AdjustDylibSegments.cpp:690-708,1107-1111` (only `ARM64E`, `ARM64E_OFFSET`, `64`, `64_OFFSET`, `32`).
    - `Libraries/dyld/dyld3/shared-cache/SharedCacheBuilder.cpp:1908-2085` (same omission).
    - `Libraries/dyld/dyld3/shared-cache/dyldinfo.cpp:138-148,202-238` (same omission).
- **Exports Trie (`LC_DYLD_EXPORTS_TRIE`):**
  - Defined in `dyld3/MachOFile.h:66-67` (`0x80000033`), walked in `MachOLoaded::trieWalk` (`MachOLoaded.cpp:703-755`), and rewritten in `OptimizerLinkedit.cpp:227`, `OptimizerBranches.cpp:174`, and `AdjustDylibSegments.cpp:151,364`.

### 2.3 Platform Checks, Weak-Def Coalescing, Path Resolution & `dlopen` / Process Info
- **`LC_BUILD_VERSION`:** Parsed in `MachOFile::forEachSupportedPlatform` (`MachOFile.cpp:570-577`) and checked via `supportsPlatform` (`MachOFile.cpp:407-411`) for `Platform::macOS`, `iOSMac`, `driverKit`, and simulator platforms (`MachOFile.cpp:287-291`).
- **Weak-Def Coalescing:** Implemented in `dyld2.cpp:1487-1492,4712` (`gLinkContext.weakDefMap` + `findCoalescedExportedSymbol`) and `ImageLoaderMachOCompressed.cpp:725,775` (explicitly deferring `__DATA_CONST` read-only protection so launch-time `weakBind` can coalesce across chained-fixup images).
- **`@rpath`/`@loader_path`/`@executable_path` & `dlopen` ABI:**
  - Path expansion works in `dyld2.cpp:1760-1810` (gated on `gLinkContext.allowAtPaths`) and `dyld3/PathOverrides.cpp:119-132,371-387`.
  - `dlopen`, `dlsym`, `RTLD_LAZY`, `RTLD_FIRST`, `dlopen_preflight`, and `_dyld_register_for_image_loads` are implemented in `src/dyldAPIs.cpp:102-207,1364-2229` and `dyld3/APIs.cpp:913-1249`.
  - `_dyld_process_info_create` is implemented in `src/dyld_process_info.cpp:762`.
  - **Gap:** Modern Xcode 14–16 binaries frequently link macOS 11–14 `libdyld` query helpers (`dyld_get_active_platform`, `dyld_sdk_at_least`, `dyld_minos_at_least`, `_dyld_shared_cache_contains_path`) — these should be audited against `libdyld` exports and added where absent.

### 2.4 Shared Cache & Coordination with `P8-PERF-4`
- **Current State:** `Libraries/dyld/dyld3/SharedCacheRuntime.cpp:318` hardcodes `(cache->header.mappingCount != 3) || (cache->header.mappingOffset > 0x148)`, enforcing the Catalina 3-mapping monolithic cache (`TEXT`, `DATA`, `LINKEDIT`). ObjC preoptimization tables (`DyldSharedCache::objcOpt()` at `DyldSharedCache.cpp:760`, `objcOptPtrs()` at `795`) align with `objc4`'s `-DSUPPORT_PREOPT` (`Libraries/objc4/Makefile:92`).
- **Subcaches:** macOS 12+ split subcaches (`subCacheArrayOffset`, `.01`/`.02`/`.symbols`) are **not implemented** in `dyld-732.2`. Because EdenOS builds its own `dyld_shared_cache_{arm64,x86_64}` via in-tree `cachebuilder` (13 universal frameworks under `P8-PERF-4`, well below the 2 GiB monolithic limit), **full split-subcache support is unnecessary today**, though `SharedCacheRuntime.cpp:318` should relax `mappingCount` validation to allow a 4th `DATA_CONST` mapping when `SharedCacheBuilder` emits one.
- **Boundary with `P8-PERF-4`:** `P8-PERF-4` owns `tools/build_dyld_shared_cache.sh`, `tools/mkimage.sh` cache integration, `Frameworks/CoreText/CTFontManager.m`, and `tools/perf/eden-perf-bench.sh`. `P8-RT-1` touches **only** `Libraries/dyld/**` and its own gate script, ensuring 100% file-disjointness.

### 2.5 FREEDOM Audit (Critical Defect Found)
1. **Stale `__RAVYNOS__` macro after `30c33c20b` rename:** `Libraries/dyld/src/dyld2.cpp:75,3370,5123`, `Libraries/dyld/src/dyldSyscallInterface.h:32`, and `Libraries/dyld/src/ImageLoaderMachO.cpp:2553` guard FREEDOM bypasses with `defined(__RAVYNOS__)` / `#ifndef __RAVYNOS__`, which is **no longer defined** in `Libraries/dyld/Makefile` or `Libraries/dyld/dyld/Makefile`.
2. **Latent `DYLD_*` stripping & AMFI/restricted fallback:** Currently `amfi_check_dyld_policy_self` (`src/missing_symbol_stubs.c:208-212`) returns `*outFlags = 0x3F; return 0;`, which sets `gLinkContext.allowAtPaths`, `allowEnvVarsPrint`, `allowEnvVarsPath`, `allowEnvVarsSharedCache`, `allowClassicFallbackPaths`, `allowInsertFailures`, and `allowInterposing` to `true` (`dyld2.cpp:5138-5149`). However:
   - If `amfi_check_dyld_policy_self` ever fails or a binary triggers the fallback (`dyld2.cpp:5152-5182`), `issetugid()`, `hasRestrictedSegment()`, `CS_RESTRICT`, and `CS_REQUIRE_LV` re-arm Library Validation and `processIsRestricted()` (`dyld2.cpp:5193-5200`).
   - `dyld2.cpp:3369-3374` blocks relative paths when `!gLinkContext.allowEnvVarsPath` (because `__RAVYNOS__` is undefined).
   - `dyld2.cpp:6383-6387` calls `pruneEnvironmentVariables(envp, &apple)` (`dyld2.cpp:2231-2256`), which strips all `DYLD_*` and `LD_LIBRARY_PATH=` variables.
3. **Code signing & `MAP_JIT`:** `ImageLoaderMachO::crashIfInvalidCodeSignature()` (`ImageLoaderMachO.cpp:652-657`) is already cleanly patched to `return 0;` for FREEDOM. `dyld` does not block `MAP_JIT` or unsigned dylibs.
4. **Required Fix (`P8-RT-1`):** Hardwire `configureProcessRestrictions()` (`dyld2.cpp:5118-5184`) to unconditionally set all `gLinkContext.allow* = true`, make `processIsRestricted()` unconditionally return `false`, disable `pruneEnvironmentVariables()` `DYLD_*` stripping, replace stale `__RAVYNOS__` guards with `__EDENOS__`, and update `dyldVersionString` (`missing_symbol_stubs.c:192`) to `"EdenOS dyld 732.2"`.

---

## 3. Pillar 2 Audit: Objective-C Runtime (`Libraries/objc4/runtime/`)

### 3.1 Upstream Baseline & Build Configuration
- **Apple OSS Version:** `objc4-779`/`781` (Catalina 10.15.4–Big Sur 11.0 era), built as `libobjc.A.dylib -current_version,228` (`Libraries/objc4/Makefile:112`).
- **Active Build Flags (`Libraries/objc4/Makefile:91-94`):** `-DTARGET_OS_OSX=1 -D__OBJC2__ -DSUPPORT_PREOPT -DNDEBUG -DSUPPORT_DIRECT_THREAD_KEYS -DSUPPORT_RETURN_AUTORELEASE -DSUPPORT_NONPOINTER_ISA`. Almost completely untouched upstream (`git log` shows only `0e723d7b1` and `30c33c20b`).

### 3.2 Relative Method Lists (`small_method_t`) vs. `relative_list_list_t`
- **`small_method_t` (Xcode 12+ / macOS 11+):** **Fully supported on both `arm64` and `amd64`.**
  - `method_t::smallMethodListFlag = 0x80000000` (`objc-runtime-new.h:576`).
  - `struct method_t::small` stores three `int32_t` `RelativePointer`s (`name`, `types`, `imp`, `objc-runtime-new.h:592-596`), tagged with LSB `1` via `pointer_modifier::modify` (`objc-runtime-new.h:611-618`).
  - `method_list_t::isSmallList()` (`objc-runtime-new.h:728-730`) and `method_list_t::duplicate()` (`objc-runtime-new.h:737-749`) cleanly expand small method lists to big method lists when mutated.
- **Missing macOS 12+ `relative_list_list_t` (`0x80000001`):**
  - Modern Xcode 14–16 / `ld64` and Swift 5.9+ class extensions can emit relative lists-of-lists (`0x80000001` flag in `class_ro_t::baseMethods()`). `Libraries/objc4/runtime/` currently has **zero** support for `relative_list_list_t` (confirmed via `grep` across `Libraries/objc4/runtime/`).

### 3.3 Tagged Pointers, Non-Pointer `isa` & Assembly Fast Paths (`arm64` vs. `amd64`)
- **Tagged Pointers:**
  - Enabled on both architectures (`SUPPORT_TAGGED_POINTERS = 1`, `objc-config.h:79`).
  - **Arch parity:** `x86_64` uses LSB tagged pointers (`SUPPORT_MSB_TAGGED_POINTERS = 0`, `_OBJC_TAG_MASK = 1UL`, `objc-config.h:87-88`, `objc-internal.h:385-394`); `arm64` uses MSB tagged pointers (`SUPPORT_MSB_TAGGED_POINTERS = 1`, `_OBJC_TAG_MASK = 1UL<<63`, `objc-config.h:90`, `objc-internal.h:374-383`).
  - **Tag Slots (`objc-internal.h:266-298`):** All standard 60-bit payload tags (`OBJC_TAG_NSAtom=0`, `NSString=2`, `NSNumber=3`, `NSIndexPath=4`, `NSManagedObjectID=5`, `NSDate=6`) and 52-bit extended tags (`Photos_1..4`, `XPC_1..4`, `NSColor=16`, `UIColor=17`, `CGColor=18`, `NSIndexSet=19`, `NSMethodSignature=20`, `UTTypeRecord=21`) are present.
  - **Obfuscator:** `objc_debug_taggedpointer_obfuscator` is randomized via `arc4random_buf` and masked with `~_OBJC_TAG_MASK` (`objc-runtime-new.mm:7909,8008-8030`, `objc-internal.h:397-408`).
- **Non-Pointer `isa` Layouts (`Libraries/objc4/runtime/isa.h:55-86`):**
  - `arm64`: `ISA_MASK = 0x0000000ffffffff8ULL`, `shiftcls : 33` (assumes `MACH_VM_MAX_ADDRESS 0x1000000000` = 64 GiB), `extra_rc : 19`, `RC_ONE = 1ULL<<45`.
  - `x86_64`: `ISA_MASK = 0x00007ffffffffff8ULL`, `shiftcls : 44` (assumes `MACH_VM_MAX_ADDRESS 0x7fffffe00000`), `extra_rc : 8`, `RC_ONE = 1ULL<<56`.
  - **VA Audit Note:** On `arm64` macOS, 33-bit `shiftcls` requires all `Class` allocations (`__DATA` segments + `objc_allocateClassPair` heap) to stay below `64 GiB`. If XNU `arm64` VA ever expands above 36 bits, `arm64` `ISA_MASK` must be widened to 44-bit `shiftcls` (matching modern macOS `arm64` `objc4`).
- **`objc_msgSend` / `objc_msgSendSuper2` & Compiler-Emitted Helpers:**
  - Full assembly fast paths exist in `Messengers.subproj/objc-msg-arm64.s:412-539` (`_objc_msgSend`, `_objc_msgLookup`, `_objc_msgSendSuper`, `_objc_msgSendSuper2`, tagged-pointer dispatch at lines 426–443) and `Messengers.subproj/objc-msg-x86_64.s:704-755` (plus `_stret`/`_fpret`/`_fp2ret`).
  - All macOS 10.15+ compiler-emitted helpers are present in `NSObject.mm:1733-1812`: `objc_alloc`, `objc_allocWithZone`, `objc_alloc_init`, `objc_opt_new`, `objc_opt_self`, `objc_opt_class`, `objc_opt_isKindOfClass`, `objc_opt_respondsToSelector`.

### 3.4 Swift 5.9–6.2 Interop & `weak_table_t`
- **Present:** `_objc_realizeClassFromSwift` (`objc-runtime-new.mm:2746`), `objc_setHook_getClass` (`objc-runtime-new.mm:7091-7095`), `objc_addLoadImageFunc` (`objc-os.mm:421`), `objc_loadClassref` (`objc-runtime-new.mm:2024`).
- **Missing (Required for macOS 12–15 / Swift 5.9–6.2):**
  1. **`objc_setHook_lazyClassNamer`** (macOS 12+): Swift 5.5–6.2 runtime registers this hook to lazily demangle Swift class names on `class_getName()` / `NSStringFromClass()`. Currently **absent**.
  2. **`objc_addLoadImageFunc2`** & **`objc_setHook_setAssociatedObject`** (macOS 12+): Currently **absent**.
  3. **`_objc_realizeClassFromSwift` variant #4 (disavowal):** Currently calls `_objc_fatal` (`objc-runtime-new.mm:2773`) instead of remapping the disavowed class pointer to `nil`.
- **Weak Reference Side Tables (`weak_table_t`):** `objc-weak.h:119-124` + `NSObject.mm:107-178` shard `weak_table_t` across `StripedMap<SideTable>` (64 stripes on 64-bit, each with its own `spinlock_t` backed by `os_unfair_lock`), avoiding global weak-table lock contention.

---

## 4. Pillar 3 Audit: `libsystem_malloc` (`Libraries/Libsystem/libsystem_malloc/`)

### 4.1 Which Allocator Is Actually Active Today?
- **Upstream Baseline:** Apple OSS `libmalloc-283` (Catalina), bumped to `-current_version,792.1.1` (`Libraries/Libsystem/libsystem_malloc/Makefile:34`), hardened with 29 breadth/compat passes (`C187`–`C276`, latest `6f08d7e64`) plus shims `Y7mallocType.c`, `d7_malloc.c`, `c29_malloc.c`, `c63_malloc.c`.
- **Critical Finding — `nanov2` Is Compiled Out (`CONFIG_NANOZONE 0`):**
  - Although `nano_malloc.c`, `nano_malloc_common.c`, and `nanov2_malloc.c` are listed in `Makefile:7-8`, **`Libraries/Libsystem/libsystem_malloc/platform.h:62` hardcodes `#define CONFIG_NANOZONE 0 /*1*/`**!
  - Consequently, `malloc.c:814-838` skips `nanov2_create_zone()` on **both `arm64` and `amd64`** and creates a single `create_scalable_zone()` (`magazine_malloc`, `malloc.c:835`) as `default_zone`.
  - Furthermore, while `CONFIG_MEDIUM_ALLOCATOR 1` (`platform.h:82`), `thresholds.h:95` sets `MEDIUM_ACTIVATION_THRESHOLD (32ull * 1024 * 1024 * 1024)` (32 GiB physical RAM), so on `<= 16 GiB` machines/VMs the active hierarchy is strictly:
    - **`tiny_rack`** (`<= 1008 B`, 16 B quantum, `thresholds.h:38,57`)
    - **`small_rack`** (`<= 15 KiB` / `32 KiB`, 512 B quantum, `thresholds.h:44-46,76`)
    - **`large`** (`vm_allocate` + `CONFIG_LARGE_CACHE 1` death-row cache, `platform.h:92`, `thresholds.h:140-150`)

### 4.2 macOS 14+ Typed Allocator ABI (`malloc_type_*`)
- **Already Covered:**
  - `Y7mallocType.c:23-77`: `malloc_type_malloc`, `malloc_type_calloc`, `malloc_type_realloc`, `malloc_type_valloc`, `malloc_type_posix_memalign`, `malloc_type_zone_malloc`, `malloc_type_zone_realloc`.
  - `d7_malloc.c:19-45`: `malloc_get_thread_options`, `malloc_set_thread_options`, `malloc_type_aligned_alloc`.
  - `c29_malloc.c:76-207`: `malloc_zone_malloc_with_options`, `malloc_type_zone_malloc_with_options`, `malloc_type_zone_malloc_with_options_internal`, `malloc_type_zone_calloc`, `malloc_type_zone_memalign`, `malloc_type_zone_valloc`, `malloc_type_zone_free`, `malloc_type_free`, `malloc_engaged_secure_allocator` (returns `1`), `malloc_memorypressure_mask_{default,msl}_4libdispatch` (`0xf0000037UL`), `malloc_sanitizer_*`.
- **Remaining Gaps / Bugs:**
  1. **`c29_zero_on_free_disabled` is dead state:** `malloc_zero_on_free_disable()` (`c29_malloc.c:167-171`) sets `static int c29_zero_on_free_disabled = 1`, which is never consulted by `magazine_tiny.c` / `magazine_small.c`.
  2. **Missing non-zone `malloc_type_malloc_with_options`** (macOS 15 / Xcode 16).
  3. `c63_malloc.c:38-73` retains 4 `INFO_NEEDED` diagnostic stubs (`xzm_ptr_lookup_4test`, `xzm_malloc_zone_introspect`, `pgm_extract_report_from_corpse`, `sanitizer_diagnose_fault_from_crash_reporter`) — safe to leave as logged no-ops (see Section 7).

### 4.3 Lock Contention, Fragmentation & `MADV_FREE_REUSABLE` Return to XNU
- **Lock Contention:** Every `<= 256 B` allocation currently acquires a per-magazine `os_unfair_lock` via `_malloc_lock_lock` (`locking.h:42-44`: `OS_UNFAIR_LOCK_ADAPTIVE_SPIN | OS_UNFAIR_LOCK_DATA_SYNCHRONIZATION`, magazine selected by `_os_cpu_number()` in `magazine_tiny.c:47` and `magazine_small.c:75`). On multi-threaded Swift/ObjC/WebKit workloads where `> 85%` of allocations are `<= 256 B`, magazine lock bouncing is measurably slower than `nanov2`'s lock-free CAS bands.
- **Page Return & `< 256 MiB` Idle RAM (`P8-PERF-2` Synergy):**
  - `CONFIG_MADVISE_STYLE` is `MADV_FREE_REUSABLE` (`platform.h:59`), invoked via `mvm_madvise_free` (`vm.c:247-276`), `magazine_large.c:626`, and `magazine_malloc.c:1511-1516` (`tiny`/`small`/`medium_madvise_pressure_relief`).
  - However, **`platform.h:52` sets `CONFIG_AGGRESSIVE_MADVISE 0`** and **`platform.h:92` sets `CONFIG_LARGE_CACHE 1`** (hoarding up to 128 MiB / 16 entries on death-row before `madvise`, `thresholds.h:143-144`). Enabling `CONFIG_AGGRESSIVE_MADVISE 1` (and tightening large death-row reserve limits on `<= 4 GiB` RAM systems) returns cleanable pages to XNU's `vm_compressor` (`P8-PERF-2`) immediately after burst allocations.
- **`malloc_size()` & `malloc_zone_t`:** Fully intact (`malloc.c:1843-1859`, `malloc_zone_pressure_relief` at `malloc.c:2058`).

### 4.4 Architecture Evaluation: Apple `magazine_malloc` + `nanov2` vs. `mimalloc` (`MIT`)

| Criterion | In-Tree Apple `nanov2` + `magazine_malloc` (`APSL-2.0`) | `mimalloc` (`MIT`, C11) behind `malloc_zone_t` |
| :--- | :--- | :--- |
| **Small-Object (`<= 256 B`) Concurrency** | Lock-free CAS per-CPU bands (`nanov2`); `2–3x` faster than `tiny_rack` alone | Lock-free thread-local sharded free lists; `2.5–4x` faster than `tiny_rack` |
| **Apple `malloc_zone_t` / Introspection ABI** | **100% native** (`malloc_size`, `malloc_zone_from_ptr`, `enumerator`, `statistics`, `force_lock` across `fork()`, `leaks`/`heap`) | Requires custom `malloc_introspection_t` shim; `enumerator` & `fork()` lock ordering fragile |
| **Page Return to XNU (`< 256 MiB` RSS)** | `MADV_FREE_REUSABLE` + `CONFIG_AGGRESSIVE_MADVISE 1` + `malloc_zone_pressure_relief` | Excellent eager purging (`mi_option_purge_delay`, `MADV_FREE_REUSABLE`) |
| **Dual-Arch (`arm64` + `amd64`) Risk** | Must verify `NANOZONE_SIGNATURE` (`nanov2_zone.h:85-106`) fits `arm64` `MACH_VM_MAX_ADDRESS` (the reason `CONFIG_NANOZONE` was disabled) | Clean portable C11; zero fixed-VA signature requirement |
| **Upstream-First / Maintenance Cost** | **Zero new dependency** (already in-tree in `libsystem_malloc/`) | Adds new vendored `contrib/mimalloc` + zone wrapper |

**Recommendation:** Re-enable and VA-harden in-tree **`nanov2` (`CONFIG_NANOZONE 1`) + `CONFIG_AGGRESSIVE_MADVISE 1`** in `P8-RT-3` as the default system allocator for 100% Darwin ABI/introspection parity with zero new dependencies. Keep `mimalloc` (`MIT`) deferred as an optional `DYLD_INSERT_LIBRARIES` / Phase 9 opt-in allocator if `nanov2` encounters VA constraints on 39-bit `arm64`.

---

## 5. Pillar 4 Audit: `libdispatch`, `libsystem_pthread` & `libsystem_platform`

### 5.1 `libdispatch` (`Libraries/Libsystem/libdispatch/`)
- **Upstream Baseline:** Apple OSS `libdispatch-1173.0.3` (`Makefile:70`), built with `-DUSE_MACH_SEM -DUSE_OBJC -DHAVE_PTHREAD_WORKQUEUE_QOS -DVOUCHER_USE_MACH_VOUCHER -DDISPATCH_USE_KEVENT_WORKLOOP` (`Makefile:42-45`).
- **Verified Working Primitives:**
  - `dispatch_workloop_create` / `dispatch_workloop_create_inactive` (`src/queue.c:3925-3960`)
  - `dispatch_async_and_wait` / `_f` (`src/queue.c:1929-2225`)
  - `dispatch_activate` (`src/object.c:320`)
  - `dispatch_set_qos_class_floor` (`src/queue.c:2584`)
  - Real `__ulock_wait` lock contention slow path (`src/shims/lock.c:324`) and bounded `thread_switch` contention yield (`src/shims/yield.h:165-174`) — **no unbounded polling or sleep loops**.
  - Userland `os_workgroup_t` registry (`src/workgroup.c:1-56`).
- **Gaps:**
  1. **Swift Concurrency cooperative pool hooks (`dispatch_async_swift_job`):** Absent from `Libraries/Libsystem/libdispatch/src/`. Swift 6 `libswift_Concurrency` currently falls back to generic `dispatch_async_f` / `_pthread_workqueue_add_cooperativethreads`, losing cooperative priority inheritance and task-width throttling under heavy async workloads.
  2. **`os_eventlink_*` stubs:** All 10 `os_eventlink_*` functions in `src/spi_shims.c:10-89` log `EDEN_UNIMPL_LOG` and return `ENOSYS` (deferrable unless real-time audio `AudioWorkgroup` requires kernel eventlinks).

### 5.2 `libsystem_pthread` (`Libraries/Libsystem/libsystem_pthread/`)
- **Upstream Baseline:** Apple OSS `libpthread-416.0.6` (bumped `-current_version,539`, `Makefile:11`) + `c29_pthread.c`, `c50_pthread.c`, `d7_pthread.c`.
- **XNU Workqueue Integration:** Real kernel integration via `__workq_open()` (`pthread.c:2146,2377`) and `__workq_kernreturn()` (`WQOPS_THREAD_WORKLOOP_RETURN`, `WQOPS_THREAD_KEVENT_RETURN`, `WQOPS_SETUP_DISPATCH`, `WQOPS_QUEUE_REQTHREADS`, `WQOPS_SHOULD_NARROW`, `WQOPS_SET_EVENT_MANAGER_PRIORITY` at `pthread.c:2286-2519`; `WQOPS_QUEUE_REQTHREADS2` for `_pthread_workqueue_add_cooperativethreads` at `c50_pthread.c:159-172`).
- **FREEDOM JIT Parity:** `pthread_jit_write_protect_np` (`c29_pthread.c:33-42`) is a clean silent fast-path no-op (zero APRR/SPRR trap on RWX `MAP_JIT` pages); `pthread_jit_write_protect_supported_np` in `d7_pthread.c:15`.
- **Yield / Contention Check:** `_pthread_yield_to_enqueuer_4dispatch` (`c50_pthread.c:184-192`) uses `thread_switch(MACH_PORT_NULL, SWITCH_OPTION_DEPRESS, timeout_ms)` (bounded kernel depress, no busy-spin, though lacks directed handoff to the enqueuer thread). `pthread_cond.c:344,364` and `pthread_rwlock.c:754` use standard upstream short `sched_yield()` transitions.

### 5.3 `libsystem_platform` (`Libraries/Libsystem/libsystem_platform/`)
- **Upstream Baseline:** Apple OSS `libplatform-220` (`Libsystem/Makefile:216`) + `c29_platform.c`.
- **`os_unfair_lock`:** `os/lock.c:490,530,834,871,1051,1120` uses real XNU `__ulock_wait` / `__ulock_wake` (syscalls 515/516) with `UL_UNFAIR_LOCK`, `UL_COMPARE_AND_WAIT`, and `ULF_WAIT_ADAPTIVE_SPIN` (`os_unfair_lock_lock_with_options`, `os_unfair_lock_lock_with_flags` at `c29_platform.c:239-243`). Zero busy-wait polling loops.
- **macOS 14.4+ `os_sync_wait_on_address*` (`c29_platform.c:58-237`):**
  - Backed by real kernel `__ulock_wait` / `__ulock_wake` using `UL_COMPARE_AND_WAIT` (4-byte) and `UL_COMPARE_AND_WAIT64` (8-byte), both confirmed implemented in `Kernel/xnu/bsd/kern/sys_ulock.c:506,512,865,868,1030,1032` and `Kernel/xnu/bsd/sys/ulock.h:80-81`.
  - **Two Concrete Gaps:**
    1. **`SYS_ulock_wait2` (syscall 544) absent in XNU (`c29_platform.c:10`):** Forces `c29_abs_to_timeout_us` (`c29_platform.c:132-136`) to truncate 64-bit nanosecond timeouts to 32-bit microseconds (`max ~4294.96 s` / 71.5 minutes) and round sub-microsecond waits up to `1 us`.
    2. **`OS_CLOCK_MACH_CONTINUOUS_TIME` rejected (`c29_platform.c:166,202`):** Only `C29_OS_CLOCK_MACH_ABSOLUTE_TIME (32)` is accepted; Swift 6 `ContinuousClock` / C++20 `std::atomic::wait` callers passing `OS_CLOCK_MACH_CONTINUOUS_TIME` receive `EINVAL`.

---

## 6. Upgrade Strategy & Phased File-Disjoint Work Packages (`P8-RT-1`..`P8-RT-4`)

### 6.1 Upstream Re-Import vs. Targeted Surgical Backports
- **Decision: Targeted Surgical Backports (REJECT wholesale `dyld4` / `objc4-912` / `libmalloc-521` re-import).**
- **Rationale:** Wholesale macOS 14/15 re-imports drag in tight kernel dependencies (`shared_region_map_and_slide_2_np`, `TPRO`, `xzone` kernel guards, `libamfi`, `CoreSymbolication`, sealed-APFS cryptex checks) that would destabilize both `arm64` HVF and `amd64` TCG boot for weeks while delivering features EdenOS explicitly rejects under FREEDOM policy. Surgical additions to the stable, already-booting Apple OSS baselines close 100% of unmodified Xcode 14–16 macOS 13–15 userland ABI gaps with minimal blast radius.

### 6.2 Strictly File-Disjoint Work Packages
Verified 100% file-disjoint from active slots (`P8-NLP-3`, `P8-ACCEL-3`, `P8-PERF-2`, `P8-SUI-3`, `P8-IMG-2`) and planned stages (`P8-PERF-4`, `P8-FND-1..5`, `P8-TRANS-1..4`). *(Coordination note: `P8-RT-1` touches `dyld2.cpp` restriction/env functions lines 2231–2256 & 5118–5200, disjoint from `P8-TRANS-1`'s `FAT_MAGIC_64` slice-selection path.)*

1. **`P8-RT-1` — `dyld` FREEDOM Hardening, `USERLAND24` Cache Pipeline & Modern `libdyld` Query APIs (Parallel)**
   - **Owned files:**
     - `Libraries/dyld/src/{dyld2.cpp,dyldSyscallInterface.h,ImageLoaderMachO.cpp,dyldAPIs.cpp,missing_symbol_stubs.c}`
     - `Libraries/dyld/dyld3/{MachOLoaded.cpp,MachOAnalyzer.cpp,SharedCacheRuntime.cpp}`
     - `Libraries/dyld/dyld3/shared-cache/{AdjustDylibSegments.cpp,SharedCacheBuilder.cpp,dyldinfo.cpp}`
     - `tools/tests/HB-P8-RT-1-dyld-abi-freedom-gate.sh`
   - **Scope:** Replace stale `__RAVYNOS__` guards with `__EDENOS__`; hardwire `configureProcessRestrictions()` to unconditionally allow `@rpath`/`@loader_path`/`@executable_path`, `DYLD_*`, and interposing, disable `pruneEnvironmentVariables()` stripping, and make `processIsRestricted()` return `false`; update `dyldVersionString` to `"EdenOS dyld 732.2"`; add `DYLD_CHAINED_PTR_ARM64E_USERLAND` / `USERLAND24` support to `AdjustDylibSegments.cpp`, `SharedCacheBuilder.cpp`, and `dyldinfo.cpp`; relax `SharedCacheRuntime.cpp:318` to permit 4-mapping (`DATA_CONST`) caches; verify/export `dyld_get_active_platform`, `dyld_sdk_at_least`, `dyld_minos_at_least`, `_dyld_shared_cache_contains_path`.
   - **Verification Gate (`arm64` HVF + `amd64` TCG, `FAILS=0`):** Run an unmodified Xcode 15/16 macOS host-compiled Mach-O binary (`arm64` + `x86_64`) exercising `LC_DYLD_CHAINED_FIXUPS`, `LC_DYLD_EXPORTS_TRIE`, weak-def coalescing, `@rpath`/`@loader_path`, `dlopen(RTLD_FIRST)`, `dlopen_preflight`, `_dyld_register_for_image_loads`, `DYLD_INSERT_LIBRARIES` interposition on a `__RESTRICT`-segment binary, and loading an unsigned dylib.

2. **`P8-RT-2` — `objc4` macOS 12–15 ABI & Swift 6 Runtime Interop (Parallel)**
   - **Owned files:**
     - `Libraries/objc4/runtime/{objc-runtime-new.h,objc-runtime-new.mm,objc-os.mm,runtime.h,objc-internal.h,isa.h}`
     - `Libraries/objc4/Makefile`
     - `tools/tests/HB-P8-RT-2-objc-swift6-gate.sh`
   - **Scope:** Implement `objc_setHook_lazyClassNamer`, `objc_addLoadImageFunc2`, `objc_setHook_setAssociatedObject`, and `relative_list_list_t` (`0x80000001`) decoding; handle `_objc_realizeClassFromSwift` disavowal cleanly (remap to `nil` instead of `_objc_fatal`); audit/align `arm64` `ISA_MASK` with XNU `arm64` user VA ceiling.
   - **Verification Gate (`arm64` HVF + `amd64` TCG, `FAILS=0`):** Run an unmodified Xcode 15/16 host-compiled ObjC + Swift 6 Mach-O binary verifying `small_method_t` + `relative_list_list_t` dispatch, tagged pointers (`NSString`, `NSNumber`, `NSDate`), `objc_opt_*` helpers, `objc_setHook_lazyClassNamer` Swift demangling, `objc_msgSend`/`Super2`, and 8-thread `weak_table_t` stress (`0` crashes/leaks).

3. **`P8-RT-3` — `libsystem_malloc` `nanov2` Activation, Aggressive `MADV_FREE` & Typed Malloc Polish (Parallel)**
   - **Owned files:**
     - `Libraries/Libsystem/libsystem_malloc/{platform.h,thresholds.h,malloc.c,nanov2_zone.h,nanov2_malloc.c,c29_malloc.c,magazine_tiny.c,magazine_small.c}`
     - `tools/tests/HB-P8-RT-3-malloc-nanov2-gate.sh`
   - **Scope:** Enable `CONFIG_NANOZONE 1` (`nanov2`) on both `arm64` and `amd64` with VA-safe `NANOZONE_SIGNATURE` verification; enable `CONFIG_AGGRESSIVE_MADVISE 1` and tighten large death-row cache reserve on `<= 4 GiB` RAM (synergizing with `P8-PERF-2` `vm_compressor`); wire `c29_zero_on_free_disabled` into the zero-on-free path; add non-zone `malloc_type_malloc_with_options`.
   - **Verification Gate (`arm64` HVF + `amd64` TCG, `FAILS=0`):** Run an unmodified Xcode 15/16 host-compiled Mach-O binary testing all `malloc_type_*` entry points, `malloc_size()`, custom `malloc_zone_t`, `fork()` after multi-threaded churn, 8-thread `<= 256 B` throughput (`>= 2.0x` speedup over magazine-only baseline), and post-burst `MADV_FREE_REUSABLE` RSS drop (`>= 50%` reclaimed).

4. **`P8-RT-4` — XNU `SYS_ulock_wait2`, `os_sync_wait_on_address` 64-bit Clocks & Swift Concurrency Dispatch Hooks (Parallel)**
   - **Owned files:**
     - `Kernel/xnu/bsd/kern/{sys_ulock.c,syscalls.master}`
     - `Libraries/Libsystem/libsystem_platform/c29_platform.c`
     - `Libraries/Libsystem/libdispatch/src/{queue.c,spi_shims.c}`
     - `Libraries/Libsystem/libsystem_pthread/c50_pthread.c`
     - `tools/tests/HB-P8-RT-4-dispatch-ulock-gate.sh`
   - **Scope:** Implement `SYS_ulock_wait2` (syscall 544) in XNU `sys_ulock.c` with 64-bit nanosecond timeouts and `MACH_CONTINUOUS_TIME`; update `c29_platform.c` to use `__ulock_wait2` and accept `OS_CLOCK_MACH_CONTINUOUS_TIME`; add `dispatch_async_swift_job` cooperative-pool hooks in `libdispatch/src/queue.c` backed by `_pthread_workqueue_add_cooperativethreads`.
   - **Verification Gate (`arm64` HVF + `amd64` TCG, `FAILS=0`):** Run an unmodified Xcode 15/16 host-compiled Mach-O binary testing `os_sync_wait_on_address*` (4B/8B, continuous clock, >71 min timeout encoding, wake_any/wake_all), `os_unfair_lock_lock_with_options`, `dispatch_workloop_t`, `dispatch_async_and_wait`, `dispatch_activate`, `dispatch_set_qos_class_floor`, and 8-thread Swift Concurrency `TaskGroup` stress with `< 1%` idle CPU (zero busy-wait loops).

---

## 7. Explicit "Do NOT Build / Defer" List

- **Hardware PAC Signing Enforcement (`arm64e` strict pointer authentication):** Do NOT enforce PAC signing or fault on unsigned pointers; keep `MachOLoaded::Arm64e::signPointer()` stripping/bypassing safely on non-PAC `arm64`.
- **AMFI, Library Validation, Hardened Runtime, SIP `DYLD_*` Stripping, Code-Signature Kills & Entitlement Gating:** Strictly prohibited under EdenOS FREEDOM policy.
- **`dyld4` App Store FairPlay (`LC_ENCRYPTION_INFO_64`) Decryption & Cryptex/Sealed-Volume Verification:** Proprietary DRM / lockdown; out of scope.
- **`dyld4` Split Subcaches (`.01`/`.02`/`.symbols`):** Unnecessary while EdenOS's `cachebuilder` produces a `< 2 GiB` monolithic `dyld_shared_cache_{arm64,x86_64}`.
- **Apple `xzone` (`xzm_*`) / Probabilistic Guard Malloc (`pgm_*`) / CoreCrypto-Keyed Malloc Entropy:** Hardware-MTE / security-mitigation complexity not required for ABI compatibility (`c63_malloc.c` stubs suffice).
- **Wholesale `dyld4` / `objc4-912` / `libmalloc-521` Upstream Re-Import:** High kernel-ABI churn with negative stability ROI vs. surgical backports.
- **Kernel `os_eventlink` Real-Time IPC:** Defer until a concrete real-time audio `AudioWorkgroup` consumer requires it (`spi_shims.c` `ENOSYS` stubs suffice today).
- **`mimalloc` (`MIT`) as Default System Allocator:** Defer unless `nanov2` (`P8-RT-3`) hits an irreconcilable VA-space limit on 39-bit `arm64`.
