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

XHCISim::XHCISim(uint16_t btIntrMaxPkt, bool enableHidPort1)
    : fBtIntrMaxPkt(btIntrMaxPkt), fEnableHidPort1(enableHidPort1) {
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
     * Port 1: Optional HID keyboard FS device (speed=1, CCS=1, PP=1) */
    uint32_t p0 = XHCI_PORTSC_CCS | XHCI_PORTSC_PP | (3U << 10);
    uint32_t p1 =
        fEnableHidPort1 ? (XHCI_PORTSC_CCS | XHCI_PORTSC_PP | (1U << 10)) : XHCI_PORTSC_PP;
    uint32_t initPorts[kMaxPorts] = {p0, p1, XHCI_PORTSC_PP, XHCI_PORTSC_PP};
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
        fSlots[slotId].ep[dci].replies.clear();
        fSlots[slotId].ep[dci].pendingDevFifo.clear();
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

uint32_t XHCISim::slotIdForPort(uint8_t port0based) const {
    std::lock_guard<std::mutex> lk(fMtx);
    for (uint32_t s = 1; s <= kMaxSlots; s++) {
        if (fSlots[s].enabled && fSlots[s].rootPort0 == port0based)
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
        {
            std::lock_guard<std::mutex> lk(fMtx);
            if (slotId >= 1 && slotId <= kMaxSlots) {
                fSlots[slotId] = SimSlot{};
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
            sl.address = (uint8_t)slotId;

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
                    if (dc)
                        dc->ep[d - 1] = ectx;
                }
            }
        }
        postEvent(trbPhys, (uint32_t)TRB_CC_SUCCESS << 24,
                  TRB_SET_TYPE(TRB_TYPE_CMD_COMPLETION) | TRB_SET_SLOT(slotId));
        break;
    }

    case TRB_TYPE_STOP_EP: {
        uint8_t cc = TRB_CC_SUCCESS;
        bool wasRunning = false;
        uint64_t stoppedDeq = 0;
        {
            std::lock_guard<std::mutex> lk(fMtx);
            recordTraceLocked(TRACE_CMD_STOP_EP, slotId, dci, 0, 0, 0, false);
            if (slotId >= 1 && slotId <= kMaxSlots && dci >= 1 && dci < 32) {
                SimEndpoint &ep = fSlots[slotId].ep[dci];
                if (ep.state == EP_HALTED) {
                    cc = TRB_CC_CONTEXT_STATE_ERR;
                } else {
                    wasRunning = (ep.state == EP_RUNNING);
                    stoppedDeq = ep.deqPtr;
                    ep.cancelRequested = true;
                    ep.inFlight = false;
                    ep.timerArmed = false;
                    ep.releaseHeld = false;
                    ep.state = EP_STOPPED;
                }
            }
        }
        fCv.notify_all();
        if (cc == TRB_CC_SUCCESS && wasRunning) {
            /* Per xHCI §4.6.9, Stop Endpoint emits a Transfer Event (Stopped)
             * before the Command Completion Event. */
            postEvent(stoppedDeq, (uint32_t)TRB_CC_STOPPED_LENGTH_INVALID << 24,
                      TRB_SET_TYPE(TRB_TYPE_TRANSFER_EVENT) | TRB_SET_SLOT(slotId) |
                          TRB_SET_EP(dci));
        }
        postEvent(trbPhys, (uint32_t)cc << 24,
                  TRB_SET_TYPE(TRB_TYPE_CMD_COMPLETION) | TRB_SET_SLOT(slotId));
        break;
    }

    case TRB_TYPE_RESET_EP: {
        {
            std::lock_guard<std::mutex> lk(fMtx);
            recordTraceLocked(TRACE_CMD_RESET_EP, slotId, dci, 0, 0, 0, false);
            if (slotId >= 1 && slotId <= kMaxSlots && dci >= 1 && dci < 32) {
                fSlots[slotId].ep[dci].state = EP_STOPPED;
                fSlots[slotId].ep[dci].cancelRequested = true;
            }
        }
        fCv.notify_all();
        postEvent(trbPhys, (uint32_t)TRB_CC_SUCCESS << 24,
                  TRB_SET_TYPE(TRB_TYPE_CMD_COMPLETION) | TRB_SET_SLOT(slotId));
        break;
    }

    case TRB_TYPE_SET_TR_DEQ: {
        {
            std::lock_guard<std::mutex> lk(fMtx);
            uint64_t newDeq = trb.param & ~0xFULL;
            uint8_t newDCS = (uint8_t)(trb.param & 1ULL);
            recordTraceLocked(TRACE_CMD_SET_TR_DEQ, slotId, dci, newDeq, newDCS, 0, false);
            if (slotId >= 1 && slotId <= kMaxSlots && dci >= 1 && dci < 32) {
                SimEndpoint &ep = fSlots[slotId].ep[dci];
                ep.deqPtr = newDeq;
                ep.ccs = newDCS;
                ep.cancelRequested = false;
                ep.inFlight = false;
                ep.timerArmed = false;
                ep.releaseHeld = false;
                /* Remains STOPPED until next doorbell write. */
            }
        }
        postEvent(trbPhys, (uint32_t)TRB_CC_SUCCESS << 24,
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

void XHCISim::buildStandardDescriptor(uint8_t port0, uint8_t descType, uint8_t descIdx,
                                      std::vector<uint8_t> &out) const {
    out.clear();
    if (descType == USB_DESC_DEVICE) {
        USBDeviceDescriptor d{};
        d.bLength = sizeof(d);
        d.bDescriptorType = USB_DESC_DEVICE;
        d.bcdUSB = 0x0200;
        if (port0 == 0) {
            d.bDeviceClass = 0xE0;
            d.bDeviceSubClass = 0x01;
            d.bDeviceProtocol = 0x01;
            d.bMaxPacketSize0 = 64;
            d.idVendor = 0x8087;
            d.idProduct = 0x0026;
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
        if (port0 == 0) {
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

            auto append = [&](const void *p, size_t n) {
                const uint8_t *b = (const uint8_t *)p;
                out.insert(out.end(), b, b + n);
            };
            append(&c, sizeof(c));
            append(&i, sizeof(i));
            append(&epIntr, sizeof(epIntr));
            append(&epBulkIn, sizeof(epBulkIn));
            append(&epBulkOut, sizeof(epBulkOut));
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

            auto append = [&](const void *p, size_t n) {
                const uint8_t *b = (const uint8_t *)p;
                out.insert(out.end(), b, b + n);
            };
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

void XHCISim::handleControlTD(uint32_t slotId, SimEndpoint &ep) {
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
        return;
    if (TRB_TYPE(setupTrb.control) != TRB_TYPE_SETUP_STAGE) {
        ep.deqPtr = curDeq;
        ep.ccs = curCCS;
        return;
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
        return;
    if (TRB_TYPE(nextTrb.control) == TRB_TYPE_DATA_STAGE) {
        hasData = true;
        dataTrb = nextTrb;
        dataPhys = nextPhys;
        if (!peekNextTRB(statusTrb, statusPhys))
            return;
    } else {
        statusTrb = nextTrb;
        statusPhys = nextPhys;
    }

    uint32_t dataLen = hasData ? (dataTrb.status & 0x1FFFFU) : 0;
    bool dataIn = hasData && ((dataTrb.control & TRB_DIR_IN) != 0);

    bool hasCustomReply = false;
    XHCISimReply reply{};
    uint8_t port0 = 0;
    {
        std::lock_guard<std::mutex> lk(fMtx);
        ep.lastTrbLen = dataLen;
        ep.lastTrbParam = hasData ? dataTrb.param : 0;
        port0 = fSlots[slotId].rootPort0;

        bool customEligible =
            ((setup.bmRequestType & 0x60) != 0 || setup.bRequest != USB_REQ_GET_DESCRIPTOR);
        if (customEligible && !ep.replies.empty()) {
            const XHCISimReply &front = ep.replies.front();
            if (front.holdUntilReleased) {
                if (!ep.inFlight) {
                    ep.inFlight = true;
                    ep.releaseHeld = false;
                    fCv.notify_all();
                }
                if (!ep.releaseHeld)
                    return;
                ep.inFlight = false;
                ep.releaseHeld = false;
            } else if (front.delayMs > 0) {
                uint64_t now = simNowNs();
                if (!ep.timerArmed) {
                    ep.timerArmed = true;
                    ep.inFlight = true;
                    ep.timerReadyNs = now + (uint64_t)front.delayMs * 1000000ULL;
                    fCv.notify_all();
                    return;
                }
                if (now < ep.timerReadyNs)
                    return;
                ep.timerArmed = false;
                ep.inFlight = false;
            }
            reply = front;
            ep.replies.pop_front();
            hasCustomReply = true;
        }
    }

    /* Ready to complete: advance dequeue pointer now */
    ep.deqPtr = curDeq;
    ep.ccs = curCCS;

    if (hasCustomReply && reply.forceCC != 0) {
        if (reply.forceCC == TRB_CC_STALL) {
            std::lock_guard<std::mutex> lk(fMtx);
            ep.state = EP_HALTED;
        }
        uint64_t evPtr = hasData ? dataPhys : statusPhys;
        postEvent(evPtr, ((uint32_t)reply.forceCC << 24) | dataLen,
                  TRB_SET_TYPE(TRB_TYPE_TRANSFER_EVENT) | TRB_SET_SLOT(slotId) | TRB_SET_EP(1));
        return;
    }

    std::vector<uint8_t> payload;
    if (hasCustomReply) {
        payload = reply.data;
    } else if (setup.bRequest == USB_REQ_GET_DESCRIPTOR) {
        uint8_t dt = (uint8_t)(setup.wValue >> 8);
        uint8_t di = (uint8_t)(setup.wValue & 0xFF);
        buildStandardDescriptor(port0, dt, di, payload);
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
}

void XHCISim::handleNormalTD(uint32_t slotId, uint32_t dci, SimEndpoint &ep) {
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
                return;
            /* Partial chained TD not yet fully written; wait for next tick */
            return;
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
        return;

    bool isIn = (dci & 1) != 0;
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
            if (front.holdUntilReleased) {
                if (!ep.inFlight) {
                    ep.inFlight = true;
                    ep.releaseHeld = false;
                    fCv.notify_all();
                }
                if (!ep.releaseHeld)
                    return;
                ep.inFlight = false;
                ep.releaseHeld = false;
            } else if (front.delayMs > 0) {
                uint64_t now = simNowNs();
                if (!ep.timerArmed) {
                    ep.timerArmed = true;
                    ep.inFlight = true;
                    ep.timerReadyNs = now + (uint64_t)front.delayMs * 1000000ULL;
                    fCv.notify_all();
                    return;
                }
                if (now < ep.timerReadyNs)
                    return;
                ep.timerArmed = false;
                ep.inFlight = false;
            }
            reply = front;
            ep.replies.pop_front();
            hasReply = true;
        } else if (isIn) {
            /* Idle IN endpoint with no queued data: keep TD pending in ring! */
            if (!ep.inFlight) {
                ep.inFlight = true;
                fCv.notify_all();
            }
            return;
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
        }
        postEvent(td.back().phys, ((uint32_t)reply.forceCC << 24) | totalLen,
                  TRB_SET_TYPE(TRB_TYPE_TRANSFER_EVENT) | TRB_SET_SLOT(slotId) | TRB_SET_EP(dci));
        return;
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
                if (i + 1 < td.size() && (td.back().trb.control & TRB_IOC)) {
                    postEvent(td.back().phys, ((uint32_t)TRB_CC_SHORT_PACKET << 24) | td.back().len,
                              TRB_SET_TYPE(TRB_TYPE_TRANSFER_EVENT) | TRB_SET_SLOT(slotId) |
                                  TRB_SET_EP(dci));
                }
                return;
            }
        }
        postEvent(td.back().phys, (uint32_t)TRB_CC_SUCCESS << 24,
                  TRB_SET_TYPE(TRB_TYPE_TRANSFER_EVENT) | TRB_SET_SLOT(slotId) | TRB_SET_EP(dci));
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
            fOutTransfers.push_back({slotId, dci, std::move(outBuf)});
        }
        postEvent(td.back().phys, (uint32_t)TRB_CC_SUCCESS << 24,
                  TRB_SET_TYPE(TRB_TYPE_TRANSFER_EVENT) | TRB_SET_SLOT(slotId) | TRB_SET_EP(dci));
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
        processCommandRing();

        /* Check doorbells and running endpoints */
        for (uint32_t s = 1; s <= kMaxSlots; s++) {
            uint32_t db = dbExchange(s, kDbIdle);
            if (db != kDbIdle && db >= 1 && db < 32) {
                std::lock_guard<std::mutex> lk(fMtx);
                if (fSlots[s].enabled && fSlots[s].ep[db].state == EP_STOPPED) {
                    fSlots[s].ep[db].state = EP_RUNNING;
                    fSlots[s].ep[db].cancelRequested = false;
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
