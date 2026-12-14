/* SPDX-License-Identifier: MPL-2.0 */
#import "NSPersistentHistory-Private.h"
#import <Foundation/NSArray.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSString.h>

@implementation NSPersistentHistoryToken

- (id)_initWithNumbers:(NSDictionary *)numbers {
    _numbers = [[NSDictionary alloc] initWithDictionary:(numbers != nil ? numbers : [NSDictionary dictionary])];
    return self;
}

- (id)_initWithStoreID:(NSString *)storeID number:(int64_t)number {
    NSDictionary *numbers = [NSDictionary dictionaryWithObject:[NSNumber numberWithLongLong:number] forKey:storeID];
    return [self _initWithNumbers:numbers];
}

- (NSDictionary *)_numbers {
    return _numbers;
}

- (int64_t)_numberForStoreID:(NSString *)storeID {
    id value = [_numbers objectForKey:storeID];
    return value != nil ? [value longLongValue] : 0;
}

- (void)dealloc {
    [_numbers release];
    [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone {
    return [[NSPersistentHistoryToken allocWithZone:zone] _initWithNumbers:_numbers];
}

- (BOOL)isEqual:(id)other {
    if (self == other)
        return YES;
    if (![other isKindOfClass:[NSPersistentHistoryToken class]])
        return NO;
    return [_numbers isEqual:[(NSPersistentHistoryToken *)other _numbers]];
}

- (NSUInteger)hash {
    return [_numbers hash];
}

- (NSString *)description {
    NSMutableString *result = [NSMutableString stringWithString:@"<NSPersistentHistoryToken - {\n"];
    NSArray *keys = [[_numbers allKeys] sortedArrayUsingSelector:@selector(compare:)];
    for (NSString *key in keys)
        [result appendFormat:@"    \"%@\" = %@;\n", key, [_numbers objectForKey:key]];
    [result appendString:@"}>"];
    return result;
}

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeObject:_numbers forKey:@"numbers"];
}

- (id)initWithCoder:(NSCoder *)coder {
    NSDictionary *numbers = [coder decodeObjectOfClass:[NSDictionary class] forKey:@"numbers"];
    return [self _initWithNumbers:numbers];
}

@end
