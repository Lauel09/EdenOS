# Lane A2g — SMP in the real arm64 kernel (-smp 4 to login)

Successor of A2e. Machine/boot: `BOOT-CONTRACT.md`. Boots are
BULKTEST-only (`fleet/test-requests/A2g.md`); this lane is bulk code
writing (arm64 only, buildlock, `../build/sysroot-arm64` + `out/arm64-*`).
Owned: loader (arm64), `pe_gicv3.c`, osfmk/arm64 SMP/cpu-start/IPI,
`RavynDTPlatformExpert` CPU parts, ladder `-smp` option, this doc and
BOOT-CONTRACT §8. Not: kernelcache emit/staging (A6e pattern, BULKTEST
stages), userland.

## Start state

- `-smp 1`: full ladder R1–R9 PASS to `login:` (A1f, build15 pair
  kernel `4763b47f…` + kc `59822b15…`).
- SMP4 probe gate passes standalone (`A2b-gic-probe.sh`: PSCI cpu_on,
  GICv3 SGI ping-pong, per-CPU timer; A2e r14 FPEN fix).
- Real kernel secondary path: unwired (audit below).

## Audit (2026-12-11, file:line)

| Area | Finding |
|---|---|
| Loader DT `/cpus` | Count from GICR TYPER.Last scan (cap 8 scan / 4 publish = BCM2837 `CPU_COUNT`; `redist_size` full scan). `reg` = MPIDR-shaped: boot CPU real MPIDR, others `(boot & ~0xff) \| i`. `uefi_stub_arm64.c:705-740,768-784`. |
| PSCI | `pe_psci_cpu_on` complete (masked-affinity retries on `-2`, `pe_psci.c:93-124`) with zero callers in tree. |
| GICv3 | `pe_gicv3_cpu_init` programs every frame + per-CPU ICC/handler (`pe_gicv3.c:285-329`), called only via boot-guarded `PE_init_platform(TRUE)` (`arm_init.c:633-644`). Frame lookup: full TYPER-affinity → low-24 → Aff0-index fallback (`pe_gicv3.c:242-283`); SGI encode uses target TYPER affinity (`:331-386`). |
| Reset vector | `start.s:294-312` compares `MPIDR & 0xFF` (or `&0xFFFF` HAS_CLUSTER) against the **full** `cpu_phys_id`. DT `reg` low-32 under HVF is `0x8000000N`, so no secondary ever matches its entry — it parks at `b .` (`start.s:399-400`). |
| FPEN | `common_start` sets `CPACR.FPEN` (`start.s:1203-1205`) before any slave C code; asm-only path before it uses no FP/SIMD. A2e's probe trap does not apply here (watch in round 1 serial). |
| CPU start | `cpu_start` → `PE_cpu_start(cpu_data->cpu_id)` → `IOCPU::startCPU` (`arm64/cpu.c:755`, `IOCPU.cpp:355-365`). No ARM `IOCPU` subclass exists in tree (x86 `ACPICPU::startCPU` is a stub; x86 APs start inside i386 `ml_processor_register`). |
| Registration | `ml_processor_register` (arm64) has no caller; admits `avail_cpus-1` registrations (boot pre-registered in `arm_init.c:374-379`), allocates cpu_data, `processor_init`, sets `cpu_phys_id`/`cpu_id`, `real_ncpus++`. |
| IPI | `cpu_signal_internal` (`cpu_common.c:415-449`): HAS_IPI undefined on virt → `PE_cpu_signal` → empty `IOCPU::signalCPU`. Boot `cpu_id` is unset (0), so the cast target is NULL. Working SGI send exists but unreachable: `ml_cpu_signal` → `pe_gicv3_send_sgi` SGI0 (`machine_routines.c:164-177`), receive via `pe_gicv3_irq_handler` → `cpu_signal_handler`. `ml_cpu_signal_retract` panics on virt. |
| `hw.ncpu` | `RavynDTPlatformExpert::processTopLevel` counts `/cpus` children → `ml_init_max_cpus` (`RavynDTPlatformExpert.cpp:62-94`); sysctl `hw` reads `max_cpus`. Already correct once the loader publishes 4. |
| TLB shootdown | Broadcast `TLBI …IS` (`tlb.h`), no IPI dependency. Per-CPU timer: `cpu_timebase_init(FALSE)` runs for every CPU (`arm_init.c:631`). |

## Round 1 changes (host-built, BULKTEST verdict pending)

1. **Reset-vector match** (`osfmk/arm64/start.s`, guarded ravyn
   comment): mask `cpu_phys_id` to the same affinity levels `x0`
   holds (`&0xFF`, `&0xFFFF` under HAS_CLUSTER) before `cmp`. Full
   affinity stays in `cpu_phys_id` for PSCI/SGI consumers.
2. **Accessors** (`osfmk/arm64/machine_routines.c` + decl in
   `osfmk/arm/machine_routines.h`, `__arm64__`-guarded):
   `ml_get_cpu_phys_id(log_id)` over `cpu_phys_ids[]`;
   `ml_set_boot_cpu_id(id)` sets boot `cpu_id`/`cpu_phys_id`
   (arm_init leaves both unset). `ml_cpu_signal_retract`: GICv3
   no-op return (SGI is immediate; nothing to retract).
3. **Secondary IRQ init** (`osfmk/arm/arm_init.c`): `else` branch
   for non-boot CPUs calls `pe_gicv3_cpu_init()` when
   `gGicPresent` — per-CPU ICC init + handler install; all-frame
   redistributor programming is idempotent.
4. **CPU objects + bring-up** (`RavynDTPlatformExpert.h/.cpp`,
   ravyn files only): new `RavynDTIOCPU : IOCPU`.
   `startCPU` = `pe_psci_cpu_on(phys, ml_static_vtop(LowResetVectorBase), 0)`
   (reset_vector locates cpu_data and calls cpu_start's handler);
   `signalCPU` = `ml_cpu_signal(ml_get_cpu_phys_id(target))` when
   GIC present (deferred forwards here, immediate delivery);
   boot object calls `ml_set_boot_cpu_id`. Expert `startSMPs()`
   (called from `start` after `registerService`): logs
   `SMP cpus=… boot=… psci=… hw.ncpu=…`, creates/starts one object
   per DT cpu under the `/cpus` nub, registers secondaries via
   `ml_processor_register` (interrupts off across the loop, the
   ACPICPU x86 pattern), then `processor_start` each.
   No-ops entirely for `-smp 1` / no PSCI.
5. **Ladder** (`tools/tests/A64-ladder.sh`): `LADDER_SMP` env
   (default 1) → qemu `-smp N`; conditional rung R10 (every
   `arm_cpu_init(): cpu N online` line) only when `N>1`. R1–R9
   patterns untouched.

Loader unchanged this round: enumeration is already scan-driven;
the publish cap 4 equals this kernel's `CPU_COUNT` (raise together).

## Portability notes / remaining assumptions

- Loader `reg` synthesis (`(boot & ~0xff)|i`) assumes one cluster
  with contiguous Aff0 — true for QEMU virt and single-cluster
  hardware; multi-cluster real hardware needs per-CPU MPIDR
  discovery (EFI MP services), not available in the loader today.
  Kernel-side consumers are affinity-driven (PSCI masked retries,
  TYPER-affinity SGI encode, reset mask), so correct DT affinities
  make it work unchanged on clustered parts (HAS_CLUSTER builds).
- GICR Aff0-index fallback retained in `pe_gicv3.c`: under HVF the
  guest MPIDR Aff3 differs from QEMU GIC affinities, so full-32
  match can miss where low-24 (Aff0–Aff2) already matches; the
  fallback only fires when even low-24 TYPER matching fails.
- `haltCPU` is a no-op (no PSCI CPU_OFF): CPUs are never
  hot-removed on the boot-to-login path; suspend/hotplug out of scope.
- x86_64 SMP paths untouched (ACPICPU, i386 `ml_processor_register`);
  shared-file edits are `__arm64__`-guarded or in arm64-only files.

## Boot rounds

Round 1 filed in `fleet/test-requests/A2g.md`: build (karm64) + kc
emit + stage pair, ladder `-smp 4` (expect R1–R10 PASS, `login:`),
then `-smp 1` regression (expect R1–R9, no R10).

### Round 1 result (BULKTEST cycle224, read 2026-12-11)

- Boot A `-smp 4`: rc1 (R10 fail only), 7 s to `login:`, R1–R9 PASS,
  no panic/hang. Secondaries demonstrably ran early bring-up
  (`cpu_start() cpu: 1/2` intact; PSCI/`pe_gicv3` fragments for
  1/2/3 in serial l221–243), but every secondary-side line was
  byte-interleaved with boot prints: `processor_start` returns right
  after the PSCI HVC in `cpu_start`, so boot `IOLog`s race secondary
  `kprintf`s with no lock. R10's intact-line grep found 0.
- Boot B `-smp 1`: rc0, R1–R9 PASS. Key extra fact: the
  `arm_cpu_init(): cpu N online` line is absent even for cpu0 at
  `-smp 1` (also in build15 serial). Cause: the boot CPU enters via
  `arm_init` (`start.s:748`, `start_first_cpu`), never
  `arm_init_cpu` — only secondaries call it. R10 as first written
  could never pass for cpu0 on any build.

### Round 2 changes (from cycle224)

1. **Staggered bring-up + readback evidence**
   (`RavynDTPlatformExpert.cpp`): secondaries start one at a time;
   after each `processor_start` the boot CPU polls a per-CPU online
   flag (`ml_cpu_is_online`, set by `arm_init_cpu` just before
   `slave_main` via `ml_cpu_set_online`, `osfmk/arm64/machine_routines.c`
   + decl in `osfmk/arm/machine_routines.h`, `__arm64__`-guarded),
   then sends SGI0 and polls the target's per-CPU receive counter
   (`pe_gicv3_sgi_count`, incremented in `pe_gicv3_irq_handler`,
   `pexpert/arm/pe_gicv3.c`). Boot CPU prints
   `RavynDTPlatformExpert: cpu N online=<0|1> sgi=<0|1>` per CPU
   (boot CPU self-test included, also at `-smp 1`). Bounded waits
   (5 s online / 2 s SGI): a dead CPU logs `online=0` and boot
   continues — never a hang. At most one CPU prints during each
   wait window, so secondary lines should now also survive intact.
2. **Ladder R10 revised** (`tools/tests/A64-ladder.sh`): requires
   `online=1` readback for cpu 0..N−1 and `sgi=1` for cpu 1..N−1.
   Stricter than the original pattern (flag + delivered IPI, not a
   print), and the only form cpu0 can satisfy. R1–R9 untouched.

Portability: online flag/SGI counter are indexed by logical cpu id
(`ml_get_cpu_number` on MPIDR low32, Aff0 fallback in pe_gicv3);
waits use `mach_absolute_time` + `gPEClockFrequencyInfo`
(`mach_timebase_info()` is user-only, `#ifndef KERNEL`) with
`yield`/`pause` hint guards. No QEMU addresses/counts added;
CPU count still comes from the DT `/cpus` enumeration.

### Rounds 2–5 (BULKTEST cycles 279/282/294; round 5 filed)

- **Round 2 (cycle279)**: staggered bring-up works — `online=1`
  intact ×4, `arm_cpu_init` secondary lines intact ×3, R1–R9 PASS
  both boots — but SGI echo to secondaries never acked (`sgi=0`;
  cpu0 self-SGI worked). Build17 kernel `8e9a4d1a…`, kc `eeb8be33…`.
- **Round 3 (cycle282)**: diagnostics split the failure — per-CPU
  timer counter `tim>0` on every secondary (handler/DAIF alive),
  SGI global/boot deltas 0 (dies in routing/encoding, resends
  q250 ms ×2 s no help). Build18 `96f783f8…` / kc `5b799242…`.
- **Round 4 (cycle294)**: encoding sweep in the boot probe —
  var0 production (TYPER-derived) dead, **var1 plain-Aff0 acked
  uniformly** (`sgi=1 var=1` cpu1–3), TYPER dump: frame N affinity
  `0xN00000N` (Aff3=N — QEMU/HVF quirk; kernel's TYPER-full encode
  sent Aff3=N and never routed). **FULL LADDER R1–R10 PASS at
  `-smp 4`** (rc0, `login:` 8 s), `-smp 1` R1–R9 PASS. Build19
  `5aba172a…` / kc `9b6699e0…`.
- **Round 5 (cycle299)**: winner baked into production
  `pe_gicv3_send_sgi`: Aff0–Aff2 from matched TYPER affinity, Aff3
  zeroed (`aff &= 0x00ffffff`). Identical to spec on Aff3=0
  hardware; multi-group (Aff3≠0) hardware is the documented
  limitation (same single-group assumption as loader `reg`
  synthesis). **FULL PASS**: Boot A `-smp 4` rc0, 9 s to `login:`,
  R1–R10 PASS, evidence `sgi=1 var=0` uniform (production
  `ml_cpu_signal` encode acks first try — scheduler path proven);
  Boot B `-smp 1` R1–R9 PASS rc0. Build20 `a18b2a32…` / kc
  `fcc830b9…` (emit ALL_OK, `out/arm64-A2g/emit-r5.log`).

Goal state: real arm64 kernel boots `-smp 4` to `login:` with all
CPUs online (`hw.ncpu=4` in the SMP summary line; per-CPU online
flag + SGI ack readback ×4), R1–R9 green at `-smp 1`, R10 green at
`-smp 4` twice (r4 probe var1, r5 production var0). x86_64
counterpart read-check: `RavynDTPlatformExpert.cpp` is listed only
in `iokit/conf/files.arm64`; `pe_gicv3.c` is whole-file
`__arm64__`-guarded; new `machine_routines.h` decls are
`__arm64__`-guarded in the ARM-only header; x86 SMP paths
(ACPICPU, i386 `ml_processor_register`) untouched.

Host build notes (round 1): first build failed on `pe_gicv3.h` /
`pe_psci.h` visibility (pexpert-private headers not exported to
osfmk/iokit) — fixed with local `extern` decls matching
`machine_routines.c` precedent; second failed at link on C++
mangling of `pe_psci_*` (now `extern "C"`). Final: BUILD-EXIT=0
(`out/arm64-A2g/build-r3.log`), kernel `c21ed3ab…` (10879640 B,
sysroot-arm64), kc emit ALL_OK (`out/arm64-A2g/emit-r1.log`),
scratch kc `a6616d71…` (14663680 B, `out/arm64-A2g/kernelcache-r1`).
Staging + boots are BULKTEST's per the request.
