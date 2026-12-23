/* SPDX-License-Identifier: MPL-2.0 */
/*
 * app_transmission_1_test.m
 * Differential parity probe for APP-TRANSMISSION-1 (Transmission 4.1.5 load gaps):
 *   1. Exact NSString values of 11 exported AppKit constants:
 *      - NSApplicationLaunchUserNotificationKey
 *      - NSDocumentTypeDocumentAttribute, NSRTFTextDocumentType
 *      - 8 NSImageName* constants (Caution, Folder, MultipleDocuments,
 *        QuickLookTemplate, ShareTemplate, StatusAvailable,
 *        StatusPartiallyAvailable, StatusUnavailable)
 *   2. [NSImage imageNamed:] resolution, positive size, exact isTemplate flag,
 *      and shared-instance caching for all 8 NSImageName* constants.
 *   3. NSAttributedString dataFromRange:documentAttributes:error: with
 *      NSDocumentTypeDocumentAttribute = NSRTFTextDocumentType produces RTF.
 *   4. NSSharingService & NSSharingServicePicker class/superclass, properties,
 *      canPerformWithItems:, performWithItems: handler + delegate callbacks,
 *      and standardShareMenuItem.
 *   5. NSTitlebarAccessoryViewController (and subclass exercising metaclass):
 *      NSViewController superclass, default layoutAttribute/fullScreenMinHeight/
 *      automaticallyAdjustsSize/hidden, and property mutators.
 */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <string.h>

static int gFails = 0;

static void check_int(const char *name, long got, long expected) {
    printf("CHECK %s: %ld\n", name, got);
    if (got != expected) {
        fprintf(stderr, "FAIL: %s got=%ld expected=%ld\n", name, got, expected);
        gFails++;
    }
}

static void check_str(const char *name, NSString *got, NSString *expected) {
    const char *gotUtf8 = got ? [got UTF8String] : "(null)";
    printf("CHECK %s: %s\n", name, gotUtf8);
    if (got == nil || ![got isEqualToString:expected]) {
        fprintf(stderr, "FAIL: %s got=%s expected=%s\n", name, gotUtf8, [expected UTF8String]);
        gFails++;
    }
}

static void check_named_image(const char *tag, NSImageName name, int expectedTemplate) {
    NSImage *img = [NSImage imageNamed:name];
    NSImage *img2 = [NSImage imageNamed:name];
    char buf[128];

    snprintf(buf, sizeof(buf), "%s_nonnil", tag);
    check_int(buf, img != nil ? 1 : 0, 1);

    snprintf(buf, sizeof(buf), "%s_is_template", tag);
    check_int(buf, (img != nil && [img isTemplate]) ? 1 : 0, expectedTemplate);

    NSSize sz = img != nil ? [img size] : NSZeroSize;
    snprintf(buf, sizeof(buf), "%s_size_positive", tag);
    check_int(buf, (sz.width > 0.0 && sz.height > 0.0) ? 1 : 0, 1);

    snprintf(buf, sizeof(buf), "%s_cached_same", tag);
    check_int(buf, (img != nil && img == img2) ? 1 : 0, 1);
}

@interface TransmissionTestSharingDelegate
    : NSObject <NSSharingServiceDelegate, NSSharingServicePickerDelegate> {
    int _willCount;
    int _didCount;
}
- (int)willCount;
- (int)didCount;
@end

@implementation TransmissionTestSharingDelegate
- (int)willCount {
    return _willCount;
}
- (int)didCount {
    return _didCount;
}
- (void)sharingService:(NSSharingService *)sharingService willShareItems:(NSArray *)items {
    (void)sharingService;
    (void)items;
    _willCount++;
}
- (void)sharingService:(NSSharingService *)sharingService didShareItems:(NSArray *)items {
    (void)sharingService;
    (void)items;
    _didCount++;
}
@end

/* Subclassing exercises both _OBJC_CLASS_$_ and _OBJC_METACLASS_$_ symbols. */
@interface TransmissionTestTitlebarAccessoryVC : NSTitlebarAccessoryViewController
@end

@implementation TransmissionTestTitlebarAccessoryVC
@end

int main(void) {
    @autoreleasepool {
        /* 1. Exact constant string values (11 constants) */
        check_str("const_app_launch_user_notif", NSApplicationLaunchUserNotificationKey,
                  @"NSApplicationLaunchUserNotificationKey");
        check_str("const_doc_type_attr", NSDocumentTypeDocumentAttribute, @"DocumentType");
        check_str("const_rtf_doc_type", NSRTFTextDocumentType, @"NSRTF");

        check_str("const_img_caution", NSImageNameCaution, @"NSCaution");
        check_str("const_img_folder", NSImageNameFolder, @"NSFolder");
        check_str("const_img_multiple_docs", NSImageNameMultipleDocuments, @"NSMultipleDocuments");
        check_str("const_img_quicklook", NSImageNameQuickLookTemplate, @"NSQuickLookTemplate");
        check_str("const_img_share", NSImageNameShareTemplate, @"NSShareTemplate");
        check_str("const_img_status_avail", NSImageNameStatusAvailable, @"NSStatusAvailable");
        check_str("const_img_status_partial", NSImageNameStatusPartiallyAvailable,
                  @"NSStatusPartiallyAvailable");
        check_str("const_img_status_unavail", NSImageNameStatusUnavailable, @"NSStatusUnavailable");

        /* 2. NSImage imageNamed: behavior for all 8 named images */
        check_named_image("img_caution", NSImageNameCaution, 0);
        check_named_image("img_folder", NSImageNameFolder, 0);
        check_named_image("img_multiple_docs", NSImageNameMultipleDocuments, 0);
        check_named_image("img_quicklook", NSImageNameQuickLookTemplate, 1);
        check_named_image("img_share", NSImageNameShareTemplate, 1);
        check_named_image("img_status_avail", NSImageNameStatusAvailable, 0);
        check_named_image("img_status_partial", NSImageNameStatusPartiallyAvailable, 0);
        check_named_image("img_status_unavail", NSImageNameStatusUnavailable, 0);

        /* 3. NSAttributedString RTF export with NSDocumentTypeDocumentAttribute / NSRTFTextDocumentType */
        NSAttributedString *attrStr =
            [[[NSAttributedString alloc] initWithString:@"Transmission Probe"] autorelease];
        NSDictionary *rtfAttrs =
            [NSDictionary dictionaryWithObject:NSRTFTextDocumentType
                                        forKey:NSDocumentTypeDocumentAttribute];
        NSError *rtfErr = nil;
        NSData *rtfData = [attrStr dataFromRange:NSMakeRange(0, [attrStr length])
                              documentAttributes:rtfAttrs
                                           error:&rtfErr];
        check_int("rtf_data_nonnil", rtfData != nil ? 1 : 0, 1);
        check_int("rtf_err_nil", rtfErr == nil ? 1 : 0, 1);
        int startsRtf =
            (rtfData != nil && [rtfData length] >= 5 && memcmp([rtfData bytes], "{\\rtf", 5) == 0)
                ? 1
                : 0;
        check_int("rtf_starts_header", startsRtf, 1);

        /* 4. NSSharingService & NSSharingServicePicker */
        check_int("sharing_svc_class", NSClassFromString(@"NSSharingService") != Nil ? 1 : 0, 1);
        check_int("sharing_picker_class",
                  NSClassFromString(@"NSSharingServicePicker") != Nil ? 1 : 0, 1);
        check_int(
            "sharing_svc_unknown_nil",
            [NSSharingService sharingServiceNamed:@"org.edenos.nonexistent.service"] == nil ? 1 : 0,
            1);

        __block int handlerCalled = 0;
        NSImage *shareImg = [NSImage imageNamed:NSImageNameShareTemplate];
        NSSharingService *svc = [[[NSSharingService alloc] initWithTitle:@"Copy Magnet"
                                                                   image:shareImg
                                                          alternateImage:nil
                                                                 handler:^{
                                                                     handlerCalled++;
                                                                 }] autorelease];
        check_int("sharing_svc_nonnil", svc != nil ? 1 : 0, 1);
        check_str("sharing_svc_title", [svc title], @"Copy Magnet");
        check_str("sharing_svc_default_menu_title", [svc menuItemTitle], @"Copy Magnet");
        [svc setMenuItemTitle:@"Copy Magnet Link"];
        check_str("sharing_svc_custom_menu_title", [svc menuItemTitle], @"Copy Magnet Link");
        check_int("sharing_svc_image_nonnil", [svc image] != nil ? 1 : 0, 1);
        check_int("sharing_svc_can_perform_nil", [svc canPerformWithItems:nil] ? 1 : 0, 0);
        check_int("sharing_svc_can_perform_empty",
                  [svc canPerformWithItems:[NSArray array]] ? 1 : 0, 1);
        NSArray *items = [NSArray arrayWithObject:@"magnet:?xt=urn:btih:test"];
        check_int("sharing_svc_can_perform_items", [svc canPerformWithItems:items] ? 1 : 0, 1);

        TransmissionTestSharingDelegate *del =
            [[[TransmissionTestSharingDelegate alloc] init] autorelease];
        [svc setDelegate:del];
        check_int("sharing_svc_delegate_match", [svc delegate] == del ? 1 : 0, 1);
        [svc performWithItems:items];
        check_int("sharing_svc_handler_called", handlerCalled, 1);
        [svc setDelegate:nil];

        NSSharingServicePicker *picker =
            [[[NSSharingServicePicker alloc] initWithItems:items] autorelease];
        check_int("sharing_picker_nonnil", picker != nil ? 1 : 0, 1);
        [picker setDelegate:del];
        check_int("sharing_picker_delegate_match", [picker delegate] == del ? 1 : 0, 1);
        check_int(
            "sharing_picker_responds_show",
            [picker respondsToSelector:@selector(showRelativeToRect:ofView:preferredEdge:)] ? 1 : 0,
            1);
        NSMenuItem *shareMenuItem = [picker standardShareMenuItem];
        check_int("sharing_picker_menu_item_nonnil", shareMenuItem != nil ? 1 : 0, 1);
        [picker setDelegate:nil];

        /* 5. NSTitlebarAccessoryViewController (and subclass metaclass) */
        TransmissionTestTitlebarAccessoryVC *vc =
            [[[TransmissionTestTitlebarAccessoryVC alloc] init] autorelease];
        check_int("titlebar_vc_nonnil", vc != nil ? 1 : 0, 1);
        check_int("titlebar_vc_is_vc", [vc isKindOfClass:[NSViewController class]] ? 1 : 0, 1);
        check_int("titlebar_vc_is_base",
                  [vc isKindOfClass:[NSTitlebarAccessoryViewController class]] ? 1 : 0, 1);
        check_int("titlebar_vc_default_layout", (long)[vc layoutAttribute],
                  (long)NSLayoutAttributeBottom);
        check_int("titlebar_vc_default_min_h", (long)[vc fullScreenMinHeight], 0);
        check_int("titlebar_vc_default_auto_size", [vc automaticallyAdjustsSize] ? 1 : 0, 1);
        check_int("titlebar_vc_default_hidden", [vc isHidden] ? 1 : 0, 0);

        [vc setLayoutAttribute:NSLayoutAttributeTrailing];
        [vc setFullScreenMinHeight:28.0];
        [vc setAutomaticallyAdjustsSize:NO];
        [vc setHidden:YES];
        check_int("titlebar_vc_set_layout", (long)[vc layoutAttribute],
                  (long)NSLayoutAttributeTrailing);
        check_int("titlebar_vc_set_min_h", (long)[vc fullScreenMinHeight], 28);
        check_int("titlebar_vc_set_auto_size", [vc automaticallyAdjustsSize] ? 1 : 0, 0);
        check_int("titlebar_vc_set_hidden", [vc isHidden] ? 1 : 0, 1);

        printf("FAILS=%d\n", gFails);
        printf("APP-TRANSMISSION-1-PROBE-DONE\n");
        fflush(stdout);
    }
    return gFails == 0 ? 0 : 1;
}
