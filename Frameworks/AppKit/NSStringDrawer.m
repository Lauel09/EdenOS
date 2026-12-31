/* Copyright (c) 2006-2007 Christopher J. W. Lloyd <cjwl@objc.net>
                 2009 Markus Hitter <mah@jump-ing.de>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSStringDrawer.h>
#import <AppKit/NSTextStorage.h>
#import <AppKit/NSLayoutManager.h>
#import <AppKit/NSTextContainer.h>
#import <AppKit/NSStringDrawing.h>
#import <AppKit/NSParagraphStyle.h>
#import <AppKit/NSAttributedString.h>
#import <AppKit/NSView.h>
#import <AppKit/NSGraphicsContextFunctions.h>
#import <ApplicationServices/ApplicationServices.h>
#include <stdlib.h>
#include <string.h>

const float NSStringDrawerLargeDimension=1000000.;

static NSAttributedString *_truncateSingleParagraphTail(NSAttributedString *para, CGFloat maxWidth) {
   NSUInteger len = [para length];
   if (len == 0)
      return para;
   NSSize size = [para size];
   if (size.width <= maxWidth)
      return para;

   /* Collect composed character sequence (grapheme cluster) end boundaries so
    * truncation never cuts inside surrogate pairs, regional indicator flags,
    * compound emoji, or base + combining accent sequences. */
   NSString *raw = [para string];
   NSUInteger stackBounds[128];
   NSUInteger cap = 128;
   NSUInteger *bounds = stackBounds;
   NSUInteger count = 0;
   bounds[count++] = 0;

   NSUInteger pos = 0;
   while (pos < len) {
      NSRange seq = [raw rangeOfComposedCharacterSequenceAtIndex:pos];
      NSUInteger next = NSMaxRange(seq);
      if (next <= pos)
         next = pos + 1;
      if (next > len)
         next = len;
      if (count >= cap) {
         NSUInteger newCap = cap * 2;
         NSUInteger *grown = (NSUInteger *)malloc(newCap * sizeof(NSUInteger));
         if (grown == NULL) {
            if (bounds != stackBounds)
               free(bounds);
            return para;
         }
         memcpy(grown, bounds, count * sizeof(NSUInteger));
         if (bounds != stackBounds)
            free(bounds);
         bounds = grown;
         cap = newCap;
      }
      bounds[count++] = next;
      pos = next;
   }

   NSAttributedString *best = nil;
   if (count >= 2) {
      NSUInteger lo = 0;
      NSUInteger hi = count - 2;
      while (lo <= hi) {
         NSUInteger mid = lo + (hi - lo) / 2;
         NSUInteger cutLen = bounds[mid];
         NSUInteger attrIndex = (cutLen > 0) ? (cutLen - 1) : 0;
         NSDictionary *attributes = [para attributesAtIndex:attrIndex effectiveRange:NULL];
         NSAttributedString *ellipsis =
            [[[NSAttributedString alloc] initWithString:@"\u2026" attributes:attributes] autorelease];
         NSMutableAttributedString *candidate =
            [[[para attributedSubstringFromRange:NSMakeRange(0, cutLen)] mutableCopy] autorelease];
         [candidate appendAttributedString:ellipsis];
         NSSize candidateSize = [candidate size];
         if (candidateSize.width <= maxWidth) {
            best = candidate;
            lo = mid + 1;
         } else {
            if (mid == 0)
               break;
            hi = mid - 1;
         }
      }
   }

   if (bounds != stackBounds)
      free(bounds);

   if (best != nil)
      return best;

   NSDictionary *attributes = [para attributesAtIndex:0 effectiveRange:NULL];
   return [[[NSAttributedString alloc] initWithString:@"\u2026" attributes:attributes] autorelease];
}

@interface NSAttributedString (NSStringDrawerPrivate)
-(void)_clipAndDrawInRect:(NSRect)rect truncatingTail:(BOOL)truncateTail respectParagraphLineBreakMode:(BOOL)respectMode;
@end

@implementation NSStringDrawer

+(NSStringDrawer *)sharedStringDrawer {
   return NSThreadSharedInstance(@"NSStringDrawer");
}

-(NSStringDrawer *)init {
   self=[super init];
   if (self!=nil) {
    _textStorage=[NSTextStorage new];
    _layoutManager=[NSLayoutManager new];
    _textContainer=[[NSTextContainer alloc] init];
    [_textStorage addLayoutManager:_layoutManager];
    [_layoutManager addTextContainer:_textContainer];
   }
   return self;
}

-(NSSize)sizeOfString:(NSString *)string withAttributes:(NSDictionary *)attributes  inSize:(NSSize)maxSize {
   if(maxSize.width==NSZeroSize.width && maxSize.height==NSZeroSize.height)
    maxSize=NSMakeSize(NSStringDrawerLargeDimension,NSStringDrawerLargeDimension);
   [_textContainer setContainerSize:maxSize];
   [_textStorage beginEditing];
   [_textStorage replaceCharactersInRange:NSMakeRange(0,[_textStorage length]) withString:string];
   [_textStorage setAttributes:attributes range:NSMakeRange(0,[_textStorage length])];
   [_textStorage endEditing];
   return [_layoutManager usedRectForTextContainer:_textContainer].size;
}

-(void)drawString:(NSString *)string withAttributes:(NSDictionary *)attributes inRect:(NSRect)rect {
   NSParagraphStyle *ps = [attributes objectForKey:NSParagraphStyleAttributeName];
   if (ps != nil && [ps lineBreakMode] == NSLineBreakByTruncatingTail) {
      [string _clipAndDrawInRect:rect withAttributes:attributes truncatingTail:YES];
      return;
   }
   NSRange glyphRange;

   [_textContainer setContainerSize:rect.size];
   [_textStorage beginEditing];
   [_textStorage replaceCharactersInRange:NSMakeRange(0,[_textStorage length]) withString:string];
   [_textStorage setAttributes:attributes range:NSMakeRange(0,[_textStorage length])];
   [_textStorage endEditing];

   glyphRange=[_layoutManager glyphRangeForTextContainer:_textContainer];
    
   [_layoutManager drawBackgroundForGlyphRange:glyphRange atPoint:rect.origin];
   [_layoutManager drawGlyphsForGlyphRange:glyphRange atPoint:rect.origin];
}

-(void)drawString:(NSString *)string withAttributes:(NSDictionary *)attributes atPoint:(NSPoint)point inSize:(NSSize)maxSize {
   NSRange glyphRange;

   if(maxSize.width==NSZeroSize.width && maxSize.height==NSZeroSize.height)
    maxSize=NSMakeSize(NSStringDrawerLargeDimension,NSStringDrawerLargeDimension);
   [_textContainer setContainerSize:maxSize];
   [_textStorage beginEditing];
   [_textStorage replaceCharactersInRange:NSMakeRange(0,[_textStorage length]) withString:string];
   [_textStorage setAttributes:attributes range:NSMakeRange(0,[_textStorage length])];
   [_textStorage endEditing];

   glyphRange=[_layoutManager glyphRangeForTextContainer:_textContainer];
   [_layoutManager drawBackgroundForGlyphRange:glyphRange atPoint:point];
   [_layoutManager drawGlyphsForGlyphRange:glyphRange atPoint:point];
}

-(NSSize)sizeOfAttributedString:(NSAttributedString *)astring inSize:(NSSize)maxSize {
   if(maxSize.width==NSZeroSize.width && maxSize.height==NSZeroSize.height)
    maxSize=NSMakeSize(NSStringDrawerLargeDimension,NSStringDrawerLargeDimension);
   [_textContainer setContainerSize:maxSize];
   [_textStorage setAttributedString:astring];
   return [_layoutManager usedRectForTextContainer:_textContainer].size;
}

-(void)_drawAttributedStringDirectly:(NSAttributedString *)astring inRect:(NSRect)rect {
   NSRange glyphRange;

   [_textContainer setContainerSize:rect.size];
   [_textStorage setAttributedString:astring];

   glyphRange=[_layoutManager glyphRangeForTextContainer:_textContainer];
   [_layoutManager drawBackgroundForGlyphRange:glyphRange atPoint:rect.origin];
   [_layoutManager drawGlyphsForGlyphRange:glyphRange atPoint:rect.origin];
}

-(void)drawAttributedString:(NSAttributedString *)astring inRect:(NSRect)rect {
   if (astring != nil && [astring length] > 0) {
      NSUInteger len = [astring length];
      NSUInteger pos = 0;
      BOOL anyTruncateTail = NO;
      while (pos < len) {
         NSRange effRange = NSMakeRange(0, 0);
         NSParagraphStyle *ps = [astring attribute:NSParagraphStyleAttributeName
                                           atIndex:pos
                                    effectiveRange:&effRange];
         if (ps != nil && [ps lineBreakMode] == NSLineBreakByTruncatingTail) {
            anyTruncateTail = YES;
            break;
         }
         NSUInteger next = NSMaxRange(effRange);
         pos = (next > pos) ? next : (pos + 1);
      }
      if (anyTruncateTail) {
         [astring _clipAndDrawInRect:rect truncatingTail:YES respectParagraphLineBreakMode:YES];
         return;
      }
   }
   [self _drawAttributedStringDirectly:astring inRect:rect];
}

-(void)drawAttributedString:(NSAttributedString *)astring atPoint:(NSPoint)point inSize:(NSSize)maxSize {
   NSRange glyphRange;

   if(maxSize.width==NSZeroSize.width && maxSize.height==NSZeroSize.height)
    maxSize=NSMakeSize(NSStringDrawerLargeDimension,NSStringDrawerLargeDimension);
   [_textContainer setContainerSize:maxSize];
   [_textStorage setAttributedString:astring];

   glyphRange=[_layoutManager glyphRangeForTextContainer:_textContainer];
   [_layoutManager drawBackgroundForGlyphRange:glyphRange atPoint:point];
   [_layoutManager drawGlyphsForGlyphRange:glyphRange atPoint:point];
}

@end

@implementation NSString(NSStringDrawer)

- (void)_clipAndDrawInRect:(NSRect)rect withAttributes:(NSDictionary *)attributes truncatingTail:(BOOL)truncateTail
{
	NSAttributedString *string = [[[NSAttributedString alloc] initWithString:self attributes:attributes] autorelease];
	[string _clipAndDrawInRect:rect truncatingTail: truncateTail];
}

// Draw self in the rect, clipped - add ellipsis if needed 
-(void)_clipAndDrawInRect:(NSRect)rect withAttributes:(NSDictionary *)attributes {
	[self _clipAndDrawInRect: rect withAttributes: attributes truncatingTail: YES];
}

@end

@implementation NSAttributedString(NSStringDrawer)

-(void)_clipAndDrawInRect:(NSRect)rect truncatingTail:(BOOL)truncateTail respectParagraphLineBreakMode:(BOOL)respectMode
{
   if (rect.size.width <= 0.0 || rect.size.height <= 0.0)
      return;

   NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
   // In a perfect world, we could use the NSLineBreakByTruncatingTail attribute, but that's not supported for now
   // by Cocotron
   NSAttributedString *string = self;
   NSUInteger totalLen = [string length];

   if (truncateTail && totalLen > 0) {
      NSString *raw = [string string];
      NSMutableAttributedString *rebuilt = nil;
      NSUInteger pos = 0;
      BOOL anyChanged = NO;

      while (pos < totalLen) {
         NSUInteger paraStart = pos;
         NSUInteger contentsEnd = pos;
         while (contentsEnd < totalLen) {
            unichar ch = [raw characterAtIndex:contentsEnd];
            if (ch == '\n' || ch == '\r' || ch == 0x2028 || ch == 0x2029)
               break;
            contentsEnd++;
         }
         NSUInteger paraEnd = contentsEnd;
         if (paraEnd < totalLen) {
            unichar ch = [raw characterAtIndex:paraEnd];
            paraEnd++;
            if (ch == '\r' && paraEnd < totalLen && [raw characterAtIndex:paraEnd] == '\n')
               paraEnd++;
         }

         NSRange contentRange = NSMakeRange(paraStart, contentsEnd - paraStart);
         NSRange termRange = NSMakeRange(contentsEnd, paraEnd - contentsEnd);

         BOOL shouldTruncatePara = YES;
         if (respectMode && contentRange.length > 0) {
            NSParagraphStyle *ps = [string attribute:NSParagraphStyleAttributeName
                                             atIndex:contentRange.location
                                      effectiveRange:NULL];
            if (ps == nil || [ps lineBreakMode] != NSLineBreakByTruncatingTail)
               shouldTruncatePara = NO;
         }

         NSAttributedString *paraPiece =
            (contentRange.length > 0)
               ? [string attributedSubstringFromRange:contentRange]
               : nil;
         NSAttributedString *finalPara = paraPiece;
         if (paraPiece != nil && shouldTruncatePara) {
            finalPara = _truncateSingleParagraphTail(paraPiece, rect.size.width);
            if (finalPara != paraPiece)
               anyChanged = YES;
         }

         if (paraStart == 0 && paraEnd == totalLen) {
            if (finalPara != nil && anyChanged)
               string = finalPara;
            break;
         }

         if (rebuilt == nil)
            rebuilt = [[[NSMutableAttributedString alloc] init] autorelease];
         if (finalPara != nil)
            [rebuilt appendAttributedString:finalPara];
         if (termRange.length > 0)
            [rebuilt appendAttributedString:[string attributedSubstringFromRange:termRange]];

         pos = paraEnd;
      }

      if (rebuilt != nil && anyChanged)
         string = rebuilt;
   }

   NSSize size = [string size];
   BOOL needsClip = (truncateTail || size.width > rect.size.width + 0.5 || size.height > rect.size.height + 0.5);
   CGContextRef graphicsPort = needsClip ? NSCurrentGraphicsPort() : NULL;
   if (needsClip && graphicsPort != NULL) {
      NSRect clipRect = rect;
      if (truncateTail && size.height <= rect.size.height + 2.0) {
         clipRect.size.height += 2.0;
      }
      CGContextSaveGState(graphicsPort);
      CGContextClipToRect(graphicsPort, clipRect);
   }
   if (truncateTail) {
      NSSize drawSize = NSMakeSize(MAX(rect.size.width, size.width), MAX(rect.size.height, size.height));
      [[NSStringDrawer sharedStringDrawer] drawAttributedString:string atPoint:rect.origin inSize:drawSize];
   } else {
      [[NSStringDrawer sharedStringDrawer] _drawAttributedStringDirectly:string inRect:rect];
   }
   if (needsClip && graphicsPort != NULL) {
      CGContextRestoreGState(graphicsPort);
   }
   [pool drain];
}

// Draw self in the rect, clipped - add ellipsis if needed 
-(void)_clipAndDrawInRect:(NSRect)rect truncatingTail:(BOOL)truncateTail
{
   [self _clipAndDrawInRect:rect truncatingTail:truncateTail respectParagraphLineBreakMode:NO];
}

-(void)_clipAndDrawInRect:(NSRect)rect
{
	[self _clipAndDrawInRect: rect truncatingTail: YES];
}

@end
