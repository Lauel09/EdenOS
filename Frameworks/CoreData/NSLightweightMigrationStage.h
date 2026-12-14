// SPDX-License-Identifier: MPL-2.0
#import <CoreData/NSMigrationStage.h>

@class NSArray, NSString;

@interface NSLightweightMigrationStage : NSMigrationStage {
    NSArray *_versionChecksums;
}

@property (readonly, strong) NSArray *versionChecksums;

- (instancetype)initWithVersionChecksums:(NSArray *)versionChecksums;

@end
