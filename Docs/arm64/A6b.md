# A6b — arm64 kernelcache end-to-end

Successor of A6 (Docs/arm64/A6.md). Owner: tools/image/*, kcgen + tests,
A5 kext build config, libkern/kmod. Kernel exports are A1b's, the loader
is A2d's; proposals for both are below (no kernel/loader files edited).

## Result

`kcgen.py` build-mode emit against the real A1 arm64 kernel
(`../build/sysroot-arm64/System/Library/Kernels/kernel`) with all 13 A5
kexts: **5 unresolved relocations = 3 distinct symbols in 3 kexts**
(tolerant emit + manifest, out/arm64-A6b/manifest-after.json). All
`_RESERVED*` vtable symbols are eliminated. Strict emit still fails on
the 3 symbols below, which are defined in the kernel but local
(`s` in `nm` kernel): they need A1b exports (see proposal). A6's
"36 _RESERVED*" was a check-mode undercount; the real-kernel tolerant
emit before this fix showed 1157 unresolved pairs / 177 distinct
(159 _RESERVED* distinct), manifest-before.json.

## Padding fix (at the cause, in the A5 kext build config)

`libkern/libkern/c++/OSMetaClass.h:161-176` selects
`APPLE_KEXT_VTABLE_PADDING`: 0 under `XNU_KERNEL_PRIVATE &&
CONFIG_EMBEDDED`, or under `TARGET_OS_IPHONE && !TARGET_OS_SIMULATOR`
(non-private); else 1. The embedded BCM2837 kernel is
private+embedded (0); public-mode kexts got 1, so every IOKit vtable
carried one extra `_RESERVED*` slot the kernel lacks. No header edits
(Apple files): build flags only, per-kext in each Makefile's existing
`TARGET_ARCH=arm64` block.

Two ravyn force-include shims in `Kernel/Extensions/`:

- `ravyn-arm64-embedded.h` — public mode: includes
  `<TargetConditionals.h>` then redefines `TARGET_OS_IPHONE 1`
  (survives the later guarded inclusion). Used where the TU set
  tolerates it: IOPCIFamily, IOStorageFamily, IOGraphics,
  RavynAHCIPort (also prepends in-tree libkern -I: SDK
  Kernel.framework OSMetaClass.h has no private branch),
  AppleFileSystemDriver, IOUSBFamily, RavynXHCIPort, hfs (below).
  msdosfs/corecrypto/pthread needed no change (0 _RESERVED* undef).
- `ravyn-arm64-private.h` — `-DXNU_KERNEL_PRIVATE` +
  `-DCONFIG_EMBEDDED` (private branch, padding 0) for
  IOHIDFamily (main + IOHIDSystem) and hfs_encodings, where
  `TARGET_OS_IPHONE=1` breaks TUs: SDK `hid/IOHIDEvent.h` struct
  redefines the in-tree IOHIDEvent class, and `hfs_encodings.h:34`
  hides all declarations under `#if !TARGET_OS_IPHONE`. The shim
  also (a) includes `<stdatomic.h>` with `__STDC_HOSTED__` forced
  0/1 around it — `EXTERNAL_HEADERS/stdatomic.h` in hosted mode
  `include_next`s into the clang resource header whose guard it just
  defined, so `memory_order` (libkern/os/refcnt_internal.h) never
  appears in C TUs — and (b) redeclares `kqueue_id_t`
  (bsd/sys/event.h:153 typedef was unifdef-stripped from EXPORT_HDRS
  event.h, whose kevent_copyout_* decls at :1131 remain).

hfs quota: `Kernel/Extensions/hfs/core/ravyn-arm64-config.h`
force-included last by hfs/Makefile sets `QUOTA 0` (BCM2837
FILESYS_BASE has no `quota`; corecrypto-style separate ravyn file per
Kernel/AGENTS.md) — removes 15 `_dq*`/`_qf_*` undefs that are absent
from the arm64 kernel entirely. The same shim pre-includes
`../hfs_encodings/hfs_encodings.h` with `TARGET_OS_IPHONE`
temporarily 0 so hfs core sees `hfs_pickencoding` despite the
embedded shim, then restores 1.

Verified: `nm -u` on every staged kext binary: _RESERVED* = 0
(all 13). Relink logs: out/arm64-A6b/build-{IOPCIFamily,IOStorage-shim,
IOGraphics,IOHIDFamily-priv3,hfs-embB}.log; TU probes tu-test3/4.log.

## Proposal to A1b: export 3 symbols (kernel export lists are A1b-owned)

kcgen build mode resolves against the kernel Mach-O external symtab
(kcgen.py defined_globals requires N_EXT). These 3 are defined but
local in the arm64 kernel; both are global (`T`) in the x86_64 kernel:

| Symbol | Needed by (undef) | arm64 kernel | x86_64 reference |
|---|---|---|---|
| `_OSSpinLockTry` | IOHIDFamily, IOGOPFramebuffer | local `s` (hack.s defs, Docs/arm64/A1b.md) | `T`; Kernel/xnu/config/Unsupported.x86_64.exports:1 |
| `_OSSpinLockUnlock` | IOHIDFamily, IOGOPFramebuffer | local `s` | `T`; Unsupported.x86_64.exports:2 |
| `_bufattr_delayidlesleep` | IOStorageFamily | local `s` (bsd/vfs/vfs_bio.c:531/533) | `T`; Kernel/xnu/config/Private.x86_64.exports:13 |

Proposed: add `_OSSpinLockTry/_OSSpinLockUnlock` to
`Kernel/xnu/config/Unsupported.arm64.exports` (currently 0 OSSpinLock
entries) and `_bufattr_delayidlesleep` to
`Kernel/xnu/config/Private.arm64.exports`, mirroring x86_64. Not
edited here (A1b owns kernel lists). After A1b relinks, strict emit
should reach zero unresolved; BULKTEST reruns via
fleet/test-requests/A6b.md.

The other 8 of A6's 11 kernel-internal globals (_IOLockLock/_TryLock/
_Unlock, _IOSimpleLockLock/_Unlock, __MALLOC, _mach_vm_allocate/
_mach_vm_map, _vm_fault) already resolve against the real kernel.

## Kernelcache in the image (tools/mkimage.sh + ladder, done)

`stage_real_esp` (tools/mkimage.sh:766-787): when
`$root/System/Library/Kernels/kernelcache` exists (arm64), its Mach-O
64 magic is checked (`cffaedfe`) and it is staged at the loader
aliases `EFI/KERNEL`, `EFI/KERNEL.ELF`, `BOOT/KERNEL`; the plain
kernel stays at `System/Library/Kernels/kernel`. Ladder
(tools/tests/A64-ladder.sh:127,144,309-313): R6 is NOT-YET when the
kernelcache is absent (plain kernel carries no prelinked kexts),
FAIL when present but unloadable/no evidence.
Functional test (bg, buildlock): tolerant kernelcache staged to
sysroot-arm64, `mkimage.sh --arch arm64 --format real --root
../build/sysroot-arm64` EXIT=0, log line "real ESP: kernelcache
staged as EFI/KERNEL (+aliases)", kernelcache bytes found in the
image (out/arm64-A6b/mkimage-test.log). The staged sysroot kernelcache
is the tolerant build (5 unrelocated symbols above) until A1b exports
land; regenerate with strict emit then.

## Notes for A2d (loader) / A1b (kernel slide)

- LC_UNIXTHREAD entry: done (BULKTEST cycle12: ladder R3 PASS;
  BOOT-CONTRACT §3). Loader already accepts MH_FILESET
  (uefi_stub_arm64.c macho_layout).
- Kernelcache segments: kcgen appends payloads after the kernel
  segments with vmaddr from __PRELINK_TEXT (0xfffffff004004000),
  below __TEXT vmaddr. Loader `lo` = min vmaddr over vmsize>0
  segments (uefi_stub_arm64.c:522,550) → virtBase becomes
  __PRELINK_TEXT for a kernelcache, and span/copy arithmetic follows.
  A2d to confirm this is the intended basis vs BOOT-CONTRACT §2
  ("virtBase = __TEXT vmaddr") and kern slide consumers:
  arm64/arm_vm_init.c:1769 computes vm_kernel_slide from the __TEXT
  segment (`segTEXTB-VM_KERNEL_LINK_ADDRESS`), while
  arm64/machine_routines.c:1470 ml_static_slide uses gVirtBase.
  Proposal: BOOT-CONTRACT §2 grows a kernelcache addendum stating
  virtBase for MH_FILESET inputs; A1b/A2d pick the consistent basis.
  No loader/kernel files changed by this lane.
