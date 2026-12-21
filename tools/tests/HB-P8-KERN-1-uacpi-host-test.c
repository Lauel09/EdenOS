/* SPDX-License-Identifier: MPL-2.0 */
/*
 * Copyright (c) 2026 EdenOS Project. All rights reserved.
 *
 * Host-side unit verification for P8-KERN-1:
 *   - Compiles against exact Kernel/Extensions/IOACPIFamily/acpi_tables_parser.c
 *     and all 18 vendored upstream MIT uACPI C99 files.
 *   - Exercises ACPI 1.0 RSDT, ACPI 2.0+ XSDT, >1024-byte non-truncated DSDT,
 *     multi-entry MCFG, FADT (PM1a/PM1b/RESET_REG/ARM_BOOT_ARCH/PSCI),
 *     x86 + arm64 MADT (LAPIC/x2APIC/IOAPIC/ISO + GICC/GICD/GICR/GIC ITS),
 *     GTDT, DMAR, IVRS, IORT, and live uACPI AML evaluation (_HID/_UID/_STA/_CRS/_S5).
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#include "acpi_tables_parser.h"

#include <uacpi/uacpi.h>
#include <uacpi/kernel_api.h>
#include <uacpi/namespace.h>
#include <uacpi/utilities.h>
#include <uacpi/tables.h>
#include <uacpi/types.h>

static int g_fails = 0;

#define CHECK(cond, name) do { \
    if (cond) { \
        printf("PASS: [host-unit] %s\n", (name)); \
    } else { \
        printf("FAIL: [host-unit] %s\n", (name)); \
        g_fails++; \
    } \
} while (0)

/* 64 KiB synthetic physical memory arena for mock uACPI OSAL */
#define MOCK_MEM_BASE 0x10000000ULL
#define MOCK_MEM_SIZE (64U * 1024U)
static uint8_t g_mock_mem[MOCK_MEM_SIZE];
static uint64_t g_mock_rsdp_phys = MOCK_MEM_BASE;

static void fix_checksum(uint8_t *buf, size_t len, size_t csum_off)
{
    buf[csum_off] = 0;
    uint8_t sum = 0;
    for (size_t i = 0; i < len; ++i) {
        sum = (uint8_t)(sum + buf[i]);
    }
    buf[csum_off] = (uint8_t)(0U - sum);
}

static void wr16(uint8_t *p, uint16_t v) { memcpy(p, &v, sizeof(v)); }
static void wr32(uint8_t *p, uint32_t v) { memcpy(p, &v, sizeof(v)); }
static void wr64(uint8_t *p, uint64_t v) { memcpy(p, &v, sizeof(v)); }

/* Minimal mock uACPI OSAL */
uacpi_status uacpi_kernel_get_rsdp(uacpi_phys_addr *out)
{
    *out = (uacpi_phys_addr)g_mock_rsdp_phys;
    return UACPI_STATUS_OK;
}

void *uacpi_kernel_map(uacpi_phys_addr addr, uacpi_size len)
{
    if (addr < MOCK_MEM_BASE || addr + len > MOCK_MEM_BASE + MOCK_MEM_SIZE) {
        return NULL;
    }
    return g_mock_mem + (addr - MOCK_MEM_BASE);
}

void uacpi_kernel_unmap(void *addr, uacpi_size len) { (void)addr; (void)len; }

void uacpi_kernel_log(uacpi_log_level lvl, const uacpi_char *msg)
{
    if (lvl <= UACPI_LOG_ERROR) {
        fprintf(stderr, "[uACPI-mock] %s", msg);
    }
}

void *uacpi_kernel_alloc(uacpi_size size) { return calloc(1, size ? size : 1); }
void uacpi_kernel_free(void *mem) { free(mem); }
uacpi_u64 uacpi_kernel_get_nanoseconds_since_boot(void) { return 1000000ULL; }
void uacpi_kernel_stall(uacpi_u8 usec) { (void)usec; }
void uacpi_kernel_sleep(uacpi_u64 msec) { (void)msec; }

uacpi_handle uacpi_kernel_create_semaphore(uacpi_u32 initial_units)
{
    uint32_t *u = (uint32_t *)malloc(sizeof(uint32_t));
    if (u) *u = initial_units;
    return (uacpi_handle)u;
}
void uacpi_kernel_free_semaphore(uacpi_handle h) { free(h); }
uacpi_status uacpi_kernel_wait_for_semaphore(uacpi_handle h, uacpi_u16 t)
{
    (void)t;
    uint32_t *u = (uint32_t *)h;
    if (u && *u > 0) { (*u)--; return UACPI_STATUS_OK; }
    return UACPI_STATUS_OK;
}
void uacpi_kernel_signal_semaphore(uacpi_handle h)
{
    uint32_t *u = (uint32_t *)h;
    if (u) (*u)++;
}
uacpi_thread_id uacpi_kernel_get_thread_id(void) { return (uacpi_thread_id)(uintptr_t)1; }
uacpi_interrupt_state uacpi_kernel_disable_interrupts(void) { return 0; }
void uacpi_kernel_restore_interrupts(uacpi_interrupt_state s) { (void)s; }
uacpi_handle uacpi_kernel_create_spinlock(void) { return (uacpi_handle)(uintptr_t)1; }
void uacpi_kernel_free_spinlock(uacpi_handle h) { (void)h; }
uacpi_cpu_flags uacpi_kernel_lock_spinlock(uacpi_handle h) { (void)h; return 0; }
void uacpi_kernel_unlock_spinlock(uacpi_handle h, uacpi_cpu_flags f) { (void)h; (void)f; }

uacpi_status uacpi_kernel_io_map(uacpi_io_addr b, uacpi_size l, uacpi_handle *o)
{ (void)l; *o = (uacpi_handle)(uintptr_t)(b + 1); return UACPI_STATUS_OK; }
void uacpi_kernel_io_unmap(uacpi_handle h) { (void)h; }
uacpi_status uacpi_kernel_io_read8(uacpi_handle h, uacpi_size o, uacpi_u8 *v) { (void)h; (void)o; *v = 0; return UACPI_STATUS_OK; }
uacpi_status uacpi_kernel_io_read16(uacpi_handle h, uacpi_size o, uacpi_u16 *v) { (void)h; (void)o; *v = 0; return UACPI_STATUS_OK; }
uacpi_status uacpi_kernel_io_read32(uacpi_handle h, uacpi_size o, uacpi_u32 *v) { (void)h; (void)o; *v = 0; return UACPI_STATUS_OK; }
uacpi_status uacpi_kernel_io_write8(uacpi_handle h, uacpi_size o, uacpi_u8 v) { (void)h; (void)o; (void)v; return UACPI_STATUS_OK; }
uacpi_status uacpi_kernel_io_write16(uacpi_handle h, uacpi_size o, uacpi_u16 v) { (void)h; (void)o; (void)v; return UACPI_STATUS_OK; }
uacpi_status uacpi_kernel_io_write32(uacpi_handle h, uacpi_size o, uacpi_u32 v) { (void)h; (void)o; (void)v; return UACPI_STATUS_OK; }

uacpi_status uacpi_kernel_pci_device_open(uacpi_pci_address a, uacpi_handle *o) { (void)a; *o = (uacpi_handle)(uintptr_t)1; return UACPI_STATUS_OK; }
void uacpi_kernel_pci_device_close(uacpi_handle h) { (void)h; }
uacpi_status uacpi_kernel_pci_read8(uacpi_handle h, uacpi_size o, uacpi_u8 *v) { (void)h; (void)o; *v = 0xFF; return UACPI_STATUS_OK; }
uacpi_status uacpi_kernel_pci_read16(uacpi_handle h, uacpi_size o, uacpi_u16 *v) { (void)h; (void)o; *v = 0xFFFF; return UACPI_STATUS_OK; }
uacpi_status uacpi_kernel_pci_read32(uacpi_handle h, uacpi_size o, uacpi_u32 *v) { (void)h; (void)o; *v = 0xFFFFFFFFU; return UACPI_STATUS_OK; }
uacpi_status uacpi_kernel_pci_write8(uacpi_handle h, uacpi_size o, uacpi_u8 v) { (void)h; (void)o; (void)v; return UACPI_STATUS_OK; }
uacpi_status uacpi_kernel_pci_write16(uacpi_handle h, uacpi_size o, uacpi_u16 v) { (void)h; (void)o; (void)v; return UACPI_STATUS_OK; }
uacpi_status uacpi_kernel_pci_write32(uacpi_handle h, uacpi_size o, uacpi_u32 v) { (void)h; (void)o; (void)v; return UACPI_STATUS_OK; }

uacpi_status uacpi_kernel_handle_firmware_request(uacpi_firmware_request *r) { (void)r; return UACPI_STATUS_OK; }
uacpi_status uacpi_kernel_install_interrupt_handler(uacpi_u32 irq, uacpi_interrupt_handler fn, uacpi_handle ctx, uacpi_handle *out)
{ (void)irq; (void)fn; (void)ctx; *out = (uacpi_handle)(uintptr_t)1; return UACPI_STATUS_OK; }
uacpi_status uacpi_kernel_uninstall_interrupt_handler(uacpi_interrupt_handler fn, uacpi_handle h) { (void)fn; (void)h; return UACPI_STATUS_OK; }
uacpi_handle uacpi_kernel_create_work_item(void) { return (uacpi_handle)(uintptr_t)1; }
void uacpi_kernel_free_work_item(uacpi_handle h) { (void)h; }
void uacpi_kernel_schedule_work(uacpi_work_type t, uacpi_handle w, uacpi_work_handler fn, uacpi_handle c) { (void)t; (void)w; if (fn) fn(c); }
uacpi_status uacpi_kernel_wait_for_work_completion(void) { return UACPI_STATUS_OK; }

static void init_sdt_hdr(uint8_t *p, const char sig[4], uint32_t len, uint8_t rev)
{
    memset(p, 0, len);
    memcpy(p, sig, 4);
    wr32(p + 4, len);
    p[8] = rev;
    memcpy(p + 10, "EDENOS", 6);
    memcpy(p + 16, "P8KERN1 ", 8);
    wr32(p + 24, 1);
    memcpy(p + 28, "EDEN", 4);
    wr32(p + 32, 1);
}

/* Build a >1024-byte DSDT containing valid AML:
 *   Name(\_S5, Package(2){ 0x05, 0x05 })
 *   Scope(\_SB) {
 *     Device(DEV0) {
 *       Name(_HID, "PNP0A08")
 *       Name(_UID, 0x01)
 *       Name(_STA, 0x0F)
 *       Name(_CRS, Buffer(2){ 0x79, 0x00 }) // EndTag
 *     }
 *   }
 * Followed by >1500 NOP (0xA3) padding bytes to verify >1024-byte DSDT parsing.
 */
static size_t build_large_dsdt(uint8_t *dst)
{
    uint8_t aml[256];
    size_t n = 0;

    /* Name(_S5_, Package(2) { 0x05, 0x05 }) */
    aml[n++] = 0x08; /* NameOp */
    memcpy(aml + n, "_S5_", 4); n += 4;
    aml[n++] = 0x12; /* PackageOp */
    aml[n++] = 0x06; /* PkgLength = 6 (1 len + 1 numElems + 2*2 bytes) */
    aml[n++] = 0x02; /* NumElements = 2 */
    aml[n++] = 0x0A; aml[n++] = 0x05; /* BytePrefix 5 */
    aml[n++] = 0x0A; aml[n++] = 0x05; /* BytePrefix 5 */

    /* Build Device(DEV0) body first */
    uint8_t dev_body[128];
    size_t dn = 0;
    /* Name(_HID, "PNP0A08") */
    dev_body[dn++] = 0x08;
    memcpy(dev_body + dn, "_HID", 4); dn += 4;
    dev_body[dn++] = 0x0D; /* StringPrefix */
    memcpy(dev_body + dn, "PNP0A08", 8); dn += 8; /* includes NUL */
    /* Name(_UID, 1) */
    dev_body[dn++] = 0x08;
    memcpy(dev_body + dn, "_UID", 4); dn += 4;
    dev_body[dn++] = 0x0A; dev_body[dn++] = 0x01;
    /* Name(_STA, 0x0F) */
    dev_body[dn++] = 0x08;
    memcpy(dev_body + dn, "_STA", 4); dn += 4;
    dev_body[dn++] = 0x0A; dev_body[dn++] = 0x0F;
    /* Name(_CRS, Buffer(2){ 0x79, 0x00 }) */
    dev_body[dn++] = 0x08;
    memcpy(dev_body + dn, "_CRS", 4); dn += 4;
    dev_body[dn++] = 0x11; /* BufferOp */
    dev_body[dn++] = 0x05; /* PkgLength = 5 (1 len + 2 bufsize + 2 data) */
    dev_body[dn++] = 0x0A; dev_body[dn++] = 0x02; /* BufferSize = 2 */
    dev_body[dn++] = 0x79; dev_body[dn++] = 0x00; /* EndTag */

    /* DeviceOp: 0x5B 0x82 PkgLen(1B) "DEV0" dev_body */
    uint8_t dev_blk[160];
    size_t dbn = 0;
    dev_blk[dbn++] = 0x5B; dev_blk[dbn++] = 0x82;
    size_t dev_pkg_len = 1 + 4 + dn; /* PkgLen < 64 => 1-byte encoding */
    dev_blk[dbn++] = (uint8_t)dev_pkg_len;
    memcpy(dev_blk + dbn, "DEV0", 4); dbn += 4;
    memcpy(dev_blk + dbn, dev_body, dn); dbn += dn;

    /* Scope(_SB_) { dev_blk } */
    aml[n++] = 0x10; /* ScopeOp */
    size_t scope_pkg_len = 2 + 4 + dbn; /* 2-byte PkgLength encoding */
    aml[n++] = (uint8_t)(0x40 | (scope_pkg_len & 0x0F));
    aml[n++] = (uint8_t)((scope_pkg_len >> 4) & 0xFF);
    memcpy(aml + n, "_SB_", 4); n += 4;
    memcpy(aml + n, dev_blk, dbn); n += dbn;

    /* Total DSDT length = 2048 bytes (> 1024 bytes, padded with AML NoopOp 0xA3) */
    const uint32_t total_len = 2048;
    init_sdt_hdr(dst, "DSDT", total_len, 2);
    memcpy(dst + 36, aml, n);
    memset(dst + 36 + n, 0xA3, total_len - 36 - n);
    fix_checksum(dst, total_len, 9);
    return total_len;
}

int main(void)
{
    memset(g_mock_mem, 0, sizeof(g_mock_mem));

    /* Layout tables in g_mock_mem */
    size_t off_rsdp = 0x0000;
    size_t off_rsdt = 0x0100;
    size_t off_xsdt = 0x0200;
    size_t off_fadt = 0x0400;
    size_t off_facs = 0x0600;
    size_t off_mcfg = 0x0800;
    size_t off_madt = 0x0A00;
    size_t off_gtdt = 0x0E00;
    size_t off_dmar = 0x1000;
    size_t off_ivrs = 0x1200;
    size_t off_iort = 0x1400;
    size_t off_dsdt = 0x2000; /* 2048 bytes */

    /* 1. Build 2048-byte DSDT */
    size_t dsdt_len = build_large_dsdt(g_mock_mem + off_dsdt);
    CHECK(dsdt_len == 2048 && acpi_validate_checksum(g_mock_mem + off_dsdt, dsdt_len),
          "DSDT >1024B (2048B) constructed with valid checksum");

    /* 2. Build FACS */
    memcpy(g_mock_mem + off_facs, "FACS", 4);
    wr32(g_mock_mem + off_facs + 4, 64);

    /* 3. Build FADT (v5, 268 bytes) */
    uint8_t *fadt = g_mock_mem + off_fadt;
    init_sdt_hdr(fadt, "FACP", 268, 5);
    wr32(fadt + 36, (uint32_t)(MOCK_MEM_BASE + off_facs));
    wr32(fadt + 40, (uint32_t)(MOCK_MEM_BASE + off_dsdt));
    wr16(fadt + 46, 9);      /* SCI_INT */
    wr32(fadt + 56, 0x0600); /* PM1a_EVT_BLK */
    wr32(fadt + 64, 0x0604); /* PM1a_CNT_BLK */
    wr32(fadt + 68, 0x0608); /* PM1b_CNT_BLK */
    fadt[88] = 4;            /* PM1_EVT_LEN */
    fadt[89] = 2;            /* PM1_CNT_LEN */
    wr32(fadt + 112, (1U << 10)); /* RESET_REG_SUP */
    fadt[116] = 1;           /* SystemIO */
    fadt[117] = 8;
    wr64(fadt + 120, 0x0CF9ULL);
    fadt[128] = 0x06;        /* RESET_VALUE */
    wr16(fadt + 129, 0x0003); /* ARM_BOOT_ARCH: PSCI_COMPLIANT | PSCI_USE_HVC */
    wr64(fadt + 132, MOCK_MEM_BASE + off_facs);
    wr64(fadt + 140, MOCK_MEM_BASE + off_dsdt);
    fix_checksum(fadt, 268, 9);

    acpi_parsed_fadt_t pfadt;
    CHECK(acpi_parse_fadt(fadt, 268, &pfadt) &&
          pfadt.pm1a_cnt_blk == 0x0604 &&
          pfadt.pm1b_cnt_blk == 0x0608 &&
          pfadt.reset_reg_supported &&
          pfadt.reset_reg.address == 0x0CF9ULL &&
          pfadt.reset_value == 0x06 &&
          pfadt.arm_boot_arch == 0x0003 &&
          pfadt.dsdt_phys == MOCK_MEM_BASE + off_dsdt,
          "FADT parsing (PM1a/PM1b/RESET_REG/ARM_BOOT_ARCH/X_DSDT)");

    /* 4. Build Multi-entry MCFG (3 allocation entries) */
    uint8_t *mcfg = g_mock_mem + off_mcfg;
    init_sdt_hdr(mcfg, "MCFG", 44 + 3 * 16, 1);
    wr64(mcfg + 44 + 0,  0xB0000000ULL); wr16(mcfg + 44 + 8,  0); mcfg[44 + 10] = 0;  mcfg[44 + 11] = 255;
    wr64(mcfg + 60 + 0,  0xC0000000ULL); wr16(mcfg + 60 + 8,  1); mcfg[60 + 10] = 0;  mcfg[60 + 11] = 63;
    wr64(mcfg + 76 + 0,  0x4010000000ULL); wr16(mcfg + 76 + 8, 2); mcfg[76 + 10] = 64; mcfg[76 + 11] = 127;
    fix_checksum(mcfg, 44 + 48, 9);

    acpi_mcfg_entry_t mcfg_entries[8];
    size_t mcfg_n = acpi_parse_mcfg(mcfg, 44 + 48, mcfg_entries, 8);
    CHECK(mcfg_n == 3 &&
          mcfg_entries[0].base_address == 0xB0000000ULL && mcfg_entries[0].end_bus == 255 &&
          mcfg_entries[1].segment_group == 1 && mcfg_entries[1].end_bus == 63 &&
          mcfg_entries[2].base_address == 0x4010000000ULL && mcfg_entries[2].start_bus == 64 && mcfg_entries[2].end_bus == 127,
          "Multi-entry MCFG parsing (3 segments preserved)");

    /* 5. Build dual-arch MADT (x86 LAPIC + x2APIC + 2x IOAPIC + ISO + arm64 GICC + GICD + GICR + ITS) */
    uint8_t *madt = g_mock_mem + off_madt;
    size_t mpos = 44;
    /* LAPIC */
    madt[mpos] = 0; madt[mpos + 1] = 8; madt[mpos + 2] = 0; madt[mpos + 3] = 0; wr32(madt + mpos + 4, 1); mpos += 8;
    /* x2APIC */
    madt[mpos] = 9; madt[mpos + 1] = 16; wr32(madt + mpos + 4, 256); wr32(madt + mpos + 8, 1); wr32(madt + mpos + 12, 1); mpos += 16;
    /* IOAPIC 0 & 1 */
    madt[mpos] = 1; madt[mpos + 1] = 12; madt[mpos + 2] = 0; wr32(madt + mpos + 4, 0xFEC00000U); wr32(madt + mpos + 8, 0); mpos += 12;
    madt[mpos] = 1; madt[mpos + 1] = 12; madt[mpos + 2] = 1; wr32(madt + mpos + 4, 0xFEC01000U); wr32(madt + mpos + 8, 24); mpos += 12;
    /* ISO */
    madt[mpos] = 2; madt[mpos + 1] = 10; madt[mpos + 2] = 0; madt[mpos + 3] = 0; wr32(madt + mpos + 4, 2); wr16(madt + mpos + 8, 0); mpos += 10;
    /* GICC (80B) */
    madt[mpos] = 11; madt[mpos + 1] = 80; wr32(madt + mpos + 4, 0); wr32(madt + mpos + 8, 0); wr32(madt + mpos + 12, 1);
    wr64(madt + mpos + 32, 0x08010000ULL); wr64(madt + mpos + 68, 0x80000000ULL); mpos += 80;
    /* GICD (24B) */
    madt[mpos] = 12; madt[mpos + 1] = 24; wr32(madt + mpos + 4, 0); wr64(madt + mpos + 8, 0x08000000ULL); madt[mpos + 20] = 3; mpos += 24;
    /* GICR (16B) */
    madt[mpos] = 14; madt[mpos + 1] = 16; wr64(madt + mpos + 4, 0x080A0000ULL); wr32(madt + mpos + 12, 0x00F60000U); mpos += 16;
    /* GIC ITS (20B) */
    madt[mpos] = 15; madt[mpos + 1] = 20; wr32(madt + mpos + 4, 0); wr64(madt + mpos + 8, 0x08080000ULL); mpos += 20;

    init_sdt_hdr(madt, "APIC", (uint32_t)mpos, 5);
    /* Restore body after init_sdt_hdr zeroed header+body? Re-write header only: */
    /* Wait: init_sdt_hdr zeroes len! Let's initialize header first properly: */
    {
        uint8_t saved[256];
        memcpy(saved, madt + 44, mpos - 44);
        init_sdt_hdr(madt, "APIC", (uint32_t)mpos, 5);
        wr32(madt + 36, 0xFEE00000U);
        wr32(madt + 40, 1);
        memcpy(madt + 44, saved, mpos - 44);
        fix_checksum(madt, mpos, 9);
    }

    /* Re-populate body properly (since init_sdt_hdr wasn't called yet above) */
    mpos = 44;
    madt[mpos] = 0; madt[mpos + 1] = 8; madt[mpos + 2] = 0; madt[mpos + 3] = 0; wr32(madt + mpos + 4, 1); mpos += 8;
    madt[mpos] = 9; madt[mpos + 1] = 16; wr32(madt + mpos + 4, 256); wr32(madt + mpos + 8, 1); wr32(madt + mpos + 12, 1); mpos += 16;
    madt[mpos] = 1; madt[mpos + 1] = 12; madt[mpos + 2] = 0; wr32(madt + mpos + 4, 0xFEC00000U); wr32(madt + mpos + 8, 0); mpos += 12;
    madt[mpos] = 1; madt[mpos + 1] = 12; madt[mpos + 2] = 1; wr32(madt + mpos + 4, 0xFEC01000U); wr32(madt + mpos + 8, 24); mpos += 12;
    madt[mpos] = 2; madt[mpos + 1] = 10; madt[mpos + 2] = 0; madt[mpos + 3] = 0; wr32(madt + mpos + 4, 2); wr16(madt + mpos + 8, 0); mpos += 10;
    madt[mpos] = 11; madt[mpos + 1] = 80; wr32(madt + mpos + 4, 0); wr32(madt + mpos + 8, 0); wr32(madt + mpos + 12, 1);
    wr64(madt + mpos + 32, 0x08010000ULL); wr64(madt + mpos + 68, 0x80000000ULL); mpos += 80;
    madt[mpos] = 12; madt[mpos + 1] = 24; wr32(madt + mpos + 4, 0); wr64(madt + mpos + 8, 0x08000000ULL); madt[mpos + 20] = 3; mpos += 24;
    madt[mpos] = 14; madt[mpos + 1] = 16; wr64(madt + mpos + 4, 0x080A0000ULL); wr32(madt + mpos + 12, 0x00F60000U); mpos += 16;
    madt[mpos] = 15; madt[mpos + 1] = 20; wr32(madt + mpos + 4, 0); wr64(madt + mpos + 8, 0x08080000ULL); mpos += 20;
    fix_checksum(madt, mpos, 9);

    acpi_parsed_madt_t pmadt;
    CHECK(acpi_parse_madt(madt, mpos, &pmadt) &&
          pmadt.lapic_count == 2 && pmadt.ioapic_count == 2 && pmadt.iso_count == 1 &&
          pmadt.gicc_count == 1 && pmadt.gicd.present && pmadt.gicd.gic_version == 3 &&
          pmadt.gicr_count == 1 && pmadt.gic_its_count == 1 &&
          pmadt.gic_its[0].base_address == 0x08080000ULL,
          "Dual-arch MADT parsing (x86 LAPIC/x2APIC/IOAPIC/ISO + arm64 GICC/GICD/GICR/ITS)");

    /* 6. Build GTDT, DMAR, IVRS, IORT */
    uint8_t *gtdt = g_mock_mem + off_gtdt;
    init_sdt_hdr(gtdt, "GTDT", 96, 3);
    wr64(gtdt + 36, 0x09000000ULL);
    wr32(gtdt + 56, 30); /* NS EL1 */
    wr32(gtdt + 64, 27); /* Virt EL1 */
    wr32(gtdt + 72, 26); /* EL2 */
    fix_checksum(gtdt, 96, 9);
    acpi_parsed_gtdt_t pgtdt;
    CHECK(acpi_parse_gtdt(gtdt, 96, &pgtdt) && pgtdt.nonsecure_el1_gsiv == 30 && pgtdt.virtual_el1_gsiv == 27,
          "GTDT parsing (arm64 generic timer GSIVs)");

    uint8_t *dmar = g_mock_mem + off_dmar;
    init_sdt_hdr(dmar, "DMAR", 64, 1);
    dmar[36] = 38; /* HAW */
    wr16(dmar + 48, 0); wr16(dmar + 50, 16); wr64(dmar + 56, 0xFED90000ULL);
    fix_checksum(dmar, 64, 9);
    acpi_parsed_dmar_t pdmar;
    CHECK(acpi_parse_dmar(dmar, 64, &pdmar) && pdmar.drhd_count == 1 && pdmar.first_drhd_base == 0xFED90000ULL,
          "DMAR (Intel VT-d) parsing");

    uint8_t *ivrs = g_mock_mem + off_ivrs;
    init_sdt_hdr(ivrs, "IVRS", 64, 1);
    ivrs[48] = 0x10; wr16(ivrs + 50, 16); wr64(ivrs + 56, 0xFEB00000ULL);
    fix_checksum(ivrs, 64, 9);
    acpi_parsed_ivrs_t pivrs;
    CHECK(acpi_parse_ivrs(ivrs, 64, &pivrs) && pivrs.ivhd_count == 1 && pivrs.first_ivhd_base == 0xFEB00000ULL,
          "IVRS (AMD-Vi) parsing");

    uint8_t *iort = g_mock_mem + off_iort;
    init_sdt_hdr(iort, "IORT", 72, 3);
    wr32(iort + 36, 1); /* 1 node */
    wr32(iort + 40, 48);
    iort[48] = 4; /* SMMUv3 */
    wr16(iort + 49, 24);
    wr64(iort + 64, 0x09050000ULL);
    fix_checksum(iort, 72, 9);
    acpi_parsed_iort_t piort;
    CHECK(acpi_parse_iort(iort, 72, &piort) && piort.smmu_v3_count == 1 && piort.first_smmu_base == 0x09050000ULL,
          "IORT (ARM SMMUv3) parsing");

    /* 7. Build both ACPI 1.0 RSDT and ACPI 2.0+ XSDT */
    uint8_t *rsdt = g_mock_mem + off_rsdt;
    init_sdt_hdr(rsdt, "RSDT", 36 + 7 * 4, 1);
    wr32(rsdt + 36,  (uint32_t)(MOCK_MEM_BASE + off_fadt));
    wr32(rsdt + 40,  (uint32_t)(MOCK_MEM_BASE + off_mcfg));
    wr32(rsdt + 44,  (uint32_t)(MOCK_MEM_BASE + off_madt));
    wr32(rsdt + 48,  (uint32_t)(MOCK_MEM_BASE + off_gtdt));
    wr32(rsdt + 52,  (uint32_t)(MOCK_MEM_BASE + off_dmar));
    wr32(rsdt + 56,  (uint32_t)(MOCK_MEM_BASE + off_ivrs));
    wr32(rsdt + 60,  (uint32_t)(MOCK_MEM_BASE + off_iort));
    fix_checksum(rsdt, 36 + 28, 9);

    uint8_t *xsdt = g_mock_mem + off_xsdt;
    init_sdt_hdr(xsdt, "XSDT", 36 + 7 * 8, 1);
    wr64(xsdt + 36,  MOCK_MEM_BASE + off_fadt);
    wr64(xsdt + 44,  MOCK_MEM_BASE + off_mcfg);
    wr64(xsdt + 52,  MOCK_MEM_BASE + off_madt);
    wr64(xsdt + 60,  MOCK_MEM_BASE + off_gtdt);
    wr64(xsdt + 68,  MOCK_MEM_BASE + off_dmar);
    wr64(xsdt + 76,  MOCK_MEM_BASE + off_ivrs);
    wr64(xsdt + 84,  MOCK_MEM_BASE + off_iort);
    fix_checksum(xsdt, 36 + 56, 9);

    /* RSDP v2 pointing to both RSDT & XSDT */
    uint8_t *rsdp = g_mock_mem + off_rsdp;
    memcpy(rsdp, "RSD PTR ", 8);
    memcpy(rsdp + 9, "EDENOS", 6);
    rsdp[15] = 2; /* rev 2 */
    wr32(rsdp + 16, (uint32_t)(MOCK_MEM_BASE + off_rsdt));
    wr32(rsdp + 20, 36);
    wr64(rsdp + 24, MOCK_MEM_BASE + off_xsdt);
    fix_checksum(rsdp, 20, 8);
    fix_checksum(rsdp, 36, 32);

    uint64_t sdt_phys = 0;
    bool is_xsdt = false;
    uint64_t addrs[16];
    CHECK(acpi_validate_rsdp(rsdp, 36, &sdt_phys, &is_xsdt) && is_xsdt && sdt_phys == MOCK_MEM_BASE + off_xsdt,
          "RSDP v2 validation selects XSDT");
    CHECK(acpi_parse_root_sdt(xsdt, 36 + 56, true, addrs, 16) == 7,
          "XSDT root table enumeration (7 tables)");
    CHECK(acpi_parse_root_sdt(rsdt, 36 + 28, false, addrs, 16) == 7,
          "RSDT ACPI 1.0 root table enumeration (7 tables)");

    /* 8. Boot real vendored uACPI engine against synthetic >1024B DSDT */
    uacpi_status st = uacpi_initialize(0);
    CHECK(st == UACPI_STATUS_OK, "uacpi_initialize(0) succeeds");
    st = uacpi_namespace_load();
    CHECK(st == UACPI_STATUS_OK, "uacpi_namespace_load() parses 2048B DSDT AML");
    st = uacpi_namespace_initialize();
    CHECK(st == UACPI_STATUS_OK, "uacpi_namespace_initialize() succeeds");

    uacpi_namespace_node *dev0 = NULL;
    st = uacpi_namespace_node_find(uacpi_namespace_root(), "\\_SB.DEV0", &dev0);
    CHECK(st == UACPI_STATUS_OK && dev0 != NULL, "uACPI found \\_SB.DEV0 in namespace");

    uacpi_namespace_node_info *info = NULL;
    if (dev0) {
        st = uacpi_get_namespace_node_info(dev0, &info);
        CHECK(st == UACPI_STATUS_OK && info &&
              (info->flags & UACPI_NS_NODE_INFO_HAS_HID) &&
              strcmp(info->hid.value, "PNP0A08") == 0 &&
              (info->flags & UACPI_NS_NODE_INFO_HAS_UID) &&
              strcmp(info->uid.value, "1") == 0,
              "uACPI _HID=\"PNP0A08\" & _UID=\"1\" evaluation");
        if (info) uacpi_free_namespace_node_info(info);

        uacpi_u32 sta = 0;
        CHECK(uacpi_eval_sta(dev0, &sta) == UACPI_STATUS_OK && sta == 0x0F,
              "uACPI _STA AML evaluation == 0x0F");

        uacpi_object *crs = NULL;
        uacpi_data_view crs_view;
        CHECK(uacpi_eval(dev0, "_CRS", NULL, &crs) == UACPI_STATUS_OK && crs &&
              uacpi_object_get_string_or_buffer(crs, &crs_view) == UACPI_STATUS_OK &&
              crs_view.length == 2 && crs_view.bytes[0] == 0x79,
              "uACPI _CRS buffer evaluation");
        if (crs) uacpi_object_unref(crs);
    }

    uacpi_object *s5 = NULL;
    uacpi_object_array s5_pkg;
    uacpi_u64 typa = 0;
    CHECK(uacpi_eval(uacpi_namespace_root(), "_S5", NULL, &s5) == UACPI_STATUS_OK && s5 &&
          uacpi_object_get_package(s5, &s5_pkg) == UACPI_STATUS_OK && s5_pkg.count == 2 &&
          uacpi_object_get_integer(s5_pkg.objects[0], &typa) == UACPI_STATUS_OK && typa == 5,
          "uACPI \\_S5 sleep package evaluation == 5");
    if (s5) uacpi_object_unref(s5);

    printf("HB-P8-KERN-1-HOST-UNIT: %s FAILS=%d\n", g_fails == 0 ? "PASS" : "FAIL", g_fails);
    return g_fails == 0 ? 0 : 1;
}
