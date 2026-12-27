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

        /* Case 5: standalone 300x200 view respects initial minSize, minSize 0x0, and maxSize */
        {
            NSMutableString *s60 = [NSMutableString string];
            for (int i = 0; i < 60; i++) {
                [s60 appendFormat:@"Line %02d\n", i + 1];
            }

            NSTextView *tv = [[NSTextView alloc] initWithFrame:NSMakeRect(0, 0, 300, 200)];
            NSSize initMin = [tv minSize];
            printf("case5 standalone init min=%.2fx%.2f\n", initMin.width, initMin.height);
            check(fabs(initMin.width - 300.0) < 0.5 && fabs(initMin.height - 200.0) < 0.5,
                  "case5_standalone_init_minsize_300x200");

            [tv setFont:font];
            [tv setString:@"Short"];
            [[tv layoutManager] ensureLayoutForTextContainer:[tv textContainer]];
            [tv sizeToFit];
            NSSize f1 = [tv frame].size;
            printf("case5 standalone short sizeToFit=%.2fx%.2f\n", f1.width, f1.height);
            check(fabs(f1.width - 300.0) < 0.5 && fabs(f1.height - 200.0) < 0.5,
                  "case5_standalone_short_stays_300x200");

            [tv setMinSize:NSMakeSize(0, 0)];
            [[tv layoutManager] ensureLayoutForTextContainer:[tv textContainer]];
            [tv sizeToFit];
            NSSize f2 = [tv frame].size;
            printf("case5 standalone min 0x0 short=%.2fx%.2f\n", f2.width, f2.height);
            check(fabs(f2.width - 300.0) < 0.5 && f2.height >= 10.0 && f2.height <= 25.0,
                  "case5_standalone_min0_shrinks_to_one_line");

            NSTextView *tvMax = [[NSTextView alloc] initWithFrame:NSMakeRect(0, 0, 300, 200)];
            [tvMax setFont:font];
            [tvMax setMaxSize:NSMakeSize(300, 250)];
            [tvMax setString:s60];
            [[tvMax layoutManager] ensureLayoutForTextContainer:[tvMax textContainer]];
            [tvMax sizeToFit];
            NSSize f3 = [tvMax frame].size;
            printf("case5 standalone max 300x250 60L=%.2fx%.2f\n", f3.width, f3.height);
            check(fabs(f3.width - 300.0) < 0.5 && fabs(f3.height - 250.0) < 0.5,
                  "case5_standalone_max_300x250_clamps_60_lines");

            NSTextView *tvGrow = [[NSTextView alloc] initWithFrame:NSMakeRect(0, 0, 300, 200)];
            [tvGrow setFont:font];
            [tvGrow setString:s60];
            [[tvGrow layoutManager] ensureLayoutForTextContainer:[tvGrow textContainer]];
            [tvGrow sizeToFit];
            NSSize f4 = [tvGrow frame].size;
            printf("case5 standalone default max 60L=%.2fx%.2f\n", f4.width, f4.height);
            check(fabs(f4.width - 300.0) < 0.5 && f4.height > 600.0,
                  "case5_standalone_default_max_grows_60_lines");
        }

        /* Case 6: NSTextView inside a plain NSView (not an NSClipView) */
        {
            NSMutableString *s60 = [NSMutableString string];
            for (int i = 0; i < 60; i++) {
                [s60 appendFormat:@"Line %02d\n", i + 1];
            }

            NSView *parent = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 500, 400)];
            NSTextView *tv = [[NSTextView alloc] initWithFrame:NSMakeRect(10, 10, 300, 200)];
            [tv setFont:font];
            [tv setString:@"Short"];
            [parent addSubview:tv];
            [[tv layoutManager] ensureLayoutForTextContainer:[tv textContainer]];
            [tv sizeToFit];
            NSSize f1 = [tv frame].size;
            printf("case6 plain NSView short=%.2fx%.2f\n", f1.width, f1.height);
            check(fabs(f1.width - 300.0) < 0.5 && fabs(f1.height - 200.0) < 0.5,
                  "case6_plain_nsview_short_stays_300x200");

            [tv setMinSize:NSMakeSize(0, 0)];
            [[tv layoutManager] ensureLayoutForTextContainer:[tv textContainer]];
            [tv sizeToFit];
            NSSize f2 = [tv frame].size;
            printf("case6 plain NSView min 0x0 short=%.2fx%.2f\n", f2.width, f2.height);
            check(fabs(f2.width - 300.0) < 0.5 && f2.height >= 10.0 && f2.height <= 25.0,
                  "case6_plain_nsview_min0_shrinks_to_one_line");

            [tv setMaxSize:NSMakeSize(300, 250)];
            [tv setString:s60];
            [[tv layoutManager] ensureLayoutForTextContainer:[tv textContainer]];
            [tv sizeToFit];
            NSSize f3 = [tv frame].size;
            printf("case6 plain NSView max 300x250 60L=%.2fx%.2f\n", f3.width, f3.height);
            check(fabs(f3.width - 300.0) < 0.5 && fabs(f3.height - 250.0) < 0.5,
                  "case6_plain_nsview_max_300x250_clamps_60_lines");
        }

        /* Case 7: field editor respects minSize and maxSize on both axes */
        {
            NSTextView *fe = [[NSTextView alloc] initWithFrame:NSMakeRect(0, 0, 200, 24)];
            [fe setFieldEditor:YES];
            [fe setFont:font];
            [fe setString:@"Hi"];
            [[fe layoutManager] ensureLayoutForTextContainer:[fe textContainer]];
            [fe sizeToFit];
            NSSize f1 = [fe frame].size;
            printf("case7 fieldEditor short=%.2fx%.2f\n", f1.width, f1.height);
            check(fabs(f1.width - 200.0) < 0.5 && fabs(f1.height - 24.0) < 0.5,
                  "case7_field_editor_short_stays_200x24");

            [fe setHorizontallyResizable:YES];
            [fe setVerticallyResizable:YES];
            [fe setMinSize:NSMakeSize(120, 20)];
            [fe setMaxSize:NSMakeSize(260, 40)];
            [[fe textContainer] setContainerSize:NSMakeSize(1e7, 1e7)];
            [[fe textContainer] setWidthTracksTextView:NO];
            [fe setString:@"Hi"];
            [[fe layoutManager] ensureLayoutForTextContainer:[fe textContainer]];
            [fe sizeToFit];
            NSSize f2 = [fe frame].size;
            printf("case7 fieldEditor hRes min 120x20 short=%.2fx%.2f\n", f2.width, f2.height);
            check(fabs(f2.width - 120.0) < 0.5 && fabs(f2.height - 20.0) < 0.5,
                  "case7_field_editor_clamps_to_min_120x20");

            [fe setString:@"A very long single-line string that easily exceeds two hundred sixty "
                          @"points in width for field editor clamping"];
            [[fe layoutManager] ensureLayoutForTextContainer:[fe textContainer]];
            [fe sizeToFit];
            NSSize f3 = [fe frame].size;
            printf("case7 fieldEditor hRes max 260x40 long=%.2fx%.2f\n", f3.width, f3.height);
            check(fabs(f3.width - 260.0) < 0.5 && fabs(f3.height - 20.0) < 0.5,
                  "case7_field_editor_clamps_to_max_260");
        }

        /* Case 8: setFrameSize lowers minSize and raises maxSize (height and width) */
        {
            /* 8a: 300x200 -> setFrameSize 300x100 lowers minSize; grow to 300x400 + sizeToFit ->
             * 300x100 */
            NSTextView *tv = [[NSTextView alloc] initWithFrame:NSMakeRect(0, 0, 300, 200)];
            [tv setFont:font];
            [tv setString:@"Short"];
            [tv setFrameSize:NSMakeSize(300, 100)];
            NSSize min1 = [tv minSize];
            [[tv layoutManager] ensureLayoutForTextContainer:[tv textContainer]];
            [tv sizeToFit];
            NSSize fit1 = [tv frame].size;
            printf("case8a shrink 300x100: min=%.2fx%.2f fit=%.2fx%.2f\n", min1.width, min1.height,
                   fit1.width, fit1.height);
            check(fabs(min1.width - 300.0) < 0.5 && fabs(min1.height - 100.0) < 0.5,
                  "case8a_setframesize_lowers_min_height");
            check(fabs(fit1.width - 300.0) < 0.5 && fabs(fit1.height - 100.0) < 0.5,
                  "case8a_sizetofit_keeps_300x100");

            [tv setFrameSize:NSMakeSize(300, 400)];
            [[tv layoutManager] ensureLayoutForTextContainer:[tv textContainer]];
            [tv sizeToFit];
            NSSize fit2 = [tv frame].size;
            printf("case8a grow 300x400 then sizeToFit: fit=%.2fx%.2f\n", fit2.width, fit2.height);
            check(fabs(fit2.width - 300.0) < 0.5 && fabs(fit2.height - 100.0) < 0.5,
                  "case8a_grow_then_sizetofit_returns_to_300x100");

            /* 8b: zero frame -> setFrameSize 300x200 keeps minSize 0x0, maxSize 300x1e7 */
            NSTextView *tv0 = [[NSTextView alloc] initWithFrame:NSZeroRect];
            [tv0 setFont:font];
            [tv0 setString:@"Short"];
            [tv0 setFrameSize:NSMakeSize(300, 200)];
            NSSize min0 = [tv0 minSize];
            NSSize max0 = [tv0 maxSize];
            [[tv0 layoutManager] ensureLayoutForTextContainer:[tv0 textContainer]];
            [tv0 sizeToFit];
            NSSize fit0 = [tv0 frame].size;
            printf("case8b zero->300x200: min=%.2fx%.2f max=%.2fx%.2f fit=%.2fx%.2f\n", min0.width,
                   min0.height, max0.width, max0.height, fit0.width, fit0.height);
            check(fabs(min0.width) < 0.5 && fabs(min0.height) < 0.5, "case8b_zero_keeps_min_0x0");
            check(fabs(max0.width - 300.0) < 0.5 && max0.height >= 1e6,
                  "case8b_zero_raises_max_width_to_300");
            check(fabs(fit0.width - 300.0) < 0.5 && fit0.height >= 10.0 && fit0.height <= 25.0,
                  "case8b_zero_sizetofit_one_line");

            /* 8c: width shrink/grow with horizontallyResizable = NO */
            NSTextView *tvW0 = [[NSTextView alloc] initWithFrame:NSMakeRect(0, 0, 300, 200)];
            [tvW0 setFont:font];
            [tvW0 setString:@"Short"];
            [tvW0 setFrameSize:NSMakeSize(150, 200)];
            NSSize minW0 = [tvW0 minSize];
            [tvW0 setFrameSize:NSMakeSize(450, 200)];
            NSSize maxW0 = [tvW0 maxSize];
            [[tvW0 layoutManager] ensureLayoutForTextContainer:[tvW0 textContainer]];
            [tvW0 sizeToFit];
            NSSize fitW0 = [tvW0 frame].size;
            printf("case8c hRes=NO: min=%.2fx%.2f max=%.2fx%.2f fit=%.2fx%.2f\n", minW0.width,
                   minW0.height, maxW0.width, maxW0.height, fitW0.width, fitW0.height);
            check(fabs(minW0.width - 150.0) < 0.5 && fabs(minW0.height - 200.0) < 0.5,
                  "case8c_hres_no_shrink_lowers_min_width");
            check(fabs(maxW0.width - 450.0) < 0.5, "case8c_hres_no_grow_raises_max_width");
            check(fabs(fitW0.width - 450.0) < 0.5 && fabs(fitW0.height - 200.0) < 0.5,
                  "case8c_hres_no_sizetofit_keeps_450x200");

            /* 8d: width shrink/grow with horizontallyResizable = YES */
            NSTextView *tvW1 = [[NSTextView alloc] initWithFrame:NSMakeRect(0, 0, 300, 200)];
            [tvW1 setHorizontallyResizable:YES];
            [tvW1 setFont:font];
            [tvW1 setString:@"Short"];
            [tvW1 setFrameSize:NSMakeSize(150, 200)];
            NSSize minW1 = [tvW1 minSize];
            [tvW1 setFrameSize:NSMakeSize(450, 200)];
            NSSize maxW1 = [tvW1 maxSize];
            [[tvW1 layoutManager] ensureLayoutForTextContainer:[tvW1 textContainer]];
            [tvW1 sizeToFit];
            NSSize fitW1 = [tvW1 frame].size;
            printf("case8d hRes=YES: min=%.2fx%.2f max=%.2fx%.2f fit=%.2fx%.2f\n", minW1.width,
                   minW1.height, maxW1.width, maxW1.height, fitW1.width, fitW1.height);
            check(fabs(minW1.width - 150.0) < 0.5 && fabs(minW1.height - 200.0) < 0.5,
                  "case8d_hres_yes_shrink_lowers_min_width");
            check(fabs(maxW1.width - 450.0) < 0.5, "case8d_hres_yes_grow_raises_max_width");
            check(fabs(fitW1.width - 150.0) < 0.5 && fabs(fitW1.height - 200.0) < 0.5,
                  "case8d_hres_yes_sizetofit_clamps_to_min_150");

            /* 8e: zero frame -> setFrameSize 300x200 with horizontallyResizable = YES */
            NSTextView *tv0h = [[NSTextView alloc] initWithFrame:NSZeroRect];
            [tv0h setHorizontallyResizable:YES];
            [tv0h setFont:font];
            [tv0h setString:@"Short"];
            [tv0h setFrameSize:NSMakeSize(300, 200)];
            NSSize min0h = [tv0h minSize];
            NSSize max0h = [tv0h maxSize];
            [[tv0h layoutManager] ensureLayoutForTextContainer:[tv0h textContainer]];
            [tv0h sizeToFit];
            NSSize fit0h = [tv0h frame].size;
            printf("case8e zero->300x200 hRes=YES: min=%.2fx%.2f max=%.2fx%.2f fit=%.2fx%.2f\n",
                   min0h.width, min0h.height, max0h.width, max0h.height, fit0h.width, fit0h.height);
            check(fabs(min0h.width) < 0.5 && fabs(min0h.height) < 0.5,
                  "case8e_zero_hres_yes_keeps_min_0x0");
            check(fabs(max0h.width - 300.0) < 0.5, "case8e_zero_hres_yes_raises_max_width_300");
            check(fit0h.width > 10.0 && fit0h.width < 100.0 && fit0h.height >= 10.0 &&
                      fit0h.height <= 25.0,
                  "case8e_zero_hres_yes_sizetofit_fits_text");
        }

        printf("SUMMARY appkit_textview_clip_sizing_test fails=%d\n", g_fails);
        printf("FAILS=%d\n", g_fails);
        printf("APPKIT-TEXTVIEW-CLIP-SIZING-PROBE-DONE\n");
    }
    return g_fails ? 1 : 0;
}
