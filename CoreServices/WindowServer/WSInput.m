/*
 * Copyright (C) 2022-2024 Zoe Knox <zoe@pixin.net>
 * 
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 */

#include <mach/mach.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>
#include <stdio.h>
#import "common.h"
#include "a14trace.h"
#include "wsrawlog.h"
#import "message.h"
#import "WSInput.h"
/* D1: real libxkbcommon 1.6.0 (MIT) compiled in.  The shared gate helpers
 * (w1-build-ws.sh, bmake windowserver) link the stub archive unconditionally,
 * so embedding the implementation here is the only way every build path gets
 * Apple-faithful key translation. */
#include "libxkbcommon/ravyn-xkb-impl.h"

double clipTo(double val, double min, double max) {
    if(val < min) val = min;
    else if(val > max) val = max;
    return val;
}

/* Apple key-repeat defaults.  Ground truth, in order:
 *   Apple: IOHIDFamily/IOHIDSystem/IOHIDSystem.cpp uses
 *          EV_DEFAULTINITIALREPEAT and EV_DEFAULTKEYREPEAT for the
 *          HIDInitialKeyRepeat / HIDKeyRepeat parameters.
 *   host probe: NXKeyRepeatThreshold()=0.500000 s,
 *               NXKeyRepeatInterval()=0.083333 s (1/12 s) on this Mac.
 * Never invent a faster rate to hide an input-delivery bug. */
#define Z1_INITIAL_REPEAT_DELAY 0.500000
#define Z1_KEY_REPEAT_INTERVAL  (1.0 / 12.0)

/* NSScrollWheel is NSEventTypeScrollWheel = 22 on Apple (SDK NSEvent.h; host
 * probe: CG scroll event -> NSEvent type 22).  The private SDK's installed
 * AppKit/NSEvent.h still carries the old ravyn value 18, and COMMON forbids
 * editing the built SDK, so keep the Apple value local until AppKit headers
 * are refreshed.  Frameworks/AppKit/NSEvent.subproj/NSEvent.h is fixed. */
#define A2_NS_SCROLL_WHEEL 22u

/* Modifier keys do not autorepeat on macOS; they emit flags-changed events.
 * evdev codes come from linux/input-event-codes.h. */
static inline void utf16_to_utf8(unichar ch, char *buf) {
    /* D1: all the keys routed here are in the U+F7xx private-use range,
     * so a 3-byte UTF-8 sequence suffices.  Encode the low 12 bits as
     * (ch >> 6) & 0x3F and ch & 0x3F: the old shortcut OR-ed ch & 0xC0
     * into the second byte, which produced an invalid continuation byte
     * (0xDC..0xDF) for F740-F747 and friends (e.g. NSHelpFunctionKey
     * F746), so AppKit saw an empty `characters` string. */
    if((ch & 0xFF00) != 0xF700)
        NSLog(@"ERROR: Function key code %04x not in F7XX range!", ch);
    if(buf == NULL)
        return;
    buf[0] = 0xEF;
    buf[1] = (0x80 | ((ch >> 6) & 0x3F)) & 0xFF;
    buf[2] = (0x80 | (ch & 0x3F)) & 0xFF;
}

static BOOL z1_is_modifier_evdev(uint32_t evdev) {
    switch(evdev) {
        case 0x2a: case 0x36: /* L/R Shift */
        case 0x1d: case 0x61: case 0x9d: /* L/R Control (PS/2 E0 1D -> 0x9d) */
        case 0x38: case 0x64: case 0xb8: /* L/R Alt (PS/2 E0 38 -> 0xb8) */
        case 0x3a:            /* Caps Lock */
        case 0x5b: case 0x5c: /* L/R Meta (PS/2 set-1 scancode path) */
        case 0x7d: case 0x7e: /* L/R Meta (Linux evdev KEY_LEFT/RIGHTMETA) */
            return YES;
        default:
            return NO;
    }
}

static BOOL z1_is_numpad_evdev(uint32_t evdev) {
    /* D1: the guest reports raw set-1 codes, where keypad digits/operators
     * are 0x37 (kp*) and 0x47..0x54.  The old Linux-evdev range 0x4f..0x61
     * also covered F11 (0x57) and F12 (0x58), giving those function keys a
     * spurious NSEventModifierFlagNumericPad (host probe: 0x800000 only). */
    /* E0 keypad Enter (0x9c) and Divide (0xb5) are keypad keys too; Apple
     * sets NSEventModifierFlagNumericPad for any keypad key (SDK NSEvent.h). */
    return evdev == 0x37 || (evdev >= 0x47 && evdev <= 0x54) ||
           evdev == 0x9c || evdev == 0xb5;
}

/* D1: ps2.c's ps2_set1_to_evdev() exposes raw set-1 (E0-prefixed) codes for
 * extended keys, not Linux evdev codes.  XKB keycodes are evdev+8 in the
 * compiled-in US keymap, so every E0 key must be normalised before it updates
 * xkb_state; otherwise right Alt never asserts ISO_Level3_Shift (level 3) and
 * right Control never asserts XKB's Control modifier.  The evdev values below
 * are the keycode-8 aliases in C9_US_KEYMAP (SDK: linux/input-event-codes.h;
 * keymap: CoreServices/WindowServer/libxkbcommon/include/xkbcommon/
 * ravyn-us-keymap.h).  Physical kVK_* values stay in w2_evdev_to_kvk. */
static uint32_t z1_xkb_evdev(uint32_t evdev) {
    switch(evdev) {
        case 0x5b: return 0x7d; /* E0 5B -> KEY_LEFTMETA (LWIN 133) */
        case 0x5c: return 0x7e; /* E0 5C -> KEY_RIGHTMETA (RWIN 134) */
        case 0x9c: return 0x60; /* E0 1C -> KEY_KPENTER (KPEN 104) */
        case 0x9d: return 0x61; /* E0 1D -> KEY_RIGHTCTRL (RCTL 105) */
        case 0xb5: return 0x62; /* E0 35 -> KEY_KPSLASH (KPDV 106) */
        case 0xb8: return 0x64; /* E0 38 -> KEY_RIGHTALT (RALT 108) */
        case 0xc7: return 0x66; /* E0 47 -> KEY_HOME (HOME 110) */
        case 0xc8: return 0x67; /* E0 48 -> KEY_UP (UP 111) */
        case 0xc9: return 0x68; /* E0 49 -> KEY_PAGEUP (PGUP 112) */
        case 0xcb: return 0x69; /* E0 4B -> KEY_LEFT (LEFT 113) */
        case 0xcd: return 0x6a; /* E0 4D -> KEY_RIGHT (RGHT 114) */
        case 0xcf: return 0x6b; /* E0 4F -> KEY_END (END 115) */
        case 0xd0: return 0x6c; /* E0 50 -> KEY_DOWN (DOWN 116) */
        case 0xd1: return 0x6d; /* E0 51 -> KEY_PAGEDOWN (PGDN 117) */
        case 0xd2: return 0x6e; /* E0 52 -> KEY_INSERT (INS 118) */
        case 0xd3: return 0x6f; /* E0 53 -> KEY_DELETE (DELE 119) */
        default:   return evdev;
    }
}

/*
 * C9: keycode -> keysym/UTF-8 now comes from the real, vendored libxkbcommon
 * (1.6.0, MIT) instead of a private evdev->character table.  The compiled-in
 * US keymap (ravyn-us-keymap.h) has Level3/Level4 entries captured from the
 * host Mac with the public UCKeyTranslate API, and ravyn-us-compose.h carries
 * the host's dead-key composition results.  Apple's WindowServer maps key
 * codes with UCKeyTranslate/UCKeyMap; this is our Apple-faithful equivalent.
 * Ground truth: host probe tools/tests/C9-apple-levels.txt and
 * C9-apple-compose.txt; SDK HIToolbox/Events.h for kVK_*.
 */

static unichar translateKeySym(xkb_keysym_t keysym) {
     switch(keysym) {
        case XKB_KEY_Home:
        case XKB_KEY_KP_Home: return NSHomeFunctionKey;
        case XKB_KEY_Left:
        case XKB_KEY_KP_Left: return NSLeftArrowFunctionKey;
        case XKB_KEY_Up:
        case XKB_KEY_KP_Up: return NSUpArrowFunctionKey;
        case XKB_KEY_Right:
        case XKB_KEY_KP_Right: return NSRightArrowFunctionKey;
        case XKB_KEY_Down:
        case XKB_KEY_KP_Down: return NSDownArrowFunctionKey;
        case XKB_KEY_Page_Up:
        case XKB_KEY_KP_Page_Up: return NSPageUpFunctionKey;
        case XKB_KEY_Page_Down:
        case XKB_KEY_KP_Page_Down: return NSPageDownFunctionKey;
        case XKB_KEY_End:
        case XKB_KEY_KP_End: return NSEndFunctionKey;
        case XKB_KEY_Begin:
        case XKB_KEY_KP_Begin: return NSHomeFunctionKey;
        case XKB_KEY_Delete:
        case XKB_KEY_KP_Delete: return NSDeleteFunctionKey;
        /* D1: Apple's kVK_Help (the PC Insert position) is reported as
         * NSHelpFunctionKey, F746, not NSInsertFunctionKey (host probe
         * tools/tests/D1-hostprobe.m; SDK AppKit/NSEvent.h). */
        case XKB_KEY_Insert:
        case XKB_KEY_KP_Insert: return NSHelpFunctionKey;
        case XKB_KEY_F1: return NSF1FunctionKey;
        case XKB_KEY_F2: return NSF2FunctionKey;
        case XKB_KEY_F3: return NSF3FunctionKey;
        case XKB_KEY_F4: return NSF4FunctionKey;
        case XKB_KEY_F5: return NSF5FunctionKey;
        case XKB_KEY_F6: return NSF6FunctionKey;
        case XKB_KEY_F7: return NSF7FunctionKey;
        case XKB_KEY_F8: return NSF8FunctionKey;
        case XKB_KEY_F9: return NSF9FunctionKey;
        case XKB_KEY_F10: return NSF10FunctionKey;
        case XKB_KEY_F11: return NSF11FunctionKey;
        case XKB_KEY_F12: return NSF12FunctionKey;
        case XKB_KEY_F13: return NSF13FunctionKey;
        case XKB_KEY_F14: return NSF14FunctionKey;
        case XKB_KEY_F15: return NSF15FunctionKey;
        case XKB_KEY_F16: return NSF16FunctionKey;
        case XKB_KEY_F17: return NSF17FunctionKey;
        case XKB_KEY_F18: return NSF18FunctionKey;
        case XKB_KEY_F19: return NSF19FunctionKey;
        case XKB_KEY_F20: return NSF20FunctionKey;
        case XKB_KEY_F21: return NSF21FunctionKey;
        case XKB_KEY_F22: return NSF22FunctionKey;
        case XKB_KEY_F23: return NSF23FunctionKey;
        case XKB_KEY_F24: return NSF24FunctionKey;
        case XKB_KEY_F25: return NSF25FunctionKey;
        case XKB_KEY_F26: return NSF26FunctionKey;
        case XKB_KEY_F27: return NSF27FunctionKey;
        case XKB_KEY_F28: return NSF28FunctionKey;
        case XKB_KEY_F29: return NSF29FunctionKey;
        case XKB_KEY_F30: return NSF30FunctionKey;
        case XKB_KEY_F31: return NSF31FunctionKey;
        case XKB_KEY_F32: return NSF32FunctionKey;
        case XKB_KEY_F33: return NSF33FunctionKey;
        case XKB_KEY_F34: return NSF34FunctionKey;
        case XKB_KEY_F35: return NSF35FunctionKey;
        default: return 0;   /* printable keys come from xkbcommon UTF-8 */
    }
}

/* Fill `buf` with the UTF-8 characters for this key from the real XKB state.
 * Dead keys are resolved through the compose table (Apple: UCKeyTranslate
 * dead-key state); keypad/function keys map to AppKit's F7xx unichars. */
static size_t c9_key_utf8(struct xkb_state *state,
                          struct xkb_compose_state *compose,
                          xkb_keycode_t keycode, char *buf, size_t cap) {
    if(cap == 0) return 0;
    xkb_keysym_t sym = xkb_state_key_get_one_sym(state, keycode);
    if(compose && sym != XKB_KEY_NoSymbol) {
        xkb_compose_state_feed(compose, sym);
        enum xkb_compose_status st = xkb_compose_state_get_status(compose);
        if(st == XKB_COMPOSE_COMPOSED) {
            size_t n = xkb_compose_state_get_utf8(compose, buf, cap);
            xkb_compose_state_reset(compose);
            return n;
        }
        if(st == XKB_COMPOSE_CANCELLED)
            xkb_compose_state_reset(compose);
    }
    /* D1: function keys must use AppKit's F7xx unichar even when xkbcommon
     * gives the keysym a printable UTF-8 form (XKB_KEY_Delete has U+007F).
     * Apple's NSEvent.characters for arrow/Home/End/Insert/Delete is the
     * F7xx constant (host probe tools/tests/D1-hostprobe.m). */
    unichar ch = translateKeySym(sym);
    if(ch != 0 && cap >= 4) {
        utf16_to_utf8(ch, buf);
        buf[3] = 0;
        return 3;
    }
    /* Apple's keypad Enter (kVK_ANSI_KeypadEnter 0x4c) produces U+0003 in
     * NSEvent.characters; xkbcommon's KP_Enter gives U+000D.  Host probe:
     * tools/tests/D1-hostprobe.m EXPECT code=0x4c chars=0003. */
    if(sym == XKB_KEY_KP_Enter && cap >= 2) {
        buf[0] = 0x03; buf[1] = 0;
        return 1;
    }
    return xkb_state_key_get_utf8(state, keycode, buf, cap);
}


@implementation WSInput

-init {
    fprintf(stderr, "A14WS N1 WSInput init enter\n"); fflush(stderr);
    udev = udev_new();
    li = libinput_udev_create_context(&interface, NULL, udev);
    libinput_udev_assign_seat(li, "seat0");
    fprintf(stderr, "A14WS N2 udev=%p li=%p\n", (void *)udev, (void *)li); fflush(stderr);

    /* The US keymap is compiled in: no /usr/share/X11 include root exists in
     * the guest, and xkb_context_new() returns NULL if the default path is
     * missing (src/context.c).  NO_DEFAULT_INCLUDES is the Apple-faithful
     * choice here - it keeps WS independent of X11 data files at runtime. */
    xkbCtx = xkb_context_new(XKB_CONTEXT_NO_DEFAULT_INCLUDES);
    fprintf(stderr, "A14WS N3 xkbCtx=%p\n", (void *)xkbCtx); fflush(stderr);
    if(!xkbCtx) {
        NSLog(@"C9: FATAL no xkb context");
        return self;
    }
    xkb_state = xkb_state_unmodified = NULL;
    xkb_keymap = NULL;
    xkbComposeTable = NULL;
    xkbCompose = NULL;
    [self setKeymap];
    fprintf(stderr, "A14WS N4 setKeymap done keymap=%p\n", (void *)xkb_keymap); fflush(stderr);
    /* Dead keys: host-US compose sequences compiled from the public
     * UCKeyTranslate probe; no /usr/share/X11 data is needed in the guest. */
    xkbComposeTable = xkb_compose_table_new_from_buffer(xkbCtx,
        C9_US_COMPOSE, strlen(C9_US_COMPOSE), "en_US.UTF-8",
        XKB_COMPOSE_FORMAT_TEXT_V1, XKB_COMPOSE_COMPILE_NO_FLAGS);
    if(xkbComposeTable)
        xkbCompose = xkb_compose_state_new(xkbComposeTable,
                                           XKB_COMPOSE_STATE_NO_FLAGS);
    else
        NSLog(@"C9: no compose table; dead keys unavailable");
    fprintf(stderr, "A14WS N5 compose done table=%p state=%p\n",
            (void *)xkbComposeTable, (void *)xkbCompose); fflush(stderr);

    pthread_mutex_init(&repeatLock, NULL);
    repeatKey.evdev = 0;
    repeatGeneration = 0;
    currentMods = 0;
    z1Mods = 0;

    fprintf(stderr, "A14WS N6 WSInput init done\n"); fflush(stderr);
    return self;
}

-(void)dealloc {
    pthread_mutex_lock(&repeatLock);
    repeatKey.evdev = 0;
    repeatGeneration++;
    pthread_mutex_unlock(&repeatLock);
    pthread_mutex_destroy(&repeatLock);
    xkb_keymap_unref(xkb_keymap);
    xkb_state_unref(xkb_state);
    xkb_state_unref(xkb_state_unmodified);
    if(xkbCompose) xkb_compose_state_unref(xkbCompose);
    if(xkbComposeTable) xkb_compose_table_unref(xkbComposeTable);
    xkb_context_unref(xkbCtx);
    libinput_unref(li);
    udev_unref(udev);
}

-(void)run:(id)target {
    struct libinput_event *event = NULL;

    if(li == NULL)
        return;
    libinput_dispatch(li);
    while((event = libinput_get_event(li)) != NULL) {
        [self processEvent:event target:target];
        libinput_event_destroy(event);
        libinput_dispatch(li);
    }
}

-(void)setLogLevel:(int)level {
    logLevel = level;
}

-(void)setDebugLevel:(int)level {
    switch(level) {
        case WS_WARNING: level = LIBINPUT_LOG_PRIORITY_INFO; break;
        case WS_INFO: level = LIBINPUT_LOG_PRIORITY_DEBUG; break; 
        default: level = LIBINPUT_LOG_PRIORITY_ERROR;
    }
    if(li != NULL)
        libinput_log_set_priority(li, level);
}

// Call this whenever the cursor moves to a new screen
-(void)setGeometry:(NSRect)geom {
    geometry = geom;
}

/* event is destroyed after this function returns */
-(void)processEvent:(struct libinput_event *)event target:(NSObject *)target {
    enum libinput_event_type etype = libinput_event_get_type(event);
    if(logLevel > WS_INFO)
        NSLog(@"input event: device %s type %d",
        libinput_device_get_name(libinput_event_get_device(event)), etype);

    struct mach_event me;
    memset(&me, 0, sizeof(struct mach_event));

    switch(etype) {
        case LIBINPUT_EVENT_KEYBOARD_KEY: {
            struct libinput_event_keyboard *ke = libinput_event_get_keyboard_event(event);
            uint32_t evdev = libinput_event_keyboard_get_key(ke);
            uint16_t kvk = w2_evdev_to_kvk(evdev);
            enum libinput_key_state state = libinput_event_keyboard_get_key_state(ke);
            if(logLevel >= WS_INFO)
                NSLog(@"Input event: type=KEY key=%u state=%u", evdev, state);

            /* Z1: a physical release cancels autorepeat even if the symbol
             * lookup below returns early (e.g. a modifier with no symbol). */
            if(state == LIBINPUT_KEY_STATE_RELEASED)
                [self stopRepeatForEvdev:evdev];

            uint32_t keycode = z1_xkb_evdev(evdev) + 8; // evdev -> XKB keycode
            BOOL pressed = (state == LIBINPUT_KEY_STATE_PRESSED);

            /* C9: real xkbcommon resolves keysyms, characters and modifiers.
             * z1Mods remains as an evdev cross-check for the Option flag:
             * right Alt is ISO_Level3_Shift, not XKB's "Alt" modifier. */
            [self updateModifiersForEvdev:evdev pressed:pressed];
            enum xkb_key_direction dir = pressed ? XKB_KEY_DOWN : XKB_KEY_UP;
            xkb_state_update_key(xkb_state, keycode, dir);
            /* NSEvent.charactersIgnoringModifiers ignores Option/Cmd/Ctrl
             * and Caps Lock but NOT Shift (Apple docs and host probe:
             * Shift+a -> "A", Shift+1 -> "!").  Keep Shift in the
             * unmodified state; leave the other modifiers out. */
            if(!z1_is_modifier_evdev(evdev) || evdev == 0x2a || evdev == 0x36)
                xkb_state_update_key(xkb_state_unmodified, keycode, dir);

            xkb_keysym_t sym = xkb_state_key_get_one_sym(xkb_state, keycode);
            if(sym == XKB_KEY_NoSymbol) {
                NSLog(@"Z1 KEYDROP key=%u keycode=%u", evdev, keycode);
                return;
            }

            me.code = pressed ? NSKeyDown : NSKeyUp;
            // NSEvent.keyCode is a physical kVK_* identifier from
            // HIToolbox/Events.h, not the evdev+8 XKB keycode used above for
            // symbol lookup.  Gate keys (a/Return/Left) are all mapped.
            me.keycode = (kvk != 0xFFFF) ? kvk : keycode;
            me.mods = [self modifierFlagsForState:xkb_state];
            /* Apple sets NSEventModifierFlagNumericPad on numpad key events
             * (SDK NSEvent.h; host probe 0x200000). */
            if(z1_is_numpad_evdev(evdev))
                me.mods |= NSNumericPadKeyMask;
            /* Apple sets NSEventModifierFlagFunction (0x800000) on arrow and
             * function-key events (host probe: Up/F1 both carry it).  The
             * F7xx unichar mapping is exactly translateKeySym's non-zero
             * result, so reuse that test. */
            if(translateKeySym(sym) != 0)
                me.mods |= NSFunctionKeyMask;
            __atomic_store_n(&currentMods, (uint32_t)me.mods, __ATOMIC_RELAXED);
            /* Z1 gate marker: the modifier flags and kVK code that go into
             * the NSEvent.  Repeats log the same line with repeat=1. */
            NSLog(@"Z1 KEY key=%u kvk=%04x code=%u mods=0x%x repeat=0",
                  evdev, kvk, me.code, me.mods);
            me.state = me.code;

            // Intercept keycodes reserved for WindowServer itself
            if(me.mods == (NSCommandKeyMask|NSShiftKeyMask) && evdev == 0x10) {
                [target signalQuit];   // Apple: Cmd+Shift+Q logs out
                return;
            }
            if((me.mods == NSCommandKeyMask) && sym == XKB_KEY_Tab) {
                if(pressed)
                    [target switchApp];
                return;
            }

            /* NSEvent.characters: current XKB state + host dead-key compose.
             * charactersIgnoringModifiers: the modifier-free state (Apple
             * suppresses Option/Cmd/Ctrl; host probe shows the base glyph). */
            char buf[8] = {0}, igbuf[8] = {0};
            /* Only a key PRESS feeds dead-key composition: a key release
             * (or an autorepeat snapshot) must not advance compose state. */
            c9_key_utf8(xkb_state, pressed ? xkbCompose : NULL,
                        keycode, buf, sizeof(buf));
            c9_key_utf8(xkb_state_unmodified, NULL, keycode, igbuf,
                        sizeof(igbuf));
            memcpy(me.chars, buf, sizeof(me.chars));
            memcpy(me.charsIg, igbuf, sizeof(me.charsIg));

            /* Z1: libinput never emits repeat key events, so arm an
             * Apple-timed autorepeat for non-modifier keys.  The initial
             * event is not a repeat; the thread emits repeat=1 copies. */
            me.repeat = 0;
            if(state == LIBINPUT_KEY_STATE_PRESSED &&
               !z1_is_modifier_evdev(evdev)) {
                struct z1_repeat_key rk;
                memset(&rk, 0, sizeof(rk));
                rk.evdev = evdev;
                rk.code = me.code;
                rk.kvk = kvk;
                rk.keycode = me.keycode;
                memcpy(rk.chars, me.chars, sizeof(rk.chars));
                memcpy(rk.charsIg, me.charsIg, sizeof(rk.charsIg));
                [self startRepeatForKey:&rk target:target];
            }

            [target sendEventToApp:&me];
            break;
        }
        case LIBINPUT_EVENT_POINTER_MOTION: {
            if(buttonDown[0] == YES)
                me.code = NSLeftMouseDragged;
            else if(buttonDown[1] == YES)
                me.code = NSRightMouseDragged;
            else
                me.code = NSMouseMoved;
            struct libinput_event_pointer *pe = libinput_event_get_pointer_event(event);
            me.dx = libinput_event_pointer_get_dx_unaccelerated(pe);
            me.dy = (-1) * libinput_event_pointer_get_dy_unaccelerated(pe); // our origin is lower left
            me.mods = [self modifierFlagsForState:xkb_state];
            pointerX = clipTo(pointerX + me.dx, geometry.origin.x, geometry.size.width);
            pointerY = clipTo(pointerY + me.dy, geometry.origin.y, geometry.size.height);
            me.x = pointerX;
            me.y = pointerY;
            if(logLevel >= WS_INFO)
                NSLog(@"Input event: type=MOTION dx=%.2f dy=%.2f pos=%.2f,%.2f", me.dx, me.dy,
                        pointerX, pointerY);

            [target sendEventToApp:&me];
            break;
        }
        case LIBINPUT_EVENT_POINTER_MOTION_ABSOLUTE: {
            if(buttonDown[0] == YES)
                me.code = NSLeftMouseDragged;
            else if(buttonDown[1] == YES)
                me.code = NSRightMouseDragged;
            else
                me.code = NSMouseMoved;
            struct libinput_event_pointer *pe = libinput_event_get_pointer_event(event);
            me.mods = [self modifierFlagsForState:xkb_state];
            me.x = libinput_event_pointer_get_absolute_x_transformed(pe, geometry.size.width);
            me.y = geometry.size.height -
                libinput_event_pointer_get_absolute_y_transformed(pe, geometry.size.height);
            pointerX = me.x;
            pointerY = me.y;
            NSLog(@"A13-ABS x=%.2f y=%.2f", me.x, me.y);
            if(logLevel >= WS_INFO)
                NSLog(@"Input event: type=MOTION x=%.2f y=%.2f", me.x, me.y);

            [target sendEventToApp:&me];
            break;
        }
        case LIBINPUT_EVENT_POINTER_BUTTON: {
            struct libinput_event_pointer *pe = libinput_event_get_pointer_event(event);
            uint32_t button = libinput_event_pointer_get_button(pe);
            uint32_t state = libinput_event_pointer_get_button_state(pe);
            if(logLevel >= WS_INFO)
                NSLog(@"Input event: type=BUTTON button=%u state=%u", button, state);
            if(button == BTN_LEFT)
                me.code = (state == 1) ? NSLeftMouseDown : NSLeftMouseUp;
            else if(button == BTN_RIGHT)
                me.code = (state == 1) ? NSRightMouseDown : NSRightMouseUp;
            else
                return;
            buttonDown[button == BTN_LEFT ? 0 : 1] = (BOOL)state;
            me.mods = [self modifierFlagsForState:xkb_state];
            me.x = pointerX;
            me.y = pointerY;
            NSLog(@"A13-BTN button=%u state=%u at=%.1f,%.1f code=%d",
                  button, state, me.x, me.y, me.code);

            [target sendEventToApp:&me];
            break;
        }
        /* libinput 1.25 sends LIBINPUT_EVENT_POINTER_AXIS for a low-resolution
         * REL_WHEEL (pointer_notify_axis_legacy_wheel); the SCROLL_WHEEL event
         * is only posted for hi-res v120 wheels.  Consume AXIS and ignore the
         * redundant modern events so a click is never delivered twice. */
        case LIBINPUT_EVENT_POINTER_AXIS: {
            struct libinput_event_pointer *pe = libinput_event_get_pointer_event(event);
            /* libinput's discrete value is the number of physical wheel
             * clicks, positive for a wheel-up (src/evdev-wheel.c:
             * discrete.y = -REL_WHEEL, and PS/2 wheel-up gives REL_WHEEL -1).
             * Apple's NSEvent.deltaY is also positive for a wheel-up —
             * QEMU ui/cocoa.m maps +deltaY to INPUT_BUTTON_WHEEL_UP, and our
             * host probe gives CG line delta1=+1 -> NSEvent.deltaY=+1.  So
             * pass the discrete step through unchanged.  For finger/
             * continuous scrolling there is no discrete step: libinput's
             * axis value is positive down, so negate it and scale by the
             * SDK default 10 pixels per line (host probe: 10.0). */
            enum libinput_pointer_axis_source src =
                libinput_event_pointer_get_axis_source(pe);
            double v = libinput_event_pointer_get_axis_value_discrete(
                pe, LIBINPUT_POINTER_AXIS_SCROLL_VERTICAL);
            double h = libinput_event_pointer_get_axis_value_discrete(
                pe, LIBINPUT_POINTER_AXIS_SCROLL_HORIZONTAL);
            if(src != LIBINPUT_POINTER_AXIS_SOURCE_WHEEL) {
                v = -libinput_event_pointer_get_axis_value(
                    pe, LIBINPUT_POINTER_AXIS_SCROLL_VERTICAL) / 10.0;
                h = -libinput_event_pointer_get_axis_value(
                    pe, LIBINPUT_POINTER_AXIS_SCROLL_HORIZONTAL) / 10.0;
            }
            me.dy = v;
            me.dx = h;
            if(me.dy == 0 && me.dx == 0)
                break;
            me.code = A2_NS_SCROLL_WHEEL;
            me.scroll = me.dy;
            me.mods = [self modifierFlagsForState:xkb_state];
            me.x = pointerX;
            me.y = pointerY;
            /* A2 gate marker: the NSScrollWheel event handed to the app. */
            NSLog(@"A2 SCROLL dx=%.1f dy=%.1f mods=0x%x src=%d",
                  me.dx, me.dy, me.mods, (int)src);
            [target sendEventToApp:&me];
            break;
        }
        case LIBINPUT_EVENT_POINTER_SCROLL_WHEEL:
        case LIBINPUT_EVENT_POINTER_SCROLL_FINGER:
        case LIBINPUT_EVENT_POINTER_SCROLL_CONTINUOUS:
            /* Duplicate of the AXIS event above; ignore. */
            break;
        case LIBINPUT_EVENT_NONE:
            return;

        case LIBINPUT_EVENT_DEVICE_ADDED: {
            struct libinput_device *dev = libinput_event_get_device(event);
            NSLog(@"Input event: DEVICE_ADDED name=%s keyboard=%d pointer=%d",
                dev ? libinput_device_get_name(dev) : "(unknown)",
                dev ? libinput_device_has_capability(dev,
                    LIBINPUT_DEVICE_CAP_KEYBOARD) : 0,
                dev ? libinput_device_has_capability(dev,
                    LIBINPUT_DEVICE_CAP_POINTER) : 0);
            break;
        }
        case LIBINPUT_EVENT_DEVICE_REMOVED:
        case LIBINPUT_EVENT_TOUCH_DOWN:
        case LIBINPUT_EVENT_TOUCH_UP:
        case LIBINPUT_EVENT_TOUCH_MOTION:
        case LIBINPUT_EVENT_TOUCH_CANCEL:
        case LIBINPUT_EVENT_TOUCH_FRAME:
            if(logLevel >= WS_INFO)
                NSLog(@"touch event");
            break;

        case LIBINPUT_EVENT_GESTURE_SWIPE_BEGIN:
        case LIBINPUT_EVENT_GESTURE_SWIPE_UPDATE:
        case LIBINPUT_EVENT_GESTURE_SWIPE_END:
        case LIBINPUT_EVENT_GESTURE_PINCH_BEGIN:
        case LIBINPUT_EVENT_GESTURE_PINCH_UPDATE:
        case LIBINPUT_EVENT_GESTURE_PINCH_END:
        case LIBINPUT_EVENT_GESTURE_HOLD_BEGIN:
        case LIBINPUT_EVENT_GESTURE_HOLD_END:
            if(logLevel >= WS_INFO)
                NSLog(@"gesture event");
            return;

        default:
            if(logLevel >= WS_WARNING)
                NSLog(@"Unhandled input event type %u", etype);
            return;
    }
}

// this reads the default system keymap. Call it after changing the default from prefs.
-(void)setKeymap {
    xkb_keymap_unref(xkb_keymap);
    /* Compiled-in US layout: identical to the host's UCKeyTranslate tables,
     * with no runtime dependency on /usr/share/X11/xkb in the guest.  Fall
     * back to RMLVO names if the embedded map ever fails to compile. */
    xkb_keymap = xkb_keymap_new_from_string(xkbCtx, C9_US_KEYMAP,
        XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS);
    if(!xkb_keymap)
        xkb_keymap = xkb_keymap_new_from_names(xkbCtx, NULL,
                                               XKB_KEYMAP_COMPILE_NO_FLAGS);
    if(!xkb_keymap)
        NSLog(@"C9: FATAL cannot compile US keymap");
    if(xkb_state)
        xkb_state_unref(xkb_state);
    if(xkb_state_unmodified)
        xkb_state_unref(xkb_state_unmodified);
    xkb_state = xkb_state_new(xkb_keymap);
    xkb_state_unmodified = xkb_state_new(xkb_keymap);
}

/* Z1: Caps Lock is sticky (toggled on key press), the other modifiers follow
 * the physical key.  evdev codes from linux/input-event-codes.h; flag values
 * from NSEvent.h (host probe: Shift 0x20000, Control 0x40000,
 * Option 0x80000, Command 0x100000, Caps 0x10000). */
-(void)updateModifiersForEvdev:(uint32_t)evdev pressed:(BOOL)pressed {
    switch(evdev) {
        case 0x2a: case 0x36: /* L/R Shift */
            if(pressed) z1Mods |= NSShiftKeyMask;
            else        z1Mods &= ~NSShiftKeyMask;
            break;
        case 0x1d: case 0x61: case 0x9d: /* L/R Control (PS/2 E0 1D -> 0x9d) */
            if(pressed) z1Mods |= NSControlKeyMask;
            else        z1Mods &= ~NSControlKeyMask;
            break;
        case 0x38: case 0x64: case 0xb8: /* L/R Alt (PS/2 E0 38 -> 0xb8) */
            if(pressed) z1Mods |= NSAlternateKeyMask;
            else        z1Mods &= ~NSAlternateKeyMask;
            break;
        case 0x5b: case 0x5c: /* L/R Meta (PS/2 set-1 scancode path) */
        case 0x7d: case 0x7e: /* L/R Meta (Linux evdev KEY_LEFT/RIGHTMETA) */
            if(pressed) z1Mods |= NSCommandKeyMask;
            else        z1Mods &= ~NSCommandKeyMask;
            break;
        case 0x3a: /* Caps Lock toggles on press */
            if(pressed) z1Mods ^= NSAlphaShiftKeyMask;
            break;
        default:
            break;
    }
}

-(unsigned int)modifierFlagsForState:(struct xkb_state *)state {
    (void)state;
    /* If a real libxkbcommon is ever linked, honour it too.  The private
     * SDK's stub always returns 0, so our tracked flags are authoritative. */
    unsigned int xkb = 0;
    if(xkb_state_mod_name_is_active(state, XKB_MOD_NAME_SHIFT,
                                    XKB_STATE_MODS_EFFECTIVE)) xkb |= NSShiftKeyMask;
    if(xkb_state_mod_name_is_active(state, XKB_MOD_NAME_CTRL,
                                    XKB_STATE_MODS_EFFECTIVE)) xkb |= NSControlKeyMask;
    if(xkb_state_mod_name_is_active(state, XKB_MOD_NAME_LOGO,
                                    XKB_STATE_MODS_EFFECTIVE)) xkb |= NSCommandKeyMask;
    if(xkb_state_mod_name_is_active(state, XKB_MOD_NAME_ALT,
                                    XKB_STATE_MODS_EFFECTIVE)) xkb |= NSAlternateKeyMask;
    if(xkb_state_mod_name_is_active(state, XKB_MOD_NAME_CAPS,
                                    XKB_STATE_MODS_EFFECTIVE)) xkb |= NSAlphaShiftKeyMask;
    /* The US layout binds right Option to ISO_Level3_Shift (not "Alt"). */
    if(xkb_state_mod_name_is_active(state, "LevelThree",
                                    XKB_STATE_MODS_EFFECTIVE)) xkb |= NSAlternateKeyMask;
    unsigned int ret = (unsigned int)z1Mods | xkb;
    return ret & NSDeviceIndependentModifierFlagsMask;
}

-(NSPoint)pointerPos {
    return NSMakePoint(pointerX, pointerY);
}

-(NSPoint)setPointerPos:(NSPoint)pos {
    pointerX = pos.x;
    pointerY = pos.y;
}

-(int)fileDescriptor {
    if(li == NULL)
        return -1;
    return libinput_get_fd(li);
}

/* ---- Apple-style autorepeat ------------------------------------------
 * WindowServer drives input from a poll() loop, not an NSRunLoop, so an
 * NSTimer would never fire.  A small NSThread owns the repeat timing; it
 * snapshots the held key under repeatLock and re-sends it to the same
 * target with isARepeat=1.  Generation numbers cancel stale sequences. */
-(void)startRepeatForKey:(const struct z1_repeat_key *)key target:(NSObject *)target {
    pthread_mutex_lock(&repeatLock);
    repeatGeneration++;
    repeatKey = *key;
    repeatKey.generation = repeatGeneration;
    repeatTarget = target;
    if(repeatThread == nil) {
        repeatThread = [[NSThread alloc] initWithTarget:self
                                selector:@selector(repeatThreadMain:)
                                  object:nil];
        [repeatThread setStackSize:256 * 1024];
        [repeatThread start];
    }
        pthread_mutex_unlock(&repeatLock);
}

-(void)stopRepeatForEvdev:(uint32_t)evdev {
    pthread_mutex_lock(&repeatLock);
    if(repeatKey.evdev == evdev && evdev != 0) {
        repeatKey.evdev = 0;
        repeatGeneration++;
    }
        pthread_mutex_unlock(&repeatLock);
}

/* Wait up to `seconds`, returning NO as soon as this key's generation is
 * cancelled (key released or a different key pressed). */
/* POSIX wait: ravyn Foundation's NSCondition -waitUntilDate: is still an
 * abstract-class stub, so use usleep() + a monotonic clock instead. */
-(BOOL)waitRepeatDelay:(double)seconds generation:(uint64_t)gen {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    double end = ts.tv_sec + ts.tv_nsec / 1000000000.0 + seconds;
    for(;;) {
        pthread_mutex_lock(&repeatLock);
        BOOL cancelled = (repeatGeneration != gen || repeatKey.evdev == 0);
        pthread_mutex_unlock(&repeatLock);
        if(cancelled) return NO;
        clock_gettime(CLOCK_MONOTONIC, &ts);
        double now = ts.tv_sec + ts.tv_nsec / 1000000000.0;
        if(now >= end) return YES;
        double rem = end - now;
        /* 2 ms granularity keeps the 83.33 ms Apple interval within a few
         * percent even with serial-logging overhead. */
        usleep((useconds_t)(rem > 0.002 ? 2000 : rem * 1000000.0));
    }
}

-(void)repeatThreadMain:(id)unused {
    @autoreleasepool {
        for(;;) {
            struct z1_repeat_key rk;
            NSObject *target;
            uint64_t gen;

            pthread_mutex_lock(&repeatLock);
            while(repeatKey.evdev == 0) {
                pthread_mutex_unlock(&repeatLock);
                usleep(20000);
                pthread_mutex_lock(&repeatLock);
            }
            rk = repeatKey;
            target = repeatTarget;
            gen = rk.generation;
            pthread_mutex_unlock(&repeatLock);

            if(![self waitRepeatDelay:Z1_INITIAL_REPEAT_DELAY generation:gen])
                continue;

            for(;;) {
                @autoreleasepool {
                    struct mach_event me;
                    memset(&me, 0, sizeof(me));
                    me.code = rk.code;
                    me.keycode = rk.keycode;
                    me.mods = __atomic_load_n(&currentMods, __ATOMIC_RELAXED);
                    me.state = me.code;
                    memcpy(me.chars, rk.chars, sizeof(me.chars));
                    memcpy(me.charsIg, rk.charsIg, sizeof(me.charsIg));
                    me.repeat = 1;
                    NSLog(@"Z1 KEY key=%u kvk=%04x code=%u mods=0x%x repeat=1",
                          rk.evdev, rk.kvk, me.code, me.mods);
                    [target sendEventToApp:&me];
                }
                if(![self waitRepeatDelay:Z1_KEY_REPEAT_INTERVAL generation:gen])
                    break;
            }
        }
    }
}

@end
