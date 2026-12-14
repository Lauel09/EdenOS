// SPDX-License-Identifier: MPL-2.0
#import <CoreData/NSAttributeDescription.h>

@class NSExpression;

@interface NSDerivedAttributeDescription : NSAttributeDescription {
    NSExpression *_derivationExpression;
}

@property (strong) NSExpression *derivationExpression;

@end
