// SPDX-License-Identifier: MPL-2.0
#import <Foundation/NSObject.h>

@class NSEntityDescription, NSFetchIndexElementDescription, NSPredicate, NSString, NSArray;

@interface NSFetchIndexDescription : NSObject <NSCoding, NSCopying> {
    NSString *_name;
    NSArray *_elements;
    NSEntityDescription *_entity;
    NSPredicate *_partialIndexPredicate;
}

- (instancetype)initWithName:(NSString *)name elements:(NSArray *)elements;

@property (copy) NSString *name;
@property (copy) NSArray *elements;
@property (readonly, nonatomic, nullable, assign) NSEntityDescription *entity;
@property (nullable, copy) NSPredicate *partialIndexPredicate;

@end
