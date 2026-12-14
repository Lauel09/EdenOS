// SPDX-License-Identifier: MPL-2.0
#import <CoreData/NSAttributeDescription.h>

@interface NSCompositeAttributeDescription : NSAttributeDescription {
    NSArray *_elements;
}

@property (copy) NSArray *elements;

@end
