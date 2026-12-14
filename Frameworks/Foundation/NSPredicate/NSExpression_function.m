/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import "NSExpression_function.h"
#import <Foundation/NSString.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSMutableArray.h>
#import <Foundation/NSEnumerator.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSDecimalNumber.h>
#import <Foundation/NSRaise.h>
#include <math.h>
#include <string.h>

static double _edenNumberValue(id value) {
   if (value == nil || ![value respondsToSelector:@selector(doubleValue)])
    return 0.0;
   return [value doubleValue];
}

@implementation NSExpression_function

-initWithName:(NSString *)name arguments:(NSArray *)arguments {
   [super initWithExpressionType:NSFunctionExpressionType];
   _name=[name copy];
   _arguments=[arguments retain];
   return self;
}

-(void)dealloc {
   [_name release];
   [_arguments release];
   [super dealloc];
}

-(NSString *)function {
   return _name;
}

-(NSArray *)arguments {
   return _arguments;
}

-expressionValueWithObject:object context:(NSMutableDictionary *)context {
   NSMutableArray *values=[NSMutableArray array];
   NSInteger i,count=[_arguments count];
   for(i=0;i<count;i++)
    [values addObject:[[_arguments objectAtIndex:i] expressionValueWithObject:object context:context]];
   id first=[values count]>0?[values objectAtIndex:0]:nil;

   if([_name isEqualToString:@"sum:"] || [_name isEqualToString:@"average:"] || [_name isEqualToString:@"stddev:"]){
    NSEnumerator *e=[first objectEnumerator];
    id item;
    double sum=0;
    long long intSum=0;
    BOOL allIntegers=YES;
    NSUInteger n=0;
    while((item=[e nextObject])!=nil){
     sum+=_edenNumberValue(item); n++;
     if([item isKindOfClass:[NSNumber class]] && strcmp([(NSNumber *)item objCType], @encode(double)) != 0 && strcmp([(NSNumber *)item objCType], @encode(float)) != 0)
      intSum+=[item longLongValue];
     else
      allIntegers=NO;
    }
    if([_name isEqualToString:@"sum:"])
     return allIntegers ? [NSNumber numberWithLongLong:intSum] : [NSNumber numberWithDouble:sum];
    if(n==0)
     [NSException raise:NSInvalidArgumentException format:@"%@ requires a non-empty collection", _name];
    double mean=sum/(double)n;
    if([_name isEqualToString:@"average:"])
     return [NSNumber numberWithDouble:mean];
    double squares=0;
    e=[first objectEnumerator];
    while((item=[e nextObject])!=nil){ double d=_edenNumberValue(item)-mean; squares+=d*d; }
    return [NSNumber numberWithDouble:sqrt(squares/(double)n)];
   }
   if([_name isEqualToString:@"count:"])
    return [NSNumber numberWithUnsignedInteger:[first count]];
   if([_name isEqualToString:@"min:"] || [_name isEqualToString:@"max:"]){
    BOOL wantMin=[_name isEqualToString:@"min:"];
    NSEnumerator *e=[first objectEnumerator];
    id item,best=nil;
    while((item=[e nextObject])!=nil){
     if(best==nil)
      best=item;
     else {
      NSComparisonResult c=[item compare:best];
      if((wantMin && c==NSOrderedAscending) || (!wantMin && c==NSOrderedDescending))
       best=item;
     }
    }
    if(best==nil)
     [NSException raise:NSInvalidArgumentException format:@"%@ requires a non-empty collection", _name];
    if([best isKindOfClass:[NSNumber class]] && strcmp([(NSNumber *)best objCType], @encode(double)) == 0)
     return [NSNumber numberWithDouble:[best doubleValue]];
    return best;
   }
   if([_name isEqualToString:@"median:"]){
    NSArray *sorted=[first sortedArrayUsingSelector:@selector(compare:)];
    NSUInteger n=[sorted count];
    if(n==0)
     return nil;
    if(n % 2 == 1)
     return [sorted objectAtIndex:(n-1)/2];
    id a=[sorted objectAtIndex:n/2-1], b=[sorted objectAtIndex:n/2];
    if(![a isKindOfClass:[NSNumber class]] || ![b isKindOfClass:[NSNumber class]])
     return a;
    double average;
    if([a isKindOfClass:[NSDecimalNumber class]] && [b isKindOfClass:[NSDecimalNumber class]]){
     NSDecimalNumber *two=[NSDecimalNumber decimalNumberWithString:@"2"];
     NSDecimalNumber *half=[[(NSDecimalNumber *)a decimalNumberByAdding:b] decimalNumberByDividingBy:two];
     average=[half doubleValue];
    }
    else if(strcmp([(NSNumber *)a objCType], @encode(double))==0 && strcmp([(NSNumber *)b objCType], @encode(double))==0)
     average=([a doubleValue]+[b doubleValue])/2.0;
    else
     average=(double)(((long long)[a doubleValue]+(long long)[b doubleValue])/2);
    return [NSNumber numberWithDouble:average];
   }
   if([_name isEqualToString:@"mode:"]){
    NSMutableArray *modes=[NSMutableArray array];
    NSMutableArray *seen=[NSMutableArray array];
    NSEnumerator *e=[first objectEnumerator];
    id item;
    NSUInteger bestCount=0;
    while((item=[e nextObject])!=nil){
     if([seen containsObject:item])
      continue;
     [seen addObject:item];
     NSUInteger c=0;
     NSEnumerator *e2=[first objectEnumerator];
     id other;
     while((other=[e2 nextObject])!=nil)
      if([other isEqual:item])
       c++;
     if(c>bestCount){
      bestCount=c;
      [modes removeAllObjects];
      [modes addObject:item];
     }
     else if(c==bestCount)
      [modes addObject:item];
    }
    return modes;
   }
   if([_name isEqualToString:@"abs:"])
    return [NSNumber numberWithDouble:fabs(_edenNumberValue(first))];
   if([_name isEqualToString:@"sqrt:"])
    return [NSNumber numberWithDouble:sqrt(_edenNumberValue(first))];
   if([_name isEqualToString:@"log:"])
    return [NSNumber numberWithDouble:log10(_edenNumberValue(first))];
   if([_name isEqualToString:@"ln:"])
    return [NSNumber numberWithDouble:log(_edenNumberValue(first))];
   if([_name isEqualToString:@"exp:"])
    return [NSNumber numberWithDouble:exp(_edenNumberValue(first))];
   if([_name isEqualToString:@"floor:"])
    return [NSNumber numberWithDouble:floor(_edenNumberValue(first))];
   if([_name isEqualToString:@"ceiling:"])
    return [NSNumber numberWithDouble:ceil(_edenNumberValue(first))];
   if([_name isEqualToString:@"trunc:"])
    return [NSNumber numberWithDouble:trunc(_edenNumberValue(first))];
   if([_name isEqualToString:@"raise:toPower:"]){
    double base=_edenNumberValue(first);
    double exponent=[values count]>1?_edenNumberValue([values objectAtIndex:1]):1.0;
    return [NSNumber numberWithDouble:pow(base,exponent)];
   }
   if([_name isEqualToString:@"castObject:toType:"]){
    id type=[values count]>1?[values objectAtIndex:1]:nil;
    if([type isEqualToString:@"NSNumber"] || [type isEqualToString:@"number"])
     return [NSNumber numberWithDouble:_edenNumberValue(first)];
    if([type isEqualToString:@"NSString"] || [type isEqualToString:@"string"])
     return [first description];
    return first;
   }
   if([_name isEqualToString:@"noindex:"])
    return first;

   NSUnimplementedMethod();
   return nil;
}

-(NSString *)description {
   NSMutableString *result=[NSMutableString string];
   NSInteger        i,count=[_arguments count];
      
   [result appendFormat:@"%@(",_name];
   for(i=0;i<count;i++)
    [result appendFormat:@"%@%s",[_arguments objectAtIndex:i],(i+1<count)?",":""];
   [result appendFormat:@")"];
   
   return result;
}

-(NSExpression *)_expressionWithSubstitutionVariables:(NSDictionary *)variables {
   NSMutableArray *array=[NSMutableArray array];
   NSInteger       i,count=[_arguments count];
      
   for(i=0;i<count;i++)
    [array addObject:[[_arguments objectAtIndex:i] _expressionWithSubstitutionVariables:variables]];

   return [NSExpression expressionForFunction:_name arguments:array];
}
@end
