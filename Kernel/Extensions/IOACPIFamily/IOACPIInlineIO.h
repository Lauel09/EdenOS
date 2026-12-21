/*
 * Copyright (c) 2026 EdenOS Project. All rights reserved.
 *
 * Arch-neutral inline I/O helpers for IOACPIPlatformDevice.
 * Uses x86 port I/O on i386/x86_64 and safe MMIO/no-op fallbacks on arm64.
 */

#ifndef _IOACPIFAMILY_IOACPIINLINEIO_H
#define _IOACPIFAMILY_IOACPIINLINEIO_H

#include <IOKit/IOMemoryDescriptor.h>

#if defined(__i386__) || defined(__x86_64__)
#include <architecture/i386/pio.h>
#endif

static inline void
ioWrite32( UInt16 offset, UInt32 value, IOMemoryMap * map )
{
    if (map) {
        volatile UInt32 *p = (volatile UInt32 *)(map->getVirtualAddress() + offset);
        *p = value;
        return;
    }
#if defined(__i386__) || defined(__x86_64__)
    outl(offset, value);
#else
    (void)offset;
    (void)value;
#endif
}

static inline void
ioWrite16( UInt16 offset, UInt16 value, IOMemoryMap * map )
{
    if (map) {
        volatile UInt16 *p = (volatile UInt16 *)(map->getVirtualAddress() + offset);
        *p = value;
        return;
    }
#if defined(__i386__) || defined(__x86_64__)
    outw(offset, value);
#else
    (void)offset;
    (void)value;
#endif
}

static inline void
ioWrite8( UInt16 offset, UInt8 value, IOMemoryMap * map )
{
    if (map) {
        volatile UInt8 *p = (volatile UInt8 *)(map->getVirtualAddress() + offset);
        *p = value;
        return;
    }
#if defined(__i386__) || defined(__x86_64__)
    outb(offset, value);
#else
    (void)offset;
    (void)value;
#endif
}

static inline UInt32
ioRead32( UInt16 offset, IOMemoryMap * map )
{
    if (map) {
        volatile UInt32 *p = (volatile UInt32 *)(map->getVirtualAddress() + offset);
        return *p;
    }
#if defined(__i386__) || defined(__x86_64__)
    return inl(offset);
#else
    (void)offset;
    return 0xFFFFFFFFU;
#endif
}

static inline UInt16
ioRead16( UInt16 offset, IOMemoryMap * map )
{
    if (map) {
        volatile UInt16 *p = (volatile UInt16 *)(map->getVirtualAddress() + offset);
        return *p;
    }
#if defined(__i386__) || defined(__x86_64__)
    return inw(offset);
#else
    (void)offset;
    return 0xFFFFU;
#endif
}

static inline UInt8
ioRead8( UInt16 offset, IOMemoryMap * map )
{
    if (map) {
        volatile UInt8 *p = (volatile UInt8 *)(map->getVirtualAddress() + offset);
        return *p;
    }
#if defined(__i386__) || defined(__x86_64__)
    return inb(offset);
#else
    (void)offset;
    return 0xFFU;
#endif
}

#endif /* _IOACPIFAMILY_IOACPIINLINEIO_H */
