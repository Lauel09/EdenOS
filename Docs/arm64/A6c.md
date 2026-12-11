# A6c — arm64 kernelcache strict emit + R6

Successor of A6b (Docs/arm64/A6b.md). Owner: tools/image/*, kcgen + tests,
libkern/kmod, Kernel/xnu/config/*.arm64.exports, this doc. Kernel sources
are A1e's, the loader is A2f's; no files outside A's ownership edited.

## Result

`kcgen.py --format coalesced` strict emit (no `--allow-unresolved-kernel`)
against the current arm64 kernel (`../build/sysroot-arm64/System/Library/
Kernels/kernel`, sha256 db7fcf5dc66c9dc18a07c6cdbab9567fd993c745017781
bedec1c72fe83eee7f, A1e build1) with all 13 A5 kexts: **exit 0, 0
unresolved** (manifest `out/arm64-A6c/manifest-strict.json`:
`"unresolved": {}`, 13 kexts). Kernelcache reinstated at
`../build/sysroot-arm64/System/Library/Kernels/kernelcache` (14483456 B,
sha256 ad1e27303324d312b51032207ac7b090d081151733d8d0a89f8a6d2ede8fb4fa);
the stale `kernelcache.bulktest-aside` was removed in the same locked
staging run, after re-verifying the kernel hash was unchanged during emit
(log `out/arm64-A6c/stage-strict.log`). `mkimage.sh --arch arm64 --format
real --root ../build/sysroot-arm64 --verify` exit 0 (`VERIFY OK`, "real
ESP: kernelcache staged as EFI/KERNEL (+aliases)"), image
`out/arm64-A6c/a6c.img`. kcgen unit tests 4/4 OK
(`out/arm64-A6c/kcgen-test.log`). Baseline before the fix, same kernel:
strict rc1, first error `_bufattr_delayidlesleep` (IOStorageFamily),
matching A6b cycle15 (`out/arm64-A6c/strict-baseline.log`).

## Exports added (the fix)

kcgen build mode resolves only against external (`N_EXT`) kernel symbols
(`tools/image/kcgen.py:173,272` — `defined_globals`); adding a name to an
exports list alone would fail with "no VA ... in check mode", so the
kernel had to be relinked with the names in `-exported_symbols_list`
(`Kernel/xnu/makedefs/MakeInc.def:590,659` <- `config/all-kpi.exp` <-
`config/Makefile:49,150-151` generate_linker_exports.sh over
`EXPORTS_FILES` = generic + `*.arm64.exports` + `Unused.exports`).

| Symbol | Needed by (nm -u) | arm64 kernel before | x86_64 reference (source of truth) | Added to |
|---|---|---|---|---|
| `_OSSpinLockTry` | IOHIDFamily, IOGOPFramebuffer | local `s` 0xfffffff0075a55f4 | `T`; `Unsupported.x86_64.exports:1`; decl `libkern/OSAtomic.h:661` | `config/Unsupported.arm64.exports:1` |
| `_OSSpinLockUnlock` | IOHIDFamily, IOGOPFramebuffer | local `s` 0xfffffff0075a5638 | `T`; `Unsupported.x86_64.exports:2`; decl `OSAtomic.h:672` | `config/Unsupported.arm64.exports:2` |
| `_bufattr_delayidlesleep` | IOStorageFamily | local `s` 0xfffffff00723eb68 (`bsd/vfs/vfs_bio.c:531,533`) | `T`; `Private.x86_64.exports:13` | `config/Private.arm64.exports` (before `_cpu_broadcast_xcall`) |

x86_64 lists untouched; generic `*.exports` untouched. After A1e build1
relin ked the kernel (lock 12:27:23-12:27:37 IST, BUILD-EXIT=0,
`out/arm64-A1e/build1.log` — this run picked up both A1e's
`IODeviceTreeSupport.cpp` fix, mtime 12:27:17, and these exports, mtime
12:27:14), `nm kernel` shows all three as external `S`:
`_OSSpinLockTry` 0xfffffff0075a577c, `_OSSpinLockUnlock`
0xfffffff0075a57c0, `_bufattr_delayidlesleep` 0xfffffff00723eb68.
`Docs/arm64/A1e.md` goal-3 table lists the same 3 symbols (A1e to mark
them resolved; this lane does not edit that file).

## R6 boot (pending BULKTEST)

Request filed at `fleet/test-requests/A6c.md`: run
`tools/tests/A64-ladder.sh` with the staged kernelcache; R6 evidence =
`corecrypto loaded` / `Starting pthread kext`. Prerequisites/ordering:
(1) verify sysroot kernel sha256 still equals the manifest kernel hash
above — if A1e rebuilt the kernel since, re-run strict emit first
(command in the request); (2) sequence after A1e's plain-kernel cycles
(which set the kernelcache aside) — restore/re-emit for R6; (3) the A6b
loader note stands: with a kernelcache, loader `virtBase` = min vmaddr =
`__PRELINK_TEXT`, vs BOOT-CONTRACT §2 "__TEXT vmaddr" and the kernel
slide in `arm64/arm_vm_init.c` — if the kc boot hangs after
`RAVYNOS-KERNEL-LOAD64` with no XNU banner, that basis mismatch is the
prime suspect (A2f/A1b to settle; no loader/kernel files edited here).

## Host evidence (this lane)

- `out/arm64-A6c/strict-baseline.log` — rc1 before fix (3 symbols).
- `out/arm64-A6c/stage-strict.log` — locked: kernel hash before/after
  identical, strict emit rc0 (13 kexts), aside removed, mkimage rc0
  VERIFY OK.
- `out/arm64-A6c/manifest-strict.json` — unresolved {}.
- `out/arm64-A6c/kcgen-test.log` — 4 tests OK, rc0.
- `out/arm64-A6c/esp-bytes.log` — `mcopy ::/EFI/KERNEL` from
  `a6c.esp.img` sha256 ad1e2730... identical to sysroot kernelcache.
