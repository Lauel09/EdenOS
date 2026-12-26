// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
#ifndef _HOST_IOKIT_IOWORKLOOP_H
#define _HOST_IOKIT_IOWORKLOOP_H

#include <libkern/c++/OSObject.h>
#include <IOKit/IOTypes.h>
#include <IOKit/IOLocks.h>
#include <vector>

class IOEventSource : public OSObject {
  OSDeclareDefaultStructors(IOEventSource) protected : OSObject *owner;
    IOWorkLoop *workLoop;
    bool enabled;

  public:
    virtual void enable() {
        enabled = true;
    }
    virtual void disable() {
        enabled = false;
    }
    virtual bool isEnabled() const {
        return enabled;
    }
    virtual void setWorkLoop(IOWorkLoop *wl) {
        workLoop = wl;
    }
    virtual IOWorkLoop *getWorkLoop() const {
        return workLoop;
    }
};

class IOTimerEventSource : public IOEventSource {
    OSDeclareDefaultStructors(IOTimerEventSource)
};

class IOWorkLoop : public OSObject {
    OSDeclareDefaultStructors(IOWorkLoop) IORecursiveLock *fGateLock;
    std::vector<IOEventSource *> fSources;

  public:
    static IOWorkLoop *workLoop() {
        IOWorkLoop *wl = new IOWorkLoop();
        wl->fGateLock = IORecursiveLockAlloc();
        return wl;
    }
    virtual void free() override {
        if (fGateLock) {
            IORecursiveLockFree(fGateLock);
            fGateLock = NULL;
        }
        OSObject::free();
    }
    virtual IOReturn addEventSource(IOEventSource *newEvent) {
        if (!newEvent)
            return kIOReturnBadArgument;
        newEvent->setWorkLoop(this);
        fSources.push_back(newEvent);
        return kIOReturnSuccess;
    }
    virtual IOReturn removeEventSource(IOEventSource *toRemove) {
        for (auto it = fSources.begin(); it != fSources.end(); ++it) {
            if (*it == toRemove) {
                fSources.erase(it);
                toRemove->setWorkLoop(NULL);
                break;
            }
        }
        return kIOReturnSuccess;
    }
    void closeGate() {
        if (fGateLock)
            IORecursiveLockLock(fGateLock);
    }
    void openGate() {
        if (fGateLock)
            IORecursiveLockUnlock(fGateLock);
    }
};

#endif
