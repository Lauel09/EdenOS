/*
 * ravynOS QEMU virt (AArch64) PSCI glue, lane A2d.
 * Facts: Docs/arm64/BOOT-CONTRACT.md §6 (/psci node, method hvc),
 * Docs/arm64/A2d.md. Not an Apple header. Secondary-CPU start policy
 * (entry point/context = ResetHandlerData) stays in A1b-owned
 * start.s/arm paths; this file only issues the PSCI calls.
 */
#ifndef _PEXPERT_ARM_PE_PSCI_H
#define _PEXPERT_ARM_PE_PSCI_H

#include <mach/mach_types.h>

/* TRUE when the DT /psci node exists (cached at first call). */
boolean_t pe_psci_present(void);

/* PSCI_VERSION result (major[31:16]<<16 | minor), 0 if unavailable. */
uint32_t pe_psci_version(void);

/* PSCI_CPU_ON(affinity, entry_phys, context): returns the PSCI
 * return code (0 = SUCCESS, negative = error, e.g. -1 ALREADY_ON,
 * -2 INVALID_PARAMETERS for a nonexistent affinity). */
int32_t pe_psci_cpu_on(uint32_t cpu_affinity, vm_offset_t entry_phys,
    vm_offset_t context);

#endif /* ! _PEXPERT_ARM_PE_PSCI_H */
