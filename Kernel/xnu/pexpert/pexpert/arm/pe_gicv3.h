/*
 * ravynOS QEMU virt (AArch64) GICv3 + generic-timer glue, lane A2b.
 * Facts: Docs/arm64/BOOT-CONTRACT.md §§6-7, probe output in
 * Docs/arm64/A2b.md. Not an Apple header.
 */
#ifndef _PEXPERT_ARM_PE_GICV3_H
#define _PEXPERT_ARM_PE_GICV3_H

#include <mach/mach_types.h>

/* Set by pe_gicv3_map_from_dt() when DT describes arm,gic-v3 on qemu-virt-io. */
extern vm_offset_t gGicdBase;   /* distributor (also gPicBase) */
extern vm_offset_t gGicrBase;   /* boot-CPU redistributor RD frame */
extern uint32_t    gGicTimerPpi; /* EL1 physical timer PPI from DT timer node */
extern boolean_t   gGicPresent;

/* Map GICD/GICR from DT interrupt-controller reg; returns TRUE on virt. */
boolean_t pe_gicv3_map_from_dt(void);

/* One-time distributor init (boot CPU, before CPU interface enable). */
void pe_gicv3_distributor_init(void);

/* Per-CPU redistributor wake/enable + ICC_*_EL1 init + IRQ handler install. */
void pe_gicv3_cpu_init(void);

/* Send SGI intid (0-15) to the CPU with the given MPIDR affinity. */
void pe_gicv3_send_sgi(uint32_t cpu_mpidr, uint32_t intid);

/* SGIs received so far by logical cpu log_id (lane A2g SMP evidence). */
uint32_t pe_gicv3_sgi_count(unsigned int log_id);

/* Timer PPIs received by log_id; SGIs received on all CPUs (lane A2g
 * round-3 SGI diagnostics). */
uint32_t pe_gicv3_timer_count(unsigned int log_id);
uint64_t pe_gicv3_sgi_count_total(void);

/* Raw SGI1R write + GICR_TYPER affinity of frame (lane A2g round 4). */
void pe_gicv3_send_sgi_raw(uint64_t sgi1r);
uint32_t pe_gicv3_frame_affinity(unsigned int frame);

#endif /* ! _PEXPERT_ARM_PE_GICV3_H */
