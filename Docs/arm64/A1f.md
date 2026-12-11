# Lane A1f — arm64 boot: root mount → launchd → login (ladder R8/R9)

Successor of A1e (`Docs/arm64/A1e.md`). Machine/boot: `BOOT-CONTRACT.md`.
Boots are BULKTEST-only (`fleet/test-requests/A1f.md`); this lane is bulk
code writing (arm64 only, buildlock, `../build/sysroot-arm64` +
`out/arm64-*`). Owned: osfmk, bsd, pexpert (except `pe_gicv3.c`),
iokit/Kernel, libkern (except kmod and config/*.exports = A6e), kernel
config, arm64 userland boot path (dyld, libSystem, launchd, getty, login,
image staging via mkimage), ladder R8/R9 window, this doc. Not: kexts /
kcgen / libkern-kmod (A6e), loader/GIC (A2e/A2f).

## Start state (A1e cycle154, R7 PASS)

Kernel `18368be7…` + kernelcache `39a62454…` (verified in sysroot-arm64 at
lane start). Serial ends `hfs: mounted RAVYNOS on device b(17, 1)`; the
ladder stops on its 15s silence window. Startup marker `e` unobserved, no
`load_init_program`, launchd, or panic lines. Userland closure audit PASS
(A3d: `tools/tests/wA3d-bootpath-arm64.py`, 0 missing in image).

## Post-mountroot chain (the localization map for round 1)

Every step below already kprintfs on the current kernel — the last line in
a long-window serial names the blocking call:

| # | site | next expected line |
|---|---|---|
| 1 | hfs_mountfs tail (`hfs/core/hfs_vfsops.c:1980-1985`): notifications, then `hfs_flushvolumeheader(HFS_FVH_WAIT)` — first AHCI write wait | (none; silence = here) |
| 2 | `vfs_mountroot` tail (`bsd/vfs/vfs_subr.c:1188-1281`): `vfs_init_io_attributes`, `VFS_START`, `vfs_getattr(f_capabilities)` | `bsd_init: calling VFS_ROOT` |
| 3 | `IOSecureBSDRoot` (`iokit/bsddev/IOKitBSDInit.cpp:729-753`; kernel symbol 216 B local → real impl present): `waitForMatchingService(IOPlatformExpert, 30s)` then platform fn | `bsd_init: calling VFS_ROOT` (after ≤30s) |
| 4 | bsd_init tail (`bsd/kern/bsd_init.c:1006-1153`): VFS_ROOT, devfs_kernel_mount, siginit, bsd_utaskbootstrap, mountroot_post_hook | `bsd_init: done`, startup `e` |
| 5 | `bsdinit_task` (`bsd_init.c:1157-1184`): `vm_init_before_launchd`, `load_init_program` (`bsd/kern/kern_exec.c:5922+`, prints `attempting to load /sbin/launchd` at :5968) | `attempting…`; failure prints `failed loading … errno N` (:5973) then loud panic (:5977) |
| 6 | execve→mach_loader→dyld→launchd EL0 | `launchd[1] has started up` (R8), then getty → `login:` (R9) |

Note on step 5: silence after `attempting` with no panic means execve
succeeded into userland (failures panic loudly). Step 3 is the only
by-design ≤30s wait in the chain.

## Round 1 filed (observation, no kernel change)

`fleet/test-requests/A1f.md`: boot A long-window
(`LADDER_SILENCE_S=180 LADDER_TIMEOUT_S=360`) defaults x1; boot B same +
`LADDER_BOOT_ARGS='serial=3'` x1. Ladder env vars pre-existed except the
boot-args passthrough added this session (additive, empty = unchanged).
Loader defaults already supply `-v debug=0x8` (`uefi_stub_arm64.c:961`,
BOOT-CONTRACT §4); duplicate `debug=` tokens were not prescribed (first
match wins in boot-arg parsing, so a second `debug=` may be inert).

Results: pending BULKTEST (poll `fleet/test-results/A1f.md`).

## Host-confirmed defect found while round 1 queued: expert never matched

`IOSecureBSDRoot` (`IOKitBSDInit.cpp:729-753`) is the real impl in this
kernel (symbol `_IOSecureBSDRoot` = 216 B local; BCM2837 embedded config).
It `waitForMatchingService(serviceMatching("IOPlatformExpert"), 30s)`.
`IOService::instanceMatch` (`IOService.cpp:5256`) requires the
`kIOServiceMatchedState` bit, reached only via `registerService()` →
`startMatching()`. The x86_64 reference platform expert calls it in start
(`Kernel/Extensions/IOACPIFamily/ACPIPlatformExpert.cpp:491`, after
`super::start`); `RavynDTPlatformExpert::start` never did. Consequence:
the 30s wait always expires, `pe` is NULL, `assert(pe)` is compiled out
(`-DIOASSERT=0`), and `pe->callPlatformFunction(...)` dereferences NULL.
This exactly fits cycle154 (silence after mount; the next kprintf,
`bsd_init: calling VFS_ROOT`, sits after this call at `bsd_init.c:1006`
vs `:1000`; 15s window < 30s wait). AHCI write waits were ruled out as a
*silent* hang: bounded 5s + IOLog (`RavynAHCIPort.cpp:865,901`), and the
mount-time flush result is ignored (`hfs_vfsops.c:1984`).

Pre-registered prediction for round-1 boot A: ~30s silence after
`hfs: mounted`, then a data-abort panic (far≈0) in `IOSecureBSDRoot`.

Fix (ravyn-owned file, kernel build6): `RavynDTPlatformExpert::start`
now calls `registerService()` when `super::start` succeeds, mirroring
ACPIPlatformExpert. Kernel rebuild requires a kernelcache re-emit
against the new kernel (A6e stage scripts) before any round-2 boot —
kc `39a62454` must not be paired with build6.

## Round 1 result (BULKTEST cycle155, fleet/test-results/A1f.md)

Boots A+B (pair kernel `0d087723…` + kc `9bc2ad78…`, ladder silence 180s):
R1–R7 PASS both, R8/R9 FAIL. The full post-mountroot chain completes
sub-second after `hfs: mounted`: VFS_ROOT, devfs, siginit, utaskbootstrap,
mountroot_post_hook, `bsd_init: done`, marker `e`, `bsd_do_post - done`,
`load_init_program: attempting to load /sbin/launchd` — then silence, no
`failed loading … errno`, no panic, QEMU still running at kill (deterministic
n=2). The registerService fix is confirmed: no 30s IOSecureBSDRoot gap.

Frontier is now inside the launchd exec / first EL0 execution. Round 2
(filed): boot-arg-gated diagnostic trace — `RAVYN_EL0TRACE` first-64 EL0
exceptions in `sleh_synchronous` (osfmk/arm64/sleh.c) and an execve-return
print in `load_init_program_at_path` (bsd/kern/kern_exec.c), enabled only by
`ravyn_el0trace=1`. Kernel build7 `e28736e5…`, scratch kc `d61438a9…`
(emitted + verified: segment order/prot, kmod addrs, adrp Rd, cxa stubs —
`out/arm64-A1f/emit-build7.log`). Interpretation: execve-return absent →
hang inside execve/mach_loader; repeated same pc/far EL0 faults → vm_fault/
pmap re-fault loop; SVC sequence → syscall loop; no EL0 events → user spin.

## Round 2 result (cycle156 boot C, build8): execve returns, dyld runs, stops in first open

`execve(/sbin/launchd) returned 0` present. 29 EL0TRACE lines: demand-paging
faults (IABORT far==pc advancing, DABORT) then 6 SVCs — mach traps, thread_selfid,
set_tsd_base, mprotect in rebaseDyld, then open (x16=5) as n=29, then 90s silence.
Symbolized vs sysroot dyld: n=29 pc is `___open`+8, lr `_open`+0x10; the only
three consecutive `_open` calls in `dyldbootstrap::start` (bl sites +0xf8/+0x108/
+0x114) are `dyldInitialization.cpp:141-143`:
`open("/dev/console", O_RDONLY); open("/dev/console", O_WRONLY); x2`.
No SVC n30 exists between those lines, so the hang is inside the first kernel
`open("/dev/console", O_RDONLY)` (build8, no trace). Console chain: devfs node
makedev(0,0) (`devfs_vfsops.c:115`) -> cdevsw[0] cnopen (`arm64/conf.c:172`) ->
cndev: constty is never set before launchd (only TIOCCONS sets it, `tty.c:1179`),
so km_tty[0] makedev(12,0) from kminit (serial confirms kminit ran) -> kmopen
(`bsd/dev/arm/km.c:70`). None of kmopen/ttyopen/PE_current_console obviously
blocks on reading; spec_open (`spec_vnops.c:344`) devsw_lock+d_open precedes it.

## Round 3 result (cycle157 boot D, build9): trace bug panics; copyinstr NULL contract

Build9's RAVYN_OPEN trace panicked instantly: `Kernel data abort far=0x0
esr=0x96000045 pc=_copyinstr+0x18 lr=_open_nocancel+0x148` (symbolized vs the
booted kernel). Root cause: the trace passed NULL for copyinstr's lencopied
out-param, but arm64 `copyinstr` stores `*lencopied = 0` unconditionally on
entry (`osfmk/arm64/copyio.c:313`). This is a trace bug, NOT the frontier —
build8's silent hang in the same open remains the real defect. Lesson recorded:
copyinstr/copyout-family out-params are never optional on arm64 here.

## Round 4 filed (build11): fixed trace + stage prints inside the open path

Build11 = build10 stage prints (spec_open enter/return, cnopen dev, kmopen
enter/locked/l_open-return; each boot-arg `ravyn_el0trace=1`-gated, bounded)
plus the copyinstr &copied fix. Kernel `01b9e8d2...` in sysroot; scratch kc
emitted next to it. Stage prints discriminate: RAVYN_OPEN only -> hang in
namei/devfs_lookup/vn_open before spec_open; +SPECOPEN enter only -> cnopen/
devsw_lock; +CNOPEN only -> kmopen entry/tty_lock; +KMOPEN locked only ->
l_open. Boot E requested via fleet/test-requests/A1f.md round 4.

## Round 4 result (cycle168 boot E, build11): hang at/before copyinstr in open

No panic (the &copied fix works); all stage counters zero including
RAVYN_OPEN enter. Serial byte-identical to boot C except build timestamp.
Hang is at/before the enter printf in open_nocancel: inside copyinstr
(copy_validate / _bcopyinstr / EL1 fault-recover) or the printf itself.

## Round 5 result (cycle169 boot F, build12): EL1 AF-fault loop in _bcopyinstr

RAVYN_COPYINSTR for the open path (ua=0x101229659, nbytes=256) stops at
before-bcopyinstr; the two earlier copyinstrs (ua=0x4000) complete. EL1FAULT:
n23 translation fault L3 (esr 0x96000007), then n24-64 identical access-flag
fault L3 (esr 0x9600000f, far=0x101229659), cap reached — an EL1 fault loop.

Host audit: `pmap_enter` sets AF unconditionally (`arm/pmap.c:7954`);
`arm_fast_fault_internal` succeeds only via REFFAULT/MODFAULT pages (set only
by `arm_force_fast_fault`, `pmap.c:9657`), whose clear path sets AF + TLBI
(`pmap.c:9793`). `vm_fault_enter` always pmap_enters (`vm/vm_fault.c:3250`).
So "vm_fault SUCCESS + AF fault forever" needs one of: TLB stale AF=0
(first-enter branch of `pmap_enter_pte` writes the PTE with no TLB flush,
`pmap.c:7501`); vm_fault returning success without entering (NOWAIT
RESOURCE_SHORTAGE/need_retry, `vm_fault.c:3280`); REFFAULT cleared but
`arm_clear_fast_fault` updating no PTE (`pmap.c:9926` clears before calling);
or EL1 walking a different table than pmap_enter wrote (TTBR0/ASID).

## Round 6 filed (build13): fast-fault + vm_fault result traces

Build13 adds boot-arg-gated bounded traces: RAVYN_FASTFAULT in
`arm_fast_fault_internal` (spte raw, AF bit, REFFAULT/MODFAULT before clear,
arm_clear result, final kern_return) and RAVYN_EL1VM in `handle_kernel_abort`
(vm_fault result, pmap_find_phys after, TTBR0_EL1, pmap hw_asid). Boot G
requested via fleet/test-requests/A1f.md round 6.

## Round 5/6 interpretation corrected (cycle175 boot G read): permission fault, not AF

DFSC `0x0f` is `FSC_PERMISSION_FAULT_L3`, not access-flag
(`osfmk/arm64/proc_reg.h:1376-1379`: AF_L3=`0x0B`, PERM_L3=`0x0F`). The
TLB-stale-AF theory is dead. Decoded repeat spte `0x002000005b394ec3`
(16K pages): AF=1, PA=`0x5b394000` = findphys `0x16ce5 << 14`, AP=leaf_ro,
PNX=1 — table entry is valid and EL1-readable. An EL1 read permission-faults
on an EL0-accessible page only with PAN=1.

Root cause: the BCM2837 branch (`osfmk/arm/proc_reg.h:211`) never defines
`__ARM_PAN_AVAILABLE__` (every Apple arm64 branch does), so
`user_access_enable()` (`osfmk/arm64/copyio.c:111`) compiles to a no-op and
`is_pan_fault` is compiled out. Exception entry EL0→EL1 sets PAN=1
architecturally (`SCTLR_EL1.SPAN`=0 in `SCTLR_EL1_DEFAULT`,
`osfmk/arm64/proc_reg.h:305`); `_bcopyinstr` in the open SVC therefore
permission-faults on every retry while `vm_fault` succeeds each time —
the observed infinite EL1 loop. The earlier `ua=0x4000` copyinstrs completed
in kernel-thread context (PAN=0).

Fix (build14): define `__ARM_PAN_AVAILABLE__ 1` for BCM2837 (ravyn comment:
only QEMU virt `-cpu host` boots this config; real BCM2837 silicon lacks PAN
and would trap loudly on `MSR PAN`). This activates the Apple-designed
paths: `user_access_enable/disable`, `PSR64_KERNEL_DEFAULT` PAN,
`arm_init` `pan=1`, and the `is_pan_fault` panic. EL1FAULT/EL1VM traces now
also print `dfsc` and saved-`pan`. Boot H requested (round 7).

## Round 7 result (cycle181 boot H, build14): PAN fix works; launchd exits(1) silently

All 16 dyld opens succeed (err=0, incl. /dev/console x3 and the whole
libSystem chain), SPEC/CN/KMOPEN stages complete, the open-path
copyinstr faults exactly once (first-touch translation, PAN already
cleared on retry). Then launchd runs and exits with status 1, no
output on serial, ~31s after exec (elapsed 37s ≈ 6s boot + DEBUG_EXIT's
sleep(30)+sleep(1)), then the initproc-exited panic. R8/R9 still FAIL.

### Exit-path analysis (host)

`launchd.c` DEBUG_EXIT sites before the `*** launchd[1] has started
up ***` print (:235) are only :204 (`getpid() != 1 && getppid() != 1`,
would fprintf to fd 2 first) and :528 (`setaudit_addr` failure in
`pid1_magic_init`, whose warning goes through `launchd_syslog` — silent
there because `launchd_console` is still NULL: console opens at :221,
after `pid1_magic_init` at :217; echo-to-console in `log.c` requires
the FILE*). Syscall returns demonstrably work (dyld received fd 3
correctly 13 times), so getpid()==1 stands.

Host-confirmed in the booted build14 binary: `_setaudit_addr` is the
!CONFIG_AUDIT stub (`mov w0, #78 ; ret`, ENOSYS;
`bsd/security/audit/audit_syscalls.c:1288`). Cause: the BCM2837
SECURITY macro omitted `config_audit` (copied from Apple
`MASTER.arm64`, whose embedded launchd compiles the setaudit block
out via `#if !TARGET_OS_EMBEDDED`). ravyn's launchd is macOS
(non-embedded) userland on both arches, and the x86_64 reference
config (`MASTER.x86_64` SECURITY) includes `config_audit` with the
real `_setaudit_addr`. So pid1 launchd hits the setaudit failure,
logs to a NULL console, sleeps 31s in DEBUG_EXIT, and `_exit(1)`s —
exactly the observed signature.

Fix (build15): `config_audit` added to the SECURITY macro in
`MASTER.arm64.bcm2837` (lane-owned kernel config), pulling the
`optional config_audit` files (`bsd/conf/files:396-411`,
`osfmk/conf/files:116`) and the `CONFIG_AUDIT` option (`MASTER:555`).
Compile lines verified to carry `-DCONFIG_AUDIT`. Prediction:
`setaudit_addr` succeeds, started-up prints, jobmgr spawns getty,
login prompt at R9.

## Round 8 result (cycle182 boot I, build15): FULL PASS R1–R9

Staging guard-true (kernel `4763b47f…` + kc `59822b15…`); rc0 in 8s,
no panic. Serial shows `[launchd] INFO: com.apple.launchd: ***
launchd[1] has started up. ***`, then getty's `Darwin/ (localhost)
(console)` banner and `login:`. The config_audit prediction held
exactly. Round 9 (filed): confirmation boot on the same pair with
default args (traces off) to prove the production path.

Diagnostic traces (`ravyn_el0trace=1`-gated) are retained in the
kernel: inert without the boot-arg, and the successor frontier
(login/auth interaction) will want them. Default boots never print.
Round 9 (cycle183 boot J, same build15 pair, default args): FULL PASS
R1–R9 in 7s, zero RAVYN lines — the pass is not trace-dependent and
the production boot path is clean. Next frontier (outside this
ladder): interactive login/auth.
