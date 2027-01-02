/*
 * EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
 * EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
 * Licensed under this file's existing license terms.
 */

/*
 * ravynOS early-boot trace (lane A1b, Docs/arm64/A1b.md).
 *
 * Direct PL011 putc for the pre-kprintf window: after start.s enables
 * the MMU, the V=P bootstrap map plus the PL011 device block it installs
 * make phys RAVYN_PL011_FALLBACK_PA reachable until arm_vm_init
 * switches TTBRs. ravyn_pl011_trace_ok (start.s) is cleared when that
 * block cannot be installed, making every trace a no-op rather than a
 * fault. Remove once A64-ladder R4 passes on BCM2837 builds.
 *
 * Portability (lane X2/X3): the early phys address is now the loader handoff
 * value (ravyn_early_uart_pa, start.s RAVYN_HANDOFF_INIT), with 0x09000000
 * only the documented QEMU-virt fallback for an older loader. The
 * post-switch VA used by RAVYN_LATE_PUTC is DT-driven: arm_vm_init resolves
 * the serial node reg from the DT and stores its PA in ravyn_pl011_alias_pa
 * before installing the alias page.
 */
#ifndef _RAVYN_EARLY_TRACE_H
#define _RAVYN_EARLY_TRACE_H

#if defined(__arm64__)
#include <pexpert/arm64/board_config.h>
#endif

#if defined(__arm64__) && (defined(BCM2837) || defined(QEMU_VIRT))
/* QEMU virt PL011 PA fallback (BOOT-CONTRACT §2): start.s initializes
 * ravyn_early_uart_pa to this and overwrites it from the loader handoff
 * extension (lane X3); the late alias PA is resolved separately from the
 * DT serial node by arm_vm_init (ravyn_pl011_alias_pa). */
#define RAVYN_PL011_FALLBACK_PA	0x09000000ULL
/*
 * Kernel VA of the post-switch trace page. It lies in the 2MB low-globals
 * range (LOW_GLOBAL_BASE_ADDRESS), which the kernelcache is never linked
 * into. The VA must not depend on the UART PA: LOW_GLOBAL_BASE_ADDRESS plus
 * 0x09000000 is where the kernelcache reaches once it grows.
 */
#define RAVYN_PL011_ALIAS_VA	0xfffffff000100000ULL
extern unsigned char ravyn_pl011_trace_ok;
extern uint64_t ravyn_early_uart_pa;
extern uint64_t ravyn_pl011_alias_pa;
extern uintptr_t ravyn_pl011_alias_va;	/* 0 until the page is mapped */

static inline void
ravyn_early_putc(char c)
{
	uintptr_t dr = (uintptr_t)ravyn_early_uart_pa;	/* PL011 UART0 DR */
	uintptr_t fr = dr + 0x18;		/* PL011 FR: TXFF is bit 5 */
	unsigned int frv;
	unsigned int tries = 0x10000;

	if (!ravyn_pl011_trace_ok || dr == 0) {
		return;
	}
	do {
		/* Plain single-register forms only: HVF cannot emulate
		 * faulting MMIO accesses with ISV=0 (Docs/arm64/A2c.md). */
		__asm__ volatile("ldr %w0, [%1]" : "=r"(frv) : "r"(fr) : "memory");
		if (!(frv & 0x20)) {
			break;
		}
	} while (--tries != 0);
	if (tries == 0) {
		return;
	}
	__asm__ volatile("str %w0, [%1]" :: "r"((unsigned int)c), "r"(dr) : "memory");
}

static inline void
ravyn_early_puts(const char *s)
{
	while (*s != '\0') {
		ravyn_early_putc(*s++);
	}
}

#define RAVYN_EARLY_TRACE(s) ravyn_early_puts(s)

static inline void
ravyn_early_hex64(uint64_t v)
{
	char buf[19];
	int i;

	buf[0] = '0';
	buf[1] = 'x';
	for (i = 0; i < 16; i++) {
		unsigned int d = (unsigned int)((v >> (60 - 4 * i)) & 0xf);
		buf[2 + i] = (char)(d < 10 ? '0' + d : 'a' + d - 10);
	}
	buf[18] = '\0';
	ravyn_early_puts(buf);
}

#define RAVYN_EARLY_HEX64(v) ravyn_early_hex64(v)

/* Post-TTBR-switch trace: arm_vm_init installs a PL011 device page in
 * the new kernel tables at RAVYN_PL011_ALIAS_VA
 * (DT serial-node PA, fallback RAVYN_PL011_FALLBACK_PA), so this works
 * after set_mmu_ttb(invalid) drops the TTBR0 V=P map that
 * RAVYN_EARLY_TRACE relies on. Calls before that do nothing: some traced
 * helpers also run before arm_vm_init. Inline asm only: no call, no stack
 * push. */
#define RAVYN_LATE_PUTC(c) \
	do { \
		uintptr_t late_dr = ravyn_pl011_alias_va; \
		uintptr_t late_fr = late_dr + 0x18; \
		unsigned int late_frv; \
		unsigned int late_tries = 0x10000; \
		if (late_dr == 0) { \
			break; \
		} \
		do { \
			__asm__ volatile("ldr %w0, [%1]" : "=r"(late_frv) : "r"(late_fr) : "x16", "x17", "memory"); \
			if (!(late_frv & 0x20)) { \
				break; \
			} \
		} while (--late_tries != 0); \
		if (late_tries != 0) { \
			__asm__ volatile("str %w0, [%1]" :: "r"((unsigned int)(c)), "r"(late_dr) : "x16", "x17", "memory"); \
		} \
	} while (0)
#else
#define RAVYN_EARLY_TRACE(s) ((void)0)
#define RAVYN_EARLY_HEX64(v) ((void)0)
#define RAVYN_LATE_PUTC(c) ((void)0)
#endif /* __arm64__ && BCM2837 */

#endif /* _RAVYN_EARLY_TRACE_H */
