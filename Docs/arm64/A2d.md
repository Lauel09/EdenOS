# Lane A2d — GIC/timer gate close-out + SMP (PSCI) on QEMU virt

Successor of A2c. Machine: `qemu-system-aarch64 -M virt,gic-version=3,
highmem=on -accel hvf -cpu host -m 2G`, EDK2 AArch64. Boots by BULKTEST
only; request `fleet/test-requests/A2d.md`. Contract amendments are in
`Docs/arm64/BOOT-CONTRACT.md` (A2d addenda §§3/6/7/8).

## Gate state inherited (cycles5+7, fleet/test-results/A2c.md)

HVF abort gone (A2c asm accessors). Remaining failure: CNTP fires
locally (ISTATUS=1) but no vector delivers it — frame0 `gicr_typer0=0`,
`waker=0`, `isenabler0/igroupr0` read back 0 after writes,
`ispendr0=0 iar=1023`. Plus `gicr_sz` prints default 0x10000, not the
loader-published 0x20000 (DT built 1492 bytes, serial-confirmed).

## dt_walk / gicr_sz anomaly: investigated on host

* Python re-simulation of the loader DT + actual probe `dt_walk` C
  extracted and compiled on host (cc -O1/-O2): parses correctly,
  `gicr_sz=0x20000`, consumed 1492/1492. aarch64 disassembly of the
  built probe `dt_walk` and its call site is also correct (ldur reg
  reads at val+0x24.., arg mapping x3..x7+stack).
* Therefore the guest discrepancy is runtime-only (DT bytes as seen
  by the probe, or a codegen path host/aarch64-similar compiles
  differ on). Probe v2 adds: `boot_args dt_phys/dt_len/root0/root1`
  print, per-node `DTNODE depth=.. name=..` prints inside the walk,
  u32-pair (4-aligned) reg reads, cpu@N `reg` capture, psci `method`
  capture. The next gate serial localizes it directly.

## GICR frame fix (probe + kernel mirror)

* Probe programs IGROUPR0/ISENABLER0 (timer PPI30 + SGI0-15) in EVERY
  published frame (frames = gicr_sz/0x20000, fallback 1, cap 8),
  waking each frame first, and prints per-frame
  `typer_pre/waker_pre/typer/waker/isenabler0/igroupr0/ispendr0`.
  Poll loop additionally prints `ispend_frames` mask (which frames
  see PPI30 pending). If frame0 is not the boot CPU's redistributor
  under HVF (guest MPIDR=0x80000000, Aff3=0x80), the timer now lands
  regardless of which frame is "self".
* Kernel `pe_gicv3_cpu_init` mirrors this: all-frames wake+program,
  then per-CPU ICC init; affinity match normalized to full TYPER
  [39:8] vs MPIDR[31:0], falling back to low-24 then Aff0 index.
  `cpu_init` logs frames/self-offset/isenabler0 readback (kprintf).

## Loader (uefi_stub_arm64.c)

* LC_UNIXTHREAD entry fallback (§3): flavor 6 + count check, pc at
  cmd+272 (`mach/arm/_structs.h:104-111`, `thread_status.h:56`),
  verified against `kernel.release.bcm2837` on host (cmdsize 288,
  count 68, pc in __TEXT_EXEC). Unblocks the real-kernel ladder rung
  that refused at LC_MAIN (cycles5-7). LC_MAIN still wins when present.
* GICR frame scan before ExitBootServices: per frame (max 8) wake +
  TYPER/WAKER plain-ldr reads logged (`[loader] INFO: GICR scan
  frame N ...`); stops at TYPER.Last, publishes
  frames×0x20000 and that many `cpu@N` nodes (boot real MPIDR,
  others `(mpidr&~0xff)|i`, PROVISIONAL). No Last seen → 1 frame/1 cpu.
* `/psci` node: `compatible="arm,psci-0.2"`, `method="hvc"`.

## SMP probe (tools/bootloader/test/gic_timer_probe_arm64.c v2)

* PSCI via DT method (hvc default): VERSION + FEATURES(CPU_ON)
  logged; CPU_ON tried for DT cpu@N affinities plus fallback shapes
  `(boot&~0xff)|i` and plain `i` (i=1..7), every return code logged
  (0 ok, -2 nonexistent expected under -smp 1).
* Secondary entry (`_secondary_entry` asm): context = per-CPU struct
  (64B header + 16 KiB stack in BSS), sets sp, calls
  `secondary_main`: VBAR, timer quench, all-frame wake+enable, ICC
  init, `online=1`, then CNTP re-arm loop counting own ticks and
  SGI receipts; on first SGI replies SGI0 to boot CPU.
* SGI ping-pong cpu0→cpu1→cpu0 tries 3 ICC_SGI1R encodings, logs the
  winning variant: v0 spec+Aff3-from-MPIDR, v1 spec Aff3=0, v2 legacy
  A2c. Markers `RAVYNOS-SMP-OK64` when all started CPUs come online,
  tick ≥1, and ping-pong succeeds.
* Gate `tools/tests/A2b-gic-probe.sh`: `SMP` env (default 1) → qemu
  `-smp`; SMP>1 additionally requires `RAVYNOS-SMP-OK64`.

## Kernel PSCI (new pexpert/arm/pe_psci.c + pe_psci.h, files.arm64)

`pe_psci_present/version/cpu_on` per DT method. Start policy is
A1b's: `start.s` LowResetVector expects a reset handler
(`start_cpu`/`resume_idle_cpu`) receiving ResetHandlerData via x21;
`arm_init.c:633` calls `PE_init_platform(TRUE,NULL)` on secondaries
(→ `pe_gicv3_cpu_init`). A1b ask: cpu_start path issues
`pe_psci_cpu_on(aff, phys(start_cpu)+slide, (vm_offset_t)ResetHandlerData)`
once the probe confirms the HVC conduit + affinity shapes under HVF.

## Pending BULKTEST (fleet/test-requests/A2d.md)

1. `sh tools/tests/A2b-gic-probe.sh` (-smp 1): TIMER/SGI/TVAL markers,
   DTNODE lines show walk reach + whether gicr_sz now reads 0x20000,
   per-frame readbacks show which frame sticks.
2. `SMP=4 sh tools/tests/A2b-gic-probe.sh`: + RAVYNOS-SMP-OK64,
   psci cpu_on returns per affinity, winning SGI variant.
3. Ladder real-kernel boot (LC_UNIXTHREAD): expect past loader into
   kernel entry (further kernel faults are A1b's to chase).
