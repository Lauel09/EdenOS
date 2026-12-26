/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Per-class oracle test for NSTextTableBlock placement, init and copy. */
#import <AppKit/AppKit.h>
#include <stdio.h>
#include "appkit_type_encoding_check.h"

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        NSTextTable *table = [[NSTextTable alloc] init];
        table.numberOfColumns = 3;

        NSTextTableBlock *cell = [[NSTextTableBlock alloc] initWithTable:table
                                                             startingRow:1
                                                                 rowSpan:2
                                                          startingColumn:3
                                                              columnSpan:4];
        check(cell != nil, "init_non_nil");
        check([cell isKindOfClass:[NSTextBlock class]], "is_text_block");
        check([cell isKindOfClass:[NSTextTableBlock class]], "is_text_table_block");
        check(cell.table == table, "table_identity");
        check(cell.startingRow == 1, "starting_row_stored");
        check(cell.rowSpan == 2, "row_span_stored");
        check(cell.startingColumn == 3, "starting_column_stored");
        check(cell.columnSpan == 4, "column_span_stored");

        check(cell.verticalAlignment == NSTextBlockTopAlignment,
              "default_inherited_vertical_alignment");
        check(cell.backgroundColor == nil, "default_inherited_background");
        check(cell.contentWidth == 0.0f &&
                  cell.contentWidthValueType == NSTextBlockAbsoluteValueType,
              "default_inherited_content_width");
        check([cell valueForDimension:NSTextBlockMaximumWidth] == 0.0f &&
                  [cell valueTypeForDimension:NSTextBlockMaximumWidth] ==
                      NSTextBlockAbsoluteValueType,
              "default_inherited_dimension");
        check([cell widthForLayer:NSTextBlockBorder edge:NSMinXEdge] == 0.0f &&
                  [cell widthValueTypeForLayer:NSTextBlockBorder
                                          edge:NSMinXEdge] == NSTextBlockAbsoluteValueType,
              "default_inherited_layer");
        check([cell borderColorForEdge:NSMinXEdge] == nil, "default_inherited_border");

        NSTextTableBlock *nilTable = [[NSTextTableBlock alloc] initWithTable:nil
                                                                 startingRow:0
                                                                     rowSpan:0
                                                              startingColumn:0
                                                                  columnSpan:0];
        check(nilTable == nil, "nil_table_init_returns_nil");

        BOOL initRaised = NO;
        NSString *initReason = nil;
        @try {
            id plain = [[NSTextTableBlock alloc] init];
            (void)plain;
        } @catch (NSException *exception) {
            initRaised = [exception.name isEqualToString:NSInternalInconsistencyException];
            initReason = exception.reason;
        }
        check(initRaised, "plain_init_raises_inconsistency");
        check(
            [initReason isEqualToString:@"Non-designated initializer called for NSTextTableBlock"],
            "plain_init_reason");

        NSTextTableBlock *negative = [[NSTextTableBlock alloc] initWithTable:table
                                                                 startingRow:-1
                                                                     rowSpan:-2
                                                              startingColumn:-3
                                                                  columnSpan:-4];
        check(negative != nil && negative.startingRow == -1 && negative.rowSpan == -2 &&
                  negative.startingColumn == -3 && negative.columnSpan == -4,
              "negative_coordinates_stored");

        NSColor *red = [NSColor colorWithCalibratedRed:1.0 green:0.0 blue:0.0 alpha:1.0];
        NSColor *blue = [NSColor colorWithCalibratedRed:0.0 green:0.0 blue:1.0 alpha:1.0];
        [cell setContentWidth:120.0f type:NSTextBlockPercentageValueType];
        [cell setBackgroundColor:red];
        [cell setValue:11.0f type:NSTextBlockAbsoluteValueType forDimension:NSTextBlockHeight];
        [cell setWidth:6.0f
                  type:NSTextBlockPercentageValueType
              forLayer:NSTextBlockBorder
                  edge:NSMaxXEdge];
        [cell setBorderColor:blue forEdge:NSMinXEdge];
        cell.verticalAlignment = NSTextBlockBaselineAlignment;
        check(cell.contentWidth == 120.0f &&
                  cell.contentWidthValueType == NSTextBlockPercentageValueType,
              "inherited_content_width_set");
        check(cell.backgroundColor == red, "inherited_background_set");
        check([cell valueForDimension:NSTextBlockHeight] == 11.0f &&
                  [cell valueTypeForDimension:NSTextBlockHeight] == NSTextBlockAbsoluteValueType,
              "inherited_dimension_set");
        check([cell widthForLayer:NSTextBlockBorder edge:NSMaxXEdge] == 6.0f &&
                  [cell widthValueTypeForLayer:NSTextBlockBorder
                                          edge:NSMaxXEdge] == NSTextBlockPercentageValueType,
              "inherited_layer_set");
        check([cell borderColorForEdge:NSMinXEdge] == blue, "inherited_border_set");
        check(cell.verticalAlignment == NSTextBlockBaselineAlignment, "inherited_alignment_set");

        NSTextTableBlock *copy = [cell copy];
        check(copy != nil && copy != cell, "copy_distinct");
        check([copy class] == [NSTextTableBlock class], "copy_class");
        check(![copy isEqual:cell], "copy_identity_inequality");
        check(copy.table == table, "copy_table_identity");
        check(copy.startingRow == 1 && copy.rowSpan == 2 && copy.startingColumn == 3 &&
                  copy.columnSpan == 4,
              "copy_coordinates");
        check(copy.contentWidth == 120.0f &&
                  copy.contentWidthValueType == NSTextBlockPercentageValueType,
              "copy_inherited_content_width");
        check(copy.backgroundColor == red, "copy_inherited_background_identity");
        check([copy valueForDimension:NSTextBlockHeight] == 11.0f &&
                  [copy valueTypeForDimension:NSTextBlockHeight] == NSTextBlockAbsoluteValueType,
              "copy_inherited_dimension");
        check([copy widthForLayer:NSTextBlockBorder edge:NSMaxXEdge] == 6.0f &&
                  [copy widthValueTypeForLayer:NSTextBlockBorder
                                          edge:NSMaxXEdge] == NSTextBlockPercentageValueType,
              "copy_inherited_layer");
        check([copy borderColorForEdge:NSMinXEdge] == blue, "copy_inherited_border_identity");
        check(copy.verticalAlignment == NSTextBlockBaselineAlignment, "copy_inherited_alignment");

        [copy setContentWidth:77.0f type:NSTextBlockAbsoluteValueType];
        [copy setBackgroundColor:blue];
        [copy setValue:33.0f type:NSTextBlockPercentageValueType forDimension:NSTextBlockHeight];
        [copy setWidth:12.0f
                  type:NSTextBlockAbsoluteValueType
              forLayer:NSTextBlockBorder
                  edge:NSMaxXEdge];
        [copy setBorderColor:red forEdge:NSMinXEdge];
        copy.verticalAlignment = NSTextBlockTopAlignment;
        check(cell.contentWidth == 120.0f &&
                  cell.contentWidthValueType == NSTextBlockPercentageValueType,
              "copy_content_width_mutation_leaves_original");
        check(cell.backgroundColor == red, "copy_background_mutation_leaves_original");
        check([cell valueForDimension:NSTextBlockHeight] == 11.0f,
              "copy_dimension_mutation_leaves_original");
        check([cell widthForLayer:NSTextBlockBorder edge:NSMaxXEdge] == 6.0f,
              "copy_layer_mutation_leaves_original");
        check([cell borderColorForEdge:NSMinXEdge] == blue, "copy_border_mutation_leaves_original");
        check(cell.verticalAlignment == NSTextBlockBaselineAlignment,
              "copy_alignment_mutation_leaves_original");
        check(copy.contentWidth == 77.0f && copy.backgroundColor == blue &&
                  [copy valueForDimension:NSTextBlockHeight] == 33.0f &&
                  [copy widthForLayer:NSTextBlockBorder edge:NSMaxXEdge] == 12.0f &&
                  [copy borderColorForEdge:NSMinXEdge] == red &&
                  copy.verticalAlignment == NSTextBlockTopAlignment,
              "copy_mutations_visible");

        NSTextTableBlock *negativeCopy = [negative copy];
        check(negativeCopy != nil && negativeCopy != negative &&
                  [negativeCopy class] == [NSTextTableBlock class] && negativeCopy.table == table &&
                  negativeCopy.startingRow == -1 && negativeCopy.rowSpan == -2 &&
                  negativeCopy.startingColumn == -3 && negativeCopy.columnSpan == -4,
              "copy_negative_coordinates");
    }
    check(appkit_type_encoding_matches([NSTextTableBlock class], "NSTextTableBlock"),
          "type_encoding_matches_host");
    printf("SUMMARY appkit_nstexttableblock_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
