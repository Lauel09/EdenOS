// SPDX-License-Identifier: MPL-2.0
#import <Foundation/NSObject.h>

@class NSPropertyDescription, NSFetchIndexDescription, NSString;

typedef enum {
    NSFetchIndexElementTypeBinary,
    NSFetchIndexElementTypeRTree,
} NSFetchIndexElementType;

@interface NSFetchIndexElementDescription : NSObject <NSCoding, NSCopying> {
    NSPropertyDescription *_property;
    NSString *_propertyName;
    NSFetchIndexElementType _collationType;
    BOOL _ascending;
    NSFetchIndexDescription *_indexDescription;
}

- (instancetype)initWithProperty:(NSPropertyDescription *)property collationType:(NSFetchIndexElementType)collationType;

@property (readonly, nullable, retain) NSPropertyDescription *property;
@property (readonly, nullable, retain) NSString *propertyName;
@property NSFetchIndexElementType collationType;
@property (getter=isAscending) BOOL ascending;
@property (readonly, nonatomic, nullable, assign) NSFetchIndexDescription *indexDescription;

@end
