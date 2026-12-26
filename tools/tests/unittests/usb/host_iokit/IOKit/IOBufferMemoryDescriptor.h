// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
#ifndef _HOST_IOKIT_IOBUFFERMEMORYDESCRIPTOR_H
#define _HOST_IOKIT_IOBUFFERMEMORYDESCRIPTOR_H

#include <IOKit/IOMemoryDescriptor.h>
#include <stdlib.h>

/* Hook for simulated xHCI controller / test harness to observe DMA buffer
 * allocation & free lifecycle (exact timing relative to Stop EP / Set TR Deq). */
extern void HostDmaOnAlloc(void *ptr, size_t len);
extern void HostDmaOnFree(void *ptr, size_t len);

class IOBufferMemoryDescriptor : public IOMemoryDescriptor {
    OSDeclareDefaultStructors(IOBufferMemoryDescriptor) IOByteCount fCapacity;
    bool fTrackedDma;

  public:
    static IOBufferMemoryDescriptor *inTaskWithOptions(task_t inTask, IOOptionBits options,
                                                       vm_size_t capacity,
                                                       vm_offset_t alignment = 1) {
        (void)inTask;
        IOBufferMemoryDescriptor *b = new IOBufferMemoryDescriptor();
        if (!b->initWithPhysicalMask(inTask, options, capacity, 0, alignment)) {
            b->release();
            return NULL;
        }
        return b;
    }

    static IOBufferMemoryDescriptor *inTaskWithPhysicalMask(task_t inTask, IOOptionBits options,
                                                            mach_vm_size_t capacity,
                                                            mach_vm_address_t physicalMask) {
        IOBufferMemoryDescriptor *b = new IOBufferMemoryDescriptor();
        if (!b->initWithPhysicalMask(inTask, options, capacity, physicalMask, 64)) {
            b->release();
            return NULL;
        }
        return b;
    }

    static IOBufferMemoryDescriptor *withCapacity(vm_size_t capacity, IODirection withDirection,
                                                  bool withContiguousMemory = false) {
        (void)withContiguousMemory;
        return inTaskWithOptions(kernel_task, withDirection, capacity, 64);
    }

    static IOBufferMemoryDescriptor *withOptions(IOOptionBits options, vm_size_t capacity,
                                                 vm_offset_t alignment = 1) {
        return inTaskWithOptions(kernel_task, options, capacity, alignment);
    }

    bool initWithPhysicalMask(task_t inTask, IOOptionBits options, mach_vm_size_t capacity,
                              mach_vm_address_t physicalMask, vm_offset_t alignment = 64) {
        (void)inTask;
        (void)physicalMask;
        size_t align = (alignment < 64) ? 64 : (size_t)alignment;
        if (align & (align - 1))
            align = 64;
        size_t allocSz = (capacity == 0) ? 64 : (size_t)capacity;
        void *ptr = NULL;
        if (posix_memalign(&ptr, align, allocSz) != 0 || !ptr)
            return false;
        memset(ptr, 0, allocSz);
        fData = ptr;
        fCapacity = capacity;
        fLength = capacity;
        fDirection = options & 0x3;
        fOwnsData = true;
        fTrackedDma = true;
        HostDmaOnAlloc(ptr, allocSz);
        return true;
    }

    virtual void free() override {
        if (fOwnsData && fData) {
            size_t allocSz = (fCapacity == 0) ? 64 : (size_t)fCapacity;
            if (fTrackedDma) {
                HostDmaOnFree(fData, allocSz);
            }
            ::free(fData);
            fData = NULL;
        }
        IOMemoryDescriptor::free();
    }

    virtual void *getBytesNoCopy() override {
        return fData;
    }
    virtual void *getBytesNoCopy(vm_size_t start, vm_size_t withLength) {
        (void)withLength;
        return fData ? (uint8_t *)fData + start : NULL;
    }
    virtual IOByteCount getCapacity() const {
        return fCapacity;
    }
    virtual void setLength(vm_size_t length) {
        fLength = length;
    }
};

#endif
