/*
 * EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
 * EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
 * Licensed under this file's existing license terms.
 */

/*
 * ravynOS arm64 loader -> kernel handoff extension (lane X3).
 *
 * The Apple boot_args (pexpert/arm64/boot.h) stays exactly as Apple ships
 * it. The loader places this extension immediately after it in the same
 * boot-data window (boot_args + sizeof(boot_args)); the window is zeroed
 * first, so an older loader that writes nothing leaves magic 0 and the
 * kernel must fall back to its documented QEMU-virt defaults.
 *
 * Loader side: tools/bootloader/uefi_stub_arm64.c carries a byte copy of
 * this layout (the loader has no kernel headers) with _Static_asserts on
 * every offset. Keep the two in sync; BOOT-CONTRACT.md SS4 is the contract.
 */
#ifndef _RAVYN_HANDOFF_ARM64_H
#define _RAVYN_HANDOFF_ARM64_H

#ifdef KERNEL
#include <kern/kern_types.h>
#else
#include <stdint.h>
#endif

#define RAVYN_HANDOFF_MAGIC   0x48564152u	/* "RAVH" little-endian */
#define RAVYN_HANDOFF_VERSION 1u

/* Firmware interfaces the loader actually consumed. Fallback-driven
 * values are logged by the loader; the kernel only needs the UART. */
#define RAVYN_FW_FDT          (1u << 0)
#define RAVYN_FW_ACPI         (1u << 1)
#define RAVYN_FW_FABRICATED   (1u << 2)

typedef struct ravyn_handoff {
	uint32_t magic;		/* RAVYN_HANDOFF_MAGIC when the loader wrote this */
	uint32_t version;	/* RAVYN_HANDOFF_VERSION */
	uint64_t early_uart_pa;	/* PL011 physical base for start.s early trace */
	uint32_t fw_source;	/* RAVYN_FW_* bits */
	uint32_t reserved;
} ravyn_handoff_t;

/* Every field must stay naturally aligned so the assembly can use plain
 * ldr of the exact offset. */
_Static_assert(sizeof(ravyn_handoff_t) == 24, "ravyn handoff size");
_Static_assert(__builtin_offsetof(ravyn_handoff_t, magic) == 0, "magic offset");
_Static_assert(__builtin_offsetof(ravyn_handoff_t, version) == 4, "version offset");
_Static_assert(__builtin_offsetof(ravyn_handoff_t, early_uart_pa) == 8, "early_uart_pa offset");
_Static_assert(__builtin_offsetof(ravyn_handoff_t, fw_source) == 16, "fw_source offset");

#endif /* _RAVYN_HANDOFF_ARM64_H */
