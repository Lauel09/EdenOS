/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/Foundation.h>

@class NSExpression, NSDictionary, NSArray;

typedef enum {
    NSUndefinedEntityMappingType = 0x00,
    NSCustomEntityMappingType = 0x01,
    NSAddEntityMappingType = 0x02,
    NSRemoveEntityMappingType = 0x03,
    NSCopyEntityMappingType = 0x04,
    NSTransformEntityMappingType = 0x05
} NSEntityMappingType;

@interface NSEntityMapping : NSObject {
    NSString *_name;
    NSEntityMappingType _mappingType;
    NSString *_sourceEntityName;
    NSData *_sourceEntityVersionHash;
    NSString *_destinationEntityName;
    NSData *_destinationEntityVersionHash;
    NSExpression *_sourceExpression;
    NSDictionary *_userInfo;
    NSString *_entityMigrationPolicyClassName;
    NSArray *_attributeMappings;
    NSArray *_relationshipMappings;
}

- (NSString *)name;
- (NSEntityMappingType)mappingType;
- (NSString *)sourceEntityName;
- (NSData *)sourceEntityVersionHash;
- (NSString *)destinationEntityName;
- (NSData *)destinationEntityVersionHash;
- (NSExpression *)sourceExpression;
- (NSDictionary *)userInfo;
- (NSString *)entityMigrationPolicyClassName;
- (NSArray *)attributeMappings;
- (NSArray *)relationshipMappings;

- (void)setName:(NSString *)value;
- (void)setMappingType:(NSEntityMappingType)value;
- (void)setSourceEntityName:(NSString *)value;
- (void)setSourceEntityVersionHash:(NSData *)value;
- (void)setDestinationEntityName:(NSString *)value;
- (void)setDestinationEntityVersionHash:(NSData *)value;
- (void)setSourceExpression:(NSExpression *)value;
- (void)setUserInfo:(NSDictionary *)value;
- (void)setEntityMigrationPolicyClassName:(NSString *)value;
- (void)setAttributeMappings:(NSArray *)value;
- (void)setRelationshipMappings:(NSArray *)value;

@end
