/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * Clean-room Contacts.framework implementation for EdenOS.
 */

#import "Contacts.h"

NSString *const CNErrorDomain = @"CNErrorDomain";

NSString *const CNContactIdentifierKey = @"identifier";
NSString *const CNContactNamePrefixKey = @"namePrefix";
NSString *const CNContactGivenNameKey = @"givenName";
NSString *const CNContactMiddleNameKey = @"middleName";
NSString *const CNContactFamilyNameKey = @"familyName";
NSString *const CNContactNameSuffixKey = @"nameSuffix";
NSString *const CNContactNicknameKey = @"nickname";
NSString *const CNContactOrganizationNameKey = @"organizationName";
NSString *const CNContactPhoneNumbersKey = @"phoneNumbers";
NSString *const CNContactEmailAddressesKey = @"emailAddresses";
NSString *const CNContactPostalAddressesKey = @"postalAddresses";

NSString *const CNLabelHome = @"_$!<Home>!$_";
NSString *const CNLabelWork = @"_$!<Work>!$_";
NSString *const CNLabelOther = @"_$!<Other>!$_";
NSString *const CNLabelEmailiCloud = @"iCloud";

@implementation NSString (Contacts)
@end

#pragma mark - CNLabeledValue

@implementation CNLabeledValue {
    NSString *_identifier;
    NSString *_label;
    id<NSCopying, NSSecureCoding> _value;
}

+ (BOOL)supportsSecureCoding {
    return YES;
}

+ (instancetype)labeledValueWithLabel:(nullable NSString *)label value:(id)value {
    return [[[self alloc] initWithLabel:label value:value] autorelease];
}

- (instancetype)initWithIdentifier:(NSString *)identifier
                             label:(nullable NSString *)label
                             value:(id)value {
    self = [super init];
    if (self != nil) {
        _identifier = [identifier copy];
        _label = [label copy];
        _value = [value copyWithZone:NULL];
    }
    return self;
}

- (instancetype)initWithLabel:(nullable NSString *)label value:(id)value {
    NSString *uuid = [[NSUUID UUID] UUIDString];
    return [self initWithIdentifier:uuid label:label value:value];
}

- (nullable instancetype)initWithCoder:(NSCoder *)coder {
    NSString *ident = [coder decodeObjectOfClass:[NSString class] forKey:@"identifier"];
    NSString *lbl = [coder decodeObjectOfClass:[NSString class] forKey:@"label"];
    id val = [coder decodeObjectForKey:@"value"];
    if (ident == nil) {
        ident = [[NSUUID UUID] UUIDString];
    }
    return [self initWithIdentifier:ident label:lbl value:val];
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeObject:_identifier forKey:@"identifier"];
    if (_label != nil) {
        [coder encodeObject:_label forKey:@"label"];
    }
    if (_value != nil) {
        [coder encodeObject:_value forKey:@"value"];
    }
}

- (void)dealloc {
    [_identifier release];
    [_label release];
    [_value release];
    [super dealloc];
}

- (NSString *)identifier {
    return _identifier;
}

- (nullable NSString *)label {
    return _label;
}

- (id)value {
    return _value;
}

- (id)copyWithZone:(nullable NSZone *)zone {
    (void)zone;
    return [self retain];
}

- (BOOL)isEqual:(id)object {
    if (self == object) {
        return YES;
    }
    if (![object isKindOfClass:[CNLabeledValue class]]) {
        return NO;
    }
    CNLabeledValue *other = (CNLabeledValue *)object;
    BOOL idEq = (_identifier == other->_identifier) || [_identifier isEqualToString:other->_identifier];
    BOOL lblEq = (_label == other->_label) || [_label isEqualToString:other->_label];
    BOOL valEq = (_value == other->_value) || [(id)_value isEqual:other->_value];
    return idEq && lblEq && valEq;
}

- (NSUInteger)hash {
    return [_identifier hash] ^ [_label hash] ^ [(id)_value hash];
}

- (instancetype)labeledValueBySettingLabel:(nullable NSString *)label {
    return [[[[self class] alloc] initWithIdentifier:_identifier label:label value:_value] autorelease];
}

- (instancetype)labeledValueBySettingValue:(id)value {
    return [[[[self class] alloc] initWithIdentifier:_identifier label:_label value:value] autorelease];
}

- (instancetype)labeledValueBySettingLabel:(nullable NSString *)label value:(id)value {
    return [[[[self class] alloc] initWithIdentifier:_identifier label:label value:value] autorelease];
}

+ (NSString *)localizedStringForLabel:(NSString *)label {
    if (label == nil) {
        return @"";
    }
    if ([label hasPrefix:@"_$!<"] && [label hasSuffix:@">!$_"] && [label length] > 8) {
        NSString *inner = [label substringWithRange:NSMakeRange(4, [label length] - 8)];
        return [inner lowercaseString];
    }
    return label;
}

@end

#pragma mark - CNPhoneNumber

@implementation CNPhoneNumber {
    NSString *_stringValue;
}

+ (BOOL)supportsSecureCoding {
    return YES;
}

+ (instancetype)phoneNumberWithStringValue:(NSString *)stringValue {
    return [[[self alloc] initWithStringValue:stringValue] autorelease];
}

- (instancetype)initWithStringValue:(NSString *)string {
    self = [super init];
    if (self != nil) {
        _stringValue = string != nil ? [string copy] : @"";
    }
    return self;
}

- (nullable instancetype)initWithCoder:(NSCoder *)coder {
    NSString *s = [coder decodeObjectOfClass:[NSString class] forKey:@"stringValue"];
    return [self initWithStringValue:s != nil ? s : @""];
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeObject:_stringValue forKey:@"stringValue"];
}

- (void)dealloc {
    [_stringValue release];
    [super dealloc];
}

- (NSString *)stringValue {
    return _stringValue;
}

- (id)copyWithZone:(nullable NSZone *)zone {
    (void)zone;
    return [self retain];
}

- (BOOL)isEqual:(id)object {
    if (self == object) {
        return YES;
    }
    if (![object isKindOfClass:[CNPhoneNumber class]]) {
        return NO;
    }
    CNPhoneNumber *other = (CNPhoneNumber *)object;
    return [_stringValue isEqualToString:other->_stringValue];
}

- (NSUInteger)hash {
    return [_stringValue hash];
}

@end

#pragma mark - CNPostalAddress & CNMutablePostalAddress

@implementation CNPostalAddress {
@protected
    NSString *_street;
    NSString *_subLocality;
    NSString *_city;
    NSString *_subAdministrativeArea;
    NSString *_state;
    NSString *_postalCode;
    NSString *_country;
    NSString *_ISOCountryCode;
}

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _street = @"";
        _subLocality = @"";
        _city = @"";
        _subAdministrativeArea = @"";
        _state = @"";
        _postalCode = @"";
        _country = @"";
        _ISOCountryCode = @"";
    }
    return self;
}

- (void)_copyFieldsFrom:(CNPostalAddress *)other {
    [_street release];
    _street = [other->_street copy];
    [_subLocality release];
    _subLocality = [other->_subLocality copy];
    [_city release];
    _city = [other->_city copy];
    [_subAdministrativeArea release];
    _subAdministrativeArea = [other->_subAdministrativeArea copy];
    [_state release];
    _state = [other->_state copy];
    [_postalCode release];
    _postalCode = [other->_postalCode copy];
    [_country release];
    _country = [other->_country copy];
    [_ISOCountryCode release];
    _ISOCountryCode = [other->_ISOCountryCode copy];
}

- (nullable instancetype)initWithCoder:(NSCoder *)coder {
    self = [self init];
    if (self != nil) {
        NSString *v = nil;
        if ((v = [coder decodeObjectOfClass:[NSString class] forKey:@"street"]) != nil) {
            [_street release];
            _street = [v copy];
        }
        if ((v = [coder decodeObjectOfClass:[NSString class] forKey:@"subLocality"]) != nil) {
            [_subLocality release];
            _subLocality = [v copy];
        }
        if ((v = [coder decodeObjectOfClass:[NSString class] forKey:@"city"]) != nil) {
            [_city release];
            _city = [v copy];
        }
        if ((v = [coder decodeObjectOfClass:[NSString class] forKey:@"subAdministrativeArea"]) != nil) {
            [_subAdministrativeArea release];
            _subAdministrativeArea = [v copy];
        }
        if ((v = [coder decodeObjectOfClass:[NSString class] forKey:@"state"]) != nil) {
            [_state release];
            _state = [v copy];
        }
        if ((v = [coder decodeObjectOfClass:[NSString class] forKey:@"postalCode"]) != nil) {
            [_postalCode release];
            _postalCode = [v copy];
        }
        if ((v = [coder decodeObjectOfClass:[NSString class] forKey:@"country"]) != nil) {
            [_country release];
            _country = [v copy];
        }
        if ((v = [coder decodeObjectOfClass:[NSString class] forKey:@"ISOCountryCode"]) != nil) {
            [_ISOCountryCode release];
            _ISOCountryCode = [v copy];
        }
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeObject:_street forKey:@"street"];
    [coder encodeObject:_subLocality forKey:@"subLocality"];
    [coder encodeObject:_city forKey:@"city"];
    [coder encodeObject:_subAdministrativeArea forKey:@"subAdministrativeArea"];
    [coder encodeObject:_state forKey:@"state"];
    [coder encodeObject:_postalCode forKey:@"postalCode"];
    [coder encodeObject:_country forKey:@"country"];
    [coder encodeObject:_ISOCountryCode forKey:@"ISOCountryCode"];
}

- (void)dealloc {
    [_street release];
    [_subLocality release];
    [_city release];
    [_subAdministrativeArea release];
    [_state release];
    [_postalCode release];
    [_country release];
    [_ISOCountryCode release];
    [super dealloc];
}

- (NSString *)street {
    return _street;
}

- (NSString *)subLocality {
    return _subLocality;
}

- (NSString *)city {
    return _city;
}

- (NSString *)subAdministrativeArea {
    return _subAdministrativeArea;
}

- (NSString *)state {
    return _state;
}

- (NSString *)postalCode {
    return _postalCode;
}

- (NSString *)country {
    return _country;
}

- (NSString *)ISOCountryCode {
    return _ISOCountryCode;
}

- (id)copyWithZone:(nullable NSZone *)zone {
    (void)zone;
    CNPostalAddress *copy = [[CNPostalAddress alloc] init];
    [copy _copyFieldsFrom:self];
    return copy;
}

- (id)mutableCopyWithZone:(nullable NSZone *)zone {
    (void)zone;
    CNMutablePostalAddress *copy = [[CNMutablePostalAddress alloc] init];
    [copy _copyFieldsFrom:self];
    return copy;
}

@end

@implementation CNMutablePostalAddress

- (void)setStreet:(NSString *)street {
    NSString *next = street != nil ? [street copy] : @"";
    [_street release];
    _street = next;
}

- (void)setSubLocality:(NSString *)subLocality {
    NSString *next = subLocality != nil ? [subLocality copy] : @"";
    [_subLocality release];
    _subLocality = next;
}

- (void)setCity:(NSString *)city {
    NSString *next = city != nil ? [city copy] : @"";
    [_city release];
    _city = next;
}

- (void)setSubAdministrativeArea:(NSString *)subAdministrativeArea {
    NSString *next = subAdministrativeArea != nil ? [subAdministrativeArea copy] : @"";
    [_subAdministrativeArea release];
    _subAdministrativeArea = next;
}

- (void)setState:(NSString *)state {
    NSString *next = state != nil ? [state copy] : @"";
    [_state release];
    _state = next;
}

- (void)setPostalCode:(NSString *)postalCode {
    NSString *next = postalCode != nil ? [postalCode copy] : @"";
    [_postalCode release];
    _postalCode = next;
}

- (void)setCountry:(NSString *)country {
    NSString *next = country != nil ? [country copy] : @"";
    [_country release];
    _country = next;
}

- (void)setISOCountryCode:(NSString *)ISOCountryCode {
    NSString *next = ISOCountryCode != nil ? [ISOCountryCode copy] : @"";
    [_ISOCountryCode release];
    _ISOCountryCode = next;
}

@end

#pragma mark - CNContact & CNMutableContact

@implementation CNContact {
@protected
    NSString *_identifier;
    CNContactType _contactType;
    NSString *_namePrefix;
    NSString *_givenName;
    NSString *_middleName;
    NSString *_familyName;
    NSString *_nameSuffix;
    NSString *_nickname;
    NSString *_organizationName;
    NSArray<CNLabeledValue *> *_phoneNumbers;
    NSArray<CNLabeledValue *> *_emailAddresses;
    NSArray<CNLabeledValue *> *_postalAddresses;
}

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _identifier = [[[NSUUID UUID] UUIDString] copy];
        _contactType = CNContactTypePerson;
        _namePrefix = @"";
        _givenName = @"";
        _middleName = @"";
        _familyName = @"";
        _nameSuffix = @"";
        _nickname = @"";
        _organizationName = @"";
        _phoneNumbers = [[NSArray alloc] init];
        _emailAddresses = [[NSArray alloc] init];
        _postalAddresses = [[NSArray alloc] init];
    }
    return self;
}

- (void)_copyFieldsFrom:(CNContact *)other {
    [_identifier release];
    _identifier = [other->_identifier copy];
    _contactType = other->_contactType;
    [_namePrefix release];
    _namePrefix = [other->_namePrefix copy];
    [_givenName release];
    _givenName = [other->_givenName copy];
    [_middleName release];
    _middleName = [other->_middleName copy];
    [_familyName release];
    _familyName = [other->_familyName copy];
    [_nameSuffix release];
    _nameSuffix = [other->_nameSuffix copy];
    [_nickname release];
    _nickname = [other->_nickname copy];
    [_organizationName release];
    _organizationName = [other->_organizationName copy];
    [_phoneNumbers release];
    _phoneNumbers = [other->_phoneNumbers copy];
    [_emailAddresses release];
    _emailAddresses = [other->_emailAddresses copy];
    [_postalAddresses release];
    _postalAddresses = [other->_postalAddresses copy];
}

- (nullable instancetype)initWithCoder:(NSCoder *)coder {
    self = [self init];
    if (self != nil) {
        NSString *v = nil;
        if ((v = [coder decodeObjectOfClass:[NSString class] forKey:@"identifier"]) != nil) {
            [_identifier release];
            _identifier = [v copy];
        }
        _contactType = (CNContactType)[coder decodeIntegerForKey:@"contactType"];
        if ((v = [coder decodeObjectOfClass:[NSString class] forKey:@"namePrefix"]) != nil) {
            [_namePrefix release];
            _namePrefix = [v copy];
        }
        if ((v = [coder decodeObjectOfClass:[NSString class] forKey:@"givenName"]) != nil) {
            [_givenName release];
            _givenName = [v copy];
        }
        if ((v = [coder decodeObjectOfClass:[NSString class] forKey:@"middleName"]) != nil) {
            [_middleName release];
            _middleName = [v copy];
        }
        if ((v = [coder decodeObjectOfClass:[NSString class] forKey:@"familyName"]) != nil) {
            [_familyName release];
            _familyName = [v copy];
        }
        if ((v = [coder decodeObjectOfClass:[NSString class] forKey:@"nameSuffix"]) != nil) {
            [_nameSuffix release];
            _nameSuffix = [v copy];
        }
        if ((v = [coder decodeObjectOfClass:[NSString class] forKey:@"nickname"]) != nil) {
            [_nickname release];
            _nickname = [v copy];
        }
        if ((v = [coder decodeObjectOfClass:[NSString class] forKey:@"organizationName"]) != nil) {
            [_organizationName release];
            _organizationName = [v copy];
        }
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeObject:_identifier forKey:@"identifier"];
    [coder encodeInteger:_contactType forKey:@"contactType"];
    [coder encodeObject:_namePrefix forKey:@"namePrefix"];
    [coder encodeObject:_givenName forKey:@"givenName"];
    [coder encodeObject:_middleName forKey:@"middleName"];
    [coder encodeObject:_familyName forKey:@"familyName"];
    [coder encodeObject:_nameSuffix forKey:@"nameSuffix"];
    [coder encodeObject:_nickname forKey:@"nickname"];
    [coder encodeObject:_organizationName forKey:@"organizationName"];
    [coder encodeObject:_phoneNumbers forKey:@"phoneNumbers"];
    [coder encodeObject:_emailAddresses forKey:@"emailAddresses"];
    [coder encodeObject:_postalAddresses forKey:@"postalAddresses"];
}

- (void)dealloc {
    [_identifier release];
    [_namePrefix release];
    [_givenName release];
    [_middleName release];
    [_familyName release];
    [_nameSuffix release];
    [_nickname release];
    [_organizationName release];
    [_phoneNumbers release];
    [_emailAddresses release];
    [_postalAddresses release];
    [super dealloc];
}

- (NSString *)identifier {
    return _identifier;
}

- (CNContactType)contactType {
    return _contactType;
}

- (NSString *)namePrefix {
    return _namePrefix;
}

- (NSString *)givenName {
    return _givenName;
}

- (NSString *)middleName {
    return _middleName;
}

- (NSString *)familyName {
    return _familyName;
}

- (NSString *)nameSuffix {
    return _nameSuffix;
}

- (NSString *)nickname {
    return _nickname;
}

- (NSString *)organizationName {
    return _organizationName;
}

- (NSArray<CNLabeledValue *> *)phoneNumbers {
    return _phoneNumbers;
}

- (NSArray<CNLabeledValue *> *)emailAddresses {
    return _emailAddresses;
}

- (NSArray<CNLabeledValue *> *)postalAddresses {
    return _postalAddresses;
}

- (BOOL)isKeyAvailable:(NSString *)key {
    return key != nil;
}

- (BOOL)areKeysAvailable:(NSArray<id<CNKeyDescriptor>> *)keyDescriptors {
    (void)keyDescriptors;
    return YES;
}

- (id)copyWithZone:(nullable NSZone *)zone {
    (void)zone;
    CNContact *copy = [[CNContact alloc] init];
    [copy _copyFieldsFrom:self];
    return copy;
}

- (id)mutableCopyWithZone:(nullable NSZone *)zone {
    (void)zone;
    CNMutableContact *copy = [[CNMutableContact alloc] init];
    [copy _copyFieldsFrom:self];
    return copy;
}

@end

@implementation CNMutableContact

- (void)setContactType:(CNContactType)contactType {
    _contactType = contactType;
}

- (void)setNamePrefix:(NSString *)namePrefix {
    NSString *next = namePrefix != nil ? [namePrefix copy] : @"";
    [_namePrefix release];
    _namePrefix = next;
}

- (void)setGivenName:(NSString *)givenName {
    NSString *next = givenName != nil ? [givenName copy] : @"";
    [_givenName release];
    _givenName = next;
}

- (void)setMiddleName:(NSString *)middleName {
    NSString *next = middleName != nil ? [middleName copy] : @"";
    [_middleName release];
    _middleName = next;
}

- (void)setFamilyName:(NSString *)familyName {
    NSString *next = familyName != nil ? [familyName copy] : @"";
    [_familyName release];
    _familyName = next;
}

- (void)setNameSuffix:(NSString *)nameSuffix {
    NSString *next = nameSuffix != nil ? [nameSuffix copy] : @"";
    [_nameSuffix release];
    _nameSuffix = next;
}

- (void)setNickname:(NSString *)nickname {
    NSString *next = nickname != nil ? [nickname copy] : @"";
    [_nickname release];
    _nickname = next;
}

- (void)setOrganizationName:(NSString *)organizationName {
    NSString *next = organizationName != nil ? [organizationName copy] : @"";
    [_organizationName release];
    _organizationName = next;
}

- (void)setPhoneNumbers:(NSArray<CNLabeledValue *> *)phoneNumbers {
    NSArray<CNLabeledValue *> *next = phoneNumbers != nil ? [phoneNumbers copy] : [[NSArray alloc] init];
    [_phoneNumbers release];
    _phoneNumbers = next;
}

- (void)setEmailAddresses:(NSArray<CNLabeledValue *> *)emailAddresses {
    NSArray<CNLabeledValue *> *next = emailAddresses != nil ? [emailAddresses copy] : [[NSArray alloc] init];
    [_emailAddresses release];
    _emailAddresses = next;
}

- (void)setPostalAddresses:(NSArray<CNLabeledValue *> *)postalAddresses {
    NSArray<CNLabeledValue *> *next = postalAddresses != nil ? [postalAddresses copy] : [[NSArray alloc] init];
    [_postalAddresses release];
    _postalAddresses = next;
}

@end

#pragma mark - CNFetchRequest & CNContactFetchRequest

@implementation CNFetchRequest
@end

@implementation CNContactFetchRequest {
    NSPredicate *_predicate;
    NSArray<id<CNKeyDescriptor>> *_keysToFetch;
    BOOL _mutableObjects;
    BOOL _unifyResults;
    CNContactSortOrder _sortOrder;
}

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (instancetype)initWithKeysToFetch:(NSArray<id<CNKeyDescriptor>> *)keysToFetch {
    self = [super init];
    if (self != nil) {
        _predicate = nil;
        _keysToFetch = keysToFetch != nil ? [keysToFetch copy] : [[NSArray alloc] init];
        _mutableObjects = NO;
        _unifyResults = YES;
        _sortOrder = CNContactSortOrderNone;
    }
    return self;
}

- (nullable instancetype)initWithCoder:(NSCoder *)coder {
    NSArray *keys = [coder decodeObjectOfClass:[NSArray class] forKey:@"keysToFetch"];
    self = [self initWithKeysToFetch:keys != nil ? keys : [NSArray array]];
    if (self != nil) {
        _mutableObjects = [coder decodeBoolForKey:@"mutableObjects"];
        _unifyResults = [coder decodeBoolForKey:@"unifyResults"];
        _sortOrder = (CNContactSortOrder)[coder decodeIntegerForKey:@"sortOrder"];
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeObject:_keysToFetch forKey:@"keysToFetch"];
    [coder encodeBool:_mutableObjects forKey:@"mutableObjects"];
    [coder encodeBool:_unifyResults forKey:@"unifyResults"];
    [coder encodeInteger:_sortOrder forKey:@"sortOrder"];
}

- (void)dealloc {
    [_predicate release];
    [_keysToFetch release];
    [super dealloc];
}

- (nullable NSPredicate *)predicate {
    return _predicate;
}

- (void)setPredicate:(nullable NSPredicate *)predicate {
    NSPredicate *next = [predicate copy];
    [_predicate release];
    _predicate = next;
}

- (NSArray<id<CNKeyDescriptor>> *)keysToFetch {
    return _keysToFetch;
}

- (void)setKeysToFetch:(NSArray<id<CNKeyDescriptor>> *)keysToFetch {
    NSArray<id<CNKeyDescriptor>> *next = keysToFetch != nil ? [keysToFetch copy] : [[NSArray alloc] init];
    [_keysToFetch release];
    _keysToFetch = next;
}

- (BOOL)mutableObjects {
    return _mutableObjects;
}

- (void)setMutableObjects:(BOOL)mutableObjects {
    _mutableObjects = mutableObjects;
}

- (BOOL)unifyResults {
    return _unifyResults;
}

- (void)setUnifyResults:(BOOL)unifyResults {
    _unifyResults = unifyResults;
}

- (CNContactSortOrder)sortOrder {
    return _sortOrder;
}

- (void)setSortOrder:(CNContactSortOrder)sortOrder {
    _sortOrder = sortOrder;
}

@end

#pragma mark - CNContactFormatter

@interface _CNFormatterKeyDescriptor : NSObject <CNKeyDescriptor>
@property (readonly, copy, nonatomic) NSArray<NSString *> *keys;
- (instancetype)initWithKeys:(NSArray<NSString *> *)keys;
@end

@implementation _CNFormatterKeyDescriptor {
    NSArray<NSString *> *_keys;
}

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (instancetype)initWithKeys:(NSArray<NSString *> *)keys {
    self = [super init];
    if (self != nil) {
        _keys = [keys copy];
    }
    return self;
}

- (nullable instancetype)initWithCoder:(NSCoder *)coder {
    NSArray *keys = [coder decodeObjectOfClass:[NSArray class] forKey:@"keys"];
    return [self initWithKeys:keys != nil ? keys : [NSArray array]];
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeObject:_keys forKey:@"keys"];
}

- (void)dealloc {
    [_keys release];
    [super dealloc];
}

- (NSArray<NSString *> *)keys {
    return _keys;
}

- (id)copyWithZone:(nullable NSZone *)zone {
    (void)zone;
    return [self retain];
}

@end

@implementation CNContactFormatter {
    CNContactFormatterStyle _style;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _style = CNContactFormatterStyleFullName;
    }
    return self;
}

- (CNContactFormatterStyle)style {
    return _style;
}

- (void)setStyle:(CNContactFormatterStyle)style {
    _style = style;
}

+ (id<CNKeyDescriptor>)descriptorForRequiredKeysForStyle:(CNContactFormatterStyle)style {
    (void)style;
    NSArray<NSString *> *keys = @[
        CNContactNamePrefixKey,
        CNContactGivenNameKey,
        CNContactMiddleNameKey,
        CNContactFamilyNameKey,
        CNContactNameSuffixKey,
        CNContactOrganizationNameKey,
    ];
    return [[[_CNFormatterKeyDescriptor alloc] initWithKeys:keys] autorelease];
}

+ (nullable NSString *)stringFromContact:(CNContact *)contact style:(CNContactFormatterStyle)style {
    (void)style;
    if (contact == nil) {
        return nil;
    }
    NSMutableArray *parts = [NSMutableArray array];
    if ([contact.namePrefix length] > 0) {
        [parts addObject:contact.namePrefix];
    }
    if ([contact.givenName length] > 0) {
        [parts addObject:contact.givenName];
    }
    if ([contact.middleName length] > 0) {
        [parts addObject:contact.middleName];
    }
    if ([contact.familyName length] > 0) {
        [parts addObject:contact.familyName];
    }
    if ([contact.nameSuffix length] > 0) {
        [parts addObject:contact.nameSuffix];
    }
    if ([parts count] > 0) {
        return [parts componentsJoinedByString:@" "];
    }
    if ([contact.organizationName length] > 0) {
        return contact.organizationName;
    }
    return nil;
}

- (nullable NSString *)stringFromContact:(CNContact *)contact {
    return [[self class] stringFromContact:contact style:_style];
}

- (nullable NSString *)stringForObjectValue:(nullable id)obj {
    if (![obj isKindOfClass:[CNContact class]]) {
        return nil;
    }
    return [self stringFromContact:(CNContact *)obj];
}

@end

#pragma mark - CNContactStore

@implementation CNContactStore

+ (CNAuthorizationStatus)authorizationStatusForEntityType:(CNEntityType)entityType {
    (void)entityType;
    return CNAuthorizationStatusAuthorized;
}

- (void)requestAccessForEntityType:(CNEntityType)entityType
                   completionHandler:(void (^)(BOOL granted, NSError *_Nullable error))completionHandler {
    (void)entityType;
    if (completionHandler != nil) {
        completionHandler(YES, nil);
    }
}

- (nullable NSArray<CNContact *> *)unifiedContactsMatchingPredicate:(NSPredicate *)predicate
                                                        keysToFetch:(NSArray<id<CNKeyDescriptor>> *)keys
                                                              error:(NSError *_Nullable *_Nullable)error {
    (void)predicate;
    (void)keys;
    if (error != NULL) {
        *error = nil;
    }
    return [NSArray array];
}

- (BOOL)enumerateContactsWithFetchRequest:(CNContactFetchRequest *)fetchRequest
                                    error:(NSError *_Nullable *_Nullable)error
                               usingBlock:(void (^)(CNContact *contact, BOOL *stop))block {
    (void)fetchRequest;
    (void)block;
    if (error != NULL) {
        *error = nil;
    }
    return YES;
}

@end
