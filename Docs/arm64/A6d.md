# A6d — arm64 kernelcache R6: System.kext library kexts

Successor of A6c (Docs/arm64/A6c.md). Owner: tools/image/*, kcgen +
tests, System.kext build glue, xnu config/*.exports, this doc. Kernel
sources are A1e's, the loader is A2f's; no files outside A's ownership
edited.

## Result (host side; R6 boot round 2 pending BULKTEST — see below)

Strict `kcgen.py --format coalesced` emit against the current arm64
kernel (`../build/sysroot-arm64/System/Library/Kernels/kernel`,
sha256 a1e77a8806cf51328617511393c95be51564a85483420c45ff66aaeb742c3ed2,
A1e rebuild 2026-12-11 12:46 IST, "Darwin Kernel Version 19.6.0")
with all 13 staged kexts plus the System.kext library records:
**exit 0, 0 unresolved symbols, 13 kexts, 7 library kexts**
(manifest `out/arm64-A6d/manifest-strict.json`). Kernelcache reinstated
at `../build/sysroot-arm64/System/Library/Kernels/kernelcache`
(14499840 B, sha256
bf2164cca31eee10790c8dffcd6f027d5a54deb0152fc5123968507131b40b4d);
kernel hash verified identical before/after emit under
`coord/buildlock`, stale `kernelcache.bulktest-aside` removed in the
same locked run (`out/arm64-A6d/stage-strict.log`, script
`out/arm64-A6d/stage-run.sh`). `mkimage.sh --arch arm64 --format real
--root ../build/sysroot-arm64 -o out/arm64-A6d/a6d.img --verify`
exit 0 (`VERIFY OK`, "kernelcache staged as EFI/KERNEL (+aliases)").
kcgen unit tests 6/6 OK (`out/arm64-A6d/kcgen-test.log`).

## The R6 failure this fixes (A6c cycle138c)

`Kext com.apple.kec.corecrypto - library kext com.apple.kpi.bsd not
found` (0xdc00800e), identically for pthread. Strict emit resolved
all symbols but emitted only the 13 real kexts: kernel
`OSKext::resolveDependencies` (OSKext.cpp:7576-7595) requires every
`OSBundleLibraries` entry to be registered in `sKextsByID` and
`isCompatibleWithVersion`-satisfied. The `com.apple.kpi.*` records
live in the Info.plist-only System.kext PlugIns, which kcgen skipped
(`discover_kexts` requires `Contents/Info.plist`; the deps filter
dropped KPI ids), so no kpi record ever reached `__PRELINK_INFO`.

## kcgen changes (tools/image/kcgen.py)

- `PseudoKext` (:444-483): flat (`Info.plist` at bundle root) or
  `Contents/` layout, no Mach-O required. `prelink_entry()` emits the
  Info.plist verbatim plus `_PrelinkBundlePath` — no
  `_PrelinkExecutableLoadAddr/Size`, `_PrelinkKmodInfo`;
  `CFBundleExecutable` is kept verbatim (see below).
- Discovery (:486-544): `--library-kext` paths (a System.kext expands
  to its `PlugIns/*.kext`), then `<kext-dir>/System.kext/PlugIns` for
  each `--kext-dir`, then kernel-relative
  `<Kernels>/../Extensions/System.kext`. Duplicate ids are an error.
  Explicit `--kext` paths that are library bundles route here too.
- `check_library_dependencies` (:547-605): every
  `OSBundleLibraries` entry of every included kext must be satisfied
  in the kc — a real kext in the set, or a pseudo record selected
  transitively from the requirements (pseudo records' own
  dependencies are followed). Version check mirrors kernel
  `parse_osx_version` (:116-169, OSKextVersion.c encoding
  major*1e12+minor*1e8+rev*1e4+stage*1000+level) +
  `isCompatibleWithVersion` (:172-189, OSKext.cpp:4042-4050). Build
  and `--check` modes both fail nonzero listing each failure
  (`library kext <id> not found` / `not compatible ...`).
- `build_prelink_info` (:1308-1325): pseudo entries first (sorted,
  dependency order), then real kexts. Manifest gains
  `library_kexts` (`out/arm64-A6d/manifest-strict.json`).

### Why verbatim CFBundleExecutable, no executable payload

Kernel, from OSKext.cpp: `initWithPrelinkedInfoDict` with no
`_PrelinkExecutableLoadAddr` leaves `linkedExecutable == NULL`;
`slidePrelinkedExecutable` accepts NULL (:5231-5234) and sets
`flags.prelinked` + registers the id (:1690-1697).
`OSKernelResource=true` in the plist marks kernelComponent+interface
+started (:2271-2281). In `OSKext::load`, a kext *without*
`CFBundleExecutable` short-circuits to `loaded` (:4900-4922) and
never reaches `loadExecutable`/`register_kmod`, leaving
`kmod_info == NULL` — dependents dereference `refKext->kmod_info`
to bump `reference_count` (:5710-5711). Keeping `CFBundleExecutable`
verbatim takes the prelinked path (:5489-5491) to `register_kmod`,
which allocates the fake `kmod_info` for interfaces (:5661-5681).
Stripping it would re-break the boot differently; no executable
bytes are laid out for pseudo records. (Host-verified:
`out/arm64-A6d/prelink-check.log` — 20 entries, 7 pseudo first, no
`_PrelinkExecutable*` keys on pseudo entries.)

## System.kext source

The arm64 System.kext is already built by the xnu config build
(`tools/kbuild-arm64.sh` `do_config_install`) and staged at
`../build/sysroot-arm64/System/Library/Extensions/System.kext` —
this lane did not need to rebuild it. All 12 PlugIns are version
19.6.0, matching the kernel (`Darwin Kernel Version 19.6.0`); the 7
actually required by the staged set are:

| Library id | PlugIn | Version | OSBundleCompatibleVersion |
|---|---|---|---|
| com.apple.kpi.bsd | BSDKernel.kext | 19.6.0 | 8.0.0b1 |
| com.apple.kpi.dsep | MACFramework.kext | 19.6.0 | 8.0.0b1 |
| com.apple.kpi.iokit | IOKit.kext | 19.6.0 | 7.0 |
| com.apple.kpi.libkern | Libkern.kext | 19.6.0 | 8.0.0d0 |
| com.apple.kpi.mach | Mach.kext | 19.6.0 | 8.0.0d0 |
| com.apple.kpi.private | Private.kext | 19.6.0 | 8.0.0b1 |
| com.apple.kpi.unsupported | Unsupported.kext | 19.6.0 | 8.0.0b1 |

Requested versions in the staged set span 7.0.0..11.0 and 10.15 — all
<= 19.6.0 with compat <= version, so the kernel check passes.
`required_by` per record is in the manifest. Unrequired PlugIns
(AppleNMI, ApplePlatformFamily, IONVRAMFamily, IOSystemManagement,
Kasan) are not emitted — selection is requirement-driven only.

## Tests (tools/tests/test_kcgen.py, 6/6 OK)

- Synthetic flat pseudo (`com.apple.kpi.bsd`, verbatim Info.plist in
  prelink, no `_PrelinkExecutable*` keys, pseudo-first ordering,
  `required_by`).
- Missing pseudo record: build and check modes fail with
  `library kext com.apple.kpi.bsd not found`.
- Incompatible version (provider 0.5 < requested 1.0; compat >
  version): fail `not compatible`.
- Discovery robustness: a `--kext-dir` without `System.kext` is
  skipped (not fabricated), so the library check — not a discovery
  crash — reports `library kext com.apple.kpi.bsd not found`
  (`out/arm64-A6d/recheck2.log`, rc1); scratch re-emit after this fix
  is byte-identical to the staged kernelcache (CMP2-IDENTICAL).
- Fixture fix: synthetic bundles now carry
  `OSBundleCompatibleVersion: 1.0` (real library kexts do; kernel
  `isCompatibleWithVersion` requires it — without it the new check
  correctly rejected the fixture).

## R6 boot round 1 (cycle147): kpi resolution fixed, kmod_info panic

BULKTEST round 1 (`fleet/test-results/A6d.md`): R1-R5 PASS, **no**
`library kext ... not found` lines (the pseudo records work), but a
deterministic kernel data abort during StartIOKit kext loading:
pc `getcommandfromheader+0`, lr = return in `OSKext::setVMAttributes`
(OSKext.cpp:6119, `kmod_info->address` passed as header), x0 =
far-0x10 = `0x0402800000000000`, x8 = corecrypto `kmod_info`.

Root cause (host-verified, exact): `mach/kmod.h:70` packs
`kmod_info_t` with `#pragma pack(push,4)`, so `address` is at offset
156, not the natural-alignment 160 kcgen wrote. The u64 at
offset 156 in kc bf2164cc... is byte-identical to panic x0
(`out/arm64-A6d/kmod-offset-check2.log`); kernel disassembly loads it
the same way (`ldur x0,[x8,#0x9c]`, hdr_size at `#0xac`=172).
kcgen `KMOD_*` offsets are now pack(4): reference_list 148,
address 156, size 164, hdr_size 172, start 180, stop 188
(`tools/image/kcgen.py:89-103`), pinned in `tools/tests/test_kcgen.py`.
The staged kext binaries agree: their original `_kmod_info` bytes
hold start@180/stop@188 (`out/arm64-A6d/kmod-orig-check.log`).
This path was latent in A6c: every kext failed dependency
resolution before `loadExecutable`/`setVMAttributes`.

Round-2 kernelcache re-emitted under `coord/buildlock` against the
unchanged kernel a1e77a88...: sha256
2e05d2162091b6b7a4589a5a55eaa3f77939f66b1d8a7501e7f1a934eeac0995
(14499840 B; all 13 `address@156 == load_addr`,
`out/arm64-A6d/stage-pack4.log`; `mkimage --verify` OK). The broken
bf2164... `kernelcache.bulktest-aside` was removed in the same locked
run — do not restore it (a byte copy remains at
`out/arm64-A6d/kernelcache-recheck2`).
Request filed at `fleet/test-requests/A6d.md`: hash guard (kernel
a1e77a88..., kernelcache 2e05d216...; re-emit under buildlock with
`out/arm64-A6d/stage-run2.sh` if the kernel moved), then
`tools/tests/A64-ladder.sh`; R6 evidence = no
`library kext ... not found`, no setVMAttributes panic, and
corecrypto/pthread load evidence.

## R6 boot round 2 (cycle150b): __PLK_TEXT_EXEC clobbered non-executable

BULKTEST round 2 (`fleet/test-results/A6d.md`): pack(4) data abort
gone, no `library kext ... not found`, but instruction-fetch abort
pc `0xfffffff00416c36c` (= corecrypto `_start`, kmod start@180), lr
`OSKext::start+0x298`, esr `0x8600000f` (permission fault on fetch).

Root cause (host-verified): `arm_vm_prot_init`
(`osfmk/arm64/arm_vm_init.c:1110`) maps `__PLK_TEXT_EXEC` ROX, then
the gap fill at :1126-1129 maps RWNX from `segPLKDATACONSTB +
segSizePLKDATACONST` to `segTEXTB`. With kcgen's old VA order
(PRELINK_TEXT > DATA_CONST > TEXT_EXEC) that start address *is* the
PLK_TEXT_EXEC base, so the gap fill overwrites ROX with RWNX over
the whole segment (`out/arm64-A6d/kc-segs-new.log`:
TEXT_EXEC `0x...4084000..0x...422c000` inside the clobbered range).
Nothing repairs it before the first kext `start` runs:
`OSKext::setVMAttributes` early-returns for split kexts on arm64
(`VM_MAPPED_KEXTS=0`, OSKext.cpp:127-128,6119-6129),
`setAllVMAttributes` runs only when `vm_kernel_slide > 0`
(libsa/bootstrap.cpp:482; slide is 0 here), and
`arm_vm_prot_finalize`'s tightens run after PE_init_iokit
(startup.c:582 vs :649).

## Round-3 kcgen fix + A1e build5 kernel fix

kcgen (`tools/image/kcgen.py`, this lane):

- `build_coalesced` VA order is now PRELINK_TEXT, PLK_TEXT_EXEC,
  PLK_DATA_CONST (`:1086-1092`): DATA_CONST last, so the kernel gap
  fill starts after TEXT_EXEC under both the current kernel and
  A1e's fixed gap code. Segment VAs are looked up by name
  everywhere in the kernel (bootstrap.cpp:337-338,
  arm_vm_init.c:1646-1668), so the permuted layout is safe.
- `emit_kernelcache` patches `__PLK_TEXT_EXEC` maxprot/initprot to
  5/5 (r-x; kext `__TEXT_EXEC` segments are 5/5, the kernel
  placeholder inherited rw- from the missing `-segprot`).
- Tests pin both (`tools/tests/test_kcgen.py`: VA order in
  `test_coalesced_relocs`, prots in `test_emit_kernelcache`);
  6/6 OK (`out/arm64-A6d/kcgen-test-plkorder.log`).

A1e build5 (their lane, `fleet/progress/A1e.md` 13:25): gap fill
starts at max(DATA_CONST end, TEXT_EXEC end) in arm_vm_init.c, plus
`-segprot __PLK_TEXT_EXEC r-x,r-x` in MakeInc.def. The two fixes
are compatible in either combination.

Round-3 kernelcache re-emitted under `coord/buildlock` against
build5 kernel sha256
18368be75022ef24941f8c873fc05b8027a71bad9b592bf7852bf710d789b2cd
(hash verified identical before/after emit): sha256
4833ebc2a0b18e54f8b5203b082f6ab4abbcd87f9e87f91c092069d7b12bb724
(14499840 B; PRELINK_TEXT `0x...4004000`+0x40000, PLK_TEXT_EXEC
`0x...4044000`+0x1a8000 maxprot/initprot 5/5, PLK_DATA_CONST
`0x...41ec000`+0x40000; all 13 start@180 inside PLK_TEXT_EXEC,
all address@156 == load addr; `out/arm64-A6d/stage-plkorder.log`
ALL_OK; `mkimage --verify` OK, MKIMAGE_RC=0). The broken-order
13b23efd aside was saved to
`out/arm64-A6d/kernelcache-13b23e-broken-order` and removed from
the sysroot — do not restore it. Request filed at
`fleet/test-requests/A6d.md` round 3 (hash guard kernel
18368be7... / kernelcache 4833ebc2...; re-emit with
`out/arm64-A6d/stage-run3.sh` under buildlock if the kernel moved).

## Private-KPI copyright gate: cannot block this kernel (host-verified)

`OSKext.cpp:7762-7798` requires a valid `Copyright © <years> Apple
Inc. All rights reserved.` string (kxld_copyright.c) for kexts
declaring `com.apple.kpi.private`, unless `__RAVYNOS__` is defined
(:7771). Several staged kexts would fail that string check on a
stock kernel (corecrypto PureDarwin 2017, IOHIDFamily
`$(IOHIDFAMILY_COPYRIGHT)` unexpanded, IOGOPFramebuffer, IOUSBFamily).
In the current arm64 kernel it cannot fire, verified by binary
inspection of sha a1e77a88...:

- `tools/kbuild-arm64.sh:40` builds with the vendored ravyn clang
  (`${TC}/usr/bin/clang`), whose `getDarwinDefines` defines
  `__RAVYNOS__` (`OSTargets.cpp:28`) — the "Apple Clang 17.0.6"
  string is that toolchain's branding.
- A BL scan of `__TEXT_EXEC` finds **zero** call sites to
  `_kxld_validate_copyright_string` in the kernel (control check:
  `_kxld_create_context`/`_kxld_link_file` each have exactly 1) —
  the `#ifdef __RAVYNOS__` branch was taken and the calls eliminated.
- Belt-and-braces: the linked validator is the 8-byte TRUE stub
  (`mov w0,#1; ret`, kxld_stubs.c:74-78, `!CONFIG_KXLD`); the real
  kxld_copyright.c tokens are absent from the arm64 kernel (present
  in x86_64). Even without `__RAVYNOS__`, all 9 private-KPI
  dependents carry at least one of the two copyright keys, so the
  stub would pass them.

No action needed from any lane for this gate on arm64.

## R6 boot round 3 (cycle151a/b): silent to plain pthread panic

BULKTEST round 3 (`fleet/test-results/A6d.md`): VA-order/prot fix +
A1e build5 gap fix eliminated the fetch abort (R1-R5 PASS), but both
kc boots are stream-identical to the plain control: no `Kext ...`
lines, pthread table still NULL at bsd_init. The kernel enumerates
and starts prelinked kexts (round 2 already proved the call into
corecrypto `_start`), so the starts were being called and failing
silently.

## Round-4 root cause: baked PC-relative references

Host-verified (`out/arm64-A6d/allkext-relocs.log`,
`pthread-probe2.log`, `pcscan.log`): all 13 staged kext binaries
carry **only UNSIGNED relocs** (ext+loc; zero PAGE21/BRANCH26/
ADDEND, no section relocs). ld resolved every intra-kext
PC-relative reference at the original base-0 layout, so cross-segment
ADRP immediates in the kc still encoded the original distances
(e.g. pthread `_pthread_start`+0x14 `adrp x0,-2pages` to
`__TEXT,__cstring` at 0x518; in the coalesced kc the same bytes
pointed 0x1a0000 bytes away from the target). `apply_relocs` only
fixes reloc-listed insns, so the round-2/3 kernelcasts were
unstartable despite strict symbol resolution: every kext `__start`
computed garbage pointers and returned error without a panic.

## Round-4 kcgen fix

`rewrite_pc_relative` (`tools/image/kcgen.py`, called in the
coalesced build and check paths after `apply_relocs`): in
executable sections, for ADRP/ADR/B/BL/LDR-literal/CBZ/TBZ insns
with no reloc entry whose original target lands in this kext's own
image, rewrite the immediate to the new-layout target; targets that
no longer encode are a loud `KcgenError`, never a silent mislink.
Per-kext counts land in the manifest as `pc_relocs_fixed`.
Scan of the staged set: 8,885 cross-segment ADRPs need rewriting
(->`__TEXT` 3969, ->`__DATA_CONST` 2810, ->`__DATA` 2106); ADR/B/BL/
TBZ are intra-`__TEXT_EXEC` (deltas preserved); no LDR-literal/CBZ
and no out-of-range case exists in the set. Tests 8/8 OK
(`tools/tests/test_kcgen.py`: new `test_pc_relative_rewrite` +
`test_pc_relative_overflow_fails`; log
`out/arm64-A6d/kcgen-test-pcrel.log`).

Round-4 kernelcache re-emitted under `coord/buildlock` against
kernel sha256
18368be75022ef24941f8c873fc05b8027a71bad9b592bf7852bf710d789b2cd
(hash identical before/after): sha256
0bf292c9416c2838228a03e759c8d1a17bd2c8b17beac49faa2decf0fd5214cc
(14499840 B, 13 kexts + 7 library kexts, 0 unresolved,
`pc_relocs_fixed` total 9060; `out/arm64-A6d/stage-pcrel3.log`
ALL_OK incl. pthread `_pthread_start` ADRP target ==
`load_addr+0x518`; `mkimage --verify` OK, MKIMAGE_RC=0). Aligned-word
diff vs the round-3 kc (4833ebc2, saved at
`out/arm64-A6d/kernelcache-4833ebc2-r3-silent-aside`): exactly 9060
changed words, all ADRP/ADR patterns in `__PLK_TEXT_EXEC`, nothing
else. Independent validator (`out/arm64-A6d/validate-pcrel2.log`):
all 9137 uncovered ADRPs + 175 ADRs + 65383 B/BL + 19911 TBZ in the
staged kc decode to their translated targets, 0 mismatches.
Request filed at `fleet/test-requests/A6d.md` round 4 (hash guard
kernel 18368be7... / kernelcache 0bf292c9...; re-emit with
`out/arm64-A6d/stage-run4.sh` under buildlock if the kernel moved).

Note for A1e (no kcgen change needed): the staged pthread/corecrypto
plists carry `AppleKernelExternalComponent=true` and no
`OSKernelResource`, so `isKernelComponent`/`OSKext::start` early
return does not apply to them; `loadKernelExternalComponents`
(bootstrap.cpp:837) loads `com.apple.kec.*` normally.

## R6 boot round 4 (cycle152a/d): starts execute; Rd-zeroing bug in rewrite

BULKTEST round 4 (`fleet/test-results/A6d.md`): deterministic
(n=2) data abort inside corecrypto `__start`+0x1c (`ldr x8,[x8]`),
far=0x843a, x8=0x843a, x0=0xfffffff007adc000. The PC-relative
rewrite works (starts now execute), but the rewritten ADRP at
`__start`+0x14 read `0x9001cd80` — Rd=x0 instead of x8: kc bytes
show the page went to x0 (panic x0), x8 kept its entry garbage
(0x843a), and the load faulted through it. Root cause: the ADRP
packing mask `0x9F000000` in `rewrite_pc_relative` cleared Rd
(bits 4-0); the same latent bug existed in `apply_relocs`' PAGE21
branch (unreachable in the staged set, which has no PAGE21 relocs;
the synthetic fixture used Rd=x0, so tests missed it). The round-4
validator compared immediates only, not Rd.

## Round-5 fix

Masks are now `0x9F00001F` in both `rewrite_pc_relative` (ADRP and
ADR) and `apply_relocs` PAGE21 (`tools/image/kcgen.py`). Fixtures now
use Rd≠0 (reloc-covered ADRP x8; baked cross-segment ADRP x9) with
Rd-preservation asserts; tests 8/8 OK
(`out/arm64-A6d/kcgen-test-pcrel2.log`). Side effect of the correct
mask: `pc_relocs_fixed` is now 8885 (the round-4 count 9060 included
175 intra-segment ADRs "changed" only by Rd clearing).

Round-5 kernelcache re-emitted under `coord/buildlock` against
kernel sha256 18368be7... (hash identical before/after): sha256
b047487e760265bc9627a05e14dd1162a9738d7857e6ea2b2d0ef6b8baf552f8
(14499840 B; `out/arm64-A6d/stage-pcrel-rd.log` ALL_OK incl.
corecrypto `__start` adrp `0x9001cd88` Rd=8 -> DATA chunk page;
`mkimage --verify` OK). Independent Rd audit
(`out/arm64-A6d/validate-rd.log`): all 9312 ADRP/ADR insns in the
staged kc keep orig Rd/opcode, 0 mismatches. The Rd-bug kc
(0bf292c9) is saved at `out/arm64-A6d/kernelcache-0bf292c9-r4-rdbug-aside`
— do not restore. Request filed at `fleet/test-requests/A6d.md`
round 5 (hash guard kernel 18368be7... / kernelcache b047487e...;
re-emit with `out/arm64-A6d/stage-run5.sh`).

## R6 boot round 5 (cycle153a/c): R6 PASS first time; next panic is a kernel-stub BRK

BULKTEST round 5 (`fleet/test-results/A6d.md`, cycle153a/c, n=2
deterministic, hash guard True/True): R1-R5 PASS, **R6 PASS**
(`corecrypto loaded`, `Starting pthread kext`, prng ctx/funcs
registered; bsd_init sails past psem_lock_init to dlil_init). New
stop: `Break instruction exception ... Panic (by design)` at
pc 0xfffffff0040750b8, lr ...750a8, x0=...7507c, x2=...400c000,
while dlil_init waits for dlil threads.

Symbolication (host, this lane): pc is in IOPCIFamily's
__PLK_TEXT_EXEC chunk (chunk base 0x4068000, manifest order), orig
VA 0xf0b8 = `brk #1` in `__GLOBAL__sub_I_IOPCIBridge.cpp`
(orig 0xf08c; x0=&dtor fn 0xf07c, lr=return from `bl
___cxa_atexit` at 0xf0a4). The call checks w0==0 (`subs/cset/tbnz`)
and traps otherwise. All 13 staged kexts link a local
`t ___cxa_atexit` (e.g. IOPCIFamily 0x24568, pthread 0xca78,
corecrypto 0xa404 — verified ret-only `d65f03c0`) from the ravyn
stub at `Kernel/xnu/libkern/kmod/c_start.c:78-82`
(`void __cxa_atexit(void) { return; }`): it returns with
x0=dtor pointer, so the check always traps. The kc bytes are
faithful to the original binaries (same stub in orig; x2 dso_null
retarget is irrelevant — the stub ignores its arguments), so this
is not a kcgen defect. Fix (kernel/libkern owner, A1e): make the
stub ABI-correct, `int __cxa_atexit(void (*)(void *), void *, void *)
{ return 0; }`, rebuild kernel+kexts, re-emit kc with
`out/arm64-A6d/stage-run5.sh` (hash-guarded) and re-boot. First
boot to reach PCI probing, hence first exposure (round 4 died at
corecrypto start before IOPCI constructors ran late).
