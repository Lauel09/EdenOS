/*
 * SPDX-License-Identifier: MPL-2.0
 * app_vlc_2_test.m
 *
 * Differential AppKit reproducer for APP-VLC-2 (VLC 3.0.24 live arm64 HVF
 * launch crash):
 * Unmodified VLC 3.0.24 loads VLCStatusBarIconMainMenu.nib (and MainWindow.nib)
 * as bplist00 keyed archives containing NSIBUserDefinedRuntimeAttributesConnector
 * objects (keys: NSObject, NSKeyPaths, NSValues). MainWindow.nib also archives
 * NSPanGestureRecognizer. On macOS AppKit, both classes exist and unarchive +
 * establish KVC runtime attributes cleanly. On EdenOS, Frameworks/AppKit/
 * omits NSIBUserDefinedRuntimeAttributesConnector (and NSPanGestureRecognizer),
 * throwing NSInvalidUnarchiveOperationException in
 * -[NSIBObjectData initWithCoder:] -> -[NSKeyedUnarchiver decodeClassFromDictionary:].
 */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <stdio.h>

@interface AppVlc2Target : NSObject <NSCoding> {
    BOOL _toggle;
    BOOL _hideWhenZero;
    NSInteger _tagValue;
}
@property (nonatomic, assign) BOOL toggle;
@property (nonatomic, assign) BOOL hideWhenZero;
@property (nonatomic, assign) NSInteger tagValue;
@end

@implementation AppVlc2Target
@synthesize toggle = _toggle;
@synthesize hideWhenZero = _hideWhenZero;
@synthesize tagValue = _tagValue;

- (void)encodeWithCoder:(NSCoder *)coder {
    (void)coder;
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    (void)coder;
    return [super init];
}
@end

/* Helper class that encodes with the exact NSIBUserDefinedRuntimeAttributesConnector
 * keyed-archive schema emitted by Interface Builder in VLC's nibs. */
@interface AppVlc2ConnectorArchiver : NSObject <NSCoding> {
    id _object;
    NSArray *_keyPaths;
    NSArray *_values;
}
- (instancetype)initWithObject:(id)obj keyPaths:(NSArray *)kp values:(NSArray *)vals;
@end

@implementation AppVlc2ConnectorArchiver
- (instancetype)initWithObject:(id)obj keyPaths:(NSArray *)kp values:(NSArray *)vals {
    self = [super init];
    if (self) {
        _object = [obj retain];
        _keyPaths = [kp retain];
        _values = [vals retain];
    }
    return self;
}

- (void)dealloc {
    [_object release];
    [_keyPaths release];
    [_values release];
    [super dealloc];
}

- (Class)classForKeyedArchiver {
    Class cls = NSClassFromString(@"NSIBUserDefinedRuntimeAttributesConnector");
    return cls != Nil ? cls : [super classForKeyedArchiver];
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeObject:_object forKey:@"NSObject"];
    [coder encodeObject:_keyPaths forKey:@"NSKeyPaths"];
    [coder encodeObject:_values forKey:@"NSValues"];
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    (void)coder;
    return [super init];
}
@end

@interface NSObject (AppVlc2ConnectorSPI)
- (void)replaceObject:(id)oldObject withObject:(id)newObject;
- (void)establishConnection;
@end

static int g_fails = 0;

static void check_int(const char *key, int got, int expected) {
    printf("CHECK %s: %d\n", key, got);
    if (got != expected) {
        fprintf(stderr, "FAIL: %s got=%d expected=%d\n", key, got, expected);
        g_fails++;
    }
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    @autoreleasepool {
        /* 1. Ensure AppKit runtime classes are registered. */
        (void)[NSApplication sharedApplication];

        Class runtimeAttrCls = NSClassFromString(@"NSIBUserDefinedRuntimeAttributesConnector");
        check_int("runtime_attr_connector_class_exists", runtimeAttrCls != Nil ? 1 : 0, 1);

        Class panGestureCls = NSClassFromString(@"NSPanGestureRecognizer");
        check_int("pan_gesture_recognizer_class_exists", panGestureCls != Nil ? 1 : 0, 1);

        /* 2. Build a keyed archive using the exact IB class name and keys
         *    (NSObject, NSKeyPaths, NSValues) found in VLCStatusBarIconMainMenu.nib
         *    and MainWindow.nib. */
        AppVlc2Target *placeholder = [[AppVlc2Target alloc] init];
        AppVlc2ConnectorArchiver *writer = [[AppVlc2ConnectorArchiver alloc]
            initWithObject:placeholder
                  keyPaths:@[ @"toggle", @"hideWhenZero", @"tagValue" ]
                    values:@[ @YES, @YES, @42 ]];

        NSMutableData *archiveData = [NSMutableData data];
        NSKeyedArchiver *archiver =
            [[NSKeyedArchiver alloc] initForWritingWithMutableData:archiveData];
        [archiver setClassName:@"NSIBUserDefinedRuntimeAttributesConnector"
                      forClass:[AppVlc2ConnectorArchiver class]];
        [archiver encodeObject:writer forKey:@"root"];
        [archiver finishEncoding];
        [archiver release];
        [writer release];
        [placeholder release];

        /* 3. Unarchive and verify replaceObject:withObject: + establishConnection. */
        int unarchived_ok = 0;
        int replace_ok = 0;
        int establish_ok = 0;
        AppVlc2Target *realTarget = [[AppVlc2Target alloc] init];

        @try {
            NSKeyedUnarchiver *unarchiver =
                [[NSKeyedUnarchiver alloc] initForReadingWithData:archiveData];
            id connector = [unarchiver decodeObjectForKey:@"root"];
            [unarchiver finishDecoding];
            [unarchiver release];

            if (connector != nil) {
                unarchived_ok = 1;
                id origObj = [connector valueForKey:@"object"];
                if (origObj != nil &&
                    [connector respondsToSelector:@selector(replaceObject:withObject:)]) {
                    [connector replaceObject:origObj withObject:realTarget];
                    replace_ok = ([connector valueForKey:@"object"] == realTarget) ? 1 : 0;
                }
                if ([connector respondsToSelector:@selector(establishConnection)]) {
                    [connector establishConnection];
                    establish_ok = 1;
                }
            }
        } @catch (NSException *ex) {
            fprintf(stderr, "EXCEPTION: %s: %s\n", ex.name ? ex.name.UTF8String : "(null)",
                    ex.reason ? ex.reason.UTF8String : "(null)");
        }

        check_int("runtime_attr_unarchive_ok", unarchived_ok, 1);
        check_int("runtime_attr_replace_object_ok", replace_ok, 1);
        check_int("runtime_attr_establish_no_throw", establish_ok, 1);
        check_int("target_toggle_applied", realTarget.toggle ? 1 : 0, 1);
        check_int("target_hideWhenZero_applied", realTarget.hideWhenZero ? 1 : 0, 1);
        check_int("target_tagValue_applied", (int)realTarget.tagValue, 42);

        [realTarget release];

        /* 4. Verify NSPanGestureRecognizer is alloc/init-able (MainWindow.nib). */
        int pan_init_ok = 0;
        if (panGestureCls != Nil) {
            id pan = [[panGestureCls alloc] init];
            pan_init_ok = (pan != nil) ? 1 : 0;
            [pan release];
        }
        check_int("pan_gesture_init_ok", pan_init_ok, 1);

        /* 5. Verify NSStatusItem setImage:/setAlternateImage:/setMenu:/properties
         *    do not throw and setMenu: retains menu identity (VLCStatusBarIcon
         *    enableMenuIcon sequence; uses alloc/init so headless macOS oracle
         *    runs without requiring a WindowServer session). */
        int status_item_no_throw = 0;
        int status_item_menu_identity = 0;
        int status_item_visible_ok = 0;
        @try {
            NSStatusItem *item = [[NSStatusItem alloc] init];
            if (item != nil) {
                NSImage *img = [[NSImage alloc] initWithSize:NSMakeSize(16.0, 16.0)];
                NSMenu *menu = [[NSMenu alloc] initWithTitle:@"VLCStatusTest"];
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
                [item setHighlightMode:YES];
                [item setEnabled:YES];
                [item setImage:img];
                [item setAlternateImage:img];
#pragma clang diagnostic pop
                [item setMenu:menu];
                [item setBehavior:NSStatusItemBehaviorRemovalAllowed];
                [item setAutosaveName:@"AppVlc2StatusItemTest"];
                [item setVisible:YES];

                status_item_no_throw = 1;
                status_item_menu_identity = ([item menu] == menu) ? 1 : 0;
                status_item_visible_ok = [item isVisible] ? 1 : 0;

                [item release];
                [menu release];
                [img release];
            }
        } @catch (NSException *ex) {
            fprintf(stderr, "STATUS_ITEM_EXCEPTION: %s: %s\n",
                    ex.name ? ex.name.UTF8String : "(null)",
                    ex.reason ? ex.reason.UTF8String : "(null)");
        }
        check_int("status_item_set_image_no_throw", status_item_no_throw, 1);
        check_int("status_item_menu_identity", status_item_menu_identity, 1);
        check_int("status_item_visible_ok", status_item_visible_ok, 1);

        /* 6. Verify NSObject (NSAccessibility) accessibilitySetOverrideValue:forAttribute:
         *    works on NSCell (VLCStatusBarIcon awakeFromNib sets playback button
         *    descriptions via [[btn cell] accessibilitySetOverrideValue:forAttribute:]). */
        int ax_override_responds = 0;
        int ax_override_ret = 0;
        int ax_override_clear_ok = 0;
        @try {
            NSButton *btn = [[NSButton alloc] initWithFrame:NSMakeRect(0, 0, 24, 24)];
            NSCell *cell = [btn cell];
            if (cell != nil) {
                ax_override_responds =
                    [cell respondsToSelector:@selector(accessibilitySetOverrideValue:forAttribute:)]
                        ? 1
                        : 0;
                if (ax_override_responds) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
                    BOOL setOk =
                        [cell accessibilitySetOverrideValue:@"Go to previous item"
                                               forAttribute:NSAccessibilityDescriptionAttribute];
                    ax_override_ret = setOk ? 1 : 0;
                    BOOL clearOk =
                        [cell accessibilitySetOverrideValue:nil
                                               forAttribute:NSAccessibilityDescriptionAttribute];
                    ax_override_clear_ok = clearOk ? 1 : 0;
#pragma clang diagnostic pop
                }
            }
            [btn release];
        } @catch (NSException *ex) {
            fprintf(stderr, "AX_OVERRIDE_EXCEPTION: %s: %s\n",
                    ex.name ? ex.name.UTF8String : "(null)",
                    ex.reason ? ex.reason.UTF8String : "(null)");
        }
        check_int("ax_override_responds", ax_override_responds, 1);
        check_int("ax_override_set_ok", ax_override_ret, 1);
        check_int("ax_override_clear_ok", ax_override_clear_ok, 1);

        /* 7. Verify NSApplication currentSystemPresentationOptions / presentationOptions
         *    (called by VLCMain immediately after VLCStatusBarIcon initialization). */
        int pres_opts_responds =
            [NSApp respondsToSelector:@selector(currentSystemPresentationOptions)] ? 1 : 0;
        int pres_opts_no_throw = 0;
        @try {
            if (pres_opts_responds) {
                (void)[NSApp currentSystemPresentationOptions];
                (void)[NSApp presentationOptions];
                pres_opts_no_throw = 1;
            }
        } @catch (NSException *ex) {
            fprintf(stderr, "PRES_OPTS_EXCEPTION: %s: %s\n",
                    ex.name ? ex.name.UTF8String : "(null)",
                    ex.reason ? ex.reason.UTF8String : "(null)");
        }
        check_int("app_current_system_presentation_options_responds", pres_opts_responds, 1);
        check_int("app_current_system_presentation_options_no_throw", pres_opts_no_throw, 1);

        printf("FAILS=%d\n", g_fails);
        printf("APP-VLC-2-PROBE-DONE\n");
        fflush(stdout);
    }
    return g_fails == 0 ? 0 : 1;
}
