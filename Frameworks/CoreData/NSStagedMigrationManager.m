// SPDX-License-Identifier: MPL-2.0
#import <CoreData/NSStagedMigrationManager.h>
#import <CoreData/NSMigrationStage.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSSet.h>
#import <Foundation/NSException.h>

@implementation NSStagedMigrationManager

- initWithMigrationStages:(NSArray *)stages {
    self=[super init];
    if(self){
        NSMutableSet *seen=[NSMutableSet set];

        for(NSMigrationStage *stage in stages){
            if([seen containsObject:stage])
                [NSException raise:NSInvalidArgumentException format:@"Duplicate lightweight migration stages detected."];
            [seen addObject:stage];
        }
        _stages=[stages copy];
    }
    return self;
}

- (NSArray *)stages {
    return _stages;
}

- (NSPersistentContainer *)container {
    return _container;
}

- (void)dealloc {
    [_stages release];
    [_container release];
    [super dealloc];
}

@end
