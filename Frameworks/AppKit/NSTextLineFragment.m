/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTextLineFragment implementation. */
#import "NSTextLineFragment.h"
#import "NSTextLayoutFragment.h"
#import <AppKit/NSAttributedString.h>
#import <AppKit/NSStringDrawing.h>
#import <AppKit/NSGraphicsContext.h>
#import <AppKit/NSFont.h>
#import <AppKit/NSTextAttachment.h>
#import <AppKit/NSTextAttachmentCell.h>

static NSAttributedString *EdenLineAttributedSubstring(NSAttributedString *string, NSRange range) {
    if (string == nil)
        return nil;
    NSUInteger length = string.length;
    if (range.location <= length && range.length <= length - range.location)
        return [string attributedSubstringFromRange:range];
    return string;
}

static NSFont *EdenLineFontForSubstring(NSAttributedString *substring) {
    NSFont *font = nil;
    if (substring.length > 0)
        font = [substring attribute:NSFontAttributeName atIndex:0 effectiveRange:NULL];
    if (font == nil)
        font = [NSFont systemFontOfSize:12.0];
    return font;
}

@implementation NSTextLineFragment {
    NSAttributedString *_attributedString;
    NSRange _characterRange;
    CGRect _typographicBounds;
    CGPoint _glyphOrigin;
    double _padding;
    BOOL _extra;
    NSTextLayoutFragment *_textLayoutFragment;
}

- (instancetype)initWithAttributedString:(NSAttributedString *)attributedString
                                   range:(NSRange)range {
    NSUInteger length = attributedString != nil ? attributedString.length : 0;
    if (range.location > length || range.length > length - range.location) {
        [NSException raise:NSRangeException
                    format:@"The range is out side of the attributed string length."];
        return nil;
    }
    self = [super init];
    if (self != nil) {
        _attributedString = [attributedString retain];
        _characterRange = range;
    }
    return self;
}

- (instancetype)initWithString:(NSString *)string
                    attributes:(NSDictionary *)attributes
                         range:(NSRange)range {
    if (string == nil) {
        [NSException raise:NSInvalidArgumentException
                    format:@"NSConcreteAttributedString initWithString:: nil value"];
        return nil;
    }
    NSAttributedString *attributed = [[[NSAttributedString alloc]
        initWithString:string attributes:attributes] autorelease];
    return [self initWithAttributedString:attributed range:range];
}

- (void)dealloc {
    [_attributedString release];
    [super dealloc];
}

- (NSAttributedString *)attributedString {
    return _attributedString;
}

- (NSRange)characterRange {
    return _characterRange;
}

- (CGRect)_edenResolvedTypographicBounds {
    if (_typographicBounds.size.height > 0.0 &&
        (_typographicBounds.size.width > 0.0 || _characterRange.length == 0))
        return _typographicBounds;
    NSAttributedString *substring = EdenLineAttributedSubstring(_attributedString, _characterRange);
    NSSize size = NSZeroSize;
    if (substring.length > 0)
        size = [substring size];
    NSFont *font = EdenLineFontForSubstring(substring);
    CGFloat lineHeight = [font defaultLineHeightForFont];
    if (lineHeight <= 0.0)
        lineHeight = [font ascender] - [font descender] + [font leading];
    if (lineHeight <= 0.0)
        lineHeight = 14.0;
    if (size.height <= 0.0)
        size.height = lineHeight;
    if (size.height < lineHeight)
        size.height = lineHeight;
    _typographicBounds = CGRectMake(_glyphOrigin.x, _glyphOrigin.y, size.width, size.height);
    return _typographicBounds;
}

- (CGRect)typographicBounds {
    return [self _edenResolvedTypographicBounds];
}

- (CGPoint)glyphOrigin {
    return _glyphOrigin;
}

- (void)setGlyphOrigin:(CGPoint)glyphOrigin {
    _glyphOrigin = glyphOrigin;
    if (_typographicBounds.size.width > 0.0 || _typographicBounds.size.height > 0.0) {
        _typographicBounds.origin = glyphOrigin;
    }
}

- (void)setTypographicBounds:(CGRect)typographicBounds {
    _typographicBounds = typographicBounds;
}

- (CGPoint)locationForCharacterAtIndex:(NSInteger)index {
    NSInteger start = (NSInteger)_characterRange.location;
    NSInteger end = start + (NSInteger)_characterRange.length;
    NSInteger clamped = index;
    if (clamped < start)
        clamped = start;
    if (clamped > end)
        clamped = end;
    NSAttributedString *substring = EdenLineAttributedSubstring(_attributedString, _characterRange);
    NSUInteger local = (NSUInteger)(clamped - start);
    if (local > substring.length)
        local = substring.length;
    CGFloat x = 0.0;
    if (local > 0) {
        NSAttributedString *prefix = [substring attributedSubstringFromRange:NSMakeRange(0, local)];
        x = [prefix size].width;
    }
    CGRect bounds = [self _edenResolvedTypographicBounds];
    return CGPointMake(bounds.origin.x + x, bounds.origin.y);
}

- (NSInteger)characterIndexForPoint:(CGPoint)point {
    CGRect bounds = [self _edenResolvedTypographicBounds];
    NSInteger start = (NSInteger)_characterRange.location;
    NSInteger end = start + (NSInteger)_characterRange.length;
    NSAttributedString *substring = EdenLineAttributedSubstring(_attributedString, _characterRange);
    if (substring.length == 0)
        return start;
    CGFloat relativeX = point.x - bounds.origin.x;
    if (relativeX <= 0.0)
        return start;
    if (relativeX >= bounds.size.width)
        return end;
    NSString *string = [substring string];
    NSUInteger index = 0;
    while (index < string.length) {
        NSRange sequence = [string rangeOfComposedCharacterSequenceAtIndex:index];
        NSUInteger next = NSMaxRange(sequence);
        if (next <= index)
            next = index + 1;
        if (next > string.length)
            next = string.length;
        NSAttributedString *prefix = [substring attributedSubstringFromRange:NSMakeRange(0, next)];
        if (relativeX < [prefix size].width)
            return start + (NSInteger)index;
        index = next;
    }
    return end;
}

- (CGFloat)fractionOfDistanceThroughGlyphForPoint:(CGPoint)point {
    CGRect bounds = [self _edenResolvedTypographicBounds];
    NSInteger index = [self characterIndexForPoint:point];
    NSInteger start = (NSInteger)_characterRange.location;
    NSInteger end = start + (NSInteger)_characterRange.length;
    if (index < start || index >= end)
        return 0.0;
    NSAttributedString *substring = EdenLineAttributedSubstring(_attributedString, _characterRange);
    NSUInteger local = (NSUInteger)(index - start);
    if (local >= substring.length)
        return 0.0;
    NSString *string = [substring string];
    NSRange sequence = [string rangeOfComposedCharacterSequenceAtIndex:local];
    NSUInteger next = NSMaxRange(sequence);
    if (next <= local)
        next = local + 1;
    if (next > substring.length)
        next = substring.length;
    CGFloat before = 0.0;
    if (local > 0)
        before = [[substring attributedSubstringFromRange:NSMakeRange(0, local)] size].width;
    CGFloat after = [[substring attributedSubstringFromRange:NSMakeRange(0, next)] size].width;
    CGFloat glyphWidth = after - before;
    if (glyphWidth <= 0.0)
        return 0.0;
    CGFloat fraction = (point.x - bounds.origin.x - before) / glyphWidth;
    if (fraction < 0.0)
        return 0.0;
    if (fraction > 1.0)
        return 1.0;
    return fraction;
}

- (void)drawAtPoint:(CGPoint)point inContext:(CGContextRef)context {
    if (context == NULL || _attributedString == nil)
        return;
    NSAttributedString *substring = EdenLineAttributedSubstring(_attributedString, _characterRange);
    if (substring.length == 0)
        return;
    CGRect bounds = [self _edenResolvedTypographicBounds];
    CGPoint origin = CGPointMake(point.x + bounds.origin.x, point.y + bounds.origin.y);
    NSGraphicsContext *previous = [NSGraphicsContext currentContext];
    BOOL flipped = previous != nil ? [previous isFlipped] : NO;
    NSGraphicsContext *graphics =
        [NSGraphicsContext graphicsContextWithGraphicsPort:context flipped:flipped];
    [NSGraphicsContext setCurrentContext:graphics];
    [substring drawAtPoint:origin];
    [NSGraphicsContext setCurrentContext:previous];
}

- (double)padding {
    return _padding;
}

- (void)setPadding:(double)padding {
    _padding = padding;
}

- (BOOL)isExtra {
    return _extra;
}

- (void)setExtra:(BOOL)extra {
    _extra = extra;
}

- (NSTextLayoutFragment *)textLayoutFragment {
    return _textLayoutFragment;
}

- (void)setTextLayoutFragment:(NSTextLayoutFragment *)fragment {
    _textLayoutFragment = fragment;
}

@end
