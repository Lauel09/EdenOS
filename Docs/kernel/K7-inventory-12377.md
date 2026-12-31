<!--
SPDX-License-Identifier: MPL-2.0
Contributor name: Siddharth Upadhyay
Contributor email: siddharthu333@gmail.com
Year: 2026
-->

# K7 - what Kernel/xnu holds over Apple 6153.141.1, against 12377.121.6

Compared: `Kernel/xnu` with Apple's tag `xnu-6153.141.1` (274 changed and 61
added files), then each feature with the 12377 source after patches 01-06.
Verdicts come from reading source. Nothing here was verified by a boot.
`Docs/kernel/K1-inventory.md` lists the files as of 13 December.

Verdicts: **12377** already there; **patch NN** ported in `tools/xnu/patches`;
**to port** still missing; **obsolete** not needed; **to check** undecided.

## arm64 boot (QEMU virt, EdenBoot)

The compressor submap is a static kmem claim of 16 times a small RAM, which
does not fit the small arm64 kernel address space next to the zones. Patch 08
limits it to a quarter of the largest free hole.

| Feature | Matters | Verdict |
|---|---|---|
| QEMU virt board, `MASTER.arm64.qemu_virt`, GICv3, PSCI, PL011 | high | patch 01, 03 |
| EdenBoot handoff, device-tree platform expert, IOPlatformUUID | high | patch 01, 03 |
| Early-trace UART as one page in the low globals (#539) | high | patch 03; at +1 MB because this build has 2 MB L3 tables |
| `hw.memsize` from `/chosen` dram-size | medium | patch 03 |
| Secondary CPUs: 12377 boots each CPU, the boot CPU included, in `ml_processor_register`, then needs `ml_cpu_init_completed` | high | patch 10 |
| Panic backtrace on the console when the loader gives no panic region | medium | patch 10 |
| `/dev/fb`, PS/2, evdev, virtio-input, vtty | high | patch 01, 03 |
| `/dev/fb` mmap from `mmap(2)` | high | patch 06 |
| Virtualized lock timeouts (`vti` scaling) | medium | obsolete; boot-arg `ml-timeout-global-scale` |
| Precise user/kernel time (#175) | medium | 12377 |
| Boot console static buffer and newline fix (#480) | low | to port |
| `-v` and early exec/open traces | low | obsolete |

## BSD and desktop behaviour

| Feature | Matters | Verdict |
|---|---|---|
| Root volume mounted read-write | high | patch 06 |
| `/dev/console` not revoked, no implicit controlling terminal | high | patch 06 |
| Route change needs a host route; 127/8 loopback route | medium | patch 04 |
| `RLIMIT_NOFILE` 4096, `proc_pidinfo` taskall error | medium | patch 04 |
| Console output not printed twice; device pager NULL handle | medium | patch 04 |
| Swap falls back when `/private/var/vm` is read-only | medium | patch 04 |
| Encrypted swap | medium | 12377 (`ENCRYPTED_SWAP`) |
| Jetsam caps, compressor codec and mode changes | medium | obsolete; check swap under load |
| `EXC_CORPSE_NOTIFY` only with a live handler | low | obsolete (removes one message) |
| `sigaltstack` per thread, `lio_listio`, `MADV_ZERO`, `MAP_32BIT`, `MAP_JIT` | high | 12377 |
| Syscalls 535-539, `proc_translated`, `proc_native`, `ATTR_VOL_FSTYPENAME`, `CLONE_ACL` | medium | 12377 |
| `proc_info`, `mach_port` and `HOST_VM_INFO64`/`TASK_VM_INFO` fixes | medium | 12377 |
| KDEBUG and ktrace | low | 12377; `kern.ktrace.allow_wheel` in patch 05 |
| `com.edenos.` kexts may use `com.apple.kpi.private` | high | only matters with `CONFIG_KXLD` (not arm64); to check on amd64 |
| User stack dump on crash, crash line per process | low | to port if wanted |
| tmpfs | - | not in this tree |

## FREEDOM policy (no lockdown)

| Feature | Matters | Verdict |
|---|---|---|
| `csops` answers, no code-signing enforcement kill | high | patch 05 |
| Boot without AMFI or image4 | high | patch 01 |
| Kext loading by `kernel_task` without an entitlement | high | to check at runtime |
| Anything else that denies the logged-in user | high | to check at runtime |

## amd64 laptop (Acer Aspire 5, i5-1035G1)

Patch 09 holds the x86_64 changes. Verdicts come from reading source and
building; nothing here was verified by a boot.

| Feature | Matters | Verdict |
|---|---|---|
| `EFER.NXE` | high | 12377 (`start.s`) |
| x2APIC left on by firmware | high | 12377 (`lapic_init` keeps the mode it finds) |
| Ice Lake CPU family, core and thread count | high | 12377 (model 0x7E, MSR 0x35) |
| TSC frequency: crystal clock from CPUID 15H, base frequency from 16H | high | patch 09 |
| CPU start: INIT, 10 ms, STARTUP, 200 us, STARTUP | high | patch 09 |
| Framebuffer above 4 GB | medium | 12377 maps the 64-bit address after `i386_vm_init`; no screen output before that |
| Panic text on the framebuffer | high | patch 09 |
| Intel stolen graphics memory | medium | to check on the laptop (relies on the EFI map) |
| TSC monotonicity across CPUs | medium | Apple's sync; to check on the laptop |
| Keyboard, touchpad, USB | high | kext changes, no kernel part |
| Other x86 QEMU changes of K1-inventory (`cpuid`, `commpage`, `start.s`, `mtrr`, exports) | medium | to decide |

## Build and headers

| Feature | Verdict |
|---|---|
| Building with the Command Line Tools SDK, export filtering, symbol sets | patch 01, 02 and `tools/xnu` |
| Changes to installed headers for EdenOS userland, `libsyscall` | stays in `Kernel/xnu`, which still builds userland |
| `DriverKit` generated files, `lldbmacros`, `libkern/kxld` makefiles | obsolete |
