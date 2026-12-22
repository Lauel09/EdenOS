/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __ADDRESSBOOK__
#define __ADDRESSBOOK__

#import <AddressBook/ABTypedefs.h>

#if __OBJC__
#import <AddressBook/ABGlobals.h>
#import <Foundation/Foundation.h>

@class ABAddressBook;
@class ABGroup;
@class ABPerson;
@class ABSearchElement;

@interface ABRecord : NSObject {
  @protected
    ABAddressBook *_addressBook;
    NSMutableDictionary *_properties;
    BOOL _readOnly;
}

- (id)init;
- (id)initWithAddressBook:(ABAddressBook *)addressBook;

- (id)valueForProperty:(NSString *)property;
- (BOOL)setValue:(id)value forProperty:(NSString *)property error:(NSError **)error;
- (BOOL)setValue:(id)value forProperty:(NSString *)property;
- (BOOL)removeValueForProperty:(NSString *)property;
- (BOOL)isReadOnly;

@property (readonly, copy) NSString *uniqueId;
@property (readonly, copy) NSString *displayName;

+ (NSInteger)addPropertiesAndTypes:(NSDictionary *)properties;
+ (NSInteger)removeProperties:(NSArray *)properties;
+ (NSArray *)properties;
+ (ABPropertyType)typeOfProperty:(NSString *)property;

@end

@interface ABPerson : ABRecord

- (NSArray *)parentGroups;
- (NSArray *)linkedPeople;

+ (ABSearchElement *)searchElementForProperty:(NSString *)property
                                        label:(NSString *)label
                                          key:(NSString *)key
                                        value:(id)value
                                   comparison:(ABSearchComparison)comparison;

@end

@interface ABGroup : ABRecord {
  @private
    NSMutableArray *_members;
    NSMutableArray *_subgroups;
}

- (NSArray *)members;
- (BOOL)addMember:(ABPerson *)person;
- (BOOL)removeMember:(ABPerson *)person;
- (NSArray *)subgroups;
- (BOOL)addSubgroup:(ABGroup *)group;
- (BOOL)removeSubgroup:(ABGroup *)group;
- (NSArray *)parentGroups;

+ (ABSearchElement *)searchElementForProperty:(NSString *)property
                                        label:(NSString *)label
                                          key:(NSString *)key
                                        value:(id)value
                                   comparison:(ABSearchComparison)comparison;

@end

@interface ABMultiValue : NSObject <NSCopying, NSMutableCopying, NSFastEnumeration> {
  @protected
    NSMutableArray *_values;
    NSMutableArray *_labels;
    NSMutableArray *_identifiers;
    NSString *_primaryIdentifier;
}

- (NSUInteger)count;
- (id)valueAtIndex:(NSUInteger)index;
- (NSString *)labelAtIndex:(NSUInteger)index;
- (NSString *)identifierAtIndex:(NSUInteger)index;
- (NSUInteger)indexForIdentifier:(NSString *)identifier;
- (NSString *)primaryIdentifier;
- (ABPropertyType)propertyType;
- (id)valueForIdentifier:(NSString *)identifier;
- (id)labelForIdentifier:(NSString *)identifier;

@end

@interface ABMutableMultiValue : ABMultiValue

- (NSString *)addValue:(id)value withLabel:(NSString *)label;
- (NSString *)insertValue:(id)value withLabel:(NSString *)label atIndex:(NSUInteger)index;
- (BOOL)removeValueAndLabelAtIndex:(NSUInteger)index;
- (BOOL)replaceValueAtIndex:(NSUInteger)index withValue:(id)value;
- (BOOL)replaceLabelAtIndex:(NSUInteger)index withLabel:(NSString *)label;
- (BOOL)setPrimaryIdentifier:(NSString *)identifier;

@end

@interface ABSearchElement : NSObject

+ (ABSearchElement *)searchElementForConjunction:(ABSearchConjunction)conjunction
                                        children:(NSArray *)children;
- (BOOL)matchesRecord:(ABRecord *)record;

@end

@interface ABAddressBook : NSObject {
  @private
    NSMutableDictionary *_recordsById;
    NSMutableArray *_people;
    NSMutableArray *_groups;
    ABPerson *_me;
    BOOL _hasUnsavedChanges;
    NSMutableSet *_insertedIds;
    NSMutableSet *_updatedIds;
    NSMutableSet *_deletedIds;
}

+ (ABAddressBook *)sharedAddressBook;
+ (ABAddressBook *)addressBook;

- (NSArray *)people;
- (NSArray *)groups;
- (ABPerson *)me;
- (void)setMe:(ABPerson *)moi;
- (ABRecord *)recordForUniqueId:(NSString *)uniqueId;
- (BOOL)addRecord:(ABRecord *)record error:(NSError **)error;
- (BOOL)addRecord:(ABRecord *)record;
- (BOOL)removeRecord:(ABRecord *)record error:(NSError **)error;
- (BOOL)removeRecord:(ABRecord *)record;
- (BOOL)save;
- (BOOL)saveAndReturnError:(NSError **)error;
- (BOOL)hasUnsavedChanges;
- (NSArray *)recordsMatchingSearchElement:(ABSearchElement *)search;
- (NSString *)defaultCountryCode;
- (NSInteger)defaultNameOrdering;

@end

#endif /* __OBJC__ */
#endif /* __ADDRESSBOOK__ */
