/*
 * Copyright (c) 2026 The PureDarwin Project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include "PDDesignWareI2C.h"

#include <IOKit/IOLib.h>
#include <IOKit/IODeviceTreeSupport.h>
#include <IOKit/pci/IOPCIDevice.h>

OSDefineMetaClassAndStructors(PDDesignWareI2C, PDI2CController);

// register offsets
enum {
    kCon            = 0x00,
    kTar            = 0x04,
    kDataCmd        = 0x10,
    kSsHcnt         = 0x14,
    kSsLcnt         = 0x18,
    kFsHcnt         = 0x1c,
    kFsLcnt         = 0x20,
    kIntrMask       = 0x30,
    kRawIntrStat    = 0x34,
    kRxTl           = 0x38,
    kTxTl           = 0x3c,
    kClrIntr        = 0x40,
    kEnable         = 0x6c,
    kStatus         = 0x70,
    kTxFlr          = 0x74,
    kRxFlr          = 0x78,
    kSdaHold        = 0x7c,
    kTxAbrtSource   = 0x80,
    kEnableStatus   = 0x9c,
    kCompParam1     = 0xf4,
    kCompType       = 0xfc,
};

// IC_CON
enum {
    kConMaster      = 1u << 0,
    kConSpeedStd    = 1u << 1,
    kConSpeedFast   = 2u << 1,
    kConRestartEn   = 1u << 5,
    kConSlaveDis    = 1u << 6,
};

// IC_DATA_CMD
enum {
    kCmdRead        = 1u << 8,
    kCmdStop        = 1u << 9,
    kCmdRestart     = 1u << 10,
};

// IC_RAW_INTR_STAT
enum {
    kIntrTxAbrt     = 1u << 6,
    kIntrStopDet    = 1u << 9,
};

// IC_STATUS
enum {
    kStatusActivity = 1u << 0,
    kStatusTfnf     = 1u << 1,
    kStatusMstAct   = 1u << 5,
};

#define kCompTypeValue  0x44570140      // "DW" and the component number

static bool
pd_range_overlaps_siblings(IOPCIDevice *self, UInt64 candBase, UInt64 candSize)
{
    IORegistryEntry *parent = self->getParentEntry(gIOServicePlane);
    if (parent == NULL) {
        return false;
    }
    OSIterator *it = parent->getChildIterator(gIOServicePlane);
    if (it == NULL) {
        return false;
    }
    bool conflict = false;
    IORegistryEntry *entry = NULL;
    while (!conflict && (entry = (IORegistryEntry *)it->getNextObject()) != NULL) {
        IOPCIDevice *sib = OSDynamicCast(IOPCIDevice, entry);
        if (sib == NULL || sib == self) {
            continue;
        }
        UInt32 memCount = sib->getDeviceMemoryCount();
        for (UInt32 i = 0; i < memCount; i++) {
            IODeviceMemory *dm = sib->getDeviceMemoryWithIndex(i);
            if (dm == NULL) {
                continue;
            }
            UInt64 sBase = (UInt64)dm->getPhysicalAddress();
            UInt64 sLen = (UInt64)dm->getLength();
            if (sLen == 0) {
                sLen = 0x100000ULL;
            }
            if (candBase < sBase + sLen && sBase < candBase + candSize) {
                conflict = true;
                break;
            }
        }
        if (conflict) {
            break;
        }
        /* Also check raw config BAR0..BAR5 in case AppleI386PCI did not create IODeviceMemory. */
        for (UInt8 reg = kIOPCIConfigBaseAddress0; reg <= kIOPCIConfigBaseAddress5; reg += 4) {
            UInt32 bar = sib->configRead32(reg);
            if (bar == 0 || bar == 0xffffffffu || (bar & 0x1u) != 0) {
                continue;
            }
            bool is64 = ((bar & 0x6u) == 0x4u);
            UInt64 sBase = (UInt64)(bar & ~0xfu);
            if (is64 && reg + 4 <= kIOPCIConfigBaseAddress5) {
                UInt32 hi = sib->configRead32((UInt8)(reg + 4));
                sBase |= ((UInt64)hi << 32);
                reg += 4;
            }
            if (sBase == 0) {
                continue;
            }
            /* Conservative 16 MB guard around unprobed sibling BARs so we never collide. */
            UInt64 sLen = 0x1000000ULL;
            if (candBase < sBase + sLen && sBase < candBase + candSize) {
                conflict = true;
                break;
            }
        }
    }
    it->release();
    return conflict;
}

static UInt64
pd_assign_lpss_bar0(IOPCIDevice *pci, UInt64 *outSize)
{
    UInt16 savedCmd = pci->configRead16(kIOPCIConfigCommand);
    pci->configWrite16(kIOPCIConfigCommand, (UInt16)(savedCmd & ~kIOPCICommandMemorySpace));

    UInt32 orig0 = pci->configRead32(kIOPCIConfigBaseAddress0);
    bool is64 = ((orig0 & 0x6u) == 0x4u);
    UInt32 orig1 = is64 ? pci->configRead32(kIOPCIConfigBaseAddress1) : 0;

    pci->configWrite32(kIOPCIConfigBaseAddress0, 0xffffffffu);
    if (is64) {
        pci->configWrite32(kIOPCIConfigBaseAddress1, 0xffffffffu);
    }
    UInt32 mask0 = pci->configRead32(kIOPCIConfigBaseAddress0);
    pci->configWrite32(kIOPCIConfigBaseAddress0, orig0);
    if (is64) {
        pci->configWrite32(kIOPCIConfigBaseAddress1, orig1);
    }
    pci->configWrite16(kIOPCIConfigCommand, savedCmd);

    UInt32 sizeMask = mask0 & ~0xfu;
    if (sizeMask == 0 || sizeMask == 0xfffffff0u) {
        return 0;
    }
    UInt64 barSize = (UInt64)(~sizeMask) + 1ULL;
    if (barSize < 0x1000ULL) {
        barSize = 0x1000ULL;
    }
    if (barSize > 0x1000000ULL) {
        return 0;
    }

    IOService *res = IOService::getResourceService();
    OSNumber *baseNum = res ? OSDynamicCast(OSNumber, res->getProperty("pd-pci0-mmio32-base")) : NULL;
    OSNumber *sizeNum = res ? OSDynamicCast(OSNumber, res->getProperty("pd-pci0-mmio32-size")) : NULL;
    if (baseNum == NULL || sizeNum == NULL) {
        IOLog("PDDesignWareI2C: PCI %u:%u.%u cannot assign BAR0 (no PCI0 MMIO32 window)\n",
              pci->getBusNumber(), pci->getDeviceNumber(), pci->getFunctionNumber());
        return 0;
    }
    UInt64 winBase = baseNum->unsigned64BitValue();
    UInt64 winSize = sizeNum->unsigned64BitValue();
    if (winBase == 0 || winSize < 0x100000ULL) {
        return 0;
    }

    UInt64 winEnd = winBase + winSize;
    UInt64 stride = barSize > 0x10000ULL ? barSize : 0x10000ULL;
    OSNumber *cursorNum = OSDynamicCast(OSNumber, res->getProperty("pd-pci0-mmio32-cursor"));
    UInt64 top = (cursorNum != NULL) ? cursorNum->unsigned64BitValue() : winEnd;
    top &= ~(stride - 1ULL);

    UInt64 assigned = 0;
    for (UInt32 step = 0; step < 256 && top >= winBase + stride; step++) {
        UInt64 cand = top - stride;
        top = cand;
        if (!pd_range_overlaps_siblings(pci, cand, stride)) {
            assigned = cand;
            break;
        }
    }
    if (assigned == 0) {
        IOLog("PDDesignWareI2C: PCI %u:%u.%u no free slot in PCI0 MMIO32 0x%llx+0x%llx\n",
              pci->getBusNumber(), pci->getDeviceNumber(), pci->getFunctionNumber(),
              (unsigned long long)winBase, (unsigned long long)winSize);
        return 0;
    }

    OSNumber *nextCursor = OSNumber::withNumber(assigned, 64);
    if (nextCursor != NULL) {
        res->setProperty("pd-pci0-mmio32-cursor", nextCursor);
        nextCursor->release();
    }

    pci->configWrite16(kIOPCIConfigCommand, (UInt16)(savedCmd & ~kIOPCICommandMemorySpace));
    pci->configWrite32(kIOPCIConfigBaseAddress0, (UInt32)assigned | (orig0 & 0xfu));
    if (is64) {
        pci->configWrite32(kIOPCIConfigBaseAddress1, 0);
    }
    pci->setMemoryEnable(true);
    pci->setBusMasterEnable(true);

    UInt32 verify0 = pci->configRead32(kIOPCIConfigBaseAddress0);
    if ((UInt64)(verify0 & ~0xfu) != assigned) {
        IOLog("PDDesignWareI2C: PCI %u:%u.%u BAR0 writeback mismatch (wrote 0x%llx, read 0x%08x)\n",
              pci->getBusNumber(), pci->getDeviceNumber(), pci->getFunctionNumber(),
              (unsigned long long)assigned, verify0);
        return 0;
    }
    IOLog("PDDesignWareI2C: PCI %u:%u.%u assigned BAR0=0x%llx size=0x%llx (PCI0 MMIO32 0x%llx+0x%llx)\n",
          pci->getBusNumber(), pci->getDeviceNumber(), pci->getFunctionNumber(),
          (unsigned long long)assigned, (unsigned long long)barSize,
          (unsigned long long)winBase, (unsigned long long)winSize);
    *outSize = barSize;
    return assigned;
}

bool
PDDesignWareI2C::start(IOService *provider)
{
    if (!PDI2CController::start(provider)) {
        return false;
    }

    IORegistryEntry *dtParent = provider;
    IOPCIDevice *pci = OSDynamicCast(IOPCIDevice, provider);
    if (pci != NULL) {
        /* Power up PCI LPSS I2C controller to D0 before touching BAR0 MMIO. */
        UInt8 pmCap = 0;
        if (pci->findPCICapability(kIOPCIPowerManagementCapability, &pmCap) && pmCap != 0) {
            UInt16 pmcsr = pci->configRead16((UInt8)(pmCap + 4));
            if ((pmcsr & 0x3u) != 0) {
                pci->configWrite16((UInt8)(pmCap + 4), (UInt16)(pmcsr & ~0x3u));
                IOSleep(10);
            }
        }
        pci->setMemoryEnable(true);
        pci->setBusMasterEnable(true);

        fMap = pci->mapDeviceMemoryWithRegister(kIOPCIConfigBaseAddress0, kIOMapInhibitCache);
        if (fMap != NULL && fMap->getLength() < PD_LPSS_PRIV_OFFSET + 0x40u) {
            OSSafeReleaseNULL(fMap);
        }
        if (fMap == NULL) {
            UInt32 bar0 = pci->configRead32(kIOPCIConfigBaseAddress0);
            UInt32 bar1 = pci->configRead32(kIOPCIConfigBaseAddress1);
            UInt64 phys = 0;
            UInt64 mapSize = 0x1000u;
            if (!(bar0 & 0x1u) && bar0 != 0xffffffffu && (bar0 & ~0xfu) != 0) {
                phys = (UInt64)(bar0 & ~0xfu);
                if ((bar0 & 0x6u) == 0x4u) {
                    phys |= ((UInt64)bar1 << 32);
                }
            }
            if (phys == 0 && !(bar0 & 0x1u) && bar0 != 0xffffffffu) {
                phys = pd_assign_lpss_bar0(pci, &mapSize);
            }
            if (phys != 0) {
                fBarDesc = IOMemoryDescriptor::withPhysicalAddress(
                    (IOPhysicalAddress)phys, (IOByteCount)mapSize,
                    kIODirectionInOut | kIOMemoryMapperNone);
                if (fBarDesc != NULL) {
                    fMap = fBarDesc->map(kIOMapInhibitCache);
                    if (fMap == NULL) {
                        fMap = fBarDesc->map(kIOMapAnywhere);
                    }
                }
            }
            if (fMap == NULL) {
                IOLog("PDDesignWareI2C: PCI %u:%u.%u has no BAR0 register window (bar0=0x%08x bar1=0x%08x)\n",
                      pci->getBusNumber(), pci->getDeviceNumber(), pci->getFunctionNumber(), bar0, bar1);
                OSSafeReleaseNULL(fBarDesc);
                return false;
            }
            IOLog("PDDesignWareI2C: PCI %u:%u.%u mapped BAR0 via config fallback phys=0x%llx\n",
                  pci->getBusNumber(), pci->getDeviceNumber(), pci->getFunctionNumber(),
                  (unsigned long long)phys);
        }
        fRegs = (volatile UInt8 *)fMap->getVirtualAddress();

        /* Bring Intel LPSS private block out of reset and ungate clocks
         * (BAR0 + 0x200, per Linux drivers/mfd/intel-lpss.c). */
        if (fMap->getLength() >= PD_LPSS_PRIV_OFFSET + 0x40u) {
            wr(PD_LPSS_PRIV_RESETS, PD_LPSS_PRIV_RESETS_FUNC | PD_LPSS_PRIV_RESETS_IDMA);
            (void)rd(PD_LPSS_PRIV_RESETS);
            IODelay(10);
            wr(PD_LPSS_PRIV_CLOCK_GATE, 0);
            (void)rd(PD_LPSS_PRIV_CLOCK_GATE);
        }

        /* Link to ACPI I2C children published by PDACPII2C for this PCI BDF. */
        char key[48];
        snprintf(key, sizeof(key), "pd-acpi-i2c-pci-%u:%u.%u",
                 pci->getBusNumber(), pci->getDeviceNumber(), pci->getFunctionNumber());
        IOService *res = IOService::getResourceService();
        IORegistryEntry *acpiHost = res ? OSDynamicCast(IORegistryEntry, res->getProperty(key)) : NULL;
        if (acpiHost != NULL) {
            dtParent = acpiHost;
            IOLog("PDDesignWareI2C: PCI %u:%u.%u linked to ACPI node %s\n",
                  pci->getBusNumber(), pci->getDeviceNumber(), pci->getFunctionNumber(), key);
        } else {
            IOLog("PDDesignWareI2C: PCI %u:%u.%u has no ACPI node %s on IOResources\n",
                  pci->getBusNumber(), pci->getDeviceNumber(), pci->getFunctionNumber(), key);
        }
    } else {
        fMap = provider->mapDeviceMemoryWithIndex(0, kIOMapInhibitCache);
        if (fMap == NULL) {
            IOLog("PDDesignWareI2C: %s has no register window\n", provider->getName());
            return false;
        }
        fRegs = (volatile UInt8 *)fMap->getVirtualAddress();
    }

    UInt32 type = rd(kCompType);
    if (type != PD_DW_I2C_COMP_TYPE_VALUE) {
        IOLog("PDDesignWareI2C: %s is not a DesignWare I2C block (0x%08x)\n", provider->getName(), type);
        fRegs = NULL;
        OSSafeReleaseNULL(fMap);
        OSSafeReleaseNULL(fBarDesc);
        return false;
    }
    pd_dw_i2c_fifo_depth(rd(kCompParam1), &fTxDepth, &fRxDepth);

    UInt32 hz = 400000;
    OSIterator *it = dtParent->getChildIterator(gIODTPlane);
    IORegistryEntry *child;
    while (it != NULL && (child = (IORegistryEntry *)it->getNextObject()) != NULL) {
        OSData *d = OSDynamicCast(OSData, child->getProperty("clock-frequency"));
        if (d != NULL && d->getLength() >= sizeof(UInt32) && *(const UInt32 *)d->getBytesNoCopy() < hz) {
            hz = *(const UInt32 *)d->getBytesNoCopy();
        }
    }
    OSSafeReleaseNULL(it);

    setEnabled(false);
    setupTiming(hz);
    wr(kIntrMask, 0);
    (void)rd(kClrIntr);
    IOLog("PDDesignWareI2C: %s fifo %u/%u, %u Hz, ss %u/%u fs %u/%u\n", provider->getName(), fTxDepth, fRxDepth,
          hz, rd(kSsHcnt), rd(kSsLcnt), rd(kFsHcnt), rd(kFsLcnt));

    registerService();
    IOLog("PDDesignWareI2C: %u device(s) on the bus\n", publishDevices(dtParent));
    return true;
}

void
PDDesignWareI2C::free(void)
{
    if (fRegs != NULL) {
        setEnabled(false);
    }
    OSSafeReleaseNULL(fMap);
    OSSafeReleaseNULL(fBarDesc);
    PDI2CController::free();
}

// enable and disable take effect once the block confirms them in IC_ENABLE_STATUS
bool
PDDesignWareI2C::setEnabled(bool on)
{
    for (int i = 0; i < 500; i++) {
        wr(kEnable, on ? 1 : 0);
        if ((rd(kEnableStatus) & 1) == (on ? 1u : 0u)) {
            return true;
        }
        IODelay(25);
    }
    return false;
}

// firmware has usually programmed the SCL counts for the board, those are kept. Otherwise
// counts for a 133 MHz input clock, what AMD's controllers run at
void
PDDesignWareI2C::setupTiming(UInt32 hz)
{
    UInt32 con = kConMaster | kConRestartEn | kConSlaveDis;

    if (hz > 100000) {
        con |= kConSpeedFast;
        if (rd(kFsHcnt) == 0 || rd(kFsLcnt) == 0) {
            wr(kFsHcnt, 0x72);
            wr(kFsLcnt, 0xd8);
        }
    } else {
        con |= kConSpeedStd;
        if (rd(kSsHcnt) == 0 || rd(kSsLcnt) == 0) {
            wr(kSsHcnt, 0x22c);
            wr(kSsLcnt, 0x28f);
        }
    }
    wr(kCon, con);
    wr(kRxTl, 0);
    wr(kTxTl, 0);
}

// a write of tx, then a read of rx after a repeated START, all queued through IC_DATA_CMD
IOReturn
PDDesignWareI2C::transferLocked(UInt8 addr, const UInt8 *tx, UInt32 txLen, UInt8 *rx, UInt32 rxLen,
                                UInt32 timeoutUs, IOOptionBits options)
{
    if (!pd_i2c_transfer_args_valid(addr, tx, txLen, rx, rxLen)) {
        return kIOReturnBadArgument;
    }
    UInt32 total = txLen + rxLen, queued = 0, got = 0, waited = 0;
    IOReturn ret = kIOReturnSuccess;

    if (!setEnabled(false)) {
        return kIOReturnBusy;
    }
    wr(kTar, addr);
    (void)rd(kClrIntr);
    if (!setEnabled(true)) {
        return kIOReturnBusy;
    }

    while (got < rxLen || queued < total) {
        UInt32 raw = rd(kRawIntrStat);

        if (raw & kIntrTxAbrt) {
            UInt32 why = rd(kTxAbrtSource);
            (void)rd(kClrIntr);
            // bits 0-3 are an address byte nobody acknowledged
            ret = (why & 0xf) ? kIOReturnNotResponding : kIOReturnIOError;
            if (!(options & kPDI2CTransferQuiet)) {
                IOLog("PDDesignWareI2C: 0x%02x aborted, source 0x%x\n", addr, why);
            }
            break;
        }
        // keep the rx fifo from overflowing: no more reads in flight than it holds
        while (queued < total && pd_dw_i2c_can_queue_cmd(queued, txLen, got, rd(kTxFlr), fTxDepth, fRxDepth)) {
            UInt32 cmd = queued < txLen ? tx[queued] : kCmdRead;
            if (queued == txLen && txLen != 0) {
                cmd |= kCmdRestart;
            }
            if (queued == total - 1) {
                cmd |= kCmdStop;
            }
            wr(kDataCmd, cmd);
            queued++;
        }
        while (got < rxLen && rd(kRxFlr) > 0) {
            rx[got++] = (UInt8)rd(kDataCmd);
        }
        if (got >= rxLen && queued >= total) {
            break;
        }
        if (waited >= timeoutUs) {
            ret = kIOReturnTimeout;
            break;
        }
        IODelay(10);
        waited += 10;
    }

    // the STOP has to go out before the next transfer retargets the block
    while (ret == kIOReturnSuccess && !(rd(kRawIntrStat) & kIntrStopDet) && waited < timeoutUs) {
        IODelay(10);
        waited += 10;
    }
    (void)rd(kClrIntr);
    if (ret == kIOReturnSuccess && waited >= timeoutUs) {
        ret = kIOReturnTimeout;
    }
    if (ret == kIOReturnTimeout && !(options & kPDI2CTransferQuiet)) {
        IOLog("PDDesignWareI2C: 0x%02x timed out, %u/%u queued, %u/%u read, status 0x%x\n", addr, queued, total,
              got, rxLen, rd(kStatus));
    }
    return ret;
}
