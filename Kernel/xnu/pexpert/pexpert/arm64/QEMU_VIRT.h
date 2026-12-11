/*
 * ravynOS QEMU virt (AArch64) board definitions, lane A2.
 * Facts: Docs/arm64/BOOT-CONTRACT.md §§2,6 (QEMU virt machine, GICv3,
 * PL011 at 0x09000000, ARM generic timer). Not an Apple header.
 */
#ifndef _PEXPERT_ARM64_QEMU_VIRT_H
#define _PEXPERT_ARM64_QEMU_VIRT_H

#ifdef QEMU_VIRT
#include "arm64_common.h"
#endif

#define NO_MONITOR 1
#define NO_ECORE 1

#ifndef ASSEMBLER

#define QEMU_VIRT_PL011_BASE        0x09000000ULL
#define QEMU_VIRT_PL011_SIZE        0x1000ULL
#define QEMU_VIRT_PL011_IRQ         33
#define QEMU_VIRT_GICD_BASE         0x08000000ULL
#define QEMU_VIRT_GICD_SIZE         0x10000ULL
#define QEMU_VIRT_GICR_BASE         0x08010000ULL
#define QEMU_VIRT_GICR_SIZE_PER_CPU 0x10000ULL

/* ARM generic timer PPIs: EL1 physical, EL1 virtual, EL2 physical, EL2 virtual. */
#define QEMU_VIRT_TIMER_EL1_PHYS_IRQ 30
#define QEMU_VIRT_TIMER_EL1_VIRT_IRQ 27
#define QEMU_VIRT_TIMER_EL2_PHYS_IRQ 26
#define QEMU_VIRT_TIMER_EL2_VIRT_IRQ 29

#define PLATFORM_PANIC_LOG_PADDR    0x3c0fc000
#define PLATFORM_PANIC_LOG_SIZE     16384

#endif /* ! ASSEMBLER */

#endif /* ! _PEXPERT_ARM64_QEMU_VIRT_H */
