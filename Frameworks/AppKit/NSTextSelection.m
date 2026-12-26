/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTextSelection implementation. */
#import "NSTextSelection.h"

@implementation NSTextSelection

- (instancetype)initWithRanges:(NSArray<NSTextRange *> *)textRanges
                      affinity:(NSTextSelectionAffinity)affinity
                   granularity:(NSTextSelectionGranularity)granularity {
    self = [super init];
    if (self != nil) {
        _textRanges = textRanges != nil ? [textRanges copy] : [[NSArray alloc] init];
        _affinity = affinity;
        _granularity = granularity;
    }
    return self;
}

- (instancetype)initWithRange:(NSTextRange *)range
                     affinity:(NSTextSelectionAffinity)affinity
                  granularity:(NSTextSelectionGranularity)granularity {
    NSArray *ranges = range != nil ? [NSArray arrayWithObject:range] : [NSArray array];
    return [self initWithRanges:ranges affinity:affinity granularity:granularity];
}

- (instancetype)initWithLocation:(id<NSTextLocation>)location
                        affinity:(NSTextSelectionAffinity)affinity {
    NSTextRange *empty = [[[NSTextRange alloc] initWithLocation:location] autorelease];
    return [self initWithRange:empty
                      affinity:affinity
                   granularity:NSTextSelectionGranularityCharacter];
}

- (void)dealloc {
    [_textRanges release];
    [_selectionAnchorLocation release];
    [_secondarySelectionLocation release];
    [_typingAttributes release];
    [super dealloc];
}

- (NSArray<NSTextRange *> *)textRanges {
    return _textRanges;
}

- (NSTextSelectionGranularity)granularity {
    return _granularity;
}

- (NSTextSelectionAffinity)affinity {
    return _affinity;
}

- (BOOL)isTransient {
    return _transient;
}

- (void)setTransient:(BOOL)flag {
    _transient = flag ? YES : NO;
}

- (BOOL)isLogical {
    return _logical;
}

- (void)setLogical:(BOOL)flag {
    _logical = flag ? YES : NO;
}

- (double)anchorPositionOffset {
    return _anchorPositionOffset;
}

- (void)setAnchorPositionOffset:(double)offset {
    _anchorPositionOffset = offset;
}

- (id<NSTextLocation>)selectionAnchorLocation {
    return _selectionAnchorLocation;
}

- (void)setSelectionAnchorLocation:(id<NSTextLocation>)location {
    if (_selectionAnchorLocation != location) {
        [_selectionAnchorLocation release];
        _selectionAnchorLocation = [location retain];
    }
}

- (id<NSTextLocation>)secondarySelectionLocation {
    return _secondarySelectionLocation;
}

- (void)setSecondarySelectionLocation:(id<NSTextLocation>)location {
    if (_secondarySelectionLocation != location) {
        [_secondarySelectionLocation release];
        _secondarySelectionLocation = [location retain];
    }
}

- (NSDictionary *)typingAttributes {
    return _typingAttributes;
}

- (void)setTypingAttributes:(NSDictionary *)attributes {
    if (_typingAttributes != attributes) {
        [_typingAttributes release];
        _typingAttributes = [attributes copy];
    }
}

- (NSTextSelection *)textSelectionWithTextRanges:(NSArray<NSTextRange *> *)textRanges {
    NSTextSelection *copy = [[[NSTextSelection alloc] initWithRanges:textRanges
                                                             affinity:_affinity
                                                          granularity:_granularity] autorelease];
    copy.logical = _logical;
    copy.selectionAnchorLocation = _selectionAnchorLocation;
    copy.secondarySelectionLocation = _secondarySelectionLocation;
    copy.typingAttributes = _typingAttributes;
    return copy;
}

- (NSTextRange *)textRangeContainingLocation:(id<NSTextLocation>)location {
    for (NSTextRange *range in _textRanges) {
        if ([range containsLocation:location])
            return range;
    }
    return nil;
}

- (BOOL)containsLocation:(id<NSTextLocation>)location {
    return [self textRangeContainingLocation:location] != nil;
}

- (BOOL)isEqualToTextSelection:(NSTextSelection *)selection {
    if (selection == nil)
        return NO;
    if (_granularity != selection.granularity || _affinity != selection.affinity)
        return NO;
    NSArray *otherRanges = selection.textRanges;
    if ([_textRanges count] != [otherRanges count])
        return NO;
    NSUInteger count = [_textRanges count];
    for (NSUInteger i = 0; i < count; i++) {
        if (![_textRanges[i] isEqualToTextRange:otherRanges[i]])
            return NO;
    }
    if (_transient != selection.isTransient || _logical != selection.isLogical)
        return NO;
    if (_anchorPositionOffset != selection.anchorPositionOffset)
        return NO;
    id<NSTextLocation> otherAnchor = selection.selectionAnchorLocation;
    if (!(_selectionAnchorLocation == otherAnchor ||
          (_selectionAnchorLocation != nil && [otherAnchor isEqual:_selectionAnchorLocation])))
        return NO;
    id<NSTextLocation> otherSecondary = selection.secondarySelectionLocation;
    if (!(_secondarySelectionLocation == otherSecondary ||
          (_secondarySelectionLocation != nil && [otherSecondary isEqual:_secondarySelectionLocation])))
        return NO;
    NSDictionary *otherAttributes = selection.typingAttributes;
    if (!(_typingAttributes == otherAttributes ||
          (_typingAttributes != nil && [otherAttributes isEqual:_typingAttributes])))
        return NO;
    return YES;
}

- (BOOL)isEqual:(id)object {
    if (self == object)
        return YES;
    if (![object isKindOfClass:[NSTextSelection class]])
        return NO;
    return [self isEqualToTextSelection:object];
}

- (NSUInteger)hash {
    return [_textRanges count] ^ (NSUInteger)_granularity ^ ((NSUInteger)_affinity << 8);
}

@end
