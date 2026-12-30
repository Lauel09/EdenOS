/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTextLayoutFragment implementation. */
#import "NSTextLayoutFragment.h"
#import "NSTextElement.h"
#import "NSTextLineFragment.h"
#import "NSTextLayoutManager.h"
#import "NSTextContentStorage.h"
#import <AppKit/NSTextContainer.h>
#import <AppKit/NSAttributedString.h>
#import <AppKit/NSParagraphStyle.h>
#import <AppKit/NSFont.h>
#import <AppKit/NSStringDrawing.h>
#import <AppKit/NSTextAttachment.h>
#import <AppKit/NSTextAttachmentCell.h>
#include <math.h>

static NSInteger EdenLayoutFragmentLocationOffset(id location) {
    if (location == nil)
        return NSNotFound;
    if ([location isKindOfClass:[NSTextContentStorageLocation class]])
        return [(NSTextContentStorageLocation *)location offset];
    if ([location respondsToSelector:@selector(offset)]) {
        id value = [(id)location valueForKey:@"offset"];
        if ([value respondsToSelector:@selector(integerValue)])
            return [value integerValue];
    }
    if ([location respondsToSelector:@selector(value)]) {
        id value = [(id)location valueForKey:@"value"];
        if ([value respondsToSelector:@selector(integerValue)])
            return [value integerValue];
    }
    return NSNotFound;
}

@interface NSTextLayoutFragmentLocation : NSObject <NSTextLocation>
@end

@implementation NSTextLayoutFragmentLocation
- (NSComparisonResult)compare:(id<NSTextLocation>)location {
    (void)location;
    return NSOrderedSame;
}
- (BOOL)isEqual:(id)object {
    return [object isKindOfClass:[NSTextLayoutFragmentLocation class]];
}
- (NSUInteger)hash {
    return 1;
}
@end

@implementation NSTextLayoutFragment {
    NSTextLayoutManager *_textLayoutManager;
    NSTextElement *_textElement;
    NSTextRange *_rangeInElement;
    NSArray *_textLineFragments;
    NSTextLayoutFragmentState _state;
    CGRect _layoutFragmentFrame;
    NSOperationQueue *_layoutQueue;
    NSArray *_textAttachmentViewProviders;
}

- (instancetype)initWithTextElement:(NSTextElement *)textElement
                              range:(NSTextRange *)rangeInElement {
    self = [super init];
    if (self != nil) {
        _textElement = textElement;
        NSTextRange *range = rangeInElement;
        if (range == nil)
            range = textElement.elementRange;
        if (range == nil) {
            NSTextLayoutFragmentLocation *location =
                [[NSTextLayoutFragmentLocation alloc] init];
            range = [[NSTextRange alloc] initWithLocation:location];
            [range autorelease];
            [location release];
        }
        _rangeInElement = [range retain];
    }
    return self;
}

- (void)dealloc {
    [_rangeInElement release];
    [_textLineFragments release];
    [_layoutQueue release];
    [_textAttachmentViewProviders release];
    [super dealloc];
}

- (NSTextLayoutManager *)textLayoutManager {
    return _textLayoutManager;
}

- (void)setTextLayoutManager:(NSTextLayoutManager *)textLayoutManager {
    _textLayoutManager = textLayoutManager;
}

- (NSTextElement *)textElement {
    return _textElement;
}

- (NSTextRange *)rangeInElement {
    return _rangeInElement;
}

- (NSAttributedString *)_edenAttributedString {
    if (_textElement != nil &&
        [_textElement respondsToSelector:@selector(attributedString)])
        return [(id)_textElement attributedString];
    return nil;
}

- (CGFloat)_edenLineHeightForRange:(NSRange)range
                  attributedString:(NSAttributedString *)attributed {
    NSFont *font = nil;
    NSUInteger length = attributed.length;
    if (length > 0) {
        NSUInteger index = range.location < length ? range.location : length - 1;
        font = [attributed attribute:NSFontAttributeName atIndex:index effectiveRange:NULL];
    }
    if (font == nil)
        font = [NSFont systemFontOfSize:12.0];
    CGFloat height = [font defaultLineHeightForFont];
    if (height <= 0.0)
        height = [font ascender] - [font descender] + [font leading];
    if (height <= 0.0)
        height = 14.0;
    if (range.length > 0 && range.location < length &&
        range.length <= length - range.location) {
        NSAttributedString *substring =
            [attributed attributedSubstringFromRange:range];
        if (substring.length > 0) {
            NSSize measured = [substring size];
            if (measured.height > height)
                height = measured.height;
        }
    }
    return ceil(height);
}

- (void)_edenAppendLineToArray:(NSMutableArray *)lines
              attributedString:(NSAttributedString *)attributed
                         range:(NSRange)range
                             x:(CGFloat)x
                             y:(CGFloat *)y {
    NSTextLineFragment *line =
        [[NSTextLineFragment alloc] initWithAttributedString:attributed range:range];
    [line setTextLayoutFragment:self];
    CGFloat width = 0.0;
    if (attributed != nil && range.length > 0 &&
        range.location + range.length <= attributed.length) {
        NSUInteger contentLength = range.length;
        NSString *string = [attributed string];
        NSUInteger index = range.location + contentLength;
        while (contentLength > 0 && index > range.location) {
            unichar c = [string characterAtIndex:index - 1];
            if (c == '\n' || c == '\r' || c == 0x2028 || c == 0x2029) {
                contentLength--;
                index--;
            } else {
                break;
            }
        }
        if (contentLength > 0) {
            NSAttributedString *substring =
                [attributed attributedSubstringFromRange:
                    NSMakeRange(range.location, contentLength)];
            if (substring.length > 0)
                width = [substring size].width;
        }
    }
    CGFloat height = [self _edenLineHeightForRange:range attributedString:attributed];
    if (attributed != nil && range.length > 0 && range.location < attributed.length) {
        id attachment = [attributed attribute:NSAttachmentAttributeName
                                      atIndex:range.location
                               effectiveRange:NULL];
        if ([attachment isKindOfClass:[NSTextAttachment class]]) {
            id cell = [(NSTextAttachment *)attachment attachmentCell];
            if ([cell respondsToSelector:@selector(cellSize)]) {
                NSSize cellSize = [cell cellSize];
                if (cellSize.height > height)
                    height = cellSize.height;
            }
        }
    }
    [line setGlyphOrigin:CGPointMake(x, *y)];
    [line setTypographicBounds:CGRectMake(x, *y, width, height)];
    [lines addObject:line];
    *y += height;
    [line release];
}

- (void)_edenEnsureLineFragments {
    if (_state == NSTextLayoutFragmentStateLayoutAvailable &&
        _textLineFragments != nil)
        return;
    NSMutableArray *lines = [[NSMutableArray alloc] init];
    NSAttributedString *attributed = [self _edenAttributedString];
    if (attributed == nil)
        attributed = [[[NSAttributedString alloc] initWithString:@""] autorelease];
    NSTextContainer *container = [_textLayoutManager textContainer];
    CGFloat padding = container != nil ? [container lineFragmentPadding] : 0.0;
    CGFloat containerWidth = container != nil ? [container containerSize].width : 0.0;
    CGFloat maxWidth = containerWidth > 0.0
        ? containerWidth - 2.0 * padding
        : 1.0e7;
    if (maxWidth <= 1.0)
        maxWidth = 1.0e7;
    CGFloat y = [self topMargin];
    NSString *raw = [attributed string];
    NSUInteger total = raw.length;
    NSUInteger cursor = 0;
    BOOL created = NO;
    do {
        NSUInteger paraStart = cursor;
        while (cursor < total) {
            unichar c = [raw characterAtIndex:cursor];
            cursor++;
            if (c == '\n' || c == 0x2028 || c == 0x2029)
                break;
            if (c == '\r') {
                if (cursor < total && [raw characterAtIndex:cursor] == '\n')
                    cursor++;
                break;
            }
        }
        NSUInteger paraEnd = cursor;
        NSUInteger contentEnd = paraEnd;
        while (contentEnd > paraStart) {
            unichar c = [raw characterAtIndex:contentEnd - 1];
            if (c == '\n' || c == '\r' || c == 0x2028 || c == 0x2029)
                contentEnd--;
            else
                break;
        }
        if (contentEnd <= paraStart) {
            [self _edenAppendLineToArray:lines
                        attributedString:attributed
                                   range:NSMakeRange(paraStart, paraEnd - paraStart)
                                       x:padding
                                       y:&y];
            created = YES;
        } else {
            NSUInteger lineStart = paraStart;
            while (lineStart < contentEnd) {
                NSUInteger lineEnd = contentEnd;
                NSUInteger breakPosition = NSNotFound;
                NSUInteger probe = lineStart;
                while (probe < contentEnd) {
                    NSRange sequence = [raw rangeOfComposedCharacterSequenceAtIndex:probe];
                    NSUInteger next = NSMaxRange(sequence);
                    if (next <= probe)
                        next = probe + 1;
                    if (next > contentEnd)
                        next = contentEnd;
                    NSAttributedString *candidate =
                        [attributed attributedSubstringFromRange:
                            NSMakeRange(lineStart, next - lineStart)];
                    CGFloat width = [candidate size].width;
                    if (width > maxWidth && next > lineStart) {
                        if (breakPosition != NSNotFound && breakPosition > lineStart) {
                            lineEnd = breakPosition;
                        } else {
                            lineEnd = probe;
                            if (lineEnd <= lineStart)
                                lineEnd = next;
                        }
                        break;
                    }
                    unichar c = [raw characterAtIndex:probe];
                    if (c == ' ' || c == '\t' || c == '-' || c == ',' ||
                        c == '.' || c == ';' || c == '/')
                        breakPosition = next;
                    probe = next;
                    lineEnd = probe;
                }
                if (lineEnd <= lineStart)
                    lineEnd = contentEnd;
                if (lineEnd > contentEnd)
                    lineEnd = contentEnd;
                NSUInteger rangeEnd = lineEnd;
                if (lineEnd >= contentEnd && paraEnd > contentEnd)
                    rangeEnd = paraEnd;
                [self _edenAppendLineToArray:lines
                            attributedString:attributed
                                       range:NSMakeRange(lineStart, rangeEnd - lineStart)
                                           x:padding
                                           y:&y];
                created = YES;
                lineStart = lineEnd;
            }
        }
        if (cursor >= total)
            break;
    } while (cursor < total);
    if (!created || lines.count == 0) {
        [self _edenAppendLineToArray:lines
                    attributedString:attributed
                               range:NSMakeRange(0, 0)
                                   x:padding
                                   y:&y];
    }
    [_textLineFragments release];
    _textLineFragments = [lines copy];
    [lines release];
    CGFloat maxX = 0.0;
    for (NSTextLineFragment *line in _textLineFragments) {
        CGRect bounds = [line typographicBounds];
        CGFloat right = bounds.origin.x + bounds.size.width;
        if (right > maxX)
            maxX = right;
    }
    CGFloat totalWidth = containerWidth > 0.0
        ? containerWidth
        : maxX + padding;
    CGFloat totalHeight = y + [self bottomMargin];
    _layoutFragmentFrame.size = CGSizeMake(totalWidth, totalHeight);
    _state = NSTextLayoutFragmentStateLayoutAvailable;
}

- (NSArray *)textLineFragments {
    [self _edenEnsureLineFragments];
    return _textLineFragments;
}

- (void)setTextLineFragments:(NSArray *)lineFragments {
    NSArray *copy = [lineFragments copy];
    [_textLineFragments release];
    _textLineFragments = copy;
    if (copy != nil && copy.count > 0)
        _state = NSTextLayoutFragmentStateLayoutAvailable;
}

- (NSTextLayoutFragmentState)state {
    return _state;
}

- (void)setState:(NSTextLayoutFragmentState)state {
    _state = state;
}

- (CGRect)layoutFragmentFrame {
    return _layoutFragmentFrame;
}

- (void)setLayoutFragmentFrame:(CGRect)frame {
    _layoutFragmentFrame = frame;
}

- (CGRect)renderingSurfaceBounds {
    NSArray *lines = [self textLineFragments];
    if (lines.count == 0)
        return CGRectZero;
    CGRect result = CGRectZero;
    BOOL first = YES;
    for (NSTextLineFragment *line in lines) {
        CGRect bounds = [line typographicBounds];
        if (first) {
            result = bounds;
            first = NO;
        } else {
            result = CGRectUnion(result, bounds);
        }
    }
    return result;
}

- (CGFloat)leadingPadding {
    NSTextContainer *container = [_textLayoutManager textContainer];
    return container != nil ? [container lineFragmentPadding] : 0.0;
}

- (CGFloat)trailingPadding {
    NSTextContainer *container = [_textLayoutManager textContainer];
    return container != nil ? [container lineFragmentPadding] : 0.0;
}

- (CGFloat)topMargin {
    NSAttributedString *attributed = [self _edenAttributedString];
    if (attributed.length == 0)
        return 0.0;
    NSParagraphStyle *style = [attributed attribute:NSParagraphStyleAttributeName
                                            atIndex:0
                                     effectiveRange:NULL];
    return style != nil ? [style paragraphSpacingBefore] : 0.0;
}

- (CGFloat)bottomMargin {
    NSAttributedString *attributed = [self _edenAttributedString];
    if (attributed.length == 0)
        return 0.0;
    NSParagraphStyle *style = [attributed attribute:NSParagraphStyleAttributeName
                                            atIndex:attributed.length - 1
                                     effectiveRange:NULL];
    return style != nil ? [style paragraphSpacing] : 0.0;
}

- (NSOperationQueue *)layoutQueue {
    return _layoutQueue;
}

- (void)setLayoutQueue:(NSOperationQueue *)queue {
    NSOperationQueue *retained = [queue retain];
    [_layoutQueue release];
    _layoutQueue = retained;
}

- (NSArray *)textAttachmentViewProviders {
    if (_textAttachmentViewProviders == nil)
        _textAttachmentViewProviders = [[NSArray alloc] init];
    return _textAttachmentViewProviders;
}

- (NSTextLineFragment *)textLineFragmentForVerticalOffset:(CGFloat)verticalOffset
                                        requiresExactMatch:(BOOL)requiresExactMatch {
    NSArray *lines = [self textLineFragments];
    NSTextLineFragment *nearest = nil;
    CGFloat nearestDistance = CGFLOAT_MAX;
    for (NSTextLineFragment *line in lines) {
        CGRect bounds = [line typographicBounds];
        CGFloat minY = bounds.origin.y;
        CGFloat maxY = bounds.origin.y + bounds.size.height;
        if (verticalOffset >= minY && verticalOffset < maxY)
            return line;
        CGFloat distance = 0.0;
        if (verticalOffset < minY)
            distance = minY - verticalOffset;
        else if (verticalOffset >= maxY)
            distance = verticalOffset - maxY;
        if (nearest == nil || distance < nearestDistance) {
            nearest = line;
            nearestDistance = distance;
        }
    }
    return requiresExactMatch ? nil : nearest;
}

- (NSTextLineFragment *)textLineFragmentForTextLocation:(id<NSTextLocation>)textLocation
                                     isUpstreamAffinity:(BOOL)isUpstreamAffinity {
    NSArray *lines = [self textLineFragments];
    if (lines.count == 0)
        return nil;
    NSInteger locationOffset = EdenLayoutFragmentLocationOffset(textLocation);
    if (locationOffset == NSNotFound)
        return isUpstreamAffinity ? [lines lastObject] : [lines objectAtIndex:0];
    NSInteger baseOffset = NSNotFound;
    if (_rangeInElement != nil)
        baseOffset = EdenLayoutFragmentLocationOffset([_rangeInElement location]);
    if (baseOffset == NSNotFound && _textElement != nil)
        baseOffset = EdenLayoutFragmentLocationOffset([[_textElement elementRange] location]);
    NSInteger relative = baseOffset != NSNotFound ? locationOffset - baseOffset : locationOffset;
    NSTextLineFragment *previous = nil;
    for (NSTextLineFragment *line in lines) {
        NSRange range = [line characterRange];
        NSInteger start = (NSInteger)range.location;
        NSInteger end = start + (NSInteger)range.length;
        if (relative < start) {
            if (isUpstreamAffinity && previous != nil)
                return previous;
            return line;
        }
        if (relative < end)
            return line;
        if (relative == start && range.length == 0)
            return line;
        if (relative == end && isUpstreamAffinity)
            return line;
        previous = line;
    }
    return previous;
}

- (void)drawAtPoint:(CGPoint)point inContext:(CGContextRef)context {
    NSArray *lines = [self textLineFragments];
    for (NSTextLineFragment *line in lines) {
        [line drawAtPoint:point inContext:context];
    }
}

- (CGRect)frameForTextAttachmentAtLocation:(id<NSTextLocation>)location {
    NSAttributedString *attributed = [self _edenAttributedString];
    if (attributed.length == 0 || location == nil)
        return CGRectZero;
    NSInteger locationOffset = EdenLayoutFragmentLocationOffset(location);
    if (locationOffset == NSNotFound)
        return CGRectZero;
    NSInteger baseOffset = NSNotFound;
    if (_rangeInElement != nil)
        baseOffset = EdenLayoutFragmentLocationOffset([_rangeInElement location]);
    if (baseOffset == NSNotFound)
        baseOffset = EdenLayoutFragmentLocationOffset([[_textElement elementRange] location]);
    NSInteger relative = baseOffset != NSNotFound ? locationOffset - baseOffset : locationOffset;
    if (relative < 0 || relative >= (NSInteger)attributed.length)
        return CGRectZero;
    id attachment = [attributed attribute:NSAttachmentAttributeName
                                  atIndex:(NSUInteger)relative
                           effectiveRange:NULL];
    if (![attachment isKindOfClass:[NSTextAttachment class]])
        return CGRectZero;
    NSTextLineFragment *line = nil;
    for (NSTextLineFragment *candidate in [self textLineFragments]) {
        NSRange range = [candidate characterRange];
        NSInteger start = (NSInteger)range.location;
        NSInteger end = start + (NSInteger)range.length;
        if (relative >= start && relative <= end) {
            line = candidate;
            if (relative < end)
                break;
        }
    }
    if (line == nil)
        return CGRectZero;
    CGPoint origin = [line locationForCharacterAtIndex:relative];
    id<NSTextAttachmentCell> cell = [(NSTextAttachment *)attachment attachmentCell];
    NSSize size = NSMakeSize(16.0, 16.0);
    NSPoint baseline = NSZeroPoint;
    if (cell != nil && [(id)cell respondsToSelector:@selector(cellSize)])
        size = [cell cellSize];
    if (cell != nil && [(id)cell respondsToSelector:@selector(cellBaselineOffset)])
        baseline = [cell cellBaselineOffset];
    return CGRectMake(origin.x + baseline.x, origin.y + baseline.y,
                      size.width, size.height);
}

- (void)invalidateLayout {
    _state = NSTextLayoutFragmentStateNone;
    NSArray *empty = [[NSArray alloc] init];
    [_textLineFragments release];
    _textLineFragments = empty;
}
@end
