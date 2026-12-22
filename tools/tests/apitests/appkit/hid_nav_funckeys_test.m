/* SPDX-License-Identifier: MPL-2.0 */
/*
 * hid_nav_funckeys_test.m -- Host-first macOS & EdenOS parity reference test
 * for APP-ALACRITTY-1 (navigation, arrow, and F1-F12 function keys in NSEvent).
 *
 * Verifies against host MacOSX.sdk (-framework AppKit -framework Carbon) and
 * EdenOS AppKit:
 *   - macOS kVK_* virtual keyCodes for PageUp, PageDown, Home, End,
 *     ForwardDelete, Help/Insert, Left/Right/Down/Up arrows, and F1..F12
 *   - UTF-16 unichar NS*FunctionKey values (0xF700..0xF746) preserved through
 *     [NSEvent keyEventWithType:...] characters & charactersIgnoringModifiers
 *   - NSFunctionKeyMask / NSEventModifierFlagFunction (1<<23) on all nav/func keys
 *   - NSNumericPadKeyMask / NSEventModifierFlagNumericPad (1<<21) on arrow keys
 *   - Preservation of NSShiftKeyMask (Shift+PageUp) alongside NSFunctionKeyMask
 */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#if __has_include(<Carbon/Carbon.h>)
#import <Carbon/Carbon.h>
#define HAVE_CARBON_KVK 1
#else
#define HAVE_CARBON_KVK 0
#endif
#include <stdio.h>

static int gFails = 0;

static void check_cond(const char *name, BOOL cond) {
    printf("CHECK %s: %d\n", name, cond ? 1 : 0);
    if (!cond) {
        fprintf(stderr, "FAIL: %s\n", name);
        gFails++;
    }
}

typedef struct {
    const char *name;
    unsigned short keyCode;
    unichar ch;
    NSUInteger extraMods;
} NavFuncKeyCase;

static void verify_nsevent_case(const NavFuncKeyCase *tc, NSUInteger userMods, const char *suffix) {
    unichar u = tc->ch;
    NSString *s = [NSString stringWithCharacters:&u length:1];
    NSUInteger flags = userMods | tc->extraMods;
    NSEvent *ev = [NSEvent keyEventWithType:NSKeyDown
                                   location:NSZeroPoint
                              modifierFlags:flags
                                  timestamp:0.0
                               windowNumber:0
                                    context:nil
                                 characters:s
                charactersIgnoringModifiers:s
                                  isARepeat:NO
                                    keyCode:tc->keyCode];
    char label[128];
    snprintf(label, sizeof(label), "%s%s_roundtrip", tc->name, suffix);
    BOOL ok = (ev != nil && [ev type] == NSKeyDown && [ev keyCode] == tc->keyCode &&
               [[ev characters] length] == 1 && [[ev characters] characterAtIndex:0] == tc->ch &&
               [[ev charactersIgnoringModifiers] length] == 1 &&
               [[ev charactersIgnoringModifiers] characterAtIndex:0] == tc->ch &&
               ([ev modifierFlags] & flags) == flags);
    check_cond(label, ok);
}

int main(int argc, const char *argv[]) {
    (void)argc;
    (void)argv;
    @autoreleasepool {
        /* 1. Verify modifier flag constants match macOS SDK ABI */
        check_cond("mask_shift_value", (NSUInteger)NSShiftKeyMask == (1UL << 17));
        check_cond("mask_numericpad_value", (NSUInteger)NSNumericPadKeyMask == (1UL << 21));
        check_cond("mask_function_value", (NSUInteger)NSFunctionKeyMask == (1UL << 23));

#if HAVE_CARBON_KVK
        /* 2. Verify modern macOS NSEventModifierFlag* aliases and Carbon kVK_* values */
        check_cond("host_flag_function_eq",
                   (NSUInteger)NSEventModifierFlagFunction == (NSUInteger)NSFunctionKeyMask);
        check_cond("host_flag_numpad_eq",
                   (NSUInteger)NSEventModifierFlagNumericPad == (NSUInteger)NSNumericPadKeyMask);
        check_cond("host_flag_shift_eq",
                   (NSUInteger)NSEventModifierFlagShift == (NSUInteger)NSShiftKeyMask);

        check_cond("kvk_home", kVK_Home == 0x73);
        check_cond("kvk_pageup", kVK_PageUp == 0x74);
        check_cond("kvk_forwarddelete", kVK_ForwardDelete == 0x75);
        check_cond("kvk_end", kVK_End == 0x77);
        check_cond("kvk_pagedown", kVK_PageDown == 0x79);
        check_cond("kvk_help", kVK_Help == 0x72);
        check_cond("kvk_leftarrow", kVK_LeftArrow == 0x7B);
        check_cond("kvk_rightarrow", kVK_RightArrow == 0x7C);
        check_cond("kvk_downarrow", kVK_DownArrow == 0x7D);
        check_cond("kvk_uparrow", kVK_UpArrow == 0x7E);
        check_cond("kvk_f1", kVK_F1 == 0x7A);
        check_cond("kvk_f2", kVK_F2 == 0x78);
        check_cond("kvk_f3", kVK_F3 == 0x63);
        check_cond("kvk_f4", kVK_F4 == 0x76);
        check_cond("kvk_f5", kVK_F5 == 0x60);
        check_cond("kvk_f6", kVK_F6 == 0x61);
        check_cond("kvk_f7", kVK_F7 == 0x62);
        check_cond("kvk_f8", kVK_F8 == 0x64);
        check_cond("kvk_f9", kVK_F9 == 0x65);
        check_cond("kvk_f10", kVK_F10 == 0x6D);
        check_cond("kvk_f11", kVK_F11 == 0x67);
        check_cond("kvk_f12", kVK_F12 == 0x6F);
#endif

        /* 3. Verify UTF-16 NS*FunctionKey codepoint values */
        check_cond("uni_uparrow", NSUpArrowFunctionKey == 0xF700);
        check_cond("uni_downarrow", NSDownArrowFunctionKey == 0xF701);
        check_cond("uni_leftarrow", NSLeftArrowFunctionKey == 0xF702);
        check_cond("uni_rightarrow", NSRightArrowFunctionKey == 0xF703);
        check_cond("uni_f1", NSF1FunctionKey == 0xF704);
        check_cond("uni_f12", NSF12FunctionKey == 0xF70F);
        check_cond("uni_insert", NSInsertFunctionKey == 0xF727);
        check_cond("uni_delete", NSDeleteFunctionKey == 0xF728);
        check_cond("uni_home", NSHomeFunctionKey == 0xF729);
        check_cond("uni_end", NSEndFunctionKey == 0xF72B);
        check_cond("uni_pageup", NSPageUpFunctionKey == 0xF72C);
        check_cond("uni_pagedown", NSPageDownFunctionKey == 0xF72D);
        check_cond("uni_help", NSHelpFunctionKey == 0xF746);

        /* 4. Verify NSEvent roundtrip for all navigation, arrow, and F1-F12 keys */
        const NavFuncKeyCase cases[] = {
            {"pageup", 0x74, NSPageUpFunctionKey, NSFunctionKeyMask},
            {"pagedown", 0x79, NSPageDownFunctionKey, NSFunctionKeyMask},
            {"home", 0x73, NSHomeFunctionKey, NSFunctionKeyMask},
            {"end", 0x77, NSEndFunctionKey, NSFunctionKeyMask},
            {"forwarddelete", 0x75, NSDeleteFunctionKey, NSFunctionKeyMask},
            {"help_insert", 0x72, NSHelpFunctionKey, NSFunctionKeyMask},
            {"leftarrow", 0x7B, NSLeftArrowFunctionKey, NSFunctionKeyMask | NSNumericPadKeyMask},
            {"rightarrow", 0x7C, NSRightArrowFunctionKey, NSFunctionKeyMask | NSNumericPadKeyMask},
            {"downarrow", 0x7D, NSDownArrowFunctionKey, NSFunctionKeyMask | NSNumericPadKeyMask},
            {"uparrow", 0x7E, NSUpArrowFunctionKey, NSFunctionKeyMask | NSNumericPadKeyMask},
            {"f1", 0x7A, NSF1FunctionKey, NSFunctionKeyMask},
            {"f2", 0x78, NSF2FunctionKey, NSFunctionKeyMask},
            {"f3", 0x63, NSF3FunctionKey, NSFunctionKeyMask},
            {"f4", 0x76, NSF4FunctionKey, NSFunctionKeyMask},
            {"f5", 0x60, NSF5FunctionKey, NSFunctionKeyMask},
            {"f6", 0x61, NSF6FunctionKey, NSFunctionKeyMask},
            {"f7", 0x62, NSF7FunctionKey, NSFunctionKeyMask},
            {"f8", 0x64, NSF8FunctionKey, NSFunctionKeyMask},
            {"f9", 0x65, NSF9FunctionKey, NSFunctionKeyMask},
            {"f10", 0x6D, NSF10FunctionKey, NSFunctionKeyMask},
            {"f11", 0x67, NSF11FunctionKey, NSFunctionKeyMask},
            {"f12", 0x6F, NSF12FunctionKey, NSFunctionKeyMask},
        };
        const size_t ncases = sizeof(cases) / sizeof(cases[0]);
        for (size_t i = 0; i < ncases; i++) {
            verify_nsevent_case(&cases[i], 0, "");
        }

        /* 5. Shift+PageUp & Shift+PageDown (Alacritty scrollback shortcuts) */
        verify_nsevent_case(&cases[0], NSShiftKeyMask, "_shift");
        verify_nsevent_case(&cases[1], NSShiftKeyMask, "_shift");
    }
    printf("PROBE_DONE FAILS=%d\n", gFails);
    return gFails == 0 ? 0 : 1;
}
