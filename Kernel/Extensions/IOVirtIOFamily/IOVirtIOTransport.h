/*
 * IOVirtIOTransport.h - thin C++ wrapper over the ported FreeBSD VirtIO
 * transport and virtqueue implementation.
 *
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
#pragma once

#include <IOKit/IOLib.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/pci/IOPCIDevice.h>

// One split virtqueue.  The actual ring lives in the FreeBSD virtqueue code;
// only queueSize is part of the old driver-visible interface.
struct VirtQueue {
    void      *vq;            // struct virtqueue *
    uint16_t   queueSize;
    uint16_t   queueIndex;
    uint16_t   requestedSize;
    uint8_t    initialized;
    uint8_t    allocated;
    uint8_t    useFreeList;
    uint8_t    intrStateSet;
    uint8_t    intrDisabled;
};

// Kept for source compatibility with drivers that name these types.
struct VRingDesc {
    uint64_t addr;
    uint32_t len;
    uint16_t flags;
    uint16_t next;
};
enum { VRING_DESC_F_NEXT = 1, VRING_DESC_F_WRITE = 2, VRING_DESC_F_INDIRECT = 4 };
enum { VRING_AVAIL_F_NO_INTERRUPT = 1, VRING_USED_F_NO_NOTIFY = 1 };
enum { VIRTIO_RING_F_INDIRECT_DESC = 1u << 28 };
enum { VIRTIO_F_VERSION_1_HI = 1u << 0 };

struct VRingAvailHdr { uint16_t flags; uint16_t idx; };
struct VRingUsedHdr  { uint16_t flags; uint16_t idx; };
struct VRingUsedElem { uint32_t id; uint32_t len; };

// One descriptor's worth of a chain being submitted.
struct VirtIOChainEntry {
    uint64_t addr;
    uint32_t len;
    bool     write;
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

    bool attach(IOPCIDevice *pci);
    void detach();

    uint32_t deviceFeaturesLow();
    uint32_t deviceFeaturesHigh();

    bool negotiateFeatures(uint32_t driverFeatureBitsLow);
    bool negotiateFeatures(uint32_t driverFeatureBitsLow, uint32_t driverFeatureBitsHigh);
    void setDriverOk();
    bool isDeviceOk();

    bool initQueue(VirtQueue *vq, uint16_t index, uint16_t maxSize);
    void freeQueue(VirtQueue *vq);

    uint16_t addDescChain(VirtQueue *vq, const VirtIOChainEntry *entries, unsigned count);

    void notify(VirtQueue *vq);

    bool pollForCompletion(VirtQueue *vq, unsigned timeoutMs, uint32_t *outLen = 0, uint16_t *outId = 0);

    bool hasCompleted(const VirtQueue *vq) const;
    bool popUsed(VirtQueue *vq, uint16_t *outId, uint32_t *outLen = 0);
    void setInterruptsEnabled(VirtQueue *vq, bool enabled);

    void enableFreeList(VirtQueue *vq);
    int  addDescChainFree(VirtQueue *vq, const VirtIOChainEntry *entries, unsigned count);
    void freeDescChain(VirtQueue *vq, uint16_t head);

    bool sharedMemoryRegion(uint8_t shmid, uint64_t *outPhys, uint64_t *outLength);

    volatile uint8_t *deviceConfig() const { return fDeviceCfg; }
    uint8_t readIsr();
    enum { kNoVector = 0xffff };
    bool setMsixVectors(VirtQueue *vq, uint16_t queueVector, uint16_t configVector);

private:
    bool mapDeviceConfig(IOPCIDevice *pci);
    int enqueueChain(VirtQueue *vq, const VirtIOChainEntry *entries, unsigned count,
                bool wantFree);
    void allocateQueuesLocked();

    IOPCIDevice       *fPCIDevice;
    void              *fPciDev;
    void              *fChild;
    bool               fAttached;
    bool               fHaveFeatures;
    bool               fHaveFeatureHigh;
    bool               fDriverOk;
    uint32_t           fDevFeatLo;
    uint32_t           fDevFeatHi;
    void              *fDevCfgMap;
    volatile uint8_t  *fDeviceCfg;
    VirtQueue         *fQueues[8];
    unsigned           fMaxQueueIndex;
    uint32_t           fCookieSeq;

};
