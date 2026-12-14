/* ravynOS NSDateInterval, clean-room from the public SDK header and host behaviour. */
#import <Foundation/NSDateInterval.h>
#import <Foundation/NSException.h>
#import <Foundation/NSString.h>

@implementation NSDateInterval

- (instancetype)init {
    NSDate *now = [NSDate date];
    return [self initWithStartDate:now endDate:now];
}

- (instancetype)initWithStartDate:(NSDate *)startDate duration:(NSTimeInterval)duration {
    if (startDate == nil)
        [NSException raise:NSInternalInconsistencyException format:@"Invalid parameter not satisfying: startDate != nil"];
    if (duration < 0)
        [NSException raise:NSInternalInconsistencyException format:@"Invalid parameter not satisfying: duration >= 0"];
    NSDate *end = [startDate dateByAddingTimeInterval:duration];
    return [self initWithStartDate:startDate endDate:end];
}

- (instancetype)initWithStartDate:(NSDate *)startDate endDate:(NSDate *)endDate {
    if (startDate == nil)
        [NSException raise:NSInternalInconsistencyException format:@"Invalid parameter not satisfying: startDate != nil"];
    if (endDate == nil)
        [NSException raise:NSInternalInconsistencyException format:@"Invalid parameter not satisfying: endDate != nil"];
    if ([endDate compare:startDate] == NSOrderedAscending)
        [NSException raise:NSInternalInconsistencyException format:@"Invalid parameter not satisfying: endDate >= startDate"];
    self = [super init];
    if (self) {
        _startDate = [startDate copy];
        _endDate = [endDate copy];
    }
    return self;
}

- (void)dealloc {
    [_startDate release];
    [_endDate release];
    [super dealloc];
}

- (NSDate *)startDate { return _startDate; }
- (NSDate *)endDate { return _endDate; }
- (NSTimeInterval)duration { return [_endDate timeIntervalSinceDate:_startDate]; }

- (NSComparisonResult)compare:(NSDateInterval *)dateInterval {
    NSComparisonResult result = [_startDate compare:dateInterval->_startDate];
    if (result != NSOrderedSame)
        return result;
    NSTimeInterval mine = [self duration];
    NSTimeInterval theirs = [dateInterval duration];
    if (mine < theirs) return NSOrderedAscending;
    if (mine > theirs) return NSOrderedDescending;
    return NSOrderedSame;
}

- (BOOL)isEqualToDateInterval:(NSDateInterval *)dateInterval {
    if (dateInterval == nil) return NO;
    return [_startDate isEqualToDate:dateInterval->_startDate] && [_endDate isEqualToDate:dateInterval->_endDate];
}

- (BOOL)isEqual:(id)object {
    if (object == self) return YES;
    if (![object isKindOfClass:[NSDateInterval class]]) return NO;
    return [self isEqualToDateInterval:(NSDateInterval *)object];
}

- (NSUInteger)hash {
    return [_startDate hash] ^ [_endDate hash];
}

- (BOOL)intersectsDateInterval:(NSDateInterval *)dateInterval {
    if (dateInterval == nil) return NO;
    return [_startDate compare:dateInterval->_endDate] != NSOrderedDescending &&
           [dateInterval->_startDate compare:_endDate] != NSOrderedDescending;
}

- (NSDateInterval *)intersectionWithDateInterval:(NSDateInterval *)dateInterval {
    if (dateInterval == nil || ![self intersectsDateInterval:dateInterval]) return nil;
    NSDate *start = [_startDate compare:dateInterval->_startDate] == NSOrderedDescending ? _startDate : dateInterval->_startDate;
    NSDate *end = [_endDate compare:dateInterval->_endDate] == NSOrderedAscending ? _endDate : dateInterval->_endDate;
    return [[[NSDateInterval alloc] initWithStartDate:start endDate:end] autorelease];
}

- (BOOL)containsDate:(NSDate *)date {
    if (date == nil) return NO;
    return [date compare:_startDate] != NSOrderedAscending && [date compare:_endDate] != NSOrderedDescending;
}

- (id)copyWithZone:(NSZone *)zone {
    return [[NSDateInterval allocWithZone:zone] initWithStartDate:_startDate endDate:_endDate];
}

- (NSString *)description {
    return [NSString stringWithFormat:@"[%@, %@]", _startDate, _endDate];
}

+ (BOOL)supportsSecureCoding { return YES; }

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeObject:_startDate forKey:@"NS.startDate"];
    [coder encodeObject:_endDate forKey:@"NS.endDate"];
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    NSDate *start = [coder decodeObjectForKey:@"NS.startDate"];
    NSDate *end = [coder decodeObjectForKey:@"NS.endDate"];
    if (start == nil || end == nil) return nil;
    return [self initWithStartDate:start endDate:end];
}

@end
