/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 *
 * Which processors IOACPIFamily registers for a given MADT: disabled and
 * x2APIC entries, a boot processor that is not listed first, more processors
 * than the kernel takes.
 */

#include <stdio.h>
#include <string.h>

#include "acpi_tables_parser.h"
#include "arch/i386/ACPICPUSelect.h"

static int failures;

#define CHECK(name, cond)                                                                          \
    do {                                                                                           \
        int ok = (cond);                                                                           \
        printf("CHECK %s: %s\n", name, ok ? "ok" : "FAIL");                                        \
        failures += !ok;                                                                           \
    } while (0)

static uint8_t table[4096];
static uint32_t length;

static void put32(uint8_t *p, uint32_t v) {
    for (int i = 0; i < 4; i++) {
        p[i] = (uint8_t)(v >> (8 * i));
    }
}

static void begin(void) {
    memset(table, 0, sizeof(table));
    memcpy(table, "APIC", 4);
    length = 44;
}

static void lapic(uint8_t uid, uint8_t id, uint32_t flags) {
    uint8_t *r = table + length;
    r[0] = 0;
    r[1] = 8;
    r[2] = uid;
    r[3] = id;
    put32(r + 4, flags);
    length += 8;
}

static void x2apic(uint32_t uid, uint32_t id, uint32_t flags) {
    uint8_t *r = table + length;
    r[0] = 9;
    r[1] = 16;
    put32(r + 4, id);
    put32(r + 8, flags);
    put32(r + 12, uid);
    length += 16;
}

static acpi_cpu_t cpus[64];
static size_t left_out;

static size_t select_cpus(uint32_t boot, size_t max) {
    static acpi_parsed_madt_t madt;

    put32(table + 4, length);
    if (!acpi_parse_madt(table, length, &madt)) {
        return 0;
    }
    return acpi_cpu_select(madt.lapics, madt.lapic_count, boot, cpus, max, &left_out);
}

int main(void) {
    size_t n;

    begin();
    lapic(0, 0, 1);
    lapic(1, 1, 0); /* disabled */
    lapic(2, 2, 2); /* only online capable: not present */
    lapic(3, 3, 1);
    n = select_cpus(0, 64);
    CHECK("disabled_skipped", n == 2 && cpus[0].apic_id == 0 && cpus[1].apic_id == 3 &&
                                  cpus[1].acpi_uid == 3 && left_out == 0);

    begin();
    lapic(0, 4, 1);
    lapic(1, 2, 1);
    lapic(2, 6, 1);
    n = select_cpus(2, 64);
    CHECK("boot_not_first", n == 3 && cpus[0].apic_id == 2 && cpus[0].acpi_uid == 1 &&
                                cpus[1].apic_id == 4 && cpus[2].apic_id == 6);

    begin();
    lapic(0, 0, 1);
    lapic(1, 1, 1);
    x2apic(1, 1, 1);           /* same processor twice */
    x2apic(2, 2, 1);           /* listed only as x2APIC */
    x2apic(3, 300, 1);         /* above the ids Mach maps */
    x2apic(4, 0xFFFFFFFFU, 1); /* unused entry */
    lapic(5, 0xFF, 1);         /* broadcast id */
    n = select_cpus(0, 64);
    CHECK("x2apic", n == 3 && cpus[1].apic_id == 1 && cpus[2].apic_id == 2 && left_out == 2);

    begin();
    for (int i = 0; i < 80; i++) {
        lapic((uint8_t)i, (uint8_t)i, 1);
    }
    n = select_cpus(70, 64);
    CHECK("over_max_keeps_boot", n == 64 && cpus[0].apic_id == 70 && cpus[1].apic_id == 0 &&
                                     cpus[63].apic_id == 62 && left_out == 16);

    begin();
    lapic(0, 1, 1);
    n = select_cpus(0, 64);
    CHECK("unlisted_boot_added", n == 2 && cpus[0].apic_id == 0 && cpus[1].apic_id == 1);

    printf("SUMMARY: %d failures\n", failures);
    return failures != 0;
}
