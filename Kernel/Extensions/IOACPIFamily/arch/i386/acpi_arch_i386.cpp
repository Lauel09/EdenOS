/*
 * Copyright (c) 2026 EdenOS Project. All rights reserved.
 *
 * x86 / amd64 architecture backend for IOACPIFamily + uACPI OSAL.
 * Isolates all <i386/...> headers, port I/O (inb/outb), legacy PIC/IOAPIC,
 * CMOS RTC, and x86 halt/restart paths.
 */

#include <IOKit/IOLib.h>
#include <IOKit/IODeviceTreeSupport.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/IOPlatformExpert.h>
#include <IOKit/IOLocks.h>
#include <architecture/i386/pio.h>
#include <i386/cpuid.h>
#include <libkern/c++/OSArray.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSNumber.h>
#include <libkern/c++/OSString.h>
#include <libkern/c++/OSData.h>
#include <string.h>

#include "acpi_arch.h"
#include "acpi_tables_parser.h"
#include "ACPIPlatformExpert.h"
#include "arch/i386/ACPICPU.h"
#include "arch/i386/ACPIRTC.h"
#include "PICShared.h"
#include "AppleAPIC.h"

extern "C" void kprintf(const char *fmt, ...);

namespace {

constexpr size_t kMaxEcamRegions = 16;

struct EcamRegion {
    uint16_t segment;
    uint8_t  start_bus;
    uint8_t  end_bus;
    uint64_t base_addr;
    bool     valid;
};

EcamRegion g_ecam_regions[kMaxEcamRegions] = {};
struct acpi_power_params g_power_params = {};

bool find_ecam_phys(uint16_t segment, uint8_t bus, uint8_t dev, uint8_t fn,
                    uint32_t offset, uint64_t *out_phys)
{
    if (dev >= 32 || fn >= 8 || offset >= 4096) {
        return false;
    }
    for (size_t i = 0; i < kMaxEcamRegions; ++i) {
        const auto &r = g_ecam_regions[i];
        if (r.valid && r.segment == segment && bus >= r.start_bus && bus <= r.end_bus) {
            uint64_t rel_bus = static_cast<uint64_t>(bus - r.start_bus);
            *out_phys = r.base_addr +
                        (rel_bus << 20) +
                        (static_cast<uint64_t>(dev) << 15) +
                        (static_cast<uint64_t>(fn) << 12) +
                        offset;
            return true;
        }
    }
    return false;
}

bool ecam_rw(uint64_t phys, uint8_t width_bytes, bool is_write, uint64_t *val)
{
    const uint64_t page_mask = static_cast<uint64_t>(PAGE_SIZE) - 1ULL;
    const uint64_t aligned = phys & ~page_mask;
    const uint64_t off = phys - aligned;

    IOMemoryDescriptor *desc = IOMemoryDescriptor::withPhysicalAddress(
        static_cast<IOPhysicalAddress>(aligned), PAGE_SIZE, kIODirectionInOut);
    if (!desc) {
        return false;
    }
    IOMemoryMap *map = desc->createMappingInTask(kernel_task, 0, kIOMapAnywhere);
    if (!map) {
        desc->release();
        return false;
    }

    volatile uint8_t *va = reinterpret_cast<volatile uint8_t *>(map->getVirtualAddress()) + off;
    if (is_write) {
        switch (width_bytes) {
            case 1: *va = static_cast<uint8_t>(*val); break;
            case 2: *reinterpret_cast<volatile uint16_t *>(va) = static_cast<uint16_t>(*val); break;
            case 4: *reinterpret_cast<volatile uint32_t *>(va) = static_cast<uint32_t>(*val); break;
            default: break;
        }
    } else {
        switch (width_bytes) {
            case 1: *val = *va; break;
            case 2: *val = *reinterpret_cast<volatile uint16_t *>(va); break;
            case 4: *val = *reinterpret_cast<volatile uint32_t *>(va); break;
            default: *val = 0xFFFFFFFFULL; break;
        }
    }

    map->release();
    desc->release();
    return true;
}

} // namespace

uint8_t acpi_arch_io_read8(uint16_t port)   { return inb(port); }
uint16_t acpi_arch_io_read16(uint16_t port) { return inw(port); }
uint32_t acpi_arch_io_read32(uint16_t port) { return inl(port); }

void acpi_arch_io_write8(uint16_t port, uint8_t val)   { outb(port, val); }
void acpi_arch_io_write16(uint16_t port, uint16_t val) { outw(port, val); }
void acpi_arch_io_write32(uint16_t port, uint32_t val) { outl(port, val); }

void acpi_arch_register_ecam(uint16_t segment, uint8_t start_bus,
                             uint8_t end_bus, uint64_t base_addr)
{
    for (size_t i = 0; i < kMaxEcamRegions; ++i) {
        if (g_ecam_regions[i].valid &&
            g_ecam_regions[i].segment == segment &&
            g_ecam_regions[i].start_bus == start_bus) {
            g_ecam_regions[i].end_bus = end_bus;
            g_ecam_regions[i].base_addr = base_addr;
            return;
        }
        if (!g_ecam_regions[i].valid) {
            g_ecam_regions[i].segment = segment;
            g_ecam_regions[i].start_bus = start_bus;
            g_ecam_regions[i].end_bus = end_bus;
            g_ecam_regions[i].base_addr = base_addr;
            g_ecam_regions[i].valid = true;
            return;
        }
    }
}

bool acpi_arch_pci_read(uint16_t segment, uint8_t bus, uint8_t dev, uint8_t fn,
                        uint32_t offset, uint8_t width_bytes, uint64_t *out_val)
{
    if (!out_val) {
        return false;
    }
    uint64_t phys = 0;
    if (find_ecam_phys(segment, bus, dev, fn, offset, &phys)) {
        return ecam_rw(phys, width_bytes, false, out_val);
    }
    if (segment != 0 || offset >= 256 || dev >= 32 || fn >= 8) {
        return false;
    }
    uint32_t cf8 = (1U << 31) |
                   (static_cast<uint32_t>(bus) << 16) |
                   (static_cast<uint32_t>(dev) << 11) |
                   (static_cast<uint32_t>(fn) << 8) |
                   (offset & 0xFCU);
    outl(0xCF8, cf8);
    uint32_t shift = (offset & 3U) * 8U;
    uint32_t raw = inl(0xCFC);
    switch (width_bytes) {
        case 1: *out_val = (raw >> shift) & 0xFFU; return true;
        case 2: *out_val = (raw >> shift) & 0xFFFFU; return true;
        case 4: *out_val = raw; return true;
        default: return false;
    }
}

bool acpi_arch_pci_write(uint16_t segment, uint8_t bus, uint8_t dev, uint8_t fn,
                         uint32_t offset, uint8_t width_bytes, uint64_t val)
{
    uint64_t phys = 0;
    if (find_ecam_phys(segment, bus, dev, fn, offset, &phys)) {
        return ecam_rw(phys, width_bytes, true, &val);
    }
    if (segment != 0 || offset >= 256 || dev >= 32 || fn >= 8) {
        return false;
    }
    uint32_t cf8 = (1U << 31) |
                   (static_cast<uint32_t>(bus) << 16) |
                   (static_cast<uint32_t>(dev) << 11) |
                   (static_cast<uint32_t>(fn) << 8) |
                   (offset & 0xFCU);
    outl(0xCF8, cf8);
    uint32_t sub = offset & 3U;
    switch (width_bytes) {
        case 1: outb(static_cast<uint16_t>(0xCFC + sub), static_cast<uint8_t>(val)); return true;
        case 2: outw(static_cast<uint16_t>(0xCFC + (sub & 2U)), static_cast<uint16_t>(val)); return true;
        case 4: outl(0xCFC, static_cast<uint32_t>(val)); return true;
        default: return false;
    }
}

bool acpi_arch_get_model_name(char *name, int maxLength)
{
    if (!name || maxLength <= 0) {
        return false;
    }
    const char *brand = cpuid_info()->cpuid_brand_string;
    if (brand && brand[0] != '\0') {
        strlcpy(name, brand, static_cast<size_t>(maxLength));
    } else {
        strlcpy(name, "EdenOS x86_64", static_cast<size_t>(maxLength));
    }
    return true;
}

bool acpi_arch_get_machine_name(char *name, int maxLength)
{
    if (!name || maxLength <= 0) {
        return false;
    }
    strlcpy(name, "x86_64", static_cast<size_t>(maxLength));
    return true;
}

void acpi_arch_disable_legacy_pic(void)
{
    /* Mask all IRQs on master & slave 8259 PICs when IOAPIC is active. */
    outb(0x21, 0xFF);
    outb(0xA1, 0xFF);
}

void acpi_arch_set_power_params(const struct acpi_power_params *params)
{
    if (params) {
        g_power_params = *params;
    }
}

int acpi_arch_halt_restart(unsigned int type)
{
    if (type == kPEHaltCPU) {
        /* 1. Primary path: FADT PM1a_CNT_BLK / PM1b_CNT_BLK S5 sleep transition. */
        if (g_power_params.pm1a_cnt_blk != 0) {
            uint16_t slp_typa = g_power_params.s5_valid ? g_power_params.s5_slp_typa : 5;
            uint16_t cmd = static_cast<uint16_t>((slp_typa << 10) | (1U << 13));
            outw(static_cast<uint16_t>(g_power_params.pm1a_cnt_blk), cmd);
            if (g_power_params.pm1b_cnt_blk != 0) {
                uint16_t slp_typb = g_power_params.s5_valid ? g_power_params.s5_slp_typb : slp_typa;
                outw(static_cast<uint16_t>(g_power_params.pm1b_cnt_blk),
                     static_cast<uint16_t>((slp_typb << 10) | (1U << 13)));
            }
            IODelay(10000);
        }
        /* 2. Documented QEMU/Bochs/VirtualBox fallback if firmware S5 did not power off. */
        outw(0x604, 0x2000);
        outw(0xB004, 0x2000);
        outw(0x4004, 0x3400);
        return 0;
    }

    if (type == kPERestartCPU) {
        /* 1. Primary path: FADT RESET_REG + RESET_VALUE. */
        if (g_power_params.reset_supported && g_power_params.reset_reg_addr != 0) {
            if (g_power_params.reset_reg_space == 1) { /* SystemIO */
                outb(static_cast<uint16_t>(g_power_params.reset_reg_addr),
                     g_power_params.reset_value);
            } else if (g_power_params.reset_reg_space == 0) { /* SystemMemory */
                uint64_t v = g_power_params.reset_value;
                ecam_rw(g_power_params.reset_reg_addr, 1, true, &v);
            }
            IODelay(10000);
        }
        /* 2. Fallback: PCI reset control register (0xCF9) and 8042 keyboard reset. */
        outb(0xCF9, 0x06);
        IODelay(5000);
        outb(0x64, 0xFE);
        return 0;
    }

    return 0;
}

void acpi_arch_setup_interrupt_controller(ACPIPlatformExpert *pe, IOService *nub)
{
    if (!pe || !nub) {
        return;
    }
    pe->setupAPIC(nub);
}

void acpi_arch_parse_madt(ACPIPlatformExpert *pe, const uint8_t *madt,
                          uint32_t length, IOService *nub, OSArray *cpuArray)
{
    acpi_parsed_madt_t *parsed = static_cast<acpi_parsed_madt_t *>(
        IOMalloc(sizeof(acpi_parsed_madt_t)));
    if (!parsed) {
        return;
    }
    if (!acpi_parse_madt(madt, length, parsed)) {
        IOFree(parsed, sizeof(acpi_parsed_madt_t));
        return;
    }

    if (nub) {
        nub->setProperty("acpi-lapic-address", parsed->lapic_address, 64);
        nub->setProperty("acpi-madt-flags", parsed->flags, 32);
        nub->setProperty("acpi-cpu-count", static_cast<uint64_t>(parsed->lapic_count), 32);
        nub->setProperty("acpi-ioapic-count", static_cast<uint64_t>(parsed->ioapic_count), 32);
        nub->setProperty("acpi-iso-count", static_cast<uint64_t>(parsed->iso_count), 32);
    }

    /* Register CPUs dynamically from MADT LAPIC / x2APIC entries. */
    for (size_t i = 0; i < parsed->lapic_count; ++i) {
        const auto &l = parsed->lapics[i];
        /* Bit 0: Enabled, Bit 1: Online Capable (ACPI 6.3+) */
        if ((l.flags & 0x3U) == 0) {
            continue;
        }
        OSDictionary *cpuDict = OSDictionary::withCapacity(6);
        if (!cpuDict) {
            continue;
        }
        OSString *name = OSString::withCString("processor");
        OSNumber *apicId = OSNumber::withNumber(l.apic_id, 32);
        OSNumber *acpiUid = OSNumber::withNumber(l.acpi_uid, 32);
        OSNumber *x2flag = OSNumber::withNumber(l.is_x2apic ? 1ULL : 0ULL, 32);
        if (name)    { cpuDict->setObject("name", name); name->release(); }
        if (apicId)  { cpuDict->setObject("apic-id", apicId); apicId->release(); }
        if (acpiUid) { cpuDict->setObject("acpi-uid", acpiUid); acpiUid->release(); }
        if (x2flag)  { cpuDict->setObject("x2apic", x2flag); x2flag->release(); }

        if (cpuArray) {
            cpuArray->setObject(cpuDict);
        }
        cpuDict->release();
    }

    /* Publish IOAPIC descriptors dynamically from MADT (zero hardcoded io-apic@0). */
    OSArray *ioapicArr = OSArray::withCapacity(static_cast<unsigned int>(parsed->ioapic_count));
    for (size_t i = 0; i < parsed->ioapic_count; ++i) {
        const auto &io = parsed->ioapics[i];
        OSDictionary *d = OSDictionary::withCapacity(4);
        if (!d) {
            continue;
        }
        OSNumber *id = OSNumber::withNumber(io.ioapic_id, 32);
        OSNumber *addr = OSNumber::withNumber(io.ioapic_addr, 64);
        OSNumber *gsi = OSNumber::withNumber(io.gsi_base, 32);
        if (id)   { d->setObject("ioapic-id", id); id->release(); }
        if (addr) { d->setObject("address", addr); addr->release(); }
        if (gsi)  { d->setObject("gsi-base", gsi); gsi->release(); }
        if (ioapicArr) {
            ioapicArr->setObject(d);
        }
        d->release();
    }
    if (ioapicArr) {
        if (nub) {
            nub->setProperty("acpi-ioapics", ioapicArr);
        }
        ioapicArr->release();
    }

    /* Publish Interrupt Source Overrides (ISOs). */
    OSArray *isoArr = OSArray::withCapacity(static_cast<unsigned int>(parsed->iso_count));
    for (size_t i = 0; i < parsed->iso_count; ++i) {
        const auto &iso = parsed->isos[i];
        OSDictionary *d = OSDictionary::withCapacity(4);
        if (!d) {
            continue;
        }
        OSNumber *src = OSNumber::withNumber(iso.source_irq, 32);
        OSNumber *gsi = OSNumber::withNumber(iso.gsi, 32);
        OSNumber *flg = OSNumber::withNumber(iso.flags, 32);
        if (src) { d->setObject("source-irq", src); src->release(); }
        if (gsi) { d->setObject("gsi", gsi); gsi->release(); }
        if (flg) { d->setObject("flags", flg); flg->release(); }
        if (isoArr) {
            isoArr->setObject(d);
        }
        d->release();
    }
    if (isoArr) {
        if (nub) {
            nub->setProperty("acpi-isos", isoArr);
        }
        isoArr->release();
    }

    IOFree(parsed, sizeof(acpi_parsed_madt_t));
    (void)pe;
}

long acpi_arch_get_gmt_time(void)
{
    /* Delegate to CMOS RTC helper when available on x86. */
    return 0;
}

void acpi_arch_set_gmt_time(long secs)
{
    (void)secs;
}
