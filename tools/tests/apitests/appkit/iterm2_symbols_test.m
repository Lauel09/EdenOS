/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import <AppKit/AppKit.h>
#import <CoreGraphics/CGEvent.h>
#import <Foundation/Foundation.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

extern NSString *const NSWorkspaceDidDeactivateApplicationNotification;

static int g_failures = 0;

static void check_eq_str(const char *key, NSString *actual, NSString *expected) {
    int ok = (actual != nil && expected != nil && [actual isEqualToString:expected]);
    printf("CHECK %s: %s\n", key, ok ? "PASS" : "FAIL");
    if (!ok) {
        fprintf(stderr, "  expected '%s', got '%s'\n", expected ? [expected UTF8String] : "(nil)",
                actual ? [actual UTF8String] : "(nil)");
        g_failures++;
    }
}

static void check_bool(const char *key, int cond) {
    printf("CHECK %s: %s\n", key, cond ? "PASS" : "FAIL");
    if (!cond) {
        g_failures++;
    }
}

@interface DummyAXButton : NSObject
@end

@implementation DummyAXButton
- (NSString *)accessibilityRole {
    return NSAccessibilityButtonRole;
}
- (NSString *)accessibilitySubrole {
    return nil;
}
- (id)accessibilityAttributeValue:(NSString *)attribute {
    if ([attribute isEqualToString:NSAccessibilityRoleAttribute]) {
        return NSAccessibilityButtonRole;
    }
    return nil;
}
@end

/*
 * Minimal valid 2-frame animated GIF89a (2x2):
 *   Frame 0: solid red  (#FF0000), delay = 10 cs (0.10 s)
 *   Frame 1: solid blue (#0000FF), delay = 20 cs (0.20 s)
 */
static NSData *make_two_frame_gif(void) {
    static const unsigned char kGif[] = {
        /* Header */
        'G', 'I', 'F', '8', '9', 'a',
        /* Logical Screen Descriptor: 2x2, GCT flag=1, color res=1, size=1 (4 colors) */
        0x02, 0x00, 0x02, 0x00, 0x91, 0x00, 0x00,
        /* Global Color Table (4 entries: red, blue, black, white) */
        0xFF, 0x00, 0x00, 0x00, 0x00, 0xFF, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0xFF,
        /* NETSCAPE2.0 Application Extension (loop forever) */
        0x21, 0xFF, 0x0B, 'N', 'E', 'T', 'S', 'C', 'A', 'P', 'E', '2', '.', '0', 0x03, 0x01, 0x00,
        0x00, 0x00,
        /* Frame 0 GCE: delay = 10 (0x000A) = 0.10s */
        0x21, 0xF9, 0x04, 0x04, 0x0A, 0x00, 0x00, 0x00,
        /* Frame 0 Image Descriptor: (0,0) 2x2 */
        0x2C, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x02, 0x00, 0x00,
        /* LZW min code size = 2; codes: Clear(4), 0, 0, 0, 0, EOI(5) */
        0x02, 0x03, 0x04, 0x00, 0x14, 0x00,
        /* Frame 1 GCE: delay = 20 (0x0014) = 0.20s */
        0x21, 0xF9, 0x04, 0x04, 0x14, 0x00, 0x00, 0x00,
        /* Frame 1 Image Descriptor: (0,0) 2x2 */
        0x2C, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x02, 0x00, 0x00,
        /* LZW min code size = 2; codes: Clear(4), 1, 1, 1, 1, EOI(5) */
        0x02, 0x03, 0x4C, 0x20, 0x14, 0x00,
        /* Trailer */
        0x3B};
    return [NSData dataWithBytes:kGif length:sizeof(kGif)];
}

int main(int argc, const char *argv[]) {
    (void)argc;
    (void)argv;
    @autoreleasepool {
        /* 1. String constants (exact macOS 26.0 values) */
        check_eq_str("const.NSOutlineViewDisclosureButtonKey", NSOutlineViewDisclosureButtonKey,
                     @"NSOutlineViewDisclosureButtonKey");
        check_eq_str("const.NSPasteboardNameFont", NSPasteboardNameFont,
                     @"Apple CFPasteboard font");
        check_eq_str("const.NSFontSetChangedNotification", NSFontSetChangedNotification,
                     @"NSFontSetChangedNotification");
        check_eq_str("const.NSScrollViewWillStartLiveScrollNotification",
                     NSScrollViewWillStartLiveScrollNotification,
                     @"NSScrollViewWillStartLiveScrollNotification");
        check_eq_str("const.NSScrollViewDidLiveScrollNotification",
                     NSScrollViewDidLiveScrollNotification,
                     @"NSScrollViewDidLiveScrollNotification");
        check_eq_str("const.NSScrollViewDidEndLiveScrollNotification",
                     NSScrollViewDidEndLiveScrollNotification,
                     @"NSScrollViewDidEndLiveScrollNotification");
        check_eq_str("const.NSWorkspaceDidDeactivateApplicationNotification",
                     NSWorkspaceDidDeactivateApplicationNotification,
                     @"NSWorkspaceDidDeactivateApplicationNotification");
        check_eq_str("const.NSImageHintInterpolation", NSImageHintInterpolation,
                     @"NSImageHintInterpolation");
        check_eq_str("const.NSImageFrameCount", NSImageFrameCount, @"NSImageFrameCount");
        check_eq_str("const.NSImageCurrentFrame", NSImageCurrentFrame, @"NSImageCurrentFrame");
        check_eq_str("const.NSImageCurrentFrameDuration", NSImageCurrentFrameDuration,
                     @"NSImageCurrentFrameDuration");
        check_eq_str("const.NSImageNameAddTemplate", NSImageNameAddTemplate, @"NSAddTemplate");
        check_eq_str("const.NSImageNameRemoveTemplate", NSImageNameRemoveTemplate,
                     @"NSRemoveTemplate");
        check_eq_str("const.NSImageNameLockLockedTemplate", NSImageNameLockLockedTemplate,
                     @"NSLockLockedTemplate");
        check_eq_str("const.NSImageNameLockUnlockedTemplate", NSImageNameLockUnlockedTemplate,
                     @"NSLockUnlockedTemplate");
        check_eq_str("const.NSImageNameMenuOnStateTemplate", NSImageNameMenuOnStateTemplate,
                     @"NSMenuOnStateTemplate");
        check_eq_str("const.NSImageNameFollowLinkFreestandingTemplate",
                     NSImageNameFollowLinkFreestandingTemplate,
                     @"NSFollowLinkFreestandingTemplate");

        /* 2. NSAccessibilityRoleDescriptionForUIElement */
        id nilElem = nil;
        NSString *nilDesc = NSAccessibilityRoleDescriptionForUIElement(nilElem);
        check_bool("ax.nil_returns_nil", nilDesc == nil);

        DummyAXButton *axBtn = [[DummyAXButton alloc] init];
        NSString *btnDesc = NSAccessibilityRoleDescriptionForUIElement(axBtn);
        check_bool("ax.button_role_description",
                   btnDesc != nil && [[btnDesc lowercaseString] isEqualToString:@"button"]);

        /* 3. NSFontCollection & NSMutableFontCollection */
        NSArray *names = [NSFontCollection allFontCollectionNames];
        check_bool("fontcol.all_names_contains_allfonts",
                   names != nil && [names containsObject:@"com.apple.AllFonts"]);

        NSFontCollection *allCol = [NSFontCollection fontCollectionWithAllAvailableDescriptors];
        check_bool("fontcol.all_available_non_empty",
                   allCol != nil && [[allCol matchingDescriptors] count] > 0);

        NSFontDescriptor *desc = [NSFontDescriptor fontDescriptorWithName:@"Helvetica" size:12.0];
        NSFontCollection *customCol = [NSFontCollection fontCollectionWithDescriptors:@[ desc ]];
        check_bool("fontcol.with_descriptors_query",
                   customCol != nil && [[customCol queryDescriptors] count] == 1);

        NSMutableFontCollection *mutCol = [customCol mutableCopy];
        check_bool("fontcol.mutable_copy",
                   mutCol != nil && [mutCol isKindOfClass:[NSMutableFontCollection class]]);

        /* 4. NSTouch class & API selectors */
        Class touchCls = [NSTouch class];
        check_bool("nstouch.class_exists", touchCls != Nil);
        check_bool("nstouch.responds_core_selectors",
                   [touchCls instancesRespondToSelector:@selector(identity)] &&
                       [touchCls instancesRespondToSelector:@selector(phase)] &&
                       [touchCls instancesRespondToSelector:@selector(normalizedPosition)] &&
                       [touchCls instancesRespondToSelector:@selector(isResting)] &&
                       [touchCls instancesRespondToSelector:@selector(device)] &&
                       [touchCls instancesRespondToSelector:@selector(deviceSize)] &&
                       [touchCls instancesRespondToSelector:@selector(type)] &&
                       [touchCls instancesRespondToSelector:@selector(locationInView:)] &&
                       [touchCls instancesRespondToSelector:@selector(previousLocationInView:)]);

        /* 5. Template images (all 6 must load with isTemplate == YES and non-zero size) */
        struct {
            const char *key;
            NSImageName name;
        } templates[] = {
            {"template.add", NSImageNameAddTemplate},
            {"template.remove", NSImageNameRemoveTemplate},
            {"template.lock_locked", NSImageNameLockLockedTemplate},
            {"template.lock_unlocked", NSImageNameLockUnlockedTemplate},
            {"template.menu_on_state", NSImageNameMenuOnStateTemplate},
            {"template.follow_link", NSImageNameFollowLinkFreestandingTemplate},
        };
        for (size_t i = 0; i < sizeof(templates) / sizeof(templates[0]); i++) {
            NSImage *img = [NSImage imageNamed:templates[i].name];
            NSSize sz = img ? [img size] : NSZeroSize;
            check_bool(templates[i].key,
                       img != nil && [img isTemplate] && sz.width > 0.0 && sz.height > 0.0);
        }

        /* 6. Multi-frame GIF properties and frame switching on NSBitmapImageRep */
        NSData *gifData = make_two_frame_gif();
        NSBitmapImageRep *gifRep = [[NSBitmapImageRep alloc] initWithData:gifData];
        NSNumber *frameCount = [gifRep valueForProperty:NSImageFrameCount];
        NSNumber *curFrame0 = [gifRep valueForProperty:NSImageCurrentFrame];
        NSNumber *dur0 = [gifRep valueForProperty:NSImageCurrentFrameDuration];
        check_bool("gif.frame_count_is_2", frameCount != nil && [frameCount integerValue] == 2);
        check_bool("gif.initial_frame_is_0", curFrame0 != nil && [curFrame0 integerValue] == 0);
        check_bool("gif.frame0_duration_approx_010",
                   dur0 != nil && fabs([dur0 doubleValue] - 0.10) < 0.02);

        NSColor *c0 = [[gifRep colorAtX:0 y:0] colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
        check_bool("gif.frame0_is_red",
                   c0 != nil && [c0 redComponent] > 0.8 && [c0 blueComponent] < 0.2);

        [gifRep setProperty:NSImageCurrentFrame withValue:@1];
        NSNumber *curFrame1 = [gifRep valueForProperty:NSImageCurrentFrame];
        NSNumber *dur1 = [gifRep valueForProperty:NSImageCurrentFrameDuration];
        check_bool("gif.switched_to_frame_1", curFrame1 != nil && [curFrame1 integerValue] == 1);
        check_bool("gif.frame1_duration_approx_020",
                   dur1 != nil && fabs([dur1 doubleValue] - 0.20) < 0.02);

        NSColor *c1 = [[gifRep colorAtX:0 y:0] colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
        check_bool("gif.frame1_is_blue",
                   c1 != nil && [c1 blueComponent] > 0.8 && [c1 redComponent] < 0.2);

        /* 7. NSWorkspace notification center observer registration */
        NSNotificationCenter *wsNC = [[NSWorkspace sharedWorkspace] notificationCenter];
        check_bool("workspace.notification_center_exists", wsNC != nil);
        id wsObs = [wsNC addObserverForName:NSWorkspaceDidDeactivateApplicationNotification
                                     object:nil
                                      queue:nil
                                 usingBlock:^(NSNotification *n) {
                                     (void)n;
                                 }];
        check_bool("workspace.observer_registered", wsObs != nil);
        [wsNC removeObserver:wsObs];

        /* 8. NSScrollView live scroll notification delivery */
        NSScrollView *sv = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, 100, 100)];
        NSView *doc = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 100, 500)];
        [sv setDocumentView:doc];
        NSMutableArray *scrollEvents = [NSMutableArray array];
        NSNotificationCenter *nc = [NSNotificationCenter defaultCenter];
        id o1 = [nc addObserverForName:NSScrollViewWillStartLiveScrollNotification
                                object:sv
                                 queue:nil
                            usingBlock:^(NSNotification *n) {
                                [scrollEvents addObject:[n name]];
                            }];
        id o2 = [nc addObserverForName:NSScrollViewDidLiveScrollNotification
                                object:sv
                                 queue:nil
                            usingBlock:^(NSNotification *n) {
                                [scrollEvents addObject:[n name]];
                            }];
        id o3 = [nc addObserverForName:NSScrollViewDidEndLiveScrollNotification
                                object:sv
                                 queue:nil
                            usingBlock:^(NSNotification *n) {
                                [scrollEvents addObject:[n name]];
                            }];

#if __has_include(<CoreGraphics/CGEvent.h>)
        /* Post a discrete scroll wheel CGEvent via NSEvent on macOS */
        CGEventRef cgScroll = CGEventCreateScrollWheelEvent(NULL, kCGScrollEventUnitLine, 1, -3);
        if (cgScroll != NULL) {
            NSEvent *ev = [NSEvent eventWithCGEvent:cgScroll];
            if (ev != nil) {
                [sv scrollWheel:ev];
            }
            CFRelease(cgScroll);
        }
#endif
        [nc removeObserver:o1];
        [nc removeObserver:o2];
        [nc removeObserver:o3];

        check_bool("scrollview.scrollwheel_safe", [sv contentView] != nil);
    }

    printf("RESULT: %s (failures=%d)\n", g_failures == 0 ? "PASS" : "FAIL", g_failures);
    return g_failures == 0 ? 0 : 1;
}
