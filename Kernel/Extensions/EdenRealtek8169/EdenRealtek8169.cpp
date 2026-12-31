/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * EdenRealtek8169: Realtek RTL8168/8169/8111/8136 PCI/PCIe Ethernet controller
 * driver for EdenOS.
 *
 * Subclasses IOEthernetController (IONetworkingFamily). Hardware register
 * sequences, C+ DMA descriptor ring handling, multicast hash calculation, and
 * PCI ID table are adapted from BSD-licensed OpenBSD/FreeBSD if_re.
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

#include "r8169_regs.h"

#define RL_RX_RING_SIZE         64
#define RL_TX_RING_SIZE         64
#define RL_BUF_SIZE             2048
#define RL_POLL_FAST_US         200
#define RL_POLL_IDLE_US         5000
#define RL_POLL_IRQ_US          1000000

enum {
    kRLMediumAuto = 0,
    kRLMedium10HD,
    kRLMedium10FD,
    kRLMedium100HD,
    kRLMedium100FD,
    kRLMedium1000FD,
    kRLMediumCount
};

class EdenRealtek8169 : public IOEthernetController
{
    OSDeclareDefaultStructors(EdenRealtek8169);

private:
    IOPCIDevice            *fProvider;
    IOMemoryMap            *fBarMap;
    volatile UInt8         *fMmio;
    UInt16                  fVendorId;
    UInt16                  fDeviceId;
    UInt32                  fHwRev;
    bool                    fIsPcie;
    UInt8                   fMac[kIOEthernetAddressSize];
    bool                    fLinkUp;
    UInt32                  fLinkSpeed;
    bool                    fFullDuplex;

    IOBufferMemoryDescriptor  *fRxRingMem;
    struct rl_desc            *fRxDesc;
    UInt64                     fRxRingPhys;
    IOBufferMemoryDescriptor **fRxBufMem;
    UInt8                    **fRxBufPtr;
    UInt64                    *fRxBufPhys;
    UInt32                     fRxNext;

    IOBufferMemoryDescriptor  *fTxRingMem;
    struct rl_desc            *fTxDesc;
    UInt64                     fTxRingPhys;
    IOBufferMemoryDescriptor **fTxBufMem;
    UInt8                    **fTxBufPtr;
    UInt64                    *fTxBufPhys;
    UInt32                     fTxTail;
    UInt32                     fTxClean;

    IONetworkInterface     *fInterface;
    IONetworkMedium        *fMedia[kRLMediumCount];
    IOWorkLoop             *fWorkLoop;
    IOInterruptEventSource *fInterrupt;
    IOTimerEventSource     *fTimer;
    IOLock                 *fLock;

    UInt32                  fRxCfgShadow;
    bool                    fPromiscuous;
    bool                    fAllMulticast;
    bool                    fStarted;
    bool                    fEnabled;
    bool                    fIrqEnabled;
    UInt32                  fRxCount;
    UInt32                  fTxCount;

    inline UInt8 regRead8(UInt32 off) const
    {
        UInt8 v = *(volatile UInt8 *)(fMmio + off);
        OSSynchronizeIO();
        return v;
    }
    inline UInt16 regRead16(UInt32 off) const
    {
        UInt16 v = *(volatile UInt16 *)(fMmio + off);
        OSSynchronizeIO();
        return v;
    }
    inline UInt32 regRead32(UInt32 off) const
    {
        UInt32 v = *(volatile UInt32 *)(fMmio + off);
        OSSynchronizeIO();
        return v;
    }
    inline void regWrite8(UInt32 off, UInt8 val) const
    {
        *(volatile UInt8 *)(fMmio + off) = val;
        OSSynchronizeIO();
    }
    inline void regWrite16(UInt32 off, UInt16 val) const
    {
        *(volatile UInt16 *)(fMmio + off) = val;
        OSSynchronizeIO();
    }
    inline void regWrite32(UInt32 off, UInt32 val) const
    {
        *(volatile UInt32 *)(fMmio + off) = val;
        OSSynchronizeIO();
    }

    IOMemoryMap *mapMmioBar(IOPCIDevice *pci);
    IOMemoryMap *mapBarIndex(IOPCIDevice *pci, UInt8 bar);
    IOBufferMemoryDescriptor *allocDmaBuffer(size_t bytes);
    void resetHardware(void);
    void readMacAddress(void);
    bool setupRxRing(void);
    bool setupTxRing(void);
    void freeRings(void);
    void programHardware(void);
    bool setupMedia(void);
    void updateLinkStatus(bool forceNotify);
    UInt32 pollRxLocked(void);
    UInt32 reclaimTxLocked(void);
    bool drainQueues(void);

    static UInt32 etherCrc32Be(const UInt8 *buf, size_t len);
    static UInt32 bswap32(UInt32 v);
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
OSDefineMetaClassAndStructors(EdenRealtek8169, IOEthernetController);

UInt32 EdenRealtek8169::bswap32(UInt32 v)
{
    return ((v & 0x000000FFU) << 24) |
           ((v & 0x0000FF00U) << 8)  |
           ((v & 0x00FF0000U) >> 8)  |
           ((v & 0xFF000000U) >> 24);
}

/* Standard IEEE 802.3 big-endian CRC-32 for Realtek 64-bit multicast filter */
UInt32 EdenRealtek8169::etherCrc32Be(const UInt8 *buf, size_t len)
{
    UInt32 crc = 0xFFFFFFFFU;
    for (size_t i = 0; i < len; i++) {
        UInt8 data = buf[i];
        for (int bit = 0; bit < 8; bit++, data >>= 1) {
            UInt32 carry = ((crc >> 31) ^ (data & 1U)) & 1U;
            crc <<= 1;
            if (carry)
                crc ^= 0x04C11DB7U;
        }
    }
    return crc;
}

bool EdenRealtek8169::init(OSDictionary *dict)
{
    if (!super::init(dict))
        return false;

    fProvider = 0;
    fBarMap = 0;
    fMmio = 0;
    fVendorId = 0;
    fDeviceId = 0;
    fHwRev = 0;
    fIsPcie = false;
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

    fRxCfgShadow = 0;
    fPromiscuous = false;
    fAllMulticast = false;
    fStarted = false;
    fEnabled = false;
    fIrqEnabled = false;
    fRxCount = 0;
    fTxCount = 0;
    return true;
}

IOMemoryMap *EdenRealtek8169::mapBarIndex(IOPCIDevice *pci, UInt8 bar)
{
    UInt8 reg = (UInt8)(kIOPCIConfigBaseAddress0 + bar * 4);
    UInt32 lo = pci->configRead32(reg);
    if (lo == 0 || lo == 0xffffffffU || (lo & 1))
        return 0; /* I/O space or unimplemented */

    IOMemoryMap *map = pci->mapDeviceMemoryWithRegister(reg, 0);
    if (map)
        return map;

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

    if (addr == 0 || barSize == 0 || barSize > 0x10000000ULL)
        return 0;

    IODeviceMemory *mem = IODeviceMemory::withRange(
        (IOPhysicalAddress)addr, (IOPhysicalLength)barSize);
    if (!mem)
        return 0;
    map = mem->map();
    mem->release();
    return map;
}

IOMemoryMap *EdenRealtek8169::mapMmioBar(IOPCIDevice *pci)
{
    /* PCIe RTL8168/8111/8136 expose MMIO at BAR2; PCI RTL8169 exposes MMIO at BAR1 */
    static const UInt8 order[] = { 2, 1, 0 };
    for (unsigned i = 0; i < sizeof(order); i++) {
        IOMemoryMap *map = mapBarIndex(pci, order[i]);
        if (map) {
            fIsPcie = (order[i] == 2);
            return map;
        }
    }
    return 0;
}

IOBufferMemoryDescriptor *EdenRealtek8169::allocDmaBuffer(size_t bytes)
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

void EdenRealtek8169::resetHardware(void)
{
    regWrite16(RL_IMR, 0);
    regWrite16(RL_ISR, 0xFFFF);
    regWrite8(RL_COMMAND, RL_CMD_RESET);
    for (int i = 0; i < 100; i++) {
        if (!(regRead8(RL_COMMAND) & RL_CMD_RESET))
            break;
        IODelay(100);
    }
    regWrite16(RL_IMR, 0);
    regWrite16(RL_ISR, 0xFFFF);
}

void EdenRealtek8169::readMacAddress(void)
{
    for (int i = 0; i < kIOEthernetAddressSize; i++)
        fMac[i] = regRead8(RL_IDR0 + i);
}

bool EdenRealtek8169::setupRxRing(void)
{
    size_t ringBytes = RL_RX_RING_SIZE * sizeof(struct rl_desc);
    fRxRingMem = allocDmaBuffer(ringBytes);
    if (!fRxRingMem)
        return false;
    fRxDesc = (struct rl_desc *)fRxRingMem->getBytesNoCopy();
    fRxRingPhys = fRxRingMem->getPhysicalAddress();
    bzero(fRxDesc, ringBytes);

    fRxBufMem = (IOBufferMemoryDescriptor **)IONew(IOBufferMemoryDescriptor *, RL_RX_RING_SIZE);
    fRxBufPtr = (UInt8 **)IONew(UInt8 *, RL_RX_RING_SIZE);
    fRxBufPhys = (UInt64 *)IONew(UInt64, RL_RX_RING_SIZE);
    if (!fRxBufMem || !fRxBufPtr || !fRxBufPhys)
        return false;
    bzero(fRxBufMem, sizeof(IOBufferMemoryDescriptor *) * RL_RX_RING_SIZE);
    bzero(fRxBufPtr, sizeof(UInt8 *) * RL_RX_RING_SIZE);
    bzero(fRxBufPhys, sizeof(UInt64) * RL_RX_RING_SIZE);

    for (UInt32 i = 0; i < RL_RX_RING_SIZE; i++) {
        fRxBufMem[i] = allocDmaBuffer(RL_BUF_SIZE);
        if (!fRxBufMem[i])
            return false;
        fRxBufPtr[i] = (UInt8 *)fRxBufMem[i]->getBytesNoCopy();
        fRxBufPhys[i] = fRxBufMem[i]->getPhysicalAddress();
        bzero(fRxBufPtr[i], RL_BUF_SIZE);

        UInt32 flags = RL_DESC_OWN | (RL_BUF_SIZE & RL_RDESC_LEN_MASK);
        if (i == RL_RX_RING_SIZE - 1)
            flags |= RL_DESC_EOR;
        fRxDesc[i].rl_bufaddr_lo = (UInt32)(fRxBufPhys[i] & 0xffffffffULL);
        fRxDesc[i].rl_bufaddr_hi = (UInt32)(fRxBufPhys[i] >> 32);
        fRxDesc[i].rl_vlanctl = 0;
        fRxDesc[i].rl_cmdstat = flags;
    }
    fRxNext = 0;
    OSSynchronizeIO();
    return true;
}

bool EdenRealtek8169::setupTxRing(void)
{
    size_t ringBytes = RL_TX_RING_SIZE * sizeof(struct rl_desc);
    fTxRingMem = allocDmaBuffer(ringBytes);
    if (!fTxRingMem)
        return false;
    fTxDesc = (struct rl_desc *)fTxRingMem->getBytesNoCopy();
    fTxRingPhys = fTxRingMem->getPhysicalAddress();
    bzero(fTxDesc, ringBytes);

    fTxBufMem = (IOBufferMemoryDescriptor **)IONew(IOBufferMemoryDescriptor *, RL_TX_RING_SIZE);
    fTxBufPtr = (UInt8 **)IONew(UInt8 *, RL_TX_RING_SIZE);
    fTxBufPhys = (UInt64 *)IONew(UInt64, RL_TX_RING_SIZE);
    if (!fTxBufMem || !fTxBufPtr || !fTxBufPhys)
        return false;
    bzero(fTxBufMem, sizeof(IOBufferMemoryDescriptor *) * RL_TX_RING_SIZE);
    bzero(fTxBufPtr, sizeof(UInt8 *) * RL_TX_RING_SIZE);
    bzero(fTxBufPhys, sizeof(UInt64) * RL_TX_RING_SIZE);

    for (UInt32 i = 0; i < RL_TX_RING_SIZE; i++) {
        fTxBufMem[i] = allocDmaBuffer(RL_BUF_SIZE);
        if (!fTxBufMem[i])
            return false;
        fTxBufPtr[i] = (UInt8 *)fTxBufMem[i]->getBytesNoCopy();
        fTxBufPhys[i] = fTxBufMem[i]->getPhysicalAddress();
        bzero(fTxBufPtr[i], RL_BUF_SIZE);

        fTxDesc[i].rl_bufaddr_lo = (UInt32)(fTxBufPhys[i] & 0xffffffffULL);
        fTxDesc[i].rl_bufaddr_hi = (UInt32)(fTxBufPhys[i] >> 32);
        fTxDesc[i].rl_vlanctl = 0;
        fTxDesc[i].rl_cmdstat = (i == RL_TX_RING_SIZE - 1) ? RL_DESC_EOR : 0;
    }
    fTxTail = 0;
    fTxClean = 0;
    OSSynchronizeIO();
    return true;
}

void EdenRealtek8169::freeRings(void)
{
    if (fRxBufMem) {
        for (UInt32 i = 0; i < RL_RX_RING_SIZE; i++)
            if (fRxBufMem[i])
                fRxBufMem[i]->release();
        IODelete(fRxBufMem, IOBufferMemoryDescriptor *, RL_RX_RING_SIZE);
        fRxBufMem = 0;
    }
    if (fRxBufPtr) { IODelete(fRxBufPtr, UInt8 *, RL_RX_RING_SIZE); fRxBufPtr = 0; }
    if (fRxBufPhys) { IODelete(fRxBufPhys, UInt64, RL_RX_RING_SIZE); fRxBufPhys = 0; }
    if (fRxRingMem) { fRxRingMem->release(); fRxRingMem = 0; }
    fRxDesc = 0;

    if (fTxBufMem) {
        for (UInt32 i = 0; i < RL_TX_RING_SIZE; i++)
            if (fTxBufMem[i])
                fTxBufMem[i]->release();
        IODelete(fTxBufMem, IOBufferMemoryDescriptor *, RL_TX_RING_SIZE);
        fTxBufMem = 0;
    }
    if (fTxBufPtr) { IODelete(fTxBufPtr, UInt8 *, RL_TX_RING_SIZE); fTxBufPtr = 0; }
    if (fTxBufPhys) { IODelete(fTxBufPhys, UInt64, RL_TX_RING_SIZE); fTxBufPhys = 0; }
    if (fTxRingMem) { fTxRingMem->release(); fTxRingMem = 0; }
    fTxDesc = 0;
}

void EdenRealtek8169::programHardware(void)
{
    /* Unlock config registers */
    regWrite8(RL_EECMD, RL_EEMODE_WRITECFG);

    regWrite16(RL_INTRMITIGATE, 0);
    regWrite16(RL_MAXRXPKTLEN, RL_BUF_SIZE);
    regWrite8(RL_EARLY_TX_THRESH, 0x3F);

    regWrite32(RL_TXLIST_ADDR_LO, (UInt32)(fTxRingPhys & 0xffffffffULL));
    regWrite32(RL_TXLIST_ADDR_HI, (UInt32)(fTxRingPhys >> 32));
    regWrite32(RL_RXLIST_ADDR_LO, (UInt32)(fRxRingPhys & 0xffffffffULL));
    regWrite32(RL_RXLIST_ADDR_HI, (UInt32)(fRxRingPhys >> 32));

    regWrite32(RL_MAR0, 0);
    regWrite32(RL_MAR4, 0);

    regWrite16(RL_CPLUS_CMD, RL_CPLUSCMD_TXENB | RL_CPLUSCMD_RXENB | RL_CPLUSCMD_PCI_MRW);
    regWrite8(RL_COMMAND, RL_CMD_TX_ENB | RL_CMD_RX_ENB);
    regWrite32(RL_TXCFG, RL_TXCFG_CONFIG);

    fRxCfgShadow = RL_RXCFG_CONFIG | RL_RXCFG_RX_INDIV | RL_RXCFG_RX_BROAD;
    if (fPromiscuous)
        fRxCfgShadow |= RL_RXCFG_RX_ALLPHYS | RL_RXCFG_RX_MULTI;
    else if (fAllMulticast)
        fRxCfgShadow |= RL_RXCFG_RX_MULTI;
    regWrite32(RL_RXCFG, fRxCfgShadow);

    /* Lock config registers */
    regWrite8(RL_EECMD, RL_EEMODE_NORMAL);
    regWrite32(RL_MISSEDPKT, 0);
}

bool EdenRealtek8169::setupMedia(void)
{
    fMedia[kRLMediumAuto] = IONetworkMedium::medium(
        kIOMediumEthernetAuto, 0, 0, kRLMediumAuto);
    fMedia[kRLMedium10HD] = IONetworkMedium::medium(
        kIOMediumEthernet10BaseT | kIOMediumOptionHalfDuplex,
        10000000ULL, 0, kRLMedium10HD);
    fMedia[kRLMedium10FD] = IONetworkMedium::medium(
        kIOMediumEthernet10BaseT | kIOMediumOptionFullDuplex,
        10000000ULL, 0, kRLMedium10FD);
    fMedia[kRLMedium100HD] = IONetworkMedium::medium(
        kIOMediumEthernet100BaseTX | kIOMediumOptionHalfDuplex,
        100000000ULL, 0, kRLMedium100HD);
    fMedia[kRLMedium100FD] = IONetworkMedium::medium(
        kIOMediumEthernet100BaseTX | kIOMediumOptionFullDuplex,
        100000000ULL, 0, kRLMedium100FD);
    fMedia[kRLMedium1000FD] = IONetworkMedium::medium(
        kIOMediumEthernet1000BaseT | kIOMediumOptionFullDuplex,
        1000000000ULL, 0, kRLMedium1000FD);

    OSDictionary *dict = OSDictionary::withCapacity(kRLMediumCount);
    if (!dict)
        return false;
    for (int i = 0; i < kRLMediumCount; i++) {
        if (!fMedia[i] || !IONetworkMedium::addMedium(dict, fMedia[i])) {
            dict->release();
            return false;
        }
    }
    bool ok = publishMediumDictionary(dict);
    dict->release();
    if (ok)
        setSelectedMedium(fMedia[kRLMediumAuto]);
    return ok;
}

void EdenRealtek8169::updateLinkStatus(bool forceNotify)
{
    UInt8 st = regRead8(RL_PHYSTAT);
    bool up = (st & RL_PHYSTAT_LINK) != 0;
    bool fd = (st & RL_PHYSTAT_FDX) != 0;
    UInt32 speed = 0;
    IONetworkMedium *med = 0;

    if (up) {
        if (st & RL_PHYSTAT_1000MBPS) {
            speed = 1000;
            med = fMedia[kRLMedium1000FD];
        } else if (st & RL_PHYSTAT_100MBPS) {
            speed = 100;
            med = fd ? fMedia[kRLMedium100FD] : fMedia[kRLMedium100HD];
        } else {
            speed = 10;
            med = fd ? fMedia[kRLMedium10FD] : fMedia[kRLMedium10HD];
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
        IOLog("EdenRealtek8169: link up %u Mbps %s-duplex\n",
            (unsigned)speed, fd ? "full" : "half");
    } else {
        setLinkStatus(kIONetworkLinkValid, 0, 0);
        IOLog("EdenRealtek8169: link down\n");
    }
}

UInt32 EdenRealtek8169::pollRxLocked(void)
{
    UInt32 queued = 0;
    UInt32 budget = RL_RX_RING_SIZE;

    if (!fRxDesc || !fInterface)
        return 0;

    OSSynchronizeIO();
    while (budget--) {
        volatile struct rl_desc *d = &fRxDesc[fRxNext];
        UInt32 cmdstat = d->rl_cmdstat;
        if (cmdstat & RL_DESC_OWN)
            break;

        UInt32 idx = fRxNext;
        UInt32 totalLen = cmdstat & RL_RDESC_LEN_MASK;
        /* Strip 4-byte Ethernet FCS */
        if ((cmdstat & RL_DESC_FS) && (cmdstat & RL_DESC_LS) &&
            !(cmdstat & RL_RDESC_STAT_RXERRSUM) &&
            totalLen > 18 && totalLen <= RL_BUF_SIZE) {
            UInt32 frameLen = totalLen - 4;
            mbuf_t m = allocatePacket(frameLen);
            if (m) {
                if (mbuf_copyback(m, 0, frameLen, fRxBufPtr[idx], MBUF_DONTWAIT) == 0) {
                    fInterface->inputPacket(m, frameLen,
                        IONetworkInterface::kInputOptionQueuePacket, 0);
                    queued++;
                    fRxCount++;
                } else {
                    freePacket(m);
                }
            }
        }

        UInt32 refill = RL_DESC_OWN | (RL_BUF_SIZE & RL_RDESC_LEN_MASK);
        if (idx == RL_RX_RING_SIZE - 1)
            refill |= RL_DESC_EOR;
        d->rl_bufaddr_lo = (UInt32)(fRxBufPhys[idx] & 0xffffffffULL);
        d->rl_bufaddr_hi = (UInt32)(fRxBufPhys[idx] >> 32);
        d->rl_vlanctl = 0;
        OSSynchronizeIO();
        d->rl_cmdstat = refill;
        OSSynchronizeIO();

        fRxNext = (idx + 1) % RL_RX_RING_SIZE;
    }

    return queued;
}

UInt32 EdenRealtek8169::reclaimTxLocked(void)
{
    UInt32 freed = 0;
    if (!fTxDesc)
        return 0;

    OSSynchronizeIO();
    while (fTxClean != fTxTail) {
        volatile struct rl_desc *d = &fTxDesc[fTxClean];
        if (d->rl_cmdstat & RL_DESC_OWN)
            break;
        fTxClean = (fTxClean + 1) % RL_TX_RING_SIZE;
        freed++;
    }
    return freed;
}

bool EdenRealtek8169::drainQueues(void)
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

void EdenRealtek8169::interruptOccurred(OSObject *owner,
    IOInterruptEventSource *sender, int count)
{
    EdenRealtek8169 *me = OSDynamicCast(EdenRealtek8169, owner);
    (void)sender;
    (void)count;
    if (!me || !me->fStarted)
        return;

    UInt16 isr = me->regRead16(RL_ISR);
    if (isr == 0 || isr == 0xFFFF)
        return;
    me->regWrite16(RL_ISR, isr);

    if (isr & RL_ISR_LINKCHG)
        me->updateLinkStatus(false);
    while (me->drainQueues())
        ;
}

void EdenRealtek8169::timerFired(OSObject *owner, IOTimerEventSource *sender)
{
    EdenRealtek8169 *me = OSDynamicCast(EdenRealtek8169, owner);
    if (!me || !me->fStarted)
        return;

    me->updateLinkStatus(false);
    bool active = me->drainQueues();
    if (me->fIrqEnabled)
        sender->setTimeoutUS(RL_POLL_IRQ_US);
    else
        sender->setTimeoutUS(active ? RL_POLL_FAST_US : RL_POLL_IDLE_US);
}

IOReturn EdenRealtek8169::getHardwareAddress(IOEthernetAddress *addrP)
{
    if (!addrP)
        return kIOReturnBadArgument;
    bcopy(fMac, addrP->bytes, kIOEthernetAddressSize);
    return kIOReturnSuccess;
}

IOOutputQueue *EdenRealtek8169::createOutputQueue(void)
{
    return IOBasicOutputQueue::withTarget(this, RL_TX_RING_SIZE);
}

IOReturn EdenRealtek8169::selectMedium(const IONetworkMedium *medium)
{
    if (!medium)
        return kIOReturnBadArgument;
    setSelectedMedium(medium);
    return kIOReturnSuccess;
}

UInt32 EdenRealtek8169::outputPacket(mbuf_t m, void *param)
{
    (void)param;
    if (!m)
        return kIOReturnOutputDropped;
    if (!fStarted || !fEnabled || !fTxDesc) {
        freePacket(m);
        return kIOReturnOutputDropped;
    }

    size_t len = mbuf_pkthdr_len(m);
    if (len == 0 || len > RL_BUF_SIZE) {
        freePacket(m);
        return kIOReturnOutputDropped;
    }

    IOLockLock(fLock);
    reclaimTxLocked();

    UInt32 nextTail = (fTxTail + 1) % RL_TX_RING_SIZE;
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
    if (len < 60) {
        bzero(fTxBufPtr[idx] + len, 60 - len);
        len = 60;
    }

    UInt32 cmd = RL_DESC_OWN | RL_DESC_FS | RL_DESC_LS |
                 ((UInt32)len & RL_TDESC_LEN_MASK);
    if (idx == RL_TX_RING_SIZE - 1)
        cmd |= RL_DESC_EOR;

    volatile struct rl_desc *d = &fTxDesc[idx];
    d->rl_bufaddr_lo = (UInt32)(fTxBufPhys[idx] & 0xffffffffULL);
    d->rl_bufaddr_hi = (UInt32)(fTxBufPhys[idx] >> 32);
    d->rl_vlanctl = 0;
    OSSynchronizeIO();
    d->rl_cmdstat = cmd;
    OSSynchronizeIO();

    fTxTail = nextTail;
    regWrite8(RL_TXSTART, RL_TXSTART_START);
    fTxCount++;
    IOLockUnlock(fLock);

    freePacket(m);
    return kIOReturnOutputSuccess;
}

IOReturn EdenRealtek8169::enable(IONetworkInterface *interface)
{
    (void)interface;
    IOLockLock(fLock);
    fEnabled = true;
    regWrite8(RL_COMMAND, RL_CMD_TX_ENB | RL_CMD_RX_ENB);
    if (fIrqEnabled)
        regWrite16(RL_IMR, RL_INTRS);
    IOLockUnlock(fLock);

    updateLinkStatus(true);
    if (getOutputQueue())
        getOutputQueue()->start();
    return kIOReturnSuccess;
}

IOReturn EdenRealtek8169::disable(IONetworkInterface *interface)
{
    (void)interface;
    if (getOutputQueue())
        getOutputQueue()->stop();
    IOLockLock(fLock);
    fEnabled = false;
    regWrite16(RL_IMR, 0);
    regWrite8(RL_COMMAND, 0);
    IOLockUnlock(fLock);
    return kIOReturnSuccess;
}

IOReturn EdenRealtek8169::setPromiscuousMode(bool active)
{
    IOLockLock(fLock);
    fPromiscuous = active;
    if (active)
        fRxCfgShadow |= (RL_RXCFG_RX_ALLPHYS | RL_RXCFG_RX_MULTI);
    else {
        fRxCfgShadow &= ~RL_RXCFG_RX_ALLPHYS;
        if (!fAllMulticast)
            fRxCfgShadow &= ~RL_RXCFG_RX_MULTI;
    }
    if (fMmio)
        regWrite32(RL_RXCFG, fRxCfgShadow);
    IOLockUnlock(fLock);
    return kIOReturnSuccess;
}

IOReturn EdenRealtek8169::setMulticastMode(bool active)
{
    IOLockLock(fLock);
    fAllMulticast = active;
    if (active || fPromiscuous)
        fRxCfgShadow |= RL_RXCFG_RX_MULTI;
    else
        fRxCfgShadow &= ~RL_RXCFG_RX_MULTI;
    if (fMmio)
        regWrite32(RL_RXCFG, fRxCfgShadow);
    IOLockUnlock(fLock);
    return kIOReturnSuccess;
}

IOReturn EdenRealtek8169::setMulticastList(IOEthernetAddress *addrs, UInt32 count)
{
    UInt32 hashes[2] = { 0, 0 };
    if (addrs && count > 0) {
        for (UInt32 i = 0; i < count; i++) {
            UInt32 h = etherCrc32Be(addrs[i].bytes, kIOEthernetAddressSize) >> 26;
            if (h < 32)
                hashes[0] |= (1U << h);
            else
                hashes[1] |= (1U << (h - 32));
        }
    }

    IOLockLock(fLock);
    if (fMmio) {
        if (fIsPcie) {
            /* PCIe RTL8168/8111/8136 byte-swap and swap MAR0/MAR4 per BSD if_re */
            regWrite32(RL_MAR0, bswap32(hashes[1]));
            regWrite32(RL_MAR4, bswap32(hashes[0]));
        } else {
            regWrite32(RL_MAR0, hashes[0]);
            regWrite32(RL_MAR4, hashes[1]);
        }
    }
    IOLockUnlock(fLock);
    return kIOReturnSuccess;
}

bool EdenRealtek8169::start(IOService *provider)
{
    if (!super::start(provider))
        return false;

    fProvider = OSDynamicCast(IOPCIDevice, provider);
    if (!fProvider) {
        IOLog("EdenRealtek8169: provider is not IOPCIDevice\n");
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

    fBarMap = mapMmioBar(fProvider);
    if (!fBarMap) {
        IOLog("EdenRealtek8169: failed to map MMIO BAR (pci %04x:%04x)\n",
            (unsigned)fVendorId, (unsigned)fDeviceId);
        return false;
    }
    fMmio = (volatile UInt8 *)fBarMap->getVirtualAddress();
    fHwRev = regRead32(RL_TXCFG) & RL_TXCFG_HWREV_MASK;

    resetHardware();
    readMacAddress();

    if (!setupRxRing() || !setupTxRing()) {
        IOLog("EdenRealtek8169: DMA ring allocation failed\n");
        freeRings();
        return false;
    }

    programHardware();

    if (!setupMedia()) {
        IOLog("EdenRealtek8169: setupMedia failed\n");
        freeRings();
        return false;
    }

    if (!attachInterface(&fInterface)) {
        IOLog("EdenRealtek8169: attachInterface failed\n");
        freeRings();
        return false;
    }

    fWorkLoop = IOWorkLoop::workLoop();
    fTimer = IOTimerEventSource::timerEventSource(this,
        (IOTimerEventSource::Action)EdenRealtek8169::timerFired);
    if (!fWorkLoop || !fTimer ||
        fWorkLoop->addEventSource(fTimer) != kIOReturnSuccess) {
        IOLog("EdenRealtek8169: workLoop/timer setup failed\n");
        return false;
    }

    fInterrupt = IOInterruptEventSource::interruptEventSource(
        this, EdenRealtek8169::interruptOccurred, fProvider, 0);
    if (fInterrupt && fWorkLoop->addEventSource(fInterrupt) == kIOReturnSuccess) {
        fInterrupt->enable();
        regWrite16(RL_IMR, RL_INTRS);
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
    fTimer->setTimeoutUS(fIrqEnabled ? RL_POLL_IRQ_US : RL_POLL_IDLE_US);

    IOLog("EdenRealtek8169: ready pci=%04x:%04x hwrev=0x%08x mac=%02x:%02x:%02x:%02x:%02x:%02x "
          "link=%d speed=%u irq=%d\n",
        (unsigned)fVendorId, (unsigned)fDeviceId, (unsigned)fHwRev,
        fMac[0], fMac[1], fMac[2], fMac[3], fMac[4], fMac[5],
        (int)fLinkUp, (unsigned)fLinkSpeed, (int)fIrqEnabled);
    return true;
}

void EdenRealtek8169::stop(IOService *provider)
{
    fStarted = false;
    fEnabled = false;

    if (fMmio) {
        regWrite16(RL_IMR, 0);
        regWrite16(RL_ISR, 0xFFFF);
        regWrite8(RL_COMMAND, 0);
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
    for (int i = 0; i < kRLMediumCount; i++) {
        if (fMedia[i]) {
            fMedia[i]->release();
            fMedia[i] = 0;
        }
    }
    freeRings();
    if (fBarMap) {
        fBarMap->release();
        fBarMap = 0;
    }
    fMmio = 0;
    super::stop(provider);
}

void EdenRealtek8169::free(void)
{
    if (fLock) {
        IOLockFree(fLock);
        fLock = 0;
    }
    super::free();
}

#undef super
