/* SPDX-License-Identifier: MPL-2.0
 * Copyright (c) 2026 ravynOS contributors
 *
 * NSAppleEventManager, clean-room from the public Foundation header and host
 * behaviour probes (tools/tests/F47-probe/aeventmanager.m).
 */
#import <Foundation/NSAppleEventManager.h>
#import <Foundation/NSAppleEventDescriptor.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSMutableArray.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSMutableDictionary.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSValue.h>
#import <Foundation/NSString.h>
#import <Foundation/NSThread.h>
#import <Foundation/NSException.h>
#include <stdint.h>
#include <stdlib.h>

/* Host-pinned constants (macOS 26): the AE error for an unhandled event and
 * the two timeout sentinels are not in our CoreServices headers yet. */
enum { F47ErrAEEventNotHandled = -1708 };

const double NSAppleEventTimeOutDefault = -1.0;
const double NSAppleEventTimeOutNone = -2.0;

struct __NSAppleEventManagerSuspension {
    NSAppleEventDescriptor *event;
    NSAppleEventDescriptor *reply;
};

static NSString * const F47CurrentEventKey = @"NSAppleEventManagerCurrentEvent";
static NSString * const F47CurrentReplyKey = @"NSAppleEventManagerCurrentReply";

static NSAppleEventManager *F47SharedManager = nil;

@implementation NSAppleEventManager

+ (NSAppleEventManager *)sharedAppleEventManager {
    @synchronized ([NSAppleEventManager class]) {
        if (F47SharedManager == nil)
            F47SharedManager = [[NSAppleEventManager alloc] init];
        return F47SharedManager;
    }
}

- (instancetype)init {
    self = [super init];
    if (self) {
        _handlers = [[NSMutableDictionary alloc] init];
        _suspensions = [[NSMutableArray alloc] init];
    }
    return self;
}

- (void)dealloc {
    [_handlers release];
    [_suspensions release];
    [super dealloc];
}

- (NSMutableDictionary *)_threadState {
    return [[NSThread currentThread] threadDictionary];
}

- (void)setEventHandler:(id)handler andSelector:(SEL)handleEventSelector forEventClass:(AEEventClass)eventClass andEventID:(AEEventID)eventID {
    if (!handler || !handleEventSelector)
        return;
    NSNumber *key = [NSNumber numberWithUnsignedLongLong:(((uint64_t)eventClass) << 32) | (uint32_t)eventID];
    NSArray *entry = [NSArray arrayWithObjects:handler, [NSValue valueWithPointer:handleEventSelector], nil];
    @synchronized (self) {
        [_handlers setObject:entry forKey:key];
    }
}

- (void)removeEventHandlerForEventClass:(AEEventClass)eventClass andEventID:(AEEventID)eventID {
    NSNumber *key = [NSNumber numberWithUnsignedLongLong:(((uint64_t)eventClass) << 32) | (uint32_t)eventID];
    @synchronized (self) {
        [_handlers removeObjectForKey:key];
    }
}

- (OSErr)dispatchRawAppleEvent:(const AppleEvent *)theAppleEvent withRawReply:(AppleEvent *)theReply handlerRefCon:(SRefCon)handlerRefCon {
    if (theAppleEvent == NULL)
        return F47ErrAEEventNotHandled;
    AEEventClass eventClass = 0;
    AEEventID eventID = 0;
    NSAppleEventDescriptor *event = [[NSAppleEventDescriptor alloc] _initWithAEDescNoCopyNoOwn:(const AEDesc *)theAppleEvent];
    NSAppleEventDescriptor *reply = theReply ? [[NSAppleEventDescriptor alloc] _initWithAEDescNoCopyNoOwn:(const AEDesc *)theReply] : nil;
    eventClass = [event eventClass];
    eventID = [event eventID];
    NSNumber *key = [NSNumber numberWithUnsignedLongLong:(((uint64_t)eventClass) << 32) | (uint32_t)eventID];
    NSArray *entry = nil;
    @synchronized (self) {
        entry = [[[_handlers objectForKey:key] retain] autorelease];
    }
    if (!entry) {
        [event release];
        [reply release];
        return F47ErrAEEventNotHandled;
    }
    NSMutableDictionary *state = [self _threadState];
    [state setObject:event forKey:F47CurrentEventKey];
    if (reply)
        [state setObject:reply forKey:F47CurrentReplyKey];
    id handler = [entry objectAtIndex:0];
    SEL selector = (SEL)[[entry objectAtIndex:1] pointerValue];
    [handler performSelector:selector withObject:event withObject:reply];
    [state removeObjectForKey:F47CurrentEventKey];
    [state removeObjectForKey:F47CurrentReplyKey];
    [event release];
    [reply release];
    return 0;
}

- (NSAppleEventDescriptor *)currentAppleEvent {
    return [[self _threadState] objectForKey:F47CurrentEventKey];
}

- (NSAppleEventDescriptor *)currentReplyAppleEvent {
    return [[self _threadState] objectForKey:F47CurrentReplyKey];
}

- (NSAppleEventManagerSuspensionID)suspendCurrentAppleEvent {
    NSMutableDictionary *state = [self _threadState];
    NSAppleEventDescriptor *event = [state objectForKey:F47CurrentEventKey];
    if (!event)
        return NULL;
    NSAppleEventDescriptor *reply = [state objectForKey:F47CurrentReplyKey];
    struct __NSAppleEventManagerSuspension *suspension = calloc(1, sizeof(*suspension));
    suspension->event = [event retain];
    suspension->reply = [reply retain];
    @synchronized (self) {
        [_suspensions addObject:[NSValue valueWithPointer:suspension]];
    }
    [state removeObjectForKey:F47CurrentEventKey];
    [state removeObjectForKey:F47CurrentReplyKey];
    return suspension;
}

- (struct __NSAppleEventManagerSuspension *)_suspensionForID:(NSAppleEventManagerSuspensionID)suspensionID {
    if (!suspensionID)
        return NULL;
    @synchronized (self) {
        for (NSValue *value in _suspensions) {
            struct __NSAppleEventManagerSuspension *s = [value pointerValue];
            if (s == suspensionID)
                return s;
        }
    }
    return NULL;
}

- (NSAppleEventDescriptor *)appleEventForSuspensionID:(NSAppleEventManagerSuspensionID)suspensionID {
    struct __NSAppleEventManagerSuspension *s = [self _suspensionForID:suspensionID];
    return s ? s->event : nil;
}

- (NSAppleEventDescriptor *)replyAppleEventForSuspensionID:(NSAppleEventManagerSuspensionID)suspensionID {
    struct __NSAppleEventManagerSuspension *s = [self _suspensionForID:suspensionID];
    return s ? s->reply : nil;
}

- (void)setCurrentAppleEventAndReplyEventWithSuspensionID:(NSAppleEventManagerSuspensionID)suspensionID {
    struct __NSAppleEventManagerSuspension *s = [self _suspensionForID:suspensionID];
    if (!s)
        return;
    NSMutableDictionary *state = [self _threadState];
    if ([state objectForKey:F47CurrentEventKey] == s->event)
        return;
    [state setObject:s->event forKey:F47CurrentEventKey];
    if (s->reply)
        [state setObject:s->reply forKey:F47CurrentReplyKey];
    else
        [state removeObjectForKey:F47CurrentReplyKey];
}

- (void)resumeWithSuspensionID:(NSAppleEventManagerSuspensionID)suspensionID {
    struct __NSAppleEventManagerSuspension *s = [self _suspensionForID:suspensionID];
    if (!s)
        return;
    NSMutableDictionary *state = [self _threadState];
    if ([state objectForKey:F47CurrentEventKey] == s->event) {
        [state removeObjectForKey:F47CurrentEventKey];
        [state removeObjectForKey:F47CurrentReplyKey];
    }
    @synchronized (self) {
        NSValue *found = nil;
        for (NSValue *value in _suspensions) {
            if ([value pointerValue] == s) {
                found = [value retain];
                break;
            }
        }
        if (found)
            [_suspensions removeObject:found];
        [found release];
    }
    [s->event release];
    [s->reply release];
    free(s);
}

@end
