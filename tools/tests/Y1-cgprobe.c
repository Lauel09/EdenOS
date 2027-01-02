/*
 * Y1-cgprobe - host/guest ground-truth probe for the public CGEvent surface.
 * Prints deterministic lines only (no event posting, no accessibility needed).
 * Host:   clang -framework ApplicationServices -o Y1-cgprobe Y1-cgprobe.c
 * Guest:  built into the sysroot by Y1-build-cgevent.sh / Y1-cggate.sh
 */
#if defined(__edenos__) || defined(__ravynos__)
#include <CoreGraphics/CGGeometry.h>
#include <CoreGraphics/CGEvent.h>
#else
#include <ApplicationServices/ApplicationServices.h>
#endif
#include <stdio.h>

/* Apple: HIToolbox/Events.h (also checked against the SDK in Y1-kvk-gate.sh). */
#define kVK_ANSI_A 0x00
#define kVK_Return 0x24
#define kVK_LeftArrow 0x7b

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    printf("CG_SOURCE_PRIVATE=%d\n", (int)kCGEventSourceStatePrivate);
    printf("CG_SOURCE_COMBINED=%d\n", (int)kCGEventSourceStateCombinedSessionState);
    printf("CG_SOURCE_HID=%d\n", (int)kCGEventSourceStateHIDSystemState);
    printf("CG_EVENT_KEYDOWN=%d\n", (int)kCGEventKeyDown);
    printf("CG_EVENT_KEYUP=%d\n", (int)kCGEventKeyUp);
    printf("CG_KEYBOARD_KEYCODE_FIELD=%d\n", (int)kCGKeyboardEventKeycode);
    printf("CG_KBD_A=%d\n", (int)kVK_ANSI_A);
    printf("CG_KBD_RETURN=%d\n", (int)kVK_Return);
    printf("CG_KBD_LEFT=%d\n", (int)kVK_LeftArrow);

    CGEventRef dn = CGEventCreateKeyboardEvent(NULL, kVK_ANSI_A, true);
    CGEventRef up = CGEventCreateKeyboardEvent(NULL, kVK_ANSI_A, false);
    printf("CG_CREATE_PTR=%d%d\n", dn != NULL, up != NULL);
    if (dn) {
        printf("CG_KBD_TYPE_DOWN=%d\n", (int)CGEventGetType(dn));
        printf("CG_KBD_KEYCODE=%lld\n",
               (long long)CGEventGetIntegerValueField(dn, kCGKeyboardEventKeycode));
        printf("CG_KBD_FLAGS_DOWN=0x%llx\n",
               (unsigned long long)CGEventGetFlags(dn));
        CFRelease(dn);
    }
    if (up) {
        printf("CG_KBD_TYPE_UP=%d\n", (int)CGEventGetType(up));
        printf("CG_KBD_KEYCODE_UP=%lld\n",
               (long long)CGEventGetIntegerValueField(up, kCGKeyboardEventKeycode));
        CFRelease(up);
    }

    CGEventSourceRef src = CGEventSourceCreate(kCGEventSourceStatePrivate);
    printf("CG_SRC_PRIVATE_CREATE=%d\n", src != NULL);
    if (src) {
        printf("CG_SRC_STATE_ID=%d\n", (int)CGEventSourceGetSourceStateID(src));
        printf("CG_SRC_KEYTYPE_SET=%d\n",
               CGEventSourceGetKeyboardType(src) >= 0);
        CFRelease(src);
    }
    /* Type/symbol check only: calling CGEventSourceKeyState on the host needs
       an interactive WindowServer session and blocks in this environment. */
    {
        bool (*keysym)(CGEventSourceStateID, CGKeyCode) = CGEventSourceKeyState;
        printf("CG_SRC_KEYSTATE_SYMBOL=%d\n", keysym != NULL);
    }
    return 0;
}
