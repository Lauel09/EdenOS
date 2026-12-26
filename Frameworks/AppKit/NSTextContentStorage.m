/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTextContentStorage implementation. */
#import "NSTextContentStorage.h"
#import "NSTextElement.h"


static NSRange EdenParagraphRangeForString(NSString *string, NSUInteger index) {
    NSUInteger length = string.length;
    if (length == 0)
        return NSMakeRange(0, 0);
    if (index >= length)
        index = length - 1;
    NSUInteger start = index;
    while (start > 0) {
        unichar c = [string characterAtIndex:start - 1];
        if (c == '\n' || c == '\r' || c == 0x2028 || c == 0x2029)
            break;
        start--;
    }
    NSUInteger end = start;
    while (end < length) {
        unichar c = [string characterAtIndex:end];
        end++;
        if (c == '\n' || c == 0x2028 || c == 0x2029)
            break;
        if (c == '\r') {
            if (end < length && [string characterAtIndex:end] == '\n')
                end++;
            break;
        }
    }
    return NSMakeRange(start, end - start);
}

@implementation NSTextContentStorageLocation {
    NSInteger _offset;
}

+ (instancetype)locationWithOffset:(NSInteger)offset {
    NSTextContentStorageLocation *location = [[[self alloc] init] autorelease];
    location->_offset = offset;
    return location;
}

- (NSInteger)offset {
    return _offset;
}

- (NSComparisonResult)compare:(id<NSTextLocation>)location {
    NSInteger other = [(NSTextContentStorageLocation *)location offset];
    if (_offset < other)
        return NSOrderedAscending;
    if (_offset > other)
        return NSOrderedDescending;
    return NSOrderedSame;
}

- (BOOL)isEqual:(id)object {
    return [object isKindOfClass:[NSTextContentStorageLocation class]] &&
           [(NSTextContentStorageLocation *)object offset] == _offset;
}

- (NSUInteger)hash {
    return (NSUInteger)_offset;
}

- (NSString *)description {
    return [NSString stringWithFormat:@"%ld", (long)_offset];
}

@end

@implementation NSTextContentStorage {
    NSAttributedString *_attributedString;
}

- (instancetype)init {
    self = [super init];
    if (self != nil)
        _attributedString = [[NSAttributedString alloc] initWithString:@""];
    return self;
}

- (void)dealloc {
    [_attributedString release];
    [super dealloc];
}

- (NSAttributedString *)attributedString {
    return _attributedString;
}

- (void)setAttributedString:(NSAttributedString *)attributedString {
    NSAttributedString *copy =
        attributedString ? [attributedString copy]
                         : [[NSAttributedString alloc] initWithString:@""];
    [_attributedString release];
    _attributedString = copy;
}

- (NSTextRange *)documentRange {
    NSInteger length = (NSInteger)_attributedString.length;
    NSTextContentStorageLocation *start =
        [NSTextContentStorageLocation locationWithOffset:0];
    NSTextContentStorageLocation *end =
        [NSTextContentStorageLocation locationWithOffset:length];
    return [[[NSTextRange alloc] initWithLocation:start endLocation:end] autorelease];
}

- (id<NSTextLocation>)locationFromLocation:(id<NSTextLocation>)location
                                withOffset:(NSInteger)offset {
    if (location == nil)
        return nil;
    NSInteger base = [(NSTextContentStorageLocation *)location offset];
    NSInteger result = base + offset;
    if (result < 0 || result > (NSInteger)_attributedString.length)
        return nil;
    return [NSTextContentStorageLocation locationWithOffset:result];
}

- (NSInteger)offsetFromLocation:(id<NSTextLocation>)from
                     toLocation:(id<NSTextLocation>)to {
    if (from == nil || to == nil)
        return 0;
    return [(NSTextContentStorageLocation *)to offset] -
           [(NSTextContentStorageLocation *)from offset];
}

- (NSArray *)textElementsForRange:(NSTextRange *)range {
    NSString *string = [_attributedString string];
    NSInteger length = (NSInteger)string.length;
    NSInteger low = 0;
    NSInteger high = length;
    if (range != nil) {
        low = [(NSTextContentStorageLocation *)range.location offset];
        high = [(NSTextContentStorageLocation *)range.endLocation offset];
    }
    if (low < 0)
        low = 0;
    if (high > length)
        high = length;
    if (high < low)
        return [NSArray array];

    NSMutableArray *elements = [[NSMutableArray alloc] init];
    NSInteger index = low;
    while (index < high) {
        NSRange paragraph =
            EdenParagraphRangeForString(string, (NSUInteger)index);
        NSInteger paragraphEnd = (NSInteger)NSMaxRange(paragraph);
        NSInteger clampedEnd = MIN(paragraphEnd, high);
        NSAttributedString *piece =
            [_attributedString attributedSubstringFromRange:
                NSMakeRange((NSUInteger)index, (NSUInteger)(clampedEnd - index))];
        NSTextParagraph *paragraphElement =
            [[NSTextParagraph alloc] initWithAttributedString:piece];
        NSTextRange *elementRange =
            [[NSTextRange alloc] initWithLocation:
                [NSTextContentStorageLocation locationWithOffset:index]
                                     endLocation:
                [NSTextContentStorageLocation locationWithOffset:clampedEnd]];
        [paragraphElement setElementRange:elementRange];
        [elementRange release];
        [elements addObject:paragraphElement];
        [paragraphElement release];
        index = paragraphEnd;
    }
    NSArray *result = [[elements copy] autorelease];
    [elements release];
    return result;
}

- (NSAttributedString *)attributedStringForTextElement:(NSTextElement *)textElement {
    if ([textElement isKindOfClass:[NSTextParagraph class]])
        return [(NSTextParagraph *)textElement attributedString];
    return nil;
}

- (NSTextElement *)textParagraphForLocation:(id<NSTextLocation>)location {
    if (location == nil)
        return nil;
    NSString *string = [_attributedString string];
    NSInteger length = (NSInteger)string.length;
    NSInteger offset = [(NSTextContentStorageLocation *)location offset];
    if (offset < 0 || offset > length)
        return nil;
    NSRange paragraphRange;
    if (length == 0) {
        paragraphRange = NSMakeRange(0, 0);
    } else {
        NSUInteger probe = (NSUInteger)MIN(offset, length - 1);
        paragraphRange = EdenParagraphRangeForString(string, probe);
    }
    NSAttributedString *piece =
        [_attributedString attributedSubstringFromRange:paragraphRange];
    NSTextParagraph *paragraph =
        [[NSTextParagraph alloc] initWithAttributedString:piece];
    NSTextRange *range =
        [[NSTextRange alloc] initWithLocation:
            [NSTextContentStorageLocation locationWithOffset:(NSInteger)paragraphRange.location]
                                 endLocation:
            [NSTextContentStorageLocation locationWithOffset:(NSInteger)NSMaxRange(paragraphRange)]];
    [paragraph setElementRange:range];
    [range release];
    return [paragraph autorelease];
}

@end
