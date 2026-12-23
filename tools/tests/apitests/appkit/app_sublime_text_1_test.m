/* SPDX-License-Identifier: MPL-2.0 */
/*
 * app_sublime_text_1_test.m
 * Differential parity probe for APP-SUBLIME-TEXT-1 (Sublime Text 4215 load gaps):
 *   1. Exact NSString values of the 5 exported AppKit constants:
 *      - NSImageNameTouchBarAddTemplate
 *      - NSImageNameTouchBarBookmarksTemplate
 *      - NSImageNameTouchBarGoDownTemplate
 *      - NSImageNameTouchBarGoUpTemplate
 *      - NSWorkspaceLaunchConfigurationArguments
 *   2. [NSImage imageNamed:] returns non-nil, positive-size template NSImage for
 *      each of the 4 TouchBar template names (and caches the shared instance).
 *   3. NSWorkspace launchApplicationAtURL:options:configuration:error: responds
 *      and returns nil + non-nil NSError for a nonexistent URL with
 *      NSWorkspaceLaunchConfigurationArguments in configuration.
 */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <stdio.h>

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

static void check_touchbar_image(const char *tag, NSImageName name) {
    NSImage *img = [NSImage imageNamed:name];
    NSImage *img2 = [NSImage imageNamed:name];
    char buf[128];

    snprintf(buf, sizeof(buf), "%s_nonnil", tag);
    check_int(buf, img != nil ? 1 : 0, 1);

    snprintf(buf, sizeof(buf), "%s_is_template", tag);
    check_int(buf, (img != nil && [img isTemplate]) ? 1 : 0, 1);

    NSSize sz = img != nil ? [img size] : NSZeroSize;
    snprintf(buf, sizeof(buf), "%s_size_positive", tag);
    check_int(buf, (sz.width > 0.0 && sz.height > 0.0) ? 1 : 0, 1);

    snprintf(buf, sizeof(buf), "%s_cached_same", tag);
    check_int(buf, (img != nil && img == img2) ? 1 : 0, 1);
}

int main(void) {
    @autoreleasepool {
        /* 1. Exact constant string values */
        check_str("const_touchbar_add", NSImageNameTouchBarAddTemplate, @"NSTouchBarAddTemplate");
        check_str("const_touchbar_bookmarks", NSImageNameTouchBarBookmarksTemplate,
                  @"NSTouchBarBookmarksTemplate");
        check_str("const_touchbar_go_down", NSImageNameTouchBarGoDownTemplate,
                  @"NSTouchBarGoDownTemplate");
        check_str("const_touchbar_go_up", NSImageNameTouchBarGoUpTemplate,
                  @"NSTouchBarGoUpTemplate");
        check_str("const_ws_launch_args", NSWorkspaceLaunchConfigurationArguments,
                  @"NSWorkspaceLaunchConfigurationArguments");

        /* 2. NSImage imageNamed: behavior for TouchBar templates */
        check_touchbar_image("img_add", NSImageNameTouchBarAddTemplate);
        check_touchbar_image("img_bookmarks", NSImageNameTouchBarBookmarksTemplate);
        check_touchbar_image("img_go_down", NSImageNameTouchBarGoDownTemplate);
        check_touchbar_image("img_go_up", NSImageNameTouchBarGoUpTemplate);

        /* 3. NSWorkspace launch configuration key and missing-URL error handling */
        NSWorkspace *ws = [NSWorkspace sharedWorkspace];
        check_int("ws_nonnil", ws != nil ? 1 : 0, 1);
        check_int(
            "ws_responds_launch_url",
            [ws respondsToSelector:@selector(launchApplicationAtURL:options:configuration:error:)]
                ? 1
                : 0,
            1);

        NSDictionary *cfg = [NSDictionary
            dictionaryWithObject:[NSArray arrayWithObjects:@"--version", @"sample.txt", nil]
                          forKey:NSWorkspaceLaunchConfigurationArguments];
        NSArray *cfgArgs = [cfg objectForKey:@"NSWorkspaceLaunchConfigurationArguments"];
        check_int("ws_cfg_lookup_count", cfgArgs != nil ? (long)[cfgArgs count] : -1, 2);

        NSURL *missingURL =
            [NSURL fileURLWithPath:@"/nonexistent/eden-app-sublime-text-1-probe.app"];
        NSError *err = nil;
        NSRunningApplication *launched = [ws launchApplicationAtURL:missingURL
                                                            options:0
                                                      configuration:cfg
                                                              error:&err];
        check_int("ws_launch_missing_nil", launched == nil ? 1 : 0, 1);
        check_int("ws_launch_missing_error_nonnil", err != nil ? 1 : 0, 1);

        printf("FAILS=%d\n", gFails);
        printf("APP-SUBLIME-TEXT-1-PROBE-DONE\n");
        fflush(stdout);
    }
    return gFails == 0 ? 0 : 1;
}
