/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSGlyphInfo factories and identity. */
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
        check(NSIdentityMappingCharacterCollection == 0 && NSAdobeJapan1CharacterCollection == 3 &&
                  NSAdobeKorea1CharacterCollection == 5,
              "character_collection_values");

        NSGlyphInfo *cid =
            [NSGlyphInfo glyphInfoWithCharacterIdentifier:1234
                                               collection:NSAdobeJapan1CharacterCollection
                                               baseString:@"A"];
        check(cid != nil, "cid_init_non_nil");
        check([cid isKindOfClass:[NSGlyphInfo class]], "cid_class");
        check(cid.characterIdentifier == 1234, "cid_identifier");
        check(cid.characterCollection == NSAdobeJapan1CharacterCollection, "cid_collection");
        check(cid.glyphName == nil, "cid_glyph_name_nil");
        check([cid.baseString isEqualToString:@"A"], "cid_base_string");
        check(cid.glyphID == 0, "cid_glyph_id_zero");

        NSGlyphInfo *emptyBase =
            [NSGlyphInfo glyphInfoWithCharacterIdentifier:1
                                               collection:NSIdentityMappingCharacterCollection
                                               baseString:@""];
        check(emptyBase != nil, "cid_empty_base_non_nil");
        check(emptyBase.characterIdentifier == 1 &&
                  emptyBase.characterCollection == NSIdentityMappingCharacterCollection,
              "cid_empty_base_properties");
        check([emptyBase.baseString isEqualToString:@""], "cid_empty_base_string_empty");

        NSFont *font = [NSFont systemFontOfSize:12];
        NSGlyphInfo *named = [NSGlyphInfo glyphInfoWithGlyphName:@"ampersand"
                                                         forFont:font
                                                      baseString:@"&"];
        check(named != nil, "named_init_non_nil");
        check([named isKindOfClass:[NSGlyphInfo class]], "named_class");
        check([named.glyphName isEqualToString:@"ampersand"], "named_glyph_name");
        check([named.baseString isEqualToString:@"&"], "named_base_string");
        check(named.characterIdentifier == 0 &&
                  named.characterCollection == NSIdentityMappingCharacterCollection,
              "named_identity_collection");
        check([NSGlyphInfo glyphInfoWithGlyphName:@"ampersand" forFont:nil baseString:@"&"] == nil,
              "named_nil_font_nil");
        check([NSGlyphInfo glyphInfoWithGlyphName:@"" forFont:font baseString:@"&"] == nil,
              "named_empty_name_nil");

        NSGlyphInfo *fontGlyph = [NSGlyphInfo glyphInfoWithGlyph:(NSGlyph)38
                                                         forFont:font
                                                      baseString:@"&"];
        check(fontGlyph != nil, "glyph_init_non_nil");
        check([fontGlyph.baseString isEqualToString:@"&"], "glyph_init_base_string");
        check(fontGlyph.glyphName == nil, "glyph_init_glyph_name_nil");

        NSGlyphInfo *cid2 =
            [NSGlyphInfo glyphInfoWithCharacterIdentifier:1234
                                               collection:NSAdobeJapan1CharacterCollection
                                               baseString:@"A"];
        check(cid2 != nil && cid2 != cid && ![cid isEqual:cid2], "cid_instances_identity_unequal");
        check([cid copy] == cid && [[cid copy] isEqual:cid], "copy_returns_same_identity");
        check(![cid isEqual:named], "cid_and_named_unequal");
    }
    check(appkit_type_encoding_matches([NSGlyphInfo class], "NSGlyphInfo"),
          "type_encoding_matches_host");
    printf("SUMMARY appkit_nsglyphinfo_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
