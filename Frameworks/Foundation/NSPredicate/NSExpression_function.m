/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import "NSExpression_function.h"
#import <Foundation/NSString.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSMutableArray.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSEnumerator.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSDecimalNumber.h>
#import <Foundation/NSRaise.h>
#import <Foundation/NSSet.h>
#import <Foundation/NSDate.h>
#include <math.h>
#include <string.h>

static double _edenNumberValue(id value) {
   if (value == nil || ![value respondsToSelector:@selector(doubleValue)])
    return 0.0;
   return [value doubleValue];
}

static BOOL _edenIsIntegerNumber(id value) {
   if (![value isKindOfClass:[NSNumber class]]) return NO;
   const char *t = [(NSNumber *)value objCType];
   return t && strcmp(t, @encode(double)) != 0 && strcmp(t, @encode(float)) != 0;
}

/* Host canonical:: precomposed characters reduce to their base letters
   (diacritics dropped) and the result is lowercased; combining marks that
   were already decomposed in the input are kept (host probe). */
static NSString *_edenCanonicalString(id value) {
   NSString *s = [value isKindOfClass:[NSString class]] ? (NSString *)value : [value description];
   NSMutableString *out = [NSMutableString stringWithCapacity:[s length] + 2];
   NSUInteger i, n = [s length];
   for (i = 0; i < n; i++) {
      unichar c = [s characterAtIndex:i];
      if (c >= 0x300 && c <= 0x36F) { [out appendFormat:@"%C", c]; continue; }
      if (c == 0xDF || c == 0x1E9E) { [out appendString:@"s"]; continue; }
      NSString *single = [NSString stringWithCharacters:&c length:1];
      NSString *dec = [single decomposedStringWithCanonicalMapping];
      if (dec != nil) {
         NSUInteger j, m = [dec length];
         for (j = 0; j < m; j++) {
            unichar d = [dec characterAtIndex:j];
            if (d < 0x300 || d > 0x36F) [out appendFormat:@"%C", d];
         }
      } else {
         [out appendFormat:@"%C", c];
      }
   }
   return [out lowercaseString];
}

#import <Foundation/NSCoder.h>

@implementation NSExpression_function

+ (BOOL)supportsSecureCoding {
   return YES;
}

- initWithName:(NSString *)name arguments:(NSArray *)arguments {
   [super initWithExpressionType:NSFunctionExpressionType];
   _name = [name copy];
   _arguments = [arguments retain];
   return self;
}

- (id)initWithCoder:(NSCoder *)coder {
   self = [super initWithCoder:coder];
   if (self == nil)
      return nil;
   _type = NSFunctionExpressionType;
   if ([coder allowsKeyedCoding]) {
      _name = [[coder decodeObjectOfClass:[NSString class] forKey:@"NSFunctionName"] copy];
      NSSet *classes = [NSSet setWithObjects:[NSArray class], [NSExpression class], nil];
      _arguments = [[coder decodeObjectOfClasses:classes forKey:@"NSArguments"] retain];
   } else {
      _name = [[coder decodeObject] copy];
      _arguments = [[coder decodeObject] retain];
   }
   return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
   [super encodeWithCoder:coder];
   if ([coder allowsKeyedCoding]) {
      [coder encodeObject:_name forKey:@"NSFunctionName"];
      [coder encodeObject:_arguments forKey:@"NSArguments"];
   } else {
      [coder encodeObject:_name];
      [coder encodeObject:_arguments];
   }
}

- (void)allowEvaluation {
   for (NSExpression *e in _arguments) {
      [e allowEvaluation];
   }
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
    (void)[first count]; /* host sends count: first (NSNumber explodes) */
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
     [NSException raise:NSInvalidArgumentException format:@"Invoked mathematical function with bad collection parameter."];
    double mean=sum/(double)n;
    if([_name isEqualToString:@"average:"])
     return [NSNumber numberWithDouble:mean];
    double squares=0;
    e=[first objectEnumerator];
    while((item=[e nextObject])!=nil){ double d=_edenNumberValue(item)-mean; squares+=d*d; }
    return [NSNumber numberWithDouble:sqrt(squares/(double)n)];
   }
   if([_name isEqualToString:@"count:"]){
    if(![first isKindOfClass:[NSArray class]] && ![first isKindOfClass:[NSSet class]])
     [NSException raise:NSInvalidArgumentException format:@"Invoked count with non-collection parameter."];
    return [NSNumber numberWithLongLong:(long long)[first count]];
   }
   if([_name isEqualToString:@"min:"] || [_name isEqualToString:@"max:"]){
    BOOL wantMin=[_name isEqualToString:@"min:"];
    (void)[first count];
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
    if(best==nil){
     const char *nm=[_name UTF8String]; size_t nl=strlen(nm);
     NSString *base=(nl>0 && nm[nl-1]==':') ? [_name substringToIndex:nl-1] : _name;
     [NSException raise:NSInvalidArgumentException format:@"Invoked %@ with empty collection.", base];
    }
    if([best isKindOfClass:[NSDecimalNumber class]])
     return best;
    if([best isKindOfClass:[NSNumber class]] && strcmp([(NSNumber *)best objCType], @encode(double)) == 0)
     return [NSNumber numberWithDouble:[best doubleValue]];
    if(_edenIsIntegerNumber(best))
     return [NSNumber numberWithLongLong:[best longLongValue]];
    return best;
   }
   if([_name isEqualToString:@"median:"]){
    NSArray *sorted=[first sortedArrayUsingSelector:@selector(compare:)];
    NSUInteger n=[sorted count];
    if(n==0)
     [NSException raise:NSRangeException format:@"*** -[__NSArray0 objectAtIndex:]: index 18446744073709551615 beyond bounds for empty array"];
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
    else {
     if(_edenIsIntegerNumber(a) && _edenIsIntegerNumber(b))
      return [NSNumber numberWithLongLong:([a longLongValue]+[b longLongValue])/2];
     average=(double)(((long long)[a doubleValue]+(long long)[b doubleValue])/2);
    }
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
   if([_name isEqualToString:@"objectFrom:withIndex:"]){
    id index=[values count]>1?[values objectAtIndex:1]:nil;
    if([first isKindOfClass:[NSDictionary class]])
     return [first objectForKey:index];
    if([index isKindOfClass:[NSNumber class]])
     return [first objectAtIndex:[index unsignedIntegerValue]];
    [NSException raise:NSInternalInconsistencyException format:@"The symbolic index %@ is unknown.", index];
   }
   if([_name isEqualToString:@"add:to:"] || [_name isEqualToString:@"multiply:by:"] ||
      [_name isEqualToString:@"divide:by:"] || [_name isEqualToString:@"from:subtract:"] ||
      [_name isEqualToString:@"modulus:by:"]){
    id second=[values count]>1?[values objectAtIndex:1]:nil;
    if(_edenIsIntegerNumber(first) && _edenIsIntegerNumber(second)){
     long long a=[first longLongValue], b=[second longLongValue], r=0;
     if([_name isEqualToString:@"add:to:"]) r=a+b;
     else if([_name isEqualToString:@"multiply:by:"]) r=a*b;
     else if([_name isEqualToString:@"divide:by:"]) r=b!=0?a/b:0;
     else if([_name isEqualToString:@"from:subtract:"]) r=a-b;
     else r=b!=0?a%b:0;
     return [NSNumber numberWithLongLong:r];
    }
    double a=_edenNumberValue(first);
    double b=second?_edenNumberValue(second):0.0;
    double r=0;
    if([_name isEqualToString:@"add:to:"]) r=a+b;
    else if([_name isEqualToString:@"multiply:by:"]) r=a*b;
    else if([_name isEqualToString:@"divide:by:"]) r=b!=0.0?a/b:0.0;
    else if([_name isEqualToString:@"from:subtract:"]) r=a-b;
    else r=(double)((long long)a % (long long)(b!=0.0?b:1.0));
    return [NSNumber numberWithDouble:r];
   }
   if([_name isEqualToString:@"bitwiseAnd:with:"] || [_name isEqualToString:@"bitwiseOr:with:"] ||
      [_name isEqualToString:@"bitwiseXor:with:"] || [_name isEqualToString:@"leftshift:by:"] ||
      [_name isEqualToString:@"rightshift:by:"]){
    long long a=[first longLongValue];
    long long b=[values count]>1?[[values objectAtIndex:1] longLongValue]:0, r=0;
    if([_name isEqualToString:@"bitwiseAnd:with:"]) r=a&b;
    else if([_name isEqualToString:@"bitwiseOr:with:"]) r=a|b;
    else if([_name isEqualToString:@"bitwiseXor:with:"]) r=a^b;
    else if([_name isEqualToString:@"leftshift:by:"]) r=(b>=0&&b<63)?(a<<b):0;
    else r=(b>=0&&b<63)?(a>>b):0;
    return [NSNumber numberWithLongLong:r];
   }
   if([_name isEqualToString:@"onesComplement:"])
    return [NSNumber numberWithLongLong:~[first longLongValue]];
   if([_name isEqualToString:@"canonical:"])
    return _edenCanonicalString(first);
   if([_name isEqualToString:@"uppercase:"])
    return [first uppercaseString];
   if([_name isEqualToString:@"lowercase:"])
    return [first lowercaseString];
   if([_name isEqualToString:@"length:"])
    return [NSNumber numberWithLongLong:(long long)[first length]];
   if([_name isEqualToString:@"now"])
    return [NSDate date];
   if([_name isEqualToString:@"noindex:"])
    return first;

   [NSException raise:NSInternalInconsistencyException format:@"%@ is not a supported method.", _name];
   return nil;
}

-(NSString *)description {
   static const struct { const char *name; const char *op; } infix[] = {
    {"add:to:", " + "}, {"from:subtract:", " - "}, {"multiply:by:", " * "},
    {"divide:by:", " / "}, {"bitwiseAnd:with:", " & "}, {"bitwiseOr:with:", " | "},
    {"bitwiseXor:with:", " ^ "}, {"leftshift:by:", " << "}, {"rightshift:by:", " >> "},
    {"raise:toPower:", " ** "}, {NULL, NULL}};
   NSInteger i,count=[_arguments count];
   if(count==2){
    for(i=0;infix[i].name;i++)
     if([_name isEqualToString:[NSString stringWithUTF8String:infix[i].name]])
      return [NSString stringWithFormat:@"%@%s%@",[_arguments objectAtIndex:0],infix[i].op,[_arguments objectAtIndex:1]];
   }
   if(count==1 && [_name isEqualToString:@"onesComplement:"])
    return [NSString stringWithFormat:@"~%@",[_arguments objectAtIndex:0]];
   if(count==2 && [_name isEqualToString:@"castObject:toType:"])
    return [NSString stringWithFormat:@"CAST(%@, %@)",[_arguments objectAtIndex:0],[_arguments objectAtIndex:1]];
   if(count==2 && [_name isEqualToString:@"objectFrom:withIndex:"])
    return [NSString stringWithFormat:@"%@[%@]",[_arguments objectAtIndex:0],[_arguments objectAtIndex:1]];
   NSMutableString *result=[NSMutableString string];

   [result appendFormat:@"%@(",_name];
   for(i=0;i<count;i++)
    [result appendFormat:@"%@%s",[_arguments objectAtIndex:i],(i+1<count)?", ":""];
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
