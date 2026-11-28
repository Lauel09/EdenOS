# Kernel Handoff Plan (Steps C/D of the boot milestone chain)

**Goal:** extend the proven loader→shell chain so the image boots, the loader
loads a kernel payload, transfers control after `ExitBootServices()`, and the
kernel prints `RAVYNOS-KERNEL-OK` on the serial port. That marker is already in
the `bootcheck.sh` milestone contract (`Docs/Pipeline.md` §4), so a PASS verdict
automatically covers the new stage.

This is deliberately **not** booting XNU. Full XNU (`Kernel/xnu`, 68 MB source)
requires the cross toolchain + SDK from Phase 1 and Apple's i386 boot ABI
(EFI_BOOT_PROTOCOL / boot_info). The roadmap sequence is: prove the handoff
mechanism with a minimal freestanding kernel first, then grow it toward XNU
compatibility. Same principle as Step B: smallest verifiable thing first.

> **Status (2026-11-05): historical.** This plan's ELF-stub handoff is done and
> superseded by the Mach-O XNU handoff — see `Docs/DarwinBoot.md` (D4–D6 passed;
> XNU boots and mounts `/`). The design decisions below document the stub path;
> the real kernel is handed `boot_args` + Mach-O, not `bootinfo` + ELF.

## Design decisions

1. **Payload format: raw ELF64 (x86-64), not Mach-O.**
   * Why: lld emits ELF for `x86_64-unknown-none`; no relocator needed — the
     loader parses the program headers and copies PT_LOAD segments verbatim.
     A Mach-O payload would force us to write a full slide/loader path before
     we have any kernel at all.
   * Forward compatibility: real XNU on EFI is a Mach-O loaded via Apple's
     BootX/EFI_BOOT_PROTOCOL style handoff. When Phase 1 delivers an XNU build,
     we add a Mach-O loader beside this one; the memory-map/ExitBootServices
     code below is reused unchanged. Documented as a known delta, not hidden.
2. **Kernel link address: fixed 0x00100000 (1 MiB)**, non-relocatable in v1.
   Loader reserves exactly that range; avoids relocation-type work entirely.
3. **Payload location:** `\EFI\KERNEL.ELF` first, then `\BOOT\KERNEL`,
   `\EFI\KERNEL` and `\KERNEL.ELF`. `mkimage --kernel PATH` stages the file
   as *both* `EFI/KERNEL.ELF` and `BOOT/KERNEL`, and also inside the FAT
   volume that wraps the El Torito UEFI entry — firmware mounts only that
   volume, so a kernel placed outside it cannot be read by the loader that
   boots from inside it.
4. **Boot stack:** the loader allocates 64 KiB with `AllocatePages` after
   `ExitBootServices` and jumps with `rsp` at its top. The kernel's static
   `boot_kstack` stays as a fallback for a loader that passes its own. (An
   earlier plan had the kernel publish `BOOTKSTACK_TOP` and the loader read
   the symbol table; the loader never did, and a stack that the kernel owns is
   the wrong way round: it must be memory the firmware cannot reuse.)
5. **Handoff protocol (v1, our own — documented so XNU can replace it later):**
   * Loader calls `GetMemoryMap()` LAST before `ExitBootServices()` (spec rule:
     map key invalidates on any boot-services call after it).
   * Loader converts EFI_CONVENTIONAL_MEMORY into a simple physical-memory
     record list, writes it plus a small `bootinfo` struct at a fixed low
     address (0x90000, below 1 MiB, outside kernel and above legacy area use),
     sets `rdi = &bootinfo`, and jumps to the ELF entry point in long mode with
     paging ON using the firmware page tables (identity map preserved).
   * Kernel is freestanding C, `-ffreestanding -nostdlib`, ms_abi NOT required
     (System V is the native long-mode ABI); talks to the COM1 16550 directly
     via `outb(0x3F8, …)` — same UART QEMU's `-serial file:` captures, so no
     EFI services are needed post-handoff.
6. **Console continuity:** the shell remains available if the kernel payload
   is absent or fails to load ("no kernel" → drop back to the shell's
   prompt). Keeps the existing SHELL-OK behavior intact and makes regressions
   bisectable. See `Docs/Shell.md` for both prompts and for the rule that all
   of this output goes to the 16550 UART directly rather than through a
   firmware protocol.

## Milestone contract

* Loader prints `RAVYNOS-KERNEL-LOAD <bytes> bytes, image <lo>-<hi>, entry
  <addr>` when the ELF has been validated and staged, and a specific refusal
  message when it has not.
* Kernel prints `RAVYNOS-KERNEL-OK` (already a bootcheck milestone), dumps the
  bootinfo summary, then prints `RAVYNOS-KSHELL-OK` and enters the command
  console (`Docs/Shell.md` §2). Root-mount/userspace markers stay unmet until
  later phases; bootcheck treats partial chains per its multi-marker logic.

## Steps (each independently committable)

| # | Deliverable | Verification |
|---|---|---|
| K1 | `Kernel/ravynkern/` — freestanding stub kernel: ELF64 entry, COM1 init, bootinfo parse, `RAVYNOS-KERNEL-OK`, then the command console (`help`, `ver`, `mem`, `cpus`, `echo`, `reboot`, `halt`). `build.sh` accepts clang+ld.lld or gcc+GNU ld; the committed `KERNEL.ELF` is gone. | `tools/image/elf.py` accepts the layout; `tools/tests/test_elf.py` (13 cases) and `test_stub_kernel.py` cover the contract. |
| K2 | Loader: minimal ELF64 parser (header, phdrs, PT_LOAD copy, entry extract) in `uefi_stub.c` + `loadkern()` reading `/EFI/KERNEL.ELF` off the ESP via SimpleFileSystem (path reuse from shell chain-load). | Builds BOOTX64.EFI clean; objdump sanity; unit-testable parser fed by fixture bytes. |
| K3 | Loader: memory-map harvest → bootinfo struct at 0x90000, `ExitBootServices()`, long-mode jump to entry with `rdi=&bootinfo`. Guarded: only taken when K2 succeeded. | Code review vs UEFI spec §7.2/§8.4 ordering rules; serial trace up to handoff. |
| K4 | `mkimage.sh`: `--kernel` stages the payload as `EFI/KERNEL.ELF` + `BOOT/KERNEL` and inside the El Torito FAT wrap; `--shell` stages `EFI/SHELL.EFI`. `verify.py` parses the kernel inside the finished ISO/ESP and enforces the same ELF rules. | Done: the ISO and IMG both carry a validated kernel, and `verify.py img` prints it. |
| K5 | Boot verdict: `bootcheck.sh --uefi --expect RAVYNOS-KERNEL-OK`, plus `--send commands.txt` to prove the prompt answers. OVMF is booted from three media (ISO, GPT/ESP, bare FAT) so a firmware failure can be attributed. | **Done** (superseded by the Mach-O handoff): OVMF boots the ISO, GPT/ESP and bare FAT media to `RAVYNOS-ENTRY`/`RAVYNOS-LOADER-OK` — see `Docs/DarwinBoot.md` D4/D6. |

## Risks / mitigations

* **ExitBootServices map-key race** → always GetMemoryMap immediately prior; retry once on EFI_INVALID_PARAMETER per spec practice.
* **OVMF keeps paging/EPT state surprises** → identity map is guaranteed present post-ExitBootServices on OVMF (it boots in paging already); kernel must NOT assume NX/W^X enforcement — fine for stub.
* **1 MiB region reserved?** → AllocatePages before EBS; if allocation fails, print `RAVYNOS-KERNEL-NOMEM` and return to shell (verdict stays FAIL, diagnosable).
* **Quota-limited verification** → each step ships with a cheap static check (readelf/objdump/unit test) so the user can run the expensive QEMU boot locally.

## Out of scope (explicitly)

XNU sources untouched; no Mach-O loader yet; no root filesystem; no APFS/HFS+
(yet — ESP stays FAT per UEFI requirement, matching real Macs); no arm64.

---

## Sprint 12 (E6): the actual Mach-O handoff — resolved facts

### Which `Boot_Video` form does our kernel read?

**Answer: the extended `Boot_Video` in `boot_args.Video` (offset 1192).**
`Boot_VideoV1` (offset 1048) is only the legacy fallback.

- `Kernel/xnu/pexpert/i386/pe_init.c:201` branches on
  `args->Video.v_baseAddr`: when nonzero, lines 202-218 copy **all** of the
  extended form, including `v_rotate` (and the portrait width/height swap at
  lines 211-214) and `v_pixelFormat`. Only the `else` branch at lines 222-227
  reads `args->VideoV1`, which has no rotation field. Both branches are Apple
  open source, unchanged in this tree (`Apple: xnu-6153.141.1/pexpert/i386/pe_init.c`).
- `pstart` itself does not read either form: `Kernel/xnu/osfmk/x86_64/start.s`
  only takes `boot_args` in `%edi`/`%edi`→`%rdi` (lines 233, 238) and never
  touches a video field. The read happens after the C kernel starts, in
  `PE_init_platform`.
- Offsets are verified by a host probe compiled against Apple's header:
  `tools/tests/E6-layout.host.txt` records `boot_args.VideoV1 1048 24` and
  `boot_args.Video 1192 56`, `Boot_Video.v_baseAddr` at +48 inside that struct,
  `boot_args` size 4096. Source: `Apple: xnu-6153.141.1/pexpert/pexpert/i386/boot.h`.
- **Boot probe:** the loader fills only `Video` (`tools/bootloader/uefi_stub.c`,
  `fill_video_from_gop`) and zeroes the whole `boot_args` first, so `VideoV1`
  is guaranteed zero. `E6-VIDEO extended=1 legacy=0` in the guest serial log
  plus a live 1280x800 GUI framebuffer proves the kernel consumed the extended
  form; if it had used `VideoV1` the framebuffer state would be all zeroes.

Consequence: filling only `Video` is correct for this kernel. There is no
reason to duplicate the values into `VideoV1`, but leaving the fallback zero
also keeps a legacy bootable path if a future booter supplies only V1.

### Static layout checks

`tools/tests/E6-layout.sh` compiles `tools/tests/E6-layout.c` against Apple's
published header (`$RT/research/xnu-10.15.6/pexpert/...`), diffs its output
against the committed `tools/tests/E6-layout.host.txt`, and regenerates
`tools/bootloader/handoff_layout.h`. That generated header is included by the
loader and holds `_Static_assert`s for `boot_args`, both `Boot_Video` forms,
`EfiMemoryRange`/`EFI_MEMORY_DESCRIPTOR`, `_BooterKextFileInfo` and
`_DeviceTreeBuffer`. Gate: `tools/tests/E6-handoff-asserts.sh`.

### Stretch: boot-args round trip

`tools/tests/E6-bootargs-gate.sh` stages a unique token on the ESP as
`\boot-args`, boots the laptop profile and checks three independent copies:
the loader's `ESP boot-args:` and `kernel command line:` serial lines, the
guest's `sysctl kern.bootargs` (which reads `PE_boot_args()`,
`Apple: xnu-6153.141.1/pexpert/i386/pe_bootargs.c:32-35`), and the
`/chosen/boot-args` DT property byte length. PASS in `out/E6-bootargs`
with the token surviving in all three.

### Properties deliberately not published (recorded, not guessed)

The census marks five rows `optional`: `/chosen/boot-uuid` (boot.efi only
publishes it when a `boot-uuid` boot argument is present — `PD-main
xnu-loader/src/devtree.c:869`), `/efi/platform/ARTFrequency` and
`TSCFrequency` (CPU/firmware-measured; XNU 19.6.0 `tsc.c:184` reads only
ARTFrequency and falls back to MSR ratios), `apple-coprocessor-version`
(no coprocessor on this platform) and `system-id` (E5 owns `IOPlatformUUID`
publication). Publishing fabricated values here would violate the
`INFO_NEEDED` rule; each remains listed with its source line in the census.

`/efi/configuration-table` now gets one child per EFI configuration-table
entry, with canonical GUID name, 16-byte `guid`, 8-byte `table` and ACPI
`alias` (`PD-main xnu-loader/src/devtree.c:1175-1219`). `/options` is
published for the platform-UUID fallback (`Apple: xnu-6153.141.1/iokit/Kernel/IOPlatformExpert.cpp:1062`).

`/defaults` was tried and reverted in the same leg: its mere presence makes
Apple's `IOPMrootDomain` take the PM-gate path and panic with
`"RootDomain: not inside PM gate"` before BSD init (observed in `out/E6-dt`,
caller `IOService::executePMRequest+0xfc`). Cross-lane request: the
power-management owner must make ravyn's glue satisfy that gate before
`/defaults` can be published.

