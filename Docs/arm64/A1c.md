# Lane A1c — arm64 XNU early boot on QEMU virt (successor of A1b)

## Goal / status

Drive the instrumented `RELEASE^ARM64^BCM2837` kernel through early boot on
QEMU virt (`-M virt,gic-version=3,highmem=on -accel hvf -cpu host -m 2G`,
EDK2), rung by rung. Boots are BULKTEST-only (`fleet/test-requests/A1c.md`);
this lane reads each real boot result and fixes the first failing stage.

Status at write time (2026-12-10 ~19:56, continuation): four kernel-side
fixes landed (Fix1–Fix4), plain kernel rebuilt twice (build1/build2,
EXIT=0). Real BULKTEST boots read: cycle12 (zero bytes, pre-fix),
cycle15 (plain build1 kernel: digits `1``2` only — traces flag-suppressed,
pre-Fix4), cycle17 (kernelcache payload: digits `1``2`, see shadowing
below), cycle18 (plain build2 kernel: digits `12345`, hang at the BCM2837
core-timer store — Fix5 below, rebuild build3 running). No guest pass
claimed; Darwin banner not yet reached.

## Resolved question from A1c session 1: XNU_MONITOR in this build

`XNU_MONITOR` is **0** in the BCM2837 build: `BCM2837.h:12` defines
`NO_MONITOR`, no build flag defines `XNU_MONITOR`, and disassembly of the
built kernel's `_arm_vm_init` contains no call to `PE_slide_devicetree`
(host-verified: `grep -c PE_slide` = 0 on the pre-fix binary; symbol exists
dead at `pe_init.c:342`). This matters because the DT slide exists only in
the XNU_MONITOR branch — see Fix 1.

## Audit: loader (`uefi_stub_arm64.c`, read fully) vs kernel consumers

### boot_args — MATCH

Loader struct (`uefi_stub_arm64.c:427-446`, with `_Static_assert`s on every
offset) is field-identical to kernel `pexpert/arm64/boot.h:57-71` and to the
contract table: Revision=1, Version=2, virtBase=`__TEXT` vmaddr
(0xfffffff007004000 in the built kernel, `otool -l` verified), physBase =
loader load phys (≥0x50000000 per `KERNEL_MIN_PHYS:452`, 2 MiB aligned,
first fitting conventional region `find_load_base:641-670`), memSize =
ram_end − physBase, topOfKernelData = window end (DT 64 KiB at window+0,
boot_args at window+0x10000, window 128 KiB `BD_WINDOW_SIZE:448`),
deviceTreeP/Length, CommandLine `-v debug=0x8` + ESP `\boot-args`,
bootFlags=0, memSizeActual = ram_end − 0x40000000, Video/machineType zero.
Kernel-side offsets come from genassym (`BA_*`, `genassym.c:252-256`), so
they cannot drift from the struct. `start.s` reads virtBase/physBase/
memSize/topOfKernelData/bootFlags at `:662-666` — all published.

One asymmetry, informational only: `memSizeActual` hardcodes RAM base
0x40000000 (`uefi_stub_arm64.c:947`) — correct on virt `-m 2G`; sole kernel
consumer is `ml_get_booter_memory_size` (`machine_routines_common.c:669`),
not on the early path. Proposal to A2d (optional): derive from EFI map sum
of conventional+loader memory instead of the constant.

### Memory placement / KVA arithmetic — MATCH (with one tight fit)

* Loader window sits directly above the Mach-O span; `topOfKernelData` is
  page-aligned free RAM. Kernel writes bootstrap tables at
  `[topOfKernelData, +BOOTSTRAP_TABLE_SIZE)` (`start.s:716-725`,
  `ARM_PGBYTES*8` = 32 KiB at 4 KiB granule, `pmap.h:141`) and treats
  `topOfKernelData+BOOTSTRAP_TABLE_SIZE` as `avail_start`
  (`arm_vm_init.c:1567`). Loader allocation covers span+window+64 KiB boot
  stack; table pages past the 64 KiB stack allowance land in still-free
  conventional RAM — benign.
* Table budget is exact for this placement: memSize ≈ 0x70000000 (physBase
  0x50000000 → ram_end 0xC0000000) → 896 L2 entries → 3 L2 tables per map
  (first partial from VA offset) × 2 maps + 2 L1 = 8 pages =
  `BOOTSTRAP_TABLE_SIZE`. DEVELOPMENT builds assert this (`arm_vm_init.c:
  1551-1561`, worst-case slide math may trip it; RELEASE has no check).
* `x18 = _mh_execute_header_pc − physBase` (`start.s:753`) = 0 under this
  loader (header at __TEXT fileoff 0 loaded at physBase), so
  virtBase/physBase/memSize pass through unadjusted.
* physmap: `physmap_base = phystokv(topOfKernelData) + BOOTSTRAP_TABLE_SIZE
  + slide(≤1 GiB)` (`arm_vm_init.c:1520-1526`); `dynamic_memory_begin`
  ≈ virtBase + span/window + memSize + slide ≪ `VM_MAX_KERNEL_ADDRESS`
  (0xfffffffbffffffff, `vm_param.h:183`); the `(VM_MAX−VM_MIN)/4` ≈ 30 GiB
  panic bound is not approached at memSize ≤ 1.75 GiB.
* Page size: memSize > 1 GiB selects 16 KiB software pages
  (`arm_init.c:319-324`, `PAGE_MAX_SHIFT`=14 `vm_param.h:94`) while the
  BCM2837 build assumes 4 KiB hardware granule (no `__ARM_16K_PG__`,
  `proc_reg.h:211-219`; TCR TG=4K `proc_reg.h:480,514`). pmap explicitly
  supports PAGE_SIZE > ARM_PGBYTES (`pmap.c:1086-1087,2368`), and 4 KiB
  granule guests demonstrably run under HVF here (EDK2 firmware itself).
  Digit `7` (MMU on, `start.s:1047`) at first boot confirms; a hang
  between `6` and `7` would indict granule/PAC paths (HAS_APPLE_PAC is
  not defined for BCM2837 — no APCTL_EL1 writes in built config).

### Device tree vs consumers — MATCH except Fix 1/2/3

Loader DT (`build_device_tree:739-815`): root `name=""`,
`compatible="qemu-virt"`; `chosen`{boot-args, random-seed[64],
memory-map(name only)}; `cpus/cpu@N`×n{name="cpu", state, reg=u64 MPIDR,
timebase-frequency=u64 CNTFRQ, clock-frequency=u64}; `arm-io`{name,
device_type="qemu-virt-io", ranges={0,0} pairs-of-u64, compatible="arm-io"}
with children `uart0`{compatible="arm,pl011", reg={0x09000000,0x1000},
interrupts=33(u32), boot-console=""}, `interrupt-controller`
{interrupt-controller="master", compatible="arm,gic-v3",
reg={0x08000000,0x10000,0x08010000,redist_size}}, `timer`
{device_type="timer", compatible="arm,armv8-timer", interrupts={30,27,
26,29}}; plus A2d's `psci`{compatible="arm,psci-0.2", method="hvc"}.

Kernel consumers, all satisfied by the above: `pe_identify_machine`
(`/cpus` cpu `state`/`timebase-frequency` size-8 read `:124-141`;
arm-io `device_type`+`ranges` cells `uintptr_t` `:251-256` → soc base 0 →
`qemu-virt-io` bypass `:59-65`), `ml_parse_cpu_topology` (`/cpus` children
`state`/`reg`, `machine_routines.c:1088-1119`; boot cpu = first `running`,
matches loader ci==0), `serial_init` (`boot-console` property find
`pe_serial.c:1008` — `DTFindEntry(prop,NULL)` matches any value,
`device_tree.c:207`; PL011 registered on `compatible="arm,pl011"`
`:1058-1061`; PI3_UART gpio/aux absent → skipped), GIC map
(`pe_arm_map_interrupt_controller` soc-0 virt bypass → `pe_gicv3_*`,
`pe_identify_machine.c:641-654`, A2d-owned), timer (DT `timer` node is
informational on virt; CNTP sysregs used, `qemu_virt_funcs`
`:809-811`), `arm_vm_prot_init` (`chosen/memory-map` lookup assert
`:1070-1071`; missing `TrustCache` property handled `:1073-1093`),
`rtclock_early_init` (registers callback only, `rtclock.c:86-88`; freq
from DT via pe_identify_machine). Loader publishes ncpu from a GICR TYPER
scan (`scan_gicr_frames:713-737`, cap 8, fallback 1) — see Fix 3.

### start.s static tables vs virt RAM base 0x40000000 — one trace bug (Fix 4)

`start_first_cpu` maps V=P from the header phys (≥0x50000000), so root
index 0 (covering PL011 VA 0x09000000) is never created. A1b's PL011 block
assumed L1[0] was a table and otherwise cleared `ravyn_pl011_trace_ok` —
with this loader every boot would take that path: digits 1–2 only, all
later traces silently dead (boot itself unaffected). Fix 4 below.

The BCM2837 core-timer store to phys 0x40000040+cpu*4 (`start.s:906-919`)
lands in unused RAM page 0 on virt (RAM base 0x40000000 < physBase) —
benign scribble, bracketed by traces 5/6. Not changed.

## Fixes landed (kernel side, lane-owned files)

**Fix 1 — DT not slid in !XNU_MONITOR builds (first-failure class).**
`arm_vm_physmap_init`'s XNU_MONITOR branch re-bases the DT phys pointer
with `PE_slide_devicetree(...)` (`arm_vm_init.c:1286`); the `!XNU_MONITOR`
branch mapped the DT region at KV (`:1313-1314`) but never slid
`PE_state.deviceTreeHead`. `arm_vm_init` then writes TTBR0=invalid table
(`set_mmu_ttb`, `machine_routines_asm.s:243-251`; call at
`arm_vm_init.c:1746`), after which the first DT users —
`PE_init_kprintf(FALSE)` → `serial_init()` (`pe_kprintf.c:43`, called from
`arm_init.c:490`) and `pe_arm_init_interrupts` (`arm_init.c:537`) —
dereference the phys DT pointer into an invalidated TTBR0.
Fix: `PE_slide_devicetree(phystokv(end_kern) - end_kern)` in the
`!XNU_MONITOR` branch after the DT-region mapping (`arm_vm_init.c` ~1316).
Expected signature if this were the first fault: serial stops after
`[A1b] arm_vm_init` with no `kprintf initialized`.

**Fix 2 — panic-log region is Pi-only MMIO on virt.**
`check_for_panic_log` (`pe_init.c:85-171`) unconditionally maps and
dereferences hardcoded `PLATFORM_PANIC_LOG_PADDR` 0x3c0fc000
(`BCM2837.h:56`) — unimplemented MMIO hole on QEMU virt. Fix: skip when
arm-io `device_type` is `qemu-virt-io` (returns with `gPanicSize` 0,
same semantics as the no-`pram` DT path).

**Fix 3 — `ml_parse_cpu_topology` MAX_CPUS guard.**
Loader may publish up to 8 cpus; this build's `MAX_CPUS` = `CPU_COUNT` = 4
(`board_config.h:279`, `cpu_data_internal.h:62-67`). The loop asserted
`cpu_id < MAX_CPUS` then wrote `cpu_phys_ids[cpu_id]`
(`machine_routines.c:1103,1119`) — OOB write in RELEASE (asserts off).
Fix: break before indexing past `MAX_CPUS`. (Boot cpu is always ci==0, so
early break cannot lose it.) Loader-side proposal to A2d: cap published
ncpu at 4 for the BCM2837 kernel, or raise kernel `CPU_COUNT` when SMP
lands (A2d PSCI work); kernel guard makes either safe.

**Fix 4 — PL011 early-trace block allocates its L2 page.**
`start.s` BCM2837 block in `start_first_cpu`: when L1[0] is empty,
allocate a zeroed L2 page from the bootstrap free pointer (x2), install
`ARM_TTE_BOOT_TABLE` entry, then the existing 2 MiB device block at entry
72. The page sits at `avail_start` and is reclaimed post-TTBR-switch;
all direct-PL011 traces complete before that switch, so reuse is safe.
This keeps digits 3–8 and the `[A1b]` C traces alive for first-boot
localization. (Remove traces + block once R4 is reliable — A1b note.)

Rebuild: `bmake -f tools/kbuild-safe.mk TARGET_ARCH=arm64 karm64` under
`coord/buildlock` → EXIT=0 (`out/arm64-A1c/build1.log`, build2 for Fix4);
host verification in `tools/tests/A1c-early-boot-audit.sh` (see below):
25 PASS / 1 WARN (kernelcache shadowing, next section) on build2.

## Boot evidence (BULKTEST cycles 15/17/18) + kernelcache shadowing

* cycle15 (plain build1 kernel, fixes1–3): serial ends `12`. The digits
  ARE in `ladder-cycle15/serial.log:61` (no trailing newline); BULKTEST's
  "zero kernel output" note is a misread. Traces 3+ were flag-suppressed
  (pre-Fix4 binary: L1[0] empty → `ravyn_pl011_trace_ok` cleared), so the
  hang point was not localizable from that boot.
* cycle17: payload was the 19:48 sysroot **kernelcache** (14352384 B,
  virtBase 0xfffffff004004000), not the plain kernel — `tools/mkimage.sh:
  771-784` stages kernelcache over `EFI/KERNEL` whenever present.
  Host disasm: that kernelcache has neither Fix1 (no
  `PE_slide_devicetree` call in `_arm_vm_init`) nor Fix4 (old
  `strb wzr` flag-clear present). Serial again `12` then silence.
  **Build2 plain kernel first booted in cycle18**, after BULKTEST moved
  kernelcache aside (ladder inventory `kernelcache present=0`, payload
  10595592 B). Until A6b rebuilds kernelcache from a post-Fix5 kernel,
  BULKTEST must keep it aside or every ladder boots the stale image.
* cycle18 (plain build2 kernel, current A2e loader): serial
  `12345` then 15 s silence (ladder R4 FAIL). Digits prove:
  entry reached (1), boot_args read (2), bootstrap tables + PL011 block
  built (3), common_start + `set_mmu_ttb`/TTBR1/MAIR done (4), and the
  code up to the BCM2837 core-timer store entered (5). First failing
  stage is therefore exactly the store block `start.s:923-931`.

**Fix 5 — skip Pi core-timer store on non-A53 (QEMU virt).** The store
to phys 0x40000040+cpu*4 (BCM2837 ARM_LOCAL timer routing) is Pi-only;
on virt that address is RAM base/firmware territory and the boot never
returns from it (cycle18). Fix: read `MIDR_EL1` part bits [15:4]; only
perform the store when part == 0xD03 (Cortex-A53, Pi 3), else skip to
digit `6`. Real-Pi path unchanged. Rebuild build3
(`out/arm64-A1c/build3.log`) launched under buildlock; expected next
serial: digits `12345678` then `[A1b] …` C traces, localizing the next
stage (arm_init → arm_vm_init → PE_init_kprintf) on first missing marker.

## First TTBR1 access: cycle20b/33 evidence and the KVA probe

Cycle20b (build3, Fix5): all 8 digits, no `[A1b] arm_init`. Digit 8
(`start.s:1497`) prints just before `x0 = boot_args KVA` and `ret` to
`arm_init` KVA (`start.s:1534`) — the first TTBR1 access of the boot.
Everything before, including digit 8's `adrp`-relative flag read, resolves
into the low-half V=P map through TTBR0. `arm_init`'s first statement is
the `[A1b] arm_init` trace (`arm_init.c:259`); from KVA code that trace
reads `ravyn_pl011_trace_ok` through TTBR1 but drives PL011 through TTBR0
(the constant low address 0x09000000 keeps working), so a missing line
means the ret fetch, the prologue stack access or the flag read faulted
(the exception vectors are themselves KVA at this point, so the fault is
silent).

Cycle33 (build4b probe): serial `1234567809` then silence.
* `0` = the boot_args word read through TTBR1 differs from the same word
  read through TTBR0/PA (`0x50aa8000`, loader.log).
* `9` is printed unconditionally after the compare.
* No `A`: the `blr` to `ravyn_kva_roundtrip` (KVA) did not execute.
So the TTBR1 data walk completes but returns wrong data, and the TTBR1
instruction fetch at the very first mapped block (L2 index 56) fails.

Static re-check (no defect found yet): KVA L1 = topOfKernelData+PGBYTES
and that is exactly what TTBR1_EL1 gets (`start.s:778-780,881-887`);
KVA mapping `[virtBase,+memSize) -> [physBase,...)` (`start.s:790-792`);
TCR T1SZ=25 → 39-bit top half covers virtBase, TG1=4K, EPD1=0
(`proc_reg.h:589-607,618-631`); `ARM_TTE_BOOT_BLOCK` has AF and no
PXN/UXN (`proc_reg.h:1130-1133`); SCTLR BT0/BT1 are not set so BTI is not
enforced; x22/x23 are untouched between the mapping and the ret.
Build5 probe (`out/arm64-A1c/build5.log`, kernel mtime 20:55) dumps
x20/x22/x23/x25/TTBR1/L1[448]/L2-table KVA/L2[56]/L2[61] and both
boot_args words as hex, to identify the wrong entry in the next boot.

## Proposals for A2d (loader / contract — not edited by A1c)

1. Cap DT cpu count at the kernel's `MAX_CPUS` (4 for BCM2837 build) or
   publish the `-smp` count the kernel was built for; GICR scan fallback
   already publishes 1. (Fix 3 makes overflow impossible kernel-side.)
2. `memSizeActual`: derive from the EFI map (sum of usable) instead of
   hardcoded `ram_end − 0x40000000` (`uefi_stub_arm64.c:947`); correct on
   virt today, fragile if RAM base ever differs.
3. BOOT-CONTRACT §6: `cpu@N.reg` for secondaries is
   `(boot_mpidr & ~0xff) | ci` — kernel reads only low 32 bits into
   `cpu_phys_ids` (`machine_routines.c:1119`); fine for Aff0–Aff3 on virt
   (HVF boot MPIDR 0x80000000 fits), but PSCI `CPU_ON` targets must use
   the same truncated IDs or full MPIDRs consistently (A2d SMP design).

## Expected first-boot serial sequence (post LC_UNIXTHREAD loader)

Loader `[loader] …` lines + `RAVYNOS-KERNEL-LOAD64`, then kernel digits
`12345678`, `[A1b] arm_init`, `[A1b] cpu_bootstrap done`,
`[A1b] kernel_early_bootstrap done`, `[A1b] arm_vm_init`,
`kprintf initialized`, `[A1b] PE_init_platform(FALSE)` is pre-vm-init
(earlier), then stock `Darwin Kernel Version …` banner (ladder R4) and
GIC/timer lines (R5). First missing marker localizes the fault to the
preceding stage; a spin with digits through `7` but no `8` implicates
common_start tail / GIC-vector setup; silence after `[A1b] arm_vm_init`
without `kprintf initialized` would have been Fix 1's signature (now
fixed — if seen, re-dump `arm_vm_init` disasm for the slide call).

## Host verification

`tools/tests/A1c-early-boot-audit.sh`: checks the three fixes are present
in the built kernel (objdump: `PE_slide_devicetree` called from
`_arm_vm_init`; nm/strings for the panic-log guard is source-level — check
`qemu-virt-io` string in pe_init call path via disasm refs), boot_args
static asserts compiled into the loader, and that the x86_64 sysroot kernel
is untouched. Guest parity itself is BULKTEST-only
(`fleet/test-requests/A1c.md`).

## Cycle45 dump (build5) + subpage-L1 correction (continuation session 5)

Cycle45 (BULKTEST, plain build5 kernel 20:55) serial after `12345678`:
7 hex words then silence: x20=0x50aa8000, x22=0xfffffff007004000,
x23=0x50000000, x25=0x50ab8000, TTBR1_EL1=0x50ab9000, L1[448]=0x0,
then silence at the `ldr x4, [x7, ...]` with x7 = 0 + x22 - x23
(0xffffffefb7004000, unmapped).

**Correction: L1[448] is the wrong slot.** BCM2837 defines
`__ARM64_PMAP_SUBPAGE_L1__ 1` (`osfmk/arm/proc_reg.h:218`), and with the
4K granule that gives `T0SZ_BOOT = T1SZ_BOOT = 26` and an 8-bit L1 index
(VA bits [37:30], `osfmk/arm64/proc_reg.h:589-598,912-919`). virtBase
0xfffffff007004000 has L1 index **192** (0xC0), not 448 (0x1C0); the
hardware walk agrees, since V=P execution and the boot_args KVA data read
both succeed with tables built at the 8-bit indices. So the cycle45
L1[448]=0 is expected and was a probe defect, not a kernel defect.

Build6 probe dumps, in order: x20, x22, x23, x24 (memSize), x25
(topOfKernelData), TTBR1, TCR_EL1, &L1[sw], L1[sw], L1[9-bit], guarded
L2[text], L2[boot_args], PA the KVA read of x0 hits, both boot_args words,
the instruction word at the stub KVA, then '0' on mismatch / '9' always
and 'A'/'B' from the KVA stub. This distinguishes a wrong L2 entry, a
wrong boot_args KVA computation and a fetch-only failure in one boot.

## Build6/7 decode + L3 fixup (continuation session 6, 2026-12-11)

Build6 (cycle57): PA the KVA read hits = 0x50ab0000 vs boot_args PA
x20 = 0x50aac000 — off by exactly virtBase & 0x1fffff (0x4000). Root
cause: XNU's `KVA = PA + virtBase - physBase` is only exact under
block-granular bootstrap tables when virtBase ≡ physBase (mod 2MB).
`start.s` (~796 in the original) states iBoot guarantees the L2
boundary; our loader (A2) chooses a 2MB-aligned physBase (0x50000000)
while `__TEXT` virtBase is 0xfffffff007004000.

Build7 (cycle62) tried executing at block-aligned VAs (align x22/x23
down in start.s): data path proven — PA-hit = 0x50aac000 exact, both
boot_args words 0x20001, '9' only, stub instruction word readable.
Two defects remained: (a) probe bug — `RAVYN_EARLY_HEX64` (via PUTCR,
which clobbers x15) ran between `ldr w4,[x15]` and `blr x15`, so the
branch went to the clobbered PL011 address; (b) the aligned scheme
cannot survive `arm_vm_init`: segment VAs there are raw link vmaddrs
(`getsegdatafromheader`, libkern/kernel_mach_header.c:187),
`gVirtBase = args->virtBase` (arm_vm_init.c:1505), and the new pmap
maps link VA — executing at link−0x4000 makes pre-switch `phystokv`
(alloc_ptpage, arm_vm_init.c:398) and post-switch fetch wrong by
0x4000.

Fix (build8, kernel side, `osfmk/arm64/start.s` BCM2837 block):
alignment reverted (link-VA execution, slide 0, Apple's arithmetic);
after the KVA block mapping is built, if virt/phys block offsets
differ, the first min(16, blocks) L2 entries are replaced with L3
tables (`ARM_PTE_BOOT_PAGE`) mapping VA page i to
PA = physBase − virtOff + i·4K. 32MB covers every pre-TTBR-switch KVA
access (kernel span ≈10.6MB, window, bootstrap tables, avail
ptpages); `arm_vm_init`'s integer pmap takes over at the switch.
`BOOTSTRAP_TABLE_SIZE` raised 8→32 pages under
`ARM64_BOARD_CONFIG_BCM2837` (osfmk/arm/pmap.h:141) for the 16 L3
pages. The fixup self-disables when offsets are congruent. Probe:
stub address stashed in x8 across HEX64; PA-hit calc follows L3.

Proposal to A2d (loader, cleaner long-term): pick physBase congruent
to virtBase modulo 2MB (`find_load_base` in uefi_stub_arm64.c: i.e.
0x50004000 for this kernel instead of 0x50000000). Then the kernel
fixup above is a no-op and the alignment hack can be deleted. Until
then the kernel-side L3 fixup carries the boot.

## Build8 boot (cycle121) + integer-pmap block shift (build9 fix)

Cycle121 (build8, plain kernel, kc aside): every build8 expectation met —
`AB` + `[A1b] arm_init`, `[A1b] PE_init_platform(FALSE)`,
`[A1b] cpu_bootstrap done`, `[A1b] kernel_early_bootstrap done`,
`[A1b] arm_vm_init`, then silence. First missing: `kprintf initialized`.

Root cause (static, VA-verified against the built kernel): the same
virt/phys non-congruence breaks `arm_vm_page_granular_prot`
(`osfmk/arm64/arm_vm_init.c`, ALLOW_BLOCK path). It asserts the PA of
each 2MB-aligned VA block is 2MB-aligned (`:995`); with physBase
0x50000000 and virtBase 0xfffffff007004000 the PA block offset is
0x1fc000, `(pa & ARM_TTE_BLOCK_L2_MASK)` rounds down, and every full
block is mapped `2MB-0x4000` low. The first partial block of each
segment goes through the L3 helper and is correct — which is why
`arm_init`/`arm_vm_init`/`pmap_bootstrap` (VAs 0x71c0000–0x71dxxxx,
below the TEXT_EXEC boundary 0x7200000) survive the TTBR switch, while
`_PE_init_kprintf` (0xfffffff007574bc8, full-block region) fetches the
wrong PA after the switch and dies silently. DATA globals in full
blocks are likewise shifted.

Fix (build9, `arm_vm_page_granular_prot`): when the PA is not
2MB-aligned, fall back to the existing page-granular helper for that
block (the `!ALLOW_BLOCK` path). Behaviour is unchanged on congruent
Apple/iBoot systems, and physmap_slide ranges (congruent by
construction) keep their block entries. The loader-congruence proposal
above remains the cleaner long-term fix for A2d; with it, both kernel
workarounds (start.s L3 fixup, this fallback) become no-ops.

Diagnostics (build9): pre-switch `[A1c] alloc/prot/phys/alt` traces in
`arm_vm_init`; a PL011 alias block at LOW_GLOBAL+0x09000000 installed
in the new tables after the TTBR switch (`RAVYN_LATE_PUTC`, inline,
no stack) with markers `c`–`h` through `arm_vm_init`, `i`–`o` in
`arm_init` after its return, `p`–`r` in `PE_init_kprintf` around
`serial_init`, `t`/`u` in `io_map_with_prot`, `w`/`x` in
`pe_arm_get_soc_base_phys`. Expected first-boot serial (build9):
`12345678` + hex dump + `9AB` + `[A1b] …` traces + `[A1c] …` +
`cdefghi…` (`jklm` after patch_low_glo/printf_init/panic_init) +
`pqr`/`tu`/`wx` around serial init, then `kprintf initialized` if
serial works. First missing marker localizes the next stage.

## Build9 boots (cycles125+127, n=2 identical) — decoded; kprintf text is macro-stripped, not a fault

Serial tail (raw, `ladder-cycle125/serial.log`): `[A1c] alloc/prot/phys/alt`
then `cdefgijklmpqwxturowxtutupiBoot version: \r\n` then silence.
Decode: `cdefg` = arm_vm_init post-switch; `i` = arm_vm_init returned;
`jklm` = patch_low_glo-block/printf_init/panic_init done, before
PE_init_kprintf; `p`/`q` = PE_init_kprintf entered/before serial_init;
`wxtu` = serial_init (soc-base + one io_map for uart_base); `r` =
serial_init returned; **`o` is present** — `kprintf("kprintf initialized")`
returned. Second `wxtutu` = `PE_init_platform(TRUE, &BootCpuData)`
(arm_init.c:543; soc-base + GIC/timer io_maps). Final `piBoot version: \r\n`
decodes as `p` = `PE_init_kprintf(TRUE)` entry in `PE_init_iokit`
(pe_init.c:253) followed by printf text `iBoot version: ` + CRLF
(pe_init.c:256, `firmware_version` empty — loader DT `chosen` publishes
no `firmware-version`, benign). So build9 reached `kernel_bootstrap`
→ `kernel_bootstrap_thread` → `PE_init_iokit`, i.e. past console_init;
the hang is **after** the iBoot printf, inside the remainder of
`PE_init_iokit` (pe_prepare_images / `-progress` parse / `StartIOKit`,
pe_init.c:275-351).

Why no `kprintf initialized`, no Darwin banner, no `kernel_bootstrap:` —
**not a fault, and not fixable in lane-owned files**: this
`RELEASE^ARM64^BCM2837` build defines `CONFIG_NO_KPRINTF_STRINGS` and
`CONFIG_NO_PRINTF_STRINGS` (meta_features, EMBEDDED). With
`KERNEL_PRIVATE`, `kprintf(fmt,…)` expands to `_consume_kprintf_args(0,…)`
(pexpert.h:214) and `printf(fmt,…)` to `_consume_printf_args(0,…)`
(misc_protos.h:180): the format string is dropped at compile time.
Host-verified: `strings kernel | grep 'kprintf initialized'` = absent;
disasm of `_PE_init_iokit` calls real `_printf` (pe_init.c does not
include kern/misc_protos.h, so its printf is unmolested) — hence only
the iBoot line prints. All `kernel_bootstrap_log` kprintfs
(startup.c, not lane-owned) and the `printf("%s\n", version)` banner
(startup.c:262) are likewise compiled out. Ladder R4
(`Darwin Kernel Version` | `kernel_bootstrap:`) therefore **cannot
pass on this build config** regardless of boot progress.
Proposals (owners elsewhere): (a) ladder R4 also accept
`iBoot version:` (+ late-marker evidence) for the plain embedded
kernel, or (b) a bringup build variant without
`CONFIG_NO_*_STRINGS` for BCM2837 plain kernel. Until one lands,
judge R4 progress from the marker stream, not the banner text.

Build10 diagnostics (owned files only): `1/2/3` = debug parse
(+DB_KPRT / no-KPRT / not-found) and `4/5` = PE_kputc
serial_putc_crlf/cnputc (pe_kprintf.c); `D/E` around PE_create_console
body, `A` after iBoot printf, `B` before StartIOKit, `C` after
(pe_init.c); `F/G/H` before PE_create_console / after
PE_init_printf(FALSE) / before machine_startup (arm_init.c); `J` at
machine_startup entry (machine_routines.c). Expected: `…oFDEG(wxtutu)HJ…pA` + `iBoot version: \r\n` + `AB` then hang ⇒ first failing stage =
`StartIOKit` (IOKit registry build from the loader DT; next owner
IOKit/A2d DT, not A1c — proposals in test request). If `A` without
`B`: hang in pe_prepare_images/`-progress` region of PE_init_iokit.

## Build10 boot (cycle129) — hang localized inside StartIOKit; handoff

Serial tail verbatim from `[A1c] alt`:
`cdefgijklmp1qwxtu4roFDEGwxtutuHpiBoot version: \r\nAB` then silence.
`1` = debug parse + DB_KPRT (disable_serial_output=FALSE written);
`4` = PE_kputc = serial_putc_crlf. So kprintf was correctly configured —
text absence is solely the macro-strip above, and boot_args/DT post-TTBR
state is healthy. `FDEG` = PE_create_console + PE_init_printf(FALSE)
done; `H` = before machine_startup; `pA` = PE_init_iokit entry + iBoot
printf done; `B` = before StartIOKit; **`C` absent ⇒ hang inside
`StartIOKit`** (IOKit/Kernel/IOStartIOKit.cpp:149: IOLibInit /
OSlibkernInit / IOMachPortInitialize / devsw_init /
IOPlatformExpertDevice initWithArgs(DT,bootArgs) / registerService).
`StartIOKit` is expected to return (falls off end, :218); it never does.
Static suspects, in order: (1) platform-expert start probing the loader
DT children (cpus / arm-io{uart0,interrupt-controller,timer} / psci) —
a probe waiting on a timer/interrupt event (GIC/timer routing is
A2d-owned pe_gicv3.c; BULKTEST A2b-gic-probe historically failed
no-timer-interrupt) would block here forever; (2) a DT property the
IOKit DeviceTree support walks that the loader does not publish
(A2d-owned loader DT); (3) `registerService` matching into an in-kernel
provider that blocks. This file and the loader are outside A1c
ownership — next step for the IOKit/A2d owner: add the same late-putc
markers inside StartIOKit between those calls (alias PL011 at
LOW_GLOBAL+0x09000000 is live by then), and/or check GIC timer PPI
routing with the A2b probe on the current loader.
Housekeeping: the build10 `J` marker was added to
osfmk/arm/machine_routines.c, which the arm64 build does not link
(files.arm64:47 selects osfmk/arm64/machine_routines.c:656) — hence
its absence in cycle129; reverted (no arm64 binary change). `H`+`p`
already bracket machine_startup→kernel_bootstrap.
Host audit probe8 (build10): 26 PASS / 0 FAIL
(out/arm64-A1c/probe8.log).
