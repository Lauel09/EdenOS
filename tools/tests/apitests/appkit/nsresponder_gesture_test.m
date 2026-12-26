/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * nsresponder_gesture_test.m -- Strictly macOS-clean differential parity test
 * for APPKIT-nsresponder-gesture (APP-VSCODIUM-8, slice 2):
 *   - Verifies NSResponder declares and implements all six gesture responders:
 *     swipeWithEvent:, magnifyWithEvent:, rotateWithEvent:,
 *     beginGestureWithEvent:, endGestureWithEvent:, smartMagnifyWithEvent:
 *   - Verifies method presence on NSResponder and NSView (class_getInstanceMethod)
 *     and ObjC type encoding ("v24@0:8@16")
 *   - Verifies default implementation forwards the event to nextResponder
 *     (2-node and 3-node chains), handles nil nextResponder cleanly, and
 *     respects subclass overrides that do not call super.
 */

#import <AppKit/AppKit.h>
#import <objc/message.h>
#import <objc/runtime.h>
#import <stdio.h>
#import <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_bool(const char *key, int cond) {
    g_checks++;
    if (cond) {
        printf("CHECK %s: PASS\n", key);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL\n", key);
        fprintf(stderr, "FAIL %s\n", key);
    }
}

@interface RecordingGestureResponder : NSResponder
@property (nonatomic, assign) int swipeCount;
@property (nonatomic, assign) int magnifyCount;
@property (nonatomic, assign) int rotateCount;
@property (nonatomic, assign) int beginGestureCount;
@property (nonatomic, assign) int endGestureCount;
@property (nonatomic, assign) int smartMagnifyCount;
@property (nonatomic, strong) NSEvent *lastEvent;
@end

@implementation RecordingGestureResponder
- (void)swipeWithEvent:(NSEvent *)event {
    self.swipeCount++;
    self.lastEvent = event;
}
- (void)magnifyWithEvent:(NSEvent *)event {
    self.magnifyCount++;
    self.lastEvent = event;
}
- (void)rotateWithEvent:(NSEvent *)event {
    self.rotateCount++;
    self.lastEvent = event;
}
- (void)beginGestureWithEvent:(NSEvent *)event {
    self.beginGestureCount++;
    self.lastEvent = event;
}
- (void)endGestureWithEvent:(NSEvent *)event {
    self.endGestureCount++;
    self.lastEvent = event;
}
- (void)smartMagnifyWithEvent:(NSEvent *)event {
    self.smartMagnifyCount++;
    self.lastEvent = event;
}
@end

@interface ConsumingSwipeResponder : NSResponder
@property (nonatomic, assign) int handledCount;
@end

@implementation ConsumingSwipeResponder
- (void)swipeWithEvent:(NSEvent *)event {
    (void)event;
    self.handledCount++;
}
@end

static int invoke_gesture_safely(NSResponder *target, SEL sel, NSEvent *ev) {
    if (![target respondsToSelector:sel])
        return 0;
    @try {
        ((void (*)(id, SEL, NSEvent *))objc_msgSend)(target, sel, ev);
        return 1;
    } @catch (NSException *ex) {
        fprintf(stderr, "EXCEPTION %s: %s\n", sel_getName(sel), [[ex reason] UTF8String]);
        return 0;
    }
}

int main(void) {
    @autoreleasepool {
        const struct {
            const char *tag;
            const char *sel_name;
        } gestures[] = {
            {"swipe", "swipeWithEvent:"},
            {"magnify", "magnifyWithEvent:"},
            {"rotate", "rotateWithEvent:"},
            {"begin_gesture", "beginGestureWithEvent:"},
            {"end_gesture", "endGestureWithEvent:"},
            {"smart_magnify", "smartMagnifyWithEvent:"},
        };

        NSEvent *ev = [NSEvent otherEventWithType:NSEventTypeApplicationDefined
                                         location:NSZeroPoint
                                    modifierFlags:0
                                        timestamp:0
                                     windowNumber:0
                                          context:nil
                                          subtype:0
                                            data1:42
                                            data2:99];
        check_bool("test_event_created", ev != nil);

        NSResponder *first = [[NSResponder alloc] init];
        RecordingGestureResponder *second = [[RecordingGestureResponder alloc] init];
        [first setNextResponder:second];

        NSResponder *solo = [[NSResponder alloc] init];

        for (size_t i = 0; i < sizeof(gestures) / sizeof(gestures[0]); i++) {
            SEL sel = sel_registerName(gestures[i].sel_name);
            Method m_resp = class_getInstanceMethod([NSResponder class], sel);
            Method m_view = class_getInstanceMethod([NSView class], sel);
            const char *enc = m_resp ? method_getTypeEncoding(m_resp) : NULL;

            char kbuf[96];
            snprintf(kbuf, sizeof(kbuf), "%s_responds", gestures[i].tag);
            check_bool(kbuf, [NSResponder instancesRespondToSelector:sel] ? 1 : 0);

            snprintf(kbuf, sizeof(kbuf), "%s_resp_method", gestures[i].tag);
            check_bool(kbuf, m_resp != NULL);

            snprintf(kbuf, sizeof(kbuf), "%s_view_method", gestures[i].tag);
            check_bool(kbuf, m_view != NULL);

            snprintf(kbuf, sizeof(kbuf), "%s_type_encoding", gestures[i].tag);
            check_bool(kbuf, enc != NULL && strcmp(enc, "v24@0:8@16") == 0);

            second.lastEvent = nil;
            int fwd_ok = invoke_gesture_safely(first, sel, ev);
            int got_count = 0;
            switch (i) {
            case 0:
                got_count = second.swipeCount;
                break;
            case 1:
                got_count = second.magnifyCount;
                break;
            case 2:
                got_count = second.rotateCount;
                break;
            case 3:
                got_count = second.beginGestureCount;
                break;
            case 4:
                got_count = second.endGestureCount;
                break;
            case 5:
                got_count = second.smartMagnifyCount;
                break;
            }

            snprintf(kbuf, sizeof(kbuf), "%s_forwards_to_next", gestures[i].tag);
            check_bool(kbuf, fwd_ok && got_count == 1 && second.lastEvent == ev);

            snprintf(kbuf, sizeof(kbuf), "%s_nil_next_safe", gestures[i].tag);
            check_bool(kbuf, invoke_gesture_safely(solo, sel, ev));
        }

        /* 3-node transitive forwarding chain: n1 -> n2 -> n3 */
        NSResponder *n1 = [[NSResponder alloc] init];
        NSResponder *n2 = [[NSResponder alloc] init];
        RecordingGestureResponder *n3 = [[RecordingGestureResponder alloc] init];
        [n1 setNextResponder:n2];
        [n2 setNextResponder:n3];
        int chain_ok = invoke_gesture_safely(n1, @selector(swipeWithEvent:), ev);
        check_bool("swipe_three_node_chain", chain_ok && n3.swipeCount == 1 && n3.lastEvent == ev);

        /* Subclass override without super stops forwarding */
        ConsumingSwipeResponder *consumer = [[ConsumingSwipeResponder alloc] init];
        RecordingGestureResponder *after = [[RecordingGestureResponder alloc] init];
        [consumer setNextResponder:after];
        int consume_ok = invoke_gesture_safely(consumer, @selector(swipeWithEvent:), ev);
        check_bool("swipe_override_stops_chain",
                   consume_ok && consumer.handledCount == 1 && after.swipeCount == 0);

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("APPKIT-NSRESPONDER-GESTURE-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
