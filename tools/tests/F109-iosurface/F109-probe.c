/* SPDX-License-Identifier: MPL-2.0 */
/* F109 IOSurface breadth 16: Mach-port lookup validation and lifetime, plus
   value-copy ownership pins. Host-golden, deterministic, no ids or addresses
   pinned (ids as equality booleans, ports as obj/null). */
#include <IOSurface/IOSurface.h>
#include <CoreFoundation/CoreFoundation.h>
#include <mach/mach.h>
#include <stdio.h>
#include <stdint.h>
#include <stdarg.h>
#include <string.h>

static void emit(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void emit(const char *fmt, ...) { va_list ap; va_start(ap, fmt); vprintf(fmt, ap); va_end(ap); fflush(stdout); }

static IOSurfaceRef valid(void) {
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    long long w = 16, h = 8, bpe = 4;
    CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &w);
    CFDictionarySetValue(d, kIOSurfaceWidth, n); CFRelease(n);
    n = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &h);
    CFDictionarySetValue(d, kIOSurfaceHeight, n); CFRelease(n);
    n = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &bpe);
    CFDictionarySetValue(d, kIOSurfaceBytesPerElement, n); CFRelease(n);
    IOSurfaceRef s = IOSurfaceCreate(d);
    CFRelease(d);
    return s;
}
static const char *res(IOSurfaceRef r) { return r == NULL ? "null" : "obj"; }

static void values(void) {
    IOSurfaceRef s = valid();
    CFMutableArrayRef a = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    CFArrayAppendValue(a, CFSTR("one"));
    IOSurfaceSetValue(s, CFSTR("k"), a);
    CFTypeRef v1 = IOSurfaceCopyValue(s, CFSTR("k"));
    CFTypeRef v2 = IOSurfaceCopyValue(s, CFSTR("k"));
    emit("F109 VAL same12=%d sameA=%d cnt=%ld\n", v1 == v2, v1 == (CFTypeRef)a,
         v1 && CFGetTypeID(v1) == CFArrayGetTypeID() ? (long)CFArrayGetCount((CFArrayRef)v1) : -1L);
    CFArrayAppendValue(a, CFSTR("two"));
    CFTypeRef v3 = IOSurfaceCopyValue(s, CFSTR("k"));
    emit("F109 VAL afterappend=%ld\n", v3 && CFGetTypeID(v3) == CFArrayGetTypeID() ? (long)CFArrayGetCount((CFArrayRef)v3) : -1L);
    if (v1) CFRelease(v1); if (v2) CFRelease(v2); if (v3) CFRelease(v3);
    CFRelease(a);
    /* nested mutable array and a mutable data value: host shares both */
    CFMutableArrayRef inner = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    CFArrayAppendValue(inner, CFSTR("i"));
    CFMutableArrayRef outer = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    CFArrayAppendValue(outer, inner);
    IOSurfaceSetValue(s, CFSTR("n"), outer);
    CFArrayAppendValue(inner, CFSTR("j"));
    CFTypeRef nv = IOSurfaceCopyValue(s, CFSTR("n"));
    CFTypeRef iv = nv && CFGetTypeID(nv) == CFArrayGetTypeID() && CFArrayGetCount((CFArrayRef)nv)
        ? CFArrayGetValueAtIndex((CFArrayRef)nv, 0) : NULL;
    emit("F109 VAL nested=%ld\n", iv && CFGetTypeID(iv) == CFArrayGetTypeID() ? (long)CFArrayGetCount((CFArrayRef)iv) : -1L);
    if (nv) CFRelease(nv);
    CFRelease(outer); CFRelease(inner);
    UInt8 bytes[2] = {1, 2};
    CFMutableDataRef md = CFDataCreateMutable(kCFAllocatorDefault, 0);
    CFDataAppendBytes(md, bytes, 2);
    IOSurfaceSetValue(s, CFSTR("d"), md);
    CFDataAppendBytes(md, bytes, 2);
    CFTypeRef dv = IOSurfaceCopyValue(s, CFSTR("d"));
    emit("F109 VAL data=%ld\n", dv && CFGetTypeID(dv) == CFDataGetTypeID() ? (long)CFDataGetLength((CFDataRef)dv) : -1L);
    if (dv) CFRelease(dv);
    CFRelease(md);
    CFTypeRef v1b = IOSurfaceCopyValue(s, CFSTR("k"));
    CFDictionaryRef all = IOSurfaceCopyAllValues(s);
    emit("F109 VAL allsame=%d\n", v1b && all && CFDictionaryGetValue(all, CFSTR("k")) == v1b);
    if (v1b) CFRelease(v1b);
    IOSurfaceRemoveValue(s, CFSTR("k"));
    emit("F109 VAL allsnapshot=%d topafter=%d\n", all && CFDictionaryGetValue(all, CFSTR("k")) != NULL,
         IOSurfaceCopyValue(s, CFSTR("k")) != NULL);
    if (all) CFRelease(all);
    IOSurfaceSetValue(s, CFSTR("nu"), kCFNull);
    CFTypeRef ncv = IOSurfaceCopyValue(s, CFSTR("nu"));
    emit("F109 VAL nullident=%d\n", ncv == kCFNull);
    if (ncv) CFRelease(ncv);
    CFMutableStringRef ms = CFStringCreateMutable(kCFAllocatorDefault, 0);
    CFStringAppend(ms, CFSTR("ab"));
    IOSurfaceSetValue(s, CFSTR("ms"), ms);
    CFStringAppend(ms, CFSTR("cd"));
    CFTypeRef msc = IOSurfaceCopyValue(s, CFSTR("ms"));
    emit("F109 VAL mutstr len=%ld\n", msc && CFGetTypeID(msc) == CFStringGetTypeID() ? (long)CFStringGetLength((CFStringRef)msc) : -1L);
    if (msc) CFRelease(msc);
    CFRelease(ms);
    CFRelease(s);
}

static void ports(void) {
    IOSurfaceRef s = valid();
    mach_port_t hp = mach_host_self();
    mach_port_t tp = mach_thread_self();
    mach_port_t bp = MACH_PORT_NULL;
    task_get_bootstrap_port(mach_task_self(), &bp);
    mach_port_t ps = MACH_PORT_NULL;
    mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_PORT_SET, &ps);
    mach_port_t rp = MACH_PORT_NULL;
    mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &rp);
    emit("F109 PORT null=%s task=%s host=%s thread=%s boot=%s set=%s recv=%s\n",
         res(IOSurfaceLookupFromMachPort(MACH_PORT_NULL)),
         res(IOSurfaceLookupFromMachPort(mach_task_self())),
         res(IOSurfaceLookupFromMachPort(hp)),
         res(IOSurfaceLookupFromMachPort(tp)),
         res(IOSurfaceLookupFromMachPort(bp)),
         res(IOSurfaceLookupFromMachPort(ps)),
         res(IOSurfaceLookupFromMachPort(rp)));
    mach_port_insert_right(mach_task_self(), rp, rp, MACH_MSG_TYPE_MAKE_SEND);
    emit("F109 PORT send=%s\n", res(IOSurfaceLookupFromMachPort(rp)));
    mach_port_t tmp = rp, once = MACH_PORT_NULL;
    kern_return_t kr = mach_port_extract_right(mach_task_self(), rp, MACH_MSG_TYPE_MAKE_SEND_ONCE, &tmp, &once);
    emit("F109 PORT once kr=%d look=%s\n", kr == KERN_SUCCESS, res(IOSurfaceLookupFromMachPort(once)));
    if (once) mach_port_deallocate(mach_task_self(), once);
    mach_port_t dead = rp;
    mach_port_destroy(mach_task_self(), rp);
    emit("F109 PORT dead=%s\n", res(IOSurfaceLookupFromMachPort(dead)));
    if (ps) mach_port_mod_refs(mach_task_self(), ps, MACH_PORT_RIGHT_PORT_SET, -1);
    mach_port_deallocate(mach_task_self(), bp);
    mach_port_deallocate(mach_task_self(), hp);
    mach_port_deallocate(mach_task_self(), tp);
    CFRelease(s);
}

static void lifetime(void) {
    IOSurfaceRef s = valid();
    IOSurfaceID id = IOSurfaceGetID(s);
    mach_port_t p1 = IOSurfaceCreateMachPort(s);
    mach_port_t p2 = IOSurfaceCreateMachPort(s);
    mach_port_type_t ty = 0;
    mach_port_type(mach_task_self(), p1, &ty);
    emit("F109 LIFE mktype sendonly=%d\n", ty == MACH_PORT_TYPE_SEND);
    IOSurfaceRef l1 = p1 ? IOSurfaceLookupFromMachPort(p1) : NULL;
    IOSurfaceRef l2 = p2 ? IOSurfaceLookupFromMachPort(p2) : NULL;
    emit("F109 LIFE two p1=%s p2=%s distinct=%d sameid=%d w=%d\n", res(l1), res(l2),
         p1 != p2, l1 && l2 && IOSurfaceGetID(l1) == IOSurfaceGetID(l2),
         l1 && IOSurfaceGetWidth(l1) == 16);
    if (l1) CFRelease(l1);
    if (l2) CFRelease(l2);
    CFRelease(s);
    IOSurfaceRef k1 = p1 ? IOSurfaceLookupFromMachPort(p1) : NULL;
    emit("F109 LIFE keepalive=%s sameid=%d\n", res(k1), k1 && IOSurfaceGetID(k1) == id);
    if (k1) CFRelease(k1);
    mach_port_t dead1 = p1;
    if (p1) mach_port_deallocate(mach_task_self(), p1);
    IOSurfaceRef k2 = p2 ? IOSurfaceLookupFromMachPort(p2) : NULL;
    emit("F109 LIFE after1=%s\n", res(k2));
    if (k2) CFRelease(k2);
    if (p2) mach_port_deallocate(mach_task_self(), p2);
    emit("F109 LIFE after2=%s\n", res(IOSurfaceLookupFromMachPort(dead1)));
}

int main(void) {
    values();
    ports();
    lifetime();
    return 0;
}
