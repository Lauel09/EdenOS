/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTextLineFragment implementation. */
#import "NSTextLineFragment.h"
#import "NSTextLayoutFragment.h"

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

- (CGRect)typographicBounds {
    return _typographicBounds;
}

- (CGPoint)glyphOrigin {
    return _glyphOrigin;
}

- (void)setGlyphOrigin:(CGPoint)glyphOrigin {
    _glyphOrigin = glyphOrigin;
}

- (void)setTypographicBounds:(CGRect)typographicBounds {
    _typographicBounds = typographicBounds;
}

- (CGPoint)locationForCharacterAtIndex:(NSInteger)index {
    (void)index;
    return _glyphOrigin;
}

- (NSInteger)characterIndexForPoint:(CGPoint)point {
    (void)point;
    return (NSInteger)_characterRange.location;
}

- (CGFloat)fractionOfDistanceThroughGlyphForPoint:(CGPoint)point {
    (void)point;
    return 0.0;
}

- (void)drawAtPoint:(CGPoint)point inContext:(CGContextRef)context {
    (void)point;
    (void)context;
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
