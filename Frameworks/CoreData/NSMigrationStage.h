// SPDX-License-Identifier: MPL-2.0
#import <Foundation/NSObject.h>

@class NSString;

@interface NSMigrationStage : NSObject {
    NSString *_label;
}

@property (copy) NSString *label;

@end
