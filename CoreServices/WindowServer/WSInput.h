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

#import <Foundation/Foundation.h>
#import <AppKit/NSEvent.h>
#include <libudev.h>
#include <pthread.h>
#include <libinput.h>
#include <xkbcommon/xkbcommon.h>
#include <xkbcommon/xkbcommon-compose.h>
#include <xkbcommon/xkbcommon-keysyms.h>
#include <xkbcommon/ravyn-us-keymap.h>
#include <xkbcommon/ravyn-us-compose.h>

#undef direction
#include <linux/input.h>

static unichar translateKeySym(xkb_keysym_t keysym);

static int open_restricted_cb(const char *path, int flags, void *data) {
    int fd = open(path, flags);
    return fd < 0 ? -errno : fd;
}

static void close_restricted_cb(int fd, void *data) {
    close(fd);
}

const static struct libinput_interface interface = {
    .open_restricted = open_restricted_cb,
    .close_restricted = close_restricted_cb,
};

double clipTo(double val, double min, double max);

/*
 * Snapshot of a held key used to synthesise Apple-style autorepeat.
 *
 * libinput deliberately disables kernel autorepeat (EVIOCSREP {0,0}) and
 * never emits repeated key events, so the compositor must generate them.
 * Apple: IOHIDFamily/IOHIDSystem/IOHIDSystem.cpp (EV_DEFAULTINITIALREPEAT,
 * EV_DEFAULTKEYREPEAT); host probe: NXKeyRepeatThreshold()=0.500000s and
 * NXKeyRepeatInterval()=0.083333s (1/12 s) on the reference Mac.
 */
struct z1_repeat_key {
    uint32_t evdev;
    uint32_t code;
    uint16_t kvk;
    uint32_t keycode;
    uint8_t  chars[8];
    uint8_t  charsIg[8];
    uint64_t generation;
};

/*
 * w2_evdev_to_kvk - Linux evdev keycode -> macOS virtual keycode (kVK_*).
 *
 * AppKit's NSEvent.keyCode is a physical-key identifier from
 * HIToolbox/Events.h, not an XKB keycode.  WSInput previously forwarded
 * "evdev + 8" (the XKB keycode) into mach_event.keycode, so NSEvent.keyCode
 * never matched what macOS reports.  The table below is the evdev->kVK
 * projection of tools/tests/w2-keymap.h (itself derived from Events.h and
 * linux/input-event-codes.h); keep them in sync.
 *
 * Returns 0xFFFF when there is no kVK for the evdev code, so callers can
 * distinguish "unmapped" from kVK_ANSI_A (0x00).  Apple: HIToolbox/Events.h.
 */
static inline uint16_t
w2_evdev_to_kvk(uint32_t evdev)
{
	struct kvk_pair { uint16_t evdev, kvk; };
	static const struct kvk_pair map[] = {
		{ 0x1e, 0x00 }, { 0x1f, 0x01 }, { 0x20, 0x02 }, { 0x21, 0x03 },
		{ 0x23, 0x04 }, { 0x22, 0x05 }, { 0x2c, 0x06 }, { 0x2d, 0x07 },
		{ 0x2e, 0x08 }, { 0x2f, 0x09 }, { 0x30, 0x0b }, { 0x10, 0x0c },
		{ 0x11, 0x0d }, { 0x12, 0x0e }, { 0x13, 0x0f }, { 0x15, 0x10 },
		{ 0x14, 0x11 }, { 0x18, 0x1f }, { 0x16, 0x20 }, { 0x17, 0x22 },
		{ 0x19, 0x23 }, { 0x26, 0x25 }, { 0x24, 0x26 }, { 0x25, 0x28 },
		{ 0x39, 0x31 }, { 0x0b, 0x1d }, { 0x02, 0x12 }, { 0x03, 0x13 },
		{ 0x04, 0x14 },
		{ 0x05, 0x15 }, { 0x06, 0x17 }, { 0x07, 0x16 }, { 0x08, 0x1a },
		{ 0x09, 0x1c }, { 0x0a, 0x19 }, { 0x1c, 0x24 }, { 0x0f, 0x30 },
		{ 0x0e, 0x33 }, { 0x01, 0x35 }, { 0x2a, 0x38 }, { 0x3a, 0x39 },
		{ 0x38, 0x3a }, { 0x1d, 0x3b }, { 0xc8, 0x7e }, { 0xd0, 0x7d },
		{ 0xcb, 0x7b }, { 0xcd, 0x7c },
		/* Extended/E0 keys: the guest PS/2 driver reports both the Linux
		 * evdev code and the raw E0 scancode (0x9d ctrl, 0xb8 alt). */
		{ 0x5b, 0x37 }, { 0x5c, 0x36 }, /* L/R Command: kVK_Command/RightCommand */
		/* D1: the guest i8042 reports raw set-1 E0 codes.  AppKit's
		 * NSEvent.keyCode is the physical kVK_* from HIToolbox/Events.h;
		 * right modifiers and the E0 navigation/keypad keys have distinct
		 * kVKs there.  Host probe tools/tests/D1-hostprobe.m confirms
		 * right Option 0x3d, right Control 0x3e, Home 0x73, End 0x77,
		 * PageUp 0x74, PageDown 0x79, Help/Insert 0x72, ForwardDelete
		 * 0x75, keypad Divide 0x4b, keypad Enter 0x4c. */
		{ 0x61, 0x3e }, { 0x9d, 0x3e }, /* R Control: kVK_RightControl 0x3e */
		{ 0x64, 0x3d }, { 0xb8, 0x3d }, /* R Option: kVK_RightOption 0x3d */
		{ 0x9c, 0x4c }, { 0xb5, 0x4b }, /* keypad Enter / Divide */
		/* Keypad digits and operators use raw set-1 codes that are already
		 * Linux evdev codes (ps2.c ps2_set1_to_evdev).  kVK_* from SDK
		 * HIToolbox/Events.h; host probe tools/tests/D1-hostprobe.m. */
		{ 0x37, 0x43 },                 /* kp Multiply */
		{ 0x47, 0x59 }, { 0x48, 0x5b }, { 0x49, 0x5c }, /* kp 7 8 9 */
		{ 0x4a, 0x4e },                 /* kp Minus */
		{ 0x4b, 0x56 }, { 0x4c, 0x57 }, { 0x4d, 0x58 }, /* kp 4 5 6 */
		{ 0x4e, 0x45 },                 /* kp Plus */
		{ 0x4f, 0x53 }, { 0x50, 0x54 }, { 0x51, 0x55 }, /* kp 1 2 3 */
		{ 0x52, 0x52 }, { 0x53, 0x41 }, /* kp 0 / Decimal */
		{ 0xc7, 0x73 }, { 0xcf, 0x77 }, /* Home / End */
		{ 0xc9, 0x74 }, { 0xd1, 0x79 }, /* Page Up / Page Down */
		{ 0xd2, 0x72 }, { 0xd3, 0x75 }, /* Insert(Help) / Forward Delete */
		/* Function keys: evdev KEY_F1..F12 -> HIToolbox kVK_F1..F12. */
		{ 0x3b, 0x7a }, { 0x3c, 0x78 }, { 0x3d, 0x63 }, { 0x3e, 0x76 },
		{ 0x3f, 0x60 }, { 0x40, 0x61 }, { 0x41, 0x62 }, { 0x42, 0x64 },
		{ 0x43, 0x65 }, { 0x44, 0x6d }, { 0x57, 0x67 }, { 0x58, 0x6f },
	};
	for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); i++)
		if (map[i].evdev == evdev)
			return map[i].kvk;
	return 0xFFFF;
}

@interface NSObject(WSInput)
-(BOOL)sendEventToApp:(struct mach_event *)event;
-(void)signalQuit;
-(void)switchApp;
@end

@interface WSInput : NSObject {
    int logLevel;
    struct udev *udev;
    struct libinput *li;
    struct xkb_context *xkbCtx;
    struct xkb_keymap *xkb_keymap;
    struct xkb_state *xkb_state;
    struct xkb_state *xkb_state_unmodified;
    struct xkb_compose_table *xkbComposeTable;
    struct xkb_compose_state *xkbCompose;
    uint32_t keyRepeatDelay;

    /* Z1 autorepeat: repeatKey.evdev == 0 means no key is being held.
     * All fields except currentMods are protected by repeatLock.
     * currentMods is an atomic so the repeat thread can read the latest
     * modifier state without touching the main thread's xkb_state. */
    struct z1_repeat_key repeatKey;
    pthread_mutex_t repeatLock;
    NSThread *repeatThread;
    NSObject *repeatTarget;      // not retained; WindowServer lives for the process
    uint64_t repeatGeneration;
    uint32_t currentMods;

    /* Modifier flags from evdev, ORed with the real xkbcommon queries below.
     * Apple: HIToolbox/Events.h NSEventModifierFlag*; host probe confirms the
     * device-independent bits. */
    uint32_t z1Mods;

    NSRect geometry; // size of the active screen
    double pointerX;
    double pointerY;
    BOOL buttonDown[3]; // L R M
}

-init;
-(void)dealloc;
-(void)run:(NSObject *)target; /* target obj receives the events */
-(void)processEvent:(struct libinput_event *)event target:(NSObject *)target;
-(void)setLogLevel:(int)level;
-(void)setDebugLevel:(int)level;
-(void)setKeymap;
-(unsigned int)modifierFlagsForState:(struct xkb_state *)state;
-(void)updateModifiersForEvdev:(uint32_t)evdev pressed:(BOOL)pressed;
-(NSPoint)pointerPos;
-(NSPoint)setPointerPos:(NSPoint)pos;
-(void)setGeometry:(NSRect)geom;
-(int)fileDescriptor;
-(void)startRepeatForKey:(const struct z1_repeat_key *)key target:(NSObject *)target;
-(void)stopRepeatForEvdev:(uint32_t)evdev;

@end

