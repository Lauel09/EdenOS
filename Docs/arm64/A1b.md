# Lane A1b — arm64 XNU early boot on QEMU virt (successor of A1)

## Goal / status

Take the linked `RELEASE^ARM64^BCM2837` kernel
(`../build/sysroot-arm64/System/Library/Kernels/kernel`, lane A1) from
`__start` through `arm_init`, pmap bootstrap, pexpert/device-tree init and
`kernel_bootstrap` until it prints on PL011, as far toward launching init as
possible, rung by rung (`tools/tests/A64-ladder.sh`). Boots are run by
BULKTEST only (request: `fleet/test-requests/A1b.md`).

Status: early-boot trace instrumentation landed and kernel rebuild launched
(build2, `out/arm64-A1b/build2.log`). Guest boot is **blocked at ladder R3 by
the loader** (see "Loader blocker" below) until lane A2c parses the kernel's
entry the way the x86 loader does. No guest pass is claimed.

## Loader blocker (R3) — proposal for A2c / BOOT-CONTRACT owner

BULKTEST cycle5/cycle7 ladder (`fleet/test-results/A1.md`): R3 FAILS before
any kernel byte runs:

```
Mach-O LC_MAIN/entryoff missing; A1 kernel must provide LC_MAIN (BOOT-CONTRACT §3)
```
`tools/bootloader/uefi_stub_arm64.c:539` (parse at `:529-530`), reproduced in
the cycle7 result HANDLED note in `fleet/test-requests/A1.md`.

Root cause (verified host-side): the arm64 XNU kernel — like the x86_64
reference kernel — carries **LC_UNIXTHREAD only**, no LC_MAIN.
`LC_UNIXTHREAD` thread_state64 pc == `0xfffffff0071d8488` == `__start`
(`Kernel/xnu/osfmk/arm64/start.s:358` `LEXT(_start)`; A1 verified slide 0,
offered `Docs/arm64/A1.md` Verification). The x86 loader already handles
this: `tools/bootloader/uefi_stub.c:2120` reads the LC_UNIXTHREAD pc (with
LC_MAIN as fallback at `:2132`). The arm64 loader handles LC_MAIN only.

**Proposed contract change (BOOT-CONTRACT §3, for the A2/A2c loader owner to
merge; A1b does not edit the loader):** in `macho_layout`
(`uefi_stub_arm64.c:498-545`), when no LC_MAIN entryoff is found, parse
LC_UNIXTHREAD (flavor `x86_THREAD_STATE64` equivalent on arm64:
`thread_state64_t`, `pc` = `state[32]`, cmdsize 0xa8/flavor 6 count 68 on
this kernel — verify against the LC_UNIXTHREAD in the built kernel) and set
`entryoff = pc - virtBase(__TEXT vmaddr)`; mirror the x86 loader's
validation/reporting and keep the existing specific `[loader] ERROR:` line
when neither command yields an entry inside a loaded segment. This keeps
one Mach-O entry convention for both arches (host probe fact: both ravyn
kernels are LC_UNIXTHREAD-only). Alternative (rejected here): post-link
Mach-O rewriting to synthesize LC_MAIN in the kernel image — more fragile,
and diverges from the x86 reference path.

Until A2c lands that parse, BULKTEST can still confirm R1/R2 and the exact
loader refusal line, but no kernel trace below can appear.

## Early trace instrumentation (this lane)

Purpose: locate each early-boot failure to a function on the PL011 serial
without depending on `kprintf` (which is live only after
`PE_init_kprintf`/`serial_init`). All traces are guarded and removable.

### ASM traces — `Kernel/xnu/osfmk/arm64/start.s` (BCM2837-only)

* Macro `RAVYN_EARLY_PUTC` (`start.s:126`): one PL011 char; clobbers only
  x14–x17; polls FR TXFF (bit 5) with a bounded loop; plain `ldr/str [reg]`
  forms only (HVF MMIO rule, `Docs/arm64/A2c.md`); no-ops when
  `ravyn_pl011_trace_ok` (flag byte, `start.s:1564-1565`, init 1) is clear.
* Sites (serial digits `1`–`8`):
  `1` start_first_cpu entry (`:629`) — loader reached `_start`, x0=boot_args;
  `2` boot_args fields loaded (`:669`);
  `3` bootstrap tables built (`:826`, after the PL011 block below);
  `4` common_start (`:850`); `5` before BCM2837 core-timer store (`:907`);
  `6` after that store (`:918`); `7` SCTLR written, MMU on (`:1047`);
  `8` cold path returning to arm_init (`:1473`).
* PL011 reachability after MMU-on: pre-A1b the bootstrap maps cover only
  kernel phys (≥0x50000000 per loader placement); PL011 phys 0x09000000 was
  unmapped, so any post-MMU phys trace would data-abort into
  `LowExceptionVectorBase` (spins). A1b installs a 2 MiB V=P device block
  for 0x09000000 in the L1[0] L2 table in start_first_cpu (`start.s:794-824`,
  entry 72 = 0x09000000>>21, `ARM_TTE_BOOT_BLOCK` with cache-disable index,
  BOOT-CONTRACT §2 address). If L1[0] is not a table (kernel phys ≥1 GiB),
  the flag is cleared instead of faulting. This block is in the throwaway
  bootstrap tables only; pmap replaces it during `arm_vm_init` (traces stop
  there by design — see C traces).
* Known benign suspect, not changed: BCM2837-only store to phys
  0x40000040+cpu*4 in common_start (Pi core-timer routing) is unimplemented
  on QEMU virt; QEMU ignores it. Traces 5/6 bracket it so a hang there is
  distinguishable.

### C traces — direct PL011 putc (pre-kprintf window)

* New ravyn header `Kernel/xnu/pexpert/pexpert/arm64/ravyn_early_trace.h`
  (exported via `pexpert/pexpert/arm64/Makefile` DATAFILES, so both osfmk
  and pexpert TUs resolve `<pexpert/arm64/ravyn_early_trace.h>` from
  EXPORT_HDRS). `ravyn_early_putc/puts` write DR phys 0x09000000 with the
  same TXFF poll + plain-`ldr/str` forms, gated on `ravyn_pl011_trace_ok`;
  no-op on non-BCM2837 builds. Valid only while the phys address is mapped:
  firmware identity map, then the V=P bootstrap block above — i.e. until
  `arm_vm_init` switches TTBRs.
* `Kernel/xnu/osfmk/arm/arm_init.c`: `[A1b] arm_init` (`:259`),
  `cpu_bootstrap done` (`:408`), `kernel_early_bootstrap done` (`:421`).
  (kprintf markers were tried and removed: this RELEASE build defines
  `CONFIG_NO_KPRINTF_STRINGS`, so kprintf format strings are stripped —
  verified host-side in build2; the stock `Darwin Kernel Version` banner
  string remains and is the ladder R4 source.)
* `Kernel/xnu/osfmk/arm64/arm_vm_init.c`: `[A1b] arm_vm_init` (`:1492`) —
  last direct-PL011 trace point before TTBR switch.
* `Kernel/xnu/pexpert/arm/pe_init.c`: `[A1b] PE_init_platform(FALSE)`
  (`:360`, direct, pre-vm-init only).

Expected serial sequence once the loader admits the kernel (ladder R3→R4):
loader lines … `RAVYNOS-KERNEL-LOAD64`, then `12345678`, `[A1b] arm_init`,
`[A1b] cpu_bootstrap done`, `[A1b] kernel_early_bootstrap done`,
`[A1b] arm_vm_init`, `[A1b] PE_init_platform(FALSE)`, then stock banners
(`Darwin Kernel Version …`, ladder R4 marker) and GIC/timer lines (R5).
First missing marker localizes the fault to the preceding function; a
data-abort spin in `LowExceptionVectorBase` after a digit means the next
stage faulted before its trace.

## hack.s OS-SpinLock alias fix (Libraries, conditional)

`Libraries/libfirehose_kernel/hack.s` arm64 branch previously defined
`_OSSpinLockLock = _OSSpinLockTry` (alias to an undefined symbol; A1.md
reported it). `Docs/arm64/A3.md` did not fix it, so per lane instructions
A1b fixed it in-tree (`hack.s:11-55`): real `_OSSpinLockTry/Lock/Unlock`
arm64 asm (ldaxr/stlxr CAS to 1, stlr 0), byte-identical semantics to A1's
generated stub in `tools/kbuild-arm64.sh:60-85`; x86_64 branch untouched.
Host verification: standalone compile PASS, `nm` shows `T` for all three,
no undefined `_OSSpinLockTry` (previous session).

## Build

```
bmake -f tools/kbuild-safe.mk TARGET_ARCH=arm64 karm64   # under coord/buildlock
```
Outputs `../build/sysroot-arm64/System/Library/Kernels/kernel` only (x86_64
sysroot untouched — verify size/mtime in probe). Host probe:
`tools/tests/A1b-early-trace.sh` (build2 result, trace strings present in
kernel binary, hack.s symbols, x86 sysroot untouched). Ladder boot by
BULKTEST via `fleet/test-requests/A1b.md`.

## Interfaces / proposals

* A2c (loader): LC_UNIXTHREAD entry parse proposed above; BOOT-CONTRACT §3
  wording "Mach-O entry computed from segment mapping" should then read
  LC_MAIN entryoff *or* LC_UNIXTHREAD pc, matching the x86 loader.
* A2b (pexpert): PL011 phys 0x09000000 / IRQ 33 and GICv3 DT regs already
  per BOOT-CONTRACT §6/§7 — A1b traces assume only §2 (PL011 at
  0x09000000), no new DT fields needed. If the loader later places the
  kernel at phys ≥1 GiB, the V=P PL011 block self-disables (flag cleared)
  and traces 3+ go silent — A2 note, not a kernel change.
* Remove traces + flag + V=P block once ladder R4 passes reliably on the
  BCM2837 build (comment in both start.s and the header).
