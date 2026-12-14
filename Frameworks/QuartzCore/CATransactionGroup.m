#import "CATransactionGroup.h"
#import <QuartzCore/CATransaction.h>
#import <Foundation/Foundation.h>
#import <Foundation/Foundation.h>

@implementation CATransactionGroup

-init {
   _values=[[NSMutableDictionary alloc] init];
   return self;
}

-valueForKey:(NSString *)key {
   return [_values objectForKey:key];
}

-(void)setValue:value forKey:(NSString *)key {
   [_values setObject:value forKey:key];
}

@end
