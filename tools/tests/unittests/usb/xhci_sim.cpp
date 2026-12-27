// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
#include "xhci_sim.h"
#include <string.h>
#include <stdio.h>
#include <chrono>

static constexpr uint32_t kDbIdle = 0xFFFFFFFFU;

static XHCISim *gActiveSim = nullptr;

static uint32_t rd32le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void wr32le(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static void simDmaAllocThunk(void *ptr, size_t len) {
    if (gActiveSim)
        gActiveSim->onDmaAlloc(ptr, len);
}

static void simDmaFreeThunk(void *ptr, size_t len) {
    if (gActiveSim)
        gActiveSim->onDmaFree(ptr, len);
}

static void simLogSyncThunk(void) {
    if (gActiveSim)
        gActiveSim->syncPorts();
}

XHCISim::XHCISim(uint16_t btIntrMaxPkt, bool enableHidPort1, bool enableBulkOnlyPort2,
                 bool enableMscPort2, bool enableHubPort3)
    : fBtIntrMaxPkt(btIntrMaxPkt), fEnableHidPort1(enableHidPort1),
      fEnableBulkOnlyPort2(enableBulkOnlyPort2), fEnableMscPort2(enableMscPort2),
      fEnableHubPort3(enableHubPort3) {
    if (fEnableHubPort3) {
        SimHubInfo rootHub;
        rootHub.numPorts = 4;
        fHubs[0] = rootHub;
    }
    memset(fBar, 0, sizeof(fBar));
    initRegisters();
}

XHCISim::~XHCISim() {
    stop();
}

uint32_t XHCISim::regRead32(uint32_t off) const {
    return __atomic_load_n((const volatile uint32_t *)(fBar + off), __ATOMIC_ACQUIRE);
}

void XHCISim::regWrite32(uint32_t off, uint32_t v) {
    __atomic_store_n((volatile uint32_t *)(fBar + off), v, __ATOMIC_RELEASE);
}

uint64_t XHCISim::regRead64(uint32_t off) const {
    uint32_t lo = regRead32(off);
    uint32_t hi = regRead32(off + 4);
    return ((uint64_t)hi << 32) | lo;
}

void XHCISim::regWrite64(uint32_t off, uint64_t v) {
    regWrite32(off, (uint32_t)v);
    regWrite32(off + 4, (uint32_t)(v >> 32));
}

uint32_t XHCISim::dbExchange(uint32_t slot, uint32_t newVal) {
    return __atomic_exchange_n((volatile uint32_t *)(fBar + kDbOff + slot * 4), newVal,
                               __ATOMIC_ACQ_REL);
}

void XHCISim::initRegisters() {
    memset(fBar, 0, sizeof(fBar));
    /* Capability registers */
    fBar[XHCI_CAPLENGTH] = (uint8_t)kCapLen;
    *(uint16_t *)(fBar + XHCI_HCIVERSION) = 0x0110;
    /* MaxSlots=32, MaxIntrs=1, MaxPorts=4 */
    regWrite32(XHCI_HCSPARAMS1, (kMaxPorts << 24) | (1U << 8) | kMaxSlots);
    regWrite32(XHCI_HCSPARAMS2, (1U << 4)); /* ERSTMax=1, MaxScratchpad=0 */
    regWrite32(XHCI_HCCPARAMS1, 1U);        /* AC64=1, CSZ=0 (32B contexts), xECP=0 */
    regWrite32(XHCI_DBOFF, kDbOff);
    regWrite32(XHCI_RTSOFF, kRtOff);

    /* Operational registers */
    regWrite32(kCapLen + XHCI_USBCMD, 0);
    regWrite32(kCapLen + XHCI_USBSTS, XHCI_USBSTS_HCH);
    regWrite32(kCapLen + XHCI_PAGESIZE, 1U);

    /* Root hub ports:
     * Port 0: Bluetooth-shaped HS device (speed=3, CCS=1, PP=1)
     * Port 1: Optional HID keyboard FS device (speed=1, CCS=1, PP=1)
     * Port 2: Optional bulk-only (no interrupt EP) HS device (speed=3, CCS=1) */
    uint32_t p0 = XHCI_PORTSC_CCS | XHCI_PORTSC_PP | (3U << 10);
    uint32_t p1 =
        fEnableHidPort1 ? (XHCI_PORTSC_CCS | XHCI_PORTSC_PP | (1U << 10)) : XHCI_PORTSC_PP;
    uint32_t p2 = (fEnableBulkOnlyPort2 || fEnableMscPort2)
                      ? (XHCI_PORTSC_CCS | XHCI_PORTSC_PP | (3U << 10))
                      : XHCI_PORTSC_PP;
    uint32_t p3 =
        fEnableHubPort3 ? (XHCI_PORTSC_CCS | XHCI_PORTSC_PP | (3U << 10)) : XHCI_PORTSC_PP;
    uint32_t initPorts[kMaxPorts] = {p0, p1, p2, p3};
    for (uint32_t p = 0; p < kMaxPorts; p++) {
        uint32_t off = kCapLen + XHCI_PORTREGS_BASE + p * XHCI_PORTREGS_SIZE + XHCI_PORTSC;
        fPortLogical[p] = initPorts[p];
        fPortLastBar[p] = initPorts[p];
        regWrite32(off, initPorts[p]);
    }

    /* Doorbells initialized to idle sentinel */
    for (uint32_t s = 0; s <= kMaxSlots; s++) {
        regWrite32(kDbOff + s * 4, kDbIdle);
    }
}

void XHCISim::attachToPCI(IOPCIDevice *pci) {
    fPci = pci;
    if (fPci) {
        fPci->setBar0Memory(fBar, kBarSize);
        fPci->setConfigIds(0x1B36, 0x000D, 0x0C0330);
    }
}

void XHCISim::start() {
    if (fRunning.load())
        return;
    gActiveSim = this;
    HostDmaSetHooks(simDmaAllocThunk, simDmaFreeThunk);
    HostSetLogSyncHook(simLogSyncThunk);
    fRunning.store(true, std::memory_order_release);
    fThread = std::thread(&XHCISim::controllerLoop, this);
}

void XHCISim::stop() {
    if (!fRunning.load())
        return;
    fRunning.store(false, std::memory_order_release);
    HostSetLogSyncHook(nullptr);
    {
        std::lock_guard<std::mutex> lk(fMtx);
        for (uint32_t s = 1; s <= kMaxSlots; s++) {
            for (uint32_t d = 1; d < 32; d++) {
                fSlots[s].ep[d].cancelRequested = true;
                fSlots[s].ep[d].releaseHeld = true;
            }
        }
    }
    fCv.notify_all();
    if (fThread.joinable())
        fThread.join();
    if (gActiveSim == this) {
        HostDmaSetHooks(nullptr, nullptr);
        gActiveSim = nullptr;
    }
}

void XHCISim::onDmaAlloc(void *ptr, size_t len) {
    std::lock_guard<std::mutex> lk(fMtx);
    uint64_t addr = (uint64_t)(uintptr_t)ptr;
    fLiveDma[addr] = len;
    recordTraceLocked(TRACE_DMA_ALLOC, 0, 0, addr, len, 0, false);
}

void XHCISim::onDmaFree(void *ptr, size_t len) {
    std::lock_guard<std::mutex> lk(fMtx);
    uint64_t addr = (uint64_t)(uintptr_t)ptr;
    fLiveDma.erase(addr);
    recordTraceLocked(TRACE_DMA_FREE, 0, 0, addr, len, 0, false);
}

void XHCISim::recordTraceLocked(SimTraceKind kind, uint32_t slotId, uint32_t dci, uint64_t addr,
                                uint64_t len, uint8_t cc, bool wasFreed) {
    SimTraceEntry e{};
    e.seq = fTraceSeq++;
    e.kind = kind;
    e.slotId = slotId;
    e.dci = dci;
    e.addr = addr;
    e.len = len;
    e.cc = cc;
    e.wasFreed = wasFreed;
    fTrace.push_back(e);
}

void XHCISim::enqueueReply(uint32_t slotId, uint32_t dci, const XHCISimReply &reply) {
    std::lock_guard<std::mutex> lk(fMtx);
    if (slotId >= 1 && slotId <= kMaxSlots && dci >= 1 && dci < 32) {
        fSlots[slotId].ep[dci].replies.push_back(reply);
    }
    fCv.notify_all();
}

void XHCISim::clearReplies(uint32_t slotId, uint32_t dci) {
    std::lock_guard<std::mutex> lk(fMtx);
    if (slotId >= 1 && slotId <= kMaxSlots && dci >= 1 && dci < 32) {
        SimEndpoint &ep = fSlots[slotId].ep[dci];
        ep.replies.clear();
        ep.pendingDevFifo.clear();
        ep.streamActive = false;
        ep.streamSentOffset = 0;
        ep.nextPacketNs = 0;
        ep.curTdHeadPhys = 0;
        ep.curTdBytesCopied = 0;
        ep.curTdStopTrbPhys = 0;
        ep.curTdStopTrbResidual = 0;
        ep.curTdStopShortCC = false;
    }
}

bool XHCISim::waitUntilInFlight(uint32_t slotId, uint32_t dci, uint32_t timeoutMs) {
    std::unique_lock<std::mutex> lk(fMtx);
    auto pred = [&]() {
        if (slotId < 1 || slotId > kMaxSlots || dci < 1 || dci >= 32)
            return false;
        return fSlots[slotId].ep[dci].inFlight;
    };
    return fCv.wait_for(lk, std::chrono::milliseconds(timeoutMs), pred);
}

void XHCISim::releaseHeldTransfer(uint32_t slotId, uint32_t dci) {
    {
        std::lock_guard<std::mutex> lk(fMtx);
        if (slotId >= 1 && slotId <= kMaxSlots && dci >= 1 && dci < 32) {
            fSlots[slotId].ep[dci].releaseHeld = true;
        }
    }
    fCv.notify_all();
}

void XHCISim::setPerformRawDmaOnFreed(bool enable) {
    fPerformRawDmaOnFreed.store(enable, std::memory_order_release);
}

void XHCISim::setSingleShortPacketEvent(bool enable) {
    fSingleShortPacketEvent.store(enable, std::memory_order_release);
}

void XHCISim::setDropStopEp(uint32_t slotId, uint32_t dci, bool drop) {
    std::lock_guard<std::mutex> lk(fMtx);
    if (slotId >= 1 && slotId <= kMaxSlots && dci >= 1 && dci < 32)
        fSlots[slotId].ep[dci].dropStopEp = drop;
}

void XHCISim::setDropResetEp(uint32_t slotId, uint32_t dci, bool drop) {
    std::lock_guard<std::mutex> lk(fMtx);
    if (slotId >= 1 && slotId <= kMaxSlots && dci >= 1 && dci < 32)
        fSlots[slotId].ep[dci].dropResetEp = drop;
}

void XHCISim::forceEndpointHalted(uint32_t slotId, uint32_t dci) {
    std::lock_guard<std::mutex> lk(fMtx);
    if (slotId >= 1 && slotId <= kMaxSlots && dci >= 1 && dci < 32) {
        fSlots[slotId].ep[dci].state = EP_HALTED;
        updateDeviceContextEpStateLocked(slotId, dci, EP_HALTED);
    }
}

void XHCISim::setHoldResetEp(uint32_t slotId, uint32_t dci) {
    std::lock_guard<std::mutex> lk(fMtx);
    fHoldResetEp = true;
    fResetEpHeld = false;
    fReleaseHeldResetEp = false;
    fHoldResetSlot = slotId;
    fHoldResetDci = dci;
}

bool XHCISim::waitUntilResetEpHeld(uint32_t timeoutMs) {
    std::unique_lock<std::mutex> lk(fMtx);
    return fCv.wait_for(lk, std::chrono::milliseconds(timeoutMs), [&]() { return fResetEpHeld; });
}

void XHCISim::releaseHeldResetEp() {
    {
        std::lock_guard<std::mutex> lk(fMtx);
        if (fResetEpHeld)
            fReleaseHeldResetEp = true;
    }
    fCv.notify_all();
}

bool XHCISim::botNextInLocked(uint32_t slotId, std::vector<uint8_t> &out) {
    SimBot &b = fSlots[slotId].bot;
    if (b.state == 1) {
        out = b.data;
        b.data.clear();
        b.state = 3;
        return true;
    }
    if (b.state == 3) {
        out.assign(13, 0);
        wr32le(out.data(), 0x53425355U); /* "USBS" CSW signature */
        wr32le(out.data() + 4, b.tag);
        wr32le(out.data() + 8, 0);
        out[12] = 0; /* command passed */
        b.state = 0;
        b.tag = 0;
        b.dataLen = 0;
        b.dataIn = false;
        return true;
    }
    return false;
}

void XHCISim::botHandleOutLocked(uint32_t slotId, const std::vector<uint8_t> &out) {
    SimBot &b = fSlots[slotId].bot;
    if (b.state == 0) {
        if (out.size() < 31 || rd32le(out.data()) != 0x43425355U)
            return;
        b.tag = rd32le(out.data() + 4);
        b.dataLen = rd32le(out.data() + 8);
        b.dataIn = (out[12] & 0x80) != 0;
        uint8_t op = out[15];
        uint8_t cbLen = out[14] & 0x1F;
        uint64_t lba = 0;
        uint32_t nblks = 0;
        if (cbLen >= 10 && out.size() >= 24) {
            lba = ((uint64_t)out[17] << 24) | ((uint64_t)out[18] << 16) | ((uint64_t)out[19] << 8) |
                  out[20];
            nblks = ((uint32_t)out[22] << 8) | out[23];
        }
        if (b.dataLen == 0) {
            b.state = 3;
        } else if (b.dataIn) {
            b.data.assign(b.dataLen, 0);
            if (op == 0x12 && b.data.size() >= 36) { /* INQUIRY */
                b.data[0] = 0;
                b.data[1] = 0x80;
                b.data[2] = 5;
                b.data[3] = 2;
                b.data[4] = 31;
                memcpy(b.data.data() + 8, "QEMU    ", 8);
                memcpy(b.data.data() + 16, "QEMU HARDDISK   ", 16);
            } else if (op == 0x25 && b.data.size() >= 8) { /* READ CAPACITY(10) */
                uint32_t last = (b.blocks > 0) ? (b.blocks - 1) : 0;
                b.data[0] = (uint8_t)(last >> 24);
                b.data[1] = (uint8_t)(last >> 16);
                b.data[2] = (uint8_t)(last >> 8);
                b.data[3] = (uint8_t)last;
                b.data[4] = 0;
                b.data[5] = 0;
                b.data[6] = 2;
                b.data[7] = 0;
            } else if (op == 0x28) { /* READ(10) */
                for (size_t i = 0; i < b.data.size(); i++)
                    b.data[i] = (uint8_t)(((lba * 512ULL + i) * 31ULL + 7ULL) & 0xFFULL);
            }
            b.state = 1;
        } else {
            b.state = 2; /* expect data-out TD next */
        }
    } else if (b.state == 2) {
        b.state = 3; /* data-out received; CSW ready */
    }
}

void XHCISim::processPendingResetRelease() {
    uint32_t slotId = 0, dci = 0;
    uint64_t trbPhys = 0;
    {
        std::lock_guard<std::mutex> lk(fMtx);
        if (!fResetEpHeld || !fReleaseHeldResetEp)
            return;
        fResetEpHeld = false;
        fReleaseHeldResetEp = false;
        slotId = fHeldResetSlot;
        dci = fHeldResetDci;
        trbPhys = fHeldResetTrbPhys;
        if (slotId >= 1 && slotId <= kMaxSlots && dci >= 1 && dci < 32) {
            SimEndpoint &ep = fSlots[slotId].ep[dci];
            ep.state = EP_STOPPED;
            ep.cancelRequested = true;
            ep.inFlight = false;
            ep.timerArmed = false;
            ep.curTdHeadPhys = 0;
            ep.curTdBytesCopied = 0;
            updateDeviceContextEpStateLocked(slotId, dci, EP_STOPPED);
        }
    }
    fCv.notify_all();
    postEvent(trbPhys, (uint32_t)TRB_CC_SUCCESS << 24,
              TRB_SET_TYPE(TRB_TYPE_CMD_COMPLETION) | TRB_SET_SLOT(slotId));
}

bool XHCISim::isDmaLive(uint64_t addr) const {
    std::lock_guard<std::mutex> lk(fMtx);
    for (const auto &kv : fLiveDma) {
        if (addr >= kv.first && addr < (kv.first + kv.second))
            return true;
    }
    return false;
}

void XHCISim::updateDeviceContextEpStateLocked(uint32_t slotId, uint32_t dci, EpState st) {
    if (slotId < 1 || slotId > kMaxSlots || dci < 1 || dci >= 32)
        return;
    uint64_t dcbaa = regRead64(kCapLen + XHCI_DCBAAP) & ~0x3FULL;
    if (!dcbaa)
        return;
    uint64_t dcPhys = ((const volatile uint64_t *)(uintptr_t)dcbaa)[slotId];
    if (!dcPhys)
        return;
    XHCIDeviceContext *dc = (XHCIDeviceContext *)(uintptr_t)dcPhys;
    dc->ep[dci - 1].dword0 = (dc->ep[dci - 1].dword0 & ~0x7U) | ((uint32_t)st & 0x7U);
}

uint32_t XHCISim::slotIdForPort(uint8_t port0based) const {
    std::lock_guard<std::mutex> lk(fMtx);
    for (uint32_t s = 1; s <= kMaxSlots; s++) {
        if (fSlots[s].enabled && fSlots[s].rootPort0 == port0based && fSlots[s].routeString == 0)
            return s;
    }
    return 0;
}

uint32_t XHCISim::endpointState(uint32_t slotId, uint32_t dci) const {
    std::lock_guard<std::mutex> lk(fMtx);
    if (slotId < 1 || slotId > kMaxSlots || dci < 1 || dci >= 32)
        return EP_DISABLED;
    return fSlots[slotId].ep[dci].state;
}

uint32_t XHCISim::lastTrbLength(uint32_t slotId, uint32_t dci) const {
    std::lock_guard<std::mutex> lk(fMtx);
    if (slotId < 1 || slotId > kMaxSlots || dci < 1 || dci >= 32)
        return 0;
    return fSlots[slotId].ep[dci].lastTrbLen;
}

uint64_t XHCISim::lastTrbParam(uint32_t slotId, uint32_t dci) const {
    std::lock_guard<std::mutex> lk(fMtx);
    if (slotId < 1 || slotId > kMaxSlots || dci < 1 || dci >= 32)
        return 0;
    return fSlots[slotId].ep[dci].lastTrbParam;
}

uint32_t XHCISim::dmaAfterFreeCount() const {
    return fDmaAfterFreeCount.load(std::memory_order_acquire);
}

std::vector<SimTraceEntry> XHCISim::snapshotTrace() const {
    std::lock_guard<std::mutex> lk(fMtx);
    return fTrace;
}

void XHCISim::clearTrace() {
    std::lock_guard<std::mutex> lk(fMtx);
    fTrace.clear();
}

std::vector<RecordedOutTransfer> XHCISim::takeRecordedOutTransfers() {
    std::lock_guard<std::mutex> lk(fMtx);
    std::vector<RecordedOutTransfer> res;
    res.swap(fOutTransfers);
    return res;
}

void XHCISim::handleReset() {
    std::lock_guard<std::mutex> lk(fMtx);
    fCmdDeq = 0;
    fCmdCCS = 1;
    fCmdRingArmed = false;
    fEventRingBase = 0;
    fEventRingSize = 0;
    fEventEnqueue = 0;
    fEventPCS = 1;
    for (uint32_t s = 1; s <= kMaxSlots; s++) {
        fSlots[s] = SimSlot{};
    }
    initRegisters();
    /* HCRST cleared, HCH=1, CNR=0 */
    regWrite32(kCapLen + XHCI_USBCMD, 0);
    regWrite32(kCapLen + XHCI_USBSTS, XHCI_USBSTS_HCH);
}

void XHCISim::syncPorts() {
    checkPorts();
}

void XHCISim::clearPortCCS(uint8_t port0based) {
    if (port0based >= kMaxPorts)
        return;
    uint32_t off = kCapLen + XHCI_PORTREGS_BASE + port0based * XHCI_PORTREGS_SIZE + XHCI_PORTSC;
    {
        std::lock_guard<std::mutex> lk(fPortMtx);
        fPortLogical[port0based] &= ~XHCI_PORTSC_CCS;
        fPortLastBar[port0based] = fPortLogical[port0based];
        regWrite32(off, fPortLogical[port0based]);
    }
}

void XHCISim::setPortCCS(uint8_t port0based) {
    if (port0based >= kMaxPorts)
        return;
    uint32_t off = kCapLen + XHCI_PORTREGS_BASE + port0based * XHCI_PORTREGS_SIZE + XHCI_PORTSC;
    {
        std::lock_guard<std::mutex> lk(fPortMtx);
        fPortLogical[port0based] |= XHCI_PORTSC_CCS;
        fPortLastBar[port0based] = fPortLogical[port0based];
        regWrite32(off, fPortLogical[port0based]);
    }
}

uint32_t XHCISim::hubChildRoute(uint32_t hubRoute, uint8_t port1based) {
    for (int nib = 0; nib < 5; nib++) {
        if (((hubRoute >> (nib * 4)) & 0xF) == 0)
            return hubRoute | ((uint32_t)(port1based & 0xF) << (nib * 4));
    }
    return 0;
}

void XHCISim::hubAttachMsc(uint32_t hubRoute, uint8_t port1based, uint32_t blocks) {
    std::lock_guard<std::mutex> lk(fMtx);
    auto it = fHubs.find(hubRoute);
    if (it == fHubs.end() || port1based < 1 || port1based > it->second.numPorts)
        return;
    SimHubPort &p = it->second.ports[port1based];
    p.deviceKind = HUB_DEV_MSC;
    p.blocks = blocks;
    p.connected = true;
    p.enabled = false;
    p.changeBits |= 0x0001; /* C_PORT_CONNECTION */
}

void XHCISim::hubAttachHub(uint32_t hubRoute, uint8_t port1based, uint8_t numPorts,
                           bool superSpeed) {
    std::lock_guard<std::mutex> lk(fMtx);
    auto it = fHubs.find(hubRoute);
    if (it == fHubs.end() || port1based < 1 || port1based > it->second.numPorts)
        return;
    SimHubPort &p = it->second.ports[port1based];
    p.deviceKind = HUB_DEV_HUB;
    p.connected = true;
    p.enabled = false;
    p.changeBits |= 0x0001;
    uint32_t childRoute = hubChildRoute(hubRoute, port1based);
    if (!childRoute || numPorts == 0 || numPorts > 32)
        return;
    SimHubInfo child;
    child.numPorts = numPorts;
    child.superSpeed = superSpeed;
    fHubs[childRoute] = child;
}

void XHCISim::hubReplaceMsc(uint32_t hubRoute, uint8_t port1based, uint32_t blocks) {
    {
        std::lock_guard<std::mutex> lk(fMtx);
        auto it = fHubs.find(hubRoute);
        if (it == fHubs.end() || port1based < 1 || port1based > it->second.numPorts)
            return;
        SimHubPort &p = it->second.ports[port1based];
        p.deviceKind = HUB_DEV_MSC;
        p.blocks = blocks;
        p.connected = true;
        p.enabled = false;
        p.changeBits |= 0x0001; /* C_PORT_CONNECTION */
    }
    fCv.notify_all();
}

void XHCISim::setRootHubSuperSpeed(bool superSpeed) {
    std::lock_guard<std::mutex> lk(fMtx);
    auto it = fHubs.find(0);
    if (it != fHubs.end())
        it->second.superSpeed = superSpeed;
}

void XHCISim::hubSetConnected(uint32_t hubRoute, uint8_t port1based, bool connected) {
    {
        std::lock_guard<std::mutex> lk(fMtx);
        auto it = fHubs.find(hubRoute);
        if (it == fHubs.end() || port1based < 1 || port1based > it->second.numPorts)
            return;
        SimHubPort &p = it->second.ports[port1based];
        if (p.deviceKind == HUB_DEV_NONE || p.connected == connected)
            return;
        p.connected = connected;
        p.enabled = false;
        p.changeBits |= 0x0001; /* C_PORT_CONNECTION */
    }
    fCv.notify_all();
}

void XHCISim::hubSetPortChanges(uint32_t hubRoute, uint8_t port1based, uint16_t changeBits) {
    {
        std::lock_guard<std::mutex> lk(fMtx);
        auto it = fHubs.find(hubRoute);
        if (it == fHubs.end() || port1based < 1 || port1based > it->second.numPorts)
            return;
        it->second.ports[port1based].changeBits |= changeBits;
    }
    fCv.notify_all();
}

void XHCISim::hubSetHubChanges(uint32_t hubRoute, uint8_t changeBits) {
    {
        std::lock_guard<std::mutex> lk(fMtx);
        auto it = fHubs.find(hubRoute);
        if (it == fHubs.end())
            return;
        it->second.hubChangeBits |= changeBits;
    }
    fCv.notify_all();
}

void XHCISim::setFailEnumeration(uint32_t route, int attempts) {
    std::lock_guard<std::mutex> lk(fMtx);
    if (attempts <= 0) {
        fFailEnumRoute = 0xFFFFFFFFU;
        fFailEnumRootPort = -1;
        fFailEnumRemaining = 0;
        return;
    }
    fFailEnumRoute = route;
    fFailEnumRootPort = -1;
    fFailEnumRemaining = attempts;
    fFailEnumTriggered.store(0, std::memory_order_release);
}

void XHCISim::setFailEnumerationOnRootPort(uint8_t port0based, int attempts) {
    std::lock_guard<std::mutex> lk(fMtx);
    if (attempts <= 0) {
        fFailEnumRoute = 0xFFFFFFFFU;
        fFailEnumRootPort = -1;
        fFailEnumRemaining = 0;
        return;
    }
    fFailEnumRoute = 0xFFFFFFFFU;
    fFailEnumRootPort = (int)port0based;
    fFailEnumRemaining = attempts;
    fFailEnumTriggered.store(0, std::memory_order_release);
}

uint32_t XHCISim::failedEnumerationAttempts() const {
    return fFailEnumTriggered.load(std::memory_order_acquire);
}

uint16_t XHCISim::hubPortChangeBits(uint32_t hubRoute, uint8_t port1based) const {
    std::lock_guard<std::mutex> lk(fMtx);
    auto it = fHubs.find(hubRoute);
    if (it == fHubs.end() || port1based < 1 || port1based > it->second.numPorts)
        return 0;
    return it->second.ports[port1based].changeBits;
}

uint8_t XHCISim::hubHubChangeBits(uint32_t hubRoute) const {
    std::lock_guard<std::mutex> lk(fMtx);
    auto it = fHubs.find(hubRoute);
    if (it == fHubs.end())
        return 0;
    return it->second.hubChangeBits;
}

uint32_t XHCISim::hubClearPortFeatureCount(uint32_t hubRoute, uint8_t port1based,
                                           uint16_t feature) const {
    std::lock_guard<std::mutex> lk(fMtx);
    auto it = fHubs.find(hubRoute);
    if (it == fHubs.end() || port1based < 1 || port1based > it->second.numPorts || feature >= 32)
        return 0;
    return it->second.ports[port1based].clearFeatureCounts[feature];
}

uint32_t XHCISim::hubClearHubFeatureCount(uint32_t hubRoute, uint16_t feature) const {
    std::lock_guard<std::mutex> lk(fMtx);
    auto it = fHubs.find(hubRoute);
    if (it == fHubs.end() || feature >= 32)
        return 0;
    return it->second.hubClearFeatureCounts[feature];
}

uint32_t XHCISim::hubGetHubStatusCount(uint32_t hubRoute) const {
    std::lock_guard<std::mutex> lk(fMtx);
    auto it = fHubs.find(hubRoute);
    if (it == fHubs.end())
        return 0;
    return it->second.hubGetStatusCount;
}

uint32_t XHCISim::hubStatusEventCount(uint32_t hubRoute) const {
    std::lock_guard<std::mutex> lk(fMtx);
    auto it = fHubs.find(hubRoute);
    if (it == fHubs.end())
        return 0;
    return it->second.statusEvents;
}

uint32_t XHCISim::slotIdForPortRoute(uint8_t port0based, uint32_t route) const {
    std::lock_guard<std::mutex> lk(fMtx);
    for (uint32_t s = 1; s <= kMaxSlots; s++) {
        if (fSlots[s].enabled && fSlots[s].rootPort0 == port0based &&
            fSlots[s].routeString == route)
            return s;
    }
    return 0;
}

uint32_t XHCISim::hubPortStatusRequestCount() const {
    return fHubPortStatusRequests.load(std::memory_order_acquire);
}

uint8_t XHCISim::deviceKindForSlotLocked(uint32_t slotId) const {
    if (slotId < 1 || slotId > kMaxSlots || !fSlots[slotId].enabled)
        return HUB_DEV_NONE;
    uint8_t port0 = fSlots[slotId].rootPort0;
    uint32_t route = fSlots[slotId].routeString;
    if (port0 == 3 && fEnableHubPort3) {
        auto hit = fHubs.find(route);
        if (hit != fHubs.end())
            return hit->second.superSpeed ? HUB_DEV_HUB_SS : HUB_DEV_HUB;
        int hi = -1;
        for (int nib = 0; nib < 5; nib++) {
            if (((route >> (nib * 4)) & 0xF) != 0)
                hi = nib;
        }
        if (hi < 0)
            return HUB_DEV_NONE;
        uint8_t port = (uint8_t)((route >> (hi * 4)) & 0xF);
        uint32_t parentRoute = route & ~(0xFU << (hi * 4));
        auto it = fHubs.find(parentRoute);
        if (it == fHubs.end() || port < 1 || port > it->second.numPorts)
            return HUB_DEV_NONE;
        return it->second.ports[port].deviceKind;
    }
    if (port0 == 0)
        return HUB_DEV_BT;
    if (port0 == 1)
        return fEnableHidPort1 ? HUB_DEV_HID : HUB_DEV_NONE;
    if (port0 == 2)
        return fEnableMscPort2 ? HUB_DEV_MSC : (fEnableBulkOnlyPort2 ? HUB_DEV_BULK : HUB_DEV_NONE);
    return HUB_DEV_NONE;
}

uint32_t XHCISim::mscBlocksForRouteLocked(uint32_t route) const {
    if (route == 0)
        return 4096;
    int hi = -1;
    for (int nib = 0; nib < 5; nib++) {
        if (((route >> (nib * 4)) & 0xF) != 0)
            hi = nib;
    }
    if (hi < 0)
        return 4096;
    uint8_t port = (uint8_t)((route >> (hi * 4)) & 0xF);
    uint32_t parentRoute = route & ~(0xFU << (hi * 4));
    auto it = fHubs.find(parentRoute);
    if (it == fHubs.end() || port < 1 || port > it->second.numPorts)
        return 4096;
    return it->second.ports[port].blocks;
}

uint32_t XHCISim::hubChangeBitmapLocked(uint32_t hubRoute) const {
    auto it = fHubs.find(hubRoute);
    if (it == fHubs.end())
        return 0;
    uint32_t bitmap = 0;
    if (it->second.hubChangeBits != 0)
        bitmap |= 1U; /* hub-local status change (bitmap bit 0) */
    for (uint8_t p = 1; p <= it->second.numPorts; p++) {
        if (it->second.ports[p].changeBits != 0)
            bitmap |= (1U << p);
    }
    return bitmap;
}

void XHCISim::setDropDisableSlot(bool drop) {
    fDropDisableSlot.store(drop, std::memory_order_release);
}

uint64_t XHCISim::deviceContextPhys(uint32_t slotId) const {
    std::lock_guard<std::mutex> lk(fMtx);
    if (slotId < 1 || slotId > kMaxSlots)
        return 0;
    return fSlotDcPhys[slotId];
}

void XHCISim::checkPorts() {
    std::lock_guard<std::mutex> lk(fPortMtx);
    for (uint32_t p = 0; p < kMaxPorts; p++) {
        uint32_t off = kCapLen + XHCI_PORTREGS_BASE + p * XHCI_PORTREGS_SIZE + XHCI_PORTSC;
        uint32_t raw = regRead32(off);
        if (raw == fPortLastBar[p])
            continue;

        uint32_t logical = fPortLogical[p];
        if (raw & (XHCI_PORTSC_PR | XHCI_PORTSC_WPR)) {
            /* Port Reset / Warm Reset: complete reset, clear PR/WPR, set PED & PRC if CCS */
            logical &= ~(XHCI_PORTSC_PR | XHCI_PORTSC_WPR);
            if (logical & XHCI_PORTSC_CCS) {
                logical |= XHCI_PORTSC_PED | XHCI_PORTSC_PRC;
            }
        } else {
            /* xHCI §5.4.8 PORTSC write semantics:
             * - RW1CS change bits (XHCI_PORTSC_RW1CS): writing 1 clears the bit.
             * - PED (bit 1) is RW1CS: writing 1 disables the port, writing 0 preserves it.
             * - CCS (RO), Speed (RO), PP preserved. */
            logical &= ~(raw & XHCI_PORTSC_RW1CS);
            if (raw & XHCI_PORTSC_PED) {
                logical &= ~XHCI_PORTSC_PED;
            }
        }
        fPortLogical[p] = logical;
        fPortLastBar[p] = logical;
        regWrite32(off, logical);
    }
}

void XHCISim::postEvent(uint64_t param, uint32_t status, uint32_t controlNoCycle) {
    /* Refresh ERST if not yet latched */
    if (!fEventRingBase) {
        uint64_t erstba = regRead64(kRtOff + XHCI_RT_IR0 + XHCI_IR_ERSTBA) & ~0x3FULL;
        uint32_t erstsz = regRead32(kRtOff + XHCI_RT_IR0 + XHCI_IR_ERSTSZ);
        if (erstba && erstsz > 0) {
            struct {
                uint64_t base;
                uint32_t size;
                uint32_t rsvd;
            } *erst = (decltype(erst))(uintptr_t)erstba;
            fEventRingBase = erst[0].base;
            fEventRingSize = erst[0].size;
            fEventEnqueue = 0;
            fEventPCS = 1;
        }
    }
    if (!fEventRingBase || fEventRingSize == 0)
        return;

    volatile XHCITRB *ring = (volatile XHCITRB *)(uintptr_t)fEventRingBase;
    uint32_t idx = fEventEnqueue;
    ring[idx].param = param;
    ring[idx].status = status;
    __atomic_thread_fence(__ATOMIC_RELEASE);
    ring[idx].control = (controlNoCycle & ~TRB_CYCLE) | (fEventPCS ? TRB_CYCLE : 0);

    fEventEnqueue++;
    if (fEventEnqueue >= fEventRingSize) {
        fEventEnqueue = 0;
        fEventPCS ^= 1;
    }

    /* Set IMAN.IP and fire MSI if INTE + IMAN.IE are enabled */
    uint32_t imanOff = kRtOff + XHCI_RT_IR0 + XHCI_IR_IMAN;
    uint32_t iman = regRead32(imanOff);
    regWrite32(imanOff, iman | XHCI_IMAN_IP);
    uint32_t cmd = regRead32(kCapLen + XHCI_USBCMD);
    if ((cmd & XHCI_USBCMD_INTE) && (iman & XHCI_IMAN_IE) && fPci) {
        fPci->triggerMSI();
    }
}

void XHCISim::processCommandRing() {
    uint32_t db0 = dbExchange(0, kDbIdle);
    if (!fCmdRingArmed) {
        uint64_t crcr = regRead64(kCapLen + XHCI_CRCR);
        if (crcr & ~0x3FULL) {
            fCmdDeq = crcr & ~0x3FULL;
            fCmdCCS = (uint8_t)(crcr & 1ULL);
            fCmdRingArmed = true;
        } else {
            return;
        }
    }
    (void)db0;

    for (int iter = 0; iter < 64; iter++) {
        const volatile XHCITRB *trbPtr = (const volatile XHCITRB *)(uintptr_t)fCmdDeq;
        uint32_t ctrl = trbPtr->control;
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        if ((ctrl & TRB_CYCLE) != fCmdCCS)
            break;

        XHCITRB trb;
        trb.param = trbPtr->param;
        trb.status = trbPtr->status;
        trb.control = ctrl;
        uint64_t trbPhys = fCmdDeq;

        uint32_t type = TRB_TYPE(trb.control);
        if (type == TRB_TYPE_LINK) {
            fCmdDeq = trb.param & ~0xFULL;
            if (trb.control & TRB_TC)
                fCmdCCS ^= 1;
            continue;
        }
        fCmdDeq += sizeof(XHCITRB);
        handleCommand(trb, trbPhys);
    }
}

void XHCISim::handleCommand(const XHCITRB &trb, uint64_t trbPhys) {
    uint32_t type = TRB_TYPE(trb.control);
    uint32_t slotId = TRB_GET_SLOT(trb.control);
    uint32_t dci = (trb.control >> TRB_EP_SHIFT) & 0x1F;

    switch (type) {
    case TRB_TYPE_ENABLE_SLOT: {
        uint32_t allocated = 0;
        {
            std::lock_guard<std::mutex> lk(fMtx);
            for (uint32_t s = 1; s <= kMaxSlots; s++) {
                if (!fSlots[s].enabled) {
                    fSlots[s] = SimSlot{};
                    fSlots[s].enabled = true;
                    allocated = s;
                    break;
                }
            }
        }
        uint8_t cc = allocated ? TRB_CC_SUCCESS : TRB_CC_TRB_ERR;
        postEvent(trbPhys, (uint32_t)cc << 24,
                  TRB_SET_TYPE(TRB_TYPE_CMD_COMPLETION) | TRB_SET_SLOT(allocated));
        break;
    }

    case TRB_TYPE_DISABLE_SLOT: {
        if (fDropDisableSlot.load(std::memory_order_acquire)) {
            /* Simulate an unconfirmed Disable Slot: leave the slot enabled and
             * post no command completion so doCommand() times out. */
            break;
        }
        {
            std::lock_guard<std::mutex> lk(fMtx);
            if (slotId >= 1 && slotId <= kMaxSlots) {
                fSlots[slotId] = SimSlot{};
                fSlotDcPhys[slotId] = 0;
            }
        }
        postEvent(trbPhys, (uint32_t)TRB_CC_SUCCESS << 24,
                  TRB_SET_TYPE(TRB_TYPE_CMD_COMPLETION) | TRB_SET_SLOT(slotId));
        break;
    }

    case TRB_TYPE_ADDRESS_DEVICE: {
        const XHCIInputContext *ic = (const XHCIInputContext *)(uintptr_t)trb.param;
        if (slotId >= 1 && slotId <= kMaxSlots && ic) {
            std::lock_guard<std::mutex> lk(fMtx);
            SimSlot &sl = fSlots[slotId];
            uint32_t rootPort1 = (ic->slot.dword1 >> SLOT_CTX_ROOTPORT_SHIFT) & 0xFF;
            if (rootPort1 >= 1)
                sl.rootPort0 = (uint8_t)(rootPort1 - 1);
            sl.speed = (uint8_t)((ic->slot.dword0 >> SLOT_CTX_SPEED_SHIFT) & 0xF);
            sl.routeString = ic->slot.dword0 & 0xFFFFFU;
            sl.address = (uint8_t)slotId;
            if (deviceKindForSlotLocked(slotId) == HUB_DEV_MSC)
                sl.bot.blocks = mscBlocksForRouteLocked(sl.routeString);

            SimEndpoint &ep0 = sl.ep[1];
            ep0.epType = EP_TYPE_CONTROL;
            ep0.maxPkt = (uint16_t)((ic->ep[0].dword1 >> EP_CTX_MAXPKT_SHIFT) & 0xFFFF);
            if (!ep0.maxPkt)
                ep0.maxPkt = 64;
            ep0.deqPtr = ic->ep[0].trDequeuePtr & ~0xFULL;
            ep0.ccs = (uint8_t)(ic->ep[0].trDequeuePtr & 1ULL);
            ep0.state = EP_RUNNING;

            uint64_t dcbaa = regRead64(kCapLen + XHCI_DCBAAP) & ~0x3FULL;
            if (dcbaa) {
                uint64_t dcPhys = ((const volatile uint64_t *)(uintptr_t)dcbaa)[slotId];
                if (dcPhys) {
                    XHCIDeviceContext *dc = (XHCIDeviceContext *)(uintptr_t)dcPhys;
                    dc->slot = ic->slot;
                    dc->ep[0] = ic->ep[0];
                    dc->ep[0].dword0 = (dc->ep[0].dword0 & ~0x7U) | (uint32_t)EP_RUNNING;
                    fSlotDcPhys[slotId] = dcPhys;
                }
            }
        }
        postEvent(trbPhys, (uint32_t)TRB_CC_SUCCESS << 24,
                  TRB_SET_TYPE(TRB_TYPE_CMD_COMPLETION) | TRB_SET_SLOT(slotId));
        break;
    }

    case TRB_TYPE_EVALUATE_CONTEXT: {
        const XHCIInputContext *ic = (const XHCIInputContext *)(uintptr_t)trb.param;
        if (slotId >= 1 && slotId <= kMaxSlots && ic) {
            std::lock_guard<std::mutex> lk(fMtx);
            uint16_t mp = (uint16_t)((ic->ep[0].dword1 >> EP_CTX_MAXPKT_SHIFT) & 0xFFFF);
            if (mp)
                fSlots[slotId].ep[1].maxPkt = mp;
            uint64_t dcbaa = regRead64(kCapLen + XHCI_DCBAAP) & ~0x3FULL;
            if (dcbaa) {
                uint64_t dcPhys = ((const volatile uint64_t *)(uintptr_t)dcbaa)[slotId];
                if (dcPhys) {
                    XHCIDeviceContext *dc = (XHCIDeviceContext *)(uintptr_t)dcPhys;
                    if (ic->control.addFlags & 1U)
                        dc->slot = ic->slot;
                    if (ic->control.addFlags & 2U)
                        dc->ep[0] = ic->ep[0];
                }
            }
        }
        postEvent(trbPhys, (uint32_t)TRB_CC_SUCCESS << 24,
                  TRB_SET_TYPE(TRB_TYPE_CMD_COMPLETION) | TRB_SET_SLOT(slotId));
        break;
    }

    case TRB_TYPE_CONFIGURE_EP: {
        const XHCIInputContext *ic = (const XHCIInputContext *)(uintptr_t)trb.param;
        if (slotId >= 1 && slotId <= kMaxSlots && ic) {
            std::lock_guard<std::mutex> lk(fMtx);
            uint32_t add = ic->control.addFlags;
            uint64_t dcbaa = regRead64(kCapLen + XHCI_DCBAAP) & ~0x3FULL;
            XHCIDeviceContext *dc = nullptr;
            if (dcbaa) {
                uint64_t dcPhys = ((const volatile uint64_t *)(uintptr_t)dcbaa)[slotId];
                if (dcPhys)
                    dc = (XHCIDeviceContext *)(uintptr_t)dcPhys;
            }
            if (dc && (add & 1U))
                dc->slot = ic->slot;
            for (uint32_t d = 2; d < 32; d++) {
                if (add & (1U << d)) {
                    const XHCIEndpointContext &ectx = ic->ep[d - 1];
                    SimEndpoint &ep = fSlots[slotId].ep[d];
                    ep.epType = (uint8_t)((ectx.dword1 >> EP_CTX_TYPE_SHIFT) & 0x7);
                    ep.maxPkt = (uint16_t)((ectx.dword1 >> EP_CTX_MAXPKT_SHIFT) & 0xFFFF);
                    ep.deqPtr = ectx.trDequeuePtr & ~0xFULL;
                    ep.ccs = (uint8_t)(ectx.trDequeuePtr & 1ULL);
                    ep.state = EP_RUNNING;
                    ep.cancelRequested = false;
                    if (dc) {
                        dc->ep[d - 1] = ectx;
                        dc->ep[d - 1].dword0 =
                            (dc->ep[d - 1].dword0 & ~0x7U) | (uint32_t)EP_RUNNING;
                    }
                }
            }
        }
        postEvent(trbPhys, (uint32_t)TRB_CC_SUCCESS << 24,
                  TRB_SET_TYPE(TRB_TYPE_CMD_COMPLETION) | TRB_SET_SLOT(slotId));
        break;
    }

    case TRB_TYPE_STOP_EP: {
        bool dropped = false;
        bool tryCompleteBeforeStop = false;
        SimEndpoint *epPtr = nullptr;
        {
            std::lock_guard<std::mutex> lk(fMtx);
            recordTraceLocked(TRACE_CMD_STOP_EP, slotId, dci, 0, 0, 0, false);
            if (slotId >= 1 && slotId <= kMaxSlots && dci >= 1 && dci < 32) {
                SimEndpoint &ep = fSlots[slotId].ep[dci];
                if (ep.dropStopEp) {
                    dropped = true;
                } else if (ep.state == EP_RUNNING && !ep.replies.empty() &&
                           ep.replies.front().completeOnStop) {
                    tryCompleteBeforeStop = true;
                    epPtr = &ep;
                }
            }
        }
        if (dropped) {
            /* Simulate an unanswered Stop Endpoint command: leave endpoint
             * running with its TD still active and post no completion event. */
            break;
        }
        if (tryCompleteBeforeStop && epPtr) {
            if (dci == 1)
                handleControlTD(slotId, *epPtr, true);
            else
                handleNormalTD(slotId, dci, *epPtr, true);
        }

        uint8_t cc = TRB_CC_SUCCESS;
        bool wasRunning = false;
        uint64_t stopEvParam = 0;
        uint32_t stopEvStatus = 0;
        {
            std::lock_guard<std::mutex> lk(fMtx);
            if (slotId >= 1 && slotId <= kMaxSlots && dci >= 1 && dci < 32) {
                SimEndpoint &ep = fSlots[slotId].ep[dci];
                if (ep.state == EP_HALTED) {
                    cc = TRB_CC_CONTEXT_STATE_ERR;
                } else {
                    wasRunning = (ep.state == EP_RUNNING);
                    if (wasRunning && ep.curTdBytesCopied > 0) {
                        stopEvParam = ep.curTdStopTrbPhys ? ep.curTdStopTrbPhys : ep.deqPtr;
                        if (ep.curTdStopShortCC) {
                            stopEvStatus = ((uint32_t)TRB_CC_STOPPED_SHORT_PACKET << 24) |
                                           ((uint32_t)ep.curTdBytesCopied & 0xFFFFFFU);
                        } else {
                            stopEvStatus = ((uint32_t)TRB_CC_STOPPED << 24) |
                                           (ep.curTdStopTrbResidual & 0xFFFFFFU);
                        }
                    } else {
                        stopEvParam = ep.deqPtr;
                        stopEvStatus = (uint32_t)TRB_CC_STOPPED_LENGTH_INVALID << 24;
                    }
                    ep.curTdHeadPhys = 0;
                    ep.curTdBytesCopied = 0;
                    ep.curTdStopTrbPhys = 0;
                    ep.curTdStopTrbResidual = 0;
                    ep.curTdStopShortCC = false;
                    ep.cancelRequested = true;
                    ep.inFlight = false;
                    ep.timerArmed = false;
                    ep.releaseHeld = false;
                    ep.state = EP_STOPPED;
                    updateDeviceContextEpStateLocked(slotId, dci, EP_STOPPED);
                }
            }
        }
        fCv.notify_all();
        if (cc == TRB_CC_SUCCESS && wasRunning) {
            /* Per xHCI §4.6.9, Stop Endpoint emits a Transfer Event (Stopped)
             * before the Command Completion Event. */
            postEvent(stopEvParam, stopEvStatus,
                      TRB_SET_TYPE(TRB_TYPE_TRANSFER_EVENT) | TRB_SET_SLOT(slotId) |
                          TRB_SET_EP(dci));
        }
        postEvent(trbPhys, (uint32_t)cc << 24,
                  TRB_SET_TYPE(TRB_TYPE_CMD_COMPLETION) | TRB_SET_SLOT(slotId));
        break;
    }

    case TRB_TYPE_RESET_EP: {
        bool dropped = false;
        bool held = false;
        {
            std::lock_guard<std::mutex> lk(fMtx);
            recordTraceLocked(TRACE_CMD_RESET_EP, slotId, dci, 0, 0, 0, false);
            if (fHoldResetEp && slotId == fHoldResetSlot && dci == fHoldResetDci) {
                held = true;
                fHoldResetEp = false;
                fResetEpHeld = true;
                fReleaseHeldResetEp = false;
                fHeldResetSlot = slotId;
                fHeldResetDci = dci;
                fHeldResetTrbPhys = trbPhys;
                fHeldResetTrbControl = trb.control;
            } else if (slotId >= 1 && slotId <= kMaxSlots && dci >= 1 && dci < 32) {
                SimEndpoint &ep = fSlots[slotId].ep[dci];
                if (ep.dropResetEp) {
                    dropped = true;
                } else {
                    ep.state = EP_STOPPED;
                    ep.cancelRequested = true;
                    ep.inFlight = false;
                    ep.timerArmed = false;
                    ep.curTdHeadPhys = 0;
                    ep.curTdBytesCopied = 0;
                    updateDeviceContextEpStateLocked(slotId, dci, EP_STOPPED);
                }
            }
        }
        if (held) {
            fCv.notify_all();
            break;
        }
        if (dropped)
            break;
        fCv.notify_all();
        postEvent(trbPhys, (uint32_t)TRB_CC_SUCCESS << 24,
                  TRB_SET_TYPE(TRB_TYPE_CMD_COMPLETION) | TRB_SET_SLOT(slotId));
        break;
    }

    case TRB_TYPE_SET_TR_DEQ: {
        uint8_t cc = TRB_CC_SUCCESS;
        {
            std::lock_guard<std::mutex> lk(fMtx);
            uint64_t newDeq = trb.param & ~0xFULL;
            uint8_t newDCS = (uint8_t)(trb.param & 1ULL);
            recordTraceLocked(TRACE_CMD_SET_TR_DEQ, slotId, dci, newDeq, newDCS, 0, false);
            if (slotId >= 1 && slotId <= kMaxSlots && dci >= 1 && dci < 32) {
                SimEndpoint &ep = fSlots[slotId].ep[dci];
                /* xHCI §4.6.10: Set TR Dequeue Pointer requires the endpoint to
                 * be Stopped (or Error); reject with Context State Error while
                 * Running or Halted and leave deqPtr untouched. */
                if (ep.state != EP_STOPPED) {
                    cc = TRB_CC_CONTEXT_STATE_ERR;
                } else {
                    ep.deqPtr = newDeq;
                    ep.ccs = newDCS;
                    ep.cancelRequested = false;
                    ep.inFlight = false;
                    ep.timerArmed = false;
                    ep.releaseHeld = false;
                    ep.curTdHeadPhys = 0;
                    ep.curTdBytesCopied = 0;
                    /* Remains STOPPED until next doorbell write. */
                }
            }
        }
        postEvent(trbPhys, (uint32_t)cc << 24,
                  TRB_SET_TYPE(TRB_TYPE_CMD_COMPLETION) | TRB_SET_SLOT(slotId));
        break;
    }

    default:
        postEvent(trbPhys, (uint32_t)TRB_CC_SUCCESS << 24,
                  TRB_SET_TYPE(TRB_TYPE_CMD_COMPLETION) | TRB_SET_SLOT(slotId));
        break;
    }
}

bool XHCISim::checkedDmaCopy(uint32_t slotId, uint32_t dci, uint64_t addr, void *srcOrDst,
                             size_t len, bool writeToHost) {
    if (len == 0)
        return true;
    bool live = false;
    {
        std::lock_guard<std::mutex> lk(fMtx);
        for (const auto &kv : fLiveDma) {
            if (addr >= kv.first && (addr + len) <= (kv.first + kv.second)) {
                live = true;
                break;
            }
        }
        recordTraceLocked(TRACE_DMA_ACCESS, slotId, dci, addr, len, 0, !live);
    }
    if (!live) {
        fDmaAfterFreeCount.fetch_add(1, std::memory_order_acq_rel);
        if (!fPerformRawDmaOnFreed.load(std::memory_order_acquire)) {
            return false;
        }
    }
    if (writeToHost) {
        memcpy((void *)(uintptr_t)addr, srcOrDst, len);
    } else {
        memcpy(srcOrDst, (const void *)(uintptr_t)addr, len);
    }
    return live;
}

void XHCISim::buildStandardDescriptor(uint8_t port0, uint8_t devKind, uint8_t descType,
                                      uint8_t descIdx, std::vector<uint8_t> &out) const {
    (void)port0;
    out.clear();
    auto append = [&](const void *p, size_t n) {
        const uint8_t *b = (const uint8_t *)p;
        out.insert(out.end(), b, b + n);
    };
    if (descType == USB_DESC_DEVICE) {
        USBDeviceDescriptor d{};
        d.bLength = sizeof(d);
        d.bDescriptorType = USB_DESC_DEVICE;
        d.bcdUSB = 0x0200;
        if (devKind == HUB_DEV_BT) {
            d.bDeviceClass = 0xE0;
            d.bDeviceSubClass = 0x01;
            d.bDeviceProtocol = 0x01;
            d.bMaxPacketSize0 = 64;
            d.idVendor = 0x8087;
            d.idProduct = 0x0026;
        } else if (devKind == HUB_DEV_BULK) {
            /* Bulk-only device (no interrupt endpoint) to exercise the
             * unplug teardown of a slot that has only bulk endpoints. */
            d.bDeviceClass = 0x00; /* per-interface */
            d.bDeviceSubClass = 0x00;
            d.bDeviceProtocol = 0x00;
            d.bMaxPacketSize0 = 64;
            d.idVendor = 0x0525;
            d.idProduct = 0xA4A5;
        } else if (devKind == HUB_DEV_MSC) {
            d.bDeviceClass = 0x00;
            d.bDeviceSubClass = 0x00;
            d.bDeviceProtocol = 0x00;
            d.bMaxPacketSize0 = 64;
            d.idVendor = 0x46f4;
            d.idProduct = 0x0001;
        } else if (devKind == HUB_DEV_HUB || devKind == HUB_DEV_HUB_SS) {
            d.bDeviceClass = 0x09; /* Hub */
            d.bDeviceSubClass = 0x00;
            d.bDeviceProtocol = (devKind == HUB_DEV_HUB_SS) ? 0x03 : 0x00;
            if (devKind == HUB_DEV_HUB_SS)
                d.bcdUSB = 0x0300;
            d.bMaxPacketSize0 = 64;
            d.idVendor = 0x0409;
            d.idProduct = (devKind == HUB_DEV_HUB_SS) ? 0x55ab : 0x55aa;
        } else {
            d.bDeviceClass = 0x00;
            d.bDeviceSubClass = 0x00;
            d.bDeviceProtocol = 0x00;
            d.bMaxPacketSize0 = 8;
            d.idVendor = 0x0627;
            d.idProduct = 0x0001;
        }
        d.bcdDevice = 0x0100;
        d.bNumConfigurations = 1;
        out.resize(sizeof(d));
        memcpy(out.data(), &d, sizeof(d));
    } else if (descType == USB_DESC_CONFIGURATION && descIdx == 0) {
        if (devKind == HUB_DEV_BT) {
            /* Config (9) + Interface (9) + 3 Endpoints (3*7=21) = 39 bytes */
            USBConfigDescriptor c{};
            c.bLength = sizeof(c);
            c.bDescriptorType = USB_DESC_CONFIGURATION;
            c.wTotalLength = 9 + 9 + 7 * 3;
            c.bNumInterfaces = 1;
            c.bConfigurationValue = 1;
            c.bmAttributes = 0x80;
            c.bMaxPower = 50;

            USBInterfaceDescriptor i{};
            i.bLength = sizeof(i);
            i.bDescriptorType = 4;
            i.bInterfaceNumber = 0;
            i.bAlternateSetting = 0;
            i.bNumEndpoints = 3;
            i.bInterfaceClass = 0xE0;
            i.bInterfaceSubClass = 0x01;
            i.bInterfaceProtocol = 0x01;

            USBEndpointDescriptor epIntr{};
            epIntr.bLength = sizeof(epIntr);
            epIntr.bDescriptorType = 5;
            epIntr.bEndpointAddress = 0x81; /* EP1 IN */
            epIntr.bmAttributes = 0x03;     /* Interrupt */
            epIntr.wMaxPacketSize = fBtIntrMaxPkt;
            epIntr.bInterval = 1;

            USBEndpointDescriptor epBulkIn{};
            epBulkIn.bLength = sizeof(epBulkIn);
            epBulkIn.bDescriptorType = 5;
            epBulkIn.bEndpointAddress = 0x82; /* EP2 IN */
            epBulkIn.bmAttributes = 0x02;     /* Bulk */
            epBulkIn.wMaxPacketSize = 512;
            epBulkIn.bInterval = 0;

            USBEndpointDescriptor epBulkOut{};
            epBulkOut.bLength = sizeof(epBulkOut);
            epBulkOut.bDescriptorType = 5;
            epBulkOut.bEndpointAddress = 0x02; /* EP2 OUT */
            epBulkOut.bmAttributes = 0x02;     /* Bulk */
            epBulkOut.wMaxPacketSize = 512;
            epBulkOut.bInterval = 0;

            append(&c, sizeof(c));
            append(&i, sizeof(i));
            append(&epIntr, sizeof(epIntr));
            append(&epBulkIn, sizeof(epBulkIn));
            append(&epBulkOut, sizeof(epBulkOut));
        } else if (devKind == HUB_DEV_MSC || devKind == HUB_DEV_BULK) {
            /* Bulk-only device: Config (9) + Interface (9) + 2 Endpoints (2*7=14) */
            USBConfigDescriptor c{};
            c.bLength = sizeof(c);
            c.bDescriptorType = USB_DESC_CONFIGURATION;
            c.wTotalLength = 9 + 9 + 7 * 2;
            c.bNumInterfaces = 1;
            c.bConfigurationValue = 1;
            c.bmAttributes = 0x80;
            c.bMaxPower = 50;

            USBInterfaceDescriptor i{};
            i.bLength = sizeof(i);
            i.bDescriptorType = 4;
            i.bInterfaceNumber = 0;
            i.bAlternateSetting = 0;
            i.bNumEndpoints = 2;
            if (devKind == HUB_DEV_MSC) {
                i.bInterfaceClass = 0x08;    /* Mass Storage */
                i.bInterfaceSubClass = 0x06; /* SCSI */
                i.bInterfaceProtocol = 0x50; /* Bulk-Only */
            } else {
                i.bInterfaceClass = 0xFF; /* vendor-specific: not MSC, not HID, not hub */
                i.bInterfaceSubClass = 0xFF;
                i.bInterfaceProtocol = 0xFF;
            }

            USBEndpointDescriptor epBulkIn{};
            epBulkIn.bLength = sizeof(epBulkIn);
            epBulkIn.bDescriptorType = 5;
            epBulkIn.bEndpointAddress = 0x81; /* EP1 IN */
            epBulkIn.bmAttributes = 0x02;     /* Bulk */
            epBulkIn.wMaxPacketSize = 512;
            epBulkIn.bInterval = 0;

            USBEndpointDescriptor epBulkOut{};
            epBulkOut.bLength = sizeof(epBulkOut);
            epBulkOut.bDescriptorType = 5;
            epBulkOut.bEndpointAddress = 0x01; /* EP1 OUT */
            epBulkOut.bmAttributes = 0x02;     /* Bulk */
            epBulkOut.wMaxPacketSize = 512;
            epBulkOut.bInterval = 0;

            append(&c, sizeof(c));
            append(&i, sizeof(i));
            append(&epBulkIn, sizeof(epBulkIn));
            append(&epBulkOut, sizeof(epBulkOut));
        } else if (devKind == HUB_DEV_HUB || devKind == HUB_DEV_HUB_SS) {
            /* Hub: Config (9) + Interface (9) + 1 Interrupt IN (7) = 25 */
            USBConfigDescriptor c{};
            c.bLength = sizeof(c);
            c.bDescriptorType = USB_DESC_CONFIGURATION;
            c.wTotalLength = 9 + 9 + 7;
            c.bNumInterfaces = 1;
            c.bConfigurationValue = 1;
            c.bmAttributes = 0x80;
            c.bMaxPower = 50;

            USBInterfaceDescriptor i{};
            i.bLength = sizeof(i);
            i.bDescriptorType = 4;
            i.bInterfaceNumber = 0;
            i.bAlternateSetting = 0;
            i.bNumEndpoints = 1;
            i.bInterfaceClass = 0x09; /* Hub */
            i.bInterfaceSubClass = 0x00;
            i.bInterfaceProtocol = 0x00;

            USBEndpointDescriptor epIntr{};
            epIntr.bLength = sizeof(epIntr);
            epIntr.bDescriptorType = 5;
            epIntr.bEndpointAddress = 0x81; /* EP1 IN */
            epIntr.bmAttributes = 0x03;     /* Interrupt */
            epIntr.wMaxPacketSize = 2;      /* status-change bitmap */
            epIntr.bInterval = 8;

            append(&c, sizeof(c));
            append(&i, sizeof(i));
            append(&epIntr, sizeof(epIntr));
        } else {
            /* HID Keyboard: Config (9) + Interface (9) + 1 Endpoint (7) = 25 bytes */
            USBConfigDescriptor c{};
            c.bLength = sizeof(c);
            c.bDescriptorType = USB_DESC_CONFIGURATION;
            c.wTotalLength = 9 + 9 + 7;
            c.bNumInterfaces = 1;
            c.bConfigurationValue = 1;
            c.bmAttributes = 0x80;
            c.bMaxPower = 50;

            USBInterfaceDescriptor i{};
            i.bLength = sizeof(i);
            i.bDescriptorType = 4;
            i.bInterfaceNumber = 0;
            i.bAlternateSetting = 0;
            i.bNumEndpoints = 1;
            i.bInterfaceClass = 0x03;    /* HID */
            i.bInterfaceSubClass = 0x01; /* Boot */
            i.bInterfaceProtocol = 0x01; /* Keyboard */

            USBEndpointDescriptor epIntr{};
            epIntr.bLength = sizeof(epIntr);
            epIntr.bDescriptorType = 5;
            epIntr.bEndpointAddress = 0x81; /* EP1 IN */
            epIntr.bmAttributes = 0x03;     /* Interrupt */
            epIntr.wMaxPacketSize = 8;
            epIntr.bInterval = 10;

            append(&c, sizeof(c));
            append(&i, sizeof(i));
            append(&epIntr, sizeof(epIntr));
        }
    }
}

static uint64_t simNowNs() {
    return (uint64_t)std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

bool XHCISim::handleHubClassRequestLocked(uint32_t slotId, const USBSetupPacket &setup,
                                          std::vector<uint8_t> &out) {
    out.clear();
    if (slotId < 1 || slotId > kMaxSlots)
        return false;
    uint32_t route = fSlots[slotId].routeString;
    auto hit = fHubs.find(route);
    if (hit == fHubs.end())
        return false;
    SimHubInfo &hub = hit->second;

    /* GET_DESCRIPTOR(hub) */
    if (setup.bmRequestType == 0xA0 && setup.bRequest == USB_REQ_GET_DESCRIPTOR) {
        uint8_t descType = (uint8_t)(setup.wValue >> 8);
        if (descType == 0x2A) {
            uint8_t d[12] = {};
            d[0] = sizeof(d);
            d[1] = 0x2A;
            d[2] = hub.numPorts;
            d[3] = 0x00;
            d[4] = 0x00; /* wHubCharacteristics */
            d[5] = 1;    /* bPwrOn2PwrGood */
            d[6] = 0;    /* bHubContrCurrent */
            out.assign(d, d + sizeof(d));
            return true;
        }
        if (descType == 0x29) {
            uint8_t d[9] = {};
            d[0] = sizeof(d);
            d[1] = 0x29;
            d[2] = hub.numPorts;
            d[3] = 0x00;
            d[4] = 0x00; /* wHubCharacteristics */
            d[5] = 1;    /* bPwrOn2PwrGood */
            d[6] = 0;    /* bHubContrCurrent */
            out.assign(d, d + sizeof(d));
            return true;
        }
        return false;
    }
    /* GET_STATUS(hub device): wHubStatus | (wHubChange << 16) */
    if (setup.bmRequestType == 0xA0 && setup.bRequest == 0) {
        hub.hubGetStatusCount++;
        uint16_t status = 0;
        uint16_t change = hub.hubChangeBits;
        out.resize(4);
        out[0] = (uint8_t)(status & 0xFF);
        out[1] = (uint8_t)(status >> 8);
        out[2] = (uint8_t)(change & 0xFF);
        out[3] = (uint8_t)(change >> 8);
        return true;
    }
    /* GET_STATUS(port) */
    if (setup.bmRequestType == 0xA3 && setup.bRequest == 0) {
        uint8_t port = (uint8_t)(setup.wIndex & 0xFF);
        if (port < 1 || port > hub.numPorts)
            return false;
        SimHubPort &p = hub.ports[port];
        fHubPortStatusRequests.fetch_add(1, std::memory_order_acq_rel);
        uint16_t status = 0;
        if (p.powered)
            status |= hub.superSpeed ? (1U << 9) : (1U << 8);
        if (p.connected) {
            status |= 0x0001; /* CONNECTION */
            if (!hub.superSpeed)
                status |= (1U << 10); /* HIGH_SPEED */
        }
        if (p.enabled)
            status |= 0x0002; /* ENABLE */
        uint16_t change = p.changeBits;
        out.resize(4);
        out[0] = (uint8_t)(status & 0xFF);
        out[1] = (uint8_t)(status >> 8);
        out[2] = (uint8_t)(change & 0xFF);
        out[3] = (uint8_t)(change >> 8);
        return true;
    }
    /* SET_HUB_DEPTH (SuperSpeed hub class request) */
    if (setup.bmRequestType == 0x20 && setup.bRequest == USB_REQ_SET_HUB_DEPTH)
        return true;
    /* CLEAR_FEATURE / SET_FEATURE(hub device): local power / over-current */
    if (setup.bmRequestType == 0x20 && (setup.bRequest == 1 || setup.bRequest == 3)) {
        uint16_t feature = setup.wValue;
        if (feature < 32) {
            if (setup.bRequest == 1) {
                hub.hubClearFeatureCounts[feature]++;
                if (feature <= 1)
                    hub.hubChangeBits &= (uint8_t)~(1U << feature);
            }
        }
        return true;
    }
    /* SET_FEATURE(port) / CLEAR_FEATURE(port) */
    if ((setup.bmRequestType == 0x23) && (setup.bRequest == 3 || setup.bRequest == 1)) {
        uint8_t port = (uint8_t)(setup.wIndex & 0xFF);
        if (port < 1 || port > hub.numPorts)
            return false;
        SimHubPort &p = hub.ports[port];
        uint16_t feature = setup.wValue;
        if (setup.bRequest == 3) {
            if (feature == 8) { /* PORT_POWER */
                p.powered = true;
            } else if (feature == 4) { /* PORT_RESET */
                if (p.connected) {
                    p.enabled = true;
                    p.changeBits |= (1U << 4); /* C_PORT_RESET */
                    p.changeBits |= (1U << 1); /* C_PORT_ENABLE */
                }
            } else if (feature == 0) { /* PORT_CONNECTION */
                /* no-op */
            }
        } else {
            if (feature < 32)
                p.clearFeatureCounts[feature]++;
            if (feature == 8) {
                p.powered = false;
            } else if (feature == 2) { /* PORT_ENABLE */
                p.enabled = false;
            } else {
                int bit = -1;
                if (feature >= 16 && feature <= 20)
                    bit = feature - 16;
                else if (feature == 29) /* C_PORT_BH_RESET */
                    bit = 5;
                else if (feature == 25) /* C_PORT_LINK_STATE */
                    bit = 6;
                else if (feature == 26) /* C_PORT_CONFIG_ERROR */
                    bit = 7;
                if (bit >= 0)
                    p.changeBits &= (uint16_t)~(1U << bit);
            }
        }
        return true;
    }
    return false;
}

bool XHCISim::handleControlTD(uint32_t slotId, SimEndpoint &ep, bool forceCompleteOnStop) {
    /* Peek SETUP/DATA/STATUS TRBs without advancing ep.deqPtr until ready to complete,
     * so STOP_EP cancels in-flight delayed/held control transfers cleanly without blocking
     * other endpoints. */
    uint64_t curDeq = ep.deqPtr;
    uint8_t curCCS = ep.ccs;

    auto peekNextTRB = [&](XHCITRB &outTrb, uint64_t &outPhys) -> bool {
        for (int tries = 0; tries < 4; tries++) {
            const volatile XHCITRB *p = (const volatile XHCITRB *)(uintptr_t)curDeq;
            uint32_t ctrl = p->control;
            __atomic_thread_fence(__ATOMIC_ACQUIRE);
            if ((ctrl & TRB_CYCLE) != curCCS)
                return false;
            if (TRB_TYPE(ctrl) == TRB_TYPE_LINK) {
                curDeq = p->param & ~0xFULL;
                if (ctrl & TRB_TC)
                    curCCS ^= 1;
                continue;
            }
            outTrb.param = p->param;
            outTrb.status = p->status;
            outTrb.control = ctrl;
            outPhys = curDeq;
            curDeq += sizeof(XHCITRB);
            return true;
        }
        return false;
    };

    XHCITRB setupTrb{};
    uint64_t setupPhys = 0;
    if (!peekNextTRB(setupTrb, setupPhys))
        return false;
    if (TRB_TYPE(setupTrb.control) != TRB_TYPE_SETUP_STAGE) {
        ep.deqPtr = curDeq;
        ep.ccs = curCCS;
        return false;
    }

    USBSetupPacket setup{};
    memcpy(&setup, &setupTrb.param, sizeof(setup));

    bool hasData = false;
    XHCITRB dataTrb{};
    uint64_t dataPhys = 0;
    XHCITRB statusTrb{};
    uint64_t statusPhys = 0;

    XHCITRB nextTrb{};
    uint64_t nextPhys = 0;
    if (!peekNextTRB(nextTrb, nextPhys))
        return false;
    if (TRB_TYPE(nextTrb.control) == TRB_TYPE_DATA_STAGE) {
        hasData = true;
        dataTrb = nextTrb;
        dataPhys = nextPhys;
        if (!peekNextTRB(statusTrb, statusPhys))
            return false;
    } else {
        statusTrb = nextTrb;
        statusPhys = nextPhys;
    }

    uint32_t dataLen = hasData ? (dataTrb.status & 0x1FFFFU) : 0;
    bool dataIn = hasData && ((dataTrb.control & TRB_DIR_IN) != 0);

    /* Packet-by-packet streaming for Control IN DATA_STAGE */
    if (hasData && dataIn && !forceCompleteOnStop) {
        bool doStreamStep = false;
        std::vector<uint8_t> pktData;
        size_t copyOff = 0;
        bool finishShort = false;
        bool finishFull = false;
        uint32_t shortResidual = 0;
        {
            std::lock_guard<std::mutex> lk(fMtx);
            ep.lastTrbLen = dataLen;
            ep.lastTrbParam = dataTrb.param;
            bool customEligible =
                ((setup.bmRequestType & 0x60) != 0 || setup.bRequest != USB_REQ_GET_DESCRIPTOR);
            if (!ep.streamActive && customEligible && !ep.replies.empty() &&
                ep.replies.front().packetDelayMs > 0) {
                /* unchanged streaming setup; fault injection handled below */
                ep.activeStreamReply = ep.replies.front();
                ep.replies.pop_front();
                ep.streamActive = true;
                ep.streamSentOffset = 0;
                ep.curTdHeadPhys = setupPhys;
                ep.curTdBytesCopied = 0;
                ep.curTdStopTrbPhys = dataPhys;
                ep.curTdStopTrbResidual = dataLen;
                ep.curTdStopShortCC = ep.activeStreamReply.stopShortPacketCC;
                ep.nextPacketNs = simNowNs() + ((uint64_t)ep.activeStreamReply.delayMs +
                                                (uint64_t)ep.activeStreamReply.packetDelayMs) *
                                                   1000000ULL;
                ep.inFlight = true;
                fCv.notify_all();
                return false;
            }
            if (ep.streamActive) {
                if (ep.curTdHeadPhys != setupPhys) {
                    ep.curTdHeadPhys = setupPhys;
                    ep.curTdBytesCopied = 0;
                    ep.curTdStopTrbPhys = dataPhys;
                    ep.curTdStopTrbResidual = dataLen;
                    ep.curTdStopShortCC = ep.activeStreamReply.stopShortPacketCC;
                }
                uint64_t now = simNowNs();
                if (now < ep.nextPacketNs)
                    return false;
                size_t pktSz = ep.activeStreamReply.packetSize ? ep.activeStreamReply.packetSize
                                                               : (ep.maxPkt ? ep.maxPkt : 8);
                size_t remReply = ep.activeStreamReply.data.size() - ep.streamSentOffset;
                size_t remTd = dataLen - ep.curTdBytesCopied;
                size_t chunk = remReply < remTd ? remReply : remTd;
                if (chunk > pktSz)
                    chunk = pktSz;
                copyOff = ep.curTdBytesCopied;
                if (chunk > 0) {
                    pktData.assign(ep.activeStreamReply.data.begin() + ep.streamSentOffset,
                                   ep.activeStreamReply.data.begin() + ep.streamSentOffset + chunk);
                }
                ep.streamSentOffset += chunk;
                ep.curTdBytesCopied += chunk;
                ep.curTdStopTrbPhys = dataPhys;
                ep.curTdStopTrbResidual = dataLen - (uint32_t)ep.curTdBytesCopied;
                ep.nextPacketNs = now + (uint64_t)ep.activeStreamReply.packetDelayMs * 1000000ULL;
                doStreamStep = true;
                if (ep.curTdBytesCopied >= dataLen) {
                    finishFull = true;
                    ep.curTdHeadPhys = 0;
                    ep.curTdBytesCopied = 0;
                    ep.streamActive = false;
                    ep.inFlight = false;
                } else if (ep.streamSentOffset >= ep.activeStreamReply.data.size()) {
                    finishShort = true;
                    shortResidual = dataLen - (uint32_t)ep.curTdBytesCopied;
                    ep.curTdHeadPhys = 0;
                    ep.curTdBytesCopied = 0;
                    ep.streamActive = false;
                    ep.inFlight = false;
                }
            }
        }
        if (doStreamStep) {
            if (!pktData.empty()) {
                checkedDmaCopy(slotId, 1, dataTrb.param + copyOff, pktData.data(), pktData.size(),
                               true);
            }
            if (finishFull || finishShort) {
                ep.deqPtr = curDeq;
                ep.ccs = curCCS;
                if (finishShort && (dataTrb.control & TRB_ISP)) {
                    postEvent(dataPhys, ((uint32_t)TRB_CC_SHORT_PACKET << 24) | shortResidual,
                              TRB_SET_TYPE(TRB_TYPE_TRANSFER_EVENT) | TRB_SET_SLOT(slotId) |
                                  TRB_SET_EP(1));
                }
                postEvent(statusPhys, (uint32_t)TRB_CC_SUCCESS << 24,
                          TRB_SET_TYPE(TRB_TYPE_TRANSFER_EVENT) | TRB_SET_SLOT(slotId) |
                              TRB_SET_EP(1));
                return true;
            }
            return false;
        }
    }

    bool hasCustomReply = false;
    bool failEnum = false;
    XHCISimReply reply{};
    uint8_t port0 = 0;
    uint8_t devKind = HUB_DEV_NONE;
    {
        std::lock_guard<std::mutex> lk(fMtx);
        ep.lastTrbLen = dataLen;
        ep.lastTrbParam = hasData ? dataTrb.param : 0;
        port0 = fSlots[slotId].rootPort0;
        devKind = deviceKindForSlotLocked(slotId);

        bool customEligible =
            ((setup.bmRequestType & 0x60) != 0 || setup.bRequest != USB_REQ_GET_DESCRIPTOR);
        if (customEligible && !ep.replies.empty()) {
            const XHCISimReply &front = ep.replies.front();
            if (front.completeOnStop) {
                if (!forceCompleteOnStop) {
                    if (!ep.inFlight) {
                        ep.inFlight = true;
                        fCv.notify_all();
                    }
                    return false;
                }
                ep.inFlight = false;
            } else if (front.holdUntilReleased) {
                if (!ep.inFlight) {
                    ep.inFlight = true;
                    ep.releaseHeld = false;
                    fCv.notify_all();
                }
                if (!ep.releaseHeld)
                    return false;
                ep.inFlight = false;
                ep.releaseHeld = false;
            } else if (front.delayMs > 0) {
                uint64_t now = simNowNs();
                if (!ep.timerArmed) {
                    ep.timerArmed = true;
                    ep.inFlight = true;
                    ep.timerReadyNs = now + (uint64_t)front.delayMs * 1000000ULL;
                    fCv.notify_all();
                    return false;
                }
                if (now < ep.timerReadyNs)
                    return false;
                ep.timerArmed = false;
                ep.inFlight = false;
            }
            reply = front;
            ep.replies.pop_front();
            hasCustomReply = true;
        }
        if (!hasCustomReply && setup.bRequest == USB_REQ_GET_DESCRIPTOR &&
            (setup.wValue >> 8) == USB_DESC_DEVICE && setup.wLength == 8 &&
            fFailEnumRemaining > 0 &&
            ((fFailEnumRootPort >= 0 && fFailEnumRootPort == (int)fSlots[slotId].rootPort0) ||
             (fFailEnumRootPort < 0 && fFailEnumRoute == fSlots[slotId].routeString))) {
            fFailEnumRemaining--;
            fFailEnumTriggered.fetch_add(1, std::memory_order_acq_rel);
            failEnum = true;
        }
    }

    /* Ready to complete: advance dequeue pointer now */
    ep.deqPtr = curDeq;
    ep.ccs = curCCS;

    if (failEnum) {
        {
            std::lock_guard<std::mutex> lk(fMtx);
            ep.state = EP_HALTED;
            updateDeviceContextEpStateLocked(slotId, 1, EP_HALTED);
        }
        uint64_t evPtr = hasData ? dataPhys : statusPhys;
        postEvent(evPtr, ((uint32_t)TRB_CC_STALL << 24) | dataLen,
                  TRB_SET_TYPE(TRB_TYPE_TRANSFER_EVENT) | TRB_SET_SLOT(slotId) | TRB_SET_EP(1));
        return true;
    }

    if (hasCustomReply && reply.forceCC != 0) {
        if (reply.forceCC == TRB_CC_STALL) {
            std::lock_guard<std::mutex> lk(fMtx);
            ep.state = EP_HALTED;
            updateDeviceContextEpStateLocked(slotId, 1, EP_HALTED);
        }
        uint64_t evPtr = hasData ? dataPhys : statusPhys;
        postEvent(evPtr, ((uint32_t)reply.forceCC << 24) | dataLen,
                  TRB_SET_TYPE(TRB_TYPE_TRANSFER_EVENT) | TRB_SET_SLOT(slotId) | TRB_SET_EP(1));
        return true;
    }

    std::vector<uint8_t> payload;
    if (hasCustomReply) {
        payload = reply.data;
    } else if ((devKind == HUB_DEV_HUB || devKind == HUB_DEV_HUB_SS) &&
               (setup.bmRequestType & 0x60) == 0x20) {
        std::lock_guard<std::mutex> lk(fMtx);
        handleHubClassRequestLocked(slotId, setup, payload);
    } else if (setup.bRequest == USB_REQ_GET_DESCRIPTOR) {
        uint8_t dt = (uint8_t)(setup.wValue >> 8);
        uint8_t di = (uint8_t)(setup.wValue & 0xFF);
        buildStandardDescriptor(port0, devKind, dt, di, payload);
    }

    if (hasData) {
        if (dataIn) {
            size_t toCopy = (payload.size() < dataLen) ? payload.size() : dataLen;
            if (toCopy > 0) {
                checkedDmaCopy(slotId, 1, dataTrb.param, payload.data(), toCopy, true);
            }
            if (toCopy < dataLen) {
                uint32_t residual = dataLen - (uint32_t)toCopy;
                if (dataTrb.control & TRB_ISP) {
                    postEvent(dataPhys, ((uint32_t)TRB_CC_SHORT_PACKET << 24) | residual,
                              TRB_SET_TYPE(TRB_TYPE_TRANSFER_EVENT) | TRB_SET_SLOT(slotId) |
                                  TRB_SET_EP(1));
                }
            }
        } else {
            std::vector<uint8_t> outBuf(dataLen);
            if (dataLen > 0) {
                checkedDmaCopy(slotId, 1, dataTrb.param, outBuf.data(), dataLen, false);
            }
            std::lock_guard<std::mutex> lk(fMtx);
            fOutTransfers.push_back({slotId, 1, std::move(outBuf)});
        }
    }

    postEvent(statusPhys, (uint32_t)TRB_CC_SUCCESS << 24,
              TRB_SET_TYPE(TRB_TYPE_TRANSFER_EVENT) | TRB_SET_SLOT(slotId) | TRB_SET_EP(1));
    return true;
}

bool XHCISim::handleNormalTD(uint32_t slotId, uint32_t dci, SimEndpoint &ep,
                             bool forceCompleteOnStop) {
    /* Peek entire chained TD without advancing ep.deqPtr until ready to complete! */
    struct TDEntry {
        XHCITRB trb;
        uint64_t phys;
        uint32_t len;
    };
    std::vector<TDEntry> td;
    uint32_t totalLen = 0;
    uint64_t curDeq = ep.deqPtr;
    uint8_t curCCS = ep.ccs;

    while (true) {
        const volatile XHCITRB *p = (const volatile XHCITRB *)(uintptr_t)curDeq;
        uint32_t ctrl = p->control;
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        if ((ctrl & TRB_CYCLE) != curCCS) {
            if (td.empty())
                return false;
            /* Partial chained TD not yet fully written; wait for next tick */
            return false;
        }
        if (TRB_TYPE(ctrl) == TRB_TYPE_LINK) {
            curDeq = p->param & ~0xFULL;
            if (ctrl & TRB_TC)
                curCCS ^= 1;
            continue;
        }
        TDEntry e{};
        e.trb.param = p->param;
        e.trb.status = p->status;
        e.trb.control = ctrl;
        e.phys = curDeq;
        e.len = e.trb.status & 0x1FFFFU;
        curDeq += sizeof(XHCITRB);
        totalLen += e.len;
        td.push_back(e);
        if (!(ctrl & TRB_CH))
            break;
    }

    if (td.empty())
        return false;

    bool isIn = (dci & 1) != 0;

    /* Packet-by-packet streaming for IN endpoints (continues across STOP_EP!) */
    if (isIn && !forceCompleteOnStop) {
        bool doStreamStep = false;
        std::vector<uint8_t> pktData;
        size_t copyTdOff = 0;
        bool finishFull = false;
        bool finishShort = false;
        size_t shortTrbIdx = 0;
        uint32_t shortResidual = 0;
        {
            std::lock_guard<std::mutex> lk(fMtx);
            ep.lastTrbLen = totalLen;
            ep.lastTrbParam = td[0].trb.param;
            if (!ep.streamActive && ep.pendingDevFifo.empty() && !ep.replies.empty() &&
                ep.replies.front().packetDelayMs > 0) {
                ep.activeStreamReply = ep.replies.front();
                ep.replies.pop_front();
                ep.streamActive = true;
                ep.streamSentOffset = 0;
                ep.curTdHeadPhys = td[0].phys;
                ep.curTdBytesCopied = 0;
                ep.curTdStopTrbPhys = td[0].phys;
                ep.curTdStopTrbResidual = td[0].len;
                ep.curTdStopShortCC = ep.activeStreamReply.stopShortPacketCC;
                ep.nextPacketNs = simNowNs() + ((uint64_t)ep.activeStreamReply.delayMs +
                                                (uint64_t)ep.activeStreamReply.packetDelayMs) *
                                                   1000000ULL;
                ep.inFlight = true;
                fCv.notify_all();
                return false;
            }
            if (ep.streamActive) {
                if (ep.curTdHeadPhys != td[0].phys) {
                    ep.curTdHeadPhys = td[0].phys;
                    ep.curTdBytesCopied = 0;
                    ep.curTdStopTrbPhys = td[0].phys;
                    ep.curTdStopTrbResidual = td[0].len;
                    ep.curTdStopShortCC = ep.activeStreamReply.stopShortPacketCC;
                }
                uint64_t now = simNowNs();
                if (now < ep.nextPacketNs)
                    return false;
                size_t pktSz = ep.activeStreamReply.packetSize ? ep.activeStreamReply.packetSize
                                                               : (ep.maxPkt ? ep.maxPkt : 64);
                size_t remReply = ep.activeStreamReply.data.size() - ep.streamSentOffset;
                size_t remTd = totalLen - ep.curTdBytesCopied;
                size_t chunk = remReply < remTd ? remReply : remTd;
                if (chunk > pktSz)
                    chunk = pktSz;
                copyTdOff = ep.curTdBytesCopied;
                if (chunk > 0) {
                    pktData.assign(ep.activeStreamReply.data.begin() + ep.streamSentOffset,
                                   ep.activeStreamReply.data.begin() + ep.streamSentOffset + chunk);
                }
                ep.streamSentOffset += chunk;
                ep.curTdBytesCopied += chunk;
                ep.nextPacketNs = now + (uint64_t)ep.activeStreamReply.packetDelayMs * 1000000ULL;

                /* Compute active TRB + residual at curTdBytesCopied */
                size_t acc = 0;
                size_t posIdx = td.size() - 1;
                uint32_t posRes = 0;
                for (size_t i = 0; i < td.size(); i++) {
                    if (ep.curTdBytesCopied < acc + td[i].len) {
                        posIdx = i;
                        posRes = td[i].len - (uint32_t)(ep.curTdBytesCopied - acc);
                        break;
                    }
                    acc += td[i].len;
                }
                ep.curTdStopTrbPhys = td[posIdx].phys;
                ep.curTdStopTrbResidual = posRes;
                doStreamStep = true;

                if (ep.curTdBytesCopied >= totalLen) {
                    finishFull = true;
                    ep.curTdHeadPhys = 0;
                    ep.curTdBytesCopied = 0;
                    if (ep.streamSentOffset >= ep.activeStreamReply.data.size()) {
                        ep.streamActive = false;
                        ep.inFlight = false;
                    }
                } else if (ep.streamSentOffset >= ep.activeStreamReply.data.size()) {
                    finishShort = true;
                    shortTrbIdx = posIdx;
                    shortResidual = posRes;
                    ep.curTdHeadPhys = 0;
                    ep.curTdBytesCopied = 0;
                    ep.streamActive = false;
                    ep.inFlight = false;
                }
            }
        }
        if (doStreamStep) {
            /* DMA-copy pktData into TD starting at copyTdOff */
            size_t rem = pktData.size();
            size_t srcOff = 0;
            size_t tdOff = 0;
            for (size_t i = 0; i < td.size() && rem > 0; i++) {
                if (copyTdOff >= tdOff + td[i].len) {
                    tdOff += td[i].len;
                    continue;
                }
                size_t inTrbOff = (copyTdOff > tdOff) ? (copyTdOff - tdOff) : 0;
                size_t space = td[i].len - inTrbOff;
                size_t n = rem < space ? rem : space;
                checkedDmaCopy(slotId, dci, td[i].trb.param + inTrbOff, pktData.data() + srcOff, n,
                               true);
                srcOff += n;
                copyTdOff += n;
                rem -= n;
                tdOff += td[i].len;
            }
            if (finishFull) {
                ep.deqPtr = curDeq;
                ep.ccs = curCCS;
                postEvent(td.back().phys, (uint32_t)TRB_CC_SUCCESS << 24,
                          TRB_SET_TYPE(TRB_TYPE_TRANSFER_EVENT) | TRB_SET_SLOT(slotId) |
                              TRB_SET_EP(dci));
                return true;
            }
            if (finishShort) {
                ep.deqPtr = curDeq;
                ep.ccs = curCCS;
                if (td[shortTrbIdx].trb.control & (TRB_ISP | TRB_IOC)) {
                    postEvent(td[shortTrbIdx].phys,
                              ((uint32_t)TRB_CC_SHORT_PACKET << 24) | shortResidual,
                              TRB_SET_TYPE(TRB_TYPE_TRANSFER_EVENT) | TRB_SET_SLOT(slotId) |
                                  TRB_SET_EP(dci));
                }
                if (!fSingleShortPacketEvent.load(std::memory_order_acquire) &&
                    shortTrbIdx + 1 < td.size() && (td.back().trb.control & TRB_IOC)) {
                    postEvent(td.back().phys, ((uint32_t)TRB_CC_SHORT_PACKET << 24) | td.back().len,
                              TRB_SET_TYPE(TRB_TYPE_TRANSFER_EVENT) | TRB_SET_SLOT(slotId) |
                                  TRB_SET_EP(dci));
                }
                return true;
            }
            return false;
        }
    }

    XHCISimReply reply{};
    bool hasReply = false;
    {
        std::lock_guard<std::mutex> lk(fMtx);
        ep.lastTrbLen = totalLen;
        ep.lastTrbParam = td[0].trb.param;

        if (!ep.pendingDevFifo.empty()) {
            reply.data.swap(ep.pendingDevFifo);
            hasReply = true;
            ep.inFlight = false;
            ep.timerArmed = false;
        } else if (!ep.replies.empty()) {
            const XHCISimReply &front = ep.replies.front();
            if (front.completeOnStop) {
                if (!forceCompleteOnStop) {
                    if (!ep.inFlight) {
                        ep.inFlight = true;
                        fCv.notify_all();
                    }
                    return false;
                }
                ep.inFlight = false;
            } else if (front.holdUntilReleased) {
                if (!ep.inFlight) {
                    ep.inFlight = true;
                    ep.releaseHeld = false;
                    fCv.notify_all();
                }
                if (!ep.releaseHeld)
                    return false;
                ep.inFlight = false;
                ep.releaseHeld = false;
            } else if (front.delayMs > 0) {
                uint64_t now = simNowNs();
                if (!ep.timerArmed) {
                    ep.timerArmed = true;
                    ep.inFlight = true;
                    ep.timerReadyNs = now + (uint64_t)front.delayMs * 1000000ULL;
                    fCv.notify_all();
                    return false;
                }
                if (now < ep.timerReadyNs)
                    return false;
                ep.timerArmed = false;
                ep.inFlight = false;
            }
            reply = front;
            ep.replies.pop_front();
            hasReply = true;
        } else if (isIn) {
            std::vector<uint8_t> devData;
            bool haveDevData = false;
            uint8_t kind = deviceKindForSlotLocked(slotId);
            if ((kind == HUB_DEV_HUB || kind == HUB_DEV_HUB_SS) && dci == 3) {
                uint32_t hubRoute = fSlots[slotId].routeString;
                uint32_t bitmap = hubChangeBitmapLocked(hubRoute);
                if (bitmap != 0) {
                    devData.resize(2);
                    devData[0] = (uint8_t)(bitmap & 0xFF);
                    devData[1] = (uint8_t)((bitmap >> 8) & 0xFF);
                    haveDevData = true;
                    auto it = fHubs.find(hubRoute);
                    if (it != fHubs.end())
                        it->second.statusEvents++;
                }
            } else if (kind == HUB_DEV_MSC && botNextInLocked(slotId, devData)) {
                haveDevData = true;
            }
            if (haveDevData) {
                reply.data = std::move(devData);
                hasReply = true;
            } else {
                /* Idle IN endpoint with no queued data: keep TD pending in ring! */
                if (!ep.inFlight) {
                    ep.inFlight = true;
                    fCv.notify_all();
                }
                return false;
            }
        }
    }

    /* Ready to execute & complete TD: advance dequeue pointer now */
    ep.deqPtr = curDeq;
    ep.ccs = curCCS;
    {
        std::lock_guard<std::mutex> lk(fMtx);
        ep.inFlight = false;
        ep.timerArmed = false;
    }

    if (hasReply && reply.forceCC != 0) {
        if (reply.forceCC == TRB_CC_STALL) {
            std::lock_guard<std::mutex> lk(fMtx);
            ep.state = EP_HALTED;
            updateDeviceContextEpStateLocked(slotId, dci, EP_HALTED);
        }
        postEvent(td.back().phys, ((uint32_t)reply.forceCC << 24) | totalLen,
                  TRB_SET_TYPE(TRB_TYPE_TRANSFER_EVENT) | TRB_SET_SLOT(slotId) | TRB_SET_EP(dci));
        return true;
    }

    if (isIn) {
        size_t avail = reply.data.size();
        size_t toDeliver = (avail < totalLen) ? avail : totalLen;
        if (avail > totalLen) {
            std::lock_guard<std::mutex> lk(fMtx);
            ep.pendingDevFifo.assign(reply.data.begin() + toDeliver, reply.data.end());
        }

        size_t copied = 0;
        for (size_t i = 0; i < td.size(); i++) {
            size_t chunk = (toDeliver - copied < td[i].len) ? (toDeliver - copied) : td[i].len;
            if (chunk > 0) {
                checkedDmaCopy(slotId, dci, td[i].trb.param, reply.data.data() + copied, chunk,
                               true);
                copied += chunk;
            }
            if (chunk < td[i].len) {
                uint32_t residual = td[i].len - (uint32_t)chunk;
                if (td[i].trb.control & (TRB_ISP | TRB_IOC)) {
                    postEvent(td[i].phys, ((uint32_t)TRB_CC_SHORT_PACKET << 24) | residual,
                              TRB_SET_TYPE(TRB_TYPE_TRANSFER_EVENT) | TRB_SET_SLOT(slotId) |
                                  TRB_SET_EP(dci));
                }
                if (!fSingleShortPacketEvent.load(std::memory_order_acquire) && i + 1 < td.size() &&
                    (td.back().trb.control & TRB_IOC)) {
                    postEvent(td.back().phys, ((uint32_t)TRB_CC_SHORT_PACKET << 24) | td.back().len,
                              TRB_SET_TYPE(TRB_TYPE_TRANSFER_EVENT) | TRB_SET_SLOT(slotId) |
                                  TRB_SET_EP(dci));
                }
                return true;
            }
        }
        postEvent(td.back().phys, (uint32_t)TRB_CC_SUCCESS << 24,
                  TRB_SET_TYPE(TRB_TYPE_TRANSFER_EVENT) | TRB_SET_SLOT(slotId) | TRB_SET_EP(dci));
        return true;
    } else {
        std::vector<uint8_t> outBuf;
        outBuf.reserve(totalLen);
        for (const auto &e : td) {
            if (e.len > 0) {
                size_t oldSz = outBuf.size();
                outBuf.resize(oldSz + e.len);
                checkedDmaCopy(slotId, dci, e.trb.param, outBuf.data() + oldSz, e.len, false);
            }
        }
        {
            std::lock_guard<std::mutex> lk(fMtx);
            if (deviceKindForSlotLocked(slotId) == HUB_DEV_MSC)
                botHandleOutLocked(slotId, outBuf);
            fOutTransfers.push_back({slotId, dci, std::move(outBuf)});
        }
        postEvent(td.back().phys, (uint32_t)TRB_CC_SUCCESS << 24,
                  TRB_SET_TYPE(TRB_TYPE_TRANSFER_EVENT) | TRB_SET_SLOT(slotId) | TRB_SET_EP(dci));
        return true;
    }
}

void XHCISim::processEndpoint(uint32_t slotId, uint32_t dci) {
    SimEndpoint *epPtr = nullptr;
    {
        std::lock_guard<std::mutex> lk(fMtx);
        if (!fSlots[slotId].enabled)
            return;
        SimEndpoint &ep = fSlots[slotId].ep[dci];
        if (ep.state != EP_RUNNING || ep.deqPtr == 0)
            return;
        epPtr = &ep;
    }
    if (dci == 1) {
        handleControlTD(slotId, *epPtr);
    } else {
        handleNormalTD(slotId, dci, *epPtr);
    }
}

void XHCISim::controllerLoop() {
    while (fRunning.load(std::memory_order_acquire)) {
        uint32_t cmd = regRead32(kCapLen + XHCI_USBCMD);
        if (cmd & XHCI_USBCMD_HCRST) {
            handleReset();
            continue;
        }
        uint32_t sts = regRead32(kCapLen + XHCI_USBSTS);
        if (cmd & XHCI_USBCMD_RS) {
            if (sts & XHCI_USBSTS_HCH) {
                regWrite32(kCapLen + XHCI_USBSTS, sts & ~XHCI_USBSTS_HCH);
            }
        } else {
            if (!(sts & XHCI_USBSTS_HCH)) {
                regWrite32(kCapLen + XHCI_USBSTS, sts | XHCI_USBSTS_HCH);
            }
            std::this_thread::sleep_for(std::chrono::microseconds(250));
            continue;
        }

        checkPorts();
        processPendingResetRelease();
        processCommandRing();

        /* Check doorbells and running endpoints */
        for (uint32_t s = 1; s <= kMaxSlots; s++) {
            uint32_t db = dbExchange(s, kDbIdle);
            if (db != kDbIdle && db >= 1 && db < 32) {
                std::lock_guard<std::mutex> lk(fMtx);
                if (fSlots[s].enabled && fSlots[s].ep[db].state == EP_STOPPED) {
                    fSlots[s].ep[db].state = EP_RUNNING;
                    fSlots[s].ep[db].cancelRequested = false;
                    updateDeviceContextEpStateLocked(s, db, EP_RUNNING);
                }
            }
            for (uint32_t d = 1; d < 32; d++) {
                bool shouldCheck = false;
                {
                    std::lock_guard<std::mutex> lk(fMtx);
                    if (fSlots[s].enabled && fSlots[s].ep[d].state == EP_RUNNING &&
                        fSlots[s].ep[d].deqPtr != 0) {
                        shouldCheck = true;
                    }
                }
                if (shouldCheck) {
                    processEndpoint(s, d);
                }
            }
        }

        std::this_thread::sleep_for(std::chrono::microseconds(200));
    }
}
