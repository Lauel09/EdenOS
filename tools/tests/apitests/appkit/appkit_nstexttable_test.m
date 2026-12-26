/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Per-class oracle test for NSTextTable values, inheritance and copy. */
#import <AppKit/AppKit.h>
#include <math.h>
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
        check(NSTextTableAutomaticLayoutAlgorithm == 0 && NSTextTableFixedLayoutAlgorithm == 1,
              "layout_algorithm_constants");

        NSTextTable *table = [[NSTextTable alloc] init];
        check(table != nil, "init_non_nil");
        check([table isKindOfClass:[NSTextBlock class]], "is_text_block");
        check([table isKindOfClass:[NSTextTable class]], "is_text_table");
        check(table.numberOfColumns == 0, "default_columns_zero");
        check(table.layoutAlgorithm == NSTextTableAutomaticLayoutAlgorithm,
              "default_layout_automatic");
        check(!table.collapsesBorders, "default_collapses_borders_no");
        check(!table.hidesEmptyCells, "default_hides_empty_cells_no");
        check(table.verticalAlignment == NSTextBlockTopAlignment,
              "default_inherited_vertical_alignment");
        check(table.backgroundColor == nil, "default_inherited_background");
        check(table.contentWidth == 0.0f &&
                  table.contentWidthValueType == NSTextBlockAbsoluteValueType,
              "default_inherited_content_width");
        check([table valueForDimension:NSTextBlockWidth] == 0.0f &&
                  [table valueForDimension:NSTextBlockMaximumHeight] == 0.0f,
              "default_inherited_dimensions");
        check([table widthForLayer:NSTextBlockPadding edge:NSMinXEdge] == 0.0f &&
                  [table widthForLayer:NSTextBlockMargin edge:NSMaxYEdge] == 0.0f,
              "default_inherited_layers");
        check([table borderColorForEdge:NSMaxYEdge] == nil, "default_inherited_border");

        table.numberOfColumns = 3;
        table.layoutAlgorithm = NSTextTableFixedLayoutAlgorithm;
        table.collapsesBorders = YES;
        table.hidesEmptyCells = YES;
        check(table.numberOfColumns == 3, "columns_set");
        check(table.layoutAlgorithm == NSTextTableFixedLayoutAlgorithm, "layout_fixed_set");
        check(table.collapsesBorders, "collapses_borders_set");
        check(table.hidesEmptyCells, "hides_empty_cells_set");

        NSColor *red = [NSColor colorWithCalibratedRed:1.0 green:0.0 blue:0.0 alpha:1.0];
        NSColor *blue = [NSColor colorWithCalibratedRed:0.0 green:0.0 blue:1.0 alpha:1.0];
        [table setContentWidth:400.0f type:NSTextBlockAbsoluteValueType];
        [table setBackgroundColor:red];
        [table setValue:20.0f
                    type:NSTextBlockPercentageValueType
            forDimension:NSTextBlockMinimumHeight];
        [table setWidth:2.5f
                   type:NSTextBlockAbsoluteValueType
               forLayer:NSTextBlockMargin
                   edge:NSMinYEdge];
        [table setBorderColor:red forEdge:NSMaxYEdge];
        table.verticalAlignment = NSTextBlockBottomAlignment;
        check(table.contentWidth == 400.0f &&
                  table.contentWidthValueType == NSTextBlockAbsoluteValueType &&
                  [table valueForDimension:NSTextBlockWidth] == 400.0f,
              "inherited_content_width_set");
        check(table.backgroundColor == red, "inherited_background_set");
        check([table valueForDimension:NSTextBlockMinimumHeight] == 20.0f &&
                  [table valueTypeForDimension:NSTextBlockMinimumHeight] ==
                      NSTextBlockPercentageValueType,
              "inherited_dimension_set");
        check([table widthForLayer:NSTextBlockMargin edge:NSMinYEdge] == 2.5f &&
                  [table widthValueTypeForLayer:NSTextBlockMargin
                                           edge:NSMinYEdge] == NSTextBlockAbsoluteValueType,
              "inherited_layer_set");
        check([table borderColorForEdge:NSMaxYEdge] == red, "inherited_border_set");
        check(table.verticalAlignment == NSTextBlockBottomAlignment, "inherited_alignment_set");

        NSTextTable *copy = [table copy];
        check(copy != nil && copy != table, "copy_distinct");
        check([copy class] == [NSTextTable class], "copy_class");
        check(![copy isEqual:table], "copy_identity_inequality");
        check(copy.numberOfColumns == 3 &&
                  copy.layoutAlgorithm == NSTextTableFixedLayoutAlgorithm &&
                  copy.collapsesBorders && copy.hidesEmptyCells,
              "copy_table_state");
        check(copy.contentWidth == 400.0f &&
                  copy.contentWidthValueType == NSTextBlockAbsoluteValueType,
              "copy_inherited_content_width");
        check(copy.backgroundColor == red, "copy_inherited_background_identity");
        check([copy valueForDimension:NSTextBlockMinimumHeight] == 20.0f &&
                  [copy valueTypeForDimension:NSTextBlockMinimumHeight] ==
                      NSTextBlockPercentageValueType,
              "copy_inherited_dimension");
        check([copy widthForLayer:NSTextBlockMargin edge:NSMinYEdge] == 2.5f &&
                  [copy widthValueTypeForLayer:NSTextBlockMargin
                                          edge:NSMinYEdge] == NSTextBlockAbsoluteValueType,
              "copy_inherited_layer");
        check([copy borderColorForEdge:NSMaxYEdge] == red, "copy_inherited_border_identity");
        check(copy.verticalAlignment == NSTextBlockBottomAlignment, "copy_inherited_alignment");

        copy.numberOfColumns = 5;
        copy.layoutAlgorithm = NSTextTableAutomaticLayoutAlgorithm;
        copy.collapsesBorders = NO;
        copy.hidesEmptyCells = NO;
        [copy setContentWidth:900.0f type:NSTextBlockPercentageValueType];
        [copy setBackgroundColor:blue];
        [copy setValue:55.0f
                    type:NSTextBlockAbsoluteValueType
            forDimension:NSTextBlockMinimumHeight];
        [copy setWidth:8.0f
                  type:NSTextBlockPercentageValueType
              forLayer:NSTextBlockMargin
                  edge:NSMinYEdge];
        [copy setBorderColor:blue forEdge:NSMaxYEdge];
        copy.verticalAlignment = NSTextBlockTopAlignment;

        check(table.numberOfColumns == 3 &&
                  table.layoutAlgorithm == NSTextTableFixedLayoutAlgorithm &&
                  table.collapsesBorders && table.hidesEmptyCells,
              "copy_table_mutation_leaves_original");
        check(table.contentWidth == 400.0f &&
                  table.contentWidthValueType == NSTextBlockAbsoluteValueType,
              "copy_block_width_mutation_leaves_original");
        check(table.backgroundColor == red, "copy_block_background_mutation_leaves_original");
        check([table valueForDimension:NSTextBlockMinimumHeight] == 20.0f &&
                  [table valueTypeForDimension:NSTextBlockMinimumHeight] ==
                      NSTextBlockPercentageValueType,
              "copy_block_dimension_mutation_leaves_original");
        check([table widthForLayer:NSTextBlockMargin edge:NSMinYEdge] == 2.5f &&
                  [table widthValueTypeForLayer:NSTextBlockMargin
                                           edge:NSMinYEdge] == NSTextBlockAbsoluteValueType,
              "copy_block_layer_mutation_leaves_original");
        check([table borderColorForEdge:NSMaxYEdge] == red,
              "copy_block_border_mutation_leaves_original");
        check(table.verticalAlignment == NSTextBlockBottomAlignment,
              "copy_block_alignment_mutation_leaves_original");

        check(copy.numberOfColumns == 5 &&
                  copy.layoutAlgorithm == NSTextTableAutomaticLayoutAlgorithm &&
                  !copy.collapsesBorders && !copy.hidesEmptyCells,
              "copy_table_mutation_visible");
        check(copy.contentWidth == 900.0f &&
                  copy.contentWidthValueType == NSTextBlockPercentageValueType &&
                  copy.backgroundColor == blue && [copy borderColorForEdge:NSMaxYEdge] == blue,
              "copy_block_mutation_visible");

        NSTextTable *empty = [[NSTextTable alloc] init];
        NSTextTable *emptyCopy = [empty copy];
        check(emptyCopy != nil && emptyCopy != empty && [emptyCopy class] == [NSTextTable class] &&
                  emptyCopy.numberOfColumns == 0 &&
                  emptyCopy.layoutAlgorithm == NSTextTableAutomaticLayoutAlgorithm &&
                  !emptyCopy.collapsesBorders && !emptyCopy.hidesEmptyCells,
              "copy_default_table");
    }
    check(appkit_type_encoding_matches([NSTextTable class], "NSTextTable"),
          "type_encoding_matches_host");
    printf("SUMMARY appkit_nstexttable_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
