# Lane A2f — arm64 loader DT fix (A1d interrupt properties + A7 §5 pci node)

Owner: lane A2f. Owns `tools/bootloader/uefi_stub_arm64.c` DT builder,
loader build glue, BOOT-CONTRACT.md §6 (DT only, co-owned with A2e), this
doc. Not: GIC probe / `pe_gicv3.c` (A2e), kernel (A1e/A1d), kernelcache
(A6c). Boots are BULKTEST-only (`fleet/test-requests/A2f.md`).

## Root cause (A1d, verified in IODeviceTreeSupport.cpp)

Kernel reaches R5, then floods `unexpected …IODeviceTreeSupport.cpp:547`
inside `IODeviceTreeAlloc` (`IODTMapOneInterrupt`). The loader DT's
`uart0`/`timer` had no `interrupt-parent`, and `interrupt-controller`
had no `#interrupt-cells`/`#address-cells`/`AAPL,phandle`. The parent
walk (`IODTFindInterruptParent`) reached `arm-io` — neither a controller
nor an interrupt-map bridge — and never advanced: infinite loop.
`AddPHandle` registers a node as an interrupt parent only with BOTH
`#interrupt-cells` and `AAPL,phandle` (`gIODTPHandleKey="AAPL,phandle"`).
Exact fix spec: Docs/arm64/A1d.md "Exact change for A2e".

## Change (uefi_stub_arm64.c, build_device_tree)

- `interrupt-controller`: props 4→7. Added `wprop_u32("#interrupt-cells",1)`,
  `wprop_u32("#address-cells",0)`, `wprop_u32("AAPL,phandle",1)`.
  `#interrupt-cells=1` matches the loader's 1-cell interrupt encoding
  (uart0 {33}, timer {30,27,26,29}).
- `uart0`: props 5→6. Added `wprop_u32("interrupt-parent",1)`.
- `timer`: props 4→5. Added `wprop_u32("interrupt-parent",1)`.
- `chosen`: props 3→4. Added `firmware-version="ravynOS BOOTAA64"`
  (consumer: `pe_init.c:445` on `/chosen`; value is the loader's own
  string, no hardware fact guessed).
- New root child `pci` (root children 4→5), per A7.md §5 exactly:
  `name="pci"`, `compatible="pci-host-ecam-generic"`,
  `reg={0x4010000000,0x10000000}` (ECAM; exact for `-m 2G`,highmem=on,
  A7 §1, probe-proved cycle73), `mmio32-reg={0x10000000,0x2eff0000}`,
  `pio-reg={0x3eff0000,0x10000}`, `interrupt-controller-name=
  "interrupt-controller"`, and `interrupt-map` in the ravyn 5×u64
  encoding RavynPCIECAMBridge parses (`{bus,dev,fn,pin,GIC INTID}`):
  slots 0-7, fn0, pins 1-4, INTID `35+((pin-1+dev)%4)` per QEMU
  `create_pcie_irq_map` (A7 §5) — AHCI dev2 fn0 pin1 = INTID 37.
  No `mmio64-reg`: A7 §7 INFO_NEEDED (exists only if host PA reaches
  0x8000000000); bridge treats absent as no MMIO64 range.

BOOT-CONTRACT.md §6 updated for all of the above.

## Host verification (no QEMU; bulk-code-writing lane)

- DT emission extracted verbatim from uefi_stub_arm64.c into a host
  harness (`out/arm64-A2f/dt_dump_gen.py`) and walked: ALL PASS —
  root 5 children; uart0/timer `interrupt-parent=1`; GIC
  `#interrupt-cells=1/#address-cells=0/AAPL,phandle=1`; pci
  reg/mmio32/pio exact; interrupt-map 32 entries incl `<0 2 0 1 37>`
  (entry 8); chosen `firmware-version` present. Full dump:
  `out/arm64-A2f/dt-dump.txt`. (A2e's round-3 lesson applied: the
  harness compiles the real C builder, not a python re-derivation.)
- `BOOTAA64.EFI` rebuilt under buildlock via
  `tools/bootloader/build-arm64.sh`: BUILD-EXIT=0 (log
  `out/arm64-A2f/build-loader2.log`, 2026-12-11 12:35 IST, 16384 B,
  PE32+ Aarch64); `strings` on the binary shows all new prop names.
- Guest proof pending BULKTEST (`fleet/test-requests/A2f.md`): build3
  A1d kernel + new loader, ladder x2. Expected: `ABSTUVWXYZ012345P6`
  then RavynDTPlatformExpert probe/start markers, no :547 flood;
  highest rung ≥R6 (still waiting for root device) once matching
  completes. A7 side: `dt_pci=1` in the PCIe probe + bridge INTID log.

## Handoffs

- BULKTEST: boot per fleet/test-requests/A2f.md (build3 kernel is
  already staged in sysroot-arm64; only the loader changed).
- A2e: none — loader DT untouched by A2e since Dec 10 (mtime checked
  before each edit 2026-12-11). SMP/GIC probe lane unaffected.
