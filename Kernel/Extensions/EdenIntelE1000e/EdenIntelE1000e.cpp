/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * EdenIntelE1000e: Intel PRO/1000 PCIe (e1000e / 82571..82583 / ICH8..ICH10 /
 * PCH / I217 / I218 / I219) Ethernet controller driver for EdenOS.
 *
 * Subclasses IOEthernetController (IONetworkingFamily). Hardware register
 * sequences, EEPROM/MDIC helpers, descriptor formats, and PCI ID table are
 * adapted from BSD-3-Clause OpenBSD/FreeBSD if_em and Acidanthera IntelMausi.
 * Clean on both ARM64 and x86_64.
 */

#include <IOKit/IOLib.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IODeviceMemory.h>
#include <IOKit/IOInterruptEventSource.h>
#include <IOKit/IOTimerEventSource.h>
#include <IOKit/IOWorkLoop.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <IOKit/network/IOEthernetController.h>
#include <IOKit/network/IOEthernetInterface.h>
#include <IOKit/network/IONetworkMedium.h>
#include <IOKit/network/IOBasicOutputQueue.h>
#include <IOKit/network/IOOutputQueue.h>
#include <sys/mbuf.h>

#include "e1000_regs.h"

#define E1000_RX_RING_SIZE      64
#define E1000_TX_RING_SIZE      64
#define E1000_BUF_SIZE          2048
#define E1000_MAX_FRAME_LEN     1518
#define E1000_POLL_FAST_US      200
#define E1000_POLL_IDLE_US      5000
#define E1000_POLL_IRQ_US       1000000

enum {
    kE1000MediumAuto = 0,
    kE1000Medium10HD,
    kE1000Medium10FD,
    kE1000Medium100HD,
    kE1000Medium100FD,
    kE1000Medium1000FD,
    kE1000MediumCount
};

class EdenIntelE1000e : public IOEthernetController
{
    OSDeclareDefaultStructors(EdenIntelE1000e);

private:
    IOPCIDevice            *fProvider;
    IOMemoryMap            *fBar0Map;
    volatile UInt8         *fMmio;
    UInt16                  fVendorId;
    UInt16                  fDeviceId;
    UInt8                   fMac[kIOEthernetAddressSize];
    bool                    fLinkUp;
    UInt32                  fLinkSpeed;
    bool                    fFullDuplex;

    IOBufferMemoryDescriptor  *fRxRingMem;
    struct e1000_rx_desc      *fRxDesc;
    UInt64                     fRxRingPhys;
    IOBufferMemoryDescriptor **fRxBufMem;
    UInt8                    **fRxBufPtr;
    UInt64                    *fRxBufPhys;
    UInt32                     fRxNext;

    IOBufferMemoryDescriptor  *fTxRingMem;
    struct e1000_tx_desc      *fTxDesc;
    UInt64                     fTxRingPhys;
    IOBufferMemoryDescriptor **fTxBufMem;
    UInt8                    **fTxBufPtr;
    UInt64                    *fTxBufPhys;
    UInt32                     fTxTail;
    UInt32                     fTxClean;

    IONetworkInterface     *fInterface;
    IONetworkMedium        *fMedia[kE1000MediumCount];
    IOWorkLoop             *fWorkLoop;
    IOInterruptEventSource *fInterrupt;
    IOTimerEventSource     *fTimer;
    IOLock                 *fLock;

    UInt32                  fRctlShadow;
    bool                    fPromiscuous;
    bool                    fAllMulticast;
    bool                    fStarted;
    bool                    fEnabled;
    bool                    fIrqEnabled;
    UInt32                  fRxCount;
    UInt32                  fTxCount;
    UInt32                  fIrqCount;

    inline UInt32 regRead32(UInt32 off) const
    {
        UInt32 v = *(volatile UInt32 *)(fMmio + off);
        OSSynchronizeIO();
        return v;
    }

    inline void regWrite32(UInt32 off, UInt32 val) const
    {
        *(volatile UInt32 *)(fMmio + off) = val;
        OSSynchronizeIO();
    }

    inline void regFlush(void) const
    {
        (void)regRead32(E1000_STATUS);
    }

    IOMemoryMap *mapBar0(IOPCIDevice *pci);
    IOBufferMemoryDescriptor *allocDmaBuffer(size_t bytes);
    bool readEepromWord(UInt16 addr, UInt16 *outVal);
    bool readPhyReg(UInt8 phyAddr, UInt8 regAddr, UInt16 *outVal);
    bool readMacAddress(void);
    void writeMacAddress(void);
    void resetHardware(void);
    bool setupRxRing(void);
    bool setupTxRing(void);
    void freeRings(void);
    void programRxHardware(void);
    void programTxHardware(void);
    bool setupMedia(void);
    void updateLinkStatus(bool forceNotify);
    UInt32 pollRxLocked(void);
    UInt32 reclaimTxLocked(void);
    bool drainQueues(void);

    static void interruptOccurred(OSObject *owner, IOInterruptEventSource *sender, int count);
    static void timerFired(OSObject *owner, IOTimerEventSource *sender);

public:
    virtual bool init(OSDictionary *dict = 0) APPLE_KEXT_OVERRIDE;
    virtual bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual void stop(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual void free(void) APPLE_KEXT_OVERRIDE;

    virtual IOReturn getHardwareAddress(IOEthernetAddress *addrP) APPLE_KEXT_OVERRIDE;
    virtual UInt32 outputPacket(mbuf_t m, void *param) APPLE_KEXT_OVERRIDE;
    virtual IOOutputQueue *createOutputQueue(void) APPLE_KEXT_OVERRIDE;
    virtual IOReturn selectMedium(const IONetworkMedium *medium) APPLE_KEXT_OVERRIDE;

protected:
    virtual IOReturn enable(IONetworkInterface *interface) APPLE_KEXT_OVERRIDE;
    virtual IOReturn disable(IONetworkInterface *interface) APPLE_KEXT_OVERRIDE;
    virtual IOReturn setMulticastMode(bool active) APPLE_KEXT_OVERRIDE;
    virtual IOReturn setMulticastList(IOEthernetAddress *addrs, UInt32 count) APPLE_KEXT_OVERRIDE;
    virtual IOReturn setPromiscuousMode(bool active) APPLE_KEXT_OVERRIDE;
};

#define super IOEthernetController
OSDefineMetaClassAndStructors(EdenIntelE1000e, IOEthernetController);

static bool isValidMac(const UInt8 mac[6])
{
    bool allZero = true;
    bool allFF = true;
    for (int i = 0; i < 6; i++) {
        if (mac[i] != 0x00) allZero = false;
        if (mac[i] != 0xFF) allFF = false;
    }
    if (allZero || allFF)
        return false;
    if (mac[0] & 0x01) /* multicast bit */
        return false;
    return true;
}

bool EdenIntelE1000e::init(OSDictionary *dict)
{
    if (!super::init(dict))
        return false;

    fProvider = 0;
    fBar0Map = 0;
    fMmio = 0;
    fVendorId = 0;
    fDeviceId = 0;
    bzero(fMac, sizeof(fMac));
    fLinkUp = false;
    fLinkSpeed = 0;
    fFullDuplex = false;

    fRxRingMem = 0;
    fRxDesc = 0;
    fRxRingPhys = 0;
    fRxBufMem = 0;
    fRxBufPtr = 0;
    fRxBufPhys = 0;
    fRxNext = 0;

    fTxRingMem = 0;
    fTxDesc = 0;
    fTxRingPhys = 0;
    fTxBufMem = 0;
    fTxBufPtr = 0;
    fTxBufPhys = 0;
    fTxTail = 0;
    fTxClean = 0;

    fInterface = 0;
    bzero(fMedia, sizeof(fMedia));
    fWorkLoop = 0;
    fInterrupt = 0;
    fTimer = 0;
    fLock = 0;

    fRctlShadow = 0;
    fPromiscuous = false;
    fAllMulticast = false;
    fStarted = false;
    fEnabled = false;
    fIrqEnabled = false;
    fRxCount = 0;
    fTxCount = 0;
    fIrqCount = 0;
    return true;
}

IOMemoryMap *EdenIntelE1000e::mapBar0(IOPCIDevice *pci)
{
    UInt8 reg = kIOPCIConfigBaseAddress0;
    IOMemoryMap *map = pci->mapDeviceMemoryWithRegister(reg, 0);
    if (map)
        return map;

    UInt32 lo = pci->configRead32(reg);
    if (lo & 1)
        return 0;

    UInt32 hi = 0, loMask = 0, hiMask = 0;
    UInt64 addr = 0, barSize = 0;
    if (((lo >> 1) & 3) == 2) {
        hi = pci->configRead32(reg + 4);
        pci->configWrite32(reg, 0xffffffffU);
        pci->configWrite32(reg + 4, 0xffffffffU);
        loMask = pci->configRead32(reg);
        hiMask = pci->configRead32(reg + 4);
        pci->configWrite32(reg, lo);
        pci->configWrite32(reg + 4, hi);
        addr = ((UInt64)hi << 32) | (lo & ~0xfULL);
        UInt64 mask64 = ((UInt64)hiMask << 32) | (loMask & ~0xfULL);
        barSize = mask64 ? (~mask64 + 1ULL) : 0;
    } else {
        pci->configWrite32(reg, 0xffffffffU);
        loMask = pci->configRead32(reg);
        pci->configWrite32(reg, lo);
        addr = lo & ~0xfULL;
        UInt32 mask32 = loMask & ~0xfU;
        barSize = mask32 ? (UInt64)(~mask32 + 1U) : 0;
    }

    if (addr == 0 || barSize == 0 || barSize > 0x10000000ULL) {
        IOLog("EdenIntelE1000e: BAR0 unusable addr=0x%llx size=0x%llx\n",
            (unsigned long long)addr, (unsigned long long)barSize);
        return 0;
    }

    IODeviceMemory *mem = IODeviceMemory::withRange(
        (IOPhysicalAddress)addr, (IOPhysicalLength)barSize);
    if (!mem)
        return 0;
    map = mem->map();
    mem->release();
    return map;
}

IOBufferMemoryDescriptor *EdenIntelE1000e::allocDmaBuffer(size_t bytes)
{
    IOBufferMemoryDescriptor *desc = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
        kernel_task,
        kIOMemoryPhysicallyContiguous | kIODirectionInOut,
        bytes, 0x00000000FFFFF000ULL);
    if (!desc) {
        desc = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
            kernel_task,
            kIOMemoryPhysicallyContiguous | kIODirectionInOut,
            bytes, 0xFFFFFFFFFFFFF000ULL);
    }
    return desc;
}

bool EdenIntelE1000e::readEepromWord(UInt16 addr, UInt16 *outVal)
{
    regWrite32(E1000_EERD, E1000_EERD_START | ((UInt32)addr << E1000_EERD_ADDR_SHIFT));
    for (int i = 0; i < 1000; i++) {
        UInt32 v = regRead32(E1000_EERD);
        if (v & E1000_EERD_DONE) {
            *outVal = (UInt16)(v >> E1000_EERD_DATA_SHIFT);
            return true;
        }
        IODelay(10);
    }
    return false;
}

bool EdenIntelE1000e::readPhyReg(UInt8 phyAddr, UInt8 regAddr, UInt16 *outVal)
{
    UInt32 mdic = ((UInt32)regAddr << E1000_MDIC_REG_SHIFT) |
                  ((UInt32)phyAddr << E1000_MDIC_PHY_SHIFT) |
                  E1000_MDIC_OP_READ;
    regWrite32(E1000_MDIC, mdic);
    for (int i = 0; i < 1000; i++) {
        IODelay(50);
        mdic = regRead32(E1000_MDIC);
        if (mdic & E1000_MDIC_READY) {
            if (mdic & E1000_MDIC_ERROR)
                return false;
            *outVal = (UInt16)(mdic & E1000_MDIC_DATA_MASK);
            return true;
        }
    }
    return false;
}

bool EdenIntelE1000e::readMacAddress(void)
{
    UInt8 mac[6];

    /* 1. Try pre-loaded RAL0/RAH0 (standard on QEMU e1000e & PCH/I219) */
    UInt32 ral = regRead32(E1000_RAL(0));
    UInt32 rah = regRead32(E1000_RAH(0));
    mac[0] = (UInt8)(ral & 0xFF);
    mac[1] = (UInt8)((ral >> 8) & 0xFF);
    mac[2] = (UInt8)((ral >> 16) & 0xFF);
    mac[3] = (UInt8)((ral >> 24) & 0xFF);
    mac[4] = (UInt8)(rah & 0xFF);
    mac[5] = (UInt8)((rah >> 8) & 0xFF);

    if ((rah & E1000_RAH_AV) && isValidMac(mac)) {
        bcopy(mac, fMac, 6);
        return true;
    }

    /* 2. Fall back to EEPROM words 0..2 via EERD */
    UInt16 w0 = 0, w1 = 0, w2 = 0;
    if (readEepromWord(0, &w0) && readEepromWord(1, &w1) && readEepromWord(2, &w2)) {
        mac[0] = (UInt8)(w0 & 0xFF);
        mac[1] = (UInt8)(w0 >> 8);
        mac[2] = (UInt8)(w1 & 0xFF);
        mac[3] = (UInt8)(w1 >> 8);
        mac[4] = (UInt8)(w2 & 0xFF);
        mac[5] = (UInt8)(w2 >> 8);
        if (isValidMac(mac)) {
            bcopy(mac, fMac, 6);
            return true;
        }
    }

    return false;
}

void EdenIntelE1000e::writeMacAddress(void)
{
    UInt32 ral = ((UInt32)fMac[0]) |
                 ((UInt32)fMac[1] << 8) |
                 ((UInt32)fMac[2] << 16) |
                 ((UInt32)fMac[3] << 24);
    UInt32 rah = ((UInt32)fMac[4]) |
                 ((UInt32)fMac[5] << 8) |
                 E1000_RAH_AV;
    regWrite32(E1000_RAL(0), ral);
    regWrite32(E1000_RAH(0), rah);

    for (UInt32 i = 1; i < E1000_RAR_ENTRIES; i++) {
        regWrite32(E1000_RAL(i), 0);
        regWrite32(E1000_RAH(i), 0);
    }
    for (UInt32 i = 0; i < E1000_MTA_ENTRIES; i++)
        regWrite32(E1000_MTA + i * 4, 0);
}

void EdenIntelE1000e::resetHardware(void)
{
    /* Mask all interrupts and stop RX/TX */
    regWrite32(E1000_IMC, 0xffffffffU);
    regWrite32(E1000_RCTL, 0);
    regWrite32(E1000_TCTL, E1000_TCTL_PSP);
    regFlush();
    IOSleep(10);

    /* Global device reset */
    UInt32 ctrl = regRead32(E1000_CTRL);
    regWrite32(E1000_CTRL, ctrl | E1000_CTRL_RST);
    IOSleep(20);

    /* Wait for reset self-clear */
    for (int i = 0; i < 50; i++) {
        if (!(regRead32(E1000_CTRL) & E1000_CTRL_RST))
            break;
        IOSleep(1);
    }

    /* Disable interrupts and clear pending causes */
    regWrite32(E1000_IMC, 0xffffffffU);
    regWrite32(E1000_IAM, 0);
    (void)regRead32(E1000_ICR);

    /* Set Link Up + Auto-Speed Detection, clear forced speed/duplex/VLAN */
    ctrl = regRead32(E1000_CTRL);
    ctrl |= E1000_CTRL_SLU | E1000_CTRL_ASDE;
    ctrl &= ~(E1000_CTRL_FRCSPD | E1000_CTRL_FRCDPLX |
              E1000_CTRL_ILOS | E1000_CTRL_VME | E1000_CTRL_PHY_RST);
    regWrite32(E1000_CTRL, ctrl);

    /* Disable flow control and VLAN EtherType defaults */
    regWrite32(E1000_FCAL, 0);
    regWrite32(E1000_FCAH, 0);
    regWrite32(E1000_FCT, 0);
    regWrite32(E1000_FCTTV, 0);

    /* Notify firmware/AMT that OS driver is loaded */
    UInt32 ctrlExt = regRead32(E1000_CTRL_EXT);
    regWrite32(E1000_CTRL_EXT, ctrlExt | E1000_CTRL_EXT_DRV_LOAD);
    regFlush();
}

bool EdenIntelE1000e::setupRxRing(void)
{
    size_t ringBytes = E1000_RX_RING_SIZE * sizeof(struct e1000_rx_desc);
    fRxRingMem = allocDmaBuffer(ringBytes);
    if (!fRxRingMem)
        return false;
    fRxDesc = (struct e1000_rx_desc *)fRxRingMem->getBytesNoCopy();
    fRxRingPhys = fRxRingMem->getPhysicalAddress();
    bzero(fRxDesc, ringBytes);

    fRxBufMem = (IOBufferMemoryDescriptor **)IONew(IOBufferMemoryDescriptor *, E1000_RX_RING_SIZE);
    fRxBufPtr = (UInt8 **)IONew(UInt8 *, E1000_RX_RING_SIZE);
    fRxBufPhys = (UInt64 *)IONew(UInt64, E1000_RX_RING_SIZE);
    if (!fRxBufMem || !fRxBufPtr || !fRxBufPhys)
        return false;
    bzero(fRxBufMem, sizeof(IOBufferMemoryDescriptor *) * E1000_RX_RING_SIZE);
    bzero(fRxBufPtr, sizeof(UInt8 *) * E1000_RX_RING_SIZE);
    bzero(fRxBufPhys, sizeof(UInt64) * E1000_RX_RING_SIZE);

    for (UInt32 i = 0; i < E1000_RX_RING_SIZE; i++) {
        fRxBufMem[i] = allocDmaBuffer(E1000_BUF_SIZE);
        if (!fRxBufMem[i])
            return false;
        fRxBufPtr[i] = (UInt8 *)fRxBufMem[i]->getBytesNoCopy();
        fRxBufPhys[i] = fRxBufMem[i]->getPhysicalAddress();
        bzero(fRxBufPtr[i], E1000_BUF_SIZE);
        fRxDesc[i].buffer_addr = fRxBufPhys[i];
        fRxDesc[i].status = 0;
    }
    fRxNext = 0;
    OSSynchronizeIO();
    return true;
}

bool EdenIntelE1000e::setupTxRing(void)
{
    size_t ringBytes = E1000_TX_RING_SIZE * sizeof(struct e1000_tx_desc);
    fTxRingMem = allocDmaBuffer(ringBytes);
    if (!fTxRingMem)
        return false;
    fTxDesc = (struct e1000_tx_desc *)fTxRingMem->getBytesNoCopy();
    fTxRingPhys = fTxRingMem->getPhysicalAddress();
    bzero(fTxDesc, ringBytes);

    fTxBufMem = (IOBufferMemoryDescriptor **)IONew(IOBufferMemoryDescriptor *, E1000_TX_RING_SIZE);
    fTxBufPtr = (UInt8 **)IONew(UInt8 *, E1000_TX_RING_SIZE);
    fTxBufPhys = (UInt64 *)IONew(UInt64, E1000_TX_RING_SIZE);
    if (!fTxBufMem || !fTxBufPtr || !fTxBufPhys)
        return false;
    bzero(fTxBufMem, sizeof(IOBufferMemoryDescriptor *) * E1000_TX_RING_SIZE);
    bzero(fTxBufPtr, sizeof(UInt8 *) * E1000_TX_RING_SIZE);
    bzero(fTxBufPhys, sizeof(UInt64) * E1000_TX_RING_SIZE);

    for (UInt32 i = 0; i < E1000_TX_RING_SIZE; i++) {
        fTxBufMem[i] = allocDmaBuffer(E1000_BUF_SIZE);
        if (!fTxBufMem[i])
            return false;
        fTxBufPtr[i] = (UInt8 *)fTxBufMem[i]->getBytesNoCopy();
        fTxBufPhys[i] = fTxBufMem[i]->getPhysicalAddress();
        bzero(fTxBufPtr[i], E1000_BUF_SIZE);
        fTxDesc[i].buffer_addr = fTxBufPhys[i];
        fTxDesc[i].status = E1000_TXD_STAT_DD;
    }
    fTxTail = 0;
    fTxClean = 0;
    OSSynchronizeIO();
    return true;
}

void EdenIntelE1000e::freeRings(void)
{
    if (fRxBufMem) {
        for (UInt32 i = 0; i < E1000_RX_RING_SIZE; i++)
            if (fRxBufMem[i])
                fRxBufMem[i]->release();
        IODelete(fRxBufMem, IOBufferMemoryDescriptor *, E1000_RX_RING_SIZE);
        fRxBufMem = 0;
    }
    if (fRxBufPtr) { IODelete(fRxBufPtr, UInt8 *, E1000_RX_RING_SIZE); fRxBufPtr = 0; }
    if (fRxBufPhys) { IODelete(fRxBufPhys, UInt64, E1000_RX_RING_SIZE); fRxBufPhys = 0; }
    if (fRxRingMem) { fRxRingMem->release(); fRxRingMem = 0; }
    fRxDesc = 0;

    if (fTxBufMem) {
        for (UInt32 i = 0; i < E1000_TX_RING_SIZE; i++)
            if (fTxBufMem[i])
                fTxBufMem[i]->release();
        IODelete(fTxBufMem, IOBufferMemoryDescriptor *, E1000_TX_RING_SIZE);
        fTxBufMem = 0;
    }
    if (fTxBufPtr) { IODelete(fTxBufPtr, UInt8 *, E1000_TX_RING_SIZE); fTxBufPtr = 0; }
    if (fTxBufPhys) { IODelete(fTxBufPhys, UInt64, E1000_TX_RING_SIZE); fTxBufPhys = 0; }
    if (fTxRingMem) { fTxRingMem->release(); fTxRingMem = 0; }
    fTxDesc = 0;
}

void EdenIntelE1000e::programRxHardware(void)
{
    regWrite32(E1000_RCTL, 0);
    regWrite32(E1000_RDBAL, (UInt32)(fRxRingPhys & 0xffffffffULL));
    regWrite32(E1000_RDBAH, (UInt32)(fRxRingPhys >> 32));
    regWrite32(E1000_RDLEN, (UInt32)(E1000_RX_RING_SIZE * sizeof(struct e1000_rx_desc)));
    regWrite32(E1000_RDH, 0);
    regWrite32(E1000_RDT, E1000_RX_RING_SIZE - 1);
    regWrite32(E1000_RDTR, 0);
    regWrite32(E1000_RADV, 0);
    regWrite32(E1000_RXDCTL, E1000_RXDCTL_GRAN | (1U << 16));
    regWrite32(E1000_RXCSUM, 0);

    fRctlShadow = E1000_RCTL_EN | E1000_RCTL_BAM | E1000_RCTL_SZ_2048 | E1000_RCTL_SECRC;
    if (fPromiscuous)
        fRctlShadow |= E1000_RCTL_UPE | E1000_RCTL_MPE;
    else if (fAllMulticast)
        fRctlShadow |= E1000_RCTL_MPE;
    regWrite32(E1000_RCTL, fRctlShadow);
    regFlush();
}

void EdenIntelE1000e::programTxHardware(void)
{
    regWrite32(E1000_TCTL, 0);
    regWrite32(E1000_TDBAL, (UInt32)(fTxRingPhys & 0xffffffffULL));
    regWrite32(E1000_TDBAH, (UInt32)(fTxRingPhys >> 32));
    regWrite32(E1000_TDLEN, (UInt32)(E1000_TX_RING_SIZE * sizeof(struct e1000_tx_desc)));
    regWrite32(E1000_TDH, 0);
    regWrite32(E1000_TDT, 0);
    regWrite32(E1000_TIDV, 0);
    regWrite32(E1000_TADV, 0);
    regWrite32(E1000_TXDCTL, E1000_TXDCTL_GRAN | (1U << 16));
    regWrite32(E1000_TIPG, 10U | (8U << 10) | (6U << 20));

    UInt32 tctl = E1000_TCTL_EN | E1000_TCTL_PSP |
                  (E1000_COLLISION_THRESH << E1000_CT_SHIFT) |
                  (E1000_COLLISION_DIST << E1000_COLD_SHIFT);
    regWrite32(E1000_TCTL, tctl);
    regFlush();
}

bool EdenIntelE1000e::setupMedia(void)
{
    fMedia[kE1000MediumAuto] = IONetworkMedium::medium(
        kIOMediumEthernetAuto, 0, 0, kE1000MediumAuto);
    fMedia[kE1000Medium10HD] = IONetworkMedium::medium(
        kIOMediumEthernet10BaseT | kIOMediumOptionHalfDuplex,
        10000000ULL, 0, kE1000Medium10HD);
    fMedia[kE1000Medium10FD] = IONetworkMedium::medium(
        kIOMediumEthernet10BaseT | kIOMediumOptionFullDuplex,
        10000000ULL, 0, kE1000Medium10FD);
    fMedia[kE1000Medium100HD] = IONetworkMedium::medium(
        kIOMediumEthernet100BaseTX | kIOMediumOptionHalfDuplex,
        100000000ULL, 0, kE1000Medium100HD);
    fMedia[kE1000Medium100FD] = IONetworkMedium::medium(
        kIOMediumEthernet100BaseTX | kIOMediumOptionFullDuplex,
        100000000ULL, 0, kE1000Medium100FD);
    fMedia[kE1000Medium1000FD] = IONetworkMedium::medium(
        kIOMediumEthernet1000BaseT | kIOMediumOptionFullDuplex,
        1000000000ULL, 0, kE1000Medium1000FD);

    OSDictionary *dict = OSDictionary::withCapacity(kE1000MediumCount);
    if (!dict)
        return false;
    for (int i = 0; i < kE1000MediumCount; i++) {
        if (!fMedia[i] || !IONetworkMedium::addMedium(dict, fMedia[i])) {
            dict->release();
            return false;
        }
    }
    bool ok = publishMediumDictionary(dict);
    dict->release();
    if (ok)
        setSelectedMedium(fMedia[kE1000MediumAuto]);
    return ok;
}

void EdenIntelE1000e::updateLinkStatus(bool forceNotify)
{
    UInt32 status = regRead32(E1000_STATUS);
    bool up = (status & E1000_STATUS_LU) != 0;
    bool fd = (status & E1000_STATUS_FD) != 0;
    UInt32 speed = 0;
    IONetworkMedium *med = 0;

    if (up) {
        UInt32 sp = status & E1000_STATUS_SPEED_MASK;
        if (sp == E1000_STATUS_SPEED_10) {
            speed = 10;
            med = fd ? fMedia[kE1000Medium10FD] : fMedia[kE1000Medium10HD];
        } else if (sp == E1000_STATUS_SPEED_100) {
            speed = 100;
            med = fd ? fMedia[kE1000Medium100FD] : fMedia[kE1000Medium100HD];
        } else {
            speed = 1000;
            med = fMedia[kE1000Medium1000FD];
        }
    }

    if (!forceNotify && up == fLinkUp && speed == fLinkSpeed && fd == fFullDuplex)
        return;

    fLinkUp = up;
    fLinkSpeed = speed;
    fFullDuplex = fd;
    if (up) {
        setLinkStatus(kIONetworkLinkValid | kIONetworkLinkActive, med,
            (UInt64)speed * 1000000ULL);
        IOLog("EdenIntelE1000e: link up %u Mbps %s-duplex\n",
            (unsigned)speed, fd ? "full" : "half");
    } else {
        setLinkStatus(kIONetworkLinkValid, 0, 0);
        IOLog("EdenIntelE1000e: link down\n");
    }
}

UInt32 EdenIntelE1000e::pollRxLocked(void)
{
    UInt32 queued = 0;
    UInt32 budget = E1000_RX_RING_SIZE;

    if (!fRxDesc || !fInterface)
        return 0;

    OSSynchronizeIO();
    while (budget--) {
        volatile struct e1000_rx_desc *d = &fRxDesc[fRxNext];
        UInt8 status = d->status;
        if (!(status & E1000_RXD_STAT_DD))
            break;

        UInt8 errs = d->errors;
        UInt16 len = d->length;
        UInt32 idx = fRxNext;

        if ((status & E1000_RXD_STAT_EOP) && !(errs & E1000_RXD_ERR_MASK) &&
            len >= 14 && len <= E1000_BUF_SIZE) {
            mbuf_t m = allocatePacket(len);
            if (m) {
                if (mbuf_copyback(m, 0, len, fRxBufPtr[idx], MBUF_DONTWAIT) == 0) {
                    fInterface->inputPacket(m, len,
                        IONetworkInterface::kInputOptionQueuePacket, 0);
                    queued++;
                    fRxCount++;
                } else {
                    freePacket(m);
                }
            }
        }

        d->buffer_addr = fRxBufPhys[idx];
        d->length = 0;
        d->csum = 0;
        d->status = 0;
        d->errors = 0;
        d->special = 0;
        OSSynchronizeIO();

        fRxNext = (idx + 1) % E1000_RX_RING_SIZE;
        regWrite32(E1000_RDT, idx);
    }

    return queued;
}

UInt32 EdenIntelE1000e::reclaimTxLocked(void)
{
    UInt32 freed = 0;
    if (!fTxDesc)
        return 0;

    OSSynchronizeIO();
    while (fTxClean != fTxTail) {
        volatile struct e1000_tx_desc *d = &fTxDesc[fTxClean];
        if (!(d->status & E1000_TXD_STAT_DD))
            break;
        d->status = 0;
        fTxClean = (fTxClean + 1) % E1000_TX_RING_SIZE;
        freed++;
    }
    return freed;
}

bool EdenIntelE1000e::drainQueues(void)
{
    if (!fStarted || !fEnabled)
        return false;

    IOLockLock(fLock);
    UInt32 rxQueued = pollRxLocked();
    UInt32 txFreed = reclaimTxLocked();
    IOLockUnlock(fLock);

    if (rxQueued && fInterface)
        fInterface->flushInputQueue();
    if (txFreed) {
        IOOutputQueue *oq = getOutputQueue();
        if (oq)
            oq->service();
    }
    return (rxQueued != 0 || txFreed != 0);
}

void EdenIntelE1000e::interruptOccurred(OSObject *owner,
    IOInterruptEventSource *sender, int count)
{
    EdenIntelE1000e *me = OSDynamicCast(EdenIntelE1000e, owner);
    (void)sender;
    (void)count;
    if (!me || !me->fStarted)
        return;

    UInt32 icr = me->regRead32(E1000_ICR);
    if (icr == 0)
        return;
    me->fIrqCount++;
    if (icr & E1000_ICR_LSC)
        me->updateLinkStatus(false);
    while (me->drainQueues())
        ;
}

void EdenIntelE1000e::timerFired(OSObject *owner, IOTimerEventSource *sender)
{
    EdenIntelE1000e *me = OSDynamicCast(EdenIntelE1000e, owner);
    if (!me || !me->fStarted)
        return;

    me->updateLinkStatus(false);
    bool active = me->drainQueues();
    if (me->fIrqEnabled)
        sender->setTimeoutUS(E1000_POLL_IRQ_US);
    else
        sender->setTimeoutUS(active ? E1000_POLL_FAST_US : E1000_POLL_IDLE_US);
}

IOReturn EdenIntelE1000e::getHardwareAddress(IOEthernetAddress *addrP)
{
    if (!addrP)
        return kIOReturnBadArgument;
    bcopy(fMac, addrP->bytes, kIOEthernetAddressSize);
    return kIOReturnSuccess;
}

IOOutputQueue *EdenIntelE1000e::createOutputQueue(void)
{
    return IOBasicOutputQueue::withTarget(this, E1000_TX_RING_SIZE);
}

IOReturn EdenIntelE1000e::selectMedium(const IONetworkMedium *medium)
{
    if (!medium)
        return kIOReturnBadArgument;
    setSelectedMedium(medium);
    return kIOReturnSuccess;
}

UInt32 EdenIntelE1000e::outputPacket(mbuf_t m, void *param)
{
    (void)param;
    if (!m)
        return kIOReturnOutputDropped;
    if (!fStarted || !fEnabled || !fTxDesc) {
        freePacket(m);
        return kIOReturnOutputDropped;
    }

    size_t len = mbuf_pkthdr_len(m);
    if (len == 0 || len > E1000_BUF_SIZE) {
        freePacket(m);
        return kIOReturnOutputDropped;
    }

    IOLockLock(fLock);
    reclaimTxLocked();

    UInt32 nextTail = (fTxTail + 1) % E1000_TX_RING_SIZE;
    if (nextTail == fTxClean) {
        IOLockUnlock(fLock);
        return kIOReturnOutputStall;
    }

    UInt32 idx = fTxTail;
    if (mbuf_copydata(m, 0, len, fTxBufPtr[idx]) != 0) {
        IOLockUnlock(fLock);
        freePacket(m);
        return kIOReturnOutputDropped;
    }

    volatile struct e1000_tx_desc *d = &fTxDesc[idx];
    d->buffer_addr = fTxBufPhys[idx];
    d->length = (UInt16)len;
    d->cso = 0;
    d->cmd = E1000_TXD_CMD_EOP | E1000_TXD_CMD_IFCS | E1000_TXD_CMD_RS;
    d->status = 0;
    d->css = 0;
    d->special = 0;
    OSSynchronizeIO();

    fTxTail = nextTail;
    regWrite32(E1000_TDT, fTxTail);
    fTxCount++;
    IOLockUnlock(fLock);

    freePacket(m);
    return kIOReturnOutputSuccess;
}

IOReturn EdenIntelE1000e::enable(IONetworkInterface *interface)
{
    (void)interface;
    IOLockLock(fLock);
    fEnabled = true;
    fRctlShadow |= E1000_RCTL_EN;
    regWrite32(E1000_RCTL, fRctlShadow);
    if (fIrqEnabled)
        regWrite32(E1000_IMS, E1000_IMS_ENABLE_MASK);
    IOLockUnlock(fLock);

    updateLinkStatus(true);
    if (getOutputQueue())
        getOutputQueue()->start();
    return kIOReturnSuccess;
}

IOReturn EdenIntelE1000e::disable(IONetworkInterface *interface)
{
    (void)interface;
    if (getOutputQueue())
        getOutputQueue()->stop();
    IOLockLock(fLock);
    fEnabled = false;
    regWrite32(E1000_IMC, 0xffffffffU);
    fRctlShadow &= ~E1000_RCTL_EN;
    regWrite32(E1000_RCTL, fRctlShadow);
    IOLockUnlock(fLock);
    return kIOReturnSuccess;
}

IOReturn EdenIntelE1000e::setPromiscuousMode(bool active)
{
    IOLockLock(fLock);
    fPromiscuous = active;
    if (active)
        fRctlShadow |= (E1000_RCTL_UPE | E1000_RCTL_MPE);
    else {
        fRctlShadow &= ~E1000_RCTL_UPE;
        if (!fAllMulticast)
            fRctlShadow &= ~E1000_RCTL_MPE;
    }
    if (fMmio)
        regWrite32(E1000_RCTL, fRctlShadow);
    IOLockUnlock(fLock);
    return kIOReturnSuccess;
}

IOReturn EdenIntelE1000e::setMulticastMode(bool active)
{
    IOLockLock(fLock);
    fAllMulticast = active;
    if (active || fPromiscuous)
        fRctlShadow |= E1000_RCTL_MPE;
    else
        fRctlShadow &= ~E1000_RCTL_MPE;
    if (fMmio)
        regWrite32(E1000_RCTL, fRctlShadow);
    IOLockUnlock(fLock);
    return kIOReturnSuccess;
}

IOReturn EdenIntelE1000e::setMulticastList(IOEthernetAddress *addrs, UInt32 count)
{
    UInt32 mta[E1000_MTA_ENTRIES];
    bzero(mta, sizeof(mta));

    if (addrs && count > 0) {
        for (UInt32 i = 0; i < count; i++) {
            const UInt8 *a = addrs[i].bytes;
            /* MO=0 (bits [47:36] of destination MAC) */
            UInt32 hash = ((UInt32)(a[4] >> 4)) | (((UInt32)a[5]) << 4);
            UInt32 regIdx = (hash >> 5) & 0x7F;
            UInt32 bitIdx = hash & 0x1F;
            mta[regIdx] |= (1U << bitIdx);
        }
    }

    IOLockLock(fLock);
    if (fMmio) {
        for (UInt32 i = 0; i < E1000_MTA_ENTRIES; i++)
            regWrite32(E1000_MTA + i * 4, mta[i]);
        regFlush();
    }
    IOLockUnlock(fLock);
    return kIOReturnSuccess;
}

bool EdenIntelE1000e::start(IOService *provider)
{
    if (!super::start(provider))
        return false;

    fProvider = OSDynamicCast(IOPCIDevice, provider);
    if (!fProvider) {
        IOLog("EdenIntelE1000e: provider is not IOPCIDevice\n");
        return false;
    }

    fLock = IOLockAlloc();
    if (!fLock)
        return false;

    fVendorId = fProvider->configRead16(kIOPCIConfigVendorID);
    fDeviceId = fProvider->configRead16(kIOPCIConfigDeviceID);

    fProvider->setMemoryEnable(true);
    fProvider->setBusMasterEnable(true);
    UInt16 cmd = fProvider->configRead16(kIOPCIConfigCommand);
    fProvider->configWrite16(kIOPCIConfigCommand,
        (UInt16)(cmd | kIOPCICommandMemorySpace | kIOPCICommandBusMaster));

    fBar0Map = mapBar0(fProvider);
    if (!fBar0Map) {
        IOLog("EdenIntelE1000e: failed to map BAR0 (pci %04x:%04x)\n",
            (unsigned)fVendorId, (unsigned)fDeviceId);
        return false;
    }
    fMmio = (volatile UInt8 *)fBar0Map->getVirtualAddress();

    if (!readMacAddress()) {
        /* Read again after reset if needed */
        resetHardware();
        if (!readMacAddress()) {
            IOLog("EdenIntelE1000e: failed to read MAC address (pci %04x:%04x)\n",
                (unsigned)fVendorId, (unsigned)fDeviceId);
            return false;
        }
    } else {
        resetHardware();
    }

    writeMacAddress();

    /* Probe PHY ID1 via MDIC for diagnostic confirmation (non-fatal) */
    UInt16 phyId1 = 0;
    bool phyOk = readPhyReg(1, 2, &phyId1);

    if (!setupRxRing() || !setupTxRing()) {
        IOLog("EdenIntelE1000e: DMA ring allocation failed\n");
        freeRings();
        return false;
    }

    programRxHardware();
    programTxHardware();

    if (!setupMedia()) {
        IOLog("EdenIntelE1000e: setupMedia failed\n");
        freeRings();
        return false;
    }

    if (!attachInterface(&fInterface)) {
        IOLog("EdenIntelE1000e: attachInterface failed\n");
        freeRings();
        return false;
    }

    fWorkLoop = IOWorkLoop::workLoop();
    fTimer = IOTimerEventSource::timerEventSource(this,
        (IOTimerEventSource::Action)EdenIntelE1000e::timerFired);
    if (!fWorkLoop || !fTimer ||
        fWorkLoop->addEventSource(fTimer) != kIOReturnSuccess) {
        IOLog("EdenIntelE1000e: workLoop/timer setup failed\n");
        return false;
    }

    fInterrupt = IOInterruptEventSource::interruptEventSource(
        this, EdenIntelE1000e::interruptOccurred, fProvider, 0);
    if (fInterrupt && fWorkLoop->addEventSource(fInterrupt) == kIOReturnSuccess) {
        fInterrupt->enable();
        regWrite32(E1000_ITR, 0);
        regWrite32(E1000_IMS, E1000_IMS_ENABLE_MASK);
        fIrqEnabled = true;
    } else if (fInterrupt) {
        fInterrupt->release();
        fInterrupt = 0;
    }

    fStarted = true;
    fEnabled = true;
    updateLinkStatus(true);
    if (getOutputQueue())
        getOutputQueue()->start();
    fTimer->setTimeoutUS(fIrqEnabled ? E1000_POLL_IRQ_US : E1000_POLL_IDLE_US);

    IOLog("EdenIntelE1000e: ready pci=%04x:%04x mac=%02x:%02x:%02x:%02x:%02x:%02x "
          "phy=%s(0x%04x) link=%d speed=%u irq=%d\n",
        (unsigned)fVendorId, (unsigned)fDeviceId,
        fMac[0], fMac[1], fMac[2], fMac[3], fMac[4], fMac[5],
        phyOk ? "ok" : "n/a", (unsigned)phyId1,
        (int)fLinkUp, (unsigned)fLinkSpeed, (int)fIrqEnabled);
    return true;
}

void EdenIntelE1000e::stop(IOService *provider)
{
    fStarted = false;
    fEnabled = false;

    if (fMmio) {
        regWrite32(E1000_IMC, 0xffffffffU);
        regWrite32(E1000_RCTL, 0);
        regWrite32(E1000_TCTL, 0);
        UInt32 ctrlExt = regRead32(E1000_CTRL_EXT);
        regWrite32(E1000_CTRL_EXT, ctrlExt & ~E1000_CTRL_EXT_DRV_LOAD);
        regFlush();
    }

    if (fInterrupt) {
        fInterrupt->disable();
        if (fWorkLoop)
            fWorkLoop->removeEventSource(fInterrupt);
        fInterrupt->release();
        fInterrupt = 0;
    }
    if (fTimer) {
        fTimer->cancelTimeout();
        if (fWorkLoop)
            fWorkLoop->removeEventSource(fTimer);
        fTimer->release();
        fTimer = 0;
    }
    if (fWorkLoop) {
        fWorkLoop->release();
        fWorkLoop = 0;
    }
    if (fInterface) {
        setLinkStatus(kIONetworkLinkValid, 0, 0);
        detachInterface(fInterface);
        fInterface->release();
        fInterface = 0;
    }
    for (int i = 0; i < kE1000MediumCount; i++) {
        if (fMedia[i]) {
            fMedia[i]->release();
            fMedia[i] = 0;
        }
    }
    freeRings();
    if (fBar0Map) {
        fBar0Map->release();
        fBar0Map = 0;
    }
    fMmio = 0;
    super::stop(provider);
}

void EdenIntelE1000e::free(void)
{
    if (fLock) {
        IOLockFree(fLock);
        fLock = 0;
    }
    super::free();
}

#undef super
