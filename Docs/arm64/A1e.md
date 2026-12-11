# Lane A1e — arm64 XNU: IODeviceTreeAlloc robustness to IOKit matching

Successor of A1d (`Docs/arm64/A1d.md`). Machine/boot: BOOT-CONTRACT.md.
Boots are BULKTEST-only (`fleet/test-requests/A1e.md`); this lane is
bulk code writing (arm64 only, buildlock, `../build/sysroot-arm64` +
`out/arm64-*`). Owned: osfmk, pexpert (except `pe_gicv3.c`),
`iokit/Kernel`, libkern (except `config/*.exports`), kernel config,
this doc. Not: loader (A2f), GIC probe/`pe_gicv3.c` (A2e),
kernelcache/export lists (A6c).

## Start state (A1d, cycle133)

R1–R5 PASS. Boot loops in `IODTMapOneInterrupt`
(`iokit/Kernel/IODeviceTreeSupport.cpp`, formerly :581-679) because
the loader DT lacks `interrupt-parent` on `uart0`/`timer` and lacks
`#interrupt-cells`/`#address-cells`/`AAPL,phandle` on
`interrupt-controller` (loader `BOOTAA64.EFI` 2026-12-10 19:51 at
lane start; A2f fixing in parallel). `RavynDTPlatformExpert` built
(score 20000, A1d) but unreachable: the hang is in
`IODeviceTreeAlloc`, before personality registration (marker `P`
absent, cycle133).

## Goal 1: kernel-side robustness (`__arm64__`-guarded, landed)

`IODeviceTreeSupport.cpp` only; x86_64 path byte-identical behaviour.

- `RavynFindSoleInterruptController()` (new, `#if __arm64__`, before
  `IODTMapOneInterrupt`): iterates `gIODTPlane` recursively and
  returns the node carrying an `interrupt-controller` property iff
  exactly one exists, else NULL.
- `IODTMapOneInterrupt`: NULL initial parent (node is itself a
  controller / no DT parent) now kprintfs and returns 0 under
  `__arm64__` instead of dereferencing NULL in
  `IODTGetICellCounts`/`GetUInt32`.
- Loop bottom (stall detection): if `parent` remains set but the
  current entry has neither `interrupt-controller` nor
  `interrupt-map`, neither branch advanced the walk — the original
  code repeats the same node forever (the 547 flood). Under
  `__arm64__` we try the fallback once per interrupt: substitute the
  sole controller as `parent` iff it exists, differs from the stuck
  node, and carries `AAPL,phandle` (`gIODTPHandleKey` — required by
  `IODTInterruptControllerName`, which asserts on a missing phandle).
  Otherwise kprintf `Ravyn: <node>: ... skipping interrupt` and set
  `parent = NULL` (return 0; `IODTMapInterruptsSharing` logs
  `error mapping interrupt` and stores no properties for that node).

Expected behaviour by DT conformance:

| DT | path |
|---|---|
| Conforming (A2f landed: `interrupt-parent=1`, `#interrupt-cells=1`, `AAPL,phandle=1`) | Unchanged Apple path; fallback never fires. |
| Current loader (no `interrupt-parent`, controller without phandle/cells) | Each interrupt-bearing node prints one `Ravyn: ... skipping interrupt` (+ at most one `unexpected ...:547` per node from the initial `IODTGetICellCounts(arm-io)`), mapping skipped, `IODeviceTreeAlloc` returns, markers `1 2 3 4 5 P 6` become reachable. |
| No sole controller at all | Same skip; guaranteed termination (one fallback attempt, then `parent=NULL`). |

## Boot progression (fill from BULKTEST results)

- build1, cycle138 plain x2 (A2f-fixed loader, DT 3532 B): **no
  flood, no `Ravyn:` skip lines** (Apple path maps interrupts; the
  fallback did not need to fire). Markers `ABSTUVWXYZ012345` + `P6C`,
  `PE_init_iokit completed`. R1–R5 PASS, deterministic. First missing
  marker `7`: expert probe never entered.
- New hang (cycle138 tail, both boots + kc boot 138c identical):
  `IOCatalogue: normalized raw metaclass name 'P;<garbage>'` then
  silence. Also absent: `bsd_autoconf: calling kminit` and
  `IOFindBSDRoot:` kprintfs — bootstrap thread silent between
  `PE_init_iokit completed` (`startup.c:582`) and `bsd_init`
  (`startup.c:680`).

### Metaclass heuristic defect (build2 fix)

`IOCatalogueMetaClassSymbol` (`iokit/Kernel/IOCatalogue.cpp:97-133`,
committed helper) decides a metaclass `className` is a raw C string
(when `OSMetaClass` construction stored `inClassName` cast to
`OSSymbol*`, `libkern/c++/OSMetaClass.cpp:595`) by checking whether
the first byte is alphabetic. For an already-converted real
`OSSymbol`, the first word is the vtable pointer; on arm64 its low
byte can be alphabetic (observed `0x50` = `'P'`, then non-printable
bytes). The helper then creates a garbage-named symbol, so
`findDrivers` misses the `IOPlatformExpertDevice` personalities
(Ravyn expert + IOPanicPlatform) and probe never runs — no `7`/`8`,
no panic.

Fix (`__arm64__`-guarded validation in the helper): before treating
`classSym` as a raw string, require a bounded (64 char) printable
C-identifier scan terminated by NUL; otherwise return the real
`OSSymbol`. Legit raw names (kext metaclasses pre-conversion) still
normalize as before.

### Startup markers (build2, localization)

`osfmk/kern/startup.c` (`RAVYN_LATE_PUTC`, no-op off
arm64/BCM2837): `a` after `spllo()` (:597), `b` before
`OSKextRemoveKextBootstrap()`, `c` after the `read_random` block
(before `vm_set_restrictions()`), `d` before `bsd_init()`, `e`
after it returns. Judged by position after `PE_init_iokit completed`
(earlier `a`–`e`-range chars exist in the pre-`B` early stream).

### Cycle147 kernelcache panic: kcgen kmod_info offsets (handoff A6c/A6d)

Cycle147 (kc payload raced into A1e's plain slot) panics
deterministically after marker `4`, before `5`:
`Kernel data abort pc=_getcommandfromheader lr=OSKext::setVMAttributes+0x68`
(`libkern/c++/OSKext.cpp:6119`, the `LC_SEGMENT_SPLIT_INFO` check under
`!VM_MAPPED_KEXTS`), `x0=0x0402800000000000`, `far=x0+0x10`. Symbols by
nm-nearest on the build3 kernel.

Root cause is host-verified against the kernelcache bytes: the kernel
reads `kmod_info->address` at its Apple offset, but
`tools/image/kcgen.py` wrote it 4 bytes late.

- Kernel `kmod_info_t` (`osfmk/mach/kmod.h:87-100`) is
  `#pragma pack(4)` (:70). Host probe against the real header
  (`out/arm64-A1e/probe/off.c`): `reference_list=148 address=156
  size=164 hdr_size=172 start=180 stop=188`, `sizeof=196`.
- `kcgen.py:96-101` uses natural alignment: `152/160/168/176/184/192`.
- In the staged kc, corecrypto's `kmod_info` at
  `0xfffffff007adc0d0` (panic `x8`) holds the correct load address
  `0xfffffff004028000` at +160 (points at `MH_MAGIC_64` arm64 in
  `__PRELINK_TEXT`) and `0x0402800000000000` at the kernel's +156 —
  exactly panic `x0` (`low32(load_addr) << 32`).

Fix (A6c/A6d, `tools/image/kcgen.py`): `KMOD_REFERENCE_LIST=148`,
`KMOD_ADDRESS=156`, `KMOD_SIZE=164`, `KMOD_HDR_SIZE=172`,
`KMOD_START=180`, `KMOD_STOP=188`. Kernel side is correct as-is; do
not bend `mach/kmod.h`. Cycle138c did not crash here because
corecrypto/pthread failed library resolution (`com.apple.kpi.bsd`
missing) before the load-time `setVMAttributes` call.

### Cycle148 plain hang: commpage blocks in ml_get_max_cpus (build4 fix)

Plain build3 (kc aside): expert stream completes
(`9 o i (l m) j (l m)x4 k n`, `start returned 1`); startup stream
`a f` present, `g` first missing. On arm64 both
`vm_commpage_text_init` and the `_vm_commpage_init` helper are empty
(`osfmk/vm/vm_shared_region.c:2744-2797`), so the hang is in
`vm_commpage_init -> commpage_populate`
(`osfmk/arm/commpage/commpage.c:77`) ->
`commpage_init_cpu_capabilities -> commpage_cpus ->
ml_get_max_cpus()` (`osfmk/arm64/machine_routines.c:812-824`), which
`thread_block`s until `ml_init_max_cpus()` runs. Its only caller is
`IOCPUInterruptController::initCPUInterruptController`
(`iokit/Kernel/IOCPU.cpp:867`) — no IOCPU personality exists in the
plain kernel (or in the staged kext set), so the bootstrap thread
sleeps forever. x86_64 passes because IOACPIFamily instantiates the
controller during matching; Apple source states the platform expert
registers every CPU before this point
(`osfmk/i386/commpage/commpage.c:557-574`).

Fix (build4, ravyn file only): `RavynDTPlatformExpert` overrides
`processTopLevel`: counts the `/cpus` DT entries with the same
`IODTFindMatchingEntries(cpus, kIODTExclusive, NULL)` iterator the
superclass publishes from, supplies
`ml_init_max_cpus(count)` (markers `u`/`v` + IOLog), then calls
`super::processTopLevel`. `ml_init_max_cpus` is first-wins guarded,
so a later IOCPU init cannot double-set the count.

Build4 proof (cycle149a plain): stream `9ugbcd`, `mcache: 1 CPU(s)`,
full `bsd_init` sequence to `calling psem_lock_init`, then the
expected plain-kernel boundary panic
`pthread kernel extension not loaded (function table is NULL)`
(`_pthread_kext_register.cold.1`). The pthread kext is absent by
design with the kernelcache aside; reaching `Still waiting for root
device` requires the kc path (R6). Boots 149b/149c showed an
nondeterministic early-serial flake (serial ends at markers `1234`,
no kprintf output) on the same kernel — under rerun in cycle150.

### Cycle150b kc fetch abort: prot_init gap clobbers __PLK_TEXT_EXEC (build5 fix)

Cycle150b (kc vs build4, pack4 kc): after markers
`ABSTUVWXYZ01234`, `Kernel instruction fetch abort at pc
0xfffffff00416c36c, lr 0xfffffff0074e1b74`. By nm-nearest on the
build4 kernel, `lr` = `OSKext::start+0x298` calling the kmod start;
`pc` is exactly corecrypto's `start@180`
(`0xfffffff00416c36c`, manifest), inside `__PLK_TEXT_EXEC`
(`0xfffffff004084000` size `0x1a8000`). ESR `0x8600000f` =
instruction abort, permission fault — the page is mapped NX, not
unmapped.

Root cause is in `arm_vm_prot_init`
(`osfmk/arm64/arm_vm_init.c`): `__PLK_TEXT_EXEC` is mapped ROX at
:1110, then the "gap" code at :1126-1128 (new-layout branch)
reprotects `RWNX(segPLKDATACONSTB + segSizePLKDATACONST,
segTEXTB - ...)` — starting at DATA_CONST end. kcgen's coalesced
order is `__PRELINK_TEXT`, `__PLK_DATA_CONST`, `__PLK_TEXT_EXEC`
(`tools/image/kcgen.py:1086`; kc file: DATA_CONST
`0xfffffff004044000+0x40000`, TEXT_EXEC `0xfffffff004084000`,
kernel `__TEXT` `0xfffffff007004000`), so the gap call overwrites
the ROX mapping of all of `__PLK_TEXT_EXEC` (helper writes PTEs
unconditionally, :952). No later code repairs it before kext code
runs: `OSKext::setVMAttributes` early-returns success for split
kexts on arm (`OSKext.cpp:6119`, `VM_MAPPED_KEXTS=0`), the
`setAllVMAttributes` call in `readPrelinkedExtensions` is gated on
`slide > 0` (`libsa/bootstrap.cpp:482` — our loader slide is 0),
and `arm_vm_prot_finalize` runs after `PE_init_iokit`
(`startup.c:649` vs `:582`), i.e. after kext `start` is already
called during StartIOKit matching.

Fix (build5): the gap now starts at
`max(DATA_CONST end, TEXT_EXEC end)` — the code's own comment
("gap between kext read-only pages and kernel read-only pages")
made layout-independent; behaviour is unchanged when DATA_CONST
is the last segment. Companion template fix:
`makedefs/MakeInc.def` gains `-segprot __PLK_TEXT_EXEC r-x,r-x`
(next to its `-sectcreate`, cf. the x86 `__PRELINK_TEXT` segprot
at :493); the kernel template previously had max/init prot 3.
Note the segprot alone would NOT fix the boot — runtime page
protections are the hardcoded granular calls, not the kc header
fields — but the header should not claim rw- for an exec segment
(kcgen inherits the template fields; it patches only
vmaddr/vmsize/fileoff/filesize, `kcgen.py:1350-1354`).

A6d landed the kcgen-side counterpart in parallel (VA order
`__PRELINK_TEXT`, `__PLK_TEXT_EXEC`, `__PLK_DATA_CONST` so
DATA_CONST is last; emit patches `__PLK_TEXT_EXEC` prot 5/5):
either fix alone suffices, both together are order-safe. Build5
kernel sha256 `18368be75022ef24…`; kc re-emitted vs build5
sha256 `4833ebc2a0b18e54…` (A6d stage-run3; byte-identical to
this lane's scratch emit `out/arm64-A1e/kernelcache-build5-scratch`).
Round-5 boots (kc x2 + plain x1) requested in
`fleet/test-requests/A1e.md`.

## Goal 3: kernel symbols kexts need that are local (for A6c)

Method (build1 kernel, 13 staged A5 kexts): `nm -u` every kext
binary (1073 distinct undefined symbols), classified against
`nm` on the kernel, the generic+arm64 exports union (alias-aware:
`_IOLockLock:_lck_mtx_lock` counts as `_IOLockLock`), and symbols
defined by other kexts in the set. Logs:
`out/arm64-A1e/symbol-analysis{,2,3,4}`.

Result: **no kernel symbol needed by the staged kexts is local in
the build1 kernel, and none is missing.**

| class | count |
|---|---|
| defined global (`S`/`T`…) in arm64 kernel | 1025 |
| of those, in generic+`*.arm64.exports` union | 1025 (0 missing) |
| defined local (lowercase `s/t/d/b`) in arm64 kernel | **0** |
| not in kernel, defined by another staged kext | 48 |
| not anywhere | **0** |

Corroborated by strict kcgen emit (no `--allow-unresolved-kernel`):
`kcgen.py --kernel <build1 kernel> --kext-dir …/Extensions`
wrote a 13-kext kernelcache, 0 unresolved
(`out/arm64-A1e/kcgen-strict.log`).

A6b's 3 formerly-local symbols have since landed (verify, do not
re-add): `_OSSpinLockTry`/`_OSSpinLockUnlock` are `S` in the arm64
kernel and listed in `Kernel/xnu/config/Unsupported.arm64.exports`
(needed by IOHIDFamily, IOGOPFramebuffer);
`_bufattr_delayidlesleep` is `S` and in
`Kernel/xnu/config/Private.arm64.exports` (needed by
IOStorageFamily) — mirroring the x86_64 lists A6b cited.

The 48 kext-provided symbols resolve inside the set (kcgen topo
order handles them): `IOUSBController`/`IOPCIDevice` metaclass and
methods (from IOUSBFamily/IOPCIFamily, needed by RavynXHCIPort/
RavynAHCIPort/IOGOPFramebuffer), `IOBlockStorageDevice`/`IOMedia`/
`IOStorage` methods (from IOStorageFamily), and
`_hfs_getencodingbias`/`_hfs_pickencoding`/`_hfs_setencodingbias`
(from hfs_encodings, needed by hfs). Full list in
`out/arm64-A1e/symbol-analysis2.json`.

Caveat for A6c: this covers only the currently staged kext set and
symbols as of build1. Re-run the same classification when new kexts
are staged; the alias-aware exports parsing matters (naive grep
misses 17 symbols with `:target` aliases, e.g. `_IOLockLock`).

## Handoffs

- A2f: loader DT fix unchanged (A1d exact change); with it, the
  Apple path maps uart0/timer interrupts instead of skipping them.
  This lane's fix only unblocks boot ordering, it does not make the
  DT conforming.
- A6c: export-list table above (verify against build1 kernel).
- A6b: kernelcache rebuild once plain-kernel boots pass
  `IODeviceTreeAlloc` (this lane's build1 boots are that evidence).
- A6c/A6d: kcgen `KMOD_*` offsets 148/156/164/172/180/188 (above);
  re-emit + hash-guarded R6 boot once fixed. Note the `ml_init_max_cpus`
  supply in `RavynDTPlatformExpert` also covers kc boots (first-wins).

### Cycle151 kc silent load: kcgen leaves adrp immediates stale (relay A6d)

Cycle151 (kc vs build5, hash-guarded x2 + plain, `fleet/test-results/A1e.md`
round5): fetch abort gone, but kc boots are byte-identical to plain —
zero kext lines, same `pthread kernel extension not loaded (function
table is NULL)` panic (`bsd/pthread/pthread_shims.c:316-317`,
`pthread_functions` still NULL). That global is set only by
`pthread_kext_register()` (`pthread_shims.c:589`), called only from the
pthread kext's `pthread_start()` (`Kernel/Extensions/pthread/kern_init.c:52`),
which kprintfs `Starting pthread kext` — absent on serial, so the start
chain never reached it in cycle151 (in cycle150b corecrypto's start was
reached and faulted on entry, masking this).

Host-verified root cause (kc bytes, no boot needed):

- `__PRELINK_INFO` old (13b23e) vs new (4833ebc2) kc: identical segment/
  section and all 20 entries; pthread/corecrypto have
  `AppleKernelExternalComponent=true`, no `OSKernelResource` (so
  `OSKext::start`'s kernel-component early return,
  `OSKext.cpp:6430`, does not apply).
- Every kext's `__start` wrapper loads the real start pointer from a
  `__DATA` slot via `adrp+add+ldr x8,[x8]` and returns 0 silently if the
  slot is NULL. kcgen relocates that slot's * contents* correctly
  (pthread slot at `__PRELINK_DATA 0xfffffff007aec120` =
  `0xfffffff0041e0000` = `&_pthread_start`; corecrypto slot =
  `0xfffffff004124000`), and the GOT slot for `pthread_kext_register`
  holds the exact kernel VA — but kcgen does **not** rewrite the adrp
  immediates in `__text`. Staged kext binaries carry no PAGE21 dysymtab
  relocs (census: all UNSIGNED; kcgen.py:874-900 only rewrites via
  reloc entries), so linker-resolved adrp immediates still encode the
  *original* layout. In the kc, pthread `__start`'s adrp (+1 page,
  unchanged bytes `080000b0`) reads slot `0xfffffff0041eb120` in
  `__PLK_TEXT_EXEC` — zero padding — so `__start` returns success
  without calling `_pthread_start`. Corecrypto identical (slot
  `0xfffffff00412d198` = zeros). `_pthread_start`'s own adrps (cstring,
  function table, `pthread_kern`) and stub GOT adrps (stale slot holds
  `0xfffffff007649100`, not `_pthread_kext_register`) are likewise
  stale: 382 adrp insns in pthread `__TEXT_EXEC`, 92 in corecrypto,
  0 ldr-literals in either, no chained fixups.

Fix spec for A6c/A6d (`tools/image/kcgen.py`): scan-rewrite adrp
imm21 in each kext's `__text` sections — orig target page =
`align4k(orig_pc) + imm<<12`; if it lies in an original segment of the
same kext, re-emit imm against that segment's new base (page-aligned
deltas leave `add`/`ldr` pageoff imm12 unchanged); assert imm21 range
(kc span << 4 GiB). Guard false positives by requiring the adrp's dest
register to be consumed by the next insn (`add` imm or unsigned
load/store) and audit counts; leave adrps targeting outside own
segments unchanged with a count. Keep the PAGE21 reloc branch.
Host tests: in the emitted kc, pthread/corecrypto `__start` adrps must
resolve to slots whose values equal the kc VAs of `_pthread_start` /
corecrypto start, and pthread's `pthread_kext_register` stub adrp must
resolve to the slot holding the kernel's VA for that symbol.
Kernel unchanged (build5 `18368be7...`); no kernel markers needed —
the kc file bytes prove the silent return deterministically.

### Cycle152 kc: adrp scan-rewrite clobbers Rd (relay A6d)

Cycle152 (kc 0bf292c9 vs build5): scan-rewrite verified in guest —
starts execute now — but deterministic data abort at corecrypto
`__start+0x1c` (`ldr x8,[x8]`), `far=x8=0x843a`, `x0=0xfffffff007adc000`,
`x26=`start VA, `lr=OSKext::start+0x298`, after marker 4, n=2.
Host bytes root-cause it exactly: kcgen rewrite mask `0x9F000000`
(kcgen.py:898 PAGE21 branch, :1085 scan ADRP, :1113 scan ADR) zeroes
bits 4-0, so rewritten adrps write x0 instead of their original Rd.
Corecrypto `__start+0x14` in kc: `80cd0190 adrp x0,#0x7adc000`
(orig `080000b0 adrp x8`); the following `add x8,x8,#0x198` then adds
to uninitialised x8 (guest `0x843a`) and `ldr` faults — x0 at panic is
the clobbered adrp page, consistent. Pthread `__start` identical
(`00c801d0 adrp x0`). A6d's validator checked decoded target pages
only, not Rd preservation, hence 0 mismatches yet broken code.

Fix (A6d, kcgen.py): mask `0x9F00001F` at all three sites (preserve
Rd bits 4-0; bits 28-24 already kept by top byte). Test pin: for every
rewritten word, assert `(new & ~imm_mask) == (orig & ~imm_mask)` with
imm_mask = bits 30-29 + 23-5 only; plus the pthread/corecrypto
`__start` adrp Rd==x8 fixtures. Kernel unchanged.

### Cycle153: R6 PASS; next panic is the kext-local `___cxa_atexit` stub

Cycle153 (kc `b047487e` vs build5, Rd fix): **R6 PASS first time**
(`corecrypto loaded`, `Starting pthread kext`), bsd_init past
psem_lock_init to `dlil_init`, then deterministic BRK-by-design panic
pc `0xfffffff0040750b8` lr `0xfffffff0040750a8` (esr `0xf2000001`).
Symbolized host-side (A6d/A6e): IOPCIFamily
`__GLOBAL__sub_I_IOPCIBridge.cpp` (orig `0xf08c`) calls its local
`___cxa_atexit` (orig `0x24568`), checks the result, and `brk #1`s
when non-zero. The stub — from `libkern/kmod/c_start.c`, linked into
every kext via libkmod.a — was `void __cxa_atexit(void){return;}`:
a bare `ret` on arm64, so x0 still held the destructor pointer the
caller passed in, tripping the check. All 13 staged kexts carry the
same local `t ___cxa_atexit` ret-only stub (census this session;
`System.kext` pseudo has none).

Host-verified facts this session:

- Kernel build5's own `___cxa_atexit` (`0xfffffff0075a5b04`) is
  already `mov x0,#0; ret` (separate kernel source, not libkmod) —
  the kernel copy needs no fix and no kernel rebuild is required
  for this defect; the bug was only the kext-local libkmod copies.
- Fix landed in `libkern/kmod/c_start.c` (arm64-guarded; x86_64
  branch byte-identical): `int __cxa_atexit(void (*)(void *), void *,
  void *) { return 0; }`. A6e rebuilt arm64 libkmod.a and relinked
  all 12 kext dirs / 13 bundles (exit 0,
  `out/arm64-A6e/rebuild.log`); staged binaries verified by disasm:
  stub at unchanged offsets (IOPCIFamily `0x24568`, pthread
  `0xca78`, corecrypto `0xa404`) is now
  `sub sp / str x0 / str x1 / str x2 / mov w0,#0 / add sp / ret`.
- Re-emitted kc `39a624545a03…` vs unchanged build5 kernel
  `18368be7…` (A6e stage-run6; pc_relocs_fixed 8885 same as
  b047487e). Independently verified in kc bytes at true VAs
  `kc_start + (stub_orig − __start_orig)` from kmod_info `start@180`
  (A6e's first verifier used `load_addr+off`, wrong base, and
  correctly refused to stage; rerun with delta method ALL_OK):
  all 13 stubs match the 7-word fixed pattern exactly.

Next boot (round 8 request: kc `39a62454` x2 hash-guarded, kernel
unchanged) should pass the IOPCIFamily global-init BRK; expected
continuation is dlil_init completing, startup marker `e`, then
`IOFindBSDRoot` / `Still waiting for root device`. Any new failure
from that boot is the next item for whichever lane owns its site.

### Cycle154: R7 PASS — root device found and HFS mounted (goal exceeded)

Cycle154 (kc `39a62454` vs unchanged build5 kernel `18368be7`,
hash-guarded x2, deterministic n=2, flake 0/2): the `___cxa_atexit`
BRK is gone, IOPCIFamily global init completes, dlil_init finishes
("All the created dlil kernel threads have been scheduled"),
bsd_init runs to `setconf`, and the full root path works:
`IOFindBSDRoot: looking for root device` → PCI ECAM enumeration →
`Got boot device = …/RavynAHCIPort/disk0@0/…/Untitled 1@1` →
`BSD root: disk0s1, major 17, minor 1` → `vfs_mountroot` →
`hfs: mounted RAVYNOS on device b(17, 1)`. No panic anywhere;
no `Still waiting for root device` (root found fast). Ladder
R1–R7 PASS, highest R7. Silence after mount is the ladder's 15 s
window cutting the post-mountroot chain (startup `e` unobserved);
whether bsd_init returns and launchd spawns needs a long-window
boot (round-9 request) — no kernel change indicated from this
result. A1e goal (IODeviceTreeAlloc robustness → IOKit matching →
root-device wait) is passed and exceeded.
