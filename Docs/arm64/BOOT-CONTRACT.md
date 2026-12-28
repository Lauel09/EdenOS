# arm64 boot contract (QEMU virt) — owned by lane A2

Machine: `qemu-system-aarch64 -M virt,gic-version=3,highmem=on -accel hvf
-cpu host -m 2G`, EDK2 AArch64 firmware (`edk2-aarch64-code.fd`).
All other lanes: propose changes in your own `Docs/arm64/<lane>.md`; A2 merges here.

## 1. Firmware / loader image

* Loader: `tools/bootloader/BOOTAA64.EFI` (PE32+, machine AArch64, subsystem
  EFI application), built by `tools/bootloader/build-arm64.sh` from
  `uefi_stub_arm64.c` + `xnu_handoff_arm64.S`. Entry symbol `EfiMain` in
  x0=image handle, x1=SystemTable (AAPCS64; `EFIAPI` empty on AArch64).
* ESP layout (FAT volume firmware mounts):
  `\EFI\BOOT\BOOTAA64.EFI`, kernel `\EFI\KERNEL` (arm64 Mach-O, tried in order
  `\EFI\KERNEL`, `\BOOT\KERNEL`, `\EFI\KERNEL.ELF`), boot-args file `\boot-args`
  (ASCII tokens, appended to built-in CommandLine), black box `\ravyn\loader.log`,
  `\EFI\DTB` (optional; flattened device tree blob the loader tries only after a
  DeviceTreeTable/config miss and an fw_cfg miss; staged by
  `mkimage --format real --dtb FILE`; absent = current behaviour byte-identical).
* Loader-only mode (no kernel payload): prints `[loader] ...` lines to PL011
  UART0 + ConOut mirror, appends black box to `\ravyn\loader.log`, prints
  `RAVYNOS-LOADER-OK64`, returns to firmware. Never hangs silently.

## 2. Serial console (loader and kernel)

On QEMU virt the PL011 UART0 is at physical `0x09000000`, size `0x1000`,
SPI IRQ 33; that address is now only the documented last-resort fallback.
Lane X3: the loader discovers the console UART from the firmware (ACPI
SPCR, or a firmware FDT `arm,pl011` node) before its first log line and
drives it MMIO-direct only when it is a PL011/SBSA UART (DR=base+0x00,
FR=base+0x18; TXFF bit5 poll, 115200 8n1 via IBRD/FBRD for 24.0005 MHz
UARTCLK assumed by EDK2/QEMU — the loader does not reprogram baud unless
FR indicates PL011; QEMU default works). Kernel `kprintf` reaches it only
through the guarded PL011 backend in `pexpert/arm/pe_serial.c`
(`RAVYN_QEMU_VIRT`, §6) and only when the `debug` boot arg has `DB_KPRT`
(0x8, `kern/debug.h:456`): default CommandLine therefore contains
`debug=0x8`.

## 3. Kernel image handoff

* Payload: Mach-O 64, `CPU_TYPE_ARM64` (0x0100000C), `MH_EXECUTE`/`MH_FILESET`.
  Loader copies every `LC_SEGMENT_64` with `filesize>0` (and zeroes bss tail)
  to physical `vmaddr - virtBase + physBase`, slide 0 (`__PAGEZERO`,
  vmaddr 0/filesize 0, is skipped — including its 4 GiB vmsize would
  balloon the span; found by stub-kernel boot 2026-12-10). `virtBase` = `__TEXT`
  vmaddr of the file; `physBase` = loader-chosen conventional-RAM base,
  2 MiB aligned, at/above `0x50000000`, clear of firmware/runtime regions
  (chosen from the live EFI memory map, never assumed).
* Entry: physical address of `_mh_execute_header + (_start - _mh_execute_header)`
  i.e. Mach-O entry computed from segment mapping; XNU `start.s` `_start`
  branches to `start_first_cpu` (`osfmk/arm64/start.s:358-360`).
  Entry source: `LC_MAIN.entryoff` (file offset) when present; otherwise
  `LC_UNIXTHREAD` (flavor `ARM_THREAD_STATE64`=6, `pc` at command+272 —
  `mach-o/loader.h` thread_command, `mach/arm/_structs.h:104-111`;
  verified on `kernel.release.bcm2837`: cmdsize 288, count 68,
  pc=0xfffffff0071d9488 in `__TEXT_EXEC`) converted VM→file offset via
  its segment. (Lane A2d addendum: XNU kernels carry LC_UNIXTHREAD
  only; LC_MAIN-only parsing refused the real kernel.)
* Register/EL state at jump: EL1 (UEFI AArch64 level), interrupts masked
  (loader `msr daifset`), MMU as firmware left it (identity map — `start.s`
  reads boot_args phys before building its own tables), **x0 = physical
  address of `boot_args`**, sp = loader boot stack top (64 KiB, high RAM;
  kernel replaces it immediately). Other regs unspecified.
* `ExitBootServices` discipline (UEFI 2.x): black box flushed to ESP and final
  `GetMemoryMap` immediately before the call; retry once with fresh key on
  `EFI_INVALID_PARAMETER`; no boot-services touched after success.

## 4. `boot_args` (loader → kernel), arm64 layout

Source: `Kernel/xnu/pexpert/pexpert/arm64/boot.h:57-71` (Apple). Offsets:

| field | off | size | value |
|---|---|---|---|
| Revision | 0 | 2 | 1 (`kBootArgsRevision`) |
| Version | 2 | 2 | 2 (`kBootArgsVersion2`, adds bootFlags) |
| virtBase | 8 | 8 | `__TEXT` vmaddr (slide 0) |
| physBase | 16 | 8 | loader load phys of `__TEXT` |
| memSize | 24 | 8 | bytes from physBase to end of RAM (see §5) |
| topOfKernelData | 32 | 8 | phys end of boot-data window (§5) |
| Video | 40 | 48 | GOP linear framebuffer when one exists (lane X3/A12: display=1, depth 32, pitch and geometry from the protocol), else all zero (`PE_init_platform` tolerates zero display → text mode, `pexpert/arm/pe_init.c:458-462`) |
| machineType | 88 | 4 | 0 (unused by arm pexpert today) |
| deviceTreeP | 96 | 8 | phys addr of Apple DT (§5) |
| deviceTreeLength | 104 | 4 | DT bytes |
| CommandLine | 108 | 608 | `-v debug=0x8` + ESP `\boot-args` tokens, NUL-terminated |
| bootFlags | 720 | 8 | 0 |
| memSizeActual | 728 | 8 | sum of usable EFI RAM descriptors (A2e; was `ram_end − 0x40000000`, A1c proposal 2) |

Struct size 736. Loader keeps `_Static_assert`s in
`tools/bootloader/handoff_layout_arm64.h` generated from this header's offsets
(checked against a host probe, same method as `tools/tests/E6-layout.sh`).

### 4.1 ravyn handoff extension (lane X3)

Immediately after the Apple `boot_args` (at boot_args + 736, inside the
4 KiB boot_args region; the boot-data window is zeroed first), the loader
writes a 24-byte extension (`Kernel/xnu/pexpert/pexpert/arm64/ravyn_handoff.h`,
mirrored by `_Static_assert`s in the loader):

| field | off | size | value |
|---|---|---|---|
| magic | 0 | 4 | `0x48564152` ("RAVH") |
| version | 4 | 4 | 1 |
| early_uart_pa | 8 | 8 | console UART physical base discovered from firmware (SPCR/FDT), fallback `0x09000000` |
| fw_source | 16 | 4 | bit0 firmware FDT, bit1 ACPI, bit2 fabricating fallbacks |
| reserved | 20 | 4 | 0 |

`start.s` `RAVYN_HANDOFF_INIT` reads it into `ravyn_early_uart_pa` before
the first early-trace character; magic 0 (older loader) keeps the previous
behaviour.
## 5. Memory placement owned by the loader

Layout (all physical, slide 0): `[physBase, kernel_end)` Mach-O segments,
then page-aligned boot-data window: DT (64 KiB cap) at window+0,
`boot_args` (4 KiB) at window+0x10000. `topOfKernelData` = window end,
page aligned. This matters: `start_first_cpu` writes its bootstrap page
tables at `topOfKernelData` (4 pages per map, `start.s:679-755`), so the
window end must be free RAM and the DT/boot_args (read before/through those
tables via the V=P map over `memSize`) must sit below it.
`memSize = ram_end - physBase` where `ram_end` is the top of usable RAM from
the EFI map (conventional + loader/boot-services, runtime excluded);
`memSizeActual` = sum of usable RAM. Window+kernel must fit below `ram_end`;
loader refuses (specific `[loader] ERROR:` line) rather than truncating.

## 6. Apple device tree (DT) published by the loader

Format: Apple flattened DT (`pexpert/pexpert/device_tree.h:69-83`): node =
`{u32 nProperties, u32 nChildren}`, then properties `{char name[32], u32 length,
value padded to 4}`, then children recursively. On arm64 consumers cast values
to `uintptr_t*` (8-byte cells): `reg`/`ranges` are **pairs of u64**
`{addr, size}`, not FDT 4-cell tuples.

Lane X3: every address, count and interrupt number below is now discovered
from the firmware the loader actually runs on -- a firmware FDT merged by
fact, or ACPI (MADT -> cpus + GICD/GICR, GTDT -> timer, SPCR -> serial,
MCFG -> PCI ECAM) -- with the QEMU virt values listed here as the last
logged fallback only (Docs/X3.md has the per-fact table). The bullets
below describe the QEMU virt values.

Root: `name=""`,
`compatible="qemu-virt"`, `model` = QEMU guests get the short
`EdenVM1,1` identifier; real PCs use the firmware FDT root model (else
FDT compatible, else SMBIOS Type 1 product/manufacturer), and only if
none is available fall back to `GenericPC1,1`; lane A2h — compatible
stays the expert match key, model carries board identity for
hw.model); children:

* `chosen`: `name="chosen"`, `boot-args` (same string as CommandLine, +NUL),
  `random-seed` (64-byte blob, `pexpert/gen/pe_gen.c` zeroes in place),
  `firmware-version` = `"EdenBoot BOOTAA64"` (lane A2f; read on `/chosen`
  by `pe_init.c` into `firmware_version`, printed as the iBoot line),
  `memory-map`: `name="memory-map"` only in v1 (no booter kexts on arm64).
* `product`: `name="product"`,
  `product-name` = readable machine name (`"EdenOS Virtual Machine"` on
  QEMU; on real PCs SMBIOS Type 1 manufacturer + product, else the FDT
  model, else `"Generic PC"`); read by System Information through
  `IODeviceTree:/product`.
* `cpus`: `name="cpus"`; child `cpu@0` … `cpu@n-1` (n = GICR frames the
  loader finds by TYPER.Last scan, scan cap 8 / fallback 1 — lane A2d, §8;
  published nodes capped at 4, lane A2e per A1c proposal 1: kernel
  `CPU_COUNT`=4 in the BCM2837 build; `redist_size` still publishes the
  full scan so `pe_gicv3` programs every frame):
  `name="cpu"`, `state="running"` on boot CPU (`"idle"` others), `reg` =
  MPIDR_EL1 affinity of that CPU as u64. Lane X3: firmware MPIDRs come
  first (MADT GICC entries, or firmware FDT `cpu` node `reg`); when
  firmware describes none, the boot CPU is real and the others are
  `(boot_mpidr & ~0xff) | i` sequential aff0 (PROVISIONAL, logged
  fallback, §8),
  `timebase-frequency` u64 = `CNTFRQ_EL0` read by loader on boot CPU,
  `clock-frequency` u64 = same (generic timer is the timebase on virt).
  `pe_identify_machine.c:110-200` reads exactly these names.
* `psci` (root child, lane A2d): `name="psci"`,
  `compatible="arm,psci-0.2"`, `method="hvc"` (QEMU virt conduit;
  confirm from SMP probe PSCI_VERSION/CPU_ON returns).
* `arm-io`: `name="arm-io"`, `device_type="qemu-virt-io"`,
  `ranges` = `{0, 0}` (soc base phys 0; children use absolute reg addrs).
  Guarded kernel code (§7) treats base 0 as valid for this platform.
* `uart0` (child of `arm-io`): `name="uart0"`, `compatible="arm,pl011"`,
  `reg={0x09000000, 0x1000}`, `interrupts` u32 = 33 (SPI; PPI/SPI numbering
  left to GIC glue, §7), `interrupt-parent` u32 = 1 (phandle of the
  `interrupt-controller` node; lane A2f per A1d.md — without it
  `IODeviceTreeAlloc`'s interrupt pass loops forever).
  Kernel finds it via `boot-console` alias property:
  loader also sets root child `boot-console` … see §7 note.
* `interrupt-controller` (child of `arm-io`, GICv3): `name=
  "interrupt-controller"`, property `interrupt-controller="master"`,
  `compatible="arm,gic-v3"`, `#interrupt-cells` u32 = 1,
  `#address-cells` u32 = 0, `AAPL,phandle` u32 = 1 (lane A2f per
  A1d.md: `AddPHandle` registers a node as interrupt parent only with
  both `#interrupt-cells` and `AAPL,phandle`),
  `reg={0x08000000,0x10000, 0x080A0000, redist_size}`
  (4×u64; redist frame = 0x20000 per CPU: 0x10000 RD + 0x10000 SGI.
  Lane A2d: loader scans GICR_TYPER.Last at runtime (per-frame serial
  log) and publishes frames_found×0x20000, fallback 0x20000.
  Lane A2e: base corrected 0x08010000 → 0x080A0000 — the former is the
  GICv2 CPU-interface region in current QEMU virt memmap (QEMU 11.1.3
  binary memmap table; HVF boot log: redistributor 0 at 0x80a0000,
  ITS at 0x8080000); cycles ≤12 read GICC_BPR/RPR=0 there and writes
  dropped, which presented as TYPER/WAKER=0.)
* `timer` (child of `arm-io`): `name="timer"`, `device_type="timer"`,
  `compatible="arm,armv8-timer"`, `interrupts` = PPIs {30,27,26,29} (EL1 phys,
  EL1 virt, EL2 phys, EL2 virt — ARM ARM generic timer PPI ids),
  `interrupt-parent` u32 = 1 (lane A2f per A1d.md, as `uart0`).
* `pci` (root child, lane A2f per A7.md §5): `name="pci"`,
  `compatible="pci-host-ecam-generic"`, `reg` = ECAM u64 pair
  `{0x4010000000, 0x10000000}` (exact for `-m 2G`, `highmem=on`, A7.md §1),
  `mmio32-reg` = `{0x10000000, 0x2eff0000}`, `pio-reg` =
  `{0x3eff0000, 0x10000}` (ravyn u64-pair props; no `mmio64-reg` —
  runtime-dependent, A7 §7), `interrupt-map` = ravyn 5×u64 entries
  `{bus, dev, fn, pin, GIC INTID}` for slots 0-7 fn0 pins 1-4 with
  INTID `35 + ((pin-1+dev) mod 4)` (AHCI dev2 fn0 pin1 = 37),
  `interrupt-controller-name="interrupt-controller"`. Root child (not
  under `arm-io`) so `processTopLevel` publishes the nub the
  `RavynPCIECAMBridge` personality matches (`IONameMatch pci`).

## 7. Kernel-side platform glue (A2, guarded `RAVYN_QEMU_VIRT`)

Board numbers live in `pexpert/arm64/QEMU_VIRT.h` (new, ravyn file) behind
`ARM64_BOARD_CONFIG_QEMU_VIRT`: `ARM_ARCH_TIMER`, `CPU_COUNT` static max 8
(runtime count from DT), no KTRR/CTRR. Page size is A1's build-config choice —
loader is page-size agnostic: it only copies bytes and jumps.
`pexpert/arm/pe_serial.c`: PL011 backend (`DR/FR` offsets above, TXFF/RXFE
poll) compiled under `__arm64__` and registered at runtime when
`compatible="arm,pl011"` — so a BCM2837-config kernel (A1's current build)
also prints on virt. `serial_init` soc-base-zero bail and
`pe_identify_machine` early return are bypassed at runtime when arm-io
`device_type="qemu-virt-io"` (ranges `{0,0}`, absolute addresses).
Interrupts/timer (landed lane A2b, `pexpert/arm/pe_gicv3.c`, runtime
DT-selected): `pe_arm_map_interrupt_controller` soc-base-0 bypass when
`device_type="qemu-virt-io"` maps GICD/GICR from DT `reg` and inits the
distributor (GICD_CTLR ARE|EnableGrp1NS|EnableGrp1S — QEMU DS=1 merges
groups; all Group1, Group0/FIQ unused). Per-CPU `pe_gicv3_cpu_init` wakes
the CPU's redistributor frame (matched by MPIDR affinity vs GICR_TYPER),
enables the DT timer PPI + SGIs 0-15, inits the ICC CPU interface
(SRE on, EOImode=0, PMR=0xff, IGRPEN1 on), and registers
`pe_gicv3_irq_handler` via `ml_install_interrupt_handler` (the
`sleh_irq` dispatch). Handler: ICC_IAR1_EL1 ack loop, timer PPI ->
`rtclock_intr(TRUE)` (mirrors `sleh_fiq`), SGI -> `cpu_signal_handler()`,
EOI via ICC_EOIR1_EL1+ICC_DIR_EL1. `ml_init_timebase` gets NULL tbd ops
so the decrementer is the `ml_set_decrementer` CNTP_TVAL_EL0 fallback;
timebase is CNTPCT_EL0 at DT timebase-frequency (= CNTFRQ_EL0). SGIs for
SMP: `pe_gicv3_send_sgi` (ICC_SGI1R_EL1); `ml_cpu_signal`/PSCI wiring is
SMP-lane follow-up. Probe proof: `tools/tests/A2b-gic-probe.sh`
(Docs/arm64/A2b.md).

A2c addendum (Docs/arm64/A2c.md): every GIC/PL011 MMIO access in
`pe_gicv3.c`, `pe_serial.c` PL011, the GIC probe and the loader goes
through plain single-register `ldr/str [reg]` inline asm (HVF aborts
on pair/writeback/SIMD/scaled MMIO forms — `hvf.c assert(isv)`).
`ml_cpu_signal`/`ml_cpu_signal_deferred` runtime-dispatch to SGI0 via
`pe_gicv3_send_sgi` when `gGicPresent` (HAS_IPI stays undefined;
Apple ACC paths untouched).

A2d addendum (Docs/arm64/A2d.md): `pe_gicv3_cpu_init` wakes and
programs (IGROUPR0/ISENABLER0: timer PPI + SGIs 0-15) EVERY published
GICR frame before per-CPU ICC init — TYPER affinity matching is
unreliable under HVF (guest MPIDR Aff3 differs from QEMU GIC
affinity; cycles5-7 TYPER/WAKER read back 0). `pe_gicv3_send_sgi`
now uses the GICv3-spec ICC_SGI1R_EL1 encoding (TargetList mask
`1<<Aff0[3:0]`, Aff1/Aff2/Aff3 fields); probe validates empirically
(variant serial lines). New `pexpert/arm/pe_psci.c` (PSCI CPU_ON via
DT method, HVC on virt); secondary-start policy remains A1b-owned
(`start.s` reset handler / `arm_init.c` `PE_init_platform` path).

A2e addendum (Docs/arm64/A2e.md): two loader bugs caused cycles ≤12.
(1) `wname()` reused its index after the 32-byte zero loop (`i==32`),
so every DT property name was written as zeroes — probe/kernel
`DTFindEntry` matches could never fire (host sims used a python
builder that masked it; C builder now byte-verified). (2) GICR base
0x08010000 is the GICv2 CPU-interface region on current QEMU; the
GICv3 redistributor region starts at 0x080A0000 (§6). `pe_gicv3.c`
is DT-driven and needed no change. Loader also caps published cpus
at 4 (A1c proposal 1) and derives `memSizeActual` from the EFI map
sum (A1c proposal 2).

## 8. Open items (not guessed)

* SMP cpu enumeration: loader publishes boot CPU (real MPIDR) + sequential
  others; PSCI `CPU_ON` wiring is A1/kernel work. Default test `-smp 1`.
  (A2d: loader GICR TYPER.Last scan publishes n; secondary `reg`
  affinities stay PROVISIONAL — under HVF `-cpu host` guest MPIDR
  reads Aff3=0x80, so the SMP probe also tries plain-Aff0 CPU_ON
  candidates. SGI Aff3 routing variant decided by probe serial:
  variant 1 (Aff3=0, TYPER affinity) routes, Aff3=MPIDR does not.
  A2e/A1c proposal 3: DT `reg` values are the CPU_ON candidate set;
  the kernel truncates them to low 32 bits (`cpu_phys_ids`), so
  CPU_ON targets must use the same truncated IDs — probe tries DT
  values and plain-Aff0 shapes and logs every return.)
  A2e round 10 (probe cycle120, HVF): DECIDED — QEMU PSCI matches
  `target_cpu` against the machine MPIDRs (plain Aff0 0..N), NOT the
  guest-visible MPIDR: CPU_ON(0x80000001..3) returns
  INVALID_PARAMETERS (-2), CPU_ON(0x1) starts the CPU. DT `reg`
  values stay MPIDR-shaped (correct on real hardware / TCG, where
  they equal the machine MPIDRs); PSCI callers must therefore retry
  Aff1-masked then Aff0-only on -2 (`pe_psci_cpu_on` does; the probe
  tries plain Aff0 first). PSCI_FEATURES is 0x8400000A (0x84000001
  is CPU_SUSPEND — rounds <=9 mislabelled it).
  A2g update (Docs/arm64/A2g.md): kernel SMP bring-up landed —
  `RavynDTIOCPU` (arm64 IOCPU) issues PSCI CPU_ON to the low reset
  vector phys with the DT `reg` affinity (masked retries above);
  `start.s` reset_vector now masks `cpu_phys_id` to Aff0 (Aff0+Aff1
  under HAS_CLUSTER) before matching MPIDR, since DT `reg` carries
  all four affinity levels; secondaries init ICC via
  `pe_gicv3_cpu_init` in `arm_init_cpu`; `cpu_signal` reaches
  `signalCPU` → SGI0 (`ml_cpu_signal`). Loader publish cap stays
  4 = BCM2837 kernel `CPU_COUNT` (raise together); loader `reg`
  synthesis remains single-cluster sequential-Aff0 (documented
  assumption, §6).
  A2g round 2 update (cycle224 result): `-smp 4` boots to `login:`
  (R1–R9 PASS, 7 s) with secondaries executing bring-up, but
  secondary `kprintf` lines byte-interleave with boot prints and
  the boot CPU never calls `arm_init_cpu` (enters via `arm_init`),
  so its `cpu N online` line cannot evidence cpu0. Bring-up now
  staggers `processor_start` per CPU and proves online+SGI delivery
  by readback (`ml_cpu_is_online` flag set in `arm_init_cpu`;
  `pe_gicv3_sgi_count` per-CPU SGI counter), printed by the boot
  CPU as `RavynDTPlatformExpert: cpu N online=1 sgi=1`. Ladder R10
  greps that readback (Docs/arm64/A2g.md round 2).
  A2g rounds 3–5 (cycles 282/294): SGI routing under HVF decided —
  redistributor TYPER reports Aff3=N (frame N aff `0xN00000N`) but
  SGI1R routing accepts only Aff3=0 shapes; TYPER-full encode
  (Aff3=N) never routes (tim>0/all=0 proof), plain-Aff0 acked
  uniformly (FULL LADDER R1–R10 PASS `-smp 4`, cycle294).
  `pe_gicv3_send_sgi` therefore encodes Aff0–Aff2 from the matched
  TYPER affinity with Aff3 zeroed — spec-identical where Aff3=0
  (real hardware single-group), documented limitation for
  multi-group Aff3≠0 parts, same assumption class as §6 `reg`
  synthesis.
  X3 update (Docs/X3.md §3): the unconditional Aff3 zeroing is gone.
  `pe_gicv3_cpu_init` detects the HVF mismatch (MPIDR vs GICR_TYPER equal
  in Aff0–Aff2, differing in Aff3), logs
  `pe_gicv3: affinity quirk: MPIDR ... vs GICR_TYPER ...` and sets
  `gGicAffinityQuirk`; `pe_gicv3_send_sgi` always encodes from the target
  frame's TYPER affinity (full Aff0–Aff3, which equals MPIDR on real
  hardware), and drops Aff3 whenever the quirk was detected (the HVF GIC
  model routes plain-Aff0 shapes only; with the quirk active even the
  TYPER Aff3 does not route). Genuine multi-group (Aff3≠0) hardware keeps
  the full spec encoding.
* UARTCLK exact value for baud divisors: QEMU virt PL011 clock is fixed
  24.0005 MHz in device model; EDK2 leaves it initialized — loader does not
  reprogram divisors in v1 (verified by boot log), kernel PL011 init likewise
  leaves EDK2/QEMU defaults. Revisit if garbled.
* `boot-console` DT lookup (`pe_serial.c:920`): `DTFindEntry("boot-console",
  NULL)` semantics (property present on some node). Loader publishes uart0
  node carrying a `boot-console` property (empty string) so the existing
  lookup finds it; verified against `DeviceTree.c` semantics at build time.
* Video: GOP linear framebuffer when the firmware offers one
  (boot_args.Video filled by the loader, lane X3/A12); zero otherwise
  (serial-only bringup).

## Appendix (A4b note, append-only — A2b owns this file)

2026-12-10, lane A4b: the §1 location contract is now wired on all sides.
`tools/mkimage.sh` (`ensure_arm64_loader`), `tools/xnu-boot.sh`
(`--arch arm64`), and `tools/tests/A64-ladder.sh` all treat
`tools/bootloader/BOOTAA64.EFI` as canonical and rebuild it via
`tools/bootloader/build-arm64.sh` when missing or older than
`uefi_stub_arm64.c`/`xnu_handoff_arm64.S`/`build-arm64.sh` (mkimage/xnu-boot
callers hold `coord/buildlock`); mkimage still prefers a loader staged in
the root, and a custom `--loader`/`--no-build` path is reused as found.
`A64-ladder.sh` is the consumer of record for §1–§3 markers: R1
`RAVYNOS-LOADER-OK64`, R2 `\ravyn\loader.log`, R3 `RAVYNOS-KERNEL-LOAD64` —
see `Docs/arm64/A4b.md` §2 for the full rung table. No contract change
proposed. One wart for A2b: `build-arm64.sh` leaves `uefi_stub_arm64.o` in
`tools/bootloader/`.
