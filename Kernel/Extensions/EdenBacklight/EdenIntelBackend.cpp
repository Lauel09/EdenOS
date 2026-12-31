/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * EdenIntelBackend.cpp - read-only Intel PWM probe and guarded duty writes.
 *
 * Register layout, VBT parsing, PCH detection and backlight formulas are
 * ported from OpenBSD src sys/dev/pci/drm:
 *   display/intel_backlight.c, display/intel_backlight_regs.h,
 *   display/intel_bios.c, display/intel_vbt_defs.h,
 *   display/intel_opregion.c, display/intel_pch.c, display/intel_pch.h and
 *   include/drm/intel/pciids.h, commit
 *   856edbca5f7bed896a9209757efa0ad078091b80 (MIT, Copyright (c) 2021
 *   Intel Corporation).
 * The probe performs reads only.  setLevel revalidates the enabled controller
 * and firmware period, writes only duty (plus the LBPC config byte in
 * combination mode), reads back, and restores the old values on mismatch.
 */

#include <IOKit/IOLib.h>
#include <IOKit/IOService.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <libkern/c++/OSContainers.h>

#include "EdenIntelBackend.h"

static bool ebReadPhysical(UInt64 address, size_t length, void *out)
{
    if (address == 0 || length == 0 || !out)
        return false;
    const UInt64 pageMask = (UInt64)PAGE_SIZE - 1ULL;
    const UInt64 aligned = address & ~pageMask;
    const UInt64 offset = address - aligned;
    const UInt64 mapLength = (offset + length + pageMask) & ~pageMask;

    IOMemoryDescriptor *desc = IOMemoryDescriptor::withPhysicalAddress(
        (IOPhysicalAddress)aligned, (IOByteCount)mapLength, kIODirectionIn);
    if (!desc)
        return false;
    IOMemoryMap *map = desc->map();
    if (!map) {
        desc->release();
        return false;
    }
    memcpy(out, (const UInt8 *)map->getVirtualAddress() + offset, length);
    map->release();
    desc->release();
    return true;
}

EdenIntelBackend::EdenIntelBackend()
    : fProvider(nullptr), fMap(nullptr), fMmio(nullptr),
      fPlatform(EB_PLAT_UNKNOWN), fPch(EB_PCH_NONE), fReason(EB_REASON_NONE),
      fStarted(false)
{
    memset(&fVbt, 0, sizeof(fVbt));
    memset(&fRegs, 0, sizeof(fRegs));
    memset(&fInfo, 0, sizeof(fInfo));
}

EdenIntelBackend::~EdenIntelBackend()
{
    stop();
}

UInt32 EdenIntelBackend::readRegAt(volatile UInt8 *mmio, UInt32 offset) const
{
    return OSReadLittleInt32(mmio, offset);
}

void EdenIntelBackend::writeRegAt(volatile UInt8 *mmio, UInt32 offset,
                                  UInt32 value)
{
    OSWriteLittleInt32(mmio, offset, value);
    OSSynchronizeIO();
}

UInt32 EdenIntelBackend::readReg(UInt32 offset) const
{
    return readRegAt(fMmio, offset);
}

void EdenIntelBackend::writeReg(UInt32 offset, UInt32 value)
{
    writeRegAt(fMmio, offset, value);
}

eb_intel_pch_t EdenIntelBackend::detectPch(IOPCIDevice *pci)
{
    bool isaPresent = false;
    bool guest = false;
    UInt16 isaDevice = 0, isaSubVendor = 0, isaSubDevice = 0;
    OSDictionary *matching = IOService::serviceMatching("IOPCIDevice");
    OSIterator *iter = matching ? IOService::getMatchingServices(matching) : nullptr;

    if (matching)
        matching->release();
    if (iter) {
        OSObject *obj;
        while ((obj = iter->getNextObject())) {
            IOPCIDevice *dev = OSDynamicCast(IOPCIDevice, obj);
            if (!dev)
                continue;
            UInt16 vendor = dev->configRead16(kIOPCIConfigVendorID);
            UInt32 classRev = dev->configRead32(kIOPCIConfigRevisionID);
            UInt8 base = (UInt8)((classRev >> 24) & 0xFFU);
            UInt8 sub = (UInt8)((classRev >> 16) & 0xFFU);
            if (vendor == 0x1AF4 || vendor == 0x1234 || vendor == 0x5853)
                guest = true;
            if (!isaPresent && vendor == EB_PCI_VENDOR_INTEL && base == 0x06 &&
                sub == 0x01) {
                isaPresent = true;
                isaDevice = dev->configRead16(kIOPCIConfigDeviceID);
                isaSubVendor =
                    dev->configRead16(kIOPCIConfigSubSystemVendorID);
                isaSubDevice = dev->configRead16(kIOPCIConfigSubSystemID);
            }
        }
        iter->release();
    }
    (void)pci;
    eb_intel_platform_desc_t d = eb_intel_platform_desc(fPlatform);
    return eb_intel_pch_detect(&d, isaPresent, isaDevice, isaSubVendor,
                               isaSubDevice, guest);
}

bool EdenIntelBackend::readVbt(IOPCIDevice *pci)
{
    const size_t regionSize = 0x2000;
    UInt32 asls = pci->configRead32(EB_PCI_CONFIG_ASLS);
    UInt8 *region;
    bool found = false;

    memset(&fVbt, 0, sizeof(fVbt));
    if (asls == 0)
        return false;
    region = (UInt8 *)IOMalloc(regionSize);
    if (!region)
        return false;
    if (ebReadPhysical((UInt64)asls, regionSize, region) &&
        memcmp(region, "IntelGraphicsMem", 16) == 0) {
        UInt8 major = region[23];
        UInt8 minor = region[22];
        UInt32 mboxes = eb_read_le32(region + 88);

        if (major >= 2 && (mboxes & (1U << 2))) {
            UInt64 rvda = (UInt64)eb_read_le32(region + 0x3BA) |
                          ((UInt64)eb_read_le32(region + 0x3BE) << 32);
            UInt32 rvds = eb_read_le32(region + 0x3C2);
            if (rvda != 0 && rvds >= 48 && rvds <= 0x100000U) {
                UInt64 address = rvda;
                UInt8 *vbuf;
                if (major > 2 || (major == 2 && minor >= 1))
                    address += (UInt64)asls;
                vbuf = (UInt8 *)IOMalloc(rvds);
                if (vbuf) {
                    if (ebReadPhysical(address, rvds, vbuf)) {
                        eb_vbt_info_t parsed = eb_vbt_parse(vbuf, rvds);
                        if (parsed.valid) {
                            fVbt = parsed;
                            found = true;
                        }
                    }
                    IOFree(vbuf, rvds);
                }
            }
        }
        if (!found) {
            size_t vbtSize = (mboxes & (1U << 4)) ? 0x1C00 : 0x2000;
            if (vbtSize > 0x400)
                vbtSize -= 0x400;
            eb_vbt_info_t parsed = eb_vbt_parse(region + 0x400, vbtSize);
            if (parsed.valid) {
                fVbt = parsed;
                found = true;
            }
        }
    }
    IOFree(region, regionSize);
    return found;
}

UInt32 EdenIntelBackend::requiredBarLength(eb_intel_family_t family) const
{
    if (family == EB_INTEL_FAMILY_VLV)
        return EB_VLV_REG_BLC_PWM_CTL_B + 4U;
    return EB_REG_BXT_BLC_PWM_DUTY1 + 4U;
}

void EdenIntelBackend::readFamilyRegs(volatile UInt8 *mmio, IOPCIDevice *pci,
                                      eb_intel_family_t family,
                                      eb_intel_pch_t pch,
                                      const eb_vbt_info_t *vbt,
                                      eb_intel_regs_t *regs)
{
    memset(regs, 0, sizeof(*regs));
    switch (family) {
    case EB_INTEL_FAMILY_I9XX:
    case EB_INTEL_FAMILY_I965:
        regs->pwm_ctl = readRegAt(mmio, EB_REG_BLC_PWM_CTL);
        if (family == EB_INTEL_FAMILY_I965)
            regs->pwm_ctl2 = readRegAt(mmio, EB_REG_BLC_PWM_CTL2);
        regs->lbpc = pci->configRead8(EB_PCI_CONFIG_LBPC);
        break;
    case EB_INTEL_FAMILY_VLV:
        regs->vlv_ctl2[0] = readRegAt(mmio, EB_VLV_REG_BLC_PWM_CTL2_A);
        regs->vlv_ctl[0] = readRegAt(mmio, EB_VLV_REG_BLC_PWM_CTL_A);
        regs->vlv_ctl2[1] = readRegAt(mmio, EB_VLV_REG_BLC_PWM_CTL2_B);
        regs->vlv_ctl[1] = readRegAt(mmio, EB_VLV_REG_BLC_PWM_CTL_B);
        break;
    case EB_INTEL_FAMILY_PCH:
        regs->pch_ctl1 = readRegAt(mmio, EB_REG_BLC_PWM_PCH_CTL1);
        regs->pch_ctl2 = readRegAt(mmio, EB_REG_BLC_PWM_PCH_CTL2);
        regs->cpu_ctl2 = readRegAt(mmio, EB_REG_BLC_PWM_CPU_CTL2);
        regs->cpu_ctl = readRegAt(mmio, EB_REG_BLC_PWM_CPU_CTL);
        break;
    case EB_INTEL_FAMILY_LPT:
    case EB_INTEL_FAMILY_SPT:
        regs->pch_ctl1 = readRegAt(mmio, EB_REG_BLC_PWM_PCH_CTL1);
        regs->pch_ctl2 = readRegAt(mmio, EB_REG_BLC_PWM_PCH_CTL2);
        regs->cpu_ctl2 = readRegAt(mmio, EB_REG_BLC_PWM_CPU_CTL2);
        if (family == EB_INTEL_FAMILY_LPT)
            regs->south_chicken2 = readRegAt(mmio, EB_REG_SOUTH_CHICKEN2);
        else
            regs->south_chicken1 = readRegAt(mmio, EB_REG_SOUTH_CHICKEN1);
        break;
    case EB_INTEL_FAMILY_BXT: {
        UInt32 controller = vbt->controller;
        UInt32 base;
        if (controller > 1)
            return;
        base = controller * 0x100U;
        if (controller == 1)
            regs->util_pin = readRegAt(mmio, EB_REG_UTIL_PIN_CTL);
        regs->bxt_ctl[controller] =
            readRegAt(mmio, EB_REG_BXT_BLC_PWM_CTL0 + base);
        regs->bxt_freq[controller] =
            readRegAt(mmio, EB_REG_BXT_BLC_PWM_FREQ0 + base);
        regs->bxt_duty[controller] =
            readRegAt(mmio, EB_REG_BXT_BLC_PWM_DUTY0 + base);
        break;
    }
    case EB_INTEL_FAMILY_CNP: {
        UInt32 controller;
        UInt32 base;
        regs->south_chicken1 = readRegAt(mmio, EB_REG_SOUTH_CHICKEN1);
        controller = eb_intel_cnp_controller_for(pch, vbt->controller,
                                                 regs->south_chicken1);
        base = controller * 0x100U;
        regs->bxt_ctl[controller] =
            readRegAt(mmio, EB_REG_BXT_BLC_PWM_CTL0 + base);
        regs->bxt_freq[controller] =
            readRegAt(mmio, EB_REG_BXT_BLC_PWM_FREQ0 + base);
        regs->bxt_duty[controller] =
            readRegAt(mmio, EB_REG_BXT_BLC_PWM_DUTY0 + base);
        break;
    }
    case EB_INTEL_FAMILY_NONE:
    default:
        break;
    }
}

bool EdenIntelBackend::inspect(IOPCIDevice *pci, IOMemoryMap **outMap)
{
    eb_platform_t platform;
    eb_intel_platform_desc_t desc;
    eb_intel_family_t family;
    bool shouldRead;
    IOMemoryMap *map = nullptr;

    if (outMap)
        *outMap = nullptr;
    memset(&fVbt, 0, sizeof(fVbt));
    memset(&fRegs, 0, sizeof(fRegs));
    memset(&fInfo, 0, sizeof(fInfo));
    fPlatform = EB_PLAT_UNKNOWN;
    fPch = EB_PCH_NONE;
    fReason = EB_REASON_PWM_UNKNOWN_DEVICE;
    if (!pci)
        return false;

    UInt16 vendor = pci->configRead16(kIOPCIConfigVendorID);
    UInt16 device = pci->configRead16(kIOPCIConfigDeviceID);
    UInt32 classRev = pci->configRead32(kIOPCIConfigRevisionID);
    UInt8 baseClass = (UInt8)((classRev >> 24) & 0xFFU);
    if (vendor != EB_PCI_VENDOR_INTEL || baseClass != 0x03) {
        fInfo.reason = fReason;
        return false;
    }

    platform = eb_intel_platform_for_device(device);
    if (platform == EB_PLAT_UNKNOWN) {
        /* Unknown upstream ID: no PCH scan, no OpRegion, no BAR access. */
        fInfo.reason = fReason;
        return false;
    }
    fPlatform = platform;
    desc = eb_intel_platform_desc(platform);
    if (!desc.has_display) {
        fInfo.reason = fReason;
        return false;
    }

    fPch = detectPch(pci);
    readVbt(pci);

    family = eb_intel_family_for(&desc, fPch);
    shouldRead = (family != EB_INTEL_FAMILY_NONE) && eb_vbt_is_pwm(&fVbt);
    if (family == EB_INTEL_FAMILY_BXT && fVbt.controller > 1)
        shouldRead = false;
    if (shouldRead) {
        map = pci->mapDeviceMemoryWithRegister(kIOPCIConfigBaseAddress0, 0);
        if (!map || map->getLength() < requiredBarLength(family)) {
            if (map)
                map->release();
            fReason = EB_REASON_PWM_NO_MMIO;
            fInfo.reason = fReason;
            return false;
        }
        volatile UInt8 *mmio = (volatile UInt8 *)map->getVirtualAddress();
        if (!mmio) {
            map->release();
            fReason = EB_REASON_PWM_NO_MMIO;
            fInfo.reason = fReason;
            return false;
        }
        readFamilyRegs(mmio, pci, family, fPch, &fVbt, &fRegs);
        if (outMap)
            *outMap = map;
        else
            map->release();
    }

    fInfo = eb_intel_probe(fPlatform, fPch, &fVbt,
                           family == EB_INTEL_FAMILY_VLV ? 2U : 0U, &fRegs);
    fReason = fInfo.reason;
    if (!fInfo.valid) {
        if (outMap && *outMap) {
            (*outMap)->release();
            *outMap = nullptr;
        }
        return false;
    }
    return true;
}

bool EdenIntelBackend::probe(IOPCIDevice *pci)
{
    return inspect(pci, nullptr);
}

bool EdenIntelBackend::start(IOPCIDevice *pci)
{
    IOMemoryMap *map = nullptr;

    if (fStarted || !pci)
        return false;
    if (!inspect(pci, &map))
        return false;
    pci->retain();
    fProvider = pci;
    fMap = map;
    fMmio = (volatile UInt8 *)map->getVirtualAddress();
    fStarted = true;
    return true;
}

void EdenIntelBackend::stop()
{
    if (fMap) {
        fMap->release();
        fMap = nullptr;
    }
    if (fProvider) {
        fProvider->release();
        fProvider = nullptr;
    }
    fMmio = nullptr;
    fStarted = false;
}

bool EdenIntelBackend::needsFloorWrite() const
{
    return fInfo.valid && fInfo.duty < fInfo.min_duty;
}

UInt32 EdenIntelBackend::dutyRegister(const eb_intel_info_t *info) const
{
    if (!info)
        return 0;
    switch (info->family) {
    case EB_INTEL_FAMILY_I9XX:
    case EB_INTEL_FAMILY_I965:
        return EB_REG_BLC_PWM_CTL;
    case EB_INTEL_FAMILY_VLV:
        return (info->pipe == 1) ? EB_VLV_REG_BLC_PWM_CTL_B
                                 : EB_VLV_REG_BLC_PWM_CTL_A;
    case EB_INTEL_FAMILY_PCH:
        return EB_REG_BLC_PWM_CPU_CTL;
    case EB_INTEL_FAMILY_LPT:
    case EB_INTEL_FAMILY_SPT:
        return EB_REG_BLC_PWM_PCH_CTL2;
    case EB_INTEL_FAMILY_BXT:
    case EB_INTEL_FAMILY_CNP:
        return (info->controller == 1) ? EB_REG_BXT_BLC_PWM_DUTY1
                                       : EB_REG_BXT_BLC_PWM_DUTY0;
    case EB_INTEL_FAMILY_NONE:
    default:
        return 0;
    }
}

bool EdenIntelBackend::getLevel(UInt32 *level)
{
    eb_intel_regs_t regs;
    eb_intel_info_t info;

    if (!fStarted || !fMmio || !fProvider || !fInfo.valid || !level)
        return false;
    readFamilyRegs(fMmio, fProvider, fInfo.family, fPch, &fVbt, &regs);
    info = eb_intel_probe(fPlatform, fPch, &fVbt,
                          fInfo.family == EB_INTEL_FAMILY_VLV ? 2U : 0U,
                          &regs);
    if (!info.valid || info.family != fInfo.family ||
        info.controller != fInfo.controller || info.pipe != fInfo.pipe ||
        info.period != fInfo.period)
        return false;
    *level = info.level;
    return true;
}

bool EdenIntelBackend::setLevel(UInt32 level)
{
    eb_intel_regs_t cur;
    eb_intel_info_t ri;
    eb_intel_write_plan_t plan;
    UInt32 reg;
    UInt32 oldReg, newReg, readback;
    UInt8 oldLbpc = 0;
    bool lbpcChanged = false;

    if (!fStarted || !fProvider || !fMap || !fMmio || !fInfo.valid)
        return false;

    readFamilyRegs(fMmio, fProvider, fInfo.family, fPch, &fVbt, &cur);
    ri = eb_intel_probe(fPlatform, fPch, &fVbt,
                        fInfo.family == EB_INTEL_FAMILY_VLV ? 2U : 0U, &cur);
    if (!ri.valid || ri.family != fInfo.family ||
        ri.controller != fInfo.controller || ri.pipe != fInfo.pipe ||
        ri.period != fInfo.period) {
        IOLog("EdenBacklight: PWM revalidation failed: %s\n",
              eb_reason_string(ri.reason));
        fReason = ri.reason;
        return false;
    }

    reg = dutyRegister(&ri);
    if (reg == 0)
        return false;

    plan = eb_intel_plan_duty(&ri, level);
    if (!plan.valid || plan.raw_duty == 0 ||
        plan.expected_duty < ri.min_duty ||
        plan.expected_duty > ri.period ||
        (plan.field & ~plan.mask) != 0) {
        IOLog("EdenBacklight: PWM duty plan rejected: level=%u period=%u min=%u\n",
              (unsigned)eb_clamp_level(level), (unsigned)ri.period,
              (unsigned)ri.min_duty);
        fReason = EB_REASON_PWM_DUTY_RANGE;
        return false;
    }

    oldReg = readRegAt(fMmio, reg);
    UInt32 oldDecoded = eb_intel_decode_duty(&ri, oldReg, cur.lbpc);
    if (oldDecoded > ri.period) {
        IOLog("EdenBacklight: PWM current duty out of period: duty=%u period=%u\n",
              (unsigned)oldDecoded, (unsigned)ri.period);
        fReason = EB_REASON_PWM_DUTY_RANGE;
        return false;
    }
    newReg = (oldReg & ~plan.mask) | (plan.field & plan.mask);

    if (ri.combination_mode) {
        oldLbpc = fProvider->configRead8(EB_PCI_CONFIG_LBPC);
        if (oldLbpc != (UInt8)(ri.lbpc & 0xFFU)) {
            IOLog("EdenBacklight: PWM LBPC changed: was=%u now=%u\n",
                  (unsigned)(ri.lbpc & 0xFFU), (unsigned)oldLbpc);
            fReason = EB_REASON_PWM_READBACK_MISMATCH;
            return false;
        }
        plan.write_lbpc = (plan.lbpc != oldLbpc);
    }

    if (newReg == oldReg && !plan.write_lbpc) {
        fInfo = ri;
        fInfo.level = eb_clamp_level(level);
        return true;
    }

    if (plan.write_lbpc) {
        fProvider->configWrite8(EB_PCI_CONFIG_LBPC, (UInt8)plan.lbpc);
        UInt8 lbpcRead = fProvider->configRead8(EB_PCI_CONFIG_LBPC);
        if (lbpcRead != (UInt8)plan.lbpc) {
            fProvider->configWrite8(EB_PCI_CONFIG_LBPC, oldLbpc);
            UInt8 lbpcRestored =
                fProvider->configRead8(EB_PCI_CONFIG_LBPC);
            IOLog("EdenBacklight: PWM LBPC write failed: wanted=%u read=%u restored=%u\n",
                  (unsigned)plan.lbpc, (unsigned)lbpcRead,
                  (unsigned)lbpcRestored);
            fReason = EB_REASON_PWM_READBACK_MISMATCH;
            return false;
        }
        lbpcChanged = true;
    }

    writeRegAt(fMmio, reg, newReg);
    readback = readRegAt(fMmio, reg);
    if (readback != newReg) {
        writeRegAt(fMmio, reg, oldReg);
        UInt32 restored = readRegAt(fMmio, reg);
        if (lbpcChanged) {
            fProvider->configWrite8(EB_PCI_CONFIG_LBPC, oldLbpc);
            (void)fProvider->configRead8(EB_PCI_CONFIG_LBPC);
        }
        IOLog("EdenBacklight: PWM duty write failed: wanted=0x%08x read=0x%08x restored=0x%08x\n",
              (unsigned)newReg, (unsigned)readback, (unsigned)restored);
        fReason = EB_REASON_PWM_READBACK_MISMATCH;
        return false;
    }

    fRegs = cur;
    if (ri.family == EB_INTEL_FAMILY_I9XX ||
        ri.family == EB_INTEL_FAMILY_I965)
        fRegs.pwm_ctl = newReg;
    else if (ri.family == EB_INTEL_FAMILY_VLV)
        fRegs.vlv_ctl[ri.pipe] = newReg;
    else if (ri.family == EB_INTEL_FAMILY_PCH)
        fRegs.cpu_ctl = newReg;
    else if (ri.family == EB_INTEL_FAMILY_LPT ||
             ri.family == EB_INTEL_FAMILY_SPT)
        fRegs.pch_ctl2 = newReg;
    else
        fRegs.bxt_duty[ri.controller] = newReg;
    fRegs.lbpc = plan.lbpc;

    fInfo = ri;
    fInfo.duty = plan.expected_duty;
    fInfo.level = eb_clamp_level(level);
    fInfo.lbpc = plan.lbpc;
    fReason = EB_REASON_PWM_OK;
    return true;
}
