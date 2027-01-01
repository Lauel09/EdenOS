/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 *
 * Which MADT local APIC entries become processors. No kernel dependencies, so
 * that tools/tests/unittests/kernel can run it on the host.
 */

#ifndef _IOACPIFAMILY_ACPICPUSELECT_H
#define _IOACPIFAMILY_ACPICPUSELECT_H

#include "../../acpi_tables_parser.h"

#define ACPI_LAPIC_ENABLED      0x1U
/* Mach maps 8-bit APIC ids; 0xFF is the broadcast id. */
#define ACPI_CPU_APIC_ID_LIMIT  0xFFU

typedef struct acpi_cpu {
    uint32_t apic_id;
    uint32_t acpi_uid;
} acpi_cpu_t;

/*
 * Fill out with the processors to register, the boot processor first and the
 * others in MADT order. The boot processor is running, so it is listed even if
 * the table misses it. max must be at least 1. left_out counts the enabled
 * processors that cannot be used: beyond max, or with an APIC id too large.
 */
static inline size_t
acpi_cpu_select(const acpi_madt_lapic_t *lapics, size_t count,
                uint32_t boot_apic_id, acpi_cpu_t *out, size_t max,
                size_t *left_out)
{
    size_t used = 1;

    out[0].apic_id = boot_apic_id;
    out[0].acpi_uid = 0;
    *left_out = 0;

    for (size_t i = 0; i < count; ++i) {
        const acpi_madt_lapic_t *l = &lapics[i];
        bool seen = false;

        if ((l->flags & ACPI_LAPIC_ENABLED) == 0) {
            continue;
        }
        if (l->apic_id == boot_apic_id) {
            out[0].acpi_uid = l->acpi_uid;
            continue;
        }
        if (l->apic_id >= ACPI_CPU_APIC_ID_LIMIT) {
            /* 0xFFFFFFFF marks an unused x2APIC entry. */
            if (l->apic_id != 0xFFFFFFFFU) {
                ++*left_out;
            }
            continue;
        }
        /* A processor may have both a local APIC and an x2APIC entry. */
        for (size_t j = 1; j < used; ++j) {
            seen = seen || out[j].apic_id == l->apic_id;
        }
        if (seen) {
            continue;
        }
        if (used == max) {
            ++*left_out;
            continue;
        }
        out[used].apic_id = l->apic_id;
        out[used].acpi_uid = l->acpi_uid;
        ++used;
    }
    return used;
}

#endif
