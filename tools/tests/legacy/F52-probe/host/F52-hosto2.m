/* SPDX-License-Identifier: MPL-2.0 */
/* Host-only stand-in for the one Onyx2D function CTFont.m calls. */
#import <CoreGraphics/CGFont.h>
#import <Foundation/NSCharacterSet.h>

extern bool CGFontGetGlyphsForUnichars(CGFontRef font, const UniChar chars[], CGGlyph glyphs[], size_t count);

NSCharacterSet *O2FontGetCoveredCharacterSet(CGFontRef font) {
    NSMutableCharacterSet *set = [[[NSMutableCharacterSet alloc] init] autorelease];
    enum { CHUNK = 4096 };
    unichar chars[CHUNK];
    CGGlyph glyphs[CHUNK];
    for (unsigned base = 0; base < 0x10000; base += CHUNK) {
        for (unsigned i = 0; i < CHUNK; i++) chars[i] = (unichar)(base + i);
        CGFontGetGlyphsForUnichars(font, chars, glyphs, CHUNK);
        for (unsigned i = 0; i < CHUNK; i++) {
            if (glyphs[i] != 0) [set addCharactersInRange:NSMakeRange(base + i, 1)];
        }
    }
    return set;
}
