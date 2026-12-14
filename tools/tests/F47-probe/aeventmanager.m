// SPDX-License-Identifier: MPL-2.0
// F47 differential probe: NSAppleEventManager public API behaviour.
// Runs on the macOS host and in the guest; output must match line for line.
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

static void out(NSString *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    NSString *s = [[NSString alloc] initWithFormat:fmt arguments:ap];
    va_end(ap);
    printf("%s\n", [s UTF8String]);
    fflush(stdout);
}

@interface Target : NSObject {
@public
    BOOL _called;
    NSAppleEventManagerSuspensionID _sid;
    NSAppleEventDescriptor *_suspended;
    NSAppleEventDescriptor *_suspendedReply;
}
- (void)handleEvent:(NSAppleEventDescriptor *)event withReplyEvent:(NSAppleEventDescriptor *)replyEvent;
@end

@implementation Target
- (void)handleEvent:(NSAppleEventDescriptor *)event withReplyEvent:(NSAppleEventDescriptor *)replyEvent {
    _called = YES;
    NSAppleEventManager *m = [NSAppleEventManager sharedAppleEventManager];
    out(@"M handler class=%u id=%u", (unsigned)[event eventClass], (unsigned)[event eventID]);
    out(@"M handler current=%d reply=%d same=%d replytype=%u",
        [m currentAppleEvent] != nil, [m currentReplyAppleEvent] != nil,
        [m currentAppleEvent] == event, (unsigned)[replyEvent descriptorType]);
    _sid = [m suspendCurrentAppleEvent];
    out(@"M suspend nonzero=%d current-after=%d", _sid != NULL, [m currentAppleEvent] != nil);
    _suspended = [[m appleEventForSuspensionID:_sid] retain];
    _suspendedReply = [[m replyAppleEventForSuspensionID:_sid] retain];
}
@end

int main(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSAppleEventManager *m = [NSAppleEventManager sharedAppleEventManager];
    out(@"M shared same=%d", m == [NSAppleEventManager sharedAppleEventManager]);
    out(@"M current nil=%d reply nil=%d", [m currentAppleEvent] == nil, [m currentReplyAppleEvent] == nil);
    out(@"M timeouts default=%g none=%g", NSAppleEventTimeOutDefault, NSAppleEventTimeOutNone);

    NSAppleEventDescriptor *ev = [NSAppleEventDescriptor appleEventWithEventClass:'f47t'
        eventID:'tst1' targetDescriptor:nil returnID:kAutoGenerateReturnID transactionID:kAnyTransactionID];
    out(@"M event class=%u id=%u", (unsigned)[ev eventClass], (unsigned)[ev eventID]);
    AppleEvent *ae = (AppleEvent *)[ev aeDesc];
    AppleEvent reply;
    memset(&reply, 0, sizeof(reply));
    OSErr e1 = [m dispatchRawAppleEvent:ae withRawReply:&reply handlerRefCon:0];
    out(@"M no-handler err=%d", e1);
    out(@"M no-handler replytype=%u", (unsigned)reply.descriptorType);

    Target *t = [[Target alloc] init];
    [m setEventHandler:t andSelector:@selector(handleEvent:withReplyEvent:) forEventClass:'f47t' andEventID:'tst1'];
    OSErr e2 = [m dispatchRawAppleEvent:ae withRawReply:&reply handlerRefCon:0];
    out(@"M dispatch err=%d called=%d", e2, t->_called);
    out(@"M suspended class=%u reply=%d", (unsigned)[t->_suspended eventClass], t->_suspendedReply != nil);

    [m removeEventHandlerForEventClass:'f47t' andEventID:'tst1'];
    OSErr e3 = [m dispatchRawAppleEvent:ae withRawReply:&reply handlerRefCon:0];
    out(@"M removed err=%d", e3);

    out(@"M after current nil=%d reply nil=%d", [m currentAppleEvent] == nil, [m currentReplyAppleEvent] == nil);
    [m setCurrentAppleEventAndReplyEventWithSuspensionID:t->_sid];
    out(@"M setcurrent current=%d same=%d", [m currentAppleEvent] != nil, [m currentAppleEvent] == t->_suspended);
    [m resumeWithSuspensionID:t->_sid];
    out(@"M resumed current=%d", [m currentAppleEvent] != nil);

    Target *t2 = [[Target alloc] init];
    [m setEventHandler:t andSelector:@selector(handleEvent:withReplyEvent:) forEventClass:'f47t' andEventID:'tst1'];
    [m setEventHandler:t2 andSelector:@selector(handleEvent:withReplyEvent:) forEventClass:'f47t' andEventID:'tst2'];
    NSAppleEventDescriptor *ev2 = [NSAppleEventDescriptor appleEventWithEventClass:'f47t'
        eventID:'tst2' targetDescriptor:nil returnID:kAutoGenerateReturnID transactionID:kAnyTransactionID];
    AppleEvent reply2;
    memset(&reply2, 0, sizeof(reply2));
    OSErr e4 = [m dispatchRawAppleEvent:(AppleEvent *)[ev2 aeDesc] withRawReply:&reply2 handlerRefCon:0];
    out(@"M two-handlers err=%d t=%d t2=%d", e4, t->_called, t2->_called);
    [m removeEventHandlerForEventClass:'f47t' andEventID:'tst1'];
    [m removeEventHandlerForEventClass:'f47t' andEventID:'tst2'];

    [t release];
    [t2 release];
    [pool release];
    return 0;
}
