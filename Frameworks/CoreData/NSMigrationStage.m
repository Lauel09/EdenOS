// SPDX-License-Identifier: MPL-2.0
#import <CoreData/NSMigrationStage.h>
#import <Foundation/NSString.h>

@implementation NSMigrationStage

- (NSString *)label {
    return _label!=nil ? _label : @"";
}

- (void)setLabel:(NSString *)value {
    value=[value copy];
    [_label release];
    _label=value;
}

- (void)dealloc {
    [_label release];
    [super dealloc];
}

@end
