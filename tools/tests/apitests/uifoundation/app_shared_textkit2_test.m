/* SPDX-License-Identifier: MPL-2.0 */
/*
 * app_shared_textkit2_test.m -- Differential parity test for TextKit 2 &
 * UIFoundation attributed-string/document constants (APP-SHARED-TEXTKIT2-UIFOUNDATION-1).
 *
 * Links -framework AppKit -framework Foundation on both host macOS and EdenOS.
 */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <stdio.h>

static int g_fails = 0;

static void check_str(const char *key, NSString *actual, const char *expected) {
    const char *act = actual ? [actual UTF8String] : "(null)";
    printf("CHECK %s: ", key);
    for (const char *p = act; *p; p++) {
        if (*p == '\n') {
            fputs("\\n", stdout);
        } else {
            putchar(*p);
        }
    }
    putchar('\n');
    if (!actual || strcmp(act, expected) != 0) {
        printf("FAIL: %s expected=%s actual=%s\n", key, expected, act);
        g_fails++;
    }
}

static void check_int(const char *key, long actual, long expected) {
    printf("CHECK %s: %ld\n", key, actual);
    if (actual != expected) {
        printf("FAIL: %s expected=%ld actual=%ld\n", key, expected, actual);
        g_fails++;
    }
}

int main(void) {
    @autoreleasepool {
        /* 1. Exact UIFoundation document & attribute string constants */
        check_str("const_char_encoding", NSCharacterEncodingDocumentAttribute, "CharacterEncoding");
        check_str("const_doc_type_option", NSDocumentTypeDocumentOption, "DocumentType");
        check_str("const_text_movement", NSTextMovementUserInfoKey, "NSTextMovement");
        check_str("const_vertical_glyph", NSVerticalGlyphFormAttributeName, "CTVerticalForms");

        /* 2. NSTextContentStorage */
        NSTextContentStorage *storage = [[NSTextContentStorage alloc] init];
        NSAttributedString *attr =
            [[NSAttributedString alloc] initWithString:@"Hello world\nSecond line"];
        storage.attributedString = attr;

        check_str("storage_string", storage.attributedString.string, "Hello world\nSecond line");
        NSTextRange *docRange = storage.documentRange;
        check_int("doc_range_nonnull", docRange != nil, 1);
        check_int("doc_range_empty", docRange.isEmpty ? 1 : 0, 0);
        check_int("doc_range_len",
                  (long)[storage offsetFromLocation:docRange.location
                                         toLocation:docRange.endLocation],
                  23);

        id<NSTextLocation> loc0 = docRange.location;
        id<NSTextLocation> loc5 = [storage locationFromLocation:loc0 withOffset:5];
        id<NSTextLocation> loc12 = [storage locationFromLocation:loc0 withOffset:12];
        id<NSTextLocation> locNeg = [storage locationFromLocation:loc0 withOffset:-1];
        id<NSTextLocation> locOver = [storage locationFromLocation:loc0 withOffset:100];

        check_int("loc5_offset", (long)[storage offsetFromLocation:loc0 toLocation:loc5], 5);
        check_int("loc12_offset", (long)[storage offsetFromLocation:loc0 toLocation:loc12], 12);
        check_int("loc5_to_12_offset", (long)[storage offsetFromLocation:loc5 toLocation:loc12], 7);
        check_int("loc12_to_5_offset", (long)[storage offsetFromLocation:loc12 toLocation:loc5],
                  -7);
        check_int("loc_neg_nil", locNeg == nil, 1);
        check_int("loc_over_nil", locOver == nil, 1);

        __block long elemCount = 0;
        __block long elem0Start = -1, elem0End = -1, elem1Start = -1, elem1End = -1;
        __block long allParagraphs = 1;
        [storage enumerateTextElementsFromLocation:nil
                                           options:NSTextContentManagerEnumerationOptionsNone
                                        usingBlock:^BOOL(NSTextElement *el) {
                                            long s = (long)[storage
                                                offsetFromLocation:loc0
                                                        toLocation:el.elementRange.location];
                                            long e = (long)[storage
                                                offsetFromLocation:loc0
                                                        toLocation:el.elementRange.endLocation];
                                            if (![el isKindOfClass:[NSTextParagraph class]]) {
                                                allParagraphs = 0;
                                            }
                                            if (elemCount == 0) {
                                                elem0Start = s;
                                                elem0End = e;
                                            }
                                            if (elemCount == 1) {
                                                elem1Start = s;
                                                elem1End = e;
                                            }
                                            elemCount++;
                                            return YES;
                                        }];
        check_int("elem_count", elemCount, 2);
        check_int("elem_all_paragraphs", allParagraphs, 1);
        check_int("elem0_start", elem0Start, 0);
        check_int("elem0_end", elem0End, 12);
        check_int("elem1_start", elem1Start, 12);
        check_int("elem1_end", elem1End, 23);

        /* 3. NSTextRange */
        NSTextRange *r1 = [[NSTextRange alloc] initWithLocation:loc0 endLocation:loc12];
        NSTextRange *r1Dup = [[NSTextRange alloc] initWithLocation:loc0 endLocation:loc12];
        NSTextRange *r2 = [[NSTextRange alloc] initWithLocation:loc5
                                                    endLocation:docRange.endLocation];
        NSTextRange *rDisjoint = [[NSTextRange alloc] initWithLocation:loc0 endLocation:loc5];
        NSTextRange *rTail = [[NSTextRange alloc] initWithLocation:loc12
                                                       endLocation:docRange.endLocation];
        NSTextRange *rEmpty = [[NSTextRange alloc] initWithLocation:loc5 endLocation:loc5];
        NSTextRange *rSingle = [[NSTextRange alloc] initWithLocation:loc5];
        NSTextRange *rInvalid = [[NSTextRange alloc] initWithLocation:loc12 endLocation:loc5];

        check_int("range_r1_empty", r1.isEmpty ? 1 : 0, 0);
        check_int("range_empty_empty", rEmpty.isEmpty ? 1 : 0, 1);
        check_int("range_single_empty", rSingle.isEmpty ? 1 : 0, 1);
        check_int("range_invalid_nil", rInvalid == nil, 1);
        check_int("range_eq_same", [r1 isEqual:r1Dup] ? 1 : 0, 1);
        check_int("range_eq_diff", [r1 isEqual:r2] ? 1 : 0, 0);
        check_int("range_contains_loc0", [r1 containsLocation:loc0] ? 1 : 0, 1);
        check_int("range_contains_loc5", [r1 containsLocation:loc5] ? 1 : 0, 1);
        check_int("range_contains_loc12", [r1 containsLocation:loc12] ? 1 : 0, 0);
        check_int("range_contains_empty", [r1 containsRange:rEmpty] ? 1 : 0, 1);
        check_int("range_contains_self", [r1 containsRange:r1Dup] ? 1 : 0, 1);
        check_int("range_contains_r2", [r1 containsRange:r2] ? 1 : 0, 0);
        check_int("range_intersects_overlap", [r1 intersectsWithTextRange:r2] ? 1 : 0, 1);
        check_int("range_intersects_disjoint", [rDisjoint intersectsWithTextRange:rTail] ? 1 : 0,
                  0);

        NSTextRange *inter = [r1 textRangeByIntersectingWithTextRange:r2];
        NSTextRange *interNone = [rDisjoint textRangeByIntersectingWithTextRange:rTail];
        NSTextRange *uni = [r1 textRangeByFormingUnionWithTextRange:r2];
        check_int("range_inter_start",
                  inter ? (long)[storage offsetFromLocation:loc0 toLocation:inter.location] : -1,
                  5);
        check_int("range_inter_end",
                  inter ? (long)[storage offsetFromLocation:loc0 toLocation:inter.endLocation] : -1,
                  12);
        check_int("range_inter_disjoint_nil", interNone == nil, 1);
        check_int("range_union_start",
                  (long)[storage offsetFromLocation:loc0 toLocation:uni.location], 0);
        check_int("range_union_end",
                  (long)[storage offsetFromLocation:loc0 toLocation:uni.endLocation], 23);

        /* 4. NSTextLayoutManager + NSTextLayoutFragment + NSTextLineFragment */
        NSTextLayoutManager *lm = [[NSTextLayoutManager alloc] init];
        NSTextContainer *tc = [[NSTextContainer alloc] initWithSize:NSMakeSize(400.0, 1000.0)];
        lm.textContainer = tc;
        [storage addTextLayoutManager:lm];

        check_int("lm_content_mgr_wired", lm.textContentManager == storage, 1);
        check_int("lm_count", (long)storage.textLayoutManagers.count, 1);
        check_int("lm_container_wired", lm.textContainer == tc, 1);

        [lm ensureLayoutForRange:docRange];
        NSTextLayoutFragment *frag0 = [lm textLayoutFragmentForLocation:loc0];
        check_int("frag0_nonnull", frag0 != nil, 1);
        check_int("frag0_state", (long)frag0.state, (long)NSTextLayoutFragmentStateLayoutAvailable);
        check_int("frag0_lm_wired", frag0.textLayoutManager == lm, 1);
        check_int("frag0_elem_nonnull", frag0.textElement != nil, 1);
        check_int("frag0_lines_ge1", frag0.textLineFragments.count >= 1, 1);
        check_int("frag0_frame_non_zero",
                  (frag0.layoutFragmentFrame.size.width > 0.0 &&
                   frag0.layoutFragmentFrame.size.height > 0.0)
                      ? 1
                      : 0,
                  1);

        NSTextLineFragment *lf0 = frag0.textLineFragments.firstObject;
        check_int("lf0_nonnull", lf0 != nil, 1);
        check_int("lf0_range_loc", (long)lf0.characterRange.location, 0);
        check_int("lf0_range_len", (long)lf0.characterRange.length, 12);
        check_str("lf0_string", lf0.attributedString.string, "Hello world\n");
        check_int(
            "lf0_bounds_non_zero",
            (lf0.typographicBounds.size.width > 0.0 && lf0.typographicBounds.size.height > 0.0) ? 1
                                                                                                : 0,
            1);

        CGPoint p0 = [lf0 locationForCharacterAtIndex:0];
        CGPoint p3 = [lf0 locationForCharacterAtIndex:3];
        check_int("lf0_loc_monotonic", (p3.x > p0.x) ? 1 : 0, 1);

        __block long fragCount = 0;
        [lm enumerateTextLayoutFragmentsFromLocation:nil
                                             options:
                                                 NSTextLayoutFragmentEnumerationOptionsEnsuresLayout
                                          usingBlock:^BOOL(NSTextLayoutFragment *f) {
                                              (void)f;
                                              fragCount++;
                                              return YES;
                                          }];
        check_int("lm_enum_frag_count", fragCount, 2);

        CGRect usage = lm.usageBoundsForTextContainer;
        check_int("lm_usage_non_zero", (usage.size.width > 0.0 && usage.size.height > 0.0) ? 1 : 0,
                  1);

        NSTextLayoutFragment *fragPos =
            [lm textLayoutFragmentForPosition:frag0.layoutFragmentFrame.origin];
        check_int("lm_frag_for_pos_nonnull", fragPos != nil, 1);

        /* Direct NSTextLineFragment init */
        NSTextLineFragment *directLF =
            [[NSTextLineFragment alloc] initWithString:@"Direct"
                                            attributes:@{}
                                                 range:NSMakeRange(0, 6)];
        check_int("direct_lf_len", (long)directLF.characterRange.length, 6);
        check_str("direct_lf_str", directLF.attributedString.string, "Direct");

        /* Invalidation and re-layout */
        [lm invalidateLayoutForRange:docRange];
        NSTextLayoutFragment *fragInvalid = [lm textLayoutFragmentForLocation:loc0];
        check_int("frag_invalidated_lines0", fragInvalid.textLineFragments.count == 0, 1);

        [lm ensureLayoutForRange:docRange];
        NSTextLayoutFragment *fragRebuilt = [lm textLayoutFragmentForLocation:loc0];
        check_int("frag_rebuilt_state", (long)fragRebuilt.state,
                  (long)NSTextLayoutFragmentStateLayoutAvailable);
        check_int("frag_rebuilt_lines_ge1", fragRebuilt.textLineFragments.count >= 1, 1);

        printf("FAILS=%d\n", g_fails);
        printf("APP-SHARED-TEXTKIT2-UIFOUNDATION-PROBE-DONE\n");
    }
    return g_fails ? 1 : 0;
}
