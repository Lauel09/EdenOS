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

        printf("FAILS=%d\n", g_fails);
        printf("APPKIT-NSTEXTCONTAINER-PADDING-PROBE-DONE\n");
    }
    return g_fails ? 1 : 0;
}
