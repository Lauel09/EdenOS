# Lane A2h — platform identity (hw.machine/hw.model) + SMP console serialization

Successor of A2g (SMP) / A3e (interactive login R11/R12). Owner: loader
(tools/bootloader arm64), RavynDTPlatformExpert, pexpert/arm serial +
kprintf, osfmk console locking, ladder R11/R12 rungs, BOOT-CONTRACT §6,
this file. Boots: BULKTEST only (`fleet/test-requests/A2h.md`).

## Start state (A3e cycle310)

R11 PASS smp1+smp4; R12 fails only `uname`: `hw.machine` EINVAL.
On smp4 the literal `Serial keyboard started` is byte-garbled away
(count 0 vs smp1 count 1) while typed input works — concurrent-CPU
console interleave (same class as A2g R10 cpu3 garble).

## Audit (host-verified, file:line)

### hw.machine/hw.model chain

- `uname()` HW_MACHINE/HW_MODEL: `bsd/kern/kern_mib.c:297-310`
  (EINVAL when PEGet*Name fails) via `PEGetMachineName/ModelName`
  (`iokit/Kernel/IOPlatformExpert.cpp:887-904`) →
  `gIOPlatform->getMachineName/getModelName`.
- Inherited `IODTPlatformExpert::getMachineName` reads DT root
  `model` (`IOPlatformExpert.cpp:1663-1677`); `getModelName` reads
  `compatible`, first/ASIS stripped of `AAPL,` (`:1626-1660`). Loader
  DT root published only `name`+`compatible` (`uefi_stub_arm64.c`
  build_device_tree) → machine name false → EINVAL.
- Host Mac probe (this machine): `hw.machine=arm64`,
  `hw.model=Mac16,13`; host DT root `model="Mac16,13"`,
  `compatible="J715AP","Mac16,13","AppleARM"` (ioreg
  IOPlatformExpertDevice). So on Apple arm64 the expert overrides:
  machine = arch token `arm64`, model = DT `model` (NOT first
  compatible element, which would give `J715AP`). Inherited roles
  are exactly backwards for this DT.
- x86_64 mirror: `ACPIPlatformExpert::getMachineName` returns
  `"x86"` (`Kernel/Extensions/IOACPIFamily/ACPIPlatformExpert.cpp:1313-1316`),
  `getModelName` returns the CPU brand/model string (:1318-1328).
  Same uname shape (`Darwin host ver ... x86|arm64`) on both arches.
  x86_64 path untouched by this lane (read-verified).

### Console interleave

Two producers write the PL011 under different locks:

1. `kprintf` (`pexpert/arm/pe_kprintf.c:99-115`, kprintf_lock) →
   `PE_kputc = serial_putc_crlf` → `uart_putc` direct
   (`pe_serial.c:1200-1210`, unlocked per char).
2. Ring drain for IOLog/printf (`osfmk/console/serial_console.c`
   `console_write`/`cnputc` → `console_ring_try_empty` →
   `_cnputs`, under `cnputc_lock` hw_lock) → cons_ops putc →
   same UART. Drain emits in bounded chunks with early returns
   (`MAX_INT_DISABLED_FLUSH_SIZE`, read-lock contention delay), so
   fragments interleave at chunk granularity — matches the observed
   word-swapped garble (A2g cycle224, A3e cycles 309/310).

`RAVYN_LATE_PUTC` (ravyn_early_trace.h) also writes PL011 directly,
but all post-init call sites run on the boot CPU before SMP start
(PE_init_kprintf, expert probe/start) — assessed not a contributor
to the bsd_init-time garble; left lock-free (pre-init requirement).

## Changes

1. **Loader** (`tools/bootloader/uefi_stub_arm64.c`):
   - DT root gains `model` from the firmware's own description:
     UEFI DeviceTreeTable config entry (GUID
     B1B621D5-F48F-4046-A145-BA6FD3DE666D, UEFI spec) FDT root
     `model`, else FDT `compatible` first string, else generic
     `ravynOS ARM64`. Bounded big-endian FDT walk (magic/totalsize/
     token guards), strings copied to static buffers before
     ExitBootServices; source + value logged (`DT root model=...
     (source ...)`). Root `compatible` stays `qemu-virt` — it is
     the RavynDTPlatformExpert IONameMatch key (CompareKey accepts
     compatible or model, `IODeviceTreeSupport.cpp:990-992`), and
     firmware strings must not silently unmatch the expert.
   - Default cmdline gains `serial=3` (OUTPUT|INPUT), mirroring the
     x86_64 loader default (`uefi_stub.c`, UART-gated there; here
     the loader always publishes a PL011 uart0, so the gate holds
     by construction). A3e finding 1 closed.
2. **RavynDTPlatformExpert** (`iokit/Kernel/RavynDTPlatformExpert.{h,cpp}`,
   ravyn files, arm64-only): `getMachineName` returns `"arm64"`;
   `getModelName` returns DT root `model` (provider property),
   falling back to inherited compatible-based name.
3. **Console serialization**: `osfmk/console/serial_console.c`
   `_cnputs` lock factored into exported arch-neutral
   `console_out_lock()`/`console_out_unlock()` (same hw_lock_to
   timeout/break semantics; x86_64 behaviour unchanged, this serves
   as the x86_64 read-verification). Arm `pe_kprintf.c` `kprintf`
   takes `console_out_lock` around `_doprnt_log` on the direct-UART
   path only (`PE_kputc != cnputc`; the cnputc fallback already
   serializes via the drain and must not re-take the lock).
   Ordering: kprintf_lock → cnputc_lock; ring locks → cnputc_lock;
   cnputc_lock is leaf → no cycle. Panic prints bypass via
   `_doprnt(PE_kputc)` (debug.c) as on Apple; debugger-entry breaks
   the lock. Interrupt context: kprintf already runs interrupts-off
   under kprintf_lock; drain chunks are bounded.
4. **Ladder** (`tools/tests/A64-ladder.sh`): R11 gates on the literal
   `Serial keyboard started` again (plus mode-3 + alive42 + driver).

## Portability

- Identity is firmware-discovered (FDT) with a generic fallback;
  no QEMU addresses/strings hardcoded into the identity path
  (`compatible=qemu-virt` is the pre-existing contract match key).
  Expert token `arm64` is arch-true on any ARM64 DT platform,
  mirroring `x86` on ACPI platforms.
- Console lock helpers are arch-neutral; the arm64-only caller is
  in the arm64-only pe_kprintf.c (files.arm64). x86_64 kprintf
  keeps its own locks; its `_cnputs` path is byte-identical in
  behaviour (same lock, same timeout, same loop).
- Remaining assumptions: EDK2 may or may not install a DeviceTree
  config table (loader logs source; fallback covers absence);
  loader PL011_BASE remains the documented virt assumption
  (BOOT-CONTRACT §2/§8).

## Boot rounds

Round 1 filed in `fleet/test-requests/A2h.md`: build (karm64) +
loader rebuild + kc emit/stage, interactive ladder smp1 + smp4.
Expect R1–R12 PASS both; serial shows `DT root model=...`,
`hw.model` non-EINVAL, literal keyboard string on smp4.

### Round 1 result (BULKTEST cycle312, `fleet/test-results/A2h.md`)

Booted pair: kernel `8f56c58e…` + kc `764af711…` (BULKTEST emit
ALL_OK), loader `839f1a4d…`. Both boots: R1–R9 PASS, R10 PASS (smp4,
evidence lines intact ×4 readback), **R11 PASS both with the literal
restored** (smp4 keyboard count 1, first time; c309/c310 were 0).
Guest `uname -m` → `arm64`, `uname -a` → `Darwin … arm64`,
`Invalid argument` count 0 (was ×2), `hw.machine: arm64` in-guest.
**R12 FAIL on driver regex only**: ladder-side missing list empty
(its `^arm64` grep passed); driver `A64-interactive.py:365`
`(?m)^arm64\r?$` rejects the guest's `\r\r\n` UART endings
(BULKTEST byte-verified). Loader took the logged fallback branch
(`no firmware FDT config table` — this EDK2 boot path installs no
DeviceTree config entry), model `ravynOS ARM64`, cmdline carried
`serial=3` twice (loader default + ladder ESP append; harmless,
last-occurrence-wins in `PE_parse_boot_argn_internal`).

Residual interleave (non-gated lines only, early bring-up):
`[ PCI configuratcpu_start() cpu: 3`, `RavynPCIECAMBridpe_gicv3: …`,
stray `b4567` (RAVYN_LATE_PUTC chars from secondaries). Causes:
ring drain emits ≤8-char chunks under cnputc_lock, releasing
between chunks, so a kprintf message can split a long IOLog line at
a chunk boundary (kprintf messages themselves are now atomic);
LATE_PUTC writes unlocked by design (pre-init). Gated lines
(keyboard literal, R10 readbacks, SMP summary) are intact. Full
message-level IOLog atomicity would need the drain to hold
cnputc_lock across a whole enqueued message (ring has no message
boundaries) — not pursued for cosmetic lines.

Fixes for round 2 (harness only, guest pair unchanged):
driver regex `\r?$`→`\r*$` (host-verified vs `\r\r\n` bytes);
ladder no longer appends duplicate `serial=3` (loader default
covers it; explicit caller `serial=` still wins).

### Round 2 result (BULKTEST cycle315, `fleet/test-results/A2h.md`)

**R1–R12 FULL PASS both boots, rc0** — first full-ladder pass.
Same pair (kernel `8f56c58e…`, kc `764af711…`, no rebuild), harness
fixes verified in tree at boot. Cmdline `serial=3` once both boots;
keyboard literal count 1 both; `interactive.done` R11/R12 PASS both.
One cosmetic note: cpu0's `sgi=` field still interleaved with an
IOPCIDevice print once on smp4 (R10 requires only `cpu 0 online=1`
for the boot CPU by design, ladder:450-457 — PASS is sound; same
residual ring-chunk class as round 1).

Goal state: arm64 boots `-smp 1` and `-smp 4` to interactive login
with R1–R12 PASS; `uname -a` prints `Darwin … arm64`; `hw.machine`
= `arm64`, `hw.model` = DT model (generic fallback logged on this
EDK2 path, `ravynOS ARM64`); console lines that gates depend on are
intact on smp4. x86_64 read-check: serial_console.c helpers are
arch-neutral with identical x86_64 timeout/loop behaviour; arm
kprintf/expert/loader changes are in arm64-only files
(files.arm64) or arm64-only caller sites; x86 paths untouched.

### Round 2 result (BULKTEST cycle315, `fleet/test-results/A2h.md`)

Same staged pair (kernel `8f56c58e…`, kc `764af711…`, loader
`839f1a4d…`, re-verified at launch, no rebuild) + harness fixes
only. **R1–R12 FULL PASS on both boots (rc0)** — first full-ladder
pass. smp1 (dt62s) and smp4 (dt57s): R11 literal intact
(`Serial keyboard started` count 1 both), R12 PASS both
(`uname` arm64-line + Darwin present, `hw.machine: arm64` in-guest),
R10 PASS smp4, cmdline `serial=3` exactly once, `DT root
model=generic fallback (source fallback)` both (EDK2 path installs
no DeviceTree config table; logged fallback taken as designed),
panic=0 both. Residual non-gated interleave unchanged (early
bring-up chunk splits, LATE_PUTC chars; gated R10/R11 lines intact).

### Lane close-out note (combined tree)

The cycle312/315 boots verified the A2h pair as staged then. The
shared checkout has since also gained lane X2's `pe_serial.c` DT
stdout-path/reg-validation changes (separate functions from the
A2h console lock, which lives in the arch-neutral
`osfmk/console/serial_console.c` `console_out_lock` +
`pexpert/arm/pe_kprintf.c` caller, per the X2-ownership rule).
X2's own BULKTEST rounds passed R1–R9 on its kernel; a combined
A2h+X2 kernel rebuild has not had an A2h interactive smp1+smp4
boot as one pair. Recommended coordinator follow-up: one BULKTEST
combined pair (rebuild current tree, interactive smp1+smp4) to
confirm R1–R12 on the merged kernel before the next milestone.
Not blocking A2h acceptance: the two change sets touch disjoint
functions and each is guest-verified on its own pair.

Portability: identity firmware-discovered with logged generic
fallback; expert token `arm64` mirrors ACPI expert `x86` on any
DT platform; console lock helpers arch-neutral (x86_64 `_cnputs`
behaviour byte-identical, read-verified). Remaining assumption:
EDK2 FDT config table may be absent (fallback covers it); loader
PL011 base remains the documented virt assumption (BOOT-CONTRACT
§2/§8), now also DT-selectable via X2's serial_init.
