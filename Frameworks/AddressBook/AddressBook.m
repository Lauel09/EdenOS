/* SPDX-License-Identifier: MPL-2.0 */
#import <AddressBook/AddressBook.h>
#include <dispatch/dispatch.h>

/* -------------------------------------------------------------------------- */
/* Constants (verified against host macOS AddressBook.framework runtime)      */
/* -------------------------------------------------------------------------- */

NSString *const kABUIDProperty = @"UID";
NSString *const kABCreationDateProperty = @"Creation";
NSString *const kABModificationDateProperty = @"Modification";

NSString *const kABFirstNameProperty = @"First";
NSString *const kABLastNameProperty = @"Last";
NSString *const kABMiddleNameProperty = @"Middle";
NSString *const kABOrganizationProperty = @"Organization";
NSString *const kABJobTitleProperty = @"JobTitle";
NSString *const kABNicknameProperty = @"Nickname";
NSString *const kABNoteProperty = @"Note";
NSString *const kABEmailProperty = @"Email";
NSString *const kABPhoneProperty = @"Phone";
NSString *const kABAddressProperty = @"Address";

NSString *const kABAddressStreetKey = @"Street";
NSString *const kABAddressCityKey = @"City";
NSString *const kABAddressStateKey = @"State";
NSString *const kABAddressZIPKey = @"ZIP";
NSString *const kABAddressCountryKey = @"Country";
NSString *const kABAddressCountryCodeKey = @"CountryCode";
NSString *const kABAddressHomeLabel = @"_$!<Home>!$_";
NSString *const kABAddressWorkLabel = @"_$!<Work>!$_";

NSString *const kABPersonFlags = @"ABPersonFlags";
NSString *const kABGroupNameProperty = @"GroupName";

NSString *const kABWorkLabel = @"_$!<Work>!$_";
NSString *const kABHomeLabel = @"_$!<Home>!$_";
NSString *const kABOtherLabel = @"_$!<Other>!$_";
NSString *const kABEmailWorkLabel = @"_$!<Work>!$_";
NSString *const kABEmailHomeLabel = @"_$!<Home>!$_";
NSString *const kABPhoneWorkLabel = @"_$!<Work>!$_";
NSString *const kABPhoneHomeLabel = @"_$!<Home>!$_";
NSString *const kABPhoneMobileLabel = @"_$!<Mobile>!$_";
NSString *const kABPhoneMainLabel = @"_$!<Main>!$_";

NSString *const kABDatabaseChangedNotification = @"ABDatabaseChangedNotification";
NSString *const kABDatabaseChangedExternallyNotification =
    @"ABDatabaseChangedExternallyNotification";
NSString *const kABInsertedRecords = @"ABInsertedRecords";
NSString *const kABUpdatedRecords = @"ABUpdatedRecords";
NSString *const kABDeletedRecords = @"ABDeletedRecords";

NSString *ABAddressBookErrorDomain = @"ABAddressBookErrorDomain";
NSString *ABMultiValueIdentifiersErrorKey = @"ABMultiValueIdentifiersErrorKey";

/* -------------------------------------------------------------------------- */
/* Internal helpers                                                           */
/* -------------------------------------------------------------------------- */

@interface ABAddressBook (ABInternal)
- (void)_markRecordUpdated:(ABRecord *)record;
@end

@interface ABRecord (ABInternal)
- (void)_setAddressBook:(ABAddressBook *)addressBook;
- (ABAddressBook *)_addressBook;
@end

static ABPropertyType ab_scalar_type_for_value(id val) {
    if ([val isKindOfClass:[NSString class]]) {
        return kABStringProperty;
    }
    if ([val isKindOfClass:[NSNumber class]]) {
        const char *t = [(NSNumber *)val objCType];
        if (t != NULL && (t[0] == 'f' || t[0] == 'd')) {
            return kABRealProperty;
        }
        return kABIntegerProperty;
    }
    if ([val isKindOfClass:[NSDate class]]) {
        return kABDateProperty;
    }
    if ([val isKindOfClass:[NSArray class]]) {
        return kABArrayProperty;
    }
    if ([val isKindOfClass:[NSDictionary class]]) {
        return kABDictionaryProperty;
    }
    if ([val isKindOfClass:[NSData class]]) {
        return kABDataProperty;
    }
    if ([val isKindOfClass:[NSDateComponents class]]) {
        return kABDateComponentsProperty;
    }
    return kABErrorInProperty;
}

static BOOL ab_value_matches_property_type(id value, ABPropertyType expected) {
    if (expected == kABErrorInProperty) {
        return YES;
    }
    if ((expected & kABMultiValueMask) != 0) {
        if (![value isKindOfClass:[ABMultiValue class]]) {
            return NO;
        }
        ABMultiValue *mv = (ABMultiValue *)value;
        if ([mv count] == 0) {
            return YES;
        }
        return [mv propertyType] == expected;
    }
    ABPropertyType actual = ab_scalar_type_for_value(value);
    if (expected == kABRealProperty && actual == kABIntegerProperty) {
        return YES;
    }
    return actual == expected;
}

static NSMutableDictionary *ab_property_table_for_class(Class cls) {
    static NSMutableDictionary *sPersonProps = nil;
    static NSMutableDictionary *sGroupProps = nil;
    static NSMutableDictionary *sRecordProps = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        sRecordProps = [[NSMutableDictionary alloc]
            initWithObjectsAndKeys:[NSNumber numberWithInteger:kABStringProperty], kABUIDProperty,
                                   [NSNumber numberWithInteger:kABDateProperty],
                                   kABCreationDateProperty,
                                   [NSNumber numberWithInteger:kABDateProperty],
                                   kABModificationDateProperty, nil];
        sPersonProps = [sRecordProps mutableCopy];
        [sPersonProps setObject:[NSNumber numberWithInteger:kABStringProperty]
                         forKey:kABFirstNameProperty];
        [sPersonProps setObject:[NSNumber numberWithInteger:kABStringProperty]
                         forKey:kABLastNameProperty];
        [sPersonProps setObject:[NSNumber numberWithInteger:kABStringProperty]
                         forKey:kABMiddleNameProperty];
        [sPersonProps setObject:[NSNumber numberWithInteger:kABStringProperty]
                         forKey:kABOrganizationProperty];
        [sPersonProps setObject:[NSNumber numberWithInteger:kABStringProperty]
                         forKey:kABJobTitleProperty];
        [sPersonProps setObject:[NSNumber numberWithInteger:kABStringProperty]
                         forKey:kABNicknameProperty];
        [sPersonProps setObject:[NSNumber numberWithInteger:kABStringProperty]
                         forKey:kABNoteProperty];
        [sPersonProps setObject:[NSNumber numberWithInteger:kABMultiStringProperty]
                         forKey:kABEmailProperty];
        [sPersonProps setObject:[NSNumber numberWithInteger:kABMultiStringProperty]
                         forKey:kABPhoneProperty];
        [sPersonProps setObject:[NSNumber numberWithInteger:kABMultiDictionaryProperty]
                         forKey:kABAddressProperty];
        [sPersonProps setObject:[NSNumber numberWithInteger:kABIntegerProperty]
                         forKey:kABPersonFlags];

        sGroupProps = [sRecordProps mutableCopy];
        [sGroupProps setObject:[NSNumber numberWithInteger:kABStringProperty]
                        forKey:kABGroupNameProperty];
    });
    if ([cls isSubclassOfClass:[ABPerson class]]) {
        return sPersonProps;
    }
    if ([cls isSubclassOfClass:[ABGroup class]]) {
        return sGroupProps;
    }
    return sRecordProps;
}

/* -------------------------------------------------------------------------- */
/* ABMultiValue & ABMutableMultiValue                                         */
/* -------------------------------------------------------------------------- */

@implementation ABMultiValue

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _values = [[NSMutableArray alloc] init];
        _labels = [[NSMutableArray alloc] init];
        _identifiers = [[NSMutableArray alloc] init];
        _primaryIdentifier = nil;
    }
    return self;
}

- (void)dealloc {
    [_values release];
    [_labels release];
    [_identifiers release];
    [_primaryIdentifier release];
    [super dealloc];
}

- (id)_copyAsClass:(Class)targetClass withZone:(NSZone *)zone {
    ABMultiValue *copyObj = [[targetClass allocWithZone:zone] init];
    if (copyObj != nil) {
        [copyObj->_values addObjectsFromArray:_values];
        [copyObj->_labels addObjectsFromArray:_labels];
        [copyObj->_identifiers addObjectsFromArray:_identifiers];
        copyObj->_primaryIdentifier = [_primaryIdentifier copy];
    }
    return copyObj;
}

- (id)copyWithZone:(NSZone *)zone {
    return [self _copyAsClass:[ABMultiValue class] withZone:zone];
}

- (id)mutableCopyWithZone:(NSZone *)zone {
    return [self _copyAsClass:[ABMutableMultiValue class] withZone:zone];
}

- (NSUInteger)count {
    return [_values count];
}

- (id)valueAtIndex:(NSUInteger)index {
    return [_values objectAtIndex:index];
}

- (NSString *)labelAtIndex:(NSUInteger)index {
    return [_labels objectAtIndex:index];
}

- (NSString *)identifierAtIndex:(NSUInteger)index {
    return [_identifiers objectAtIndex:index];
}

- (NSUInteger)indexForIdentifier:(NSString *)identifier {
    if (identifier == nil) {
        return NSNotFound;
    }
    return [_identifiers indexOfObject:identifier];
}

- (NSString *)primaryIdentifier {
    return [[_primaryIdentifier retain] autorelease];
}

- (ABPropertyType)propertyType {
    NSUInteger cnt = [_values count];
    if (cnt == 0) {
        return kABErrorInProperty;
    }
    ABPropertyType first = ab_scalar_type_for_value([_values objectAtIndex:0]);
    if (first == kABErrorInProperty) {
        return kABErrorInProperty;
    }
    for (NSUInteger i = 1; i < cnt; i++) {
        if (ab_scalar_type_for_value([_values objectAtIndex:i]) != first) {
            return kABErrorInProperty;
        }
    }
    return kABMultiValueMask | first;
}

- (id)valueForIdentifier:(NSString *)identifier {
    NSUInteger idx = [self indexForIdentifier:identifier];
    return (idx == NSNotFound) ? nil : [_values objectAtIndex:idx];
}

- (id)labelForIdentifier:(NSString *)identifier {
    NSUInteger idx = [self indexForIdentifier:identifier];
    return (idx == NSNotFound) ? nil : [_labels objectAtIndex:idx];
}

- (NSUInteger)countByEnumeratingWithState:(NSFastEnumerationState *)state
                                  objects:(id *)buffer
                                    count:(NSUInteger)len {
    return [_identifiers countByEnumeratingWithState:state objects:buffer count:len];
}

@end

@implementation ABMutableMultiValue

- (NSString *)addValue:(id)value withLabel:(NSString *)label {
    return [self insertValue:value withLabel:label atIndex:[_values count]];
}

- (NSString *)insertValue:(id)value withLabel:(NSString *)label atIndex:(NSUInteger)index {
    if (value == nil || label == nil) {
        [NSException raise:NSInvalidArgumentException
                    format:@"ABMutableMultiValue value and label must not be nil"];
    }
    if (index > [_values count]) {
        [NSException raise:NSRangeException
                    format:@"ABMutableMultiValue index %lu out of bounds", (unsigned long)index];
    }
    NSString *ident = [[NSUUID UUID] UUIDString];
    id storedVal =
        [value conformsToProtocol:@protocol(NSCopying)] ? [[value copy] autorelease] : value;
    [_values insertObject:storedVal atIndex:index];
    [_labels insertObject:[[label copy] autorelease] atIndex:index];
    [_identifiers insertObject:ident atIndex:index];
    if (_primaryIdentifier == nil) {
        _primaryIdentifier = [ident copy];
    }
    return ident;
}

- (BOOL)removeValueAndLabelAtIndex:(NSUInteger)index {
    if (index >= [_values count]) {
        [NSException raise:NSRangeException
                    format:@"ABMutableMultiValue index %lu out of bounds", (unsigned long)index];
    }
    NSString *removedId = [[[_identifiers objectAtIndex:index] retain] autorelease];
    [_values removeObjectAtIndex:index];
    [_labels removeObjectAtIndex:index];
    [_identifiers removeObjectAtIndex:index];
    if (_primaryIdentifier != nil && [_primaryIdentifier isEqualToString:removedId]) {
        [_primaryIdentifier release];
        _primaryIdentifier =
            ([_identifiers count] > 0) ? [[_identifiers objectAtIndex:0] copy] : nil;
    }
    return YES;
}

- (BOOL)replaceValueAtIndex:(NSUInteger)index withValue:(id)value {
    if (value == nil) {
        [NSException raise:NSInvalidArgumentException
                    format:@"ABMutableMultiValue value must not be nil"];
    }
    if (index >= [_values count]) {
        [NSException raise:NSRangeException
                    format:@"ABMutableMultiValue index %lu out of bounds", (unsigned long)index];
    }
    id storedVal =
        [value conformsToProtocol:@protocol(NSCopying)] ? [[value copy] autorelease] : value;
    [_values replaceObjectAtIndex:index withObject:storedVal];
    return YES;
}

- (BOOL)replaceLabelAtIndex:(NSUInteger)index withLabel:(NSString *)label {
    if (label == nil) {
        [NSException raise:NSInvalidArgumentException
                    format:@"ABMutableMultiValue label must not be nil"];
    }
    if (index >= [_labels count]) {
        [NSException raise:NSRangeException
                    format:@"ABMutableMultiValue index %lu out of bounds", (unsigned long)index];
    }
    [_labels replaceObjectAtIndex:index withObject:[[label copy] autorelease]];
    return YES;
}

- (BOOL)setPrimaryIdentifier:(NSString *)identifier {
    if (identifier == nil) {
        [NSException raise:NSInvalidArgumentException
                    format:@"ABMutableMultiValue primaryIdentifier must not be nil"];
    }
    if ([_identifiers indexOfObject:identifier] == NSNotFound) {
        return NO;
    }
    NSString *copied = [identifier copy];
    [_primaryIdentifier release];
    _primaryIdentifier = copied;
    return YES;
}

@end

/* -------------------------------------------------------------------------- */
/* ABRecord                                                                   */
/* -------------------------------------------------------------------------- */

@implementation ABRecord

- (id)init {
    return [self initWithAddressBook:[ABAddressBook sharedAddressBook]];
}

- (id)initWithAddressBook:(ABAddressBook *)addressBook {
    self = [super init];
    if (self != nil) {
        _addressBook = addressBook;
        _properties = [[NSMutableDictionary alloc] init];
        _readOnly = NO;
        NSString *uid = [[NSUUID UUID] UUIDString];
        NSDate *now = [NSDate date];
        [_properties setObject:uid forKey:kABUIDProperty];
        [_properties setObject:now forKey:kABCreationDateProperty];
        [_properties setObject:now forKey:kABModificationDateProperty];
    }
    return self;
}

- (void)dealloc {
    [_properties release];
    [super dealloc];
}

- (void)_setAddressBook:(ABAddressBook *)addressBook {
    _addressBook = addressBook;
}

- (ABAddressBook *)_addressBook {
    return _addressBook;
}

- (NSString *)uniqueId {
    return [self valueForProperty:kABUIDProperty];
}

- (NSString *)displayName {
    return [self uniqueId];
}

- (BOOL)isReadOnly {
    return _readOnly;
}

- (id)valueForProperty:(NSString *)property {
    if (property == nil) {
        [NSException raise:NSInvalidArgumentException format:@"property must not be nil"];
    }
    @synchronized(self) {
        id val = [_properties objectForKey:property];
        if (val == nil) {
            return nil;
        }
        if ([val conformsToProtocol:@protocol(NSCopying)]) {
            return [[val copy] autorelease];
        }
        return [[val retain] autorelease];
    }
}

- (BOOL)setValue:(id)value forProperty:(NSString *)property error:(NSError **)error {
    if (property == nil) {
        [NSException raise:NSInvalidArgumentException format:@"property must not be nil"];
    }
    if (_readOnly) {
        if (error != NULL) {
            *error = [NSError errorWithDomain:ABAddressBookErrorDomain
                                         code:ABPropertyReadOnlyError
                                     userInfo:nil];
        }
        return NO;
    }
    if (value == nil) {
        return [self removeValueForProperty:property];
    }
    ABPropertyType expected = [[self class] typeOfProperty:property];
    if (!ab_value_matches_property_type(value, expected)) {
        if (error != NULL) {
            *error = [NSError errorWithDomain:ABAddressBookErrorDomain
                                         code:ABPropertyValueValidationError
                                     userInfo:nil];
        }
        return NO;
    }
    @synchronized(self) {
        id stored =
            [value conformsToProtocol:@protocol(NSCopying)] ? [[value copy] autorelease] : value;
        [_properties setObject:stored forKey:property];
        [_properties setObject:[NSDate date] forKey:kABModificationDateProperty];
    }
    [_addressBook _markRecordUpdated:self];
    return YES;
}

- (BOOL)setValue:(id)value forProperty:(NSString *)property {
    return [self setValue:value forProperty:property error:NULL];
}

- (BOOL)removeValueForProperty:(NSString *)property {
    if (property == nil) {
        [NSException raise:NSInvalidArgumentException format:@"property must not be nil"];
    }
    if (_readOnly) {
        return NO;
    }
    @synchronized(self) {
        [_properties removeObjectForKey:property];
        [_properties setObject:[NSDate date] forKey:kABModificationDateProperty];
    }
    [_addressBook _markRecordUpdated:self];
    return YES;
}

+ (NSInteger)addPropertiesAndTypes:(NSDictionary *)properties {
    if (properties == nil) {
        return -1;
    }
    NSMutableDictionary *table = ab_property_table_for_class(self);
    NSInteger added = 0;
    @synchronized(table) {
        for (NSString *key in properties) {
            id typeVal = [properties objectForKey:key];
            if (![key isKindOfClass:[NSString class]] ||
                ![typeVal isKindOfClass:[NSNumber class]]) {
                continue;
            }
            if ([table objectForKey:key] == nil) {
                [table setObject:typeVal forKey:key];
                added++;
            }
        }
    }
    return added;
}

+ (NSInteger)removeProperties:(NSArray *)properties {
    if (properties == nil) {
        return -1;
    }
    NSMutableDictionary *table = ab_property_table_for_class(self);
    NSInteger removed = 0;
    @synchronized(table) {
        for (NSString *key in properties) {
            if ([table objectForKey:key] != nil) {
                [table removeObjectForKey:key];
                removed++;
            }
        }
    }
    return removed;
}

+ (NSArray *)properties {
    NSMutableDictionary *table = ab_property_table_for_class(self);
    @synchronized(table) {
        return [table allKeys];
    }
}

+ (ABPropertyType)typeOfProperty:(NSString *)property {
    if (property == nil) {
        return kABErrorInProperty;
    }
    NSMutableDictionary *table = ab_property_table_for_class(self);
    @synchronized(table) {
        NSNumber *n = [table objectForKey:property];
        return (n != nil) ? (ABPropertyType)[n integerValue] : kABErrorInProperty;
    }
}

@end

/* -------------------------------------------------------------------------- */
/* ABSearchElement                                                            */
/* -------------------------------------------------------------------------- */

@interface _ABPropertySearchElement : ABSearchElement {
  @private
    Class _recordClass;
    NSString *_property;
    NSString *_label;
    NSString *_key;
    id _value;
    ABSearchComparison _comparison;
}
- (instancetype)initWithRecordClass:(Class)cls
                           property:(NSString *)property
                              label:(NSString *)label
                                key:(NSString *)key
                              value:(id)value
                         comparison:(ABSearchComparison)comparison;
@end

@interface _ABConjunctionSearchElement : ABSearchElement {
  @private
    ABSearchConjunction _conjunction;
    NSArray *_children;
}
- (instancetype)initWithConjunction:(ABSearchConjunction)conjunction children:(NSArray *)children;
@end

static BOOL ab_compare_values(id actual, id target, ABSearchComparison cmp) {
    if (target == nil) {
        if (cmp == kABEqual || cmp == kABEqualCaseInsensitive) {
            return actual == nil;
        }
        if (cmp == kABNotEqual || cmp == kABNotEqualCaseInsensitive) {
            return actual != nil;
        }
        return NO;
    }
    if (actual == nil) {
        return (cmp == kABNotEqual || cmp == kABNotEqualCaseInsensitive ||
                cmp == kABDoesNotContainSubString ||
                cmp == kABDoesNotContainSubStringCaseInsensitive);
    }
    if ([actual isKindOfClass:[NSString class]] && [target isKindOfClass:[NSString class]]) {
        NSString *a = (NSString *)actual;
        NSString *t = (NSString *)target;
        NSStringCompareOptions ci = NSCaseInsensitiveSearch;
        switch (cmp) {
        case kABEqual:
            return [a isEqualToString:t];
        case kABNotEqual:
            return ![a isEqualToString:t];
        case kABEqualCaseInsensitive:
            return [a caseInsensitiveCompare:t] == NSOrderedSame;
        case kABNotEqualCaseInsensitive:
            return [a caseInsensitiveCompare:t] != NSOrderedSame;
        case kABLessThan:
            return [a compare:t] == NSOrderedAscending;
        case kABLessThanOrEqual:
            return [a compare:t] != NSOrderedDescending;
        case kABGreaterThan:
            return [a compare:t] == NSOrderedDescending;
        case kABGreaterThanOrEqual:
            return [a compare:t] != NSOrderedAscending;
        case kABContainsSubString:
            return [a rangeOfString:t].location != NSNotFound;
        case kABContainsSubStringCaseInsensitive:
            return [a rangeOfString:t options:ci].location != NSNotFound;
        case kABDoesNotContainSubString:
            return [a rangeOfString:t].location == NSNotFound;
        case kABDoesNotContainSubStringCaseInsensitive:
            return [a rangeOfString:t options:ci].location == NSNotFound;
        case kABPrefixMatch:
            return [a hasPrefix:t];
        case kABPrefixMatchCaseInsensitive:
            return [a rangeOfString:t options:(ci | NSAnchoredSearch)].location != NSNotFound;
        case kABSuffixMatch:
            return [a hasSuffix:t];
        case kABSuffixMatchCaseInsensitive:
            return
                [a rangeOfString:t options:(ci | NSAnchoredSearch | NSBackwardsSearch)].location !=
                NSNotFound;
        default:
            return NO;
        }
    }
    if ([actual isKindOfClass:[NSNumber class]] && [target isKindOfClass:[NSNumber class]]) {
        NSNumber *a = (NSNumber *)actual;
        NSNumber *t = (NSNumber *)target;
        if (cmp == kABBitsInBitFieldMatch) {
            return ([a integerValue] & [t integerValue]) == [t integerValue];
        }
        NSComparisonResult cr = [a compare:t];
        switch (cmp) {
        case kABEqual:
        case kABEqualCaseInsensitive:
            return cr == NSOrderedSame;
        case kABNotEqual:
        case kABNotEqualCaseInsensitive:
            return cr != NSOrderedSame;
        case kABLessThan:
            return cr == NSOrderedAscending;
        case kABLessThanOrEqual:
            return cr != NSOrderedDescending;
        case kABGreaterThan:
            return cr == NSOrderedDescending;
        case kABGreaterThanOrEqual:
            return cr != NSOrderedAscending;
        default:
            return NO;
        }
    }
    if ([actual isKindOfClass:[NSDate class]] && [target isKindOfClass:[NSDate class]]) {
        NSComparisonResult cr = [(NSDate *)actual compare:(NSDate *)target];
        switch (cmp) {
        case kABEqual:
            return cr == NSOrderedSame;
        case kABNotEqual:
            return cr != NSOrderedSame;
        case kABLessThan:
            return cr == NSOrderedAscending;
        case kABLessThanOrEqual:
            return cr != NSOrderedDescending;
        case kABGreaterThan:
            return cr == NSOrderedDescending;
        case kABGreaterThanOrEqual:
            return cr != NSOrderedAscending;
        default:
            return NO;
        }
    }
    if (cmp == kABEqual) {
        return [actual isEqual:target];
    }
    if (cmp == kABNotEqual) {
        return ![actual isEqual:target];
    }
    return NO;
}

@implementation ABSearchElement

+ (ABSearchElement *)searchElementForConjunction:(ABSearchConjunction)conjunction
                                        children:(NSArray *)children {
    if (children == nil || [children count] == 0) {
        [NSException raise:NSInvalidArgumentException
                    format:@"ABSearchElement children must be non-empty"];
    }
    return [[[_ABConjunctionSearchElement alloc] initWithConjunction:conjunction
                                                            children:children] autorelease];
}

- (BOOL)matchesRecord:(ABRecord *)record {
    if (record == nil) {
        [NSException raise:NSInvalidArgumentException format:@"record must not be nil"];
    }
    return NO;
}

@end

@implementation _ABPropertySearchElement

- (instancetype)initWithRecordClass:(Class)cls
                           property:(NSString *)property
                              label:(NSString *)label
                                key:(NSString *)key
                              value:(id)value
                         comparison:(ABSearchComparison)comparison {
    if (property == nil) {
        [self release];
        [NSException raise:NSInvalidArgumentException format:@"property must not be nil"];
    }
    self = [super init];
    if (self != nil) {
        _recordClass = cls;
        _property = [property copy];
        _label = [label copy];
        _key = [key copy];
        _value = [value retain];
        _comparison = comparison;
    }
    return self;
}

- (void)dealloc {
    [_property release];
    [_label release];
    [_key release];
    [_value release];
    [super dealloc];
}

- (BOOL)matchesRecord:(ABRecord *)record {
    if (record == nil) {
        [NSException raise:NSInvalidArgumentException format:@"record must not be nil"];
    }
    if (_recordClass != Nil && ![record isKindOfClass:_recordClass]) {
        return NO;
    }
    id val = [record valueForProperty:_property];
    if ([val isKindOfClass:[ABMultiValue class]]) {
        ABMultiValue *mv = (ABMultiValue *)val;
        NSUInteger cnt = [mv count];
        if (cnt == 0) {
            return ab_compare_values(nil, _value, _comparison);
        }
        for (NSUInteger i = 0; i < cnt; i++) {
            if (_label != nil && ![[mv labelAtIndex:i] isEqualToString:_label]) {
                continue;
            }
            id entry = [mv valueAtIndex:i];
            if (_key != nil && [entry isKindOfClass:[NSDictionary class]]) {
                entry = [(NSDictionary *)entry objectForKey:_key];
            }
            if (ab_compare_values(entry, _value, _comparison)) {
                return YES;
            }
        }
        return NO;
    }
    if (_key != nil && [val isKindOfClass:[NSDictionary class]]) {
        val = [(NSDictionary *)val objectForKey:_key];
    }
    return ab_compare_values(val, _value, _comparison);
}

@end

@implementation _ABConjunctionSearchElement

- (instancetype)initWithConjunction:(ABSearchConjunction)conjunction children:(NSArray *)children {
    self = [super init];
    if (self != nil) {
        _conjunction = conjunction;
        _children = [children copy];
    }
    return self;
}

- (void)dealloc {
    [_children release];
    [super dealloc];
}

- (BOOL)matchesRecord:(ABRecord *)record {
    if (record == nil) {
        [NSException raise:NSInvalidArgumentException format:@"record must not be nil"];
    }
    if (_conjunction == kABSearchAnd) {
        for (ABSearchElement *child in _children) {
            if (![child matchesRecord:record]) {
                return NO;
            }
        }
        return YES;
    }
    for (ABSearchElement *child in _children) {
        if ([child matchesRecord:record]) {
            return YES;
        }
    }
    return NO;
}

@end

/* -------------------------------------------------------------------------- */
/* ABPerson                                                                   */
/* -------------------------------------------------------------------------- */

@implementation ABPerson

- (NSString *)displayName {
    NSNumber *flags = [self valueForProperty:kABPersonFlags];
    if (flags != nil && (([flags integerValue] & kABShowAsMask) == kABShowAsCompany)) {
        NSString *org = [self valueForProperty:kABOrganizationProperty];
        if ([org length] > 0) {
            return org;
        }
    }
    NSString *first = [self valueForProperty:kABFirstNameProperty];
    NSString *last = [self valueForProperty:kABLastNameProperty];
    if ([first length] > 0 && [last length] > 0) {
        return [NSString stringWithFormat:@"%@ %@", first, last];
    }
    if ([first length] > 0) {
        return first;
    }
    if ([last length] > 0) {
        return last;
    }
    NSString *org = [self valueForProperty:kABOrganizationProperty];
    return ([org length] > 0) ? org : [self uniqueId];
}

- (NSArray *)parentGroups {
    if (_addressBook == nil) {
        return [NSArray array];
    }
    NSMutableArray *parents = [NSMutableArray array];
    for (ABGroup *g in [_addressBook groups]) {
        if ([[g members] containsObject:self]) {
            [parents addObject:g];
        }
    }
    return parents;
}

- (NSArray *)linkedPeople {
    return [NSArray arrayWithObject:self];
}

+ (ABSearchElement *)searchElementForProperty:(NSString *)property
                                        label:(NSString *)label
                                          key:(NSString *)key
                                        value:(id)value
                                   comparison:(ABSearchComparison)comparison {
    return [[[_ABPropertySearchElement alloc] initWithRecordClass:[ABPerson class]
                                                         property:property
                                                            label:label
                                                              key:key
                                                            value:value
                                                       comparison:comparison] autorelease];
}

@end

/* -------------------------------------------------------------------------- */
/* ABGroup                                                                    */
/* -------------------------------------------------------------------------- */

@implementation ABGroup

- (id)initWithAddressBook:(ABAddressBook *)addressBook {
    self = [super initWithAddressBook:addressBook];
    if (self != nil) {
        _members = [[NSMutableArray alloc] init];
        _subgroups = [[NSMutableArray alloc] init];
    }
    return self;
}

- (void)dealloc {
    [_members release];
    [_subgroups release];
    [super dealloc];
}

- (NSString *)displayName {
    NSString *name = [self valueForProperty:kABGroupNameProperty];
    return ([name length] > 0) ? name : [self uniqueId];
}

- (NSArray *)members {
    @synchronized(self) {
        return [NSArray arrayWithArray:_members];
    }
}

- (BOOL)addMember:(ABPerson *)person {
    if (person == nil) {
        [NSException raise:NSInvalidArgumentException format:@"person must not be nil"];
    }
    @synchronized(self) {
        if ([_members containsObject:person]) {
            return NO;
        }
        [_members addObject:person];
    }
    [_addressBook _markRecordUpdated:self];
    return YES;
}

- (BOOL)removeMember:(ABPerson *)person {
    if (person == nil) {
        [NSException raise:NSInvalidArgumentException format:@"person must not be nil"];
    }
    @synchronized(self) {
        if (![_members containsObject:person]) {
            return NO;
        }
        [_members removeObject:person];
    }
    [_addressBook _markRecordUpdated:self];
    return YES;
}

- (NSArray *)subgroups {
    @synchronized(self) {
        return [NSArray arrayWithArray:_subgroups];
    }
}

- (BOOL)_containsGroupRecursively:(ABGroup *)target {
    if (self == target) {
        return YES;
    }
    for (ABGroup *sub in [self subgroups]) {
        if ([sub _containsGroupRecursively:target]) {
            return YES;
        }
    }
    return NO;
}

- (BOOL)addSubgroup:(ABGroup *)group {
    if (group == nil) {
        [NSException raise:NSInvalidArgumentException format:@"group must not be nil"];
    }
    if (group == self || [group _containsGroupRecursively:self]) {
        return NO;
    }
    @synchronized(self) {
        if ([_subgroups containsObject:group]) {
            return NO;
        }
        [_subgroups addObject:group];
    }
    [_addressBook _markRecordUpdated:self];
    return YES;
}

- (BOOL)removeSubgroup:(ABGroup *)group {
    if (group == nil) {
        [NSException raise:NSInvalidArgumentException format:@"group must not be nil"];
    }
    @synchronized(self) {
        if (![_subgroups containsObject:group]) {
            return NO;
        }
        [_subgroups removeObject:group];
    }
    [_addressBook _markRecordUpdated:self];
    return YES;
}

- (NSArray *)parentGroups {
    if (_addressBook == nil) {
        return [NSArray array];
    }
    NSMutableArray *parents = [NSMutableArray array];
    for (ABGroup *g in [_addressBook groups]) {
        if ([[g subgroups] containsObject:self]) {
            [parents addObject:g];
        }
    }
    return parents;
}

+ (ABSearchElement *)searchElementForProperty:(NSString *)property
                                        label:(NSString *)label
                                          key:(NSString *)key
                                        value:(id)value
                                   comparison:(ABSearchComparison)comparison {
    return [[[_ABPropertySearchElement alloc] initWithRecordClass:[ABGroup class]
                                                         property:property
                                                            label:label
                                                              key:key
                                                            value:value
                                                       comparison:comparison] autorelease];
}

@end

/* -------------------------------------------------------------------------- */
/* ABAddressBook                                                              */
/* -------------------------------------------------------------------------- */

@implementation ABAddressBook

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _recordsById = [[NSMutableDictionary alloc] init];
        _people = [[NSMutableArray alloc] init];
        _groups = [[NSMutableArray alloc] init];
        _me = nil;
        _hasUnsavedChanges = NO;
        _insertedIds = [[NSMutableSet alloc] init];
        _updatedIds = [[NSMutableSet alloc] init];
        _deletedIds = [[NSMutableSet alloc] init];
    }
    return self;
}

- (void)dealloc {
    [_recordsById release];
    [_people release];
    [_groups release];
    [_me release];
    [_insertedIds release];
    [_updatedIds release];
    [_deletedIds release];
    [super dealloc];
}

+ (ABAddressBook *)sharedAddressBook {
    static ABAddressBook *sShared = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        sShared = [[ABAddressBook alloc] init];
    });
    return sShared;
}

+ (ABAddressBook *)addressBook {
    return [[[ABAddressBook alloc] init] autorelease];
}

- (void)_markRecordUpdated:(ABRecord *)record {
    if (record == nil) {
        return;
    }
    @synchronized(self) {
        NSString *uid = [record uniqueId];
        if (uid != nil && [_recordsById objectForKey:uid] != nil) {
            [_updatedIds addObject:uid];
            _hasUnsavedChanges = YES;
        }
    }
}

- (NSArray *)people {
    @synchronized(self) {
        return [NSArray arrayWithArray:_people];
    }
}

- (NSArray *)groups {
    @synchronized(self) {
        return [NSArray arrayWithArray:_groups];
    }
}

- (ABPerson *)me {
    @synchronized(self) {
        return [[_me retain] autorelease];
    }
}

- (void)setMe:(ABPerson *)moi {
    @synchronized(self) {
        if (_me != moi) {
            [_me release];
            _me = [moi retain];
            if (moi != nil && [_recordsById objectForKey:[moi uniqueId]] == nil) {
                [self addRecord:moi error:NULL];
            }
            _hasUnsavedChanges = YES;
        }
    }
}

- (ABRecord *)recordForUniqueId:(NSString *)uniqueId {
    if (uniqueId == nil) {
        [NSException raise:NSInvalidArgumentException format:@"uniqueId must not be nil"];
    }
    @synchronized(self) {
        return [[[_recordsById objectForKey:uniqueId] retain] autorelease];
    }
}

- (BOOL)addRecord:(ABRecord *)record error:(NSError **)error {
    if (record == nil) {
        [NSException raise:NSInvalidArgumentException format:@"record must not be nil"];
    }
    NSString *uid = [record uniqueId];
    if (uid == nil) {
        if (error != NULL) {
            *error = [NSError errorWithDomain:ABAddressBookErrorDomain
                                         code:ABAddRecordsError
                                     userInfo:nil];
        }
        return NO;
    }
    @synchronized(self) {
        if ([_recordsById objectForKey:uid] != nil) {
            return YES;
        }
        [_recordsById setObject:record forKey:uid];
        if ([record isKindOfClass:[ABPerson class]]) {
            [_people addObject:record];
        } else if ([record isKindOfClass:[ABGroup class]]) {
            [_groups addObject:record];
        }
        [record _setAddressBook:self];
        [_insertedIds addObject:uid];
        [_deletedIds removeObject:uid];
        _hasUnsavedChanges = YES;
    }
    return YES;
}

- (BOOL)addRecord:(ABRecord *)record {
    return [self addRecord:record error:NULL];
}

- (BOOL)removeRecord:(ABRecord *)record error:(NSError **)error {
    if (record == nil) {
        [NSException raise:NSInvalidArgumentException format:@"record must not be nil"];
    }
    NSString *uid = [record uniqueId];
    @synchronized(self) {
        if (uid == nil || [_recordsById objectForKey:uid] == nil) {
            if (error != NULL) {
                *error = [NSError errorWithDomain:ABAddressBookErrorDomain
                                             code:ABRemoveRecordsError
                                         userInfo:nil];
            }
            return NO;
        }
        [_recordsById removeObjectForKey:uid];
        if ([record isKindOfClass:[ABPerson class]]) {
            [_people removeObject:record];
            for (ABGroup *g in _groups) {
                [g removeMember:(ABPerson *)record];
            }
            if (_me == record) {
                [_me release];
                _me = nil;
            }
        } else if ([record isKindOfClass:[ABGroup class]]) {
            [_groups removeObject:record];
            for (ABGroup *g in _groups) {
                [g removeSubgroup:(ABGroup *)record];
            }
        }
        [_deletedIds addObject:uid];
        [_insertedIds removeObject:uid];
        [_updatedIds removeObject:uid];
        _hasUnsavedChanges = YES;
    }
    return YES;
}

- (BOOL)removeRecord:(ABRecord *)record {
    return [self removeRecord:record error:NULL];
}

- (BOOL)hasUnsavedChanges {
    @synchronized(self) {
        return _hasUnsavedChanges;
    }
}

- (BOOL)saveAndReturnError:(NSError **)error {
    (void)error;
    NSMutableDictionary *userInfo = nil;
    @synchronized(self) {
        if (!_hasUnsavedChanges) {
            return YES;
        }
        userInfo = [NSMutableDictionary dictionary];
        if ([_insertedIds count] > 0) {
            [userInfo setObject:[_insertedIds allObjects] forKey:kABInsertedRecords];
        }
        if ([_updatedIds count] > 0) {
            [userInfo setObject:[_updatedIds allObjects] forKey:kABUpdatedRecords];
        }
        if ([_deletedIds count] > 0) {
            [userInfo setObject:[_deletedIds allObjects] forKey:kABDeletedRecords];
        }
        [_insertedIds removeAllObjects];
        [_updatedIds removeAllObjects];
        [_deletedIds removeAllObjects];
        _hasUnsavedChanges = NO;
    }
    [[NSNotificationCenter defaultCenter] postNotificationName:kABDatabaseChangedNotification
                                                        object:self
                                                      userInfo:userInfo];
    return YES;
}

- (BOOL)save {
    return [self saveAndReturnError:NULL];
}

- (NSArray *)recordsMatchingSearchElement:(ABSearchElement *)search {
    if (search == nil) {
        [NSException raise:NSInvalidArgumentException format:@"search must not be nil"];
    }
    NSArray *snapshot = nil;
    @synchronized(self) {
        snapshot = [[_recordsById allValues] copy];
    }
    NSMutableArray *matches = [NSMutableArray array];
    for (ABRecord *rec in snapshot) {
        if ([search matchesRecord:rec]) {
            [matches addObject:rec];
        }
    }
    [snapshot release];
    return matches;
}

- (NSString *)defaultCountryCode {
    return @"us";
}

- (NSInteger)defaultNameOrdering {
    return kABFirstNameFirst;
}

@end
