// SPDX-License-Identifier: MPL-2.0
#import <CoreData/NSCustomMigrationStage.h>
#import <CoreData/NSManagedObjectModelReference.h>
#import <Foundation/NSException.h>
#import <Block.h>

@implementation NSCustomMigrationStage

- initWithCurrentModelReference:(NSManagedObjectModelReference *)currentModel nextModelReference:(NSManagedObjectModelReference *)nextModel {
    self=[super init];
    if(self){
        if(currentModel==nextModel)
            [NSException raise:NSInvalidArgumentException format:@"The current model reference and the next model reference cannot be equal."];
        _currentModel=[currentModel retain];
        _nextModel=[nextModel retain];
    }
    return self;
}

- (void)dealloc {
    [_currentModel release];
    [_nextModel release];
    if(_willMigrateHandler)
        Block_release(_willMigrateHandler);
    if(_didMigrateHandler)
        Block_release(_didMigrateHandler);
    [super dealloc];
}

- (NSManagedObjectModelReference *)currentModel {
    return _currentModel;
}

- (NSManagedObjectModelReference *)nextModel {
    return _nextModel;
}

- (BOOL (^)(NSStagedMigrationManager *, NSCustomMigrationStage *, NSError **))willMigrateHandler {
    return _willMigrateHandler;
}

- (void)setWillMigrateHandler:(BOOL (^)(NSStagedMigrationManager *, NSCustomMigrationStage *, NSError **))handler {
    handler=handler ? Block_copy(handler) : NULL;
    if(_willMigrateHandler)
        Block_release(_willMigrateHandler);
    _willMigrateHandler=handler;
}

- (BOOL (^)(NSStagedMigrationManager *, NSCustomMigrationStage *, NSError **))didMigrateHandler {
    return _didMigrateHandler;
}

- (void)setDidMigrateHandler:(BOOL (^)(NSStagedMigrationManager *, NSCustomMigrationStage *, NSError **))handler {
    handler=handler ? Block_copy(handler) : NULL;
    if(_didMigrateHandler)
        Block_release(_didMigrateHandler);
    _didMigrateHandler=handler;
}

@end
