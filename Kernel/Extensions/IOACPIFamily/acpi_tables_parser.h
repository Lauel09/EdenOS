/*
 * Copyright (c) 2026 EdenOS Project. All rights reserved.
 *
 * Arch-neutral ACPI table parser (pure C99, shared between XNU kext and
 * host-side verification tests). Handles:
 *   - ACPI 1.0 RSDT & ACPI 2.0+ XSDT checksum/length validation (no 1024B cap)
 *   - FADT (PM1a/PM1b, RESET_REG/RESET_VALUE, DSDT/X_DSDT, ARM_BOOT_ARCH)
 *   - Multi-entry MCFG (all ECAM allocation segments)
 *   - Full MADT (x86 LAPIC/x2APIC/IOAPIC/ISO + arm64 GICC/GICD/GICR/GIC ITS)
 *   - GTDT (ARM Generic Timer Description Table)
 *   - DMAR (Intel VT-d), IVRS (AMD-Vi), IORT (ARM SMMU/ITS routing)
 */

#ifndef _IOACPIFAMILY_ACPI_TABLES_PARSER_H
#define _IOACPIFAMILY_ACPI_TABLES_PARSER_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct __attribute__((packed)) acpi_sdt_header {
    char     signature[4];
    uint32_t length;
    uint8_t  revision;
    uint8_t  checksum;
    char     oem_id[6];
    char     oem_table_id[8];
    uint32_t oem_revision;
    uint32_t creator_id;
    uint32_t creator_revision;
} acpi_sdt_header_t;

typedef struct __attribute__((packed)) acpi_gas {
    uint8_t  address_space_id;
    uint8_t  register_bit_width;
    uint8_t  register_bit_offset;
    uint8_t  access_size;
    uint64_t address;
} acpi_gas_t;

/* Validate standard ACPI table byte checksum (sum of all bytes == 0 mod 256). */
bool acpi_validate_checksum(const void *data, size_t length);

/* Validate RSDP v1 (20 bytes) and v2 extended checksum if revision >= 2. */
bool acpi_validate_rsdp(const void *rsdp, size_t avail_len,
                        uint64_t *out_sdt_phys, bool *out_is_xsdt);

/* Extract child SDT physical addresses from an RSDT or XSDT. Returns count. */
size_t acpi_parse_root_sdt(const void *sdt, size_t sdt_len, bool is_xsdt,
                           uint64_t *out_addrs, size_t max_addrs);

/* Parsed FADT summary */
typedef struct acpi_parsed_fadt {
    uint32_t length;
    uint8_t  revision;
    uint64_t facs_phys;
    uint64_t dsdt_phys;
    uint16_t sci_int;
    uint32_t smi_cmd;
    uint8_t  acpi_enable;
    uint8_t  acpi_disable;
    uint32_t pm1a_evt_blk;
    uint32_t pm1b_evt_blk;
    uint32_t pm1a_cnt_blk;
    uint32_t pm1b_cnt_blk;
    uint32_t pm_tmr_blk;
    uint32_t gpe0_blk;
    uint32_t gpe1_blk;
    uint8_t  pm1_evt_len;
    uint8_t  pm1_cnt_len;
    uint8_t  gpe0_blk_len;
    uint8_t  gpe1_blk_len;
    uint32_t flags;
    bool     reset_reg_supported;
    acpi_gas_t reset_reg;
    uint8_t  reset_value;
    uint16_t arm_boot_arch; /* bit 0: PSCI_COMPLIANT, bit 1: PSCI_USE_HVC */
} acpi_parsed_fadt_t;

bool acpi_parse_fadt(const void *fadt, size_t len, acpi_parsed_fadt_t *out);

/* Parsed MCFG allocation entry */
typedef struct acpi_mcfg_entry {
    uint64_t base_address;
    uint16_t segment_group;
    uint8_t  start_bus;
    uint8_t  end_bus;
} acpi_mcfg_entry_t;

size_t acpi_parse_mcfg(const void *mcfg, size_t len,
                       acpi_mcfg_entry_t *out_entries, size_t max_entries);

/* Parsed MADT (x86 + arm64) */
#define ACPI_MADT_MAX_CPUS      256
#define ACPI_MADT_MAX_IOAPICS   16
#define ACPI_MADT_MAX_ISOS      32
#define ACPI_MADT_MAX_GICRS     16
#define ACPI_MADT_MAX_GIC_ITS   16

typedef struct acpi_madt_lapic {
    uint32_t acpi_uid;
    uint32_t apic_id;
    uint32_t flags;
    bool     is_x2apic;
} acpi_madt_lapic_t;

typedef struct acpi_madt_ioapic {
    uint8_t  ioapic_id;
    uint32_t ioapic_addr;
    uint32_t gsi_base;
} acpi_madt_ioapic_t;

typedef struct acpi_madt_iso {
    uint8_t  bus;
    uint8_t  source_irq;
    uint32_t gsi;
    uint16_t flags;
} acpi_madt_iso_t;

typedef struct acpi_madt_gicc {
    uint32_t cpu_iface_num;
    uint32_t acpi_uid;
    uint32_t flags;
    uint64_t mpidr;
    uint64_t base_address;
    uint64_t gicr_base_address;
    uint32_t vgic_maint_irq;
    uint32_t perf_gsiv;
} acpi_madt_gicc_t;

typedef struct acpi_madt_gicd {
    uint32_t gic_id;
    uint64_t base_address;
    uint32_t gic_version;
    bool     present;
} acpi_madt_gicd_t;

typedef struct acpi_madt_gicr {
    uint64_t discovery_base;
    uint32_t discovery_length;
} acpi_madt_gicr_t;

typedef struct acpi_madt_gic_its {
    uint32_t its_id;
    uint64_t base_address;
} acpi_madt_gic_its_t;

typedef struct acpi_parsed_madt {
    uint64_t          lapic_address;
    uint32_t          flags;
    size_t            lapic_count;
    acpi_madt_lapic_t lapics[ACPI_MADT_MAX_CPUS];
    size_t            ioapic_count;
    acpi_madt_ioapic_t ioapics[ACPI_MADT_MAX_IOAPICS];
    size_t            iso_count;
    acpi_madt_iso_t   isos[ACPI_MADT_MAX_ISOS];
    size_t            gicc_count;
    acpi_madt_gicc_t  giccs[ACPI_MADT_MAX_CPUS];
    acpi_madt_gicd_t  gicd;
    size_t            gicr_count;
    acpi_madt_gicr_t  gicrs[ACPI_MADT_MAX_GICRS];
    size_t            gic_its_count;
    acpi_madt_gic_its_t gic_its[ACPI_MADT_MAX_GIC_ITS];
} acpi_parsed_madt_t;

bool acpi_parse_madt(const void *madt, size_t len, acpi_parsed_madt_t *out);

/* Parsed GTDT (ARM Generic Timer Description Table) */
typedef struct acpi_parsed_gtdt {
    uint64_t cnt_control_base;
    uint32_t secure_el1_gsiv;
    uint32_t secure_el1_flags;
    uint32_t nonsecure_el1_gsiv;
    uint32_t nonsecure_el1_flags;
    uint32_t virtual_el1_gsiv;
    uint32_t virtual_el1_flags;
    uint32_t el2_gsiv;
    uint32_t el2_flags;
    uint64_t cnt_read_base;
    uint32_t platform_timer_count;
} acpi_parsed_gtdt_t;

bool acpi_parse_gtdt(const void *gtdt, size_t len, acpi_parsed_gtdt_t *out);

/* Parsed DMAR (Intel VT-d) */
typedef struct acpi_parsed_dmar {
    uint8_t  host_address_width;
    uint8_t  flags;
    uint32_t drhd_count;
    uint32_t rmrr_count;
    uint64_t first_drhd_base;
} acpi_parsed_dmar_t;

bool acpi_parse_dmar(const void *dmar, size_t len, acpi_parsed_dmar_t *out);

/* Parsed IVRS (AMD-Vi) */
typedef struct acpi_parsed_ivrs {
    uint32_t iv_info;
    uint32_t ivhd_count;
    uint32_t ivmd_count;
    uint64_t first_ivhd_base;
} acpi_parsed_ivrs_t;

bool acpi_parse_ivrs(const void *ivrs, size_t len, acpi_parsed_ivrs_t *out);

/* Parsed IORT (ARM IO Remapping Table) */
typedef struct acpi_parsed_iort {
    uint32_t node_count;
    uint32_t its_group_count;
    uint32_t named_component_count;
    uint32_t pci_rc_count;
    uint32_t smmu_v1v2_count;
    uint32_t smmu_v3_count;
    uint64_t first_smmu_base;
} acpi_parsed_iort_t;

bool acpi_parse_iort(const void *iort, size_t len, acpi_parsed_iort_t *out);

#ifdef __cplusplus
}
#endif

#endif /* _IOACPIFAMILY_ACPI_TABLES_PARSER_H */
