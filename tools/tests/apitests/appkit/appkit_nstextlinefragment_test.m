/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSTextLineFragment storage and geometry. */
#import <AppKit/AppKit.h>
#include <stdio.h>

#ifndef EDEN_NS_TEXT_LINE_FRAGMENT_H
@interface NSTextLineFragment (OraclePrivate)
@property double padding;
@property (getter=isExtra) BOOL extra;
@property (nullable, weak) NSTextLayoutFragment *textLayoutFragment;
- (void)setGlyphOrigin:(CGPoint)glyphOrigin;
- (void)setTypographicBounds:(CGRect)typographicBounds;
@end
#endif

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        NSAttributedString *attributed = [[NSAttributedString alloc] initWithString:@"Hello"];
        NSTextLineFragment *line =
            [[NSTextLineFragment alloc] initWithAttributedString:attributed
                                                           range:NSMakeRange(0, 5)];
        check(line != nil, "init_non_nil");
        check([line isKindOfClass:[NSTextLineFragment class]], "init_class");
        check(line.attributedString == attributed, "attributed_string_identity");
        check(line.characterRange.location == 0 && line.characterRange.length == 5,
              "character_range_stored");
        check(CGPointEqualToPoint(line.glyphOrigin, CGPointZero), "glyph_origin_zero_default");
        check(CGRectEqualToRect(line.typographicBounds, CGRectZero),
              "typographic_bounds_zero_default");
        check(line.padding == 0.0, "padding_zero_default");
        check(!line.isExtra, "extra_no_default");
        check(line.textLayoutFragment == nil, "layout_fragment_nil_default");

        check(CGPointEqualToPoint([line locationForCharacterAtIndex:-1], CGPointZero),
              "location_negative_zero");
        check(CGPointEqualToPoint([line locationForCharacterAtIndex:2], CGPointZero),
              "location_index_zero_standalone");
        check([line characterIndexForPoint:CGPointMake(20, 5)] == 0, "character_index_range_start");
        check([line fractionOfDistanceThroughGlyphForPoint:CGPointMake(20, 5)] == 0.0,
              "fraction_zero_standalone");

        NSTextLineFragment *stringLine =
            [[NSTextLineFragment alloc] initWithString:@"Hi"
                                            attributes:@{}
                                                 range:NSMakeRange(0, 2)];
        check(stringLine != nil, "string_init_non_nil");
        check([stringLine.attributedString.string isEqualToString:@"Hi"], "string_init_content");
        check(stringLine.characterRange.location == 0 && stringLine.characterRange.length == 2,
              "string_init_range");

        BOOL rangeRaised = NO;
        @try {
            __unused NSTextLineFragment *bad =
                [[NSTextLineFragment alloc] initWithAttributedString:attributed
                                                               range:NSMakeRange(0, 6)];
        } @catch (NSException *exception) {
            rangeRaised = [exception.name isEqualToString:NSRangeException];
        }
        check(rangeRaised, "range_beyond_length_raises");

        NSTextLineFragment *nilAttributed =
            [[NSTextLineFragment alloc] initWithAttributedString:nil range:NSMakeRange(0, 0)];
        check(nilAttributed != nil, "nil_attributed_accepted");
        check(nilAttributed.attributedString == nil && nilAttributed.characterRange.location == 0 &&
                  nilAttributed.characterRange.length == 0,
              "nil_attributed_nil_range");

        NSTextLineFragment *subLine =
            [[NSTextLineFragment alloc] initWithAttributedString:attributed
                                                           range:NSMakeRange(2, 2)];
        check(subLine != nil, "subrange_init_non_nil");
        check([subLine characterIndexForPoint:CGPointMake(20, 5)] == 2,
              "subrange_character_index_location");

        [line setGlyphOrigin:CGPointMake(2, 3)];
        check(CGPointEqualToPoint(line.glyphOrigin, CGPointMake(2, 3)), "glyph_origin_set");
        [line setTypographicBounds:CGRectMake(4, 5, 40, 15)];
        check(CGRectEqualToRect(line.typographicBounds, CGRectMake(4, 5, 40, 15)),
              "typographic_bounds_set");
        check(CGPointEqualToPoint([line locationForCharacterAtIndex:0], CGPointMake(2, 3)),
              "location_uses_glyph_origin");

        line.padding = 2.5;
        check(line.padding == 2.5, "padding_settable");

        NSObject *holder = [[NSObject alloc] init];
        line.textLayoutFragment = (NSTextLayoutFragment *)holder;
        check((id)line.textLayoutFragment == holder, "layout_fragment_weak_set");

        BOOL nilStringRaised = NO;
        @try {
            __unused NSTextLineFragment *bad =
                [[NSTextLineFragment alloc] initWithString:nil
                                                attributes:@{}
                                                     range:NSMakeRange(0, 0)];
        } @catch (NSException *exception) {
            nilStringRaised = [exception.name isEqualToString:NSInvalidArgumentException];
        }
        check(nilStringRaised, "nil_string_raises");
    }
    printf("SUMMARY appkit_nstextlinefragment_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
