/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTextRange implementation (TextKit 2 location interval). */
#import "NSTextRange.h"

@implementation NSTextRange

- (instancetype)initWithLocation:(id<NSTextLocation>)location
                     endLocation:(id<NSTextLocation>)endLocation {
    if (location == nil)
        return nil;
    if (endLocation == nil)
        endLocation = location;
    if ([location compare:endLocation] == NSOrderedDescending)
        return nil;
    self = [super init];
    if (self != nil) {
        _location = [location retain];
        _endLocation = [endLocation retain];
    }
    return self;
}

- (instancetype)initWithLocation:(id<NSTextLocation>)location {
    return [self initWithLocation:location endLocation:location];
}

- (void)dealloc {
    [_location release];
    [_endLocation release];
    [super dealloc];
}

- (id<NSTextLocation>)location {
    return _location;
}

- (id<NSTextLocation>)endLocation {
    return _endLocation;
}

- (BOOL)isEmpty {
    return [_location compare:_endLocation] == NSOrderedSame;
}

- (BOOL)isEqualToTextRange:(NSTextRange *)textRange {
    if (textRange == nil)
        return NO;
    return [_location compare:textRange.location] == NSOrderedSame &&
           [_endLocation compare:textRange.endLocation] == NSOrderedSame;
}

- (BOOL)isEqual:(id)object {
    if (self == object)
        return YES;
    if (![object isKindOfClass:[NSTextRange class]])
        return NO;
    return [self isEqualToTextRange:object];
}

- (NSUInteger)hash {
    return [(id)_location hash] ^ [(id)_endLocation hash];
}

- (BOOL)containsLocation:(id<NSTextLocation>)location {
    if (location == nil)
        return NO;
    return [_location compare:location] != NSOrderedDescending &&
           [location compare:_endLocation] == NSOrderedAscending;
}

- (BOOL)containsRange:(NSTextRange *)textRange {
    if (textRange == nil)
        return NO;
    return [_location compare:textRange.location] != NSOrderedDescending &&
           [textRange.endLocation compare:_endLocation] != NSOrderedDescending;
}

- (BOOL)intersectsWithTextRange:(NSTextRange *)textRange {
    if (textRange == nil)
        return NO;
    return [_location compare:textRange.endLocation] == NSOrderedAscending &&
           [textRange.location compare:_endLocation] == NSOrderedAscending;
}

static id<NSTextLocation> sl_text_earlier(id<NSTextLocation> a, id<NSTextLocation> b) {
    return [a compare:b] == NSOrderedDescending ? b : a;
}

static id<NSTextLocation> sl_text_later(id<NSTextLocation> a, id<NSTextLocation> b) {
    return [a compare:b] == NSOrderedAscending ? b : a;
}

- (NSTextRange *)textRangeByFormingUnionWithTextRange:(NSTextRange *)textRange {
    if (textRange == nil)
        return self;
    id<NSTextLocation> start = sl_text_earlier(_location, textRange.location);
    id<NSTextLocation> end = sl_text_later(_endLocation, textRange.endLocation);
    return [[[NSTextRange alloc] initWithLocation:start endLocation:end] autorelease];
}

- (NSTextRange *)textRangeByIntersectingWithTextRange:(NSTextRange *)textRange {
    if (textRange == nil)
        return nil;
    id<NSTextLocation> start = sl_text_later(_location, textRange.location);
    id<NSTextLocation> end = sl_text_earlier(_endLocation, textRange.endLocation);
    if ([start compare:end] == NSOrderedDescending)
        return nil;
    return [[[NSTextRange alloc] initWithLocation:start endLocation:end] autorelease];
}

@end
