# Lane A2e — arm64 QEMU-virt platform: cycle12/15 root causes (DT + GICR base)

Successor of A2d. Machine: `qemu-system-aarch64 -M virt,gic-version=3,
highmem=on -accel hvf -cpu host -m 2G`, EDK2 AArch64, QEMU 11.1.3.
Contract amendments in `Docs/arm64/BOOT-CONTRACT.md` (A2e addendum §7).

## Cycle12 failure, root-caused (two loader bugs, both mine to fix)

1. **DT property names all zero.** `wname()` (`uefi_stub_arm64.c:676-682`)
   reused index `i` after the 32-byte zero loop: `i==32`, so
   `while (nm[i] && i < 31)` copied nothing. Every prop name field was
   NULs; traversal (len-driven) worked, but probe `dt_walk` name match
   and kernel `DTFindEntry` could never fire (gicr_sz stayed at the
   0x10000 default, no psci/cpu regs, kernel DT consumers blind).
   A2d's host sims missed it: python builder (correct) + extracted
   `dt_walk` on python DT. Reproduced on host by compiling the actual
   C builder (zig/clang -O1/-O2): name fields zero, values correct.
   Fix: fresh index for the copy loop. Verified: C builder output now
   byte-identical to the python sim (1636 B); cycle15 in-guest DTNODE
   names all correct, gicr_sz=0x20000 parsed.
2. **GICR base 0x08010000 is not the redistributor on QEMU 11.**
   That address is the legacy GICv2 CPU-interface region: reads there
   return GICC_BPR/RPR-class zeros (TYPER-position +8 = BPR = 0,
   WAKER-position +0x14 = RPR = 0) and writes drop — exactly the
   cycles5-15 symptom (loader scan and probe both read 0 on frames
   0-7, GICD/ICC unaffected). Evidence for 0x080A0000: QEMU 11.1.3
   binary memmap table pairs {..., {0x8080000,0x20000} ITS,
   {0x80a0000,0xf60000} redist ...} (file offset 0xa67428 context);
   real HVF boot log (Talos/M3): "redistributor 0 region 0:0x80a0000,
   CPU1 redistributor 1 region 0:0x80c0000", ITS [0x8080000-0x809ffff].
   Fix: loader scan base + DT reg + probe default → 0x080A0000.
   `pe_gicv3.c` is DT-driven, unchanged.

## A1c proposals implemented (Docs/arm64/A1c.md §173-185)

1. Published cpu nodes capped at 4 (kernel `CPU_COUNT`, BCM2837);
   `redist_size` still publishes the full TYPER.Last scan (cap 8).
2. `memSizeActual` = sum of usable EFI RAM descriptors (was
   `ram_end − 0x40000000` hardcoded).
3. Contract §8: DT `reg` values are the PSCI CPU_ON candidate set;
   kernel truncates to low 32 bits — probe already tries DT values
   plus plain-Aff0 shapes and logs every return.

## Host verification (this lane, no QEMU)

* C builder extracted verbatim, zig/clang -O1/-O2 (macos target):
  pre-fix name fields zero; post-fix bytes == python sim.
* Probe `dt_walk` extracted + real `uart_lock` asm, zig/clang:
  parses post-fix DT (names, gicr_sz=0x20000, cpu0 reg, psci hvc).
* Loader+probe compile rc0 under buildlock: `out/arm64-A2e/build-check.log`.
* Gate now logs `-d guest_errors,unimp` to `out/arm64-A2b/qemu-guest.log`
  (invalid-access evidence if the base is ever wrong again).

## Round 3: SGI-frame offsets (cycle18, in-guest proof)

SGI/PPI registers live in the redistributor's SGI frame:
`GICR_SGI_OFFSET 0x10000` → IGROUPR0=0x10080, ISENABLER0=0x10100,
ISPENDR0=0x10200, IPRIORITYR=0x10400 (probe + `pe_gicv3.c`). Writes at
RD-relative 0x80/0x100/0x200 dropped as unimplemented (readback 0
cycles ≤17). Cycle18 readback on every frame:
`isenabler0=igroupr0=0x4000ffff ipriorityr30=0x80`.

## Round 4: Mach-O PIC absolute addresses at phys (all lanes)

The probe stub links at VM base 0x100000000 but runs at phys
0x50000000. `adrp`-relative code/data is position-independent, but the
compiler puts **absolute** symbol values in the GOT (`adrp; ldr [GOT]`,
disasm-verified for `&vector_table` and `&secondary_entry`) while some
are adrp+add-runtime (`&g_percpu`, disasm-verified). Rule: every absolute
pointer handed to hardware or to PSCI must be runtime-phys:
`g_load_bias = boot_args physBase − virtBase` (contract §4) applied to
VBAR_EL1/2 and the PSCI entry; per-symbol mode checked by disassembly
before adding the bias (double-bias wraps). Mach-O PIC also rejects
`ADR`/`ADRP` direct relocations in inline asm ("must be GOT relative"),
so the bias cannot be measured from a symbol address in asm; use
boot_args.
`msr SP_EL1, x` from EL1 is UNDEFINED (sync exception at 0x50001808,
ESR EC=0, EDK2 dump): never write SP_EL1/SP_EL0; flip `SPSel` only if 0.

## Pending BULKTEST (fleet/test-requests/A2e.md round 4)

1. `-smp 1` gate: TIMER/SGI/TVAL markers; poll/irq enter-iar-exit lines
   or spin-stuck diagnostic localize the poll freeze.
2. `SMP=4` gate: + RAVYNOS-SMP-OK64, psci cpu_on returns, SGI variant
   (v0/v1 decides Aff3 in `pe_gicv3_send_sgi`).
3. Ladder: R3 holds; R4 kernel digits/kprintf is A1c's rung.

## Round 7 (cycle52): all SGI variants miss, TVAL unmasked hang

Cycle52, SMP1 + SMP4 identical: `RAVYNOS-GIC-TIMER-OK64` via main-poll ack,
then `sgi msr=0x800000010000/0x10000/0x0 variant=0/1/2`,
`sgi0 ... ack_cnt=0 last_iar=0x0` for all three, `sgi winner=99`, and the
serial ends there: the TVAL timer armed with IRQs unmasked hangs before the
next print. Serial tail dump (od) shows no bare I/F/S beacon byte, so the
IRQ vector entry was never observed. `qemu.log` has no `hvf_*` trace lines
(the `-trace` events produce no output in this build), so trace output is
not usable evidence.

## Round 8: ICC_SGI1R field layout (spec), TVAL isolated from the vector

ICC_SGI1R_EL1 fields (GICv3): TargetList [15:0] (bit N targets Aff0=N),
Aff1 [23:16], INTID [27:24], Aff2 [39:32], IRM [40], Aff3 [55:48].
Rounds <=7 wrote TargetList at [19:16] and Aff3 at [47:40]; no variant
could ever match a redistributor. GICR_TYPER shows the redistributor
affinities are 0..N (frame0=0, frame3=0x300000310), while guest MPIDR
Aff3 reads 0x80 under HVF `-cpu host`; the spec self-SGI for cpu0 is
therefore Aff3=0, TargetList=1 = `0x1` (variant 1). Fixed in the probe
`sgi_encode` and in kernel `pe_gicv3_send_sgi` (same fields).

The TVAL test now runs before the unmask, IRQ-masked, with the main-poll
ack (kernel decrementer shape without depending on vector delivery), so
`RAVYNOS-GIC-TVAL-OK64` is printed even if the vector is still broken;
the SGI vector test then unmasks. New diagnostics: tval arming lines,
`pre-unmask daif/hppir/isenabler0/igroupr0/ipriorityr0/pmr`, `hppir` on
the sgi0 line, and an 'x' beacon before `eret` in each handler.
Compile: probe `out/arm64-A2e/compile-r8.log`, pe_gicv3
`out/arm64-A2e/pe_gicv3-r8.log` (both OK). Round-8 request in
`fleet/test-requests/A2e.md`.

## Round 9: vector entries were 64 B — every IRQ hit `b hang`

AArch64 vector entries are 128 bytes. Rounds <=8 used `.fill 60` after
the IRQ/FIQ branch (64-byte entries), shifting every later slot down
64 bytes: an IRQ from EL1h (SPx quadrant, hardware offset +0x280)
landed on the `b hang` fill bytes — silent infinite loop, no beacon,
the rounds 5-8 freeze. Round 8 fits exactly: the only spec-routed
variant (v1, Aff3=0) delivered an IRQ and hung in `hang`; v0
(Aff3=MPIDR) never routed and returned normally.

Fix (probe): all 16 entries are 128 bytes (`.fill 124` after the
branch). Disasm of `probe-r9.elf` verifies +0x000/+0x080/+0x100/+0x180,
+0x200/+0x280/+0x300/+0x380, +0x400.. and +0x600.. branch to
sync/irq/fiq/serror handlers respectively. The `hang` label is now
unreachable from the table; SError handler writes 'E' before parking.

Two further probes isolate routing from delivery if anything still
fails: an SVC self-test at vector install (`svc #0x42`, sync slot for
the firmware-selected bank, marker `RAVYNOS-VECTOR-SYNC-OK64`) and a
DAIF.I-masked SGI sweep polling `ICC_HPPIR1_EL1`/`ICC_IAR1_EL1`
(`sgi-masked winner=N`); the unmasked sweep tries the masked winner
first.

Kernel `pe_gicv3_send_sgi` now encodes the target frame's
`GICR_TYPER` affinity [39:8] instead of MPIDR: round 8 proved
Aff3=MPIDR (0x80 under HVF `-cpu host`) never routes on QEMU's GIC
(Frame affinities 0..N), while the TYPER affinity does. On real
hardware TYPER affinity == MPIDR affinity, so behaviour there is
unchanged. Compile: probe `out/arm64-A2e/compile-r9.log`
(PROBE-COMPILE-OK r9), pe_gicv3 `out/arm64-A2e/pe_gicv3-r9.log`
(PE_GICV3-COMPILE-OK-r9). Round-9 request in
`fleet/test-requests/A2e.md` (READY, 2026-12-11).

## Round 9 result (cycle120): SMP1 GATE PASSES; SMP4 moves to PSCI

SMP1 rc0 in 8 s: VECTOR-SYNC-OK64 (SVC sync esr=0x56000042), TIMER-OK64,
TVAL-OK64, SGI-OK64 (winner=1, Aff3=0), DONE64. Vector fix proven.
SMP4 identical through SGI-OK64, then PSCI_VERSION=0x00010001,
FEATURES (wrong fid 0x84000001 = CPU_SUSPEND) = -2, CPU_ON
0x80000001/2/3 = -2 INVALID_PARAMETERS, CPU_ON 0x1 starts a secondary
which sync-storms. DECIDED (contract §8): QEMU PSCI matches plain
machine MPIDRs 0..N; DT affinities carry the host-polluted Aff3.

## Round 10 (cycle124): secondary beacons 2-5, then storm

FEATURES fid fixed (0x8400000A -> 0x0 supported). Plain-Aff0
candidates first. Secondary reaches '5' (after VBAR); GOT/disasn
audit of probe-r10: secondary VBAR = g_load_bias bss value +
GOT &_vector_table = phys correct; handlers fetch. QEMU log: 9.0M
lines `0x100002200 unhandled ec=0x20` (IABT loop).

## Round 11 (cycle127): lock-free secondary path reaches stage 8

Removing the secondary's locked puts_ (el= print) lets it pass all
stage beacons 2-8; prints from 4 CPUs byte-interleave and the first
timer IRQ still storms — probe_ack/probe_sync (handler context) still
used locked puts_ (uart_lock ldaxr/stlxr), which faults on a
secondary (MMU off at PSCI entry) under HVF while working on the
MMU-on boot CPU. Serialized CPU_ON with per-CPU online waits +
first_esr/far/elr capture added (drowned by the handler storm).

## Round 12: handlers lock-free

probe_ack and probe_sync now print only via sputs_/shex_/sdec_
(lock-free). No handler-context path takes uart_lock on any CPU.
Compile: PROBE-COMPILE-OK r12 (out/arm64-A2e/compile-r12.log).
Kernel pe_psci r10: FEATURES 0x8400000A + CPU_ON Aff-masked retries
on -2 (pe_psci-r10.o OK). Awaiting BULKTEST run (queued behind
kernel-lane cycles since cycle128).

## Round 12 result (cycle153): DT prefix-match regression + gate FAIL fast-exit

Loader DT grew `interrupt-parent`=1 on uart0/timer (A1d DT fix). Probe
`dt_walk` matched property names by 4-char prefix ("inte"), so
`interrupt-parent` overwrote `interrupts`: parsed timer_ppi=1,
uart_irq=1. PPI30 never enabled (isenabler0=0x0000ffff, bit30 clear)
-> CNTP poll IAR=1023 forever, CNTV fallback (hardcoded 27) saved
TIMER-OK64, TVAL ack read IAR=1023 -> no TVAL-OK64. SMP4 secondaries
came online (started=3, intact serialized lines, sync_cnt 34/35) but
probe_sync's "GICPROBE FAIL sync storm" line trips the gate's
`grep "GICPROBE FAIL"` fast-exit (A2b-gic-probe.sh:93): serial
truncated at `smp started=3`, dt=8s. Ladder independently reached R6
(cycle153, A1e/A6d) — gate 3 context green.

## Round 13: exact prop match, per-CPU sync capture, stage fields

- `dt_walk`: "interrupts" matched exactly (10 chars + NUL); parsed
  timer PPI sanity-checked against {26,27,29,30} (fallback 30),
  uart IRQ >=32 (fallback 33).
- `probe_sync`: per-CPU capture arrays indexed by MPIDR Aff0
  (count + first esr/far/elr); silent during the SMP phase
  (`g_smp_phase`), parks only its own CPU above 512 syncs with
  non-FAIL text. Boot CPU prints per-CPU captures on locked lines.
- percpu `stage` (4=C entry .. 8=ICC done, 9=online loop) printed in
  `smp cpu aff=` lines; online+ticks waits merged into one 2s poll.
Compile: `out/arm64-A2e/compile-r13.log` (PROBE-COMPILE-OK r13).

## Round 13 result (cycle154): SMP1 GATE GREEN; secondary NEON trap found

SMP1 rc0 full PASS (TVAL restored, iar=30). SMP4: secondaries
online=1, stage=9 (aff1), but cpu_sync=513 (park threshold) with
IDENTICAL first fault on every CPU: esr=0x1fe00000 (EC=0x07,
FP/SIMD trap), far=0, elr=0x50002ed4. Disasm of probe-r13: ELR is
inside `_shex_` — the compiler vectorized its nibble loop to NEON
(`dup.4s`, `ldr q1`, `ushl.4s`). Secondaries enter via PSCI with
CPACR_EL1.FPEN=0, so every shex_ from secondary/handler context
traps; the sync handler's ELR+4 skip then executes garbage (stray
NEON ops corrupt percpu stage/mpidr readbacks, timer IRQ never
quenched/acked cleanly -> ticks 0/1/1). Boot CPU immune (firmware
leaves FPEN=1).

## Round 14: enable FPEN at secondary entry

`_secondary_entry` now sets CPACR_EL1.FPEN=0b11 + isb before any C
code (disasm-verified in probe-r14). Kernel note for A1c: any
secondary-entry path that calls compiler-generated NEON (memset,
hex prints) needs the same enable if firmware/PSCI entry state
clears FPEN. Compile: out/arm64-A2e/compile-r14.log.

## Round 14 result (cycle155): ALL THREE GATES GREEN

- SMP1 `A2b-gic-probe.sh` rc0 PASS: VECTOR-SYNC/TIMER/TVAL/SGI/DONE64.
- SMP4 rc0 PASS FIRST TIME: secondaries clean
  (`online=1 stage=9 cpu_sync=0 first_*=0`, ticks=1 all),
  `smp pingpong ok=1 variant=0`, RAVYNOS-SMP-OK64. FPEN fix verified
  (cpu_sync 513/CPU -> 0).
- Ladder: loader LC_UNIXTHREAD handoff accepted long since (R3);
  co-run kernel boots now reach R7 PASS (cycle154/155, A1e/A1f/A6e).
Lane goal met. Remaining known item (not a gate blocker): kernel
secondary entry should likewise set CPACR.FPEN before any
NEON-emitting code if PSCI entry clears it (A1c files; noted here).
