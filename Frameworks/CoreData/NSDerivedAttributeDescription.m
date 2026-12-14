// SPDX-License-Identifier: MPL-2.0
#import <CoreData/NSDerivedAttributeDescription.h>
#import <Foundation/NSExpression.h>

@implementation NSDerivedAttributeDescription

- (void)dealloc {
    [_derivationExpression release];
    [super dealloc];
}

- (NSExpression *)derivationExpression {
    return _derivationExpression;
}

- (void)setDerivationExpression:(NSExpression *)value {
    value=[value retain];
    [_derivationExpression release];
    _derivationExpression=value;
}

@end
