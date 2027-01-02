<!-- SPDX-License-Identifier: MPL-2.0 -->
# ClokeOS study: from-scratch macOS app binary compatibility

Sprint CL1, research-only lane. Scope: what the ClokeOS reference checkout
(`../clokeos-ref`, no repository licence, contains GPL-3.0 Darling material)
teaches EdenOS about running unmodified macOS arm64/x86_64 binaries on a
from-scratch Apple-faithful system. Read-only study; nothing was built, booted
or installed from that tree.

**Clean-room note.** Nothing here is copied, quoted or paraphrased from ClokeOS
sources; only observations, ABI/format requirements, error messages, measured
numbers and file paths are recorded, in my own words. ClokeOS itself runs Mac
apps through Darling's Cocotron/Foundation frameworks, which EdenOS must not
do (GPL-3.0, and CANON forbids the layer). Everything below is therefore read
as *evidence about what real Mac binaries require*, not as a design to adopt.

**How to read the source keys.** `docs/<file>.md` refers to
`clokeos-darwin/docs/` in the reference tree; `macapps/…`, `libcompat/…`,
`swift/…`, `xlat/…`, `pd26/…` are component directories there. Numbers are as
measured by that project in QEMU (TCG or HVF, usually 1 vCPU) unless called
out as a host-Mac measurement.

## 0. Inventory

Documents read in full and what each contributes:

| Doc | Contribution |
|---|---|
| `kernel-20.6.md` | kernel-collection build recipe, host-clang traps, fileset header size |
| `pd26.md` | Darwin 25.5 base (xnu-12377), framework-layout clash, Swift overlay staging, PD traps |
| `fundus.md` | Finder clone on Cocotron: Open/Save panel bridging, drag-and-drop, measured AppKit semantics |
| `logic-dyld.md` | chained fixups, `minos`/SDK acceptance, libSystem symbol floor, Carbon/CoreServices stubs |
| `logic-libsystem.md` | 549-symbol libSystem gap list, workgroups, dispatch, availability functions, libobjc patch |
| `logic-launch.md` | 70+ rounds: real-app gap map, NIBArchive, Auto Layout, text, drawing, audio, CoreData |
| `logic-pro-gap.md` | per-library import census of a large app, work packages, effort ranking |
| `logic-stubs.md` | generated stub frameworks: per-symbol kinds, constants, ObjC classes, Security |
| `logic-installer.md` | flat xar + cpio installer; plain C libraries with Apple install names |
| `swift-runtime.md` | which Swift parts are open, runtime build, isa mask, deployment-target trap |
| `audio-stack.md` | HAL/IOAudioFamily design, measured latency, AudioToolbox, CoreMIDI, Accelerate |
| `titlebar.md` | measured macOS window metrics, per-window chrome protocol, compositor lights |
| `raven-port.md` | only the OS-side lessons (Mach exception ports, executable shared memory, Mach-O libc++) |
| `browser-study.md`, `webkit/README.md` | WebKitGTK cross-build facts, engine-vs-framework split |
| `cloke.md`, `store/README.md`, `macapps/README.md` | packaging, Homebrew-on-Darwin requirements, framework staging |
| `translation-study.md`, README | translation/JIT measurements, commpage, page size, page tables |
| `recovery/release-bullets.md` | release/boot details (not compatibility-relevant) |

Cross-checks done with `rg` in the reference tree: `macapps/nibarchive.py`
(format facts), `macapps/carcolors.py` / `macapps/carimages.m` (Asset Catalog
handling), `dmg/dmg.c` (UDIF/HFS+ reader), `xlat/ucrun.c` (Mach trap and BSD
call set a real libSystem needs), `libcompat/missing.py` (import-vs-export
diffing), `pd26/macsys/clokeos-macapp` (load-command sniffing), `swift/build.sh`
and `swift/patches` (isa mask, deployment target).

## 1. Kernel / XNU / Mach traps / commpage / BSD syscalls

### 1.1 Base and kernel build

- Base is a Darwin 20.5 system (`Darwin 20.5.0`, xnu-7195) on ClokeOS 3, moving to
  an xnu-12377.121.6 (Darwin 25.5) one in ClokeOS 4.
- There is **no runtime kext loading**: `kextload`/`kmutil` do not exist; kexts
  are linked into one prelinked kernel collection (`MH_FILESET`) before boot.
  A driver "exists" only if it is in that collection's kext list.
- Building that collection with a modern Apple clang needs three fixes, each a
  hard failure otherwise: stack protector off (otherwise panic in
  `IOLibInit`), a much larger Mach-O header pad (the fileset header, ~13 KB with
  all kexts, otherwise overwrites `__TEXT,__const` jump tables and the kernel
  branches into the middle of a function), and kexts linked as bundles with the
  project's own ld64 (only bundles carry rebase info; otherwise
  `kmod_info.start` stays unrelocated and corecrypto never registers its PRNG).
- Consequence for EdenOS: kernel-collection layout and header padding are
  ABI-relevant, not cosmetic; and a booting kernel proves nothing about
  relocations having been applied.

### 1.2 Page size and address space (arm64)

- 16 KiB pages. `vm_page_mask` is 0x3FFF on arm64, 0xFFF on x86_64. The arm64
  commpage at `0xFFFFFC000` must carry the **page-shift bytes at offsets
  0x24/0x25/0x37 = 14**; without them `vm_page_size` becomes 1 and libmalloc
  hands out odd addresses, so `ldaxr` on an unaligned lock takes a data abort.
  With `user_timebase` at 0xC090 left 0, libSystem asks the kernel via
  `mach_absolute_time` (Mach trap -3) instead of reading the commpage — a
  workable fallback but a timing-behaviour difference.
- ClokeOS's arm64 kernel in the VM has **39-bit user addresses only**:
  `mmap` above 2^39 succeeds and the first access *hangs the process* rather
  than faulting. Any JIT/emulator window must be validated to lie below that.
- The x86_64 commpage address (`0x7fffffe00000`, top 2 MiB below 2^47) is not
  mappable in an arm64 guest, so x86 code under translation cannot read a
  real x86 commpage; it must be intercepted or patched.
- arm64 executables are always PIE and cannot be placed at the x86_64 image
  base (4 GiB); `-image_base`/`-no_pie` are ignored for arm64.

### 1.3 Mach trap surface a real libSystem initializer needs

Measured from a working translator, the minimum trap set is small but exact:
`mach_reply_port`, `thread_self_trap`, `task_self_trap`, `host_self_trap`,
`mach_timebase_info`, `mach_vm_allocate/deallocate/map/protect`,
`mach_port_allocate/deallocate`, `thread_set_tsd_base` (thread pointer),
`semaphore_create/signal/signal_all/wait/timedwait`, `mach_msg`, and
`clock_get_time` on the clock ports (MIG id 1000). Port names may be faked, but
`task_get_special_port` must answer `MACH_PORT_NULL` when there is no bootstrap
server, and `host_info` / `host_get_clock_service` must answer plausibly or
libSystem's initializer loops.

A minimal MIG server inside `mach_msg` is enough for a non-Objective-C,
non-CoreFoundation process. As soon as AppKit/CoreFoundation is involved the
real Mach service namespace (launchd, bootstrap, window server, XPC) is
required; the translator project lists "anything needing a Mach service" as
its hard boundary.

### 1.4 BSD syscalls that matter beyond the obvious

- `shared_region_check_np` must return EINVAL (no shared cache) rather than
  pretend a cache exists.
- `csrctl`, `bsdthread_register`, `thread_selfid`, `__mac_syscall` are called
  by libc/libpthread at start.
- `fcntl`: `F_CHECK_LV` must succeed; `F_ADDFILESIGS*` may answer ENOTSUP;
  `F_GETPATH` is used by real apps.
- `__semwait_signal` is how libc implements `usleep`/`nanosleep`; a stub that
  returns immediately turns every sleep loop into a spin (145k calls observed
  in one test).
- `sysctl` must answer `hw.machine`, `hw.pagesize`, `hw.cputype`, `hw.ncpu`,
  `hw.physicalcpu`, `hw.activecpu`, `physmem`, `kern.ostype`,
  `kern.osproductversion`, `kern.osversion`; "the host's answers" (arm64 host
  answering an x86_64 guest) produce visible inconsistencies like
  `uname -a` reporting the host kernel.
- Pthread primitives are kernel-visible and versioned: psynch mutex/cond/rw
  calls must return Apple's `updatebits`/sequence semantics, or libpthread
  corrupts its own lock words. The base system's libpthread also has an
  `__ulock_wait/wake` mutex backend selected by `PTHREAD_MUTEX_USE_ULOCK=1`;
  an emulator that implements only ulock gets plain mutexes but not recursive
  or error-checking ones (those take the psynch path).
- `posix_spawn` descriptor layout (XNU `spawn_internal.h`) is an ABI fact:
  1040-byte file-action records, `PSFA_OPEN` path at offset 6 of the union (not
  8), `POSIX_SPAWN_SETEXEC/SETPGROUP/SETSIGDEF` are the ones shells and
  `system()`/`popen()` actually use.
- Darwin BSD call numbers **and** LP64 structure layouts are identical on
  x86_64 and arm64, so a cross-arch layer needs no struct translation (unlike
  Linux). This is the single biggest simplification for any Rosetta-like work.
- Kernel defects seen and worked around (not EdenOS's to copy, but useful as
  test cases): ext4 mount panic in `Ext4FileSystemDriver` (NULL deref at 0x78),
  `hfs.kext` panic on a disk without HFS+, a Unix socket that exists only as
  `SCM_RIGHTS` cargo losing its data on the receiver (reproduced on macOS too),
  `gethostuuid()` hanging the kernel when gettext asks CFPreferences, Darwin's
  `poll` setting `POLLPRI` on readable pipes, missing `SOCK_SEQPACKET`,
  missing SysV shared memory, `TPIDR_EL0` zeroed on every task switch.

### 1.5 Identity, availability, real-time

- On XNU 20.5 `kern.osproductversion` is empty and the shipped
  `SystemVersion.plist` said 11.7, while `_availability_version_check` and
  `___isPlatformVersionAtLeast` returned 0 for *every* question, including
  the version that was actually reported. Any `@available` branch in a Mac
  binary then takes the "old OS" path.
- The replacement strategy that worked: report the larger of the product
  version in `SystemVersion.plist` and the highest `LC_BUILD_VERSION minos` of
  all loaded images (so a process that loaded code built for 15.6 sees 15.6,
  while old tools still see 11.7), with an environment override; Mac Catalyst
  (platform 6) is compared against the iOS version; other platforms answer
  "yes". `BuildVersion` stays the vendor's own.
- The Swift 6.4 concurrency runtime performs `#available(macOS 26.4)`; with a
  15.6 answer it aborts with a fatal error inside the executor. Either the
  runtime build's deployment target or the reported version must be coherent —
  an interposer that lets every availability check pass was the working
  stopgap.
- `THREAD_TIME_CONSTRAINT_POLICY` **is** honoured by XNU 20.5: a 300-wakeup
  test went from 408 µs median lateness (76 ms p95) to 3 µs (18 µs p95). So
  real-time audio threads are feasible without kernel changes. `os_workgroup`
  objects, by contrast, were user-space bookkeeping only (no kernel work
  interval, no port export).
- `thread_policy` must be implemented as the real MIG call (thread_act ids
  3616/3618) because `thread_policy_set` already exists and apps read back
  what they set.

## 2. dyld / Mach-O loading / shared cache / libSystem

### 2.1 What dyld accepts without complaint

Measured by `dlopen(RTLD_NOW)` of four real Logic binaries (C++/CoreFoundation,
`LC_DYLD_CHAINED_FIXUPS`, `minos 15.6`, `SDK 26.0`, `@rpath` install names):

- chained fixups are applied correctly (rebases and binds, including C++
  vtables); `minos`/SDK are never checked, only echoed in error text;
- weak-definition coalescing works (`__Znam`, `__ZdlPv`, typeinfo names);
- one- and two-level namespace, re-export chains and `@rpath` behave as on a
  Mac — `@rpath` is resolved against the **main executable's** `LC_RPATH`
  list, so a `dlopen` from a program without rpaths fails even when the file
  sits beside the library;
- compatibility versions are the only version check dyld performs (a libc++
  whose current version is older than the app's expectation loads fine as long
  as the compat version matches and the imported symbols exist).

The recurring diagnostic problem: **dyld reports one missing library, then one
missing symbol, per run**. Every project that got anywhere built a static
"import set minus export set" tool first (this is the same role EdenOS's
`compat_audit` and SDK-`.tbd` comparisons play) and used `DYLD_PRINT_APIS=1`
for the real message behind "image not loaded".

### 2.2 The libSystem symbol floor

For one 98-binary application (arm64) the unique import set from libSystem was
549 symbols, of which 65 were missing on the base system; the project closed
the gap to 0 with its own library re-exported from `libSystem.B`. What was
missing is a useful floor list for any fresh Darwin-compatible libSystem:

- `os_workgroup_*` (join/leave/cancel, interval start/update/finish, arena,
  `copy_port`), `pthread_qos_max_parallelism`,
  `pthread_time_constraint_max_parallelism`, `semaphore_signal_all`;
- `dispatch_barrier_async*`, `dispatch_block_cancel/testcancel`,
  `dispatch_block_create_with_qos_class`, `dispatch_get_current_queue`,
  `dispatch_get/set_specific`, plus `OS_dispatch_queue`/`OS_dispatch_source`/
  `OS_os_log` as **exported ObjC classes** (they exist in libSystem only as
  local symbols; exporting them required rewriting the export trie);
- `os_signpost_*`, `CC_MD5`/`CC_SHA1` one-shots, `OSAtomicEnqueue/Dequeue`
  (lock-free with a 128-bit ABA counter; `ldaxp/stlxp` on arm64,
  `cmpxchg16b` on x86_64), `OSAtomicFifo*`, `__atomic_load/store/exchange/
  compare_exchange`;
- `strtonum`, `uuid_parse`, `srand48`/`drand48`/`sranddev`, `vsscanf_l`,
  `removefile` (+state), `vm_page_mask`, `__cospi`, complex multiply/divide
  helpers, `__powidf2`/`__powisf2`, `__isinf*`/`__isnan*`, SIMD helper
  functions, `_matrix_identity_double3x3`;
- `___chkstk_darwin` (clang emits it for frames over 4 KiB; its absence is the
  single most common first failure for host-built binaries),
  `__strncat_chk` and other FORTIFY variants, wide `swscanf` (`sscanf` alone is
  not enough), `kevent64`, `getattrlistbulk`, `fsgetpath`, `searchfs`.

Two behavioural traps inside that list:

- `dispatch_barrier_async` was missing because the stock build linked
  libdispatch against an export list that dead-stripped it; restoring it
  required an offset into the shipped binary. Symbol presence is not the same
  as a stable internal layout — EdenOS should export the API, not patch around
  a stripped build.
- `os_log_create` returned a plain struct whose first word (the `isa`) was 0;
  ARC's `objc_release` then dereferenced a null class and killed the process
  in `-[X .cxx_destruct]`. A log handle must be a real ObjC object (and, being
  cached, must be retained for its users). The same class of bug hit the
  placeholder `OS_dispatch_*` objects, which looped in the forwarding path
  because they were root classes without `methodSignatureForSelector:`.

### 2.3 Two CoreFoundations in one process (the deepest structural trap)

- The base system's own daemons and its AppKit use `/usr/lib/libCoreFoundation.dylib`
  and `/usr/lib/libFoundation.dylib`; Darling's frameworks define the same
  class names. Putting Darling's CF at the real
  `/System/Library/Frameworks/CoreFoundation.framework` breaks the daemons, so
  Mac apps were started with `DYLD_FRAMEWORK_PATH` pointing at a private
  directory instead.
- Any process that ends up with both (because a system library pulls the
  base system's one) gets duplicate `__NSCFType`, `__NSCFNumber`,
  `__NSCFBoolean`; ObjC keeps the first registration and the loser's
  subclass is abstract. The visible symptom was
  `-[NSNumber objCType] requires a subclass implementation` thrown during a
  real app's startup, and later crashes inside `-[NSDocument initWithType:]`.
- The working fix was a `DYLD_LIBRARY_PATH` directory holding
  `libCoreFoundation.dylib` and `libFoundation.dylib` symlinked to the chosen
  implementations, so dyld never loads the second copy. For EdenOS the lesson
  is the inverse and stronger: there must be exactly one CF/Foundation pair in
  the system, reachable under the Apple install names.

### 2.4 Framework layout: `Versions/C` vs `Versions/A`

- Mac binaries link `/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit`
  and `.../Foundation.framework/Versions/C/Foundation`. The base system's own
  AppKit is `Versions/A` and its Foundation is a flat
  `/usr/lib/libFoundation.dylib`, which is how a launcher can tell a "Mac app"
  from a native one by reading load commands (dyld keeps the tail after
  `Versions/C` when redirecting).
- `Versions/C` is what Logic and Darling's build both use, so serving it is
  not optional. A symlink under `/System/Library/Frameworks` does not help when
  the implementation must differ from the system one — hence the path redirect.

### 2.5 ObjC runtime details that break real apps

- **`__DATA_CONST` writes.** `objc4-781` (Darwin 20.5) rewrites protocol
  and class references in place when the same protocol/class exists in several
  images. Binaries built with current SDKs place `__objc_protorefs` and class
  refs in `__DATA_CONST`, which dyld makes read-only after binding; the write
  is a SIGBUS on arm64. The crash appears during `_read_images`, before any
  `+load` and before an inserted crash reporter's constructor, so it looks
  like "the process died silently". Fix: `mprotect` the page writable around
  the remap (or keep the references writable). EdenOS must not assume
  `__DATA_CONST` is immutable during image registration.
- **isa mask.** arm64 `libobjc` in that base used the iOS-style mask
  `0x0000000ffffffff8`; the open-source Swift runtime hardcodes Apple macOS's
  `0x00007ffffffffff8`, so every ObjC-interop object access crashed in
  `swift_getObjectType`. One define plus one mask constant, but it is an ABI
  fact: the arm64 isa mask is part of the runtime contract.
- **`objc_claimAutoreleasedReturnValue`.** Missing in 781-era libobjc; any
  binary compiled for macOS 12+ that calls it fails to bind. This is why the
  Swift runtime had to be built with deployment target 11, and a real app
  built for 15.6 needs either a newer objc4 or a shim.
- **No block IMPs.** `imp_implementationWithBlock` aborts, so tracing and
  AppKit shims must use plain C functions; `objc_setExceptionPreprocessor` is
  the practical hook for logging every thrown exception with a call chain.
- **Forwarding and `NSInvocation` are calling-convention code.** On arm64 the
  forwarding thunk and `NSInvocation` must implement Apple's convention exactly
  (aggregate returns via the hidden pointer, floating-point results in the
  v-registers, integers in x0/x1). That stack had to reimplement it for arm64
  and checked it by generating random signatures and comparing against clang's
  own codegen (3,200 cases); its x86_64 path placed float/double returns in the
  wrong registers, which only shows up in KVO, undo, proxies and distributed
  objects. If EdenOS reimplements forwarding, this is the test to port.
- **Crash reporting needs a Mach exception port.** A stack overflow cannot
  deliver SIGSEGV on the overflowed thread; the kernel killed the process with
  SIGILL and no handler ran. Serving the task's exception port from a separate
  thread (plus `sigaltstack` on every thread) was the only way to see these.
- **Relative method lists, selector stubs, `__objc_protolist`/`__objc_protorefs`
  and pure-Swift classes** were individually tested and are *not* problems by
  themselves — useful negative results that stop people chasing the wrong bug.

### 2.6 Export-trie surgery (a technique, not a recommendation)

Two tricks were needed because stock system libraries hid things:
re-exporting local `OS_*` ObjC classes by rewriting the export trie (moving the
`__LINKEDIT` tail, dropping and re-making the signature), and *hiding* a
defective export so dyld falls through to a replacement by flipping the last
byte of its trie edge. Both work, both are tied to one exact library build.
EdenOS's equivalent is simply to export the right symbols from its own
libraries.

## 3. Swift runtime, concurrency, framework overlays

### 3.1 What is open and what is not

- `libswiftCore` builds from the Swift 6.4 tree (`Runtimes/Core`) with a host
  Swift toolchain, no LLVM checkout, ~15 min per architecture; result depends
  only on libSystem, libc++ and libobjc. `libswift_Concurrency`,
  `_StringProcessing`, `_RegexParser`, `RegexBuilder`, `Synchronization`,
  `Observation` build from the same tree's supplemental targets.
- The **Darwin, ObjectiveC, CoreFoundation, IOKit, os, UniformTypeIdentifiers
  overlays are closed** in current Swift; the last open copy is the Swift 5.3
  tree (`stdlib/public/Darwin`, `stdlib/public/Platform`), which is still
  ABI-plausible because those overlays have been ABI-stable.
- Foundation splits three ways: `FoundationEssentials` (open, builds, and
  supplied 153 of the 424 `$s10Foundation…` symbols one app imported), the
  ObjC bridging layer (closed; the 5.3 open overlay supplied 134 more), and
  `FoundationInternationalization` (needs the ICU data package). Still missing
  afterwards: `URLRequest`, `URLResourceValues`, the `String`-as-`NSString`
  API, `NSCoder`, `FormatStyle`, markdown `AttributedString`, Combine
  publishers.
- SwiftUI (2,076 symbols, 14 binaries in that app) and Combine (179) are the
  wall; an OpenSwiftUI-class reimplementation is the only route.

### 3.2 Build/ABI requirements that are easy to get wrong

- **Library evolution is mandatory.** Apple's Foundation is built with
  `-enable-library-evolution`; a non-resilient rebuild passes resilient structs
  directly (`self` in x20) and every call from an Apple-built binary lands with
  metadata/witness tables in the wrong registers. The symptom was a SIGSEGV
  inside `___chkstk_darwin` with a garbage value-witness size.
- **ABI module naming.** Building `FoundationEssentials` with
  `-module-abi-name Foundation` is what makes the symbols mangle as
  `$s10Foundation…`.
- **Type-own members.** Members that Apple's overlay defines *on* a type (e.g.
  `URL._bridgeToObjectiveC`) mangle in that type's module; extensions in a
  second module mangle with an `E` suffix. Symbol aliasing is needed for those
  — and aliasing a type descriptor creates a second type and loses
  conformances, so only function aliases are safe.
- **`@frozen` layout is compiled into clients.** `AnyPublisher`,
  `AnySubscriber`, `Subscribers.Demand/Completion` and SwiftUI's `Image`,
  `Text`, `Color` must have identical stored fields; a resilient rebuild
  returns them indirectly and callers crash writing through an unset register.
- **Metadata must exist, not just symbols.** Generic instantiation
  (`Published<SwiftUI.Image>`) reads type descriptors and metadata accessors;
  trap labels are read as metadata (`brk #1` = 0xd4200020) and fault in
  `areAllTransitiveMetadataComplete`. Generating placeholder types with the
  right kind, nesting, generic arity *and* protocol requirement lists (so
  witness tables line up) got a real app past metadata instantiation.
- **The runtime finds images itself** through
  `_dyld_register_func_for_add_image`; the compiler emits `__swift5_types`,
  `__swift5_protos`, `__swift5_fieldmd`, `__swift5_typeref`, `__swift5_reflstr`,
  `__swift5_entry`, and `__objc_imageinfo` carries the Swift bits for libobjc.
  Nothing OS-specific is required beyond that registration hook.
- **Deployment target.** For targets below 10.14.4 the compiler embeds a Swift
  runtime in the app; with a macOS 15 target the closed overlays are
  `LC_LOAD_WEAK_DYLIB`, so only *used* symbols matter. `-static-stdlib` is no
  longer supported for Apple platforms.
- **Concurrency** loads `/usr/lib/system/libdispatch.dylib` by path and needs
  `voucher_copy`/`voucher_adopt`; the version check described in §1.5 applies.

### 3.3 Bridging-correctness bug worth remembering

`URL: _ObjectiveCBridgeable` in Apple's Foundation wraps and **retains** the
source `NSURL` when a URL is created from one. The reimplementation built a
fresh URL from the string instead; a round trip
(`_unconditionallyBridgeFromObjectiveC` → `_bridgeToObjectiveC` → witness
`destroy`) freed a box the caller still pointed at, which surfaced much later
as heap corruption (`free_list_checksum_botch`) in an unrelated getter.
Bridging functions have ownership conventions (`__owned` vs guaranteed,
`Optional` handling) that are part of the ABI even though they are not in any
header.

## 4. Frameworks and the real-app gap map

### 4.1 Headline numbers for one large hybrid AppKit/SwiftUI app

From the package census (98 Mach-O files, universal x86_64+arm64, SDK 26.0,
`minos 15.6`, chained fixups, ~8,900 external (library, symbol) pairs):

- ~3,000 imports are Swift symbols of SwiftUI/Combine/Foundation overlay/
  RealityKit/Charts; ~1,800 are Swift runtime/overlays.
- Of the C/ObjC remainder, roughly 2,000 are name-covered by a
  Darling+libcompat stack and ~2,000 are covered by nothing: Audio*,
  Accelerate, Metal, AV*, CoreMedia, Carbon, CoreServices spotlight/apple-event
  APIs, Security code-signing.
- Biggest single C gaps: Foundation 231 non-Swift names (37 missing, mostly
  error-domain constants and `NSExtensionMain`), CoreGraphics 273 (34 missing),
  AppKit 551 (45 missing), QuartzCore 84 (24 missing), CoreText 60 (9),
  CoreData 35 (12), ImageIO 16, CoreImage 12, ApplicationServices 29,
  CoreServices 125, Carbon 20, Accelerate 177, AudioToolbox 98.
- Not one of these numbers says the implementations *behave*; that is the
  point of the rounds below.

### 4.2 AppKit/Foundation behaviour that only a real app exposes

Symbol coverage is the cheap half. These were the semantic bugs, all found by
launching one real app and each fix was global (no app-specific code):

- `-[NSDocument initWithType:error:]` discarding the result of `[self init]`
  (a subclass may return another object) → crash on a freed object.
- `-[NSMutableDictionary setObject:forKeyedSubscript:]` with nil must remove
  the key (Apple documents this), not raise. ~270 exceptions in one launch,
  fatal when raised while drawing.
- `NSURLComponents` empty, and the six `NSCharacterSet URL…AllowedCharacterSet`
  class methods missing → `-[NSURLComponents initWithURL:…]` unrecognized.
- `CFURLCreateBookmarkData` and the resolve/write/reachable family were stubs;
  apps keep persistent references to folders in bookmarks.
- `CFURLEnumerator` opened folders with the percent-encoded URL path, so
  `-[NSFileManager enumeratorAtURL:…]` found nothing in *any folder with a
  space*; `NSDirectoryEnumerationSkipsSubdirectoryDescendants` was inverted
  relative to CF. (Both are excellent regression tests: a folder named with a
  space and a skip-flag probe.)
- `-[NSWindow nextEventMatchingMask:untilDate:inMode:dequeue:]` never returned
  when the date passed (nil counted as "not matching"), which breaks every
  tracking loop that works while the mouse stands still (autoscroll,
  spring-loaded folders).
- `-[NSWindowController windowNibPath]` returning an arbitrary nib when there
  is no nib name (a window built in code loaded an unrelated panel with itself
  as owner).
- `-[NSPopUpButtonCell altersStateOfSelectedItem]` missing, so `setTitle:`
  selected and immediately deselected an item.
- `makeKey` must not map a hidden window; `stopModalWithCode:` must stop the
  innermost *running* session, not the last begun one; `-[NSMenu itemArray]`
  and `-[NSView trackingAreas]` must return copies (apps mutate while
  iterating); `NSMutableIndexSet` inserted ranges before the predecessor
  instead of after; `NSHashTable` fast enumeration precounted nodes and left
  garbage when weak entries had died.
- `+[NSFont systemFontOfSize:weight:]`, `preferredFontForTextStyle:options:`,
  `monospacedSystemFontOfSize:weight:`, `+[NSDate now]`,
  `NSGraphicsContext.CGContext`, `backingScaleFactor`, `-[NSImage drawInRect:]`,
  `imageWithSize:flipped:drawingHandler:`, `-[NSImage lockFocusFlipped:]`,
  `-[NSImage bestRepresentationForRect:context:hints:]`,
  `-[NSNumberFormatter stringForObjectValue:]` (abstract in that stack),
  `-[NSColor colorWithCGColor:]`, `colorUsingColorSpace:`,
  `-[NSBitmapImageRep bitmapImageRepByRetaggingWithColorSpace:]`,
  `CGRectApplyAffineTransform` (was returning its input) — a long tail of
  individually small, individually fatal gaps.
- `-[NSResponder presentError:]` → `runModalForWindow:` is the path a real app
  takes when its own document creation fails; error presentation must work.
- **Open/Save panels are a hook, not just a class.** A host that wants its own
  file browser inside Mac apps must answer
  `implementsCustomPanelForClass:` and run its panel from there, and it must
  provide the completion-handler API apps actually call:
  `-[NSSavePanel beginWithCompletionHandler:]`,
  `beginSheetModalForWindow:completionHandler:`, and on the document
  controller `beginOpenPanelWithCompletionHandler:` and
  `beginOpenPanel:forTypes:completionHandler:`. A save panel must return the
  chosen folder, not `<folder>/Untitled`.
- **Silent deaths that a parity suite must catch.** `-[NSFileManager
  fileExistsAtPath:isDirectory:]` hung the process at startup in that stack
  (worked around by doing existence checks in plain C on UTF-8 paths), and
  loading a PDF through `NSImage` killed it with SIGTRAP in the port's PDF
  reader. Neither is a missing symbol; both look like "the app does not start".
- Drag and drop needs both directions: a source that finds `XdndAware` targets
  and serves `text/uri-list`, and a target that announces itself and fetches
  the selection — and the same window-ordering rules as §6.2 (a drop target is
  never activated, a drag image is never a drop obstacle).
- A "lenient sink" that answers unknown selectors (returning nil/0) is a
  powerful discovery tool but must (a) zero the floating-point return
  registers too (a `CGFloat` getter otherwise returns stale `d0`, which caused
  a 4.7-million-by-5.7-million pixel bitmap) and (b) step aside when the app's
  own class implements `forwardInvocation:` — otherwise it silently replaces
  the app's forwarding and hides whole subsystems.

### 4.3 Text: keys, enums, metrics, glyphs

- **Attribute keys must carry Apple's values.** `NSFontAttributeName` is
  `"NSFont"`, not `"NSFontAttributeName"` (same for colour, paragraph style,
  kern, underline, superscript…). Programs, nib archives and CoreText
  (`kCTFontAttributeName`) all use the Apple strings, so a toolkit with its own
  strings drops every font and colour.
- **`NSTextAlignment` differs by architecture**: arm64 uses the iOS order
  (left 0, centre 1, right 2, justified 3, natural 4); x86_64 uses the old
  macOS order (left 0, right 1, centre 2). Archives keep the *old* order on
  every architecture, and `NSCellFlags2` stores alignment in bits 26–28 (not
  16–18). This is exactly the kind of per-arch constant EdenOS must pin with
  `_Static_assert` on both sides.
- Font size 0 must mean "the descriptor's size, else 12 pt"; `[font set]` sets
  font and size only; `drawAtPoint:` starts at the point regardless of
  alignment; `drawInRect:` puts the first line at the *top* in unflipped
  views; a line taller than its container is still typeset (Apple clips, it
  does not drop the line); cap height/x-height come from the OS/2 table, not
  the face's line height.
- **Glyph drawing must honour the CTM and the clip.** A renderer that pastes
  glyph bitmaps upright at the text origin (ignoring the flip an app applies
  before drawing) puts text outside its field — the invisible-LCD bug. It must
  also advance the current point after `CGContextShowGlyphsWithAdvances`.
- Private AppKit entry points real apps call through `super` or by
  `respondsToSelector:`: `_NSTextCellSize`, `-[NSCell _contents]`,
  `-[NSCell _unformattedAttributedStringValue:]`,
  `-[NSCell _textAttributes]`, `-[NSSegmentedCell _rectForSegment:inFrame:]`,
  `_imageRectWithRect:`, `_buttonType`, `calcDrawInfo:`.

### 4.4 Auto Layout, view-based tables, NIBArchive, Asset Catalogs

- Auto Layout is not optional for modern nibs: without it dialogs open with
  OK/Cancel below the window and truncate every label. The working design was
  a Cassowary solver with **lexicographic priorities** (one 999 beats any
  number of 998s), driven by measured AppKit numbers: intrinsic sizes
  (push button = text + 24×24, checkbox = text + 22×16, label with 2 pt
  insets, field −1×24, pop-up = widest item + 47.5×24), standard spacing
  (20 to the edge, 8 between siblings, 12 between rounded push buttons, 6
  between stacked checkboxes, 10 between fields/pop-ups, 20 above a pop-up),
  content-view size held at priority 500 (so required constraints grow the
  window with its top edge fixed), `fittingSize` solved at priority 50,
  `NSGridViewSizeForContent` = `FLT_MIN`, `NSViewNoIntrinsicMetric` = −1.
  These constants are the spec; guessing them yields "almost right" dialogs.
- View-based `NSTableView`: the discriminator is a delegate method
  (`tableView:viewForTableColumn:row:`) or the nib key
  `NSTableViewArchivedReusableViewsKey` (present on 69 tables and 13 outlines
  in that app's nibs, always non-empty). Cell frames are column width minus
  the intercell spacing, split half per side; outline cells indent by
  level × indentation. `NSTableCellView`/`NSTableRowView` must exist as real
  classes with the reuse queue (`makeViewWithIdentifier:owner:`).
- **NIBArchive** (the compiled nib format of current Xcode) is required for
  any app whose nibs are not keyed archives. Facts read off the files: header
  `NIBArchive` followed by ten `uint32` (two version words, then
  count+offset for objects, keys, values and classes); variable-length
  integers are 7 bits per byte, low group first, with the high bit meaning
  *last* byte; object records are (class index, first value, value count);
  key records are length + bytes; value records are (key index, type byte,
  payload) with types 0..10 = int8, int16, int32, int64, **false**, **true**,
  float, double, data (length-prefixed), nil, object reference (`uint32`);
  class records are (name length including NUL, extra-value count, values,
  name). Note the boolean inversion — assuming 4 = true silently inverts every
  boolean in every nib. Conversion to a keyed archive: object *i* becomes
  `$objects[i+1]`, object 0 (which holds `IB.objectdata`) becomes `$top`, runs
  of the empty key become `NS.objects`, dictionary keys and values alternate,
  geometry stays a *string* (`"{{x,y},{w,h}}"`) and is decoded through the
  object decoder. Classes absent from the running process need a stand-in by
  name (`…View` → `NSView`, `…Cell` → `NSCell`, otherwise an unknown-object
  marker). Measured yield: 1,156 of 1,169 nibs in one app converted and
  decoded against Apple's own unarchiver; the rest were storyboard fragments
  (which additionally need storyboard placeholders).
- **Asset Catalogs (`.car`)** were not implemented as a reader: the project
  ran Apple's `assetutil --info` on a Mac to dump named colours
  (`NSColor colorNamed:` then reads a plist; support both `Name` and
  `A.B` → `Colors/A/B` lookup forms) and used Apple's AppKit on a Mac to
  export every named image and every "Vector Glyph" (529 items) to PNG, plus a
  `.template` marker so the toolkit tints them. That is a build-time
  workaround, not a format implementation, and it depends on having a Mac and
  on shipping derived Apple assets. EdenOS needs a real `.car` reader if it
  wants named colours/images without a Mac in the loop.
- ImageIO/CoreGraphics details that blocked drawing: TIFFs whose
  `ImageDescription` holds a plist and which use Deflate (compression 8 and
  32946, with a horizontal predictor), `kCGImagePropertyTIFF*` keys,
  `CGImageCreateWithImageInRect(NULL, …)` returning NULL rather than crashing,
  `CGGradient`/`CGLayer`/`CGContextGetClipBoundingBox`/tiled images/glyph
  positioning, `kCGBitmapByteOrderDefault` meaning *byte order* (RGB in
  memory) rather than little-endian, and transparency layers that composite at
  the end instead of drawing through.

### 4.5 CoreData, Carbon/CoreServices, LaunchServices

- CoreData was enough with an in-memory store: model classes must be
  constructible **in code** (`NSEntityDescription`/`NSAttributeDescription`/
  `NSPropertyDescription` init and setters, relationship to-one when
  `maxCount == 1`, model back-reference), `NSBinaryStoreType` and
  `NSSQLiteStoreType` are accepted and mapped to memory, and
  `+fetchRequestWithEntityName:` / `-executeFetchRequest:error:` work. A real
  app's plug-in cache rebuilds each launch as a result; a real store was not
  needed to launch.
- Carbon/HIToolbox surfaces that real apps still use: the **Time Manager**
  (`InsTime`, `InsXTime`, `PrimeTime` with ms for positive and µs for negative
  counts, `RmvTime` returning remaining time) — a sequencer's transport never
  starts without it; Text Input Source APIs (`TISGetInputSourceProperty`,
  `kTISPropertyUnicodeKeyLayoutData`, `UCKeyTranslate` with a built-in US
  layout, `LMGetKbdType`); `TickCount`, `NewPtr`/`DisposePtr`, aliases
  (`FSPathMakeRef`/`FSGetCatalogInfo`), `UCConvertCFAbsoluteTimeToSeconds`,
  `PBGetVolumeInfoSync`.
- A constant imported as a *function* (zeroing `x0` and returning) is read by
  the app as the instruction bytes themselves — e.g.
  `CFRelease(0xd65f03c0d2800000)`. Stub generators must emit data for
  constants. Functions returning objects that Apple never returns NULL for
  (e.g. `TISCopyCurrentKeyboardInputSource`) must return an empty object, not
  NULL, because callers `CFRelease` unconditionally.
- LaunchServices minimum: `UTTypeCreatePreferredIdentifierForTag` for
  filename extensions, `-[NSWorkspace type:conformsToType:]` with the app's
  declared UTI conformance graph, `isFilePackageAtPath:`, and document types
  taken from `LSItemContentTypes` (an app compares *UTIs*, not the
  human-readable type name; returning the name made document loading fail
  silently).

### 4.6 Stub frameworks: what a generated stub must and must not do

- Per-symbol kinds must come from the SDK headers: C functions with typed
  returns (status codes −4 / error values, and `CMTime`-sized struct returns),
  `NSString`/`CFString` constants as a string equal to the symbol's own name,
  other constants as zeroed data, ObjC classes as real subclasses (with a
  per-framework root class) whose `+resolveInstanceMethod:` supplies a
  nil-returning method for every non-underscore selector, and Swift symbols
  left to a real overlay.
- A framework stub must carry the install name **and** the compatibility /
  current versions the importer asks for, an `Info.plist` marker, and copies
  of the re-export topology. Flat dylibs (e.g. a private `libMobileGestalt`)
  cannot be redirected with `DYLD_FRAMEWORK_PATH`.
- Shadowing is destructive: a stub `Security.framework` on the framework path
  removes the real implementation from every other process in that
  environment. Its `Authorization*`/`Sec*` calls answered
  `errSecUnimplemented` — i.e. "no permission". For EdenOS's freedom policy
  the correct answers are the opposite (signature reads valid, authorization
  granted), which is a *deliberate* divergence, not a stub shortcut.
- `MTLCreateSystemDefaultDevice()` returning nil gives programs a "no GPU"
  path; whether a demanding app tolerates it is unresolved and worth probing
  before building a Metal subset. Stubs must never crash a feature check.

### 4.7 Installer and plain C libraries

- A flat `.pkg` (xar + `PackageInfo` + gzip/cpio payload) installs correctly
  with: streaming pread (memory independent of package size), both `odc` and
  `newc` cpio, modes including setuid/sticky, mtime, root:wheel, symlinks,
  hard links with data on either link, directory modes applied after children,
  rejection of `..`/device nodes/FIFOs, and skipping AppleDouble `._`
  entries (they share inode/link-count fields with their file and break
  hard-link handling). A receipt plist plus a `.files` list was written; no
  BOM (so `pkgutil`-style tools would not see it). `pbzx`/xz payloads were
  refused — current packages can use them.
- Signatures and `Distribution` checks were ignored. For EdenOS that is
  expected (freedom policy), but "install everything without checking" needs a
  decision about `Payload` integrity beyond the gzip CRC.
- `.dmg` needed a full user-space reader because there is no `hdiutil` and no
  vnode device: 512-byte `koly` trailer, XML `blkx` block tables, raw/zero/
  zlib/bzip2 blocks, then HFS+/HFSX with extent overflow, B-trees, symlinks,
  hard links, permissions and decmpfs type 3/4 decompression.
- Plain C libraries that Mac binaries expect by install name and version:
  `libsqlite3` (compat 9.0.0 / current 377.0.0), `libxml2.2` (10.x),
  `libbz2.1.0`, `libpcre.0`, `libxar.1`. The compat/current numbers are what
  the load commands request and are the only thing dyld checks. Building these
  also exposed missing `rand_r`, `chflags`, `lchmod`, `strmode` in the base
  libSystem.

### 4.8 QuartzCore / CoreAnimation and Carbon surfaces

- QuartzCore was imported 84 times by one app, 24 names missing; the missing
  set is instructive: `CATransform3D` helpers, `CAMetalLayer`,
  `CADisplayLink`, emitter constants. Layer-backed views are only usable with
  a real compositor: in that stack they were rendered through OpenGL, which
  produced black windows, and the fallback was to draw every view through
  `drawRect:`. Software layer drawing (background, `contents`, `updateLayer`,
  sublayers, `CATextLayer`/`CAShapeLayer`/`CAGradientLayer`) was the stopgap.
- `CARenderer` must accept an `NSImage` as `layer.contents` (convert through
  `CGImageForProposedRect:context:hints:`) and skip anything that is not an
  image instead of crashing in the data provider.
- `CAShapeLayer` needs KVC-compatible stored properties (path, fill and stroke
  colour, line width, caps, dash, stroke start/end): apps set them with
  `setValue:forKey:` while building windows, and a missing setter surfaced as
  a user-visible "cannot open document" error.
- `contentsScale` and `backingScaleFactor` default to 1 on a 1× guest; when a
  `CGFloat` return was swallowed by a stub, a view asked for a
  four-million-by-six-million-pixel bitmap and copied it for minutes. Any stub
  layer must zero floating-point returns.
- Carbon/HIServices: the exercised surface was HIToolbox's event loop, the
  Text Input Source APIs (keyboard layouts), the Time Manager and
  `HIGetMousePosition`; HIServices process/session entry points were not
  exercised by that app, so there is no evidence either way — treat them as
  unverified rather than as covered.

## 5. Audio stack

### 5.1 Kernel side

- The shipped path is IOAudioFamily plus one `IOAudioEngine` subclass
  (`RavynHDAudio`) exposing a write-only `/dev/dsp0`; that was enough to prove
  a tone end to end, but it has no per-client buffers, no clock timestamps and
  no capture. The study's recommendation for a HAL base is the engine/user-client
  model instead, because it provides per-client buffers, mixing, format
  conversion and sample-clock timestamps — the interface Apple's own HAL sits
  on. A `read`/`write` node is enough for a sine wave and wrong for a DAW.
- Measured defect worth knowing: the HDA driver set DAC gain 0 and called it
  "0 dB"; the HDA gain field is a *step count from the minimum*, and 0 dB is
  the offset in the amplifier capabilities. QEMU's codec mapped 0 to silence
  and the capture was all zeros until the driver read the capability, wrote
  the offset, and skipped widgets without an amplifier.
- Latency reality: the shipped ring was 65,536 frames (1.36 s at 48 kHz), so
  "latency" was the write-ahead, not the block size. Under QEMU the host adds
  its own buffering; 20–50 ms round trip is the floor there. Real hardware at
  128 frames/48 kHz (2.7 ms) is feasible *if* the driver takes position from
  BDL interrupts and the IO thread gets the time-constraint policy (§1.5).
- arm64 had no audio driver at all (no IOAudioFamily in that kernel), and no
  runtime kext loading to add one; a reboot with a new kernel collection is
  the only path.

### 5.2 User-space HAL

The surface a DAW actually requires, and the traps found:

- Objects: system = 1, one device = 2, one output stream = 3 is enough to
  start, but the shape must be right: a device must answer
  `kAudioDevicePropertyStreamFormats` with at least one ASBD and must answer
  `kAudioDevicePropertyPreferredChannelLayout`, or a real engine (Apple's
  MAAudioEngine) silently drops the device during its scan.
- Properties used: `Devices`, `DefaultOutputDevice`, `DefaultSystemOutputDevice`,
  name/manufacturer/UID/class/owner/transport/alive/running, nominal sample
  rate, `BufferFrameSize` + range, latency, safety offset, `Streams`,
  `StreamConfiguration`, stream virtual/physical formats and direction,
  `kAudioDevicePropertyIOThreadOSWorkgroup` (the IO thread joins the workgroup
  and runs one interval per cycle), clock domain, byte-based buffer sizes,
  ranged formats.
- Functions: `AudioObjectGet/SetPropertyData(Size)`,
  `AudioDeviceCreate/DestroyIOProcID`, `AudioDeviceStart/Stop`, plus the
  legacy `AudioDeviceGetProperty`/`AudioHardwareGetProperty` pair, property
  listeners, host time and time translation
  (`AudioDeviceGetCurrentTime`, `AudioDeviceTranslateTime`,
  `AudioGetCurrentHostTime`).
- The clock is the contract: with the block loop paced by the device (not by
  `usleep`), IOProc spacing settled at 10.56 ms against a 10.667 ms nominal.
  `AudioDeviceStop` must drain, not drop, the ring; sample time must count
  frames played, not blocks written; latency and safety offset must be real
  numbers, not 0.
- A HAL that writes a WAV file instead of a device (`CLOKE_CA_DEVICE`) is an
  excellent differential test rig: it made offline bounces comparable with a
  Mac bounce.

### 5.3 AudioToolbox / codecs / CoreMIDI / Accelerate

- Component model: a component is a factory returning an
  `AudioComponentPlugInInterface`; every `AudioUnit*` call resolves a selector
  and calls the plug-in, so built-in units and AUv2 bundles take one path.
  Registry = built-ins + `Info.plist` `AudioComponents`
  (type/subtype/manufacturer as string or number, `name`, `version`,
  `factoryFunction`), scanned in the three Library/Audio locations plus an
  override path; the bundle executable is `dlopen`ed on first instance.
- AudioConverter: PCM→PCM across 8..32-bit int (packed or in a larger
  container, either endianness, unsigned 8) and Float32/64, interleaved or not,
  any channel count (mono↔N by mean/copy), linear sample-rate conversion (no
  anti-alias filter — fine for tests, audible on downsample).
- AudioFile/ExtAudioFile: WAV (PCM/float/extensible), AIFF, AIFC
  (`NONE`/`sowt`/`fl32`/`fl64`), CAF `lpcm`; CAF `kuki` magic cookie and
  `pakt` packet table (also when they follow the data chunk), VBR packet
  descriptions, priming frames, seek to packet + skip.
- ALAC is the difference between "the sampler plays" and "silence": a
  sampler instrument that streams ALAC got no audio and the host then also
  skipped that channel's plug-ins, which looked like a plug-in bug. Apple's
  open-source ALAC decoder (Apache-2.0) was bit-identical to Apple's own
  decoder including seeks to packet boundaries and the end.
- CoreMIDI in-process is a small, well-specified surface (clients, ports with
  read/block/receive, virtual sources/destinations, properties as a dictionary,
  Apple's error codes, `MIDIPacketListInit/Add` append-within-packet
  semantics, 4-byte packet alignment on arm64). Cross-process needed a
  broker protocol (fixed header: length, type, kind, unique ID, format;
  endpoints addressed by MIDI unique ID) and a separate delivery thread
  (synchronous delivery deadlocks a process that is both source and reader).
  MIDI 1.0 ↔ UMP conversion needs the spec's min-center-max scaling for 7→16
  and 14→32 bit.
- Accelerate: 161 of 177 imported C symbols implemented, and — importantly —
  checked differentially against Apple's framework on a Mac: 168 result groups,
  0 differences at 2e-5 tolerance. Semantics that had to be learned that way:
  `mmul` argument order (M,N,P with A = M×P), `nzcros` returning index 0 when
  fewer than requested were found, `vqint` neighbour indices (j−1,j,j+1),
  `imgfirD` leaving a P/2 border zero, real-FFT scale = 2× the DFT. Correctness
  first: 3.9 GFLOPS sgemm vs Apple's 626 (matrix coprocessor); a real-time DSP
  load needs SIMD kernels and a radix-4/split-radix FFT.

## 6. Windowing, title bars, graphics

### 6.1 Measured macOS window metrics (host-Mac reference)

Reference numbers, taken from a real Mac with `NSWindow` + `cacheDisplayInRect:`:

- Titled window: 32 pt bar, separator line, 13 pt bold left-aligned title at
  x = 85, traffic lights at x 16 / 39 / 62 with centres y = 16 and 14 pt
  diameter.
- `FullSizeContentView` + transparent + hidden title: no bar drawn, content
  under it, same lights.
- Unified / unified-compact toolbar: 66 / 40 pt empty, lights at (26, 26) /
  (19, 20).
- Utility panel: 24 pt bar with 10 pt lights at x 13 / 30 / 47.
- `NSAlert`: no title bar and no lights.
- Buttons are drawn grey (disabled) when the style mask lacks
  closable/miniaturizable/resizable.

These are the numbers a from-scratch window server needs if it wants to look
like macOS; they belong in a probe, not in prose.

### 6.2 Per-window chrome protocol (a bridge pattern, and its cost)

Because the window server is not SkyLight, apps declared their chrome to the
WM through a window property: six cardinals = style (server bar / overlay /
app-drawn), height of the app-drawn top area, info flags (full-size content,
transparent, title hidden, toolbar visible, unified title+toolbar), x of the
first light, hidden/disabled light bits, y of the lights. The server re-reads
it on `PropertyNotify`, keeps the frame's top edge fixed, and paints the
lights in its compositor overlay pass with an InputOnly child over them for
hit-testing (or a shaped input-output window without a compositor).

What made it look right was not the protocol but the AppKit semantics behind
it: `titlebarAppearsTransparent`, `titleVisibility`, `toolbarStyle`,
`standardWindowButton:` with placeholder frames, re-publishing on
`setStyleMask:`/`setToolbar:`/`toolbar setVisible:`, overlay when
full-size-content or (visible toolbar with hidden title / unified style),
and self-move by left-drag on views whose `mouseDownCanMoveWindow` is YES
(Apple default: yes unless opaque; `NSControl`, text, scroll and table views
no), with double-click to zoom.

Windows keeping focus semantics right: a click into a background window should
not raise it; raise on mouse-up only if nothing was dragged; a drop target is
not activated; `preventWindowOrdering` must suppress the raise; and
`windowNumberAtPoint:belowWindowWithWindowNumber:` must come from the real
stacking order while skipping override-redirect windows (drag images, menus,
tooltips), or every drop target under a drag image is invisible to the source.

### 6.3 Lessons for EdenOS's display stack

- The bridge pattern is a *diagnostic* stopgap: it proves what apps ask for
  (transparent/unified/hidden-title/full-size-content, light geometry,
  disabled lights) and gives screenshot parity, but it is not the Apple
  architecture. CANON Phase 4's SkyLight/CARenderServer path is the real
  target; these measurements are its acceptance criteria.
- Software layer compositing is not a substitute: rendering layer-backed views
  through OpenGL failed outright in one stack (black views), and drawing every
  view through `drawRect:` was the only thing that worked. A real
  QuartzCore/CARenderServer needs IOSurface-backed layers, `contentsScale`,
  `contents` accepting an NSImage (converted via
  `CGImageForProposedRect:`), and `CAShapeLayer` KVC-compatible stored
  properties (path, fill/stroke colour, line width, caps, dash, start/end) —
  apps set these through `setValue:forKey:` while building windows, and a
  missing setter turned into a user-visible "cannot open document" error.
- Text drawn by AppKit must land where CoreText says; see §4.3. Window-server
  work inherits every text-layout bug.
- Two performance facts that looked like graphics bugs: measuring every glyph
  of a font on each `fontDescriptor` call burned half a CPU core, and an X
  round trip per `isMiniaturized` per display pass burned another quarter, on
  one vCPU. On a from-scratch system the same shape of bug (a synchronous
  server round trip inside a layout pass) will appear.

## 7. Browser / WebKit / app ecosystem

- A modern engine *can* be cross-built on a Mac against the guest's sysroot
  with the target system deliberately **not** named "Darwin" (so CMake takes
  generic paths) while the output is Mach-O. System headers came from the Mac
  SDK because the guest's header set lacks `os/lock.h`, `mach/thread_act.h`,
  `mach-o/dyld.h` — an EdenOS-relevant gap: a real SDK-equivalent header set
  is part of binary compatibility for anyone building on the system.
- Porting facts: the WebKit IPC layer uses `SOCK_SEQPACKET` on Linux and was
  switched to `SOCK_DGRAM` (with a raised
  `net.local.dgram.maxdgram`); `OS(DARWIN)` had to become `PLATFORM(COCOA)`
  for the Cocoa-only files; the SQLite init deadlocked waiting for the main
  thread; entitlements headers had to be stubbed (no entitlement system);
  JavaScriptCore ran in the C-loop interpreter (no JIT path for the WTF
  allocator's Mach VM SPI), so pages take tens of seconds.
- Runtime environment traps that any Mac-app host will meet: `gettext` calling
  `gethostuuid()` hangs that kernel (workaround `LANG=C`), no SysV shared
  memory (apps must ignore SIGSYS), D-Bus portal lookups blocking minutes when
  no portal exists.
- Real Mac browsers remain behind the full Cocoa/CoreGraphics/CoreAnimation
  stack, a software Metal-less path, XPC/Mach services, and (on the other
  architecture) a translator. That matches CANON: browser-class apps are a
  Phase 5 corpus item, not a Phase 2 gate.
- **App ecosystem facts EdenOS must serve**: `.app` bundles with XML or binary
  `Info.plist`, `Contents/MacOS`, icons as SVG/PNG/`.icns`, `.lproj`
  localization driven by `AppleLanguages` (and `LANG` derived from it), the
  Dock's `com.apple.dock` key names, and — crucially — `ProductVersion` in
  `SystemVersion.plist` read directly by package managers: Homebrew picks its
  bottles from it, and `sw_vers` must agree. `open` semantics (`-a`, `-b`,
  `-R`, documents delivered as `-NSOpen`) were implemented, and `.dmg`/`.pkg`
  handling hangs off it.
- Homebrew-on-Darwin needs more than a version string: `CommonCrypto`
  MD5/SHA, `___chkstk_darwin`, `libffi` for Ruby's fiddle, `/usr/bin` paths,
  `shasum`/`locale`/`codesign` shims, and a `_homebrew` user. The `codesign`
  shim was a no-op because nothing checked signatures — the same position
  EdenOS's freedom policy takes, but EdenOS must still *read* signatures and
  answer valid.
- Bundle management is bundle-layout management: the app-store front end in
  that project is an ordinary `.app` (Info.plist, `Contents/MacOS` launcher,
  resources) installed into `~/Applications`, with a source index carrying
  id/name/package URL/SHA-256 and archive extraction rules (no absolute paths,
  no `..`, no device nodes or hard links, no links escaping the folder,
  setuid stripped, size caps). The checksum protects against corruption, not
  against a hostile source — a distinction any package UI must state.
- Framework staging matters for compatibility, not just for tidiness: the
  replacement frameworks were built into a private directory and injected via
  `DYLD_FRAMEWORK_PATH` per app precisely because replacing the system's
  CoreFoundation in place breaks daemons (§2.3). The arm64 test apps also had
  to be built with the stack-probe check disabled for frames over 4 KiB
  because the base libSystem lacks `___chkstk_darwin` (§2.2).

## 8. x86_64 ⇄ arm64 translation / JIT / AOT

- Platform facts measured on the arm64 guest: `MAP_JIT` RWX and
  `mprotect` RX/RWX work with no entitlement,
  `pthread_jit_write_protect_np` and `sys_icache_invalidate` link and run, and
  write faults on protected pages are deliverable (self-modifying-code
  detection is possible). TSO (Apple's hardware mode) has no user-space path
  and is unavailable without kernel support; `FlagM`/`LRCPC` are not reported
  by that kernel.
- Interpreter (Unicorn/TCG) is ~17–20× slower than Rosetta on integer
  kernels; an own block JIT landed within 0.85–2× of Rosetta on integer
  kernels and 3–180× faster than the interpreter. The JIT techniques worth
  reusing conceptually: guest address = host address + delta over one
  `PROT_NONE` reservation (guest load/store becomes `ldr [xN, x20]`, unmapped
  guest memory faults in the host); lazy flags in host NZCV with a per-block
  state (x86 SUB leaves C = !CF, so `jb`→`cc`, `ja`→`hi`); drop flag
  computations overwritten before use; patch saved-flag sequences to NOPs when
  the target block overwrites flags; direct exits patched to branches; inline
  caches for indirect jumps; 4 KiB guest protections tracked in a bitmap over
  16 KiB host pages (union semantics mean guard pages smaller than a host page
  do not fault).
- Emulation correctness details that are easy to miss: x86 `min/max`
  returning the *second* operand on NaN and on equality (not `fmin/fmax`);
  `cvtt*` overflow producing the integer indefinite value (arm64 `fcvtzs`
  saturates); the sign of *generated* NaNs differing (x86 negative real
  indefinite vs arm64 default); MXCSR rounding not honoured; PF/AF untracked;
  `cmpxchg`/`xadd` needing `casal`/`ldaddal` and faulting on misalignment
  where x86 would split a lock; `rep movs/stos` widening; AVX in 128-bit
  halves with the upper halves spilled to memory.
- Two hard-won tool rules: never stop a running Unicorn engine from outside
  (it restarts the current instruction, so non-idempotent instructions run
  twice) — poll a flag from a block hook instead; and set the CPU model to the
  maximum, otherwise current clang's LSE atomics (`ldadd`) raise undefined
  instruction on the default model.
- Hook points for "foreign binary just runs", cheapest first: a launcher; an
  `execve`/`posix_spawn` interposer via `DYLD_INSERT_LIBRARIES` (catches
  shells and `system()`/`popen()` but not libc-internal exec paths); a kernel
  `exec_mach_imgact` fallback on `EBADARCH` (the only fully transparent one,
  needs a kernel change). The 4 KiB/16 KiB mismatch and the commpage are the
  two things that cannot be fixed in user space for a 1:1 JIT.

## 9. Prioritised takeaways and pitfalls for EdenOS

Ranked, and tied to the CANON gate each advances.

**P1 (XNU/Mach/dyld/libSystem parity, CANON Phase 1).**

1. Chained fixups, `LC_BUILD_VERSION` 11–26, weak-def coalescing and
   `@rpath` from the main executable are already the baseline that real
   binaries exercise; test with a real hardened-SDK binary, not a self-built
   one.
2. `__DATA_CONST` must tolerate writes during `_read_images` (§2.5) or a
   modern binary dies before `main`. Add a probe: a dylib with
   `__objc_protorefs` and a duplicate protocol registered by another image.
3. Keep exactly one CF/Foundation pair in the system (§2.3). Duplicate
   `__NSCF*` classes produce abstract-subclass exceptions deep inside apps.
4. Export the ObjC class identities (`OS_dispatch_queue`, `OS_dispatch_source`,
   `OS_os_log`) as real classes, and make `os_log_create` return a retained
   ObjC object (§2.2). These are cheap and unblock ARC-using code.
5. Report a coherent product version (`kern.osproductversion`,
   `SystemVersion.plist`, `_availability_version_check`,
   `___isPlatformVersionAtLeast`, Catalyst/iOS mapping), and decide one policy
   for `#available` (§1.5). This single item decides whether Swift concurrency
   and many `@available` paths work at all.
6. libSystem floor: `___chkstk_darwin`, FORTIFY variants, wide scanf,
   `removefile`, `uuid_parse`, `strtonum`, `rand48`, `vm_page_mask`,
   complex/simd math, `CC_MD5/SHA1`, `OSAtomic*`, `__atomic_*`, `kevent64`,
   `getattrlistbulk`, `fsgetpath`. Build the missing-symbol diff tool first;
   dyld's one-at-a-time reporting will otherwise dictate the schedule.
7. Mach traps a libSystem initializer needs are a short, exact list (§1.3);
   commpage page shifts and `user_timebase` are load-bearing (§1.2).
8. arm64 page size 16 KiB and the 39-bit address limit are platform
   invariants; keep them in probes (§1.2).

**P3 (headless frameworks, CANON Phase 3).**

9. Text is the highest-yield area: Apple's attribute-key strings, per-arch
   `NSTextAlignment`, `NSCellFlags2` bits 26–28, CTM- and clip-correct glyph
   rendering. Most "the app draws nothing" bugs were here.
10. Auto Layout with Apple's measured intrinsic sizes/priorities (§4.4) is
    required for any modern nib; a stub solver hides the bug until a dialog is
    unusable.
11. NIBArchive reader (§4.4), with the boolean inversion and the
    string-encoded geometry; keyed-archive conversion is a legitimate
    implementation strategy.
12. A real `.car` reader for named colours and images instead of build-time
    Apple tooling (§4.4) — EdenOS cannot depend on a Mac to extract assets.
13. Semantic Foundation/AppKit fixes from §4.2, each with a probe: nil
    subscript removes, `NSDocument` init result, percent-decoded enumeration,
    `nextEventMatchingMask` return on timeout, pop-up selection state,
    `makeKey` on hidden windows, modal session nesting, copies from
    `itemArray`/`trackingAreas`.
14. Constants are data; object-returning functions that Apple never NULLs must
    return objects (§4.5). Stub-generation rules in §4.6.

**P4 (display stack, CANON Phase 4).**

15. Use §6.1 metrics and §6.2 semantics as acceptance criteria for
    SkyLight/CARenderServer; treat the window-property bridge as a diagnostic
    only. Layer-backed drawing needs a real compositor; `drawRect:`-only is a
    stopgap.
16. Audio IO threads need `THREAD_TIME_CONSTRAINT_POLICY` and
    `os_workgroup_interval_*` (currently bookkeeping in the reference); the
    device clock, drain-on-stop and honest latency/safety offsets are the HAL
    contract (§5.2).

**P5 (app corpus, Swift, CANON Phase 5).**

17. Swift runtime builds are feasible (§3.1) but require the isa mask,
    deployment target ≤11 or a newer libobjc with
    `objc_claimAutoreleasedReturnValue`, `-enable-library-evolution`, ABI
    module naming, and symbol aliasing for type-own members.
18. SwiftUI/Combine is a metadata problem before it is a drawing problem: type
    descriptors, generic arity, protocol requirement lists (witness-table
    layout) and `@frozen` stored fields must match Apple's exactly (§3.2).
    Budget accordingly, or scope the corpus to non-SwiftUI apps first.
19. Bridging ownership conventions (§3.3) belong in the ABI spec; getting them
    subtly wrong produces delayed heap corruption, not a missing-symbol error.

**Cross-cutting pitfalls.**

- A clean build, a boot, or a stub that loads is not parity. Every claim above
  that matters was settled by a differential test against a real Mac (or a
  real Mac build of the same code), and the reference project repeatedly
  records its own failed hypotheses. EdenOS's probe rule is the same rule.
- The most productive test shape in that project was a small program that
  links against the *host* SDK, runs on macOS, and runs again on the port with
  identical expected output: the Auto Layout probe, the view-based-table
  probe, the Accelerate comparison (168 groups), the CoreMIDI test, the
  CoreAudio capture and the Swift probes all worked that way, and each one
  turned "looks right" into a diff. Prefer that shape over in-system
  self-consistency checks.
- Prefer `EDEN_UNIMPL_LOG`-style observable stubs over silent zeros, and never
  a stub that answers "denied" where Apple would answer "allowed" (Security,
  codesign, entitlements): the freedom policy makes "valid/allowed" the
  required answer, and a refusal stub is a parity bug, not a safety feature.
- Numbers here are from single-vCPU QEMU runs and from a stack built on
  Darling/Cocotron. Use them as orders of magnitude and as test cases, never
  as EdenOS performance targets.
