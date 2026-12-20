/* SPDX-License-Identifier: MPL-2.0 */
#import <AppKit/NSATSTypesetter.h>
#import <AppKit/NSFont.h>
#import <AppKit/NSAttributedString.h>
#import <AppKit/NSLayoutManager.h>
#import <AppKit/NSTextStorage.h>
#import <AppKit/NSTextContainer.h>

@implementation NSATSTypesetter

+ (NSATSTypesetter *)sharedTypesetter {
    static NSATSTypesetter *sharedInstance = nil;
    if (sharedInstance == nil) {
        sharedInstance = [[self alloc] init];
    }
    return sharedInstance;
}

- (NSRect)lineFragmentRectForProposedRect:(NSRect)proposedRect
                            remainingRect:(NSRectPointer)remainingRect {
    if (remainingRect != NULL)
        *remainingRect = NSZeroRect;
    NSTextContainer *tc = [self currentTextContainer];
    if (tc != nil) {
        return [tc lineFragmentRectForProposedRect:proposedRect
                                    sweepDirection:NSLineSweepRight
                                 movementDirection:NSLineMovesDown
                                     remainingRect:remainingRect];
    }
    return proposedRect;
}

- (CGFloat)baselineOffsetInLayoutManager:(NSLayoutManager *)layoutManager
                              glyphIndex:(NSUInteger)glyphIndex {
    if (layoutManager != nil) {
        NSTextStorage *ts = [layoutManager textStorage];
        if (ts != nil && [ts length] > 0) {
            NSUInteger charIdx = (glyphIndex < [ts length]) ? glyphIndex : ([ts length] - 1);
            NSFont *font = [ts attribute:NSFontAttributeName atIndex:charIdx effectiveRange:NULL];
            if (font != nil) {
                return [font ascender];
            }
        }
    }
    NSFont *sysFont = [NSFont systemFontOfSize:13.0];
    return sysFont ? [sysFont ascender] : 11.0;
}

- (void)layoutGlyphsInLayoutManager:(NSLayoutManager *)layoutManager
               startingAtGlyphIndex:(NSUInteger)startGlyphIndex
           maxNumberOfLineFragments:(NSUInteger)maxNumLines
                     nextGlyphIndex:(NSUInteger *)nextGlyph {
    unsigned nextIdx = (unsigned)startGlyphIndex;
    [super layoutGlyphsInLayoutManager:layoutManager
                  startingAtGlyphIndex:(unsigned)startGlyphIndex
              maxNumberOfLineFragments:(unsigned)maxNumLines
                        nextGlyphIndex:&nextIdx];
    if (nextGlyph != NULL)
        *nextGlyph = (NSUInteger)nextIdx;
}

- (NSRange)layoutCharactersInRange:(NSRange)characterRange
                  forLayoutManager:(NSLayoutManager *)layoutManager
           maximumNumberOfLineFragments:(NSUInteger)maxNumLines {
    if (layoutManager == nil)
        return NSMakeRange(characterRange.location, 0);
    NSUInteger nextGlyph = characterRange.location;
    [self layoutGlyphsInLayoutManager:layoutManager
                 startingAtGlyphIndex:characterRange.location
             maxNumberOfLineFragments:maxNumLines
                       nextGlyphIndex:&nextGlyph];
    NSUInteger len = (nextGlyph > characterRange.location) ? (nextGlyph - characterRange.location) : 0;
    return NSMakeRange(characterRange.location, len);
}

@end
