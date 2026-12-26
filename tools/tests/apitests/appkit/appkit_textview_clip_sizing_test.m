/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Verify NSTextView snaps its frame and text container width to its enclosing
 * NSClipView bounds width when installed in an NSScrollView with a vertical
 * scroller, so the right edge is not hidden under the scroller. */

#import <AppKit/AppKit.h>
#import <math.h>
#import <stdio.h>

static int g_fails = 0;

static void check(int cond, const char *name) {
    if (!cond) {
        printf("CHECK %s: FAIL\n", name);
        g_fails++;
    } else {
        printf("CHECK %s: PASS\n", name);
    }
}

int main(void) {
    @autoreleasepool {
        NSScrollView *scroll = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, 620, 460)];
        [scroll setHasVerticalScroller:YES];
        [scroll setScrollerStyle:NSScrollerStyleLegacy];
        [scroll tile];

        NSSize contentSize = [scroll contentSize];
        printf("scroll contentSize=%.2fx%.2f\n", contentSize.width, contentSize.height);
        check(contentSize.width > 0.0 && contentSize.width < 620.0,
              "scroll_content_narrower_than_frame");

        /* Install an NSTextView initialized with the full scroll view frame (620pt) */
        NSTextView *tv = [[NSTextView alloc] initWithFrame:NSMakeRect(0, 0, 620, 460)];
        [tv setHorizontallyResizable:NO];
        [tv setVerticallyResizable:YES];
        [tv setAutoresizingMask:NSViewWidthSizable];
        [[tv textContainer] setWidthTracksTextView:YES];
        [scroll setDocumentView:tv];

        CGFloat tvW = [tv frame].size.width;
        CGFloat tcW = [[tv textContainer] containerSize].width;
        printf("after setDocumentView: tvW=%.2f tcW=%.2f contentW=%.2f\n", tvW, tcW,
               contentSize.width);

        check(fabs(tvW - contentSize.width) < 0.5, "textview_width_matches_clipview");
        check(tcW <= contentSize.width + 0.5 && tcW > contentSize.width - 20.0,
              "textcontainer_width_fits_clipview");

        /* Resize scroll view narrower and confirm NSTextView tracks the new clip width */
        [scroll setFrameSize:NSMakeSize(400, 460)];
        NSSize narrowContent = [scroll contentSize];
        CGFloat narrowTvW = [tv frame].size.width;
        printf("after resize 400: tvW=%.2f contentW=%.2f\n", narrowTvW, narrowContent.width);
        check(fabs(narrowTvW - narrowContent.width) < 0.5, "textview_width_tracks_resize");

        printf("SUMMARY appkit_textview_clip_sizing_test fails=%d\n", g_fails);
    }
    return g_fails ? 1 : 0;
}
