/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockInputService.m -- IOHID monitor stream for the Dock overlay.
 *
 * The fixed Dock window is click-through; pointer motion, button edges and
 * the Escape key come from the same IOHIDEventSystem monitor client the
 * legacy Dock used.  The callback is scheduled on the main run loop, so
 * events arrive on the main thread.  Each event is translated into one small
 * DockInputEvent; no drawing happens here.
 */

#import "DockInputService.h"
#import "DockSkyLight.h"
#import <IOKit/hid/IOHIDEvent.h>
#import <IOKit/hid/IOHIDEventTypes.h>
#import <IOKit/hid/IOHIDEventFieldDefs.h>
#import <IOKit/hid/IOHIDEventSystemClientPrivate.h>
#import <IOKit/hidsystem/IOHIDEventSystemClient.h>
#import <pthread.h>
#import <math.h>
#import <string.h>

@implementation DockInputEvent
@end

@interface DockInputService () {
    IOHIDEventSystemClientRef _hid;
    pthread_mutex_t _lock;
    DockPoint _cursorPx;     /* display-local backing pixels */
    uint32_t _dispW;
    uint32_t _dispH;
    uint32_t _prevButtons;
    uint64_t _senders[4];
    uint32_t _senderMasks[4];
    int _senderCount;
    uint32_t _ctrlLeft;
    uint32_t _ctrlRight;
    BOOL _running;
}
- (void)handleHIDEvent:(IOHIDEventRef)event;
@end

static void dock_input_hid_callback(void *target, void *refcon, void *sender, IOHIDEventRef event) {
    (void)refcon;
    (void)sender;
    if (target == NULL || event == NULL) {
        return;
    }
    DockInputService *svc = (__bridge DockInputService *)target;
    [svc handleHIDEvent:event];
}

@implementation DockInputService

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        pthread_mutex_init(&_lock, NULL);
        _cursorPx.x = 0;
        _cursorPx.y = 0;
    }
    return self;
}

- (void)start {
    if (_running) {
        return;
    }
    _running = YES;
    DockDisplayInfo *d = [DockSkyLight mainDisplayInfo];
    if (d != nil) {
        _dispW = (uint32_t)llround(d.pixelWidth);
        _dispH = (uint32_t)llround(d.pixelHeight);
    }
    _prevButtons = 0;
    _senderCount = 0;
    _ctrlLeft = 0;
    _ctrlRight = 0;

    /* Seed the cached pointer position from the compositor. */
    ca_msg_desktop_ctrl_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    if ([DockSkyLight desktopQuery:&rep] == 0) {
        pthread_mutex_lock(&_lock);
        _cursorPx.x = rep.cursor_x;
        _cursorPx.y = rep.cursor_y;
        pthread_mutex_unlock(&_lock);
    }

    _hid = IOHIDEventSystemClientCreateWithType(kCFAllocatorDefault,
                                                kIOHIDEventSystemClientTypeMonitor, NULL);
    if (_hid != NULL) {
        IOHIDEventSystemClientRegisterEventCallback(_hid, dock_input_hid_callback,
                                                    (__bridge void *)self, NULL);
        IOHIDEventSystemClientScheduleWithRunLoop(_hid, CFRunLoopGetMain(),
                                                  kCFRunLoopDefaultMode);
    }
}

- (void)stop {
    if (!_running) {
        return;
    }
    _running = NO;
    if (_hid != NULL) {
        IOHIDEventSystemClientUnregisterEventCallback(_hid, dock_input_hid_callback,
                                                      (__bridge void *)self, NULL);
        IOHIDEventSystemClientUnscheduleWithRunLoop(_hid, CFRunLoopGetMain(),
                                                    kCFRunLoopDefaultMode);
        CFRelease(_hid);
        _hid = NULL;
    }
}

- (DockPoint)cursorPositionPx {
    pthread_mutex_lock(&_lock);
    DockPoint p = _cursorPx;
    pthread_mutex_unlock(&_lock);
    return p;
}

- (void)setResizeCursorMode:(int32_t)mode {
    (void)[DockSkyLight setCursorShape:(uint32_t)mode];
}

/* ---- Event translation --------------------------------------------------- */

- (uint32_t)combineButtonsForSender:(uint64_t)sid mask:(uint32_t)mask {
    int idx = -1;
    for (int i = 0; i < _senderCount; i++) {
        if (_senders[i] == sid) {
            idx = i;
            break;
        }
    }
    if (idx < 0) {
        if (_senderCount < 4) {
            idx = _senderCount++;
        } else {
            idx = 0;
        }
        _senders[idx] = sid;
    }
    _senderMasks[idx] = mask;
    uint32_t combined = 0;
    for (int i = 0; i < _senderCount; i++) {
        combined |= _senderMasks[i];
    }
    return combined;
}

/* Display-local pixel point from an IOHID pointer event.  Returns NO when the
 * event carries no absolute coordinates (button-only SYN packets) and the
 * cached/queried cursor must be used instead. */
- (BOOL)pointForEvent:(IOHIDEventRef)event buttonChanged:(BOOL)buttonChanged
                    x:(double *)outX y:(double *)outY {
    double rx = IOHIDEventGetDoubleValue(event, kIOHIDEventFieldPointerX);
    double ry = IOHIDEventGetDoubleValue(event, kIOHIDEventFieldPointerY);
    int absolute = (IOHIDEventGetEventFlags(event) & kIOHIDEventOptionIsAbsolute) != 0;
    if (!absolute) {
        return NO;
    }
    uint32_t maxX = (_dispW > 1) ? (_dispW - 1) : 0;
    uint32_t maxY = (_dispH > 1) ? (_dispH - 1) : 0;
    pthread_mutex_lock(&_lock);
    double liveX = _cursorPx.x;
    double liveY = _cursorPx.y;
    pthread_mutex_unlock(&_lock);
    if (rx == 0.0 && ry == 0.0 && buttonChanged && (liveX > 8 || liveY > 8)) {
        return NO;
    }
    double x = round(rx * (double)maxX);
    double y = round(ry * (double)maxY);
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x > (double)maxX) x = (double)maxX;
    if (y > (double)maxY) y = (double)maxY;
    *outX = x;
    *outY = y;
    return YES;
}

- (void)resolvePointForEvent:(IOHIDEventRef)event buttonChanged:(BOOL)buttonChanged
                           x:(double *)outX y:(double *)outY {
    double x = 0, y = 0;
    if (![self pointForEvent:event buttonChanged:buttonChanged x:&x y:&y]) {
        ca_msg_desktop_ctrl_rep_t rep;
        memset(&rep, 0, sizeof(rep));
        if ([DockSkyLight desktopQuery:&rep] == 0) {
            x = rep.cursor_x;
            y = rep.cursor_y;
        } else {
            pthread_mutex_lock(&_lock);
            x = _cursorPx.x;
            y = _cursorPx.y;
            pthread_mutex_unlock(&_lock);
        }
    }
    pthread_mutex_lock(&_lock);
    _cursorPx.x = x;
    _cursorPx.y = y;
    pthread_mutex_unlock(&_lock);
    *outX = x;
    *outY = y;
}

- (void)emitKind:(int32_t)kind x:(double)x y:(double)y buttons:(uint32_t)buttons {
    if (self.handler == nil) {
        return;
    }
    DockInputEvent *ev = [[DockInputEvent alloc] init];
    ev.kind = kind;
    ev.xPx = x;
    ev.yPx = y;
    ev.buttons = buttons;
    ev.controlDown = (_ctrlLeft != 0 || _ctrlRight != 0);
    self.handler(ev);
}

- (void)handleHIDEvent:(IOHIDEventRef)event {
    if (!_running || event == NULL) {
        return;
    }
    uint32_t etype = (uint32_t)IOHIDEventGetType(event);

    if (etype == kIOHIDEventTypeKeyboard) {
        int64_t usage = IOHIDEventGetIntegerValue(event, kIOHIDEventFieldKeyboardUsage);
        int64_t down = IOHIDEventGetIntegerValue(event, kIOHIDEventFieldKeyboardDown);
        if (usage == 0xE0) { /* left control */
            _ctrlLeft = (down != 0) ? 1 : 0;
            return;
        }
        if (usage == 0xE4) { /* right control */
            _ctrlRight = (down != 0) ? 1 : 0;
            return;
        }
        if (usage == 0x29 && down != 0) { /* Escape */
            if (self.handler != nil) {
                DockInputEvent *ev = [[DockInputEvent alloc] init];
                ev.kind = DOCK_INPUT_KEY_DOWN;
                ev.keyCode = DOCK_KEY_ESCAPE;
                self.handler(ev);
            }
        }
        return;
    }

    if (etype != kIOHIDEventTypePointer) {
        return;
    }

    uint32_t btn = (uint32_t)IOHIDEventGetIntegerValue(event, kIOHIDEventFieldPointerButtonMask);
    uint64_t sid = IOHIDEventGetSenderID(event);
    uint32_t prev = _prevButtons;
    uint32_t combined = [self combineButtonsForSender:sid mask:btn];
    BOOL leftDown = (combined & 1u) && !(prev & 1u);
    BOOL leftUp = !(combined & 1u) && (prev & 1u);
    BOOL rightDown = (combined & 2u) && !(prev & 2u);
    BOOL rightUp = !(combined & 2u) && (prev & 2u);
    uint32_t otherNow = combined & ~3u;
    uint32_t otherPrev = prev & ~3u;
    BOOL otherDown = (otherNow != 0) && (otherPrev == 0);
    BOOL otherUp = (otherNow == 0) && (otherPrev != 0);
    BOOL changed = (combined != prev);
    _prevButtons = combined;

    double x = 0, y = 0;
    [self resolvePointForEvent:event buttonChanged:changed x:&x y:&y];

    if (rightDown) {
        [self emitKind:DOCK_INPUT_RIGHT_DOWN x:x y:y buttons:combined];
        return;
    }
    if (rightUp) {
        [self emitKind:DOCK_INPUT_RIGHT_UP x:x y:y buttons:combined];
        return;
    }
    if (leftDown) {
        [self emitKind:DOCK_INPUT_LEFT_DOWN x:x y:y buttons:combined];
        return;
    }
    if (leftUp) {
        [self emitKind:DOCK_INPUT_LEFT_UP x:x y:y buttons:combined];
        return;
    }
    if (otherDown) {
        [self emitKind:DOCK_INPUT_OTHER_DOWN x:x y:y buttons:combined];
        return;
    }
    if (otherUp) {
        [self emitKind:DOCK_INPUT_OTHER_UP x:x y:y buttons:combined];
        return;
    }
    if (changed) {
        return;
    }
    /* Pure pointer motion.  Prefer the event's own absolute coordinates; the
     * resolved point already falls back to the compositor cursor. */
    [self emitKind:DOCK_INPUT_POINTER_MOVE x:x y:y buttons:combined];
}

@end
