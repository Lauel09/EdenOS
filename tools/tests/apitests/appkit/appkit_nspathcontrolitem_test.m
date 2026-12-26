/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSPathControlItem title sync, URL and image. */
#import <AppKit/AppKit.h>
#include <stdio.h>

@interface NSPathControlItem (OraclePrivate)
- (void)setURL:(NSURL *)URL;
@end

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        NSPathControlItem *item = [[NSPathControlItem alloc] init];
        check(item.URL == nil, "url_default_nil");
        check(item.image == nil, "image_default_nil");

        item.title = @"Documents";
        check([item.title isEqualToString:@"Documents"], "title_set");
        check([item.attributedTitle.string isEqualToString:@"Documents"],
              "attributed_title_tracks_title");

        item.attributedTitle = [[NSAttributedString alloc] initWithString:@"Reports"];
        check([item.title isEqualToString:@"Reports"], "title_tracks_attributed_title");
        check([item.attributedTitle.string isEqualToString:@"Reports"], "attributed_title_set");

        NSURL *url = [NSURL fileURLWithPath:@"/Users/me/Documents"];
        [item setURL:url];
        check([item.URL.path isEqualToString:@"/Users/me/Documents"], "url_set");

        NSImage *image = [[NSImage alloc] init];
        item.image = image;
        check(item.image == image, "image_set");
    }
    printf("SUMMARY appkit_nspathcontrolitem_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
