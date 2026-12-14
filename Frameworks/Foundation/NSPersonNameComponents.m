/* SPDX-License-Identifier: MPL-2.0 */
/* ravynOS NSPersonNameComponents: clean-room from the public SDK header. */
#import <Foundation/NSPersonNameComponents.h>

@implementation NSPersonNameComponents

- (void)dealloc {
    [_namePrefix release];
    [_givenName release];
    [_middleName release];
    [_familyName release];
    [_nameSuffix release];
    [_nickname release];
    [_phoneticRepresentation release];
    [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone {
    NSPersonNameComponents *copy = [[NSPersonNameComponents allocWithZone:zone] init];
    copy->_namePrefix = [_namePrefix copy];
    copy->_givenName = [_givenName copy];
    copy->_middleName = [_middleName copy];
    copy->_familyName = [_familyName copy];
    copy->_nameSuffix = [_nameSuffix copy];
    copy->_nickname = [_nickname copy];
    copy->_phoneticRepresentation = [_phoneticRepresentation copy];
    return copy;
}

- (NSString *)namePrefix { return _namePrefix; }
- (NSString *)givenName { return _givenName; }
- (NSString *)middleName { return _middleName; }
- (NSString *)familyName { return _familyName; }
- (NSString *)nameSuffix { return _nameSuffix; }
- (NSString *)nickname { return _nickname; }
- (NSPersonNameComponents *)phoneticRepresentation { return _phoneticRepresentation; }

- (void)setString:(NSString *)value forIvar:(NSString **)ivar {
    NSString *old = *ivar;
    *ivar = [value copy];
    [old release];
}

- (void)setNamePrefix:(NSString *)value { [self setString:value forIvar:&_namePrefix]; }
- (void)setGivenName:(NSString *)value { [self setString:value forIvar:&_givenName]; }
- (void)setMiddleName:(NSString *)value { [self setString:value forIvar:&_middleName]; }
- (void)setFamilyName:(NSString *)value { [self setString:value forIvar:&_familyName]; }
- (void)setNameSuffix:(NSString *)value { [self setString:value forIvar:&_nameSuffix]; }
- (void)setNickname:(NSString *)value { [self setString:value forIvar:&_nickname]; }

- (void)setPhoneticRepresentation:(NSPersonNameComponents *)value {
    NSPersonNameComponents *old = _phoneticRepresentation;
    _phoneticRepresentation = [value copy];
    [old release];
}

@end
