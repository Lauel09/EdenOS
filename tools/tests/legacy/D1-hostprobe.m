/*
 * D1-hostprobe.m - host-Mac ground truth for WindowServer NSEvent fields.
 *
 * Ground-truth source (COMMON §0): the host Mac, via public AppKit /
 * ApplicationServices / HIToolbox API.  -[NSEvent eventWithCGEvent:] asks
 * AppKit itself to compute characters, charactersIgnoringModifiers,
 * modifierFlags and keyCode from a CG keyboard event; UCKeyTranslate carries
 * dead-key state across calls.  No private API or disassembly is involved.
 * Codepoints are printed as ASCII hex so the 7-bit guest serial console
 * cannot mangle non-ASCII text.
 *
 * Build: clang -fobjc-arc -framework AppKit -framework ApplicationServices \
 *              -framework Carbon -o D1-hostprobe D1-hostprobe.m
 */
#import <AppKit/AppKit.h>
#import <ApplicationServices/ApplicationServices.h>
#import <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static void hexstring(NSString *s)
{
    NSUInteger n = [s length];
    for (NSUInteger i = 0; i < n; i++)
        printf("%04X", (unsigned)[s characterAtIndex:i]);
    if (n == 0)
        printf("-");
}

@interface D1View : NSView
@end
@implementation D1View
- (void)keyDown:(NSEvent *)event
{
    printf("EXPECT code=0x%02x chars=", (unsigned)[event keyCode]);
    hexstring([event characters]);
    printf(" charsIg=");
    hexstring([event charactersIgnoringModifiers]);
    printf(" mods=0x%lx\n", (unsigned long)[event modifierFlags]);
    fflush(stdout);
}
- (void)keyUp:(NSEvent *)event { (void)event; }
@end

static void tap(D1View *view, CGKeyCode vk, CGEventFlags flags)
{
    CGEventRef down = CGEventCreateKeyboardEvent(NULL, vk, true);
    CGEventSetFlags(down, flags);
    [view keyDown:[NSEvent eventWithCGEvent:down]];
    CFRelease(down);
    CGEventRef up = CGEventCreateKeyboardEvent(NULL, vk, false);
    CGEventSetFlags(up, flags);
    [view keyUp:[NSEvent eventWithCGEvent:up]];
    CFRelease(up);
    usleep(20000);
}

/* kVK_* from HIToolbox/Events.h: A 0x00, C 0x08, E 0x0E, F1 0x7A, Up 0x7E. */
enum { kA = 0x00, kC = 0x08, kE = 0x0E, kOne = 0x12, kF1 = 0x7A, kUp = 0x7E };

/* D1: a modifier pressed alone is NSEventTypeFlagsChanged on Apple; asking
 * it for -characters raises NSInternalInconsistencyException.  Log only the
 * fields the flags-changed NSEvent actually carries (keyCode, modifierFlags)
 * so the guest's right-modifier key event can be compared against host truth.
 * The CGEvent flag word is set explicitly: CGEventCreateKeyboardEvent() does
 * not infer it from a right-modifier virtual keycode. */
static void flagsOnlyTap(CGKeyCode vk, CGEventFlags flags, const char *label)
{
    CGEventRef down = CGEventCreateKeyboardEvent(NULL, vk, true);
    CGEventSetFlags(down, flags);
    NSEvent *event = [NSEvent eventWithCGEvent:down];
    printf("EXPECTMOD %s code=0x%02x mods=0x%lx\n", label,
           (unsigned)[event keyCode], (unsigned long)[event modifierFlags]);
    fflush(stdout);
    CFRelease(down);
}

int main(void)
{
    @autoreleasepool {
        [NSApplication sharedApplication];
        D1View *view = [[D1View alloc] initWithFrame:NSMakeRect(0, 0, 10, 10)];

        /* Backlog 2: a, Shift+a, 1, Shift+1, Option/Cmd/Ctrl combinations.
         * Backlog 4: Caps+A, Up arrow, F1. */
        tap(view, kA, 0);
        tap(view, kA, kCGEventFlagMaskShift);
        tap(view, kOne, 0);
        tap(view, kOne, kCGEventFlagMaskShift);
        tap(view, kA, kCGEventFlagMaskAlternate);
        tap(view, kA, kCGEventFlagMaskCommand);
        tap(view, kA, kCGEventFlagMaskControl);
        tap(view, kA, kCGEventFlagMaskAlphaShift);
        tap(view, kUp, 0);
        tap(view, kF1, 0);

        /* Sprint 10 / D1 backlog 1: right modifiers.  The physical keycodes
         * come from HIToolbox/Events.h (kVK_RightOption 0x3d,
         * kVK_RightControl 0x3e); the device-independent modifier bits come
         * from AppKit via eventWithCGEvent.  ROption+E is a dead key (the
         * Level-3 compose result is probed below with UCKeyTranslate), and
         * RControl+C must carry the Control-only C0 control character. */
        tap(view, kE, kCGEventFlagMaskAlternate);      /* RAlt+E: dead key */
        tap(view, kC, kCGEventFlagMaskControl);        /* RCtrl+C */
        flagsOnlyTap(kVK_RightOption, kCGEventFlagMaskAlternate, "RALT");
        flagsOnlyTap(kVK_RightControl, kCGEventFlagMaskControl, "RCTRL");

        /* Sprint 10 / D1 backlog 2: the other E0 keys. */
        tap(view, kVK_Home, 0);
        tap(view, kVK_End, 0);
        tap(view, kVK_PageUp, 0);
        tap(view, kVK_PageDown, 0);
        tap(view, kVK_Help, 0);           /* Insert on a PC keyboard */
        tap(view, kVK_ForwardDelete, 0);  /* Delete on a PC keyboard */
        /* SDK NSEvent.h: NumericPad is "set if any key in the numeric keypad
         * is pressed", but CGEventCreateKeyboardEvent cannot infer a physical
         * keypad from a virtual keycode, so set the flag explicitly. */
        tap(view, kVK_ANSI_KeypadEnter, kCGEventFlagMaskNumericPad);
        tap(view, kVK_ANSI_KeypadDivide, kCGEventFlagMaskNumericPad);
        {
            const CGKeyCode kp[13] = {
                kVK_ANSI_Keypad0, kVK_ANSI_Keypad1, kVK_ANSI_Keypad2,
                kVK_ANSI_Keypad3, kVK_ANSI_Keypad4, kVK_ANSI_Keypad5,
                kVK_ANSI_Keypad6, kVK_ANSI_Keypad7, kVK_ANSI_Keypad8,
                kVK_ANSI_Keypad9, kVK_ANSI_KeypadDecimal,
                kVK_ANSI_KeypadMinus, kVK_ANSI_KeypadPlus };
            for (int i = 0; i < 13; i++)
                tap(view, kp[i], kCGEventFlagMaskNumericPad);
        }

        /* Sprint 10 / D1 stretch: F1-F12 (kVK_* from HIToolbox/Events.h). */
        {
            const CGKeyCode fn[12] = {
                kVK_F1, kVK_F2, kVK_F3, kVK_F4, kVK_F5, kVK_F6,
                kVK_F7, kVK_F8, kVK_F9, kVK_F10, kVK_F11, kVK_F12 };
            for (int i = 0; i < 12; i++)
                tap(view, fn[i], 0);
        }

        /* Backlog 3: dead key, Option-E then E, via public UCKeyTranslate. */
        TISInputSourceRef src = TISCopyCurrentKeyboardLayoutInputSource();
        CFDataRef data = TISGetInputSourceProperty(src,
                                                   kTISPropertyUnicodeKeyLayoutData);
        const UCKeyboardLayout *layout =
            (const UCKeyboardLayout *) CFDataGetBytePtr(data);
        UInt32 deadState = 0;
        UniChar chars[8] = {0};
        UniCharCount len = 0;
        /* Carbon modifierKeyState (optionKey>>8), not the CG flag word. */
        OSStatus rc = UCKeyTranslate(layout, kE, kUCKeyActionDown,
                                     optionKey >> 8, LMGetKbdType(), 0,
                                     &deadState, 8, &len, chars);
        printf("EXPECT code=0x0e chars=- charsIg=0065 mods=0x80000\n");
        if (rc == 0 && len == 0 && deadState != 0) {
            len = 0;
            memset(chars, 0, sizeof(chars));
            rc = UCKeyTranslate(layout, kE, kUCKeyActionDown, 0,
                                LMGetKbdType(), 0, &deadState, 8, &len,
                                chars);
            printf("DEAD hex=");
            for (UniCharCount i = 0; i < len; i++)
                printf("%04X", chars[i]);
            if (len == 0)
                printf("-");
            printf("\n");
        }
    }
    return 0;
}
