/* Objective-C faces of CoreFoundation objects.
 *
 * CF objects are allocated by the CF runtime and their isa is looked up in
 * __CFRuntimeObjCClassTable.  Foundation registers these classes there
 * (CFSetupFoundationBridging), so CF keeps treating the instances as CF
 * (CF_IS_OBJC is false) while ordinary ObjC messages reach real classes.
 * The classes are thin: primitive methods forward to the CF accessors, so
 * both views see the same storage.
 */
#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#include <string.h>

@interface __NSCFType : NSObject
@end
@interface __NSCFArray : NSMutableArray
@end
@interface __NSCFDictionary : NSMutableDictionary
@end
@interface __NSCFSet : NSMutableSet
@end
@interface __NSCFData : NSMutableData
@end
@interface __NSCFNumber : NSNumber
@end

#define NSCF_BRIDGE_REFCOUNT \
- (id)retain { return (id)CFRetain((CFTypeRef)self); } \
- (oneway void)release { CFRelease((CFTypeRef)self); } \
- (id)autorelease { return (id)CFAutorelease((CFTypeRef)self); } \
- (NSUInteger)retainCount { return (NSUInteger)CFGetRetainCount((CFTypeRef)self); }

@implementation __NSCFType
NSCF_BRIDGE_REFCOUNT
/* The bridged isa keeps CF on its own implementation (CF_IS_OBJC false), so
   these can delegate to CFHash/CFEqual without recursing; that keeps -hash
   and CFHash consistent for the same object, as on Apple. */
- (NSUInteger)hash { return (NSUInteger)CFHash((CFTypeRef)self); }
- (BOOL)isEqual:(id)other { return (BOOL)CFEqual((CFTypeRef)self, (CFTypeRef)other); }
- (id)copy { return (id)CFRetain((CFTypeRef)self); }
- (NSString *)description { return [(NSString *)CFCopyDescription((CFTypeRef)self) autorelease]; }
/* CFGetTypeID dispatches _cfTypeID here (CFRuntime.c CFTYPE_IS_OBJC). */
- (unsigned)_cfTypeID { return (unsigned)CFUUIDGetTypeID(); }
@end

@implementation __NSCFArray
NSCF_BRIDGE_REFCOUNT
- (NSUInteger)count { return (NSUInteger)CFArrayGetCount((CFArrayRef)self); }
- (id)objectAtIndex:(NSUInteger)index { return (id)CFArrayGetValueAtIndex((CFArrayRef)self, (CFIndex)index); }
- (void)getObjects:(id *)objects range:(NSRange)range {
    for (NSUInteger i = 0; i < range.length; i++)
        objects[i] = [self objectAtIndex:range.location + i];
}
- (void)insertObject:(id)object atIndex:(NSUInteger)index { CFArrayInsertValueAtIndex((CFMutableArrayRef)self, (CFIndex)index, (const void *)object); }
- (void)addObject:(id)object { CFArrayAppendValue((CFMutableArrayRef)self, (const void *)object); }
- (void)removeObjectAtIndex:(NSUInteger)index { CFArrayRemoveValueAtIndex((CFMutableArrayRef)self, (CFIndex)index); }
- (void)replaceObjectAtIndex:(NSUInteger)index withObject:(id)object { CFArraySetValueAtIndex((CFMutableArrayRef)self, (CFIndex)index, (const void *)object); }
- (void)removeAllObjects { CFArrayRemoveAllValues((CFMutableArrayRef)self); }
- (unsigned)_cfTypeID { return (unsigned)CFArrayGetTypeID(); }
@end

@implementation __NSCFDictionary
NSCF_BRIDGE_REFCOUNT
- (NSUInteger)count { return (NSUInteger)CFDictionaryGetCount((CFDictionaryRef)self); }
- (id)objectForKey:(id)key { return (id)CFDictionaryGetValue((CFDictionaryRef)self, (const void *)key); }
- (void)setObject:(id)object forKey:(id)key { CFDictionarySetValue((CFMutableDictionaryRef)self, (const void *)key, (const void *)object); }
- (void)removeObjectForKey:(id)key { CFDictionaryRemoveValue((CFMutableDictionaryRef)self, (const void *)key); }
- (NSEnumerator *)keyEnumerator {
    CFIndex count = CFDictionaryGetCount((CFDictionaryRef)self);
    id *keys = (id *)malloc(sizeof(id) * (count > 0 ? count : 1));
    CFDictionaryGetKeysAndValues((CFDictionaryRef)self, (const void **)keys, NULL);
    NSArray *array = [[NSArray alloc] initWithObjects:keys count:count];
    free(keys);
    return [array objectEnumerator];
}
- (unsigned)_cfTypeID { return (unsigned)CFDictionaryGetTypeID(); }
@end

@implementation __NSCFSet
NSCF_BRIDGE_REFCOUNT
- (NSUInteger)count { return (NSUInteger)CFSetGetCount((CFSetRef)self); }
- (id)member:(id)object { return (id)CFSetGetValue((CFSetRef)self, (const void *)object); }
- (void)addObject:(id)object { CFSetAddValue((CFMutableSetRef)self, (const void *)object); }
- (void)removeObject:(id)object { CFSetRemoveValue((CFMutableSetRef)self, (const void *)object); }
- (NSEnumerator *)objectEnumerator {
    CFIndex count = CFSetGetCount((CFSetRef)self);
    id *values = (id *)malloc(sizeof(id) * (count > 0 ? count : 1));
    CFSetGetValues((CFSetRef)self, (const void **)values);
    NSArray *array = [[NSArray alloc] initWithObjects:values count:count];
    free(values);
    return [array objectEnumerator];
}
- (unsigned)_cfTypeID { return (unsigned)CFSetGetTypeID(); }
@end

@implementation __NSCFData
NSCF_BRIDGE_REFCOUNT
- (NSUInteger)length { return (NSUInteger)CFDataGetLength((CFDataRef)self); }
- (const void *)bytes { return CFDataGetBytePtr((CFDataRef)self); }
- (void)getBytes:(void *)buffer range:(NSRange)range { CFDataGetBytes((CFDataRef)self, CFRangeMake(range.location, range.length), (UInt8 *)buffer); }
- (void)appendBytes:(const void *)bytes length:(NSUInteger)length { CFDataAppendBytes((CFMutableDataRef)self, (const UInt8 *)bytes, (CFIndex)length); }
- (unsigned)_cfTypeID { return (unsigned)CFDataGetTypeID(); }
@end

@implementation __NSCFNumber
NSCF_BRIDGE_REFCOUNT
- (const char *)objCType {
    switch (CFNumberGetType((CFNumberRef)self)) {
        case kCFNumberSInt8Type: return @encode(char);
        case kCFNumberSInt16Type: return @encode(short);
        case kCFNumberSInt32Type: return @encode(int);
        case kCFNumberSInt64Type: return @encode(long long);
        case kCFNumberFloat32Type: return @encode(float);
        case kCFNumberFloat64Type: return @encode(double);
        case kCFNumberCharType: return @encode(char);
        case kCFNumberShortType: return @encode(short);
        case kCFNumberIntType: return @encode(int);
        case kCFNumberLongType: return @encode(long);
        case kCFNumberLongLongType: return @encode(long long);
        case kCFNumberFloatType: return @encode(float);
        case kCFNumberDoubleType: return @encode(double);
        default: return @encode(long long);
    }
}
- (long long)longLongValue { long long v = 0; CFNumberGetValue((CFNumberRef)self, kCFNumberLongLongType, &v); return v; }
- (double)doubleValue { double v = 0; CFNumberGetValue((CFNumberRef)self, kCFNumberDoubleType, &v); return v; }
- (int)intValue { return (int)[self longLongValue]; }
- (NSInteger)integerValue { return (NSInteger)[self longLongValue]; }
- (BOOL)boolValue { return [self longLongValue] != 0; }
- (NSString *)stringValue {
    CFNumberType type = CFNumberGetType((CFNumberRef)self);
    if (type == kCFNumberFloat32Type || type == kCFNumberFloat64Type || type == kCFNumberFloatType || type == kCFNumberDoubleType)
        return [NSString stringWithFormat:@"%g", [self doubleValue]];
    return [NSString stringWithFormat:@"%lld", [self longLongValue]];
}
- (NSString *)description { return [self stringValue]; }
- (BOOL)isEqualToNumber:(NSNumber *)other { return [self doubleValue] == [other doubleValue]; }
/* The bridged isa keeps CF on its own implementation, so CFHash/CFEqual do
   not recurse back into these methods; delegating keeps the two views
   consistent for the same object. */
- (NSUInteger)hash { return (NSUInteger)CFHash((CFTypeRef)self); }
- (BOOL)isEqual:(id)other { return (BOOL)CFEqual((CFTypeRef)self, (CFTypeRef)other); }
- (unsigned)_cfTypeID { return (unsigned)CFNumberGetTypeID(); }
@end

/* F2 hang diagnostics: when /etc/f2trace.cfg exists, a watchdog thread dumps
 * every thread's stack (Mach state + frame-pointer walk) after the boot has
 * had time to wedge.  Temporary instrumentation; remove once the CF-bridge
 * + Foundation hang is fixed. */
#include <pthread.h>
#include <unistd.h>
#include <dlfcn.h>
#include <mach/mach.h>
#if defined(__arm64__)
#include <mach/arm/thread_status.h>

static void f2_dump_thread(thread_t th, int idx)
{
    arm_thread_state64_t st;
    mach_msg_type_number_t cnt = ARM_THREAD_STATE64_COUNT;
    if (thread_get_state(th, ARM_THREAD_STATE64, (thread_state_t)&st, &cnt) != KERN_SUCCESS)
        return;
    uintptr_t pc = (uintptr_t)arm_thread_state64_get_pc(st);
    uintptr_t fp = (uintptr_t)arm_thread_state64_get_fp(st);
    uintptr_t lr = (uintptr_t)arm_thread_state64_get_lr(st);
    dprintf(2, "F2STACK th%d pc=%p lr=%p\n", idx, (void *)pc, (void *)lr);
    Dl_info info;
    if (dladdr((void *)pc, &info))
        dprintf(2, "  #0 %s %s+%lx\n", info.dli_fname, info.dli_sname ? info.dli_sname : "?",
                (unsigned long)(pc - (uintptr_t)info.dli_saddr));
    for (int i = 1; i < 40 && fp >= 0x1000 && (fp & 15) == 0; i++) {
        uintptr_t ret = ((uintptr_t *)fp)[1];
        uintptr_t next = ((uintptr_t *)fp)[0];
        if (ret < 0x1000) break;
        if (dladdr((void *)ret, &info))
            dprintf(2, "  #%d %s %s+%lx\n", i, info.dli_fname, info.dli_sname ? info.dli_sname : "?",
                    (unsigned long)(ret - (uintptr_t)info.dli_saddr));
        else
            dprintf(2, "  #%d %p\n", i, (void *)ret);
        if (next <= fp) break;
        fp = next;
    }
    fflush(NULL);
}
#else
static void f2_dump_thread(thread_t th, int idx) { (void)th; (void)idx; }
#endif

static void *f2_hang_watchdog(void *unused)
{
    (void)unused;
    sleep(45);
    for (int round = 0; round < 3; round++) {
        dprintf(2, "F2HANG-DUMP round=%d\n", round);
        thread_act_array_t threads = NULL;
        mach_msg_type_number_t count = 0;
        if (task_threads(mach_task_self(), &threads, &count) == KERN_SUCCESS) {
            for (mach_msg_type_number_t i = 0; i < count; i++) {
                thread_suspend(threads[i]);
                f2_dump_thread(threads[i], (int)i);
                thread_resume(threads[i]);
                mach_port_deallocate(mach_task_self(), threads[i]);
            }
            vm_deallocate(mach_task_self(), (vm_address_t)threads,
                          count * sizeof(thread_t));
        }
        dprintf(2, "F2HANG-DUMP-END\n");
        sleep(30);
    }
    return NULL;
}

__attribute__((constructor))
static void f2_hang_watch_init(void)
{
    pthread_t t;
    if (access("/etc/f2trace.cfg", F_OK) != 0)
        return;
    if (pthread_create(&t, NULL, f2_hang_watchdog, NULL) == 0)
        pthread_detach(t);
}
