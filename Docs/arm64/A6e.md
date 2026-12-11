# A6e — arm64 kernelcache past R6: __cxa_atexit stub fix

Successor of A6d (`Docs/arm64/A6d.md`). Owner: `libkern/kmod`,
`tools/image/*`, kcgen + tests, A5 kext build config, xnu
`config/*.exports`, this doc. Kernel sources (osfmk/bsd/iokit) are
A1e's, the loader A2f's; failures there are relayed, not fixed here.

## Start state (A6d cycle153, R6 PASS first time)

Kernel sha256 `18368be75022ef24…` (build5) + kc `b047487e…`
(14499840 B): R1–R5 PASS, R6 PASS (`corecrypto loaded`, `Starting
pthread kext`, prng registered; `bsd_init` past `psem_lock_init` to
`dlil_init`). Stop: `Break instruction exception … Panic (by design)`
at pc `0xfffffff0040750b8`, lr `…750a8`, x0 `…7507c`, while
`dlil_init` waits for dlil threads. Host symbolication (A6d):
IOPCIFamily `__GLOBAL__sub_I_IOPCIBridge.cpp` (orig `0xf08c`, BRK at
`0xf0b8`) checks `w0==0` after `bl ___cxa_atexit` and traps otherwise.

## Root cause (host-verified, A6d + rechecked here)

All 13 staged kexts linked a local `t ___cxa_atexit` that was a
single `ret` (`d65f03c0`): IOPCIFamily `0x24568`, pthread `0xca78`,
corecrypto `0xa404` — the ravyn stub at
`Kernel/xnu/libkern/kmod/c_start.c:78-82` (`void __cxa_atexit(void)
{ return; }`). Called with x0=&dtor, x1=arg, x2=dso, it returns with
x0=dtor pointer, so every C++ global-init caller that checks the
`int` result traps. Rechecked in `out/arm64-sdk/.../libkmod.a`
(c_start.o `___cxa_atexit`@`0x98` = lone `d65f03c0`). The
kernel's own copy is already ABI-correct (`tools/kbuild-arm64.sh`
hack-arm64.s: `mov x0,#0; ret` in libfirehose_kernel.a) — the kext
copy from libkmod was the only wrong one. `fleet/progress/A1e.md`
ends at cycle152/round7 relay and `c_start.c` mtime was
2026-12-10 15:29:58 at lane start: A1e had not applied the fix, so
this lane (libkmod owner) did.

## Fix (this lane, landed)

`Kernel/xnu/libkern/kmod/c_start.c`, arm64-guarded only (x86_64
path byte-identical):

```c
#if defined(__arm64__) || defined(__aarch64__)
__private_extern__ int
__cxa_atexit(void (*func)(void *), void *arg, void *dso_handle)
{
	(void)func; (void)arg; (void)dso_handle;
	return 0;
}
#else
__private_extern__ void __cxa_atexit(void) { return; }
#endif
```

The kernel binary is unchanged (its `___cxa_atexit` comes from
hack-arm64.s, not libkmod), so the kernel hash guard
`18368be75022…` still applies.

## Rebuild (host-verified)

- libkmod: scoped bmake under `coord/buildlock`, env mirroring
  `out/arm64-A6/libkmod-make2.log` (`TARGET_ARCH=arm64`,
  `RAVYN_SDKROOT=out/arm64-sdk`, toolchain clang/ar/nm/ranlib, `-j2`,
  `MAKEOBJDIRPREFIX=out/arm64-A6e/libkmod-obj`), log
  `out/arm64-A6e/libkmod.log`, `LIBKMOD_RC=0`. New archive member:
  `___cxa_atexit` = `sub sp; str x0/x1/x2; mov w0,#0; add sp; ret`.
  Previous archive saved at `out/arm64-A6e/libkmod.a.prev-buggy`.
  (bmake left products in the srcdir; removed after — none remain.)
- All 13 A5 bundles relinked via `out/arm64-A5/build-one.sh`
  (12 dirs; hfs stages `hfs_encodings`), `out/arm64-A6e/relink-*.log`,
  summary `out/arm64-A6e/relink-summary.txt`: 13/13 exit 0.
  Verified in every staged binary: `___cxa_atexit` contains
  `52800000 mov w0,#0` + `d65f03c0 ret` at the same orig offsets as
  before (IOPCI `0x24568`, pthread `0xca78`, corecrypto `0xa404`, …),
  so no kext-internal layout shifted.
- kcgen unit tests: 8/8 OK (`out/arm64-A6e/kcgen-test.log`); no
  kcgen change was needed.

## Kernelcache re-emit

`out/arm64-A6e/stage-run6.sh` (adapted from A6d `stage-run5.sh`):
strict coalesced emit vs kernel `18368be7…` (hash identical
before/after), 13 kexts + 7 library kexts, 0 unresolved,
`pc_relocs_fixed` total 8885 (same as round 5), manifest
`out/arm64-A6e/manifest-cxa6.json` field-identical to round 5
(`diff-manifests.log`). Kernelcache sha256
`39a624545a0332c83e2fdc2d3eeada4c2c377fe55422f93729fcf0e0ba429c2c`
(14499840 B), staged in `../build/sysroot-arm64` under buildlock;
previous R6 kc saved at
`out/arm64-A6e/kernelcache-b047487e-r6pass-aside` — do not restore.
`mkimage --verify` RC=0 (`out/arm64-A6e/a6e.img`).
Stage verifier (`stage-cxa6b.log` ALL_OK) checks VA order/prot,
pack(4) kmod_info, pthread `_pthread_start` ADRP target, corecrypto
`__start` ADRP Rd=8, and — new — every kext's in-KC `___cxa_atexit`
via the kmod-start delta (`kc_cxa = kc_start + (orig_cxa -
orig___start)`; section-internal offsets preserved): all 13 contain
`52800000 mov w0,#0` + `d65f03c0 ret`. (First stage run aborted
pre-staging on a verifier bug — `load_addr+orig` is the wrong KC VA
for `__TEXT_EXEC` symbols; sysroot kc was untouched by that run.)
Byte diff vs round-5 kc (`diff-groups.log`): same length/segments/
manifest layout; differing words are the 13 stub bodies plus
kcgen-rewritten PC-relative immediates (orig layout shifted by the
larger stub object at relink; e.g. BL imm +6 insns following moved
targets) — counts per segment in the log. Re-emit is deterministic:
a second kcgen run produced a byte-identical kc (sha `39a62454…`,
`out/arm64-A6e/reemit.log`).

## Boot rounds (BULKTEST, `fleet/test-results/A6e.md`)

### Round 1 (cycle154a/b): R7 PASS first time — root mounted

Hash guard True/True both boots (kernel `18368be7…` + kc
`39a62454…`), deterministic n=2 (11446 B serials, 1 timing-line
diff), flake 0/2. Rungs R1–R6 PASS + **R7 PASS** first time;
R8/R9 FAIL (15 s silence after mount). Verbatim (`ladder-cycle154a`
serial, host-grepped): ``corecrypto loaded` + `Starting pthread
kext`; **no** `Break instruction exception` anywhere (cycle153 BRK
pc `…0750b8` gone — stub fix verified in guest); `dlil_init: All
the created dlil kernel threads have been scheduled at least once.
Proceeding.`; `RavynPCIECAMBridge: ECAM …`, PCI config 3 devices,
INTIDs 36/37; `Got boot device = …/RavynAHCIPort/disk0@0/…ATA QEMU
HARDDISK Media/…`; `IOFindBSDRoot: looking for root device` →
`BSD root: disk0s1, major 17, minor 1` → `bsd_init: vfs_mountroot`
→ `hfs: mounted RAVYNOS on device b(17, 1)`, then silence. No
`Still waiting for root device` (root found fast), no panic,
startup `e` not observed inside the 15 s window (bootstrap still
in mountroot chain at cut). A1e round 8 (same boots) concurs:
kernel kc-load/start path clean through root mount.

Next frontier is post-mountroot (launchd spawn, R8) — userland/
kernel-thread territory (A3/A1e), not kcgen/kext-side: this lane
files an observation-only round 2 (longer window, kc unchanged) to
characterize the tail; any hang signature there is relayed in this
doc for A1e/A3, no kernel/userland edits from this lane.

### Round 2 (cycle155): kc-side clean; hang inside exec-of-launchd (A1f/A3)

Kernel moved during filing (A1f build6 `0d087723…`, 14:10);
BULKTEST re-emitted via this lane's `stage-run6.sh` (rc0,
hash-guarded) → kc `9bc2ad78af8b449d3038b965561eb6818d4f787ee32acb9f85601a563324de42`
now staged (14499840 B) with build6 kernel. Note: the re-emit
overwrote `out/arm64-A6e/kernelcache-b047487e-r6pass-aside` with
the then-current kc — that file now holds `39a62454…` (cycle154
pair), misnamed; neither it nor `39a62454` may be restored over
the staged build6 pair. Long-window boots A+B (SILENCE 180 s,
deterministic n=2): R1–R7 PASS, full post-mountroot chain in
order (`VFS_ROOT`/devfs/`siginit`/`bsd_utaskbootstrap`/
`mountroot_post_hook`/`bsd_init: done`/marker `e`/`bsd_do_post -
done`/`load_init_program: attempting to load /sbin/launchd` =
LAST line), then 180 s silence: no panic, no `failed loading`
errno, no launchd output, QEMU alive at kill. No
kc-attributable signature anywhere (R6/BRK/dlil/mount all clean).

Relay (exact observed facts, no guessed fix): the block is inside
kernel exec of `/sbin/launchd` after `load_init_program` prints
`attempting` — next fact needed is where `exec1`/mach_loader (or
first EL0 trap entry) blocks, via kernel markers in A1f's lane
(audit list in `Docs/arm64/A1f.md` / `fleet/test-results/A1f.md`
round 1 verbatim). Pointer appended to
`fleet/test-requests/A1e.md`. No kcgen/kext/config action from
this lane unless A1f shows a kc-load signature (none so far).
