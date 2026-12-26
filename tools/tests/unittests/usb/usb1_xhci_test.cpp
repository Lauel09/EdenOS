// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
/*
 * USB-1 Real-Code Unit Tests against Simulated xHCI Controller
 *
 * Compiles and drives the REAL IOUSBFamily (IOUSBController, IOUSBDevice,
 * IOUSBInterface, IOUSBPipe, IOUSBPipeV2) and REAL EdenXHCIPort +
 * EdenXHCIUSBBus directly against XHCISim (a software xHCI 1.2 MMIO
 * controller with real DMA writes to guest buffers).
 *
 * No mocks of IOUSBPipe or IOUSBController are used.
 *
 * Usage:
 *   ./usb1_xhci_test [f1|f2|f3|f4|f5|f6|all]
 */

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOService.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <IOKit/usb/IOUSBController.h>
#include <IOKit/usb/IOUSBDevice.h>
#include <IOKit/usb/IOUSBInterface.h>
#include <IOKit/usb/IOUSBPipe.h>
#include <IOKit/usb/IOUSBPipeV2.h>
#include <IOKit/usb/USB.h>

#include "EdenXHCIPort.h"
#include "EdenXHCIUSBBus.h"
#include "xhci_sim.h"

static XHCISim *gActiveSim = nullptr;
static IOUSBCompletion *const kSync = nullptr;

static void dmaAllocThunk(void *ptr, size_t len) {
    if (gActiveSim)
        gActiveSim->onDmaAlloc(ptr, len);
}

static void dmaFreeThunk(void *ptr, size_t len) {
    if (gActiveSim)
        gActiveSim->onDmaFree(ptr, len);
}

static int64_t nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

static int gFailures = 0;

#define CHECK(cond, fmt, ...)                                                                      \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "  [FAIL] %s:%d: " fmt "\n", __func__, __LINE__, ##__VA_ARGS__);       \
            gFailures++;                                                                           \
        }                                                                                          \
    } while (0)

struct TestRig {
    XHCISim sim;
    IOPCIDevice *pci = nullptr;
    EdenXHCIPort *port = nullptr;

    IOUSBDevice *btDev = nullptr;
    IOUSBInterface *btIntf = nullptr;
    IOUSBPipe *btPipe0 = nullptr;
    IOUSBPipe *btIntrIn = nullptr;
    IOUSBPipe *btBulkIn = nullptr;
    IOUSBPipe *btBulkOut = nullptr;
    uint32_t btSlot = 0;

    IOUSBDevice *hidDev = nullptr;
    IOUSBInterface *hidIntf = nullptr;
    IOUSBPipe *hidIntrIn = nullptr;
    uint32_t hidSlot = 0;

    bool ok = false;

    explicit TestRig(uint16_t btIntrMaxPkt = 16, bool enableHid = true)
        : sim(btIntrMaxPkt, enableHid) {
        gActiveSim = &sim;
        HostDmaSetHooks(dmaAllocThunk, dmaFreeThunk);

        pci = OSTypeAlloc(IOPCIDevice);
        if (!pci || !pci->init(nullptr))
            return;
        sim.attachToPCI(pci);
        sim.start();

        port = OSTypeAlloc(EdenXHCIPort);
        if (!port || !port->init(nullptr))
            return;
        if (!port->start(pci))
            return;

        /* Discover enumerated IOUSBDevice children on port */
        OSIterator *it = port->getChildIterator(gIOServicePlane);
        if (it) {
            OSObject *obj = nullptr;
            while ((obj = it->getNextObject()) != nullptr) {
                IOUSBDevice *dev = OSDynamicCast(IOUSBDevice, obj);
                if (!dev)
                    continue;
                if (dev->GetVendorID() == 0x8087 && dev->GetProductID() == 0x0026) {
                    btDev = dev;
                } else if (dev->GetVendorID() == 0x0627 && dev->GetProductID() == 0x0001) {
                    hidDev = dev;
                }
            }
            it->release();
        }

        if (!btDev) {
            fprintf(stderr, "  [RIG] BT device 0x8087:0x0026 not enumerated!\n");
            return;
        }
        btSlot = btDev->GetAddress();
        btPipe0 = btDev->GetPipeZero();
        if (btDev->SetConfiguration(btDev, 1, true) != kIOReturnSuccess) {
            fprintf(stderr, "  [RIG] btDev->SetConfiguration(1) failed!\n");
            return;
        }
        btIntf = findFirstInterface(btDev);
        if (!btIntf) {
            fprintf(stderr, "  [RIG] btIntf not found!\n");
            return;
        }
        btIntf->open(btDev);

        {
            IOUSBFindEndpointRequest req{};
            req.type = kUSBInterrupt;
            req.direction = kUSBIn;
            req.maxPacketSize = 0;
            req.interval = 0;
            btIntrIn = btIntf->FindNextPipe(nullptr, &req);
        }
        {
            IOUSBFindEndpointRequest req{};
            req.type = kUSBBulk;
            req.direction = kUSBIn;
            req.maxPacketSize = 0;
            req.interval = 0;
            btBulkIn = btIntf->FindNextPipe(nullptr, &req);
        }
        {
            IOUSBFindEndpointRequest req{};
            req.type = kUSBBulk;
            req.direction = kUSBOut;
            req.maxPacketSize = 0;
            req.interval = 0;
            btBulkOut = btIntf->FindNextPipe(nullptr, &req);
        }

        if (!btPipe0 || !btIntrIn || !btBulkIn || !btBulkOut) {
            fprintf(stderr, "  [RIG] missing BT pipes: p0=%p intr=%p bin=%p bout=%p\n",
                    (void *)btPipe0, (void *)btIntrIn, (void *)btBulkIn, (void *)btBulkOut);
            return;
        }

        if (enableHid) {
            if (!hidDev) {
                fprintf(stderr, "  [RIG] HID device 0x0627:0x0001 not enumerated!\n");
                return;
            }
            hidSlot = hidDev->GetAddress();
            if (hidDev->SetConfiguration(hidDev, 1, true) != kIOReturnSuccess) {
                fprintf(stderr, "  [RIG] hidDev->SetConfiguration(1) failed!\n");
                return;
            }
            hidIntf = findFirstInterface(hidDev);
            if (!hidIntf) {
                fprintf(stderr, "  [RIG] hidIntf not found!\n");
                return;
            }
            hidIntf->open(hidDev);
            IOUSBFindEndpointRequest req{};
            req.type = kUSBInterrupt;
            req.direction = kUSBIn;
            hidIntrIn = hidIntf->FindNextPipe(nullptr, &req);
            if (!hidIntrIn) {
                fprintf(stderr, "  [RIG] missing HID intr pipe!\n");
                return;
            }
        }

        ok = true;
    }

    static IOUSBInterface *findFirstInterface(IOUSBDevice *dev) {
        IOUSBInterface *found = nullptr;
        OSIterator *it = dev->getChildIterator(gIOServicePlane);
        if (it) {
            OSObject *obj = nullptr;
            while ((obj = it->getNextObject()) != nullptr) {
                IOUSBInterface *intf = OSDynamicCast(IOUSBInterface, obj);
                if (intf) {
                    found = intf;
                    break;
                }
            }
            it->release();
        }
        return found;
    }

    ~TestRig() {
        if (hidIntf) {
            hidIntf->close(hidDev);
            hidIntf->stop(hidDev);
        }
        if (btIntf) {
            btIntf->close(btDev);
            btIntf->stop(btDev);
        }
        HostPrepareShutdown();
        if (port) {
            port->stop(pci);
        }
        HostJoinKernelThreads();
        sim.stop();
        HostDmaSetHooks(nullptr, nullptr);
        gActiveSim = nullptr;

        if (hidIntf)
            hidIntf->release();
        if (btIntf)
            btIntf->release();
        if (hidDev)
            hidDev->release();
        if (btDev)
            btDev->release();
        if (port)
            port->release();
        if (pci)
            pci->release();
    }
};

static std::vector<uint8_t> makePattern(size_t n, uint8_t seed) {
    std::vector<uint8_t> v(n);
    for (size_t i = 0; i < n; i++) {
        v[i] = (uint8_t)((seed + i * 7 + (i >> 4)) & 0xFF);
    }
    return v;
}

struct AsyncCapture {
    bool called = false;
    IOReturn status = kIOReturnError;
    UInt32 remaining = 0xDEADBEEF;
};

static void asyncCallback(void *target, void *parameter, IOReturn status, UInt32 remaining) {
    (void)target;
    AsyncCapture *cap = (AsyncCapture *)parameter;
    if (cap) {
        cap->called = true;
        cap->status = status;
        cap->remaining = remaining;
    }
}

/* ============================================================================
 * F1: bytesRead / wLenDone report the real transfer length for control,
 *     bulk and interrupt, including short packets, IOUSBPipeV2, and async.
 * ============================================================================ */
static void test_f1_actual_lengths() {
    printf("=== TEST F1: Actual transfer lengths (control, bulk, interrupt, short packets) ===\n");
    TestRig rig(16, true);
    CHECK(rig.ok, "TestRig initialization failed");
    if (!rig.ok)
        return;

    /* 1a. Control IN short packet: ask 64B, device replies 13B */
    {
        auto payload = makePattern(13, 0xA0);
        XHCISimReply rep;
        rep.data = payload;
        rig.sim.enqueueReply(rig.btSlot, 1, rep);

        uint8_t buf[64];
        memset(buf, 0xCC, sizeof(buf));
        IOUSBDevRequest req{};
        req.bmRequestType = 0xC0; /* Vendor IN */
        req.bRequest = 0x05;
        req.wValue = 0;
        req.wIndex = 0;
        req.wLength = sizeof(buf);
        req.pData = buf;
        req.wLenDone = 0xFFFF;

        IOReturn kr = rig.btDev->DeviceRequest(&req);
        CHECK(kr == kIOReturnSuccess, "Control IN failed: 0x%x", kr);
        CHECK(req.wLenDone == 13, "Control IN wLenDone=%u expected 13", req.wLenDone);
        CHECK(memcmp(buf, payload.data(), 13) == 0, "Control IN payload mismatch");
    }

    /* 1b. Bulk IN short packet via IOUSBPipe::Read: ask 512B, device replies 37B */
    {
        auto payload = makePattern(37, 0x31);
        XHCISimReply rep;
        rep.data = payload;
        rig.sim.enqueueReply(rig.btSlot, 5, rep); /* EP2 IN -> DCI 5 */

        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(512, kIODirectionIn);
        memset(buf->getBytesNoCopy(), 0xEE, 512);
        IOByteCount bytesRead = 9999;

        IOReturn kr = rig.btBulkIn->Read(buf, 1000, 1000, 512, kSync, &bytesRead);
        CHECK(kr == kIOReturnSuccess, "Bulk IN Read failed: 0x%x", kr);
        CHECK(bytesRead == 37, "Bulk IN bytesRead=%llu expected 37", (unsigned long long)bytesRead);
        CHECK(memcmp(buf->getBytesNoCopy(), payload.data(), 37) == 0, "Bulk IN payload mismatch");
        buf->release();
    }

    /* 1c. Bulk IN short packet via IOUSBPipeV2::Read with reqCount < bufLen */
    {
        IOUSBPipeV2 *v2 = OSTypeAlloc(IOUSBPipeV2);
        bool initOk = v2 && v2->InitToEndpoint(rig.btBulkIn->GetEndpointDescriptor(), nullptr,
                                               rig.btDev->GetSpeed(), rig.btSlot,
                                               rig.btDev->GetBus(), rig.btDev, rig.btIntf);
        CHECK(initOk, "IOUSBPipeV2::InitToEndpoint failed");
        if (initOk) {
            auto payload = makePattern(29, 0x55);
            XHCISimReply rep;
            rep.data = payload;
            rig.sim.enqueueReply(rig.btSlot, 5, rep);

            IOBufferMemoryDescriptor *buf =
                IOBufferMemoryDescriptor::withCapacity(512, kIODirectionIn);
            memset(buf->getBytesNoCopy(), 0xDD, 512);
            IOByteCount bytesRead = 9999;

            IOReturn kr = v2->Read(0, buf, 1000, 1000, 256, kSync, &bytesRead);
            CHECK(kr == kIOReturnSuccess, "IOUSBPipeV2::Read failed: 0x%x", kr);
            CHECK(bytesRead == 29, "IOUSBPipeV2::Read bytesRead=%llu expected 29",
                  (unsigned long long)bytesRead);
            CHECK(memcmp(buf->getBytesNoCopy(), payload.data(), 29) == 0,
                  "IOUSBPipeV2::Read payload mismatch");
            buf->release();
        }
        if (v2)
            v2->release();
    }

    /* 1d. Bulk IN async completion reports real bufferSizeRemaining (reqCount - actual) */
    {
        auto payload = makePattern(41, 0x77);
        XHCISimReply rep;
        rep.data = payload;
        rig.sim.enqueueReply(rig.btSlot, 5, rep);

        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(512, kIODirectionIn);
        AsyncCapture cap{};
        IOUSBCompletion comp{};
        comp.target = nullptr;
        comp.action = asyncCallback;
        comp.parameter = &cap;

        IOReturn kr = rig.btBulkIn->Read(buf, 1000, 1000, 200, &comp, nullptr);
        CHECK(kr == kIOReturnSuccess, "Bulk IN async Read failed: 0x%x", kr);
        CHECK(cap.called, "Bulk IN async completion not invoked");
        CHECK(cap.remaining == (200 - 41), "Bulk IN async bufferSizeRemaining=%u expected %u",
              cap.remaining, 200 - 41);
        CHECK(memcmp(buf->getBytesNoCopy(), payload.data(), 41) == 0,
              "Bulk IN async payload mismatch");
        buf->release();
    }

    /* 1e. Bulk OUT honours reqCount < buffer->getLength() and reports remaining=0 */
    {
        rig.sim.takeRecordedOutTransfers(); /* flush */
        auto payload = makePattern(19, 0x91);
        IOBufferMemoryDescriptor *buf =
            IOBufferMemoryDescriptor::withCapacity(128, kIODirectionOut);
        memset(buf->getBytesNoCopy(), 0xAA, 128);
        memcpy(buf->getBytesNoCopy(), payload.data(), 19);

        AsyncCapture cap{};
        IOUSBCompletion comp{};
        comp.action = asyncCallback;
        comp.parameter = &cap;

        IOReturn kr = rig.btBulkOut->Write(buf, 1000, 1000, 19, &comp);
        CHECK(kr == kIOReturnSuccess, "Bulk OUT Write failed: 0x%x", kr);
        CHECK(cap.called && cap.remaining == 0, "Bulk OUT async completion called=%d remaining=%u",
              cap.called, cap.remaining);
        auto outs = rig.sim.takeRecordedOutTransfers();
        CHECK(outs.size() == 1 && outs[0].data.size() == 19,
              "Bulk OUT recorded count=%zu len=%zu expected 1 len=19", outs.size(),
              outs.empty() ? 0 : outs[0].data.size());
        if (!outs.empty() && outs[0].data.size() == 19) {
            CHECK(memcmp(outs[0].data.data(), payload.data(), 19) == 0,
                  "Bulk OUT payload mismatch");
        }
        buf->release();
    }

    /* 1f. Interrupt IN short packet: ask 16B, device replies 7B */
    {
        auto payload = makePattern(7, 0x11);
        XHCISimReply rep;
        rep.data = payload;
        rig.sim.enqueueReply(rig.btSlot, 3, rep); /* EP1 IN -> DCI 3 */

        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(16, kIODirectionIn);
        memset(buf->getBytesNoCopy(), 0xFF, 16);
        IOByteCount bytesRead = 9999;

        IOReturn kr = rig.btIntrIn->Read(buf, 0, 0, 16, kSync, &bytesRead);
        CHECK(kr == kIOReturnSuccess, "Interrupt IN Read failed: 0x%x", kr);
        CHECK(bytesRead == 7, "Interrupt IN bytesRead=%llu expected 7",
              (unsigned long long)bytesRead);
        CHECK(memcmp(buf->getBytesNoCopy(), payload.data(), 7) == 0,
              "Interrupt IN payload mismatch");
        buf->release();
    }
}

/* ============================================================================
 * F2: Interrupt-IN delivers events longer than one packet without losing or
 *     truncating data. HID reports must still work.
 * ============================================================================ */
static void test_f2_multipacket_interrupt_and_hid() {
    printf("=== TEST F2: Multi-packet Interrupt-IN (257B HCI event) + HID boot reports ===\n");
    TestRig rig(16, true); /* BT Intr EP1 IN wMaxPacketSize = 16; HID EP1 IN = 8 */
    CHECK(rig.ok, "TestRig initialization failed");
    if (!rig.ok)
        return;

    /* 2a. 257-byte HCI event (16 * 16 + 1 = 17 USB packets) on 16B maxPacket endpoint */
    {
        auto evt = makePattern(257, 0x04);
        evt[0] = 0xFF; /* vendor HCI event code */
        evt[1] = 255;  /* param len = 255 -> total 257 bytes */
        XHCISimReply rep;
        rep.data = evt;
        rig.sim.enqueueReply(rig.btSlot, 3, rep);

        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(260, kIODirectionIn);
        memset(buf->getBytesNoCopy(), 0xBB, 260);
        IOByteCount bytesRead = 0;

        IOReturn kr = rig.btIntrIn->Read(buf, 0, 0, 260, kSync, &bytesRead);
        CHECK(kr == kIOReturnSuccess, "257B Interrupt IN Read failed: 0x%x", kr);
        CHECK(bytesRead == 257, "257B Interrupt IN bytesRead=%llu expected 257",
              (unsigned long long)bytesRead);
        if (bytesRead == 257) {
            CHECK(memcmp(buf->getBytesNoCopy(), evt.data(), 257) == 0,
                  "257B Interrupt IN payload mismatch");
        }
        buf->release();
    }

    /* 2b. Second multi-packet event (70 bytes = 4*16 + 6) verifies no leftover FIFO corruption */
    {
        auto evt = makePattern(70, 0x42);
        XHCISimReply rep;
        rep.data = evt;
        rig.sim.enqueueReply(rig.btSlot, 3, rep);

        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(260, kIODirectionIn);
        memset(buf->getBytesNoCopy(), 0xCC, 260);
        IOByteCount bytesRead = 0;

        IOReturn kr = rig.btIntrIn->Read(buf, 0, 0, 260, kSync, &bytesRead);
        CHECK(kr == kIOReturnSuccess, "70B Interrupt IN Read failed: 0x%x", kr);
        CHECK(bytesRead == 70, "70B Interrupt IN bytesRead=%llu expected 70",
              (unsigned long long)bytesRead);
        if (bytesRead == 70) {
            CHECK(memcmp(buf->getBytesNoCopy(), evt.data(), 70) == 0,
                  "70B Interrupt IN payload mismatch");
        }
        buf->release();
    }

    /* 2c. Exact-multiple multi-packet read (64B requested, 64B sent = 4*16B) */
    {
        auto evt = makePattern(64, 0x88);
        XHCISimReply rep;
        rep.data = evt;
        rig.sim.enqueueReply(rig.btSlot, 3, rep);

        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(64, kIODirectionIn);
        IOByteCount bytesRead = 0;
        IOReturn kr = rig.btIntrIn->Read(buf, 0, 0, 64, kSync, &bytesRead);
        CHECK(kr == kIOReturnSuccess, "64B Interrupt IN Read failed: 0x%x", kr);
        CHECK(bytesRead == 64, "64B Interrupt IN bytesRead=%llu expected 64",
              (unsigned long long)bytesRead);
        if (bytesRead == 64) {
            CHECK(memcmp(buf->getBytesNoCopy(), evt.data(), 64) == 0,
                  "64B Interrupt IN payload mismatch");
        }
        buf->release();
    }

    /* 2d. HID Boot Keyboard 8-byte reports still work across repeated polls */
    {
        std::vector<uint8_t> rep1 = {0x02, 0x00, 0x04, 0x05, 0x00, 0x00, 0x00, 0x00};
        std::vector<uint8_t> rep2 = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        XHCISimReply r1;
        r1.data = rep1;
        XHCISimReply r2;
        r2.data = rep2;
        rig.sim.enqueueReply(rig.hidSlot, 3, r1);
        rig.sim.enqueueReply(rig.hidSlot, 3, r2);

        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(8, kIODirectionIn);
        IOByteCount bytesRead = 0;

        IOReturn kr1 = rig.hidIntrIn->Read(buf, 0, 0, 8, kSync, &bytesRead);
        CHECK(kr1 == kIOReturnSuccess && bytesRead == 8, "HID report 1 failed: kr=0x%x len=%llu",
              kr1, (unsigned long long)bytesRead);
        CHECK(memcmp(buf->getBytesNoCopy(), rep1.data(), 8) == 0, "HID report 1 mismatch");

        bytesRead = 0;
        IOReturn kr2 = rig.hidIntrIn->Read(buf, 0, 0, 8, kSync, &bytesRead);
        CHECK(kr2 == kIOReturnSuccess && bytesRead == 8, "HID report 2 failed: kr=0x%x len=%llu",
              kr2, (unsigned long long)bytesRead);
        CHECK(memcmp(buf->getBytesNoCopy(), rep2.data(), 8) == 0, "HID report 2 mismatch");
        buf->release();
    }
}

/* ============================================================================
 * F3: Caller timeouts are honoured. Zero keeps today's default.
 * ============================================================================ */
static void test_f3_timeouts() {
    printf("=== TEST F3: Caller timeouts honoured; 0 keeps default ===\n");
    TestRig rig(16, true);
    CHECK(rig.ok, "TestRig initialization failed");
    if (!rig.ok)
        return;

    /* 3a. Bulk IN with explicit short timeout (50ms) does NOT wait 5000ms */
    {
        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(64, kIODirectionIn);
        IOByteCount bytesRead = 0;
        int64_t t0 = nowMs();
        IOReturn kr = rig.btBulkIn->Read(buf, 50, 50, 64, kSync, &bytesRead);
        int64_t elapsed = nowMs() - t0;
        CHECK(kr != kIOReturnSuccess, "Bulk IN short timeout unexpectedly succeeded");
        CHECK(elapsed >= 35 && elapsed < 400,
              "Bulk IN 50ms timeout took %lld ms (expected 35..400ms)", (long long)elapsed);
        /* Recover pipe if stale before F6 fixes timeout status */
        if (rig.btBulkIn->GetPipeStatus() == kIOUSBPipeStalled)
            rig.btBulkIn->ClearPipeStall(false);
        buf->release();
    }

    /* 3b. Bulk IN delayed reply (80ms) succeeds when caller timeout is 300ms */
    {
        XHCISimReply rep;
        rep.data = makePattern(12, 0x20);
        rep.delayMs = 80;
        rig.sim.enqueueReply(rig.btSlot, 5, rep);

        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(64, kIODirectionIn);
        IOByteCount bytesRead = 0;
        int64_t t0 = nowMs();
        IOReturn kr = rig.btBulkIn->Read(buf, 300, 300, 64, kSync, &bytesRead);
        int64_t elapsed = nowMs() - t0;
        CHECK(kr == kIOReturnSuccess, "Bulk IN 80ms reply with 300ms timeout failed: 0x%x (%lldms)",
              kr, (long long)elapsed);
        CHECK(elapsed >= 60 && elapsed < 350, "Bulk IN 80ms reply elapsed=%lldms",
              (long long)elapsed);
        buf->release();
    }

    /* 3c. Control IN with explicit short timeout (50ms) does NOT wait 1000ms */
    {
        XHCISimReply rep;
        rep.data = makePattern(8, 0x60);
        rep.holdUntilReleased = true;
        rig.sim.enqueueReply(rig.btSlot, 1, rep);

        uint8_t buf[8] = {};
        IOUSBDevRequest req{};
        req.bmRequestType = 0xC0;
        req.bRequest = 0x09;
        req.wLength = sizeof(buf);
        req.pData = buf;

        int64_t t0 = nowMs();
        IOReturn kr = rig.btDev->DeviceRequest(&req, 50, 50, nullptr);
        int64_t elapsed = nowMs() - t0;
        CHECK(kr != kIOReturnSuccess, "Control IN 50ms timeout unexpectedly succeeded");
        CHECK(elapsed >= 35 && elapsed < 400,
              "Control IN 50ms timeout took %lld ms (expected 35..400ms)", (long long)elapsed);
        rig.sim.releaseHeldTransfer(rig.btSlot, 1);
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        rig.sim.clearReplies(rig.btSlot, 1);
    }

    /* 3d. Zero timeout on Interrupt IN keeps default (~20ms) */
    {
        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(16, kIODirectionIn);
        IOByteCount bytesRead = 0;
        int64_t t0 = nowMs();
        IOReturn kr = rig.btIntrIn->Read(buf, 0, 0, 16, kSync, &bytesRead);
        int64_t elapsed = nowMs() - t0;
        CHECK(kr != kIOReturnSuccess, "Idle Interrupt IN unexpectedly succeeded");
        CHECK(elapsed >= 10 && elapsed < 250,
              "Interrupt IN default timeout took %lld ms (expected 10..250ms)", (long long)elapsed);
        if (rig.btIntrIn->GetPipeStatus() == kIOUSBPipeStalled)
            rig.btIntrIn->ClearPipeStall(false);
        buf->release();
    }

    /* 3e. Zero timeout on Bulk IN keeps default (5000ms -> 100ms delayed reply succeeds) */
    {
        XHCISimReply rep;
        rep.data = makePattern(16, 0x71);
        rep.delayMs = 100;
        rig.sim.enqueueReply(rig.btSlot, 5, rep);

        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(64, kIODirectionIn);
        IOByteCount bytesRead = 0;
        IOReturn kr = rig.btBulkIn->Read(buf, 0, 0, 64, kSync, &bytesRead);
        CHECK(kr == kIOReturnSuccess, "Bulk IN default timeout (0,0) failed on 100ms reply: 0x%x",
              kr);
        buf->release();
    }
}

/* Helper: verify STOP_EP -> SET_TR_DEQ happened before DMA free of targetAddr */
static void verifyStopDeqBeforeFree(const char *label, const std::vector<SimTraceEntry> &trace,
                                    uint32_t slotId, uint32_t dci, uint64_t dmaAddr) {
    uint64_t stopSeq = 0;
    uint64_t deqSeq = 0;
    uint64_t freeSeq = 0;
    for (const auto &e : trace) {
        if (e.slotId == slotId && e.dci == dci) {
            if (e.kind == TRACE_CMD_STOP_EP && stopSeq == 0)
                stopSeq = e.seq;
            if (e.kind == TRACE_CMD_SET_TR_DEQ && stopSeq != 0 && deqSeq == 0)
                deqSeq = e.seq;
        }
        if (e.kind == TRACE_DMA_FREE && dmaAddr != 0 && dmaAddr >= e.addr &&
            dmaAddr < e.addr + e.len) {
            freeSeq = e.seq;
        }
    }
    CHECK(stopSeq != 0, "%s: missing STOP_EP command for slot=%u dci=%u", label, slotId, dci);
    CHECK(deqSeq != 0, "%s: missing SET_TR_DEQ command after STOP_EP for slot=%u dci=%u", label,
          slotId, dci);
    CHECK(stopSeq < deqSeq, "%s: STOP_EP (seq=%llu) must precede SET_TR_DEQ (seq=%llu)", label,
          (unsigned long long)stopSeq, (unsigned long long)deqSeq);
    if (freeSeq != 0) {
        CHECK(deqSeq < freeSeq,
              "%s: SET_TR_DEQ (seq=%llu) must precede DMA free (seq=%llu) of 0x%llx", label,
              (unsigned long long)deqSeq, (unsigned long long)freeSeq, (unsigned long long)dmaAddr);
    }
}

/* ============================================================================
 * F4: Timed-out transfer is removed from xHCI ring (Stop Endpoint + Set TR
 *     Dequeue Pointer) before its DMA buffer is freed; late completion after
 *     timeout must NOT touch freed memory (ASan/UBSan clean).
 * ============================================================================ */
static void test_f4_stop_deq_before_dma_free() {
    printf("=== TEST F4: Stop EP + Set TR Deq before DMA free (late completion under ASan) ===\n");
    TestRig rig(16, true);
    CHECK(rig.ok, "TestRig initialization failed");
    if (!rig.ok)
        return;

    /* 4a. Bulk IN timeout followed immediately by late hardware completion */
    {
        rig.sim.clearTrace();
        XHCISimReply held;
        held.data = makePattern(64, 0xD1);
        held.holdUntilReleased = true;
        rig.sim.enqueueReply(rig.btSlot, 5, held);

        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(64, kIODirectionIn);
        IOByteCount bytesRead = 0;
        /* Short timeout (50ms; on BEFORE code this takes 5000ms and STILL frees bounce!) */
        IOReturn kr = rig.btBulkIn->Read(buf, 50, 50, 64, kSync, &bytesRead);
        uint64_t dmaAddr = rig.sim.lastTrbParam(rig.btSlot, 5);
        CHECK(kr != kIOReturnSuccess, "Bulk IN held read unexpectedly succeeded");

        /* Now release the held transfer AFTER Read() returned and freed the bounce buffer!
         * If the TRB is still on the ring, XHCISim performs a real DMA memcpy into freed
         * memory -> immediate ASan heap-use-after-free AND dmaAfterFreeCount > 0. */
        rig.sim.releaseHeldTransfer(rig.btSlot, 5);
        std::this_thread::sleep_for(std::chrono::milliseconds(30));

        CHECK(rig.sim.dmaAfterFreeCount() == 0,
              "Bulk IN late completion touched freed DMA buffer! count=%u",
              rig.sim.dmaAfterFreeCount());
        verifyStopDeqBeforeFree("Bulk-IN timeout", rig.sim.snapshotTrace(), rig.btSlot, 5, dmaAddr);

        /* Verify the endpoint is still usable for a fresh transfer */
        rig.sim.clearReplies(rig.btSlot, 5);
        if (rig.btBulkIn->GetPipeStatus() == kIOUSBPipeStalled)
            rig.btBulkIn->ClearPipeStall(false);
        auto fresh = makePattern(24, 0x33);
        XHCISimReply rep;
        rep.data = fresh;
        rig.sim.enqueueReply(rig.btSlot, 5, rep);
        bytesRead = 0;
        kr = rig.btBulkIn->Read(buf, 500, 500, 64, kSync, &bytesRead);
        CHECK(kr == kIOReturnSuccess, "Bulk IN follow-up read after timeout failed: 0x%x", kr);
        CHECK(memcmp(buf->getBytesNoCopy(), fresh.data(), 24) == 0,
              "Bulk IN follow-up data mismatch");
        buf->release();
    }

    /* 4b. Control IN timeout followed by late completion */
    {
        rig.sim.clearTrace();
        XHCISimReply held;
        held.data = makePattern(16, 0xE2);
        held.holdUntilReleased = true;
        rig.sim.enqueueReply(rig.btSlot, 1, held);

        uint8_t buf[16] = {};
        IOUSBDevRequest req{};
        req.bmRequestType = 0xC0;
        req.bRequest = 0x0A;
        req.wLength = sizeof(buf);
        req.pData = buf;

        IOReturn kr = rig.btDev->DeviceRequest(&req, 50, 50, nullptr);
        uint64_t dmaAddr = rig.sim.lastTrbParam(rig.btSlot, 1);
        CHECK(kr != kIOReturnSuccess, "Control IN held read unexpectedly succeeded");

        rig.sim.releaseHeldTransfer(rig.btSlot, 1);
        std::this_thread::sleep_for(std::chrono::milliseconds(30));

        CHECK(rig.sim.dmaAfterFreeCount() == 0,
              "Control IN late completion touched freed DMA buffer! count=%u",
              rig.sim.dmaAfterFreeCount());
        verifyStopDeqBeforeFree("Control-IN timeout", rig.sim.snapshotTrace(), rig.btSlot, 1,
                                dmaAddr);

        /* Follow-up control transfer succeeds */
        rig.sim.clearReplies(rig.btSlot, 1);
        auto fresh = makePattern(10, 0x44);
        XHCISimReply rep;
        rep.data = fresh;
        rig.sim.enqueueReply(rig.btSlot, 1, rep);
        memset(buf, 0, sizeof(buf));
        req.wLength = 16;
        req.wLenDone = 0;
        kr = rig.btDev->DeviceRequest(&req, 500, 500, nullptr);
        CHECK(kr == kIOReturnSuccess, "Control IN follow-up failed: 0x%x", kr);
        CHECK(memcmp(buf, fresh.data(), 10) == 0, "Control IN follow-up mismatch");
    }

    /* 4c. Interrupt IN timeout followed by late completion */
    {
        rig.sim.clearTrace();
        XHCISimReply held;
        held.data = makePattern(32, 0xF3);
        held.holdUntilReleased = true;
        rig.sim.enqueueReply(rig.btSlot, 3, held);

        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(64, kIODirectionIn);
        IOByteCount bytesRead = 0;
        IOReturn kr = rig.btIntrIn->Read(buf, 0, 0, 64, kSync, &bytesRead);
        uint64_t dmaAddr = rig.sim.lastTrbParam(rig.btSlot, 3);
        CHECK(kr != kIOReturnSuccess, "Interrupt IN held read unexpectedly succeeded");

        rig.sim.releaseHeldTransfer(rig.btSlot, 3);
        std::this_thread::sleep_for(std::chrono::milliseconds(30));

        CHECK(rig.sim.dmaAfterFreeCount() == 0,
              "Interrupt IN late completion touched freed DMA buffer! count=%u",
              rig.sim.dmaAfterFreeCount());
        verifyStopDeqBeforeFree("Interrupt-IN timeout", rig.sim.snapshotTrace(), rig.btSlot, 3,
                                dmaAddr);

        /* Follow-up Interrupt IN succeeds */
        rig.sim.clearReplies(rig.btSlot, 3);
        if (rig.btIntrIn->GetPipeStatus() == kIOUSBPipeStalled)
            rig.btIntrIn->ClearPipeStall(false);
        auto fresh = makePattern(12, 0x55);
        XHCISimReply rep;
        rep.data = fresh;
        rig.sim.enqueueReply(rig.btSlot, 3, rep);
        kr = rig.btIntrIn->Read(buf, 0, 0, 64, kSync, &bytesRead);
        CHECK(kr == kIOReturnSuccess, "Interrupt IN follow-up failed: 0x%x", kr);
        CHECK(memcmp(buf->getBytesNoCopy(), fresh.data(), 12) == 0,
              "Interrupt IN follow-up mismatch");
        buf->release();
    }
}

/* ============================================================================
 * F5: UIMAbortPipe cancels the pending transfer and wakes the blocked caller
 *     with kIOReturnAborted (under ASan+UBSan).
 * ============================================================================ */
static void test_f5_abort_pipe() {
    printf("=== TEST F5: UIMAbortPipe cancels pending transfer and wakes caller with "
           "kIOReturnAborted ===\n");
    TestRig rig(16, true);
    CHECK(rig.ok, "TestRig initialization failed");
    if (!rig.ok)
        return;

    /* 5a. Abort during blocked Bulk IN read (5000ms timeout) */
    {
        rig.sim.clearTrace();
        XHCISimReply held;
        held.data = makePattern(64, 0xB1);
        held.holdUntilReleased = true;
        rig.sim.enqueueReply(rig.btSlot, 5, held);

        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(64, kIODirectionIn);
        std::atomic<IOReturn> readResult{kIOReturnError};
        std::atomic<int64_t> readElapsed{0};
        IOByteCount bytesRead = 0;

        std::thread reader([&]() {
            int64_t t0 = nowMs();
            IOReturn r = rig.btBulkIn->Read(buf, 5000, 5000, 64, kSync, &bytesRead);
            readElapsed.store(nowMs() - t0);
            readResult.store(r);
        });

        bool inFlight = rig.sim.waitUntilInFlight(rig.btSlot, 5, 1000);
        CHECK(inFlight, "Bulk IN transfer never reached in-flight state");
        std::this_thread::sleep_for(std::chrono::milliseconds(15));

        IOReturn abortRet = rig.btBulkIn->Abort();
        CHECK(abortRet == kIOReturnSuccess, "btBulkIn->Abort() returned 0x%x", abortRet);

        reader.join();
        uint64_t dmaAddr = rig.sim.lastTrbParam(rig.btSlot, 5);
        rig.sim.releaseHeldTransfer(rig.btSlot, 5);
        std::this_thread::sleep_for(std::chrono::milliseconds(20));

        CHECK(readResult.load() == kIOReturnAborted,
              "Aborted Bulk IN returned 0x%x expected kIOReturnAborted (0x%x)", readResult.load(),
              kIOReturnAborted);
        CHECK(readElapsed.load() < 500,
              "Aborted Bulk IN took %lld ms (expected < 500ms, not 5000ms)",
              (long long)readElapsed.load());
        CHECK(rig.sim.dmaAfterFreeCount() == 0, "Aborted Bulk IN DMA-after-free count=%u",
              rig.sim.dmaAfterFreeCount());
        verifyStopDeqBeforeFree("Bulk-IN abort", rig.sim.snapshotTrace(), rig.btSlot, 5, dmaAddr);

        /* Follow-up Bulk IN transfer succeeds cleanly after abort */
        rig.sim.clearReplies(rig.btSlot, 5);
        auto fresh = makePattern(18, 0x62);
        XHCISimReply rep;
        rep.data = fresh;
        rig.sim.enqueueReply(rig.btSlot, 5, rep);
        bytesRead = 0;
        IOReturn kr = rig.btBulkIn->Read(buf, 500, 500, 64, kSync, &bytesRead);
        CHECK(kr == kIOReturnSuccess, "Follow-up Bulk IN after Abort failed: 0x%x", kr);
        CHECK(memcmp(buf->getBytesNoCopy(), fresh.data(), 18) == 0,
              "Follow-up Bulk IN data mismatch");
        buf->release();
    }

    /* 5b. Abort during blocked Interrupt IN read */
    {
        rig.sim.clearTrace();
        XHCISimReply held;
        held.data = makePattern(16, 0xB2);
        held.holdUntilReleased = true;
        rig.sim.enqueueReply(rig.btSlot, 3, held);

        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(32, kIODirectionIn);
        std::atomic<IOReturn> readResult{kIOReturnError};
        IOByteCount bytesRead = 0;

        /* Use a direct controller Read or pipe Read; default interrupt timeout is 20ms,
         * so trigger Abort as soon as the transfer is in-flight (< 5ms). */
        std::thread reader([&]() {
            IOReturn r = rig.btIntrIn->Read(buf, 0, 0, 32, kSync, &bytesRead);
            readResult.store(r);
        });

        bool inFlight = rig.sim.waitUntilInFlight(rig.btSlot, 3, 500);
        CHECK(inFlight, "Interrupt IN transfer never reached in-flight state");
        IOReturn abortRet = rig.btIntrIn->Abort();
        CHECK(abortRet == kIOReturnSuccess, "btIntrIn->Abort() returned 0x%x", abortRet);

        reader.join();
        rig.sim.releaseHeldTransfer(rig.btSlot, 3);
        std::this_thread::sleep_for(std::chrono::milliseconds(20));

        CHECK(readResult.load() == kIOReturnAborted,
              "Aborted Interrupt IN returned 0x%x expected kIOReturnAborted (0x%x)",
              readResult.load(), kIOReturnAborted);
        CHECK(rig.sim.dmaAfterFreeCount() == 0, "Aborted Interrupt IN DMA-after-free count=%u",
              rig.sim.dmaAfterFreeCount());

        /* Follow-up Interrupt IN transfer succeeds */
        rig.sim.clearReplies(rig.btSlot, 3);
        auto fresh = makePattern(9, 0x63);
        XHCISimReply rep;
        rep.data = fresh;
        rig.sim.enqueueReply(rig.btSlot, 3, rep);
        IOReturn kr = rig.btIntrIn->Read(buf, 0, 0, 32, kSync, &bytesRead);
        CHECK(kr == kIOReturnSuccess, "Follow-up Interrupt IN after Abort failed: 0x%x", kr);
        CHECK(memcmp(buf->getBytesNoCopy(), fresh.data(), 9) == 0,
              "Follow-up Interrupt IN data mismatch");
        buf->release();
    }
}

/* ============================================================================
 * F6: Timeout returns kIOUSBTransactionTimeout (never kIOReturnError or
 *     kIOReturnTimeout), does NOT stall the pipe; real I/O errors stay errors
 *     and stall the pipe until ClearPipeStall.
 * ============================================================================ */
static void test_f6_timeout_vs_error_codes() {
    printf("=== TEST F6: kIOUSBTransactionTimeout on timeout; real I/O errors stay errors ===\n");
    TestRig rig(16, true);
    CHECK(rig.ok, "TestRig initialization failed");
    if (!rig.ok)
        return;

    /* 6a. Bulk IN timeout -> kIOUSBTransactionTimeout, NOT stalled */
    {
        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(64, kIODirectionIn);
        IOByteCount bytesRead = 0;
        IOReturn kr = rig.btBulkIn->Read(buf, 40, 40, 64, kSync, &bytesRead);
        CHECK(kr == kIOUSBTransactionTimeout,
              "Bulk IN timeout returned 0x%x expected kIOUSBTransactionTimeout (0x%x)", kr,
              kIOUSBTransactionTimeout);
        CHECK(kr != kIOReturnError && kr != kIOReturnTimeout,
              "Bulk IN timeout returned forbidden status 0x%x", kr);
        CHECK(rig.btBulkIn->GetPipeStatus() == kIOReturnSuccess,
              "Bulk IN pipe became stalled (0x%x) after timeout!", rig.btBulkIn->GetPipeStatus());

        /* Next read must succeed WITHOUT calling ClearPipeStall! */
        auto fresh = makePattern(10, 0x12);
        XHCISimReply rep;
        rep.data = fresh;
        rig.sim.enqueueReply(rig.btSlot, 5, rep);
        kr = rig.btBulkIn->Read(buf, 500, 500, 64, kSync, &bytesRead);
        CHECK(kr == kIOReturnSuccess && bytesRead == 10,
              "Bulk IN read after timeout failed without ClearStall: kr=0x%x len=%llu", kr,
              (unsigned long long)bytesRead);
        buf->release();
    }

    /* 6b. Interrupt IN timeout -> kIOUSBTransactionTimeout, NOT stalled */
    {
        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(16, kIODirectionIn);
        IOByteCount bytesRead = 0;
        IOReturn kr = rig.btIntrIn->Read(buf, 0, 0, 16, kSync, &bytesRead);
        CHECK(kr == kIOUSBTransactionTimeout,
              "Interrupt IN timeout returned 0x%x expected kIOUSBTransactionTimeout (0x%x)", kr,
              kIOUSBTransactionTimeout);
        CHECK(rig.btIntrIn->GetPipeStatus() == kIOReturnSuccess,
              "Interrupt IN pipe became stalled (0x%x) after timeout!",
              rig.btIntrIn->GetPipeStatus());

        auto fresh = makePattern(6, 0x13);
        XHCISimReply rep;
        rep.data = fresh;
        rig.sim.enqueueReply(rig.btSlot, 3, rep);
        kr = rig.btIntrIn->Read(buf, 0, 0, 16, kSync, &bytesRead);
        CHECK(kr == kIOReturnSuccess && bytesRead == 6,
              "Interrupt IN read after timeout failed without ClearStall: kr=0x%x len=%llu", kr,
              (unsigned long long)bytesRead);
        buf->release();
    }

    /* 6c. Control IN timeout -> kIOUSBTransactionTimeout, NOT stalled */
    {
        XHCISimReply held;
        held.data = makePattern(8, 0x14);
        held.holdUntilReleased = true;
        rig.sim.enqueueReply(rig.btSlot, 1, held);

        uint8_t buf[8] = {};
        IOUSBDevRequest req{};
        req.bmRequestType = 0xC0;
        req.bRequest = 0x0B;
        req.wLength = sizeof(buf);
        req.pData = buf;

        IOReturn kr = rig.btPipe0->ControlRequest(&req, 40, 40, nullptr);
        CHECK(kr == kIOUSBTransactionTimeout,
              "Control IN timeout returned 0x%x expected kIOUSBTransactionTimeout (0x%x)", kr,
              kIOUSBTransactionTimeout);
        CHECK(rig.btPipe0->GetPipeStatus() == kIOReturnSuccess,
              "Pipe0 became stalled (0x%x) after timeout!", rig.btPipe0->GetPipeStatus());
        rig.sim.releaseHeldTransfer(rig.btSlot, 1);
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        rig.sim.clearReplies(rig.btSlot, 1);
    }

    /* 6d. Bulk OUT timeout -> kIOUSBTransactionTimeout, NOT stalled */
    {
        XHCISimReply held;
        held.holdUntilReleased = true;
        rig.sim.enqueueReply(rig.btSlot, 4, held); /* EP2 OUT -> DCI 4 */

        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(64, kIODirectionOut);
        IOReturn kr = rig.btBulkOut->Write(buf, 40, 40, 32, nullptr);
        CHECK(kr == kIOUSBTransactionTimeout,
              "Bulk OUT timeout returned 0x%x expected kIOUSBTransactionTimeout (0x%x)", kr,
              kIOUSBTransactionTimeout);
        CHECK(rig.btBulkOut->GetPipeStatus() == kIOReturnSuccess,
              "Bulk OUT pipe became stalled (0x%x) after timeout!", rig.btBulkOut->GetPipeStatus());
        rig.sim.releaseHeldTransfer(rig.btSlot, 4);
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        rig.sim.clearReplies(rig.btSlot, 4);
        buf->release();
    }

    /* 6e. Real I/O error (USB_TX_ERR) on Bulk IN -> stays error, stalls pipe, recovers on ClearStall */
    {
        XHCISimReply errRep;
        errRep.forceCC = TRB_CC_USB_TX_ERR;
        rig.sim.enqueueReply(rig.btSlot, 5, errRep);

        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(64, kIODirectionIn);
        IOByteCount bytesRead = 0;
        IOReturn kr = rig.btBulkIn->Read(buf, 500, 500, 64, kSync, &bytesRead);
        CHECK(kr != kIOReturnSuccess && kr != kIOUSBTransactionTimeout && kr != kIOReturnAborted,
              "Bulk IN USB_TX_ERR returned 0x%x (must stay a real error)", kr);
        CHECK(rig.btBulkIn->GetPipeStatus() == kIOUSBPipeStalled,
              "Bulk IN pipe should be stalled after USB_TX_ERR (status=0x%x)",
              rig.btBulkIn->GetPipeStatus());

        /* Subsequent read fails with kIOUSBPipeStalled until ClearPipeStall */
        auto fresh = makePattern(14, 0x15);
        XHCISimReply okRep;
        okRep.data = fresh;
        rig.sim.enqueueReply(rig.btSlot, 5, okRep);
        IOReturn krStalled = rig.btBulkIn->Read(buf, 500, 500, 64, kSync, &bytesRead);
        CHECK(krStalled == kIOUSBPipeStalled,
              "Stalled Bulk IN read returned 0x%x expected kIOUSBPipeStalled", krStalled);

        CHECK(rig.btBulkIn->ClearPipeStall(false) == kIOReturnSuccess,
              "Bulk IN ClearPipeStall failed");
        kr = rig.btBulkIn->Read(buf, 500, 500, 64, kSync, &bytesRead);
        CHECK(kr == kIOReturnSuccess && bytesRead == 14,
              "Bulk IN read after ClearPipeStall failed: kr=0x%x len=%llu", kr,
              (unsigned long long)bytesRead);
        buf->release();
    }

    /* 6f. Real hardware STALL on Bulk IN -> kIOUSBPipeStalled, recovers on ClearPipeStall */
    {
        XHCISimReply stallRep;
        stallRep.forceCC = TRB_CC_STALL;
        rig.sim.enqueueReply(rig.btSlot, 5, stallRep);

        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(64, kIODirectionIn);
        IOByteCount bytesRead = 0;
        IOReturn kr = rig.btBulkIn->Read(buf, 500, 500, 64, kSync, &bytesRead);
        CHECK(kr == kIOUSBPipeStalled, "Bulk IN STALL returned 0x%x expected kIOUSBPipeStalled",
              kr);
        CHECK(rig.btBulkIn->ClearPipeStall(false) == kIOReturnSuccess,
              "Bulk IN ClearPipeStall after STALL failed");

        auto fresh = makePattern(11, 0x16);
        XHCISimReply okRep;
        okRep.data = fresh;
        rig.sim.enqueueReply(rig.btSlot, 5, okRep);
        kr = rig.btBulkIn->Read(buf, 500, 500, 64, kSync, &bytesRead);
        CHECK(kr == kIOReturnSuccess && bytesRead == 11,
              "Bulk IN read after STALL recovery failed: kr=0x%x len=%llu", kr,
              (unsigned long long)bytesRead);
        buf->release();
    }

    /* 6g. Real I/O error (USB_TX_ERR) on Interrupt IN -> stays error, recovers on ClearPipeStall */
    {
        XHCISimReply errRep;
        errRep.forceCC = TRB_CC_USB_TX_ERR;
        rig.sim.enqueueReply(rig.btSlot, 3, errRep);

        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(16, kIODirectionIn);
        IOByteCount bytesRead = 0;
        IOReturn kr = rig.btIntrIn->Read(buf, 0, 0, 16, kSync, &bytesRead);
        CHECK(kr != kIOReturnSuccess && kr != kIOUSBTransactionTimeout && kr != kIOReturnAborted,
              "Interrupt IN USB_TX_ERR returned 0x%x (must stay a real error)", kr);
        CHECK(rig.btIntrIn->GetPipeStatus() == kIOUSBPipeStalled,
              "Interrupt IN should be stalled after USB_TX_ERR (status=0x%x)",
              rig.btIntrIn->GetPipeStatus());

        CHECK(rig.btIntrIn->ClearPipeStall(false) == kIOReturnSuccess,
              "Interrupt IN ClearPipeStall failed");
        auto fresh = makePattern(8, 0x17);
        XHCISimReply okRep;
        okRep.data = fresh;
        rig.sim.enqueueReply(rig.btSlot, 3, okRep);
        kr = rig.btIntrIn->Read(buf, 0, 0, 16, kSync, &bytesRead);
        CHECK(kr == kIOReturnSuccess && bytesRead == 8,
              "Interrupt IN read after ClearPipeStall failed: kr=0x%x len=%llu", kr,
              (unsigned long long)bytesRead);
        buf->release();
    }
}

int main(int argc, char **argv) {
    if (getenv("USB1_VERBOSE"))
        gHostVerboseLog = true;

    std::string which = (argc > 1) ? argv[1] : "all";
    if (which == "f1" || which == "all")
        test_f1_actual_lengths();
    if (which == "f2" || which == "all")
        test_f2_multipacket_interrupt_and_hid();
    if (which == "f3" || which == "all")
        test_f3_timeouts();
    if (which == "f4" || which == "all")
        test_f4_stop_deq_before_dma_free();
    if (which == "f5" || which == "all")
        test_f5_abort_pipe();
    if (which == "f6" || which == "all")
        test_f6_timeout_vs_error_codes();

    if (gFailures == 0) {
        printf("RESULT [%s]: PASS (0 failures)\n", which.c_str());
        return 0;
    } else {
        printf("RESULT [%s]: FAIL (%d failure(s))\n", which.c_str(), gFailures);
        return 1;
    }
}
