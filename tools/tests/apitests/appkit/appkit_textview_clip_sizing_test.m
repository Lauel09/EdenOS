/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Verify NSTextView sizing when installed in an NSScrollView with a legacy
 * vertical scroller and when the scroll view is resized:
 * 1. Wrapping text view (empty and with 40 long lines) refits width to clip
 *    width and grows height to fit wrapped text.
 * 2. Horizontally resizable text view with long lines keeps its content width
 *    so long lines remain scrollable, and stays wide after scroll view resize.
 * 3. Horizontally resizable empty text view shrinks to clip width.
 * 4. Non-vertically-resizable text view snaps width to clip width without
 *    growing its height to clip height. */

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

static NSScrollView *makeLegacyScrollView(CGFloat w, CGFloat h) {
    NSScrollView *scroll = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, w, h)];
    [scroll setHasVerticalScroller:YES];
    [scroll setHasHorizontalScroller:NO];
    [scroll setAutohidesScrollers:NO];
    [scroll setScrollerStyle:NSScrollerStyleLegacy];
    [scroll tile];
    return scroll;
}

static NSString *makeLongLinesText(int count) {
    NSMutableString *s = [NSMutableString string];
    for (int i = 0; i < count; i++) {
        [s appendFormat:@"Line %02d: The quick brown fox jumps over the lazy dog repeatedly to "
                        @"exceed six hundred points easily in one single unwrapped line of text.\n",
                        i + 1];
    }
    return s;
}

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        NSString *longText = makeLongLinesText(40);
        NSFont *font = [NSFont userFontOfSize:13.0];

        /* Case 0: empty wrapping view installed in legacy scroll view */
        {
            NSScrollView *scroll = makeLegacyScrollView(620, 460);
            NSSize contentSize = [scroll contentSize];
            printf("case0 scroll contentSize=%.2fx%.2f\n", contentSize.width, contentSize.height);
            check(contentSize.width > 0.0 && contentSize.width < 620.0,
                  "scroll_content_narrower_than_frame");

            NSTextView *tv = [[NSTextView alloc] initWithFrame:NSMakeRect(0, 0, 620, 460)];
            [tv setHorizontallyResizable:NO];
            [tv setVerticallyResizable:YES];
            [tv setAutoresizingMask:NSViewWidthSizable];
            [[tv textContainer] setWidthTracksTextView:YES];
            [scroll setDocumentView:tv];

            CGFloat tvW = [tv frame].size.width;
            CGFloat tcW = [[tv textContainer] containerSize].width;
            printf("case0 after setDocumentView: tvW=%.2f tcW=%.2f contentW=%.2f\n", tvW, tcW,
                   contentSize.width);
            check(fabs(tvW - contentSize.width) < 0.5, "textview_width_matches_clipview");
            check(tcW <= contentSize.width + 0.5 && tcW > contentSize.width - 20.0,
                  "textcontainer_width_fits_clipview");

            [scroll setFrameSize:NSMakeSize(400, 460)];
            NSSize narrowContent = [scroll contentSize];
            CGFloat narrowTvW = [tv frame].size.width;
            printf("case0 after resize 400: tvW=%.2f contentW=%.2f\n", narrowTvW,
                   narrowContent.width);
            check(fabs(narrowTvW - narrowContent.width) < 0.5, "textview_width_tracks_resize");
        }

        /* Case 1: wraps, 40 long lines, initial 1200x697 -> snaps width to clip, refits height > 900 */
        {
            NSScrollView *scroll = makeLegacyScrollView(620, 460);
            NSSize clip = [scroll contentSize];

            NSTextView *tv = [[NSTextView alloc] initWithFrame:NSMakeRect(0, 0, 1200, 697)];
            [tv setMinSize:NSMakeSize(0, 0)];
            [tv setMaxSize:NSMakeSize(1e7, 1e7)];
            [tv setHorizontallyResizable:NO];
            [tv setVerticallyResizable:YES];
            [tv setAutoresizingMask:NSViewWidthSizable];
            [[tv textContainer] setContainerSize:NSMakeSize(1200, 1e7)];
            [[tv textContainer] setWidthTracksTextView:YES];
            [tv setFont:font];
            [tv setString:longText];
            [[tv layoutManager] ensureLayoutForTextContainer:[tv textContainer]];
            [tv sizeToFit];
            NSSize before = [tv frame].size;

            [scroll setDocumentView:tv];
            [[tv layoutManager] ensureLayoutForTextContainer:[tv textContainer]];
            NSSize after = [tv frame].size;
            printf("case1 wraps 40 lines: before=%.2fx%.2f after=%.2fx%.2f clip=%.2fx%.2f\n",
                   before.width, before.height, after.width, after.height, clip.width, clip.height);
            check(fabs(after.width - clip.width) < 0.5, "case1_wraps_width_matches_clip");
            check(after.height > before.height + 100.0, "case1_wraps_height_grows_on_refit");

            /* Resize scroll view narrower -> height must grow further */
            [scroll setFrameSize:NSMakeSize(360, 460)];
            [[tv layoutManager] ensureLayoutForTextContainer:[tv textContainer]];
            NSSize narrowClip = [scroll contentSize];
            NSSize narrowAfter = [tv frame].size;
            printf("case1 after resize 360: after=%.2fx%.2f clip=%.2fx%.2f\n", narrowAfter.width,
                   narrowAfter.height, narrowClip.width, narrowClip.height);
            check(fabs(narrowAfter.width - narrowClip.width) < 0.5,
                  "case1_resize_width_matches_clip");
            check(narrowAfter.height > after.height + 100.0, "case1_resize_height_grows_further");
        }

        /* Case 2: horizontally resizable, 40 long lines -> stays wider than clip, scrollable */
        {
            NSScrollView *scroll = makeLegacyScrollView(620, 460);
            NSSize clip = [scroll contentSize];

            NSTextView *tv = [[NSTextView alloc] initWithFrame:NSMakeRect(0, 0, 1200, 697)];
            [tv setMinSize:NSMakeSize(0, 0)];
            [tv setMaxSize:NSMakeSize(1e7, 1e7)];
            [tv setHorizontallyResizable:YES];
            [tv setVerticallyResizable:YES];
            [tv setAutoresizingMask:NSViewWidthSizable | NSViewHeightSizable];
            [[tv textContainer] setContainerSize:NSMakeSize(1e7, 1e7)];
            [[tv textContainer] setWidthTracksTextView:NO];
            [tv setFont:font];
            [tv setString:longText];
            [[tv layoutManager] ensureLayoutForTextContainer:[tv textContainer]];
            [tv sizeToFit];
            NSSize before = [tv frame].size;

            [scroll setDocumentView:tv];
            [[tv layoutManager] ensureLayoutForTextContainer:[tv textContainer]];
            NSSize after = [tv frame].size;
            printf(
                "case2 h-resizable long lines: before=%.2fx%.2f after=%.2fx%.2f clip=%.2fx%.2f\n",
                before.width, before.height, after.width, after.height, clip.width, clip.height);
            check(after.width > clip.width + 100.0 && fabs(after.width - before.width) < 2.0,
                  "case2_hresiz_long_keeps_width");
            check(fabs(after.height - before.height) < 2.0, "case2_hresiz_long_keeps_height");

            /* Resize scroll view narrower -> horizontally resizable long lines must stay wide */
            [scroll setFrameSize:NSMakeSize(360, 460)];
            [[tv layoutManager] ensureLayoutForTextContainer:[tv textContainer]];
            NSSize narrowClip = [scroll contentSize];
            NSSize narrowAfter = [tv frame].size;
            printf("case2 after resize 360: after=%.2fx%.2f clip=%.2fx%.2f\n", narrowAfter.width,
                   narrowAfter.height, narrowClip.width, narrowClip.height);
            check(narrowAfter.width > narrowClip.width + 100.0 &&
                      fabs(narrowAfter.width - before.width) < 2.0,
                  "case2_resize_keeps_long_width");
        }

        /* Case 3: horizontally resizable, empty, 2000x460 -> shrinks to clip width x clip height */
        {
            NSScrollView *scroll = makeLegacyScrollView(620, 460);
            NSSize clip = [scroll contentSize];

            NSTextView *tv = [[NSTextView alloc] initWithFrame:NSMakeRect(0, 0, 2000, 460)];
            [tv setMinSize:NSMakeSize(0, 0)];
            [tv setMaxSize:NSMakeSize(1e7, 1e7)];
            [tv setHorizontallyResizable:YES];
            [tv setVerticallyResizable:YES];
            [[tv textContainer] setContainerSize:NSMakeSize(1e7, 1e7)];
            [[tv textContainer] setWidthTracksTextView:NO];

            [scroll setDocumentView:tv];
            [[tv layoutManager] ensureLayoutForTextContainer:[tv textContainer]];
            NSSize after = [tv frame].size;
            printf("case3 h-resizable empty 2000x460: after=%.2fx%.2f clip=%.2fx%.2f\n",
                   after.width, after.height, clip.width, clip.height);
            check(fabs(after.width - clip.width) < 0.5, "case3_hresiz_empty_snaps_width_to_clip");
            check(fabs(after.height - clip.height) < 0.5, "case3_hresiz_empty_matches_clip_height");
        }

        /* Case 4: not vertically resizable, 300x200 -> width snaps to clip, height stays 200 */
        {
            NSScrollView *scroll = makeLegacyScrollView(620, 460);
            NSSize clip = [scroll contentSize];

            NSTextView *tv = [[NSTextView alloc] initWithFrame:NSMakeRect(0, 0, 300, 200)];
            [tv setMinSize:NSMakeSize(0, 0)];
            [tv setMaxSize:NSMakeSize(1e7, 1e7)];
            [tv setHorizontallyResizable:NO];
            [tv setVerticallyResizable:NO];
            [tv setAutoresizingMask:NSViewWidthSizable];
            [[tv textContainer] setWidthTracksTextView:YES];

            [scroll setDocumentView:tv];
            [[tv layoutManager] ensureLayoutForTextContainer:[tv textContainer]];
            NSSize after = [tv frame].size;
            printf("case4 not-vresiz 300x200: after=%.2fx%.2f clip=%.2fx%.2f\n", after.width,
                   after.height, clip.width, clip.height);
            check(fabs(after.width - clip.width) < 0.5, "case4_not_vresiz_width_matches_clip");
            check(fabs(after.height - 200.0) < 0.5, "case4_not_vresiz_keeps_height_200");
        }

        printf("SUMMARY appkit_textview_clip_sizing_test fails=%d\n", g_fails);
    }
    return g_fails ? 1 : 0;
}
