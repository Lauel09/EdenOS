/*
 * Copyright (c) 2026 EdenOS Project. All rights reserved.
 *
 * Arch-neutral ACPI table parser (pure C99).
 */

#include "acpi_tables_parser.h"
#include <string.h>

/*
 * ACPI tables are mapped through IOMemoryDescriptor, which on arm64 can carry
 * VM_WIMG_IO attributes for firmware-reserved pages. Device memory forbids
 * unaligned loads even when SCTLR_EL1.A is clear, and ACPI entries are only
 * byte-aligned (QEMU 11.2 places MADT GICD at a 4 mod 8 offset), so assemble
 * multi-byte fields from volatile byte loads.
 */
static uint16_t rd16(const uint8_t *p)
{
    const volatile uint8_t *q = p;
    return (uint16_t)((uint16_t)q[0] | ((uint16_t)q[1] << 8));
}

static uint32_t rd32(const uint8_t *p)
{
    const volatile uint8_t *q = p;
    return (uint32_t)q[0] | ((uint32_t)q[1] << 8) |
           ((uint32_t)q[2] << 16) | ((uint32_t)q[3] << 24);
}

static uint64_t rd64(const uint8_t *p)
{
    const volatile uint8_t *q = p;
    uint64_t lo = (uint32_t)q[0] | ((uint32_t)q[1] << 8) |
                  ((uint32_t)q[2] << 16) | ((uint32_t)q[3] << 24);
    uint64_t hi = (uint32_t)q[4] | ((uint32_t)q[5] << 8) |
                  ((uint32_t)q[6] << 16) | ((uint32_t)q[7] << 24);
    return lo | (hi << 32);
}

bool acpi_validate_checksum(const void *data, size_t length)
{
    if (!data || length == 0) {
        return false;
    }
    const uint8_t *bytes = (const uint8_t *)data;
    uint8_t sum = 0;
    for (size_t i = 0; i < length; ++i) {
        sum = (uint8_t)(sum + bytes[i]);
    }
    return sum == 0;
}

bool acpi_validate_rsdp(const void *rsdp, size_t avail_len,
                        uint64_t *out_sdt_phys, bool *out_is_xsdt)
{
    if (!rsdp || avail_len < 20 || !out_sdt_phys || !out_is_xsdt) {
        return false;
    }
    const uint8_t *b = (const uint8_t *)rsdp;
    if (memcmp(b, "RSD PTR ", 8) != 0) {
        return false;
    }
    if (!acpi_validate_checksum(b, 20)) {
        return false;
    }

    uint8_t rev = b[15];
    uint32_t rsdt_addr = rd32(b + 16);

    if (rev >= 2 && avail_len >= 36) {
        uint32_t rlen = rd32(b + 20);
        if (rlen >= 36 && rlen <= avail_len && acpi_validate_checksum(b, rlen)) {
            uint64_t xsdt_addr = rd64(b + 24);
            if (xsdt_addr != 0) {
                *out_sdt_phys = xsdt_addr;
                *out_is_xsdt = true;
                return true;
            }
        }
    }

    if (rsdt_addr != 0) {
        *out_sdt_phys = (uint64_t)rsdt_addr;
        *out_is_xsdt = false;
        return true;
    }
    return false;
}

size_t acpi_parse_root_sdt(const void *sdt, size_t sdt_len, bool is_xsdt,
                           uint64_t *out_addrs, size_t max_addrs)
{
    if (!sdt || sdt_len < sizeof(acpi_sdt_header_t) || !out_addrs || max_addrs == 0) {
        return 0;
    }
    const acpi_sdt_header_t *hdr = (const acpi_sdt_header_t *)sdt;
    if (hdr->length < sizeof(acpi_sdt_header_t) || hdr->length > sdt_len) {
        return 0;
    }
    if (!acpi_validate_checksum(sdt, hdr->length)) {
        return 0;
    }
    if (is_xsdt) {
        if (memcmp(hdr->signature, "XSDT", 4) != 0) {
            return 0;
        }
    } else {
        if (memcmp(hdr->signature, "RSDT", 4) != 0) {
            return 0;
        }
    }

    const size_t entry_size = is_xsdt ? sizeof(uint64_t) : sizeof(uint32_t);
    const size_t payload_len = (size_t)hdr->length - sizeof(acpi_sdt_header_t);
    const size_t total = payload_len / entry_size;
    const uint8_t *entries = (const uint8_t *)sdt + sizeof(acpi_sdt_header_t);

    size_t count = 0;
    for (size_t i = 0; i < total && count < max_addrs; ++i) {
        uint64_t addr = is_xsdt ? rd64(entries + i * 8) : (uint64_t)rd32(entries + i * 4);
        if (addr != 0) {
            out_addrs[count++] = addr;
        }
    }
    return count;
}

bool acpi_parse_fadt(const void *fadt, size_t len, acpi_parsed_fadt_t *out)
{
    if (!fadt || !out || len < 116) {
        return false;
    }
    const uint8_t *b = (const uint8_t *)fadt;
    if (memcmp(b, "FACP", 4) != 0) {
        return false;
    }
    uint32_t tlen = rd32(b + 4);
    if (tlen < 116 || tlen > len) {
        return false;
    }

    memset(out, 0, sizeof(*out));
    out->length = tlen;
    out->revision = b[8];
    out->facs_phys = (uint64_t)rd32(b + 36);
    out->dsdt_phys = (uint64_t)rd32(b + 40);
    out->sci_int = rd16(b + 46);
    out->smi_cmd = rd32(b + 48);
    out->acpi_enable = b[52];
    out->acpi_disable = b[53];
    out->pm1a_evt_blk = rd32(b + 56);
    out->pm1b_evt_blk = rd32(b + 60);
    out->pm1a_cnt_blk = rd32(b + 64);
    out->pm1b_cnt_blk = rd32(b + 68);
    out->pm_tmr_blk = rd32(b + 76);
    out->gpe0_blk = rd32(b + 80);
    out->gpe1_blk = rd32(b + 84);
    out->pm1_evt_len = b[88];
    out->pm1_cnt_len = b[89];
    out->gpe0_blk_len = b[92];
    out->gpe1_blk_len = b[93];
    out->flags = rd32(b + 112);

    /* ACPI 2.0+ RESET_REG (offset 116..127) and RESET_VALUE (offset 128) */
    if (tlen >= 129) {
        out->reset_reg.address_space_id = b[116];
        out->reset_reg.register_bit_width = b[117];
        out->reset_reg.register_bit_offset = b[118];
        out->reset_reg.access_size = b[119];
        out->reset_reg.address = rd64(b + 120);
        out->reset_value = b[128];
        /* Bit 10 of FADT flags = RESET_REG_SUP */
        out->reset_reg_supported = ((out->flags & (1U << 10)) != 0) && (out->reset_reg.address != 0);
    }

    /* ACPI 5.1+ ARM_BOOT_ARCH (offset 129, 2 bytes) */
    if (tlen >= 131) {
        out->arm_boot_arch = rd16(b + 129);
    }

    /* ACPI 2.0+ X_FIRMWARE_CTRL (offset 132) & X_DSDT (offset 140) */
    if (tlen >= 140) {
        uint64_t x_facs = rd64(b + 132);
        if (x_facs != 0) {
            out->facs_phys = x_facs;
        }
    }
    if (tlen >= 148) {
        uint64_t x_dsdt = rd64(b + 140);
        if (x_dsdt != 0) {
            out->dsdt_phys = x_dsdt;
        }
    }

    /* Extended X_PM1a_CNT_BLK (offset 172) / X_PM1b_CNT_BLK (offset 184) */
    if (tlen >= 184 && out->pm1a_cnt_blk == 0) {
        uint64_t x_pm1a = rd64(b + 176);
        if (x_pm1a != 0 && x_pm1a <= 0xFFFFFFFFULL) {
            out->pm1a_cnt_blk = (uint32_t)x_pm1a;
        }
    }
    if (tlen >= 196 && out->pm1b_cnt_blk == 0) {
        uint64_t x_pm1b = rd64(b + 188);
        if (x_pm1b != 0 && x_pm1b <= 0xFFFFFFFFULL) {
            out->pm1b_cnt_blk = (uint32_t)x_pm1b;
        }
    }

    return true;
}

size_t acpi_parse_mcfg(const void *mcfg, size_t len,
                       acpi_mcfg_entry_t *out_entries, size_t max_entries)
{
    /* MCFG header is 36-byte SDT header + 8 bytes reserved = 44 bytes. */
    if (!mcfg || !out_entries || max_entries == 0 || len < 44) {
        return 0;
    }
    const uint8_t *b = (const uint8_t *)mcfg;
    if (memcmp(b, "MCFG", 4) != 0) {
        return 0;
    }
    uint32_t tlen = rd32(b + 4);
    if (tlen < 44 || tlen > len) {
        return 0;
    }

    size_t count = 0;
    for (size_t off = 44; off + 16 <= tlen && count < max_entries; off += 16) {
        acpi_mcfg_entry_t e;
        e.base_address = rd64(b + off);
        e.segment_group = rd16(b + off + 8);
        e.start_bus = b[off + 10];
        e.end_bus = b[off + 11];
        if (e.base_address != 0) {
            out_entries[count++] = e;
        }
    }
    return count;
}

bool acpi_parse_madt(const void *madt, size_t len, acpi_parsed_madt_t *out)
{
    /* MADT header: 36-byte SDT + 4B lapic_address + 4B flags = 44 bytes */
    if (!madt || !out || len < 44) {
        return false;
    }
    const uint8_t *b = (const uint8_t *)madt;
    if (memcmp(b, "APIC", 4) != 0) {
        return false;
    }
    uint32_t tlen = rd32(b + 4);
    if (tlen < 44 || tlen > len) {
        return false;
    }

    memset(out, 0, sizeof(*out));
    out->lapic_address = (uint64_t)rd32(b + 36);
    out->flags = rd32(b + 40);

    size_t off = 44;
    while (off + 2 <= tlen) {
        uint8_t type = b[off];
        uint8_t rlen = b[off + 1];
        if (rlen < 2 || off + rlen > tlen) {
            break;
        }
        const uint8_t *r = b + off;
        switch (type) {
            case 0: /* Processor Local APIC */
                if (rlen >= 8 && out->lapic_count < ACPI_MADT_MAX_CPUS) {
                    acpi_madt_lapic_t *l = &out->lapics[out->lapic_count++];
                    l->acpi_uid = r[2];
                    l->apic_id = r[3];
                    l->flags = rd32(r + 4);
                    l->is_x2apic = false;
                }
                break;
            case 1: /* I/O APIC */
                if (rlen >= 12 && out->ioapic_count < ACPI_MADT_MAX_IOAPICS) {
                    acpi_madt_ioapic_t *io = &out->ioapics[out->ioapic_count++];
                    io->ioapic_id = r[2];
                    io->ioapic_addr = rd32(r + 4);
                    io->gsi_base = rd32(r + 8);
                }
                break;
            case 2: /* Interrupt Source Override */
                if (rlen >= 10 && out->iso_count < ACPI_MADT_MAX_ISOS) {
                    acpi_madt_iso_t *iso = &out->isos[out->iso_count++];
                    iso->bus = r[2];
                    iso->source_irq = r[3];
                    iso->gsi = rd32(r + 4);
                    iso->flags = rd16(r + 8);
                }
                break;
            case 5: /* Local APIC Address Override */
                if (rlen >= 12) {
                    out->lapic_address = rd64(r + 4);
                }
                break;
            case 9: /* Processor Local x2APIC */
                if (rlen >= 16 && out->lapic_count < ACPI_MADT_MAX_CPUS) {
                    acpi_madt_lapic_t *l = &out->lapics[out->lapic_count++];
                    l->apic_id = rd32(r + 4);
                    l->flags = rd32(r + 8);
                    l->acpi_uid = rd32(r + 12);
                    l->is_x2apic = true;
                }
                break;
            case 11: /* GIC CPU Interface (GICC) */
                if (rlen >= 76 && out->gicc_count < ACPI_MADT_MAX_CPUS) {
                    acpi_madt_gicc_t *g = &out->giccs[out->gicc_count++];
                    g->cpu_iface_num = rd32(r + 4);
                    g->acpi_uid = rd32(r + 8);
                    g->flags = rd32(r + 12);
                    g->perf_gsiv = rd32(r + 20);
                    g->base_address = rd64(r + 32);
                    g->vgic_maint_irq = rd32(r + 56);
                    g->gicr_base_address = rd64(r + 60);
                    g->mpidr = rd64(r + 68);
                }
                break;
            case 12: /* GIC Distributor (GICD) */
                if (rlen >= 24) {
                    out->gicd.gic_id = rd32(r + 4);
                    out->gicd.base_address = rd64(r + 8);
                    out->gicd.gic_version = r[20];
                    out->gicd.present = true;
                }
                break;
            case 14: /* GIC Redistributor (GICR) */
                if (rlen >= 16 && out->gicr_count < ACPI_MADT_MAX_GICRS) {
                    acpi_madt_gicr_t *gr = &out->gicrs[out->gicr_count++];
                    gr->discovery_base = rd64(r + 4);
                    gr->discovery_length = rd32(r + 12);
                }
                break;
            case 15: /* GIC Interrupt Translation Service (GIC ITS) */
                if (rlen >= 20 && out->gic_its_count < ACPI_MADT_MAX_GIC_ITS) {
                    acpi_madt_gic_its_t *its = &out->gic_its[out->gic_its_count++];
                    its->its_id = rd32(r + 4);
                    its->base_address = rd64(r + 8);
                }
                break;
            default:
                break;
        }
        off += rlen;
    }
    return true;
}

bool acpi_parse_gtdt(const void *gtdt, size_t len, acpi_parsed_gtdt_t *out)
{
    if (!gtdt || !out || len < 96) {
        return false;
    }
    const uint8_t *b = (const uint8_t *)gtdt;
    if (memcmp(b, "GTDT", 4) != 0) {
        return false;
    }
    uint32_t tlen = rd32(b + 4);
    if (tlen < 96 || tlen > len) {
        return false;
    }

    memset(out, 0, sizeof(*out));
    out->cnt_control_base = rd64(b + 36);
    out->secure_el1_gsiv = rd32(b + 48);
    out->secure_el1_flags = rd32(b + 52);
    out->nonsecure_el1_gsiv = rd32(b + 56);
    out->nonsecure_el1_flags = rd32(b + 60);
    out->virtual_el1_gsiv = rd32(b + 64);
    out->virtual_el1_flags = rd32(b + 68);
    out->el2_gsiv = rd32(b + 72);
    out->el2_flags = rd32(b + 76);
    out->cnt_read_base = rd64(b + 80);
    out->platform_timer_count = rd32(b + 88);
    return true;
}

bool acpi_parse_dmar(const void *dmar, size_t len, acpi_parsed_dmar_t *out)
{
    if (!dmar || !out || len < 48) {
        return false;
    }
    const uint8_t *b = (const uint8_t *)dmar;
    if (memcmp(b, "DMAR", 4) != 0) {
        return false;
    }
    uint32_t tlen = rd32(b + 4);
    if (tlen < 48 || tlen > len) {
        return false;
    }

    memset(out, 0, sizeof(*out));
    out->host_address_width = b[36];
    out->flags = b[37];

    size_t off = 48;
    while (off + 4 <= tlen) {
        uint16_t type = rd16(b + off);
        uint16_t rlen = rd16(b + off + 2);
        if (rlen < 4 || off + rlen > tlen) {
            break;
        }
        if (type == 0 && rlen >= 16) { /* DRHD */
            out->drhd_count++;
            if (out->first_drhd_base == 0) {
                out->first_drhd_base = rd64(b + off + 8);
            }
        } else if (type == 1) { /* RMRR */
            out->rmrr_count++;
        }
        off += rlen;
    }
    return true;
}

bool acpi_parse_ivrs(const void *ivrs, size_t len, acpi_parsed_ivrs_t *out)
{
    if (!ivrs || !out || len < 48) {
        return false;
    }
    const uint8_t *b = (const uint8_t *)ivrs;
    if (memcmp(b, "IVRS", 4) != 0) {
        return false;
    }
    uint32_t tlen = rd32(b + 4);
    if (tlen < 48 || tlen > len) {
        return false;
    }

    memset(out, 0, sizeof(*out));
    out->iv_info = rd32(b + 36);

    size_t off = 48;
    while (off + 4 <= tlen) {
        uint8_t type = b[off];
        uint16_t rlen = rd16(b + off + 2);
        if (rlen < 4 || off + rlen > tlen) {
            break;
        }
        if ((type == 0x10 || type == 0x11 || type == 0x40) && rlen >= 16) { /* IVHD */
            out->ivhd_count++;
            if (out->first_ivhd_base == 0) {
                out->first_ivhd_base = rd64(b + off + 8);
            }
        } else if (type == 0x20 || type == 0x21 || type == 0x22) { /* IVMD */
            out->ivmd_count++;
        }
        off += rlen;
    }
    return true;
}

bool acpi_parse_iort(const void *iort, size_t len, acpi_parsed_iort_t *out)
{
    if (!iort || !out || len < 48) {
        return false;
    }
    const uint8_t *b = (const uint8_t *)iort;
    if (memcmp(b, "IORT", 4) != 0) {
        return false;
    }
    uint32_t tlen = rd32(b + 4);
    if (tlen < 48 || tlen > len) {
        return false;
    }

    memset(out, 0, sizeof(*out));
    uint32_t node_count = rd32(b + 36);
    uint32_t node_offset = rd32(b + 40);
    out->node_count = node_count;

    size_t off = node_offset;
    for (uint32_t i = 0; i < node_count && off + 16 <= tlen; ++i) {
        uint8_t type = b[off];
        uint16_t nlen = rd16(b + off + 1);
        if (nlen < 16 || off + nlen > tlen) {
            break;
        }
        switch (type) {
            case 0: out->its_group_count++; break;
            case 1: out->named_component_count++; break;
            case 2: out->pci_rc_count++; break;
            case 3: /* SMMUv1/v2 */
                out->smmu_v1v2_count++;
                if (out->first_smmu_base == 0 && nlen >= 24) {
                    out->first_smmu_base = rd64(b + off + 16);
                }
                break;
            case 4: /* SMMUv3 */
                out->smmu_v3_count++;
                if (out->first_smmu_base == 0 && nlen >= 24) {
                    out->first_smmu_base = rd64(b + off + 16);
                }
                break;
            default:
                break;
        }
        off += nlen;
    }
    return true;
}
