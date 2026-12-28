// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
//
// nsdragging_manager_main_thread_test.m -- EdenOS-internal regression test
// for #243: incoming drag events received on the background mach port thread
// must run destination/source callbacks on the main thread, preserve order,
// and never block the drag reader thread while the main thread is busy.

#import <AppKit/AppKit.h>
#import <AppKit/NSDraggingManager.h>
#import <CoreFoundation/CoreFoundation.h>
#import <SkyLight/SkyLight.h>
#import <Foundation/Foundation.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

@interface NSDraggingSession (EdenTestPrivate)
- (uint32_t)_slsSessionID;
@end

@interface NSDraggingManager (EdenTestPrivate)
- (void)_handleDragEvent:(const SLSDragEventMessage *)ev;
@end

static int gFails = 0;
static NSMutableArray *gLog = nil;
static BOOL gDropPayloadOK = NO;

static double monotonic_seconds(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1000000000.0;
}

static void check_cond(const char *name, BOOL cond) {
    printf("CHECK %s: %d\n", name, cond ? 1 : 0);
    if (!cond) {
        fprintf(stderr, "FAIL: %s\n", name);
        gFails++;
    }
}

static void log_step(NSString *step) {
    [gLog addObject:[NSString stringWithFormat:@"%@@%d", step, [NSThread isMainThread] ? 1 : 0]];
}

@interface ProbeDropView : NSView <NSDraggingDestination>
@end

@implementation ProbeDropView

- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)sender {
    (void)sender;
    log_step(@"enter");
    return NSDragOperationCopy;
}

- (NSDragOperation)draggingUpdated:(id<NSDraggingInfo>)sender {
    (void)sender;
    log_step(@"updated");
    return NSDragOperationCopy;
}

- (void)draggingExited:(id<NSDraggingInfo>)sender {
    (void)sender;
    log_step(@"exited");
}

- (BOOL)prepareForDragOperation:(id<NSDraggingInfo>)sender {
    (void)sender;
    log_step(@"prepare");
    return YES;
}

- (BOOL)performDragOperation:(id<NSDraggingInfo>)sender {
    log_step(@"perform");
    NSString *value = [[sender draggingPasteboard] stringForType:NSPasteboardTypeString];
    gDropPayloadOK = [value isEqualToString:@"drag-probe"];
    return YES;
}

- (void)concludeDragOperation:(id<NSDraggingInfo>)sender {
    (void)sender;
    log_step(@"conclude");
}

- (void)draggingEnded:(id<NSDraggingInfo>)sender {
    (void)sender;
    log_step(@"ended");
}

@end

@interface ProbeDragSource : NSObject <NSDraggingSource>
@end

@implementation ProbeDragSource

- (NSDragOperation)draggingSession:(NSDraggingSession *)session
    sourceOperationMaskForDraggingContext:(NSDraggingContext)context {
    (void)session;
    (void)context;
    return NSDragOperationCopy;
}

- (void)draggingSession:(NSDraggingSession *)session willBeginAtPoint:(NSPoint)screenPoint {
    (void)session;
    (void)screenPoint;
    log_step(@"willBegin");
}

- (void)draggingSession:(NSDraggingSession *)session movedToPoint:(NSPoint)screenPoint {
    (void)session;
    (void)screenPoint;
    log_step(@"moved");
}

- (void)draggingSession:(NSDraggingSession *)session
           endedAtPoint:(NSPoint)screenPoint
              operation:(NSDragOperation)operation {
    (void)session;
    (void)screenPoint;
    (void)operation;
    log_step(@"endedSource");
}

@end

static SLSDragEventMessage make_event(uint32_t msgID, uint32_t wid, uint32_t sessionID, int32_t x,
                                      int32_t y) {
    SLSDragEventMessage ev;
    memset(&ev, 0, sizeof(ev));
    ev.header.msgh_id = (mach_msg_id_t)msgID;
    ev.session_id = sessionID;
    ev.wid = wid;
    ev.x = x;
    ev.y = y;
    ev.allowed_ops = NSDragOperationCopy;
    ev.operation = NSDragOperationCopy;
    ev.accepted = 1;
    return ev;
}

typedef struct {
    NSDraggingManager *manager;
    SLSDragEventMessage *events;
    int count;
    double elapsed;
} DispatchArgs;

static void *dispatch_events(void *arg) {
    DispatchArgs *args = (DispatchArgs *)arg;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    double start = monotonic_seconds();
    for (int i = 0; i < args->count; i++) {
        [args->manager _handleDragEvent:&args->events[i]];
    }
    args->elapsed = monotonic_seconds() - start;
    [pool drain];
    return NULL;
}

static BOOL pump_log(NSUInteger expectedCount, NSString *mode, NSTimeInterval timeout) {
    double deadline = monotonic_seconds() + timeout;
    while ([gLog count] < expectedCount && monotonic_seconds() < deadline) {
        CFRunLoopRunInMode((CFStringRef)mode, 0.02, false);
    }
    return [gLog count] >= expectedCount;
}

static void dispatch_on_worker(NSDraggingManager *manager, SLSDragEventMessage *events, int count,
                               double *elapsed) {
    DispatchArgs args;
    args.manager = manager;
    args.events = events;
    args.count = count;
    args.elapsed = 0.0;
    pthread_t thread;
    int created = pthread_create(&thread, NULL, dispatch_events, &args);
    if (created == 0)
        pthread_join(thread, NULL);
    if (elapsed != NULL)
        *elapsed = args.elapsed;
}

static void run_destination_case(NSDraggingManager *manager, uint32_t wid, uint32_t sessionID,
                                 int32_t x, int32_t y, NSString *mode, const char *label) {
    SLSDragEventMessage events[3];
    events[0] = make_event(SLSDragEventEnter, wid, sessionID, x, y);
    events[1] = make_event(SLSDragEventMove, wid, sessionID, x, y);
    events[2] = make_event(SLSDragEventDrop, wid, sessionID, x, y);

    [gLog removeAllObjects];
    gDropPayloadOK = NO;
    double elapsed = 0.0;
    dispatch_on_worker(manager, events, 3, &elapsed);
    NSUInteger beforePump = [gLog count];
    BOOL pumped = pump_log(6, mode, 1.0);

    char key[96];
    snprintf(key, sizeof(key), "destination_nonblocking_%s", label);
    check_cond(key, beforePump == 0 && elapsed < 0.25);

    snprintf(key, sizeof(key), "destination_pumped_%s", label);
    check_cond(key, pumped);

    NSString *expected = @"enter@1,updated@1,prepare@1,perform@1,conclude@1,ended@1";
    NSString *actual = [gLog componentsJoinedByString:@","];

    snprintf(key, sizeof(key), "destination_before_pump_empty_%s", label);
    check_cond(key, beforePump == 0);

    snprintf(key, sizeof(key), "destination_order_main_%s", label);
    check_cond(key, [actual isEqualToString:expected]);

    snprintf(key, sizeof(key), "destination_drop_payload_%s", label);
    check_cond(key, gDropPayloadOK);
}

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        [[NSApplication sharedApplication]
            setActivationPolicy:NSApplicationActivationPolicyAccessory];
        gLog = [[NSMutableArray alloc] init];

        NSWindow *window = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(80, 80, 320, 220)
                      styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable)
                        backing:NSBackingStoreBuffered
                          defer:NO];
        ProbeDropView *view =
            [[[ProbeDropView alloc] initWithFrame:NSMakeRect(0, 0, 320, 220)] autorelease];
        [window setContentView:view];
        [view registerForDraggedTypes:[NSArray arrayWithObject:NSPasteboardTypeString]];

        NSPasteboard *dragPB = [NSPasteboard pasteboardWithName:NSPasteboardNameDrag];
        [dragPB clearContents];
        NSPasteboardItem *item = [[[NSPasteboardItem alloc] init] autorelease];
        [item setString:@"drag-probe" forType:NSPasteboardTypeString];
        [dragPB writeObjects:[NSArray arrayWithObject:item]];

        NSDraggingManager *manager = [NSDraggingManager draggingManager];
        uint32_t wid = (uint32_t)[window windowNumber];
        NSRect windowFrame = [window frame];
        CGFloat screenHeight = (CGFloat)SLDisplayPixelsHigh(SLMainDisplayID());
        int32_t eventX = (int32_t)(windowFrame.origin.x + windowFrame.size.width * 0.5);
        int32_t eventY =
            (int32_t)(screenHeight - (windowFrame.origin.y + windowFrame.size.height * 0.5));

        run_destination_case(manager, wid, 9101, eventX, eventY, NSDefaultRunLoopMode, "default");
        run_destination_case(manager, wid, 9102, eventX, eventY, NSEventTrackingRunLoopMode,
                             "tracking");

        [gLog removeAllObjects];
        ProbeDragSource *source = [[[ProbeDragSource alloc] init] autorelease];
        NSPasteboardItem *sourceItem = [[[NSPasteboardItem alloc] init] autorelease];
        [sourceItem setString:@"drag-probe" forType:NSPasteboardTypeString];
        NSDraggingItem *dragItem =
            [[[NSDraggingItem alloc] initWithPasteboardWriter:sourceItem] autorelease];
        [dragItem setDraggingFrame:NSMakeRect(0, 0, 32, 32) contents:nil];
        NSDraggingSession *session =
            [view beginDraggingSessionWithItems:[NSArray arrayWithObject:dragItem]
                                          event:nil
                                         source:source];
        check_cond("source_session_created", session != nil);
        uint32_t sourceSessionID = session ? [session _slsSessionID] : 0;
        [gLog removeAllObjects];

        SLSDragEventMessage sourceEvents[2];
        sourceEvents[0] = make_event(SLSDragEventFeedback, 0, sourceSessionID, 0, 0);
        sourceEvents[1] = make_event(SLSDragEventEnd, 0, sourceSessionID, 0, 0);
        double sourceElapsed = 0.0;
        dispatch_on_worker(manager, sourceEvents, 2, &sourceElapsed);
        NSUInteger sourceBeforePump = [gLog count];
        BOOL sourcePumped = pump_log(2, NSDefaultRunLoopMode, 1.0);
        NSString *sourceActual = [gLog componentsJoinedByString:@","];
        NSString *sourceExpected = @"moved@1,endedSource@1";

        check_cond("source_nonblocking", sourceBeforePump == 0 && sourceElapsed < 0.25);
        check_cond("source_pumped", sourcePumped);
        check_cond("source_before_pump_empty", sourceBeforePump == 0);
        check_cond("source_order_main", [sourceActual isEqualToString:sourceExpected]);
    }
    printf("FAILS=%d\n", gFails);
    printf("APPKIT-DRAGGING-MAIN-THREAD-PROBE-DONE FAILS=%d\n", gFails);
    return gFails == 0 ? 0 : 1;
}
