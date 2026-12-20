/* SPDX-License-Identifier: MPL-2.0 */
#import <AppKit/NSTypesetter.h>
#import <AppKit/AppKitExport.h>

@class NSLayoutManager, NSTextContainer;

/* NSTypesetter_concrete is AppKit's internal concrete NSTypesetter subclass;
 * subclassing it ensures NSATSTypesetter (and real-app subclasses like MacVim's)
 * inherit full concrete layout support without hitting abstract stubs. */
#import <AppKit/NSTypesetter_concrete.h>

@interface NSATSTypesetter : NSTypesetter_concrete

+ (NSATSTypesetter *)sharedTypesetter;

- (NSRect)lineFragmentRectForProposedRect:(NSRect)proposedRect
                            remainingRect:(NSRectPointer)remainingRect;

- (CGFloat)baselineOffsetInLayoutManager:(NSLayoutManager *)layoutManager
                              glyphIndex:(NSUInteger)glyphIndex;

- (void)layoutGlyphsInLayoutManager:(NSLayoutManager *)layoutManager
               startingAtGlyphIndex:(NSUInteger)startGlyphIndex
           maxNumberOfLineFragments:(NSUInteger)maxNumLines
                     nextGlyphIndex:(NSUInteger *)nextGlyph;

- (NSRange)layoutCharactersInRange:(NSRange)characterRange
                  forLayoutManager:(NSLayoutManager *)layoutManager
           maximumNumberOfLineFragments:(NSUInteger)maxNumLines;

@end
