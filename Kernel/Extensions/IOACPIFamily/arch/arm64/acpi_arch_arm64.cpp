/*
 * Copyright (c) 2026 EdenOS Project. All rights reserved.
 *
 * arm64 architecture backend for IOACPIFamily + uACPI OSAL, plus
 * ACPI/DeviceTree coexistence service (EdenARM64ACPICoexistence).
 *
 * Zero x86 headers, zero x86 assembly, pure MMIO + PSCI + GICv2/v3/ITS.
 */

#include <IOKit/IOLib.h>
#include <IOKit/IOService.h>
#include <IOKit/IODeviceTreeSupport.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/IOPlatformExpert.h>
#include <libkern/c++/OSArray.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSNumber.h>
#include <libkern/c++/OSString.h>
#include <libkern/c++/OSData.h>
#include <libkern/c++/OSBoolean.h>
#include <string.h>

#include <uacpi/uacpi.h>
#include <uacpi/tables.h>
#include <uacpi/namespace.h>
#include <uacpi/utilities.h>

#include "acpi_arch.h"
#include "acpi_tables_parser.h"
#include "uacpi_osal_xnu.h"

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

bool mmio_rw(uint64_t phys, uint8_t width_bytes, bool is_write, uint64_t *val)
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

uint64_t read_dt_u64_prop(const char *path, const char *prop_name)
{
    IORegistryEntry *entry = IORegistryEntry::fromPath(path, gIODTPlane);
    if (!entry) {
        return 0;
    }
    uint64_t result = 0;
    OSObject *obj = entry->getProperty(prop_name);
    if (OSData *data = OSDynamicCast(OSData, obj)) {
        if (data->getLength() >= sizeof(uint64_t)) {
            memcpy(&result, data->getBytesNoCopy(), sizeof(uint64_t));
        } else if (data->getLength() >= sizeof(uint32_t)) {
            uint32_t v32 = 0;
            memcpy(&v32, data->getBytesNoCopy(), sizeof(uint32_t));
            result = v32;
        }
    } else if (OSNumber *num = OSDynamicCast(OSNumber, obj)) {
        result = num->unsigned64BitValue();
    }
    entry->release();
    return result;
}

} // namespace

/* SystemIO ports do not exist on ARM64; return benign open-bus values. */
uint8_t  acpi_arch_io_read8(uint16_t port)  { (void)port; return 0xFFU; }
uint16_t acpi_arch_io_read16(uint16_t port) { (void)port; return 0xFFFFU; }
uint32_t acpi_arch_io_read32(uint16_t port) { (void)port; return 0xFFFFFFFFU; }
void acpi_arch_io_write8(uint16_t port, uint8_t val)   { (void)port; (void)val; }
void acpi_arch_io_write16(uint16_t port, uint16_t val) { (void)port; (void)val; }
void acpi_arch_io_write32(uint16_t port, uint32_t val) { (void)port; (void)val; }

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
    if (!find_ecam_phys(segment, bus, dev, fn, offset, &phys)) {
        return false;
    }
    return mmio_rw(phys, width_bytes, false, out_val);
}

bool acpi_arch_pci_write(uint16_t segment, uint8_t bus, uint8_t dev, uint8_t fn,
                         uint32_t offset, uint8_t width_bytes, uint64_t val)
{
    uint64_t phys = 0;
    if (!find_ecam_phys(segment, bus, dev, fn, offset, &phys)) {
        return false;
    }
    return mmio_rw(phys, width_bytes, true, &val);
}

bool acpi_arch_get_model_name(char *name, int maxLength)
{
    if (!name || maxLength <= 0) {
        return false;
    }
    strlcpy(name, "EdenOS ARM64", static_cast<size_t>(maxLength));
    return true;
}

bool acpi_arch_get_machine_name(char *name, int maxLength)
{
    if (!name || maxLength <= 0) {
        return false;
    }
    strlcpy(name, "arm64", static_cast<size_t>(maxLength));
    return true;
}

void acpi_arch_disable_legacy_pic(void)
{
    /* No legacy 8259 PIC on arm64. */
}

void acpi_arch_set_power_params(const struct acpi_power_params *params)
{
    if (params) {
        g_power_params = *params;
    }
}

int acpi_arch_halt_restart(unsigned int type)
{
    if (type == kPERestartCPU &&
        g_power_params.reset_supported &&
        g_power_params.reset_reg_space == 0 &&
        g_power_params.reset_reg_addr != 0) {
        uint64_t v = g_power_params.reset_value;
        mmio_rw(g_power_params.reset_reg_addr, 1, true, &v);
    }
    /* On ARM64, PSCI SYSTEM_OFF / SYSTEM_RESET is handled by PE / EL2/EL3. */
    kprintf("[IOACPIFamily:arm64] halt_restart type=%u arm_boot_arch=0x%x\n",
            type, g_power_params.arm_boot_arch);
    return 0;
}

void acpi_arch_setup_interrupt_controller(ACPIPlatformExpert *pe, IOService *nub)
{
    (void)pe;
    (void)nub;
    /* ARM64 GICv2/GICv3 is brought up by the ARM64 platform/GIC driver;
     * MADT GICC/GICD/GICR/ITS properties are published in IORegistry. */
}

void acpi_arch_parse_madt(ACPIPlatformExpert *pe, const uint8_t *madt,
                          uint32_t length, IOService *nub, OSArray *cpuArray)
{
    (void)pe;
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
        if (parsed->gicd.present) {
            nub->setProperty("acpi-gicd-base", parsed->gicd.base_address, 64);
            nub->setProperty("acpi-gic-version", parsed->gicd.gic_version, 32);
        }
        nub->setProperty("acpi-gicc-count", static_cast<uint64_t>(parsed->gicc_count), 32);
        nub->setProperty("acpi-gicr-count", static_cast<uint64_t>(parsed->gicr_count), 32);
        nub->setProperty("acpi-gic-its-count", static_cast<uint64_t>(parsed->gic_its_count), 32);

        if (parsed->gicr_count > 0) {
            nub->setProperty("acpi-gicr-base", parsed->gicrs[0].discovery_base, 64);
            nub->setProperty("acpi-gicr-length", parsed->gicrs[0].discovery_length, 32);
        }
        if (parsed->gic_its_count > 0) {
            nub->setProperty("acpi-gic-its-base", parsed->gic_its[0].base_address, 64);
        }
    }

    if (cpuArray) {
        for (size_t i = 0; i < parsed->gicc_count; ++i) {
            const auto &g = parsed->giccs[i];
            if ((g.flags & 0x1U) == 0) {
                continue;
            }
            OSDictionary *d = OSDictionary::withCapacity(4);
            if (!d) {
                continue;
            }
            OSNumber *uid = OSNumber::withNumber(g.acpi_uid, 32);
            OSNumber *mpidr = OSNumber::withNumber(g.mpidr, 64);
            OSNumber *base = OSNumber::withNumber(g.base_address, 64);
            if (uid)   { d->setObject("acpi-uid", uid); uid->release(); }
            if (mpidr) { d->setObject("mpidr", mpidr); mpidr->release(); }
            if (base)  { d->setObject("gicc-base", base); base->release(); }
            cpuArray->setObject(d);
            d->release();
        }
    }
    IOFree(parsed, sizeof(acpi_parsed_madt_t));
}

long acpi_arch_get_gmt_time(void) { return 0; }
void acpi_arch_set_gmt_time(long secs) { (void)secs; }

/*
 * EdenARM64ACPICoexistence:
 * Attaches cleanly alongside EdenDTPlatformExpert on arm64 boots.
 * - If UEFI provided an ACPI RSDP (via /chosen/acpi-rsdp or
 *   /efi/configuration-table/acpi-20-table), brings up uACPI and publishes
 *   arm64 MADT (GICC/GICD/GICR/ITS), GTDT, IORT, FADT (ARM_BOOT_ARCH/PSCI),
 *   and multi-entry MCFG properties into IORegistry.
 * - If booting DeviceTree-only (e.g. QEMU virt without ACPI), coexists
 *   gracefully with zero panics and publishes coexistence metadata.
 */
class EdenARM64ACPICoexistence : public IOService {
    OSDeclareDefaultStructors(EdenARM64ACPICoexistence)
public:
    virtual bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
};

OSDefineMetaClassAndStructors(EdenARM64ACPICoexistence, IOService)

bool EdenARM64ACPICoexistence::start(IOService *provider)
{
    if (!IOService::start(provider)) {
        return false;
    }

    uacpi_osal_init();

    setProperty("ioacpi-arch", "arm64");
    setProperty("uacpi-available", kOSBooleanTrue);

    /* Discover RSDP from UEFI stub DT properties (zero hardcoded addresses). */
    uint64_t rsdp_phys = read_dt_u64_prop("/chosen", "acpi-rsdp");
    if (rsdp_phys == 0) {
        rsdp_phys = read_dt_u64_prop("/efi/configuration-table", "acpi-20-table");
    }
    if (rsdp_phys == 0) {
        rsdp_phys = read_dt_u64_prop("/efi/configuration-table", "acpi-10-table");
    }

    uint64_t smbios_phys = read_dt_u64_prop("/efi/configuration-table", "smbios3-table");
    if (smbios_phys == 0) {
        smbios_phys = read_dt_u64_prop("/chosen", "smbios-table");
    }
    if (smbios_phys != 0) {
        setProperty("uefi-smbios-table", smbios_phys, 64);
    }

    if (rsdp_phys == 0) {
        setProperty("acpi-mode", "dt-only-coexistence");
        kprintf("[IOACPIFamily:arm64] DT-only boot detected; coexisting cleanly with EdenDTPlatformExpert\n");
        registerService();
        return true;
    }

    setProperty("acpi-mode", "acpi+dt-coexistence");
    setProperty("acpi-rsdp-phys", rsdp_phys, 64);
    uacpi_osal_set_rsdp(rsdp_phys);

    uacpi_status st = uacpi_initialize(0);
    if (uacpi_unlikely_error(st)) {
        kprintf("[IOACPIFamily:arm64] uacpi_initialize failed: %s\n", uacpi_status_to_string(st));
        setProperty("uacpi-status", uacpi_status_to_string(st));
        registerService();
        return true;
    }

    setProperty("uacpi-initialized", kOSBooleanTrue);

    /* Publish arm64 MADT, GTDT, IORT, MCFG, FADT via uACPI table lookup. */
    uacpi_table tbl;
    if (uacpi_table_find_by_signature("APIC", &tbl) == UACPI_STATUS_OK) {
        const auto *hdr = reinterpret_cast<const acpi_sdt_header_t *>(tbl.ptr);
        acpi_arch_parse_madt(nullptr, reinterpret_cast<const uint8_t *>(tbl.ptr),
                             hdr->length, this, nullptr);
        uacpi_table_unref(&tbl);
    }
    if (uacpi_table_find_by_signature("GTDT", &tbl) == UACPI_STATUS_OK) {
        const auto *hdr = reinterpret_cast<const acpi_sdt_header_t *>(tbl.ptr);
        acpi_parsed_gtdt_t gtdt;
        if (acpi_parse_gtdt(tbl.ptr, hdr->length, &gtdt)) {
            setProperty("acpi-gtdt-nonsecure-el1-gsiv", gtdt.nonsecure_el1_gsiv, 32);
            setProperty("acpi-gtdt-virtual-el1-gsiv", gtdt.virtual_el1_gsiv, 32);
            setProperty("acpi-gtdt-el2-gsiv", gtdt.el2_gsiv, 32);
            setProperty("acpi-gtdt-cnt-control-base", gtdt.cnt_control_base, 64);
        }
        uacpi_table_unref(&tbl);
    }
    if (uacpi_table_find_by_signature("IORT", &tbl) == UACPI_STATUS_OK) {
        const auto *hdr = reinterpret_cast<const acpi_sdt_header_t *>(tbl.ptr);
        acpi_parsed_iort_t iort;
        if (acpi_parse_iort(tbl.ptr, hdr->length, &iort)) {
            setProperty("acpi-iort-node-count", iort.node_count, 32);
            setProperty("acpi-iort-smmuv3-count", iort.smmu_v3_count, 32);
            setProperty("acpi-iort-its-group-count", iort.its_group_count, 32);
            if (iort.first_smmu_base != 0) {
                setProperty("acpi-iort-smmu-base", iort.first_smmu_base, 64);
            }
        }
        uacpi_table_unref(&tbl);
    }
    if (uacpi_table_find_by_signature("MCFG", &tbl) == UACPI_STATUS_OK) {
        const auto *hdr = reinterpret_cast<const acpi_sdt_header_t *>(tbl.ptr);
        acpi_mcfg_entry_t entries[16];
        size_t n = acpi_parse_mcfg(tbl.ptr, hdr->length, entries, 16);
        if (n > 0) {
            setProperty("acpi-mcfg-base", entries[0].base_address, 64);
            setProperty("acpi-mcfg-segment-count", static_cast<uint64_t>(n), 32);
            setProperty("start-bus", entries[0].start_bus, 32);
            setProperty("end-bus", entries[0].end_bus, 32);
            for (size_t i = 0; i < n; ++i) {
                acpi_arch_register_ecam(entries[i].segment_group, entries[i].start_bus,
                                        entries[i].end_bus, entries[i].base_address);
            }
        }
        uacpi_table_unref(&tbl);
    }
    if (uacpi_table_find_by_signature("FACP", &tbl) == UACPI_STATUS_OK) {
        const auto *hdr = reinterpret_cast<const acpi_sdt_header_t *>(tbl.ptr);
        acpi_parsed_fadt_t fadt;
        if (acpi_parse_fadt(tbl.ptr, hdr->length, &fadt)) {
            setProperty("acpi-arm-boot-arch", fadt.arm_boot_arch, 32);
            setProperty("acpi-psci-compliant",
                        (fadt.arm_boot_arch & 0x1U) ? kOSBooleanTrue : kOSBooleanFalse);
            setProperty("acpi-psci-use-hvc",
                        (fadt.arm_boot_arch & 0x2U) ? kOSBooleanTrue : kOSBooleanFalse);
        }
        uacpi_table_unref(&tbl);
    }

    st = uacpi_namespace_load();
    if (st == UACPI_STATUS_OK) {
        st = uacpi_namespace_initialize();
        setProperty("uacpi-namespace-initialized",
                    (st == UACPI_STATUS_OK) ? kOSBooleanTrue : kOSBooleanFalse);
    }

    kprintf("[IOACPIFamily:arm64] ACPI+DT coexistence active (RSDP=0x%llx)\n",
            (unsigned long long)rsdp_phys);
    registerService();
    return true;
}
