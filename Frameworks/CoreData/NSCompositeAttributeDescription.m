// SPDX-License-Identifier: MPL-2.0
#import <CoreData/NSCompositeAttributeDescription.h>
#import <CoreData/NSRelationshipDescription.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSException.h>

@implementation NSCompositeAttributeDescription

- (void)dealloc {
    [_elements release];
    [super dealloc];
}

- (NSArray *)elements {
    return _elements;
}

- (void)setElements:(NSArray *)value {
    for(id element in value){
        if(![element isKindOfClass:[NSAttributeDescription class]])
            [NSException raise:NSInvalidArgumentException format:@"NSCompositeAttributeDescription elements must be attribute descriptions"];
    }

    value=[value copy];
    [_elements release];
    _elements=value;
}

@end
