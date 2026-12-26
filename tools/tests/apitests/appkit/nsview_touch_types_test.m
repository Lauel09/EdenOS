/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#include <stdio.h>
#include <string.h>

@interface EdenTouchProbeSubclass : NSView
@end

@implementation EdenTouchProbeSubclass
@end

static int g_checks = 0;
static int g_fails = 0;

static void check_cond(const char *key, int ok) {
    g_checks++;
    if (ok) {
        printf("CHECK %s: PASS\n", key);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL\n", key);
    }
}

int main(void) {
    @autoreleasepool {
        Class cls = [NSView class];

        /* Enum and option mask values */
        check_cond("enum_touch_type_direct", NSTouchTypeDirect == 0);
        check_cond("enum_touch_type_indirect", NSTouchTypeIndirect == 1);
        check_cond("mask_touch_type_direct", NSTouchTypeMaskDirect == 1);
        check_cond("mask_touch_type_indirect", NSTouchTypeMaskIndirect == 2);
        check_cond("mask_from_type_direct",
                   NSTouchTypeMaskFromType(NSTouchTypeDirect) == NSTouchTypeMaskDirect);
        check_cond("mask_from_type_indirect",
                   NSTouchTypeMaskFromType(NSTouchTypeIndirect) == NSTouchTypeMaskIndirect);

        /* Method presence and exact ObjC type encodings */
        SEL sel_get = @selector(allowedTouchTypes);
        SEL sel_set = @selector(setAllowedTouchTypes:);
        SEL sel_resting = @selector(wantsRestingTouches);
        SEL sel_wants_touch = NSSelectorFromString(@"wantsTouchEvents");

        Method m_get = class_getInstanceMethod(cls, sel_get);
        Method m_set = class_getInstanceMethod(cls, sel_set);
        Method m_resting = class_getInstanceMethod(cls, sel_resting);
        Method m_wants_touch = class_getInstanceMethod(cls, sel_wants_touch);

        check_cond("responds_allowedTouchTypes", [cls instancesRespondToSelector:sel_get] ? 1 : 0);
        check_cond("responds_setAllowedTouchTypes",
                   [cls instancesRespondToSelector:sel_set] ? 1 : 0);
        check_cond("absent_wantsTouchEvents_method", m_wants_touch == NULL);
        check_cond("absent_wantsTouchEvents_responds",
                   ![cls instancesRespondToSelector:sel_wants_touch]);

        const char *enc_get = m_get ? method_getTypeEncoding(m_get) : NULL;
        const char *enc_set = m_set ? method_getTypeEncoding(m_set) : NULL;
        const char *enc_resting = m_resting ? method_getTypeEncoding(m_resting) : NULL;

        check_cond("encoding_allowedTouchTypes",
                   enc_get != NULL && strcmp(enc_get, "Q16@0:8") == 0);
        check_cond("encoding_setAllowedTouchTypes",
                   enc_set != NULL && strcmp(enc_set, "v24@0:8Q16") == 0);
        check_cond("encoding_wantsRestingTouches",
                   enc_resting != NULL && strcmp(enc_resting, "B16@0:8") == 0);

        /* Runtime behavior: default, round-trip, needsDisplay purity, isolation, KVC, subclass */
        NSView *view = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 100, 100)];
        if (m_get != NULL && m_set != NULL) {
            check_cond("default_mask_is_direct", [view allowedTouchTypes] == NSTouchTypeMaskDirect);

            [view setNeedsDisplay:NO];
            [view setAllowedTouchTypes:NSTouchTypeMaskIndirect];
            check_cond("roundtrip_indirect", [view allowedTouchTypes] == NSTouchTypeMaskIndirect);
            check_cond("setter_no_needsDisplay", ![view needsDisplay]);

            [view setAllowedTouchTypes:(NSTouchTypeMaskDirect | NSTouchTypeMaskIndirect)];
            check_cond("roundtrip_both", [view allowedTouchTypes] ==
                                             (NSTouchTypeMaskDirect | NSTouchTypeMaskIndirect));

            [view setAllowedTouchTypes:0];
            check_cond("roundtrip_zero", [view allowedTouchTypes] == 0);

            [view setAllowedTouchTypes:NSTouchTypeMaskDirect];
            check_cond("roundtrip_direct", [view allowedTouchTypes] == NSTouchTypeMaskDirect);

            /* Instance isolation */
            NSView *other = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 50, 50)];
            check_cond("other_default_is_direct",
                       [other allowedTouchTypes] == NSTouchTypeMaskDirect);
            [other setAllowedTouchTypes:0];
            check_cond("instance_isolation", [view allowedTouchTypes] == NSTouchTypeMaskDirect &&
                                                 [other allowedTouchTypes] == 0);

            /* KVC round-trip */
            [view setValue:@(NSTouchTypeMaskIndirect) forKey:@"allowedTouchTypes"];
            NSNumber *kvc_val = [view valueForKey:@"allowedTouchTypes"];
            check_cond("kvc_roundtrip", [kvc_val unsignedIntegerValue] == NSTouchTypeMaskIndirect &&
                                            [view allowedTouchTypes] == NSTouchTypeMaskIndirect);

            /* Subclass inheritance */
            EdenTouchProbeSubclass *sub =
                [[EdenTouchProbeSubclass alloc] initWithFrame:NSMakeRect(0, 0, 80, 80)];
            check_cond("subclass_default", [sub allowedTouchTypes] == NSTouchTypeMaskDirect);
            [sub setAllowedTouchTypes:(NSTouchTypeMaskDirect | NSTouchTypeMaskIndirect)];
            check_cond("subclass_roundtrip", [sub allowedTouchTypes] ==
                                                 (NSTouchTypeMaskDirect | NSTouchTypeMaskIndirect));
        } else {
            check_cond("default_mask_is_direct", 0);
            check_cond("roundtrip_indirect", 0);
            check_cond("setter_no_needsDisplay", 0);
            check_cond("roundtrip_both", 0);
            check_cond("roundtrip_zero", 0);
            check_cond("roundtrip_direct", 0);
            check_cond("other_default_is_direct", 0);
            check_cond("instance_isolation", 0);
            check_cond("kvc_roundtrip", 0);
            check_cond("subclass_default", 0);
            check_cond("subclass_roundtrip", 0);
        }

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("APPKIT-NSVIEW-TOUCH-TYPES-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
