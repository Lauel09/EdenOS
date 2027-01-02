/* SPDX-License-Identifier: MPL-2.0 */
/*
 * NSTextKit2.m -- TextKit 2 core implementation
 * and UIFoundation attributed-string/document constants.
 */

#import "UIFoundation.h"
#import <CoreText/CoreText.h>
#import <dlfcn.h>
#import <Foundation/NSCharacterSet.h>
#import <Foundation/NSIndexSet.h>
#import <Foundation/NSMutableIndexSet.h>
#import <Foundation/NSKeyValueObserving.h>
#import <objc/message.h>
#import <objc/runtime.h>
#include <dlfcn.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ---- Attributed-string / Document Constants (verified on macOS) ---- */

NSString *const NSCharacterEncodingDocumentAttribute = @"CharacterEncoding";
NSString *const NSDocumentTypeDocumentOption         = @"DocumentType";
NSString *const NSTextMovementUserInfoKey            = @"NSTextMovement";
NSString *const NSVerticalGlyphFormAttributeName     = @"CTVerticalForms";

static const CGFloat kUIFDefaultGlyphAdvance = 8.0;

NSString *const NSTextLocationTypeCountable = @"NSTextLocationTypeCountable";

NSString *const NSTextContentStorageUnsupportedAttributeAddedNotification = @"NSTextContentStorageUnsupportedAttributeAddedNotification";

static NSHashTable *gUIFCountableTextLocationTable = nil;
static NSHashTable *gUIFCountableTextRangeTable = nil;
static BOOL gUIFCountableTextRangeBaseTestingMode = NO;

static inline BOOL _uif_ranges_equal(NSRange a, NSRange b) {
    return a.location == b.location && a.length == b.length;
}

static inline NSRange _uif_intersection_range(NSRange a, NSRange b) {
    NSUInteger aEnd = a.location + a.length;
    NSUInteger bEnd = b.location + b.length;
    NSUInteger start = a.location > b.location ? a.location : b.location;
    NSUInteger end = aEnd < bEnd ? aEnd : bEnd;
    if (end < start) return NSMakeRange(start, 0);
    return NSMakeRange(start, end - start);
}

static inline NSRange _uif_union_range(NSRange a, NSRange b) {
    NSUInteger aEnd = a.location + a.length;
    NSUInteger bEnd = b.location + b.length;
    NSUInteger start = a.location < b.location ? a.location : b.location;
    NSUInteger end = aEnd > bEnd ? aEnd : bEnd;
    return NSMakeRange(start, end > start ? end - start : 0);
}

static inline BOOL _uif_location_is_countable(id location) {
    if (!location) return NO;
    if (![location respondsToSelector:sel_registerName("type")]) return NO;
    id type = ((id (*)(id, SEL))objc_msgSend)(location, sel_registerName("type"));
    if (![type isKindOfClass:[NSString class]]) return NO;
    return [(NSString *)type isEqualToString:NSTextLocationTypeCountable];
}

static inline BOOL _uif_range_is_countable(id range) {
    if (!range) return NO;
    if (![range respondsToSelector:sel_registerName("type")]) return NO;
    id type = ((id (*)(id, SEL))objc_msgSend)(range, sel_registerName("type"));
    if (![type isKindOfClass:[NSString class]]) return NO;
    return [(NSString *)type isEqualToString:NSTextLocationTypeCountable];
}

@interface _UIFTextOffsetLocation : NSObject <NSTextLocation, NSCopying>
@property (nonatomic, readonly) NSUInteger offset;
- (instancetype)initWithOffset:(NSUInteger)offset;
@end

@implementation _UIFTextOffsetLocation {
    NSUInteger _offset;
}

@synthesize offset = _offset;

- (instancetype)initWithOffset:(NSUInteger)offset {
    self = [super init];
    if (!self) return nil;
    _offset = offset;
    return self;
}

- (NSComparisonResult)compare:(id<NSTextLocation>)location {
    if (!location) return NSOrderedDescending;
    if ([location isKindOfClass:[_UIFTextOffsetLocation class]]) {
        NSUInteger other = ((_UIFTextOffsetLocation *)location)->_offset;
        if (_offset < other) return NSOrderedAscending;
        if (_offset > other) return NSOrderedDescending;
        return NSOrderedSame;
    }
    if ([location respondsToSelector:sel_registerName("characterIndex")]) {
        NSUInteger other = (NSUInteger)((NSUInteger (*)(id, SEL))objc_msgSend)(location, sel_registerName("characterIndex"));
        if (_offset < other) return NSOrderedAscending;
        if (_offset > other) return NSOrderedDescending;
        return NSOrderedSame;
    }
    return NSOrderedSame;
}

- (BOOL)isEqual:(id)object {
    if (self == object) return YES;
    if (![object isKindOfClass:[_UIFTextOffsetLocation class]]) return NO;
    return _offset == ((_UIFTextOffsetLocation *)object)->_offset;
}

- (NSUInteger)hash {
    return _offset * 2654435761UL;
}

- (id)copyWithZone:(nullable NSZone *)zone {
    (void)zone;
    return self;
}

- (NSString *)description {
    return [NSString stringWithFormat:@"<_UIFTextOffsetLocation:%lu>", (unsigned long)_offset];
}

@end

static NSUInteger uif_location_offset(id<NSTextLocation> _Nullable loc) {
    if ([loc isKindOfClass:[NSCountableTextLocation class]])
        return [(NSCountableTextLocation *)loc characterIndex];
    if ([loc isKindOfClass:[_UIFTextOffsetLocation class]])
        return ((_UIFTextOffsetLocation *)loc).offset;
    if ([loc respondsToSelector:sel_registerName("characterIndex")])
        return (NSUInteger)((NSUInteger (*)(id, SEL))objc_msgSend)(loc, sel_registerName("characterIndex"));
    return 0;
}

/* ========================================================================= */
/* NSCountableTextLocation / NSCountableTextRange                            */
/* ========================================================================= */

@implementation NSCountableTextLocation {
    NSUInteger _characterIndex;
}

+ (void)initialize {
    if (self == [NSCountableTextLocation class]) {
        gUIFCountableTextLocationTable = [NSHashTable weakObjectsHashTable];
    }
}

+ (instancetype)endOfDocumentLocation {
    static NSCountableTextLocation *endLocation = nil;
    @synchronized ([NSCountableTextLocation class]) {
        if (!endLocation) {
            endLocation = [[self alloc] initWithIndex:NSNotFound];
        }
    }
    return endLocation;
}

- (instancetype)initWithIndex:(NSUInteger)characterIndex {
    self = [super init];
    if (!self) return nil;
    _characterIndex = characterIndex;
    NSHashTable *table = gUIFCountableTextLocationTable;
    if (!table) {
        [NSCountableTextLocation initialize];
        table = gUIFCountableTextLocationTable;
    }
    @synchronized (table) {
        id existing = [table member:self];
        if (existing) return existing;
        [table addObject:self];
    }
    return self;
}

- (NSUInteger)characterIndex { return _characterIndex; }
- (void)setCharacterIndex:(NSUInteger)characterIndex { _characterIndex = characterIndex; }

- (BOOL)isEndOfDocument {
    return _characterIndex > (NSNotFound - 1);
}

- (NSString *)type {
    return NSTextLocationTypeCountable;
}

- (NSUInteger)hash {
    return _characterIndex;
}

- (NSComparisonResult)compare:(id<NSTextLocation>)location {
    if (self == location) return NSOrderedSame;
    NSUInteger otherIndex;
    if ([location isKindOfClass:[NSCountableTextLocation class]]) {
        otherIndex = ((NSCountableTextLocation *)location)->_characterIndex;
    } else if ([location respondsToSelector:sel_registerName("characterIndex")]) {
        otherIndex = (NSUInteger)((NSUInteger (*)(id, SEL))objc_msgSend)(location, sel_registerName("characterIndex"));
    } else {
        NSString *methodName = [NSString stringWithFormat:@"-[%@ %@]",
            NSStringFromClass([self class]), NSStringFromSelector(_cmd)];
        [NSException raise:NSInvalidArgumentException
                    format:@"%@ receiving unmatching type %@", methodName, location];
        return NSOrderedSame;
    }
    if (_characterIndex < otherIndex) return NSOrderedAscending;
    if (_characterIndex > otherIndex) return NSOrderedDescending;
    return NSOrderedSame;
}

- (BOOL)isEqualToTextLocation:(id)location {
    if (self == location) return YES;
    if ([location isKindOfClass:[NSCountableTextLocation class]])
        return _characterIndex == ((NSCountableTextLocation *)location)->_characterIndex;
    return [self compare:location] == NSOrderedSame;
}

- (BOOL)isEqual:(id)object {
    if (self == object) return YES;
    if ([object isKindOfClass:[NSCountableTextLocation class]])
        return _characterIndex == ((NSCountableTextLocation *)object)->_characterIndex;
    if (![object conformsToProtocol:@protocol(NSTextLocation)]) return NO;
    return [self compare:(id<NSTextLocation>)object] == NSOrderedSame;
}

- (NSString *)description {
    return [NSString stringWithFormat:@"%lu", (unsigned long)_characterIndex];
}

- (NSString *)debugDescription {
    if ([self isEndOfDocument])
        return [NSString stringWithFormat:@"%@: <EOD>", NSStringFromClass([self class])];
    return [NSString stringWithFormat:@"%@: %lu", NSStringFromClass([self class]), (unsigned long)_characterIndex];
}

@end

@implementation NSTextRange {
    id<NSTextLocation> _location;
    id<NSTextLocation> _endLocation;
}

@synthesize location    = _location;
@synthesize endLocation = _endLocation;

- (nullable instancetype)initWithLocation:(id<NSTextLocation>)location
                              endLocation:(nullable id<NSTextLocation>)endLocation {
    if (!location) return nil;
    if (endLocation && [location compare:endLocation] == NSOrderedDescending)
        return nil;
    if (![self isKindOfClass:[NSCountableTextRange class]] &&
        [location isKindOfClass:[NSCountableTextLocation class]]) {
        NSUInteger startIndex = [(NSCountableTextLocation *)location characterIndex];
        NSUInteger endIndex;
        BOOL countable = YES;
        if (!endLocation) {
            endIndex = startIndex;
        } else if ([endLocation isKindOfClass:[NSCountableTextLocation class]]) {
            endIndex = [(NSCountableTextLocation *)endLocation characterIndex];
        } else {
            countable = NO;
            endIndex = startIndex;
        }
        if (countable && startIndex != NSNotFound && endIndex != NSNotFound) {
            return [[NSCountableTextRange alloc] initWithRange:NSMakeRange(startIndex, endIndex - startIndex)];
        }
    }
    self = [super init];
    if (!self) return nil;
    _location = location;
    _endLocation = endLocation ?: location;
    return self;
}

- (instancetype)initWithLocation:(id<NSTextLocation>)location {
    return [self initWithLocation:location endLocation:nil];
}

- (BOOL)isEmpty {
    return [_location isEqual:_endLocation];
}

- (BOOL)isNotEmpty {
    return ![_location isEqual:_endLocation];
}

- (BOOL)isEqualToTextRange:(NSTextRange *)textRange {
    if (self == textRange) return YES;
    if (!textRange) return NO;
    return [_location isEqual:textRange.location] &&
           [_endLocation isEqual:textRange.endLocation];
}

- (BOOL)isEqual:(id)object {
    if (self == object) return YES;
    if (![object isKindOfClass:[NSTextRange class]]) return NO;
    return [self isEqualToTextRange:(NSTextRange *)object];
}

- (BOOL)containsLocation:(id<NSTextLocation>)location {
    if ([self isEmpty]) return NO;
    if (!location) return NO;
    if ([_location compare:location] == NSOrderedDescending) return NO;
    return [location compare:_endLocation] == NSOrderedAscending;
}

- (BOOL)containsRange:(NSTextRange *)textRange {
    if (!textRange) return NO;
    if (![self containsLocation:textRange.location]) return NO;
    return [textRange.endLocation compare:_endLocation] != NSOrderedDescending;
}

- (BOOL)intersectsWithTextRange:(NSTextRange *)textRange {
    if (!textRange) return NO;
    if ([self isEmpty]) return NO;
    if ([textRange isEmpty]) return NO;
    return [textRange.location compare:_endLocation] == NSOrderedAscending &&
           [_location compare:textRange.endLocation] == NSOrderedAscending;
}

- (nullable instancetype)textRangeByIntersectingWithTextRange:(NSTextRange *)textRange {
    if (!textRange) return nil;
    if ([self isEmpty]) {
        if ([textRange containsLocation:_location]) return self;
    }
    if ([textRange isEmpty]) {
        if ([self containsLocation:textRange.location]) return textRange;
    }
    if ([self isEmpty] || [textRange isEmpty]) return nil;
    id<NSTextLocation> start = ([_location compare:textRange.location] != NSOrderedAscending)
                                   ? _location : textRange.location;
    id<NSTextLocation> end = ([textRange.endLocation compare:_endLocation] == NSOrderedAscending)
                                 ? textRange.endLocation : _endLocation;
    if ([start compare:end] != NSOrderedAscending) return nil;
    if (_location == start && _endLocation == end) return self;
    if (textRange.location == start && textRange.endLocation == end) return textRange;
    return [[[self class] alloc] initWithLocation:start endLocation:end];
}

- (instancetype)textRangeByFormingUnionWithTextRange:(NSTextRange *)textRange {
    if (!textRange) return self;
    if ([self isEmpty]) return textRange;
    if ([textRange isEmpty]) return self;
    id<NSTextLocation> start = ([textRange.location compare:_location] == NSOrderedAscending)
                                   ? textRange.location : _location;
    id<NSTextLocation> end = ([_endLocation compare:textRange.endLocation] != NSOrderedAscending)
                                 ? _endLocation : textRange.endLocation;
    if (_location == start && _endLocation == end) return self;
    if (textRange.location == start && textRange.endLocation == end) return textRange;
    return [[[self class] alloc] initWithLocation:start endLocation:end];
}

- (id<NSTextLocation>)terminator {
    return _endLocation;
}

- (NSString *)description {
    return [NSString stringWithFormat:@"%@...%@", [_location description], [_endLocation description]];
}

- (NSString *)debugDescription {
    return [NSString stringWithFormat:@"<%@: %p %@...%@>",
            NSStringFromClass([self class]), self, [_location description], [_endLocation description]];
}

- (nullable NSTextRange *)textRangeWithAdjustment:(NSUInteger)adjustments
                                   rangeProvider:(nullable NSTextRange * _Nullable (^)(id<NSTextLocation> location, BOOL forward))rangeProvider {
    if (adjustments == 0) return self;
    if ((adjustments & 3) == 3) {
        [NSException raise:NSInvalidArgumentException
                    format:@"Only one of (NSTextRangeAdjustmentHeadForward|NSTextRangeAdjustmentHeadBackward) should be specified."];
    }
    if ((adjustments & 0xc) == 0xc) {
        [NSException raise:NSInvalidArgumentException
                    format:@"Only one of (NSTextRangeAdjustmentTailForward|NSTextRangeAdjustmentTailBackward) should be specified."];
    }
    if (!rangeProvider) return self;
    id<NSTextLocation> head = _location;
    id<NSTextLocation> tail = _endLocation;
    if (adjustments & 3) {
        NSTextRange *adjustedRange = rangeProvider(_location, (adjustments & 2) == 0);
        if (adjustedRange) {
            id<NSTextLocation> candidate = nil;
            if (adjustments & 2) {
                id<NSTextLocation> rloc = adjustedRange.location;
                if ([rloc compare:_location] != NSOrderedAscending)
                    candidate = _location;
                else
                    candidate = rloc;
            } else {
                candidate = adjustedRange.endLocation;
                if ([_location compare:candidate] == NSOrderedAscending)
                    candidate = adjustedRange.location;
            }
            if (candidate) head = candidate;
        }
    }
    if (adjustments & 0xc) {
        NSTextRange *adjustedRange = rangeProvider(_endLocation, ((adjustments >> 2) & 1) == 0);
        if (adjustedRange) {
            id<NSTextLocation> candidate = nil;
            if ((adjustments >> 2) & 1) {
                id<NSTextLocation> rloc = adjustedRange.location;
                if ([rloc compare:_endLocation] != NSOrderedAscending)
                    candidate = _endLocation;
                else
                    candidate = rloc;
            } else {
                candidate = adjustedRange.endLocation;
                if ([_endLocation compare:candidate] == NSOrderedAscending)
                    candidate = adjustedRange.location;
            }
            if (candidate) tail = candidate;
        }
    }
    if ([head compare:tail] == NSOrderedDescending) return nil;
    if (head == _location && tail == _endLocation) return self;
    return [[[self class] alloc] initWithLocation:head endLocation:tail];
}

+ (nullable NSArray *)combineTextRanges:(NSArray *)textRanges
                       withTextRanges:(NSArray *)otherTextRanges
                         usingOperator:(NSUInteger)operatorType {
    NSUInteger countA = [textRanges count];
    if (countA == 0 || (countA == 1 && [[textRanges firstObject] isEmpty])) {
        if (operatorType & 2) return otherTextRanges;
        return nil;
    }
    NSUInteger countB = [otherTextRanges count];
    if (countB == 0 || (countB == 1 && [[otherTextRanges firstObject] isEmpty])) {
        if (operatorType & 1) return textRanges;
        return nil;
    }
    NSMutableArray *events = [[NSMutableArray alloc] init];
    for (NSUInteger i = 0; i < countA; i++) {
        NSTextRange *r = [textRanges objectAtIndex:i];
        [events addObject:@[r.location, @(YES), @1, @(YES)]];
        [events addObject:@[r.endLocation, @(NO), @1, @(NO)]];
    }
    for (NSUInteger i = 0; i < countB; i++) {
        NSTextRange *r = [otherTextRanges objectAtIndex:i];
        [events addObject:@[r.location, @(YES), @2, @(YES)]];
        [events addObject:@[r.endLocation, @(NO), @2, @(NO)]];
    }
    [events sortUsingComparator:^NSComparisonResult(id a, id b) {
        id<NSTextLocation> la = [a objectAtIndex:0];
        id<NSTextLocation> lb = [b objectAtIndex:0];
        NSComparisonResult res = [la compare:lb];
        if (res != NSOrderedSame) return res;
        BOOL sa = [[a objectAtIndex:1] boolValue];
        BOOL sb = [[b objectAtIndex:1] boolValue];
        if (sa == sb) return NSOrderedSame;
        return sa ? NSOrderedAscending : NSOrderedDescending;
    }];
    NSMutableArray *result = [[NSMutableArray alloc] init];
    NSInteger activeA = 0, activeB = 0;
    id<NSTextLocation> currentStart = nil;
    BOOL haveInterval = NO;
    NSUInteger i = 0;
    while (i < [events count]) {
        id<NSTextLocation> point = [[events objectAtIndex:i] objectAtIndex:0];
        NSUInteger j = i;
        while (j < [events count]) {
            id eventLoc = [[events objectAtIndex:j] objectAtIndex:0];
            if ([eventLoc compare:point] != NSOrderedSame) break;
            BOOL isStart = [[[events objectAtIndex:j] objectAtIndex:1] boolValue];
            NSInteger src = [[[events objectAtIndex:j] objectAtIndex:2] integerValue];
            if (src == 1) activeA += isStart ? 1 : -1;
            else activeB += isStart ? 1 : -1;
            j++;
        }
        BOOL inA = activeA > 0;
        BOOL inB = activeB > 0;
        BOOL included = NO;
        if (operatorType & 1) included |= (inA && !inB);
        if (operatorType & 2) included |= (inB && !inA);
        if (operatorType & 4) included |= (inA && inB);
        if (j < [events count]) {
            if (included) {
                if (!haveInterval) {
                    currentStart = point;
                    haveInterval = YES;
                }
            } else if (haveInterval) {
                NSTextRange *made = [[NSTextRange alloc] initWithLocation:currentStart endLocation:point];
                if (made) [result addObject:made];
                haveInterval = NO;
                currentStart = nil;
            }
        } else if (haveInterval) {
            NSTextRange *made = [[NSTextRange alloc] initWithLocation:currentStart endLocation:point];
            if (made) [result addObject:made];
            haveInterval = NO;
            currentStart = nil;
        }
        i = j;
    }
    if ([result count] == 0) return nil;
    return [result copy];
}

@end

@implementation NSCountableTextRange {
    NSRange _range;
}

+ (void)initialize {
    if (self == [NSCountableTextRange class]) {
        gUIFCountableTextRangeTable = [NSHashTable weakObjectsHashTable];
    }
}

+ (instancetype)documentRange {
    static NSCountableTextRange *range = nil;
    @synchronized ([NSCountableTextRange class]) {
        if (!range) range = [[self alloc] initWithRange:NSMakeRange(0, NSNotFound)];
    }
    return range;
}

+ (BOOL)isBaseClassTestingMode { return gUIFCountableTextRangeBaseTestingMode; }
+ (void)setBaseClassTestingMode:(BOOL)mode { gUIFCountableTextRangeBaseTestingMode = mode; }

- (instancetype)initWithRange:(NSRange)range {
    if (range.location > (NSNotFound - 1)) {
        NSString *methodName = [NSString stringWithFormat:@"-[%@ %@]",
            NSStringFromClass([self class]), NSStringFromSelector(_cmd)];
        [NSException raise:NSInvalidArgumentException
                    format:@"%@ initialized with invalid range %@", methodName, NSStringFromRange(range)];
    }
    id<NSTextLocation> start = [[NSCountableTextLocation alloc] initWithIndex:range.location];
    id<NSTextLocation> end = nil;
    if (range.length == 0) {
        end = nil;
    } else if (range.length < NSNotFound) {
        end = [[NSCountableTextLocation alloc] initWithIndex:range.location + range.length];
    } else {
        end = [NSCountableTextLocation endOfDocumentLocation];
    }
    self = [super initWithLocation:start endLocation:end];
    if (!self) return nil;
    _range = range;
    NSHashTable *table = gUIFCountableTextRangeTable;
    if (!table) {
        [NSCountableTextRange initialize];
        table = gUIFCountableTextRangeTable;
    }
    @synchronized (table) {
        id existing = [table member:self];
        if (existing) return existing;
        [table addObject:self];
    }
    return self;
}

- (instancetype)initWithLocation:(id<NSTextLocation>)location
                     endLocation:(nullable id<NSTextLocation>)endLocation {
    if (!_uif_location_is_countable(location) ||
        (endLocation && !_uif_location_is_countable(endLocation))) {
        NSString *methodName = [NSString stringWithFormat:@"-[%@ %@]",
            NSStringFromClass([self class]), NSStringFromSelector(_cmd)];
        [NSException raise:NSInvalidArgumentException
                    format:@"%@ initialized with invalid location", methodName];
        return nil;
    }
    NSUInteger startIndex = uif_location_offset(location);
    NSUInteger endIndex = endLocation ? uif_location_offset(endLocation) : startIndex;
    if (endIndex < startIndex) endIndex = startIndex;
    NSUInteger length = (endIndex >= NSNotFound) ? NSNotFound : endIndex - startIndex;
    return [self initWithRange:NSMakeRange(startIndex, length)];
}

- (NSRange)range { return _range; }

- (NSUInteger)hash {
    return (_range.location & 0xffffffffUL) | ((_range.length & 0xffffffffUL) << 32);
}

- (BOOL)isEmpty { return _range.length == 0; }
- (BOOL)isNotEmpty { return _range.length != 0; }
- (BOOL)isEndingAtEOD { return _range.length > (NSNotFound - 1); }

- (NSString *)type { return NSTextLocationTypeCountable; }

- (NSString *)debugDescription {
    if (_range.length > (NSNotFound - 1))
        return [NSString stringWithFormat:@"%@: {%lu, <EOD>}",
                NSStringFromClass([self class]), (unsigned long)_range.location];
    return [NSString stringWithFormat:@"%@: %@",
            NSStringFromClass([self class]), NSStringFromRange(_range)];
}

- (BOOL)isEqualToTextRange:(NSTextRange *)textRange {
    if (!gUIFCountableTextRangeBaseTestingMode && _uif_range_is_countable(textRange)) {
        NSRange other = ((NSCountableTextRange *)textRange).range;
        return _uif_ranges_equal(_range, other);
    }
    return [super isEqualToTextRange:textRange];
}

- (BOOL)containsLocation:(id<NSTextLocation>)location {
    if (!gUIFCountableTextRangeBaseTestingMode && _uif_location_is_countable(location)) {
        NSUInteger index = uif_location_offset(location);
        if ([self isEndingAtEOD]) {
            return _range.location <= index;
        }
        return index >= _range.location && (index - _range.location) < _range.length;
    }
    return [super containsLocation:location];
}

- (BOOL)intersectsWithTextRange:(NSTextRange *)textRange {
    if (!gUIFCountableTextRangeBaseTestingMode && _uif_range_is_countable(textRange)) {
        NSRange other = ((NSCountableTextRange *)textRange).range;
        if (![self isEndingAtEOD]) {
            return _uif_intersection_range(_range, other).length != 0;
        }
        if ([((NSCountableTextRange *)textRange) isEndingAtEOD]) return YES;
        return _range.location < (other.location + other.length);
    }
    return [super intersectsWithTextRange:textRange];
}

- (nullable NSTextRange *)textRangeByIntersectingWithTextRange:(NSTextRange *)textRange {
    if (gUIFCountableTextRangeBaseTestingMode || !_uif_range_is_countable(textRange))
        return [super textRangeByIntersectingWithTextRange:textRange];
    NSRange other = ((NSCountableTextRange *)textRange).range;
    NSRange inter;
    if (![self isEndingAtEOD]) {
        inter = _uif_intersection_range(_range, other);
    } else {
        if ([((NSCountableTextRange *)textRange) isEndingAtEOD]) {
            if (_range.location <= other.location) return (NSCountableTextRange *)textRange;
            return self;
        }
        if (other.location < _range.location) {
            inter.location = _range.location;
            inter.length = (other.location + other.length) - _range.location;
        } else {
            return (NSCountableTextRange *)textRange;
        }
    }
    if (inter.length == 0) return nil;
    if (_uif_ranges_equal(inter, _range)) return self;
    if (_uif_ranges_equal(inter, other)) return (NSCountableTextRange *)textRange;
    return [[[self class] alloc] initWithRange:inter];
}

- (NSTextRange *)textRangeByFormingUnionWithTextRange:(NSTextRange *)textRange {
    if (gUIFCountableTextRangeBaseTestingMode || !_uif_range_is_countable(textRange))
        return [super textRangeByFormingUnionWithTextRange:textRange];
    NSRange other = ((NSCountableTextRange *)textRange).range;
    NSRange unionRange;
    if (![self isEndingAtEOD]) {
        unionRange = _uif_union_range(_range, other);
    } else {
        if ([((NSCountableTextRange *)textRange) isEndingAtEOD]) {
            if (_range.location <= other.location) return (NSCountableTextRange *)textRange;
            return self;
        }
        if (_range.location <= other.location) return self;
        unionRange = NSMakeRange(other.location, NSNotFound);
    }
    if (_uif_ranges_equal(unionRange, _range)) return self;
    if (_uif_ranges_equal(unionRange, other)) return (NSCountableTextRange *)textRange;
    return [[[self class] alloc] initWithRange:unionRange];
}

@end

static void _uif_enumerate_substrings(NSString *string, NSRange range, NSUInteger options,
                                void (^block)(NSString * _Nullable, NSRange, NSRange, BOOL *)) {
    if (!string || !block) return;
    ((void (*)(id, SEL, NSRange, NSUInteger, void (^)(NSString *, NSRange, NSRange, BOOL *)))objc_msgSend)(
        string, sel_registerName("enumerateSubstringsInRange:options:usingBlock:"), range, options, block);
}

/* ========================================================================= */
/* NSTextElement & NSTextParagraph                                           */
/* ========================================================================= */

@implementation NSTextElement {
    __weak NSTextContentManager *_textContentManager;
    NSTextRange *_elementRange;
    __weak NSTextElement *_parentElement;
    unsigned char _coalescingType;
}

@synthesize textContentManager = _textContentManager;
@synthesize elementRange       = _elementRange;
@synthesize parentElement      = _parentElement;
@synthesize coalescingType     = _coalescingType;

- (instancetype)init {
    return [self initWithTextContentManager:nil];
}

- (instancetype)initWithTextContentManager:(nullable NSTextContentManager *)textContentManager {
    self = [super init];
    if (!self) return nil;
    [self setTextContentManager:textContentManager];
    [self setCoalescingType:0];
    return self;
}

- (void)setTextContentManager:(nullable NSTextContentManager *)textContentManager {
    if (_textContentManager == textContentManager) return;
    _textContentManager = textContentManager;
    for (NSTextElement *child in [self childElements]) {
        child.textContentManager = textContentManager;
    }
}

- (NSArray *)childElements {
    return @[];
}

- (BOOL)isRepresentedElement {
    return YES;
}

- (nullable NSTextElement *)_firstRepresentableChildElement {
    for (NSTextElement *child in [self childElements]) {
        if ([child isRepresentedElement]) return child;
        NSTextElement *found = [child _firstRepresentableChildElement];
        if (found) return found;
    }
    return nil;
}

+ (NSUInteger)_searchElements:(NSArray *)elements forLocation:(id<NSTextLocation>)location {
    if (!elements) return NSNotFound;
    if (!location) return NSNotFound;
    NSUInteger count = [elements count];
    if (count == 0) return NSNotFound;
    NSInteger low = 0;
    NSInteger high = (NSInteger)count - 1;
    while (low <= high) {
        NSInteger mid = low + (high - low) / 2;
        NSTextElement *element = [elements objectAtIndex:(NSUInteger)mid];
        NSTextRange *er = element.elementRange;
        if (!er) {
            high = mid - 1;
            continue;
        }
        NSComparisonResult startCmp = [location compare:er.location];
        if (startCmp == NSOrderedAscending) {
            high = mid - 1;
        } else {
            NSComparisonResult endCmp = [location compare:er.endLocation];
            if (endCmp == NSOrderedAscending) return (NSUInteger)mid;
            low = mid + 1;
        }
    }
    return NSNotFound;
}

- (nullable NSTextElement *)childTextElementForLocation:(id<NSTextLocation>)location
                                            elementIndex:(nullable NSInteger *)elementIndex {
    if (!location) return nil;
    NSTextElement *current = self;
    NSArray *children = [current childElements];
    NSTextElement *found = nil;
    while ([children count] > 0) {
        NSUInteger idx = [[self class] _searchElements:children forLocation:location];
        if (idx == NSNotFound) {
            found = nil;
            break;
        }
        if (elementIndex) *elementIndex = (NSInteger)idx;
        found = [children objectAtIndex:idx];
        current = found;
        children = [current childElements];
    }
    return found;
}

- (BOOL)isBeginningOfDocument {
    NSTextContentManager *manager = self.textContentManager;
    NSTextRange *docRange = manager.documentRange;
    if (!docRange) return NO;
    if (![docRange.location isEqual:self.elementRange.location]) return NO;
    NSTextElement *parent = self.parentElement;
    if (!parent) return YES;
    while (parent) {
        if ([parent isRepresentedElement]) return NO;
        parent = parent.parentElement;
    }
    return YES;
}

- (BOOL)isEndOfDocument {
    NSTextContentManager *manager = self.textContentManager;
    NSTextRange *docRange = manager.documentRange;
    id docEnd = docRange.endLocation;
    if (![docEnd isEqual:self.elementRange.endLocation]) return NO;
    return [self _firstRepresentableChildElement] == nil;
}

- (NSSize)estimatedIntrinsicContentSizeForTextLayoutManager:(nullable NSTextLayoutManager *)layoutManager {
    NSSize defaultSize = NSMakeSize(10000.0, 10000.0);
    if (!layoutManager) return defaultSize;
    id<NSTextLocation> loc = self.elementRange.location;
    if (![layoutManager respondsToSelector:sel_registerName("textContainerForLocation:")]) return defaultSize;
    id container = ((id (*)(id, SEL, id))objc_msgSend)(layoutManager, sel_registerName("textContainerForLocation:"), loc);
    if (!container) return defaultSize;
    NSSize sz = defaultSize;
    if ([container respondsToSelector:@selector(size)]) {
        sz = ((NSSize (*)(id, SEL))objc_msgSend)(container, @selector(size));
    } else if ([container respondsToSelector:@selector(containerSize)]) {
        sz = ((NSSize (*)(id, SEL))objc_msgSend)(container, @selector(containerSize));
    }
    if (sz.width > 0.0 && sz.width < 1.0e30) return sz;
    return defaultSize;
}

@end

@interface NSTextParagraph ()
@property (nonatomic, strong, readwrite, nullable) NSTextRange *paragraphContentRange;
@property (nonatomic, strong, readwrite, nullable) NSTextRange *paragraphSeparatorRange;
@end

@implementation NSTextParagraph {
    NSAttributedString *_attributedString;
    NSRange _range;
    NSTextRange *_paragraphContentRange;
    NSTextRange *_paragraphSeparatorRange;
    NSDictionary *_attributes;
    NSInteger _resolvedBaseDirection;
    NSInteger _fallbackBaseDirection;
    BOOL _isBeginningOfParagraph;
    BOOL _isEndOfParagraph;
    unsigned char _containsTextAttachments;
    NSMutableDictionary *_textElementLocationTable;
}

@synthesize paragraphContentRange   = _paragraphContentRange;
@synthesize paragraphSeparatorRange = _paragraphSeparatorRange;
@synthesize attributes              = _attributes;
@synthesize isBeginningOfParagraph  = _isBeginningOfParagraph;
@synthesize isEndOfParagraph        = _isEndOfParagraph;

- (instancetype)init {
    return [self initWithAttributedString:nil];
}

- (instancetype)initWithAttributedString:(nullable NSAttributedString *)attributedString {
    self = [super initWithTextContentManager:nil];
    if (!self) return nil;
    [self setCoalescingType:3];
    [self setAttributedString:attributedString];
    _range = NSMakeRange(NSNotFound, 0);
    _resolvedBaseDirection = -1;
    _fallbackBaseDirection = 0;
    _isEndOfParagraph = YES;
    _isBeginningOfParagraph = YES;
    return self;
}

- (instancetype)initWithAttributedString:(nullable NSAttributedString *)attributedString range:(NSRange)range {
    self = [self initWithAttributedString:nil];
    if (!self) return nil;
    _attributedString = attributedString;
    _range = range;
    return self;
}

- (instancetype)initWithTextContentManager:(nullable NSTextContentManager *)textContentManager {
    self = [self initWithAttributedString:nil];
    if (!self) return nil;
    [self setTextContentManager:textContentManager];
    return self;
}

- (instancetype)initWithString:(NSString *)string attributes:(nullable NSDictionary *)attributes {
    NSAttributedString *as = [[NSAttributedString alloc] initWithString:(string ?: @"")
                                                             attributes:attributes];
    self = [self initWithAttributedString:as];
    if (!self) return nil;
    [self setAttributes:attributes];
    return self;
}

- (instancetype)initWithTextAttachment:(id)textAttachment attributes:(nullable NSDictionary *)attributes {
    NSMutableDictionary *attrs = attributes ? [attributes mutableCopy] : [NSMutableDictionary dictionary];
    NSAttributedString *as = [[NSAttributedString alloc] initWithString:[NSString stringWithCharacters:(const unichar[]){0xFFFC} length:1]
                                                             attributes:attrs];
    self = [self initWithAttributedString:as];
    (void)textAttachment;
    return self;
}

- (void)setAttributedString:(nullable NSAttributedString *)attributedString {
    if (_attributedString == attributedString) return;
    @synchronized (self) {
        _attributedString = [attributedString copy];
        _range = NSMakeRange(NSNotFound, 0);
    }
}

- (nullable NSAttributedString *)attributedString {
    if (_range.location != NSNotFound) {
        return [_attributedString attributedSubstringFromRange:_range];
    }
    return _attributedString;
}

- (NSString *)description {
    return [NSString stringWithFormat:@"<%@: %p \"%@\">",
            NSStringFromClass([self class]), self, [[self attributedString] string]];
}

- (nullable NSTextRange *)paragraphRange {
    @synchronized (self) {
        NSTextRange *result = _paragraphContentRange;
        if (_paragraphSeparatorRange) {
            result = [result textRangeByFormingUnionWithTextRange:_paragraphSeparatorRange];
        }
        return result;
    }
}

- (void)setParagraphContentRange:(nullable NSTextRange *)range {
    @synchronized (self) {
        if (_paragraphContentRange != range) _paragraphContentRange = range;
    }
}

- (void)setParagraphSeparatorRange:(nullable NSTextRange *)range {
    @synchronized (self) {
        if (_paragraphSeparatorRange == range) return;
        unsigned char oldCoalescing = [self coalescingType];
        unsigned char newCoalescing = oldCoalescing & 0xf;
        BOOL wasNil = (_paragraphSeparatorRange == nil);
        _paragraphSeparatorRange = range;
        if (wasNil) {
            if (![range isEmpty]) {
                NSString *str = _attributedString ? [_attributedString string] : [[self attributedString] string];
                NSUInteger idx = (_range.location == NSNotFound) ? [str length] : (_range.location + _range.length);
                unichar ch = 0;
                if (idx > 0 && idx <= [str length]) ch = [str characterAtIndex:idx - 1];
                newCoalescing = oldCoalescing | 4;
                if (ch != '\r') newCoalescing = oldCoalescing;
                newCoalescing &= 0xd;
            } else {
                newCoalescing |= 2;
            }
            [self setCoalescingType:newCoalescing];
        }
    }
}

- (void)setElementRange:(nullable NSTextRange *)elementRange {
    @synchronized (self) {
        [super setElementRange:elementRange];
        if (_range.location != NSNotFound) {
            if ([elementRange respondsToSelector:sel_registerName("range")])
                _range = ((NSRange (*)(id, SEL))objc_msgSend)(elementRange, sel_registerName("range"));
            else if (elementRange)
                _range = NSMakeRange(0, 0);
        }
    }
}

- (void)synchronizeDocumentRange {
    @synchronized (self) {
        if (_range.location != NSNotFound) {
            NSTextRange *er = self.elementRange;
            if ([er respondsToSelector:sel_registerName("range")])
                _range = ((NSRange (*)(id, SEL))objc_msgSend)(er, sel_registerName("range"));
        }
    }
}

+ (NSArray *)textParagraphsForAttributedString:(NSAttributedString *)attributedString range:(NSRange)range {
    if (!attributedString) return @[];
    if (NSMaxRange(range) > [attributedString length]) {
        [NSException raise:NSInternalInconsistencyException
                    format:@"Out-of-bounds range specified %@", NSStringFromRange(range)];
    }
    NSMutableArray *result = [NSMutableArray array];
    if (range.length == 0) return @[];
    NSString *str = [attributedString string];
    _uif_enumerate_substrings(str, range, 0x201, ^(NSString * _Nullable substring, NSRange substringRange, NSRange enclosingRange, BOOL *stop) {
        (void)substring; (void)substringRange; (void)stop;
        NSRange enc = _uif_intersection_range(enclosingRange, range);
        if (enc.length > 0) {
            NSAttributedString *sub = [attributedString attributedSubstringFromRange:enc];
            NSTextParagraph *p = [[NSTextParagraph alloc] initWithAttributedString:sub];
            [result addObject:p];
        }
    });
    return [result copy];
}

- (void)enumerateSubstringsInRange:(NSRange)range
                           options:(NSUInteger)options
                        usingBlock:(void (^)(NSString * _Nullable substring, NSRange substringRange, NSRange enclosingRange, BOOL *stop))block {
    if (!block) return;
    NSString *str = _attributedString ? [_attributedString string] : [[self attributedString] string];
    if (_range.location == NSNotFound) {
        _uif_enumerate_substrings(str, range, options, block);
        return;
    }
    _uif_enumerate_substrings(str, range, options, ^(NSString * _Nullable substring, NSRange substringRange, NSRange enclosingRange, BOOL *stop) {
        NSRange sr = _uif_intersection_range(substringRange, self->_range);
        NSRange er = _uif_intersection_range(enclosingRange, self->_range);
        block(substring,
              NSMakeRange(sr.location - self->_range.location, sr.length),
              NSMakeRange(er.location - self->_range.location, er.length),
              stop);
    });
}

- (void)enumerateSubstringsFromLocation:(nullable id<NSTextLocation>)location
                               options:(NSUInteger)options
                            usingBlock:(void (^)(NSString * _Nullable substring, NSTextRange *substringRange, NSTextRange * _Nullable enclosingRange, BOOL *stop))block {
    if (!block) return;
    NSTextRange *content = self.paragraphContentRange;
    NSTextRange *separator = self.paragraphSeparatorRange;
    if (!content) return;
    id<NSTextLocation> contentStart = content.location;
    id<NSTextLocation> contentEnd = separator ? separator.endLocation : content.endLocation;
    id<NSTextLocation> startLoc = contentStart;
    id<NSTextLocation> endLoc = contentEnd;
    if (location) {
        if ([location compare:contentStart] != NSOrderedAscending &&
            [location compare:contentEnd] == NSOrderedAscending) {
            if (options & 0x100) {
                endLoc = location;
            } else {
                startLoc = location;
            }
        }
    }
    NSRange startRange = [self rangeForLocation:startLoc allowsTrailingEdge:NO];
    NSRange endRange = [self rangeForLocation:endLoc allowsTrailingEdge:YES];
    if (startRange.location == NSNotFound || endRange.location == NSNotFound) return;
    NSUInteger length = 0;
    if (endRange.location >= startRange.location) length = endRange.location - startRange.location;
    if (length == 0) return;
    [self enumerateSubstringsInRange:NSMakeRange(startRange.location, length)
                              options:options
                           usingBlock:^(NSString * _Nullable substring, NSRange substringRange, NSRange enclosingRange, BOOL *stop) {
        id<NSTextLocation> sLoc = [self locationForCharacterIndex:(NSInteger)substringRange.location actualRange:NULL];
        id<NSTextLocation> sEnd = [self locationForCharacterIndex:(NSInteger)NSMaxRange(substringRange) actualRange:NULL];
        NSTextRange *sr = [[NSTextRange alloc] initWithLocation:sLoc endLocation:sEnd];
        NSTextRange *er = nil;
        if (substringRange.location != enclosingRange.location || substringRange.length != enclosingRange.length) {
            id<NSTextLocation> eLoc = [self locationForCharacterIndex:(NSInteger)enclosingRange.location actualRange:NULL];
            id<NSTextLocation> eEnd = [self locationForCharacterIndex:(NSInteger)NSMaxRange(enclosingRange) actualRange:NULL];
            er = [[NSTextRange alloc] initWithLocation:eLoc endLocation:eEnd];
        }
        block(substring, sr, er, stop);
    }];
}

- (nullable id<NSTextLocation>)locationForCharacterIndex:(NSInteger)characterIndex
                                 dataSourceLocationsOnly:(BOOL)dataSourceLocationsOnly
                                             actualRange:(nullable NSRangePointer)actualRange {
    (void)dataSourceLocationsOnly;
    NSUInteger rangeLoc = _range.location;
    NSUInteger effectiveLen;
    NSUInteger baseOffset;
    if (rangeLoc == NSNotFound) {
        effectiveLen = [[self attributedString] length];
        baseOffset = 0;
    } else {
        effectiveLen = _range.length;
        baseOffset = rangeLoc;
    }
    if (characterIndex < 0 || (NSUInteger)characterIndex > effectiveLen) return nil;
    NSTextContentManager *manager = self.textContentManager;
    NSTextRange *er = self.elementRange;
    if (!manager || !er) return nil;
    id<NSTextLocation> result = nil;
    if ([manager respondsToSelector:@selector(locationFromLocation:withOffset:)])
        result = [manager locationFromLocation:er.location withOffset:characterIndex];
    else
        result = [[NSCountableTextLocation alloc] initWithIndex:(NSUInteger)(uif_location_offset(er.location) + characterIndex)];
    if (actualRange && result) {
        NSRange composed;
        if ((NSUInteger)characterIndex < effectiveLen) {
            NSString *s = [_attributedString string];
            composed = [s rangeOfComposedCharacterSequenceAtIndex:baseOffset + (NSUInteger)characterIndex];
            if (rangeLoc != NSNotFound)
                composed = _uif_intersection_range(composed, _range);
        } else {
            composed = NSMakeRange(baseOffset + (NSUInteger)characterIndex, 0);
        }
        actualRange->location = composed.location - baseOffset;
        actualRange->length = composed.length;
    }
    return result;
}

- (nullable id<NSTextLocation>)locationForCharacterIndex:(NSInteger)characterIndex
                                             actualRange:(nullable NSRangePointer)actualRange {
    return [self locationForCharacterIndex:characterIndex dataSourceLocationsOnly:NO actualRange:actualRange];
}

- (NSRange)rangeForLocation:(nullable id<NSTextLocation>)location
          allowsTrailingEdge:(BOOL)allowsTrailingEdge {
    NSRange result = NSMakeRange(NSNotFound, 0);
    if (!location) return result;
    NSTextRange *er = self.elementRange;
    if (!er) return result;
    BOOL inside = [er containsLocation:location];
    if (!inside && allowsTrailingEdge) {
        inside = [er.endLocation isEqual:location];
    }
    if (!inside) return result;
    NSTextContentManager *manager = self.textContentManager;
    NSInteger offset = [manager offsetFromLocation:er.location toLocation:location];
    [self locationForCharacterIndex:offset dataSourceLocationsOnly:NO actualRange:&result];
    return result;
}

- (BOOL)_containsTextAttachments {
    @synchronized (self) {
        if (_containsTextAttachments == 0) {
            _containsTextAttachments = 1;
            NSAttributedString *as = _attributedString ?: [self attributedString];
            NSUInteger start = (_range.location == NSNotFound) ? 0 : _range.location;
            NSUInteger length = (_range.location == NSNotFound) ? [as length] : _range.length;
            NSUInteger end = start + length;
            for (NSUInteger pos = start; pos < end; ) {
                id val = [as attribute:@"NSAttachment" atIndex:pos longestEffectiveRange:NULL inRange:NSMakeRange(pos, end - pos)];
                if (val) {
                    _containsTextAttachments = 2;
                    break;
                }
                pos++;
            }
        }
        return _containsTextAttachments != 1;
    }
}

- (void)_setContainsTextAttachments:(BOOL)flag {
    @synchronized (self) {
        _containsTextAttachments = flag ? 2 : 1;
    }
}

- (NSArray *)anchoredTextAttachments {
    NSMutableArray *result = [NSMutableArray array];
    NSAttributedString *as = [self attributedString];
    NSUInteger len = [as length];
    [as enumerateAttribute:@"NSTextParagraphAnchoredAttachment" inRange:NSMakeRange(0, len) options:0 usingBlock:^(id value, NSRange range, BOOL *stop) {
        (void)range; (void)stop;
        if (value) [result addObject:value];
    }];
    return [result copy];
}

- (NSInteger)_resolvedBaseWritingDirectionWithFallbackDirection:(NSInteger)fallbackDirection {
    if ((_fallbackBaseDirection == fallbackDirection || _fallbackBaseDirection == -1) &&
        _resolvedBaseDirection != -1) {
        _fallbackBaseDirection = fallbackDirection;
        return _resolvedBaseDirection;
    }
    NSAttributedString *as = _attributedString ?: [self attributedString];
    NSUInteger idx = (_range.location == NSNotFound) ? 0 : _range.location;
    NSDictionary *attrs = _attributes;
    if (!attrs) {
        if ([as length] > 0) attrs = [as attributesAtIndex:idx effectiveRange:NULL];
        else attrs = nil;
    }
    NSParagraphStyle *style = [attrs objectForKey:UIFoundationParagraphStyleAttributeName];
    if (!style) style = [NSParagraphStyle defaultParagraphStyle];
    NSInteger base = (NSInteger)style.baseWritingDirection;
    _resolvedBaseDirection = base;
    if (base == NSWritingDirectionNatural) {
        if (fallbackDirection != NSWritingDirectionNatural) base = fallbackDirection;
        else base = NSWritingDirectionLeftToRight;
    }
    _fallbackBaseDirection = fallbackDirection;
    _resolvedBaseDirection = base;
    return base;
}

- (nullable const void *)_bidiLevelsForFallbackWritingDirection:(NSInteger)fallbackDirection
                           resolvedBaseWritingDirectionPointer:(nullable NSInteger *)resolvedDirection {
    NSInteger resolved = [self _resolvedBaseWritingDirectionWithFallbackDirection:fallbackDirection];
    if (resolvedDirection) *resolvedDirection = resolved;
    return NULL;
}

- (nullable id)_textElementLocationForCharacterIndex:(NSInteger)characterIndex {
    @synchronized (self) {
        if (!_textElementLocationTable) return nil;
        return [_textElementLocationTable objectForKey:@(characterIndex + 1)];
    }
}

- (void)_setElementTextLocation:(id)location forCharacterIndex:(NSInteger)characterIndex {
    @synchronized (self) {
        if (!_textElementLocationTable) _textElementLocationTable = [NSMutableDictionary dictionary];
        if (location) [_textElementLocationTable setObject:location forKey:@(characterIndex + 1)];
    }
}

@end

/* ========================================================================= */
/* Internal setters for wiring NSTextLayoutManager / Fragment / LineFragment  */
/* ========================================================================= */

@interface NSTextLayoutManager ()
- (void)_setTextContentManager:(nullable NSTextContentManager *)manager;
@end

@interface NSTextLineFragment ()
- (CGRect)imageBounds;
- (CGRect)boundsWithType:(NSInteger)type options:(NSInteger)options;
@end

@interface NSTextLayoutFragment ()
- (void)_setTextLayoutManager:(nullable NSTextLayoutManager *)lm;
- (void)_retainTextElement:(NSTextElement *)elem;
- (void)_applyLayoutWithLineFragments:(NSArray *)lines
                                frame:(NSRect)frame
                                state:(NSTextLayoutFragmentState)state;
- (NSTextRange *)representedRange;
- (NSPoint)layoutPoint;
- (void)setLayoutPoint:(NSPoint)point;
- (NSSize)layoutSize;
- (NSTextLineFragment *)textLineFragmentForTextLocation:(id<NSTextLocation>)location
                                      isUpstreamAffinity:(BOOL)isUpstreamAffinity;
- (CGFloat)verticalOffsetOfTextLocation:(id<NSTextLocation>)location
                           withAffinity:(NSTextSelectionAffinity)affinity;
- (id<NSTextLocation>)representedRangeAtPoint:(NSPoint)point;
@end

/* ========================================================================= */
/* NSTextContentManager                                                      */
/* ========================================================================= */

@implementation NSTextContentManager {
    __weak id _delegate;
    NSMutableArray *_textLayoutManagers;
    NSTextLayoutManager *_primaryTextLayoutManager;
    NSUInteger _transactionStack;
    NSInteger _maximumNumberOfUncachedElements;
    BOOL _automaticallySynchronizesTextLayoutManagers;
    BOOL _automaticallySynchronizesToBackingStore;
    NSMutableArray *_editActions;
}

@synthesize delegate                                    = _delegate;
@synthesize primaryTextLayoutManager                    = _primaryTextLayoutManager;
@synthesize maximumNumberOfUncachedElements             = _maximumNumberOfUncachedElements;
@synthesize automaticallySynchronizesTextLayoutManagers = _automaticallySynchronizesTextLayoutManagers;
@synthesize automaticallySynchronizesToBackingStore     = _automaticallySynchronizesToBackingStore;

+ (BOOL)supportsSecureCoding {
    return YES;
}

+ (NSInteger)defaultBaseWritingDirectionResolutionStrategy {
    return 2;
}

- (instancetype)init {
    self = [super init];
    if (!self) return nil;
    _textLayoutManagers = [[NSMutableArray alloc] init];
    _automaticallySynchronizesTextLayoutManagers = YES;
    _automaticallySynchronizesToBackingStore = NO;
    return self;
}

- (void)dealloc {
    [self setPrimaryTextLayoutManager:nil];
    [self setDelegate:nil];
}

- (nullable instancetype)initWithCoder:(NSCoder *)coder {
    if (![coder allowsKeyedCoding]) {
        return [self init];
    }
    int32_t flags = [coder decodeInt32ForKey:@"NS.flags"];
    id delegate = [coder decodeObjectForKey:@"NS.delegate"];
    [self setDelegate:delegate];
    id managers = nil;
    SEL decodeClassesSel = sel_registerName("decodeObjectOfClasses:forKey:");
    if ([coder respondsToSelector:decodeClassesSel]) {
        NSSet *classes = [NSSet setWithObjects:[NSArray class], [NSTextLayoutManager class], nil];
        managers = ((id (*)(id, SEL, id, id))objc_msgSend)(coder, decodeClassesSel, classes, @"NS.textLayoutManagers");
    } else {
        managers = [coder decodeObjectForKey:@"NS.textLayoutManagers"];
    }
    _textLayoutManagers = [managers mutableCopy] ?: [[NSMutableArray alloc] init];
    _maximumNumberOfUncachedElements = [coder decodeIntegerForKey:@"NS.maximumNumberOfUncachedElements"];
    _automaticallySynchronizesToBackingStore = (flags & 2) != 0;
    _automaticallySynchronizesTextLayoutManagers = (flags & 1) != 0;
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if (![coder allowsKeyedCoding]) return;
    int32_t flags = 0;
    if (_automaticallySynchronizesTextLayoutManagers) flags |= 1;
    if (_automaticallySynchronizesToBackingStore) flags |= 2;
    if (flags != 0) [coder encodeInt32:flags forKey:@"NS.flags"];
    if (_delegate != nil) [coder encodeObject:_delegate forKey:@"NS.delegate"];
    NSArray *managers = [self textLayoutManagers];
    if (managers.count != 0) [coder encodeObject:managers forKey:@"NS.textLayoutManagers"];
    if (_maximumNumberOfUncachedElements != 0)
        [coder encodeInteger:_maximumNumberOfUncachedElements forKey:@"NS.maximumNumberOfUncachedElements"];
}

- (NSArray *)textLayoutManagers {
    @synchronized (self) {
        return [_textLayoutManagers copy];
    }
}

- (void)addTextLayoutManager:(NSTextLayoutManager *)textLayoutManager {
    if (!textLayoutManager) return;
    [self willChangeValueForKey:@"textLayoutManagers"];
    @synchronized (self) {
        [_textLayoutManagers addObject:textLayoutManager];
        SEL sel = sel_registerName("setTextContentManager:");
        if ([textLayoutManager respondsToSelector:sel]) {
            ((void (*)(id, SEL, id))objc_msgSend)(textLayoutManager, sel, self);
        } else {
            SEL priv = sel_registerName("_setTextContentManager:");
            if ([textLayoutManager respondsToSelector:priv])
                ((void (*)(id, SEL, id))objc_msgSend)(textLayoutManager, priv, self);
        }
    }
    [self didChangeValueForKey:@"textLayoutManagers"];
}

- (void)removeTextLayoutManager:(NSTextLayoutManager *)textLayoutManager {
    if (!textLayoutManager) return;
    @synchronized (self) {
        if (![_textLayoutManagers containsObject:textLayoutManager]) return;
    }
    if (self.primaryTextLayoutManager == textLayoutManager) {
        [self setPrimaryTextLayoutManager:nil];
    }
    [self willChangeValueForKey:@"textLayoutManagers"];
    @synchronized (self) {
        SEL sel = sel_registerName("setTextContentManager:");
        if ([textLayoutManager respondsToSelector:sel]) {
            ((void (*)(id, SEL, id))objc_msgSend)(textLayoutManager, sel, nil);
        } else {
            SEL priv = sel_registerName("_setTextContentManager:");
            if ([textLayoutManager respondsToSelector:priv])
                ((void (*)(id, SEL, id))objc_msgSend)(textLayoutManager, priv, nil);
        }
        [_textLayoutManagers removeObject:textLayoutManager];
    }
    [self didChangeValueForKey:@"textLayoutManagers"];
}

- (void)setPrimaryTextLayoutManager:(nullable NSTextLayoutManager *)textLayoutManager {
    if (_primaryTextLayoutManager == textLayoutManager) return;
    [self synchronizeTextLayoutManagers:nil];
    @synchronized (self) {
        if (textLayoutManager != nil && ![_textLayoutManagers containsObject:textLayoutManager])
            textLayoutManager = nil;
        _primaryTextLayoutManager = textLayoutManager;
    }
}

- (void)synchronizeTextLayoutManagers:(nullable void (^)(NSError * _Nullable error))completionHandler {
    (void)completionHandler;
    @synchronized (self) {
        for (id manager in _textLayoutManagers) {
            for (NSArray *action in _editActions) {
                id range = [action firstObject];
                SEL sel = sel_registerName("processLayoutInvalidationForTextRange:synchronizing:");
                if ([manager respondsToSelector:sel]) {
                    ((void (*)(id, SEL, id, BOOL))objc_msgSend)(manager, sel, range, YES);
                } else {
                    SEL inv = sel_registerName("invalidateLayoutForRange:");
                    if ([manager respondsToSelector:inv])
                        ((void (*)(id, SEL, id))objc_msgSend)(manager, inv, range);
                }
            }
        }
        _editActions = nil;
    }
}

- (NSArray *)textElementsForRange:(NSTextRange *)range {
    __block NSMutableArray *result = nil;
    [self enumerateTextElementsFromLocation:[range location]
                                    options:NSTextContentManagerEnumerationOptionsNone
                                 usingBlock:^BOOL(NSTextElement *element) {
        BOOL contained = range != nil && [range containsLocation:element.elementRange.location];
        if (contained) {
            if (!result) result = [[NSMutableArray alloc] init];
            [result addObject:element];
        }
        return contained;
    }];
    return result ?: @[];
}

- (void)_incrementTransactionStack {
    @synchronized (self) {
        if (_transactionStack != 0) {
            _transactionStack++;
            return;
        }
        [self willChangeValueForKey:@"hasEditingTransaction"];
        _transactionStack++;
        [self didChangeValueForKey:@"hasEditingTransaction"];
    }
}

- (void)_decrementTransactionStack {
    @synchronized (self) {
        if (_transactionStack > 1) {
            _transactionStack--;
            return;
        }
        [self willChangeValueForKey:@"hasEditingTransaction"];
        if (_transactionStack > 0) _transactionStack--;
        [self didChangeValueForKey:@"hasEditingTransaction"];
    }
}

- (BOOL)hasEditingTransaction {
    return _transactionStack != 0;
}

- (void)performEditingTransactionUsingBlock:(void (^)(void))transaction {
    if (!transaction) return;
    [self _incrementTransactionStack];
    transaction();
    [self _decrementTransactionStack];
    if (!self.hasEditingTransaction) {
        if (_automaticallySynchronizesTextLayoutManagers)
            [self synchronizeTextLayoutManagers:nil];
        if (_automaticallySynchronizesToBackingStore)
            [self synchronizeToBackingStore:nil];
    }
}

- (void)performEditingTransactionWithBlock:(void (^)(void))transaction {
    [self performEditingTransactionUsingBlock:transaction];
}

- (void)recordEditActionInRange:(NSTextRange *)originalTextRange newTextRange:(NSTextRange *)newTextRange {
    @synchronized (self) {
        if (!_editActions) _editActions = [[NSMutableArray alloc] init];
        [_editActions addObject:@[originalTextRange, newTextRange]];
    }
}

- (NSTextRange *)documentRange {
    return [NSCountableTextRange documentRange];
}

- (nullable id<NSTextLocation>)enumerateTextElementsFromLocation:(nullable id<NSTextLocation>)textLocation
                                                         options:(NSTextContentManagerEnumerationOptions)options
                                                      usingBlock:(BOOL (^)(NSTextElement *element))block {
    (void)textLocation; (void)options; (void)block;
    return nil;
}

- (void)replaceContentsInRange:(NSTextRange *)range
              withTextElements:(nullable NSArray *)textElements {
    (void)range; (void)textElements;
}

- (void)synchronizeToBackingStore:(nullable void (^)(NSError * _Nullable error))completionHandler {
    (void)completionHandler;
}

- (nullable id<NSTextLocation>)locationFromLocation:(id<NSTextLocation>)location withOffset:(NSInteger)offset {
    (void)location; (void)offset;
    return nil;
}

- (NSInteger)offsetFromLocation:(id<NSTextLocation>)from toLocation:(id<NSTextLocation>)to {
    (void)from; (void)to;
    return NSNotFound;
}

- (BOOL)containsExtraLineFragment {
    return NO;
}

- (BOOL)isCountableDataSource {
    return NO;
}

- (BOOL)supportsAnchoredTextAttachments {
    return NO;
}

- (BOOL)_hasAnchoredTextAttachments {
    return NO;
}

- (NSInteger)baseWritingDirectionResolutionStrategy {
    return [[self class] defaultBaseWritingDirectionResolutionStrategy];
}

@end

/* ========================================================================= */
/* NSTextContentStorage                                                      */
/* ========================================================================= */

@interface _UIFPendingElement : NSObject
@property (nonatomic) NSRange range;
@property (nonatomic) NSRange contentRange;
@property (nonatomic) NSRange separatorRange;
@property (nonatomic) BOOL hasMetadata;
@property (nonatomic) BOOL isBeginning;
@property (nonatomic) BOOL isEnd;
@property (nonatomic) NSInteger coalescing;
@property (nonatomic) BOOL containsAttachment;
@end

@implementation _UIFPendingElement
@end

static void _uif_paragraph_bounds(NSString *string, NSUInteger location,
                                  NSUInteger *outStart, NSUInteger *outEnd,
                                  NSUInteger *outContentsEnd) {
    NSUInteger len = [string length];
    if (location > len) location = len;
    NSUInteger start = location;
    while (start > 0) {
        unichar c = [string characterAtIndex:start - 1];
        if (c == '\n' || c == '\r' || c == 0x2029) break;
        start--;
    }
    NSUInteger pos = start;
    NSUInteger contentsEnd = len;
    NSUInteger end = len;
    BOOL found = NO;
    while (pos < len) {
        unichar c = [string characterAtIndex:pos];
        if (c == '\r') {
            contentsEnd = pos;
            pos++;
            if (pos < len && [string characterAtIndex:pos] == '\n') pos++;
            end = pos;
            found = YES;
            break;
        }
        if (c == '\n' || c == 0x2029) {
            contentsEnd = pos;
            pos++;
            end = pos;
            found = YES;
            break;
        }
        pos++;
    }
    if (!found) {
        contentsEnd = len;
        end = len;
    }
    if (outStart) *outStart = start;
    if (outEnd) *outEnd = end;
    if (outContentsEnd) *outContentsEnd = contentsEnd;
}

static void _uif_paragraph_span_for_range(NSString *string, NSRange range,
                                          NSUInteger *outStart, NSUInteger *outEnd) {
    NSUInteger len = [string length];
    if (len == 0) {
        if (outStart) *outStart = 0;
        if (outEnd) *outEnd = 0;
        return;
    }
    NSUInteger loc = range.location > len ? len : range.location;
    NSUInteger start = 0, end = 0, contentsEnd = 0;
    if (loc >= len) {
        _uif_paragraph_bounds(string, len - 1, &start, &end, &contentsEnd);
        if (outStart) *outStart = start;
        if (outEnd) *outEnd = end;
        return;
    }
    _uif_paragraph_bounds(string, loc, &start, &end, &contentsEnd);
    NSUInteger targetEnd = loc + range.length;
    if (targetEnd <= start) targetEnd = start + 1;
    while (end < targetEnd && end < len) {
        NSUInteger ns = 0, ne = 0, nce = 0;
        _uif_paragraph_bounds(string, end, &ns, &ne, &nce);
        if (ne <= end) break;
        end = ne;
    }
    if (outStart) *outStart = start;
    if (outEnd) *outEnd = end;
}

static inline NSRange _uif_nsrange_for_range(id range) {
    if ([range isKindOfClass:[NSCountableTextRange class]])
        return ((NSCountableTextRange *)range).range;
    if ([range isKindOfClass:[NSTextRange class]]) {
        NSTextRange *r = (NSTextRange *)range;
        NSUInteger s = uif_location_offset(r.location);
        NSUInteger e = uif_location_offset(r.endLocation);
        return NSMakeRange(s, e >= s ? e - s : 0);
    }
    return NSMakeRange(NSNotFound, 0);
}

static inline NSRange _uif_element_range(id element) {
    if ([element isKindOfClass:[_UIFPendingElement class]])
        return ((_UIFPendingElement *)element).range;
    if ([element isKindOfClass:[NSTextElement class]])
        return _uif_nsrange_for_range(((NSTextElement *)element).elementRange);
    return _uif_nsrange_for_range(element);
}

static void _uif_shift_element(id element, NSInteger delta);

static NSRange _uif_shift_range(NSRange range, NSInteger delta) {
    NSInteger loc = (NSInteger)range.location + delta;
    if (loc < 0) loc = 0;
    return NSMakeRange((NSUInteger)loc, range.length);
}

static void _uif_shift_element(id element, NSInteger delta) {
    if (delta == 0) return;
    if ([element isKindOfClass:[_UIFPendingElement class]]) {
        _UIFPendingElement *pending = (_UIFPendingElement *)element;
        pending.range = _uif_shift_range(pending.range, delta);
        pending.contentRange = _uif_shift_range(pending.contentRange, delta);
        pending.separatorRange = _uif_shift_range(pending.separatorRange, delta);
        return;
    }
    if (![element isKindOfClass:[NSTextElement class]]) return;
    NSTextElement *el = (NSTextElement *)element;
    NSTextRange *er = el.elementRange;
    if (er) {
        NSRange r = _uif_element_range(el);
        if (r.location != NSNotFound)
            el.elementRange = [[NSCountableTextRange alloc] initWithRange:_uif_shift_range(r, delta)];
    }
    if ([el isKindOfClass:[NSTextParagraph class]]) {
        NSTextParagraph *p = (NSTextParagraph *)el;
        NSTextRange *pc = p.paragraphContentRange;
        if (pc) {
            NSRange r = _uif_nsrange_for_range(pc);
            [p setParagraphContentRange:[[NSCountableTextRange alloc] initWithRange:_uif_shift_range(r, delta)]];
        }
        NSTextRange *ps = p.paragraphSeparatorRange;
        if (ps) {
            NSRange r = _uif_nsrange_for_range(ps);
            [p setParagraphSeparatorRange:[[NSCountableTextRange alloc] initWithRange:_uif_shift_range(r, delta)]];
        }
        [p synchronizeDocumentRange];
    }
    for (NSTextElement *child in [el childElements]) {
        _uif_shift_element(child, delta);
    }
}

@implementation NSTextContentStorage {
    NSTextStorage *_textStorage;
    NSAttributedString *_attributedString;
    NSTextRange *_documentRangeCache;
    NSMutableArray *_elements;
    BOOL _elementsBuilt;
    BOOL _copiesContentsInTextParagraphs;
    BOOL _includesTextListMarkers;
    BOOL _supportsAnchoredTextAttachments;
    BOOL _hasAnchoredTextAttachments;
    NSInteger _baseWritingDirectionResolutionStrategy;
    NSRange _editedRange;
    NSInteger _editedDelta;
    NSTextStorageEditActions _editedMask;
    NSRange _invalidatedRange;
    NSRange _modifiedRange;
    NSInteger _modifiedDocumentLengthDelta;
    BOOL _notifyingToFixSelection;
}

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (void)_commonInitialization {
    _elements = [[NSMutableArray alloc] init];
    _elementsBuilt = NO;
    _attributedString = nil;
    _textStorage = nil;
    _documentRangeCache = nil;
    _editedRange = NSMakeRange(NSNotFound, 0);
    _invalidatedRange = NSMakeRange(NSNotFound, 0);
    _modifiedRange = NSMakeRange(NSNotFound, 0);
    _modifiedDocumentLengthDelta = 0;
    _editedDelta = 0;
    _editedMask = 0;
    _notifyingToFixSelection = NO;
    _copiesContentsInTextParagraphs = NO;
    _includesTextListMarkers = NO;
    _supportsAnchoredTextAttachments = NO;
    _hasAnchoredTextAttachments = NO;
    _baseWritingDirectionResolutionStrategy = [[self class] defaultBaseWritingDirectionResolutionStrategy];
}

- (instancetype)init {
    self = [super init];
    if (!self) return nil;
    [self _commonInitialization];
    [self setTextStorage:[[NSTextStorage alloc] init]];
    return self;
}

- (void)dealloc {
    [self setAttributedString:nil];
}

- (nullable instancetype)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (!self) return nil;
    [self _commonInitialization];
    if ([coder allowsKeyedCoding]) {
        NSTextStorage *storage = [coder decodeObjectOfClass:[NSTextStorage class] forKey:@"NS.textStorage"];
        [self setTextStorage:storage];
        if (_attributedString == nil) {
            NSAttributedString *as = [coder decodeObjectOfClass:[NSAttributedString class] forKey:@"NS.attributedString"];
            [self setAttributedString:as];
        }
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [super encodeWithCoder:coder];
    if (![coder allowsKeyedCoding]) return;
    if (_textStorage != nil) {
        [coder encodeObject:_textStorage forKey:@"NS.textStorage"];
    } else if (_attributedString != nil) {
        [coder encodeObject:_attributedString forKey:@"NS.attributedString"];
    }
}

- (void)setDelegate:(nullable id)delegate {
    [super setDelegate:delegate];
}

- (nullable id)delegate {
    return [super delegate];
}

- (nullable NSAttributedString *)attributedString {
    return _attributedString;
}

- (void)setAttributedString:(nullable NSAttributedString *)attributedString {
    if (_attributedString == attributedString) return;
    @synchronized (self) {
        NSTextRange *oldRange = _documentRangeCache;
        if (oldRange != nil && ![oldRange isEmpty]) {
            for (id manager in [self textLayoutManagers]) {
                SEL tcmSel = sel_registerName("textContentManager");
                id managerContent = [manager respondsToSelector:tcmSel]
                    ? ((id (*)(id, SEL))objc_msgSend)(manager, tcmSel) : nil;
                if (managerContent != self) continue;
                SEL invSel = sel_registerName("invalidateLayoutForRange:");
                if ([manager respondsToSelector:invSel])
                    ((void (*)(id, SEL, id))objc_msgSend)(manager, invSel, oldRange);
            }
            [self synchronizeTextLayoutManagers:nil];
        }
        if (_textStorage == attributedString && attributedString != nil) {
            _attributedString = attributedString;
        } else {
            _attributedString = [attributedString copy];
            _textStorage = nil;
        }
        _elements = [[NSMutableArray alloc] init];
        _elementsBuilt = NO;
        _documentRangeCache = nil;
        _editedRange = NSMakeRange(NSNotFound, 0);
        _editedDelta = 0;
        _editedMask = 0;
        _invalidatedRange = NSMakeRange(NSNotFound, 0);
        _modifiedRange = NSMakeRange(NSNotFound, 0);
        _modifiedDocumentLengthDelta = 0;
    }
    NSUInteger len = [_attributedString length];
    if (![self _supportsTextAttributesInRange:NSMakeRange(0, len)]) {
        [[NSNotificationCenter defaultCenter]
            postNotificationName:NSTextContentStorageUnsupportedAttributeAddedNotification
                          object:self];
    }
}

- (nullable NSTextStorage *)textStorage {
    return _textStorage;
}

- (void)setTextStorage:(nullable NSTextStorage *)textStorage {
    if (_textStorage == textStorage) return;
    SEL setObsSel = sel_registerName("setTextStorageObserver:");
    if (_textStorage != nil && [_textStorage respondsToSelector:setObsSel])
        ((void (*)(id, SEL, id))objc_msgSend)(_textStorage, setObsSel, nil);
    @synchronized (self) {
        SEL setOrigSel = sel_registerName("_setShouldSetOriginalFontAttribute:");
        if (_textStorage != nil && [_textStorage respondsToSelector:setOrigSel])
            ((void (*)(id, SEL, BOOL))objc_msgSend)(_textStorage, setOrigSel, NO);
        _textStorage = textStorage;
        if (_textStorage != nil && [_textStorage respondsToSelector:setOrigSel])
            ((void (*)(id, SEL, BOOL))objc_msgSend)(_textStorage, setOrigSel, YES);
    }
    [self setAttributedString:textStorage];
    if (textStorage != nil && [textStorage respondsToSelector:setObsSel])
        ((void (*)(id, SEL, id))objc_msgSend)(textStorage, setObsSel, self);
    if (textStorage != nil) {
        SEL swiftSel = sel_registerName("_isSwiftAttributedString");
        if ([textStorage respondsToSelector:swiftSel] &&
            ((BOOL (*)(id, SEL))objc_msgSend)(textStorage, swiftSel)) {
            _copiesContentsInTextParagraphs = YES;
        }
    }
}

- (NSTextRange *)documentRange {
    @synchronized (self) {
        if (_documentRangeCache == nil) {
            NSUInteger len = [_attributedString length];
            _documentRangeCache = [[NSCountableTextRange alloc] initWithRange:NSMakeRange(0, len)];
        }
        return _documentRangeCache;
    }
}

- (BOOL)isCountableDataSource {
    return YES;
}

- (BOOL)containsExtraLineFragment {
    NSUInteger len = [_attributedString length];
    if (len < 1) return YES;
    unichar c = [[_attributedString string] characterAtIndex:len - 1];
    return [[NSCharacterSet newlineCharacterSet] characterIsMember:c];
}

- (BOOL)copiesContentsInTextParagraphs {
    return _copiesContentsInTextParagraphs;
}

- (void)setCopiesContentsInTextParagraphs:(BOOL)flag {
    _copiesContentsInTextParagraphs = flag;
}

- (BOOL)includesTextListMarkers {
    return _includesTextListMarkers;
}

- (void)setIncludesTextListMarkers:(BOOL)flag {
    _includesTextListMarkers = flag;
}

- (BOOL)supportsAnchoredTextAttachments {
    return _supportsAnchoredTextAttachments;
}

- (void)setSupportsAnchoredTextAttachments:(BOOL)flag {
    _supportsAnchoredTextAttachments = flag;
}

- (BOOL)_hasAnchoredTextAttachments {
    return _hasAnchoredTextAttachments;
}

- (void)set_hasAnchoredTextAttachments:(BOOL)flag {
    _hasAnchoredTextAttachments = flag;
}

- (void)_set_hasAnchoredTextAttachments:(BOOL)flag {
    _hasAnchoredTextAttachments = flag;
}

- (NSInteger)baseWritingDirectionResolutionStrategy {
    return _baseWritingDirectionResolutionStrategy;
}

- (void)setBaseWritingDirectionResolutionStrategy:(NSInteger)strategy {
    _baseWritingDirectionResolutionStrategy = strategy;
}

- (BOOL)_supportsTextAttributesInRange:(NSRange)range {
    NSTextStorage *storage = _textStorage;
    BOOL oldEnsures = NO;
    if (storage != nil && [storage respondsToSelector:@selector(ensuresFixingAttributes)]) {
        oldEnsures = storage.ensuresFixingAttributes;
        if (oldEnsures) storage.ensuresFixingAttributes = NO;
    }
    NSAttributedString *as = _attributedString;
    NSUInteger len = [as length];
    NSRange inter = _uif_intersection_range(NSMakeRange(0, len), range);
    __block BOOL foundUnsupported = NO;
    if (inter.length > 0) {
        [as enumerateAttribute:UIFoundationParagraphStyleAttributeName
                       inRange:inter
                       options:0x100000
                    usingBlock:^(id value, NSRange r, BOOL *stop) {
            (void)r;
            if ([value isKindOfClass:[NSParagraphStyle class]]) {
                NSArray *blocks = [(NSParagraphStyle *)value textBlocks];
                if (blocks.count != 0) {
                    foundUnsupported = YES;
                    if (stop) *stop = YES;
                }
            }
        }];
    }
    if (storage != nil && [storage respondsToSelector:@selector(setEnsuresFixingAttributes:)])
        storage.ensuresFixingAttributes = oldEnsures;
    return !foundUnsupported;
}

- (nullable NSAttributedString *)attributedStringForTextElement:(NSTextElement *)textElement {
    if (![textElement isKindOfClass:[NSTextParagraph class]]) return nil;
    return [(NSTextParagraph *)textElement attributedString];
}

- (nullable NSAttributedString *)attributedStringForTextElements:(NSArray *)textElements {
    (void)textElements;
    return [[NSMutableAttributedString alloc] init];
}

- (nullable NSTextElement *)textElementForAttributedString:(NSAttributedString *)attributedString {
    return [[NSTextParagraph alloc] initWithAttributedString:attributedString];
}

- (nullable NSArray *)textElementsForAttributedString:(NSAttributedString *)attributedString {
    (void)attributedString;
    return nil;
}

- (nullable id<NSTextLocation>)locationFromLocation:(id<NSTextLocation>)location withOffset:(NSInteger)offset {
    if (![location isKindOfClass:[NSCountableTextLocation class]]) {
        [NSException raise:NSInvalidArgumentException
                    format:@"-[%@ %@] received invalid location %@",
                           self, NSStringFromSelector(_cmd), location];
        return nil;
    }
    NSInteger base;
    if ([(NSCountableTextLocation *)location isEndOfDocument])
        base = (NSInteger)[_attributedString length];
    else
        base = (NSInteger)[(NSCountableTextLocation *)location characterIndex];
    NSInteger next = base + offset;
    NSUInteger len = [_attributedString length];
    if (next < 0 || (NSUInteger)next > len) return nil;
    if (offset == 0) return location;
    return [[NSCountableTextLocation alloc] initWithIndex:(NSUInteger)next];
}

- (nullable id<NSTextLocation>)locationFromLocation:(id<NSTextLocation>)location offset:(NSInteger)offset {
    return [self locationFromLocation:location withOffset:offset];
}

- (NSInteger)offsetFromLocation:(id<NSTextLocation>)from toLocation:(id<NSTextLocation>)to {
    NSInteger fromIdx;
    if ([from isKindOfClass:[NSCountableTextLocation class]] &&
        [(NSCountableTextLocation *)from isEndOfDocument])
        fromIdx = (NSInteger)[_attributedString length];
    else if ([from isKindOfClass:[NSCountableTextLocation class]])
        fromIdx = (NSInteger)[(NSCountableTextLocation *)from characterIndex];
    else {
        fromIdx = 0;
    }
    NSInteger toIdx;
    if ([to isKindOfClass:[NSCountableTextLocation class]] &&
        [(NSCountableTextLocation *)to isEndOfDocument])
        toIdx = (NSInteger)[_attributedString length];
    else if ([to isKindOfClass:[NSCountableTextLocation class]])
        toIdx = (NSInteger)[(NSCountableTextLocation *)to characterIndex];
    else {
        toIdx = 0;
    }
    if (![from isKindOfClass:[NSCountableTextLocation class]] ||
        ![to isKindOfClass:[NSCountableTextLocation class]]) {
        [NSException raise:NSInvalidArgumentException
                    format:@"-[%@ %@] received invalid locations %@ %@",
                           self, NSStringFromSelector(_cmd), from, to];
    }
    return toIdx - fromIdx;
}

- (nullable NSTextRange *)adjustedRangeFromRange:(NSTextRange *)textRange
                         forEditingTextSelection:(BOOL)forEditingTextSelection {
    if (_editedRange.location == NSNotFound) return nil;
    NSRange input = _uif_nsrange_for_range(textRange);
    NSInteger delta = _editedDelta;
    NSInteger oldLength = (NSInteger)_editedRange.length - delta;
    NSRange oldEdited = NSMakeRange(_editedRange.location, (NSUInteger)(oldLength > 0 ? oldLength : 0));
    NSUInteger newLoc;
    NSUInteger newLen;
    if (!forEditingTextSelection) {
        NSUInteger oldEnd = _editedRange.location + (NSUInteger)(oldLength > 0 ? oldLength : 0);
        if (delta == 0 || input.location < oldEnd) return nil;
        newLoc = input.location + (NSInteger)delta;
        newLen = input.length;
    } else {
        if (input.location + input.length <= _editedRange.location &&
            !_uif_ranges_equal(input, oldEdited))
            return nil;
        newLen = 0;
        newLoc = _editedRange.location + _editedRange.length;
    }
    if (newLoc != NSNotFound) {
        NSString *str = [_attributedString string];
        NSUInteger len = [str length];
        NSUInteger loc = newLoc;
        if (loc != 0 && loc < len - 1) {
            NSRange cluster = [str rangeOfComposedCharacterSequenceAtIndex:loc];
            if (cluster.location < loc && loc < NSMaxRange(cluster)) {
                if (newLen != 0)
                    newLen = (NSUInteger)((NSInteger)(loc + newLen) - (NSInteger)cluster.location);
                loc = cluster.location;
            } else if ([str characterAtIndex:loc] == '\n' && [str characterAtIndex:loc - 1] == '\r') {
                loc++;
                if (newLen != 0)
                    newLen = (NSUInteger)((NSInteger)(loc + newLen) - (NSInteger)loc);
            }
        }
        if (newLen != 0) {
            NSInteger endPos = (NSInteger)loc + (NSInteger)newLen;
            if (endPos > 1 && (NSUInteger)endPos < len) {
                NSRange cluster = [str rangeOfComposedCharacterSequenceAtIndex:(NSUInteger)endPos];
                if (cluster.location < (NSUInteger)endPos) {
                    newLen = cluster.length - newLen + cluster.location;
                } else if ([str characterAtIndex:(NSUInteger)endPos] == '\n' &&
                           [str characterAtIndex:(NSUInteger)endPos - 1] == '\r') {
                    newLen++;
                }
            }
        }
        if (loc != NSNotFound)
            return [[NSCountableTextRange alloc] initWithRange:NSMakeRange(loc, newLen)];
    }
    return nil;
}

- (void)_uif_appendPendingElementsForRange:(NSRange)span string:(NSString *)str toArray:(NSMutableArray *)array {
    NSUInteger len = [str length];
    if (len == 0 || span.length == 0) return;
    NSAttributedString *attr = [self attributedString];
    NSUInteger pos = span.location;
    NSUInteger limit = span.location + span.length;
    if (limit > len) limit = len;
    SEL embedSel = sel_registerName("embeddingType");
    while (pos < limit) {
        NSUInteger start = 0, end = 0, contentsEnd = 0;
        _uif_paragraph_bounds(str, pos, &start, &end, &contentsEnd);
        if (start < pos) start = pos;
        if (end <= start) break;
        NSUInteger segStart = start;
        BOOL hadInline = NO;
        for (NSUInteger i = start; i < end; i++) {
            id attachment = nil;
            if (i < [attr length])
                attachment = [attr attribute:@"NSAttachment" atIndex:i effectiveRange:NULL];
            BOOL inlineAttachment = NO;
            if (attachment != nil && [attachment respondsToSelector:embedSel]) {
                NSInteger et = ((NSInteger (*)(id, SEL))objc_msgSend)(attachment, embedSel);
                if (et == 1) inlineAttachment = YES;
            }
            if (!inlineAttachment) continue;
            hadInline = YES;
            if (i > segStart) {
                _UIFPendingElement *pending = [[_UIFPendingElement alloc] init];
                pending.range = NSMakeRange(segStart, i - segStart);
                pending.contentRange = pending.range;
                pending.separatorRange = NSMakeRange(i, 0);
                pending.hasMetadata = YES;
                pending.isBeginning = (segStart == start);
                pending.isEnd = NO;
                pending.coalescing = -1;
                pending.containsAttachment = YES;
                [array addObject:pending];
            }
            _UIFPendingElement *pending = [[_UIFPendingElement alloc] init];
            pending.range = NSMakeRange(i, 1);
            pending.contentRange = pending.range;
            pending.separatorRange = NSMakeRange(i + 1, 0);
            pending.hasMetadata = YES;
            pending.isBeginning = (i == start);
            pending.isEnd = (i + 1 >= len);
            pending.coalescing = 0;
            pending.containsAttachment = YES;
            [array addObject:pending];
            segStart = i + 1;
        }
        if (!hadInline) segStart = start;
        if (segStart < end) {
            _UIFPendingElement *pending = [[_UIFPendingElement alloc] init];
            pending.range = NSMakeRange(segStart, end - segStart);
            NSUInteger cEnd = contentsEnd;
            if (cEnd < segStart) cEnd = segStart;
            if (cEnd > end) cEnd = end;
            pending.contentRange = NSMakeRange(segStart, cEnd - segStart);
            pending.separatorRange = NSMakeRange(cEnd, end - cEnd);
            pending.hasMetadata = YES;
            pending.isBeginning = (segStart == start);
            pending.isEnd = (end > cEnd) || (end >= len);
            pending.coalescing = -1;
            BOOL hasAtt = NO;
            for (NSUInteger j = segStart; j < end && j < [attr length]; j++) {
                if ([attr attribute:@"NSAttachment" atIndex:j effectiveRange:NULL] != nil) {
                    hasAtt = YES;
                    break;
                }
            }
            pending.containsAttachment = hasAtt;
            [array addObject:pending];
        }
        pos = end;
    }
}

- (void)_uif_buildCacheIfNeeded {
    if (_elementsBuilt) return;
    _elementsBuilt = YES;
    [_elements removeAllObjects];
    NSString *str = [[self attributedString] string];
    NSUInteger len = [str length];
    if (len > 0) {
        [self _uif_appendPendingElementsForRange:NSMakeRange(0, len) string:str toArray:_elements];
    }
}

- (NSUInteger)_uif_paragraphIndexContainingOffset:(NSUInteger)offset {
    NSInteger low = 0;
    NSInteger high = (NSInteger)_elements.count - 1;
    while (low <= high) {
        NSInteger mid = low + (high - low) / 2;
        NSRange r = _uif_element_range([_elements objectAtIndex:(NSUInteger)mid]);
        if (r.location == NSNotFound) {
            high = mid - 1;
            continue;
        }
        if (offset < r.location) {
            high = mid - 1;
        } else if (offset >= NSMaxRange(r)) {
            low = mid + 1;
        } else {
            return (NSUInteger)mid;
        }
    }
    return NSNotFound;
}

- (NSTextElement *)_uif_materializeElementAtIndex:(NSUInteger)index {
    id existing = [_elements objectAtIndex:index];
    if (![existing isKindOfClass:[_UIFPendingElement class]]) {
        return (NSTextElement *)existing;
    }
    NSRange range = ((_UIFPendingElement *)existing).range;
    NSString *str = [[self attributedString] string];
    NSUInteger len = [str length];
    if (NSMaxRange(range) > len) {
        NSUInteger s = range.location <= len ? range.location : len;
        range = NSMakeRange(s, len - s);
    }
    id delegate = [self delegate];
    NSTextElement *element = nil;
    BOOL fromParagraphDelegate = NO;
    SEL elemSel = sel_registerName("textContentManager:textElementAtLocation:");
    if (delegate && [delegate respondsToSelector:elemSel] && range.length > 0) {
        id loc = [[NSCountableTextLocation alloc] initWithIndex:range.location];
        element = ((id (*)(id, SEL, id, id))objc_msgSend)(delegate, elemSel, self, loc);
    }
    if (element == nil) {
        SEL paraSel = sel_registerName("textContentStorage:textParagraphWithRange:");
        if (delegate && [delegate respondsToSelector:paraSel]) {
            element = ((id (*)(id, SEL, id, NSRange))objc_msgSend)(delegate, paraSel, self, range);
            if (element != nil) fromParagraphDelegate = YES;
        }
        if (element == nil) {
            NSAttributedString *attr = [self attributedString];
            if (_copiesContentsInTextParagraphs) {
                NSAttributedString *sub = [attr attributedSubstringFromRange:range];
                element = [[NSTextParagraph alloc] initWithAttributedString:sub];
            } else {
                element = [[NSTextParagraph alloc] initWithAttributedString:attr range:range];
            }
        }
    }
    (void)fromParagraphDelegate;
    if ([element isKindOfClass:[NSTextElement class]]) {
        [element setTextContentManager:self];
        [element setElementRange:[[NSCountableTextRange alloc] initWithRange:range]];
    }
    if ([element isKindOfClass:[NSTextParagraph class]]) {
        NSTextParagraph *paragraph = (NSTextParagraph *)element;
        _UIFPendingElement *pending = (_UIFPendingElement *)existing;
        NSRange contentRange = pending.hasMetadata ? pending.contentRange : NSMakeRange(range.location, range.length);
        NSRange separatorRange = pending.hasMetadata ? pending.separatorRange : NSMakeRange(NSMaxRange(range), 0);
        BOOL isBeginning = pending.hasMetadata ? pending.isBeginning : YES;
        BOOL atEnd = pending.hasMetadata ? pending.isEnd : YES;
        if (!pending.hasMetadata) {
            NSUInteger pStart = 0, pEnd = 0, contentsEnd = 0;
            if (len > 0) {
                NSUInteger q = range.location < len ? range.location : len - 1;
                _uif_paragraph_bounds(str, q, &pStart, &pEnd, &contentsEnd);
            }
            NSUInteger sEnd = NSMaxRange(range);
            NSUInteger cEnd = contentsEnd;
            if (cEnd < range.location) cEnd = range.location;
            if (cEnd > sEnd) cEnd = sEnd;
            contentRange = NSMakeRange(range.location, cEnd - range.location);
            separatorRange = NSMakeRange(cEnd, sEnd - cEnd);
            atEnd = (sEnd > cEnd) || (sEnd >= len);
        }
        [paragraph setParagraphContentRange:[[NSCountableTextRange alloc] initWithRange:contentRange]];
        [paragraph setParagraphSeparatorRange:[[NSCountableTextRange alloc] initWithRange:separatorRange]];
        [paragraph setIsBeginningOfParagraph:isBeginning];
        [paragraph setIsEndOfParagraph:atEnd];
        if (pending.hasMetadata && pending.coalescing >= 0) {
            [paragraph setCoalescingType:(unsigned char)pending.coalescing];
        }
        BOOL hasAttachment = pending.hasMetadata ? pending.containsAttachment : NO;
        if (!pending.hasMetadata) {
            NSAttributedString *pas = [paragraph attributedString];
            if ([pas length] > 0) {
                id att = [pas attribute:@"NSAttachment" atIndex:0 effectiveRange:NULL];
                if (att) hasAttachment = YES;
            }
        }
        SEL containsSel = sel_registerName("_setContainsTextAttachments:");
        if ([paragraph respondsToSelector:containsSel])
            ((void (*)(id, SEL, BOOL))objc_msgSend)(paragraph, containsSel, hasAttachment);
    }
    if (element != nil)
        [_elements replaceObjectAtIndex:index withObject:element];
    return element;
}

- (nullable id<NSTextLocation>)enumerateTextElementsFromLocation:(nullable id<NSTextLocation>)textLocation
                                                         options:(NSTextContentManagerEnumerationOptions)options
                                                      usingBlock:(BOOL (^)(NSTextElement *element))block {
    if (!block) return nil;
    NSAttributedString *attr = [self attributedString];
    NSUInteger len = [attr length];
    if (!textLocation) {
        textLocation = [self.documentRange location];
    }
    if (!_uif_location_is_countable(textLocation)) {
        [NSException raise:NSInvalidArgumentException
                    format:@"-[%@ %@] received invalid location %@",
                           self, NSStringFromSelector(_cmd), textLocation];
        return nil;
    }
    if (len == 0) return nil;
    [self _uif_buildCacheIfNeeded];
    BOOL reverse = (options & NSTextContentManagerEnumerationOptionsReverse) != 0;
    NSUInteger limit = len;
    NSUInteger pos = uif_location_offset(textLocation);
    if (pos > limit) pos = limit;
    id delegate = [self delegate];
    SEL shouldSel = sel_registerName("textContentManager:shouldEnumerateTextElement:options:");
    BOOL hasShould = delegate && [delegate respondsToSelector:shouldSel];
    NSInteger maxUncached = self.maximumNumberOfUncachedElements;
    NSInteger budget = maxUncached > 0 ? maxUncached : -1;
    if (reverse) {
        while (pos != 0) {
            NSUInteger index = [self _uif_paragraphIndexContainingOffset:pos - 1];
            if (index == NSNotFound) {
                pos = 0;
                break;
            }
            BOOL wasPending = [[_elements objectAtIndex:index] isKindOfClass:[_UIFPendingElement class]];
            if (wasPending && budget == 0) break;
            NSTextElement *element = [self _uif_materializeElementAtIndex:index];
            if (wasPending && budget > 0) budget--;
            NSRange er = _uif_element_range(element);
            if (er.location == NSNotFound) {
                pos = 0;
                break;
            }
            pos = er.location;
            BOOL should = YES;
            if (hasShould)
                should = ((BOOL (*)(id, SEL, id, id, NSUInteger))objc_msgSend)(delegate, shouldSel, self, element, (NSUInteger)options);
            if (should) {
                if (!block(element)) {
                    return [[NSCountableTextLocation alloc] initWithIndex:pos];
                }
            }
        }
        return [[NSCountableTextLocation alloc] initWithIndex:pos];
    } else {
        while (pos != limit) {
            NSUInteger index = [self _uif_paragraphIndexContainingOffset:pos];
            if (index == NSNotFound) break;
            BOOL wasPending = [[_elements objectAtIndex:index] isKindOfClass:[_UIFPendingElement class]];
            if (wasPending && budget == 0) break;
            NSTextElement *element = [self _uif_materializeElementAtIndex:index];
            if (wasPending && budget > 0) budget--;
            NSRange er = _uif_element_range(element);
            if (er.location == NSNotFound) break;
            NSUInteger nextPos = NSMaxRange(er);
            if (nextPos <= pos) nextPos = pos + 1;
            if (nextPos > limit) nextPos = limit;
            BOOL should = YES;
            if (hasShould)
                should = ((BOOL (*)(id, SEL, id, id, NSUInteger))objc_msgSend)(delegate, shouldSel, self, element, (NSUInteger)options);
            if (should) {
                if (!block(element)) {
                    return [[NSCountableTextLocation alloc] initWithIndex:nextPos];
                }
            }
            pos = nextPos;
        }
        return [[NSCountableTextLocation alloc] initWithIndex:pos];
    }
}

- (void)_uif_updateElementsForEditRange:(NSRange)newRange delta:(NSInteger)delta {
    if (!_elementsBuilt) return;
    NSString *str = [[self attributedString] string];
    NSUInteger newLen = [str length];
    NSRange edited = newRange;
    if (edited.location > newLen) edited.location = newLen;
    if (NSMaxRange(edited) > newLen) edited.length = newLen - edited.location;
    NSUInteger newStart = 0, newEnd = 0;
    _uif_paragraph_span_for_range(str, edited, &newStart, &newEnd);
    NSInteger oldEndSigned = (NSInteger)newEnd - delta;
    if (oldEndSigned < 0) oldEndSigned = 0;
    NSUInteger oldStart = newStart;
    NSUInteger oldEnd = (NSUInteger)oldEndSigned;
    NSMutableIndexSet *selected = [[NSMutableIndexSet alloc] init];
    NSUInteger count = _elements.count;
    for (NSUInteger i = 0; i < count; i++) {
        NSRange r = _uif_element_range([_elements objectAtIndex:i]);
        if (r.location == NSNotFound) continue;
        if (NSMaxRange(r) > oldStart && r.location < oldEnd) {
            [selected addIndex:i];
        } else if (oldStart == oldEnd && r.location <= oldStart && oldStart < NSMaxRange(r)) {
            [selected addIndex:i];
        }
    }
    NSUInteger insertionIndex;
    NSUInteger removeCount = 0;
    NSUInteger expandedStart = newStart;
    NSUInteger expandedEnd = newEnd;
    if (selected.count > 0) {
        insertionIndex = selected.firstIndex;
        NSUInteger lastIndex = selected.lastIndex;
        removeCount = lastIndex - insertionIndex + 1;
        NSRange firstRange = _uif_element_range([_elements objectAtIndex:insertionIndex]);
        NSRange lastRange = _uif_element_range([_elements objectAtIndex:lastIndex]);
        if (firstRange.location < expandedStart) expandedStart = firstRange.location;
        NSInteger mappedEnd = (NSInteger)NSMaxRange(lastRange) + delta;
        if (mappedEnd < 0) mappedEnd = 0;
        if ((NSUInteger)mappedEnd > expandedEnd) expandedEnd = (NSUInteger)mappedEnd;
        [_elements removeObjectsInRange:NSMakeRange(insertionIndex, removeCount)];
    } else {
        insertionIndex = 0;
        NSUInteger c = _elements.count;
        while (insertionIndex < c) {
            NSRange r = _uif_element_range([_elements objectAtIndex:insertionIndex]);
            if (r.location != NSNotFound && r.location >= newStart) break;
            insertionIndex++;
        }
    }
    if (expandedEnd > newLen) expandedEnd = newLen;
    if (expandedEnd < expandedStart) expandedEnd = expandedStart;
    NSMutableArray *newPending = [[NSMutableArray alloc] init];
    [self _uif_appendPendingElementsForRange:NSMakeRange(expandedStart, expandedEnd - expandedStart) string:str toArray:newPending];
    if (newPending.count > 0) {
        NSIndexSet *idx = [NSIndexSet indexSetWithIndexesInRange:NSMakeRange(insertionIndex, newPending.count)];
        [_elements insertObjects:newPending atIndexes:idx];
    }
    NSUInteger shiftStart = insertionIndex + newPending.count;
    if (delta != 0) {
        for (NSUInteger i = shiftStart; i < _elements.count; i++) {
            _uif_shift_element([_elements objectAtIndex:i], delta);
        }
    }
}

- (void)beginEditingTransaction {
    [self setPrimaryTextLayoutManager:nil];
}

- (void)endEditingTransaction {
    [self synchronizeTextLayoutManagers:nil];
}

- (void)performEditingTransactionForTextStorage:(NSTextStorage *)textStorage usingBlock:(void (^)(void))block {
    (void)textStorage;
    [self beginEditingTransaction];
    if (block) block();
    [self endEditingTransaction];
}

- (void)performEditingTransactionForTextStorage:(NSTextStorage *)textStorage withBlock:(void (^)(void))block {
    [self performEditingTransactionForTextStorage:textStorage usingBlock:block];
}

- (void)processEditingForTextStorage:(NSTextStorage *)textStorage
                              edited:(NSTextStorageEditActions)editedMask
                               range:(NSRange)newCharRange
                      changeInLength:(NSInteger)delta
                    invalidatedRange:(NSRange)invalidatedCharRange {
    (void)textStorage;
    NSRange oldRange = newCharRange;
    NSInteger oldLen = (NSInteger)newCharRange.length - delta;
    if (oldLen < 0) oldLen = 0;
    oldRange.length = (NSUInteger)oldLen;
    @synchronized (self) {
        [self _uif_updateElementsForEditRange:newCharRange delta:delta];
        if (_editedRange.location == NSNotFound) {
            _editedRange = newCharRange;
            _editedDelta = delta;
            _editedMask = editedMask;
        } else {
            NSUInteger newLoc = _editedRange.location < newCharRange.location ? _editedRange.location : newCharRange.location;
            NSInteger e1 = (NSInteger)newCharRange.location + (NSInteger)newCharRange.length - delta;
            NSInteger e2 = (NSInteger)NSMaxRange(_editedRange) - _editedDelta;
            if (e1 < e2) e1 = e2;
            NSUInteger newLength = (NSUInteger)(delta - (NSInteger)newLoc + e1);
            _editedRange = NSMakeRange(newLoc, newLength);
            _editedDelta += delta;
            _editedMask |= editedMask;
        }
        if (_invalidatedRange.location == NSNotFound) {
            _invalidatedRange = invalidatedCharRange;
        } else {
            NSRange r1 = _editedRange;
            NSRange r2 = _uif_union_range(r1, invalidatedCharRange);
            _invalidatedRange = _uif_union_range(_invalidatedRange, r2);
        }
        if (delta != 0) _documentRangeCache = nil;
    }
    NSTextRange *oldR = [[NSCountableTextRange alloc] initWithRange:oldRange];
    NSTextRange *newR = [[NSCountableTextRange alloc] initWithRange:newCharRange];
    [self recordEditActionInRange:oldR newTextRange:newR];
}

- (void)synchronizeTextLayoutManagers:(nullable void (^)(NSError * _Nullable error))completionHandler {
    @synchronized (self) {
        [super synchronizeTextLayoutManagers:completionHandler];
        if (![self _supportsTextAttributesInRange:_invalidatedRange]) {
            [[NSNotificationCenter defaultCenter]
                postNotificationName:NSTextContentStorageUnsupportedAttributeAddedNotification
                              object:self];
        }
        if (!_notifyingToFixSelection && _editedRange.location != NSNotFound) {
            _notifyingToFixSelection = YES;
            if ((_editedMask & NSTextStorageEditedAttributes) != 0) {
                for (id manager in [self textLayoutManagers]) {
                    SEL sel = sel_registerName("_fixSelectionAfterChangeInCharacterRange:changeInLength:");
                    if ([manager respondsToSelector:sel])
                        ((void (*)(id, SEL, NSRange, NSInteger))objc_msgSend)(manager, sel, _editedRange, _editedDelta);
                }
            }
            _notifyingToFixSelection = NO;
            _invalidatedRange = NSMakeRange(NSNotFound, 0);
            _editedRange = NSMakeRange(NSNotFound, 0);
            _editedDelta = 0;
            _editedMask = 0;
        }
    }
}

- (void)synchronizeToBackingStore:(nullable void (^)(NSError * _Nullable error))completionHandler {
    (void)completionHandler;
    @synchronized (self) {
        if (_textStorage == nil) {
            NSMutableAttributedString *mutable = [[NSMutableAttributedString alloc] init];
            if (_modifiedRange.location != NSNotFound && _modifiedRange.length > 0) {
                NSString *str = [[self attributedString] string];
                NSRange r = _modifiedRange;
                if (r.location <= [str length] && NSMaxRange(r) <= [str length]) {
                    NSString *sub = [str substringWithRange:r];
                    if (_modifiedDocumentLengthDelta > 0)
                        sub = [sub stringByPaddingToLength:(NSUInteger)_modifiedDocumentLengthDelta withString:@" " startingAtIndex:0];
                    else if (_modifiedDocumentLengthDelta < 0) {
                        NSInteger newLen = (NSInteger)sub.length + _modifiedDocumentLengthDelta;
                        if (newLen < 0) newLen = 0;
                        sub = [sub substringToIndex:(NSUInteger)newLen];
                    }
                    [mutable replaceCharactersInRange:NSMakeRange(0, 0) withString:sub ?: @""];
                }
            }
            [self setAttributedString:mutable];
        }
        _modifiedRange = NSMakeRange(NSNotFound, 0);
        _modifiedDocumentLengthDelta = 0;
    }
}

- (void)replaceContentsInRange:(NSTextRange *)range withTextElements:(nullable NSArray *)textElements {
    (void)textElements;
    if (range != nil) {
        NSRange r = _uif_nsrange_for_range(range);
        NSString *str = [[self attributedString] string];
        if (r.length == 0 && r.location >= [str length] && [str length] > 0) {
            [NSException raise:NSRangeException
                        format:@"*** -[%@ _getBlockStart:end:contentsEnd:forRange:stopAtLineSeparators:]: Range {%lu, 1} out of bounds; string length %lu",
                               NSStringFromClass([str class]), (unsigned long)r.location, (unsigned long)[str length]];
        }
    }
}

@end

/* ========================================================================= */
/* NSTextSelection                                                           */
/* ========================================================================= */

@implementation NSTextSelection {
    NSDictionary *_typingAttributes;
    BOOL _transient;
    BOOL _logical;
    NSArray *_textRanges;
    NSTextSelectionGranularity _granularity;
    NSTextSelectionAffinity _affinity;
    CGFloat _anchorPositionOffset;
    id<NSTextLocation> _secondarySelectionLocation;
    id<NSTextLocation> _selectionAnchorLocation;
}

@synthesize typingAttributes = _typingAttributes;
@synthesize transient = _transient;
@synthesize logical = _logical;
@synthesize textRanges = _textRanges;
@synthesize granularity = _granularity;
@synthesize affinity = _affinity;
@synthesize anchorPositionOffset = _anchorPositionOffset;
@synthesize secondarySelectionLocation = _secondarySelectionLocation;
@synthesize selectionAnchorLocation = _selectionAnchorLocation;

+ (BOOL)supportsSecureCoding {
    return YES;
}

+ (NSString *)descriptionForGranularity:(NSTextSelectionGranularity)granularity {
    switch (granularity) {
        case NSTextSelectionGranularityCharacter: return @"character";
        case NSTextSelectionGranularityWord: return @"word";
        case NSTextSelectionGranularityParagraph: return @"paragraph";
        case NSTextSelectionGranularityLine: return @"line";
        case NSTextSelectionGranularitySentence: return @"sentence";
        default: return @"unknown";
    }
}

+ (NSString *)descriptionForAffinity:(NSTextSelectionAffinity)affinity {
    if (affinity == NSTextSelectionAffinityUpstream) return @"upstream";
    if (affinity == NSTextSelectionAffinityDownstream) return @"downstream";
    return @"unknown";
}

- (instancetype)initWithRanges:(NSArray *)textRanges
                      affinity:(NSTextSelectionAffinity)affinity
                   granularity:(NSTextSelectionGranularity)granularity {
    self = [super init];
    if (!self) return nil;
    _textRanges = [textRanges copy];
    _granularity = granularity;
    _affinity = affinity;
    return self;
}

- (instancetype)initWithRange:(NSTextRange *)range
                     affinity:(NSTextSelectionAffinity)affinity
                  granularity:(NSTextSelectionGranularity)granularity {
    return [self initWithRanges:@[range] affinity:affinity granularity:granularity];
}

- (instancetype)initWithLocation:(id<NSTextLocation>)location
                        affinity:(NSTextSelectionAffinity)affinity {
    NSTextRange *range = [[NSTextRange alloc] initWithLocation:location];
    return [self initWithRange:range affinity:affinity granularity:NSTextSelectionGranularityCharacter];
}

- (nullable instancetype)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (!self) return nil;
    if ([coder allowsKeyedCoding]) {
        NSInteger flags = [coder decodeIntegerForKey:@"NS.flags"];
        id ranges = nil;
        SEL decodeClassSel = sel_registerName("decodeObjectOfClass:forKey:");
        if ([coder respondsToSelector:decodeClassSel]) {
            id decoded = ((id (*)(id, SEL, Class, id))objc_msgSend)(coder, decodeClassSel,
                                                                   [NSTextRange class], @"NS.textRanges");
            if (decoded != nil) {
                ranges = [decoded isKindOfClass:[NSArray class]] ? decoded : @[decoded];
            }
        }
        if (ranges == nil) ranges = [coder decodeObjectForKey:@"NS.textRanges"];
        if ([ranges isKindOfClass:[NSArray class]]) _textRanges = [ranges copy];
        else if (ranges != nil) _textRanges = @[ranges];
        _granularity = (NSTextSelectionGranularity)[coder decodeIntegerForKey:@"NS.granularity"];
        _anchorPositionOffset = (CGFloat)[coder decodeDoubleForKey:@"NS.anchorPositionOffset"];
        _secondarySelectionLocation = [coder decodeObjectForKey:@"NS.secondarySelectionLocation"];
        _affinity = (NSTextSelectionAffinity)(flags & 0xf);
        _transient = (flags & 0x100) != 0;
        _logical = (flags & 0x200) != 0;
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if (![coder allowsKeyedCoding]) return;
    NSInteger flags = (NSInteger)_affinity & 0xf;
    if (_transient) flags |= 0x100;
    if (_logical) flags |= 0x200;
    [coder encodeInteger:flags forKey:@"NS.flags"];
    [coder encodeObject:_textRanges forKey:@"NS.textRanges"];
    [coder encodeInteger:_granularity forKey:@"NS.granularity"];
    [coder encodeDouble:_anchorPositionOffset forKey:@"NS.anchorPositionOffset"];
    [coder encodeObject:_secondarySelectionLocation forKey:@"NS.secondarySelectionLocation"];
}

- (NSDictionary *)typingAttributes {
    return _typingAttributes;
}

- (void)setTypingAttributes:(nullable NSDictionary *)typingAttributes {
    @synchronized (self) {
        _typingAttributes = typingAttributes ? [[NSDictionary alloc] initWithDictionary:typingAttributes] : [[NSDictionary alloc] init];
    }
}

- (void)setTransient:(BOOL)transient {
    _transient = transient;
}

- (BOOL)_containsLocation:(id<NSTextLocation>)location rangeIndex:(nullable NSUInteger *)rangeIndex {
    NSArray *ranges = self.textRanges;
    if (rangeIndex) *rangeIndex = NSNotFound;
    if (ranges.firstObject && [(NSTextRange *)ranges.firstObject isEmpty]) return NO;
    NSUInteger count = ranges.count;
    if (count == 0) return NO;
    for (NSUInteger i = 0; i < count; i++) {
        NSTextRange *range = [ranges objectAtIndex:i];
        if ([location compare:range.endLocation] == NSOrderedAscending) {
            if (rangeIndex) *rangeIndex = i;
            return [range.location compare:location] != NSOrderedDescending;
        }
    }
    return NO;
}

- (nullable NSTextRange *)textRangeContainingLocation:(id<NSTextLocation>)location {
    NSUInteger index = NSNotFound;
    if (![self _containsLocation:location rangeIndex:&index]) return nil;
    if (index >= self.textRanges.count) return nil;
    return [self.textRanges objectAtIndex:index];
}

- (BOOL)containsLocation:(id<NSTextLocation>)location {
    return [self textRangeContainingLocation:location] != nil;
}

- (NSTextSelection *)textSelectionWithTextRanges:(NSArray *)textRanges {
    if ([textRanges isEqualToArray:self.textRanges]) return self;
    NSTextSelection *copy = [[NSTextSelection alloc] initWithRanges:textRanges
                                                            affinity:self.affinity
                                                         granularity:self.granularity];
    copy.logical = self.isLogical;
    copy.secondarySelectionLocation = self.secondarySelectionLocation;
    copy.typingAttributes = self.typingAttributes;
    copy.selectionAnchorLocation = self.selectionAnchorLocation;
    return copy;
}

- (BOOL)isEqualToTextSelection:(NSTextSelection *)textSelection {
    if (self == textSelection) return YES;
    if (![self.textRanges isEqualToArray:textSelection.textRanges]) return NO;
    if (_granularity != textSelection.granularity) return NO;
    if (_affinity != textSelection.affinity) return NO;
    if (_transient != textSelection.isTransient) return NO;
    if (_logical != textSelection.isLogical) return NO;
    if (_anchorPositionOffset != textSelection.anchorPositionOffset) return NO;
    if (_secondarySelectionLocation != textSelection.secondarySelectionLocation) {
        if (![_secondarySelectionLocation isEqual:textSelection.secondarySelectionLocation]) return NO;
    }
    if (_typingAttributes != textSelection.typingAttributes) {
        if (![_typingAttributes isEqualToDictionary:textSelection.typingAttributes]) return NO;
    }
    if (_selectionAnchorLocation != textSelection.selectionAnchorLocation) {
        if (![_selectionAnchorLocation isEqual:textSelection.selectionAnchorLocation]) return NO;
    }
    return YES;
}

- (BOOL)isEqual:(id)object {
    if (self == object) return YES;
    if (![object isKindOfClass:[NSTextSelection class]]) return NO;
    return [self isEqualToTextSelection:(NSTextSelection *)object];
}

- (NSUInteger)hash {
    return [_textRanges hash] + [_secondarySelectionLocation hash] + [_typingAttributes hash] +
           [_selectionAnchorLocation hash] + (NSUInteger)_affinity + (NSUInteger)_granularity;
}

- (NSString *)description {
    NSString *extra = @"";
    if (_transient) extra = [extra stringByAppendingString:@", transient"];
    if (_anchorPositionOffset != 0.0)
        extra = [extra stringByAppendingFormat:@", anchor position offset=%f", _anchorPositionOffset];
    if (_selectionAnchorLocation != nil)
        extra = [extra stringByAppendingFormat:@", anchor location %@", _selectionAnchorLocation];
    return [NSString stringWithFormat:@"%@:<%p> granularity=%@, affinity=%@%@, textRanges=%@",
            NSStringFromClass([self class]), self,
            [[self class] descriptionForGranularity:_granularity],
            [[self class] descriptionForAffinity:_affinity],
            extra, _textRanges];
}

@end

/* ========================================================================= */
/* NSTextLineFragment                                                        */
/* ========================================================================= */

@implementation NSTextLineFragment {
    NSAttributedString *_attributedString;
    NSRange _characterRange;
    NSRect _typographicBounds;
    NSPoint _glyphOrigin;
    NSRect _typographicUsedBounds;
    NSRect _imageBounds;
    NSPoint _cachedPoint;
    NSInteger _cachedIndex;
    CGFloat _cachedFraction;
    BOOL _hasCachedPoint;
    CGGlyph *_glyphs;
    CGSize *_advances;
    NSUInteger _glyphCount;
    NSUInteger _elasticCount;
    id _font;
    void *_lineRef;
    NSString *_lineBadge;
    BOOL _rendersTextCorrectionMarkers;
    BOOL _isHyphenated;
    BOOL _isTruncated;
    BOOL _isExtra;
    CGFloat _padding;
    __weak NSTextLayoutFragment *_textLayoutFragment;
    id _renderingAttributesProvider;
    void *_applicationFrameworkContext;
}

@synthesize attributedString  = _attributedString;
@synthesize characterRange    = _characterRange;
@synthesize typographicBounds = _typographicBounds;
@synthesize glyphOrigin       = _glyphOrigin;

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (instancetype)initWithAttributedString:(NSAttributedString *)attributedString range:(NSRange)range {
    if ([attributedString length] < range.location + range.length) {
        [NSException raise:NSRangeException
                    format:@"The range is out side of the attributed string length."];
        return nil;
    }
    self = [super init];
    if (!self) return nil;
    _attributedString = [attributedString copy];
    _characterRange = range;
    _rendersTextCorrectionMarkers = YES;
    _padding = 0.0;
    [self invalidateCache];
    return self;
}

- (instancetype)initWithString:(NSString *)string
                    attributes:(NSDictionary *)attributes
                         range:(NSRange)range {
    NSAttributedString *as = [[NSAttributedString alloc] initWithString:(string ?: @"")
                                                             attributes:attributes];
    return [self initWithAttributedString:as range:range];
}

- (void)dealloc {
    if (_glyphs) free(_glyphs);
    if (_advances) free(_advances);
    if (_lineRef) CFRelease(_lineRef);
}

- (nullable instancetype)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (!self) return nil;
    if ([coder allowsKeyedCoding]) {
        id obj = nil;
        SEL decodeClassSel = sel_registerName("decodeObjectOfClass:forKey:");
        if ([coder respondsToSelector:decodeClassSel]) {
            obj = ((id (*)(id, SEL, Class, id))objc_msgSend)(coder, decodeClassSel,
                                                             [NSAttributedString class], @"NS.attributedString");
        }
        if (obj == nil) obj = [coder decodeObjectForKey:@"NS.attributedString"];
        _attributedString = [obj isKindOfClass:[NSAttributedString class]] ? [obj copy] : nil;
        id rv = nil;
        if ([coder respondsToSelector:decodeClassSel]) {
            rv = ((id (*)(id, SEL, Class, id))objc_msgSend)(coder, decodeClassSel,
                                                            [NSValue class], @"NS.range");
        }
        if (rv == nil) rv = [coder decodeObjectForKey:@"NS.range"];
        if ([rv isKindOfClass:[NSValue class]]) _characterRange = [(NSValue *)rv rangeValue];
        _rendersTextCorrectionMarkers = YES;
        [self invalidateCache];
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if (![coder allowsKeyedCoding]) return;
    [coder encodeObject:_attributedString forKey:@"NS.attributedString"];
    [coder encodeObject:[NSValue valueWithRange:_characterRange] forKey:@"NS.range"];
}

- (NSString *)description {
    NSString *substring = @"";
    if (_attributedString != nil) {
        NSString *str = [_attributedString string];
        if (NSMaxRange(_characterRange) <= [str length])
            substring = [str substringWithRange:_characterRange];
    }
    return [NSString stringWithFormat:@"<%@: %p \"%@\">", NSStringFromClass([self class]), self, substring];
}

- (BOOL)isEqualToTextLineFragment:(NSTextLineFragment *)other {
    if (self == other) return YES;
    if (![other isKindOfClass:[NSTextLineFragment class]]) return NO;
    return _characterRange.location == other.characterRange.location &&
           _characterRange.length == other.characterRange.length &&
           [_attributedString isEqual:other.attributedString];
}

- (void)invalidateCache {
    @synchronized (self) {
        _typographicUsedBounds = NSZeroRect;
        _imageBounds = CGRectNull;
        _hasCachedPoint = NO;
        _cachedIndex = 0;
        _cachedFraction = 0.0;
    }
}

- (void)setTypographicBounds:(NSRect)bounds {
    @synchronized (self) {
        _typographicBounds = bounds;
        _typographicUsedBounds = NSZeroRect;
        _imageBounds = CGRectNull;
        _hasCachedPoint = NO;
    }
}

- (void)setGlyphOrigin:(NSPoint)origin {
    @synchronized (self) {
        _glyphOrigin = origin;
        _typographicUsedBounds = NSZeroRect;
        _imageBounds = CGRectNull;
        _hasCachedPoint = NO;
    }
}

static void uif_enumerate_fonts_for_range(NSAttributedString *as, NSRange range,
                                         void (^block)(CTFontRef font)) {
    if (as == nil) {
        CTFontRef def = CTFontCreateWithName(CFSTR(".AppleSystemUIFont"), 12.0, NULL);
        if (def) block(def);
        return;
    }
    [as enumerateAttribute:@"NSFont"
                   inRange:range
                   options:0x100000
                usingBlock:^(id value, NSRange effectiveRange, BOOL *stop) {
        (void)effectiveRange;
        (void)stop;
        if (value != nil) {
            block((CTFontRef)value);
        } else {
            CTFontRef def = CTFontCreateWithName(CFSTR(".AppleSystemUIFont"), 12.0, NULL);
            if (def) block(def);
        }
    }];
}

typedef void (*UIFLanguageAwareOutsetsFn)(CTFontRef, CGFloat *, CGFloat *, CGFloat *, CGFloat *);

static UIFLanguageAwareOutsetsFn uif_language_aware_outsets_fn(void) {
    static UIFLanguageAwareOutsetsFn fn = NULL;
    static BOOL tried = NO;
    if (!tried) {
        tried = YES;
        fn = (UIFLanguageAwareOutsetsFn)dlsym(RTLD_DEFAULT, "CTFontGetLanguageAwareOutsets");
    }
    return fn;
}

- (CGRect)imageBounds {
    @synchronized (self) {
        if (!CGRectIsNull(_imageBounds)) return _imageBounds;
        CGRect rect = CGRectZero;
        if (_lineRef == NULL) {
            if (_font != NULL) {
                CGRect fontBBox = CTFontGetBoundingBox((CTFontRef)_font);
                CGPoint position = CGPointZero;
                for (NSUInteger i = 0; i < _glyphCount; i++) {
                    if (_glyphs != NULL && (short)_glyphs[i] != -1) {
                        CGRect glyphRect = CGRectOffset(fontBBox, position.x, position.y);
                        if (i == 0) {
                            rect = glyphRect;
                        } else {
                            rect = CGRectUnion(rect, glyphRect);
                        }
                        if (_advances != NULL) {
                            position.x += _advances[i].width;
                            position.y += _advances[i].height;
                        }
                    }
                }
            }
        } else {
            CFArrayRef runs = CTLineGetGlyphRuns((CTLineRef)_lineRef);
            if (runs != NULL) {
                CFIndex runCount = CFArrayGetCount(runs);
                for (CFIndex i = 0; i < runCount; i++) {
                    CTRunRef run = (CTRunRef)(uintptr_t)CFArrayGetValueAtIndex(runs, i);
                    CTFontRef runFont = CTRunGetFont(run);
                    if (runFont != NULL) {
                        CGRect fontBBox = CTFontGetBoundingBox(runFont);
                        rect = CGRectUnion(rect, fontBBox);
                    }
                }
            }
            CGFloat ascent = 0.0, descent = 0.0;
            CGFloat lineWidth = (CGFloat)CTLineGetTypographicBounds((CTLineRef)_lineRef,
                                                                   &ascent, &descent, NULL);
            CGFloat minY = CGRectGetMinY(rect);
            CGFloat maxY = CGRectGetMaxY(rect);
            CGFloat minX = CGRectGetMinX(rect);
            CGFloat maxX = CGRectGetMaxX(rect);
            if (maxY <= ascent) maxY = ascent;
            CGFloat descentExtent = -minY;
            if (descentExtent <= descent) descentExtent = descent;
            CGFloat newMinY = -descentExtent;
            CGFloat newWidth = (lineWidth - minX) + maxX;
            CGFloat newHeight = maxY + descentExtent;
            rect = CGRectMake(minX, newMinY, newWidth, newHeight);
        }
        CGAffineTransform transform = CGAffineTransformIdentity;
        transform = CGAffineTransformTranslate(transform,
                                               _glyphOrigin.x + _typographicBounds.origin.x,
                                               _glyphOrigin.y + _typographicBounds.origin.y);
        transform = CGAffineTransformScale(transform, 1.0, -1.0);
        rect = CGRectIntegral(CGRectApplyAffineTransform(rect, transform));
        _imageBounds = rect;
        return rect;
    }
}

- (CGRect)boundsWithType:(NSInteger)type options:(NSInteger)options {
    (void)options;
    if (type == 2) return [self imageBounds];
    NSRect bounds = _typographicBounds;
    if (type == 0) {
        __block CGFloat minY = bounds.origin.y;
        __block CGFloat maxY = bounds.origin.y + bounds.size.height;
        uif_enumerate_fonts_for_range(_attributedString, _characterRange, ^(CTFontRef font) {
            CGRect bbox = CTFontGetBoundingBox(font);
            if (bbox.origin.y < minY) minY = bbox.origin.y;
            CGFloat top = bbox.origin.y + bbox.size.height;
            if (top > maxY) maxY = top;
        });
        return NSMakeRect(bounds.origin.x, minY, bounds.size.width, maxY - minY);
    }
    if (type == 1) {
        __block CGFloat bottom = 0.0;
        __block CGFloat top = 0.0;
        UIFLanguageAwareOutsetsFn fn = uif_language_aware_outsets_fn();
        if (fn != NULL) {
            uif_enumerate_fonts_for_range(_attributedString, _characterRange, ^(CTFontRef font) {
                CGFloat ascentOutset = 0.0, leadingOutset = 0.0;
                fn(font, NULL, &ascentOutset, NULL, &leadingOutset);
                if (ascentOutset > bottom) bottom = ascentOutset;
                if (leadingOutset > top) top = leadingOutset;
            });
        }
        return NSMakeRect(bounds.origin.x, bounds.origin.y - bottom,
                          bounds.size.width, bounds.size.height + bottom + top);
    }
    return bounds;
}

- (NSRect)typographicUsedBounds {
    return _typographicBounds;
}

- (nullable NSString *)lineBadge {
    return _lineBadge;
}

- (void)setLineBadge:(nullable NSString *)badge {
    _lineBadge = [badge copy];
}

- (BOOL)rendersTextCorrectionMarkers { return _rendersTextCorrectionMarkers; }
- (BOOL)isHyphenated { return _isHyphenated; }
- (BOOL)isTruncated { return _isTruncated; }
- (BOOL)isExtra { return _isExtra; }
- (CGFloat)padding { return _padding; }
- (void)setPadding:(CGFloat)padding { _padding = padding; }
- (nullable NSTextLayoutFragment *)textLayoutFragment { return _textLayoutFragment; }
- (void *)applicationFrameworkContext { return _applicationFrameworkContext; }
- (void)setApplicationFrameworkContext:(void *)context { _applicationFrameworkContext = context; }
- (nullable id)_renderingAttributeOverridesProvider { return _renderingAttributesProvider; }
- (void)set_renderingAttributeOverridesProvider:(nullable id)provider { _renderingAttributesProvider = provider; }
- (nullable id)renderingAttributesProvider { return _renderingAttributesProvider; }
- (void)setRenderingAttributesProvider:(nullable id)provider { _renderingAttributesProvider = provider; }

- (void)setIsHyphenated:(BOOL)flag { _isHyphenated = flag; }
- (void)setIsTruncated:(BOOL)flag { _isTruncated = flag; }
- (void)setIsExtra:(BOOL)flag { _isExtra = flag; }
- (void)setRendersTextCorrectionMarkers:(BOOL)flag { _rendersTextCorrectionMarkers = flag; }

- (void)setTextLayoutFragment:(nullable NSTextLayoutFragment *)fragment {
    _textLayoutFragment = fragment;
}

- (void)setGlyphs:(const CGGlyph *)glyphs
         advances:(const CGSize *)advances
            count:(NSUInteger)count
     elasticCount:(NSUInteger)elasticCount
             font:(nullable id)font {
    if (_glyphs) { free(_glyphs); _glyphs = NULL; }
    if (_advances) { free(_advances); _advances = NULL; }
    NSUInteger total = count + elasticCount;
    if (glyphs && total > 0) {
        _glyphs = (CGGlyph *)malloc(sizeof(CGGlyph) * total);
        if (_glyphs) memcpy(_glyphs, glyphs, sizeof(CGGlyph) * total);
    }
    if (advances && total > 0) {
        _advances = (CGSize *)malloc(sizeof(CGSize) * total);
        if (_advances) memcpy(_advances, advances, sizeof(CGSize) * total);
    }
    _glyphCount = count;
    _elasticCount = elasticCount;
    _font = font;
    [self invalidateCache];
}

- (void)setLineRef:(void *)lineRef {
    @synchronized (self) {
        if (_lineRef == lineRef) return;
        if (_lineRef) CFRelease(_lineRef);
        _lineRef = lineRef ? (void *)CFRetain(lineRef) : NULL;
        [self invalidateCache];
    }
}

- (void *)lineRef {
    @synchronized (self) {
        return _lineRef;
    }
}

- (NSUInteger)numberOfGlyphs {
    if (_lineRef == NULL) return _characterRange.length;
    return (NSUInteger)CTLineGetGlyphCount((CTLineRef)_lineRef);
}

- (NSRange)_rangeOfLigatureContainingCharacterIndex:(NSUInteger)characterIndex {
    return NSMakeRange(characterIndex, 1);
}

- (NSPoint)locationForCharacterAtIndex:(NSInteger)index {
    if (_lineRef == NULL) {
        if (_advances != NULL) {
            NSInteger rel = index - (NSInteger)_characterRange.location;
            if (rel < 0 || (NSUInteger)rel > _characterRange.length) {
                [NSException raise:NSInternalInconsistencyException
                            format:@"characterIndex %ld is out of bounds %@",
                                   (long)rel, NSStringFromRange(_characterRange)];
            }
            NSUInteger total = _glyphCount + _elasticCount;
            NSUInteger upto = (NSUInteger)rel;
            if (upto > total) upto = total;
            CGFloat x = _glyphOrigin.x;
            for (NSUInteger i = 0; i < upto; i++) x += _advances[i].width;
            return NSMakePoint(x, _glyphOrigin.y);
        }
        return NSMakePoint(_glyphOrigin.x, _glyphOrigin.y);
    }
    CGFloat offset = (CGFloat)CTLineGetOffsetForStringIndex((CTLineRef)_lineRef, (CFIndex)index, NULL);
    return NSMakePoint(_glyphOrigin.x + offset, _glyphOrigin.y);
}

- (NSInteger)characterIndexForPoint:(CGPoint)point
  fractionOfDistanceThroughGlyph:(nullable CGFloat *)outFraction {
    CGFloat x = point.x - _glyphOrigin.x;
    if (_lineRef == NULL) {
        if (_advances == NULL) {
            if (outFraction) *outFraction = 0.0;
            return (NSInteger)_characterRange.location;
        }
        NSUInteger total = _glyphCount + _elasticCount;
        double accumulated = 0.0;
        double previous = 0.0;
        NSUInteger consumed = 0;
        if (total < 1 || x < 0.0) {
            previous = 0.0;
            accumulated = 0.0;
            consumed = 0;
        } else {
            NSUInteger i = 0;
            double sum = 0.0;
            while (i < total) {
                previous = sum;
                sum = previous + _advances[i].width;
                i++;
                BOOL le = (x <= sum);
                BOOL eq = (x == sum);
                if (i < total) {
                    if (le && !eq) break;
                    if (!le) continue;
                } else {
                    break;
                }
            }
            accumulated = sum;
            consumed = i;
        }
        if (accumulated < x) {
            return NSNotFound;
        }
        NSUInteger glyphIndex = consumed - (consumed > 0 ? 1 : 0);
        if (_characterRange.length <= glyphIndex) {
            [NSException raise:NSInternalInconsistencyException
                        format:@"characterIndex %lu is out of bounds %@",
                               (unsigned long)glyphIndex, NSStringFromRange(_characterRange)];
        }
        NSInteger result = (NSInteger)_characterRange.location + (NSInteger)glyphIndex;
        if (outFraction) {
            double fraction = 0.0;
            if (accumulated != 0.0)
                fraction = (x - previous) / (accumulated - previous);
            *outFraction = (CGFloat)fraction;
        }
        return result;
    }
    NSUInteger length = _characterRange.length;
    if (length == 0) {
        if (outFraction) *outFraction = 0.0;
        return (NSInteger)_characterRange.location;
    }
    CGFloat offsets[length + 1];
    for (NSUInteger i = 0; i <= length; i++)
        offsets[i] = (CGFloat)CTLineGetOffsetForStringIndex((CTLineRef)_lineRef,
                                                           (CFIndex)(_characterRange.location + i), NULL);
    if (x < offsets[0]) {
        if (outFraction) *outFraction = 0.0;
        return (NSInteger)_characterRange.location;
    }
    for (NSUInteger i = 0; i < length; i++) {
        CGFloat start = offsets[i];
        CGFloat end = offsets[i + 1];
        if (end < start) { CGFloat t = start; start = end; end = t; }
        if (x < end) {
            NSInteger result = (NSInteger)(_characterRange.location + i);
            if (outFraction) {
                CGFloat denom = end - start;
                *outFraction = denom != 0.0 ? (x - start) / denom : 0.0;
            }
            return result;
        }
        if (x == end && i + 1 < length) {
            continue;
        }
        if (x == end && i + 1 == length) {
            NSInteger result = (NSInteger)(_characterRange.location + i);
            if (outFraction) *outFraction = 1.0;
            return result;
        }
    }
    return NSNotFound;
}

- (NSInteger)characterIndexForPoint:(CGPoint)point {
    NSInteger result;
    @synchronized (self) {
        if (_hasCachedPoint && point.x == _cachedPoint.x && point.y == _cachedPoint.y) {
            result = _cachedIndex;
        } else {
            _cachedPoint = point;
            _cachedIndex = [self characterIndexForPoint:point fractionOfDistanceThroughGlyph:&_cachedFraction];
            _hasCachedPoint = YES;
            result = _cachedIndex;
        }
    }
    return result;
}

- (CGFloat)fractionOfDistanceThroughGlyphForPoint:(CGPoint)point {
    CGFloat fraction = 0.0;
    @synchronized (self) {
        if (!(_hasCachedPoint && point.x == _cachedPoint.x && point.y == _cachedPoint.y)) {
            _cachedPoint = point;
            _cachedIndex = [self characterIndexForPoint:point fractionOfDistanceThroughGlyph:&_cachedFraction];
            _hasCachedPoint = YES;
        }
        fraction = _cachedFraction;
    }
    return fraction;
}

- (void)drawAtPoint:(NSPoint)point inContext:(nullable void *)context {
    (void)point;
    (void)context;
}

@end

/* ========================================================================= */
/* NSTextSelectionNavigation                                                 */
/* ========================================================================= */

@implementation NSTextSelectionNavigation {
    __weak id <NSTextSelectionDataSource> _textSelectionDataSource;
    BOOL _allowsNonContiguousRanges;
    BOOL _rotatesCoordinateSystemForLayoutOrientation;
    BOOL _prefersVisuallyContiguousNavigation;
}

@synthesize textSelectionDataSource = _textSelectionDataSource;
@synthesize allowsNonContiguousRanges = _allowsNonContiguousRanges;
@synthesize rotatesCoordinateSystemForLayoutOrientation = _rotatesCoordinateSystemForLayoutOrientation;
@synthesize prefersVisuallyContiguousNavigation = _prefersVisuallyContiguousNavigation;

- (instancetype)initWithDataSource:(id <NSTextSelectionDataSource>)dataSource {
    self = [super init];
    if (!self) return nil;
    _textSelectionDataSource = dataSource;
    _allowsNonContiguousRanges = YES;
    _rotatesCoordinateSystemForLayoutOrientation = NO;
    _prefersVisuallyContiguousNavigation = YES;
    return self;
}

- (void)dealloc {
    _textSelectionDataSource = nil;
    [self flushLayoutCache];
}

- (void)flushLayoutCache {
}

- (NSInteger)_logicalDirectionForDirection:(NSTextSelectionNavigationDirection)direction
                              textSelection:(NSTextSelection *)textSelection {
    if (direction <= NSTextSelectionNavigationDirectionBackward) return direction;
    NSTextRange *first = [textSelection.textRanges firstObject];
    id<NSTextLocation> location = first.location;
    NSInteger horizontal = [self _horizontalDirectionForDirection:direction location:location];
    if (horizontal < 4) {
        NSInteger base = 0;
        id <NSTextSelectionDataSource> ds = self.textSelectionDataSource;
        if ([ds respondsToSelector:@selector(baseWritingDirectionAtLocation:)])
            base = [ds baseWritingDirectionAtLocation:location];
        if (base == -1) base = 0;
        return ((horizontal != 2) != (base == 1)) ? 1 : 0;
    }
    return (horizontal == 4) ? 1 : 0;
}

- (NSInteger)_horizontalDirectionForDirection:(NSTextSelectionNavigationDirection)direction
                                     location:(id<NSTextLocation>)location {
    if (!_rotatesCoordinateSystemForLayoutOrientation) return direction;
    id <NSTextSelectionDataSource> ds = self.textSelectionDataSource;
    NSInteger orientation = 0;
    if ([ds respondsToSelector:@selector(textLayoutOrientationAtLocation:)])
        orientation = [ds textLayoutOrientationAtLocation:location];
    if (direction > 1 && orientation == 1) {
        switch (direction) {
            case NSTextSelectionNavigationDirectionRight: return NSTextSelectionNavigationDirectionUp;
            case NSTextSelectionNavigationDirectionLeft: return NSTextSelectionNavigationDirectionDown;
            case NSTextSelectionNavigationDirectionUp: return NSTextSelectionNavigationDirectionRight;
            case NSTextSelectionNavigationDirectionDown: return NSTextSelectionNavigationDirectionLeft;
            default: return 5;
        }
    }
    return direction;
}

- (NSUInteger)_bidiLevelAtLocation:(id<NSTextLocation>)location
                          affinity:(NSTextSelectionAffinity)affinity {
    (void)affinity;
    id <NSTextSelectionDataSource> ds = self.textSelectionDataSource;
    if ([ds respondsToSelector:@selector(baseWritingDirectionAtLocation:)]) {
        NSInteger dir = [ds baseWritingDirectionAtLocation:location];
        return dir == 1 ? 1 : 0;
    }
    return 0;
}

- (nullable id<NSTextLocation>)resolvedInsertionLocationForTextSelection:(NSTextSelection *)textSelection
                                                         writingDirection:(NSTextSelectionNavigationWritingDirection)writingDirection {
    NSTextRange *first = [textSelection.textRanges firstObject];
    if (!first || ![first isEmpty]) return nil;
    id<NSTextLocation> location = first.location;
    NSUInteger level = [self _bidiLevelAtLocation:location affinity:textSelection.affinity];
    if ((level & 1) == (NSUInteger)writingDirection) return location;
    return textSelection.secondarySelectionLocation;
}

- (id<NSTextLocation>)_destinationLocationFromOrigin:(id<NSTextLocation>)origin
                                      logicalDirection:(NSInteger)logicalDirection
                                          destination:(NSTextSelectionNavigationDestination)destination
                                            selection:(NSTextSelection *)textSelection {
    id <NSTextSelectionDataSource> ds = self.textSelectionDataSource;
    NSTextRange *documentRange = ds.documentRange;
    if (destination == NSTextSelectionNavigationDestinationDocument)
        return logicalDirection == 1 ? documentRange.location : documentRange.endLocation;
    if (destination == NSTextSelectionNavigationDestinationContainer) {
        if ([ds respondsToSelector:@selector(enumerateContainerBoundariesFromLocation:reverse:usingBlock:)]) {
            __block id<NSTextLocation> boundary = nil;
            [ds enumerateContainerBoundariesFromLocation:origin
                                                 reverse:(logicalDirection == 1)
                                              usingBlock:^(id<NSTextLocation> location, BOOL *stop) {
                boundary = location;
                if (stop) *stop = YES;
            }];
            if (boundary) return boundary;
        }
        return logicalDirection == 1 ? documentRange.location : documentRange.endLocation;
    }
    NSStringEnumerationOptions options;
    switch (destination) {
        case NSTextSelectionNavigationDestinationCharacter:
            options = NSStringEnumerationByComposedCharacterSequences; break;
        case NSTextSelectionNavigationDestinationWord:
            options = NSStringEnumerationByWords; break;
        case NSTextSelectionNavigationDestinationLine:
            options = NSStringEnumerationByLines; break;
        case NSTextSelectionNavigationDestinationSentence:
            options = NSStringEnumerationBySentences; break;
        case NSTextSelectionNavigationDestinationParagraph:
            options = NSStringEnumerationByParagraphs; break;
        default:
            options = NSStringEnumerationByComposedCharacterSequences; break;
    }
    if (logicalDirection == 1) options |= NSStringEnumerationReverse;
    if (destination != NSTextSelectionNavigationDestinationWord)
        options |= NSStringEnumerationSubstringNotRequired;
    __block NSTextRange *found = nil;
    if ([ds respondsToSelector:@selector(enumerateSubstringsFromLocation:options:usingBlock:)]) {
        [ds enumerateSubstringsFromLocation:origin options:options usingBlock:^(NSString *substring, NSTextRange *substringRange, NSTextRange *enclosingRange, BOOL *stop) {
            (void)substring; (void)enclosingRange;
            if (substringRange != nil) found = substringRange;
            if (stop) *stop = YES;
        }];
    }
    if (found != nil)
        return logicalDirection == 1 ? found.location : found.endLocation;
    return logicalDirection == 1 ? documentRange.location : documentRange.endLocation;
}

- (nullable NSTextSelection *)destinationSelectionForTextSelection:(NSTextSelection *)textSelection
                                                         direction:(NSTextSelectionNavigationDirection)direction
                                                       destination:(NSTextSelectionNavigationDestination)destination
                                                          extending:(BOOL)extending
                                                          confined:(BOOL)confined {
    (void)confined;
    NSArray *ranges = textSelection.textRanges;
    NSTextRange *first = [ranges firstObject];
    NSInteger logical = [self _logicalDirectionForDirection:direction textSelection:textSelection];
    NSTextRange *documentRange = self.textSelectionDataSource.documentRange;
    id<NSTextLocation> boundary = (logical == 1) ? documentRange.location : documentRange.endLocation;
    BOOL empty = first ? [first isEmpty] : YES;
    if (empty && first && [first.location isEqual:boundary]) return nil;
    id<NSTextLocation> origin = nil;
    if (empty) {
        origin = first.location;
    } else if (!extending || textSelection.affinity == NSTextSelectionAffinityUpstream) {
        origin = first.location;
    } else {
        origin = [ranges.lastObject endLocation];
    }
    if (origin == nil) return nil;
    id<NSTextLocation> dest = [self _destinationLocationFromOrigin:origin
                                                  logicalDirection:logical
                                                      destination:destination
                                                        selection:textSelection];
    if (dest == nil) return nil;
    NSTextSelectionAffinity resultAffinity = textSelection.affinity;
    if (destination == NSTextSelectionNavigationDestinationLine)
        resultAffinity = (NSTextSelectionAffinity)logical;
    NSTextSelection *result = nil;
    if (!extending) {
        result = [[NSTextSelection alloc] initWithLocation:dest affinity:resultAffinity];
    } else {
        NSTextRange *range;
        NSComparisonResult cmp = [origin compare:dest];
        if (cmp == NSOrderedDescending)
            range = [[NSTextRange alloc] initWithLocation:dest endLocation:origin];
        else
            range = [[NSTextRange alloc] initWithLocation:origin endLocation:dest];
        result = [[NSTextSelection alloc] initWithRange:range
                                               affinity:resultAffinity
                                            granularity:textSelection.granularity];
        result.logical = textSelection.isLogical;
    }
    result.anchorPositionOffset = textSelection.anchorPositionOffset;
    return result;
}

- (NSArray *)_rangesWithDirectionalFormatAdjustmentsForRanges:(NSArray *)ranges {
    return ranges ?: @[];
}

- (NSArray *)deletionRangesForTextSelection:(NSTextSelection *)textSelection
                                   direction:(NSTextSelectionNavigationDirection)direction
                                 destination:(NSTextSelectionNavigationDestination)destination
                          allowsDecomposition:(BOOL)allowsDecomposition {
    return [self deletionRangesForTextSelection:textSelection
                                      direction:direction
                                    destination:destination
                             allowsDecomposition:allowsDecomposition
                                       confined:NO];
}

- (NSArray *)deletionRangesForTextSelection:(NSTextSelection *)textSelection
                                   direction:(NSTextSelectionNavigationDirection)direction
                                 destination:(NSTextSelectionNavigationDestination)destination
                          allowsDecomposition:(BOOL)allowsDecomposition
                                    confined:(BOOL)confined {
    NSArray *ranges = textSelection.textRanges;
    if (ranges.count == 1) {
        NSTextRange *first = [ranges firstObject];
        if ([first isEmpty]) {
            if (destination == NSTextSelectionNavigationDestinationCharacter) {
                NSInteger logical = [self _logicalDirectionForDirection:direction textSelection:textSelection];
                NSStringEnumerationOptions options = (logical == 1)
                    ? (NSStringEnumerationByDeletionClusters | NSStringEnumerationReverse)
                    : NSStringEnumerationByComposedCharacterSequences;
                if (!(logical == 1 && allowsDecomposition))
                    options |= NSStringEnumerationSubstringNotRequired;
                __block NSTextRange *found = nil;
                id<NSTextLocation> origin = first.location;
                id <NSTextSelectionDataSource> ds = self.textSelectionDataSource;
                if ([ds respondsToSelector:@selector(enumerateSubstringsFromLocation:options:usingBlock:)]) {
                    [ds enumerateSubstringsFromLocation:origin options:options usingBlock:^(NSString *substring, NSTextRange *substringRange, NSTextRange *enclosingRange, BOOL *stop) {
                        (void)substring; (void)enclosingRange;
                        if (substringRange != nil) found = substringRange;
                        if (stop) *stop = YES;
                    }];
                }
                if (found != nil) return [self _rangesWithDirectionalFormatAdjustmentsForRanges:@[found]];
                return [self _rangesWithDirectionalFormatAdjustmentsForRanges:ranges];
            }
            NSTextSelection *destSelection = [self destinationSelectionForTextSelection:textSelection
                                                                              direction:direction
                                                                            destination:destination
                                                                              extending:YES
                                                                              confined:confined];
            if (destSelection != nil)
                return [self _rangesWithDirectionalFormatAdjustmentsForRanges:destSelection.textRanges];
            return [self _rangesWithDirectionalFormatAdjustmentsForRanges:ranges];
        }
    }
    return [self _rangesWithDirectionalFormatAdjustmentsForRanges:ranges];
}

- (NSTextSelection *)textSelectionForSelectionGranularity:(NSTextSelectionGranularity)selectionGranularity
                                    enclosingTextSelection:(NSTextSelection *)textSelection {
    id <NSTextSelectionDataSource> ds = self.textSelectionDataSource;
    NSArray *ranges = textSelection.textRanges;
    NSTextRange *first = [ranges firstObject];
    NSTextRange *last = [ranges lastObject];
    if (!first || ![ds respondsToSelector:@selector(textRangeForSelectionGranularity:enclosingLocation:)])
        return textSelection;
    if (selectionGranularity == NSTextSelectionGranularityCharacter)
        return textSelection;
    NSTextRange *result = [ds textRangeForSelectionGranularity:selectionGranularity
                                              enclosingLocation:first.location];
    if (result == nil) return textSelection;
    id<NSTextLocation> lastEnd = last.endLocation;
    if (![result containsLocation:lastEnd]) {
        id<NSTextLocation> before = nil;
        if ([ds respondsToSelector:@selector(locationFromLocation:withOffset:)])
            before = [ds locationFromLocation:lastEnd withOffset:-1];
        if (before != nil) {
            NSTextRange *tail = [ds textRangeForSelectionGranularity:selectionGranularity
                                                   enclosingLocation:before];
            if (tail != nil) result = [result textRangeByFormingUnionWithTextRange:tail];
        }
    }
    NSTextSelection *selection = [[NSTextSelection alloc] initWithRange:result
                                                               affinity:textSelection.affinity
                                                            granularity:selectionGranularity];
    return selection;
}

- (nullable NSTextSelection *)textSelectionForSelectionGranularity:(NSTextSelectionGranularity)selectionGranularity
                                                    enclosingPoint:(CGPoint)point
                                          inContainerAtLocation:(id<NSTextLocation>)location {
    return [self textSelectionForSelectionGranularity:selectionGranularity
                                  enclosingPoint:point
                        inContainerAtLocation:location
                                       bounds:CGRectNull];
}

- (nullable NSTextSelection *)textSelectionForSelectionGranularity:(NSTextSelectionGranularity)selectionGranularity
                                                    enclosingPoint:(CGPoint)point
                                          inContainerAtLocation:(id<NSTextLocation>)location
                                                         bounds:(CGRect)bounds {
    (void)bounds;
    id <NSTextSelectionDataSource> ds = self.textSelectionDataSource;
    NSTextRange *line = nil;
    if ([ds respondsToSelector:@selector(lineFragmentRangeForPoint:inContainerAtLocation:)])
        line = [ds lineFragmentRangeForPoint:point inContainerAtLocation:location];
    if (line == nil) return nil;
    NSTextSelection *sel = [[NSTextSelection alloc] initWithRange:line
                                                         affinity:NSTextSelectionAffinityDownstream
                                                      granularity:NSTextSelectionGranularityCharacter];
    return [self textSelectionForSelectionGranularity:selectionGranularity enclosingTextSelection:sel];
}

- (NSArray *)textSelectionsInteractingAtPoint:(CGPoint)point
                       inContainerAtLocation:(id<NSTextLocation>)containerLocation
                                      anchors:(NSArray *)anchors
                                    modifiers:(NSTextSelectionNavigationModifier)modifiers
                                    selecting:(BOOL)selecting
                                       bounds:(CGRect)bounds {
    (void)point; (void)containerLocation; (void)modifiers; (void)selecting; (void)bounds;
    return anchors ?: @[];
}

@end

/* ========================================================================= */
/* NSTextViewportLayoutController                                            */
/* ========================================================================= */

@implementation NSTextViewportLayoutController {
    __weak NSTextLayoutManager *_textLayoutManager;
    NSTextContainer *_textContainer;
    __weak id <NSTextViewportLayoutControllerDelegate> _delegate;
    CGRect _viewportBounds;
    NSTextRange *_viewportRange;
    NSMutableArray *_viewportElements;
    CGFloat _viewportOffsetX;
    CGFloat _viewportOffsetY;
    BOOL _viewportValid;
    BOOL _delegateConforms;
    BOOL _delegateBounds;
    BOOL _delegateWillLayout;
    BOOL _delegateDidLayout;
    BOOL _delegateConfigure;
    BOOL _isTextLayoutManager;
}

@synthesize delegate = _delegate;
@synthesize textLayoutManager = _textLayoutManager;

- (instancetype)initWithTextLayoutManager:(NSTextLayoutManager *)textLayoutManager {
    self = [super init];
    if (!self) return nil;
    _textLayoutManager = textLayoutManager;
    _isTextLayoutManager = [textLayoutManager isKindOfClass:[NSTextLayoutManager class]];
    _viewportBounds = CGRectZero;
    _viewportRange = nil;
    _viewportElements = [[NSMutableArray alloc] init];
    _viewportOffsetX = 0.0;
    _viewportOffsetY = 0.0;
    _viewportValid = YES;
    return self;
}

- (instancetype)initWithTextContainer:(NSTextContainer *)textContainer {
    id lm = nil;
    SEL sel = sel_registerName("textLayoutManager");
    if ([textContainer respondsToSelector:sel])
        lm = ((id (*)(id, SEL))objc_msgSend)(textContainer, sel);
    self = [self initWithTextLayoutManager:lm];
    if (self) _textContainer = textContainer;
    return self;
}

- (instancetype)initWithElementProvider:(id)elementProvider {
    return [self initWithTextLayoutManager:elementProvider];
}

- (void)dealloc {
    _textLayoutManager = nil;
    _textContainer = nil;
    _delegate = nil;
}

- (CGRect)viewportBounds {
    return _viewportValid ? _viewportBounds : CGRectZero;
}

- (NSTextRange *)viewportRange {
    return _viewportValid ? _viewportRange : nil;
}

- (NSTextContainer *)textContainer {
    if (_textContainer != nil) return _textContainer;
    NSTextLayoutManager *lm = _textLayoutManager;
    return lm ? lm.textContainer : nil;
}

- (id)elementProvider {
    return _textLayoutManager;
}

- (void)setDelegate:(id <NSTextViewportLayoutControllerDelegate>)delegate {
    if (_delegate == delegate) return;
    _delegate = delegate;
    _delegateConforms = [delegate conformsToProtocol:@protocol(NSTextViewportLayoutControllerDelegate)];
    _delegateWillLayout = [delegate respondsToSelector:@selector(textViewportLayoutControllerWillLayout:)];
    _delegateDidLayout = [delegate respondsToSelector:@selector(textViewportLayoutControllerDidLayout:)];
    _delegateBounds = [delegate respondsToSelector:@selector(viewportBoundsForTextViewportLayoutController:)];
    _delegateConfigure = [delegate respondsToSelector:@selector(textViewportLayoutController:configureRenderingSurfaceForTextLayoutFragment:)];
}

- (void)_uif_assertViewportValid {
    if (!_viewportValid) {
        NSString *methodName = [NSString stringWithFormat:@"-[%@ %@]",
            NSStringFromClass([self class]), NSStringFromSelector(_cmd)];
        [NSException raise:NSInternalInconsistencyException
                    format:@"%@ called before layoutViewport or while laying out", methodName];
    }
}

- (void)enumerateViewportElementsFromLocation:(nullable id<NSTextLocation>)location
                                      options:(NSTextLayoutFragmentEnumerationOptions)options
                                   usingBlock:(void (^)(NSTextLayoutFragment * _Nullable fragment, BOOL *stop))block {
    if (!block) return;
    if (_isTextLayoutManager) {
        NSTextLayoutManager *lm = _textLayoutManager;
        if (!lm) return;
        NSTextLayoutFragmentEnumerationOptions opts = options | NSTextLayoutFragmentEnumerationOptionsEnsuresExtraLineFragment;
        [lm enumerateTextLayoutFragmentsFromLocation:location options:opts usingBlock:^BOOL(NSTextLayoutFragment *fragment) {
            BOOL stop = NO;
            if (fragment == nil) return NO;
            block(fragment, &stop);
            return !stop;
        }];
        return;
    }
    id provider = [self elementProvider];
    SEL sel = sel_registerName("enumerateViewportElementsFromLocation:options:usingBlock:");
    if (provider && [provider respondsToSelector:sel]) {
        ((void (*)(id, SEL, id, NSUInteger, id))objc_msgSend)(provider, sel, location, options, block);
    }
}

- (NSArray *)_uif_allViewportCandidates {
    NSMutableArray *all = [[NSMutableArray alloc] init];
    if (_isTextLayoutManager && _textLayoutManager) {
        NSTextLayoutFragmentEnumerationOptions opts =
            NSTextLayoutFragmentEnumerationOptionsEnsuresLayout |
            NSTextLayoutFragmentEnumerationOptionsEnsuresExtraLineFragment;
        [_textLayoutManager enumerateTextLayoutFragmentsFromLocation:nil
                                                             options:opts
                                                          usingBlock:^BOOL(NSTextLayoutFragment *fragment) {
            if (fragment != nil) [all addObject:fragment];
            return YES;
        }];
    }
    return all;
}

- (void)layoutViewport {
    id <NSTextViewportLayoutControllerDelegate> delegate = _delegate;
    id provider = [self elementProvider];
    if (delegate && [delegate respondsToSelector:@selector(textViewportLayoutControllerWillLayout:)])
        [delegate textViewportLayoutControllerWillLayout:self];

    _viewportValid = NO;
    [_viewportElements removeAllObjects];
    _viewportRange = nil;

    CGRect requested = CGRectZero;
    BOOL hasRequested = NO;
    if (delegate && [delegate respondsToSelector:@selector(viewportBoundsForTextViewportLayoutController:)]) {
        requested = [delegate viewportBoundsForTextViewportLayoutController:self];
        hasRequested = YES;
    }

    if (delegate && provider && hasRequested) {
        NSArray *candidates = [self _uif_allViewportCandidates];
        NSMutableArray *visible = [[NSMutableArray alloc] init];
        if (requested.size.height > 0.0) {
            CGFloat top = requested.origin.y;
            CGFloat bottom = requested.origin.y + requested.size.height;
            for (NSTextLayoutFragment *fragment in candidates) {
                NSRect f = fragment.layoutFragmentFrame;
                CGFloat fTop = f.origin.y;
                CGFloat fBottom = f.origin.y + f.size.height;
                if (fTop < bottom && fBottom > top)
                    [visible addObject:fragment];
            }
        } else {
            NSTextLayoutFragment *pick = nil;
            BOOL sawFirst = NO;
            CGFloat y = requested.origin.y;
            for (NSTextLayoutFragment *fragment in candidates) {
                NSRect f = fragment.layoutFragmentFrame;
                CGFloat fTop = f.origin.y;
                CGFloat fBottom = f.origin.y + f.size.height;
                if (fTop <= y && y < fBottom) {
                    pick = fragment;
                    break;
                }
                if (y < fTop) {
                    if (!sawFirst) pick = fragment;
                    break;
                }
                sawFirst = YES;
            }
            if (pick) [visible addObject:pick];
        }

        if (visible.count > 0) {
            BOOL canConfigure = [delegate respondsToSelector:@selector(textViewportLayoutController:configureRenderingSurfaceForTextLayoutFragment:)];
            for (NSTextLayoutFragment *fragment in visible) {
                [_viewportElements addObject:fragment];
                if (canConfigure) {
                    [delegate textViewportLayoutController:self
                configureRenderingSurfaceForTextLayoutFragment:fragment];
                }
            }
        }
        if (visible.count > 0) {
            NSTextLayoutFragment *first = [visible firstObject];
            NSTextLayoutFragment *last = [visible lastObject];
            _viewportBounds = requested;
            _viewportRange = [[NSTextRange alloc] initWithLocation:first.rangeInElement.location
                                                       endLocation:last.rangeInElement.endLocation];
            _viewportOffsetX = requested.origin.x - first.layoutPoint.x;
            _viewportOffsetY = requested.origin.y - first.layoutPoint.y;
        } else {
            _viewportBounds = CGRectZero;
            _viewportRange = nil;
            _viewportOffsetX = 0.0;
            _viewportOffsetY = 0.0;
        }
    } else {
        _viewportBounds = CGRectZero;
        _viewportRange = nil;
        _viewportOffsetX = 0.0;
        _viewportOffsetY = 0.0;
    }

    _viewportValid = YES;
    if (delegate && [delegate respondsToSelector:@selector(textViewportLayoutControllerDidLayout:)])
        [delegate textViewportLayoutControllerDidLayout:self];
}

- (nullable id)textViewportElementForLocation:(id<NSTextLocation>)location {
    if (!_viewportValid) {
        [self _uif_assertViewportValid];
        return nil;
    }
    if (!location || _viewportElements.count == 0) return nil;
    NSUInteger lo = 0, hi = _viewportElements.count;
    while (lo < hi) {
        NSUInteger mid = lo + ((hi - lo) >> 1);
        NSTextLayoutFragment *frag = [_viewportElements objectAtIndex:mid];
        NSComparisonResult c = [frag.rangeInElement.endLocation compare:location];
        if (c != NSOrderedDescending) lo = mid + 1;
        else hi = mid;
    }
    NSUInteger idx = lo;
    if (idx == _viewportElements.count) {
        NSTextLayoutFragment *last = [_viewportElements lastObject];
        if ([last.rangeInElement.endLocation isEqual:location]) idx = _viewportElements.count - 1;
    }
    if (idx < _viewportElements.count) {
        NSTextLayoutFragment *frag = [_viewportElements objectAtIndex:idx];
        if ([frag.rangeInElement.location compare:location] != NSOrderedDescending &&
            [frag.rangeInElement.endLocation compare:location] != NSOrderedAscending)
            return frag;
    }
    return nil;
}

- (nullable id)textViewportElementAtPoint:(NSPoint)point {
    if (!_viewportValid) {
        [self _uif_assertViewportValid];
        return nil;
    }
    NSUInteger count = _viewportElements.count;
    if (count == 0) return nil;
    NSUInteger lo = 0, hi = count;
    while (lo < hi) {
        NSUInteger mid = lo + ((hi - lo) >> 1);
        NSTextLayoutFragment *frag = [_viewportElements objectAtIndex:mid];
        NSRect f = frag.layoutFragmentFrame;
        if (f.origin.y + f.size.height <= point.y) lo = mid + 1;
        else hi = mid;
    }
    if (lo < count) {
        NSTextLayoutFragment *frag = [_viewportElements objectAtIndex:lo];
        NSRect f = frag.layoutFragmentFrame;
        if (f.origin.y <= point.y && point.y <= f.origin.y + f.size.height)
            return frag;
    }
    return nil;
}

- (NSArray *)textViewportElementsInRect:(CGRect)rect {
    if (!_viewportValid) {
        [self _uif_assertViewportValid];
        return nil;
    }
    CGRect clipped = NSIntersectionRect(rect, self.viewportBounds);
    NSMutableArray *result = [[NSMutableArray alloc] init];
    for (NSTextLayoutFragment *frag in _viewportElements) {
        NSRect f = frag.layoutFragmentFrame;
        if (CGRectGetMaxY(rect) < f.origin.y) break;
        if (NSIntersectsRect(clipped, f)) [result addObject:frag];
    }
    return [result copy];
}

- (void)enumerateTextViewportElementsInRect:(CGRect)rect
                                    options:(NSUInteger)options
                                 usingBlock:(void (^)(id element, BOOL *stop))block {
    if (!block) return;
    NSArray *elements = [self textViewportElementsInRect:rect];
    NSEnumerationOptions opts = (options & 1) ? NSEnumerationReverse : 0;
    [elements enumerateObjectsWithOptions:opts usingBlock:^(id obj, NSUInteger idx, BOOL *stop) {
        block(obj, stop);
    }];
}

- (nullable id<NSTextLocation>)locationAtPoint:(NSPoint)point {
    if (!_viewportValid) {
        [self _uif_assertViewportValid];
        return nil;
    }
    id element = [self textViewportElementAtPoint:point];
    if (!element) return nil;
    NSPoint lp = ((NSTextLayoutFragment *)element).layoutPoint;
    return [(NSTextLayoutFragment *)element representedRangeAtPoint:NSMakePoint(point.x - lp.x, point.y - lp.y)];
}

- (CGFloat)relocateViewportToTextLocation:(id<NSTextLocation>)textLocation {
    NSTextRange *oldRange = _viewportValid ? _viewportRange : nil;
    if (textLocation == nil) {
        if (oldRange != nil && oldRange.location != nil)
            (void)[oldRange.location compare:textLocation];
        _viewportRange = nil;
        return _viewportValid ? _viewportBounds.origin.y : 0.0;
    }
    CGRect oldBounds = _viewportBounds;
    NSTextLayoutFragment *found = nil;
    CGFloat base = 0.0;
    NSTextLayoutManager *lm = _textLayoutManager;
    if (oldRange && [oldRange containsLocation:textLocation]) {
        found = (NSTextLayoutFragment *)[self textViewportElementForLocation:textLocation];
        if (found != nil) base = found.layoutPoint.y;
        else if (lm) {
            found = [lm textLayoutFragmentForLocation:textLocation];
            base = found ? found.layoutPoint.y : 0.0;
        }
    } else if (oldRange && [oldRange.location compare:textLocation] == NSOrderedDescending) {
        found = lm ? [lm textLayoutFragmentForLocation:textLocation] : nil;
        if (found != nil) base = found.layoutPoint.y;
    } else if (oldRange) {
        __block CGFloat accumulated = 0.0;
        __block NSTextLayoutFragment *enumFound = nil;
        if (lm) {
            [lm enumerateTextLayoutFragmentsFromLocation:oldRange.endLocation
                                                 options:NSTextLayoutFragmentEnumerationOptionsEstimatesSize
                                              usingBlock:^BOOL(NSTextLayoutFragment *fragment) {
                if (fragment == nil) return NO;
                if ([fragment.rangeInElement containsLocation:textLocation]) {
                    enumFound = fragment;
                    return NO;
                }
                accumulated += fragment.layoutFragmentFrame.size.height;
                return YES;
            }];
        }
        if (enumFound != nil) found = enumFound;
        if (found != nil) {
            base = CGRectGetMaxY(oldBounds) + _viewportOffsetY + accumulated;
        } else if ([textLocation isEqual:oldRange.endLocation] && _viewportElements.count > 0) {
            found = [_viewportElements lastObject];
            base = found.layoutPoint.y;
        } else {
            base = CGRectGetMaxY(oldBounds) + _viewportOffsetY + accumulated;
        }
    } else if (lm) {
        found = [lm textLayoutFragmentForLocation:textLocation];
        if (found != nil) base = found.layoutPoint.y;
    }

    CGFloat verticalOffset = 0.0;
    if (found != nil) {
        verticalOffset = [found verticalOffsetOfTextLocation:textLocation
                                                withAffinity:NSTextSelectionAffinityDownstream];
    }
    CGFloat newY = base + verticalOffset;
    if (newY <= 0.0) newY = 0.0;
    _viewportBounds.origin.y = newY;
    _viewportOffsetX = 0.0;
    _viewportOffsetY = verticalOffset;
    _viewportRange = [[NSTextRange alloc] initWithLocation:textLocation];
    return newY;
}

- (void)adjustViewportByVerticalOffset:(CGFloat)verticalOffset {
    CGFloat y = _viewportBounds.origin.y + verticalOffset;
    if (y <= 0.0) y = 0.0;
    _viewportBounds.origin.y = y;
}

@end

/* ========================================================================= */
/* NSTextLayoutFragment                                                      */
/* ========================================================================= */

static NSRect uif_resolve_attachment_bounds(NSAttributedString *as, NSUInteger index,
                                            NSTextContainer * _Nullable tc, CGFloat containerW);

@implementation NSTextLayoutFragment {
    __weak NSTextLayoutManager *_textLayoutManager;
    __weak NSTextElement *_textElement;
    NSTextElement *_retainedElement;
    NSTextRange *_rangeInElement;
    NSArray *_textLineFragments;
    NSRect _layoutFragmentFrame;
    NSPoint _layoutPoint;
    NSRect _renderingSurfaceBounds;
    NSTextLayoutFragmentState _state;
    id _layoutQueue;
    BOOL _rendersTextCorrectionMarkers;
}

@synthesize textLayoutManager      = _textLayoutManager;
@synthesize textElement            = _textElement;
@synthesize rangeInElement         = _rangeInElement;
@synthesize textLineFragments      = _textLineFragments;
@synthesize layoutFragmentFrame    = _layoutFragmentFrame;
@synthesize renderingSurfaceBounds = _renderingSurfaceBounds;
@synthesize state                  = _state;

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (instancetype)initWithTextElement:(NSTextElement *)textElement
                              range:(nullable NSTextRange *)rangeInElement {
    self = [super init];
    if (!self) return nil;
    _textElement = textElement;
    _retainedElement = textElement;
    if (rangeInElement) {
        _rangeInElement = rangeInElement;
    } else if (textElement.elementRange) {
        _rangeInElement = textElement.elementRange;
    } else {
        _rangeInElement = [[NSCountableTextRange alloc] initWithRange:NSMakeRange(0, 0)];
    }
    _textLineFragments = @[];
    _layoutFragmentFrame = NSZeroRect;
    _renderingSurfaceBounds = NSZeroRect;
    _state = NSTextLayoutFragmentStateNone;
    _rendersTextCorrectionMarkers = YES;
    return self;
}

- (nullable instancetype)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (!self) return nil;
    if ([coder allowsKeyedCoding]) {
        SEL decodeClassSel = sel_registerName("decodeObjectOfClass:forKey:");
        id manager = nil, element = nil, range = nil, queue = nil;
        if ([coder respondsToSelector:decodeClassSel]) {
            manager = ((id (*)(id, SEL, Class, id))objc_msgSend)(coder, decodeClassSel, [NSTextLayoutManager class], @"NS.textLayoutManager");
            element = ((id (*)(id, SEL, Class, id))objc_msgSend)(coder, decodeClassSel, [NSTextElement class], @"NS.textElement");
            range = ((id (*)(id, SEL, Class, id))objc_msgSend)(coder, decodeClassSel, [NSTextRange class], @"NS.rangeInElement");
            queue = nil;
        }
        if (manager == nil) manager = [coder decodeObjectForKey:@"NS.textLayoutManager"];
        if (element == nil) element = [coder decodeObjectForKey:@"NS.textElement"];
        if (range == nil) range = [coder decodeObjectForKey:@"NS.rangeInElement"];
        if (queue == nil) queue = [coder decodeObjectForKey:@"NS.layoutQueue"];
        _textLayoutManager = manager;
        _textElement = element;
        _retainedElement = element;
        _rangeInElement = range;
        _layoutQueue = queue;
        _textLineFragments = @[];
        _rendersTextCorrectionMarkers = YES;
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if (![coder allowsKeyedCoding]) return;
    if (_textElement == nil) return;
    if (_textLayoutManager != nil) [coder encodeObject:_textLayoutManager forKey:@"NS.textLayoutManager"];
    [coder encodeObject:_textElement forKey:@"NS.textElement"];
    if (_rangeInElement != nil) [coder encodeObject:_rangeInElement forKey:@"NS.rangeInElement"];
    if (_layoutQueue != nil) [coder encodeObject:_layoutQueue forKey:@"NS.layoutQueue"];
}

- (id)layoutQueue { return _layoutQueue; }
- (void)setLayoutQueue:(id)queue { _layoutQueue = queue; }
- (NSPoint)layoutPoint { return _layoutFragmentFrame.origin; }
- (void)setLayoutPoint:(NSPoint)point {
    _layoutPoint = point;
    _layoutFragmentFrame.origin = point;
}
- (NSSize)layoutSize { return _layoutFragmentFrame.size; }
- (NSTextRange *)representedRange { return _rangeInElement; }

- (NSTextLineFragment *)textLineFragmentForTextLocation:(id<NSTextLocation>)location
                                      isUpstreamAffinity:(BOOL)isUpstreamAffinity {
    if (_state != NSTextLayoutFragmentStateLayoutAvailable) return nil;
    NSArray *lines = _textLineFragments;
    NSUInteger count = lines.count;
    if (count == 0 || location == nil) return nil;
    NSUInteger locOff = uif_location_offset(location);
    NSUInteger start = _rangeInElement ? uif_location_offset(_rangeInElement.location) : 0;
    NSUInteger end = _rangeInElement ? uif_location_offset(_rangeInElement.endLocation) : 0;
    if (locOff >= start && locOff < end) {
        NSUInteger local = locOff - start;
        for (NSTextLineFragment *line in lines) {
            NSRange r = line.characterRange;
            NSUInteger lineEnd = r.location + r.length;
            if (local < lineEnd || (isUpstreamAffinity && local == lineEnd))
                return line;
        }
        return nil;
    }
    if (isUpstreamAffinity && locOff == end) {
        id<NSTextLocation> elemEnd = _textElement ? _textElement.elementRange.endLocation : nil;
        if (elemEnd != nil && [elemEnd isEqual:_rangeInElement.endLocation]) {
            NSTextRange *separator = nil;
            if ([_textElement isKindOfClass:[NSTextParagraph class]])
                separator = [(NSTextParagraph *)_textElement paragraphSeparatorRange];
            if (_textElement == nil || separator == nil || separator.isEmpty) {
                return [lines lastObject];
            }
        }
    }
    return nil;
}

- (CGFloat)verticalOffsetOfTextLocation:(id<NSTextLocation>)location
                           withAffinity:(NSTextSelectionAffinity)affinity {
    BOOL upstream = (affinity == NSTextSelectionAffinityUpstream);
    NSTextLineFragment *line = [self textLineFragmentForTextLocation:location
                                                   isUpstreamAffinity:upstream];
    if (line != nil) return line.typographicBounds.origin.y;
    if (_state > NSTextLayoutFragmentStateCalculatedUsageBounds && _textLineFragments.count > 0) {
        if ([location compare:_rangeInElement.location] != NSOrderedAscending)
            return [[_textLineFragments lastObject] typographicBounds].origin.y;
    }
    return 0.0;
}

- (id<NSTextLocation>)representedRangeAtPoint:(NSPoint)point {
    (void)point;
    return nil;
}

- (void)_setTextLayoutManager:(nullable NSTextLayoutManager *)lm {
    if (_textLayoutManager == lm) return;
    _textLayoutManager = lm;
    _textLineFragments = nil;
}

- (void)_retainTextElement:(NSTextElement *)elem {
    _retainedElement = elem;
    _textElement = elem;
}

- (void)_setRangeInElement:(nullable NSTextRange *)range {
    @synchronized (self) {
        if (_rangeInElement == range) return;
        _rangeInElement = range;
        if (_rangeInElement == nil) {
            _textLineFragments = @[];
        }
    }
}

- (void)_applyLayoutWithLineFragments:(NSArray *)lines
                                frame:(NSRect)frame
                                state:(NSTextLayoutFragmentState)state {
    _textLineFragments = [lines copy] ?: @[];
    _layoutFragmentFrame = frame;
    _layoutPoint = frame.origin;
    CGFloat minX = 0.0, minY = 0.0;
    CGFloat maxX = frame.size.width, maxY = frame.size.height;
    for (NSTextLineFragment *line in _textLineFragments) {
        NSRect b = [line boundsWithType:2 options:0];
        minX = fmin(minX, b.origin.x);
        minY = fmin(minY, b.origin.y);
        maxX = fmax(maxX, b.origin.x + b.size.width);
        maxY = fmax(maxY, b.origin.y + b.size.height);
    }
    _renderingSurfaceBounds = NSMakeRect(minX, minY, maxX - minX, maxY - minY);
    _state = state;
}

- (void)_updateRenderingSurfaceBounds {
    // Derived on demand through the public getter.
}

- (NSRect)renderingSurfaceBounds {
    CGFloat minX = 0.0, minY = 0.0;
    CGFloat maxX = _layoutFragmentFrame.size.width;
    CGFloat maxY = _layoutFragmentFrame.size.height;
    for (NSTextLineFragment *line in _textLineFragments) {
        NSRect b = [line boundsWithType:2 options:0];
        minX = fmin(minX, b.origin.x);
        minY = fmin(minY, b.origin.y);
        maxX = fmax(maxX, b.origin.x + b.size.width);
        maxY = fmax(maxY, b.origin.y + b.size.height);
    }
    _renderingSurfaceBounds = NSMakeRect(minX, minY, maxX - minX, maxY - minY);
    return _renderingSurfaceBounds;
}

- (CGRect)frameForTextAttachmentAtLocation:(nullable id<NSTextLocation>)location {
    if (!location || !_rangeInElement) return CGRectZero;
    NSUInteger locOff = uif_location_offset(location);
    NSUInteger start = uif_location_offset(_rangeInElement.location);
    NSUInteger end = uif_location_offset(_rangeInElement.endLocation);
    if (locOff < start || locOff >= end) return CGRectZero;
    NSUInteger local = locOff - start;
    NSTextLineFragment *target = nil;
    for (NSTextLineFragment *lf in _textLineFragments) {
        if (local >= lf.characterRange.location && local < NSMaxRange(lf.characterRange)) {
            target = lf;
            break;
        }
    }
    if (!target) return CGRectZero;
    NSAttributedString *as = target.attributedString;
    if (as == nil || local >= [as length]) return CGRectZero;
    if ([[as string] characterAtIndex:local] != 0xFFFC) return CGRectZero;
    id attachment = [as attribute:@"NSAttachment" atIndex:local effectiveRange:NULL];
    if (attachment == nil) return CGRectZero;
    NSTextContainer *tc = nil;
    CGFloat cw = 10000.0;
    if ([_textLayoutManager respondsToSelector:@selector(textContainer)]) {
        tc = [_textLayoutManager textContainer];
        if (tc && [tc respondsToSelector:@selector(size)]) {
            NSSize sz = ((NSSize (*)(id, SEL))objc_msgSend)(tc, @selector(size));
            if (sz.width > 0.0) cw = sz.width;
        }
    }
    NSRect ab = uif_resolve_attachment_bounds(as, local, tc, cw);
    NSPoint p = [target locationForCharacterAtIndex:(NSInteger)local];
    CGFloat x = target.typographicBounds.origin.x + p.x;
    CGFloat y = target.typographicBounds.origin.y + target.glyphOrigin.y - (ab.origin.y + ab.size.height);
    return CGRectMake(x, y, ab.size.width, ab.size.height);
}

- (nullable id)textAttachmentViewProviderForLocation:(nullable id<NSTextLocation>)location {
    (void)location;
    return nil;
}

- (NSString *)description {
    NSString *stateName = @"None";
    switch (_state) {
        case NSTextLayoutFragmentStateNone: stateName = @"None"; break;
        case NSTextLayoutFragmentStateEstimatedUsageBounds: stateName = @"Estimated"; break;
        case NSTextLayoutFragmentStateCalculatedUsageBounds: stateName = @"Calculated"; break;
        case NSTextLayoutFragmentStateLayoutAvailable: stateName = @"LaidOut"; break;
        default: stateName = [NSString stringWithFormat:@"Unknown(%ld)", (long)_state]; break;
    }
    NSString *frame = _state != 0 ? NSStringFromRect(_layoutFragmentFrame) : @"{}";
    return [NSString stringWithFormat:@"%@: %p range=%@ layoutState=%@ frame=%@",
            NSStringFromClass([self class]), self, _rangeInElement, stateName, frame];
}

- (CGFloat)leadingPadding { return 0.0; }
- (CGFloat)trailingPadding { return 0.0; }
- (CGFloat)topMargin { return 0.0; }
- (CGFloat)bottomMargin { return 0.0; }

- (void)invalidateLayout {
    if (_state > NSTextLayoutFragmentStateEstimatedUsageBounds) {
        _textLineFragments = @[];
        _state = NSTextLayoutFragmentStateNone;
        _layoutFragmentFrame = NSZeroRect;
    }
    _textLineFragments = @[];
}

- (void)drawAtPoint:(NSPoint)point inContext:(nullable void *)context {
    (void)point;
    (void)context;
}

@end

/* ========================================================================= */
/* NSTextLayoutManager                                                       */
/* ========================================================================= */

static id __attribute__((ns_returns_retained))
uif_tc_initWithSize(__attribute__((ns_consumed)) id self, SEL _cmd, NSSize size) {
    (void)_cmd;
    typedef void *(*InitContainerSizeFn)(void *, SEL, NSSize);
    SEL sel = @selector(initWithContainerSize:);
    if ([self respondsToSelector:sel]) {
        void *consumed = (__bridge_retained void *)self;
        void *res = ((InitContainerSizeFn)objc_msgSend)(consumed, sel, size);
        return res ? (__bridge_transfer id)res : nil;
    }
    return [self init];
}

static NSSize uif_tc_size(id self, SEL _cmd) {
    (void)_cmd;
    typedef NSSize (*ContainerSizeFn)(id, SEL);
    SEL sel = @selector(containerSize);
    if ([self respondsToSelector:sel]) {
        return ((ContainerSizeFn)objc_msgSend)(self, sel);
    }
    return NSMakeSize(10000.0, 10000.0);
}

static void uif_tc_setSize(id self, SEL _cmd, NSSize size) {
    (void)_cmd;
    typedef void (*SetContainerSizeFn)(id, SEL, NSSize);
    SEL sel = @selector(setContainerSize:);
    if ([self respondsToSelector:sel]) {
        ((SetContainerSizeFn)objc_msgSend)(self, sel, size);
    }
}

static void uif_patch_tc_class(Class tcCls) {
    if (!tcCls) return;
    if (!class_getInstanceMethod(tcCls, @selector(initWithSize:))) {
        class_addMethod(tcCls, @selector(initWithSize:), (IMP)uif_tc_initWithSize, "@@:{CGSize=dd}");
    }
    if (!class_getInstanceMethod(tcCls, @selector(size))) {
        class_addMethod(tcCls, @selector(size), (IMP)uif_tc_size, "{CGSize=dd}@:");
    }
    if (!class_getInstanceMethod(tcCls, @selector(setSize:))) {
        class_addMethod(tcCls, @selector(setSize:), (IMP)uif_tc_setSize, "v@:{CGSize=dd}");
    }
}

static void uif_ensure_text_container_tk2_methods(void) {
    uif_patch_tc_class(objc_getClass("NSTextContainer"));
    void *sym = dlsym(RTLD_DEFAULT, "OBJC_CLASS_$_NSTextContainer");
    if (sym) {
        uif_patch_tc_class((__bridge Class)sym);
    }
}

static NSSize uif_read_text_container_size(NSTextContainer * _Nullable tc) {
    if (!tc) return NSMakeSize(10000.0, 10000.0);
    typedef NSSize (*SizeFn)(id, SEL);
    if ([tc respondsToSelector:@selector(size)]) {
        return ((SizeFn)objc_msgSend)(tc, @selector(size));
    }
    if ([tc respondsToSelector:@selector(containerSize)]) {
        return ((SizeFn)objc_msgSend)(tc, @selector(containerSize));
    }
    return NSMakeSize(10000.0, 10000.0);
}

static CGFloat uif_read_text_container_padding(NSTextContainer * _Nullable tc) {
    if (!tc) return 5.0;
    Method m = class_getInstanceMethod(object_getClass(tc), @selector(lineFragmentPadding));
    if (!m) return 5.0;
    char rt[8] = {0};
    method_getReturnType(m, rt, sizeof(rt));
    if (rt[0] == 'f') {
        typedef float (*FloatPadFn)(id, SEL);
        float p = ((FloatPadFn)objc_msgSend)(tc, @selector(lineFragmentPadding));
        return (CGFloat)p;
    }
    typedef double (*DoublePadFn)(id, SEL);
    double p = ((DoublePadFn)objc_msgSend)(tc, @selector(lineFragmentPadding));
    return (CGFloat)p;
}

static BOOL uif_range_has_multiple_fonts(NSAttributedString *as, NSRange range) {
    if (as == nil || range.length == 0) return NO;
    NSUInteger end = NSMaxRange(range);
    if (end > [as length]) end = [as length];
    if (range.location >= end) return NO;
    NSUInteger pos = range.location;
    id first = nil;
    BOOL haveFirst = NO;
    while (pos < end) {
        NSRange eff = NSMakeRange(0, 0);
        id font = [as attribute:@"NSFont" atIndex:pos effectiveRange:&eff];
        if (!haveFirst) {
            first = font;
            haveFirst = YES;
        } else if (font != first && ![font isEqual:first]) {
            return YES;
        }
        NSUInteger next = pos + (eff.length > 0 ? eff.length : 1);
        if (next <= pos) next = pos + 1;
        pos = next;
    }
    return NO;
}

typedef struct {
    CGFloat width;
    CGFloat ascent;
    CGFloat descent;
} UIFAttachmentMetrics;

static void uif_attachment_dealloc(void *refCon) {
    free(refCon);
}

static CGFloat uif_attachment_ascent(void *refCon) {
    return ((UIFAttachmentMetrics *)refCon)->ascent;
}

static CGFloat uif_attachment_descent(void *refCon) {
    return ((UIFAttachmentMetrics *)refCon)->descent;
}

static CGFloat uif_attachment_width(void *refCon) {
    return ((UIFAttachmentMetrics *)refCon)->width;
}

static NSRect uif_resolve_attachment_bounds(NSAttributedString *as, NSUInteger index,
                                            NSTextContainer * _Nullable tc, CGFloat containerW) {
    id attachment = [as attribute:@"NSAttachment" atIndex:index effectiveRange:NULL];
    if (attachment == nil) return NSZeroRect;
    SEL newSel = sel_registerName("attachmentBoundsForAttributes:location:textContainer:proposedLineFragment:position:");
    if ([attachment respondsToSelector:newSel]) {
        NSDictionary *attrs = nil;
        @try {
            attrs = [as attributesAtIndex:index effectiveRange:NULL];
        } @catch (id e) {
            (void)e;
            attrs = @{};
        }
        if (attrs == nil) attrs = @{};
        NSRect proposed = NSMakeRect(0.0, 0.0, containerW, 10000.0);
        return ((CGRect (*)(id, SEL, NSDictionary *, id, NSTextContainer *, NSRect, NSPoint))objc_msgSend)(
            attachment, newSel, attrs, nil, tc, proposed, NSMakePoint(0.0, 0.0));
    }
    SEL oldSel = @selector(attachmentBoundsForTextContainer:proposedLineFragment:glyphPosition:characterIndex:);
    if ([attachment respondsToSelector:oldSel]) {
        return ((CGRect (*)(id, SEL, NSTextContainer *, NSRect, NSPoint, NSUInteger))objc_msgSend)(
            attachment, oldSel, tc, NSMakeRect(0.0, 0.0, containerW, 10000.0), NSMakePoint(0.0, 0.0), index);
    }
    return NSZeroRect;
}

static BOOL uif_attributed_string_has_attachments(NSAttributedString *as, NSRange range) {
    if (as == nil) return NO;
    NSUInteger len = [as length];
    NSUInteger end = NSMaxRange(range);
    if (end > len) end = len;
    NSUInteger pos = range.location;
    while (pos < end) {
        NSRange eff = NSMakeRange(0, 0);
        id v = [as attribute:@"NSAttachment" atIndex:pos effectiveRange:&eff];
        if (v != nil) return YES;
        NSUInteger next = pos + (eff.length > 0 ? eff.length : 1);
        if (next <= pos) next = pos + 1;
        pos = next;
    }
    return NO;
}

static NSMutableAttributedString *uif_prepare_attachment_attributed_string(NSAttributedString *as,
                                                                          NSTextContainer * _Nullable tc,
                                                                          CGFloat containerW,
                                                                          BOOL *outHasAttachments) {
    if (outHasAttachments) *outHasAttachments = NO;
    if (as == nil) return nil;
    NSUInteger len = [as length];
    if (len == 0 || ![as length] || !uif_attributed_string_has_attachments(as, NSMakeRange(0, len))) {
        return nil;
    }
    if (outHasAttachments) *outHasAttachments = YES;
    NSMutableAttributedString *layout = [[NSMutableAttributedString alloc] initWithAttributedString:as];
    NSUInteger pos = 0;
    while (pos < len) {
        NSRange eff = NSMakeRange(0, 0);
        id att = [as attribute:@"NSAttachment" atIndex:pos effectiveRange:&eff];
        if (att != nil) {
            NSUInteger end = NSMaxRange(eff);
            if (end > len) end = len;
            for (NSUInteger i = pos; i < end; i++) {
                if ([[as string] characterAtIndex:i] != 0xFFFC) continue;
                NSRect b = uif_resolve_attachment_bounds(as, i, tc, containerW);
                UIFAttachmentMetrics *m = (UIFAttachmentMetrics *)malloc(sizeof(UIFAttachmentMetrics));
                if (m == NULL) continue;
                m->width = b.size.width;
                m->ascent = b.origin.y + b.size.height;
                m->descent = -b.origin.y;
                CTRunDelegateCallbacks cb;
                cb.version = kCTRunDelegateVersion1;
                cb.dealloc = uif_attachment_dealloc;
                cb.getAscent = uif_attachment_ascent;
                cb.getDescent = uif_attachment_descent;
                cb.getWidth = uif_attachment_width;
                CTRunDelegateRef delegate = CTRunDelegateCreate(&cb, m);
                if (delegate != NULL) {
                    [layout addAttribute:@"CTRunDelegate" value:(__bridge id)delegate range:NSMakeRange(i, 1)];
                    CFRelease(delegate);
                } else {
                    free(m);
                }
            }
            pos = (end > pos) ? end : pos + 1;
        } else {
            NSUInteger next = pos + (eff.length > 0 ? eff.length : 1);
            if (next <= pos) next = pos + 1;
            pos = next;
        }
    }
    return layout;
}

static BOOL uif_range_has_attachment_attribute(NSAttributedString *as, NSRange range) {
    if (as == nil) return NO;
    NSUInteger len = [as length];
    NSUInteger end = NSMaxRange(range);
    if (end > len) end = len;
    NSUInteger pos = range.location;
    while (pos < end) {
        NSRange eff = NSMakeRange(0, 0);
        id v = [as attribute:@"CTRunDelegate" atIndex:pos effectiveRange:&eff];
        if (v != nil) return YES;
        id a = [as attribute:@"NSAttachment" atIndex:pos effectiveRange:&eff];
        if (a != nil) return YES;
        NSUInteger next = pos + (eff.length > 0 ? eff.length : 1);
        if (next <= pos) next = pos + 1;
        pos = next;
    }
    return NO;
}

typedef struct {
    NSRange range;
    CFIndex trimmedCount;
    CGFloat width;
    CGFloat height;
    CGFloat descent;
    CGFloat lineX;
    CGFloat y;
    CGFloat glyphOriginX;
    CGFloat truncWidth;
    BOOL isTruncated;
    BOOL isHyphenated;
} UIFLineBox;

typedef CTLineRef (*UIFTightenLineFn)(double, double, CTLineRef, int);

static UIFTightenLineFn uif_tighten_line_fn(void) {
    static UIFTightenLineFn fn = NULL;
    static BOOL tried = NO;
    if (!tried) {
        tried = YES;
        fn = (UIFTightenLineFn)dlsym(RTLD_DEFAULT, "CTLineCreateJustifiedLineWithOptions");
    }
    return fn;
}

static CTLineRef uif_create_ellipsis_line(NSAttributedString *as, CFIndex index) {
    NSDictionary *attrs = nil;
    NSUInteger length = [as length];
    if (length > 0) {
        NSUInteger idx = (index >= 0 && (NSUInteger)index < length) ? (NSUInteger)index : length - 1;
        attrs = [as attributesAtIndex:idx effectiveRange:NULL];
    }
    if (attrs == nil) attrs = @{};
    NSAttributedString *token = [[NSAttributedString alloc] initWithString:@"…" attributes:attrs];
    return CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)token);
}

typedef CTLineRef (*UIFHyphenateLineFn)(double, CTLineRef, CFIndex, CFIndex, CFStringRef);

static UIFHyphenateLineFn uif_hyphenate_line_fn(void) {
    static UIFHyphenateLineFn fn = NULL;
    static BOOL tried = NO;
    if (!tried) {
        tried = YES;
        fn = (UIFHyphenateLineFn)dlsym(RTLD_DEFAULT, "CTLineCreateHyphenatedLineWithOffset");
    }
    return fn;
}

static CFIndex uif_hyphenation_location_before(NSString *str, CFIndex before, CFIndex rangeStart) {
    if (str == nil || before <= 0) return -1;
    CFIndex total = (CFIndex)[str length];
    if (total <= 0) return -1;
    if (before > total) before = total;
    CFLocaleRef locale = CFLocaleCopyCurrent();
    if (locale == NULL) return -1;
    CFIndex loc = CFStringGetHyphenationLocationBeforeIndex((__bridge CFStringRef)str,
                                                            before,
                                                            CFRangeMake(0, total),
                                                            0, locale, NULL);
    CFRelease(locale);
    if (loc == -1 || loc <= rangeStart) return -1;
    return loc;
}

static CFIndex uif_next_hyphenation_location(NSString *str, CFIndex after, CFIndex rangeStart, CFIndex limit) {
    if (after + 1 >= limit) return -1;
    for (CFIndex b = after + 1; b <= limit; b++) {
        CFIndex h = uif_hyphenation_location_before(str, b, rangeStart);
        if (h > after) return h;
        if (h == -1) {
            // keep scanning; no point yet
        }
    }
    return -1;
}

static CGFloat uif_measure_hyphenated_line(CTTypesetterRef typesetter, CFIndex pos, CFIndex end) {
    if (typesetter == NULL || end <= pos) return (CGFloat)1e30;
    UIFHyphenateLineFn fn = uif_hyphenate_line_fn();
    if (fn == NULL) return (CGFloat)1e30;
    CTLineRef parent = CTTypesetterCreateLine(typesetter, CFRangeMake(pos, end - pos));
    if (parent == NULL) return (CGFloat)1e30;
    CTLineRef hyphenated = fn(0.0, parent, pos, end - pos, CFSTR("-"));
    CFRelease(parent);
    if (hyphenated == NULL) return (CGFloat)1e30;
    CGFloat width = (CGFloat)CTLineGetTypographicBounds(hyphenated, NULL, NULL, NULL);
    CFRelease(hyphenated);
    return width;
}

@implementation NSTextLayoutManager {
    __weak id _delegate;
    __weak NSTextContentManager *_textContentManager;
    NSTextContainer *_textContainer;
    id _vpLayoutController;
    NSArray *_textSelections;
    NSRect _usageBoundsForTextContainer;
    BOOL _usesFontLeading;
    BOOL _limitsLayoutForSuspiciousContents;
    BOOL _usesHyphenation;
    BOOL _usesDefaultHyphenation;
    NSMutableArray *_fragments;
    BOOL _fragmentsBuilt;
    BOOL _resolvesNaturalAlignmentWithBaseWritingDirection;
}

+ (void)load {
    uif_ensure_text_container_tk2_methods();
}

@synthesize delegate                          = _delegate;
@synthesize textContentManager                = _textContentManager;
@synthesize textContainer                     = _textContainer;
@synthesize textSelections                    = _textSelections;
@synthesize usageBoundsForTextContainer       = _usageBoundsForTextContainer;
@synthesize usesFontLeading                   = _usesFontLeading;
@synthesize limitsLayoutForSuspiciousContents = _limitsLayoutForSuspiciousContents;
@synthesize usesHyphenation                   = _usesHyphenation;
@synthesize resolvesNaturalAlignmentWithBaseWritingDirection = _resolvesNaturalAlignmentWithBaseWritingDirection;

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (instancetype)init {
    self = [super init];
    if (!self) return nil;
    uif_ensure_text_container_tk2_methods();
    _textSelections = nil;
    _usageBoundsForTextContainer = NSZeroRect;
    _usesFontLeading = YES;
    _limitsLayoutForSuspiciousContents = NO;
    _usesHyphenation = NO;
    _usesDefaultHyphenation = NO;
    _fragments = [[NSMutableArray alloc] init];
    _fragmentsBuilt = NO;
    _resolvesNaturalAlignmentWithBaseWritingDirection = YES;
    return self;
}

- (nullable instancetype)initWithCoder:(NSCoder *)coder {
    self = [self init];
    if (!self) return nil;
    if ([coder allowsKeyedCoding]) {
        int32_t flags = [coder decodeInt32ForKey:@"NS.flags"];
        (void)flags;
        id delegate = [coder decodeObjectForKey:@"NS.delegate"];
        [self setDelegate:delegate];
        id manager = nil;
        SEL decodeClassesSel = sel_registerName("decodeObjectOfClasses:forKey:");
        if ([coder respondsToSelector:decodeClassesSel]) {
            NSSet *classes = [NSSet setWithObjects:[NSTextContentManager class], nil];
            manager = ((id (*)(id, SEL, id, id))objc_msgSend)(coder, decodeClassesSel, classes, @"NS.textContentManager");
        } else {
            manager = [coder decodeObjectForKey:@"NS.textContentManager"];
        }
        _textContentManager = manager;
        if ([coder containsValueForKey:@"NS.resolvesNaturalAlignmentWithBaseWritingDirection"])
            _resolvesNaturalAlignmentWithBaseWritingDirection = [coder decodeBoolForKey:@"NS.resolvesNaturalAlignmentWithBaseWritingDirection"];
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if (![coder allowsKeyedCoding]) return;
    if (_delegate != nil) [coder encodeObject:_delegate forKey:@"NS.delegate"];
    NSTextContentManager *manager = _textContentManager;
    if (manager != nil) [coder encodeObject:manager forKey:@"NS.textContentManager"];
    int32_t flags = 1;
    if (flags != 0) [coder encodeInt32:flags forKey:@"NS.flags"];
    [coder encodeBool:_resolvesNaturalAlignmentWithBaseWritingDirection
               forKey:@"NS.resolvesNaturalAlignmentWithBaseWritingDirection"];
}

- (void)setTextContainer:(nullable NSTextContainer *)textContainer {
    if (_textContainer == textContainer)
        return;
    NSTextContainer *oldContainer = _textContainer;
    if (oldContainer != nil &&
        [oldContainer respondsToSelector:@selector(textLayoutManager)] &&
        [oldContainer textLayoutManager] == self &&
        [oldContainer respondsToSelector:@selector(setTextLayoutManager:)]) {
        [oldContainer setTextLayoutManager:nil];
    }
    _textContainer = textContainer;
    if (textContainer != nil &&
        [textContainer respondsToSelector:@selector(setTextLayoutManager:)]) {
        [textContainer setTextLayoutManager:self];
    }
    _vpLayoutController = nil;
    [_fragments removeAllObjects];
    _fragmentsBuilt = NO;
    _usageBoundsForTextContainer = NSZeroRect;
}

- (id)textViewportLayoutController {
    return _vpLayoutController;
}

- (BOOL)usesDefaultHyphenation {
    return _usesHyphenation;
}

- (void)setUsesDefaultHyphenation:(BOOL)flag {
    _usesDefaultHyphenation = flag;
    self.usesHyphenation = flag;
}

- (void)setTextContentManager:(nullable NSTextContentManager *)manager {
    [self _setTextContentManager:manager];
}

- (void)_setTextContentManager:(nullable NSTextContentManager *)manager {
    _textContentManager = manager;
    [_fragments removeAllObjects];
    _fragmentsBuilt = NO;
    _usageBoundsForTextContainer = NSZeroRect;
}

- (void)replaceTextContentManager:(NSTextContentManager *)textContentManager {
    if (_textContentManager == textContentManager) return;
    NSTextContentManager *old = _textContentManager;
    if (old) {
        [old removeTextLayoutManager:self];
    }
    if (textContentManager) {
        [textContentManager addTextLayoutManager:self];
    } else {
        [self _setTextContentManager:nil];
    }
}

- (void)_ensureFragmentList {
    if (_fragmentsBuilt) return;
    [_fragments removeAllObjects];
    _fragmentsBuilt = YES;

    NSTextContentManager *cm = _textContentManager;
    if (!cm) return;

    [cm enumerateTextElementsFromLocation:nil
                                  options:NSTextContentManagerEnumerationOptionsNone
                               usingBlock:^BOOL(NSTextElement *element) {
        NSTextLayoutFragment *frag = [[NSTextLayoutFragment alloc] initWithTextElement:element
                                                                                 range:element.elementRange];
        [frag _setTextLayoutManager:self];
        [frag _retainTextElement:element];
        [self->_fragments addObject:frag];
        return YES;
    }];
}

- (void)_layoutFragment:(NSTextLayoutFragment *)frag atOriginY:(CGFloat)originY {
    if (frag.state == NSTextLayoutFragmentStateLayoutAvailable) {
        NSRect oldFrame = frag.layoutFragmentFrame;
        if (oldFrame.origin.y != originY) {
            [frag _applyLayoutWithLineFragments:frag.textLineFragments
                                          frame:NSMakeRect(oldFrame.origin.x, originY, oldFrame.size.width, oldFrame.size.height)
                                          state:NSTextLayoutFragmentStateLayoutAvailable];
        }
        return;
    }

    NSAttributedString *as = nil;
    if ([frag.textElement isKindOfClass:[NSTextParagraph class]]) {
        as = ((NSTextParagraph *)frag.textElement).attributedString;
    } else if ([_textContentManager isKindOfClass:[NSTextContentStorage class]] && frag.textElement) {
        as = [(NSTextContentStorage *)_textContentManager attributedStringForTextElement:frag.textElement];
    }
    if (!as) as = [[NSAttributedString alloc] init];

    NSString *str = [as string];
    NSUInteger totalLen = [str length];
    CGFloat pad = uif_read_text_container_padding(_textContainer);
    NSSize tcSize = uif_read_text_container_size(_textContainer);
    CGFloat containerW = (tcSize.width > 0.0) ? tcSize.width : 10000.0;
    CGFloat containerH = tcSize.height;

    BOOL hasAttachments = NO;
    NSAttributedString *layoutAS = uif_prepare_attachment_attributed_string(as, _textContainer, containerW, &hasAttachments);
    if (layoutAS == nil) layoutAS = as;

    NSMutableArray *lines = [[NSMutableArray alloc] init];
    CGFloat y = 0.0;
    CGFloat maxLineW = 0.0;
    CGFloat frameMinX = 0.0;
    CGFloat frameWidthOut = 0.0;
    CGFloat frameHeightOut = 0.0;
    CTTypesetterRef typesetter = NULL;
    if (totalLen > 0) {
        typesetter = CTTypesetterCreateWithAttributedString((__bridge CFAttributedStringRef)layoutAS);
    }
    if (totalLen == 0) {
        NSRect bounds = NSMakeRect(0.0, 0.0, 0.0, 14.0);
        NSTextLineFragment *lf = [[NSTextLineFragment alloc] initWithAttributedString:layoutAS range:NSMakeRange(0, 0)];
        [lf setTypographicBounds:bounds];
        [lf setGlyphOrigin:NSMakePoint(0.0, 11.0)];
        [lines addObject:lf];
        y = 14.0;
    } else if (typesetter != NULL) {
        CFIndex len = (CFIndex)totalLen;
        NSParagraphStyle *ps = [as attribute:@"NSParagraphStyle" atIndex:0 effectiveRange:NULL];
        CGFloat lineSpacing = ps ? ps.lineSpacing : 0.0;
        CGFloat paragraphSpacing = ps ? ps.paragraphSpacing : 0.0;
        CGFloat paragraphSpacingBefore = ps ? ps.paragraphSpacingBefore : 0.0;
        NSTextAlignment alignment = ps ? ps.alignment : NSTextAlignmentLeft;
        CGFloat headIndent = ps ? ps.headIndent : 0.0;
        CGFloat firstLineHeadIndent = ps ? ps.firstLineHeadIndent : 0.0;
        CGFloat tailIndent = ps ? ps.tailIndent : 0.0;
        CGFloat minimumLineHeight = ps ? ps.minimumLineHeight : 0.0;
        CGFloat maximumLineHeight = ps ? ps.maximumLineHeight : 0.0;
        CGFloat lineHeightMultiple = ps ? ps.lineHeightMultiple : 0.0;
        NSLineBreakMode lineBreakMode = ps ? ps.lineBreakMode : NSLineBreakByWordWrapping;
        BOOL hyphenationEnabled = _usesHyphenation || _usesDefaultHyphenation ||
                                  (ps != nil && ps.hyphenationFactor > 0.0f);
        NSWritingDirection baseWritingDirection = ps ? ps.baseWritingDirection : NSWritingDirectionLeftToRight;
        BOOL rtl = (baseWritingDirection == NSWritingDirectionRightToLeft);
        NSTextAlignment effectiveAlignment = alignment;
        if (effectiveAlignment == NSTextAlignmentNatural) {
            effectiveAlignment = rtl ? NSTextAlignmentRight : NSTextAlignmentLeft;
        }
        CGFloat baseAreaWidth = containerW - 2.0 * pad;
        BOOL styleComplex = (headIndent != 0.0 || tailIndent != 0.0 || firstLineHeadIndent != 0.0 ||
                             minimumLineHeight > 0.0 || maximumLineHeight > 0.0 ||
                             lineHeightMultiple > 0.0 || rtl);
        NSUInteger fragStartOffset = frag.rangeInElement ? uif_location_offset(frag.rangeInElement.location) : 0;

        UIFLineBox *boxes = NULL;
        NSUInteger boxCount = 0, boxCapacity = 0;
        CGFloat y = (fragStartOffset > 0) ? paragraphSpacingBefore : 0.0;
        CGFloat lastLineTop = 0.0;
        CFIndex pos = 0;
        BOOL firstLine = YES;
        BOOL stoppedEarly = NO;
        NSUInteger coveredLength = 0;

        while (pos < len) {
            CGFloat indent = firstLine ? firstLineHeadIndent : headIndent;
            CGFloat available;
            if (tailIndent > 0.0) {
                available = tailIndent - indent;
            } else {
                available = baseAreaWidth - indent + tailIndent;
            }
            if (available < 1.0) available = 1.0;
            CFIndex count;
            if (lineBreakMode == NSLineBreakByCharWrapping) {
                count = CTTypesetterSuggestClusterBreak(typesetter, pos, (double)available);
            } else if (lineBreakMode >= NSLineBreakByClipping) {
                count = len - pos;
            } else {
                count = CTTypesetterSuggestLineBreak(typesetter, pos, (double)available);
            }
            if (count <= 0) count = len - pos;
            if (pos + count > len) count = len - pos;
            BOOL lineHyphenated = NO;
            if (hyphenationEnabled && lineBreakMode == NSLineBreakByWordWrapping && count > 0 && pos + count < len) {
                CFIndex stdEnd = pos + count;
                BOOL naturalBreak = NO;
                if (stdEnd >= len) {
                    naturalBreak = YES;
                } else {
                    unichar lastCh = [str characterAtIndex:(NSUInteger)(stdEnd - 1)];
                    if ([[NSCharacterSet whitespaceAndNewlineCharacterSet] characterIsMember:lastCh]) {
                        naturalBreak = YES;
                    }
                }
                CFIndex bestHP = -1;
                if (!naturalBreak) {
                    CFIndex hp = uif_hyphenation_location_before(str, stdEnd, pos);
                    while (hp > pos) {
                        CGFloat hw = uif_measure_hyphenated_line(typesetter, pos, hp);
                        if (hw <= available) { bestHP = hp; break; }
                        hp = uif_hyphenation_location_before(str, hp, pos);
                    }
                } else {
                    CFIndex hp = uif_next_hyphenation_location(str, stdEnd, pos, len);
                    while (hp > stdEnd) {
                        CGFloat hw = uif_measure_hyphenated_line(typesetter, pos, hp);
                        if (hw <= available) {
                            bestHP = hp;
                            hp = uif_next_hyphenation_location(str, hp, pos, len);
                        } else {
                            break;
                        }
                    }
                }
                if (bestHP > pos) {
                    count = bestHP - pos;
                    lineHyphenated = YES;
                }
            }
            NSRange lineRange = NSMakeRange((NSUInteger)pos, (NSUInteger)count);
            CFIndex trimmedCount = count;
            while (trimmedCount > 0) {
                unichar tail = [str characterAtIndex:(NSUInteger)(pos + trimmedCount - 1)];
                if (tail == '\n' || tail == '\r') trimmedCount -= 1;
                else break;
            }
            CTLineRef line = CTTypesetterCreateLine(typesetter, CFRangeMake(pos, trimmedCount));
            if (lineHyphenated && line != NULL) {
                UIFHyphenateLineFn hfn = uif_hyphenate_line_fn();
                CTLineRef hline = hfn ? hfn(0.0, line, pos, trimmedCount, CFSTR("-")) : NULL;
                if (hline != NULL) {
                    CFRelease(line);
                    line = hline;
                }
            }
            BOOL justifyLine = (alignment == NSTextAlignmentJustified && (pos + count < len) &&
                                trimmedCount > 0 && line != NULL);
            if (justifyLine) {
                CTLineRef justified = CTLineCreateJustifiedLine(line, 1.0, (double)available);
                if (justified != NULL) {
                    CFRelease(line);
                    line = justified;
                }
            }
            BOOL boxTruncated = NO;
            CGFloat truncWidthUsed = 0.0;
            if (lineBreakMode >= NSLineBreakByTruncatingHead && lineBreakMode <= NSLineBreakByTruncatingMiddle &&
                trimmedCount > 0 && line != NULL) {
                double preWidth = CTLineGetTypographicBounds(line, NULL, NULL, NULL);
                if (preWidth > (double)available) {
                    UIFTightenLineFn tightFn = uif_tighten_line_fn();
                    CTLineRef tightenLine = tightFn ? tightFn(1.0, 0.0, line, 3) : NULL;
                    CTLineRef truncatedLine = NULL;
                    if (tightenLine != NULL) {
                        CTLineRef ellipsisLine = uif_create_ellipsis_line(as, pos);
                        CTLineTruncationType ttype = kCTLineTruncationEnd;
                        if (lineBreakMode == NSLineBreakByTruncatingHead) ttype = kCTLineTruncationStart;
                        else if (lineBreakMode == NSLineBreakByTruncatingMiddle) ttype = kCTLineTruncationMiddle;
                        if (ellipsisLine != NULL) {
                            truncatedLine = CTLineCreateTruncatedLine(tightenLine, (double)available, ttype, ellipsisLine);
                            CFRelease(ellipsisLine);
                        }
                        CFRelease(tightenLine);
                    }
                    if (truncatedLine != NULL) {
                        CFRelease(line);
                        line = truncatedLine;
                        boxTruncated = YES;
                        truncWidthUsed = available;
                    }
                }
            }
            CGFloat ascent = 0.0, descent = 0.0, leading = 0.0;
            double lineWidthRaw = CTLineGetTypographicBounds(line, &ascent, &descent, &leading);
            BOOL lineHasAttachment = uif_range_has_attachment_attribute(layoutAS,
                                        NSMakeRange((NSUInteger)pos, (NSUInteger)trimmedCount));
            if (lineHasAttachment && trimmedCount > 0) {
                NSUInteger fp = (NSUInteger)pos;
                NSUInteger fend = (NSUInteger)pos + (NSUInteger)trimmedCount;
                CGFloat maxFontAscent = 0.0, maxFontDescent = 0.0, maxFontLeading = 0.0;
                while (fp < fend) {
                    NSRange eff = NSMakeRange(0, 0);
                    id fv = [layoutAS attribute:@"NSFont" atIndex:fp effectiveRange:&eff];
                    if (fv != nil) {
                        CTFontRef cf = (CTFontRef)fv;
                        CGFloat fa = (CGFloat)CTFontGetAscent(cf);
                        CGFloat fd = (CGFloat)CTFontGetDescent(cf);
                        CGFloat fl = (CGFloat)CTFontGetLeading(cf);
                        if (fa > maxFontAscent) maxFontAscent = fa;
                        if (fd > maxFontDescent) maxFontDescent = fd;
                        if (fl > maxFontLeading) maxFontLeading = fl;
                    }
                    NSUInteger next = fp + (eff.length > 0 ? eff.length : 1);
                    if (next <= fp) next = fp + 1;
                    fp = next;
                }
                if (maxFontAscent > ascent) ascent = maxFontAscent;
                if (maxFontDescent > descent) descent = maxFontDescent;
                if (maxFontLeading > leading) leading = maxFontLeading;
            }
            if (trimmedCount == 0) {
                ascent = 11.0; descent = 3.0; leading = 0.0;
                if (pos < (CFIndex)[as length]) {
                    id fv = [layoutAS attribute:@"NSFont" atIndex:(NSUInteger)pos effectiveRange:NULL];
                    if (fv != nil) {
                        CTFontRef cf = (CTFontRef)fv;
                        ascent = (double)CTFontGetAscent(cf);
                        descent = (double)CTFontGetDescent(cf);
                        leading = (double)CTFontGetLeading(cf);
                    }
                }
            }
            CGFloat width = (CGFloat)lineWidthRaw;
            if (width > available) width = available;
            if (width < 0.0) width = 0.0;
            NSString *lineText = (trimmedCount > 0)
                ? [str substringWithRange:NSMakeRange((NSUInteger)pos, (NSUInteger)trimmedCount)]
                : @"";
            CFIndex trailingSpaceCount = 0;
            for (CFIndex ci = (CFIndex)[lineText length] - 1; ci >= 0; ci--) {
                unichar ch = [lineText characterAtIndex:(NSUInteger)ci];
                if ([[NSCharacterSet whitespaceCharacterSet] characterIsMember:ch]) trailingSpaceCount++;
                else break;
            }
            CGFloat trimmedWidth = (CGFloat)lineWidthRaw;
            if (trailingSpaceCount > 0 && line != NULL) {
                CFIndex trailStart = (CFIndex)(pos + trimmedCount - trailingSpaceCount);
                if (rtl) {
                    CGFloat startOff = (CGFloat)CTLineGetOffsetForStringIndex(line, trailStart, NULL);
                    CGFloat endOff = (CGFloat)CTLineGetOffsetForStringIndex(line, (CFIndex)(pos + trimmedCount), NULL);
                    CGFloat trailWidth = (CGFloat)fabs((double)(endOff - startOff));
                    trimmedWidth = (CGFloat)lineWidthRaw - trailWidth;
                } else {
                    trimmedWidth = (CGFloat)CTLineGetOffsetForStringIndex(line, trailStart, NULL);
                }
            }
            if (trimmedWidth > available) trimmedWidth = available;
            if (trimmedWidth < 0.0) trimmedWidth = 0.0;
            CGFloat ascentRounded = (CGFloat)round((double)ascent);
            CGFloat descentRounded = (CGFloat)round((double)descent);
            CGFloat leadingRounded = (CGFloat)round((double)leading);
            CGFloat baseHeight = ascentRounded + descentRounded + leadingRounded;
            if (baseHeight <= 0.0) { ascentRounded = 11.0; descentRounded = 3.0; baseHeight = 14.0; }
            CGFloat height = baseHeight;
            if (lineHeightMultiple > 0.0) height = baseHeight * lineHeightMultiple;
            if (minimumLineHeight > 0.0 && height < minimumLineHeight) height = minimumLineHeight;
            if (maximumLineHeight > 0.0 && height > maximumLineHeight) height = maximumLineHeight;
            CGFloat alignOffset = 0.0;
            CGFloat boundWidth = width;
            CGFloat widthForAlign = rtl ? width : trimmedWidth;
            if (effectiveAlignment == NSTextAlignmentCenter) {
                alignOffset = (available - widthForAlign) / 2.0;
            } else if (effectiveAlignment == NSTextAlignmentRight) {
                alignOffset = available - widthForAlign;
                if (!rtl) boundWidth = trimmedWidth;
            }
            CGFloat lineX = indent + alignOffset;
            CGFloat glyphOriginX = rtl ? (width - trimmedWidth) : 0.0;
            if (glyphOriginX < 0.0) glyphOriginX = 0.0;
            CGFloat lineY = (boxCount > 0) ? (y + lineSpacing) : y;
            if (containerH > 0.0 && originY + lineY + height > containerH) {
                stoppedEarly = YES;
                if (line) CFRelease(line);
                break;
            }
            if (boxCount == boxCapacity) {
                boxCapacity = boxCapacity ? boxCapacity * 2 : 8;
                boxes = (UIFLineBox *)realloc(boxes, sizeof(UIFLineBox) * boxCapacity);
            }
            UIFLineBox box;
            box.range = lineRange;
            box.trimmedCount = trimmedCount;
            box.width = boundWidth;
            box.height = height;
            box.descent = descentRounded;
            box.lineX = lineX;
            box.y = lineY;
            box.glyphOriginX = glyphOriginX;
            box.truncWidth = truncWidthUsed;
            box.isTruncated = boxTruncated;
            box.isHyphenated = lineHyphenated;
            boxes[boxCount++] = box;
            lastLineTop = lineY;
            y = lineY + height;
            coveredLength = lineRange.location + lineRange.length;
            pos += count;
            firstLine = NO;
            if (line) CFRelease(line);
        }

        if (stoppedEarly) {
            NSUInteger fragStart = frag.rangeInElement ? uif_location_offset(frag.rangeInElement.location) : 0;
            NSTextRange *newRange = [[NSCountableTextRange alloc] initWithRange:NSMakeRange(fragStart, coveredLength)];
            [frag _setRangeInElement:newRange];
        }

        CGFloat minLineX = 0.0;
        CGFloat frameWidth = 0.0;
        if (boxCount > 0) {
            minLineX = boxes[0].lineX;
            for (NSUInteger i = 1; i < boxCount; i++) {
                if (boxes[i].lineX < minLineX) minLineX = boxes[i].lineX;
            }
            for (NSUInteger i = 0; i < boxCount; i++) {
                CGFloat right = (boxes[i].lineX - minLineX) + boxes[i].width;
                if (right > frameWidth) frameWidth = right;
            }
        }

        CGFloat extraAscent = 0.0, extraHeight = 0.0, extraY = 0.0, extraX = 0.0;
        BOOL hasExtraLine = NO;
        BOOL terminalNewline = NO;
        NSUInteger docLength = 0;
        if ([_textContentManager isKindOfClass:[NSTextContentStorage class]]) {
            docLength = [[(NSTextContentStorage *)_textContentManager attributedString] length];
        }
        if (totalLen > 0) {
            unichar lastCh = [str characterAtIndex:totalLen - 1];
            if (lastCh == '\n' || lastCh == '\r') {
                NSUInteger fragEnd = totalLen;
                if (frag.rangeInElement != nil) {
                    fragEnd = uif_location_offset(frag.rangeInElement.endLocation);
                }
                if (fragEnd >= docLength && docLength > 0) terminalNewline = YES;
            }
        }
        if (terminalNewline && !stoppedEarly) {
            CGFloat extraDescent = 3.0, extraLeading = 0.0;
            extraAscent = 11.0;
            NSUInteger contentLen = totalLen - 1;
            if (contentLen > 0) {
                id fv = [layoutAS attribute:@"NSFont" atIndex:contentLen - 1 effectiveRange:NULL];
                if (fv != nil) {
                    CTFontRef cf = (CTFontRef)fv;
                    extraAscent = (CGFloat)round((double)CTFontGetAscent(cf));
                    extraDescent = (CGFloat)round((double)CTFontGetDescent(cf));
                    extraLeading = (CGFloat)round((double)CTFontGetLeading(cf));
                }
            }
            extraHeight = extraAscent + extraDescent + extraLeading;
            extraY = lastLineTop + extraHeight + ((boxCount > 0) ? lineSpacing : 0.0);
            CGFloat availFirst;
            if (tailIndent > 0.0) {
                availFirst = tailIndent - firstLineHeadIndent;
            } else {
                availFirst = baseAreaWidth - firstLineHeadIndent + tailIndent;
            }
            if (availFirst < 1.0) availFirst = 1.0;
            CGFloat extraAlign = 0.0;
            if (effectiveAlignment == NSTextAlignmentCenter) {
                extraAlign = availFirst / 2.0;
            } else if (effectiveAlignment == NSTextAlignmentRight) {
                extraAlign = availFirst;
            }
            CGFloat extraLineX = firstLineHeadIndent + extraAlign;
            extraX = extraLineX - minLineX;
            if (extraY + extraHeight > y) y = extraY + extraHeight;
            hasExtraLine = YES;
        }
        if (!stoppedEarly && paragraphSpacing > 0.0) {
            NSUInteger fragEnd = totalLen;
            if (frag.rangeInElement != nil) {
                fragEnd = uif_location_offset(frag.rangeInElement.endLocation);
            }
            if (docLength > 0 && fragEnd < docLength) y += paragraphSpacing;
        }

        for (NSUInteger i = 0; i < boxCount; i++) {
            UIFLineBox box = boxes[i];
            NSRange lineRange = box.range;
            CFIndex linePos = (CFIndex)lineRange.location;
            CFIndex trimmedCount = box.trimmedCount;
            CTLineRef line = CTTypesetterCreateLine(typesetter, CFRangeMake(linePos, trimmedCount));
            BOOL pass2Hyphenated = NO;
            if (box.isHyphenated && line != NULL) {
                UIFHyphenateLineFn hfn = uif_hyphenate_line_fn();
                CTLineRef hline = hfn ? hfn(0.0, line, linePos, trimmedCount, CFSTR("-")) : NULL;
                if (hline != NULL) {
                    CFRelease(line);
                    line = hline;
                    pass2Hyphenated = YES;
                }
            }
            if (alignment == NSTextAlignmentJustified &&
                (box.range.location + box.range.length < totalLen) &&
                trimmedCount > 0 && line != NULL) {
                CGFloat indent2 = 0.0;
                CGFloat available2;
                if (tailIndent > 0.0) available2 = tailIndent - firstLineHeadIndent;
                else available2 = baseAreaWidth - firstLineHeadIndent + tailIndent;
                (void)indent2;
                if (available2 < 1.0) available2 = 1.0;
                CTLineRef justified = CTLineCreateJustifiedLine(line, 1.0, (double)available2);
                if (justified != NULL) {
                    CFRelease(line);
                    line = justified;
                }
            }
            BOOL pass2Truncated = NO;
            if (box.isTruncated && line != NULL) {
                UIFTightenLineFn tightFn = uif_tighten_line_fn();
                CTLineRef tightenLine = tightFn ? tightFn(1.0, 0.0, line, 3) : NULL;
                CTLineRef truncatedLine = NULL;
                if (tightenLine != NULL) {
                    CTLineRef ellipsisLine = uif_create_ellipsis_line(as, linePos);
                    CTLineTruncationType ttype = kCTLineTruncationEnd;
                    if (lineBreakMode == NSLineBreakByTruncatingHead) ttype = kCTLineTruncationStart;
                    else if (lineBreakMode == NSLineBreakByTruncatingMiddle) ttype = kCTLineTruncationMiddle;
                    if (ellipsisLine != NULL) {
                        truncatedLine = CTLineCreateTruncatedLine(tightenLine, (double)box.truncWidth, ttype, ellipsisLine);
                        CFRelease(ellipsisLine);
                    }
                    CFRelease(tightenLine);
                }
                if (truncatedLine != NULL) {
                    CFRelease(line);
                    line = truncatedLine;
                    pass2Truncated = YES;
                }
            }
            NSTextLineFragment *lf = [[NSTextLineFragment alloc] initWithAttributedString:layoutAS range:lineRange];
            NSString *lineContent = (trimmedCount > 0)
                ? [str substringWithRange:NSMakeRange((NSUInteger)linePos, (NSUInteger)trimmedCount)]
                : @"";
            NSString *rawLine = [str substringWithRange:lineRange];
            BOOL wrapped = (boxCount > 1);
            BOOL multiFont = uif_range_has_multiple_fonts(layoutAS, NSMakeRange((NSUInteger)linePos, (NSUInteger)trimmedCount));
            BOOL attachmentLine = uif_range_has_attachment_attribute(layoutAS, NSMakeRange((NSUInteger)linePos, (NSUInteger)trimmedCount));
            BOOL useLineRef = wrapped || styleComplex || pass2Truncated || multiFont || pass2Hyphenated ||
                attachmentLine ||
                (trimmedCount > 0 && ([rawLine rangeOfString:@"\r\n"].location != NSNotFound ||
                                      [rawLine rangeOfString:@"\t"].location != NSNotFound));
            if (line && trimmedCount > 0 && useLineRef) {
                [lf setLineRef:(void *)line];
            } else if (line && trimmedCount > 0) {
                CFIndex totalGlyphs = (CFIndex)CTLineGetGlyphCount(line);
                if (totalGlyphs > 0) {
                    CGGlyph *glyphBuf = (CGGlyph *)malloc(sizeof(CGGlyph) * (NSUInteger)totalGlyphs);
                    CGSize *advBuf = (CGSize *)malloc(sizeof(CGSize) * (NSUInteger)totalGlyphs);
                    CFIndex glyphIndex = 0;
                    id fontObj = nil;
                    CFArrayRef runs = CTLineGetGlyphRuns(line);
                    CFIndex runCount = runs ? CFArrayGetCount(runs) : 0;
                    for (CFIndex ri = 0; ri < runCount; ri++) {
                        CTRunRef run = (CTRunRef)(uintptr_t)CFArrayGetValueAtIndex(runs, ri);
                        CFIndex runGlyphs = CTRunGetGlyphCount(run);
                        if (runGlyphs <= 0) continue;
                        if (glyphBuf && advBuf) {
                            CTRunGetGlyphs(run, CFRangeMake(0, runGlyphs), glyphBuf + glyphIndex);
                            CTRunGetAdvances(run, CFRangeMake(0, runGlyphs), advBuf + glyphIndex);
                        }
                        if (fontObj == nil) {
                            CTFontRef rf = CTRunGetFont(run);
                            if (rf != NULL) fontObj = (id)rf;
                        }
                        glyphIndex += runGlyphs;
                    }
                    CFIndex trailingWhitespace = 0;
                    for (CFIndex ci = (CFIndex)[lineContent length] - 1; ci >= 0; ci--) {
                        unichar ch = [lineContent characterAtIndex:(NSUInteger)ci];
                        if ([[NSCharacterSet whitespaceCharacterSet] characterIsMember:ch]) trailingWhitespace++;
                        else break;
                    }
                    if (trailingWhitespace > glyphIndex) trailingWhitespace = glyphIndex;
                    CFIndex nonElastic = glyphIndex - trailingWhitespace;
                    if (glyphBuf && advBuf) {
                        [lf setGlyphs:glyphBuf advances:advBuf count:(NSUInteger)nonElastic
                         elasticCount:(NSUInteger)trailingWhitespace font:fontObj];
                    }
                    if (glyphBuf) free(glyphBuf);
                    if (advBuf) free(advBuf);
                }
            }
            NSRect bounds = NSMakeRect(box.lineX - minLineX, box.y, box.width, box.height);
            [lf setTypographicBounds:bounds];
            [lf setGlyphOrigin:NSMakePoint(box.glyphOriginX, box.height - box.descent)];
            if (box.isTruncated) [lf setIsTruncated:YES];
            if (box.isHyphenated) [lf setIsHyphenated:YES];
            [lines addObject:lf];
            if (line) CFRelease(line);
        }
        if (hasExtraLine) {
            NSTextLineFragment *extra = [[NSTextLineFragment alloc]
                initWithAttributedString:layoutAS range:NSMakeRange(totalLen, 0)];
            NSRect bounds = NSMakeRect(extraX, extraY, 0.0, extraHeight);
            [extra setTypographicBounds:bounds];
            [extra setGlyphOrigin:NSMakePoint(0.0, extraAscent)];
            [lines addObject:extra];
        }
        frameMinX = minLineX;
        frameWidthOut = frameWidth;
        frameHeightOut = y;
        free(boxes);
        CFRelease(typesetter);
    } else {
        NSUInteger pos = 0;
        while (pos < totalLen) {
            NSUInteger end = pos + 1;
            NSRange lineRange = NSMakeRange(pos, end - pos);
            NSTextLineFragment *lf = [[NSTextLineFragment alloc] initWithAttributedString:layoutAS range:lineRange];
            NSRect bounds = NSMakeRect(0.0, y, kUIFDefaultGlyphAdvance, 14.0);
            [lf setTypographicBounds:bounds];
            [lf setGlyphOrigin:NSMakePoint(0.0, 11.0)];
            [lines addObject:lf];
            if (kUIFDefaultGlyphAdvance > maxLineW) maxLineW = kUIFDefaultGlyphAdvance;
            y += 14.0;
            pos = end;
        }
    }

    if (typesetter == NULL) {
        frameMinX = 0.0;
        frameWidthOut = maxLineW;
        frameHeightOut = y;
    }
    NSRect frame = NSMakeRect(pad + frameMinX, originY, frameWidthOut, frameHeightOut);
    [frag _applyLayoutWithLineFragments:lines
                                  frame:frame
                                  state:NSTextLayoutFragmentStateLayoutAvailable];
}

- (void)_recomputeUsageBounds {
    BOOL first = YES;
    CGFloat minX = 0.0, minY = 0.0, maxX = 0.0, maxY = 0.0;
    for (NSTextLayoutFragment *frag in _fragments) {
        if (frag.state != NSTextLayoutFragmentStateLayoutAvailable) continue;
        NSRect f = frag.layoutFragmentFrame;
        if (first) {
            minX = f.origin.x; minY = f.origin.y;
            maxX = f.origin.x + f.size.width; maxY = f.origin.y + f.size.height;
            first = NO;
        } else {
            minX = fmin(minX, f.origin.x); minY = fmin(minY, f.origin.y);
            maxX = fmax(maxX, f.origin.x + f.size.width);
            maxY = fmax(maxY, f.origin.y + f.size.height);
        }
    }
    NSRect usage = NSZeroRect;
    if (!first) {
        usage = NSMakeRect(minX, minY, maxX - minX, maxY - minY);
    } else if ([_textContentManager isKindOfClass:[NSTextContentStorage class]]) {
        if ([[(NSTextContentStorage *)_textContentManager attributedString] length] == 0) {
            CGFloat pad = uif_read_text_container_padding(_textContainer);
            usage = NSMakeRect(pad, 0.0, 0.0, 14.0);
        }
    }
    _usageBoundsForTextContainer = usage;
}

- (nullable NSTextLayoutFragment *)textLayoutFragmentForLocation:(id<NSTextLocation>)location {
    if (!location) return nil;
    [self _ensureFragmentList];
    for (NSTextLayoutFragment *frag in _fragments) {
        if ([frag.rangeInElement containsLocation:location]) {
            return frag;
        }
    }
    NSTextLayoutFragment *last = [_fragments lastObject];
    if (last && [location compare:last.rangeInElement.endLocation] == NSOrderedSame) {
        return last;
    }
    return nil;
}

- (nullable NSTextLayoutFragment *)textLayoutFragmentForPosition:(NSPoint)position {
    [self _ensureFragmentList];
    for (NSTextLayoutFragment *frag in _fragments) {
        if (frag.state == NSTextLayoutFragmentStateLayoutAvailable) {
            NSRect f = frag.layoutFragmentFrame;
            if (position.y >= f.origin.y && position.y <= f.origin.y + f.size.height) {
                return frag;
            }
        }
    }
    return [_fragments firstObject];
}

- (nullable id<NSTextLocation>)enumerateTextLayoutFragmentsFromLocation:(nullable id<NSTextLocation>)location
                                                                options:(NSTextLayoutFragmentEnumerationOptions)options
                                                             usingBlock:(BOOL (^)(NSTextLayoutFragment *layoutFragment))block {
    if (!block) return nil;
    [self _ensureFragmentList];
    NSUInteger count = [_fragments count];
    if (count == 0) return nil;

    BOOL reverse = (options & NSTextLayoutFragmentEnumerationOptionsReverse) != 0;
    BOOL ensuresLayout = (options & NSTextLayoutFragmentEnumerationOptionsEnsuresLayout) != 0;

    if (ensuresLayout) {
        CGFloat y = 0.0;
        for (NSTextLayoutFragment *frag in _fragments) {
            [self _layoutFragment:frag atOriginY:y];
            y += frag.layoutFragmentFrame.size.height;
        }
        [self _recomputeUsageBounds];
    }

    NSUInteger startOff = location ? uif_location_offset(location) : (reverse ? NSUIntegerMax : 0);
    id<NSTextLocation> lastLoc = nil;

    if (!reverse) {
        for (NSUInteger i = 0; i < count; i++) {
            NSTextLayoutFragment *frag = [_fragments objectAtIndex:i];
            NSUInteger fEnd = uif_location_offset(frag.rangeInElement.endLocation);
            if (location && fEnd <= startOff) continue;
            lastLoc = frag.rangeInElement.location;
            if (!block(frag)) break;
        }
    } else {
        for (NSInteger i = (NSInteger)count - 1; i >= 0; i--) {
            NSTextLayoutFragment *frag = [_fragments objectAtIndex:(NSUInteger)i];
            NSUInteger fStart = uif_location_offset(frag.rangeInElement.location);
            if (location && fStart >= startOff) continue;
            lastLoc = frag.rangeInElement.location;
            if (!block(frag)) break;
        }
    }
    return lastLoc;
}

- (void)invalidateLayoutForRange:(NSTextRange *)range {
    if (!range) return;
    for (NSTextLayoutFragment *frag in _fragments) {
        if ([frag.rangeInElement intersectsWithTextRange:range] || [range containsRange:frag.rangeInElement]) {
            [frag invalidateLayout];
        }
    }
    [self _recomputeUsageBounds];
}

- (void)ensureLayoutForRange:(NSTextRange *)range {
    (void)range;
    [self _ensureFragmentList];
    CGFloat y = 0.0;
    for (NSTextLayoutFragment *frag in _fragments) {
        [self _layoutFragment:frag atOriginY:y];
        y += frag.layoutFragmentFrame.size.height;
    }
    [self _recomputeUsageBounds];
}

- (void)ensureLayoutForBounds:(NSRect)bounds {
    (void)bounds;
    if (_textContentManager) {
        [self ensureLayoutForRange:_textContentManager.documentRange];
    }
}

- (void)invalidateRenderingAttributesForTextRange:(NSTextRange *)textRange {
    (void)textRange;
}

- (void)replaceContentsInRange:(NSTextRange *)range
              withTextElements:(NSArray *)textElements {
    [_textContentManager replaceContentsInRange:range withTextElements:textElements];
    [_fragments removeAllObjects];
    _fragmentsBuilt = NO;
    _usageBoundsForTextContainer = NSZeroRect;
}

- (void)replaceContentsInRange:(NSTextRange *)range
          withAttributedString:(NSAttributedString *)attributedString {
    if (!attributedString) return;
    NSTextParagraph *para = [[NSTextParagraph alloc] initWithAttributedString:attributedString];
    [self replaceContentsInRange:range withTextElements:@[para]];
}

@end
