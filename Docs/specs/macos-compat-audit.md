<!-- SPDX-License-Identifier: MPL-2.0 -->
# EdenOS arm64 macOS Binary-Compatibility Audit & Differential-Probe Plan

**Audit Baseline**: EdenOS `arm64` tree as of 2026-12-14 (XNU `12377.121.6` `RELEASE_ARM64_QEMU_VIRT`, `kern.osrelease=25.3.0`, `kern.osproductversion=26.3.1`, `kern.osversion=25D2128`, 16 KiB user/kernel pages, 47-bit user VA, `CORPUS-CLI-100` and `BREW-GATE` green, `tools/warmvm` HVF probe runner `<2s`).
**Policy Authority**: `Docs/CANON.md` (bottom-up phase ordering, from-scratch Apple-faithful macOS binary compatibility, no Darling/GPL, no Windows/Wine, `EDEN_UNIMPL_LOG` over silent stubs, Mach-O umbrella re-exports) and `AGENTS.md` (clean-room provenance, Freedom policy intact, single-directory fleet lane isolation, zero hardcoded machine addresses, `x86_64` guards preserved).
**Primary Reference**: `Docs/research/clokeos-macos-compat.md` cross-checked against live EdenOS sources, `Docs/specs/*.md`, and `Docs/compat/*.md`.

---

## Executive Summary & Severity Matrix

EdenOS's Phase 0–2 foundation (`XNU 12377`, `dyld` chained fixups, `libSystem` 444-symbol math/compiler-rt/libdispatch floor, `launchd`, `CoreFoundation`+`Foundation` `F2` 17/17 toll-free bridge, clean-room `PrivateFrameworks/CoreUI` and `PrivateFrameworks/UIFoundation` codecs, `W8` kernel `IOSurface`, and `W1`–`W7` `SkyLightServer` + `IOHIDFamily`) is substantially further along than a greenfield Darwin system. However, **seven live ABI landmines** currently block unmodified Xcode 16–26 arm64 Objective-C, Swift, and AppKit application binaries before or immediately after `main()`, and **five subsystem wiring gaps** separate the existing clean-room codecs/servers from stock macOS GUI and audio apps.

| ID | CANON Phase | Subsystem | Live Status in EdenOS | Severity | Primary Live Source Location |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **G1** | Phase 1 | `libobjc` `_read_images` `__DATA_CONST` writes | **FAIL (`SIGBUS`)** — `dyld` marks `__DATA_CONST` `PROT_READ` before `sNotifyObjCMapped`; `_read_images` mutates `__objc_protorefs`/`classrefs`/`selrefs` in place | **P0 Blocker** | `Libraries/objc4/runtime/objc-file.mm:35-46`, `objc-runtime-new.mm:2457,2755,3549`, `Libraries/dyld/src/dyld2.cpp:6785`, `ImageLoader.cpp:538` |
| **G2** | Phase 1 | `libobjc` arm64 `ISA_MASK` & `imp_implementationWithBlock` | **FAIL (Wrong ABI)** — `isa.h` uses 36-bit iOS mask `0x0000000ffffffff8ULL` (`shiftcls:33`) instead of 47-bit macOS desktop mask `0x00007ffffffffff8ULL` (`shiftcls:44`); `vm_remap` fails with `-304` | **P0 Blocker** | `Libraries/objc4/runtime/isa.h:64-78`, `Messengers.subproj/objc-msg-arm64.s:123`, `objc-block-trampolines.mm:456` |
| **G3** | Phase 1 | `@available` / product-version coherence | **FAIL (Returns `0`)** — `_availability_version_check` and `os_system_version_get_current_version` log `EDEN_UNIMPL_LOG` and return `0`, forcing every `@available` / Swift `#available` check false | **P0 Blocker** | `Libraries/Libsystem/libxpc/c3_stubs.c:6-22,114` vs `SystemLibrary/SystemVersion.plist.in` (`26.3.1`) |
| **G4** | Phase 1 / 3 | `objc_msgSend` / `NSInvocation` arm64 forwarding | **FAIL (Stack garbage / `@throw`)** — `NSObjCForward` uses C `va_list` (reads stack instead of `x2..x7`/`d0..d7`), drops return registers, `NSInvocation` prints debug spam and `@throw`s on struct returns `>8B`, `msgSendv-Darwin_arm64.s` does unmasked `ldr x2,[x0]` | **P0 Blocker** | `Frameworks/Foundation/NSObject/forwarding.m:55-133`, `msgSendv-Darwin_arm64.s:21`, `NSInvocation.m:416,438` |
| **G5** | Phase 1 | `os_log_t` ObjC identity (`OS_LOG_DEFAULT` early `isa`) | **PARTIAL (`C67`/`C88`)** — `os_log_create` sets valid `OS_os_log` `isa`, but BSS globals `_os_log_default`/`_disabled`/`_null` have `isa == NULL` until the first `os_log_create()` call | **P1 Hazard** | `Libraries/Libsystem/libsystem_trace/log.c:65-96`, `libsystem_oslog/os_log_class.m:14-25` |
| **G6** | Phase 1 / 3 | `dyld` `Versions/C`, CF/Foundation class uniqueness & `commpage` | **GREEN w/ build-hook fragility** — `Foundation` & `AppKit` ship `Versions/C`; `F2` passes 17/17; `vm_page_mask=0x3fff` (`shift=14`). Fragility: `FMWK_SUBDIR=CoreFoundation` skips `cf-class-reexports`; `CoreFoundation.old` & `f2_hang_watch_init` remain in tree | **P2 Hygiene** | `Frameworks/CoreFoundation/Makefile:196-207`, `Frameworks/Foundation/NSCFTypeClasses.m:227-236` |
| **G7** | Phase 3 | AppKit `NSAttributedString` keys & arm64 `NSTextAlignment` | **FAIL (Wrong ABI)** — `NSFontAttributeName` is `@"NSFontAttributeName"` instead of `@"NSFont"` (all 23 keys wrong); `NSTextAlignment` uses x86_64 values (`Right=1, Center=2`) on arm64 (`Center=1, Right=2`) | **P0 GUI Blocker** | `Frameworks/AppKit/NSAttributedString.m:18-40`, `NSText.h:34-40`, `NSCell.m:119` |
| **G8** | Phase 3 | `NIBArchive` decoder & `NSStoryboard` | **PARTIAL** — `NSNibArchiveDecoder` works for basic nibs, but drops `NSNumber` float/bool keys, caps nib tags at `150000`, skips class remaps, substitutes `[NSObject class]` for unknown views, and lacks `NSStoryboard` | **P1 GUI Blocker** | `Frameworks/AppKit/nib.subproj/NSNibArchiveDecoder.m:148-215`, `NSNib.m:45-50,144-153` |
| **G9** | Phase 3 | `.car` Asset Catalogs in AppKit | **DISCONNECTED** — `PrivateFrameworks/CoreUI` decodes LZFSE/Deepmap2/COLR/atlases/vectors, but `AppKit` does not link it; `NSAssetCatalog.m` only handles raw/gzip bitmaps and `+[NSColor colorNamed:]` is missing | **P1 GUI Blocker** | `PrivateFrameworks/CoreUI/car.c` vs `Frameworks/AppKit/NSAssetCatalog.m:319`, `NSColor.subproj/` |
| **G10** | Phase 3 | CoreText, CTM/clip glyph drawing, Auto Layout & view-based `NSTableView` | **PARTIAL / MISSING** — `O2Context_builtin_FT.m` ignores CTM scale/flip, advances, and clipping; `CTFramesetter`/`CTRun` absent; `NSLayoutConstraint` (0% present) and view-based `NSTableView` absent | **P1 GUI Blocker** | `Frameworks/AppKit/O2Context_builtin_FT.m:62,107-147`, `NSTableView.m:90-140`, `Frameworks/CoreText/Makefile` |
| **G11** | Phase 3 | CoreAudio HAL & AudioToolbox | **ABSENT (scheduling primitives ready)** — `libdispatch` exports `os_workgroup_interval_*` and XNU supports `THREAD_TIME_CONSTRAINT_POLICY`, but `CoreAudio.framework`, `AudioToolbox.framework`, and `IOAudioFamily`/VirtIO-Sound are absent | **P1 Audio Gate** | `Libraries/Libsystem/libdispatch/src/workgroup.c:341-385`; missing `Frameworks/CoreAudio`, `Frameworks/AudioToolbox` |
| **G12** | Phase 4 | SkyLight / QuartzCore / IOHID / AppKit cutover | **IN PROGRESS (`W1`–`W8`)** — `IOSurface` kext (`W8`), `IOHIDFamily` (`W2`), and `SkyLightServer` (`CARenderServer` + `CARenderProto`) exist, but `SkyLightServer` sends 24B empty event wakeups (not 248B event records), lacks z-order window surface compositing, and `AppKit` still targets legacy `WindowServer.backend` | **P1 Phase 4 Gate** | `CoreServices/SkyLightServer/SkyLightServer.c:471-525`, `Frameworks/SkyLight/SkyLight.c`, `Frameworks/AppKit/Makefile:537` |

---

## 1. Phase 1 ABI Landmines Audit

### 1.1 `libobjc` (`Libraries/objc4/`)

#### A. `__DATA_CONST` Writes During `_read_images` — **LIVE P0 BUG**
- **Live Code Evidence**:
  1. `Libraries/objc4/runtime/objc-file.mm:35-46` (`getDataSection<T>`) looks up ObjC metadata sections in `"__DATA"`, then `"__DATA_CONST"`, then `"__DATA_DIRTY"`. Modern `ld64` / `ld-prime` (Xcode 15–26 SDKs; `SDK: mach-o/loader.h` `SG_READ_ONLY`) places `__objc_protorefs` (and constant-promoted class/selector tables) inside `__DATA_CONST`.
  2. During main executable startup, `Libraries/dyld/src/dyld2.cpp:6785` invokes `sMainExecutable->recursiveMakeDataReadOnly(gLinkContext)` (`vm_protect(..., VM_PROT_READ)`) **before** `libSystem_initializer` -> `_objc_init` registers `sNotifyObjCMapped` (`dyld2.cpp:1765-1775`). During dynamic `dlopen()`, `Libraries/dyld/src/ImageLoader.cpp:538` likewise calls `this->recursiveMakeDataReadOnly(context)` **before** line 541 `context.notifyBatch(dyld_image_state_bound, false)`.
  3. When `_read_images` (`Libraries/objc4/runtime/objc-runtime-new.mm:3484-3820`) runs on those mapped images, it performs direct unguarded memory stores into sections that may reside in `__DATA_CONST`:
     - Selector uniquing (`objc-runtime-new.mm:3549`): `sels[i] = sel;` in `__objc_selrefs`.
     - Class remapping (`objc-runtime-new.mm:2457`, called from `3601, 3606`): `*clsref = newcls;` in `__objc_classrefs` / `__objc_superrefs`.
     - Duplicate-protocol coalescing (`objc-runtime-new.mm:2755`, called from `3688`): `*protoref = newproto;` in `__objc_protorefs` whenever two images embed the same `@protocol` descriptor (e.g., `@protocol(NSObject)` present in both Foundation and any stock client binary).
- **Failure Mode**: Deterministic `SIGBUS` (`KERN_PROTECTION_FAILURE` on arm64 `__DATA_CONST` page) inside `_read_images` before `main()` or `+load`.
- **Clean-Room Fix Contract**:
  - **Defense in depth across both components**:
    1. In `Libraries/objc4/runtime/objc-runtime-new.mm`, add a RAII helper `ScopedWritableSection` around `_read_images` fixup passes on `__objc_selrefs`, `__objc_classrefs`, `__objc_superrefs`, and `__objc_protorefs`: query current protection via `mach_vm_region(..., VM_REGION_BASIC_INFO_64, ...)`; if `(info.protection & VM_PROT_WRITE) == 0`, call `mach_vm_protect(mach_task_self(), pageStart, pageLen, FALSE, VM_PROT_READ | VM_PROT_WRITE | VM_PROT_COPY)` before fixup and restore `info.protection` (`VM_PROT_READ`) on scope exit (`Apple: xnu mach_vm_protect`). Keep the helper pure Mach VM so `Libraries/objc4` is self-contained even when `dlopen` seals segments early.
    2. In `Libraries/dyld/src/{dyld2.cpp,ImageLoader.cpp}`, move `recursiveMakeDataReadOnly` to run *after* `notifyBatch(dyld_image_state_bound, false)` / ObjC image mapping so `dyld` avoids unnecessary COW page splits during startup (`Apple: dyld4 JustInTimeLoader` `__DATA_CONST` seal ordering).

#### B. arm64 `ISA_MASK` & Non-Pointer `isa_t` Bitfield — **LIVE P0 BUG**
- **Live Code Evidence**:
  - `Libraries/objc4/runtime/isa.h:64-78` currently compiles the **embedded iOS 36-bit VA** layout for all `#if __arm64__` builds:
    - `ISA_MASK = 0x0000000ffffffff8ULL` (`shiftcls : 33`, comment `/*MACH_VM_MAX_ADDRESS 0x1000000000*/`)
    - `ISA_MAGIC_MASK = 0x000003f000000001ULL`, `ISA_MAGIC_VALUE = 0x000001a000000001ULL`
    - `extra_rc : 19`, `RC_ONE = (1ULL<<45)`, `RC_HALF = (1ULL<<18)`
  - `Libraries/objc4/runtime/Messengers.subproj/objc-msg-arm64.s:123` executes `and p16, $0, #ISA_MASK` using this 36-bit mask, and `objc-runtime-new.mm:58` exports `objc_debug_isa_class_mask = ISA_MASK`.
- **Why This Breaks macOS arm64 Binaries**:
  1. **Swift & Precompiled Inline-Mask Mismatch**: macOS arm64 desktop ABI uses the **47-bit user VA** non-pointer `isa` mask (`Apple: objc4-906+ isa.h` `TARGET_OS_OSX && __arm64__`; `Apple: swift-stdlib HeapObject.cpp` `SWIFT_OBJC_ISA_MASK = 0x00007ffffffffff8ULL`). Precompiled Swift arm64 binaries and toolchains inline `isa & 0x00007ffffffffff8ULL` directly in `swift_getObjectType` / class-isa checks without reading `objc_debug_isa_class_mask`. Under EdenOS's current iOS layout, bits `36..46` hold `magic` (`0x1a`) and `extra_rc` instead of upper address bits, turning every retained ObjC/Swift object's masked `isa` into a non-canonical pointer like `0x000001a1xxxxxxxx` (`SIGSEGV` on dereference).
  2. **47-Bit XNU User VA Truncation (`C16`)**: EdenOS `C16` raised XNU's arm64 user VA limit to 47 bits (`0x00007ffffffff000`). Any dynamically allocated metaclass/class pair (`objc_allocateClassPair`) or high-slid dylib mapped at `>= 0x1000000000` (64 GiB) has address bits `36..46` masked to zero by `0x0000000ffffffff8ULL`.
- **Clean-Room Fix Contract (`Libraries/objc4/runtime/isa.h`)**:
  - Split `#if __arm64__` on `TARGET_OS_OSX` (or `!TARGET_OS_IPHONE`, keeping `#elif __x86_64__` untouched) to match the macOS arm64 desktop ABI (`Apple: objc4 isa.h`):
    - `ISA_MASK = 0x00007ffffffffff8ULL`
    - `ISA_MAGIC_MASK = 0x001f800000000001ULL`
    - `ISA_MAGIC_VALUE = 0x001d800000000001ULL`
    - `ISA_BITFIELD`: `uintptr_t nonpointer : 1; uintptr_t has_assoc : 1; uintptr_t has_cxx_dtor : 1; uintptr_t shiftcls : 44; uintptr_t magic : 6; uintptr_t weakly_referenced : 1; uintptr_t unused : 1; uintptr_t has_sidetable_rc : 1; uintptr_t extra_rc : 8;`
    - `RC_ONE = (1ULL << 56)`, `RC_HALF = (1ULL << 7)`.
  - **Companion `libobjc` fixes in same directory (`Docs/compat/C32.md`)**:
    - Replace `vm_remap(...)` at `Libraries/objc4/runtime/objc-block-trampolines.mm:456` with `mach_vm_remap(...)` (`SDK: mach/mach_vm.h`) so `imp_implementationWithBlock` stops failing with MIG `-304` on 16 KiB arm64 pages.
    - Export compiler-emitted fast-path entry points expected by Xcode 15–26 binaries (`SDK: usr/lib/libobjc.A.tbd`): `objc_alloc`, `objc_alloc_init`, `objc_allocWithZone`, `objc_opt_class`, `objc_opt_isKindOfClass`, `objc_opt_respondsToSelector`, `objc_opt_new`, `objc_opt_self`.
    - **Verified Green in `libobjc`**: `SUPPORT_MSB_TAGGED_POINTERS = 1` (`objc-config.h:76-80`), nil zero-return of `x0, x1, d0..d3` (`objc-msg-arm64.s:211-218`), `objc_claimAutoreleasedReturnValue` (`NSObject.mm:1951`), and `objc_retain_xN`/`objc_release_xN` (`objc-msg-arm64.s:579-656`).

#### C. `objc_msgSend` / `NSInvocation` Message Forwarding — **LIVE P0 BUG**
- **Live Code Evidence**:
  1. `Libraries/objc4/runtime/Messengers.subproj/objc-msg-arm64.s:436-445` (`__objc_msgForward`) tail-branches to `__objc_forward_handler`, which `Frameworks/Foundation/NSObject/NSObject.m:142` sets to `NSObjCForward` (`Frameworks/Foundation/NSObject/forwarding.m:55-133`).
  2. `void NSObjCForward(id object, SEL selector, ...)` (`forwarding.m:55`) uses `va_list arguments; va_start(arguments, selector);`. On Darwin arm64 (`Apple: ARM64 Function Call Conventions`), variadic `...` arguments are placed on the stack by variadic callers, whereas `objc_msgSend` callers are **fixed-prototype** call sites passing arguments in `x2..x7` and `d0..d7` (`v0..v7`) and indirect struct-return pointer in `x8`. `va_arg` reads uninitialized caller stack bytes.
  3. `NSObjCForward` returns `void`, discarding `uint8_t returnValue[8]` on the stack and leaving `x0, x1, d0..d3` and `*x8` corrupted; arguments `> 8` bytes throw `NSInvalidArgumentException` (`forwarding.m:90`).
  4. `Frameworks/Foundation/NSInvocation.m:416` prints `printf("back from the dead, imp = %p\n", value);` to `stdout` on every object/pointer return, and `NSInvocation.m:438` throws `@"NSInvocation: current implementation of struct returning invocation is not supported by Clang."` for every return size `> 8` bytes (`NSRange`, `CGPoint`, `CGSize`, `CGRect`, `CGAffineTransform`, `NSOperatingSystemVersion`).
  5. `Frameworks/Foundation/NSObject/msgSendv-Darwin_arm64.s:21` executes `ldr x2, [x0]` without nil check, MSB tagged-pointer check, or `ISA_MASK` masking (passing raw non-pointer `isa` bits to `_lookUpImpOrForward`), never loads `d0..d7`, never populates `x8`, and captures only `x0` on return.
- **Clean-Room Fix Contract (`Frameworks/Foundation/`)**:
  - Define an AAPCS64 call-frame layout (`16`-byte aligned):
    ```c
    struct eden_arm64_msg_frame {
        uint64_t x[8];      /* x0..x7 (16B-aligned integer/pointer args & returns x0..x1) */
        uint64_t x8_sret;   /* x8 indirect result location for aggregates > 16B */
        uint64_t pad;
        __uint128_t q[8];   /* q0..q7 (FP/SIMD & HFA up to 4 floats/doubles) */
        void    *stack_args;/* caller SP at entry to __objc_msgForward */
    };
    ```
  - Write assembly trampoline `_NSObjCForwardTrampoline` (`#if defined(__arm64__)`) saving `x0..x8`, `q0..q7`, and entry `sp` into `eden_arm64_msg_frame`, calling `void _NSObjCForwardArm64(struct eden_arm64_msg_frame *f)`:
    1. Call `[receiver forwardingTargetForSelector:sel]`; if non-nil and `!= receiver`, replace `f->x[0] = (uintptr_t)fastTarget`, restore `x0..x8`/`q0..q7`, and tail-jump directly to `_objc_msgSend` (zero `NSInvocation` allocation on fast-forwarding proxies).
    2. Otherwise query `[receiver methodSignatureForSelector:sel]`; if `nil`, call `[receiver doesNotRecognizeSelector:sel]`.
    3. Build `NSInvocation` from `NSMethodSignature` using an AAPCS64 Objective-C type-encoding classifier (`NSMethodSignature` `@encode` parser supporting `float`/`double` scalars, Homogeneous Floating-Point Aggregates `HFA` of 1–4 `float` or `double` fields such as `CGPoint`/`CGSize`/`CGRect` in `d0..d3`, composites `<= 16B` such as `NSRange` in `xN, xN+1`, and composites `> 16B` such as `NSOperatingSystemVersion` passed by value on stack or by pointer / returned via `*x8_sret`, plus Darwin arm64 packed stack alignment for small integer stack spills).
    4. Invoke `[receiver forwardInvocation:inv]`, copy return storage back into `f->x[0..1]`, `f->q[0..3]`, or `(void *)f->x8_sret`, restore registers, and `ret`.
  - Rewrite `-[NSInvocation invoke]` / `msgSendv-Darwin_arm64.s` around a shared `_NSInvokeArm64Frame(struct eden_arm64_msg_frame *f, const void *stackBuf, size_t stackBytes)` assembly invoker that branches through `_objc_msgSend` (inheriting nil zero-return, MSB tagged-pointer dispatch, and `ISA_MASK` lookup automatically), and delete `NSInvocation.m:416` `printf` and `:438` `@throw`.

---

### 1.2 `dyld` & `libSystem` Floor

#### A. Chained Fixups & `arm64e` Slice Execution — **GREEN (1 Format Gap to Audit)**
- **Verified Status (`Docs/compat/C51.md`, `C81.md`)**:
  - `Libraries/dyld/src/` handles `LC_DYLD_CHAINED_FIXUPS`, `LC_DYLD_EXPORTS_TRIE`, `LC_BUILD_VERSION` (`PLATFORM_MACOS` minos `11.0..26.3`), `@rpath`/`@loader_path`/`@executable_path`, weak-def coalescing across dylibs, and `CPU_SUBTYPE_ARM64E` slice loading on `arm64` (`dyld2.cpp:950-954`, stripping PAC metadata bits cleanly).
  - Verified pointer formats in `C51`: `DYLD_CHAINED_PTR_ARM64E` (`1`), `DYLD_CHAINED_PTR_64` (`2`), `DYLD_CHAINED_PTR_64_OFFSET` (`6`), and `DYLD_CHAINED_PTR_ARM64E_USERLAND24` (`12`, 24-bit bind ordinal for large system/C++ binaries).
  - `C81` implemented 51 `libdyld` dyld3/dyld4 query SPIs (`_dyld_get_prog_image_header`, `_dyld_launch_mode`, `dyld_program_sdk_at_least`, `dyld_minos_at_least`, `_dyld_shared_cache_real_path`).
- **Remaining Gap**: Audit `DYLD_CHAINED_PTR_ARM64E_USERLAND` (format `7`, 16-bit bind ordinal emitted by Xcode 13–14 `arm64e` userland builds) alongside `1` and `12` in `ImageLoaderMachOCompressed.cpp` / `MachOLoaded.cpp`, and fix `__DATA_CONST` protection ordering (§1.1.A).

#### B. Framework `Versions/C` vs `Versions/A` & `LC_ID_DYLIB` — **GREEN (1 CF Version Note)**
- **Verified Status**:
  - `Frameworks/Foundation/Makefile:4,296,456`: `FMWK_VERSION = C`, `LC_ID_DYLIB = /System/Library/Frameworks/Foundation.framework/Versions/C/Foundation`, `-current_version 4302.1.402 -compatibility_version 300`, with `Versions/Current -> C` and legacy `Versions/A -> C` symlink.
  - `Frameworks/AppKit/Makefile:5,509,588`: `FMWK_VERSION = C`, `LC_ID_DYLIB = /System/Library/Frameworks/AppKit.framework/Versions/C/AppKit`, `-current_version 2685.10.108 -compatibility_version 45`, re-exporting `Foundation` and `ApplicationServices`, with `Versions/Current -> C` and `Versions/A -> C`.
  - `Frameworks/CoreFoundation/Makefile:4`: `FMWK_VERSION = A` (matching `SDK: CoreFoundation.tbd`).
- **Minor Gap**: `Frameworks/CoreFoundation/MakefileVersion` sets an older `VERSION` (`1953.255`) than macOS 26 SDK's `CoreFoundation.tbd` (`current-version: 4302.1.402`). Binaries linked against macOS 26 SDK encode `CoreFoundation` `current_version` in `LC_LOAD_DYLIB` (not enforced unless compatibility_version exceeds `150`, which stays `150`), and `dyld_get_image_versions` probes inspect `current_version`; bump `CoreFoundation/MakefileVersion` to `4302.1.402` to match `Foundation`.

#### C. `os_log_create` ObjC Identity & `OS_*` Exported Classes — **PARTIAL (Early BSS `isa` Landmine)**
- **Verified Status (`Docs/compat/C67.md`, `C76.md`, `C88.md`)**:
  - `Libraries/Libsystem/libsystem_oslog/os_log_class.m` exports `_OBJC_CLASS_$_OS_os_log` (`OS_object` subclass, re-exported by `libSystem.B.dylib`).
  - `Libraries/Libsystem/libdispatch` exports `_OBJC_CLASS_$_OS_object`, `OS_dispatch_*`, `OS_os_workgroup{,_interval,_parallel}`, and `OS_os_eventlink`.
  - `Libraries/Libsystem/libsystem_trace/log.c:103-144` allocates `struct os_log_s` with `log->isa = os_log_class()` at offset `0` and retains it via `os_retain(log)`, so ARC `objc_retain`/`objc_release` on handles returned by `os_log_create` works cleanly.
- **Live Landmine (`Libraries/Libsystem/libsystem_trace/log.c:65-96`)**:
  - `_os_log_default`, `_os_log_disabled`, and `_os_log_null` are zero-initialized BSS structs whose `.isa` fields are assigned inside `_os_log_create_class()`, which is triggered **only** by `os_log_create()`.
  - Any ObjC ARC or Swift `os.Logger()` code path that retains or messages `OS_LOG_DEFAULT` (`&_os_log_default`) or `OS_LOG_DISABLED` **before** the process's first `os_log_create()` call observes `_os_log_default.isa == NULL` (causing `[OS_LOG_DEFAULT description]` / `object_getClass((id)OS_LOG_DEFAULT)` to return `Nil` instead of `OS_os_log`, diverging from host macOS where `_os_log_default` has a static `_OBJC_CLASS_$_OS_os_log` `isa` at load time; `host probe: object_getClass(OS_LOG_DEFAULT) == objc_getClass("OS_os_log")`).
- **Fix Contract**: Run `os_log_class()` eagerly inside `_libtrace_init()` (or bind `_os_log_default.isa` statically / via `libsystem_oslog` `+load` / constructor after `_objc_init`) so `OS_LOG_DEFAULT`, `OS_LOG_DISABLED`, and `OS_LOG_NULL` carry valid `OS_os_log` `isa` pointers prior to `main()` and all client `+load` methods.

#### D. Duplicate CF/Foundation Classes & `commpage` / `vm_page_mask` Floor — **GREEN w/ Build Hygiene Risks**
- **Verified Status (`Docs/compat/F2.md`)**:
  - Single `CoreFoundation.framework` + `Foundation.framework` pair; no standalone `/usr/lib/libCoreFoundation.dylib` or `/usr/lib/libFoundation.dylib` exists.
  - `CFBridging.c` + `NSCFTypeClasses.m` + `A8ObjCClassReexports` achieved 17/17 differential parity in `F2`.
  - `Kernel/xnu/osfmk/arm/cpu_capabilities.h:186-195` (`_COMM_PAGE64_BASE_ADDRESS = 0x0000000FFFFFC000ULL`, `_COMM_PAGE_USER_PAGE_SHIFT_64 = +0x025`, `_COMM_PAGE_KERNEL_PAGE_SHIFT = +0x037`) and `Kernel/xnu/libsyscall/mach/mach_init.c:130-154` initialize `vm_page_shift = 14`, `vm_page_size = 16384`, `vm_page_mask = 0x3fff` before `libsystem_malloc` initializes.
- **Two Hygiene Fixes Required**:
  1. `Frameworks/CoreFoundation/Makefile:196-207`: Make `cf-class-reexports` automatic whenever `Foundation.framework` already exists in `${SYSROOT_DIR}/System/Library/Frameworks` (even during single-directory `FMWK_SUBDIR=CoreFoundation` rebuilds), preventing accidental stripping of indirect `_OBJC_CLASS_$_NS*` re-exports from `CoreFoundation`.
  2. Delete the temporary `f2_hang_watch_init` constructor in `Frameworks/Foundation/NSCFTypeClasses.m:227-236` and ensure `Frameworks/CoreFoundation.old/` stays unreferenced (or archive/remove in repo cleanup).

#### E. `@available` / Product-Version Coherence — **LIVE P0 BLOCKER**
- **Live Code Evidence**:
  - Kernel sysctls (`C11`), `SystemLibrary/SystemVersion.plist.in`, and `-[NSProcessInfo operatingSystemVersion]` (`Frameworks/Foundation/NSProcessInfo.m:156-164`) report macOS `26.3.1` (build `25D2128`, Darwin `25.3.0`).
  - **Broken Runtime Check**: `Libraries/Libsystem/libxpc/c3_stubs.c:6` defines:
    ```c
    long _availability_version_check(void) { EDEN_UNIMPL_LOG("libxpc", _availability_version_check); return 0; }
    ```
    and line `114` defines `os_system_version_get_current_version` returning `0`, plus lines `17-22` stubbing `_system_version_copy_string_plist`, `_system_version_parse_string`, `_system_version_plist_path`, and `_system_version_fallback` to `0`.
  - **Compiler-RT Interaction**: Every arm64 Mach-O binary compiled by Apple Clang / Swift statically links `__isPlatformVersionAtLeast` from `libclang_rt.osx.a` (`Apple: llvm-project compiler-rt/lib/builtins/os_version_check.c`). On macOS 10.15+, `os_version_check.c` resolves `_availability_version_check` from `libSystem` (`libxpc.dylib`) via `dlsym(RTLD_DEFAULT, "_availability_version_check")` and calls:
    ```c
    typedef uint32_t dyld_platform_t;
    typedef struct { dyld_platform_t platform; uint32_t version; } dyld_build_version_t;
    bool _availability_version_check(uint32_t count, dyld_build_version_t versions[]);
    ```
    When `_availability_version_check` is found in `libSystem`, `os_version_check.c` **trusts its return value exclusively and never falls back to parsing `SystemVersion.plist`**! Because EdenOS exports `_availability_version_check` returning `0` (`false`), **100% of `@available(macOS X, *)` and Swift `#available(macOS X, *)` checks evaluate to `false`**, disabling modern code paths in every SDK binary and aborting Swift 6.x concurrency initialization.
- **Clean-Room Fix Contract (`Libraries/Libsystem/libxpc/`)**:
  - Implement real `bool _availability_version_check(uint32_t count, const dyld_build_version_t versions[])` (`SDK: mach-o/loader.h` `PLATFORM_MACOS = 1`, `PLATFORM_IOSMAC = 6`; packed version `(major << 16) | (minor << 8) | patch`):
    1. Resolve current OS version once via `pthread_once`: parse `ProductVersion` and `iOSSupportVersion` from `/System/Library/CoreServices/SystemVersion.plist` (minimal zero-CF XML/plist key scanner in C so `libxpc` has zero upward dependency on `CoreFoundation`), falling back to `sysctlbyname("kern.osproductversion", ...)` if the file is unreachable in a chroot.
    2. For `26.3.1`, cache `macos_ver = (26u << 16) | (3u << 8) | 1u` (`0x001a0301`) and `iosmac_ver = (26u << 16) | (3u << 8) | 0u` (`0x001a0300`).
    3. Scan `versions[0..count-1]`: if an entry matches `PLATFORM_MACOS` (`1`), return `macos_ver >= versions[i].version`; if `PLATFORM_IOSMAC` (`6`), return `iosmac_ver >= versions[i].version`.
  - Implement `int os_system_version_get_current_version(struct os_system_version_s *out)` (`{ .major = 26, .minor = 3, .patch = 1 }` returning `0` on success, `-1` on null pointer; verify exact struct layout via host probe before landing) and `_system_version_plist_path()` returning `"/System/Library/CoreServices/SystemVersion.plist"`.
  - Verify `Libraries/dyld` `dyld_minos_at_least` / `dyld_program_sdk_at_least` / `dyld_sdk_at_least` (`C81`) consult the exact same packed version tuple so `dyld`, `libxpc`, `SystemVersion.plist`, `sysctl`, and `NSProcessInfo` are 100% coherent.

---

## 2. Phase 3–4 Clean-Room Format & Subsystem Specifications

### 2.1 `NIBArchive` Reader & Nib/Storyboard Loading Contract (Phase 3)

#### Current EdenOS State
- `PrivateFrameworks/UIFoundation/nibarchive.{h,c}` (`spec: Docs/specs/nib-archive.md`, `Docs/specs/nibarchive-codec.md`) provides a host-tested C11 `NIBArchive` parser, validator, encoder, and bundle path selector.
- `Frameworks/AppKit/nib.subproj/NSNibArchiveDecoder.m` (backed by `D1NibArchiveCore.h`) decodes `NIBArchive` magic (`"NIBArchive"`, header version `1`, schema `9`), VInt32 varints (`bit 7 = final byte`, inverted from LEB128), `4 = false` / `5 = true` boolean tags, `"IB.objectdata"` root graph, and `{{x, y}, {w, h}}` string-encoded geometry.

#### Concrete Gaps & Clean-Room Contract
1. **Unify on Single Codec & Fix Primitive Decoding (`NSNibArchiveDecoder.m:148-151`)**:
   - `NSNumber` / `NSDecimalNumberPlaceholder` currently decodes only `"NS.intval"`. Must check value keys in order: `"NS.boolval"` (`[NSNumber numberWithBool:]` from tag `4`/`5`), `"NS.dblval"` (`[NSNumber numberWithDouble:]` when tag is `6` float32 or `7` float64; `[NSNumber numberWithFloat:]` when tag is `6`), and `"NS.intval"` (`[NSNumber numberWithLongLong:]` for tags `0..3`).
   - Add `NSData` / `NSMutableData` fast-path decoding (`"NS.bytes"` tag `8`, returning `[NSData dataWithBytes:length:]`; empty `NSData` when `"NS.bytes"` omitted).
2. **Future-Proof Versioned `.nib` Component Selection (`NSNib.m:40-58`)**:
   - Replace the static 7-element `acceptedTags` table (currently capped at `"150000"`, missing Xcode 16 `"160000"` and Xcode 26 `"260000"`) with numeric directory enumeration of `keyedobjects-<N>.nib`: select the highest integer `<N>` `<= 269900`, falling back to `keyedobjects.nib`, never `designable.nib` or `runtime.nib`.
3. **Class Remapping & Context-Safe Unknown-Class Stand-Ins (`NSNib.m:144-153`, `NSNibArchiveDecoder.m:196-215`)**:
   - Apply `-[NSNibArchiveDecoder setClass:forClassName:]` remapping table identically to `NSKeyedUnarchiver` (`_NSCornerView -> NSTableCornerView`, `NSIBHelpConnector -> NSNibHelpConnector`, `NSWindowTemplate`, `NSViewTemplate`, `NSMenuTemplate`).
   - When both `NSClassFromString(cls)` and the archive's `D1ClassEntry.fallbacks` array fail to resolve:
     - Log once via `eden_unimpl_report("AppKit.NIB", [cls UTF8String])`.
     - Inspect the object's encoded keys to pick an ABI-compatible stand-in superclass instead of bare `[NSObject class]`:
       - Contains `"NSFrame"`, `"NSFrameSize"`, `"NSSuperview"`, or `"NSSubviews"` -> instantiate `_EdenUnknownViewStandIn : NSView` (decodes `super initWithCoder:` so view hierarchy geometry, outlets, and `subviews` traversal never crash).
       - Contains `"NSNibName"` or `"NSView"` with controller keys -> instantiate `NSViewController`.
       - Contains `"NSCellFlags"` -> instantiate `NSCell`.
       - Otherwise -> instantiate `NSObject` and absorb unknown outlet KVC `setValue:forUndefinedKey:` with an `EDEN_UNIMPL_LOG` warning rather than throwing `NSUndefinedKeyException` when `NSClassSwapper` custom app classes lack an unimplemented IBOutlet property on a system class.
4. **Compiled Storyboards (`.storyboardc` / `NSStoryboard`)**:
   - Implement `NSStoryboard` and `NSStoryboardSegue` in `Frameworks/AppKit/nib.subproj/`:
     - Load `<Name>.storyboardc/Info.plist`: read `NSStoryboardVersion`, `NSStoryboardDesignatedEntryPointIdentifier`, and `NSStoryboardSceneIdentifiersToNibNames` (mapping scene IDs to embedded `.nib` directories inside `.storyboardc/`).
     - Implement `+[NSStoryboard mainStoryboard]`, `+[NSStoryboard storyboardWithName:bundle:]`, `-instantiateInitialController`, and `-instantiateControllerWithIdentifier:`.
     - Decode `NSStoryboardPlaceholder` / `IBStoryboardRelationshipSegueTemplate` objects inside scene nibs (`awakeAfterUsingCoder:` resolving target controller or window controller).
     - Wire `NSApplicationMain` (`NSApplication.m`) to check `Info.plist` `NSMainStoryboardFile` whenever `NSMainNibFile` is absent (`SDK: AppKit/NSStoryboard.h`).

---

### 2.2 `.car` Asset Catalog Strategy (Phase 3)

#### Architectural Rule (`Docs/CANON.md`)
EdenOS **must not** depend on macOS `assetutil` at build time or runtime. All compiled `Assets.car` files (system appearance catalogs and third-party `.app/Contents/Resources/Assets.car`) must be read natively in guest userland.

#### Current EdenOS State
- `PrivateFrameworks/CoreUI/` (`bom.c`, `lzfse.c`, `deepmap2.c`, `car.c`; `spec: Docs/specs/coreui-car.md`, `Docs/specs/coreui-deepmap2.md`) already implements a complete, ASan/UBSan-clean C11 reader for `BOMStore` B+ trees, `LZVN` & `LZFSE` (`bvx-`, `bvxn`, `bvx1`, `bvx2`), `CELM`/`Deepmap2` (`dmp2`/`KCBC` predictive + YCoCg-R + palette), `1003`->`1004` packed-atlas internal links, `COLR` named colors, `RAWD` (`PDF`/`SVG`), `ARGG` vector glyphs, and `SISM` multisize sets.
- **Disconnect**: `PrivateFrameworks/CoreUI` is not staged as `/System/Library/PrivateFrameworks/CoreUI.framework` or linked by `AppKit`. `Frameworks/AppKit/NSAssetCatalog.m` duplicates an incomplete early parser (gzip/raw bitmaps only) and `+[NSColor colorNamed:]` does not exist anywhere in `AppKit`.

#### Clean-Room Integration Contract
1. **Stage `CoreUI.framework` (`PrivateFrameworks/CoreUI/`)**:
   - Build `/System/Library/PrivateFrameworks/CoreUI.framework/Versions/A/CoreUI` (`LC_ID_DYLIB` matching `SDK: PrivateFrameworks/CoreUI.framework/CoreUI.tbd`), exporting the `cui_*` C11 engine API plus minimal `CUICatalog` / `CUINamedImage` / `CUINamedColor` Objective-C wrapper classes used by AppKit and stock plugins.
   - Extend `car.c` with an `ARGG` (compiled SF Symbol / vector glyph container) Canvas/CGPath Bezier path extractor (cubic/quadratic/line/closepath subpaths + baseline/cap-height metrics; `INFO_NEEDED` for any compressed `ARGG` v2 opcode variants not already in `Docs/specs/coreui-car.md`).
2. **Wire `AppKit` to `CoreUI` (`Frameworks/AppKit/`)**:
   - Replace the duplicate `D2BOM` implementation inside `NSAssetCatalog.m` with a thin Objective-C cache around `cui_catalog_open` per `NSBundle` (`bundlePath -> cui_catalog_t *`, thread-safe lock).
   - **Named Colors (`+[NSColor colorNamed:]`, `+[NSColor colorNamed:bundle:]`, `NSColor` nib decoding)**:
     - Normalize lookup names across Asset Catalog namespace styles: try exact facet name `"Foo"`, slash-separated `"A/B/Foo"`, and dot-normalized `"A.B.Foo"` (`spec: Docs/specs/coreui-car.md` `FACETKEYS`).
     - Resolve `COLR` rendition for active `[NSAppearance currentDrawingAppearance]` (`NSAppearanceNameAqua` vs `NSAppearanceNameDarkAqua`), returning a dynamic `NSColor_catalog` subclass whose `-CGColor`, `-setFill`, `-setStroke`, and `-colorUsingColorSpace:` re-evaluate against current drawing appearance and convert `sRGB` / `Display P3` / `Extended Gray` components cleanly.
     - In `-[NSColor initWithCoder:]`, when `NSColorSpace == 6` (`NSNamedColorSpace`) and `NSCatalogName` is not `"System"` (e.g., `"Main"` or bundle catalog), look up `NSColorName` in `[NSBundle mainBundle]`'s `Assets.car`.
   - **Named Images, SF Symbols & Template Tinting (`NSImage.m`, `NSImageCell.m`, `NSButtonCell.m`)**:
     - Route `+[NSImage imageNamed:]` and `-[NSBundle imageForResource:]` through `CoreUI`: materialize multi-scale (`1x`, `2x`) `NSBitmapImageRep`s from LZFSE, LZVN, gzip, raw, Deepmap2, and `1003`->`1004` subimage atlas slices (`cui_catalog_decode_rgba`).
     - Materialize `PDF` (`NSPDFImageRep`), `SVG` / `ARGG` vector renditions into resolution-independent `NSCustomImageRep` / `Onyx2D` `CGPath` vector reps rasterized at the target destination `CGContext` CTM scale.
     - Implement `+[NSImage imageWithSystemSymbolName:accessibilityDescription:]` and `+imageWithSystemSymbolName:variableValue:accessibilityDescription:` backed by a clean-room MPL-2.0 system symbol `.car` / vector set for standard macOS chrome symbols (`chevron.right`, `magnifyingglass`, `xmark`, `plus`, `trash`, `gearshape`, `sidebar.left`, `folder`, `doc`).
     - Propagate CSI template rendering mode (`r->templateMode == 1 || 2`) to `[image setTemplate:YES]`; when drawing a template `NSImage` inside `NSButtonCell` / `NSImageView` / `NSMenuItem`, composite using destination-in alpha masking (`kCGBlendModeSourceIn`) tinted with `contentTintColor` / control state foreground color (`labelColor`, `secondaryLabelColor`, `controlAccentColor`, `disabledControlTextColor`).

---

### 2.3 CoreText, Auto Layout & View-Based AppKit Minimum Viable Engine (Phase 3)

#### A. AppKit Text Attribute Keys & Per-Arch `NSTextAlignment` ABI
1. **Exact `NSAttributedStringKey` Symbol Values (`Frameworks/AppKit/NSAttributedString.m:18-40`)**:
   - Stock macOS binaries compare or look up attributed-string keys against CoreFoundation/CoreText/UIFoundation string constants (`SDK: AppKit/NSAttributedString.h`, `host probe` string values). Update `AppKit` definitions to exact macOS ABI strings:
     - `NSFontAttributeName = @"NSFont"` (currently `@"NSFontAttributeName"`)
     - `NSParagraphStyleAttributeName = @"NSParagraphStyle"`
     - `NSForegroundColorAttributeName = @"NSColor"`
     - `NSBackgroundColorAttributeName = @"NSBackgroundColor"`
     - `NSLigatureAttributeName = @"NSLigature"`
     - `NSKernAttributeName = @"NSKern"`
     - `NSStrikethroughStyleAttributeName = @"NSStrikethrough"`
     - `NSUnderlineStyleAttributeName = @"NSUnderline"`
     - `NSStrokeColorAttributeName = @"NSStrokeColor"`
     - `NSStrokeWidthAttributeName = @"NSStrokeWidth"`
     - `NSShadowAttributeName = @"NSShadow"`
     - `NSTextEffectAttributeName = @"NSTextEffect"`
     - `NSAttachmentAttributeName = @"NSAttachment"`
     - `NSLinkAttributeName = @"NSLink"`
     - `NSBaselineOffsetAttributeName = @"NSBaselineOffset"`
     - `NSUnderlineColorAttributeName = @"NSUnderlineColor"`
     - `NSStrikethroughColorAttributeName = @"NSStrikethroughColor"`
     - `NSObliquenessAttributeName = @"NSObliqueness"`
     - `NSExpansionAttributeName = @"NSExpansion"`
     - `NSWritingDirectionAttributeName = @"NSWritingDirection"`
     - `NSCursorAttributeName = @"NSCursor"`
     - `NSToolTipAttributeName = @"NSToolTip"`
     - `NSSuperscriptAttributeName = @"NSSuperScript"`
   - Ensure `CoreText` (`kCTFontAttributeName`, `kCTForegroundColorAttributeName`, `kCTParagraphStyleAttributeName`, `kCTKernAttributeName`) aliases or recognizes both `"NS*"` and `"CT*"` keys (`kCTFontAttributeName == @"NSFont"`, `kCTKernAttributeName == @"NSKern"`, `kCTForegroundColorAttributeName == @"CTForegroundColor"` + fallback `@"NSColor"`).
2. **Per-Arch `NSTextAlignment` & `NSCellFlags2` (`Frameworks/AppKit/NSText.h:34-40`, `NSCell.m:119`)**:
   - Update `NSText.h` (`SDK: AppKit/NSText.h` `TARGET_ABI_USES_IOS_VALUES`):
     ```objc
     typedef NS_ENUM(NSInteger, NSTextAlignment) {
         NSTextAlignmentLeft      = 0,
     #if defined(__arm64__)
         NSTextAlignmentCenter    = 1,
         NSTextAlignmentRight     = 2,
     #else
         NSTextAlignmentRight     = 1,
         NSTextAlignmentCenter    = 2,
     #endif
         NSTextAlignmentJustified = 3,
         NSTextAlignmentNatural   = 4,
     };
     ```
     with legacy aliases `NSLeftTextAlignment = NSTextAlignmentLeft`, `NSRightTextAlignment = NSTextAlignmentRight`, `NSCenterTextAlignment = NSTextAlignmentCenter`, etc.
   - **Nib Decoding Translation (`NSCell.m:119`, `NSParagraphStyle.m`)**: Compiled `.nib` archives always store legacy NeXT alignment values (`0=Left, 1=Right, 2=Center, 3=Justified, 4=Natural`) inside `NSCellFlags2` bits `26..28` (`(flags2 >> 26) & 0x7`) and `NSParagraphStyle` `NSAlignment`. On `#if defined(__arm64__)`, map `nibAlign == 1 -> NSTextAlignmentRight (2)` and `nibAlign == 2 -> NSTextAlignmentCenter (1)`.

#### B. CoreText & Onyx2D CTM/Clip Glyph Rendering Contract
1. **Onyx2D FreeType Glyph Rasterizer (`Frameworks/AppKit/O2Context_builtin_FT.m:61-147`)**:
   - Compute full glyph-to-device matrix `M = textMatrix * CTM`. Decompose scale/orientation into FreeType's `FT_Matrix` (2x2 16.16 fixed-point, accounting for flipped `NSView` Y-axis when `M.d < 0` so glyphs render right-side-up in both flipped and unflipped contexts and rasterize sharply at `2x` Retina scale!).
   - Honor caller-supplied `advances` / `CGContextShowGlyphsAtPositions(ctx, glyphs, positions, count)` (accumulating floating-point user-space positions before transforming through `M`, eliminating integer `>> 6` drift).
   - Intersect every glyph bitmap quad with `O2GState` device clip bounding box (`x0..x1`, `y0..y1`) and multiply span coverage by the active `O2Context` clip mask when non-rectangular clipping is active (`O2Context_builtin_FT.m:62` `// FIXME: clipping`).
2. **CoreText Minimum Viable Engine (`Frameworks/CoreText/`)**:
   - Implement `CTFontDescriptor` (`CTFontDescriptorCreateWithNameAndSize`, `CTFontDescriptorCreateWithAttributes`, `CTFontDescriptorCopyAttribute`), `CTFontCreateUIFontForLanguage` / system font aliases (`.AppleSystemUIFont`, `.AppleSystemUIFontBold`, `.SFNS-Regular`, `.SFNSMono-Regular`, `Helvetica`, `HelveticaNeue`, `Menlo` mapped via fontconfig without returning `NULL`), `CTRun` (`CTRunGetGlyphCount`, `CTRunGetGlyphs`, `CTRunGetPositions`, `CTRunGetAdvances`, `CTRunGetStringIndices`, `CTRunGetAttributes`, `CTRunDraw`), `CTLine` (`CTLineCreateWithAttributedString`, `CTLineGetTypographicBounds`, `CTLineGetBoundsWithOptions`, `CTLineGetOffsetForStringIndex`, `CTLineGetStringIndexForPosition`, `CTLineDraw`), `CTTypesetter`, `CTFramesetter` (`CTFramesetterCreateWithAttributedString`, `CTFramesetterSuggestFrameSizeWithConstraints`, `CTFramesetterCreateFrame`), and `CTFrame` (`CTFrameGetLines`, `CTFrameGetLineOrigins`, `CTFrameDraw`).
   - Route AppKit `NSStringDrawing` (`-drawInRect:withAttributes:`, `-boundingRectWithSize:options:attributes:context:`) and `NSLayoutManager`/`NSTypesetter` through `CoreText` so AppKit and CoreText metrics never diverge.

#### C. Auto Layout Minimum Viable Engine (`PrivateFrameworks/CoreAutoLayout/` + `AppKit`)
1. **Umbrella & Directory Placement**:
   - On macOS (`SDK: System/Library/PrivateFrameworks/CoreAutoLayout.framework/CoreAutoLayout.tbd`), `NSLayoutConstraint`, `NSLayoutAnchor`, `NSLayoutXAxisAnchor`, `NSLayoutYAxisAnchor`, `NSLayoutDimension`, and `NSISEngine` live in `PrivateFrameworks/CoreAutoLayout.framework` and are re-exported by `Foundation.framework` and `AppKit.framework`. Implementing Auto Layout in `PrivateFrameworks/CoreAutoLayout/` matches Apple's exact Mach-O binary layout while keeping the solver in a self-contained single directory.
2. **Lexicographic Cassowary Simplex Solver (`NSISEngine`)**:
   - Variables: non-negative slack/error/dummy variables + unrestricted external view variables (`minX`, `minY`, `width`, `height` in window/alignment-rect coordinates).
   - **Lexicographic Objective Function**: Instead of a single float weight sum (`1000*e_req + 750*e_high + 250*e_low`), which suffers floating-point priority inversion when large window dimensions (`2560 px`) multiply low-priority error variables and overpower high-priority hugging constraints, use a **4-component lexicographic cost tuple** `(w_required, w_high, w_medium, w_low)` (or sorted active priority levels bucketed by exact `NSLayoutPriority` float `1..1000`) evaluated lexicographically during dual-simplex pivot selection (`spec: Badros & Borning Cassowary incremental simplex algorithm`).
   - Support incremental `addConstraint`, `removeConstraint`, `setConstant:` edit variables, and `translatesAutoresizingMaskIntoConstraints = YES` constraint synthesis (`NSAutoresizingMaskLayoutConstraint`).
3. **AppKit Layout Pass & Host-Measured Aqua Metrics**:
   - `NSView` properties & hooks: `translatesAutoresizingMaskIntoConstraints` (defaults to `YES` for programmatic `-initWithFrame:`, set to `NO` when decoded from nib with constraints or when developer sets `NO`), `constraints`, `addConstraint:`, `removeConstraint:`, `activateConstraints:`, `deactivateConstraints:`, `leadingAnchor`/`trailingAnchor`/`leftAnchor`/`rightAnchor`/`topAnchor`/`bottomAnchor`/`widthAnchor`/`heightAnchor`/`centerXAnchor`/`centerYAnchor`/`firstBaselineAnchor`/`lastBaselineAnchor`, `layoutGuides` (`NSLayoutGuide`), `needsUpdateConstraints`, `updateConstraints`, `needsLayout`, `layout`, `layoutSubtreeIfNeeded`, `fittingSize`.
   - `NSStackView`: translates `views` / `arrangedSubviews`, `orientation`, `alignment`, `distribution`, `spacing` (`8.0 pt` default), `edgeInsets`, and `detachesHiddenViews` into internal `NSLayoutConstraint`s.
   - **Host-Measured macOS Aqua Intrinsics (`NSViewNoIntrinsicMetric = -1.0`)**:
     - `NSButton` (push rounded, regular): alignment height `20.0 pt` (frame `32.0 pt` w/ `alignmentRectInsets = {5, 6, 7, 6}`), intrinsic width `max(68.0, ceil(titleWidth) + 24.0)`, `firstBaselineOffsetFromTop = 14.0 pt`.
     - `NSButton` (checkbox / radio, regular): alignment size `16.0 + 6.0 + ceil(titleWidth)` x `16.0 pt`.
     - `NSTextField` (bezeled regular): intrinsic height `22.0 pt`, width `NSViewNoIntrinsicMetric` (unless label/non-editable: `{ceil(textWidth) + 4.0, ceil(lineHeight)}`).
     - `NSPopUpButton` (regular): alignment height `20.0 pt`, width `ceil(maxItemWidth) + 32.0 pt`.
     - `NSSlider` (horizontal regular): height `20.0 pt`, width `NSViewNoIntrinsicMetric`.
     - Standard Aqua symbolic VFL spacings (`"-"`): sibling-to-sibling `8.0 pt`, superview-to-child margin `20.0 pt`.

#### D. View-Based `NSTableView` & `NSOutlineView`
- Extend `Frameworks/AppKit/NSTableView.m` (preserving cell-based fallback when delegate only implements `dataSource` `tableView:objectValueForTableColumn:row:`):
  - Decode `NSTableViewArchivedReusableViewsKey` (`NSDictionary<NSUserInterfaceItemIdentifier, NSNib *>`) in `-[NSTableView initWithCoder:]` into `_registeredNibsByIdentifier`.
  - Implement `-registerNib:forIdentifier:`, `-registeredNibsByIdentifier`, `-makeViewWithIdentifier:owner:` (dequeues from per-identifier reuse pool or instantiates registered `NSNib` with `owner`, caching `identifier` on the returned `NSView`).
  - Implement `NSTableCellView` (`IBOutlet NSTextField *textField`, `IBOutlet NSImageView *imageView`, `id objectValue`, `NSBackgroundStyle backgroundStyle`) and `NSTableRowView` (`selected`, `emphasized`, `interiorBackgroundStyle`, selection highlight drawing).
  - In `-reloadData` / visible-row layout pass: when `[_delegate respondsToSelector:@selector(tableView:viewForTableColumn:row:)]`, allocate/reuse `NSTableRowView` per visible row (`tableView:rowViewForRow:` or default `[NSTableRowView new]`), materialize cell views per column, set frames (or run subtree Auto Layout inside each cell view), and mount as real `NSView` subviews so mouse clicks and buttons inside cells dispatch through standard `NSView -hitTest:`.

---

### 2.4 CoreAudio HAL & AudioToolbox Contract (Phase 3)

#### Architectural Boundaries
1. **No BSD `/dev/dsp0` Shim**: macOS exposes zero `/dev/dsp*` nodes. All audio apps, SDL2, WebKit, AVFAudio, FMOD, and CoreAudio clients talk exclusively to `CoreAudio.framework` (`AudioObject*` HAL C API) and `AudioToolbox.framework` (`AudioComponent` / `AudioUnit` / `AudioQueue`).
2. **Real-Time Scheduling Primitives Already Landed in EdenOS**:
   - XNU (`Kernel/xnu/osfmk/kern/thread_policy.c`) implements Mach `thread_policy_set(thread, THREAD_TIME_CONSTRAINT_POLICY, ...)` real-time scheduling.
   - `libdispatch` (`Libraries/Libsystem/libdispatch/src/workgroup.c:341-385`) exports `os_workgroup_interval_create`, `os_workgroup_interval_start`, `os_workgroup_interval_update`, `os_workgroup_interval_finish`, `os_workgroup_join`, `os_workgroup_leave`, and `os_workgroup_interval_copy_current_4AudioToolbox`.

#### Kernel & User-Space Stack Contract
1. **Transport Backends (Pluggable HAL Driver Interface)**:
   - **Backend A — Headless Deterministic Clock + WAV Sink (Phase 3 immediate gate, zero hardware required)**:
     - Driven by a high-priority I/O pthread configured with `THREAD_TIME_CONSTRAINT_POLICY` (`period = bufferFrames / sampleRate` in Mach ticks, `computation = 0.5 * period`, `constraint = 0.9 * period`) and joined to the device's `os_workgroup_interval_t`.
     - Uses `mach_wait_until(nextCycleHostTicks)` (`mach_timebase_info` conversion) for jitter-free device-paced callbacks.
     - When `EDEN_AUDIO_WAV_OUT=<path>` is set in the environment, writes rendered `Float32` stereo frames into an IEEE-float RIFF/WAVE file (`format tag 0x0003`, `48000 Hz`, 2 ch) on `AudioDeviceStop`, enabling `<2s` deterministic host-vs-guest waveform differential testing inside `tools/warmvm`.
   - **Backend B — IOKit `EdenVirtIOSound` / `EdenHDAudio` UserClient (Phase 3/4 audible VM/hardware output)**:
     - Clean-room `IOAudioEngine`-compatible `IOService` + `IOUserClient` mapping a page-aligned shared sample ring buffer (`memoryType = 0`) and `EdenAudioEngineStatus` timestamp struct (`currentLoopCount`, `lastLoopTime` in `mach_absolute_time` ticks; `memoryType = 1`) into user space via `IOConnectMapMemory64`, backed by VirtIO-Sound (`PCI 0x1af4:0x1059` discovered via `IOPCIDevice`) or Intel ICH9 HDA (`PCI 0x8086:0x293e`).
2. **Mandatory `CoreAudio.framework` HAL Object Graph (`SDK: CoreAudio/AudioHardware.h`)**:
   - **`AudioObjectID = 1` (`kAudioObjectSystemObject`, class `kAudioSystemObjectClassID = 'asys'`)**:
     - `kAudioHardwarePropertyDevices` (`'dev#'`): `[2]` (plus `4` if virtual silent input enabled).
     - `kAudioHardwarePropertyDefaultOutputDevice` (`'dOut'`): `AudioDeviceID = 2`.
     - `kAudioHardwarePropertyDefaultSystemOutputDevice` (`'sOut'`): `AudioDeviceID = 2`.
     - `kAudioHardwarePropertyDefaultInputDevice` (`'dIn '`): `AudioDeviceID = 4` (silent input device returning zeroed PCM frames; apps opening duplex audio fail if `dIn ` returns an error code).
     - `kAudioHardwarePropertyTranslateUIDToDevice` (`'uidd'`): maps `CFStringRef` `"EdenAudioOutput:0"` -> `2`.
     - `kAudioHardwarePropertyIsInitingOrExiting` (`'inot'`): `UInt32 = 0`.
   - **`AudioObjectID = 2` (Default Output `AudioDevice`, class `kAudioDeviceClassID = 'adev'`)**:
     - `kAudioObjectPropertyName` (`'lnam'`): `CFSTR("EdenOS Audio Output")` (`Create`/`Copy` semantics: caller owns `CFStringRef` with `+1` retain count!).
     - `kAudioDevicePropertyDeviceUID` (`'uid '`): `CFSTR("EdenAudioOutput:0")` (`+1` retain).
     - `kAudioDevicePropertyTransportType` (`'tran'`): `kAudioDeviceTransportTypeBuiltIn` (`'bltn'`).
     - `kAudioDevicePropertyNominalSampleRate` (`'nsrt'`): `Float64 = 48000.0` (settable to `44100.0` / `48000.0` / `96000.0`, firing property listeners).
     - `kAudioDevicePropertyAvailableNominalSampleRates` (`'nsr#'`): `AudioValueRange[] = {{44100.0, 44100.0}, {48000.0, 48000.0}, {96000.0, 96000.0}}`.
     - `kAudioDevicePropertyBufferFrameSize` (`'fsiz'`): `UInt32 = 512` (settable within `16..4096`).
     - `kAudioDevicePropertyBufferFrameSizeRange` (`'fsz#'`): `AudioValueRange = {16.0, 4096.0}`.
     - `kAudioDevicePropertyStreams` (`'stm#'`, scope `Output`): `AudioStreamID[1] = {3}` (scope `Input`: `0` bytes, `noErr`).
     - `kAudioDevicePropertyStreamConfiguration` (`'slay'`, scope `Output`): `AudioBufferList` with `mNumberBuffers = 1`, `mBuffers[0] = { .mNumberChannels = 2, .mDataByteSize = bufferFrameSize * 8, .mData = NULL }`.
     - `kAudioDevicePropertyPreferredChannelsForStereo` (`'dch2'`): `UInt32[2] = {1, 2}`.
     - **`kAudioDevicePropertyPreferredChannelLayout` (`'srnd'`)**: `AudioChannelLayout` with `mChannelLayoutTag = kAudioChannelLayoutTag_Stereo` (`(101u << 16) | 2u`), `mChannelBitmap = 0`, `mNumberChannelDescriptions = 0`. *(Critical ABI requirement: SDL2, CoreAudio AUHAL, and AVAudioEngine query `'srnd'` size and data before starting playback.)*
     - `kAudioDevicePropertyDeviceIsAlive` (`'livn'`): `UInt32 = 1`; `kAudioDevicePropertyDeviceIsRunning` (`'goin'`): `UInt32 = 0/1`; `kAudioDevicePropertyLatency` (`'ltnc'`): `UInt32 = 0`; `kAudioDevicePropertySafetyOffset` (`'saft'`): `UInt32 = 64`.
     - `kAudioDevicePropertyWorkgroup` (`'wg  '`): returns retained `os_workgroup_t` created via `os_workgroup_interval_create("com.eden.audio.io", NULL)`.
   - **`AudioObjectID = 3` (Output `AudioStream`, class `kAudioStreamClassID = 'astr'`)**:
     - `kAudioStreamPropertyDirection` (`'sdir'`): `UInt32 = 0` (output).
     - `kAudioStreamPropertyStartingChannel` (`'schn'`): `UInt32 = 1`.
     - `kAudioStreamPropertyVirtualFormat` (`'sfmt'`) & `kAudioStreamPropertyPhysicalFormat` (`'pft '`): `AudioStreamBasicDescription` `{ .mSampleRate = 48000.0, .mFormatID = kAudioFormatLinearPCM, .mFormatFlags = kAudioFormatFlagsNativeFloatPacked, .mBytesPerPacket = 8, .mFramesPerPacket = 1, .mBytesPerFrame = 8, .mChannelsPerFrame = 2, .mBitsPerChannel = 32 }`.
     - `kAudioStreamPropertyAvailableVirtualFormats` (`'sfma'`) & `kAudioStreamPropertyAvailablePhysicalFormats` (`'pfta'`): array of `AudioStreamRangedDescription` entries for `44100/48000/96000 Hz` `Float32` stereo and `Int16` stereo.
   - **IOProc Lifecycle (`AudioDeviceCreateIOProcID`, `AudioDeviceCreateIOProcIDWithBlock`, `AudioDeviceStart`, `AudioDeviceStop`, `AudioDeviceDestroyIOProcID`)**:
     - Support multiple concurrent `AudioDeviceIOProcID`s per device (summing output `AudioBufferList`s into the device ring / WAV sink).
     - Pass `inNow` and `inOutputTime` `AudioTimeStamp` structs with `mFlags = kAudioTimeStampSampleTimeValid | kAudioTimeStampHostTimeValid | kAudioTimeStampRateScalarValid`, `mRateScalar = 1.0`, `mSampleTime = cycleIndex * bufferFrameSize`, and `mHostTime` advancing strictly monotonically in Mach ticks (`inOutputTime->mHostTime == inNow->mHostTime + framesToHostTicks(bufferFrameSize)`).
3. **`AudioToolbox.framework` & `AudioUnit.framework` Minimum Floor**:
   - Register built-in `AudioComponent`s: `kAudioUnitType_Output` (`'auou'`) subtypes `kAudioUnitSubType_DefaultOutput` (`'def '`), `kAudioUnitSubType_SystemOutput` (`'sys '`), and `kAudioUnitSubType_HALOutput` (`'ahal'`), manufacturer `kAudioUnitManufacturer_Apple` (`'appl'`).
   - Implement `AudioComponentFindNext`, `AudioComponentInstanceNew`, `AudioUnitSetProperty` (`kAudioUnitProperty_StreamFormat` incl. non-interleaved `kAudioFormatFlagIsNonInterleaved` float32 -> interleaved HAL conversion, `kAudioUnitProperty_SetRenderCallback`, `kAudioOutputUnitProperty_CurrentDevice`, `kAudioOutputUnitProperty_EnableIO`), `AudioUnitInitialize`, `AudioOutputUnitStart`, `AudioOutputUnitStop`, `AudioUnitRender`, and `AudioQueueNewOutput` / `AudioQueueAllocateBuffer` / `AudioQueueEnqueueBuffer` / `AudioQueueStart`.

---

### 2.5 SkyLight / QuartzCore / IOHID Phase 4 Boundaries

#### Architectural Rule (`Docs/CANON.md`)
`CoreServices/WindowServer` (legacy POSIX-shm `rpc.h`) is **frozen** as a diagnostic fallback and must never be extended toward macOS compatibility. Stock macOS GUI binaries never talk to POSIX-shm RPC; they connect to `com.apple.CARenderServer` via `SkyLight.framework` + `QuartzCore.framework`, share pixel buffers via `IOSurface.framework` (`IOSurfaceRoot.kext`), and receive input from `IOHIDFamily` -> `com.apple.iohideventsystem` -> `SkyLightServer`.

#### Current Live State (`W1`–`W8` Audit)
- **Kernel `IOSurface` (`Kernel/Extensions/IOSurface/IOSurfaceRoot.cpp` + `Frameworks/IOSurface/IOSurface.m`, `Docs/compat/W8.md`)**: Operational cross-process `IOBufferMemoryDescriptor` + `IOConnectMapMemory64`, global IDs, seed counter, use count, XPC dictionary transport, and Mach-port lookup (`W8COMPARE-PASS` 27/27 keys; 2 `KNOWN-DIFF`s on `MACH_NOTIFY_NO_SENDERS` vs creator connection close).
- **HID Pipeline (`Kernel/Extensions/RavynVirtIOHID` + `IOHIDFamily` + `hidd`, `W2`)**: Operational `IOHIDEvent` pipeline checking into `com.apple.iohideventsystem`; `SkyLightServer.c:525` connects via `IOHIDEventSystemClientCreateSimpleClient`.
- **`SkyLightServer` & `CARenderServer` (`CoreServices/SkyLightServer/`, `Docs/specs/skylight-{bootstrap,mig}.md`)**: Checks in all 10 `com.apple.WindowServer` Mach service names, serves host-probed MIG IDs `40202/40254/40273/40208` (session/connect) and `30263/30610/30242/30010/30059/30006/30025/30005` (window lifecycle), and runs `CARenderServerCore.c` (`CARenderProto.h` IDs `50101..50106`) compositing `ca_layer_node_t` trees + `IOSurfaceID`s to `/dev/fb` or offscreen `IOSurface`.

#### Exact Phase 4 Boundary Contracts & Remaining Gaps
1. **`IOSurface` Kernel Port-Right Lifetime (`Kernel/Extensions/IOSurface/`)**:
   - Close the two `W8` `KNOWN-DIFF`s: register `MACH_NOTIFY_NO_SENDERS` on the Mach port returned by `IOSurfaceCreateMachPort` (in-kernel `ipc_port` notification or daemon/kext port ref) rather than releasing `mMachPortRef` on creator `IOUserClient::clientClose`. Without this, short-lived helper processes or surface-swapping clients that pass a Mach port to `SkyLightServer` and release their local send right see mismatched `IOSurfaceIsInUse` states.
2. **Real 248-Byte (`0xf8`) SkyLight Event Delivery (`CoreServices/SkyLightServer/` <-> `Frameworks/SkyLight/`)**:
   - `SkyLightServer.c:476-520` currently ignores `(void)event` in `hid_event_cb` and sends only a 24-byte `msgh_id = 0` wakeup header on `conn->client[0]`.
   - **Boundary Contract**:
     - In `SkyLightServer`, extract event type, monotonic timestamp (`mach_absolute_time`), global pointer `(x, y)` / delta `(dx, dy)`, button bitmask, scroll deltas, and HID usage page/usage -> macOS virtual keycode (`kVK_*`) + modifier flags (`CGEventFlags`) from `IOHIDEventRef`.
     - Hit-test pointer events against visible z-ordered `swin` bounds (`windowLevel` descending, then front-to-back order list), routing keyboard events to the active key window's connection (`SLSSetFrontProcess` / key-window state).
     - Enqueue a `248`-byte (`0xf8`, `spec: Docs/specs/skylight-abi-audit.md` §3 `SLSClearEvent`) `SLSEventRecord` per connection, send the host-observed 24-byte `msgh_id = 0` Mach wakeup on `client[0]` (`SLSGetEventPort`), and serve `SLSGetNextEventRecordInternal` / `CGEventCreateNextEvent` from `SkyLight.framework` (`INFO_NEEDED`: run a 1-shot host interposer probe on `SLSGetNextEventRecordInternal` / `CGEventCreateNextEvent` after a mouse click to pin whether the 248B record rides a connection-port MIG fetch or shared memory ring; until pinned, keep the wire fetch isolated behind `SLSGetNextEventRecordInternal` inside `SkyLight.c` + `SkyLightServer.c` so `CGEvent` and `AppKit` `NSEvent` use only public/SPI `SkyLight` functions).
3. **Unified Window Backing Store & Z-Order Compositing (`SkyLight` + `QuartzCore` + `SkyLightServer`)**:
   - Attach each realized `swin` (`wid`) in `SkyLightServer` to either a `CAContext` (`CA_MSG_CREATE_CONTEXT` / `CA_MSG_COMMIT_TREE` with `window_id`) or a direct window `IOSurfaceID` (`CGSWindow` backing store for `NSGraphicsContext` software drawing).
   - Add `window_level` (`int32_t`, default `kCGNormalWindowLevel = 0`, menu bar `24`, popup `101`) and z-order doubly linked list (`SLSOrderWindow(cid, wid, mode, relativeToWid)` with `kCGSOrderAbove = 1`, `kCGSOrderBelow = -1`, `kCGSOrderOut = 0`), dirty-rect damage unioning, and back-to-front alpha compositing into the display framebuffer / headless capture `IOSurface`.
4. **AppKit Cutover & Host-Measured macOS Chrome Metrics (`Frameworks/AppKit/`)**:
   - Cut `AppKit` (`NSDisplay`, `NSWindow`, `NSApplication`, `NSEvent`) over from `WindowServer.backend` (frozen `CoreServices/WindowServer`) to `SkyLight.framework` (`SLSMainConnectionID`, `SLSNewWindow`, `SLSOrderWindow`, `SLSSetWindowShape`, `SLSGetEventPort`, `CGEvent`) + `QuartzCore` `CAContext` / `IOSurface` window backing buffers, removing `-Wl,-U,_CGSOrderedWindowNumbers` (`AppKit/Makefile:531`).
   - Enforce host-measured macOS Aqua window geometry in `+[NSWindow frameRectForContentRect:styleMask:]` / `-contentRectForFrameRect:` and `NSThemeFrame`:
     - `NSWindowStyleMaskTitled` top titlebar inset: **`28.0 pt`** (`52.0 pt` with unified toolbar; `0.0 pt` when `NSWindowStyleMaskFullSizeContentView` is set).
     - Window corner radius: **`10.0 pt`**; standard traffic-light button centers at `(20.0, 14.0)`, `(40.0, 14.0)`, `(60.0, 14.0)` from top-left (`12.0 pt` diameter).
     - Main menu bar height: **`24.0 pt`** (`SLSGetDisplayMenubarHeight(did, &h)`).

---

## 3. Prioritized Single-Directory Fleet Lane Specifications

All lanes below obey `AGENTS.md` fleet isolation rules:
1. **Strict Single-Directory Ownership**: Every lane owns **one** directory (`Owned Directory`). No two lanes share any source file. Cross-directory umbrella re-exports or `Frameworks/Makefile` `SUBDIR` additions happen exclusively in a serial integration commit after parallel lanes merge.
2. **In-Directory `<2s` Host-vs-Guest Differential Probes**: Each lane places its self-contained differential probe source inside `<Owned Directory>/tests/<probe>.{c,m}` so parallel workers never collide in `tools/tests/`. Each probe compiles with Apple Clang against the macOS host SDK (producing golden `KEY=VALUE` lines on the macOS arm64 host) and runs **unchanged** inside the warm HVF guest (`tools/warmvm` over `RavynVirtIOConsole`) in **`<2s`** total wall time.
3. **Ordering**: Strictly ordered by `Docs/CANON.md` Phase (`Phase 1` -> `Phase 3` -> `Phase 4`). Lanes within the same wave touch disjoint directories and can execute concurrently.

---

### Wave 1 — CANON Phase 1 (`dyld` + `libSystem` + `libobjc` ABI Floor)

#### Lane `P1-OBJC-ABI`: Desktop arm64 47-Bit `ISA_MASK`, Self-Protecting `__DATA_CONST` `_read_images` & Block Trampolines
- **CANON Phase**: Phase 1 (`libobjc`)
- **Owned Directory**: `Libraries/objc4/`
- **Exact File Ownership**:
  - `Libraries/objc4/runtime/isa.h`
  - `Libraries/objc4/runtime/objc-runtime-new.mm`
  - `Libraries/objc4/runtime/objc-block-trampolines.mm`
  - `Libraries/objc4/runtime/NSObject.mm`
  - `Libraries/objc4/CMakeLists.txt` (or `Libraries/objc4/Makefile` export list)
  - `Libraries/objc4/tests/p1_objc_abi_probe.m`
- **Implementation Contract**:
  1. Update `isa.h` for `#if __arm64__ && TARGET_OS_OSX` (default on EdenOS arm64; preserve `#elif __x86_64__` verbatim): `ISA_MASK = 0x00007ffffffffff8ULL`, `ISA_MAGIC_MASK = 0x001f800000000001ULL`, `ISA_MAGIC_VALUE = 0x001d800000000001ULL`, `shiftcls : 44`, `magic : 6`, `extra_rc : 8`, `RC_ONE = (1ULL<<56)`, `RC_HALF = (1ULL<<7)`.
  2. In `objc-runtime-new.mm` (`_read_images`), wrap in-place fixups to `__objc_selrefs`, `__objc_classrefs`, `__objc_superrefs`, and `__objc_protorefs` with a `mach_vm_region` + `mach_vm_protect(..., VM_PROT_READ | VM_PROT_WRITE | VM_PROT_COPY)` guard that restores `VM_PROT_READ` on exit whenever the target section resides in a read-only (`__DATA_CONST`) VM region.
  3. In `objc-block-trampolines.mm:456`, replace 32-bit `vm_remap()` with `mach_vm_remap()` so `imp_implementationWithBlock` succeeds on 16 KiB arm64 pages.
  4. Export `objc_alloc`, `objc_alloc_init`, `objc_allocWithZone`, `objc_opt_class`, `objc_opt_isKindOfClass`, `objc_opt_respondsToSelector`, `objc_opt_new`, `objc_opt_self`.
- **`<2s` Differential Probe (`Libraries/objc4/tests/p1_objc_abi_probe.m`)**:
  - Compiled on host (`clang -arch arm64 -framework Foundation`), run on host + guest (`tools/warmvm`, `<150 ms`):
    1. Prints `ISA_CLASS_MASK=0x%016llx` (`objc_debug_isa_class_mask == 0x00007ffffffffff8`).
    2. Maps a page at hint `0x0000002000000000ULL` (128 GiB, above the old 36-bit `0x1000000000` ceiling) via `mach_vm_allocate`, initializes an in-place class pair (`objc_initializeClassPair` + `objc_registerClassPair`), allocates an instance, retains 300x (exercising `extra_rc` overflow into sidetable), and messages it (`HIGH_VA_MSG=OK`).
    3. Defines a duplicate `@protocol(EdenConstProto)` across the main binary and an inline/companion `__DATA_CONST,__objc_protorefs` section; verifies `@protocol(EdenConstProto)` pointer coalescing and zero `SIGBUS` (`PROTO_CONST_FIXUP=OK`).
    4. Attaches a block via `imp_implementationWithBlock` returning `int64_t` + `id` (`BLOCK_IMP=42`).
    5. Calls `objc_opt_class`, `objc_opt_isKindOfClass`, `objc_opt_respondsToSelector`, `objc_alloc_init` directly (`OBJC_OPT=OK`).

#### Lane `P1-AVAIL-VER`: `@available` & `os_system_version` Product-Version Coherence
- **CANON Phase**: Phase 1 (`libSystem` / `libxpc`)
- **Owned Directory**: `Libraries/Libsystem/libxpc/`
- **Exact File Ownership**:
  - `Libraries/Libsystem/libxpc/c3_stubs.c`
  - `Libraries/Libsystem/libxpc/availability.c` (new, pure C11, zero CF dependency)
  - `Libraries/Libsystem/libxpc/Makefile` (or `CMakeLists.txt`)
  - `Libraries/Libsystem/libxpc/tests/p1_avail_probe.m`
- **Implementation Contract**:
  1. Replace the `return 0` stub of `_availability_version_check` in `c3_stubs.c` with `bool _availability_version_check(uint32_t count, const dyld_build_version_t versions[])`.
  2. Parse `/System/Library/CoreServices/SystemVersion.plist` once (`pthread_once`) for `ProductVersion` and `iOSSupportVersion`, with `sysctlbyname("kern.osproductversion", ...)` fallback; support `PLATFORM_MACOS` (`1`) and `PLATFORM_IOSMAC` (`6`).
  3. Implement `os_system_version_get_current_version`, `_system_version_plist_path`, and `_system_version_parse_string` matching host-probed struct layout and return codes.
- **`<2s` Differential Probe (`Libraries/Libsystem/libxpc/tests/p1_avail_probe.m`)**:
  - Runs in `<80 ms`: asserts `@available(macOS 11.0, *) == 1`, `@available(macOS 15.0, *) == 1`, `@available(macOS 26.3, *) == 1`, `@available(macOS 99.0, *) == 0`, direct `_availability_version_check(1, &{1, 0x001a0301}) == 1`, `_availability_version_check(1, &{1, 0x001a0400}) == 0`, and `os_system_version_get_current_version` tuple `== sysctl("kern.osproductversion")`.

#### Lane `P1-OSLOG-ISA`: Eager `OS_LOG_DEFAULT` ObjC `isa` Initialization
- **CANON Phase**: Phase 1 (`libSystem` / `libsystem_trace`)
- **Owned Directory**: `Libraries/Libsystem/libsystem_trace/`
- **Exact File Ownership**:
  - `Libraries/Libsystem/libsystem_trace/log.c`
  - `Libraries/Libsystem/libsystem_trace/init.c`
  - `Libraries/Libsystem/libsystem_trace/tests/p1_oslog_isa_probe.m`
- **Implementation Contract**:
  1. Ensure `_os_log_default.isa`, `_os_log_disabled.isa`, and `_os_log_null.isa` are bound to `objc_getClass("OS_os_log")` during `libSystem` initialization (post-`_objc_init`, before any image `+load` or C++ static constructors) rather than waiting for the first `os_log_create()`.
  2. Complete `_os_log_pack_init` (`log.c:564`) so `os/assumes.h` callers never hit missing-return UB.
- **`<2s` Differential Probe (`Libraries/Libsystem/libsystem_trace/tests/p1_oslog_isa_probe.m`)**:
  - Runs in `<80 ms`: inside a `__attribute__((constructor))` (before `main()` and before any `os_log_create()`), calls `object_getClass((id)OS_LOG_DEFAULT)`, `objc_retain((id)OS_LOG_DEFAULT)`, `objc_release((id)OS_LOG_DEFAULT)`, and `[(id)OS_LOG_DEFAULT isKindOfClass:objc_getClass("OS_object")]`, asserting `OS_os_log` class identity matches macOS host.

#### Lane `P1-DYLD-CONST`: `dyld` `__DATA_CONST` Seal Ordering & Chained Fixup Format 7 Audit
- **CANON Phase**: Phase 1 (`dyld`)
- **Owned Directory**: `Libraries/dyld/`
- **Exact File Ownership**:
  - `Libraries/dyld/src/dyld2.cpp`
  - `Libraries/dyld/src/ImageLoader.cpp`
  - `Libraries/dyld/src/ImageLoaderMachOCompressed.cpp`
  - `Libraries/dyld/src/MachOLoaded.cpp`
  - `Libraries/dyld/tests/p1_dyld_const_probe.c`
- **Implementation Contract**:
  1. Ensure `__DATA_CONST` segments remain writable through `sNotifyObjCMapped` (`dyld_image_state_bound`) and are sealed `VM_PROT_READ` immediately prior to running image initializers (`+load` / `__mod_init_func`) on both initial launch (`dyld2.cpp:6785`) and `dlopen` (`ImageLoader.cpp:538`).
  2. Verify/add `DYLD_CHAINED_PTR_ARM64E_USERLAND` (pointer format `7`) alongside `1`, `2`, `6`, and `12`.
- **`<2s` Differential Probe (`Libraries/dyld/tests/p1_dyld_const_probe.c`)**:
  - Runs in `<120 ms`: inspects `__DATA_CONST` VM region permissions via `mach_vm_region` inside a `__attribute__((constructor))` and inside `main()` + `dlopen()`ed dylib, asserting `(prot & VM_PROT_WRITE) == 0 && (prot & VM_PROT_READ) != 0` and validating chained bind/rebase slots.

---

### Wave 2 — CANON Phase 3 (Foundation Forwarding, Clean-Room Codecs, Auto Layout, CoreText & CoreAudio)

#### Lane `P3-FWD-ARM64`: AAPCS64 `objc_msgSend` Forwarding Trampoline & `NSInvocation`
- **CANON Phase**: Phase 3 (`Foundation`)
- **Owned Directory**: `Frameworks/Foundation/`
- **Exact File Ownership**:
  - `Frameworks/Foundation/NSObject/forwarding.m`
  - `Frameworks/Foundation/NSObject/msgSendv-Darwin_arm64.s`
  - `Frameworks/Foundation/NSInvocation.m`
  - `Frameworks/Foundation/NSMethodSignature.m`
  - `Frameworks/Foundation/NSCFTypeClasses.m` (remove `f2_hang_watch_init` debug thread)
  - `Frameworks/Foundation/Makefile`
  - `Frameworks/Foundation/tests/p3_forwarding_probe.m`
- **Implementation Contract**:
  1. Implement `_NSObjCForwardTrampoline` (arm64 assembly saving `x0..x8`, `q0..q7`, stack pointer) + `_NSObjCForwardArm64` (`forwardingTargetForSelector:` fast tail-call + full `NSInvocation` slow path).
  2. Implement full AAPCS64 `@encode` argument/return classifier (GPR `x0..x7`, FP/HFA `d0..d3`/`s0..s3`, 16B GPR pair `x0..x1`, `>16B` indirect `x8` sret, packed Darwin arm64 stack arguments).
  3. Rewrite `msgSendv-Darwin_arm64.s` to dispatch via `_objc_msgSend` (fixing `nil`, MSB tagged pointers, and 47-bit `ISA_MASK`), delete `NSInvocation.m:416` `printf` and `:438` struct `@throw`.
- **`<2s` Differential Probe (`Frameworks/Foundation/tests/p3_forwarding_probe.m`)**:
  - Runs in `<150 ms`: tests proxy `forwardingTargetForSelector:`, `forwardInvocation:`, and direct `NSInvocation` across 9 cases: 10-arg mixed GPR+FP+stack call, `CGPoint` (16B HFA `d0,d1`), `CGRect` (32B HFA `d0..d3`), 40-byte non-HFA struct (`x8` indirect sret), `NSRange` (16B `x0,x1`), `double` return, `id` return, `nil` target struct-zero return, and zero stdout pollution (`stdout` byte-identical to host).

#### Lane `P3-COREUI-FMWK`: Installable `CoreUI.framework` & `ARGG` Vector Decoder
- **CANON Phase**: Phase 3 (`CoreUI`)
- **Owned Directory**: `PrivateFrameworks/CoreUI/`
- **Exact File Ownership**:
  - `PrivateFrameworks/CoreUI/Makefile`
  - `PrivateFrameworks/CoreUI/car.h`, `PrivateFrameworks/CoreUI/car.c`
  - `PrivateFrameworks/CoreUI/CUICatalog.h`, `PrivateFrameworks/CoreUI/CUICatalog.m` (new ObjC facade)
  - `PrivateFrameworks/CoreUI/Info.plist` (new)
  - `PrivateFrameworks/CoreUI/tests/p3_coreui_probe.m`
- **Implementation Contract**:
  1. Build and stage `/System/Library/PrivateFrameworks/CoreUI.framework/Versions/A/CoreUI` (`rvn.framework.mk`, `FMWK_VERSION = A`).
  2. Export C11 `cui_catalog_*` APIs + minimal `CUICatalog` ObjC facade (`-initWithURL:error:`, named color lookup with `/` and `.` namespace normalization, appearance/scale scoring, `1003`->`1004` atlas crop, `PDF`/`SVG`/`ARGG` vector extraction).
  3. Add clean-room `ARGG` vector glyph path command parser.
- **`<2s` Differential Probe (`PrivateFrameworks/CoreUI/tests/p3_coreui_probe.m`)**:
  - Runs in `<200 ms` against a committed test fixture `test_assets.car`: compares host `NSImage`/`NSColor`/`CoreUI` outputs vs `cui_catalog_*` for LZFSE RGBA CRC32, Deepmap2 RGBA CRC32, atlas subimage RGBA CRC32, sRGB + Display P3 named color float4 tuples (`Aqua` vs `DarkAqua`), and vector glyph path bounds.

#### Lane `P3-AUTOLAYOUT`: Clean-Room `CoreAutoLayout.framework` (Lexicographic Cassowary Solver)
- **CANON Phase**: Phase 3 (`CoreAutoLayout`)
- **Owned Directory**: `PrivateFrameworks/CoreAutoLayout/` (new self-contained directory)
- **Exact File Ownership**:
  - `PrivateFrameworks/CoreAutoLayout/Makefile`, `Info.plist`
  - `PrivateFrameworks/CoreAutoLayout/cassowary.h`, `cassowary.c` (C11 4-tier lexicographic dual-simplex solver)
  - `PrivateFrameworks/CoreAutoLayout/NSISEngine.h`, `NSISEngine.m`
  - `PrivateFrameworks/CoreAutoLayout/NSLayoutConstraint.h`, `NSLayoutConstraint.m` (incl. `initWithCoder:` + VFL parser)
  - `PrivateFrameworks/CoreAutoLayout/NSLayoutAnchor.h`, `NSLayoutAnchor.m` (`NSLayoutXAxisAnchor`, `NSLayoutYAxisAnchor`, `NSLayoutDimension`)
  - `PrivateFrameworks/CoreAutoLayout/tests/p3_autolayout_probe.m`
- **Implementation Contract**:
  1. Stage `/System/Library/PrivateFrameworks/CoreAutoLayout.framework/Versions/A/CoreAutoLayout` (to be re-exported by `Foundation` and `AppKit` at serial integration, matching macOS SDK `.tbd` layout).
  2. Implement incremental Cassowary simplex solver with lexicographic priority buckets (`Required = 1000`, `High = 750`, `Medium = 500`, `Low = 250`, plus arbitrary float tie-ordering) so large coordinates never cause priority inversion.
  3. Decode `NSLayoutConstraint` from `NIBArchive` (`NSFirstItem`, `NSFirstAttribute`, `NSRelation`, `NSSecondItem`, `NSSecondAttribute`, `NSMultiplier`, `NSConstant`, `NSPriority`, `NSSymbolicConstant`).
- **`<2s` Differential Probe (`PrivateFrameworks/CoreAutoLayout/tests/p3_autolayout_probe.m`)**:
  - Runs in `<120 ms`: solves 12 constraint graphs (3-pane split with `2560pt` width + `250`/`750` hugging/compression priorities, VFL chains with standard spacings, aspect-ratio inequality, live `setConstant:` edit) and compares solved variable values within `1e-4` against host macOS `NSLayoutConstraint` / `CoreAutoLayout`.

#### Lane `P3-CORETEXT`: CoreText Shaping, Metrics, System Font Aliases & Frame Layout
- **CANON Phase**: Phase 3 (`CoreText`)
- **Owned Directory**: `Frameworks/CoreText/`
- **Exact File Ownership**:
  - `Frameworks/CoreText/Makefile`, `CoreText.h`
  - `Frameworks/CoreText/CTFont.h`, `CTFont.m`, `CTFontDescriptor.h`, `CTFontDescriptor.m`
  - `Frameworks/CoreText/CTLine.h`, `CTLine.m`, `CTRun.h`, `CTRun.m`
  - `Frameworks/CoreText/CTFramesetter.h`, `CTFramesetter.m`, `CTFrame.h`, `CTFrame.m`, `CTParagraphStyle.h`, `CTParagraphStyle.m`
  - `Frameworks/CoreText/tests/p3_coretext_probe.m`
- **Implementation Contract**:
  1. Align `kCT*AttributeName` string constants with `AppKit` (`kCTFontAttributeName = CFSTR("NSFont")`, `kCTKernAttributeName = CFSTR("NSKern")`, `kCTParagraphStyleAttributeName = CFSTR("NSParagraphStyle")`, accepting both `kCTForegroundColorAttributeName` and `CFSTR("NSColor")`).
  2. Implement `CTFontDescriptor`, `CTFontCreateUIFontForLanguage`, and fallback mapping for `.AppleSystemUIFont*` / `.SFNS*` / `Helvetica*` / `Menlo` onto shipped fontconfig TTFs (`Inter-Medium.ttf`, `NimbusSans-Regular.ttf`, `NimbusRoman-Regular.ttf`).
  3. Implement `CTRun`, `CTFramesetter`, `CTFrame`, hit-testing (`CTLineGetStringIndexForPosition`, `CTLineGetOffsetForStringIndex`), and `CTLineDraw` / `CTFrameDraw` passing positioned glyphs into `CGContext`.
- **`<2s` Differential Probe (`Frameworks/CoreText/tests/p3_coretext_probe.m`)**:
  - Runs in `<180 ms`: loads the exact same bundled `Inter-Medium.ttf` via `CGDataProvider` / `CTFontCreateWithGraphicsFont` on both macOS host and guest, comparing `CTFontGetAscent`/`Descent`/`Leading`, `CTLineGetTypographicBounds`, `CTLineGetOffsetForStringIndex`, and `CTFramesetterSuggestFrameSizeWithConstraints` within `0.05 pt`.

#### Lane `P3-APPKIT-UI`: AppKit Attribute ABI, `NSTextAlignment`, `CoreUI`/`CoreAutoLayout` Wiring, CTM/Clip Glyphs, `NSStoryboard` & View-Based `NSTableView`
- **CANON Phase**: Phase 3 (`AppKit` — runs after Wave 2 `P3-COREUI-FMWK`, `P3-AUTOLAYOUT`, `P3-CORETEXT` merge)
- **Owned Directory**: `Frameworks/AppKit/`
- **Exact File Ownership**:
  - `Frameworks/AppKit/Makefile`
  - `Frameworks/AppKit/NSAttributedString.m`, `NSText.h`, `NSCell.m`, `NSParagraphStyle.m`
  - `Frameworks/AppKit/O2Context_builtin_FT.m`
  - `Frameworks/AppKit/NSAssetCatalog.m`, `NSColor.subproj/NSColor.m`, `NSColor.subproj/NSColor_catalog.m`, `NSImage.m`, `NSImageCell.m`, `NSButtonCell.m`
  - `Frameworks/AppKit/nib.subproj/NSNibArchiveDecoder.m`, `nib.subproj/NSNib.m`, `nib.subproj/NSStoryboard.{h,m}`, `nib.subproj/NSStoryboardSegue.{h,m}`
  - `Frameworks/AppKit/NSView.m`, `NSStackView.{h,m}`, `NSLayoutGuide.{h,m}`, `NSWindow.m` (28pt titlebar metrics + Auto Layout pass)
  - `Frameworks/AppKit/NSTableView.m`, `NSTableCellView.{h,m}`, `NSTableRowView.{h,m}`
  - `Frameworks/AppKit/tests/p3_appkit_headless_probe.m`
- **Implementation Contract**:
  1. Fix all 23 `NS*AttributeName` string constants (`@"NSFont"`, `@"NSColor"`, etc.) and arm64 `NSTextAlignment` (`Center=1, Right=2`) + `NSCellFlags2` nib-alignment translation.
  2. Fix `O2Context_builtin_FT.m` `textMatrix * CTM` FreeType matrix transform (flipped views + 2x scale), caller glyph advances/positions, and `O2GState` rect/mask clipping.
  3. Link `CoreUI.framework` and `CoreAutoLayout.framework`; implement `+[NSColor colorNamed:{,bundle:}]`, `+[NSImage imageWithSystemSymbolName:accessibilityDescription:]`, template image tinting, `NSView` anchor/constraint/intrinsic methods, `NSStackView`, `NSStoryboard`, `NSNibArchiveDecoder` float/bool/unknown-view stand-ins, and view-based `NSTableView`.
- **`<2s` Differential Probe (`Frameworks/AppKit/tests/p3_appkit_headless_probe.m`)**:
  - Pure offscreen probe (no WindowServer connection required; renders into `NSBitmapImageRep` + `+[NSGraphicsContext graphicsContextWithBitmapImageRep:]`, `<350 ms`):
    1. Verifies `[NSFontAttributeName isEqualToString:@"NSFont"]` and arm64 `NSTextAlignmentCenter == 1`.
    2. Decodes a compiled Xcode 16/26 `NIBArchive` fixture containing Auto Layout constraints, `NSStackView`, float/bool `NSNumber`s, an unknown custom view subclass, and a view-based `NSTableView`; compares solved subview frames, decoded `NSCell` alignments, and materialized `NSTableCellView.textField.stringValue` host vs guest.
    3. Renders flipped + 2x-scaled clipped text and a template `NSImage` into an offscreen RGBA bitmap and checks bounding non-zero pixel boxes + tint color channels.

#### Lane `P3-COREAUDIO-HAL`: Clean-Room `CoreAudio.framework` HAL & Deterministic WAV Rig
- **CANON Phase**: Phase 3 (`CoreAudio`)
- **Owned Directory**: `Frameworks/CoreAudio/` (new self-contained directory)
- **Exact File Ownership**:
  - `Frameworks/CoreAudio/Makefile`, `Info.plist`
  - `Frameworks/CoreAudio/Headers/CoreAudio.h`, `AudioHardware.h`, `AudioHardwareBase.h`, `CoreAudioTypes.h`
  - `Frameworks/CoreAudio/AudioHardware.c`, `HALDevice.c`, `HALClock.c`, `HALWavSink.c`
  - `Frameworks/CoreAudio/tests/p3_coreaudio_hal_probe.c`
- **Implementation Contract**:
  1. Build `/System/Library/Frameworks/CoreAudio.framework/Versions/A/CoreAudio`.
  2. Implement HAL Objects `1` (System), `2` (Default Output Device), `3` (Output Stream), `4` (Silent Default Input Device) with all mandatory properties (§2.4), including `kAudioDevicePropertyPreferredChannelLayout` (`kAudioChannelLayoutTag_Stereo`), `kAudioStreamPropertyAvailableVirtualFormats`, `kAudioDevicePropertyWorkgroup` (`os_workgroup_interval_create`), and property-listener dispatch queues/procs.
  3. Drive registered `AudioDeviceIOProcID`s (and block IOProcs) on a `THREAD_TIME_CONSTRAINT_POLICY` pthread paced by `mach_wait_until` with strictly monotonic `mSampleTime` and `mHostTime`, writing optional IEEE-float WAV output when `EDEN_AUDIO_WAV_OUT` is set (and bridging to IOKit `EdenVirtIOSound` user-client ring buffer when present).
- **`<2s` Differential Probe (`Frameworks/CoreAudio/tests/p3_coreaudio_hal_probe.c`)**:
  - Runs in `<250 ms`: queries all mandatory HAL properties on System/DefaultOutput/Stream (verifying `noErr`, non-zero sample rate, valid `AudioChannelLayout` stereo/multi-channel tag, `AudioBufferList` channel match, and non-null `os_workgroup_t`), runs an IOProc synthesizing a 1000 Hz sine wave for 8 cycles (`4096` frames), verifies `mSampleTime` steps by `bufferFrameSize` each callback and `mHostTime` delta is within `[0.5x, 2.0x]` nominal Mach ticks, and (in guest WAV mode) validates output WAV RMS = `0.7071 +/- 0.001`.

#### Lane `P3-AUDIOTOOLBOX`: Clean-Room `AudioToolbox.framework` (`AUHAL` / `DefaultOutput` / `AudioQueue`)
- **CANON Phase**: Phase 3 (`AudioToolbox` — runs after `P3-COREAUDIO-HAL` merges)
- **Owned Directory**: `Frameworks/AudioToolbox/` (new self-contained directory)
- **Exact File Ownership**:
  - `Frameworks/AudioToolbox/Makefile`, `Info.plist`
  - `Frameworks/AudioToolbox/Headers/AudioToolbox.h`, `AudioComponent.h`, `AudioUnit.h`, `AUComponent.h`, `AudioQueue.h`, `AudioFile.h`, `ExtAudioFile.h`
  - `Frameworks/AudioToolbox/AudioComponent.c`, `AUOutput.c`, `AudioQueue.c`, `AudioFileWAV.c`, `AudioServices.c`
  - `Frameworks/AudioToolbox/tests/p3_audiotoolbox_probe.c`
- **Implementation Contract**:
  1. Build `/System/Library/Frameworks/AudioToolbox.framework/Versions/A/AudioToolbox` linking `CoreAudio.framework`.
  2. Implement `AudioComponent` registry + `DefaultOutput` (`'def '`), `SystemOutput` (`'sys '`), and `HALOutput` (`'ahal'`) output units with planar/interleaved `Float32` & `Int16` stream-format converter, `kAudioUnitProperty_SetRenderCallback`, `AudioQueue` output ring, and WAV/AIFF `AudioFile` / `ExtAudioFile` PCM I/O.
- **`<2s` Differential Probe (`Frameworks/AudioToolbox/tests/p3_audiotoolbox_probe.c`)**:
  - Runs in `<200 ms`: resolves `auou/def /appl` via `AudioComponentFindNext`, configures non-interleaved stereo `Float32` `48000 Hz` format, invokes offline `AudioUnitRender` + live `AudioOutputUnitStart` for 6 cycles, round-trips PCM frames through `ExtAudioFileCreateWithURL` / `ExtAudioFileRead`, and diffs component counts, render status codes, and PCM SHA-256 host vs guest.

---

### Wave 3 — CANON Phase 4 (IOSurface Port Lifetime, SkyLight Event/Compositor Pipeline & AppKit Cutover)

#### Lane `P4-IOSURFACE-PORTLIFE`: Per-Port `MACH_NOTIFY_NO_SENDERS` `IOSurface` Global Use Lifetime
- **CANON Phase**: Phase 4B (`IOSurface`)
- **Owned Directory**: `Kernel/Extensions/IOSurface/`
- **Exact File Ownership**:
  - `Kernel/Extensions/IOSurface/IOSurfaceRoot.cpp`
  - `Kernel/Extensions/IOSurface/tests/p4_iosurface_port_probe.c`
- **Implementation Contract**:
  - Track Mach-port global-use holds per vended Mach port right via `MACH_NOTIFY_NO_SENDERS` (decoupled from creator `IOUserClient::clientClose`), resolving the two `W8` `KNOWN-DIFF`s (`W8B afterdeath INUSE` and `W8 afterportdealloc INUSE`) so cross-process `AppKit` -> `SkyLightServer` surface handoff maintains exact `IOSurfaceIsInUse` semantics when client connections close.
- **`<2s` Differential Probe (`Kernel/Extensions/IOSurface/tests/p4_iosurface_port_probe.c`)**:
  - Runs in `<250 ms`: creates surface + Mach port, transfers send right to `exec`ed child, exits creator process, verifies `IOSurfaceIsInUse == 1` while child holds port and `== 0` within `50 ms` after child deallocates port (0 diffs vs macOS host).

#### Lane `P4-SKYLIGHT-SERVER`: Z-Ordered Window Surface Compositor & 248-Byte `IOHIDEvent` Translation
- **CANON Phase**: Phase 4C/4D (`SkyLightServer` + `CARenderServer`)
- **Owned Directory**: `CoreServices/SkyLightServer/`
- **Exact File Ownership**:
  - `CoreServices/SkyLightServer/SkyLightServer.c`
  - `CoreServices/SkyLightServer/CARenderServerCore.c`, `CARenderServerCore.h`, `CARenderProto.h`
  - `CoreServices/SkyLightServer/tests/p4_skylight_server_probe.c`
- **Implementation Contract**:
  1. Add `window_level`, z-order list (`SLSOrderWindow` above/below/out), window backing `IOSurfaceID` attachment, and dirty-rect damage unioning to `g_wins`, unified with `CARenderServerCore` layer-tree compositing into `/dev/fb` and target `IOSurface`s.
  2. Translate incoming `IOHIDEventRef` callbacks (`hid_event_cb`) into hit-tested 248-byte (`0xf8`) `SLSEventRecord` structs queued per connection, emit the 24-byte `msgh_id = 0` event-port wakeup on `client[0]`, and serve event dequeue requests on the per-connection MIG port.
- **`<2s` Differential Probe (`CoreServices/SkyLightServer/tests/p4_skylight_server_probe.c`)**:
  - Runs in `<300 ms`: creates 2 overlapping windows (`wid1` red, `wid2` blue), reorders `wid1` above `wid2`, composites to an offscreen `IOSurface`, verifies overlap pixel color transitions (`0xFF0000FF` -> `0xFFFF0000`), and verifies event-port wakeup + hit-tested window ID delivery.

#### Lane `P4-SKYLIGHT-CLIENT`: `SkyLight.framework` Window Backing, `SLSOrderWindow` & `CGEvent` Dequeue
- **CANON Phase**: Phase 4C (`SkyLight`)
- **Owned Directory**: `Frameworks/SkyLight/`
- **Exact File Ownership**:
  - `Frameworks/SkyLight/SkyLight.h`, `Frameworks/SkyLight/SkyLight.c`
  - `Frameworks/SkyLight/tests/p4_skylight_client_probe.c`
- **Implementation Contract**:
  1. Implement client-side `SLSOrderWindow`, `SLSSetWindowLevel`, `SLSGetWindowLevel`, `SLSGetOnScreenWindowList`, `SLSGetDisplayMenubarHeight` (`24.0 pt`), window `IOSurface` attachment (`SLSSetWindowAutofill` / surface bind), and 248-byte `SLSGetNextEventRecordInternal` / `CGEventCreateNextEvent` reader synced with `SkyLightServer`.
  2. Preserve Freedom policy on screen-capture / input-monitoring TCC checks (`CGPreflightScreenCaptureAccess() -> true`, `CGRequestScreenCaptureAccess() -> true`, `CGPreflightListenEventAccess() -> true`; tag host denials `FREEDOM` in probe comparisons).
- **`<2s` Differential Probe (`Frameworks/SkyLight/tests/p4_skylight_client_probe.c`)**:
  - Runs in `<250 ms`: exercises `SLSMainConnectionID` caching, `SLSNewWindow` -> `SLSOrderWindow(kCGSOrderAbove)` -> `SLSGetOnScreenWindowList` -> `SLSGetWindowBounds` -> `SLSGetDisplayMenubarHeight` -> `SLSReleaseWindow`, diffing return codes and state invariants against macOS host (`FREEDOM` tag on TCC preflight queries).

---

## 4. Execution DAG & Gate Summary

```text
Wave 1 (Parallel, CANON Phase 1 — unblocks Swift 6.x, SDK 26 ObjC, KVO/Undo):
  ├── P1-OBJC-ABI     (Libraries/objc4/)
  ├── P1-AVAIL-VER    (Libraries/Libsystem/libxpc/)
  ├── P1-OSLOG-ISA    (Libraries/Libsystem/libsystem_trace/)
  └── P1-DYLD-CONST   (Libraries/dyld/)
          │
          ▼  [Serial Phase 1 Integration + Warm-VM Probe Gate (<2s)]
Wave 2A (Parallel, CANON Phase 3 Foundations):
  ├── P3-FWD-ARM64    (Frameworks/Foundation/)
  ├── P3-COREUI-FMWK  (PrivateFrameworks/CoreUI/)
  ├── P3-AUTOLAYOUT   (PrivateFrameworks/CoreAutoLayout/)
  ├── P3-CORETEXT     (Frameworks/CoreText/)
  └── P3-COREAUDIO-HAL(Frameworks/CoreAudio/)
          │
          ▼  [Serial Stage + Umbrella Re-export Hook (Foundation re-exports CoreAutoLayout)]
Wave 2B (Parallel, CANON Phase 3 Consumers):
  ├── P3-APPKIT-UI    (Frameworks/AppKit/)
  └── P3-AUDIOTOOLBOX (Frameworks/AudioToolbox/)
          │
          ▼  [Serial Phase 3 Headless GUI + WAV Differential Gate (<2s)]
Wave 3 (Parallel, CANON Phase 4 Real WindowServer / HID / Compositor):
  ├── P4-IOSURFACE-PORTLIFE (Kernel/Extensions/IOSurface/)
  ├── P4-SKYLIGHT-SERVER    (CoreServices/SkyLightServer/)
  └── P4-SKYLIGHT-CLIENT    (Frameworks/SkyLight/)
          │
          ▼  [Phase 4 AppKit -> SkyLight/CAContext Cutover & Stock .app Launch Gate]
```
