// SPDX-License-Identifier: MPL-2.0
#import <CoreData/NSLightweightMigrationStage.h>
#import <Foundation/NSArray.h>

@implementation NSLightweightMigrationStage

- initWithVersionChecksums:(NSArray *)versionChecksums {
    self=[super init];
    if(self)
        _versionChecksums=[versionChecksums copy];
    return self;
}

- (NSArray *)versionChecksums {
    return _versionChecksums;
}

- (void)dealloc {
    [_versionChecksums release];
    [super dealloc];
}

@end
