/* SPDX-License-Identifier: MPL-2.0 */
/* F17 offscreen IOSurface probe: create/lock/unlock/base/Mach-port round-trip.
   Same source host + guest. Prints IOSURF key=value lines (IDs/ports are
   run-specific: only presence/equality is compared). Host facts this pins
   (measured 2026-12-12, macOS host): bytesPerRow = align128(width*bpe);
   allocSize default = roundup(bpr*height,16384); seed starts 0, each
   write-lock returns seed+1, readonly lock leaves seed; NULL lock =
   0xE00002C2. Public SDK API only. */
#include <IOSurface/IOSurface.h>
#include <CoreFoundation/CoreFoundation.h>
#include <string.h>
#include <stdio.h>
#include <stdint.h>

static void num(CFMutableDictionaryRef d, CFStringRef k, long long v)
{ CFNumberRef n = CFNumberCreate(NULL, kCFNumberLongLongType, &v); CFDictionarySetValue(d, k, n); CFRelease(n); }

int main(void)
{
    printf("IOSURF-BEGIN\n"); fflush(stdout);
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    num(d, kIOSurfaceWidth, 64); num(d, kIOSurfaceHeight, 48);
    num(d, kIOSurfaceBytesPerElement, 4); num(d, kIOSurfacePixelFormat, 0x42475241LL);
    IOSurfaceRef s = IOSurfaceCreate(d);
    printf("IOSURF create=%d idne0=%d typeidne0=%d\n", s?1:0, s&&IOSurfaceGetID(s)!=0, IOSurfaceGetTypeID()!=0);
    if (!s) { printf("IOSURF-END\n"); return 1; }
    printf("IOSURF W=%zu H=%zu BPE=%zu BPR=%zu ALLOC=%zu FMT=%08x PLANES=%zu SEED0=%u\n",
        IOSurfaceGetWidth(s), IOSurfaceGetHeight(s), IOSurfaceGetBytesPerElement(s),
        IOSurfaceGetBytesPerRow(s), IOSurfaceGetAllocSize(s), (unsigned)IOSurfaceGetPixelFormat(s),
        IOSurfaceGetPlaneCount(s), IOSurfaceGetSeed(s));
    printf("IOSURF plane0 W=%zu H=%zu BPR=%zu BPE=%zu baseSame=%d\n",
        IOSurfaceGetWidthOfPlane(s,0), IOSurfaceGetHeightOfPlane(s,0),
        IOSurfaceGetBytesPerRowOfPlane(s,0), IOSurfaceGetBytesPerElementOfPlane(s,0),
        IOSurfaceGetBaseAddressOfPlane(s,0)==IOSurfaceGetBaseAddress(s));
    uint32_t seed = 999;
    printf("IOSURF lockW r=%d seed=%u basene0=%d\n", (int)IOSurfaceLock(s, 0, &seed), seed, IOSurfaceGetBaseAddress(s)!=NULL);
    unsigned char *base = IOSurfaceGetBaseAddress(s);
    size_t bpr = IOSurfaceGetBytesPerRow(s);
    if (base) *(uint32_t *)(base + 5*bpr + 10*4) = 0x11223344u;
    seed = 999; printf("IOSURF unlockW r=%d seed=%u getseed=%u\n", (int)IOSurfaceUnlock(s, 0, &seed), seed, IOSurfaceGetSeed(s));
    seed = 999; printf("IOSURF lockR r=%d seed=%u\n", (int)IOSurfaceLock(s, kIOSurfaceLockReadOnly, &seed), seed);
    seed = 999; printf("IOSURF unlockR r=%d seed=%u\n", (int)IOSurfaceUnlock(s, kIOSurfaceLockReadOnly, &seed), seed);
    seed = 999; IOSurfaceLock(s, 0, &seed); uint32_t sl2 = seed; IOSurfaceUnlock(s, 0, &seed);
    printf("IOSURF lockW2 seed=%u unlockW2 seed=%u\n", sl2, seed);
    mach_port_t port = IOSurfaceCreateMachPort(s);
    printf("IOSURF portne0=%d\n", port != MACH_PORT_NULL);
    IOSurfaceRef s2 = port ? IOSurfaceLookupFromMachPort(port) : NULL;
    printf("IOSURF machport lookup=%d sameid=%d\n", s2?1:0, s2&&IOSurfaceGetID(s2)==IOSurfaceGetID(s));
    if (s2) {
        uint32_t sd = 0; IOSurfaceLock(s2, kIOSurfaceLockReadOnly, &sd);
        unsigned char *b2 = IOSurfaceGetBaseAddress(s2);
        unsigned v = (b2 && IOSurfaceGetBytesPerRow(s2)==bpr) ? *(uint32_t *)(b2 + 5*bpr + 40) : 0;
        printf("IOSURF machport pixel=%08x lockseed=%u\n", v, sd);
        IOSurfaceUnlock(s2, kIOSurfaceLockReadOnly, NULL);
        CFRelease(s2);
    }
    IOSurfaceRef s3 = IOSurfaceLookup(IOSurfaceGetID(s));
    printf("IOSURF lookupByID=%d sameid=%d\n", s3?1:0, s3&&IOSurfaceGetID(s3)==IOSurfaceGetID(s));
    if (s3) CFRelease(s3);
    printf("IOSURF lockNull r=%08x unlockNull r=%08x lookupBadNull=%d lookupID0Null=%d createPortNull0=%d nullW=%zu\n",
        (unsigned)IOSurfaceLock(NULL, 0, NULL), (unsigned)IOSurfaceUnlock(NULL, 0, NULL),
        IOSurfaceLookupFromMachPort(999999)==NULL, IOSurfaceLookup(0)==NULL,
        IOSurfaceCreateMachPort(NULL)==0, IOSurfaceGetWidth(NULL));
    /* odd width pins bytesPerRow alignment */
    CFRelease(d);
    d = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    num(d, kIOSurfaceWidth, 65); num(d, kIOSurfaceHeight, 10); num(d, kIOSurfaceBytesPerElement, 4);
    IOSurfaceRef o = IOSurfaceCreate(d);
    printf("IOSURF odd65 create=%d BPR=%zu ALLOC=%zu\n", o?1:0, o?IOSurfaceGetBytesPerRow(o):0UL, o?IOSurfaceGetAllocSize(o):0UL);
    if (o) CFRelease(o);
    CFRelease(d); CFRelease(s);
    printf("IOSURF-END\n"); fflush(stdout);
    return 0;
}
