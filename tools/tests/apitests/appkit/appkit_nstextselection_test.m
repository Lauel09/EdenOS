/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSTextSelection ranges, flags and equality. */
#import <AppKit/AppKit.h>
#include <stdio.h>

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

@interface NSTextSelection (OraclePrivate)
- (void)setTransient:(BOOL)flag;
- (void)setSelectionAnchorLocation:(id<NSTextLocation>)location;
- (id<NSTextLocation>)selectionAnchorLocation;
- (BOOL)containsLocation:(id<NSTextLocation>)location;
- (NSTextRange *)textRangeContainingLocation:(id<NSTextLocation>)location;
- (BOOL)isEqualToTextSelection:(NSTextSelection *)selection;
@end

@interface OracleTextLocation : NSObject <NSTextLocation>
@property (nonatomic) NSInteger value;
@end

@implementation OracleTextLocation
- (NSComparisonResult)compare:(id<NSTextLocation>)location {
    NSInteger other = [(OracleTextLocation *)location value];
    if (_value < other)
        return NSOrderedAscending;
    if (_value > other)
        return NSOrderedDescending;
    return NSOrderedSame;
}
- (BOOL)isEqual:(id)object {
    return [object isKindOfClass:[OracleTextLocation class]] &&
           [(OracleTextLocation *)object value] == _value;
}
- (NSUInteger)hash {
    return (NSUInteger)_value;
}
@end

static OracleTextLocation *loc(NSInteger value) {
    OracleTextLocation *l = [OracleTextLocation new];
    l.value = value;
    return l;
}

static NSTextRange *range(NSInteger start, NSInteger end) {
    return [[NSTextRange alloc] initWithLocation:loc(start) endLocation:loc(end)];
}

int main(void) {
    @autoreleasepool {
        NSTextRange *first = range(2, 5);
        NSTextSelection *selection =
            [[NSTextSelection alloc] initWithRange:first
                                          affinity:NSTextSelectionAffinityDownstream
                                       granularity:NSTextSelectionGranularityWord];
        check([selection.textRanges count] == 1, "one_range_stored");
        check(selection.granularity == NSTextSelectionGranularityWord, "granularity_stored");
        check(selection.affinity == NSTextSelectionAffinityDownstream, "affinity_stored");
        check(!selection.isTransient && !selection.isLogical, "transient_logical_default_no");
        check(selection.anchorPositionOffset == 0.0, "anchor_offset_default_zero");
        check(selection.typingAttributes == nil, "typing_attributes_default_nil");

        NSTextSelection *caret =
            [[NSTextSelection alloc] initWithLocation:loc(3)
                                             affinity:NSTextSelectionAffinityUpstream];
        check([caret.textRanges count] == 1 && [caret.textRanges[0] isEmpty],
              "caret_is_one_empty_range");
        check(caret.granularity == NSTextSelectionGranularityCharacter,
              "caret_granularity_character");

        check(NSTextSelectionAffinityUpstream == 0 && NSTextSelectionAffinityDownstream == 1,
              "affinity_enum_values");
        check(NSTextSelectionGranularityCharacter == 0 && NSTextSelectionGranularitySentence == 4,
              "granularity_enum_values");

        check([selection containsLocation:loc(4)], "selection_contains_interior");
        check(![selection containsLocation:loc(5)], "selection_excludes_end");
        check([selection textRangeContainingLocation:loc(2)] == first, "containing_range_returned");
        check([selection textRangeContainingLocation:loc(9)] == nil, "outside_location_nil");
        check(![selection containsLocation:nil], "nil_location_not_contained");

        NSArray *multiRanges = @[ range(0, 1), range(10, 12) ];
        NSTextSelection *multi =
            [[NSTextSelection alloc] initWithRanges:multiRanges
                                           affinity:NSTextSelectionAffinityDownstream
                                        granularity:NSTextSelectionGranularityCharacter];
        check([multi.textRanges count] == 2, "multi_range_count");
        check([multi containsLocation:loc(11)] && ![multi containsLocation:loc(5)],
              "multi_contains_each_range");

        [selection setTransient:YES];
        selection.logical = YES;
        selection.anchorPositionOffset = 3.5;
        selection.typingAttributes = @{@"key" : @1};
        [selection setSelectionAnchorLocation:loc(2)];
        selection.secondarySelectionLocation = loc(4);

        NSTextSelection *derived = [selection textSelectionWithTextRanges:@[ range(7, 9) ]];
        check([derived.textRanges count] == 1 &&
                  [derived.textRanges[0] isEqualToTextRange:range(7, 9)],
              "derived_ranges");
        check(derived.granularity == NSTextSelectionGranularityWord &&
                  derived.affinity == NSTextSelectionAffinityDownstream,
              "derived_keeps_granularity_affinity");
        check(derived.isLogical && !derived.isTransient, "derived_keeps_logical_resets_transient");
        check(derived.anchorPositionOffset == 0.0, "derived_resets_anchor_offset");
        check([derived.typingAttributes isEqual:selection.typingAttributes],
              "derived_keeps_typing_attributes");
        check([derived selectionAnchorLocation] != nil &&
                  [(OracleTextLocation *)[derived selectionAnchorLocation] value] == 2,
              "derived_keeps_anchor_location");
        check(derived.secondarySelectionLocation != nil &&
                  [(OracleTextLocation *)derived.secondarySelectionLocation value] == 4,
              "derived_keeps_secondary_location");

        NSTextSelection *plain =
            [[NSTextSelection alloc] initWithRange:range(2, 5)
                                          affinity:NSTextSelectionAffinityDownstream
                                       granularity:NSTextSelectionGranularityWord];
        NSTextSelection *plainCopy =
            [[NSTextSelection alloc] initWithRange:range(2, 5)
                                          affinity:NSTextSelectionAffinityDownstream
                                       granularity:NSTextSelectionGranularityWord];
        check([plain isEqualToTextSelection:plainCopy] && [plain isEqual:plainCopy],
              "plain_selections_equal");
        check(![selection isEqualToTextSelection:plain], "state_fields_affect_equality");
        [plain setTransient:YES];
        check(![plain isEqualToTextSelection:plainCopy], "transient_affects_equality");
        [plain setTransient:NO];
        NSTextSelection *different =
            [[NSTextSelection alloc] initWithRange:range(2, 5)
                                          affinity:NSTextSelectionAffinityDownstream
                                       granularity:NSTextSelectionGranularityLine];
        check(![plain isEqualToTextSelection:different], "granularity_affects_equality");
        check([plain.textRanges[0] isEqualToTextRange:first] && plain.textRanges[0] != first,
              "range_value_equality_not_identity");
    }
    printf("SUMMARY appkit_nstextselection_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
