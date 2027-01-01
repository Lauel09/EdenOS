/*
 * Copyright (C) 2026 Zoe Knox. All rights reserved.
 * Portions Copyright (c) 2026 EdenOS Project. All rights reserved.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 */

#include "ACPIPlatformExpert.h"
#include "acpi_tables_parser.h"
#include "acpi_arch.h"
#include <IOKit/IODeviceTreeSupport.h>
#include <pexpert/pexpert.h>
#include <string.h>
#if defined(__i386__) || defined(__x86_64__)
#include <i386/mp.h>            /* MAX_CPUS */
#include "arch/i386/ACPICPUSelect.h"

/* The initial APIC id of the processor this runs on (Intel SDM, CPUID). */
static uint32_t acpi_boot_apic_id(void)
{
    uint32_t a, b, c, d;

    __asm__ volatile ("cpuid" : "=a" (a), "=b" (b), "=c" (c), "=d" (d)
                      : "a" (0), "c" (0));
    if (a >= 0xB) {
        __asm__ volatile ("cpuid" : "=a" (a), "=b" (b), "=c" (c), "=d" (d)
                          : "a" (0xB), "c" (0));
        if (b != 0) {
            return d;           /* x2APIC id */
        }
    }
    __asm__ volatile ("cpuid" : "=a" (a), "=b" (b), "=c" (c), "=d" (d)
                      : "a" (1), "c" (0));
    return b >> 24;
}
#endif

typedef struct {
    uint8_t  maxBusNum;
    uint8_t  majorVersion;
    uint8_t  minorVersion;
    uint8_t  BIOSPresent;

    union {
        struct {
            uint8_t configMethod1;
            uint8_t configMethod2;
            uint8_t specialCycle1;
            uint8_t specialCycle2;
        } s;
    } u_bus;

} PCI_bus_info_t;

void
ACPIPlatformExpert::PE_Log(const char * fmt, ...)
{
    char    buffer[1024];
    va_list args;

    va_start(args, fmt);
    vsnprintf(buffer, sizeof(buffer) - 1, fmt, args);
    va_end(args);
    kprintf("[ACPI PE] %s\n", buffer);
}

void
ACPIPlatformExpert::parseAPIC(void * table, UInt32 length, IOService * nub)
{
    acpi_parsed_madt_t *parsed = static_cast<acpi_parsed_madt_t *>(
        IOMalloc(sizeof(acpi_parsed_madt_t)));
    if (!parsed) {
        PE_Log("parseAPIC: OOM for acpi_parsed_madt_t");
        return;
    }
    if (!acpi_parse_madt(table, length, parsed)) {
        IOFree(parsed, sizeof(acpi_parsed_madt_t));
        PE_Log("parseAPIC: invalid MADT (len=%u)", (unsigned)length);
        return;
    }

    PE_Log("parseAPIC: lapic=0x%llx flags=0x%x lapics=%zu ioapics=%zu isos=%zu gicc=%zu gicd=%d gicr=%zu its=%zu",
           (unsigned long long)parsed->lapic_address, parsed->flags,
           parsed->lapic_count, parsed->ioapic_count, parsed->iso_count,
           parsed->gicc_count, parsed->gicd.present ? 1 : 0,
           parsed->gicr_count, parsed->gic_its_count);

    setProperty("acpi-lapic-address", parsed->lapic_address, 64);
    setProperty("acpi-madt-flags", parsed->flags, 32);
    setProperty("acpi-cpu-count", static_cast<uint64_t>(parsed->lapic_count + parsed->gicc_count), 32);
    setProperty("acpi-ioapic-count", static_cast<uint64_t>(parsed->ioapic_count), 32);
    setProperty("acpi-iso-count", static_cast<uint64_t>(parsed->iso_count), 32);

    if (parsed->gicd.present) {
        setProperty("acpi-gicd-base", parsed->gicd.base_address, 64);
        setProperty("acpi-gic-version", parsed->gicd.gic_version, 32);
    }
    if (parsed->gicc_count > 0) {
        setProperty("acpi-gicc-count", static_cast<uint64_t>(parsed->gicc_count), 32);
    }
    if (parsed->gicr_count > 0) {
        setProperty("acpi-gicr-count", static_cast<uint64_t>(parsed->gicr_count), 32);
        setProperty("acpi-gicr-base", parsed->gicrs[0].discovery_base, 64);
    }
    if (parsed->gic_its_count > 0) {
        setProperty("acpi-gic-its-count", static_cast<uint64_t>(parsed->gic_its_count), 32);
        setProperty("acpi-gic-its-base", parsed->gic_its[0].base_address, 64);
    }

    OSArray * intrOverrides = OSArray::withCapacity(20);
    if (!cpuArray) {
        cpuArray = OSArray::withCapacity(32);
    }

    char buf[64];
    uint32_t bootApicId = 0;

#if defined(__i386__) || defined(__x86_64__)
    /* Only the boot processor is running here. */
    bootApicId = acpi_boot_apic_id();

    acpi_cpu_t cpus[MAX_CPUS];
    size_t leftOut = 0;
    size_t cpuCount = acpi_cpu_select(parsed->lapics, parsed->lapic_count,
                                      bootApicId, cpus, MAX_CPUS, &leftOut);
    if (leftOut) {
        PE_Log("parseAPIC: %zu enabled processors cannot be used", leftOut);
    }

    for (size_t i = 0; i < cpuCount; ++i) {
        OSDictionary * dict = OSDictionary::withCapacity(8);
        if (!dict) continue;
        OSString *dt = OSString::withCString("processor");
        OSString *cp = OSString::withCString("processor");
        OSNumber *aid = OSNumber::withNumber(cpus[i].apic_id, 32);
        OSNumber *pid = OSNumber::withNumber(cpus[i].acpi_uid, 32);
        OSNumber *cnum = OSNumber::withNumber(i, 32);
        snprintf(buf, sizeof(buf), "cpu@%zu", i);
        OSString *nm = OSString::withCString(buf);
        OSNumber *loc = OSNumber::withNumber(parsed->lapic_address, 64);

        if (dt)   { dict->setObject("device_type", dt); dt->release(); }
        if (cp)   { dict->setObject("compatible", cp); cp->release(); }
        if (aid)  { dict->setObject("apic-id", aid); aid->release(); }
        if (pid)  { dict->setObject("processor-id", pid); pid->release(); }
        if (cnum) { dict->setObject("cpu-number", cnum); cnum->release(); }
        if (nm)   { dict->setObject("name", nm); nm->release(); }
        if (loc)  { dict->setObject("location", loc); loc->release(); }

        IOService * aNub = createNub(dict);
        if (aNub) {
            if (cpuArray) cpuArray->setObject(aNub);
            aNub->attach(nub);
            aNub->registerService();
            aNub->release();
        }
        dict->release();
    }
#endif

    /* Dynamically register every IOAPIC discovered in MADT (no hardcoded io-apic@0). */
    for (size_t i = 0; i < parsed->ioapic_count; ++i) {
        const auto &apic = parsed->ioapics[i];
        OSDictionary * dict = OSDictionary::withCapacity(8);
        if (!dict) continue;

        snprintf(buf, sizeof(buf), "io-apic@%u", (unsigned)apic.ioapic_id);
        if (i == 0) {
            if (_interruptControllerName) {
                _interruptControllerName->release();
            }
            _interruptControllerName = OSSymbol::withCString(buf);
        }

        OSString *dt = OSString::withCString("io-apic");
        OSNumber *dest = OSNumber::withNumber(bootApicId, 32);
        OSNumber *baseVec = OSNumber::withNumber(apic.gsi_base + 0x40, 32);
        OSNumber *paddr = OSNumber::withNumber(apic.ioapic_addr, 32);
        const OSSymbol *icSym = OSSymbol::withCString(buf);
        OSString *nm = OSString::withCString(buf);
        OSString *cp = OSString::withCString("io-apic");

        if (dt)      { dict->setObject("device_type", dt); dt->release(); }
        if (dest)    { dict->setObject("Destination APIC ID", dest); dest->release(); }
        if (baseVec) { dict->setObject("Base Vector Number", baseVec); baseVec->release(); }
        if (paddr)   { dict->setObject("Physical Address", paddr); paddr->release(); }
        if (icSym)   { dict->setObject("InterruptControllerName", icSym); icSym->release(); }
        if (nm)      { dict->setObject("name", nm); nm->release(); }
        if (cp)      { dict->setObject("compatible", cp); cp->release(); }

        IOService * aNub = createNub(dict);
        if (aNub) {
            setupAPIC(aNub);
            aNub->attach(nub);
            aNub->registerService();
            aNub->release();
        }
        dict->release();
    }

    for (size_t i = 0; i < parsed->iso_count; ++i) {
        const auto &iso = parsed->isos[i];
        OSDictionary * dict = OSDictionary::withCapacity(4);
        if (!dict) continue;
        OSNumber *b = OSNumber::withNumber(iso.bus, 32);
        OSNumber *s = OSNumber::withNumber(iso.source_irq, 32);
        OSNumber *g = OSNumber::withNumber(iso.gsi, 32);
        OSNumber *f = OSNumber::withNumber(iso.flags, 32);
        if (b) { dict->setObject("bus", b); b->release(); }
        if (s) { dict->setObject("source", s); s->release(); }
        if (g) { dict->setObject("gsi", g); g->release(); }
        if (f) { dict->setObject("flags", f); f->release(); }
        if (intrOverrides) intrOverrides->setObject(dict);
        dict->release();
    }

    if (intrOverrides) {
        this->setProperty("interrupt-overrides", intrOverrides);
        intrOverrides->release();
    }
    IOFree(parsed, sizeof(acpi_parsed_madt_t));
}

void
ACPIPlatformExpert::parseFADT(void * table, UInt32 length, IOService * nub)
{
    acpi_parsed_fadt_t fadt;
    if (!acpi_parse_fadt(table, length, &fadt)) {
        PE_Log("parseFADT: invalid FADT (len=%u)", (unsigned)length);
        return;
    }

    PE_Log("parseFADT: rev=%u pm1a_cnt=0x%x pm1b_cnt=0x%x reset_sup=%d reset=0x%llx(sp=%u,val=0x%x) arm_boot=0x%x dsdt=0x%llx",
           (unsigned)fadt.revision, fadt.pm1a_cnt_blk, fadt.pm1b_cnt_blk,
           fadt.reset_reg_supported ? 1 : 0,
           (unsigned long long)fadt.reset_reg.address,
           (unsigned)fadt.reset_reg.address_space_id,
           (unsigned)fadt.reset_value, (unsigned)fadt.arm_boot_arch,
           (unsigned long long)fadt.dsdt_phys);

    if (nub) {
        nub->setProperty("acpi-pm1a-cnt-blk", fadt.pm1a_cnt_blk, 32);
        nub->setProperty("acpi-pm1b-cnt-blk", fadt.pm1b_cnt_blk, 32);
        nub->setProperty("acpi-sci-int", fadt.sci_int, 32);
        nub->setProperty("acpi-reset-supported",
                         fadt.reset_reg_supported ? kOSBooleanTrue : kOSBooleanFalse);
        if (fadt.reset_reg_supported) {
            nub->setProperty("acpi-reset-reg", fadt.reset_reg.address, 64);
            nub->setProperty("acpi-reset-space", fadt.reset_reg.address_space_id, 32);
            nub->setProperty("acpi-reset-value", fadt.reset_value, 32);
        }
        nub->setProperty("acpi-arm-boot-arch", fadt.arm_boot_arch, 32);
        nub->setProperty("acpi-psci-compliant",
                         (fadt.arm_boot_arch & 0x1U) ? kOSBooleanTrue : kOSBooleanFalse);
        nub->setProperty("acpi-psci-use-hvc",
                         (fadt.arm_boot_arch & 0x2U) ? kOSBooleanTrue : kOSBooleanFalse);
    }

    struct acpi_power_params pp;
    memset(&pp, 0, sizeof(pp));
    pp.pm1a_cnt_blk = fadt.pm1a_cnt_blk;
    pp.pm1b_cnt_blk = fadt.pm1b_cnt_blk;
    pp.reset_reg_addr = fadt.reset_reg.address;
    pp.reset_reg_space = fadt.reset_reg.address_space_id;
    pp.reset_value = fadt.reset_value;
    pp.reset_supported = fadt.reset_reg_supported;
    pp.arm_boot_arch = fadt.arm_boot_arch;
    acpi_arch_set_power_params(&pp);
}

void
ACPIPlatformExpert::parseMCFG(void * table, UInt32 length, IOService * nub)
{
    acpi_mcfg_entry_t entries[16];
    size_t count = acpi_parse_mcfg(table, length, entries, 16);
    PE_Log("parseMCFG(%p, len=%u) entries=%zu", table, (unsigned)length, count);
    if (count == 0) {
        return;
    }

    OSArray *segArray = OSArray::withCapacity(static_cast<unsigned int>(count));
    for (size_t i = 0; i < count; ++i) {
        const auto &e = entries[i];
        acpi_arch_register_ecam(e.segment_group, e.start_bus, e.end_bus, e.base_address);
        PE_Log("  MCFG[%zu]: seg=%u base=0x%llx bus=%u..%u",
               i, (unsigned)e.segment_group, (unsigned long long)e.base_address,
               (unsigned)e.start_bus, (unsigned)e.end_bus);

        if (segArray) {
            OSDictionary *sd = OSDictionary::withCapacity(4);
            if (sd) {
                OSNumber *base = OSNumber::withNumber(e.base_address, 64);
                OSNumber *seg  = OSNumber::withNumber(e.segment_group, 32);
                OSNumber *sb   = OSNumber::withNumber(e.start_bus, 32);
                OSNumber *eb   = OSNumber::withNumber(e.end_bus, 32);
                if (base) { sd->setObject("base-address", base); base->release(); }
                if (seg)  { sd->setObject("segment-group", seg); seg->release(); }
                if (sb)   { sd->setObject("start-bus", sb); sb->release(); }
                if (eb)   { sd->setObject("end-bus", eb); eb->release(); }
                segArray->setObject(sd);
                sd->release();
            }
        }
    }

    /* Publish full multi-entry MCFG properties on the platform expert. */
    if (nub) {
        nub->setProperty("acpi-mcfg-base", entries[0].base_address, 64);
        nub->setProperty("acpi-mcfg-start-bus", entries[0].start_bus, 32);
        nub->setProperty("acpi-mcfg-end-bus", entries[0].end_bus, 32);
        nub->setProperty("start-bus", entries[0].start_bus, 32);
        nub->setProperty("end-bus", entries[0].end_bus, 32);
        nub->setProperty("acpi-mcfg-segment-count", static_cast<uint64_t>(count), 32);
        if (segArray) {
            nub->setProperty("acpi-mcfg-segments", segArray);
        }
    }

    /* Create PCI root nub with both legacy pci-bus-info and full ECAM MCFG properties. */
    PCI_bus_info_t businfo = {0};
    businfo.maxBusNum = entries[0].end_bus;
    businfo.majorVersion = 3;
    businfo.u_bus.s.configMethod1 = true;
    businfo.u_bus.s.configMethod2 = true;

    OSDictionary * dict = OSDictionary::withCapacity(12);
    if (dict) {
        OSString *cp = OSString::withCString("pci");
        OSString *nm = OSString::withCString("pci");
        OSString *dt = OSString::withCString("pci");
        OSData *pbi = OSData::withBytes(&businfo, sizeof(businfo));
        OSData *mcfgBaseData = OSData::withBytes(&entries[0].base_address, sizeof(uint64_t));
        uint32_t sb32 = entries[0].start_bus;
        uint32_t eb32 = entries[0].end_bus;
        OSData *sbData = OSData::withBytes(&sb32, sizeof(sb32));
        OSData *ebData = OSData::withBytes(&eb32, sizeof(eb32));
        OSNumber *sbNum = OSNumber::withNumber(sb32, 32);
        OSNumber *ebNum = OSNumber::withNumber(eb32, 32);

        if (cp)           { dict->setObject("compatible", cp); cp->release(); }
        if (nm)           { dict->setObject("name", nm); nm->release(); }
        if (dt)           { dict->setObject("device_type", dt); dt->release(); }
        if (pbi)          { dict->setObject("pci-bus-info", pbi); pbi->release(); }
        if (mcfgBaseData) { dict->setObject("acpi-mcfg-base", mcfgBaseData); mcfgBaseData->release(); }
        if (sbData)       { dict->setObject("acpi-mcfg-start-bus", sbData); sbData->release(); }
        if (ebData)       { dict->setObject("acpi-mcfg-end-bus", ebData); ebData->release(); }
        if (sbNum)        { dict->setObject("start-bus", sbNum); sbNum->release(); }
        if (ebNum)        { dict->setObject("end-bus", ebNum); ebNum->release(); }
        if (segArray)     { dict->setObject("acpi-mcfg-segments", segArray); }

        IOService *aNub = createNub(dict);
        if (aNub) {
            aNub->setName("pci");
            aNub->attach(nub);
            aNub->registerService();
            aNub->release();
        }
        dict->release();
    }

    if (segArray) {
        segArray->release();
    }
}

void
ACPIPlatformExpert::parseGTDT(void * table, UInt32 length, IOService * nub)
{
    acpi_parsed_gtdt_t gtdt;
    if (!acpi_parse_gtdt(table, length, &gtdt) || !nub) {
        return;
    }
    nub->setProperty("acpi-gtdt-cnt-control-base", gtdt.cnt_control_base, 64);
    nub->setProperty("acpi-gtdt-nonsecure-el1-gsiv", gtdt.nonsecure_el1_gsiv, 32);
    nub->setProperty("acpi-gtdt-virtual-el1-gsiv", gtdt.virtual_el1_gsiv, 32);
    nub->setProperty("acpi-gtdt-el2-gsiv", gtdt.el2_gsiv, 32);
}

void
ACPIPlatformExpert::parseDMAR(void * table, UInt32 length, IOService * nub)
{
    acpi_parsed_dmar_t dmar;
    if (!acpi_parse_dmar(table, length, &dmar) || !nub) {
        return;
    }
    nub->setProperty("acpi-dmar-haw", dmar.host_address_width, 32);
    nub->setProperty("acpi-dmar-drhd-count", dmar.drhd_count, 32);
    nub->setProperty("acpi-dmar-rmrr-count", dmar.rmrr_count, 32);
    if (dmar.first_drhd_base != 0) {
        nub->setProperty("acpi-dmar-drhd-base", dmar.first_drhd_base, 64);
    }
}

void
ACPIPlatformExpert::parseIVRS(void * table, UInt32 length, IOService * nub)
{
    acpi_parsed_ivrs_t ivrs;
    if (!acpi_parse_ivrs(table, length, &ivrs) || !nub) {
        return;
    }
    nub->setProperty("acpi-ivrs-ivhd-count", ivrs.ivhd_count, 32);
    nub->setProperty("acpi-ivrs-ivmd-count", ivrs.ivmd_count, 32);
    if (ivrs.first_ivhd_base != 0) {
        nub->setProperty("acpi-ivrs-ivhd-base", ivrs.first_ivhd_base, 64);
    }
}

void
ACPIPlatformExpert::parseIORT(void * table, UInt32 length, IOService * nub)
{
    acpi_parsed_iort_t iort;
    if (!acpi_parse_iort(table, length, &iort) || !nub) {
        return;
    }
    nub->setProperty("acpi-iort-node-count", iort.node_count, 32);
    nub->setProperty("acpi-iort-smmuv3-count", iort.smmu_v3_count, 32);
    nub->setProperty("acpi-iort-its-group-count", iort.its_group_count, 32);
    if (iort.first_smmu_base != 0) {
        nub->setProperty("acpi-iort-smmu-base", iort.first_smmu_base, 64);
    }
}

const char * ACPIPlatformExpert::deleteList( void )
{
    return "(\"cpus\",\"PCI0\",\"PCI1\")";
}

const char * ACPIPlatformExpert::excludeList( void )
{
    return "(\"PCI0\",\"PCI1\",\"ACPI\")";
}
