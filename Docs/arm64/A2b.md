# Lane A2b — arm64 interrupts and timer (QEMU virt GICv3 + generic timer)

Contract: `Docs/arm64/BOOT-CONTRACT.md` §§6-7 (this lane owns it now).
Machine: `qemu-system-aarch64 -M virt,gic-version=3,highmem=on -accel hvf
-cpu host -m 2G`, EDK2 AArch64. Boots are run by the bulk tester only
(AGENTS.md "Bulk code writing and bulk testing"); request:
`fleet/test-requests/A2b.md`, results in `fleet/test-results/A2b.md`.

## Design: mirror XNU's AIC interfaces

XNU arm64 (19.6) timer delivery on Apple platforms: AIC routes the
timer to the **FIQ** exception; `sleh_fiq` (`osfmk/arm64/sleh.c:1582`)
checks `ml_get_timer_pending()` (CNTP_CTL_EL0 ISTATUS) and calls
`rtclock_intr(TRUE)`. The decrementer is a NULL-tbd-ops fallback:
`ml_set_decrementer` writes CNTP_TVAL_EL0
(`osfmk/arm64/machine_routines.c:1839`) when `tbd_set_decrementer` is
NULL; `fiq_context_init` enables CNTP_CTL_EL0 (`:2091`).

For GICv3 virt this lane instead puts every interrupt in **Group1 →
IRQ vector**: no FIQ from the GIC, zero `sleh.c` edits. `sleh_irq`
dispatches through `cdp->interrupt_handler`, registered via
`ml_install_interrupt_handler` (`osfmk/arm64/machine_routines.c:995`) —
the same interface platform code uses on Apple. The handler routes the
timer PPI to `rtclock_intr(TRUE)` exactly as `sleh_fiq` routes the AIC
timer, SGIs to `cpu_signal_handler()`, and EOIs via ICC registers.
Apple-silicon paths are untouched: selection is runtime from DT
(`arm-io device_type="qemu-virt-io"` + `compatible="arm,gic-v3"`), so
the BCM2837-config kernel A1 builds runs on virt, and a future
QEMU_VIRT-config kernel takes the same branch at compile time.

## Kernel code (compile-checked standalone, A1 build flags)

* New `Kernel/xnu/pexpert/arm/pe_gicv3.c` + `Kernel/xnu/pexpert/pexpert/arm/pe_gicv3.h`
  (ravyn file, `__arm64__` only; listed in `pexpert/conf/files.arm64`):
  - `pe_gicv3_map_from_dt()`: finds `interrupt-controller="master"`,
    verifies `compatible="arm,gic-v3"`, maps GICD/GICR from DT `reg`
    (absolute phys, arm-io ranges {0,0}), reads timer PPI from DT
    `timer/interrupts[0]` (fallback 30).
  - `pe_gicv3_distributor_init()`: CTLR=0, disable all SPIs
    (ICENABLER), IGROUPR all-ones (all Group1), CTLR =
    ARE|EnableGrp1NS|EnableGrp1S. Both Group1 enable bits because QEMU
    reads back GICD_CTLR=0x52 (DS=1, no SecurityExtn — groups merged).
  - `pe_gicv3_cpu_init()` (per CPU): wakes the CPU's redistributor
    frame (scan by MPIDR affinity vs GICR_TYPER low24, frames stride
    0x20000; wake before TYPER read — sleeping frames read TYPER=0),
    IGROUPR0 = SGI0-15 | timer PPI (bit=1 selects Group1; 0 is Group0),
    ISENABLER0 = timer PPI | SGI0-15, ICC:
    SRE=1, CTLR=0 (EOImode=0 separate EOI+deactivate), PMR=0xff,
    BPR1=0, IGRPEN1=1/IGRPEN0=0, then installs the IRQ handler.
  - `pe_gicv3_irq_handler`: ICC_IAR1_EL1 ack loop (spurious=1023 end),
    PPI==timer → `rtclock_intr(TRUE)`, intid<16 → `cpu_signal_handler()`,
    other SPI → count only (device drivers register later; PL011 stays
    polled, SPI33 left disabled in both probe and kernel), EOI via
    ICC_EOIR1_EL1 + ICC_DIR_EL1 with ISBs.
  - `pe_gicv3_send_sgi(cpu_mpidr, intid)`: ICC_SGI1R_EL1 (INTID[3:0],
    TargetList[19:16] from MPIDR Aff0, Aff[55:24] =
    (mpidr&0xFFFFFF)<<24). SMP wiring (`ml_cpu_signal` under HAS_IPI,
    PSCI cpu-on) is the SMP lane's follow-up; A1's BCM2837 build has no
    HAS_IPI and `ml_cpu_signal` panics there by design.
* `pexpert/arm/pe_identify_machine.c`: soc-base-0 bypass in
  `pe_arm_map_interrupt_controller` when `qemu-virt-io` (map +
  distributor init, `gTimerBase=0` — generic timer is sysregs, timer DT
  node has no `reg`); per-CPU `pe_gicv3_cpu_init()` at
  `pe_arm_init_timer` entry (boot CPU via args path, secondaries via
  `PE_init_platform(TRUE, NULL)`); `qemu_virt_funcs={NULL,NULL,NULL}`
  branch → `ml_init_timebase` with NULL tbd ops (CNTP_TVAL fallback,
  eoi addr/val 0 — EOI is ICC, not MMIO like AIC).
* `osfmk/arm64/machine_routines.c`: `fiq_context_bootstrap` board guard
  gains `|| defined(QEMU_VIRT)` (else `#error` under a QEMU_VIRT config).
* Loader (`tools/bootloader/uefi_stub_arm64.c`): DT GICR region size
  0x10000 → 0x20000 (one full RD+SGI frame). SMP follow-up: publish
  n×0x20000 with n `cpu@N` nodes (loader currently builds cpu@0 only).

Timebase: `pe_identify_machine` already reads DT `timebase-frequency`
(= CNTFRQ_EL0, loader publishes it); `ml_get_timebase`/`ml_get_hwclock`
read CNTPCT_EL0 — no change needed. This lane does not touch
`libkern`/`osfmk` timer code beyond the board guard.

## Probe facts measured under HVF (tools/bootloader/test/gic_timer_probe_arm64.c)

Gate: `sh tools/tests/A2b-gic-probe.sh` (loader + probe stub via ESP,
markers `RAVYNOS-GIC-TIMER-OK64`, `RAVYNOS-GIC-SGI-OK64`,
`RAVYNOS-GIC-TVAL-OK64`). Hardware facts from serial so far:

* Entry EL = **EL1** (EDK2 drops the payload; `CurrentEL` print).
* DT walk from boot_args works: gicd `0x08000000`/`0x10000`, gicr
  `0x08010000`, timer PPI 30, uart IRQ 33.
* GICD_TYPER = `0x0478001f` → 1024 interrupt lines.
* GICR_WAKER pre-init = 0 (redistributor already awake, ProcessorSleep=0);
  GICR_TYPER = 0 at frame0 and +0x20000 pre- and post-wake (cpu0
  affinity 0; QEMU sets no other low-64 TYPER bits read here).
* ICC readbacks after init: SRE=7, CTLR=0x40400, PMR=0xf8 (only
  bits[7:3] implemented — writing 0xff reads 0xf8), IGRPEN1=1.
  GICD_CTLR readback 0x52 (DS=1 merged groups → both Group1 enables).
* GICR_ISENABLER0 readback = 0 after writing bit30|bit0 (QEMU/
  spec readback behaviour to confirm from tester poll lines; pending
  visibility is via GICR_ISPENDR0).
* Distributor sequence CTLR0 → ICENABLER-all → IGROUPR-all-ones →
  CTLR(ARE|Grp1) completes with no synchronous abort (vectors-first
  probe with ESR/FAR printing handler).

### Bulk-test cycle1 (2026-12-10 19:12): HVF abort after `gicd_ctlr0 done`

BULKTEST ran `tools/tests/A2b-gic-probe.sh` (`fleet/test-results/A2b.md`,
`out/arm64-bulktest/cycle1.log`): QEMU 11.1.3 HVF aborted (`hvf.c:2447
assert(isv)`, Abort trap, dt=6s) after the serial line
`GICPROBE gicd_ctlr0 done`; no later GICPROBE line reached
`out/arm64-A2b/serial.log`. Whether the aborting access is the next
ICENABLER store, the CTLR ARE write, or a trapped ICC sysreg cannot be
told from that run (per-step prints after CTLR=0 were only the
`icenabler done`/`igroupr done` summaries). v7 probe changes:

* step prints immediately before each ICC sysreg write (SRE, CTLR,
  PMR, BPR1, IGRPEN) and before/after `ICC_SGI1R_EL1`, so the next
  tester run names the aborting step from the last serial line;
* the +0x20000 `GICR_TYPER` read (second frame, outside the published
  0x20000 one-CPU region) is now guarded by `gicr_sz > 0x20000` —
  out-of-region MMIO is a prime HVF stage-2/isv-abort suspect;
* CNTP/CNTV are quiesced at probe entry (EDK2 leftovers) and any
  pending interrupt is drained after ICC init;
* **spec bug found**: `GICR_IGROUPR0=0` selects Group0, but only
  Group1 was enabled (IGRPEN1=1/IGRPEN0=0), so PPI30/SGIs could never
  signal — this alone explains the v4 no-timer-IRQ result. Fixed in
  probe and `pe_gicv3.c` to `0xffff | (1<<timer_ppi)`;
* poll loop now reads `ICC_IAR1_EL1` only when CNTP ISTATUS=1;
  tick2 counters reset before arming `CNTP_TVAL`.

Rerun requested in `fleet/test-requests/A2b.md` (v7 section), with the
full GICPROBE serial returned. If the HVF abort persists at the same
step, a one-off `-accel tcg` run of the same ESP by the tester will
separate an HVF-only trap from a sequence bug. v7 compile recheck
(2026-12-10, `out/arm64-A2b/compile-all2.log`): probe, loader, and
kernel files `pe_identify_machine.c` / `pe_gicv3.c` /
`machine_routines.c` all OK (single buildlock, no nesting).

### Open: CNTP PPI delivery (tester run pending)

Probe v4 (CTLR=ARE|Grp1NS only) programmed CNTP_CVAL=now+100ms with
PPI30 enabled+Group1, DAIF cleared, and saw **no** IRQ/FIQ within 2 s.
Current probe adds the EnableGrp1S bit (DS=1 theory above) plus a
diagnostic poll printing CNTP_CTL ISTATUS × GICR_ISPENDR0 × ICC_IAR1
every 50 ms — that triple discriminates timer-not-firing (ISTATUS=0)
from GIC-not-seeing (ISPENDR=0) from CPU-interface-not-signalling
(ISPENDR=1, IAR=1023 in main poll). Awaiting bulk-tester serial in
`fleet/test-results/A2b.md`. SGI and TVAL phases follow tick1 in the
same probe; they have not been reached yet.

## Blocked on A1

No arm64 kernel links yet (`out/arm64-xnu/build7.log`: i386 `pio.h`
asm + `task.c` x86 refs + missing `DriverKit/OSObject.iig.cpp` —
A1-owned). Kernel files above are compile-checked standalone with
A1's exact clang flags (script `out/arm64-A2b/compile-kernel-locked.sh`,
log `out/arm64-A2b/compile-kernel.log`); full-kernel boot proof waits
for A1's `../build/sysroot-arm64/.../kernel`, then rerun this lane's
probe expectation against real XNU (first `rtclock_intr` via GIC IRQ).

## Interfaces for other lanes

* A1: when adding a QEMU_VIRT machine config, select
  `ARM64_BOARD_CONFIG_QEMU_VIRT` (`board_config.h:283`); the runtime
  DT path already works under BCM2837. `fiq_context_bootstrap` guard
  now accepts QEMU_VIRT.
* SMP lane: frames stride 0x20000, total region from DT `reg[3]`;
  loader must publish n×0x20000 + `cpu@N reg`=MPIDR; send IPIs with
  `pe_gicv3_send_sgi(mpidr, intid)`; wire `ml_cpu_signal` under
  HAS_IPI when the config grows it.
* A2/bootloader: contract §§6-7 updated by this lane (redist size,
  landed glue description).
