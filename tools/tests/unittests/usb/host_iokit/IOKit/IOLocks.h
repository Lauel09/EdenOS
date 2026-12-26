// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
#ifndef _HOST_IOKIT_IOLOCKS_H
#define _HOST_IOKIT_IOLOCKS_H

#include <IOKit/IOTypes.h>
#include <stdint.h>

typedef int wait_result_t;
#define THREAD_UNINT 0
#define THREAD_ABORTSAFE 1
#define THREAD_INTERRUPTIBLE 1
#define THREAD_AWAKENED 0
#define THREAD_TIMED_OUT 1
#define THREAD_INTERRUPTED 2

struct IOLock;
struct IORecursiveLock;

#ifdef __cplusplus
extern "C" {
#endif

IOLock *IOLockAlloc(void);
void IOLockFree(IOLock *lock);
void IOLockLock(IOLock *lock);
void IOLockUnlock(IOLock *lock);
bool IOLockTryLock(IOLock *lock);
int IOLockSleep(IOLock *lock, void *event, uint32_t interType);
int IOLockSleepDeadline(IOLock *lock, void *event, AbsoluteTime deadline, uint32_t interType);
void IOLockWakeup(IOLock *lock, void *event, bool oneThread);

IORecursiveLock *IORecursiveLockAlloc(void);
void IORecursiveLockFree(IORecursiveLock *lock);
void IORecursiveLockLock(IORecursiveLock *lock);
void IORecursiveLockUnlock(IORecursiveLock *lock);

#ifdef __cplusplus
}
#endif

#endif
