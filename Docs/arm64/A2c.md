# Lane A2c — arm64 GICv3/timer: HVF MMIO instruction-form fix + dispatch wiring

Successor of A2b (`Docs/arm64/A2b.md`, contract `Docs/arm64/BOOT-CONTRACT.md`
§§6-7). Machine: `qemu-system-aarch64 -M virt,gic-version=3,highmem=on
-accel hvf -cpu host -m 2G`, EDK2 AArch64. Boots by BULKTEST only;
request `fleet/test-requests/A2c.md`, results `fleet/test-results/A2c.md`.

## Root cause of cycles1-2 HVF abort (measured, disassembly)

BULKTEST cycles1-2 (`fleet/test-results/A2b.md`): QEMU 11.1.3 HVF abort
`hvf.c:2447 assert(isv)` after `GICPROBE gicd_ctlr0 done`, in the
ICENABLER loop (`gic_timer_probe_arm64.c:281-284` pre-fix), before any
ICC/CNTP step. Coordinator hint: HVF cannot emulate a faulting MMIO
access whose data abort has ISV=0 — pair (ldp/stp), pre/post-index
writeback, SIMD/FP and compiler-merged/scaled forms.

Disassembly of the pre-fix binaries (`out/arm64-A2c/*-before.txt`,
`/Library/Developer/CommandLineTools/usr/bin/llvm-objdump -d`,
probe KERNEL = `zig cc -O1`, kernel `pe_gicv3.o` = A1 `-O2` flags):

* Probe `0x100003814: str w10, [x9], #0x4` with `x9 = gicd + 0x184`
  (GICD_ICENABLER+4, first loop iteration) and `0x100003860:
  str w10, [x8], #0x4` (IGROUPR loop, `x8 = gicd + 0x80`) —
  post-indexed writeback stores to MMIO. This is the abort site.
* Kernel `pe_gicv3.o`: distributor loops `str w12, [x11, x13]`
  (scaled register-indexed, offsets 0x1d4/0x1fc) and `gicr_wake`
  `ldr w13, [x10, #0x14]!` (pre-indexed writeback on GICR_WAKER,
  0x268). Both are the same ISV=0 class on the kernel path.
* Not MMIO (RAM/stack/rodata, identity-mapped; no fault expected):
  probe `ldr q0,[x9]` @0x100002ff4 (timer_irqs initializer rodata→stack),
  `ldp w8,w27,[x0],#8` in dt_walk (DT buffer in RAM), vector-handler
  `stp/ldp [sp]` asm, loader SIMD `memcpy`/`SetMem` forms.

## Fix: plain single-register ldr/str accessors everywhere MMIO

Every GIC/UART MMIO access in the four named sites now goes through
inline-asm accessors whose template is exactly one plain
`ldr %w0, [%1]` / `str %w1, [%0]` (64-bit `ldr %0, [%1]` for
GICR_TYPER) on the computed address register — no offset, writeback,
pairing or SIMD form is expressible:

* `Kernel/xnu/pexpert/arm/pe_gicv3.c`: `gic_rd32/gic_wr32/gic_rd64`
  (was volatile dereference). All distributor/redistributor accesses
  already funnelled through these three helpers.
* `Kernel/xnu/pexpert/arm/pe_serial.c` PL011 path (`__arm64__` only):
  `pl011_rd32/pl011_wr32` replace `PL011_REG()` macro dereferences in
  init/tr0/td0/rr0/rd0. No other backend touched.
* `tools/bootloader/test/gic_timer_probe_arm64.c`: `mmio_rd32/
  mmio_wr32/mmio_rd64`; PL011 `putc_` and GIC `rd32/wr32/rd64` use
  them; direct `*(volatile u64 *)(g_gicr+GICR_TYPER)` reads and the
  boot_args reads now use `rd64/rd32`. Vector-table `stp [sp]` asm is
  stack RAM, intentionally unchanged.
* `tools/bootloader/uefi_stub_arm64.c`: `pl011_rd32/pl011_wr32` for
  PL011 init/putc (pre-fix disasm was already plain offset str/ldr;
  converted anyway so the proof covers the loader by construction).

Post-fix proof (rebuild under buildlock, `out/arm64-A2c/compile-all.log`,
re-verified `compile-final.log`/`*-final.txt`/`proof-kernel.txt`):
llvm-objdump of probe KERNEL, `BOOTAA64.EFI`, `pe_gicv3.o`,
`pe_serial.o`, `pe_identify_machine.o`, `machine_routines.o`:
all MMIO helpers compile to plain `ldr/str w?,[x?]` (64-bit TYPER
`ldr x?,[x?]`); probe ICENABLER loop is now `str w10,[x11]` @
0x100003ba8 (was `[x9],#4`), kernel distributor `str w12,[x13]`,
WAKER `ldr/str w13,[x10]`. Danger-form scan of the MMIO functions
themselves (`pe_gicv3_distributor_init/cpu_init/irq_handler/
send_sgi/map_from_dt`, PL011 init/tr/td/rr/rd): zero non-stack
pair/writeback/SIMD/scaled forms (only `[sp]` prologue pairs).
Remaining NONSTACK danger forms in whole-object scans are all RAM,
verified by base-register provenance: pe_gicv3/serial/identify
`ldp [x8/x9]` = DT property value pointers loaded from `[sp,#..]`
(`reg_prop` in RAM); `machine_routines` pairs/SIMD = cpu-info/
timebase/cdp/segment structs in RAM, scaled = topology arrays in
RAM; probe byte/SIMD forms = stack print buffers, rodata string/
vector constants (`adrp` page), DT buffer (`ldp [x0],#8` in
dt_walk, x0 = boot_args DT in RAM); loader SIMD/scaled = UEFI
`memcpy`/`SetMem`/file buffers in RAM (its PL011 sites are plain
`ldr/str w?,[x?]` @ 0x104c/0x2368 region). HVF only traps MMIO
faults to QEMU; these RAM accesses never fault. Kernel objects
are the A1-flag (`-O2`, `-nostdinc`, BCM2837 config) standalone
compile-check shape A2b used. A1's arm64 kernel linked pre-A2c
(build15 EXIT=0, 19:21); relinking with A2c objects + boot proof
is pending BULKTEST (see test request).

## XNU interrupt dispatch wiring (verified against sources)

* Entry: locore IRQ vector → `sleh_irq` (`osfmk/arm64/sleh.c:1532`) →
  `cdp->interrupt_handler(...)` (registered by
  `ml_install_interrupt_handler`, `osfmk/arm64/machine_routines.c:995`).
  `pe_gicv3_cpu_init` installs `pe_gicv3_irq_handler` per CPU.
* Handler ack/EOI: `ICC_IAR1_EL1` loop (1023 = spurious end),
  EOIR1+DIR with ISBs per interrupt (`pe_gicv3.c`, EOImode=0).
  Order for the timer PPI is safe: `rtclock_intr(TRUE)` →
  `timer_intr` (`osfmk/arm/arm_timer.c:67`) always ends in
  `timer_resync_deadlines()` → `setPop` → `ml_set_decrementer`
  (`osfmk/arm64/machine_routines.c:1829`, NULL tbd ops from
  `qemu_virt_funcs`, `pe_identify_machine.c:349,810`) which reloads
  `CNTP_TVAL_EL0` and clears ISTATUS before our EOI+deactivate, so
  the same PPI cannot re-fire spuriously. This mirrors `sleh_fiq`'s
  timer branch (`sleh.c:1655`) exactly, but on the IRQ vector
  (all Group1; no FIQ from the GIC, zero `sleh.c` edits).
* Timer enable: `fiq_context_bootstrap(TRUE)` (`osfmk/arm/arm_init.c:551`,
  every CPU via `arm_init_cpu` path) → `_enable_virtual_timer()`
  writes `CNTP_CTL_EL0 = ENABLE` (`machine_routines.c:2081-2098`)
  before `machine_startup`. `ml_set_decrementer` only writes TVAL,
  so this enable is load-bearing and already in place on the virt
  path; no change needed. Timebase remains CNTPCT_EL0 at the DT
  `timebase-frequency` (= CNTFRQ_EL0, loader-published).

## SGI-based IPIs

* `pe_gicv3_send_sgi(mpidr, intid)` (`pe_gicv3.c`): `ICC_SGI1R_EL1`,
  INTID[3:0], TargetList[19:16] from Aff0, Aff[47:24] = (mpidr &
  0xFFFFFF) << 24 (Aff0-2; Aff3 not encoded — loader contract §8
  publishes only sequential Aff0 cpu@N, SMP lane to confirm Aff3
  placement with a multi-CPU probe before relying on it).
* New dispatch (minimal guarded hook in Apple file
  `osfmk/arm64/machine_routines.c`): `ml_cpu_signal` and
  `ml_cpu_signal_deferred` first check runtime `gGicPresent`
  (set only when DT matched arm,gic-v3 on qemu-virt-io) and send
  SGI0 via `pe_gicv3_send_sgi`; deferred==immediate on virt (no
  deferred-IPI timer). `__dead2` dropped on those two (they can now
  return). When `!gGicPresent` every Apple/BCM path is byte-identical.
* Deliberately NOT done: defining `HAS_IPI`. It is undefined in every
  in-tree config, and enabling it would activate Apple ACC sysreg
  paths that trap on QEMU virt (`sleh_fiq` IPI_SR read,
  `ml_init_interrupt` IPI_CR write, `ml_cpu_signal_type` IPI_RR).
* Remaining for SMP lane: `cpu_signal()` under !HAS_IPI goes through
  `PE_cpu_signal` → `IOCPU::signalCPU` (default no-op,
  `iokit/Kernel/IOCPU.cpp:742`). Real cross-CPU delivery needs a
  virt IOCPU override + PSCI cpu-on + loader cpu@N publication —
  SMP-lane scope, single-CPU boot does not need it.

## Open / next

* BULKTEST gate rerun pending (`fleet/test-requests/A2c.md` READY):
  markers TIMER/SGI/TVAL + full GICPROBE serial. If HVF aborts again,
  the last step print names the access; TCG comparison separates
  HVF-only traps from sequence bugs (A2b request decision tree).
* Loader DT anomaly from cycle2 (probe saw gicr_sz=0x10000 while
  source publishes 0x20000 at `uefi_stub_arm64.c:671` pre-A2c):
  reported gicr_sz now comes from the rebuilt loader in the same
  gate build; verify in the rerun serial (`dt ... gicr_sz=` line).
* Full-kernel boot proof still blocked on A1 link.
