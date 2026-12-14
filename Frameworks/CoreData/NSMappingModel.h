/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/Foundation.h>

@class NSArray, NSBundle, NSManagedObjectModel, NSEntityMapping, NSDictionary, NSError, NSURL;

@interface NSMappingModel : NSObject {
    NSArray *_entityMappings;
}

+ (NSMappingModel *)mappingModelFromBundles:(NSArray *)bundles forSourceModel:(NSManagedObjectModel *)sourceModel destinationModel:(NSManagedObjectModel *)destinationModel;
+ (NSMappingModel *)inferredMappingModelForSourceModel:(NSManagedObjectModel *)sourceModel destinationModel:(NSManagedObjectModel *)destinationModel error:(NSError **)error;

- initWithContentsOfURL:(NSURL *)url;

- (NSArray *)entityMappings;
- (NSEntityMapping *)entityMappingForName:(NSString *)name;
- (NSDictionary *)entityMappingsByName;

- (void)setEntityMappings:(NSArray *)value;

@end
