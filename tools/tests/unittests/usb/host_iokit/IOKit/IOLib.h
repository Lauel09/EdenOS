// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
#ifndef _HOST_IOKIT_IOLIB_H
#define _HOST_IOKIT_IOLIB_H

#include <IOKit/IOTypes.h>
#include <IOKit/IOLocks.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

#ifdef __cplusplus
extern "C" {
#endif

void *IOMalloc(vm_size_t size);
void IOFree(void *address, vm_size_t size);
void *IOMallocAligned(vm_size_t size, vm_size_t alignment);
void IOFreeAligned(void *address, vm_size_t size);
void IOSleep(unsigned milliseconds);
void IODelay(unsigned microseconds);
void IOLog(const char *format, ...) __attribute__((format(printf, 1, 2)));
void kprintf(const char *format, ...) __attribute__((format(printf, 1, 2)));

enum {
    kSecondScale = 1,
    kMillisecondScale = 1000,
    kMicrosecondScale = 1000000,
    kNanosecondScale = 1000000000
};

void clock_get_uptime(AbsoluteTime *result);
void clock_interval_to_deadline(uint32_t interval, uint32_t scale_factor, AbsoluteTime *result);
void clock_interval_to_absolutetime_interval(uint32_t interval, uint32_t scale_factor,
                                             uint64_t *result);
void absolutetime_to_nanoseconds(AbsoluteTime abstime, uint64_t *result);
void nanoseconds_to_absolutetime(uint64_t nanoseconds, AbsoluteTime *result);

#ifndef AbsoluteTime_to_scalar
#define AbsoluteTime_to_scalar(x) (*(uint64_t *)(x))
#endif
#ifndef CMP_ABSOLUTETIME
#define CMP_ABSOLUTETIME(t1, t2) ((*(t1) > *(t2)) ? 1 : ((*(t1) < *(t2)) ? -1 : 0))
#endif
#ifndef ADD_ABSOLUTETIME
#define ADD_ABSOLUTETIME(t1, t2) (*(t1) += *(t2))
#endif
#ifndef SUB_ABSOLUTETIME
#define SUB_ABSOLUTETIME(t1, t2) (*(t1) -= *(t2))
#endif

int32_t OSIncrementAtomic(volatile int32_t *address);
int32_t OSDecrementAtomic(volatile int32_t *address);
int32_t OSAddAtomic(int32_t amount, volatile int32_t *address);

#ifdef __cplusplus
}
#endif

#endif
