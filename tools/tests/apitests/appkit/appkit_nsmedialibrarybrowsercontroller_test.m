/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSMediaLibraryBrowserController shared state. */
#import <AppKit/AppKit.h>
#include <stdio.h>

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        NSMediaLibraryBrowserController *controller =
            [NSMediaLibraryBrowserController sharedMediaLibraryBrowserController];
        check(controller != nil, "shared_instance_exists");
        check(controller == [NSMediaLibraryBrowserController sharedMediaLibraryBrowserController],
              "singleton_stable");
        check(!controller.isVisible, "default_not_visible");
        check(CGRectEqualToRect(controller.frame, CGRectZero), "default_frame_zero");
        check(controller.mediaLibraries == 0, "default_media_libraries_zero");
        check(NSMediaLibraryAudio == 1 && NSMediaLibraryImage == 2 && NSMediaLibraryMovie == 4,
              "media_library_option_bits");

        [controller togglePanel:nil];
        check(controller.isVisible, "toggle_panel_shows");
        [controller togglePanel:nil];
        check(!controller.isVisible, "toggle_panel_hides");

        controller.visible = YES;
        check(controller.isVisible, "visible_set");
        controller.frame = CGRectMake(10, 20, 800, 600);
        check(controller.frame.origin.x == 10 && controller.frame.origin.y == 20 &&
                  controller.frame.size.width == 800 && controller.frame.size.height == 600,
              "frame_set");
        controller.mediaLibraries = NSMediaLibraryImage | NSMediaLibraryMovie;
        check(controller.mediaLibraries == (NSMediaLibraryImage | NSMediaLibraryMovie),
              "media_libraries_set");
        controller.visible = NO;
    }
    printf("SUMMARY appkit_nsmedialibrarybrowsercontroller_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
