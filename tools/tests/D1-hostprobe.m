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

/* kVK_* from HIToolbox/Events.h: A 0x00, 1 0x12, E 0x0E, F1 0x7A, Up 0x7E. */
enum { kA = 0x00, kE = 0x0E, kOne = 0x12, kF1 = 0x7A, kUp = 0x7E };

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
