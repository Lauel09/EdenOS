#import "CATransactionGroup.h"
#import <Foundation/Foundation.h>
#import <QuartzCore/CATransaction.h>

@implementation CATransactionGroup

- (id)init {
    self = [super init];
    if (self != nil) {
        _values = [[NSMutableDictionary alloc] init];
    }
    return self;
}

- (void)dealloc {
    [_values release];
    [super dealloc];
}

- (id)valueForKey:(NSString *)key {
    if (key == nil) {
        return nil;
    }
    return [_values objectForKey:key];
}

- (void)setValue:(id)value forKey:(NSString *)key {
    if (key == nil) {
        return;
    }
    [_values setObject:(value != nil ? value : [NSNull null]) forKey:key];
}

@end
