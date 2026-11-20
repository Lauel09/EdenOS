/*
 * w2-hostkeys - host-Mac ground-truth probe for gate 3.
 *
 * Posts the same physical keys the guest gate injects (a, Shift+a, Return,
 * Left arrow) into the host Mac's Quartz event stream.  Run w2-keyapp.m in
 * another process and capture its KEY lines; compare with the guest log.
 *
 * Build: clang -fobjc-arc -framework ApplicationServices -o w2-hostkeys w2-hostkeys.m
 */
#import <ApplicationServices/ApplicationServices.h>
#include <unistd.h>

static void post(CGKeyCode key, bool down, CGEventFlags flags)
{
    CGEventRef e = CGEventCreateKeyboardEvent(NULL, key, down);
    if (!e)
        return;
    CGEventSetFlags(e, flags);
    CGEventPost(kCGHIDEventTap, e);
    CFRelease(e);
}

static void tap(CGKeyCode key, CGEventFlags flags)
{
    post(key, true, flags);
    usleep(60000);
    post(key, false, flags);
    usleep(120000);
}

int main(void)
{
    /* kVK_* from HIToolbox/Events.h */
    const CGKeyCode a = 0x00, shift = 0x38, ret = 0x24, left = 0x7B;
    usleep(500000);
    tap(a, 0);
    tap(a, kCGEventFlagMaskShift);
    /* hold shift across the 'a' so the app sees Shift+a */
    post(shift, true, kCGEventFlagMaskShift);
    tap(a, kCGEventFlagMaskShift);
    post(shift, false, 0);
    tap(ret, 0);
    tap(left, 0);
    return 0;
}
