/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

// Original - Christopher Lloyd <cjwl@objc.net>
#import <sys/param.h>
#import "NSTypesetter_concrete.h"
#import <AppKit/NSLayoutManager.h>
#import <AppKit/NSTextContainer.h>
#import <AppKit/NSTextStorage.h>
#import <AppKit/NSAttributedString.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSParagraphStyle.h>
#import <AppKit/NSRangeArray.h>
#import <AppKit/NSTextAttachment.h>
#import <AppKit/NSTextTab.h>
#import <AppKit/NSTextBlock.h>
#import <AppKit/NSTextTable.h>
#import <AppKit/NSTextTableBlock.h>
#import <AppKit/NSImage.h>
#import <AppKit/NSRaise.h>
#import <stdlib.h>
#import <objc/runtime.h>
static char kTypesetterIntAttributesKey;

#import "NSBidiHelper.h"

@interface NSLayoutManager(private)
- (void)_rollbackLatestFragment;
- (void)_shiftLineFragmentsInGlyphRange:(NSRange)glyphRange deltaY:(CGFloat)deltaY;
@end

@interface NSTypesetter_concrete(forward)
- (void)_updateBidiLevelsForRange:(NSRange)range;
@end

@implementation NSTypesetter_concrete

-(id)init {
   [super init];
   _layoutNextFragment=[self methodForSelector:@selector(layoutNextFragment)];
   _glyphCacheRange=NSMakeRange(0,0);
   _glyphCacheCapacity=256;
   _glyphCache=NSZoneMalloc([self zone],sizeof(NSGlyph)*_glyphCacheCapacity);
   _characterCache=NSZoneMalloc([self zone],sizeof(unichar)*_glyphCacheCapacity);

   _glyphRangesInLine=[NSRangeArray new];
   return self;
}

-(void)dealloc {
   NSZoneFree([self zone],_glyphCache);
    NSZoneFree([self zone],_characterCache);
    NSZoneFree([self zone],_bidiLevels);
   [_container release];

   [_glyphRangesInLine release];
   [super dealloc];
}

static void loadGlyphAndCharacterCacheForLocation(NSTypesetter_concrete *self,unsigned location) {
   unsigned length=MIN(self->_glyphCacheCapacity,NSMaxRange(self->_attributesGlyphRange)-location);

   self->_glyphCacheRange=NSMakeRange(location,length);

   [self->_string getCharacters:self->_characterCache range:self->_glyphCacheRange];
   [self->_layoutManager getGlyphs:self->_glyphCache range:self->_glyphCacheRange];
}

#define DEBUG_TYPESETTER 0

/**
 * Calculates line fragment rectangle, line fragment used rectangle, and remaining rectangle for a line fragment.
 */
- (void)getLineFragmentRect:(NSRectPointer)lineFragmentRect usedRect:(NSRectPointer)lineFragmentUsedRect remainingRect:(NSRectPointer)remainingRect forStartingGlyphAtIndex:(NSUInteger)startingGlyphIndex proposedRect:(NSRect)proposedRect lineSpacing:(CGFloat)lineSpacing paragraphSpacingBefore:(CGFloat)paragraphSpacingBefore paragraphSpacingAfter:(CGFloat)paragraphSpacingAfter
{
#if DEBUG_TYPESETTER
    NSLog(@"getLineFragmentRect: %p usedRect: %p remainingRect: %p forStartingGlyphAtIndex: %lu proposedRect: %@ lineSpacing: %f paragraphSpacingBefore: %f paragraphSpacingAfter: %f",
          lineFragmentRect,
          lineFragmentUsedRect,
          remainingRect,
          (unsigned long)startingGlyphIndex,
          NSStringFromRect(proposedRect),
          lineSpacing,
          paragraphSpacingBefore,
          paragraphSpacingAfter);

#define DEBUG_GETLINEFRAGMENTRECT 0
#endif

        _scanRect = proposedRect;

    float    fragmentHeight=_fontDefaultLineHeight;

        float wantedHeight = MAX(proposedRect.size.height, fragmentHeight);
        _scanRect.size.height = wantedHeight;

    // 1. Check with the container that we have space available for a rect with the wanted height

        _scanRect = [_container lineFragmentRectForProposedRect:_scanRect sweepDirection:NSLineSweepRight movementDirection:NSLineMovesDown remainingRect:remainingRect];

        if (_hasBlockBounds && !NSEqualRects(_scanRect, NSZeroRect)) {
                CGFloat minX = MAX(NSMinX(_scanRect), NSMinX(_blockLayoutRect));
                CGFloat maxX = MIN(NSMaxX(_scanRect), NSMaxX(_blockLayoutRect));
                if (maxX > minX) {
                        _scanRect.origin.x = minX;
                        _scanRect.size.width = maxX - minX;
                } else {
                        _scanRect = NSZeroRect;
                }
        }

        if ([_glyphRangesInLine count] != 0 && _scanRect.origin.y > proposedRect.origin.y) {
#if DEBUG_GETLINEFRAGMENTRECT
        NSLog(@"don't move the rects down");
#endif
                // We don't want the rects to move down, if it's not the first one of the line
                // We could use NSLineNoMove with lineFragmentRectForProposedRect but Cocoa doesn't do that
                _scanRect = NSZeroRect;
        }
        if (_scanRect.size.height < wantedHeight) {
#if DEBUG_GETLINEFRAGMENTRECT
        NSLog(@"height: %f is too small", _scanRect.size.height);
#endif
                // Too small for our text
                _scanRect = NSZeroRect;
        }
        if (NSEqualRects(_scanRect, NSZeroRect) == NO) {
#if DEBUG_GETLINEFRAGMENTRECT
        NSLog(@"applying padding: %f", _container.lineFragmentPadding);
#endif
        // We have some room available in the container
                // Add left/right padding
                _scanRect.size.width -= _container.lineFragmentPadding;
                if ([_glyphRangesInLine count] == 0) {
                        // Add left padding too for the first fragment of the line
                        _scanRect.size.width -= _container.lineFragmentPadding;
                        _scanRect.origin.x += _container.lineFragmentPadding;
                        _fullLineRect = _scanRect;
#if DEBUG_GETLINEFRAGMENTRECT
            NSLog(@"_fullLineRect.size.width: %f", _fullLineRect.size.width);
#endif
                }

        // If adding the padding caused us to use up all the available width then we're done.
                if (_scanRect.size.width <= 0.) {
#if DEBUG_GETLINEFRAGMENTRECT
            NSLog(@"which made _scanRect width too small");
#endif
                        _scanRect = NSZeroRect;
                }
        }
        if (NSEqualRects(_scanRect, NSZeroRect)) {
                if ([_glyphRangesInLine count] == 0) {
#if DEBUG_GETLINEFRAGMENTRECT
            NSLog(@"no more room for another line - bailing");
#endif
                        // No more room for another line
                        return;
                } else {
                        // No more room on that line - we will try next one - just reset the scanRect location to the end of the line
                        // so the advanceScanRect logic will continue from the right place
                        _scanRect.origin.x = NSMaxX(_fullLineRect);
                        _scanRect.origin.y = NSMinY(proposedRect);
                        _scanRect.size.width = 0;
                        _scanRect.size.height = MAX(proposedRect.size.height, fragmentHeight);
#if DEBUG_GETLINEFRAGMENTRECT
            NSLog(@"No more room on that line - we will try next one. _scanRect now: %@", NSStringFromRect(_scanRect));
#endif
                }
        }

        unsigned glyphIndex = 0;
    NSRange  fragmentRange=NSMakeRange(_nextGlyphLocation,0);
        float    fragmentWidth=0;

    NSRange  wordWrapRange=NSMakeRange(_nextGlyphLocation,0);
        float    wordWrapWidth=0;
        NSGlyph  wordWrapPreviousGlyph=NSNullGlyph;
        NSRect   fragmentRect = NSZeroRect;
        BOOL     isNominal = YES, advanceScanRect=NO, endOfString=NO, endOfLine=NO;

    // 2. So we have our rect - now find out how many glyphs can fit - use the fragmentRange and fragmentWidth to keep track

        for(;(glyphIndex=NSMaxRange(fragmentRange))<NSMaxRange(_attributesGlyphRange);){

#if DEBUG_GETLINEFRAGMENTRECT
        NSLog(@"Examining glyph index: %u", glyphIndex);
#endif

                NSGlyph  glyph = NSNullGlyph;
                unichar  character = 0;
                float    glyphAdvance = 0,glyphMaxWidth = 0;
                BOOL     fragmentExit=NO;

                _paragraphBreak=NO;
                fragmentRange.length++;
                _lineRange.length++;

#if DEBUG_GETLINEFRAGMENTRECT
        NSLog(@"   fragmentRange: %@", NSStringFromRange(fragmentRange));
        NSLog(@"   _lineRange: %@", NSStringFromRange(_lineRange));
#endif

                if(!NSLocationInRange(glyphIndex,_glyphCacheRange)) {

#if DEBUG_GETLINEFRAGMENTRECT
            NSLog(@"loading glyph and character cache");
#endif

                        loadGlyphAndCharacterCacheForLocation(self,glyphIndex);
                }

                glyph=_glyphCache[glyphIndex-_glyphCacheRange.location];
                character=_characterCache[glyphIndex-_glyphCacheRange.location];
        // TODO: there must be other chars to check for word wrapping
                if(character==' '){

#if DEBUG_GETLINEFRAGMENTRECT
            NSLog(@"found a space char");
#endif

                        // We can word wrap from here if needed
                        wordWrapRange=fragmentRange;
                        wordWrapWidth=fragmentWidth;
                        wordWrapPreviousGlyph=_previousGlyph;
                        // Keep the info so we can rollback to that point even if we switch to another
                        // fragment
                        _wordWrapWidth=wordWrapWidth;
                        _wordWrapRange=wordWrapRange;
                        _wordWrapPreviousGlyph=wordWrapPreviousGlyph;
                        _wordWrapScanRect = _scanRect;
                }

                if(character==NSAttachmentCharacter){

#if DEBUG_GETLINEFRAGMENTRECT
            NSLog(@"found an attachment char");
#endif

                        NSTextAttachment         *attachment=[_attributes objectForKey:NSAttachmentAttributeName];
                        id <NSTextAttachmentCell> cell=[attachment attachmentCell];
                        NSSize                    size=[cell cellSize];

                        fragmentHeight=size.height;
                        glyphAdvance=_positionOfGlyph(_font,NULL,NSNullGlyph,_previousGlyph,&isNominal).x;
                        glyphMaxWidth=size.width;
                        _previousGlyph=NSNullGlyph;
                } else {
            if(glyph==NSControlGlyph){
#if DEBUG_GETLINEFRAGMENTRECT
                NSLog(@"found a control glyph");
#endif
                                fragmentWidth+=_positionOfGlyph(_font,NULL,NSNullGlyph,_previousGlyph,&isNominal).x;
                                _previousGlyph=NSNullGlyph;

                                switch([self actionForControlCharacterAtIndex:glyphIndex]){

                                        case NSTypesetterZeroAdvancementAction:
#if DEBUG_GETLINEFRAGMENTRECT
                        NSLog(@"action: NSTypesetterZeroAdvancementAction");
#endif
                                                // do nothing
                                                break;

                                        case NSTypesetterWhitespaceAction:
#if DEBUG_GETLINEFRAGMENTRECT
                        NSLog(@"action: NSTypesetterWhitespaceAction");
#endif
                                                fragmentWidth+=_whitespaceAdvancement;
                                                break;

                                        case NSTypesetterHorizontalTabAction:{
#if DEBUG_GETLINEFRAGMENTRECT
                        NSLog(@"action: NSTypesetterHorizontalTabAction");
#endif
                                                float      x=_scanRect.origin.x+fragmentWidth;
                                                NSTextTab *tab=[self textTabForGlyphLocation:x writingDirection:[_currentParagraphStyle baseWritingDirection] maxLocation:NSMaxX(_scanRect)];
                                                float      nextx;

                                                if(tab!=nil)
                                                        nextx=[tab location];
                                                else {
                                                        float interval=[_currentParagraphStyle defaultTabInterval];

                                                        if(interval>0)
                                                                nextx=(((int)(x/interval))+1)*interval;
                                                        else
                                                                nextx=x;
                                                }

                                                fragmentWidth+=nextx-x;
                                        }
                                                break;

                                        case NSTypesetterParagraphBreakAction:
#if DEBUG_GETLINEFRAGMENTRECT
                        NSLog(@"action: NSTypesetterParagraphBreakAction");
#endif
                                                _paragraphBreak=YES;
                                                advanceScanRect=YES;
                                                break;
                                        case NSTypesetterLineBreakAction:
#if DEBUG_GETLINEFRAGMENTRECT
                        NSLog(@"action: NSTypesetterLineBreakAction");
#endif
                                                advanceScanRect=YES;
                                                break;
                                        case NSTypesetterContainerBreakAction:
#if DEBUG_GETLINEFRAGMENTRECT
                        NSLog(@"action: NSTypesetterContainerBreakAction");
#endif
                                                advanceScanRect=YES;
                                                break;
                                }

                                break;
                        }


                        glyphAdvance=_positionOfGlyph(_font,NULL,glyph,_previousGlyph,&isNominal).x;
                        if(!isNominal && fragmentRange.length>1){
#if DEBUG_GETLINEFRAGMENTRECT
                NSLog(@"found special kerning pair");
#endif
                                _lineRange.length--;
                                fragmentRange.length--;
                                fragmentWidth+=glyphAdvance;
                                _previousGlyph=NSNullGlyph;
                                fragmentExit=YES;
                                break;
                        }
            // Get the width of the glyph
                        glyphMaxWidth=_positionOfGlyph(_font,NULL,NSNullGlyph,glyph,&isNominal).x;
                }

                switch(_lineBreakMode){

                        case NSLineBreakByWordWrapping:
#if DEBUG_GETLINEFRAGMENTRECT
                NSLog(@"_lineBreakMode: NSLineBreakByWordWrapping");
#endif
                                if(_lineRange.length>1){
                                        if(fragmentWidth+glyphAdvance+glyphMaxWidth > _scanRect.size.width + 1e-3f){
#if DEBUG_GETLINEFRAGMENTRECT
                        NSLog(@"cumulative width is too large: %f > %f", fragmentWidth+glyphAdvance+glyphMaxWidth, _scanRect.size.width);
#endif
                                                if(wordWrapWidth>0){
                                                        // Break the line at previously found wrap location
                                                        _lineRange.length=NSMaxRange(wordWrapRange)-_lineRange.location;
                                                        fragmentRange=wordWrapRange;
                                                        fragmentWidth=wordWrapWidth;
                                                        _previousGlyph=wordWrapPreviousGlyph;
                                                        wordWrapWidth = _wordWrapWidth = 0;
                                                } else {
                                                        if ([_glyphRangesInLine count] != 0) {
                                                                // We need to rollback all of the previous fragments until one ending with a white space
                                                                //               because words can span on several fragment because of some attribute changes
                                                                if (_wordWrapWidth > 0) {
                                                                        _lineRange.length=NSMaxRange(_wordWrapRange)-_lineRange.location;
                                                                        // Rollback all fragments up to the previous wrapable one
                                                                        do {
                                                                                NSRange range = [_glyphRangesInLine rangeAtIndex:[_glyphRangesInLine count]- 1];
                                                                                [_layoutManager _rollbackLatestFragment];
                                                                                [_glyphRangesInLine removeRangeAtIndex:[_glyphRangesInLine count]- 1];
                                                                                if (_wordWrapRange.location == range.location) {
                                                                                        break;
                                                                                }
                                                                        } while ([_glyphRangesInLine count]);
                                                                        _scanRect = _wordWrapScanRect;
                                                                        fragmentRange=_wordWrapRange;
                                                                        fragmentWidth=_wordWrapWidth;
                                                                        _previousGlyph=_wordWrapPreviousGlyph;
                                                                        wordWrapWidth = _wordWrapWidth = 0;
                                                                } else {
                                                                        // We'll put the whole fragment on next line
                                                                        // No more room on that line - we will try next one - just reset the scanRect location to the end of the line
                                                                        // so the advanceScanRect logic will continue from the right place
                                                                        _scanRect.origin.x = NSMaxX(_fullLineRect);
                                                                        _scanRect.origin.y = NSMinY(proposedRect);
                                                                        _scanRect.size.width = 0;
                                                                        _scanRect.size.height = MAX(proposedRect.size.height, fragmentHeight);
                                                                        _lineRange.length -= fragmentRange.length;
                                                                        fragmentRange.length=0;
                                                                        fragmentWidth=0;
                                                                }
                                                        } else {
                                                                // No wrapping location candidate - we'll just break the line
                                                                // at current glyph
                                                                _lineRange.length--;
                                                                fragmentRange.length--;
                                                        }
                                                }
                                                fragmentExit=YES;
                                                advanceScanRect=YES;
                                        }
                                }
                                break;

                        case NSLineBreakByCharWrapping:
#if DEBUG_GETLINEFRAGMENTRECT
                NSLog(@"_lineBreakMode: NSLineBreakByCharWrapping");
#endif
                                if(_lineRange.length>1){
                                        if(fragmentWidth+glyphAdvance+glyphMaxWidth > _scanRect.size.width + 1e-3f){
                                                // Break the line at current glyph
                                                _lineRange.length--;
                                                fragmentRange.length--;
                                                fragmentExit=YES;
                                                advanceScanRect=YES;
                                        }
                                }
                                break;

                        case NSLineBreakByClipping:
#if DEBUG_GETLINEFRAGMENTRECT
                NSLog(@"_lineBreakMode: NSLineBreakByClipping");
#endif
                                // Nothing special to do
                                break;

                        case NSLineBreakByTruncatingHead:
                        case NSLineBreakByTruncatingTail:
                        case NSLineBreakByTruncatingMiddle:
#if DEBUG_GETLINEFRAGMENTRECT
                NSLog(@"_lineBreakMode: %d", _lineBreakMode);
#endif
                                // TODO: implement these styles
                                break;
                        default:
#if DEBUG_GETLINEFRAGMENTRECT
                NSLog(@"_lineBreakMode: %d", _lineBreakMode);
#endif
                                break;
                }

                if (fragmentExit == NO && _alignment == NSJustifiedTextAlignment) {
                        if (character == ' ') {
#if DEBUG_GETLINEFRAGMENTRECT
                NSLog(@"making a new fragment after a space because of justified alignment");
#endif
                                // Make a new fragment after a ' ' so we can insert some white spaces to justify the line
                                _previousGlyph=glyph;
                                fragmentWidth+=glyphAdvance;
                                break;
                        }
                }
                if(fragmentExit){
#if DEBUG_GETLINEFRAGMENTRECT
            NSLog(@"exiting fragment");
#endif
                        _previousGlyph=NSNullGlyph;
                        fragmentWidth+=glyphAdvance;
                        break;
                }
                _previousGlyph=glyph;
                fragmentWidth+=glyphAdvance;
        }

#if DEBUG_GETLINEFRAGMENTRECT
    NSLog(@"---- looking at the fragment -----");
    NSLog(@"     fragmentRange: %@", NSStringFromRange(fragmentRange));
    NSLog(@"     fragmentWidth: %f", fragmentWidth);
    NSLog(@"     _lineRange: %@", NSStringFromRange(_lineRange));
#endif

        if(fragmentRange.length>0){
#if DEBUG_GETLINEFRAGMENTRECT
        NSLog(@"have a fragment...");
#endif
                _nextGlyphLocation=NSMaxRange(fragmentRange);

                if(_nextGlyphLocation>=_numberOfGlyphs) {
#if DEBUG_GETLINEFRAGMENTRECT
            NSLog(@"and at the end of the string...");
#endif
                        endOfString=YES;
                } else {
                        if(!NSLocationInRange(_nextGlyphLocation,_glyphCacheRange))
                                loadGlyphAndCharacterCacheForLocation(self,_nextGlyphLocation);

                        int nextChar=_characterCache[_nextGlyphLocation-_glyphCacheRange.location];
            if ([[NSCharacterSet newlineCharacterSet] characterIsMember:nextChar]) {
#if DEBUG_GETLINEFRAGMENTRECT
                NSLog(@"and at the end of the line...");
#endif
                                endOfLine=YES;
                        }
                }

                if(!advanceScanRect){
            float glyphAdvance = _positionOfGlyph(_font,NULL,NSNullGlyph,_previousGlyph,&isNominal).x;

                        fragmentWidth+= glyphAdvance;

#if DEBUG_GETLINEFRAGMENTRECT
            NSLog(@"   added on glyphAdvance: %f", glyphAdvance);
            NSLog(@"   fragmentWidth now: %f", fragmentWidth);
#endif

                        // This should be done only when switching font or something?
                        if (glyphIndex==NSMaxRange(_attributesGlyphRange)) {
                                _previousGlyph=NSNullGlyph;
                        } else {
                                // Break because of full justification
                        }
                }
                float height = MAX(_scanRect.size.height,fragmentHeight);
                if (_scanRect.size.height != height) {
#if DEBUG_GETLINEFRAGMENTRECT
            NSLog(@"_scanRect height changed");
#endif
                        // Check we still fit if something changed our height
                        _scanRect.size.height=height;
                        _scanRect = [_container lineFragmentRectForProposedRect:_scanRect sweepDirection:NSLineSweepRight movementDirection:NSLineMovesDown remainingRect:remainingRect];
                }
                if (!NSEqualRects(_scanRect, NSZeroRect)) {
#if DEBUG_GETLINEFRAGMENTRECT
            NSLog(@"setting the fragment");
#endif
                        [_glyphRangesInLine addRange:fragmentRange];
                        _maxAscender=MAX(_maxAscender,_fontAscender);
                        [_layoutManager setTextContainer:_container forGlyphRange:fragmentRange];
                        fragmentRect=_scanRect;
                        fragmentRect.size.width=fragmentWidth;
                        [_layoutManager setLineFragmentRect:_scanRect forGlyphRange:fragmentRange usedRect:fragmentRect];
                        [_layoutManager setLocation:_scanRect.origin forStartOfGlyphRange:fragmentRange];
                } else {
#if DEBUG_GETLINEFRAGMENTRECT
            NSLog(@"no more room for text - bailing");
#endif
                        // Can't fit any more text
                        return;
                }
        }

        if(advanceScanRect || endOfString){
#if DEBUG_GETLINEFRAGMENTRECT
        NSLog(@"done with a line");
#endif
                // We're done with a line - fix the fragment rects for its
                int   i,count=[_glyphRangesInLine count];
                float alignmentDelta=0;

        // First, we need to reorder the fragments according to the bidi algo
        if (_bidiLevels && count > 1) {
#if DEBUG_GETLINEFRAGMENTRECT
            NSLog(@"reordering fragments for bidi");
#endif
            uint8_t levels[count];
            unsigned int indexes[count];
            for (int bidiIndex = 0; bidiIndex < count; ++bidiIndex) {
                NSRange range=[_glyphRangesInLine rangeAtIndex:bidiIndex];
                levels[bidiIndex] = _bidiLevels[range.location];
                indexes[bidiIndex] = bidiIndex;
            }
            int baseLevel = _currentParagraphBidiLevel;
            NSBidiHelperProcessLine(baseLevel, indexes, NULL, levels, NO, count);

            NSRange range=[_glyphRangesInLine rangeAtIndex:0];
            NSPoint currentLocation =[_layoutManager locationForGlyphAtIndex:range.location];
            for (int orderIndex = 0; orderIndex < count; ++orderIndex) {
                int idx = indexes[orderIndex];
                NSRange orderedRange=[_glyphRangesInLine rangeAtIndex:idx];
#if DEBUG_GETLINEFRAGMENTRECT
                NSLog(@"reordering fragment range: %@", NSStringFromRange(orderedRange));
#endif
                NSRect  usedRect=[_layoutManager lineFragmentUsedRectForGlyphAtIndex:orderedRange.location effectiveRange:NULL];
                NSRect  rect=[_layoutManager lineFragmentRectForGlyphAtIndex:orderedRange.location effectiveRange:NULL];
                usedRect.origin = currentLocation;
                rect.origin = currentLocation;
                [_layoutManager setLineFragmentRect:rect forGlyphRange:orderedRange usedRect:usedRect];
                [_layoutManager setLocation:currentLocation forStartOfGlyphRange:orderedRange];
                currentLocation.x += usedRect.size.width;
            }
            // Reorder the ranges LtoR
            for (int addIndex = 0; addIndex < count; ++addIndex) {
                int idx = indexes[addIndex];
                [_glyphRangesInLine addRange:[_glyphRangesInLine rangeAtIndex:idx]];
            }
            for (int removeIndex = 0; removeIndex < count; ++removeIndex) {
                [_glyphRangesInLine removeRangeAtIndex:0];
            }
        }

                if(_alignment!=NSLeftTextAlignment){
#if DEBUG_GETLINEFRAGMENTRECT
            NSLog(@"adjusting for non-left alignment");
#endif
                        // Find the total line width so we can adjust the rect x origin according to the alignment
                        float totalWidth=NSMaxX(_fullLineRect);

                        float totalUsedWidth=0;
                        if (count) {
                                NSRange range=[_glyphRangesInLine rangeAtIndex:count-1];
                                NSRect  usedRect=[_layoutManager lineFragmentUsedRectForGlyphAtIndex:range.location effectiveRange:NULL];
                                totalUsedWidth=NSMaxX(usedRect);
                        }

                        // Calc the delta to apply to the origins so the alignment is respected
                        switch(_alignment){
                                case NSRightTextAlignment:
#if DEBUG_GETLINEFRAGMENTRECT
                    NSLog(@"NSRightTextAlignment");
#endif
                                        alignmentDelta=totalWidth-totalUsedWidth;
                                        break;

                                case NSCenterTextAlignment:
#if DEBUG_GETLINEFRAGMENTRECT
                    NSLog(@"NSCenterTextAlignment");
#endif
                                        alignmentDelta=(totalWidth-totalUsedWidth)/2;
                                        break;

                                case NSJustifiedTextAlignment:
#if DEBUG_GETLINEFRAGMENTRECT
                    NSLog(@"NSJustifiedTextAlignment");
#endif
                                        if (!endOfString && !endOfLine) {
                                                int blankCount = 0;
                                                // Find the number of fragments ending with a ' '
                                                for(i=1;i<count;i++){
                                                        NSRange range=[_glyphRangesInLine rangeAtIndex:i];
                                                        if(!NSLocationInRange(range.location,_glyphCacheRange))
                                                                loadGlyphAndCharacterCacheForLocation(self,range.location-1);

                                                        int character=_characterCache[range.location-1-_glyphCacheRange.location];
                                                        if (character==' '){
                                                                blankCount++;
                                                        }
                                                }
                                                if (blankCount) {
                                                        alignmentDelta=(totalWidth-totalUsedWidth)/blankCount;
                                                }
                                        }
                                        break;

                                default:
                                        break;
                        }
                }

                int blankCount = 0;
                CGFloat pad = [_container lineFragmentPadding];
                NSRect unpaddedFull = _fullLineRect;
                unpaddedFull.origin.x -= pad;
                unpaddedFull.size.width += 2.0 * pad;
                unpaddedFull.size.height = _scanRect.size.height;

                for(i=0;i<count;i++){

                        NSRange range=[_glyphRangesInLine rangeAtIndex:i];

#if DEBUG_GETLINEFRAGMENTRECT
            NSLog(@"adjusting glyph range: %@", NSStringFromRange(range));
#endif

                        NSRect  backRect=[_layoutManager lineFragmentRectForGlyphAtIndex:range.location effectiveRange:NULL];
                        NSRect  usedRect=[_layoutManager lineFragmentUsedRectForGlyphAtIndex:range.location effectiveRange:NULL];
                        NSPoint location=[_layoutManager locationForGlyphAtIndex:range.location];

#if DEBUG_GETLINEFRAGMENTRECT
            NSLog(@"   backRect: %@", NSStringFromRect(backRect));
            NSLog(@"   usedRect: %@", NSStringFromRect(usedRect));
            NSLog(@"   location: %@", NSStringFromPoint(location));
#endif

                        usedRect.size.height=backRect.size.height=_scanRect.size.height;
                        location.y+=_maxAscender;
                        if (_alignment == NSJustifiedTextAlignment) {
#if DEBUG_GETLINEFRAGMENTRECT
                NSLog(@"    NSJustifiedTextAlignment");
#endif
                                if (i > 0) {
                                        if(!NSLocationInRange(range.location,_glyphCacheRange))
                                                loadGlyphAndCharacterCacheForLocation(self,range.location-1);

                                        int character=_characterCache[range.location-1-_glyphCacheRange.location];
                                        if (character==' ') {
                                                // Add some more pixels from here
                                                blankCount++;
                                        }
#if DEBUG_GETLINEFRAGMENTRECT
                    NSLog(@"    adjusting usedRect origin by delta: %f", alignmentDelta*blankCount);
#endif
                                        usedRect.origin.x+=alignmentDelta*blankCount;
                                        location.x+=alignmentDelta*blankCount;
                                        if(i+1==count) {
                                                // Adjust the last rect
#if DEBUG_GETLINEFRAGMENTRECT
                        NSLog(@"    adjusting last backRect by delta: %f", alignmentDelta*blankCount);
#endif
                                                backRect.origin.x+=alignmentDelta*blankCount;
                                                backRect.size.width-=alignmentDelta*blankCount;
                                        }
                                }
                        } else {
                                if(i==0) {
                                        // Grow the first rect to it contains the white space added for justification
#if DEBUG_GETLINEFRAGMENTRECT
                    NSLog(@"    growing first rect to contain white space: %f", alignmentDelta);
#endif
                                        backRect.size.width+=alignmentDelta;
                                }
                                usedRect.origin.x+=alignmentDelta;
                                location.x+=alignmentDelta;
                                if(i+1==count) {
                                        // Adjust the last rect
#if DEBUG_GETLINEFRAGMENTRECT
                    NSLog(@"    adjusting last rect by delta: %f", alignmentDelta);
#endif
                                        backRect.origin.x+=alignmentDelta;
                                        backRect.size.width-=alignmentDelta;
                                }
                        }
                        /* Include lineFragmentPadding in usedRect: left padding on first fragment,
                         * right padding on last fragment. Glyphs stay at location.x. */
                        if (i == 0) {
                                usedRect.origin.x -= pad;
                                usedRect.size.width += pad;
                        }
                        if (i + 1 == count) {
                                usedRect.size.width += pad;
                        }

                        NSRect computedFragmentRect;
                        if (count == 1) {
                                computedFragmentRect = unpaddedFull;
                        } else if (i == 0) {
                                computedFragmentRect = usedRect;
                                computedFragmentRect.origin.x = unpaddedFull.origin.x;
                                computedFragmentRect.size.width = NSMaxX(usedRect) - unpaddedFull.origin.x;
                        } else if (i + 1 == count) {
                                computedFragmentRect = usedRect;
                                CGFloat remW = NSMaxX(unpaddedFull) - usedRect.origin.x;
                                if (remW > computedFragmentRect.size.width)
                                        computedFragmentRect.size.width = remW;
                        } else {
                                computedFragmentRect = usedRect;
                        }
                        [_layoutManager setLineFragmentRect:computedFragmentRect forGlyphRange:range usedRect:usedRect];
                        [_layoutManager setLocation:location forStartOfGlyphRange:range];
                }
                // Some cleaning after we're done with the current line
                [_glyphRangesInLine removeAllRanges];
                _wordWrapWidth=0;
                _wordWrapRange = NSMakeRange(0,0);
        }

        if(advanceScanRect){
                _lineRange.location=NSMaxRange(fragmentRange);
                _lineRange.length=0;
                if (_hasBlockBounds) {
                        _scanRect.origin.x=_blockLayoutRect.origin.x;
                        _scanRect.size.width=_blockLayoutRect.size.width;
                } else {
                        _scanRect.origin.x=0;
                        _scanRect.size.width=1e7; // That's what Cocoa is sending
                }
                _scanRect.origin.y+=_scanRect.size.height;
                _scanRect.size.height=0;
                _maxAscender=0;
#if DEBUG_GETLINEFRAGMENTRECT
        NSLog(@"advanced to next line, set _scanRect to: %@", NSStringFromRect(_scanRect));
#endif
        } else {
                _scanRect.origin.x+=fragmentWidth;
                _scanRect.size.width=NSMaxX(_fullLineRect)-_scanRect.origin.x;
#if DEBUG_GETLINEFRAGMENTRECT
        NSLog(@"moved _scanRect to the end of the last fragment: %@", NSStringFromRect(_scanRect));
#endif
        }
}


-(void)layoutNextFragment {

#if DEBUG_TYPESETTER
    NSLog(@"layoutNextFragment");
#endif

        NSRect lineFragmentUsedRect;
        NSRect remainingRect;
        NSRect proposedRect = _scanRect;

        // FIXME: getLineFragmentRect: does actually more that it should do - part of its code (like filing the typesetter layout info) should really be moved to the layoutNextFragment
        // mehod
        [self getLineFragmentRect:&_scanRect usedRect:&lineFragmentUsedRect remainingRect:&remainingRect forStartingGlyphAtIndex:_nextGlyphLocation proposedRect:proposedRect lineSpacing:1 paragraphSpacingBefore:0 paragraphSpacingAfter:0];
}

-(void)fetchAttributes {

#if DEBUG_TYPESETTER
    NSLog(@"fetchAttributes");
#define DEBUG_FETCHATTRIBUTES 0
#endif

   NSFont  *nextFont;
   unsigned characterIndex=_nextGlyphLocation; // FIX
   NSGlyph  spaceGlyph;
   unichar  space=' ';

   _attributes=[_attributedString attributesAtIndex:characterIndex effectiveRange:&_attributesRange];

#if DEBUG_FETCHATTRIBUTES
    NSLog(@"using attributes: %@ at characterIndex: %u effectiveRange: %@", _attributes, characterIndex, NSStringFromRange(_attributesRange));
#endif

    _currentBidiLevel = 0;

    if (_bidiLevels) {
        // Let's process the line - that's mostly resolving blanks and check if we have a direction switch
        NSRange lineRange = [_string lineRangeForRange:_lineRange];
        NSRange range;
        range.location = _lineRange.location;
        range.length = NSMaxRange(lineRange) - range.location;

        unichar text[range.length];
        uint8_t levels[range.length];
        for (NSUInteger i = 0; i < range.length; ++i) {
            levels[i] = _bidiLevels[range.location + i];
        }
        [_string getCharacters:text range:range];

        // Resolve the bidi level for the whitespace in this line [we should save the current bidi level at the start of the line and use it]
        NSBidiHelperProcessLine(_currentParagraphBidiLevel, NULL, text, levels, NO, range.length);

        // We'll create a new fragment everytime the bidi level switches direction
        _currentBidiLevel = levels[characterIndex - range.location];

        int max = MIN(NSMaxRange(range), NSMaxRange(_attributesRange));

        for (int i = characterIndex + 1; i < max; ++i) {
            if ((levels[i - range.location]&1) != (_currentBidiLevel&1)) {
                _attributesRange.length = i - _attributesRange.location;
                break;
            }
        }
    }
    if (_hasBlockBounds && NSMaxRange(_attributesRange) > _blockGlyphLimit) {
        if (_blockGlyphLimit > _attributesRange.location)
            _attributesRange.length = _blockGlyphLimit - _attributesRange.location;
        else
            _attributesRange.length = 0;
    }
    _attributesGlyphRange=_attributesRange; // FIX

   nextFont=NSFontAttributeInDictionary(_attributes);
   if(_font!=nextFont){
#if DEBUG_FETCHATTRIBUTES
       NSLog(@"switching font to %@", nextFont);
#endif
    _previousGlyph=NSNullGlyph;
    _font=nextFont;
    _fontAscender=ceil([_font ascender]);
    _fontDefaultLineHeight=ceil([_font defaultLineHeightForFont]);
    _positionOfGlyph=(void *)[_font methodForSelector:@selector(positionOfGlyph:precededByGlyph:isNominal:)];

    [_font _getNSGlyphs:&spaceGlyph forCharacters:&space length:1];
    _whitespaceAdvancement=[_font advancementForGlyph:spaceGlyph].width;
   }

   if((_currentParagraphStyle=[_attributes objectForKey:NSParagraphStyleAttributeName])==nil){
#if DEBUG_FETCHATTRIBUTES
       NSLog(@"using default paragraph style");
#endif
       _currentParagraphStyle=[NSParagraphStyle defaultParagraphStyle];
   }
   _alignment=[_currentParagraphStyle alignment];
    _currentParagraphBidiLevel = 0;
    if (_bidiLevels) {
        NSRange paragraphRange = [_string paragraphRangeForRange:NSMakeRange(characterIndex, 0)];
        _currentParagraphBidiLevel = _bidiLevels[paragraphRange.location];
    }
    if (_alignment == NSNaturalTextAlignment) {
        _alignment = NSLeftTextAlignment;
        if ((_currentParagraphBidiLevel & 1) ||
            [_currentParagraphStyle baseWritingDirection] == NSWritingDirectionRightToLeft) {
#if DEBUG_FETCHATTRIBUTES
            NSLog(@"switching to right text alignment for bidi");
#endif
            _alignment = NSRightTextAlignment;
        }
    }
   _lineBreakMode=[_currentParagraphStyle lineBreakMode];
}

#import <stdlib.h>
#import <stdint.h>
#import <string.h>

typedef struct {
    NSTextTableBlock *block;
    NSRange charRange;
    NSInteger startingRow;
    NSInteger endRow;
    NSUInteger startRowIdx;
    NSUInteger endRowIdx;
    NSRect layoutRect;
    NSRect contentRect;
    NSRect boundsRect;
    NSInteger nextInRow;
} EdenTypesetterTableCell;

static int EdenTypesetterCompareNSInteger(const void *a, const void *b) {
    NSInteger va = *(const NSInteger *)a;
    NSInteger vb = *(const NSInteger *)b;
    if (va < vb)
        return -1;
    if (va > vb)
        return 1;
    return 0;
}

static NSInteger EdenTypesetterSafeRowEnd(NSInteger start, NSInteger span) {
    if (span < 1)
        span = 1;
    NSInteger delta = span - 1;
    if (start > 0 && delta > NSIntegerMax - start)
        return NSIntegerMax;
    return start + delta;
}

static NSUInteger EdenTypesetterFindRowIdx(const NSInteger *rows,
                                           NSUInteger count, NSInteger key) {
    NSUInteger lo = 0, hi = count;
    while (lo < hi) {
        NSUInteger mid = lo + (hi - lo) / 2;
        if (rows[mid] < key)
            lo = mid + 1;
        else
            hi = mid;
    }
    return (lo < count) ? lo : (count - 1);
}

static NSUInteger EdenTypesetterFindRowEndIdx(const NSInteger *rows,
                                              NSUInteger count,
                                              NSUInteger startIdx,
                                              NSInteger endKey) {
    NSUInteger lo = startIdx, hi = count;
    while (lo < hi) {
        NSUInteger mid = lo + (hi - lo) / 2;
        if (rows[mid] <= endKey)
            lo = mid + 1;
        else
            hi = mid;
    }
    return (lo > startIdx) ? (lo - 1) : startIdx;
}

static CGFloat EdenTypesetterResolveBlockInset(NSTextBlock *block,
                                               NSRectEdge edge,
                                               CGFloat refW) {
    CGFloat sum = 0.0;
    NSTextBlockLayer layers[3] = {NSTextBlockMargin, NSTextBlockBorder,
                                  NSTextBlockPadding};
    for (int i = 0; i < 3; i++) {
        CGFloat v = [block widthForLayer:layers[i] edge:edge];
        if (v > 0.0) {
            if ([block widthValueTypeForLayer:layers[i] edge:edge] ==
                NSTextBlockPercentageValueType)
                v = v * refW / 100.0;
            sum += v;
        }
    }
    return sum;
}

- (CGFloat)_layoutGlyphSubrange:(NSRange)subRange inRect:(NSRect)boxRect {
    if (subRange.length == 0)
        return boxRect.origin.y;

    BOOL savedHasBlock = _hasBlockBounds;
    NSRect savedBlockRect = _blockLayoutRect;
    NSUInteger savedLimit = _blockGlyphLimit;
    unsigned savedNumberOfGlyphs = _numberOfGlyphs;

    _hasBlockBounds = YES;
    _blockLayoutRect = boxRect;
    _blockGlyphLimit = NSMaxRange(subRange);
    _numberOfGlyphs = (unsigned)NSMaxRange(subRange);

    _nextGlyphLocation = (unsigned)subRange.location;
    _attributesRange = NSMakeRange(0, 0);
    _attributesGlyphRange = NSMakeRange(0, 0);
    _glyphCacheRange = NSMakeRange(0, 0);
    _lineRange = NSMakeRange(subRange.location, 0);
    [_glyphRangesInLine removeAllRanges];
    _previousGlyph = NSNullGlyph;
    _scanRect = NSMakeRect(boxRect.origin.x, boxRect.origin.y,
                           boxRect.size.width, 0.0);
    _maxAscender = 0.0;
    _wordWrapWidth = 0.0;
    _wordWrapRange = NSMakeRange(0, 0);
    _paragraphBreak = NO;

    while (_nextGlyphLocation < _numberOfGlyphs) {
        if (!NSLocationInRange(_nextGlyphLocation, _attributesRange))
            [self fetchAttributes];

        typedef void (*fn_t)(id, SEL);
        ((fn_t)_layoutNextFragment)(self, NULL);
        if (NSEqualRects(_scanRect, NSZeroRect))
            break;
    }

    CGFloat endY = _scanRect.origin.y + _scanRect.size.height;
    if (endY <= boxRect.origin.y) {
        NSRect lastRect =
            [_layoutManager lineFragmentRectForGlyphAtIndex:NSMaxRange(subRange) - 1
                                             effectiveRange:NULL];
        if (lastRect.size.height > 0.0)
            endY = NSMaxY(lastRect);
    }

    _hasBlockBounds = savedHasBlock;
    _blockLayoutRect = savedBlockRect;
    _blockGlyphLimit = savedLimit;
    _numberOfGlyphs = savedNumberOfGlyphs;
    return endY;
}

- (CGFloat)_layoutTable:(NSTextTable *)table
                inRange:(NSRange)tableRange
                atDepth:(NSUInteger)depth
                 inRect:(NSRect)inRect
                    atY:(CGFloat)startY {
    NSRect fallbackBox = NSMakeRect(inRect.origin.x, startY, inRect.size.width,
                                    MAX(0.0, NSMaxY(inRect) - startY));
    NSUInteger cap = 16;
    NSUInteger cellCount = 0;
    EdenTypesetterTableCell *cells =
        (EdenTypesetterTableCell *)malloc(sizeof(EdenTypesetterTableCell) * cap);
    if (cells == NULL)
        return [self _layoutGlyphSubrange:tableRange inRect:fallbackBox];

    NSUInteger pos = tableRange.location;
    NSUInteger limit = NSMaxRange(tableRange);

    while (pos < limit) {
        NSRange psRange = NSMakeRange(0, 0);
        NSParagraphStyle *ps =
            [_attributedString attribute:NSParagraphStyleAttributeName
                                 atIndex:pos
                          effectiveRange:&psRange];
        NSArray *blocks = [ps textBlocks];
        NSTextTableBlock *blk =
            ([blocks count] > depth) ? [blocks objectAtIndex:depth] : nil;
        NSUInteger segEnd = MIN(limit, NSMaxRange(psRange));
        if (segEnd <= pos)
            segEnd = pos + 1;

        if (cellCount > 0 && cells[cellCount - 1].block == blk &&
            NSMaxRange(cells[cellCount - 1].charRange) == pos) {
            cells[cellCount - 1].charRange.length =
                segEnd - cells[cellCount - 1].charRange.location;
        } else {
            if (cellCount >= cap) {
                if (cap > SIZE_MAX / (2 * sizeof(EdenTypesetterTableCell))) {
                    free(cells);
                    return [self _layoutGlyphSubrange:tableRange
                                               inRect:fallbackBox];
                }
                cap *= 2;
                EdenTypesetterTableCell *grown =
                    (EdenTypesetterTableCell *)realloc(
                        cells, sizeof(EdenTypesetterTableCell) * cap);
                if (grown == NULL) {
                    free(cells);
                    return [self _layoutGlyphSubrange:tableRange
                                               inRect:fallbackBox];
                }
                cells = grown;
            }
            NSInteger sr = [blk startingRow];
            NSInteger rs = [blk rowSpan];
            EdenTypesetterTableCell *c = &cells[cellCount++];
            c->block = blk;
            c->charRange = NSMakeRange(pos, segEnd - pos);
            c->startingRow = sr;
            c->endRow = EdenTypesetterSafeRowEnd(sr, rs);
            c->startRowIdx = 0;
            c->endRowIdx = 0;
            c->layoutRect = NSZeroRect;
            c->contentRect = NSZeroRect;
            c->boundsRect = NSZeroRect;
            c->nextInRow = -1;
        }
        pos = segEnd;
    }

    if (cellCount == 0) {
        free(cells);
        return startY;
    }

    /* Compress row indices strictly to the cells that exist (O(cellCount)). */
    NSInteger *uniqueRows =
        (NSInteger *)malloc(sizeof(NSInteger) * cellCount);
    if (uniqueRows == NULL) {
        free(cells);
        return [self _layoutGlyphSubrange:tableRange inRect:fallbackBox];
    }
    for (NSUInteger i = 0; i < cellCount; i++)
        uniqueRows[i] = cells[i].startingRow;
    qsort(uniqueRows, cellCount, sizeof(NSInteger),
          EdenTypesetterCompareNSInteger);
    NSUInteger numRows = 0;
    for (NSUInteger i = 0; i < cellCount; i++) {
        if (numRows == 0 || uniqueRows[i] != uniqueRows[numRows - 1])
            uniqueRows[numRows++] = uniqueRows[i];
    }

    NSInteger *rowHead = (NSInteger *)malloc(sizeof(NSInteger) * numRows);
    NSInteger *rowTail = (NSInteger *)malloc(sizeof(NSInteger) * numRows);
    CGFloat *rowTopY = (CGFloat *)malloc(sizeof(CGFloat) * (numRows + 1));
    CGFloat *rowBottomY = (CGFloat *)malloc(sizeof(CGFloat) * numRows);
    if (rowHead == NULL || rowTail == NULL || rowTopY == NULL ||
        rowBottomY == NULL) {
        free(cells);
        free(uniqueRows);
        free(rowHead);
        free(rowTail);
        free(rowTopY);
        free(rowBottomY);
        return [self _layoutGlyphSubrange:tableRange inRect:fallbackBox];
    }

    for (NSUInteger r = 0; r < numRows; r++) {
        rowHead[r] = -1;
        rowTail[r] = -1;
        rowTopY[r] = startY;
        rowBottomY[r] = startY;
    }
    rowTopY[numRows] = startY;

    BOOL hasMultiRowSpan = NO;
    for (NSUInteger i = 0; i < cellCount; i++) {
        NSUInteger rIdx =
            EdenTypesetterFindRowIdx(uniqueRows, numRows, cells[i].startingRow);
        NSUInteger rEndIdx = EdenTypesetterFindRowEndIdx(
            uniqueRows, numRows, rIdx, cells[i].endRow);
        cells[i].startRowIdx = rIdx;
        cells[i].endRowIdx = rEndIdx;
        if (rEndIdx > rIdx)
            hasMultiRowSpan = YES;
        if (rowHead[rIdx] < 0) {
            rowHead[rIdx] = (NSInteger)i;
            rowTail[rIdx] = (NSInteger)i;
        } else {
            cells[rowTail[rIdx]].nextInRow = (NSInteger)i;
            rowTail[rIdx] = (NSInteger)i;
        }
    }

    for (NSUInteger r = 0; r < numRows; r++) {
        CGFloat topY = rowTopY[r];
        CGFloat botY = topY;

        for (NSInteger ci = rowHead[r]; ci >= 0; ci = cells[ci].nextInRow) {
            EdenTypesetterTableCell *c = &cells[ci];
            c->layoutRect = [c->block rectForLayoutAtPoint:NSMakePoint(inRect.origin.x, topY)
                                                    inRect:inRect
                                             textContainer:_container
                                            characterRange:c->charRange];
            [_layoutManager setLayoutRect:c->layoutRect
                             forTextBlock:c->block
                               glyphRange:c->charRange];

            CGFloat endY = [self _layoutRange:c->charRange
                                      atDepth:(depth + 1)
                                       inRect:c->layoutRect
                                          atY:c->layoutRect.origin.y];
            CGFloat contentH = endY - c->layoutRect.origin.y;
            if (contentH <= 0.0)
                contentH = (_fontDefaultLineHeight > 0.0) ? _fontDefaultLineHeight : 12.0;

            c->contentRect = NSMakeRect(c->layoutRect.origin.x,
                                        c->layoutRect.origin.y,
                                        c->layoutRect.size.width, contentH);
            c->boundsRect = [c->block boundsRectForContentRect:c->contentRect
                                                        inRect:inRect
                                                 textContainer:_container
                                                characterRange:c->charRange];

            if (c->endRowIdx == r && NSMaxY(c->boundsRect) > botY)
                botY = NSMaxY(c->boundsRect);
        }

        if (hasMultiRowSpan) {
            for (NSUInteger i = 0; i < cellCount; i++) {
                if (cells[i].endRowIdx > cells[i].startRowIdx &&
                    cells[i].endRowIdx == r) {
                    if (NSMaxY(cells[i].boundsRect) > botY)
                        botY = NSMaxY(cells[i].boundsRect);
                }
            }
        }

        rowBottomY[r] = botY;
        rowTopY[r + 1] = botY;
    }

    for (NSUInteger i = 0; i < cellCount; i++) {
        EdenTypesetterTableCell *c = &cells[i];
        NSUInteger rEnd = c->endRowIdx;
        if (rEnd >= numRows)
            rEnd = numRows - 1;
        CGFloat finalH = rowBottomY[rEnd] - c->boundsRect.origin.y;
        if (finalH < c->boundsRect.size.height)
            finalH = c->boundsRect.size.height;

        CGFloat extraH = finalH - c->boundsRect.size.height;
        if (extraH > 0.0001) {
            CGFloat deltaY = 0.0;
            switch ([c->block verticalAlignment]) {
                case NSTextBlockMiddleAlignment:
                    deltaY = extraH * 0.5;
                    break;
                case NSTextBlockBottomAlignment:
                    deltaY = extraH;
                    break;
                case NSTextBlockTopAlignment:
                case NSTextBlockBaselineAlignment:
                default:
                    deltaY = 0.0;
                    break;
            }
            if (deltaY > 0.0)
                [_layoutManager _shiftLineFragmentsInGlyphRange:c->charRange
                                                         deltaY:deltaY];
        }
        c->boundsRect.size.height = finalH;
        [_layoutManager setBoundsRect:c->boundsRect
                         forTextBlock:c->block
                           glyphRange:c->charRange];
    }

    CGFloat tableBottom =
        EdenTypesetterResolveBlockInset(table, NSMaxYEdge, inRect.size.width);
    CGFloat finalY = rowBottomY[numRows - 1] + tableBottom;

    free(cells);
    free(uniqueRows);
    free(rowHead);
    free(rowTail);
    free(rowTopY);
    free(rowBottomY);
    return finalY;
}

- (CGFloat)_layoutRange:(NSRange)range
                atDepth:(NSUInteger)depth
                 inRect:(NSRect)inRect
                    atY:(CGFloat)startY {
    CGFloat curY = startY;
    NSUInteger pos = range.location;
    NSUInteger limit = NSMaxRange(range);

    while (pos < limit) {
        NSRange psRange = NSMakeRange(0, 0);
        NSParagraphStyle *ps =
            [_attributedString attribute:NSParagraphStyleAttributeName
                                 atIndex:pos
                          effectiveRange:&psRange];
        NSArray *blocks = [ps textBlocks];
        NSUInteger segEnd = MIN(limit, NSMaxRange(psRange));
        if (segEnd <= pos)
            segEnd = pos + 1;

        if ([blocks count] <= depth) {
            NSUInteger runEnd = segEnd;
            while (runEnd < limit) {
                NSRange nr = NSMakeRange(0, 0);
                NSParagraphStyle *nps =
                    [_attributedString attribute:NSParagraphStyleAttributeName
                                         atIndex:runEnd
                                  effectiveRange:&nr];
                if ([[nps textBlocks] count] > depth)
                    break;
                NSUInteger nextEnd = MIN(limit, NSMaxRange(nr));
                runEnd = (nextEnd > runEnd) ? nextEnd : (runEnd + 1);
            }
            NSRect subBox = NSMakeRect(inRect.origin.x, curY,
                                       inRect.size.width,
                                       MAX(0.0, NSMaxY(inRect) - curY));
            curY = [self _layoutGlyphSubrange:NSMakeRange(pos, runEnd - pos)
                                       inRect:subBox];
            pos = runEnd;
        } else {
            NSTextBlock *blk = [blocks objectAtIndex:depth];
            if ([blk isKindOfClass:[NSTextTableBlock class]]) {
                NSTextTable *table = [(NSTextTableBlock *)blk table];
                NSUInteger tableEnd = segEnd;
                while (tableEnd < limit) {
                    NSRange nr = NSMakeRange(0, 0);
                    NSParagraphStyle *nps =
                        [_attributedString attribute:NSParagraphStyleAttributeName
                                             atIndex:tableEnd
                                      effectiveRange:&nr];
                    NSArray *nblocks = [nps textBlocks];
                    if ([nblocks count] <= depth)
                        break;
                    id nb = [nblocks objectAtIndex:depth];
                    if (![nb isKindOfClass:[NSTextTableBlock class]] ||
                        [(NSTextTableBlock *)nb table] != table)
                        break;
                    NSUInteger nextEnd = MIN(limit, NSMaxRange(nr));
                    tableEnd = (nextEnd > tableEnd) ? nextEnd : (tableEnd + 1);
                }
                curY = [self _layoutTable:table
                                  inRange:NSMakeRange(pos, tableEnd - pos)
                                  atDepth:depth
                                   inRect:inRect
                                      atY:curY];
                pos = tableEnd;
            } else {
                NSUInteger blkEnd = segEnd;
                while (blkEnd < limit) {
                    NSRange nr = NSMakeRange(0, 0);
                    NSParagraphStyle *nps =
                        [_attributedString attribute:NSParagraphStyleAttributeName
                                             atIndex:blkEnd
                                      effectiveRange:&nr];
                    NSArray *nblocks = [nps textBlocks];
                    if ([nblocks count] <= depth ||
                        [nblocks objectAtIndex:depth] != blk)
                        break;
                    NSUInteger nextEnd = MIN(limit, NSMaxRange(nr));
                    blkEnd = (nextEnd > blkEnd) ? nextEnd : (blkEnd + 1);
                }
                NSRange blkRange = NSMakeRange(pos, blkEnd - pos);
                NSRect blkLayoutRect =
                    [blk rectForLayoutAtPoint:NSMakePoint(inRect.origin.x, curY)
                                       inRect:inRect
                                textContainer:_container
                               characterRange:blkRange];
                NSRect childInRect = blkLayoutRect;
                if (childInRect.size.width <= 0.0) {
                    CGFloat leftInset =
                        EdenTypesetterResolveBlockInset(blk, NSMinXEdge,
                                                        inRect.size.width);
                    CGFloat rightInset =
                        EdenTypesetterResolveBlockInset(blk, NSMaxXEdge,
                                                        inRect.size.width);
                    CGFloat availW = inRect.size.width - leftInset - rightInset;
                    childInRect.size.width = (availW > 0.0) ? availW : 0.0;
                }
                [_layoutManager setLayoutRect:blkLayoutRect
                                 forTextBlock:blk
                                   glyphRange:blkRange];

                CGFloat endY = [self _layoutRange:blkRange
                                          atDepth:(depth + 1)
                                           inRect:childInRect
                                              atY:blkLayoutRect.origin.y];
                /* Match macOS: compute a non-table block's contentRect from
                 * the union of line fragment rects within its glyph range,
                 * then advance curY past max(endY, NSMaxY(blkBoundsRect)). */
                BOOL haveLineSpan = NO;
                CGFloat contentMinY = blkLayoutRect.origin.y;
                CGFloat contentMaxY = blkLayoutRect.origin.y;
                NSUInteger gi = blkRange.location;
                NSUInteger gEnd = NSMaxRange(blkRange);
                while (gi < gEnd) {
                    NSRange effLine = NSMakeRange(0, 0);
                    NSRect lfr = [_layoutManager lineFragmentRectForGlyphAtIndex:gi
                                                                  effectiveRange:&effLine];
                    if (lfr.size.height > 0.0) {
                        if (!haveLineSpan) {
                            contentMinY = lfr.origin.y;
                            contentMaxY = NSMaxY(lfr);
                            haveLineSpan = YES;
                        } else {
                            if (lfr.origin.y < contentMinY)
                                contentMinY = lfr.origin.y;
                            if (NSMaxY(lfr) > contentMaxY)
                                contentMaxY = NSMaxY(lfr);
                        }
                    }
                    NSUInteger nextG = NSMaxRange(effLine);
                    gi = (nextG > gi) ? nextG : (gi + 1);
                }
                CGFloat contentH = haveLineSpan ? (contentMaxY - contentMinY)
                                                : (endY - blkLayoutRect.origin.y);
                if (contentH <= 0.0)
                    contentH = (_fontDefaultLineHeight > 0.0) ? _fontDefaultLineHeight : 12.0;

                NSRect contentRect =
                    NSMakeRect(blkLayoutRect.origin.x, contentMinY,
                               childInRect.size.width, contentH);
                NSRect blkBoundsRect =
                    [blk boundsRectForContentRect:contentRect
                                           inRect:inRect
                                    textContainer:_container
                                   characterRange:blkRange];

                CGFloat topInset =
                    EdenTypesetterResolveBlockInset(blk, NSMinYEdge,
                                                    inRect.size.width);
                CGFloat bottomInset =
                    EdenTypesetterResolveBlockInset(blk, NSMaxYEdge,
                                                    inRect.size.width);
                CGFloat extraH =
                    (blkBoundsRect.size.height - topInset - bottomInset) -
                    contentH;
                if (extraH > 0.0001) {
                    CGFloat deltaY = 0.0;
                    if ([blk verticalAlignment] == NSTextBlockMiddleAlignment)
                        deltaY = extraH * 0.5;
                    else if ([blk verticalAlignment] == NSTextBlockBottomAlignment)
                        deltaY = extraH;
                    if (deltaY > 0.0)
                        [_layoutManager _shiftLineFragmentsInGlyphRange:blkRange
                                                                 deltaY:deltaY];
                }

                [_layoutManager setBoundsRect:blkBoundsRect
                                 forTextBlock:blk
                                   glyphRange:blkRange];
                curY = MAX(endY, NSMaxY(blkBoundsRect));
                pos = blkEnd;
            }
        }
    }

    return curY;
}

-(void)layoutGlyphsInLayoutManager:(NSLayoutManager *)layoutManager
       startingAtGlyphIndex:(NSUInteger)glyphIndex
   maxNumberOfLineFragments:(NSUInteger)maxNumLines
             nextGlyphIndex:(NSUInteger *)nextGlyph {

#if DEBUG_TYPESETTER
                 NSLog(@"layoutGlyphsInLayoutManager: %@ startingAtGlyphIndex: %lu maxNumberOfLineFragments: %lu nextGlyphIndex: %p",
                       layoutManager,
                       (unsigned long)glyphIndex,
                       (unsigned long)maxNumLines,
                       nextGlyph);
#define DEBUG_LAYOUTGLYPHSINLAYOUTMANAGER 0
#endif


        [layoutManager retain];
   [_layoutManager release];
        _layoutManager=layoutManager;
   _textContainers=[layoutManager textContainers];

   [self setAttributedString:[layoutManager textStorage]];

    NSUInteger length = [_attributedString length];
    _currentBidiLevel = 0;
    _currentParagraphBidiLevel = 0;
    [self _updateBidiLevelsForRange: NSMakeRange(0, length)];

   _nextGlyphLocation=0;
   _numberOfGlyphs=[_string length];
   _glyphCacheRange=NSMakeRange(0,0);
   _previousGlyph=NSNullGlyph;

        NSTextContainer *container = [[_textContainers objectAtIndex:0] retain];

   [_container release];
   _container=container;
   _containerSize=[_container containerSize];

   _attributesRange=NSMakeRange(0,0);
   _attributesGlyphRange=NSMakeRange(0,0);
   _attributes=nil;
   _font=nil;

   _lineRange=NSMakeRange(0,0);
   [_glyphRangesInLine removeAllRanges];
   _previousGlyph=NSNullGlyph;
   _scanRect.origin.x=0;
   _scanRect.origin.y=0;
   _scanRect.size.width=1e7; // That's what Cocoa is sending
   _scanRect.size.height=0;
   _maxAscender=0;
        _wordWrapWidth=0;

   BOOL hasTextBlocks = NO;
   for (NSUInteger scanIdx = 0; scanIdx < length; ) {
       NSRange psRange = NSMakeRange(0, 0);
       NSParagraphStyle *ps =
           [_attributedString attribute:NSParagraphStyleAttributeName
                                atIndex:scanIdx
                         effectiveRange:&psRange];
       if ([[ps textBlocks] count] > 0) {
           hasTextBlocks = YES;
           break;
       }
       scanIdx = (NSMaxRange(psRange) > scanIdx) ? NSMaxRange(psRange) : (scanIdx + 1);
   }

   if (hasTextBlocks) {
       NSRect containerRect =
           NSMakeRect(0.0, 0.0, _containerSize.width, _containerSize.height);
       CGFloat endY = [self _layoutRange:NSMakeRange(0, _numberOfGlyphs)
                                 atDepth:0
                                  inRect:containerRect
                                     atY:0.0];
       _scanRect = NSMakeRect(0.0, endY, _containerSize.width, 0.0);
       _nextGlyphLocation = _numberOfGlyphs;
   } else {
  while(_nextGlyphLocation<_numberOfGlyphs){

#if DEBUG_LAYOUTGLYPHSINLAYOUTMANAGER
      NSLog(@"checking glyph location: %d", _nextGlyphLocation);
#endif

    if(!NSLocationInRange(_nextGlyphLocation,_attributesRange))
     [self fetchAttributes];

    typedef void (*fn_t)(id, SEL);
    ((fn_t)_layoutNextFragment)(self,NULL);
           if (NSEqualRects(_scanRect, NSZeroRect)) {
#if DEBUGLAYOUTGLYPHSINLAYOUTMANAGER
           NSLog(@"_scanRect is zero - bailing...");
#endif
                   break;
           }
   }
   }

   if(_font==nil){
    _font=NSFontAttributeInDictionary(nil);

#if DEBUGLAYOUTGLYPHSINLAYOUTMANAGER
       NSLog(@"_font is nil - defaulting to font: %@", _font);
#endif

    _fontAscender=ceilf([_font ascender]);
    _fontDefaultLineHeight=ceilf([_font defaultLineHeightForFont]);
    _positionOfGlyph=(void *)[_font methodForSelector:@selector(positionOfGlyph:precededByGlyph:isNominal:)];
   }

        if (((_paragraphBreak && _nextGlyphLocation>=_numberOfGlyphs) || _numberOfGlyphs == 0)) {
                NSRect remainingRect; // Ignored for now
                _scanRect.size.height=MAX(_scanRect.size.height,_fontDefaultLineHeight);
        if (_currentParagraphStyle) {
            if (_currentParagraphStyle.maximumLineHeight != 0) {
                _scanRect.size.height = MIN(_scanRect.size.height, _currentParagraphStyle.maximumLineHeight);
            }
            _scanRect.size.height = MAX(_scanRect.size.height, _currentParagraphStyle.minimumLineHeight);
        }
                _scanRect = [_container lineFragmentRectForProposedRect:_scanRect sweepDirection:NSLineSweepRight movementDirection:NSLineMovesDown remainingRect:&remainingRect];
                NSRect usedRect = _scanRect;
                usedRect.size.width = 10;
                [_layoutManager setExtraLineFragmentRect:_scanRect usedRect:usedRect textContainer:_container];
        } else {
                [_layoutManager setExtraLineFragmentRect:NSZeroRect     usedRect:NSZeroRect textContainer:_container];
        }
   _currentParagraphStyle=nil;
   _font=nil;
   _attributes=nil;

   [_container release];
   _container=nil;
   [self setAttributedString:nil];
   _textContainers=nil;
   [_layoutManager release];
   _layoutManager=nil;
}

-(void)insertGlyphs:(const NSGlyph *)glyphs length:(unsigned)length forStartingGlyphAtIndex:(unsigned)glyphIndex characterIndex:(unsigned int)characterIndex
{
    if(glyphs==NULL || length==0)
        return;
    if(glyphIndex+length>_numberOfGlyphs)
        _numberOfGlyphs=glyphIndex+length;
    if(_glyphCacheRange.length>0 && NSIntersectionRange(_glyphCacheRange,NSMakeRange(glyphIndex,length)).length>0)
        _glyphCacheRange=NSMakeRange(0,0);
    if(_layoutManager!=nil){
        [_layoutManager invalidateLayoutForCharacterRange:NSMakeRange(characterIndex,length) actualCharacterRange:NULL];
        [_layoutManager invalidateDisplayForGlyphRange:NSMakeRange(glyphIndex,length)];
    }
}

-(void)setIntAttribute:(int)intAttribute value:(int)value forGlyphAtIndex:(unsigned)glyphIndex
{
    NSMutableDictionary *attributes=objc_getAssociatedObject(self,&kTypesetterIntAttributesKey);
    if(attributes==nil){
        attributes=[NSMutableDictionary dictionary];
        objc_setAssociatedObject(self,&kTypesetterIntAttributesKey,attributes,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    }
    NSNumber *glyphKey=[NSNumber numberWithUnsignedInteger:glyphIndex];
    NSMutableDictionary *glyphAttributes=[attributes objectForKey:glyphKey];
    if(glyphAttributes==nil){
        glyphAttributes=[NSMutableDictionary dictionary];
        [attributes setObject:glyphAttributes forKey:glyphKey];
    }
    [glyphAttributes setObject:[NSNumber numberWithInt:value] forKey:[NSNumber numberWithInt:intAttribute]];
    if(_layoutManager!=nil)
        [_layoutManager invalidateDisplayForGlyphRange:NSMakeRange(glyphIndex,1)];
}

-(NSUInteger)getGlyphsInRange:(NSRange)glyphRange glyphs:(NSGlyph *)glyphs characterIndexes:(NSUInteger *)characterIndexes glyphInscriptions:(NSGlyphInscription *)glyphInscriptions elasticBits:(BOOL *)elasticBits bidiLevels:(unsigned char *)bidiLevels
{
#if DEBUG_TYPESETTER
    NSLog(@"getGlyphsInRange: %@ glyphs: %p characterIndexes: %p glyphInscriptions: %p elasticBits: %p bidiLevels: %p",
          NSStringFromRange(glyphRange),
          glyphs,
          characterIndexes,
          glyphInscriptions,
          elasticBits,
          bidiLevels);
#define DEBUG_GETGLYPHSINRANGE 0
#endif

    NSUInteger result = 0;
    if (glyphs) {
        result = [_layoutManager getGlyphs:glyphs range:glyphRange];
    }
    if (characterIndexes) {
        for (NSUInteger i = 0; i < glyphRange.length; ++i) {
            characterIndexes[i] = glyphRange.location + i;
        }
    }
    if (glyphInscriptions) {
        // Not supported for now
        for (NSUInteger i = 0; i < glyphRange.length; ++i) {
            glyphInscriptions[i] = 0;
        }
    }
    if (elasticBits) {
        // Not supported for now
        for (NSUInteger i = 0; i < glyphRange.length; ++i) {
            elasticBits[i] = NO;
        }
    }
    if (bidiLevels) {
        for (NSUInteger i = 0; i < glyphRange.length; ++i) {
            if (_bidiLevels) {
                bidiLevels[i] = _bidiLevels[glyphRange.location + i];
            } else {
                bidiLevels[i] = 0;
            }
        }
    }
    return result;
}


-(void)setBidiLevels:(const unsigned char *)bidiLevels forGlyphRange:(NSRange)glyphRange {
#if DEBUG_TYPESETTER
    NSLog(@"setBidiLevels: %p forGlyphRange: %@", bidiLevels, NSStringFromRange(glyphRange));
#endif
    // Check if we're all left-to-right - if so, we don't have to use any bidi level
    BOOL ltor = YES;
    if (_bidiLevels) {
        for (unsigned int i = 0; ltor && i < _bidiLevelsCapacity; ++i) {
            if (!NSLocationInRange(i, glyphRange)) {
                ltor = _bidiLevels[i] == 0;
            }
        }
    }
    if (ltor) {
        for (unsigned int i = 0; ltor && i < glyphRange.length; ++i) {
            ltor = bidiLevels[i] == 0;
        }
        if (ltor) {
            // Both the old data and the new one are Left-to-Right only - we don't need any bidilevel
            if (_bidiLevels) {
                NSZoneFree([self zone], _bidiLevels);
                _bidiLevels = NULL;
            }
            return;
        }
    }
    // Both ltor & ltor
    if (_bidiLevels == NULL) {
        _bidiLevelsCapacity = MAX([_attributedString length], 32);
        _bidiLevels = (uint8_t *)NSZoneMalloc([self zone], _bidiLevelsCapacity * sizeof(uint8_t));
        // Anything new is left-to-right by default
        bzero(_bidiLevels, _bidiLevelsCapacity);
    }
    if (_bidiLevelsCapacity < NSMaxRange(glyphRange)) {
        int newBidiLevelsCapacity = MAX(_bidiLevelsCapacity*2, NSMaxRange(glyphRange));
        _bidiLevels = (uint8_t *)NSZoneRealloc([self zone], _bidiLevels, newBidiLevelsCapacity * sizeof(uint8_t));
        // Anything new is left-to-right by default
        bzero(_bidiLevels + _bidiLevelsCapacity, newBidiLevelsCapacity - _bidiLevelsCapacity);
        _bidiLevelsCapacity = newBidiLevelsCapacity;
    }
    memcpy(_bidiLevels+glyphRange.location, bidiLevels, glyphRange.length * sizeof(uint8_t));
}

-(void)_updateBidiLevelsForRange:(NSRange)range
{
#if DEBUG_TYPESETTER
    NSLog(@"_updateBidiLevelsForRange: %@", NSStringFromRange(range));
#endif
    if (NSBidiHelperBidiInfoAvailable()) {
        NSString *string = [[self attributedString] string];
        range = [string paragraphRangeForRange:range];
        if (range.length == 0) {
            return;
        }
        unichar *buffer = malloc(range.length * sizeof(unichar));
        if (buffer == NULL) {
            return;
        }
        [string getCharacters:buffer range:range];

        /* Fast path: pure LTR (ASCII / Latin / Greek / Cyrillic) needs no ICU BiDi pass
         * when no prior RTL bidi levels exist. */
        if (_bidiLevels == NULL) {
            BOOL hasPotentialBidi = NO;
            for (NSUInteger i = 0; i < range.length; i++) {
                if (buffer[i] >= 0x0590) {
                    hasPotentialBidi = YES;
                    break;
                }
            }
            if (!hasPotentialBidi) {
                free(buffer);
                return;
            }
        }

        uint8_t *bidiLevels = malloc(range.length * sizeof(uint8_t));
        if (bidiLevels == NULL) {
            free(buffer);
            return;
        }

        int level = -1;
        NSBidiHelperParagraph(&level, buffer, bidiLevels, range.length);
        free(buffer);

        [self setBidiLevels:bidiLevels forGlyphRange:range];

        free(bidiLevels);
    }
}
@end
