/* SPDX-License-Identifier: MPL-2.0 */
/* F106 IOSurface breadth 15: ObjC/CF object face part 2 (formattedDescription
   flags, initializer type edges, attachment types through both faces, full
   plane getter matrix, wiring assertion lifecycle). */
#import <IOSurface/IOSurface.h>
#import <CoreFoundation/CoreFoundation.h>
#import <Foundation/NSObject.h>
#import <Foundation/NSException.h>
#import <Foundation/NSString.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSValue.h>
#import <Foundation/NSData.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSKeyedArchiver.h>
#import <objc/runtime.h>
#import <objc/message.h>
#include <mach/mach.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>

extern uint32_t IOSurfaceGetWiringAssertionCount(IOSurfaceRef);

static void emit(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void emit(const char *fmt, ...) { va_list ap; va_start(ap, fmt); vprintf(fmt, ap); va_end(ap); fflush(stdout); }
static id msg0(id o, const char *s) { return ((id (*)(id, SEL))objc_msgSend)(o, sel_registerName(s)); }
static id msgA(id o, const char *s, id a) { return ((id (*)(id, SEL, id))objc_msgSend)(o, sel_registerName(s), a); }
static CFMutableDictionaryRef nd(void) { return CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks); }
static void di(CFMutableDictionaryRef d, CFStringRef k, long long v) { CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &v); if (n) { CFDictionarySetValue(d, k, n); CFRelease(n); } }

static const char *exname(id e) {
    static char b[128];
    id n = e ? msg0(e, "name") : nil;
    id d = n ? msg0(n, "description") : nil;
    const char *s = d ? ((const char *(*)(id, SEL))objc_msgSend)(d, sel_registerName("UTF8String")) : "?";
    snprintf(b, sizeof(b), "%s", s ? s : "?");
    return b;
}

/* Normalize a description: hex runs become 0xA and the process-name value of
   the name line becomes NAME, so no address, id or process name is pinned. */
static void norm(CFStringRef desc, char *out, size_t cap) {
    char buf[2048] = "";
    if (desc) CFStringGetCString(desc, buf, sizeof(buf), kCFStringEncodingUTF8);
    size_t j = 0;
    for (size_t i = 0; buf[i] && j + 10 < cap;) {
        if (buf[i] == '0' && buf[i + 1] == 'x') {
            out[j++] = '0'; out[j++] = 'x'; out[j++] = 'A';
            i += 2;
            while (buf[i] && strchr("0123456789abcdefABCDEF", buf[i])) i++;
        } else if (!strncmp(buf + i, "name =  ", 8)) {
            i += 8; while (buf[i] && buf[i] != '\n') i++;
            memcpy(out + j, "NAME", 4); j += 4;
        } else if (buf[i] == '\n') { out[j++] = '|'; i++; }
        else out[j++] = buf[i++];
    }
    out[j] = 0;
}

static Class surfCls;
static id surf16(void) {
    CFMutableDictionaryRef d = nd();
    di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 4); di(d, kIOSurfacePixelFormat, 'BGRA');
    id o = msgA(msgA((id)surfCls, "alloc", nil), "initWithProperties:", (id)d);
    CFRelease(d); return o;
}
static id surfPlain(void) {
    CFMutableDictionaryRef d = nd();
    di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 4);
    id o = msgA(msgA((id)surfCls, "alloc", nil), "initWithProperties:", (id)d);
    CFRelease(d); return o;
}

static void groupDesc(void) {
    id o = surf16();
    if (!o) { emit("F106 A none\n"); return; }
    unsigned long long flags[] = {0, 1, 2, 3, 4, 8, 0x10, 0x40, 0xff};
    char b[2048], d0[2048] = "";
    for (unsigned i = 0; i < sizeof flags / sizeof flags[0]; i++) {
        id s = ((id (*)(id, SEL, unsigned long long))objc_msgSend)(o, sel_registerName("formattedDescription:"), flags[i]);
        norm((CFStringRef)s, b, sizeof(b));
        if (flags[i] == 0) snprintf(d0, sizeof(d0), "%s", b);
        emit("F106 A f%llu=%s\n", flags[i], b);
    }
    id desc = msg0(o, "description");
    norm((CFStringRef)desc, b, sizeof(b));
    emit("F106 A desceq=%d\n", strcmp(b, d0) == 0);
    [o release];
}

static void initCase(const char *tag, id obj) {
    @try {
        id o = msgA(msgA((id)surfCls, "alloc", nil), "initWithProperties:", obj);
        emit("F106 B %s=%s\n", tag, o ? "obj" : "nil");
        if (o) [o release];
    } @catch (id e) { emit("F106 B %s=EXC:%s\n", tag, exname(e)); }
}

static void groupInit(void) {
    initCase("nil", nil);
    CFMutableDictionaryRef d = nd();
    initCase("empty", (id)d);
    CFRelease(d);
    initCase("str", @"s");
    initCase("arr", @[@"a"]);
    initCase("num", @42);
    initCase("data", [NSData data]);
    initCase("null", [NSNull null]);
    initCase("date", [NSDate dateWithTimeIntervalSince1970:1]);
    const char *ids[] = {"id0", "idmax"};
    unsigned idv[] = {0u, 0xFFFFFFFFu};
    for (int i = 0; i < 2; i++) {
        @try {
            id o = ((id (*)(id, SEL, unsigned))objc_msgSend)(msgA((id)surfCls, "alloc", nil), sel_registerName("initWithSurfaceID:"), idv[i]);
            emit("F106 B %s=%s\n", ids[i], o ? "obj" : "nil"); if (o) [o release];
        } @catch (id e) { emit("F106 B %s=EXC:%s\n", ids[i], exname(e)); }
    }
    mach_port_t dead = MACH_PORT_NULL;
    mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &dead);
    mach_port_mod_refs(mach_task_self(), dead, MACH_PORT_RIGHT_RECEIVE, -1);
    struct { const char *tag; mach_port_t p; } ports[] = {{"nullport", MACH_PORT_NULL}, {"deadport", dead}, {"bogusport", (mach_port_t)0x1234}};
    for (int i = 0; i < 3; i++) {
        @try {
            id o = ((id (*)(id, SEL, unsigned))objc_msgSend)(msgA((id)surfCls, "alloc", nil), sel_registerName("initWithMachPort:"), ports[i].p);
            emit("F106 B %s=%s\n", ports[i].tag, o ? "obj" : "nil"); if (o) [o release];
        } @catch (id e) { emit("F106 B %s=EXC:%s\n", ports[i].tag, exname(e)); }
    }
}

static void groupFace(void) {
    id o = surf16(), o2 = surf16();
    if (!o || !o2) { emit("F106 C none\n"); if (o) [o release]; if (o2) [o2 release]; return; }
    emit("F106 C class-self=%d member=%d kind-ns=%d kind-io=%d cftype=%d\n",
         object_getClass(o) == surfCls, [o isMemberOfClass:surfCls],
         [o isKindOfClass:objc_getClass("NSObject")], [o isKindOfClass:surfCls],
         CFGetTypeID((CFTypeRef)o) == IOSurfaceGetTypeID());
    emit("F106 C hashz=%d hashstable=%d eqself=%d eqother=%d hasheqother=%d\n",
         [o hash] != 0, [o hash] == [o hash], [o isEqual:o], [o isEqual:o2], [o hash] == [o2 hash]);
    const char *sels[] = {"encodeWithCoder:", "initWithCoder:", "hash", "isEqual:", "description",
        "setAttachment:forKey:", "allAttachments", "removeAllAttachments", "newWiringAssertion",
        "formattedDescription:", "lockWithOptions:seed:", "setPurgeable:oldState:"};
    for (unsigned i = 0; i < sizeof sels / sizeof sels[0]; i++)
        emit("F106 C resp %s=%d\n", sels[i], [o respondsToSelector:sel_registerName(sels[i])]);
    @try { id c = [o copy]; emit("F106 C copy=%s\n", c ? "obj" : "nil"); if (c) [c release]; }
    @catch (id e) { emit("F106 C copy=EXC:%s\n", exname(e)); }
    @try { id c = [o mutableCopy]; emit("F106 C mcopy=%s\n", c ? "obj" : "nil"); if (c) [c release]; }
    @catch (id e) { emit("F106 C mcopy=EXC:%s\n", exname(e)); }
    @try { NSData *d = [NSKeyedArchiver archivedDataWithRootObject:o]; emit("F106 C arch=%ld\n", d ? (long)[d length] : -1L); }
    @catch (id e) { emit("F106 C arch=EXC:%s\n", exname(e)); }
    [o release]; [o2 release];
}

static void dumpKeys(const char *tag, CFDictionaryRef all) {
    CFIndex cnt = all ? CFDictionaryGetCount(all) : 0;
    emit("F106 D %s cnt=%ld\n", tag, (long)cnt);
    if (!cnt) return;
    const void **keys = malloc(sizeof(void *) * cnt);
    char names[16][128];
    CFIndex n = 0;
    if (keys) {
        CFDictionaryGetKeysAndValues(all, keys, NULL);
        for (CFIndex i = 0; i < cnt && n < 16; i++) {
            if (keys[i] && CFGetTypeID((CFTypeRef)keys[i]) == CFStringGetTypeID())
                CFStringGetCString((CFStringRef)keys[i], names[n++], sizeof(names[0]), kCFStringEncodingUTF8);
            else snprintf(names[n++], sizeof(names[0]), "<nonstring>");
        }
        free(keys);
    }
    for (CFIndex i = 1; i < n; i++)
        for (CFIndex j = i; j > 0 && strcmp(names[j - 1], names[j]) > 0; j--) {
            char t[128]; memcpy(t, names[j - 1], sizeof(t)); memcpy(names[j - 1], names[j], sizeof(t)); memcpy(names[j], t, sizeof(t));
        }
    for (CFIndex i = 0; i < n; i++) emit("F106 D %s k%ld=%s\n", tag, (long)i, names[i]);
}

static void groupAttach(void) {
    id o = surf16();
    if (!o) { emit("F106 D none\n"); return; }
    CFDictionaryRef all = (CFDictionaryRef)msg0(o, "allAttachments");
    dumpKeys("def", all);
    if (all) {
        CFTypeRef nm = CFDictionaryGetValue(all, kIOSurfaceName);
        CFTypeRef cp = CFDictionaryGetValue(all, CFSTR("CreationProperties"));
        CFTypeRef hd = CFDictionaryGetValue(all, CFSTR("HorizontalDisparityAdjustment"));
        emit("F106 D def name-isstr=%d cp-isdict=%d\n",
             nm && CFGetTypeID(nm) == CFStringGetTypeID(), cp && CFGetTypeID(cp) == CFDictionaryGetTypeID());
        if (hd && CFGetTypeID(hd) == CFNumberGetTypeID()) { long long v = -1; CFNumberGetValue((CFNumberRef)hd, kCFNumberLongLongType, &v); emit("F106 D def hdaval=%lld\n", v); }
    }

    id vals[8] = {@"hello", @42, @[@"a", @"b"], @{@"k": @"v"}, [NSData dataWithBytes:"\x01\x02" length:2],
        (id)CFDateCreate(kCFAllocatorDefault, 1000 - 978307200), [NSNumber numberWithBool:YES], (id)kCFNull};
    const char *keys[8] = {"sk", "nk", "ak", "dk", "datak", "datek", "boolk", "nullk"};
    for (unsigned i = 0; i < 8; i++)
        ((void (*)(id, SEL, id, id))objc_msgSend)(o, sel_registerName("setAttachment:forKey:"), vals[i], [NSString stringWithUTF8String:keys[i]]);
    for (unsigned i = 0; i < 8; i++) {
        CFStringRef key = CFStringCreateWithCString(kCFAllocatorDefault, keys[i], kCFStringEncodingUTF8);
        CFTypeRef v = IOSurfaceCopyValue((IOSurfaceRef)o, key);
        CFTypeID t = v ? CFGetTypeID(v) : 0;
        emit("F106 D get %s str=%d num=%d bool=%d arr=%d dict=%d data=%d date=%d null=%d\n", keys[i],
             t == CFStringGetTypeID(), t == CFNumberGetTypeID(), t == CFBooleanGetTypeID(), t == CFArrayGetTypeID(),
             t == CFDictionaryGetTypeID(), t == CFDataGetTypeID(), t == CFDateGetTypeID(), t == CFNullGetTypeID());
        if (t == CFStringGetTypeID()) { char s[64] = ""; CFStringGetCString((CFStringRef)v, s, sizeof(s), kCFStringEncodingUTF8); emit("F106 D get %s strval=%s\n", keys[i], s); }
        if (t == CFNumberGetTypeID()) { long long x = 0; CFNumberGetValue((CFNumberRef)v, kCFNumberLongLongType, &x); emit("F106 D get %s numval=%lld\n", keys[i], x); }
        if (t == CFArrayGetTypeID()) { char a[64] = "", c[64] = ""; CFArrayGetCount((CFArrayRef)v) > 0 ? CFStringGetCString(CFArrayGetValueAtIndex((CFArrayRef)v, 0), a, sizeof(a), kCFStringEncodingUTF8) : 0;
            CFArrayGetCount((CFArrayRef)v) > 1 ? CFStringGetCString(CFArrayGetValueAtIndex((CFArrayRef)v, 1), c, sizeof(c), kCFStringEncodingUTF8) : 0;
            emit("F106 D get %s arrcnt=%ld e0=%s e1=%s\n", keys[i], (long)CFArrayGetCount((CFArrayRef)v), a, c); }
        if (t == CFDictionaryGetTypeID()) emit("F106 D get %s dictcnt=%ld\n", keys[i], (long)CFDictionaryGetCount((CFDictionaryRef)v));
        if (t == CFDataGetTypeID()) { const uint8_t *p = CFDataGetBytePtr((CFDataRef)v); CFIndex n = CFDataGetLength((CFDataRef)v);
            emit("F106 D get %s datalen=%ld bytes=%02x%02x\n", keys[i], (long)n, n > 0 ? p[0] : 0, n > 1 ? p[1] : 0); }
        if (t == CFDateGetTypeID()) emit("F106 D get %s date=%lld\n", keys[i], (long long)CFDateGetAbsoluteTime((CFDateRef)v));
        if (t == CFBooleanGetTypeID()) emit("F106 D get %s boolval=%d\n", keys[i], CFBooleanGetValue((CFBooleanRef)v));
        if (v) CFRelease(v);
        CFRelease(key);
    }
    ((void (*)(id, SEL, id, id))objc_msgSend)(o, sel_registerName("setAttachment:forKey:"), @"typed", (id)kIOSurfaceName);
    CFDictionaryRef all2 = (CFDictionaryRef)msg0(o, "allAttachments");
    CFTypeRef nm2 = IOSurfaceCopyValue((IOSurfaceRef)o, kIOSurfaceName);
    char nb[64] = ""; if (nm2 && CFGetTypeID(nm2) == CFStringGetTypeID()) CFStringGetCString((CFStringRef)nm2, nb, sizeof(nb), kCFStringEncodingUTF8);
    emit("F106 D typed cnt=%ld name=%s width=%zu\n", all2 ? (long)CFDictionaryGetCount(all2) : -1L, nb, IOSurfaceGetWidth((IOSurfaceRef)o));
    if (nm2) CFRelease(nm2);
    CFMutableDictionaryRef sd = nd(); CFDictionarySetValue(sd, @"sa", @"v1"); CFDictionarySetValue(sd, kIOSurfaceWidth, @"strwide");
    msgA(o, "setAllAttachments:", (id)sd); CFRelease(sd);
    CFDictionaryRef all3 = (CFDictionaryRef)msg0(o, "allAttachments");
    CFTypeRef sa = IOSurfaceCopyValue((IOSurfaceRef)o, CFSTR("sa"));
    emit("F106 D setall cnt=%ld sa=%d width=%zu\n", all3 ? (long)CFDictionaryGetCount(all3) : -1L, sa && CFGetTypeID(sa) == CFStringGetTypeID(), IOSurfaceGetWidth((IOSurfaceRef)o));
    if (sa) CFRelease(sa);
    IOSurfaceSetValue((IOSurfaceRef)o, CFSTR("xf"), (CFTypeRef)@7);
    CFTypeRef x2 = ((id (*)(id, SEL, id))objc_msgSend)(o, sel_registerName("attachmentForKey:"), @"xf");
    long long xv = -1; if (x2 && CFGetTypeID(x2) == CFNumberGetTypeID()) CFNumberGetValue((CFNumberRef)x2, kCFNumberLongLongType, &xv);
    ((void (*)(id, SEL, id, id))objc_msgSend)(o, sel_registerName("setAttachment:forKey:"), @"ystr", @"yc");
    CFTypeRef y2 = IOSurfaceCopyValue((IOSurfaceRef)o, CFSTR("yc"));
    char yb[64] = ""; if (y2 && CFGetTypeID(y2) == CFStringGetTypeID()) CFStringGetCString((CFStringRef)y2, yb, sizeof(yb), kCFStringEncodingUTF8);
    emit("F106 D cross c2o=%lld o2c=%s\n", xv, yb);
    if (y2) CFRelease(y2);
    @try { ((void (*)(id, SEL, id))objc_msgSend)(o, sel_registerName("removeAttachmentForKey:"), nil); emit("F106 D rmnil=ok\n"); }
    @catch (id e) { emit("F106 D rmnil=EXC:%s\n", exname(e)); }
    [o release];
}

static void groupPlanes(void) {
    CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 64); di(d, kIOSurfaceHeight, 32); di(d, kIOSurfaceBytesPerElement, 1);
    CFMutableArrayRef pa = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    for (int i = 0; i < 2; i++) {
        CFMutableDictionaryRef p = nd();
        di(p, kIOSurfacePlaneWidth, i ? 32 : 64); di(p, kIOSurfacePlaneHeight, i ? 16 : 32);
        di(p, kIOSurfacePlaneBytesPerElement, i ? 2 : 1);
        CFArrayAppendValue(pa, p); CFRelease(p);
    }
    CFDictionarySetValue(d, kIOSurfacePlaneInfo, pa); CFRelease(pa);
    id o = msgA(msgA((id)surfCls, "alloc", nil), "initWithProperties:", (id)d); CFRelease(d);
    if (!o) { emit("F106 E none\n"); return; }
    for (unsigned long i = 0; i < 3; i++) {
        @try {
            void *b = ((void *(*)(id, SEL, unsigned long))objc_msgSend)(o, sel_registerName("baseAddressOfPlaneAtIndex:"), i);
            emit("F106 E p%lu w=%ld h=%ld bpr=%ld bpe=%ld ew=%ld eh=%ld base=%d\n", i,
                 ((long (*)(id, SEL, unsigned long))objc_msgSend)(o, sel_registerName("widthOfPlaneAtIndex:"), i),
                 ((long (*)(id, SEL, unsigned long))objc_msgSend)(o, sel_registerName("heightOfPlaneAtIndex:"), i),
                 ((long (*)(id, SEL, unsigned long))objc_msgSend)(o, sel_registerName("bytesPerRowOfPlaneAtIndex:"), i),
                 ((long (*)(id, SEL, unsigned long))objc_msgSend)(o, sel_registerName("bytesPerElementOfPlaneAtIndex:"), i),
                 ((long (*)(id, SEL, unsigned long))objc_msgSend)(o, sel_registerName("elementWidthOfPlaneAtIndex:"), i),
                 ((long (*)(id, SEL, unsigned long))objc_msgSend)(o, sel_registerName("elementHeightOfPlaneAtIndex:"), i), b != NULL);
        } @catch (id e) { emit("F106 E p%lu=EXC:%s\n", i, exname(e)); }
    }
    void *b0 = IOSurfaceGetBaseAddressOfPlane((IOSurfaceRef)o, 0), *b1 = IOSurfaceGetBaseAddressOfPlane((IOSurfaceRef)o, 1);
    emit("F106 E basediff=%d\n", b0 && b1 && b0 != b1);
    [o release];
    id q = surfPlain();
    if (q) {
        @try { (void)((long (*)(id, SEL, unsigned long))objc_msgSend)(q, sel_registerName("widthOfPlaneAtIndex:"), 0); emit("F106 E plain=ok\n"); }
        @catch (id e) { emit("F106 E plain=EXC:%s\n", exname(e)); }
        [q release];
    }
}

static void groupWire(void) {
    id o = surf16();
    if (!o) { emit("F106 F none\n"); return; }
    emit("F106 F c0=%u\n", IOSurfaceGetWiringAssertionCount((IOSurfaceRef)o));
    id wa = msg0(o, "newWiringAssertion");
    emit("F106 F new=%d c1=%u cls=%s kind=%d resp-init=%d\n", wa != nil, IOSurfaceGetWiringAssertionCount((IOSurfaceRef)o),
         wa ? class_getName([wa class]) : "-", wa ? [wa isKindOfClass:objc_getClass("IOSurfaceWiringAssertion")] : 0,
         wa ? [wa respondsToSelector:@selector(initWithIOSurface:)] : 0);
    if (wa) {
        @try {
            id w2 = ((id (*)(id, SEL, IOSurfaceRef))objc_msgSend)(msgA((id)object_getClass(wa), "alloc", nil), sel_registerName("initWithIOSurface:"), (IOSurfaceRef)o);
            emit("F106 F init2=%d c2=%u\n", w2 != nil, IOSurfaceGetWiringAssertionCount((IOSurfaceRef)o));
            if (w2) [w2 release];
        } @catch (id e) { emit("F106 F init2=EXC:%s\n", exname(e)); }
        [wa release];
    }
    emit("F106 F after=%u\n", IOSurfaceGetWiringAssertionCount((IOSurfaceRef)o));
    [o release];
}

int main(void) {
    @autoreleasepool {
        surfCls = objc_getClass("IOSurface");
        emit("F106 CLS found=%d\n", surfCls != NULL);
        if (!surfCls) return 1;
        groupDesc();
        groupInit();
        groupFace();
        groupAttach();
        groupPlanes();
        groupWire();
    }
    return 0;
}
