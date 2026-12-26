#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# Build and run the EdenOS NSTextBlock / NSTextTable / NSLayoutManager /
# NSTypesetter / NSATSTypesetter classes directly on macOS (remapped to
# Eden* symbols so they never collide with Apple's AppKit/UIFoundation),
# alongside the same test source compiled against macOS AppKit, both under
# ASan + UBSan.
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$SCRIPT_DIR/../.." && pwd)
WORK=$(mktemp -d "${TMPDIR:-/tmp}/eden-text-tables-host.XXXXXX")
trap 'rm -rf "$WORK"' EXIT

mkdir -p "$WORK/eden_inc/AppKit" "$WORK/eden_inc/Foundation" \
         "$WORK/stub_inc/AppKit" "$WORK/stub_inc/Foundation" \
         "$WORK/obj"

# Symlink EdenOS headers for the classes under test
ln -s "$ROOT/Frameworks/Foundation/Headers/Foundation/NSRangeEntries.h" "$WORK/eden_inc/Foundation/NSRangeEntries.h"
for h in NSTextBlock.h NSTextTable.h NSTextTableBlock.h; do
    ln -s "$ROOT/Frameworks/AppKit/NSTextTable/$h" "$WORK/eden_inc/AppKit/$h"
done
ln -s "$ROOT/Frameworks/AppKit/NSGlyphGenerator.h" "$WORK/eden_inc/AppKit/NSGlyphGenerator.h"
for h in NSLayoutManager.h NSTypesetter.h NSTypesetter_concrete.h NSATSTypesetter.h \
         NSTextContainer.h NSTextStorage.h NSTextStorage_concrete.h NSRangeArray.h NSBidiHelper.h; do
    ln -s "$ROOT/Frameworks/AppKit/NSTextView.subproj/$h" "$WORK/eden_inc/AppKit/$h"
done

# Empty stub headers satisfied by macOS SDK or eden_host_shim.h
for f in AppKit/AppKitExport.h AppKit/NSRaise.h AppKit/NSGraphicsContextFunctions.h \
         AppKit/NSRulerMarker+NSTextExtensions.h AppKit/NSTypesetter_concrete.h \
         AppKit/NSRangeArray.h AppKit/NSTextTab.h AppKit/NSTextBlock.h AppKit/NSTextTableBlock.h \
         Foundation/NSRaiseException.h Foundation/NSRangeEntries.h; do
    : > "$WORK/stub_inc/$f"
done

cat > "$WORK/eden_host_shim.h" << 'EOF'
#ifndef EDEN_HOST_SHIM_H
#define EDEN_HOST_SHIM_H

#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <AppKit/AppKit.h>

#ifndef NSUnimplementedMethod
#define NSUnimplementedMethod() \
    [NSException raise:NSInternalInconsistencyException format:@"Unimplemented method %s", __PRETTY_FUNCTION__]
#endif
#ifndef NSInvalidAbstractInvocation
#define NSInvalidAbstractInvocation() \
    [NSException raise:NSInternalInconsistencyException format:@"Abstract method %s", __PRETTY_FUNCTION__]
#endif
#ifndef APPKIT_EXPORT
#define APPKIT_EXPORT extern
#endif
#ifndef FOUNDATION_EXPORT
#define FOUNDATION_EXPORT extern
#endif

static inline CGContextRef NSCurrentGraphicsPort(void) {
    return [[NSGraphicsContext currentContext] CGContext];
}

extern NSFont *NSFontAttributeInDictionary(NSDictionary *dictionary);
extern NSColor *NSForegroundColorAttributeInDictionary(NSDictionary *dictionary);
extern void NSRaiseException(NSString *name, id self, SEL cmd, NSString *fmt, ...);

@interface NSFont (EdenHostFontShim)
- (NSUInteger)_getNSGlyphs:(NSGlyph *)glyphs forCharacters:(const unichar *)chars length:(NSUInteger)length;
- (CGFloat)defaultLineHeightForFont;
- (NSPoint)positionOfGlyph:(NSGlyph)curGlyph precededByGlyph:(NSGlyph)prevGlyph isNominal:(BOOL *)nominal;
@end

#define NSTextBlock EdenNSTextBlock
#define NSTextTable EdenNSTextTable
#define NSTextTableBlock EdenNSTextTableBlock
#define NSLayoutManager EdenNSLayoutManager
#define NSTypesetter EdenNSTypesetter
#define NSTypesetter_concrete EdenNSTypesetter_concrete
#define NSATSTypesetter EdenNSATSTypesetter
#define NSRangeArray EdenNSRangeArray
#define NSTextContainer EdenNSTextContainer
#define NSTextStorage EdenNSTextStorage
#define NSTextStorage_concrete EdenNSTextStorage_concrete
#define NSGlyphGenerator EdenNSGlyphGenerator
#define NSLineMovementDirection EdenNSLineMovementDirection
#define NSLineDoesntMove EdenNSLineDoesntMove
#define NSLineMovesLeft EdenNSLineMovesLeft
#define NSLineMovesRight EdenNSLineMovesRight
#define NSLineMovesDown EdenNSLineMovesDown
#define NSLineMovesUp EdenNSLineMovesUp
#define NSLineSweepDirection EdenNSLineSweepDirection
#define NSLineSweepLeft EdenNSLineSweepLeft
#define NSLineSweepRight EdenNSLineSweepRight
#define NSLineSweepDown EdenNSLineSweepDown
#define NSLineSweepUp EdenNSLineSweepUp
#define NSTextStorageEditedCharacters EdenNSTextStorageEditedCharacters
#define NSTextStorageEditedAttributes EdenNSTextStorageEditedAttributes
#define NSTextStorageWillProcessEditingNotification EdenNSTextStorageWillProcessEditingNotification
#define NSTextStorageDidProcessEditingNotification EdenNSTextStorageDidProcessEditingNotification

#define NSTextBlockVerticalAlignment EdenNSTextBlockVerticalAlignment
#define NSTextBlockTopAlignment EdenNSTextBlockTopAlignment
#define NSTextBlockMiddleAlignment EdenNSTextBlockMiddleAlignment
#define NSTextBlockBottomAlignment EdenNSTextBlockBottomAlignment
#define NSTextBlockBaselineAlignment EdenNSTextBlockBaselineAlignment
#define NSTextBlockValueType EdenNSTextBlockValueType
#define NSTextBlockAbsoluteValueType EdenNSTextBlockAbsoluteValueType
#define NSTextBlockPercentageValueType EdenNSTextBlockPercentageValueType
#define NSTextBlockDimension EdenNSTextBlockDimension
#define NSTextBlockWidth EdenNSTextBlockWidth
#define NSTextBlockMinimumWidth EdenNSTextBlockMinimumWidth
#define NSTextBlockMaximumWidth EdenNSTextBlockMaximumWidth
#define NSTextBlockHeight EdenNSTextBlockHeight
#define NSTextBlockMinimumHeight EdenNSTextBlockMinimumHeight
#define NSTextBlockMaximumHeight EdenNSTextBlockMaximumHeight
#define NSTextBlockLayer EdenNSTextBlockLayer
#define NSTextBlockPadding EdenNSTextBlockPadding
#define NSTextBlockBorder EdenNSTextBlockBorder
#define NSTextBlockMargin EdenNSTextBlockMargin
#define NSTextTableLayoutAlgorithm EdenNSTextTableLayoutAlgorithm
#define NSTextTableAutomaticLayoutAlgorithm EdenNSTextTableAutomaticLayoutAlgorithm
#define NSTextTableFixedLayoutAlgorithm EdenNSTextTableFixedLayoutAlgorithm
#define NSGlyphInscription EdenNSGlyphInscription
#define NSGlyphInscribeBase EdenNSGlyphInscribeBase
#define NSGlyphInscribeBelow EdenNSGlyphInscribeBelow
#define NSGlyphInscribeAbove EdenNSGlyphInscribeAbove
#define NSGlyphInscribeOverstrike EdenNSGlyphInscribeOverstrike
#define NSGlyphInscribeOverBelow EdenNSGlyphInscribeOverBelow
#define NSTypesetterBehavior EdenNSTypesetterBehavior
#define NSTypesetterLatestBehavior EdenNSTypesetterLatestBehavior
#define NSTypesetterControlCharacterAction EdenNSTypesetterControlCharacterAction
#define NSTypesetterZeroAdvancementAction EdenNSTypesetterZeroAdvancementAction
#define NSTypesetterWhitespaceAction EdenNSTypesetterWhitespaceAction
#define NSTypesetterHorizontalTabAction EdenNSTypesetterHorizontalTabAction
#define NSTypesetterLineBreakAction EdenNSTypesetterLineBreakAction
#define NSTypesetterParagraphBreakAction EdenNSTypesetterParagraphBreakAction
#define NSTypesetterContainerBreakAction EdenNSTypesetterContainerBreakAction

#import "eden_inc/Foundation/NSRangeEntries.h"
#import "eden_inc/AppKit/NSTextBlock.h"
#import "eden_inc/AppKit/NSTextTable.h"
#import "eden_inc/AppKit/NSTextTableBlock.h"
#import "eden_inc/AppKit/NSLayoutManager.h"
#import "eden_inc/AppKit/NSGlyphGenerator.h"
#import "eden_inc/AppKit/NSTextContainer.h"
#import "eden_inc/AppKit/NSTextStorage.h"
#import "eden_inc/AppKit/NSTextStorage_concrete.h"
#import "eden_inc/AppKit/NSTypesetter.h"
#import "eden_inc/AppKit/NSTypesetter_concrete.h"
#import "eden_inc/AppKit/NSATSTypesetter.h"
#import "eden_inc/AppKit/NSRangeArray.h"
#import "eden_inc/AppKit/NSBidiHelper.h"

#endif
EOF

cat > "$WORK/eden_host_glue.m" << 'EOF'
#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#import <CoreText/CoreText.h>
#import <stdarg.h>
#import <stdlib.h>

NSFont *NSFontAttributeInDictionary(NSDictionary *dictionary) {
    NSFont *font = [dictionary objectForKey:NSFontAttributeName];
    if (font == nil)
        font = [NSFont fontWithName:@"Helvetica" size:12.0];
    return font;
}

NSColor *NSForegroundColorAttributeInDictionary(NSDictionary *dictionary) {
    NSColor *c = [dictionary objectForKey:NSForegroundColorAttributeName];
    return c ? c : [NSColor blackColor];
}

void NSRaiseException(NSString *name, id self, SEL cmd, NSString *fmt, ...) {
    (void)self;
    (void)cmd;
    va_list ap;
    va_start(ap, fmt);
    NSString *msg = [[NSString alloc] initWithFormat:fmt arguments:ap];
    va_end(ap);
    [NSException raise:name format:@"%@", msg];
}

@implementation NSFont (EdenHostFontShim)
- (NSUInteger)_getNSGlyphs:(NSGlyph *)glyphs forCharacters:(const unichar *)chars length:(NSUInteger)length {
    CGGlyph *cg = (CGGlyph *)calloc(length > 0 ? length : 1, sizeof(CGGlyph));
    CTFontGetGlyphsForCharacters((CTFontRef)self, chars, cg, (CFIndex)length);
    for (NSUInteger i = 0; i < length; i++) {
        unichar check = chars[i];
        if (check < ' ' || (check >= 0x7F && check <= 0x9F) || check == 0x200B || check == 0x2028 || check == 0x2029)
            glyphs[i] = NSControlGlyph;
        else
            glyphs[i] = (NSGlyph)cg[i];
    }
    free(cg);
    return length;
}
- (CGFloat)defaultLineHeightForFont {
    return ceil([self ascender] - [self descender] + [self leading]);
}
- (NSPoint)positionOfGlyph:(NSGlyph)curGlyph precededByGlyph:(NSGlyph)prevGlyph isNominal:(BOOL *)nominal {
    if (nominal) *nominal = YES;
    if (prevGlyph == NSNullGlyph)
        return NSZeroPoint;
    NSSize adv = [self advancementForGlyph:prevGlyph];
    return NSMakePoint(adv.width, adv.height);
}
- (void)getAdvancements:(NSSizeArray)advancements forPackedGlyphs:(const void *)packedGlyphs length:(NSUInteger)length {
    if (!advancements || !packedGlyphs || length == 0)
        return;
    /* EdenOS NSFont.m takes glyph count in length (macOS AppKit takes byte length). */
    CTFontGetAdvancesForGlyphs((CTFontRef)self, kCTFontOrientationDefault,
                               (const CGGlyph *)packedGlyphs, (CGSize *)advancements, (CFIndex)length);
}
@end

@interface EdenNSTextStorage : NSMutableAttributedString
@end

@implementation EdenNSTextStorage (EdenHostInitShim)
- (instancetype)initWithAttributedString:(NSAttributedString *)attrStr {
    self = [self initWithString:@""];
    if (self && attrStr) {
        [self replaceCharactersInRange:NSMakeRange(0, 0) withAttributedString:attrStr];
    }
    return self;
}
- (instancetype)initWithString:(NSString *)str attributes:(NSDictionary *)attrs {
    self = [self initWithString:str ? str : @""];
    if (self && attrs && [self length] > 0) {
        [self setAttributes:attrs range:NSMakeRange(0, [self length])];
    }
    return self;
}
@end
EOF

SAN="-fsanitize=address,undefined"
COMMON_WARN="-Wno-deprecated-declarations -Wno-objc-protocol-method-implementation -Wno-incompatible-pointer-types -Wno-int-conversion -Wno-objc-method-access -Wno-nonnull -Wno-duplicate-protocol -Wno-format -Wno-mismatched-parameter-types -Wno-constant-conversion"

OBJS=""
for s in \
    "$ROOT/Frameworks/AppKit/NSTextTable/NSTextBlock.m" \
    "$ROOT/Frameworks/AppKit/NSTextTable/NSTextTable.m" \
    "$ROOT/Frameworks/AppKit/NSTextTable/NSTextTableBlock.m" \
    "$ROOT/Frameworks/AppKit/NSTextView.subproj/NSRangeArray.m" \
    "$ROOT/Frameworks/Foundation/NSAttributedString/NSRangeEntries.m" \
    "$ROOT/Frameworks/AppKit/NSTextView.subproj/NSBidiHelper.m" \
    "$ROOT/Frameworks/AppKit/NSGlyphGenerator.m" \
    "$ROOT/Frameworks/AppKit/NSTextView.subproj/NSTextContainer.m" \
    "$ROOT/Frameworks/AppKit/NSTextView.subproj/NSTextStorage.m" \
    "$ROOT/Frameworks/AppKit/NSTextView.subproj/NSTextStorage_concrete.m" \
    "$ROOT/Frameworks/AppKit/NSTextView.subproj/NSTypesetter.m" \
    "$ROOT/Frameworks/AppKit/NSTextView.subproj/NSTypesetter_concrete.m" \
    "$ROOT/Frameworks/AppKit/NSTextView.subproj/NSATSTypesetter.m" \
    "$ROOT/Frameworks/AppKit/NSTextView.subproj/NSLayoutManager.m"; do
    b=$(basename "$s" .m)
    clang -O1 -g -fno-objc-arc $SAN $COMMON_WARN \
        -include "$WORK/eden_host_shim.h" \
        -idirafter "$WORK/eden_inc" -idirafter "$WORK/stub_inc" \
        -idirafter "$ROOT/Frameworks/AppKit" \
        -idirafter "$ROOT/Frameworks/AppKit/NSTextView.subproj" \
        -idirafter "$ROOT/Frameworks/AppKit/NSTextTable" \
        -c "$s" -o "$WORK/obj/$b.o"
    OBJS="$OBJS $WORK/obj/$b.o"
done

clang -O1 -g -fno-objc-arc $SAN -Wno-deprecated-declarations -Wno-objc-protocol-method-implementation \
    -c "$WORK/eden_host_glue.m" -o "$WORK/obj/eden_host_glue.o"
OBJS="$OBJS $WORK/obj/eden_host_glue.o"

for t in appkit_nstextblock_layout_test appkit_nstexttable_layout_test; do
    echo "=== [macOS AppKit + ASan/UBSan] $t ==="
    clang -O1 -g -fno-objc-arc $SAN -Wno-deprecated-declarations -Wno-nonnull \
        "$ROOT/tools/tests/apitests/appkit/$t.m" \
        -framework AppKit -framework Foundation -framework CoreGraphics \
        -o "$WORK/macos_$t"
    rc=0
    "$WORK/macos_$t" > "$WORK/out.log" || rc=$?
    grep -E "^(IMAGE |BENCH |CHECK .*: FAIL|SUMMARY )" "$WORK/out.log" || true
    if [ "$rc" -ne 0 ]; then
        echo "FAIL: macos_$t exited $rc" >&2
        exit "$rc"
    fi

    echo "=== [EdenOS Classes + ASan/UBSan] $t ==="
    # shellcheck disable=SC2086
    clang -O1 -g -fno-objc-arc $SAN -Wno-deprecated-declarations -Wno-nonnull -Wno-duplicate-protocol \
        -include "$WORK/eden_host_shim.h" -idirafter "$WORK/eden_inc" -idirafter "$WORK/stub_inc" \
        "$ROOT/tools/tests/apitests/appkit/$t.m" $OBJS \
        -framework AppKit -framework Foundation -framework CoreGraphics -framework CoreText \
        -o "$WORK/eden_$t"
    rc=0
    "$WORK/eden_$t" > "$WORK/out.log" || rc=$?
    grep -E "^(IMAGE |BENCH |CHECK .*: FAIL|SUMMARY )" "$WORK/out.log" || true
    if [ "$rc" -ne 0 ]; then
        echo "FAIL: eden_$t exited $rc" >&2
        exit "$rc"
    fi
done
echo "TEXT-TABLES-HOST-TEST-PASS"
