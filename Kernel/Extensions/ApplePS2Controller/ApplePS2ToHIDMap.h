/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 */

/*
 * HID usages for the key codes of applePS2ParseScanCode(), from the USB HID
 * Usage Tables: page 0x07 (keyboard) and, for the volume keys, page 0x0C
 * (consumer).  Zero means the key has no usage on that page.
 */

#ifndef _APPLEPS2TOHIDMAP_H
#define _APPLEPS2TOHIDMAP_H

#include <IOKit/hid/IOHIDUsageTables.h>

#define K(name) kHIDUsage_Keyboard##name
#define P(name) kHIDUsage_Keypad##name

static const UInt8 PS2ToHIDMap[0x80] =
{
    /* 00 */ 0, K(Escape), K(1), K(2), K(3), K(4), K(5), K(6),
    /* 08 */ K(7), K(8), K(9), K(0), K(Hyphen), K(EqualSign), K(DeleteOrBackspace), K(Tab),
    /* 10 */ K(Q), K(W), K(E), K(R), K(T), K(Y), K(U), K(I),
    /* 18 */ K(O), K(P), K(OpenBracket), K(CloseBracket), K(ReturnOrEnter), K(LeftControl), K(A), K(S),
    /* 20 */ K(D), K(F), K(G), K(H), K(J), K(K), K(L), K(Semicolon),
    /* 28 */ K(Quote), K(GraveAccentAndTilde), K(LeftShift), K(Backslash), K(Z), K(X), K(C), K(V),
    /* 30 */ K(B), K(N), K(M), K(Comma), K(Period), K(Slash), K(RightShift), P(Asterisk),
    /* 38 */ K(LeftAlt), K(Spacebar), K(CapsLock), K(F1), K(F2), K(F3), K(F4), K(F5),
    /* 40 */ K(F6), K(F7), K(F8), K(F9), K(F10), P(NumLock), K(ScrollLock), P(7),
    /* 48 */ P(8), P(9), P(Hyphen), P(4), P(5), P(6), P(Plus), P(1),
    /* 50 */ P(2), P(3), P(0), P(Period), 0, 0, K(NonUSBackslash), K(F11),
    /* 58 */ K(F12), 0, 0, 0, 0, 0, 0, 0,
    /* 60 */ K(RightControl), K(RightAlt), P(Enter), P(Slash), K(UpArrow), K(DownArrow), K(LeftArrow), K(RightArrow),
    /* 68 */ K(Insert), K(DeleteForward), K(PageUp), K(PageDown), K(Home), K(End), K(PrintScreen), K(Pause),
    /* 70 */ K(LeftGUI), K(RightGUI), K(Application), 0, 0, 0, 0, 0,
    /* 78 */ 0, 0, 0, 0, 0, 0, 0, 0
};

#undef K
#undef P

static inline UInt16 applePS2ConsumerUsage(UInt8 keyCode)
{
    switch (keyCode) {
    case 0x7d: return kHIDUsage_Csmr_VolumeIncrement;
    case 0x7e: return kHIDUsage_Csmr_VolumeDecrement;
    case 0x7f: return kHIDUsage_Csmr_Mute;
    default:   return 0;
    }
}

#endif /* !_APPLEPS2TOHIDMAP_H */
