// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
#ifndef _HOST_LIBKERN_OSOBJECT_H
#define _HOST_LIBKERN_OSOBJECT_H

#include <libkern/c++/OSMetaClass.h>
#include <atomic>
#include <stdlib.h>

class OSObject : public OSMetaClassBase {
    static OSMetaClass gMetaClass;
    mutable std::atomic<int> fRetainCount{1};

  public:
    static const OSMetaClass *const metaClass;

    /* XNU's OSObject::operator new zero-initializes all fields before
     * construction; IOKit drivers rely heavily on zeroed members. */
    static void *operator new(size_t size) {
        return calloc(1, size);
    }
    static void operator delete(void *mem) {
        ::free(mem);
    }

    OSObject() : fRetainCount(1) {}
    virtual ~OSObject() override = default;
    virtual const OSMetaClass *getMetaClass() const override {
        return &gMetaClass;
    }
    virtual bool init() {
        return true;
    }
    virtual void free() {
        delete this;
    }
    virtual void retain() const override {
        fRetainCount.fetch_add(1, std::memory_order_relaxed);
    }
    virtual void release() const override {
        if (fRetainCount.fetch_sub(1, std::memory_order_acq_rel) == 1) {
            const_cast<OSObject *>(this)->free();
        }
    }
    virtual int getRetainCount() const override {
        return fRetainCount.load(std::memory_order_relaxed);
    }
};

#endif
