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
#include <functional>
#include <memory>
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
#include "EdenXHCIMassStorageDisk.h"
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

    IOUSBDevice *bulkDev = nullptr;
    IOUSBInterface *bulkIntf = nullptr;
    IOUSBPipe *bulkBulkIn = nullptr;
    IOUSBPipe *bulkBulkOut = nullptr;
    uint32_t bulkSlot = 0;

    bool ok = false;

    explicit TestRig(uint16_t btIntrMaxPkt = 16, bool enableHid = true, bool enableBulkOnly = false,
                     bool enableMsc = false, bool enableHub = false,
                     std::function<void(XHCISim &)> hubSetup = nullptr)
        : sim(btIntrMaxPkt, enableHid, enableBulkOnly, enableMsc, enableHub) {
        if (hubSetup)
            hubSetup(sim);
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
                    dev->retain(); /* keep test view alive across hot-unplug teardown */
                } else if (dev->GetVendorID() == 0x0627 && dev->GetProductID() == 0x0001) {
                    hidDev = dev;
                    dev->retain();
                } else if (dev->GetVendorID() == 0x0525 && dev->GetProductID() == 0xA4A5) {
                    bulkDev = dev;
                    dev->retain();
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

        if (enableBulkOnly) {
            if (!bulkDev) {
                fprintf(stderr, "  [RIG] bulk-only device 0x0525:0xA4A5 not enumerated!\n");
                return;
            }
            bulkSlot = bulkDev->GetAddress();
            if (bulkDev->SetConfiguration(bulkDev, 1, true) != kIOReturnSuccess) {
                fprintf(stderr, "  [RIG] bulkDev->SetConfiguration(1) failed!\n");
                return;
            }
            bulkIntf = findFirstInterface(bulkDev);
            if (!bulkIntf) {
                fprintf(stderr, "  [RIG] bulkIntf not found!\n");
                return;
            }
            bulkIntf->open(bulkDev);
            {
                IOUSBFindEndpointRequest req{};
                req.type = kUSBBulk;
                req.direction = kUSBIn;
                req.maxPacketSize = 0;
                req.interval = 0;
                bulkBulkIn = bulkIntf->FindNextPipe(nullptr, &req);
            }
            {
                IOUSBFindEndpointRequest req{};
                req.type = kUSBBulk;
                req.direction = kUSBOut;
                req.maxPacketSize = 0;
                req.interval = 0;
                bulkBulkOut = bulkIntf->FindNextPipe(nullptr, &req);
            }
            if (!bulkBulkIn || !bulkBulkOut) {
                fprintf(stderr, "  [RIG] missing bulk-only pipes: in=%p out=%p\n",
                        (void *)bulkBulkIn, (void *)bulkBulkOut);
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
        if (bulkIntf) {
            bulkIntf->close(bulkDev);
            bulkIntf->stop(bulkDev);
        }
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
        if (bulkIntf)
            bulkIntf->release();
        if (hidDev)
            hidDev->release();
        if (btDev)
            btDev->release();
        if (bulkDev)
            bulkDev->release();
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

struct DiskIOCapture {
    bool called = false;
    IOReturn status = kIOReturnError;
    UInt64 actual = 0xDEADBEEFULL;
};

static void diskIoCallback(void *target, void *parameter, IOReturn status, UInt64 actual) {
    (void)target;
    DiskIOCapture *cap = (DiskIOCapture *)parameter;
    if (cap) {
        cap->called = true;
        cap->status = status;
        cap->actual = actual;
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

    /* 4c. Interrupt IN idle timeout leaves persistent TD/buffer alive so late
     * completion lands safely and is collected by the next read; changing the
     * request length cancels (STOP_EP + SET_TR_DEQ) before replacing the
     * endpoint-owned buffer. */
    {
        rig.sim.clearTrace();
        auto lateData = makePattern(32, 0xF3);
        XHCISimReply held;
        held.data = lateData;
        held.holdUntilReleased = true;
        rig.sim.enqueueReply(rig.btSlot, 3, held);

        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(128, kIODirectionIn);
        IOByteCount bytesRead = 0;
        IOReturn kr = rig.btIntrIn->Read(buf, 0, 0, 64, kSync, &bytesRead);
        uint64_t dmaAddr = rig.sim.lastTrbParam(rig.btSlot, 3);
        CHECK(kr == kIOUSBTransactionTimeout, "Interrupt IN held read expected timeout, got 0x%x",
              kr);

        rig.sim.releaseHeldTransfer(rig.btSlot, 3);
        std::this_thread::sleep_for(std::chrono::milliseconds(30));

        CHECK(rig.sim.dmaAfterFreeCount() == 0,
              "Interrupt IN late completion touched freed DMA buffer! count=%u",
              rig.sim.dmaAfterFreeCount());
        /* Next read with same length collects the late report intact */
        kr = rig.btIntrIn->Read(buf, 0, 0, 64, kSync, &bytesRead);
        CHECK(kr == kIOReturnSuccess && bytesRead == 32 &&
                  memcmp(buf->getBytesNoCopy(), lateData.data(), 32) == 0,
              "Interrupt IN next read did not collect late report: kr=0x%x len=%llu", kr,
              (unsigned long long)bytesRead);

        /* Re-arm 64B held TD, then request 128B -> must STOP_EP + SET_TR_DEQ
         * before freeing the old 64B endpoint buffer */
        rig.sim.clearTrace();
        XHCISimReply held2;
        held2.data = makePattern(20, 0xF4);
        held2.holdUntilReleased = true;
        rig.sim.enqueueReply(rig.btSlot, 3, held2);
        kr = rig.btIntrIn->Read(buf, 0, 0, 64, kSync, &bytesRead);
        dmaAddr = rig.sim.lastTrbParam(rig.btSlot, 3);
        CHECK(kr == kIOUSBTransactionTimeout, "Interrupt IN 64B re-arm expected timeout");

        rig.sim.clearReplies(rig.btSlot, 3);
        auto fresh = makePattern(12, 0x55);
        XHCISimReply rep;
        rep.data = fresh;
        rig.sim.enqueueReply(rig.btSlot, 3, rep);
        kr = rig.btIntrIn->Read(buf, 0, 0, 128, kSync, &bytesRead);
        CHECK(kr == kIOReturnSuccess && bytesRead == 12 &&
                  memcmp(buf->getBytesNoCopy(), fresh.data(), 12) == 0,
              "Interrupt IN 128B read after 64B cancel failed: kr=0x%x len=%llu", kr,
              (unsigned long long)bytesRead);
        verifyStopDeqBeforeFree("Interrupt-IN resize", rig.sim.snapshotTrace(), rig.btSlot, 3,
                                dmaAddr);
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

/* ============================================================================
 * R1: Interrupt-IN keeps its TD and endpoint-owned buffer queued across idle
 *     20 ms timeouts; 60 x 257-byte events sent 1 packet/ms arrive 60/60 intact
 *     on both 64-byte and 16-byte maxPacketSize endpoints. Cancels only on
 *     abort, pipe close, device removal, or changed request length.
 * ============================================================================ */
static void test_r1_interrupt_in_persistent_td() {
    printf("=== TEST R1: Persistent Interrupt-IN TD across idle timeouts ===\n");

    auto runStream60 = [](uint16_t maxPkt) {
        TestRig rig(maxPkt, true);
        CHECK(rig.ok, "TestRig(maxPkt=%u) init failed", maxPkt);
        if (!rig.ok)
            return;

        constexpr int kEvents = 60;
        constexpr size_t kEvLen = 257;
        std::vector<std::vector<uint8_t>> expected(kEvents);
        for (int i = 0; i < kEvents; i++) {
            expected[i] = makePattern(kEvLen, (uint8_t)(0x10 + i));
            expected[i][0] = 0x3E; /* HCI LE Meta Event */
            expected[i][1] = 0xFF; /* 255 param bytes -> 257 total */
            expected[i][2] = (uint8_t)i;
            XHCISimReply rep;
            rep.data = expected[i];
            /* Vary arrival delay across the 20 ms timeout boundary while
             * dripping 1 packet/ms so mid-event cancellation loses data. */
            rep.delayMs = (uint32_t)((i * 3) % 21);
            rep.packetDelayMs = 1;
            rep.packetSize = maxPkt;
            rig.sim.enqueueReply(rig.btSlot, 3, rep);
        }

        rig.sim.clearTrace();
        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(260, kIODirectionIn);
        int intact = 0;
        int timeouts = 0;
        int64_t deadline = nowMs() + 12000;
        int nextIdx = 0;
        while (nextIdx < kEvents && nowMs() < deadline) {
            memset(buf->getBytesNoCopy(), 0, 260);
            IOByteCount bytesRead = 0;
            IOReturn kr = rig.btIntrIn->Read(buf, 0, 0, 260, kSync, &bytesRead);
            if (kr == kIOUSBTransactionTimeout) {
                timeouts++;
                continue;
            }
            if (kr == kIOReturnSuccess) {
                if (bytesRead == kEvLen &&
                    memcmp(buf->getBytesNoCopy(), expected[nextIdx].data(), kEvLen) == 0) {
                    intact++;
                }
                nextIdx++;
            } else {
                break;
            }
        }
        printf("  [R1] maxPkt=%u: %d/%d intact (received=%d, timeouts=%d)\n", maxPkt, intact,
               kEvents, nextIdx, timeouts);
        CHECK(intact == kEvents,
              "Interrupt-IN maxPkt=%u delivered %d/%d intact 257-byte events (expected %d/%d)",
              maxPkt, intact, kEvents, kEvents, kEvents);

        /* Verify idle timeouts did NOT issue STOP_EP on DCI 3 */
        auto tr = rig.sim.snapshotTrace();
        int stopCount = 0;
        for (const auto &e : tr) {
            if (e.kind == TRACE_CMD_STOP_EP && e.slotId == rig.btSlot && e.dci == 3)
                stopCount++;
        }
        CHECK(stopCount == 0,
              "Interrupt-IN maxPkt=%u issued %d STOP_EP commands during idle timeouts (expected 0)",
              maxPkt, stopCount);

        /* Verify HID boot reports still work across idle timeouts */
        IOBufferMemoryDescriptor *hbuf = IOBufferMemoryDescriptor::withCapacity(8, kIODirectionIn);
        IOByteCount hlen = 0;
        IOReturn hkr = rig.hidIntrIn->Read(hbuf, 0, 0, 8, kSync, &hlen);
        CHECK(hkr == kIOUSBTransactionTimeout, "HID idle read expected timeout, got 0x%x", hkr);

        XHCISimReply hidRep;
        hidRep.data = {0x02, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00}; /* Shift+A */
        rig.sim.enqueueReply(rig.hidSlot, 3, hidRep);
        hkr = rig.hidIntrIn->Read(hbuf, 0, 0, 8, kSync, &hlen);
        CHECK(hkr == kIOReturnSuccess && hlen == 8 &&
                  memcmp(hbuf->getBytesNoCopy(), hidRep.data.data(), 8) == 0,
              "HID report after idle timeout failed: kr=0x%x len=%llu", hkr,
              (unsigned long long)hlen);
        hbuf->release();
        buf->release();
    };

    runStream60(64);
    runStream60(16);

    /* R1c: Interrupt-IN MUST cancel on changed request length, Abort (even when
     * idle/armed), and pipe close (UIMClosePipe). */
    {
        TestRig rig(64, false);
        CHECK(rig.ok, "TestRig(cancel checks) init failed");
        if (!rig.ok)
            return;

        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(256, kIODirectionIn);
        IOByteCount bytesRead = 0;

        /* 1) Arm 64-byte TD via idle timeout, then request 128 bytes -> must STOP+DEQ */
        IOReturn kr = rig.btIntrIn->Read(buf, 0, 0, 64, kSync, &bytesRead);
        CHECK(kr == kIOUSBTransactionTimeout, "Arm 64B intr read expected timeout, got 0x%x", kr);

        rig.sim.clearTrace();
        auto rep128 = makePattern(100, 0x71);
        XHCISimReply r128;
        r128.data = rep128;
        rig.sim.enqueueReply(rig.btSlot, 3, r128);
        kr = rig.btIntrIn->Read(buf, 0, 0, 128, kSync, &bytesRead);
        CHECK(kr == kIOReturnSuccess && bytesRead == 100 &&
                  memcmp(buf->getBytesNoCopy(), rep128.data(), 100) == 0,
              "Changed request length 64->128 failed: kr=0x%x len=%llu", kr,
              (unsigned long long)bytesRead);
        bool sawStop = false, sawDeq = false;
        for (const auto &e : rig.sim.snapshotTrace()) {
            if (e.slotId == rig.btSlot && e.dci == 3) {
                if (e.kind == TRACE_CMD_STOP_EP)
                    sawStop = true;
                if (e.kind == TRACE_CMD_SET_TR_DEQ)
                    sawDeq = true;
            }
        }
        CHECK(sawStop && sawDeq,
              "Changed Interrupt-IN request length did not STOP_EP + SET_TR_DEQ (stop=%d deq=%d)",
              sawStop, sawDeq);

        /* 2) Arm 64-byte TD via idle timeout, then Abort() while idle -> must STOP+DEQ */
        kr = rig.btIntrIn->Read(buf, 0, 0, 64, kSync, &bytesRead);
        CHECK(kr == kIOUSBTransactionTimeout, "Re-arm 64B intr read expected timeout, got 0x%x",
              kr);
        rig.sim.clearTrace();
        CHECK(rig.btIntrIn->Abort() == kIOReturnSuccess, "Idle Interrupt-IN Abort() failed");
        sawStop = sawDeq = false;
        for (const auto &e : rig.sim.snapshotTrace()) {
            if (e.slotId == rig.btSlot && e.dci == 3) {
                if (e.kind == TRACE_CMD_STOP_EP)
                    sawStop = true;
                if (e.kind == TRACE_CMD_SET_TR_DEQ)
                    sawDeq = true;
            }
        }
        CHECK(sawStop && sawDeq,
              "Idle Interrupt-IN Abort() did not STOP_EP + SET_TR_DEQ (stop=%d deq=%d)", sawStop,
              sawDeq);

        /* 3) Arm 64-byte TD via idle timeout, then pipe close (UIMClosePipe) -> must STOP+DEQ */
        kr = rig.btIntrIn->Read(buf, 0, 0, 64, kSync, &bytesRead);
        CHECK(kr == kIOUSBTransactionTimeout, "Pre-close arm expected timeout, got 0x%x", kr);
        rig.sim.clearTrace();
        rig.btIntf->close(rig.btDev);
        rig.btIntf->stop(rig.btDev);
        sawStop = sawDeq = false;
        for (const auto &e : rig.sim.snapshotTrace()) {
            if (e.slotId == rig.btSlot && e.dci == 3) {
                if (e.kind == TRACE_CMD_STOP_EP)
                    sawStop = true;
                if (e.kind == TRACE_CMD_SET_TR_DEQ)
                    sawDeq = true;
            }
        }
        CHECK(sawStop && sawDeq,
              "Pipe close did not STOP_EP + SET_TR_DEQ armed Interrupt-IN TD (stop=%d deq=%d)",
              sawStop, sawDeq);
        rig.btIntf->release();
        rig.btIntf = nullptr;
        buf->release();
    }
}

/* ============================================================================
 * R2: After Stop Endpoint, inspect TD events before clearing:
 *     - TD completed just before Stop -> return kIOReturnSuccess with its data
 *     - Partly received -> copy bytes, set real bytesRead/wLenDone, return
 *       kIOUSBTransactionTimeout or kIOReturnAborted
 *     Covers Control, Bulk, and Interrupt.
 * ============================================================================ */
static void test_r2_preserve_data_on_stop() {
    printf("=== TEST R2: Preserve completed and partial data on Stop Endpoint ===\n");
    TestRig rig(64, false);
    CHECK(rig.ok, "TestRig init failed");
    if (!rig.ok)
        return;

    /* R2a: 20 Bulk-IN reports completing just before Stop (completeOnStop=true) */
    {
        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(64, kIODirectionIn);
        int intact = 0;
        for (int i = 0; i < 20; i++) {
            auto expected = makePattern(24, (uint8_t)(0x20 + i));
            XHCISimReply rep;
            rep.data = expected;
            rep.completeOnStop = true;
            rig.sim.enqueueReply(rig.btSlot, 5, rep);

            memset(buf->getBytesNoCopy(), 0, 64);
            IOByteCount bytesRead = 0;
            IOReturn kr = rig.btBulkIn->Read(buf, 15, 15, 64, kSync, &bytesRead);
            if (kr == kIOReturnSuccess && bytesRead == 24 &&
                memcmp(buf->getBytesNoCopy(), expected.data(), 24) == 0) {
                intact++;
            }
        }
        printf("  [R2a] Bulk-IN complete-just-before-Stop: %d/20 intact\n", intact);
        CHECK(intact == 20, "Bulk-IN completeOnStop delivered %d/20 (expected 20/20)", intact);
        buf->release();
    }

    /* R2b: 10 Interrupt-IN reports completing just before Stop (via Abort) */
    {
        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(64, kIODirectionIn);
        int intact = 0;
        for (int i = 0; i < 10; i++) {
            auto expected = makePattern(18, (uint8_t)(0x40 + i));
            XHCISimReply rep;
            rep.data = expected;
            rep.completeOnStop = true;
            rig.sim.enqueueReply(rig.btSlot, 3, rep);

            memset(buf->getBytesNoCopy(), 0, 64);
            std::atomic<IOReturn> kr{kIOReturnError};
            IOByteCount bytesRead = 0;
            std::thread reader(
                [&]() { kr.store(rig.btIntrIn->Read(buf, 0, 0, 64, kSync, &bytesRead)); });
            if (rig.sim.waitUntilInFlight(rig.btSlot, 3, 500)) {
                rig.btIntrIn->Abort();
            }
            reader.join();
            if (kr.load() == kIOReturnSuccess && bytesRead == 18 &&
                memcmp(buf->getBytesNoCopy(), expected.data(), 18) == 0) {
                intact++;
            }
        }
        printf("  [R2b] Interrupt-IN complete-just-before-Stop (Abort): %d/10 intact\n", intact);
        CHECK(intact == 10, "Interrupt-IN completeOnStop delivered %d/10 (expected 10/10)", intact);
        buf->release();
    }

    /* R2c: 5 Control-IN requests completing just before Stop */
    {
        int intact = 0;
        for (int i = 0; i < 5; i++) {
            auto expected = makePattern(12, (uint8_t)(0x60 + i));
            XHCISimReply rep;
            rep.data = expected;
            rep.completeOnStop = true;
            rig.sim.enqueueReply(rig.btSlot, 1, rep);

            uint8_t buf[32] = {};
            IOUSBDevRequest req{};
            req.bmRequestType = 0xC0;
            req.bRequest = 0x51;
            req.wLength = sizeof(buf);
            req.pData = buf;
            IOReturn kr = rig.btDev->DeviceRequest(&req, 15, 15, nullptr);
            if (kr == kIOReturnSuccess && req.wLenDone == 12 &&
                memcmp(buf, expected.data(), 12) == 0) {
                intact++;
            }
        }
        printf("  [R2c] Control-IN complete-just-before-Stop: %d/5 intact\n", intact);
        CHECK(intact == 5, "Control-IN completeOnStop delivered %d/5 (expected 5/5)", intact);
    }

    /* R2d: 100 Bulk-IN packets with Bluetooth's 5 ms poll timeouts and
     * packet-by-packet delivery; collect both full and partial bytes on timeout
     * and verify all 100 packets arrive 100% intact with zero lost bytes. */
    {
        constexpr int kPkts = 100;
        constexpr size_t kPktLen = 64;
        std::vector<uint8_t> expectedStream;
        expectedStream.reserve(kPkts * kPktLen);
        for (int i = 0; i < kPkts; i++) {
            auto pkt = makePattern(kPktLen, (uint8_t)(i + 1));
            expectedStream.insert(expectedStream.end(), pkt.begin(), pkt.end());
            XHCISimReply rep;
            rep.data = pkt;
            rep.delayMs = (uint32_t)(i % 4);
            rep.packetDelayMs = 1;
            rep.packetSize = 16; /* 4 packets x 1ms = 4ms, straddles 5ms timeout */
            rig.sim.enqueueReply(rig.btSlot, 5, rep);
        }

        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(64, kIODirectionIn);
        std::vector<uint8_t> gotStream;
        gotStream.reserve(expectedStream.size());
        int partialTimeouts = 0;
        int64_t deadline = nowMs() + 10000;
        while (gotStream.size() < expectedStream.size() && nowMs() < deadline) {
            IOByteCount bytesRead = 0;
            IOReturn kr = rig.btBulkIn->Read(buf, 5, 5, 64, kSync, &bytesRead);
            if (kr == kIOReturnSuccess || kr == kIOUSBTransactionTimeout) {
                if (kr == kIOUSBTransactionTimeout && bytesRead > 0)
                    partialTimeouts++;
                if (bytesRead > 0) {
                    const uint8_t *p = (const uint8_t *)buf->getBytesNoCopy();
                    gotStream.insert(gotStream.end(), p, p + bytesRead);
                }
            } else {
                break;
            }
        }
        int intactPkts = 0;
        for (int i = 0; i < kPkts; i++) {
            size_t off = (size_t)i * kPktLen;
            if (gotStream.size() >= off + kPktLen &&
                memcmp(gotStream.data() + off, expectedStream.data() + off, kPktLen) == 0) {
                intactPkts++;
            }
        }
        printf(
            "  [R2d] Bulk-IN 5ms polls: %d/%d packets intact (%zu/%zu bytes, partialTimeouts=%d)\n",
            intactPkts, kPkts, gotStream.size(), expectedStream.size(), partialTimeouts);
        CHECK(gotStream == expectedStream,
              "Bulk-IN 5ms poll stream mismatch: got %zu/%zu bytes, %d/%d intact packets",
              gotStream.size(), expectedStream.size(), intactPkts, kPkts);
        buf->release();
    }

    /* R2e: Explicit partial data checks for Bulk IN, Control IN (both DeviceRequest
     * and IOUSBDevRequestDesc), and Interrupt IN (Abort), covering both
     * TRB_CC_STOPPED and TRB_CC_STOPPED_SHORT_PACKET. */
    {
        for (int mode = 0; mode < 2; mode++) {
            bool useShortCC = (mode == 1);
            auto full = makePattern(64, (uint8_t)(0x80 + mode));

            /* Bulk IN partial on timeout */
            {
                XHCISimReply rep;
                rep.data = full;
                rep.packetDelayMs = 6;
                rep.packetSize = 16;
                rep.stopShortPacketCC = useShortCC;
                rig.sim.enqueueReply(rig.btSlot, 5, rep);

                IOBufferMemoryDescriptor *buf =
                    IOBufferMemoryDescriptor::withCapacity(64, kIODirectionIn);
                memset(buf->getBytesNoCopy(), 0xCC, 64);
                IOByteCount bytesRead = 0;
                IOReturn kr = rig.btBulkIn->Read(buf, 15, 15, 64, kSync, &bytesRead);
                CHECK(kr == kIOUSBTransactionTimeout,
                      "Bulk-IN partial (mode=%d) expected timeout, got 0x%x", mode, kr);
                CHECK(bytesRead > 0 && bytesRead < 64,
                      "Bulk-IN partial (mode=%d) expected 0 < bytesRead < 64, got %llu", mode,
                      (unsigned long long)bytesRead);
                if (bytesRead > 0 && bytesRead <= 64) {
                    CHECK(memcmp(buf->getBytesNoCopy(), full.data(), bytesRead) == 0,
                          "Bulk-IN partial (mode=%d) byte mismatch for %llu bytes", mode,
                          (unsigned long long)bytesRead);
                }
                /* Drain remaining packets of this stream */
                IOByteCount rem = 0;
                rig.btBulkIn->Read(buf, 200, 200, 64, kSync, &rem);
                buf->release();
            }

            /* Control IN partial on timeout (IOUSBDevRequestDesc path too) */
            {
                XHCISimReply rep;
                rep.data = full;
                rep.packetDelayMs = 6;
                rep.packetSize = 16;
                rep.stopShortPacketCC = useShortCC;
                rig.sim.enqueueReply(rig.btSlot, 1, rep);

                IOBufferMemoryDescriptor *desc =
                    IOBufferMemoryDescriptor::withCapacity(64, kIODirectionIn);
                memset(desc->getBytesNoCopy(), 0xDD, 64);
                IOUSBDevRequestDesc req{};
                req.bmRequestType = 0xC0;
                req.bRequest = 0x52;
                req.wLength = 64;
                req.pData = desc;
                IOReturn kr = rig.btDev->DeviceRequest(&req, 15, 15, nullptr);
                CHECK(kr == kIOUSBTransactionTimeout,
                      "Control-IN partial (mode=%d) expected timeout, got 0x%x", mode, kr);
                CHECK(req.wLenDone > 0 && req.wLenDone < 64,
                      "Control-IN partial (mode=%d) expected 0 < wLenDone < 64, got %u", mode,
                      req.wLenDone);
                if (req.wLenDone > 0 && req.wLenDone <= 64) {
                    CHECK(memcmp(desc->getBytesNoCopy(), full.data(), req.wLenDone) == 0,
                          "Control-IN partial (mode=%d) byte mismatch for %u bytes", mode,
                          req.wLenDone);
                }
                /* Drain remainder */
                req.wLenDone = 0;
                rig.btDev->DeviceRequest(&req, 200, 200, nullptr);
                desc->release();
            }

            /* Interrupt IN partial on Abort */
            {
                XHCISimReply rep;
                rep.data = full;
                rep.packetDelayMs = 5;
                rep.packetSize = 16;
                rep.stopShortPacketCC = useShortCC;
                rig.sim.enqueueReply(rig.btSlot, 3, rep);

                IOBufferMemoryDescriptor *buf =
                    IOBufferMemoryDescriptor::withCapacity(64, kIODirectionIn);
                memset(buf->getBytesNoCopy(), 0xEE, 64);
                std::atomic<IOReturn> kr{kIOReturnError};
                IOByteCount bytesRead = 0;
                std::thread reader(
                    [&]() { kr.store(rig.btIntrIn->Read(buf, 0, 0, 64, kSync, &bytesRead)); });
                rig.sim.waitUntilInFlight(rig.btSlot, 3, 500);
                std::this_thread::sleep_for(std::chrono::milliseconds(8));
                rig.btIntrIn->Abort();
                reader.join();
                CHECK(kr.load() == kIOReturnAborted,
                      "Interrupt-IN partial abort (mode=%d) expected kIOReturnAborted, got 0x%x",
                      mode, kr.load());
                CHECK(bytesRead > 0 && bytesRead < 64,
                      "Interrupt-IN partial abort (mode=%d) expected 0 < bytesRead < 64, got %llu",
                      mode, (unsigned long long)bytesRead);
                if (bytesRead > 0 && bytesRead <= 64) {
                    CHECK(memcmp(buf->getBytesNoCopy(), full.data(), bytesRead) == 0,
                          "Interrupt-IN partial abort (mode=%d) byte mismatch for %llu bytes", mode,
                          (unsigned long long)bytesRead);
                }
                /* Drain remainder */
                for (int tries = 0; tries < 5; tries++) {
                    IOByteCount rem = 0;
                    if (rig.btIntrIn->Read(buf, 0, 0, 64, kSync, &rem) == kIOReturnSuccess)
                        break;
                }
                buf->release();
            }
        }
    }
}

/* ============================================================================
 * R3: Unconfirmed cancel (unanswered STOP_EP or RESET_EP, SET_TR_DEQ rejected
 *     with Context State Error) must keep the DMA buffer allocated until slot
 *     disable or controller reset. Zero DMA-after-free under ASan+UBSan.
 * ============================================================================ */
static void test_r3_unconfirmed_cancel_retains_dma() {
    printf("=== TEST R3: Unconfirmed cancel retains DMA buffer until slot disable/reset ===\n");

    uint64_t retainedBulkDma = 0;
    uint64_t retainedCtrlDma = 0;
    uint64_t retainedIntrDma = 0;
    uint64_t retainedHaltedDma = 0;

    /* R3a: Bulk IN timeout with unanswered STOP_EP */
    {
        TestRig rig(64, false);
        CHECK(rig.ok, "TestRig(r3a) init failed");
        if (!rig.ok)
            return;

        rig.sim.setDropStopEp(rig.btSlot, 5, true);
        XHCISimReply held;
        held.data = makePattern(64, 0xA1);
        held.holdUntilReleased = true;
        rig.sim.enqueueReply(rig.btSlot, 5, held);

        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(64, kIODirectionIn);
        IOByteCount bytesRead = 0;
        IOReturn kr = rig.btBulkIn->Read(buf, 30, 30, 64, kSync, &bytesRead);
        retainedBulkDma = rig.sim.lastTrbParam(rig.btSlot, 5);
        CHECK(kr == kIOUSBTransactionTimeout, "R3a Bulk IN expected timeout, got 0x%x", kr);
        CHECK(rig.sim.isDmaLive(retainedBulkDma),
              "R3a Bulk IN freed DMA buffer 0x%llx after unanswered STOP_EP!",
              (unsigned long long)retainedBulkDma);

        if (rig.sim.isDmaLive(retainedBulkDma)) {
            /* Late controller DMA writes into the retained buffer: must NOT UAF! */
            rig.sim.releaseHeldTransfer(rig.btSlot, 5);
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
            CHECK(rig.sim.dmaAfterFreeCount() == 0, "R3a Bulk IN DMA-after-free count=%u",
                  rig.sim.dmaAfterFreeCount());
        }
        buf->release();
        rig.sim.setDropStopEp(rig.btSlot, 5, false);
        /* On rig destruction, port->stop() resets controller -> retained DMA freed */
    }

    /* R3b: Control IN timeout with unanswered STOP_EP */
    {
        TestRig rig(64, false);
        CHECK(rig.ok, "TestRig(r3b) init failed");
        if (!rig.ok)
            return;

        rig.sim.setDropStopEp(rig.btSlot, 1, true);
        XHCISimReply held;
        held.data = makePattern(32, 0xA2);
        held.holdUntilReleased = true;
        rig.sim.enqueueReply(rig.btSlot, 1, held);

        uint8_t buf[32] = {};
        IOUSBDevRequest req{};
        req.bmRequestType = 0xC0;
        req.bRequest = 0x55;
        req.wLength = sizeof(buf);
        req.pData = buf;
        IOReturn kr = rig.btDev->DeviceRequest(&req, 30, 30, nullptr);
        retainedCtrlDma = rig.sim.lastTrbParam(rig.btSlot, 1);
        CHECK(kr == kIOUSBTransactionTimeout, "R3b Control IN expected timeout, got 0x%x", kr);
        CHECK(rig.sim.isDmaLive(retainedCtrlDma),
              "R3b Control IN freed DMA buffer 0x%llx after unanswered STOP_EP!",
              (unsigned long long)retainedCtrlDma);

        if (rig.sim.isDmaLive(retainedCtrlDma)) {
            rig.sim.releaseHeldTransfer(rig.btSlot, 1);
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
            CHECK(rig.sim.dmaAfterFreeCount() == 0, "R3b Control IN DMA-after-free count=%u",
                  rig.sim.dmaAfterFreeCount());
        }
        rig.sim.setDropStopEp(rig.btSlot, 1, false);
    }

    /* R3c: Interrupt IN cancel (changed request length) with unanswered STOP_EP */
    {
        TestRig rig(64, false);
        CHECK(rig.ok, "TestRig(r3c) init failed");
        if (!rig.ok)
            return;

        XHCISimReply held;
        held.data = makePattern(32, 0xA3);
        held.holdUntilReleased = true;
        rig.sim.enqueueReply(rig.btSlot, 3, held);

        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(128, kIODirectionIn);
        IOByteCount bytesRead = 0;
        /* Arm 64B held TD */
        IOReturn kr = rig.btIntrIn->Read(buf, 0, 0, 64, kSync, &bytesRead);
        retainedIntrDma = rig.sim.lastTrbParam(rig.btSlot, 3);
        CHECK(kr == kIOUSBTransactionTimeout, "R3c Intr arm expected timeout, got 0x%x", kr);

        /* Drop STOP_EP and trigger cancel via Abort() */
        rig.sim.setDropStopEp(rig.btSlot, 3, true);
        rig.btIntrIn->Abort();
        CHECK(rig.sim.isDmaLive(retainedIntrDma),
              "R3c Interrupt IN freed DMA buffer 0x%llx after unanswered STOP_EP!",
              (unsigned long long)retainedIntrDma);

        if (rig.sim.isDmaLive(retainedIntrDma)) {
            rig.sim.releaseHeldTransfer(rig.btSlot, 3);
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
            CHECK(rig.sim.dmaAfterFreeCount() == 0, "R3c Interrupt IN DMA-after-free count=%u",
                  rig.sim.dmaAfterFreeCount());
        }
        buf->release();
        rig.sim.setDropStopEp(rig.btSlot, 3, false);
    }

    /* R3d: Bulk IN halted endpoint path (recoverHaltedEndpoint) with unanswered RESET_EP */
    {
        TestRig rig(64, false);
        CHECK(rig.ok, "TestRig(r3d) init failed");
        if (!rig.ok)
            return;

        rig.sim.setDropResetEp(rig.btSlot, 5, true);
        XHCISimReply held;
        held.data = makePattern(64, 0xA4);
        held.holdUntilReleased = true;
        rig.sim.enqueueReply(rig.btSlot, 5, held);

        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(64, kIODirectionIn);
        IOByteCount bytesRead = 0;
        std::atomic<IOReturn> kr{kIOReturnError};
        std::thread reader(
            [&]() { kr.store(rig.btBulkIn->Read(buf, 60, 60, 64, kSync, &bytesRead)); });

        CHECK(rig.sim.waitUntilInFlight(rig.btSlot, 5, 500), "R3d Bulk IN never reached in-flight");
        /* Mark endpoint Halted so bulkTransfer timeout takes recoverHaltedEndpoint() */
        rig.sim.forceEndpointHalted(rig.btSlot, 5);
        reader.join();

        retainedHaltedDma = rig.sim.lastTrbParam(rig.btSlot, 5);
        CHECK(kr.load() == kIOUSBTransactionTimeout,
              "R3d Halted Bulk IN expected timeout, got 0x%x", kr.load());
        CHECK(rig.sim.isDmaLive(retainedHaltedDma),
              "R3d Bulk IN (recoverHaltedEndpoint) freed DMA 0x%llx after unanswered RESET_EP!",
              (unsigned long long)retainedHaltedDma);

        buf->release();
        rig.sim.setDropResetEp(rig.btSlot, 5, false);
    }

    /* Verify that retained buffers are freed once the controller stops/resets */
    {
        TestRig rig(64, false);
        CHECK(rig.ok, "TestRig(r3e) init failed");
        if (!rig.ok)
            return;

        rig.sim.setDropStopEp(rig.btSlot, 5, true);
        XHCISimReply held;
        held.data = makePattern(64, 0xA5);
        held.holdUntilReleased = true;
        rig.sim.enqueueReply(rig.btSlot, 5, held);

        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(64, kIODirectionIn);
        IOByteCount bytesRead = 0;
        rig.btBulkIn->Read(buf, 30, 30, 64, kSync, &bytesRead);
        uint64_t dma = rig.sim.lastTrbParam(rig.btSlot, 5);
        CHECK(rig.sim.isDmaLive(dma), "R3e retained DMA 0x%llx not live before stop",
              (unsigned long long)dma);
        buf->release();
        rig.sim.setDropStopEp(rig.btSlot, 5, false);

        /* Stopping the controller resets xHC and must reclaim retained buffers */
        rig.btIntf->close(rig.btDev);
        rig.btIntf->stop(rig.btDev);
        rig.btIntf->release();
        rig.btIntf = nullptr;
        HostPrepareShutdown();
        rig.port->stop(rig.pci);
        HostJoinKernelThreads();
        rig.port->release();
        rig.port = nullptr;
        CHECK(!rig.sim.isDmaLive(dma),
              "R3e retained DMA 0x%llx leaked after controller stop/reset!",
              (unsigned long long)dma);
    }
}

/* ============================================================================
 * R4: Chained TD short-packet on earlier TRB:
 *     - Single-event mode (QEMU hcd-xhci.c): 128 KB read with 1000-byte reply
 *       completes immediately with 1000 bytes (no timeout, no lost data).
 *     - Dual-event mode: trailing second short-packet event from TD #1 is
 *       ignored by TD #2 so TD #2 receives its own reply intact.
 * ============================================================================ */
static void test_r4_chained_td_single_short_event() {
    printf("=== TEST R4: Chained TD single-event short packet & stale event filtering ===\n");
    TestRig rig(64, false);
    CHECK(rig.ok, "TestRig init failed");
    if (!rig.ok)
        return;

    constexpr uint32_t kRead128K = 128 * 1024;
    constexpr uint32_t kReplyLen = 1000;

    /* R4a: Single-event short-packet mode on 128 KB Bulk-IN read */
    {
        rig.sim.setSingleShortPacketEvent(true);
        auto expected = makePattern(kReplyLen, 0x91);
        XHCISimReply rep;
        rep.data = expected;
        rig.sim.enqueueReply(rig.btSlot, 5, rep);

        IOBufferMemoryDescriptor *buf =
            IOBufferMemoryDescriptor::withCapacity(kRead128K, kIODirectionIn);
        memset(buf->getBytesNoCopy(), 0, kRead128K);
        IOByteCount bytesRead = 0;
        int64_t t0 = nowMs();
        IOReturn kr = rig.btBulkIn->Read(buf, 500, 500, kRead128K, kSync, &bytesRead);
        int64_t elapsed = nowMs() - t0;
        printf(
            "  [R4a] Bulk-IN 128KB single-event short(1000B): kr=0x%x bytesRead=%llu (%lld ms)\n",
            kr, (unsigned long long)bytesRead, (long long)elapsed);
        CHECK(kr == kIOReturnSuccess, "R4a Bulk-IN 128KB single-event short failed: 0x%x", kr);
        CHECK(bytesRead == kReplyLen, "R4a Bulk-IN bytesRead=%llu expected %u",
              (unsigned long long)bytesRead, kReplyLen);
        CHECK(memcmp(buf->getBytesNoCopy(), expected.data(), kReplyLen) == 0,
              "R4a Bulk-IN payload mismatch");
        buf->release();
    }

    /* R4b: Single-event short-packet mode on 128 KB Interrupt-IN read */
    {
        rig.sim.setSingleShortPacketEvent(true);
        auto expected = makePattern(kReplyLen, 0x92);
        XHCISimReply rep;
        rep.data = expected;
        rig.sim.enqueueReply(rig.btSlot, 3, rep);

        IOBufferMemoryDescriptor *buf =
            IOBufferMemoryDescriptor::withCapacity(kRead128K, kIODirectionIn);
        memset(buf->getBytesNoCopy(), 0, kRead128K);
        IOByteCount bytesRead = 0;
        IOReturn kr = rig.btIntrIn->Read(buf, 0, 0, kRead128K, kSync, &bytesRead);
        printf("  [R4b] Interrupt-IN 128KB single-event short(1000B): kr=0x%x bytesRead=%llu\n", kr,
               (unsigned long long)bytesRead);
        CHECK(kr == kIOReturnSuccess, "R4b Interrupt-IN 128KB single-event short failed: 0x%x", kr);
        CHECK(bytesRead == kReplyLen, "R4b Interrupt-IN bytesRead=%llu expected %u",
              (unsigned long long)bytesRead, kReplyLen);
        CHECK(memcmp(buf->getBytesNoCopy(), expected.data(), kReplyLen) == 0,
              "R4b Interrupt-IN payload mismatch");
        buf->release();
    }

    /* R4c: Dual-event mode back-to-back TDs (Bulk-IN and Interrupt-IN):
     * TD #1 completes on TRB #0 short-packet event; TD #1's trailing 2nd event
     * on its last TRB MUST be ignored by TD #2. */
    {
        rig.sim.setSingleShortPacketEvent(false);

        /* Bulk-IN back-to-back */
        auto exp1 = makePattern(kReplyLen, 0x93);
        auto exp2 = makePattern(40, 0x94);
        XHCISimReply r1, r2;
        r1.data = exp1;
        r2.data = exp2;
        rig.sim.enqueueReply(rig.btSlot, 5, r1);
        rig.sim.enqueueReply(rig.btSlot, 5, r2);

        IOBufferMemoryDescriptor *bigBuf =
            IOBufferMemoryDescriptor::withCapacity(kRead128K, kIODirectionIn);
        IOBufferMemoryDescriptor *smallBuf =
            IOBufferMemoryDescriptor::withCapacity(64, kIODirectionIn);
        IOByteCount len1 = 0, len2 = 0;
        IOReturn kr1 = rig.btBulkIn->Read(bigBuf, 500, 500, kRead128K, kSync, &len1);
        IOReturn kr2 = rig.btBulkIn->Read(smallBuf, 500, 500, 64, kSync, &len2);
        CHECK(kr1 == kIOReturnSuccess && len1 == kReplyLen &&
                  memcmp(bigBuf->getBytesNoCopy(), exp1.data(), kReplyLen) == 0,
              "R4c Bulk-IN TD #1 failed: kr=0x%x len=%llu", kr1, (unsigned long long)len1);
        CHECK(kr2 == kIOReturnSuccess && len2 == 40 &&
                  memcmp(smallBuf->getBytesNoCopy(), exp2.data(), 40) == 0,
              "R4c Bulk-IN TD #2 corrupted by stale event from TD #1: kr=0x%x len=%llu", kr2,
              (unsigned long long)len2);

        /* Interrupt-IN back-to-back */
        auto iexp1 = makePattern(kReplyLen, 0x95);
        auto iexp2 = makePattern(35, 0x96);
        XHCISimReply ir1, ir2;
        ir1.data = iexp1;
        ir2.data = iexp2;
        rig.sim.enqueueReply(rig.btSlot, 3, ir1);
        rig.sim.enqueueReply(rig.btSlot, 3, ir2);

        len1 = len2 = 0;
        kr1 = rig.btIntrIn->Read(bigBuf, 0, 0, kRead128K, kSync, &len1);
        kr2 = rig.btIntrIn->Read(smallBuf, 0, 0, 64, kSync, &len2);
        CHECK(kr1 == kIOReturnSuccess && len1 == kReplyLen &&
                  memcmp(bigBuf->getBytesNoCopy(), iexp1.data(), kReplyLen) == 0,
              "R4c Interrupt-IN TD #1 failed: kr=0x%x len=%llu", kr1, (unsigned long long)len1);
        CHECK(kr2 == kIOReturnSuccess && len2 == 35 &&
                  memcmp(smallBuf->getBytesNoCopy(), iexp2.data(), 35) == 0,
              "R4c Interrupt-IN TD #2 corrupted by stale event from TD #1: kr=0x%x len=%llu", kr2,
              (unsigned long long)len2);

        bigBuf->release();
        smallBuf->release();
    }
}

/* ============================================================================
 * Usb1XhciTestAccess: direct tests of private EdenXHCIPort internals that are
 * hard to drive deterministically through the simulator alone. EdenXHCIPort
 * declares this struct a friend for exactly this purpose.
 * ============================================================================ */
struct Usb1XhciTestAccess {
    /* Item 2: evaluateNormalStopEvents must not report the full request length
     * for a STOPPED / STOPPED_SHORT_PACKET event whose TRB is not in the
     * current TD. */
    static void testEvalStopEvents(EdenXHCIPort *port) {
        using TRBInfo = EdenXHCIPort::TRBInfo;
        using XferEvent = EdenXHCIPort::XferEvent;

        {
            TRBInfo trbs[1] = {{0x1000, 0, 512}};
            XferEvent evs[1] = {{0x9000, ((uint32_t)TRB_CC_STOPPED << 24) | 0, 0, TRB_CC_STOPPED}};
            UInt32 actual = 0xFFFFFFFF;
            bool completed =
                port->evaluateNormalStopEvents(trbs, 1, 0x1000, 512, evs, 1, false, 0, 0, &actual);
            CHECK(!completed, "r7a STOPPED-not-in-TD should not complete");
            CHECK(actual == 0, "r7a STOPPED-not-in-TD reported %u bytes (want 0)", actual);
        }
        {
            TRBInfo trbs[1] = {{0x1000, 0, 512}};
            XferEvent evs[1] = {{0x9000, ((uint32_t)TRB_CC_STOPPED_SHORT_PACKET << 24) | 40, 0,
                                 TRB_CC_STOPPED_SHORT_PACKET}};
            UInt32 actual = 0xFFFFFFFF;
            bool completed =
                port->evaluateNormalStopEvents(trbs, 1, 0x1000, 512, evs, 1, false, 0, 0, &actual);
            CHECK(!completed, "r7b STOPPED_SHORT_PACKET-not-in-TD should not complete");
            CHECK(actual == 0, "r7b STOPPED_SHORT_PACKET-not-in-TD reported %u bytes (want 0)",
                  actual);
        }
        {
            /* Sanity: a STOPPED event for a TRB in the TD still reports partial bytes. */
            TRBInfo trbs[2] = {{0x1000, 0, 64}, {0x1010, 64, 64}};
            XferEvent evs[1] = {{0x1010, ((uint32_t)TRB_CC_STOPPED << 24) | 16, 0, TRB_CC_STOPPED}};
            UInt32 actual = 0;
            bool completed =
                port->evaluateNormalStopEvents(trbs, 2, 0x1010, 128, evs, 1, false, 0, 0, &actual);
            CHECK(!completed, "r7c STOPPED-in-TD should not complete");
            CHECK(actual == 112, "r7c STOPPED-in-TD reported %u bytes (want 112)", actual);
        }
        {
            /* Sanity: a STOPPED_SHORT_PACKET event for a TRB in the TD reports EDTLA. */
            TRBInfo trbs[1] = {{0x1000, 0, 64}};
            XferEvent evs[1] = {{0x1000, ((uint32_t)TRB_CC_STOPPED_SHORT_PACKET << 24) | 20, 0,
                                 TRB_CC_STOPPED_SHORT_PACKET}};
            UInt32 actual = 0;
            bool completed =
                port->evaluateNormalStopEvents(trbs, 1, 0x1000, 64, evs, 1, false, 0, 0, &actual);
            CHECK(!completed, "r7d STOPPED_SHORT_PACKET-in-TD should not complete");
            CHECK(actual == 20, "r7d STOPPED_SHORT_PACKET-in-TD reported %u bytes (want 20)",
                  actual);
        }
    }

    /* Item 4: abortEndpoint must return an error when its 2-second wait ends
     * with the transfer still active, and must not clear the active flag. */
    static void testAbortEndpointTimeout(EdenXHCIPort *port, uint32_t slot) {
        const uint32_t dci = 5; /* bulk-IN DCI, idle on this slot */
        if (!port->fEventWaitLock) {
            CHECK(false, "r8 no fEventWaitLock");
            return;
        }
        IOLockLock(port->fEventWaitLock);
        port->fXferActive[slot][dci] = true;
        port->fAbortRequested[slot][dci] = false;
        IOLockUnlock(port->fEventWaitLock);

        int64_t t0 = nowMs();
        IOReturn r = port->abortEndpoint(slot, dci);
        int64_t elapsed = nowMs() - t0;

        CHECK(r == kIOReturnTimeout,
              "r8 abortEndpoint with stuck transfer returned 0x%x (want kIOReturnTimeout)", r);
        CHECK(elapsed >= 1500, "r8 abortEndpoint wait ended in %lldms (expected >= 1500ms)",
              (long long)elapsed);

        IOLockLock(port->fEventWaitLock);
        bool stillActive = port->fXferActive[slot][dci];
        port->fXferActive[slot][dci] = false;
        port->fAbortRequested[slot][dci] = false;
        IOLockUnlock(port->fEventWaitLock);
        CHECK(stillActive, "r8 abortEndpoint cleared fXferActive even though it failed");
    }

    /* Item 1 (refuse new transfers): once a slot is marked going-away, a new
     * transfer must be refused before touching any ring/DMA state. */
    static void testRefuseNewTransfer(EdenXHCIPort *port, uint32_t slot) {
        IOLockLock(port->fEventWaitLock);
        port->fSlotGoingAway[slot] = true;
        IOLockUnlock(port->fEventWaitLock);

        IOBufferMemoryDescriptor *xferMem = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
            kernel_task, kIOMemoryPhysicallyContiguous | kIODirectionInOut, 64,
            0xFFFFFFFFFFFFFFFFULL);
        UInt32 done = 0xFFFFFFFF;
        IOReturn status = kIOReturnError;
        bool ok = port->bulkTransfer(slot, 2, true, xferMem, 64, 100, &done, &status);
        CHECK(!ok, "r5e going-away bulkTransfer unexpectedly succeeded");
        CHECK(status == kIOReturnNoDevice,
              "r5e going-away bulkTransfer status 0x%x (want kIOReturnNoDevice)", status);
        CHECK(done == 0, "r5e going-away bulkTransfer reported %u bytes", done);
        xferMem->release();

        IOLockLock(port->fEventWaitLock);
        port->fSlotGoingAway[slot] = false;
        IOLockUnlock(port->fEventWaitLock);
    }

    /* Item 6 regression (live hot-unplug race): once teardown has disabled the
     * slot and freed its rings, a new transfer on that slot must still be
     * refused with NoDevice before it can touch the released descriptors, not
     * fall through to a NULL/generic error. */
    static void testRefuseAfterTeardown(EdenXHCIPort *port, uint32_t slot) {
        IOBufferMemoryDescriptor *xferMem = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
            kernel_task, kIOMemoryPhysicallyContiguous | kIODirectionInOut, 64,
            0xFFFFFFFFFFFFFFFFULL);
        UInt32 done = 0xFFFFFFFF;
        IOReturn status = kIOReturnError;
        bool ok = port->bulkTransfer(slot, 2, true, xferMem, 64, 100, &done, &status);
        CHECK(!ok, "r5f post-teardown bulkTransfer unexpectedly succeeded");
        CHECK(status == kIOReturnNoDevice,
              "r5f post-teardown bulkTransfer status 0x%x (want kIOReturnNoDevice)", status);
        CHECK(done == 0, "r5f post-teardown bulkTransfer reported %u bytes", done);
        xferMem->release();
    }

    static bool recoverHaltedForTest(EdenXHCIPort *port, uint32_t slot, uint8_t ep, bool in) {
        return port->recoverHaltedEndpoint(slot, ep, in);
    }

    static bool xferActive(EdenXHCIPort *port, uint32_t slot, uint32_t dci) {
        bool active = false;
        if (!port->fEventWaitLock)
            return false;
        IOLockLock(port->fEventWaitLock);
        active = port->fXferActive[slot][dci];
        IOLockUnlock(port->fEventWaitLock);
        return active;
    }

    static void setXferActiveForTest(EdenXHCIPort *port, uint32_t slot, uint32_t dci, bool active) {
        if (!port->fEventWaitLock || slot == 0 || slot >= 64 || dci == 0 || dci >= 32)
            return;
        IOLockLock(port->fEventWaitLock);
        port->fXferActive[slot][dci] = active;
        if (!active)
            port->fAbortRequested[slot][dci] = false;
        IOLockWakeup(port->fEventWaitLock, &port->fEventWaitChannel, false);
        IOLockUnlock(port->fEventWaitLock);
    }

    static bool teardownPending(EdenXHCIPort *port, uint32_t slot) {
        if (!port->fEventWaitLock || slot == 0 || slot >= 64)
            return false;
        IOLockLock(port->fEventWaitLock);
        bool pending = port->fSlotTeardownPending[slot];
        IOLockUnlock(port->fEventWaitLock);
        return pending;
    }

    static uint8_t slotParentHub(EdenXHCIPort *port, uint32_t slot) {
        if (slot == 0 || slot >= 64)
            return 0xFF;
        return port->fSlotParentHub[slot];
    }

    static uint8_t slotParentPort(EdenXHCIPort *port, uint32_t slot) {
        if (slot == 0 || slot >= 64)
            return 0xFF;
        return port->fSlotParentPort[slot];
    }

    static uint8_t portFailures(EdenXHCIPort *port, uint32_t port0based) {
        if (port0based >= 64)
            return 0xFF;
        return port->fPortFailures[port0based];
    }

    static bool portOccupied(EdenXHCIPort *port, uint32_t port0based) {
        if (port0based >= 64)
            return false;
        return port->fPortOccupied[port0based];
    }

    /* EP0 ring producer index, used to assert that a second EP0 user waits
     * instead of queuing its own TRBs onto the ring while another holds it. */
    static uint32_t ep0Enqueue(EdenXHCIPort *port, uint32_t slot) {
        uint32_t enq = 0;
        if (!port->fEventWaitLock || slot >= 64)
            return 0;
        IOLockLock(port->fEventWaitLock);
        enq = port->fSlots[slot].ep0Enqueue;
        IOLockUnlock(port->fEventWaitLock);
        return enq;
    }

    static bool slotGoingAway(EdenXHCIPort *port, uint32_t slot) {
        bool going = false;
        if (!port->fEventWaitLock)
            return false;
        IOLockLock(port->fEventWaitLock);
        going = port->fSlotGoingAway[slot];
        IOLockUnlock(port->fEventWaitLock);
        return going;
    }

    /* Find the disk nub for a slot; returns the MSC entry index or -1. */
    static int diskIndexForSlot(EdenXHCIPort *port, uint32_t slot,
                                EdenXHCIMassStorageDisk **diskOut,
                                EdenXHCIMassStorageDisk *exclude = NULL) {
        int found = -1;
        if (diskOut)
            *diskOut = NULL;
        if (!port->fEventWaitLock)
            return -1;
        IOLockLock(port->fEventWaitLock);
        for (int i = 0; i < 16; i++) {
            if (port->fMSC[i].valid && port->fMSC[i].slotId == slot && port->fDiskNubs[i] &&
                port->fDiskNubs[i] != exclude) {
                found = i;
                if (diskOut)
                    *diskOut = port->fDiskNubs[i];
                break;
            }
        }
        IOLockUnlock(port->fEventWaitLock);
        return found;
    }

    static bool mscSlotCleared(EdenXHCIPort *port, uint32_t slot,
                               EdenXHCIMassStorageDisk *oldDisk) {
        bool cleared = true;
        if (!port->fEventWaitLock)
            return false;
        IOLockLock(port->fEventWaitLock);
        for (int i = 0; i < 16; i++) {
            if (port->fMSC[i].valid && port->fMSC[i].slotId == slot)
                cleared = false;
            if (oldDisk && port->fDiskNubs[i] == oldDisk)
                cleared = false;
        }
        IOLockUnlock(port->fEventWaitLock);
        return cleared;
    }

    static bool bulkTransferForTest(EdenXHCIPort *port, uint32_t slot, uint8_t ep, bool in,
                                    IOBufferMemoryDescriptor *mem, uint32_t len, uint32_t timeoutMs,
                                    uint32_t *doneOut, IOReturn *statusOut) {
        return port->bulkTransfer(slot, ep, in, mem, len, timeoutMs, doneOut, statusOut);
    }

    /* Call the private interruptTransfer directly with an explicit timeout so
     * the test can hold an Interrupt-IN transfer in flight across an unplug
     * (IOUSBPipe::Read rejects a non-zero timeout for interrupt pipes). */
    static IOReturn interruptTransferForTest(EdenXHCIPort *port, uint32_t slot, uint8_t ep,
                                             IOMemoryDescriptor *buffer, uint32_t len,
                                             uint32_t timeoutMs, uint32_t *done) {
        return port->interruptTransfer(slot, ep, buffer, len, timeoutMs, done);
    }
};

static bool waitSlotCleaned(XHCISim &sim, uint8_t port, int timeoutMs) {
    int64_t deadline = nowMs() + timeoutMs;
    while (nowMs() < deadline) {
        if (sim.slotIdForPort(port) == 0)
            return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return sim.slotIdForPort(port) == 0;
}

static bool waitForCommand(XHCISim &sim, SimTraceKind kind, uint32_t slot, uint32_t dci,
                           int timeoutMs) {
    int64_t deadline = nowMs() + timeoutMs;
    while (nowMs() < deadline) {
        auto trace = sim.snapshotTrace();
        for (const auto &e : trace) {
            if (e.kind == kind && e.slotId == slot && e.dci == dci)
                return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return false;
}

/* ============================================================================
 * R5: Unplug during active transfers (bulk IN, bulk OUT, control, interrupt
 *     IN) plus a new transfer refused while the slot is going away.
 * ============================================================================ */
static void test_r5_unplug_during_transfers() {
    printf("=== TEST R5: Unplug during active transfers ===\n");

    /* R5a: bulk IN in flight at unplug */
    {
        TestRig rig(16, true);
        CHECK(rig.ok, "R5a rig init failed");
        if (!rig.ok)
            return;
        XHCISimReply held;
        held.data = makePattern(64, 0xA1);
        held.holdUntilReleased = true;
        rig.sim.enqueueReply(rig.btSlot, 5, held);

        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(64, kIODirectionIn);
        std::atomic<IOReturn> res{kIOReturnError};
        IOByteCount bytesRead = 0;
        std::thread reader(
            [&]() { res.store(rig.btBulkIn->Read(buf, 2000, 2000, 64, kSync, &bytesRead)); });
        CHECK(rig.sim.waitUntilInFlight(rig.btSlot, 5, 1000), "R5a bulk IN never in-flight");
        rig.sim.clearPortCCS(0);
        reader.join();
        CHECK(res.load() == kIOReturnAborted,
              "R5a bulk IN during unplug returned 0x%x (want kIOReturnAborted)", res.load());
        CHECK(waitSlotCleaned(rig.sim, 0, 3000), "R5a slot not cleaned up after unplug");
        CHECK(rig.sim.dmaAfterFreeCount() == 0, "R5a DMA-after-free count=%u",
              rig.sim.dmaAfterFreeCount());
        buf->release();
    }

    /* R5b: bulk OUT in flight at unplug */
    {
        TestRig rig(16, true);
        CHECK(rig.ok, "R5b rig init failed");
        if (!rig.ok)
            return;
        XHCISimReply held;
        held.holdUntilReleased = true;
        rig.sim.enqueueReply(rig.btSlot, 4, held); /* EP2 OUT -> DCI 4 */

        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(64, kIODirectionOut);
        memset(buf->getBytesNoCopy(), 0x5A, 64);
        std::atomic<IOReturn> res{kIOReturnError};
        std::thread writer(
            [&]() { res.store(rig.btBulkOut->Write(buf, 2000, 2000, 32, nullptr)); });
        CHECK(rig.sim.waitUntilInFlight(rig.btSlot, 4, 1000), "R5b bulk OUT never in-flight");
        rig.sim.clearPortCCS(0);
        writer.join();
        CHECK(res.load() == kIOReturnAborted,
              "R5b bulk OUT during unplug returned 0x%x (want kIOReturnAborted)", res.load());
        CHECK(waitSlotCleaned(rig.sim, 0, 3000), "R5b slot not cleaned up after unplug");
        CHECK(rig.sim.dmaAfterFreeCount() == 0, "R5b DMA-after-free count=%u",
              rig.sim.dmaAfterFreeCount());
        buf->release();
    }

    /* R5c: control transfer in flight at unplug */
    {
        TestRig rig(16, true);
        CHECK(rig.ok, "R5c rig init failed");
        if (!rig.ok)
            return;
        XHCISimReply held;
        held.data = makePattern(8, 0xC1);
        held.holdUntilReleased = true;
        rig.sim.enqueueReply(rig.btSlot, 1, held);

        uint8_t cbuf[8] = {};
        std::atomic<IOReturn> res{kIOReturnError};
        std::thread ctl([&]() {
            IOUSBDevRequest req{};
            req.bmRequestType = 0xC0;
            req.bRequest = 0x09;
            req.wLength = sizeof(cbuf);
            req.pData = cbuf;
            res.store(rig.btDev->DeviceRequest(&req, 2000, 2000, nullptr));
        });
        CHECK(rig.sim.waitUntilInFlight(rig.btSlot, 1, 1000), "R5c control never in-flight");
        rig.sim.clearPortCCS(0);
        ctl.join();
        CHECK(res.load() == kIOReturnAborted,
              "R5c control during unplug returned 0x%x (want kIOReturnAborted)", res.load());
        CHECK(waitSlotCleaned(rig.sim, 0, 3000), "R5c slot not cleaned up after unplug");
        CHECK(rig.sim.dmaAfterFreeCount() == 0, "R5c DMA-after-free count=%u",
              rig.sim.dmaAfterFreeCount());
    }

    /* R5d: interrupt IN in flight at unplug */
    {
        TestRig rig(16, true);
        CHECK(rig.ok, "R5d rig init failed");
        if (!rig.ok)
            return;
        XHCISimReply held;
        held.data = makePattern(16, 0xD1);
        held.holdUntilReleased = true;
        rig.sim.enqueueReply(rig.btSlot, 3, held);

        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(32, kIODirectionIn);
        std::atomic<IOReturn> res{kIOReturnError};
        uint32_t done = 0;
        std::thread reader([&]() {
            res.store(Usb1XhciTestAccess::interruptTransferForTest(rig.port, rig.btSlot, 1, buf, 32,
                                                                   2000, &done));
        });
        CHECK(rig.sim.waitUntilInFlight(rig.btSlot, 3, 1000), "R5d interrupt IN never in-flight");
        rig.sim.clearPortCCS(0);
        reader.join();
        CHECK(res.load() == kIOReturnAborted,
              "R5d interrupt IN during unplug returned 0x%x (want kIOReturnAborted)", res.load());
        CHECK(waitSlotCleaned(rig.sim, 0, 3000), "R5d slot not cleaned up after unplug");
        CHECK(rig.sim.dmaAfterFreeCount() == 0, "R5d DMA-after-free count=%u",
              rig.sim.dmaAfterFreeCount());
        buf->release();
    }

    /* R5e: a new transfer started on a going-away slot is refused */
    {
        TestRig rig(16, true);
        CHECK(rig.ok, "R5e rig init failed");
        if (!rig.ok)
            return;
        Usb1XhciTestAccess::testRefuseNewTransfer(rig.port, rig.btSlot);
    }

    /* R5f: a new transfer on the slot after teardown completed is still
     * refused as NoDevice (slot stays going-away until re-addressed) */
    {
        TestRig rig(16, true);
        CHECK(rig.ok, "R5f rig init failed");
        if (!rig.ok)
            return;
        rig.sim.clearPortCCS(0);
        CHECK(waitSlotCleaned(rig.sim, 0, 3000), "R5f slot not torn down");
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        Usb1XhciTestAccess::testRefuseAfterTeardown(rig.port, rig.btSlot);
    }
}

/* ============================================================================
 * R6: Unplug cleans up a slot that has only bulk endpoints (no interrupt EP).
 * ============================================================================ */
static void test_r6_bulk_only_slot_unplug() {
    printf("=== TEST R6: Unplug cleans up a bulk-only slot (no interrupt endpoint) ===\n");
    TestRig rig(16, true, true);
    CHECK(rig.ok, "R6 rig init failed");
    if (!rig.ok)
        return;

    uint32_t slot = rig.bulkSlot;
    CHECK(slot != 0, "R6 bulk-only slot not found");
    if (!slot)
        return;
    CHECK(rig.sim.slotIdForPort(2) == slot, "R6 bulk-only slot/port mismatch");

    rig.sim.clearPortCCS(2);
    CHECK(waitSlotCleaned(rig.sim, 2, 3000),
          "R6 bulk-only slot %u not cleaned up after unplug (still enabled=%u)", slot,
          rig.sim.slotIdForPort(2));
    CHECK(rig.sim.dmaAfterFreeCount() == 0, "R6 DMA-after-free count=%u",
          rig.sim.dmaAfterFreeCount());
}

/* ============================================================================
 * R7: evaluateNormalStopEvents byte counting for stale STOPPED events.
 * ============================================================================ */
static void test_r7_eval_stop_events() {
    printf("=== TEST R7: evaluateNormalStopEvents stale STOPPED byte counting ===\n");
    TestRig rig(16, false);
    CHECK(rig.ok, "R7 rig init failed");
    if (!rig.ok)
        return;
    Usb1XhciTestAccess::testEvalStopEvents(rig.port);
}

/* ============================================================================
 * R8: abortEndpoint returns an error when its wait ends with a transfer still
 *     active (and does not free anything that transfer uses).
 * ============================================================================ */
static void test_r8_abort_endpoint_timeout() {
    printf("=== TEST R8: abortEndpoint timeout returns an error ===\n");
    TestRig rig(16, false);
    CHECK(rig.ok, "R8 rig init failed");
    if (!rig.ok)
        return;
    Usb1XhciTestAccess::testAbortEndpointTimeout(rig.port, rig.btSlot);
}

/* ============================================================================
 * R9: Unconfirmed Disable Slot keeps the device context and rings alive until
 *     controller reset.
 * ============================================================================ */
static void test_r9_disable_slot_unconfirmed() {
    printf("=== TEST R9: Unconfirmed Disable Slot keeps device context until reset ===\n");
    TestRig rig(16, false);
    CHECK(rig.ok, "R9 rig init failed");
    if (!rig.ok)
        return;

    uint32_t slot = rig.btSlot;
    uint64_t dcPhys = rig.sim.deviceContextPhys(slot);
    CHECK(dcPhys != 0, "R9 device context phys not captured");
    CHECK(rig.sim.isDmaLive(dcPhys), "R9 device context not live before unplug");

    rig.sim.setDropDisableSlot(true);
    rig.sim.clearPortCCS(0);

    /* Disable Slot's doCommand waits its full 1000ms when dropped, and the
     * hotplug poll adds up to ~500ms; wait generously. */
    std::this_thread::sleep_for(std::chrono::milliseconds(2500));

    CHECK(rig.sim.isDmaLive(dcPhys),
          "R9 device context 0x%llx freed despite unconfirmed Disable Slot",
          (unsigned long long)dcPhys);
    CHECK(rig.sim.dmaAfterFreeCount() == 0, "R9 DMA-after-free count=%u",
          rig.sim.dmaAfterFreeCount());

    /* Controller reset reclaims the retained buffers. */
    rig.sim.setDropDisableSlot(false);
    rig.btIntf->close(rig.btDev);
    rig.btIntf->stop(rig.btDev);
    rig.btIntf->release();
    rig.btIntf = nullptr;
    HostPrepareShutdown();
    rig.port->stop(rig.pci);
    HostJoinKernelThreads();
    rig.port->release();
    rig.port = nullptr;
    CHECK(!rig.sim.isDmaLive(dcPhys), "R9 device context 0x%llx leaked after controller reset",
          (unsigned long long)dcPhys);
}

/* ============================================================================
 * R10: Old disk object must never reach a new device reusing its slot.
 *      Unplug a bulk-only MSC disk, plug in a second one that receives the
 *      same slot, then read/write through the old (still open) object.  Its
 *      I/O must complete with kIOReturnNoDevice and the new device must
 *      receive no transfers at all.
 * ============================================================================ */
static void test_r10_old_disk_cannot_reach_new_device() {
    printf("=== TEST R10: Old disk object cannot reach a new device on the same slot ===\n");
    TestRig rig(16, false, false, true);
    CHECK(rig.ok, "R10 rig init failed");
    if (!rig.ok)
        return;

    uint32_t oldSlot = rig.sim.slotIdForPort(2);
    CHECK(oldSlot != 0, "R10 no MSC slot on port 2");
    if (!oldSlot)
        return;

    EdenXHCIMassStorageDisk *oldDisk = nullptr;
    int oldIdx = Usb1XhciTestAccess::diskIndexForSlot(rig.port, oldSlot, &oldDisk);
    CHECK(oldIdx >= 0 && oldDisk != nullptr, "R10 initial MSC disk not published on slot %u",
          oldSlot);
    if (!oldDisk)
        return;
    oldDisk->retain();

    /* Sanity: I/O through the live object works before unplug. */
    {
        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(512, kIODirectionIn);
        DiskIOCapture cap;
        IOStorageCompletion comp{};
        comp.target = &cap;
        comp.action = &diskIoCallback;
        comp.parameter = &cap;
        IOReturn ret = oldDisk->doAsyncReadWrite(buf, 0, 1, nullptr, &comp);
        CHECK(ret == kIOReturnSuccess && cap.called && cap.status == kIOReturnSuccess &&
                  cap.actual == 512,
              "R10 live disk read failed ret=0x%x called=%d status=0x%x bytes=%llu", ret,
              (int)cap.called, cap.status, (unsigned long long)cap.actual);
        buf->release();
    }

    /* Unplug and wait for teardown + device reset of the old slot. */
    rig.sim.clearPortCCS(2);
    CHECK(waitSlotCleaned(rig.sim, 2, 4000), "R10 old slot not cleaned up after unplug");
    int64_t dl = nowMs() + 3000;
    bool cleared = false;
    while (nowMs() < dl) {
        if (Usb1XhciTestAccess::mscSlotCleared(rig.port, oldSlot, oldDisk)) {
            cleared = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    CHECK(cleared, "R10 fMSC/fDiskNubs entries not cleared on unplug");

    /* Replug a second disk; the controller hands out the same slot number. */
    rig.sim.setPortCCS(2);
    EdenXHCIMassStorageDisk *newDisk = nullptr;
    uint32_t newSlot = 0;
    dl = nowMs() + 10000;
    while (nowMs() < dl) {
        newSlot = rig.sim.slotIdForPort(2);
        EdenXHCIMassStorageDisk *cand = nullptr;
        if (newSlot != 0 &&
            Usb1XhciTestAccess::diskIndexForSlot(rig.port, newSlot, &cand, oldDisk) >= 0 &&
            cand != oldDisk) {
            newDisk = cand;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    CHECK(newSlot == oldSlot, "R10 second disk got slot %u, expected reused slot %u", newSlot,
          oldSlot);
    CHECK(newDisk != nullptr && newDisk != oldDisk,
          "R10 second disk not published (newDisk=%p oldDisk=%p)", (void *)newDisk,
          (void *)oldDisk);
    if (!newDisk) {
        oldDisk->release();
        return;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    rig.sim.takeRecordedOutTransfers(); /* discard second disk's init CBWs */

    /* Old object read and write must both fail with NoDevice. */
    for (int write = 0; write < 2; write++) {
        IOBufferMemoryDescriptor *buf =
            IOBufferMemoryDescriptor::withCapacity(512, write ? kIODirectionOut : kIODirectionIn);
        memset(buf->getBytesNoCopy(), write ? 0xAB : 0x00, 512);
        DiskIOCapture cap;
        IOStorageCompletion comp{};
        comp.target = &cap;
        comp.action = &diskIoCallback;
        comp.parameter = &cap;
        IOReturn ret = oldDisk->doAsyncReadWrite(buf, 0, 1, nullptr, &comp);
        CHECK(ret == kIOReturnSuccess, "R10 old disk %s accept return 0x%x",
              write ? "write" : "read", ret);
        CHECK(cap.called, "R10 old disk %s completion never called", write ? "write" : "read");
        CHECK(cap.status == kIOReturnNoDevice,
              "R10 old disk %s completion status 0x%x (want kIOReturnNoDevice)",
              write ? "write" : "read", cap.status);
        CHECK(cap.actual == 0, "R10 old disk %s completed %llu bytes", write ? "write" : "read",
              (unsigned long long)cap.actual);
        buf->release();
    }

    auto outs = rig.sim.takeRecordedOutTransfers();
    CHECK(outs.empty(), "R10 old disk I/O put %zu transfer(s) on the new device", outs.size());
    CHECK(rig.sim.dmaAfterFreeCount() == 0, "R10 DMA-after-free count=%u",
          rig.sim.dmaAfterFreeCount());

    /* The new disk itself is still live and usable after the stale calls. */
    {
        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(512, kIODirectionIn);
        DiskIOCapture cap;
        IOStorageCompletion comp{};
        comp.target = &cap;
        comp.action = &diskIoCallback;
        comp.parameter = &cap;
        IOReturn ret = newDisk->doAsyncReadWrite(buf, 0, 1, nullptr, &comp);
        CHECK(ret == kIOReturnSuccess && cap.called && cap.status == kIOReturnSuccess &&
                  cap.actual == 512,
              "R10 new disk read failed ret=0x%x called=%d status=0x%x bytes=%llu", ret,
              (int)cap.called, cap.status, (unsigned long long)cap.actual);
        buf->release();
    }
    oldDisk->release();
}

/* ============================================================================
 * R11: A STALLed transfer must remain active while recoverHaltedEndpoint()
 *      still uses the ring/device context.  Also covers standalone recovery
 *      (the CSW-retry / ClearPipeStall path) racing with unplug teardown.
 * ============================================================================ */
static void test_r11_stall_recovery_keeps_transfer_active() {
    printf("=== TEST R11: STALL recovery stays active across unplug ===\n");

    /* R11a: STALL inside bulkTransfer -> recoverHaltedEndpoint held in RESET_EP */
    {
        TestRig rig(16, false);
        CHECK(rig.ok, "R11a rig init failed");
        if (!rig.ok)
            return;

        uint32_t slot = rig.btSlot;
        uint64_t dcPhys = rig.sim.deviceContextPhys(slot);
        CHECK(dcPhys != 0, "R11a no device context phys");
        rig.sim.setHoldResetEp(slot, 5);

        XHCISimReply stall;
        stall.forceCC = TRB_CC_STALL;
        rig.sim.enqueueReply(slot, 5, stall);

        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(64, kIODirectionIn);
        std::atomic<IOReturn> res{kIOReturnError};
        std::thread reader([&]() {
            IOByteCount bytesRead = 0;
            res.store(rig.btBulkIn->Read(buf, 500, 500, 64, kSync, &bytesRead));
        });

        CHECK(rig.sim.waitUntilResetEpHeld(1500), "R11a STALL never reached RESET_EP recovery");
        bool active = Usb1XhciTestAccess::xferActive(rig.port, slot, 5);
        CHECK(active, "R11a bulk transfer marked finished before STALL recovery ended");

        /* Unplug while recovery is still blocked in RESET_EP.  Teardown must
         * wait for the active transfer instead of freeing its device context. */
        rig.sim.clearPortCCS(0);
        int64_t dl = nowMs() + 2000;
        bool goingAway = false;
        while (nowMs() < dl) {
            goingAway = Usb1XhciTestAccess::slotGoingAway(rig.port, slot);
            if (goingAway)
                break;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        CHECK(goingAway, "R11a hotplug never started slot teardown");
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        CHECK(rig.sim.isDmaLive(dcPhys),
              "R11a device context freed while STALL recovery still running");
        bool active2 = Usb1XhciTestAccess::xferActive(rig.port, slot, 5);
        CHECK(active2, "R11a bulk transfer cleared active while recovery still running");

        rig.sim.releaseHeldResetEp();
        reader.join();
        CHECK(res.load() == kIOUSBPipeStalled,
              "R11a stalled bulk read returned 0x%x (want kIOUSBPipeStalled)", res.load());
        CHECK(waitSlotCleaned(rig.sim, 0, 4000), "R11a slot not cleaned after recovery");
        CHECK(rig.sim.dmaAfterFreeCount() == 0, "R11a DMA-after-free count=%u",
              rig.sim.dmaAfterFreeCount());
        buf->release();
    }

    /* R11b: standalone recoverHaltedEndpoint (no enclosing transfer, e.g.
     * CSW retry in botTransfer or ClearPipeStall) must claim active itself. */
    {
        TestRig rig(16, false);
        CHECK(rig.ok, "R11b rig init failed");
        if (!rig.ok)
            return;

        uint32_t slot = rig.btSlot;
        rig.sim.setHoldResetEp(slot, 5);
        std::atomic<bool> recoverResult{true};
        std::thread recoverer([&]() {
            recoverResult.store(Usb1XhciTestAccess::recoverHaltedForTest(rig.port, slot, 2, true));
        });
        CHECK(rig.sim.waitUntilResetEpHeld(1500), "R11b standalone recovery never issued RESET_EP");
        bool active = Usb1XhciTestAccess::xferActive(rig.port, slot, 5);
        CHECK(active, "R11b standalone recoverHaltedEndpoint did not mark the endpoint active");

        rig.sim.clearPortCCS(0);
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
        rig.sim.releaseHeldResetEp();
        recoverer.join();
        CHECK(waitSlotCleaned(rig.sim, 0, 4000), "R11b slot not cleaned after standalone recovery");
        CHECK(rig.sim.dmaAfterFreeCount() == 0, "R11b DMA-after-free count=%u",
              rig.sim.dmaAfterFreeCount());
    }
}

/* ============================================================================
 * R12: A normal control request and a STALL recovery must serialize on EP0.
 *      While the control request holds EP0, recovery inside a stalled bulk
 *      transfer must wait instead of queuing CLEAR_FEATURE onto the same ring.
 * ============================================================================ */
static __attribute__((noinline)) void test_r12_control_and_stall_recovery_serialize() {
    printf("=== TEST R12: control request and STALL recovery serialize on EP0 ===\n");
    TestRig rig(16, false);
    CHECK(rig.ok, "R12 rig init failed");
    if (!rig.ok)
        return;

    uint32_t slot = rig.btSlot;
    XHCISimReply stall;
    stall.forceCC = TRB_CC_STALL;
    rig.sim.enqueueReply(slot, 5, stall);

    std::vector<uint8_t> reply = makePattern(8, 0x5A);
    XHCISimReply held;
    held.data = reply;
    held.holdUntilReleased = true;
    rig.sim.enqueueReply(slot, 1, held);

    uint8_t cbuf[8] = {};
    std::atomic<IOReturn> ctlRes{kIOReturnError};
    std::thread ctl([&]() {
        IOUSBDevRequest req{};
        req.bmRequestType = 0xC0;
        req.bRequest = 0x09;
        req.wLength = sizeof(cbuf);
        req.pData = cbuf;
        ctlRes.store(rig.btDev->DeviceRequest(&req, 1500, 1500, nullptr));
    });

    CHECK(rig.sim.waitUntilInFlight(slot, 1, 2000), "R12 control request never in flight");
    uint32_t enqBefore = Usb1XhciTestAccess::ep0Enqueue(rig.port, slot);

    IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(64, kIODirectionIn);
    std::atomic<IOReturn> bulkRes{kIOReturnError};
    std::thread bulk([&]() {
        IOByteCount bytesRead = 0;
        bulkRes.store(rig.btBulkIn->Read(buf, 4000, 4000, 64, kSync, &bytesRead));
    });

    CHECK(waitForCommand(rig.sim, TRACE_CMD_RESET_EP, slot, 5, 2000),
          "R12 STALL recovery never issued RESET_EP for the bulk endpoint");
    std::this_thread::sleep_for(std::chrono::milliseconds(150));

    uint32_t enqDuring = Usb1XhciTestAccess::ep0Enqueue(rig.port, slot);
    CHECK(enqDuring == enqBefore,
          "R12 recovery queued EP0 TRBs while control request held EP0 (%u -> %u)", enqBefore,
          enqDuring);
    CHECK(Usb1XhciTestAccess::xferActive(rig.port, slot, 1),
          "R12 EP0 active flag cleared while control request still owned EP0");

    rig.sim.releaseHeldTransfer(slot, 1);
    ctl.join();
    bulk.join();

    CHECK(ctlRes.load() == kIOReturnSuccess, "R12 control request returned 0x%x", ctlRes.load());
    CHECK(memcmp(cbuf, reply.data(), reply.size()) == 0, "R12 control request data corrupted");
    CHECK(bulkRes.load() == kIOUSBPipeStalled,
          "R12 stalled bulk read returned 0x%x (want kIOUSBPipeStalled)", bulkRes.load());
    CHECK(rig.sim.dmaAfterFreeCount() == 0, "R12 DMA-after-free count=%u",
          rig.sim.dmaAfterFreeCount());
    buf->release();
}

/* ============================================================================
 * R13: Unplug while a control request and STALL recovery both wait on EP0.
 *      R13a has the control request holding EP0 and recovery waiting.
 *      R13b lets recovery finish first while the control request is still
 *      active, catching a shared active flag cleared by the first finisher.
 * ============================================================================ */
static __attribute__((noinline)) void test_r13_unplug_control_and_stall_recovery() {
    printf("=== TEST R13: unplug while control request and STALL recovery wait ===\n");

    /* R13a: control request holds EP0; recovery waits for it; unplug both. */
    {
        TestRig rig(16, false);
        CHECK(rig.ok, "R13a rig init failed");
        if (!rig.ok)
            return;

        uint32_t slot = rig.btSlot;
        XHCISimReply stall;
        stall.forceCC = TRB_CC_STALL;
        rig.sim.enqueueReply(slot, 5, stall);
        XHCISimReply held;
        held.data = makePattern(8, 0x6B);
        held.holdUntilReleased = true;
        rig.sim.enqueueReply(slot, 1, held);

        uint8_t cbuf[8] = {};
        std::atomic<IOReturn> ctlRes{kIOReturnError};
        std::thread ctl([&]() {
            IOUSBDevRequest req{};
            req.bmRequestType = 0xC0;
            req.bRequest = 0x09;
            req.wLength = sizeof(cbuf);
            req.pData = cbuf;
            ctlRes.store(rig.btDev->DeviceRequest(&req, 3000, 3000, nullptr));
        });
        CHECK(rig.sim.waitUntilInFlight(slot, 1, 2000), "R13a control request never in flight");
        uint32_t enqBefore = Usb1XhciTestAccess::ep0Enqueue(rig.port, slot);

        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(64, kIODirectionIn);
        std::atomic<IOReturn> bulkRes{kIOReturnError};
        std::thread bulk([&]() {
            IOByteCount bytesRead = 0;
            bulkRes.store(rig.btBulkIn->Read(buf, 4000, 4000, 64, kSync, &bytesRead));
        });
        CHECK(waitForCommand(rig.sim, TRACE_CMD_RESET_EP, slot, 5, 2000),
              "R13a recovery never issued RESET_EP");
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
        CHECK(Usb1XhciTestAccess::ep0Enqueue(rig.port, slot) == enqBefore,
              "R13a recovery touched EP0 while control request held it");
        CHECK(Usb1XhciTestAccess::xferActive(rig.port, slot, 1),
              "R13a EP0 active flag cleared while control request still waited");

        rig.sim.clearPortCCS(0);
        ctl.join();
        bulk.join();
        CHECK(ctlRes.load() == kIOReturnAborted,
              "R13a control request during unplug returned 0x%x (want kIOReturnAborted)",
              ctlRes.load());
        CHECK(rig.sim.dmaAfterFreeCount() == 0, "R13a DMA-after-free count=%u",
              rig.sim.dmaAfterFreeCount());
        CHECK(waitSlotCleaned(rig.sim, 0, 4000), "R13a slot not cleaned up after unplug");
        buf->release();
    }

    /* R13b: recovery's CLEAR_FEATURE finishes first; the following control
     * request must still own EP0 active across recovery teardown and unplug. */
    {
        TestRig rig(16, false);
        CHECK(rig.ok, "R13b rig init failed");
        if (!rig.ok)
            return;

        uint32_t slot = rig.btSlot;
        XHCISimReply stall;
        stall.forceCC = TRB_CC_STALL;
        rig.sim.enqueueReply(slot, 5, stall);
        XHCISimReply heldRecovery;
        heldRecovery.holdUntilReleased = true;
        rig.sim.enqueueReply(slot, 1, heldRecovery);

        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(64, kIODirectionIn);
        std::atomic<IOReturn> bulkRes{kIOReturnError};
        std::thread bulk([&]() {
            IOByteCount bytesRead = 0;
            bulkRes.store(rig.btBulkIn->Read(buf, 4000, 4000, 64, kSync, &bytesRead));
        });
        CHECK(rig.sim.waitUntilInFlight(slot, 1, 2000),
              "R13b recovery CLEAR_FEATURE never reached EP0");

        std::vector<uint8_t> reply = makePattern(8, 0x7C);
        XHCISimReply heldControl;
        heldControl.data = reply;
        heldControl.holdUntilReleased = true;
        rig.sim.enqueueReply(slot, 1, heldControl);

        uint8_t cbuf[8] = {};
        std::atomic<IOReturn> ctlRes{kIOReturnError};
        std::thread ctl([&]() {
            IOUSBDevRequest req{};
            req.bmRequestType = 0xC0;
            req.bRequest = 0x09;
            req.wLength = sizeof(cbuf);
            req.pData = cbuf;
            ctlRes.store(rig.btDev->DeviceRequest(&req, 2000, 2000, nullptr));
        });
        std::this_thread::sleep_for(std::chrono::milliseconds(100));

        rig.sim.releaseHeldTransfer(slot, 1);
        bulk.join();
        CHECK(bulkRes.load() == kIOUSBPipeStalled,
              "R13b stalled bulk read returned 0x%x (want kIOUSBPipeStalled)", bulkRes.load());
        CHECK(rig.sim.waitUntilInFlight(slot, 1, 2000),
              "R13b control request never became in flight");
        CHECK(Usb1XhciTestAccess::xferActive(rig.port, slot, 1),
              "R13b EP0 active flag was cleared by the earlier recovery finisher");

        rig.sim.clearPortCCS(0);
        ctl.join();
        CHECK(ctlRes.load() == kIOReturnAborted,
              "R13b control request during unplug returned 0x%x (want kIOReturnAborted)",
              ctlRes.load());
        CHECK(rig.sim.dmaAfterFreeCount() == 0, "R13b DMA-after-free count=%u",
              rig.sim.dmaAfterFreeCount());
        CHECK(waitSlotCleaned(rig.sim, 0, 4000), "R13b slot not cleaned up after unplug");
        buf->release();
    }
}

static bool waitPortRouteGone(XHCISim &sim, uint8_t port, uint32_t route, int timeoutMs) {
    int64_t deadline = nowMs() + timeoutMs;
    while (nowMs() < deadline) {
        if (sim.slotIdForPortRoute(port, route) == 0)
            return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return sim.slotIdForPortRoute(port, route) == 0;
}

static bool waitPortRouteSlot(XHCISim &sim, uint8_t port, uint32_t route, uint32_t *slotOut,
                              int timeoutMs) {
    int64_t deadline = nowMs() + timeoutMs;
    while (nowMs() < deadline) {
        uint32_t slot = sim.slotIdForPortRoute(port, route);
        if (slot != 0) {
            if (slotOut)
                *slotOut = slot;
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return false;
}

static bool waitDiskForRoute(TestRig &rig, uint8_t port, uint32_t route, uint32_t *slotOut,
                             EdenXHCIMassStorageDisk **diskOut, EdenXHCIMassStorageDisk *exclude,
                             int timeoutMs) {
    int64_t deadline = nowMs() + timeoutMs;
    while (nowMs() < deadline) {
        uint32_t slot = rig.sim.slotIdForPortRoute(port, route);
        if (slot != 0) {
            EdenXHCIMassStorageDisk *disk = nullptr;
            if (Usb1XhciTestAccess::diskIndexForSlot(rig.port, slot, &disk, exclude) >= 0 &&
                disk != nullptr) {
                if (slotOut)
                    *slotOut = slot;
                if (diskOut)
                    *diskOut = disk;
                return true;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return false;
}

static bool waitMscCleared(EdenXHCIPort *port, uint32_t slot, EdenXHCIMassStorageDisk *oldDisk,
                           int timeoutMs) {
    int64_t deadline = nowMs() + timeoutMs;
    while (nowMs() < deadline) {
        if (Usb1XhciTestAccess::mscSlotCleared(port, slot, oldDisk))
            return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return Usb1XhciTestAccess::mscSlotCleared(port, slot, oldDisk);
}

static bool diskRead512(EdenXHCIMassStorageDisk *disk) {
    IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(512, kIODirectionIn);
    if (!buf)
        return false;
    DiskIOCapture cap;
    IOStorageCompletion comp{};
    comp.target = &cap;
    comp.action = &diskIoCallback;
    comp.parameter = &cap;
    IOReturn ret = disk->doAsyncReadWrite(buf, 0, 1, nullptr, &comp);
    bool ok = (ret == kIOReturnSuccess && cap.called && cap.status == kIOReturnSuccess &&
               cap.actual == 512);
    buf->release();
    return ok;
}

static uint64_t diskCapacityBlocks(EdenXHCIMassStorageDisk *disk) {
    if (!disk)
        return 0;
    UInt64 blockSize = 0, maxBlock = 0;
    if (disk->reportBlockSize(&blockSize) != kIOReturnSuccess || blockSize == 0)
        return 0;
    if (disk->reportMaxValidBlock(&maxBlock) != kIOReturnSuccess)
        return 0;
    return maxBlock + 1;
}

static bool waitForFlag(int timeoutMs, std::function<bool()> pred) {
    int64_t deadline = nowMs() + timeoutMs;
    while (nowMs() < deadline) {
        if (pred())
            return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return pred();
}

/* ============================================================================
 * R14: Nested hub status-change endpoint detects child disconnect/connect.
 * ============================================================================ */
static __attribute__((noinline)) void test_r14_nested_hub_hotplug() {
    printf("=== TEST R14: Nested hub status-change connect/disconnect ===\n");
    TestRig rig(16, false, false, false, true, [](XHCISim &s) {
        s.hubAttachHub(0, 3, 4); /* root hub port 3 -> nested hub (route 0x3) */
        s.hubAttachMsc(0x3, 1);  /* nested hub port 1 -> disk (route 0x13) */
    });
    CHECK(rig.ok, "R14 rig init failed");
    if (!rig.ok)
        return;

    uint32_t rootHub = rig.sim.slotIdForPortRoute(3, 0);
    uint32_t nestedHub = rig.sim.slotIdForPortRoute(3, 0x3);
    uint32_t oldSlot = rig.sim.slotIdForPortRoute(3, 0x13);
    CHECK(rootHub != 0 && nestedHub != 0 && oldSlot != 0,
          "R14 nested hub topology not enumerated (root=%u nested=%u disk=%u)", rootHub, nestedHub,
          oldSlot);
    if (!rootHub || !nestedHub || !oldSlot)
        return;

    EdenXHCIMassStorageDisk *oldDisk = nullptr;
    int oldIdx = Usb1XhciTestAccess::diskIndexForSlot(rig.port, oldSlot, &oldDisk);
    CHECK(oldIdx >= 0 && oldDisk != nullptr, "R14 disk behind nested hub not published");
    if (!oldDisk)
        return;
    oldDisk->retain();
    CHECK(diskRead512(oldDisk), "R14 disk behind nested hub read failed before unplug");
    CHECK(rig.sim.waitUntilInFlight(nestedHub, 3, 1500),
          "R14 nested hub status-change endpoint was not armed");

    /* Idle: the driver must wait on the status-change endpoint, not poll
     * GET_PORT_STATUS for hub ports. */
    uint32_t before = rig.sim.hubPortStatusRequestCount();
    std::this_thread::sleep_for(std::chrono::milliseconds(700));
    uint32_t after = rig.sim.hubPortStatusRequestCount();
    CHECK(after == before, "R14 hub port status polled while idle (%u -> %u)", before, after);

    rig.sim.hubSetConnected(0x3, 1, false);
    CHECK(waitPortRouteGone(rig.sim, 3, 0x13, 5000),
          "R14 nested hub port disconnect not detected (disk slot still enabled)");
    CHECK(waitMscCleared(rig.port, oldSlot, oldDisk, 3000),
          "R14 nested hub disk nub not cleared on disconnect");
    CHECK(rig.sim.slotIdForPortRoute(3, 0) == rootHub, "R14 root hub slot lost after child unplug");
    CHECK(rig.sim.slotIdForPortRoute(3, 0x3) == nestedHub,
          "R14 nested hub slot lost after its child unplugged");

    rig.sim.hubSetConnected(0x3, 1, true);
    uint32_t newSlot = 0;
    EdenXHCIMassStorageDisk *newDisk = nullptr;
    CHECK(waitDiskForRoute(rig, 3, 0x13, &newSlot, &newDisk, oldDisk, 6000),
          "R14 reconnect on nested hub port not detected");
    if (newDisk) {
        CHECK(newSlot != 0 && newSlot != 0x13, "R14 nested hub disk slot not assigned");
        CHECK(newSlot == oldSlot, "R14 nested hub replay used slot %u, expected freed slot %u",
              newSlot, oldSlot);
        CHECK(diskRead512(newDisk), "R14 reconnected nested hub disk read failed");
    }
    CHECK(Usb1XhciTestAccess::xferActive(rig.port, nestedHub, 3) ||
              rig.sim.waitUntilInFlight(nestedHub, 3, 1500),
          "R14 nested hub status-change endpoint not re-armed after reconnect");
    CHECK(rig.sim.dmaAfterFreeCount() == 0, "R14 DMA-after-free count=%u",
          rig.sim.dmaAfterFreeCount());
    oldDisk->release();
}

/* ============================================================================
 * R15: Two disks on one hub: removing one tears down only that slot and the
 *      other disk keeps working.
 * ============================================================================ */
static __attribute__((noinline)) void test_r15_two_disks_one_hub() {
    printf("=== TEST R15: Two disks on one hub; remove only one ===\n");
    TestRig rig(16, false, false, false, true, [](XHCISim &s) {
        s.hubAttachMsc(0, 1); /* root hub port 1 -> disk A (route 0x1) */
        s.hubAttachMsc(0, 2); /* root hub port 2 -> disk B (route 0x2) */
    });
    CHECK(rig.ok, "R15 rig init failed");
    if (!rig.ok)
        return;

    uint32_t rootHub = rig.sim.slotIdForPortRoute(3, 0);
    uint32_t slotA = 0, slotB = 0;
    EdenXHCIMassStorageDisk *diskA = nullptr, *diskB = nullptr;
    bool haveA = waitDiskForRoute(rig, 3, 0x1, &slotA, &diskA, nullptr, 2000);
    bool haveB = waitDiskForRoute(rig, 3, 0x2, &slotB, &diskB, nullptr, 2000);
    CHECK(rootHub != 0 && haveA && haveB, "R15 hub topology incomplete (hub=%u A=%d/%u B=%d/%u)",
          rootHub, (int)haveA, slotA, (int)haveB, slotB);
    if (!rootHub || !haveA || !haveB)
        return;
    diskA->retain();
    diskB->retain();
    CHECK(slotA != slotB, "R15 both disks share slot %u", slotA);
    CHECK(diskRead512(diskA) && diskRead512(diskB), "R15 initial disk reads failed");

    rig.sim.hubSetConnected(0, 1, false);
    CHECK(waitPortRouteGone(rig.sim, 3, 0x1, 5000), "R15 disk A disconnect not detected");
    CHECK(waitMscCleared(rig.port, slotA, diskA, 3000), "R15 disk A nub not cleared");
    CHECK(rig.sim.slotIdForPortRoute(3, 0x2) == slotB,
          "R15 disk B slot changed/removed when disk A unplugged (got %u want %u)",
          rig.sim.slotIdForPortRoute(3, 0x2), slotB);
    CHECK(Usb1XhciTestAccess::diskIndexForSlot(rig.port, slotB, &diskB) >= 0,
          "R15 disk B nub lost when disk A unplugged");
    CHECK(diskRead512(diskB), "R15 disk B read failed after disk A unplugged");

    rig.sim.hubSetConnected(0, 1, true);
    uint32_t newSlotA = 0;
    EdenXHCIMassStorageDisk *newDiskA = nullptr;
    CHECK(waitDiskForRoute(rig, 3, 0x1, &newSlotA, &newDiskA, diskA, 6000),
          "R15 disk A reconnect not detected");
    if (newDiskA) {
        CHECK(newSlotA == slotA, "R15 disk A reuse got slot %u want %u", newSlotA, slotA);
        CHECK(diskRead512(newDiskA), "R15 disk A read failed after reconnect");
    }
    CHECK(rig.sim.slotIdForPortRoute(3, 0x2) == slotB,
          "R15 disk B slot changed after disk A reconnect");
    CHECK(diskRead512(diskB), "R15 disk B read failed after disk A reconnect");
    CHECK(rig.sim.slotIdForPortRoute(3, 0) == rootHub, "R15 hub slot changed");
    CHECK(rig.sim.dmaAfterFreeCount() == 0, "R15 DMA-after-free count=%u",
          rig.sim.dmaAfterFreeCount());
    diskA->release();
    diskB->release();
}

/* ============================================================================
 * R16: Whole hub removed while a disk behind it has an in-flight transfer.
 * ============================================================================ */
static __attribute__((noinline)) void test_r16_hub_removed_with_busy_disk() {
    printf("=== TEST R16: Whole hub removed while disk behind it is busy ===\n");

    /* R16a: root port disconnect removes hub and disk subtree together. */
    {
        TestRig rig(16, false, false, false, true, [](XHCISim &s) { s.hubAttachMsc(0, 1); });
        CHECK(rig.ok, "R16a rig init failed");
        if (!rig.ok)
            return;

        uint32_t rootHub = rig.sim.slotIdForPortRoute(3, 0);
        uint32_t diskSlot = 0;
        EdenXHCIMassStorageDisk *disk = nullptr;
        bool have = waitDiskForRoute(rig, 3, 0x1, &diskSlot, &disk, nullptr, 2000);
        CHECK(rootHub != 0 && have, "R16a hub topology incomplete (hub=%u disk=%u)", rootHub,
              diskSlot);
        if (!rootHub || !have)
            return;
        disk->retain();

        XHCISimReply held;
        held.data = makePattern(512, 0x41);
        held.holdUntilReleased = true;
        rig.sim.enqueueReply(diskSlot, 3, held);

        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
            kernel_task, kIOMemoryPhysicallyContiguous | kIODirectionInOut, 512,
            0xFFFFFFFFFFFFFFFFULL);
        std::atomic<IOReturn> status{kIOReturnError};
        std::atomic<bool> okResult{true};
        std::thread reader([&]() {
            UInt32 done = 0;
            IOReturn st = kIOReturnError;
            bool ok = Usb1XhciTestAccess::bulkTransferForTest(rig.port, diskSlot, 1, true, buf, 512,
                                                              5000, &done, &st);
            okResult.store(ok);
            status.store(st);
        });
        CHECK(rig.sim.waitUntilInFlight(diskSlot, 3, 1500),
              "R16a disk transfer never in flight behind hub");

        rig.sim.clearPortCCS(3);
        reader.join();
        CHECK(!okResult.load() && status.load() == kIOReturnAborted,
              "R16a busy disk transfer returned ok=%d status=0x%x (want aborted)",
              (int)okResult.load(), status.load());
        CHECK(waitPortRouteGone(rig.sim, 3, 0, 5000), "R16a hub slot not removed");
        CHECK(waitPortRouteGone(rig.sim, 3, 0x1, 5000), "R16a disk slot behind hub not removed");
        CHECK(waitMscCleared(rig.port, diskSlot, disk, 3000),
              "R16a disk behind hub not cleared from fMSC/fDiskNubs");
        CHECK(rig.sim.dmaAfterFreeCount() == 0, "R16a DMA-after-free count=%u",
              rig.sim.dmaAfterFreeCount());
        buf->release();
        disk->release();
    }

    /* R16b: nested hub removed from its parent hub port while its child disk
     * is busy tears down the whole nested subtree, leaving the parent hub. */
    {
        TestRig rig(16, false, false, false, true, [](XHCISim &s) {
            s.hubAttachHub(0, 2, 4); /* root hub port 2 -> nested hub (route 0x2) */
            s.hubAttachMsc(0x2, 1);  /* nested hub port 1 -> disk (route 0x12) */
        });
        CHECK(rig.ok, "R16b rig init failed");
        if (!rig.ok)
            return;

        uint32_t rootHub = rig.sim.slotIdForPortRoute(3, 0);
        uint32_t nestedHub = rig.sim.slotIdForPortRoute(3, 0x2);
        uint32_t diskSlot = 0;
        EdenXHCIMassStorageDisk *disk = nullptr;
        bool have = waitDiskForRoute(rig, 3, 0x12, &diskSlot, &disk, nullptr, 2000);
        CHECK(rootHub != 0 && nestedHub != 0 && have,
              "R16b nested topology incomplete (hub=%u nested=%u disk=%u)", rootHub, nestedHub,
              diskSlot);
        if (!rootHub || !nestedHub || !have)
            return;
        disk->retain();

        XHCISimReply held;
        held.data = makePattern(512, 0x42);
        held.holdUntilReleased = true;
        rig.sim.enqueueReply(diskSlot, 3, held);

        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
            kernel_task, kIOMemoryPhysicallyContiguous | kIODirectionInOut, 512,
            0xFFFFFFFFFFFFFFFFULL);
        std::atomic<IOReturn> status{kIOReturnError};
        std::atomic<bool> okResult{true};
        std::thread reader([&]() {
            UInt32 done = 0;
            IOReturn st = kIOReturnError;
            bool ok = Usb1XhciTestAccess::bulkTransferForTest(rig.port, diskSlot, 1, true, buf, 512,
                                                              5000, &done, &st);
            okResult.store(ok);
            status.store(st);
        });
        CHECK(rig.sim.waitUntilInFlight(diskSlot, 3, 1500),
              "R16b nested disk transfer never in flight");

        rig.sim.hubSetConnected(0, 2, false);
        reader.join();
        CHECK(!okResult.load() && status.load() == kIOReturnAborted,
              "R16b busy nested disk transfer returned ok=%d status=0x%x (want aborted)",
              (int)okResult.load(), status.load());
        CHECK(waitPortRouteGone(rig.sim, 3, 0x2, 5000), "R16b nested hub slot not removed");
        CHECK(waitPortRouteGone(rig.sim, 3, 0x12, 5000),
              "R16b disk slot behind nested hub not removed");
        CHECK(waitMscCleared(rig.port, diskSlot, disk, 3000),
              "R16b nested disk not cleared from fMSC/fDiskNubs");
        CHECK(rig.sim.slotIdForPortRoute(3, 0) == rootHub,
              "R16b parent hub removed when nested hub unplugged");
        CHECK(rig.sim.dmaAfterFreeCount() == 0, "R16b DMA-after-free count=%u",
              rig.sim.dmaAfterFreeCount());
        buf->release();
        disk->release();
    }
}

/* ============================================================================
 * R17: Fast replug of a disk behind a hub (x1): C_PORT_CONNECTION while the
 *      port is still connected must tear down the old child and enumerate the
 *      new one. Also covers a different disk and a replug during a transfer.
 * ============================================================================ */
static __attribute__((noinline)) void test_r17_fast_replug() {
    printf("=== TEST R17: Fast replug behind hub (same/different disk, busy) ===\n");

    /* R17a: x1 fast replug (disconnect+connect between polls). */
    {
        auto rigStorage = std::make_unique<TestRig>(16, false, false, false, true, [](XHCISim &s) {
            s.hubAttachMsc(0, 1, 4096);
            s.hubAttachMsc(0, 2, 4096);
        });
        TestRig &rig = *rigStorage;
        CHECK(rig.ok, "R17a rig init failed");
        if (!rig.ok)
            return;
        uint32_t oldSlot = 0;
        EdenXHCIMassStorageDisk *oldDisk = nullptr;
        bool have = waitDiskForRoute(rig, 3, 0x1, &oldSlot, &oldDisk, nullptr, 2000);
        CHECK(have, "R17a no disk");
        if (!have)
            return;
        oldDisk->retain();
        CHECK(diskRead512(oldDisk), "R17a initial read failed");

        rig.sim.hubSetConnected(0, 1, false);
        rig.sim.hubSetConnected(0, 1, true);
        uint32_t newSlot = 0;
        EdenXHCIMassStorageDisk *newDisk = nullptr;
        bool fresh = waitDiskForRoute(rig, 3, 0x1, &newSlot, &newDisk, oldDisk, 6000);
        CHECK(fresh, "R17a replugged disk never enumerated again");
        CHECK(!fresh || newDisk != oldDisk, "R17a same disk object returned");
        CHECK(!fresh || diskRead512(newDisk), "R17a new disk unreadable");
        CHECK(!diskRead512(oldDisk), "R17a old disk object still readable after replug");
        CHECK(rig.sim.dmaAfterFreeCount() == 0, "R17a DMA-after-free count=%u",
              rig.sim.dmaAfterFreeCount());
        oldDisk->release();
    }

    /* R17b: fast replug with a different-capacity disk. */
    {
        auto rigStorage = std::make_unique<TestRig>(16, false, false, false, true,
                                                    [](XHCISim &s) { s.hubAttachMsc(0, 1, 4096); });
        TestRig &rig = *rigStorage;
        CHECK(rig.ok, "R17b rig init failed");
        if (!rig.ok)
            return;
        uint32_t oldSlot = 0;
        EdenXHCIMassStorageDisk *oldDisk = nullptr;
        bool have = waitDiskForRoute(rig, 3, 0x1, &oldSlot, &oldDisk, nullptr, 2000);
        CHECK(have && diskCapacityBlocks(oldDisk) == 4096,
              "R17b initial disk missing/capacity=%llu",
              (unsigned long long)diskCapacityBlocks(oldDisk));
        if (!have)
            return;
        oldDisk->retain();

        rig.sim.hubReplaceMsc(0, 1, 8192);
        uint32_t newSlot = 0;
        EdenXHCIMassStorageDisk *newDisk = nullptr;
        bool fresh = waitDiskForRoute(rig, 3, 0x1, &newSlot, &newDisk, oldDisk, 6000);
        CHECK(fresh, "R17b different disk never enumerated");
        CHECK(!fresh || diskCapacityBlocks(newDisk) == 8192, "R17b new capacity=%llu want 8192",
              (unsigned long long)diskCapacityBlocks(newDisk));
        CHECK(!fresh || diskRead512(newDisk), "R17b new different disk read failed");
        CHECK(!diskRead512(oldDisk), "R17b old disk still readable");
        CHECK(rig.sim.dmaAfterFreeCount() == 0, "R17b DMA-after-free count=%u",
              rig.sim.dmaAfterFreeCount());
        oldDisk->release();
    }

    /* R17c: fast replug while a bulk transfer on the old disk is in flight. */
    {
        auto rigStorage = std::make_unique<TestRig>(16, false, false, false, true,
                                                    [](XHCISim &s) { s.hubAttachMsc(0, 1, 4096); });
        TestRig &rig = *rigStorage;
        CHECK(rig.ok, "R17c rig init failed");
        if (!rig.ok)
            return;
        uint32_t oldSlot = 0;
        EdenXHCIMassStorageDisk *oldDisk = nullptr;
        bool have = waitDiskForRoute(rig, 3, 0x1, &oldSlot, &oldDisk, nullptr, 2000);
        CHECK(have, "R17c initial disk missing");
        if (!have)
            return;
        oldDisk->retain();

        XHCISimReply held;
        held.data = makePattern(512, 0x47);
        held.holdUntilReleased = true;
        rig.sim.enqueueReply(oldSlot, 3, held);

        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
            kernel_task, kIOMemoryPhysicallyContiguous | kIODirectionInOut, 512,
            0xFFFFFFFFFFFFFFFFULL);
        std::atomic<IOReturn> status{kIOReturnError};
        std::atomic<bool> okResult{true};
        std::thread reader([&]() {
            UInt32 done = 0;
            IOReturn st = kIOReturnError;
            bool ok = Usb1XhciTestAccess::bulkTransferForTest(rig.port, oldSlot, 1, true, buf, 512,
                                                              5000, &done, &st);
            okResult.store(ok);
            status.store(st);
        });
        CHECK(rig.sim.waitUntilInFlight(oldSlot, 3, 1500),
              "R17c old disk transfer never in flight");
        rig.sim.hubReplaceMsc(0, 1, 8192);
        reader.join();
        CHECK(!okResult.load() && status.load() == kIOReturnAborted,
              "R17c old busy transfer returned ok=%d status=0x%x (want aborted)",
              (int)okResult.load(), status.load());

        uint32_t newSlot = 0;
        EdenXHCIMassStorageDisk *newDisk = nullptr;
        bool fresh = waitDiskForRoute(rig, 3, 0x1, &newSlot, &newDisk, oldDisk, 8000);
        CHECK(fresh, "R17c replacement disk not enumerated after busy replug");
        CHECK(!fresh || diskCapacityBlocks(newDisk) == 8192,
              "R17c replacement capacity=%llu want 8192",
              (unsigned long long)diskCapacityBlocks(newDisk));
        CHECK(!fresh || diskRead512(newDisk), "R17c replacement disk read failed");
        CHECK(!diskRead512(oldDisk), "R17c old disk still readable");
        CHECK(rig.sim.dmaAfterFreeCount() == 0, "R17c DMA-after-free count=%u",
              rig.sim.dmaAfterFreeCount());
        buf->release();
        oldDisk->release();
    }
}

/* ============================================================================
 * R18: Empty nested hub stays registered (x2), and a hub whose only device
 *      fails to enumerate stays registered too.
 * ============================================================================ */
static __attribute__((noinline)) void test_r18_empty_nested_hub() {
    printf("=== TEST R18: Empty nested hub + hub whose only device fails ===\n");

    /* R18a: x2 disk plugged into a nested hub that was empty at boot. */
    {
        auto rigStorage = std::make_unique<TestRig>(16, false, false, false, true, [](XHCISim &s) {
            s.hubAttachMsc(0, 2);
            s.hubAttachHub(0, 1, 4);
            s.hubAttachMsc(0x1, 3);
            s.hubSetConnected(0x1, 3, false);
        });
        TestRig &rig = *rigStorage;
        CHECK(rig.ok, "R18a rig init failed");
        if (!rig.ok)
            return;
        uint32_t rootHub = rig.sim.slotIdForPortRoute(3, 0);
        uint32_t nestedHub = rig.sim.slotIdForPortRoute(3, 0x1);
        uint32_t b = 0;
        EdenXHCIMassStorageDisk *db = nullptr;
        bool haveB = waitDiskForRoute(rig, 3, 0x2, &b, &db, nullptr, 2000);
        CHECK(rootHub != 0 && nestedHub != 0 && haveB,
              "R18a topology incomplete (root=%u nested=%u sibling=%d)", rootHub, nestedHub,
              (int)haveB);
        if (!rootHub || !nestedHub || !haveB)
            return;

        rig.sim.hubSetConnected(0x1, 3, true);
        uint32_t n = 0;
        EdenXHCIMassStorageDisk *d = nullptr;
        bool found = waitDiskForRoute(rig, 3, 0x31, &n, &d, nullptr, 8000);
        CHECK(found, "R18a disk in formerly empty nested hub never found");
        if (found)
            CHECK(diskRead512(d), "R18a new nested disk unreadable");
        CHECK(rig.sim.dmaAfterFreeCount() == 0, "R18a DMA-after-free count=%u",
              rig.sim.dmaAfterFreeCount());
    }

    /* R18b: root hub's only device fails its initial enumeration; the hub
     * must remain registered and its status-change endpoint armed. */
    {
        auto rigStorage = std::make_unique<TestRig>(16, false, false, false, true, [](XHCISim &s) {
            s.setFailEnumeration(0x1, 100);
            s.hubAttachMsc(0, 1, 4096);
        });
        TestRig &rig = *rigStorage;
        CHECK(rig.ok, "R18b rig init failed");
        if (!rig.ok)
            return;
        uint32_t hubSlot = rig.sim.slotIdForPortRoute(3, 0);
        CHECK(hubSlot != 0, "R18b hub slot freed when its only device failed to enumerate");
        CHECK(rig.sim.waitUntilInFlight(hubSlot, 3, 2000),
              "R18b hub status-change endpoint not armed");
        waitForFlag(3000, [&]() { return rig.sim.failedEnumerationAttempts() >= 1; });
        CHECK(rig.sim.failedEnumerationAttempts() >= 1,
              "R18b fault injection never observed (attempts=%u)",
              rig.sim.failedEnumerationAttempts());
        CHECK(rig.sim.slotIdForPortRoute(3, 0x1) == 0,
              "R18b failed child unexpectedly left an enabled slot");

        rig.sim.setFailEnumeration(0x1, 0);
        uint32_t slot = 0;
        EdenXHCIMassStorageDisk *disk = nullptr;
        bool recovered = waitDiskForRoute(rig, 3, 0x1, &slot, &disk, nullptr, 8000);
        CHECK(recovered, "R18b hub's only device never retried after fault cleared");
        if (recovered)
            CHECK(diskRead512(disk), "R18b recovered disk read failed");
        CHECK(rig.sim.slotIdForPortRoute(3, 0) == hubSlot, "R18b hub slot changed");
    }
}

/* ============================================================================
 * R19: SuperSpeed hub clears C_PORT_LINK_STATE (25) / C_PORT_CONFIG_ERROR (26)
 *      / C_PORT_BH_RESET (29) with no repeated status events; bitmap bit 0
 *      (hub-local status) is read and cleared exactly once.
 * ============================================================================ */
static __attribute__((noinline)) void test_r19_ss_hub_changes_and_local_status() {
    printf("=== TEST R19: SuperSpeed hub change bits + hub-local status once ===\n");
    TestRig rig(16, false, false, false, true, [](XHCISim &s) {
        s.setRootHubSuperSpeed(true);
        s.hubAttachMsc(0, 1, 4096);
    });
    CHECK(rig.ok, "R19 rig init failed");
    if (!rig.ok)
        return;

    uint32_t hubSlot = rig.sim.slotIdForPortRoute(3, 0);
    uint32_t diskSlot = 0;
    EdenXHCIMassStorageDisk *disk = nullptr;
    bool have = waitDiskForRoute(rig, 3, 0x1, &diskSlot, &disk, nullptr, 3000);
    CHECK(hubSlot != 0 && have, "R19 SuperSpeed hub/disk not enumerated (hub=%u disk=%u)", hubSlot,
          diskSlot);
    if (!hubSlot || !have)
        return;
    disk->retain();
    CHECK(diskRead512(disk), "R19 disk read before change injection failed");
    std::this_thread::sleep_for(std::chrono::milliseconds(150));

    /* Inject the SS-only port changes without C_PORT_CONNECTION: the port is
     * still connected with a live child, so they must only be acknowledged. */
    rig.sim.hubSetPortChanges(0, 1, (1U << 5) | (1U << 6) | (1U << 7));
    bool cleared = waitForFlag(4000, [&]() {
        return rig.sim.hubPortChangeBits(0, 1) == 0 &&
               rig.sim.hubClearPortFeatureCount(0, 1, USB_HUB_FEAT_C_PORT_LINK_STATE) >= 1 &&
               rig.sim.hubClearPortFeatureCount(0, 1, USB_HUB_FEAT_C_PORT_CONFIG_ERROR) >= 1 &&
               rig.sim.hubClearPortFeatureCount(0, 1, USB_HUB_FEAT_C_BH_PORT_RESET) >= 1;
    });
    CHECK(cleared, "R19 SS change bits not cleared (bits=%04x link=%u cfg=%u bh=%u)",
          rig.sim.hubPortChangeBits(0, 1),
          rig.sim.hubClearPortFeatureCount(0, 1, USB_HUB_FEAT_C_PORT_LINK_STATE),
          rig.sim.hubClearPortFeatureCount(0, 1, USB_HUB_FEAT_C_PORT_CONFIG_ERROR),
          rig.sim.hubClearPortFeatureCount(0, 1, USB_HUB_FEAT_C_BH_PORT_RESET));
    CHECK(rig.sim.hubClearPortFeatureCount(0, 1, 22) == 0 &&
              rig.sim.hubClearPortFeatureCount(0, 1, 23) == 0,
          "R19 wrong old feature numbers 22/23 were sent");
    CHECK(rig.sim.slotIdForPortRoute(3, 0x1) == diskSlot,
          "R19 SS link-state change tore down live child");
    CHECK(diskRead512(disk), "R19 disk read after SS change clear failed");

    uint32_t eventsAfterClear = rig.sim.hubStatusEventCount(0);
    std::this_thread::sleep_for(std::chrono::milliseconds(600));
    CHECK(rig.sim.hubStatusEventCount(0) == eventsAfterClear,
          "R19 repeated status events after clearing SS change bits (%u -> %u)", eventsAfterClear,
          rig.sim.hubStatusEventCount(0));

    /* Bitmap bit 0: hub-local status change. Each of local-power and
     * over-current change must be read once and cleared once. */
    for (uint16_t bit = 0; bit <= 1; bit++) {
        uint32_t getsBefore = rig.sim.hubGetHubStatusCount(0);
        uint32_t eventsBefore = rig.sim.hubStatusEventCount(0);
        uint32_t clearsBefore = rig.sim.hubClearHubFeatureCount(0, bit);
        rig.sim.hubSetHubChanges(0, (uint8_t)(1U << bit));
        bool done = waitForFlag(4000, [&]() {
            return rig.sim.hubHubChangeBits(0) == 0 &&
                   rig.sim.hubGetHubStatusCount(0) > getsBefore &&
                   rig.sim.hubClearHubFeatureCount(0, bit) > clearsBefore;
        });
        CHECK(done, "R19 hub-local change bit %u not cleared (bits=%02x gets=%u clears=%u)", bit,
              rig.sim.hubHubChangeBits(0), rig.sim.hubGetHubStatusCount(0) - getsBefore,
              rig.sim.hubClearHubFeatureCount(0, bit) - clearsBefore);
        CHECK(rig.sim.hubGetHubStatusCount(0) - getsBefore == 1,
              "R19 hub status read %u times for change bit %u (want 1)",
              rig.sim.hubGetHubStatusCount(0) - getsBefore, bit);
        CHECK(rig.sim.hubStatusEventCount(0) - eventsBefore == 1,
              "R19 hub-local status event reported %u times for bit %u (want 1)",
              rig.sim.hubStatusEventCount(0) - eventsBefore, bit);
        uint32_t settleEvents = rig.sim.hubStatusEventCount(0);
        uint32_t settleGets = rig.sim.hubGetHubStatusCount(0);
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        CHECK(rig.sim.hubStatusEventCount(0) == settleEvents &&
                  rig.sim.hubGetHubStatusCount(0) == settleGets,
              "R19 hub-local status bit %u kept repeating (events %u->%u gets %u->%u)", bit,
              settleEvents, rig.sim.hubStatusEventCount(0), settleGets,
              rig.sim.hubGetHubStatusCount(0));
    }
    CHECK(rig.sim.dmaAfterFreeCount() == 0, "R19 DMA-after-free count=%u",
          rig.sim.dmaAfterFreeCount());
    disk->release();
}

/* ============================================================================
 * R20: A device behind a hub that fails its first enumeration is retried with
 *      the same bounded attempt count as a root port.
 * ============================================================================ */
static __attribute__((noinline)) void test_r20_hub_port_retry() {
    printf("=== TEST R20: Bounded retries for device behind hub ===\n");

    /* R20a: fails twice, then succeeds on a retry. */
    {
        auto rigStorage = std::make_unique<TestRig>(16, false, false, false, true, [](XHCISim &s) {
            s.setFailEnumeration(0x1, 2);
            s.hubAttachMsc(0, 1, 4096);
        });
        TestRig &rig = *rigStorage;
        CHECK(rig.ok, "R20a rig init failed");
        if (!rig.ok)
            return;
        uint32_t slot = 0;
        EdenXHCIMassStorageDisk *disk = nullptr;
        bool ok = waitDiskForRoute(rig, 3, 0x1, &slot, &disk, nullptr, 9000);
        CHECK(ok, "R20a device behind hub not retried after failed enumeration");
        CHECK(rig.sim.failedEnumerationAttempts() == 2,
              "R20a failed enumeration attempts=%u (want 2)", rig.sim.failedEnumerationAttempts());
        if (ok)
            CHECK(diskRead512(disk), "R20a retried disk read failed");
        CHECK(rig.sim.dmaAfterFreeCount() == 0, "R20a DMA-after-free count=%u",
              rig.sim.dmaAfterFreeCount());
    }

    /* R20b: permanent failure stops at the same 6-attempt limit as root ports. */
    {
        auto rigStorage = std::make_unique<TestRig>(16, false, false, false, true, [](XHCISim &s) {
            s.setFailEnumeration(0x1, 100);
            s.hubAttachMsc(0, 1, 4096);
        });
        TestRig &rig = *rigStorage;
        CHECK(rig.ok, "R20b rig init failed");
        if (!rig.ok)
            return;
        bool gaveUp =
            waitForFlag(14000, [&]() { return rig.sim.failedEnumerationAttempts() >= 6; });
        CHECK(gaveUp, "R20b did not reach retry limit (attempts=%u)",
              rig.sim.failedEnumerationAttempts());
        std::this_thread::sleep_for(std::chrono::milliseconds(800));
        CHECK(rig.sim.failedEnumerationAttempts() == 6, "R20b attempts=%u after give-up (want 6)",
              rig.sim.failedEnumerationAttempts());
        CHECK(rig.sim.slotIdForPortRoute(3, 0x1) == 0,
              "R20b failed child slot present after give-up");
        uint32_t hubSlot = rig.sim.slotIdForPortRoute(3, 0);
        CHECK(hubSlot != 0 && rig.sim.waitUntilInFlight(hubSlot, 3, 1500),
              "R20b hub or its status-change endpoint lost");
        CHECK(rig.sim.dmaAfterFreeCount() == 0, "R20b DMA-after-free count=%u",
              rig.sim.dmaAfterFreeCount());
    }
}

/* ============================================================================
 * R21: tearDownSlot() failure detaches the old slot's parent link, retries
 *      teardown, and does not make the hub port ignore a later device.
 * ============================================================================ */
static __attribute__((noinline)) void test_r21_teardown_failure_recovery() {
    printf("=== TEST R21: tearDownSlot failure recovery and later device ===\n");
    TestRig rig(16, false, false, false, true, [](XHCISim &s) { s.hubAttachMsc(0, 1, 4096); });
    CHECK(rig.ok, "R21 rig init failed");
    if (!rig.ok)
        return;
    uint32_t hubSlot = rig.sim.slotIdForPortRoute(3, 0);
    uint32_t oldSlot = 0;
    EdenXHCIMassStorageDisk *oldDisk = nullptr;
    bool have = waitDiskForRoute(rig, 3, 0x1, &oldSlot, &oldDisk, nullptr, 2000);
    CHECK(hubSlot != 0 && have, "R21 topology incomplete (hub=%u disk=%u)", hubSlot, oldSlot);
    if (!hubSlot || !have)
        return;
    oldDisk->retain();
    CHECK(diskRead512(oldDisk), "R21 initial read failed");

    /* Hold an otherwise unused endpoint active so abortEndpoint() times out
     * and tearDownSlot() fails for this first unplug. */
    Usb1XhciTestAccess::setXferActiveForTest(rig.port, oldSlot, 12, true);
    rig.sim.hubSetConnected(0, 1, false);
    bool pending =
        waitForFlag(7000, [&]() { return Usb1XhciTestAccess::teardownPending(rig.port, oldSlot); });
    CHECK(pending, "R21 teardown failure not tracked as pending");
    CHECK(Usb1XhciTestAccess::slotParentHub(rig.port, oldSlot) == 0 &&
              Usb1XhciTestAccess::slotParentPort(rig.port, oldSlot) == 0,
          "R21 failed slot kept parent link %u:%u",
          Usb1XhciTestAccess::slotParentHub(rig.port, oldSlot),
          Usb1XhciTestAccess::slotParentPort(rig.port, oldSlot));
    CHECK(rig.sim.slotIdForPortRoute(3, 0x1) == oldSlot,
          "R21 slot was freed despite incomplete teardown");
    CHECK(!diskRead512(oldDisk), "R21 old disk still readable after teardown");

    /* A new device arrives while the old slot is still pending. */
    rig.sim.hubReplaceMsc(0, 1, 8192);
    std::this_thread::sleep_for(std::chrono::milliseconds(150));
    Usb1XhciTestAccess::setXferActiveForTest(rig.port, oldSlot, 12, false);

    uint32_t newSlot = 0;
    EdenXHCIMassStorageDisk *newDisk = nullptr;
    bool fresh = waitDiskForRoute(rig, 3, 0x1, &newSlot, &newDisk, oldDisk, 10000);
    CHECK(fresh, "R21 hub port ignored later device after teardown failure");
    CHECK(!fresh || diskCapacityBlocks(newDisk) == 8192, "R21 later disk capacity=%llu want 8192",
          (unsigned long long)diskCapacityBlocks(newDisk));
    CHECK(!fresh || diskRead512(newDisk), "R21 later disk read failed");
    CHECK(!Usb1XhciTestAccess::teardownPending(rig.port, oldSlot),
          "R21 pending teardown never completed");
    CHECK(rig.sim.slotIdForPortRoute(3, 0) == hubSlot, "R21 hub slot changed/lost");
    CHECK(rig.sim.dmaAfterFreeCount() == 0, "R21 DMA-after-free count=%u",
          rig.sim.dmaAfterFreeCount());
    oldDisk->release();
}

/* ============================================================================
 * R22: Root-port retry limit. A permanently failing device stops after exactly
 *      kMaxPortAttempts (6) around the driver's own fPortFailures counter,
 *      stays quiet for several seconds, and a working device plugged into the
 *      same port afterwards is found.
 * ============================================================================ */
static __attribute__((noinline)) void test_r22_root_port_retry_limit() {
    printf("=== TEST R22: Root port retry limit and later working device ===\n");
    TestRig rig(16, false, false, true, false,
                [](XHCISim &s) { s.setFailEnumerationOnRootPort(2, 100); });
    CHECK(rig.ok, "R22 rig init failed");
    if (!rig.ok)
        return;

    bool reachedSix =
        waitForFlag(30000, [&]() { return Usb1XhciTestAccess::portFailures(rig.port, 2) >= 6; });
    uint8_t failuresAtSix = Usb1XhciTestAccess::portFailures(rig.port, 2);
    CHECK(reachedSix, "R22 port 2 never reached 6 failures (fPortFailures=%u)", failuresAtSix);
    CHECK(failuresAtSix == 6, "R22 expected exactly 6 fPortFailures, got %u", failuresAtSix);
    CHECK(Usb1XhciTestAccess::portOccupied(rig.port, 2),
          "R22 port 2 not occupied after give-up (would retry every pass)");

    /* The failed device remains physically connected: no further attempts for
     * several hotplug poll passes. */
    std::this_thread::sleep_for(std::chrono::milliseconds(4000));
    uint8_t failuresAfterIdle = Usb1XhciTestAccess::portFailures(rig.port, 2);
    CHECK(failuresAfterIdle == 6,
          "R22 retried a failed root port after give-up (fPortFailures=%u, want 6)",
          failuresAfterIdle);
    CHECK(Usb1XhciTestAccess::portOccupied(rig.port, 2),
          "R22 port 2 became unoccupied while failed device stayed plugged");

    /* Physically replace it with a working device: unplug resets port state,
     * then clear the fault and replug. */
    rig.sim.clearPortCCS(2);
    bool unplugged = waitForFlag(4000, [&]() {
        return !Usb1XhciTestAccess::portOccupied(rig.port, 2) &&
               Usb1XhciTestAccess::portFailures(rig.port, 2) == 0;
    });
    CHECK(unplugged, "R22 root port 2 state did not reset on unplug (failures=%u occupied=%d)",
          Usb1XhciTestAccess::portFailures(rig.port, 2),
          (int)Usb1XhciTestAccess::portOccupied(rig.port, 2));

    rig.sim.setFailEnumerationOnRootPort(2, 0);
    rig.sim.setPortCCS(2);
    uint32_t slot = 0;
    EdenXHCIMassStorageDisk *disk = nullptr;
    bool found = waitDiskForRoute(rig, 2, 0, &slot, &disk, nullptr, 6000);
    CHECK(found, "R22 working device on root port 2 not found after replug");
    if (found)
        CHECK(diskRead512(disk), "R22 working disk on root port 2 read failed");
    CHECK(rig.sim.dmaAfterFreeCount() == 0, "R22 DMA-after-free count=%u",
          rig.sim.dmaAfterFreeCount());
}

/* ============================================================================
 * R23: MSI index selection, USBSTS.EINT ack, silent-IRQ 1 ms fallback, and
 *      no 50 ms lost-wakeup stall in waitTransferEvent().
 * ============================================================================ */
static void test_r23_msi_selection_eint_and_no_lost_wakeup() {
    printf("=== TEST R23: MSI index selection, EINT ack, and no lost-wakeup stall ===\n");
    auto rig = std::make_unique<TestRig>(64, false);
    CHECK(rig->ok, "TestRig(r23) init failed");
    if (!rig->ok)
        return;

    /* 1. IOPCIDevice exposes legacy INTx at index 0 and MSI at index 1.
     *    EdenXHCIPort::start() must choose index 1 (MSI). */
    CHECK(rig->pci->registeredInterruptIndex() == 1,
          "R23 expected MSI source index 1, got %d", rig->pci->registeredInterruptIndex());

    /* 2. Silent-IRQ fallback: before any interrupt has fired, a delayed
     *    transfer (3 ms) must resolve via the 1 ms polling fallback, NOT
     *    stall for the 50 ms doorbell-recovery tick. */
    {
        XHCISimReply delayed;
        delayed.data = makePattern(64, 0x23);
        delayed.holdUntilReleased = true;
        rig->sim.enqueueReply(rig->btSlot, 5, delayed);

        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(64, kIODirectionIn);
        IOByteCount got = 0;
        std::thread releaser([&]() {
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
            rig->sim.releaseHeldTransfer(rig->btSlot, 5);
        });
        int64_t t0 = nowMs();
        IOReturn kr = rig->btBulkIn->Read(buf, 500, 500, 64, kSync, &got);
        int64_t dt = nowMs() - t0;
        releaser.join();
        buf->release();

        CHECK(kr == kIOReturnSuccess && got == 64,
              "R23 silent-IRQ read failed kr=0x%x got=%llu", kr, (unsigned long long)got);
        CHECK(dt < 30, "R23 silent-IRQ read stalled %lld ms (expected < 30 ms, not 50 ms)",
              (long long)dt);
    }

    /* 3. Triggering MSI wakes waitTransferEvent() immediately and does not
     *    suffer a 50 ms lost-wakeup stall across repeated fast transfers. */
    rig->pci->triggerMSI();
    for (int iter = 0; iter < 10; iter++) {
        XHCISimReply fast;
        fast.data = makePattern(64, (uint8_t)(0x40 + iter));
        fast.holdUntilReleased = true;
        rig->sim.enqueueReply(rig->btSlot, 5, fast);

        IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::withCapacity(64, kIODirectionIn);
        IOByteCount got = 0;
        std::thread releaser([&]() {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            rig->sim.releaseHeldTransfer(rig->btSlot, 5);
            rig->pci->triggerMSI();
        });
        int64_t t0 = nowMs();
        IOReturn kr = rig->btBulkIn->Read(buf, 500, 500, 64, kSync, &got);
        int64_t dt = nowMs() - t0;
        releaser.join();
        buf->release();

        CHECK(kr == kIOReturnSuccess && got == 64,
              "R23 MSI read iter=%d failed kr=0x%x got=%llu", iter, kr, (unsigned long long)got);
        CHECK(dt < 30, "R23 MSI read iter=%d stalled %lld ms (lost wakeup!)", iter, (long long)dt);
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
    if (which == "r1" || which == "all")
        test_r1_interrupt_in_persistent_td();
    if (which == "r2" || which == "all")
        test_r2_preserve_data_on_stop();
    if (which == "r3" || which == "all")
        test_r3_unconfirmed_cancel_retains_dma();
    if (which == "r4" || which == "all")
        test_r4_chained_td_single_short_event();
    if (which == "r5" || which == "all")
        test_r5_unplug_during_transfers();
    if (which == "r6" || which == "all")
        test_r6_bulk_only_slot_unplug();
    if (which == "r7" || which == "all")
        test_r7_eval_stop_events();
    if (which == "r8" || which == "all")
        test_r8_abort_endpoint_timeout();
    if (which == "r9" || which == "all")
        test_r9_disable_slot_unconfirmed();
    if (which == "r10" || which == "all")
        test_r10_old_disk_cannot_reach_new_device();
    if (which == "r11" || which == "all")
        test_r11_stall_recovery_keeps_transfer_active();
    if (which == "r12" || which == "all")
        test_r12_control_and_stall_recovery_serialize();
    if (which == "r13" || which == "all")
        test_r13_unplug_control_and_stall_recovery();
    if (which == "r14" || which == "all")
        test_r14_nested_hub_hotplug();
    if (which == "r15" || which == "all")
        test_r15_two_disks_one_hub();
    if (which == "r16" || which == "all")
        test_r16_hub_removed_with_busy_disk();
    if (which == "r17" || which == "all")
        test_r17_fast_replug();
    if (which == "r18" || which == "all")
        test_r18_empty_nested_hub();
    if (which == "r19" || which == "all")
        test_r19_ss_hub_changes_and_local_status();
    if (which == "r20" || which == "all")
        test_r20_hub_port_retry();
    if (which == "r21" || which == "all")
        test_r21_teardown_failure_recovery();
    if (which == "r22" || which == "all")
        test_r22_root_port_retry_limit();
    if (which == "r23" || which == "all")
        test_r23_msi_selection_eint_and_no_lost_wakeup();

    if (gFailures == 0) {
        printf("RESULT [%s]: PASS (0 failures)\n", which.c_str());
        return 0;
    } else {
        printf("RESULT [%s]: FAIL (%d failure(s))\n", which.c_str(), gFailures);
        return 1;
    }
}
