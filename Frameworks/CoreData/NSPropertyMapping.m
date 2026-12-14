/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreData/NSPropertyMapping.h>

@implementation NSPropertyMapping

- (void)dealloc {
    [_name release];
    [_valueExpression release];
    [_userInfo release];
    [super dealloc];
}

- (NSString *)name { return _name; }
- (NSExpression *)valueExpression { return _valueExpression; }
- (NSDictionary *)userInfo { return _userInfo; }

- (void)setName:(NSString *)value {
    value = [value copy];
    [_name release];
    _name = value;
}

- (void)setValueExpression:(NSExpression *)value {
    value = [value retain];
    [_valueExpression release];
    _valueExpression = value;
}

- (void)setUserInfo:(NSDictionary *)value {
    value = [value copy];
    [_userInfo release];
    _userInfo = value;
}

@end
