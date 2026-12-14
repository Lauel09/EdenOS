/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreData/NSEntityMapping.h>

@implementation NSEntityMapping

- (void)dealloc {
    [_name release];
    [_sourceEntityName release];
    [_sourceEntityVersionHash release];
    [_destinationEntityName release];
    [_destinationEntityVersionHash release];
    [_sourceExpression release];
    [_userInfo release];
    [_entityMigrationPolicyClassName release];
    [_attributeMappings release];
    [_relationshipMappings release];
    [super dealloc];
}

- (NSString *)name { return _name; }
- (NSEntityMappingType)mappingType { return _mappingType; }
- (NSString *)sourceEntityName { return _sourceEntityName; }
- (NSData *)sourceEntityVersionHash { return _sourceEntityVersionHash; }
- (NSString *)destinationEntityName { return _destinationEntityName; }
- (NSData *)destinationEntityVersionHash { return _destinationEntityVersionHash; }
- (NSExpression *)sourceExpression { return _sourceExpression; }
- (NSDictionary *)userInfo { return _userInfo; }
- (NSString *)entityMigrationPolicyClassName { return _entityMigrationPolicyClassName; }
- (NSArray *)attributeMappings { return _attributeMappings; }
- (NSArray *)relationshipMappings { return _relationshipMappings; }

- (void)setName:(NSString *)value { value=[value copy]; [_name release]; _name=value; }
- (void)setMappingType:(NSEntityMappingType)value { _mappingType=value; }
- (void)setSourceEntityName:(NSString *)value { value=[value copy]; [_sourceEntityName release]; _sourceEntityName=value; }
- (void)setSourceEntityVersionHash:(NSData *)value { value=[value copy]; [_sourceEntityVersionHash release]; _sourceEntityVersionHash=value; }
- (void)setDestinationEntityName:(NSString *)value { value=[value copy]; [_destinationEntityName release]; _destinationEntityName=value; }
- (void)setDestinationEntityVersionHash:(NSData *)value { value=[value copy]; [_destinationEntityVersionHash release]; _destinationEntityVersionHash=value; }
- (void)setSourceExpression:(NSExpression *)value { value=[value retain]; [_sourceExpression release]; _sourceExpression=value; }
- (void)setUserInfo:(NSDictionary *)value { value=[value copy]; [_userInfo release]; _userInfo=value; }
- (void)setEntityMigrationPolicyClassName:(NSString *)value { value=[value copy]; [_entityMigrationPolicyClassName release]; _entityMigrationPolicyClassName=value; }
- (void)setAttributeMappings:(NSArray *)value { value=[value copy]; [_attributeMappings release]; _attributeMappings=value; }
- (void)setRelationshipMappings:(NSArray *)value { value=[value copy]; [_relationshipMappings release]; _relationshipMappings=value; }

@end
