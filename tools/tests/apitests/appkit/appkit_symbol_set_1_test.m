// SPDX-License-Identifier: MPL-2.0
//
// appkit_symbol_set_1_test.m
// Host-first AppKit parity test for APP-ITERM2-1 (25 missing AppKit symbols for iTerm2 3.7.10).
//

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#import <math.h>
#import <stdio.h>
#import <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_str(const char *key, NSString *actual, const char *expected) {
    g_checks++;
    const char *act = actual ? [actual UTF8String] : "(null)";
    int ok = (actual != nil && strcmp(act, expected) == 0);
    if (!ok) {
        g_fails++;
    }
    printf("CHECK %s: %s\n", key, act);
}

static void check_int(const char *key, long actual, long expected) {
    g_checks++;
    if (actual != expected) {
        g_fails++;
    }
    printf("CHECK %s: %ld\n", key, actual);
}

static void check_bool(const char *key, BOOL actual, BOOL expected) {
    g_checks++;
    int a = actual ? 1 : 0;
    int e = expected ? 1 : 0;
    if (a != e) {
        g_fails++;
    }
    printf("CHECK %s: %d\n", key, a);
}

static void check_double(const char *key, double actual, double expected) {
    g_checks++;
    if (fabs(actual - expected) > 1e-4) {
        g_fails++;
    }
    printf("CHECK %s: %.2f\n", key, actual);
}

@interface Iterm2GapAxButtonClose : NSObject
@end
@implementation Iterm2GapAxButtonClose
- (NSArray *)accessibilityAttributeNames {
    return [NSArray
        arrayWithObjects:NSAccessibilityRoleAttribute, NSAccessibilitySubroleAttribute, nil];
}
- (id)accessibilityAttributeValue:(NSString *)attribute {
    if ([attribute isEqualToString:NSAccessibilityRoleAttribute]) {
        return NSAccessibilityButtonRole;
    }
    if ([attribute isEqualToString:NSAccessibilitySubroleAttribute]) {
        return NSAccessibilityCloseButtonSubrole;
    }
    return nil;
}
@end

@interface Iterm2GapAxButtonPlain : NSObject
@end
@implementation Iterm2GapAxButtonPlain
- (NSArray *)accessibilityAttributeNames {
    return [NSArray arrayWithObject:NSAccessibilityRoleAttribute];
}
- (id)accessibilityAttributeValue:(NSString *)attribute {
    if ([attribute isEqualToString:NSAccessibilityRoleAttribute]) {
        return NSAccessibilityButtonRole;
    }
    return nil;
}
@end

@interface Iterm2GapAxModernClose : NSObject
@end
@implementation Iterm2GapAxModernClose
- (NSString *)accessibilityRole {
    return NSAccessibilityButtonRole;
}
- (NSString *)accessibilitySubrole {
    return NSAccessibilityCloseButtonSubrole;
}
@end

int main(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

    // 1. NSImage constants (10)
    check_str("NSImageCurrentFrame", NSImageCurrentFrame, "NSImageCurrentFrame");
    check_str("NSImageCurrentFrameDuration", NSImageCurrentFrameDuration,
              "NSImageCurrentFrameDuration");
    check_str("NSImageFrameCount", NSImageFrameCount, "NSImageFrameCount");
    check_str("NSImageHintInterpolation", NSImageHintInterpolation, "NSImageHintInterpolation");
    check_str("NSImageNameAddTemplate", NSImageNameAddTemplate, "NSAddTemplate");
    check_str("NSImageNameFollowLinkFreestandingTemplate",
              NSImageNameFollowLinkFreestandingTemplate, "NSFollowLinkFreestandingTemplate");
    check_str("NSImageNameLockLockedTemplate", NSImageNameLockLockedTemplate,
              "NSLockLockedTemplate");
    check_str("NSImageNameLockUnlockedTemplate", NSImageNameLockUnlockedTemplate,
              "NSLockUnlockedTemplate");
    check_str("NSImageNameMenuOnStateTemplate", NSImageNameMenuOnStateTemplate,
              "NSMenuOnStateTemplate");
    check_str("NSImageNameRemoveTemplate", NSImageNameRemoveTemplate, "NSRemoveTemplate");

    // Named template images resolve
    NSImage *imgAdd = [NSImage imageNamed:NSImageNameAddTemplate];
    NSImage *imgRem = [NSImage imageNamed:NSImageNameRemoveTemplate];
    NSImage *imgLock = [NSImage imageNamed:NSImageNameLockLockedTemplate];
    NSImage *imgUnlock = [NSImage imageNamed:NSImageNameLockUnlockedTemplate];
    NSImage *imgMenuOn = [NSImage imageNamed:NSImageNameMenuOnStateTemplate];
    NSImage *imgFollow = [NSImage imageNamed:NSImageNameFollowLinkFreestandingTemplate];
    check_bool("img_add_nonnull", imgAdd != nil, YES);
    check_bool("img_add_template", [imgAdd isTemplate], YES);
    check_bool("img_rem_nonnull", imgRem != nil, YES);
    check_bool("img_lock_nonnull", imgLock != nil, YES);
    check_bool("img_unlock_nonnull", imgUnlock != nil, YES);
    check_bool("img_menuon_nonnull", imgMenuOn != nil, YES);
    check_bool("img_follow_nonnull", imgFollow != nil, YES);

    // 2. Remaining 9 string constants
    check_str("NSOutlineViewDisclosureButtonKey", NSOutlineViewDisclosureButtonKey,
              "NSOutlineViewDisclosureButtonKey");
    check_str("NSPasteboardNameFont", NSPasteboardNameFont, "Apple CFPasteboard font");
    check_str("NSScrollViewWillStartLiveScrollNotification",
              NSScrollViewWillStartLiveScrollNotification,
              "NSScrollViewWillStartLiveScrollNotification");
    check_str("NSScrollViewDidLiveScrollNotification", NSScrollViewDidLiveScrollNotification,
              "NSScrollViewDidLiveScrollNotification");
    check_str("NSScrollViewDidEndLiveScrollNotification", NSScrollViewDidEndLiveScrollNotification,
              "NSScrollViewDidEndLiveScrollNotification");
    check_str("NSWindowWillBeginSheetNotification", NSWindowWillBeginSheetNotification,
              "NSWindowWillBeginSheetNotification");
    check_str("NSWindowDidEndSheetNotification", NSWindowDidEndSheetNotification,
              "NSWindowDidEndSheetNotification");
    check_str("NSWorkspaceDidDeactivateApplicationNotification",
              NSWorkspaceDidDeactivateApplicationNotification,
              "NSWorkspaceDidDeactivateApplicationNotification");
    check_str("NSFontSetChangedNotification", NSFontSetChangedNotification,
              "NSFontSetChangedNotification");

    // 3. NSAccessibilityRoleDescriptionForUIElement
    id nilElem = nil;
    NSObject *plainObj = [[[NSObject alloc] init] autorelease];
    Iterm2GapAxButtonClose *btnClose = [[[Iterm2GapAxButtonClose alloc] init] autorelease];
    Iterm2GapAxButtonPlain *btnPlain = [[[Iterm2GapAxButtonPlain alloc] init] autorelease];
    Iterm2GapAxModernClose *modernClose = [[[Iterm2GapAxModernClose alloc] init] autorelease];
    check_bool("ax_role_desc_nil", NSAccessibilityRoleDescriptionForUIElement(nilElem) == nil, YES);
    check_bool("ax_role_desc_plain_obj",
               NSAccessibilityRoleDescriptionForUIElement(plainObj) == nil, YES);
    check_str("ax_role_desc_btn_close", NSAccessibilityRoleDescriptionForUIElement(btnClose),
              "close button");
    check_str("ax_role_desc_btn_plain", NSAccessibilityRoleDescriptionForUIElement(btnPlain),
              "button");
    check_str("ax_role_desc_modern_close", NSAccessibilityRoleDescriptionForUIElement(modernClose),
              "close button");

    // 4. NSCIImageRep
    Class ciRepCls = [NSCIImageRep class];
    check_bool("NSCIImageRep_super", class_getSuperclass(ciRepCls) == [NSImageRep class], YES);
    check_bool("NSCIImageRep_responds_factory",
               [ciRepCls respondsToSelector:@selector(imageRepWithCIImage:)], YES);
    check_bool("NSCIImageRep_responds_init",
               [ciRepCls instancesRespondToSelector:@selector(initWithCIImage:)], YES);
    check_bool("NSCIImageRep_responds_CIImage",
               [ciRepCls instancesRespondToSelector:@selector(CIImage)], YES);

    // 5. NSFontCollection
    Class fcCls = [NSFontCollection class];
    check_bool("NSFontCollection_super", class_getSuperclass(fcCls) == [NSObject class], YES);
    NSFontCollection *fcEmpty = [NSFontCollection fontCollectionWithDescriptors:[NSArray array]];
    check_bool("fcEmpty_nonnull", fcEmpty != nil, YES);
    check_int("fcEmpty_query_count", (long)[[fcEmpty queryDescriptors] count], 0);
    NSFontDescriptor *helvDesc = [NSFontDescriptor fontDescriptorWithName:@"Helvetica" size:12.0];
    NSFontCollection *fcOne =
        [NSFontCollection fontCollectionWithDescriptors:[NSArray arrayWithObject:helvDesc]];
    check_bool("fcOne_nonnull", fcOne != nil, YES);
    check_int("fcOne_query_count", (long)[[fcOne queryDescriptors] count], 1);
    check_int("fcOne_excl_count", (long)[[fcOne exclusionDescriptors] count], 0);
    NSFontCollection *fcAll = [NSFontCollection fontCollectionWithAllAvailableDescriptors];
    check_bool("fcAll_nonnull", fcAll != nil, YES);
    NSFontCollection *fcCopy = [[fcOne copy] autorelease];
    check_bool("fcCopy_class", [fcCopy isKindOfClass:[NSFontCollection class]], YES);

    // 6. NSMagnificationGestureRecognizer
    NSMagnificationGestureRecognizer *mag =
        [[[NSMagnificationGestureRecognizer alloc] initWithTarget:nil action:NULL] autorelease];
    check_bool("mag_super",
               class_getSuperclass([NSMagnificationGestureRecognizer class]) ==
                   [NSGestureRecognizer class],
               YES);
    check_double("mag_default", (double)[mag magnification], 0.0);
    check_int("mag_state", (long)[mag state], (long)NSGestureRecognizerStatePossible);
    check_bool("mag_enabled", [mag isEnabled], YES);
    [mag setMagnification:0.75];
    check_double("mag_set", (double)[mag magnification], 0.75);

    // 7. NSPressGestureRecognizer
    NSPressGestureRecognizer *press =
        [[[NSPressGestureRecognizer alloc] initWithTarget:nil action:NULL] autorelease];
    check_bool("press_super",
               class_getSuperclass([NSPressGestureRecognizer class]) == [NSGestureRecognizer class],
               YES);
    check_int("press_default_mask", (long)[press buttonMask], 1);
    check_double("press_default_allowMov", (double)[press allowableMovement], 5.0);
    check_int("press_default_touches", (long)[press numberOfTouchesRequired], 1);
    [press setButtonMask:0x3];
    [press setMinimumPressDuration:0.75];
    [press setAllowableMovement:12.0];
    [press setNumberOfTouchesRequired:2];
    check_int("press_set_mask", (long)[press buttonMask], 3);
    check_double("press_set_minDur", (double)[press minimumPressDuration], 0.75);
    check_double("press_set_allowMov", (double)[press allowableMovement], 12.0);
    check_int("press_set_touches", (long)[press numberOfTouchesRequired], 2);

    // 8. NSTouch
    NSTouch *touch = [[[NSTouch alloc] init] autorelease];
    check_bool("touch_super", class_getSuperclass([NSTouch class]) == [NSObject class], YES);
    check_bool("touch_nonnull", touch != nil, YES);
    check_int("touch_phase", (long)[touch phase], 0);
    check_bool("touch_resting", [touch isResting], NO);
    check_double("touch_norm_x", (double)[touch normalizedPosition].x, 0.0);
    check_double("touch_norm_y", (double)[touch normalizedPosition].y, 0.0);
    check_double("touch_dev_w", (double)[touch deviceSize].width, 0.0);
    check_double("touch_dev_h", (double)[touch deviceSize].height, 0.0);
    NSTouch *touchCopy = [[touch copy] autorelease];
    check_bool("touch_copy", [touchCopy isKindOfClass:[NSTouch class]], YES);

    printf("CHECKS=%d\nFAILS=%d\nAPP-ITERM2-1-PROBE-DONE\n", g_checks, g_fails);
    [pool release];
    return g_fails == 0 ? 0 : 1;
}
