/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/*
 * Parity test for NSTextContainer.lineFragmentPadding:
 * - Default value is 5.0 pt for initWithContainerSize: and NSTextView's container.
 * - Getter and setter ABI encodings use CGFloat ('d' on 64-bit), not float ('f').
 * - lineFragmentRectForProposedRect:... does not inset by lineFragmentPadding.
 * - NSLayoutManager places glyphs at x == lineFragmentPadding and shifts glyphs
 *   when lineFragmentPadding changes (0.0 and 12.5).
 *
 * Measured on macOS 26.0 (Build 25A354, arm64).
 */
#import <AppKit/AppKit.h>
#import <objc/runtime.h>
#import <math.h>
#import <stdio.h>
#import <string.h>

static int g_fails = 0;

static void check(int cond, const char *name, const char *detail) {
    if (cond) {
        printf("CHECK %s: PASS\n", name);
    } else {
        printf("CHECK %s: FAIL (%s)\n", name, detail ? detail : "");
        g_fails++;
    }
}

static int approx(CGFloat a, CGFloat b, CGFloat tol) {
    return fabs((double)(a - b)) <= (double)tol;
}

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];

        /* 1. Default padding for initWithContainerSize: */
        NSTextContainer *tc =
            [[NSTextContainer alloc] initWithContainerSize:NSMakeSize(200.0, 100.0)];
        CGFloat defPad = [tc lineFragmentPadding];
        char buf[160];
        snprintf(buf, sizeof(buf), "got=%.3f expected=5.000", (double)defPad);
        check(approx(defPad, 5.0, 0.01), "default_padding_initWithContainerSize", buf);

        /* 2. ABI encoding: getter returns CGFloat ('d' on 64-bit), setter takes CGFloat */
        Method getM =
            class_getInstanceMethod([NSTextContainer class], @selector(lineFragmentPadding));
        Method setM =
            class_getInstanceMethod([NSTextContainer class], @selector(setLineFragmentPadding:));
        char retType[32] = {0};
        char argType[32] = {0};
        if (getM)
            method_getReturnType(getM, retType, sizeof(retType));
        if (setM)
            method_getArgumentType(setM, 2, argType, sizeof(argType));
        const char *expectedEnc = @encode(CGFloat);
        snprintf(buf, sizeof(buf), "got=%s expected=%s", retType, expectedEnc);
        check(strcmp(retType, expectedEnc) == 0, "abi_getter_returns_CGFloat", buf);
        snprintf(buf, sizeof(buf), "got=%s expected=%s", argType, expectedEnc);
        check(strcmp(argType, expectedEnc) == 0, "abi_setter_takes_CGFloat", buf);

        /* 3. lineFragmentRectForProposedRect: does NOT subtract lineFragmentPadding */
        NSRect remaining = NSMakeRect(-1, -1, -1, -1);
        NSRect lf = [tc lineFragmentRectForProposedRect:NSMakeRect(0.0, 0.0, 200.0, 20.0)
                                         sweepDirection:NSLineSweepRight
                                      movementDirection:NSLineMovesDown
                                          remainingRect:&remaining];
        snprintf(buf, sizeof(buf), "got=(%.2f,%.2f,%.2f,%.2f) expected=(0,0,200,20)",
                 (double)lf.origin.x, (double)lf.origin.y, (double)lf.size.width,
                 (double)lf.size.height);
        check(approx(lf.origin.x, 0.0, 0.01) && approx(lf.size.width, 200.0, 0.01),
              "lineFragmentRect_not_inset_by_padding", buf);

        /* 4. Precision round-trip for CGFloat setter/getter */
        [tc setLineFragmentPadding:7.25];
        CGFloat pad725 = [tc lineFragmentPadding];
        snprintf(buf, sizeof(buf), "got=%.3f expected=7.250", (double)pad725);
        check(approx(pad725, 7.25, 0.001), "set_get_padding_roundtrip", buf);
        [tc release];

        /* 5. NSTextView default container padding and layout geometry */
        NSTextView *tv = [[NSTextView alloc] initWithFrame:NSMakeRect(0.0, 0.0, 200.0, 100.0)];
        NSTextContainer *tvTC = [tv textContainer];
        NSLayoutManager *lm = [tv layoutManager];
        CGFloat tvDefPad = [tvTC lineFragmentPadding];
        snprintf(buf, sizeof(buf), "got=%.3f expected=5.000", (double)tvDefPad);
        check(approx(tvDefPad, 5.0, 0.01), "textview_default_padding_5", buf);

        NSAttributedString *hello = [[NSAttributedString alloc]
            initWithString:@"Hello"
                attributes:@{NSFontAttributeName : [NSFont systemFontOfSize:13.0]}];
        [[tv textStorage] setAttributedString:hello];
        [hello release];
        [lm ensureLayoutForTextContainer:tvTC];

        NSPoint loc5 = [lm locationForGlyphAtIndex:0];
        snprintf(buf, sizeof(buf), "loc5.x=%.2f expected=5.00", (double)loc5.x);
        check(approx(loc5.x, 5.0, 0.05), "layout_glyph_origin_x_is_5", buf);

        /* 6. Changing lineFragmentPadding invalidates layout and shifts glyph origin */
        [tvTC setLineFragmentPadding:0.0];
        [lm ensureLayoutForTextContainer:tvTC];

        NSPoint loc0 = [lm locationForGlyphAtIndex:0];
        snprintf(buf, sizeof(buf), "loc0.x=%.2f expected=0.00", (double)loc0.x);
        check(approx(loc0.x, 0.0, 0.05), "layout_glyph_origin_x_is_0_when_pad_0", buf);

        [tvTC setLineFragmentPadding:12.5];
        [lm ensureLayoutForTextContainer:tvTC];

        NSPoint loc12 = [lm locationForGlyphAtIndex:0];
        snprintf(buf, sizeof(buf), "loc12.x=%.2f expected=12.50", (double)loc12.x);
        check(approx(loc12.x, 12.5, 0.05), "layout_glyph_origin_x_tracks_fractional_padding", buf);

        [tv release];

        /* 7. usedRect, lineFragmentRect, and sizeToFit on horizontally resizable view
         *    Measured on macOS 26.0 with "Hello wide world" @ 13pt system font:
         *    pad=0  -> used=(0,0,99.84,16),  lf.x=0, loc.x=0,  sizeToFit.w=100
         *    pad=5  -> used=(0,0,109.84,16), lf.x=0, loc.x=5,  sizeToFit.w=110
         *    pad=12 -> used=(0,0,123.84,16), lf.x=0, loc.x=12, sizeToFit.w=124
         */
        NSTextView *htv = [[NSTextView alloc] initWithFrame:NSMakeRect(0.0, 0.0, 300.0, 40.0)];
        [htv setMinSize:NSMakeSize(0.0, 0.0)];
        [htv setMaxSize:NSMakeSize(1e7, 1e7)];
        [htv setHorizontallyResizable:YES];
        [htv setVerticallyResizable:YES];
        NSTextContainer *htc = [htv textContainer];
        [htc setContainerSize:NSMakeSize(1e7, 1e7)];
        [htc setWidthTracksTextView:NO];
        NSLayoutManager *hlm = [htv layoutManager];
        NSAttributedString *wide = [[NSAttributedString alloc]
            initWithString:@"Hello wide world"
                attributes:@{NSFontAttributeName : [NSFont systemFontOfSize:13.0]}];
        [[htv textStorage] setAttributedString:wide];
        [wide release];

        CGFloat pads[3] = {0.0, 5.0, 12.0};
        CGFloat baseUsedW = 0.0;
        for (int idx = 0; idx < 3; idx++) {
            CGFloat p = pads[idx];
            [htc setLineFragmentPadding:p];
            [hlm ensureLayoutForTextContainer:htc];
            NSRect lfR = [hlm lineFragmentRectForGlyphAtIndex:0 effectiveRange:NULL];
            NSRect usedR = [hlm lineFragmentUsedRectForGlyphAtIndex:0 effectiveRange:NULL];
            NSPoint locP = [hlm locationForGlyphAtIndex:0];
            [htv sizeToFit];
            CGFloat fitW = [htv frame].size.width;
            if (idx == 0)
                baseUsedW = usedR.size.width;
            CGFloat expectedUsedW = baseUsedW + 2.0 * p;
            CGFloat expectedFitW = ceil(expectedUsedW);

            char cname[96];
            snprintf(cname, sizeof(cname), "usedRect_pad_%.0f", (double)p);
            snprintf(buf, sizeof(buf), "lf.x=%.2f used=(%.2f,%.2f) expectedW=%.2f loc.x=%.2f",
                     (double)lfR.origin.x, (double)usedR.origin.x, (double)usedR.size.width,
                     (double)expectedUsedW, (double)locP.x);
            check(approx(lfR.origin.x, 0.0, 0.05) && approx(usedR.origin.x, 0.0, 0.05) &&
                      approx(usedR.size.width, expectedUsedW, 0.05) && approx(locP.x, p, 0.05) &&
                      baseUsedW > 40.0,
                  cname, buf);

            snprintf(cname, sizeof(cname), "sizeToFit_horiz_pad_%.0f", (double)p);
            snprintf(buf, sizeof(buf), "fitW=%.2f expected=%.2f (usedW=%.2f)", (double)fitW,
                     (double)expectedFitW, (double)usedR.size.width);
            check(approx(fitW, expectedFitW, 1.0), cname, buf);
        }

        /* Fixed-width container: lineFragmentRect starts at x=0 and spans full width */
        [htv setHorizontallyResizable:NO];
        [htc setContainerSize:NSMakeSize(200.0, 100.0)];
        [htc setLineFragmentPadding:5.0];
        [hlm ensureLayoutForTextContainer:htc];
        NSRect fixedLF = [hlm lineFragmentRectForGlyphAtIndex:0 effectiveRange:NULL];
        NSRect fixedUsed = [hlm lineFragmentUsedRectForGlyphAtIndex:0 effectiveRange:NULL];
        snprintf(buf, sizeof(buf), "lf=(%.2f,%.2f) used=(%.2f,%.2f) expectedUsedW=%.2f",
                 (double)fixedLF.origin.x, (double)fixedLF.size.width, (double)fixedUsed.origin.x,
                 (double)fixedUsed.size.width, (double)(baseUsedW + 10.0));
        check(approx(fixedLF.origin.x, 0.0, 0.05) && approx(fixedLF.size.width, 200.0, 0.05) &&
                  approx(fixedUsed.origin.x, 0.0, 0.05) &&
                  approx(fixedUsed.size.width, baseUsedW + 10.0, 0.05),
              "fixed_container_lf_and_usedRect", buf);
        [htv release];

        /* 8. Field editors use lineFragmentPadding == 2.0 on macOS */
        NSWindow *win = [[NSWindow alloc] initWithContentRect:NSMakeRect(0.0, 0.0, 300.0, 120.0)
                                                    styleMask:NSWindowStyleMaskTitled
                                                      backing:NSBackingStoreBuffered
                                                        defer:NO];
        NSText *fe = [win fieldEditor:YES forObject:nil];
        CGFloat fePad = [fe isKindOfClass:[NSTextView class]]
                            ? [[(NSTextView *)fe textContainer] lineFragmentPadding]
                            : -1.0;
        snprintf(buf, sizeof(buf), "got=%.2f expected=2.00", (double)fePad);
        check(approx(fePad, 2.0, 0.01), "window_field_editor_padding_2", buf);

        NSTextField *tf = [[NSTextField alloc] initWithFrame:NSMakeRect(10.0, 10.0, 200.0, 24.0)];
        [tf setStringValue:@"Field"];
        [[win contentView] addSubview:tf];
        [win makeFirstResponder:tf];
        NSText *tfFE = [tf currentEditor];
        CGFloat tfPad = [tfFE isKindOfClass:[NSTextView class]]
                            ? [[(NSTextView *)tfFE textContainer] lineFragmentPadding]
                            : -1.0;
        snprintf(buf, sizeof(buf), "got=%.2f expected=2.00", (double)tfPad);
        check(approx(tfPad, 2.0, 0.01), "textfield_field_editor_padding_2", buf);

        NSSearchField *sf =
            [[NSSearchField alloc] initWithFrame:NSMakeRect(10.0, 44.0, 200.0, 24.0)];
        [sf setStringValue:@"Search"];
        [[win contentView] addSubview:sf];
        [win makeFirstResponder:sf];
        NSText *sfFE = [sf currentEditor];
        CGFloat sfPad = [sfFE isKindOfClass:[NSTextView class]]
                            ? [[(NSTextView *)sfFE textContainer] lineFragmentPadding]
                            : -1.0;
        snprintf(buf, sizeof(buf), "got=%.2f expected=2.00", (double)sfPad);
        check(approx(sfPad, 2.0, 0.01), "searchfield_field_editor_padding_2", buf);

        [sf release];
        [tf release];
        [win setReleasedWhenClosed:NO];
        [win close];
        [win release];

        printf("FAILS=%d\n", g_fails);
        printf("APPKIT-NSTEXTCONTAINER-PADDING-PROBE-DONE\n");
    }
    return g_fails ? 1 : 0;
}
