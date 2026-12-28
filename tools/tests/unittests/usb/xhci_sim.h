// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
#ifndef _XHCI_SIM_H
#define _XHCI_SIM_H

#include <stdint.h>
#include <stddef.h>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>
#include <IOKit/pci/IOPCIDevice.h>
#include "XHCI.h"

/* Additional standard xHCI 1.2 completion codes (Table 6-90) */
#ifndef TRB_CC_DATA_BUF_ERR
#define TRB_CC_DATA_BUF_ERR 2
#endif
#ifndef TRB_CC_BABBLE_ERR
#define TRB_CC_BABBLE_ERR 3
#endif
#ifndef TRB_CC_USB_TX_ERR
#define TRB_CC_USB_TX_ERR 4
#endif
#ifndef TRB_CC_TRB_ERR
#define TRB_CC_TRB_ERR 5
#endif
#ifndef TRB_CC_CONTEXT_STATE_ERR
#define TRB_CC_CONTEXT_STATE_ERR 19
#endif
#ifndef TRB_CC_STOPPED
#define TRB_CC_STOPPED 26
#endif
#ifndef TRB_CC_STOPPED_LENGTH_INVALID
#define TRB_CC_STOPPED_LENGTH_INVALID 27
#endif
#ifndef TRB_CC_STOPPED_SHORT_PACKET
#define TRB_CC_STOPPED_SHORT_PACKET 28
#endif

struct XHCISimReply {
    std::vector<uint8_t> data;
    uint32_t delayMs = 0;
    bool holdUntilReleased = false;
    uint8_t forceCC = 0; /* 0 = normal SUCCESS / SHORT_PACKET */
    /* Packet-by-packet IN delivery: 0 = deliver all at once. When > 0, one USB
     * packet of packetSize (or ep.maxPkt if 0) is DMA'd every packetDelayMs ms,
     * and the device-side stream continues across STOP_EP / SET_TR_DEQ. */
    uint32_t packetDelayMs = 0;
    uint32_t packetSize = 0;
    /* When true, park the TD in-flight until STOP_EP arrives, then complete
     * the TD right before STOP_EP takes effect. */
    bool completeOnStop = false;
    /* When true and stopped mid-stream, emit TRB_CC_STOPPED_SHORT_PACKET
     * (EDTLA = transferred bytes) instead of TRB_CC_STOPPED (TRB residual). */
    bool stopShortPacketCC = false;
};

enum SimTraceKind {
    TRACE_CMD_STOP_EP = 1,
    TRACE_CMD_RESET_EP = 2,
    TRACE_CMD_SET_TR_DEQ = 3,
    TRACE_DMA_ALLOC = 4,
    TRACE_DMA_FREE = 5,
    TRACE_DMA_ACCESS = 6,
    TRACE_XFER_COMPLETE = 7,
};

struct SimTraceEntry {
    uint64_t seq;
    SimTraceKind kind;
    uint32_t slotId;
    uint32_t dci;
    uint64_t addr;
    uint64_t len;
    uint8_t cc;
    bool wasFreed;
};

struct RecordedOutTransfer {
    uint32_t slotId;
    uint32_t dci;
    std::vector<uint8_t> data;
};

class XHCISim {
  public:
    enum HubDeviceKind : uint8_t {
        HUB_DEV_NONE = 0,
        HUB_DEV_MSC = 1,
        HUB_DEV_HUB = 2,
        HUB_DEV_BULK = 3,
        HUB_DEV_BT = 4,
        HUB_DEV_HID = 5,
        HUB_DEV_HUB_SS = 6,
    };

    explicit XHCISim(uint16_t btIntrMaxPkt = 16, bool enableHidPort1 = true,
                     bool enableBulkOnlyPort2 = false, bool enableMscPort2 = false,
                     bool enableHubPort3 = false);
    ~XHCISim();

    /* Hub topology on root port 3 (route 0).  hubAttach* are called before
     * start() to describe devices wired behind the hub (including a nested
     * hub); hubSetConnected toggles a device on a hub port at runtime. */
    void hubAttachMsc(uint32_t hubRoute, uint8_t port1based, uint32_t blocks = 4096);
    void hubAttachHub(uint32_t hubRoute, uint8_t port1based, uint8_t numPorts,
                      bool superSpeed = false);
    void hubReplaceMsc(uint32_t hubRoute, uint8_t port1based, uint32_t blocks);
    void setRootHubSuperSpeed(bool superSpeed);
    void hubSetConnected(uint32_t hubRoute, uint8_t port1based, bool connected);
    void hubSetPortChanges(uint32_t hubRoute, uint8_t port1based, uint16_t changeBits);
    void hubSetHubChanges(uint32_t hubRoute, uint8_t changeBits);

    /* Fail the first `attempts` enumeration GET_DESCRIPTOR(device, 8) control
     * requests for `route` with a STALL.  attempts <= 0 clears the fault. */
    void setFailEnumeration(uint32_t route, int attempts);
    void setFailEnumerationOnRootPort(uint8_t port0based, int attempts);
    uint32_t failedEnumerationAttempts() const;

    void attachToPCI(IOPCIDevice *pci);
    void start();
    void stop();

    /* Enqueue a programmed device reply for a specific (slot, dci).
     * For control EP0 (dci==1), this applies to vendor/class requests (bmRequestType & 0x60 != 0)
     * or any GET_STATUS/custom request when queue is non-empty. */
    void enqueueReply(uint32_t slotId, uint32_t dci, const XHCISimReply &reply);
    void clearReplies(uint32_t slotId, uint32_t dci);

    /* Simulate a physical unplug (or replug) of a root-hub port by clearing
     * (or setting) PORTSC.CCS, which the driver's hotplug poll thread notices. */
    void clearPortCCS(uint8_t port0based);
    void setPortCCS(uint8_t port0based);

    /* Fault injection: drop DISABLE_SLOT command completions so the driver's
     * Disable Slot goes unconfirmed (disabling a slot while transfers are
     * active or while the controller is wedged). */
    void setDropDisableSlot(bool drop);

    /* Physical address of a slot's device context (DCBAA entry), captured at
     * Address Device time, for DMA-lifetime assertions. */
    uint64_t deviceContextPhys(uint32_t slotId) const;

    /* Wait until an in-flight transfer is parked on holdUntilReleased, or release it. */
    bool waitUntilInFlight(uint32_t slotId, uint32_t dci, uint32_t timeoutMs);
    void releaseHeldTransfer(uint32_t slotId, uint32_t dci);

    /* Configure whether a DMA access to an already-freed buffer should actually
     * perform the raw memory write (triggering ASan heap-use-after-free) or only
     * record the violation in trace/dmaAfterFreeCount. */
    void setPerformRawDmaOnFreed(bool enable);

    /* QEMU hcd-xhci.c single-event short-packet mode: emit only the short TRB's
     * TRB_CC_SHORT_PACKET event (skip the second event on the TD's last TRB). */
    void setSingleShortPacketEvent(bool enable);

    /* Fault injection: drop STOP_EP or RESET_EP commands without answering
     * (leaving the endpoint in its current state so SET_TR_DEQ fails with
     * TRB_CC_CONTEXT_STATE_ERR), or force an endpoint into Halted state. */
    void setDropStopEp(uint32_t slotId, uint32_t dci, bool drop);
    void setDropResetEp(uint32_t slotId, uint32_t dci, bool drop);
    void forceEndpointHalted(uint32_t slotId, uint32_t dci);

    /* Hold one RESET_EP command unprocessed until the test releases it. Used
     * to observe whether the issuing transfer is still marked active (and
     * therefore whether teardown must wait before freeing slot resources). */
    void setHoldResetEp(uint32_t slotId, uint32_t dci);
    bool waitUntilResetEpHeld(uint32_t timeoutMs);
    void releaseHeldResetEp();

    /* Inspection helpers for assertions */
    uint32_t slotIdForPort(uint8_t port0based) const;
    uint32_t slotIdForPortRoute(uint8_t port0based, uint32_t route) const;
    uint32_t hubPortStatusRequestCount() const;
    uint16_t hubPortChangeBits(uint32_t hubRoute, uint8_t port1based) const;
    uint8_t hubHubChangeBits(uint32_t hubRoute) const;
    uint32_t hubClearPortFeatureCount(uint32_t hubRoute, uint8_t port1based,
                                      uint16_t feature) const;
    uint32_t hubClearHubFeatureCount(uint32_t hubRoute, uint16_t feature) const;
    uint32_t hubGetHubStatusCount(uint32_t hubRoute) const;
    uint32_t hubStatusEventCount(uint32_t hubRoute) const;
    uint32_t endpointState(uint32_t slotId,
                           uint32_t dci) const; /* 0=disabled,1=running,2=halted,3=stopped */
    uint32_t lastTrbLength(uint32_t slotId, uint32_t dci) const;
    uint64_t lastTrbParam(uint32_t slotId, uint32_t dci) const;
    uint32_t dmaAfterFreeCount() const;
    bool isDmaLive(uint64_t addr) const;
    std::vector<SimTraceEntry> snapshotTrace() const;
    void clearTrace();
    std::vector<RecordedOutTransfer> takeRecordedOutTransfers();

    /* DMA lifecycle callbacks invoked by host_iokit_runtime */
    void onDmaAlloc(void *ptr, size_t len);
    void onDmaFree(void *ptr, size_t len);
    void syncPorts();

  private:
    static constexpr size_t kBarSize = 0x10000;
    static constexpr uint32_t kCapLen = 0x20;
    static constexpr uint32_t kRtOff = 0x1000;
    static constexpr uint32_t kDbOff = 0x2000;
    static constexpr uint32_t kMaxSlots = 32;
    static constexpr uint32_t kMaxPorts = 4;

    enum EpState : uint32_t {
        EP_DISABLED = 0,
        EP_RUNNING = 1,
        EP_HALTED = 2,
        EP_STOPPED = 3,
    };

    struct SimEndpoint {
        EpState state = EP_DISABLED;
        uint8_t epType = 0;
        uint16_t maxPkt = 0;
        uint64_t deqPtr = 0;
        uint8_t ccs = 1;
        bool inFlight = false;
        bool timerArmed = false;
        uint64_t timerReadyNs = 0;
        bool cancelRequested = false;
        bool releaseHeld = false;
        uint32_t lastTrbLen = 0;
        uint64_t lastTrbParam = 0;
        bool dropStopEp = false;
        bool dropResetEp = false;
        /* Packet-by-packet IN streaming state (persists across STOP_EP) */
        bool streamActive = false;
        XHCISimReply activeStreamReply;
        size_t streamSentOffset = 0;
        uint64_t nextPacketNs = 0;
        /* Current TD partial progress (reset on TD completion or STOP_EP) */
        uint64_t curTdHeadPhys = 0;
        size_t curTdBytesCopied = 0;
        uint64_t curTdStopTrbPhys = 0;
        uint32_t curTdStopTrbResidual = 0;
        bool curTdStopShortCC = false;
        std::deque<XHCISimReply> replies;
        /* Leftover bytes from a device event larger than the host's TRB (e.g.
         * a 257-byte event on a clamped 64-byte Interrupt-IN TRB). */
        std::vector<uint8_t> pendingDevFifo;
    };

    struct SimBot {
        uint8_t state = 0; /* 0=expect CBW, 1=data-in ready, 2=data-out, 3=CSW ready */
        uint32_t tag = 0;
        uint32_t dataLen = 0;
        bool dataIn = false;
        uint32_t blocks = 4096;
        std::vector<uint8_t> data;
    };

    struct SimSlot {
        bool enabled = false;
        uint8_t rootPort0 = 0xFF;
        uint8_t speed = 0;
        uint8_t address = 0;
        uint32_t routeString = 0;
        SimEndpoint ep[32]; /* indexed by DCI 1..31 */
        SimBot bot;
    };

    struct SimHubPort {
        bool connected = false;
        bool enabled = false;
        bool powered = false;
        uint16_t changeBits = 0; /* high word: C_CONNECTION, C_ENABLE, C_RESET, SS bits */
        uint8_t deviceKind = HUB_DEV_NONE;
        uint32_t blocks = 4096;
        uint32_t clearFeatureCounts[32] = {};
    };

    struct SimHubInfo {
        uint8_t numPorts = 0;
        bool superSpeed = false;
        uint8_t hubChangeBits = 0; /* bit0 local power change, bit1 overcurrent change */
        uint32_t hubClearFeatureCounts[32] = {};
        uint32_t hubGetStatusCount = 0;
        uint32_t statusEvents = 0;
        SimHubPort ports[33]; /* 1-based */
    };

    alignas(64) uint8_t fBar[kBarSize];
    IOPCIDevice *fPci = nullptr;
    uint16_t fBtIntrMaxPkt;
    bool fEnableHidPort1;
    bool fEnableBulkOnlyPort2;
    bool fEnableMscPort2;
    bool fEnableHubPort3;
    std::unordered_map<uint32_t, SimHubInfo> fHubs; /* keyed by hub route string */
    std::atomic<uint32_t> fHubPortStatusRequests{0};
    std::atomic<bool> fDropDisableSlot{false};
    uint32_t fFailEnumRoute = 0xFFFFFFFFU;
    int fFailEnumRootPort = -1;
    int fFailEnumRemaining = 0;
    std::atomic<uint32_t> fFailEnumTriggered{0};
    bool fHoldResetEp = false;
    bool fResetEpHeld = false;
    bool fReleaseHeldResetEp = false;
    uint32_t fHoldResetSlot = 0;
    uint32_t fHoldResetDci = 0;
    uint64_t fHeldResetTrbPhys = 0;
    uint32_t fHeldResetTrbControl = 0;
    uint32_t fHeldResetSlot = 0;
    uint32_t fHeldResetDci = 0;
    uint64_t fSlotDcPhys[kMaxSlots + 1] = {};

    std::atomic<bool> fRunning{false};
    std::atomic<bool> fPerformRawDmaOnFreed{true};
    std::atomic<bool> fSingleShortPacketEvent{false};
    std::atomic<uint32_t> fDmaAfterFreeCount{0};
    std::thread fThread;

    mutable std::mutex fMtx;
    mutable std::mutex fPortMtx;
    std::condition_variable fCv;

    /* Shadow PORTSC state for xHCI §5.4.8 RW1C/RW1CS semantics */
    uint32_t fPortLogical[kMaxPorts] = {};
    uint32_t fPortLastBar[kMaxPorts] = {};

    /* Controller internal ring state */
    uint64_t fCmdDeq = 0;
    uint8_t fCmdCCS = 1;
    bool fCmdRingArmed = false;

    uint64_t fEventRingBase = 0;
    uint32_t fEventRingSize = 0;
    uint32_t fEventEnqueue = 0;
    uint8_t fEventPCS = 1;

    SimSlot fSlots[kMaxSlots + 1];

    /* Live DMA allocations and unified trace */
    std::unordered_map<uint64_t, size_t> fLiveDma;
    std::vector<SimTraceEntry> fTrace;
    uint64_t fTraceSeq = 1;
    std::vector<RecordedOutTransfer> fOutTransfers;

    /* MMIO helpers */
    uint32_t regRead32(uint32_t off) const;
    void regWrite32(uint32_t off, uint32_t v);
    uint64_t regRead64(uint32_t off) const;
    void regWrite64(uint32_t off, uint64_t v);
    uint32_t dbExchange(uint32_t slot, uint32_t newVal);

    void initRegisters();
    void controllerLoop();
    void handleReset();
    void checkPorts();
    void processCommandRing();
    void handleCommand(const XHCITRB &trb, uint64_t trbPhys);
    void processPendingResetRelease();
    bool botNextInLocked(uint32_t slotId, std::vector<uint8_t> &out);
    void botHandleOutLocked(uint32_t slotId, const std::vector<uint8_t> &out);
    void updateDeviceContextEpStateLocked(uint32_t slotId, uint32_t dci, EpState st);
    void processEndpoint(uint32_t slotId, uint32_t dci);
    bool handleControlTD(uint32_t slotId, SimEndpoint &ep, bool forceCompleteOnStop = false);
    bool handleNormalTD(uint32_t slotId, uint32_t dci, SimEndpoint &ep,
                        bool forceCompleteOnStop = false);
    uint8_t deviceKindForSlotLocked(uint32_t slotId) const;
    uint32_t mscBlocksForRouteLocked(uint32_t route) const;
    static uint32_t hubChildRoute(uint32_t hubRoute, uint8_t port1based);
    uint32_t hubChangeBitmapLocked(uint32_t hubRoute) const;
    bool handleHubClassRequestLocked(uint32_t slotId, const USBSetupPacket &setup,
                                     std::vector<uint8_t> &out);
    void buildStandardDescriptor(uint8_t port0, uint8_t devKind, uint8_t descType, uint8_t descIdx,
                                 std::vector<uint8_t> &out) const;
    bool checkedDmaCopy(uint32_t slotId, uint32_t dci, uint64_t addr, void *srcOrDst, size_t len,
                        bool writeToHost);
    void postEvent(uint64_t param, uint32_t status, uint32_t controlNoCycle);
    void recordTraceLocked(SimTraceKind kind, uint32_t slotId, uint32_t dci, uint64_t addr,
                           uint64_t len, uint8_t cc, bool wasFreed);
};

/* Global active simulator hooks */
extern void HostDmaSetHooks(void (*onAlloc)(void *, size_t), void (*onFree)(void *, size_t));
extern "C" void HostSetLogSyncHook(void (*fn)(void));
extern "C" void HostPrepareShutdown(void);
extern "C" void HostJoinKernelThreads(void);
extern bool gHostVerboseLog;

#endif /* _XHCI_SIM_H */
