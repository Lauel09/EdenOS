# Kernel

These rules add to the root `AGENTS.md`. They cover `Kernel/xnu`,
`Kernel/Extensions` and the boot handoff in `tools/bootloader`.

- Rebuild the kernel only with `tools/kbuild-arm64.sh` or
  `tools/kbuild-amd64.sh`, on a Mac with the Command Line Tools. Move to a new
  Apple release with `tools/xnu/update.sh`.
- XNU, its families (`IOPCIFamily`, `IOStorageFamily`, `IOGraphics`, ...) and
  the other Apple-derived kexts are Apple open source: keep their behavior and
  their public structures exactly as Apple ships them. Fix ravyn kexts
  (`RavynAHCIPort`, `RavynXHCIPort`) and ravyn glue instead.
- Kernel and boot-handoff structures (`boot_args`, `Boot_Video`, the EFI
  memory map handoff, kext info) follow the layout of the Apple source and SDK
  headers. Add `_Static_assert` / `EDEN_STATIC_ASSERT` checks of size and field
  offsets for every structure that crosses the loader/kernel or kernel/user
  boundary, and verify against host `MacOSX.sdk` with
  `sh tools/tests/abi-check.sh --arch both`.
- Never invent a Mach/XNU/IOKit constant, struct field, or offset. If Apple SDK
  headers, Apple OSS, and host probes do not answer, stop and report
  `INFO_NEEDED` instead of guessing.
- Architecture neutrality & ARM64 memory ordering: keep common kernel/driver
  logic free of `#ifdef __aarch64__` / `#ifdef __x86_64__` hacks — isolate
  arch-specific mechanics behind arch hooks. ARM64 is weakly ordered: express
  cross-CPU/DMA ordering with explicit acquire/release atomics or memory
  barriers, never x86 TSO assumptions.
- No `#if` for a ravynOS-only behavior inside Apple-derived files. When a
  ravyn hook is unavoidable, keep it in a separate ravyn file and say why in
  the commit.
- Respect locking, preemption and interrupt context: never block or allocate
  pageable memory with interrupts disabled or under a spinlock.
- Assert invariants (`include/eden/EdenDiag.h` / `assert`): preconditions,
  state transitions, ownership and lock state, at the points where they must
  hold. Assertions have no side effects. Keep runtime checks for input from
  hardware, firmware and user space.
- A boot that only works under QEMU proves the code loads. Hardware drivers
  (`RavynAHCIPort`, `RavynXHCIPort`) are proven only on real hardware: say
  which machine a result came from.
- A kernel panic or hang report names the faulting function and backtrace from
  `sh tools/qemu/eden-debug.sh attach` (live LLDB over QEMU `-gdb`) or
  `tools/symbolicate.py` plus the observed serial lines — never a guessed cause.
- Kernel crypto (`Kernel/Extensions/corecrypto`): the corecrypto **headers**
  that Apple publishes with xnu (`Kernel/xnu/EXTERNAL_HEADERS/corecrypto`,
  APSL) may be used. Apple's separate corecrypto **source** package may not
  (root `AGENTS.md`). Darling's CoreCrypto is GPLv3 and never enters the tree.
  Check a file's origin by comparing it with the xnu copy, not by its
  copyright line: "Apple Inc. All rights reserved" alone does not decide it.
