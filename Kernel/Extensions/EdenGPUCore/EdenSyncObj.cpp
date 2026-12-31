/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * EdenSyncObj.cpp - Timeline fence primitive with error-signaling wakeup.
 */
#include "EdenSyncObj.h"

#include <kern/clock.h>

#define super OSObject
OSDefineMetaClassAndStructors(EdenSyncObj, OSObject);

EdenSyncObj *
EdenSyncObj::withInitialValue(uint64_t initialValue)
{
    EdenSyncObj *obj = new EdenSyncObj;
    if (!obj)
        return NULL;
    if (!obj->initWithValue(initialValue)) {
        obj->release();
        return NULL;
    }
    return obj;
}

bool
EdenSyncObj::initWithValue(uint64_t initialValue)
{
    if (!super::init())
        return false;

    fLock = IOLockAlloc();
    if (!fLock)
        return false;

    fCompletedValue = initialValue;
    fErrorStatus    = kIOReturnSuccess;
    return true;
}

void
EdenSyncObj::free()
{
    if (fLock) {
        IOLockFree(fLock);
        fLock = NULL;
    }
    super::free();
}

void
EdenSyncObj::signal(uint64_t value)
{
    if (!fLock)
        return;
    IOLockLock(fLock);
    if (value > fCompletedValue) {
        fCompletedValue = value;
        IOLockWakeup(fLock, (void *)&fCompletedValue, false);
    }
    IOLockUnlock(fLock);
}

void
EdenSyncObj::signalError(IOReturn error)
{
    if (!fLock)
        return;
    if (error == kIOReturnSuccess)
        error = kIOReturnAborted;
    IOLockLock(fLock);
    if (fErrorStatus == kIOReturnSuccess)
        fErrorStatus = error;
    IOLockWakeup(fLock, (void *)&fCompletedValue, false);
    IOLockUnlock(fLock);
}

IOReturn
EdenSyncObj::wait(uint64_t targetValue, uint32_t timeoutMs)
{
    if (!fLock)
        return kIOReturnNotReady;

    uint64_t deadline = 0;
    if (timeoutMs > 0)
        clock_interval_to_deadline(timeoutMs, kMillisecondScale, &deadline);

    IOLockLock(fLock);
    while (fCompletedValue < targetValue && fErrorStatus == kIOReturnSuccess) {
        if (timeoutMs == 0 || mach_absolute_time() >= deadline)
            break;
        if (IOLockSleepDeadline(fLock, (void *)&fCompletedValue,
                                deadline, THREAD_UNINT) == THREAD_TIMED_OUT)
            break;
    }
    IOReturn err = fErrorStatus;
    bool reached = (fCompletedValue >= targetValue);
    IOLockUnlock(fLock);

    if (err != kIOReturnSuccess)
        return err;
    return reached ? kIOReturnSuccess : kIOReturnTimeout;
}

uint64_t
EdenSyncObj::completedValue() const
{
    if (!fLock)
        return 0;
    IOLockLock(fLock);
    uint64_t v = fCompletedValue;
    IOLockUnlock(fLock);
    return v;
}

IOReturn
EdenSyncObj::errorStatus() const
{
    if (!fLock)
        return kIOReturnNotReady;
    IOLockLock(fLock);
    IOReturn e = fErrorStatus;
    IOLockUnlock(fLock);
    return e;
}

bool
EdenSyncObj::isSignaled(uint64_t value) const
{
    if (!fLock)
        return false;
    IOLockLock(fLock);
    bool s = (fCompletedValue >= value) || (fErrorStatus != kIOReturnSuccess);
    IOLockUnlock(fLock);
    return s;
}
