/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Per-class oracle test for NSTextBlock dimensions, layers and copy. */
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

static int floatNear(float a, float b) {
    return fabsf(a - b) < 0.0001f;
}

int main(void) {
    @autoreleasepool {
        check(NSTextBlockTopAlignment == 0 && NSTextBlockMiddleAlignment == 1 &&
                  NSTextBlockBottomAlignment == 2 && NSTextBlockBaselineAlignment == 3,
              "vertical_alignment_constants");
        check(NSTextBlockAbsoluteValueType == 0 && NSTextBlockPercentageValueType == 1,
              "value_type_constants");
        check(NSTextBlockWidth == 0 && NSTextBlockMinimumWidth == 1 &&
                  NSTextBlockMaximumWidth == 2 && NSTextBlockHeight == 4 &&
                  NSTextBlockMinimumHeight == 5 && NSTextBlockMaximumHeight == 6,
              "dimension_constants");
        check(NSTextBlockPadding == -1 && NSTextBlockBorder == 0 && NSTextBlockMargin == 1,
              "layer_constants");

        NSTextBlock *block = [[NSTextBlock alloc] init];
        check(block != nil, "init_non_nil");
        check(block.verticalAlignment == NSTextBlockTopAlignment, "default_vertical_alignment");
        check(block.backgroundColor == nil, "default_background_nil");
        check(floatNear(block.contentWidth, 0.0f), "default_content_width_zero");
        check(block.contentWidthValueType == NSTextBlockAbsoluteValueType,
              "default_content_width_type_absolute");

        static const NSTextBlockDimension dimensions[] = {
            NSTextBlockWidth,  NSTextBlockMinimumWidth,  NSTextBlockMaximumWidth,
            NSTextBlockHeight, NSTextBlockMinimumHeight, NSTextBlockMaximumHeight,
        };
        static const char *dimensionNames[] = {
            "width", "minimum_width", "maximum_width", "height", "minimum_height", "maximum_height",
        };
        for (size_t i = 0; i < sizeof(dimensions) / sizeof(dimensions[0]); i++) {
            char name[96];
            snprintf(name, sizeof(name), "default_dimension_%s_value", dimensionNames[i]);
            check(floatNear([block valueForDimension:dimensions[i]], 0.0f), name);
            snprintf(name, sizeof(name), "default_dimension_%s_type", dimensionNames[i]);
            check([block valueTypeForDimension:dimensions[i]] == NSTextBlockAbsoluteValueType,
                  name);
        }

        static const NSTextBlockLayer layers[] = {
            NSTextBlockPadding,
            NSTextBlockBorder,
            NSTextBlockMargin,
        };
        static const char *layerNames[] = {"padding", "border", "margin"};
        for (size_t l = 0; l < sizeof(layers) / sizeof(layers[0]); l++) {
            for (NSUInteger e = NSMinXEdge; e <= (NSUInteger)NSMaxYEdge; e++) {
                char name[96];
                snprintf(name, sizeof(name), "default_layer_%s_edge_%d_width", layerNames[l], e);
                check(floatNear([block widthForLayer:layers[l] edge:(NSRectEdge)e], 0.0f), name);
                snprintf(name, sizeof(name), "default_layer_%s_edge_%d_type", layerNames[l], e);
                check([block widthValueTypeForLayer:layers[l]
                                               edge:(NSRectEdge)e] == NSTextBlockAbsoluteValueType,
                      name);
            }
        }
        for (NSUInteger e = NSMinXEdge; e <= (NSUInteger)NSMaxYEdge; e++) {
            char name[96];
            snprintf(name, sizeof(name), "default_border_color_edge_%d", e);
            check([block borderColorForEdge:(NSRectEdge)e] == nil, name);
        }

        NSColor *red = [NSColor colorWithCalibratedRed:1.0 green:0.0 blue:0.0 alpha:1.0];
        NSColor *blue = [NSColor colorWithCalibratedRed:0.0 green:0.0 blue:1.0 alpha:1.0];
        NSColor *green = [NSColor colorWithCalibratedRed:0.0 green:1.0 blue:0.0 alpha:1.0];

        [block setBackgroundColor:red];
        check(block.backgroundColor == red, "background_color_identity");
        [block setBackgroundColor:blue];
        check(block.backgroundColor == blue, "background_color_replace_identity");
        [block setBackgroundColor:nil];
        check(block.backgroundColor == nil, "background_color_nil_clears");

        [block setBorderColor:red forEdge:NSMinXEdge];
        check([block borderColorForEdge:NSMinXEdge] == red, "border_single_edge_identity");
        check([block borderColorForEdge:NSMinYEdge] == nil &&
                  [block borderColorForEdge:NSMaxXEdge] == nil &&
                  [block borderColorForEdge:NSMaxYEdge] == nil,
              "border_other_edges_unchanged");
        [block setBorderColor:blue forEdge:NSMaxYEdge];
        check([block borderColorForEdge:NSMaxYEdge] == blue, "border_second_edge_identity");
        [block setBorderColor:green];
        check([block borderColorForEdge:NSMinXEdge] == green &&
                  [block borderColorForEdge:NSMinYEdge] == green &&
                  [block borderColorForEdge:NSMaxXEdge] == green &&
                  [block borderColorForEdge:NSMaxYEdge] == green,
              "border_all_edges_green");
        [block setBorderColor:nil];
        check([block borderColorForEdge:NSMinXEdge] == nil &&
                  [block borderColorForEdge:NSMinYEdge] == nil &&
                  [block borderColorForEdge:NSMaxXEdge] == nil &&
                  [block borderColorForEdge:NSMaxYEdge] == nil,
              "border_all_edges_nil");

        block.verticalAlignment = NSTextBlockMiddleAlignment;
        check(block.verticalAlignment == NSTextBlockMiddleAlignment, "vertical_alignment_middle");
        block.verticalAlignment = NSTextBlockBottomAlignment;
        check(block.verticalAlignment == NSTextBlockBottomAlignment, "vertical_alignment_bottom");
        block.verticalAlignment = NSTextBlockBaselineAlignment;
        check(block.verticalAlignment == NSTextBlockBaselineAlignment,
              "vertical_alignment_baseline");

        [block setContentWidth:123.5f type:NSTextBlockPercentageValueType];
        check(floatNear(block.contentWidth, 123.5f), "content_width_set");
        check(block.contentWidthValueType == NSTextBlockPercentageValueType,
              "content_width_type_set");
        check(floatNear([block valueForDimension:NSTextBlockWidth], 123.5f),
              "content_width_maps_to_width_value");
        check([block valueTypeForDimension:NSTextBlockWidth] == NSTextBlockPercentageValueType,
              "content_width_maps_to_width_type");

        [block setValue:7.0f
                    type:NSTextBlockPercentageValueType
            forDimension:NSTextBlockMaximumWidth];
        check(floatNear([block valueForDimension:NSTextBlockMaximumWidth], 7.0f),
              "dimension_max_width_value");
        check([block valueTypeForDimension:NSTextBlockMaximumWidth] ==
                  NSTextBlockPercentageValueType,
              "dimension_max_width_type");
        check(floatNear(block.contentWidth, 123.5f), "dimension_max_width_leaves_content_width");

        [block setValue:-9.5f
                    type:NSTextBlockAbsoluteValueType
            forDimension:NSTextBlockMinimumHeight];
        check(floatNear([block valueForDimension:NSTextBlockMinimumHeight], -9.5f),
              "dimension_negative_min_height_value");
        check([block valueTypeForDimension:NSTextBlockMinimumHeight] ==
                  NSTextBlockAbsoluteValueType,
              "dimension_negative_min_height_type");

        [block setValue:42.25f type:NSTextBlockAbsoluteValueType forDimension:NSTextBlockHeight];
        check(floatNear([block valueForDimension:NSTextBlockHeight], 42.25f),
              "dimension_height_value");
        check([block valueTypeForDimension:NSTextBlockHeight] == NSTextBlockAbsoluteValueType,
              "dimension_height_type");
        [block setValue:11.0f
                    type:NSTextBlockPercentageValueType
            forDimension:NSTextBlockMaximumHeight];
        check(floatNear([block valueForDimension:NSTextBlockMaximumHeight], 11.0f),
              "dimension_max_height_value");
        check([block valueTypeForDimension:NSTextBlockMaximumHeight] ==
                  NSTextBlockPercentageValueType,
              "dimension_max_height_type");

        [block setWidth:5.5f
                   type:NSTextBlockPercentageValueType
               forLayer:NSTextBlockBorder
                   edge:NSMinXEdge];
        check(floatNear([block widthForLayer:NSTextBlockBorder edge:NSMinXEdge], 5.5f),
              "layer_single_edge_width");
        check([block widthValueTypeForLayer:NSTextBlockBorder
                                       edge:NSMinXEdge] == NSTextBlockPercentageValueType,
              "layer_single_edge_type");
        check(floatNear([block widthForLayer:NSTextBlockBorder edge:NSMaxXEdge], 0.0f) &&
                  [block widthValueTypeForLayer:NSTextBlockBorder
                                           edge:NSMaxXEdge] == NSTextBlockAbsoluteValueType,
              "layer_single_edge_leaves_other");

        [block setWidth:9.0f type:NSTextBlockAbsoluteValueType forLayer:NSTextBlockPadding];
        check([block widthForLayer:NSTextBlockPadding edge:NSMinXEdge] == 9.0f &&
                  [block widthForLayer:NSTextBlockPadding edge:NSMinYEdge] == 9.0f &&
                  [block widthForLayer:NSTextBlockPadding edge:NSMaxXEdge] == 9.0f &&
                  [block widthForLayer:NSTextBlockPadding edge:NSMaxYEdge] == 9.0f,
              "layer_all_edges_width");
        check([block widthValueTypeForLayer:NSTextBlockPadding
                                       edge:NSMinYEdge] == NSTextBlockAbsoluteValueType,
              "layer_all_edges_type");
        check(floatNear([block widthForLayer:NSTextBlockBorder edge:NSMinXEdge], 5.5f),
              "layer_all_edges_leaves_border");
        check(floatNear([block widthForLayer:NSTextBlockMargin edge:NSMinYEdge], 0.0f),
              "layer_all_edges_leaves_margin");

        [block setWidth:3.5f
                   type:NSTextBlockPercentageValueType
               forLayer:NSTextBlockMargin
                   edge:NSMaxYEdge];
        check(floatNear([block widthForLayer:NSTextBlockMargin edge:NSMaxYEdge], 3.5f),
              "layer_margin_edge_width");
        check([block widthValueTypeForLayer:NSTextBlockMargin
                                       edge:NSMaxYEdge] == NSTextBlockPercentageValueType,
              "layer_margin_edge_type");
        check(floatNear([block widthForLayer:NSTextBlockMargin edge:NSMinXEdge], 0.0f),
              "layer_margin_edge_leaves_other");

        [block setBackgroundColor:red];
        [block setBorderColor:blue forEdge:NSMinYEdge];
        NSTextBlock *copy = [block copy];
        check(copy != nil && copy != block, "copy_distinct");
        check([copy class] == [NSTextBlock class], "copy_class");
        check(![copy isEqual:block], "copy_identity_inequality");
        check(copy.verticalAlignment == block.verticalAlignment, "copy_vertical_alignment");
        check(copy.backgroundColor == red, "copy_background_identity");
        check(floatNear(copy.contentWidth, 123.5f) &&
                  copy.contentWidthValueType == NSTextBlockPercentageValueType,
              "copy_content_width");
        check(floatNear([copy valueForDimension:NSTextBlockMaximumWidth], 7.0f) &&
                  [copy valueTypeForDimension:NSTextBlockMaximumWidth] ==
                      NSTextBlockPercentageValueType,
              "copy_max_width_dimension");
        check(floatNear([copy valueForDimension:NSTextBlockMinimumHeight], -9.5f),
              "copy_min_height_dimension");
        check(floatNear([copy valueForDimension:NSTextBlockHeight], 42.25f) &&
                  [copy valueTypeForDimension:NSTextBlockHeight] == NSTextBlockAbsoluteValueType,
              "copy_height_dimension");
        check(floatNear([copy valueForDimension:NSTextBlockMaximumHeight], 11.0f) &&
                  [copy valueTypeForDimension:NSTextBlockMaximumHeight] ==
                      NSTextBlockPercentageValueType,
              "copy_max_height_dimension");
        check([copy widthForLayer:NSTextBlockBorder edge:NSMinXEdge] == 5.5f &&
                  [copy widthValueTypeForLayer:NSTextBlockBorder
                                          edge:NSMinXEdge] == NSTextBlockPercentageValueType,
              "copy_border_layer");
        check([copy widthForLayer:NSTextBlockPadding edge:NSMaxYEdge] == 9.0f &&
                  [copy widthValueTypeForLayer:NSTextBlockPadding
                                          edge:NSMaxYEdge] == NSTextBlockAbsoluteValueType,
              "copy_padding_layer");
        check([copy widthForLayer:NSTextBlockMargin edge:NSMaxYEdge] == 3.5f &&
                  [copy widthValueTypeForLayer:NSTextBlockMargin
                                          edge:NSMaxYEdge] == NSTextBlockPercentageValueType,
              "copy_margin_layer");
        check([copy borderColorForEdge:NSMinXEdge] == nil, "copy_border_minx_nil");
        check([copy borderColorForEdge:NSMinYEdge] == blue, "copy_border_miny_identity");
        check([copy borderColorForEdge:NSMaxXEdge] == nil &&
                  [copy borderColorForEdge:NSMaxYEdge] == nil,
              "copy_other_borders_nil");

        [copy setContentWidth:77.0f type:NSTextBlockAbsoluteValueType];
        [copy setBackgroundColor:green];
        [copy setValue:99.0f
                    type:NSTextBlockAbsoluteValueType
            forDimension:NSTextBlockMaximumHeight];
        [copy setValue:1.5f
                    type:NSTextBlockPercentageValueType
            forDimension:NSTextBlockMinimumWidth];
        [copy setWidth:11.0f
                  type:NSTextBlockAbsoluteValueType
              forLayer:NSTextBlockMargin
                  edge:NSMaxYEdge];
        [copy setBorderColor:blue forEdge:NSMinYEdge];
        check(floatNear(block.contentWidth, 123.5f) &&
                  block.contentWidthValueType == NSTextBlockPercentageValueType,
              "copy_mutation_leaves_original_content_width");
        check(block.backgroundColor == red, "copy_mutation_leaves_original_background");
        check(floatNear([block valueForDimension:NSTextBlockMaximumHeight], 11.0f),
              "copy_mutation_leaves_original_dimension");
        check([block valueForDimension:NSTextBlockMinimumWidth] == 0.0f,
              "copy_mutation_leaves_original_other_dimension");
        check(floatNear([block widthForLayer:NSTextBlockMargin edge:NSMaxYEdge], 3.5f),
              "copy_mutation_leaves_original_layer");
        check([block borderColorForEdge:NSMinYEdge] == blue, "copy_mutation_border_color_original");
        check([copy borderColorForEdge:NSMinYEdge] == blue, "copy_mutation_border_color_copy");
        check(floatNear(copy.contentWidth, 77.0f) && copy.backgroundColor == green,
              "copy_mutation_visible_on_copy");

        [block setContentWidth:5.0f type:NSTextBlockAbsoluteValueType];
        check(floatNear(copy.contentWidth, 77.0f), "original_mutation_leaves_copy");
        [block setValue:2.0f
                    type:NSTextBlockPercentageValueType
            forDimension:NSTextBlockMaximumHeight];
        check(floatNear([copy valueForDimension:NSTextBlockMaximumHeight], 99.0f),
              "original_dimension_mutation_leaves_copy");
    }
    check(appkit_type_encoding_matches([NSTextBlock class], "NSTextBlock"),
          "type_encoding_matches_host");
    printf("SUMMARY appkit_nstextblock_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
