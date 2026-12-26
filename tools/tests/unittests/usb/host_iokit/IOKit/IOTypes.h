// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
#ifndef _HOST_IOKIT_IOTYPES_H
#define _HOST_IOKIT_IOTYPES_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <IOKit/IOReturn.h>
#include <kern/thread_call.h>

typedef uint8_t UInt8;
typedef uint16_t UInt16;
typedef uint32_t UInt32;
typedef uint64_t UInt64;
typedef int8_t SInt8;
typedef int16_t SInt16;
typedef int32_t SInt32;
typedef int64_t SInt64;
typedef uint8_t Boolean;

typedef uint32_t IOOptionBits;
typedef unsigned long IOPMPowerFlags;
typedef uint64_t IOByteCount;
typedef uint64_t IOByteCount64;
typedef uint32_t IOByteCount32;
typedef uint64_t IOPhysicalAddress;
typedef uint64_t IOPhysicalAddress64;
typedef uint32_t IOPhysicalAddress32;
typedef uintptr_t IOVirtualAddress;
typedef uint64_t IOPhysicalLength;
typedef uint64_t mach_vm_address_t;
typedef uint64_t mach_vm_size_t;
typedef size_t vm_size_t;
typedef uintptr_t vm_offset_t;
typedef uintptr_t vm_address_t;
typedef uint64_t AbsoluteTime;
typedef uint64_t UnsignedWide;
typedef void *task_t;
extern task_t kernel_task;

typedef uint32_t IODirection;
enum {
    kIODirectionNone = 0x0,
    kIODirectionIn = 0x1,
    kIODirectionOut = 0x2,
    kIODirectionInOut = 0x3,
    kIODirectionPrepareToPhys32 = 0x10000000
};

enum {
    kIOMemoryPhysicallyContiguous = 0x00000010,
    kIOMemoryMapperNone = 0x00000020,
    kIOMapAnywhere = 0x00000001,
    kIOMapInhibitCache = 0x00000400
};

#ifndef APPLE_KEXT_OVERRIDE
#define APPLE_KEXT_OVERRIDE override
#endif
#ifndef APPLE_KEXT_COMPATIBILITY_VIRTUAL
#define APPLE_KEXT_COMPATIBILITY_VIRTUAL virtual
#endif
#ifndef DEPRECATED_ATTRIBUTE
#define DEPRECATED_ATTRIBUTE
#endif
#ifndef __unused
#define __unused __attribute__((unused))
#endif

#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif

#endif
