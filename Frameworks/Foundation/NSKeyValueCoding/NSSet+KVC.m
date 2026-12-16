// SPDX-License-Identifier: MPL-2.0
/* NSSet KVC, host-pinned: plain keys map every element and return a set
   (nil results dropped); @count and @self are the only operators, any other
   @operator goes to valueForUndefinedKey:. */
#import <Foundation/Foundation.h>

@implementation NSSet (NSKeyValueCoding)

-(id)valueForKey:(NSString *)key {
   if([key hasPrefix:@"@"]) {
      NSString *operator=[key substringFromIndex:1];
      if([operator isEqualToString:@"self"])
       return self;
      if([operator isEqualToString:@"count"])
       return [NSNumber numberWithUnsignedInteger:[self count]];
      return [self valueForUndefinedKey:operator];
   }
   NSMutableSet *result=[NSMutableSet setWithCapacity:[self count]];
   NSEnumerator *e=[self objectEnumerator];
   id obj;
   while((obj=[e nextObject])!=nil) {
      id value=[obj valueForKey:key];
      if(value!=nil)
       [result addObject:value];
   }
   return result;
}

@end
