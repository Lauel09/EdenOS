/*
 * ravynOS QEMU virt (AArch64) board definitions, lane A2.
 * Facts: Docs/arm64/BOOT-CONTRACT.md §§2,6 (QEMU virt machine, GICv3,
 * PL011 at 0x09000000, ARM generic timer). Not an Apple header.
 *
 * Portability (lane X2): every value below is a QEMU-virt FALLBACK ONLY.
 * The device tree published by the loader (or, on real hardware, the
 * firmware DT/ACPI) is the source of truth: kernel consumers must
 * discover UART/GIC/timer/panic-log addresses from DT nodes first
 * (boot-console or /chosen stdout-path serial node, interrupt-controller
 * reg, timer interrupts, pram + embedded-panic-log-size) and use these
 * constants only when no DT value exists. No machine-independent code
 * may treat these virt addresses as facts about any other machine.
 */
#ifndef _PEXPERT_ARM64_QEMU_VIRT_H
#define _PEXPERT_ARM64_QEMU_VIRT_H

/* MPIDR/MIDR bit layouts used by pexpert/arm64/apple_arm64_cpu.h. */
#include <pexpert/arm64/apple_arm64_regs.h>

#define QEMU_VIRT 1

/*
 * ARMv8-A architectural facts. Every 12377 board header must provide these:
 * Apple boards get them from apple_arm64_common.h, which also selects
 * Apple-specific asm paths that must not run on QEMU virt.
 */
#define __ARM_ARCH__                 8
#define __ARM_VMSA__                 8
#define __ARM_VFP__                  4
#define __ARM_COHERENT_CACHE__       1
#define __ARM_COHERENT_IO__          1
#define __ARM_IC_NOALIAS_ICACHE__     1
#define __ARM_DEBUG__                7
#define __ARM_ENABLE_SWAP__          1
/* FEAT_PAN present on -cpu host (BOOT-CONTRACT); enables the pristine
 * PAN paths in copyio/arm_init/pcb, as on every 12377 board header. */
#define __ARM_PAN_AVAILABLE__      1

#define NO_MONITOR 1
#define NO_ECORE 1

#define PL011_UART 1

#ifndef ASSEMBLER

/* Lane X12: PL011/GIC base defines removed -- they had zero consumers
 * (pe_serial.c and pe_gicv3.c are DT-reg-driven) and a virt address in
 * a header invites hardcoding. Discover from the loader DT instead;
 * virt values live in Docs/arm64/BOOT-CONTRACT.md §6 and the probe
 * tools/tests/x12-virt-audit.sh re-proves zero consumers. */

/* Bring-up fallback: cpc.c sizes fixed arrays with this; the PMU's real
 * counter count is PMCR_EL0.N at runtime (Apple H chips use 10).
 * QEMU virt has no Apple CPMU (the S3_2_C15_C*_0 MSRs trap), so this only
 * sizes arrays: cpc_arm64.c skips all CPMU programming on QEMU_VIRT. */
#define CPMU_PMC_COUNT 10

/* ARM generic timer PPIs: EL1 physical, EL1 virtual, EL2 physical, EL2 virtual. */
#define QEMU_VIRT_TIMER_EL1_PHYS_IRQ 30
#define QEMU_VIRT_TIMER_EL1_VIRT_IRQ 27
#define QEMU_VIRT_TIMER_EL2_PHYS_IRQ 26
#define QEMU_VIRT_TIMER_EL2_VIRT_IRQ 29

/* Panic-log fallback only: pe_init.c prefers DT pram +
 * embedded-panic-log-size and uses this only when DT publishes none. */
#define PLATFORM_PANIC_LOG_PADDR    0x3c0fc000
#define PLATFORM_PANIC_LOG_SIZE     16384

#endif /* ! ASSEMBLER */

#endif /* ! _PEXPERT_ARM64_QEMU_VIRT_H */
