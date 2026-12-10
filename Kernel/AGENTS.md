# Kernel

These rules add to the root `AGENTS.md`. They cover `Kernel/xnu`,
`Kernel/Extensions` and the boot handoff in `tools/bootloader`.

- Rebuild the kernel only with `bmake -f tools/kbuild-safe.mk kseq`.
- XNU, its families (`IOPCIFamily`, `IOStorageFamily`, `IOGraphics`, ...) and
  the other Apple-derived kexts are Apple open source: keep their behavior and
  their public structures exactly as Apple ships them. Fix ravyn kexts
  (`RavynAHCIPort`, `RavynXHCIPort`) and ravyn glue instead.
- Kernel and boot-handoff structures (`boot_args`, `Boot_Video`, the EFI
  memory map handoff, kext info) follow the layout of the Apple source and SDK
  headers. Add `_Static_assert` checks of size and field offsets for every
  structure that crosses the loader/kernel boundary.
- No `#if` for a ravynOS-only behavior inside Apple-derived files. When a
  ravyn hook is unavoidable, keep it in a separate ravyn file and say why in
  the commit.
- Respect locking, preemption and interrupt context: never block or allocate
  pageable memory with interrupts disabled or under a spinlock.
- Assert invariants: preconditions, state transitions, ownership and lock
  state, at the points where they must hold. Assertions have no side effects.
  Keep runtime checks for input from hardware, firmware and user space.
- A boot that only works under QEMU proves the code loads. Hardware drivers
  (`RavynAHCIPort`, `RavynXHCIPort`) are proven only on real hardware: say
  which machine a result came from.
- A kernel panic report names the faulting function from `tools/symbolicate.py`
  and the observed log lines, never a guessed cause.
- Kernel crypto (`Kernel/Extensions/corecrypto`): the corecrypto **headers**
  that Apple publishes with xnu (`Kernel/xnu/EXTERNAL_HEADERS/corecrypto`,
  APSL) may be used. Apple's separate corecrypto **source** package may not
  (root `AGENTS.md`). Darling's CoreCrypto is GPLv3 and never enters the tree.
  Check a file's origin by comparing it with the xnu copy, not by its
  copyright line: "Apple Inc. All rights reserved" alone does not decide it.
