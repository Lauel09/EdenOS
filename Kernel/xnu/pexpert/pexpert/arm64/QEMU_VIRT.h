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

#ifdef QEMU_VIRT
#include "arm64_common.h"
#endif

#define NO_MONITOR 1
#define NO_ECORE 1

#ifndef ASSEMBLER

/* PL011 fallback (DT serial node reg[0] wins; see pe_serial.c). */
#define QEMU_VIRT_PL011_BASE        0x09000000ULL
#define QEMU_VIRT_PL011_SIZE        0x1000ULL
#define QEMU_VIRT_PL011_IRQ         33
/* GIC fallback reference only: pe_gicv3.c is DT-driven (discovered
 * interrupt-controller reg). GICR base corrected 0x08010000 ->
 * 0x080A0000 (lane A2e: 0x08010000 is the GICv2 CPU-interface region
 * on current QEMU virt; BOOT-CONTRACT §6). */
#define QEMU_VIRT_GICD_BASE         0x08000000ULL
#define QEMU_VIRT_GICD_SIZE         0x10000ULL
#define QEMU_VIRT_GICR_BASE         0x080A0000ULL
#define QEMU_VIRT_GICR_SIZE_PER_CPU 0x20000ULL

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
