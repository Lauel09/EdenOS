/*
 * IOVirtIOTransport.h - the virtio 1.0 modern PCI transport the virtio drivers
 * share (VIRTIO 1.1, section 4.1).
 *
 * Copyright (c) 2026 The PureDarwin Project
 *
 * SPDX-License-Identifier: MPL-2.0 OR BSD-2-Clause
 */
#pragma once

#include <IOKit/IOLib.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/pci/IOPCIDevice.h>

// One split virtqueue: descriptor table + avail ring + used ring, each a
// separate physically-contiguous allocation.
struct VirtQueue {
    IOBufferMemoryDescriptor *descMem;
    IOBufferMemoryDescriptor *availMem;
    IOBufferMemoryDescriptor *usedMem;
    void      *desc;   // struct VRingDesc[queueSize]
    void      *avail;  // struct VRingAvailHdr + ring[queueSize]
    void      *used;   // struct VRingUsedHdr + ring[queueSize] of VRingUsedElem
    uint16_t   queueSize;
    uint16_t   queueIndex;
    uint16_t   lastUsedIdx;
    volatile uint8_t *notifyAddr; // resolved once in initQueue, see notify()
    uint16_t   nextFreeDesc; // simple bump allocator, caller is responsible
                             // for not exceeding queueSize descriptors
                             // in flight at once (fine for a polling,
                             // one-request-at-a-time driver)
    bool       stalled;      // a blocking poll gave up on a request the device
                             // may still complete later, the next submit has
                             // to resync before it can trust the used ring
    // opt-in free list (enableFreeList) for drivers whose requests complete out of order
    bool       useFreeList;
    uint16_t   freeHead;
    uint16_t   numFree;
};

struct VRingDesc {
    uint64_t addr;
    uint32_t len;
    uint16_t flags;
    uint16_t next;
};
enum { VRING_DESC_F_NEXT = 1, VRING_DESC_F_WRITE = 2, VRING_DESC_F_INDIRECT = 4 };
enum { VRING_AVAIL_F_NO_INTERRUPT = 1, VRING_USED_F_NO_NOTIFY = 1 };
enum { VIRTIO_RING_F_INDIRECT_DESC = 1u << 28 };
enum { VIRTIO_F_VERSION_1_HI = 1u << 0 }; // bit 32 (word 1 bit 0): VIRTIO_F_VERSION_1

struct VRingAvailHdr { uint16_t flags; uint16_t idx; };
struct VRingUsedHdr  { uint16_t flags; uint16_t idx; };
struct VRingUsedElem { uint32_t id; uint32_t len; };

// One descriptor's worth of a chain being submitted, addr/len describe a
// physically-contiguous buffer, write == device-writable (response-style)
// vs device-readable (request-style).
struct VirtIOChainEntry {
    uint64_t addr;
    uint32_t len;
    bool     write;
    // addr/len name a table of VRingDesc the device reads the chain from
    bool     indirect;
};

enum {
    VIRTIO_STATUS_ACKNOWLEDGE        = 1,
    VIRTIO_STATUS_DRIVER             = 2,
    VIRTIO_STATUS_DRIVER_OK          = 4,
    VIRTIO_STATUS_FEATURES_OK        = 8,
    VIRTIO_STATUS_DEVICE_NEEDS_RESET = 64,
    VIRTIO_STATUS_FAILED             = 128,
};

class IOVirtIOTransport {
public:
    IOVirtIOTransport();

    // Maps the common/notify/isr/device config PCI capabilities and
    // performs ACKNOWLEDGE|DRIVER. Caller does feature negotiation next
    // (negotiateFeatures), then setDriverOk() once virtqueues are set up.
    bool attach(IOPCIDevice *pci);
    void detach();

    // Reads device feature bits word 0 (0-31) and word 1 (32-63).
    uint32_t deviceFeaturesLow();
    uint32_t deviceFeaturesHigh();

    // Negotiates low (0-31) and optional high (32-63) feature bits, always
    // verifying and acking VIRTIO_F_VERSION_1 (bit 32) per VIRTIO 1.0+.
    bool negotiateFeatures(uint32_t driverFeatureBitsLow);
    bool negotiateFeatures(uint32_t driverFeatureBitsLow, uint32_t driverFeatureBitsHigh);
    void setDriverOk();
    bool isDeviceOk(); // DRIVER_OK still set, DEVICE_NEEDS_RESET not set

    bool initQueue(VirtQueue *vq, uint16_t index, uint16_t maxSize);
    void freeQueue(VirtQueue *vq);

    // Builds a descriptor chain from `entries[0..count)` in order and
    // publishes it on the avail ring. Returns the head descriptor index.
    uint16_t addDescChain(VirtQueue *vq, const VirtIOChainEntry *entries, unsigned count);

    void notify(VirtQueue *vq);

    // Polls the used ring for the next completion. Returns false on
    // timeout. Non-blocking variant (timeoutMs == 0) checks once and
    // returns immediately.
    bool pollForCompletion(VirtQueue *vq, unsigned timeoutMs, uint32_t *outLen = 0, uint16_t *outId = 0);

    // Non-blocking interrupt-driven used-ring helpers.
    bool hasCompleted(const VirtQueue *vq) const;
    bool popUsed(VirtQueue *vq, uint16_t *outId, uint32_t *outLen = 0);
    void setInterruptsEnabled(VirtQueue *vq, bool enabled);

    // free-list allocation: chains stay owned by the device until freeDescChain, so requests may
    // complete in any order. addDescChainFree returns -1 when too few descriptors are free
    void enableFreeList(VirtQueue *vq);
    int  addDescChainFree(VirtQueue *vq, const VirtIOChainEntry *entries, unsigned count);
    void freeDescChain(VirtQueue *vq, uint16_t head);

    // a VIRTIO_PCI_CAP_SHARED_MEMORY_CFG region by shmid: guest physical address and length
    bool sharedMemoryRegion(uint8_t shmid, uint64_t *outPhys, uint64_t *outLength);

    volatile uint8_t *deviceConfig() const { return fDeviceCfg; }
    uint8_t readIsr(); // clears the ISR status bits on read, per spec
    // msi-x table entries for one queue and for config changes, kNoVector leaves one silent
    enum { kNoVector = 0xffff };
    bool setMsixVectors(VirtQueue *vq, uint16_t queueVector, uint16_t configVector);

private:
    IOPCIDevice       *fPCIDevice;
    IOMemoryMap       *fCommonCfgMap;
    IOMemoryMap       *fNotifyCfgMap;
    IOMemoryMap       *fIsrCfgMap;
    IOMemoryMap       *fDeviceCfgMap;
    volatile uint8_t  *fCommonCfg;
    volatile uint8_t  *fNotifyCfg;
    volatile uint8_t  *fIsrCfg;
    volatile uint8_t  *fDeviceCfg;
    uint32_t           fNotifyOffMultiplier;

    struct SharedMemoryCap { uint8_t id, bar; uint64_t offset, length; };
    enum { kMaxSharedMemoryCaps = 4 };
    SharedMemoryCap    fShm[kMaxSharedMemoryCaps];
    unsigned           fShmCount;
};
