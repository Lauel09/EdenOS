/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <Foundation/NSDistributedNotificationCenter.h>
#import <Foundation/NSThread.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSAutoreleasePool.h>
#import <Foundation/NSData.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSNotification.h>
#import <Foundation/NSNull.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSString.h>
#import <CoreFoundation/CoreFoundation.h>
#import <CoreFoundation/CFNotificationCenter.h>
#import <dispatch/dispatch.h>
#import <pthread.h>
#import <stdlib.h>
#import <string.h>

NSString *const NSLocalNotificationCenterType = @"NSLocalNotificationCenterType";

/* --- CF <-> Foundation marshaling (leak-free, works with non-bridged Cocotron types) --- */

static CFStringRef dnCreateCFString(NSString *s) {
    if (s == nil || ![s isKindOfClass:[NSString class]]) return NULL;
    const char *utf8 = [s UTF8String];
    if (!utf8) return NULL;
    return CFStringCreateWithCString(kCFAllocatorDefault, utf8, kCFStringEncodingUTF8);
}

static NSString *dnNSStringFromCF(CFStringRef s) {
    if (!s || CFGetTypeID(s) != CFStringGetTypeID()) return nil;
    CFIndex len = CFStringGetLength(s);
    CFIndex maxSz = CFStringGetMaximumSizeForEncoding(len, kCFStringEncodingUTF8) + 1;
    char *buf = (char *)malloc((size_t)maxSz);
    if (!buf) return nil;
    NSString *res = nil;
    if (CFStringGetCString(s, buf, maxSz, kCFStringEncodingUTF8)) {
        res = [NSString stringWithUTF8String:buf];
    }
    free(buf);
    return res;
}

static CFTypeRef dnCreateCFPlist(id obj) {
    if (obj == nil) return NULL;
    if ([obj isKindOfClass:[NSString class]]) {
        return dnCreateCFString((NSString *)obj);
    }
    if ([obj isKindOfClass:[NSNumber class]]) {
        NSNumber *n = (NSNumber *)obj;
        if (n == (NSNumber *)kCFBooleanTrue || n == (NSNumber *)kCFBooleanFalse) {
            return CFRetain((CFTypeRef)n);
        }
        const char *type = [n objCType];
        if (type != NULL && strcmp(type, @encode(BOOL)) == 0) {
            return CFRetain([n boolValue] ? kCFBooleanTrue : kCFBooleanFalse);
        }
        if (type != NULL && strcmp(type, @encode(double)) != 0 && strcmp(type, @encode(float)) != 0) {
            long long v = [n longLongValue];
            return CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &v);
        }
        double d = [n doubleValue];
        return CFNumberCreate(kCFAllocatorDefault, kCFNumberDoubleType, &d);
    }
    if ([obj isKindOfClass:[NSData class]]) {
        NSData *d = (NSData *)obj;
        return CFDataCreate(kCFAllocatorDefault, (const UInt8 *)[d bytes], (CFIndex)[d length]);
    }
    if ([obj isKindOfClass:[NSDate class]]) {
        return CFDateCreate(kCFAllocatorDefault,
                            (CFAbsoluteTime)[(NSDate *)obj timeIntervalSinceReferenceDate]);
    }
    if ([obj isKindOfClass:[NSArray class]]) {
        NSArray *arr = (NSArray *)obj;
        NSUInteger count = [arr count];
        CFMutableArrayRef out = CFArrayCreateMutable(kCFAllocatorDefault, (CFIndex)count, &kCFTypeArrayCallBacks);
        if (!out) return NULL;
        for (NSUInteger i = 0; i < count; i++) {
            CFTypeRef item = dnCreateCFPlist([arr objectAtIndex:i]);
            if (item) {
                CFArrayAppendValue(out, item);
                CFRelease(item);
            }
        }
        return out;
    }
    if ([obj isKindOfClass:[NSDictionary class]]) {
        NSDictionary *dict = (NSDictionary *)obj;
        NSUInteger count = [dict count];
        CFMutableDictionaryRef out = CFDictionaryCreateMutable(
            kCFAllocatorDefault, (CFIndex)count,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        if (!out) return NULL;
        NSEnumerator *e = [dict keyEnumerator];
        id k;
        while ((k = [e nextObject]) != nil) {
            if (![k isKindOfClass:[NSString class]]) continue;
            CFStringRef ck = dnCreateCFString((NSString *)k);
            CFTypeRef cv = dnCreateCFPlist([dict objectForKey:k]);
            if (ck && cv) {
                CFDictionarySetValue(out, ck, cv);
            }
            if (ck) CFRelease(ck);
            if (cv) CFRelease(cv);
        }
        return out;
    }
    return NULL;
}

static id dnNSObjectFromCF(CFTypeRef cf) {
    if (!cf) return nil;
    CFTypeID tid = CFGetTypeID(cf);
    if (tid == CFStringGetTypeID()) {
        return dnNSStringFromCF((CFStringRef)cf);
    }
    if (tid == CFBooleanGetTypeID()) {
        return [NSNumber numberWithBool:CFBooleanGetValue((CFBooleanRef)cf) ? YES : NO];
    }
    if (tid == CFNumberGetTypeID()) {
        CFNumberRef num = (CFNumberRef)cf;
        if (CFNumberIsFloatType(num)) {
            double d = 0.0;
            CFNumberGetValue(num, kCFNumberDoubleType, &d);
            return [NSNumber numberWithDouble:d];
        }
        long long v = 0;
        CFNumberGetValue(num, kCFNumberLongLongType, &v);
        return [NSNumber numberWithLongLong:v];
    }
    if (tid == CFDataGetTypeID()) {
        CFDataRef data = (CFDataRef)cf;
        return [NSData dataWithBytes:CFDataGetBytePtr(data) length:(NSUInteger)CFDataGetLength(data)];
    }
    if (tid == CFDateGetTypeID()) {
        return [NSDate dateWithTimeIntervalSinceReferenceDate:CFDateGetAbsoluteTime((CFDateRef)cf)];
    }
    if (tid == CFArrayGetTypeID()) {
        CFArrayRef arr = (CFArrayRef)cf;
        CFIndex count = CFArrayGetCount(arr);
        NSMutableArray *out = [NSMutableArray arrayWithCapacity:(NSUInteger)count];
        for (CFIndex i = 0; i < count; i++) {
            id item = dnNSObjectFromCF(CFArrayGetValueAtIndex(arr, i));
            if (item != nil) [out addObject:item];
        }
        return out;
    }
    if (tid == CFDictionaryGetTypeID()) {
        CFDictionaryRef dict = (CFDictionaryRef)cf;
        CFIndex count = CFDictionaryGetCount(dict);
        NSMutableDictionary *out = [NSMutableDictionary dictionaryWithCapacity:(NSUInteger)count];
        if (count > 0) {
            const void **keys = (const void **)malloc((size_t)count * sizeof(void *));
            const void **vals = (const void **)malloc((size_t)count * sizeof(void *));
            if (keys && vals) {
                CFDictionaryGetKeysAndValues(dict, keys, vals);
                for (CFIndex i = 0; i < count; i++) {
                    id nk = dnNSObjectFromCF(keys[i]);
                    id nv = dnNSObjectFromCF(vals[i]);
                    if (nk != nil && nv != nil) {
                        [out setObject:nv forKey:nk];
                    }
                }
            }
            free(keys);
            free(vals);
        }
        return out;
    }
    return nil;
}

/* --- Internal observer record & held notification --- */

@interface _NSDistributedObserverRecord : NSObject {
@public
    id _observer; /* unretained, matching NSNotificationCenter semantics */
    SEL _selector;
    NSString *_name;
    NSString *_object;
    NSNotificationSuspensionBehavior _behavior;
}
@end

@implementation _NSDistributedObserverRecord
- (void)dealloc {
    [_name release];
    [_object release];
    [super dealloc];
}
@end

@interface _NSDistributedHeldItem : NSObject {
@public
    _NSDistributedObserverRecord *_record;
    NSNotification *_notification;
}
@end

@implementation _NSDistributedHeldItem
- (void)dealloc {
    [_record release];
    [_notification release];
    [super dealloc];
}
@end

/* --- C callback from CFNotificationCenterGetDistributedCenter() --- */

@interface NSDistributedNotificationCenter (Private)
- (void)_handleCFCallbackForRecord:(_NSDistributedObserverRecord *)record
                              name:(CFStringRef)cfName
                            object:(const void *)cfObject
                          userInfo:(CFDictionaryRef)cfUserInfo;
@end

static NSDistributedNotificationCenter *gDefaultDistributedCenter = nil;

static void dnCFNotificationCallback(CFNotificationCenterRef center,
                                     void *observer,
                                     CFNotificationName name,
                                     const void *object,
                                     CFDictionaryRef userInfo) {
    (void)center;
    if (!observer || !gDefaultDistributedCenter) return;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [gDefaultDistributedCenter _handleCFCallbackForRecord:(_NSDistributedObserverRecord *)observer
                                                     name:name
                                                   object:object
                                                 userInfo:userInfo];
    [pool drain];
}

@implementation NSDistributedNotificationCenter

- (id)init {
    self = [super init];
    if (self != nil) {
        pthread_mutex_t *mtx = (pthread_mutex_t *)malloc(sizeof(pthread_mutex_t));
        pthread_mutex_init(mtx, NULL);
        _lock = mtx;
        _records = [[NSMutableArray alloc] init];
        _heldNotifications = [[NSMutableArray alloc] init];
        _suspended = NO;
    }
    return self;
}

- (void)dealloc {
    if (_lock) {
        pthread_mutex_destroy((pthread_mutex_t *)_lock);
        free(_lock);
        _lock = NULL;
    }
    [_records release];
    [_heldNotifications release];
    [super dealloc];
}

+ (NSDistributedNotificationCenter *)defaultCenter {
    return [self notificationCenterForType:NSLocalNotificationCenterType];
}

+ (NSDistributedNotificationCenter *)notificationCenterForType:(NSString *)type {
    if (type != nil && ![type isEqualToString:NSLocalNotificationCenterType]) {
        return nil;
    }
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        gDefaultDistributedCenter = [[NSDistributedNotificationCenter alloc] init];
    });
    return gDefaultDistributedCenter;
}

- (BOOL)suspended {
    pthread_mutex_lock((pthread_mutex_t *)_lock);
    BOOL s = _suspended;
    pthread_mutex_unlock((pthread_mutex_t *)_lock);
    return s;
}

- (void)setSuspended:(BOOL)value {
    NSMutableArray *toDeliver = nil;
    pthread_mutex_lock((pthread_mutex_t *)_lock);
    _suspended = value;
    if (!value && [_heldNotifications count] > 0) {
        toDeliver = [_heldNotifications retain];
        _heldNotifications = [[NSMutableArray alloc] init];
    }
    pthread_mutex_unlock((pthread_mutex_t *)_lock);

    if (toDeliver != nil) {
        NSUInteger count = [toDeliver count];
        for (NSUInteger i = 0; i < count; i++) {
            _NSDistributedHeldItem *item = [toDeliver objectAtIndex:i];
            id target = nil;
            SEL sel = NULL;
            pthread_mutex_lock((pthread_mutex_t *)_lock);
            if ([_records indexOfObjectIdenticalTo:item->_record] != NSNotFound) {
                target = item->_record->_observer;
                sel = item->_record->_selector;
            }
            pthread_mutex_unlock((pthread_mutex_t *)_lock);
            if (target != nil && sel != NULL) {
                [target performSelector:sel withObject:item->_notification];
            }
        }
        [toDeliver release];
    }
}

- (void)_handleCFCallbackForRecord:(_NSDistributedObserverRecord *)record
                              name:(CFStringRef)cfName
                            object:(const void *)cfObject
                          userInfo:(CFDictionaryRef)cfUserInfo {
    id target = nil;
    SEL sel = NULL;
    NSNotificationSuspensionBehavior behavior = NSNotificationSuspensionBehaviorCoalesce;
    BOOL isSuspended = NO;

    pthread_mutex_lock((pthread_mutex_t *)_lock);
    if ([_records indexOfObjectIdenticalTo:record] == NSNotFound) {
        pthread_mutex_unlock((pthread_mutex_t *)_lock);
        return;
    }
    target = record->_observer;
    sel = record->_selector;
    behavior = record->_behavior;
    isSuspended = _suspended;
    [record retain];
    pthread_mutex_unlock((pthread_mutex_t *)_lock);

    if (target == nil || sel == NULL) {
        [record release];
        return;
    }

    NSString *nsName = dnNSStringFromCF(cfName);
    NSString *nsObject = (cfObject && CFGetTypeID((CFTypeRef)cfObject) == CFStringGetTypeID())
                             ? dnNSStringFromCF((CFStringRef)cfObject)
                             : nil;
    NSDictionary *nsUserInfo = nil;
    if (cfUserInfo != NULL) {
        id converted = dnNSObjectFromCF((CFTypeRef)cfUserInfo);
        if ([converted isKindOfClass:[NSDictionary class]]) {
            nsUserInfo = (NSDictionary *)converted;
        }
    }

    NSNotification *note = [NSNotification notificationWithName:nsName
                                                         object:nsObject
                                                       userInfo:nsUserInfo];

    if (isSuspended && behavior != NSNotificationSuspensionBehaviorDeliverImmediately) {
        if (behavior == NSNotificationSuspensionBehaviorDrop) {
            [record release];
            return;
        }
        pthread_mutex_lock((pthread_mutex_t *)_lock);
        if ([_records indexOfObjectIdenticalTo:record] != NSNotFound && _suspended) {
            if (behavior == NSNotificationSuspensionBehaviorCoalesce) {
                for (NSInteger i = (NSInteger)[_heldNotifications count] - 1; i >= 0; i--) {
                    _NSDistributedHeldItem *existing = [_heldNotifications objectAtIndex:(NSUInteger)i];
                    if (existing->_record == record) {
                        NSString *en = [existing->_notification name];
                        id eo = [existing->_notification object];
                        BOOL nameMatch = (en == nsName) || (en != nil && [en isEqualToString:nsName]);
                        BOOL objMatch = (eo == nsObject) || (eo != nil && [eo isEqual:nsObject]);
                        if (nameMatch && objMatch) {
                            [_heldNotifications removeObjectAtIndex:(NSUInteger)i];
                        }
                    }
                }
            }
            _NSDistributedHeldItem *item = [[_NSDistributedHeldItem alloc] init];
            item->_record = [record retain];
            item->_notification = [note retain];
            [_heldNotifications addObject:item];
            [item release];
            pthread_mutex_unlock((pthread_mutex_t *)_lock);
            [record release];
            return;
        }
        pthread_mutex_unlock((pthread_mutex_t *)_lock);
    }

    if ([NSThread isMainThread]) {
        [target performSelector:sel withObject:note];
        [record release];
        return;
    }

    NSDistributedNotificationCenter *retainedSelf = [self retain];
    NSNotification *retainedNote = [note retain];
    dispatch_async(dispatch_get_main_queue(), ^{
        NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
        id liveTarget = nil;
        SEL liveSel = NULL;
        pthread_mutex_lock((pthread_mutex_t *)retainedSelf->_lock);
        if ([retainedSelf->_records indexOfObjectIdenticalTo:record] != NSNotFound) {
            liveTarget = record->_observer;
            liveSel = record->_selector;
        }
        pthread_mutex_unlock((pthread_mutex_t *)retainedSelf->_lock);
        if (liveTarget != nil && liveSel != NULL) {
            [liveTarget performSelector:liveSel withObject:retainedNote];
        }
        [retainedNote release];
        [record release];
        [retainedSelf release];
        [pool drain];
    });
}

- (void)addObserver:(id)observer selector:(SEL)selector name:(NSString *)name object:(NSString *)object {
    [self addObserver:observer
             selector:selector
                 name:name
               object:object
   suspensionBehavior:NSNotificationSuspensionBehaviorCoalesce];
}

- (void)addObserver:(id)observer
           selector:(SEL)selector
               name:(NSString *)name
             object:(NSString *)object
 suspensionBehavior:(NSNotificationSuspensionBehavior)behavior {
    if (observer == nil || selector == NULL) return;

    _NSDistributedObserverRecord *rec = [[_NSDistributedObserverRecord alloc] init];
    rec->_observer = observer;
    rec->_selector = selector;
    rec->_name = [name copy];
    rec->_object = [object isKindOfClass:[NSString class]] ? [object copy] : nil;
    rec->_behavior = behavior;

    pthread_mutex_lock((pthread_mutex_t *)_lock);
    [_records addObject:rec];
    pthread_mutex_unlock((pthread_mutex_t *)_lock);

    CFStringRef cfName = dnCreateCFString(rec->_name);
    CFStringRef cfObj = dnCreateCFString(rec->_object);
    CFNotificationCenterAddObserver(CFNotificationCenterGetDistributedCenter(),
                                    (const void *)rec,
                                    dnCFNotificationCallback,
                                    cfName,
                                    (const void *)cfObj,
                                    (CFNotificationSuspensionBehavior)behavior);
    if (cfObj) CFRelease(cfObj);
    if (cfName) CFRelease(cfName);
    [rec release];
}

- (void)removeObserver:(id)observer {
    [self removeObserver:observer name:nil object:nil];
}

- (void)removeObserver:(id)observer name:(NSString *)name object:(NSString *)object {
    if (observer == nil) return;

    NSMutableArray *removed = [[NSMutableArray alloc] init];
    pthread_mutex_lock((pthread_mutex_t *)_lock);
    for (NSInteger i = (NSInteger)[_records count] - 1; i >= 0; i--) {
        _NSDistributedObserverRecord *rec = [_records objectAtIndex:(NSUInteger)i];
        if (rec->_observer != observer) continue;
        if (name != nil && (rec->_name == nil || ![rec->_name isEqualToString:name])) continue;
        if (object != nil && (rec->_object == nil || ![rec->_object isEqualToString:object])) continue;
        [removed addObject:rec];
        [_records removeObjectAtIndex:(NSUInteger)i];
    }
    if ([removed count] > 0 && [_heldNotifications count] > 0) {
        for (NSInteger i = (NSInteger)[_heldNotifications count] - 1; i >= 0; i--) {
            _NSDistributedHeldItem *item = [_heldNotifications objectAtIndex:(NSUInteger)i];
            if ([removed indexOfObjectIdenticalTo:item->_record] != NSNotFound) {
                [_heldNotifications removeObjectAtIndex:(NSUInteger)i];
            }
        }
    }
    pthread_mutex_unlock((pthread_mutex_t *)_lock);

    CFNotificationCenterRef dist = CFNotificationCenterGetDistributedCenter();
    NSUInteger count = [removed count];
    for (NSUInteger i = 0; i < count; i++) {
        _NSDistributedObserverRecord *rec = [removed objectAtIndex:i];
        CFNotificationCenterRemoveEveryObserver(dist, (const void *)rec);
    }
    [removed release];
}

- (void)postNotification:(NSNotification *)note {
    if (note == nil) return;
    id obj = [note object];
    [self postNotificationName:[note name]
                        object:[obj isKindOfClass:[NSString class]] ? (NSString *)obj : nil
                      userInfo:[note userInfo]
                       options:0];
}

- (void)postNotificationName:(NSString *)name object:(NSString *)object {
    [self postNotificationName:name object:object userInfo:nil options:0];
}

- (void)postNotificationName:(NSString *)name object:(NSString *)object userInfo:(NSDictionary *)userInfo {
    [self postNotificationName:name object:object userInfo:userInfo options:0];
}

- (void)postNotificationName:(NSString *)name
                      object:(NSString *)object
                    userInfo:(NSDictionary *)userInfo
          deliverImmediately:(BOOL)immediately {
    [self postNotificationName:name
                        object:object
                      userInfo:userInfo
                       options:immediately ? NSDistributedNotificationDeliverImmediately : 0];
}

- (void)postNotificationName:(NSString *)name
                      object:(NSString *)object
                    userInfo:(NSDictionary *)userInfo
                     options:(NSUInteger)options {
    if (name == nil) return;
    CFStringRef cfName = dnCreateCFString(name);
    if (!cfName) return;
    CFStringRef cfObj = dnCreateCFString(object);
    CFDictionaryRef cfUserInfo = NULL;
    if (userInfo != nil) {
        CFTypeRef converted = dnCreateCFPlist(userInfo);
        if (converted) {
            if (CFGetTypeID(converted) == CFDictionaryGetTypeID()) {
                cfUserInfo = (CFDictionaryRef)converted;
            } else {
                CFRelease(converted);
            }
        }
    }

    CFNotificationCenterPostNotificationWithOptions(
        CFNotificationCenterGetDistributedCenter(),
        cfName,
        (const void *)cfObj,
        cfUserInfo,
        (CFOptionFlags)options);

    if (cfUserInfo) CFRelease(cfUserInfo);
    if (cfObj) CFRelease(cfObj);
    CFRelease(cfName);
}

@end
