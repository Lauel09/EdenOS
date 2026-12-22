/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import "NSExpression_operator.h"
#import "NSExpression_keypath.h"
#import <Foundation/NSArray.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSDecimalNumber.h>
#import <Foundation/NSString.h>
#import <Foundation/NSKeyValueCoding.h>
#include <math.h>
#include <string.h>

static BOOL edenIsDoubleNumber(id v) {
   if (![v isKindOfClass:[NSNumber class]]) return NO;
   const char *t = [(NSNumber *)v objCType];
   return strcmp(t, @encode(double)) == 0 || strcmp(t, @encode(float)) == 0;
}

static id edenDecimalOf(id v) {
   if ([v isKindOfClass:[NSDecimalNumber class]]) return v;
   if ([v isKindOfClass:[NSNumber class]])
      return [NSDecimalNumber decimalNumberWithDecimal:[v decimalValue]];
   return [NSDecimalNumber decimalNumberWithString:[v description]];
}

#import <Foundation/NSCoder.h>
#import <Foundation/NSSet.h>

@implementation NSExpression_operator

+ (BOOL)supportsSecureCoding {
   return YES;
}

- initWithOperator:(NSExpressionOperator)operator arguments:(NSArray *)arguments {
   _operator = operator;
   _arguments = [arguments retain];
   return self;
}

- (id)initWithCoder:(NSCoder *)coder {
   self = [super initWithCoder:coder];
   if (self == nil)
      return nil;
   if ([coder allowsKeyedCoding]) {
      _operator = (NSExpressionOperator)[coder decodeIntegerForKey:@"NSOperator"];
      NSSet *classes = [NSSet setWithObjects:[NSArray class], [NSExpression class], nil];
      _arguments = [[coder decodeObjectOfClasses:classes forKey:@"NSArguments"] retain];
   } else {
      [coder decodeValueOfObjCType:@encode(NSExpressionOperator) at:&_operator];
      _arguments = [[coder decodeObject] retain];
   }
   return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
   [super encodeWithCoder:coder];
   if ([coder allowsKeyedCoding]) {
      [coder encodeInteger:(NSInteger)_operator forKey:@"NSOperator"];
      [coder encodeObject:_arguments forKey:@"NSArguments"];
   } else {
      [coder encodeValueOfObjCType:@encode(NSExpressionOperator) at:&_operator];
      [coder encodeObject:_arguments];
   }
}

- (void)allowEvaluation {
   for (NSExpression *e in _arguments) {
      [e allowEvaluation];
   }
}

+(NSExpression *)expressionForOperator:(NSExpressionOperator)operator arguments:(NSArray *)arguments {
   return [[[self alloc] initWithOperator:operator arguments:arguments] autorelease];
}

-(NSArray *)arguments {
   return _arguments;
}

-(NSString *)description {
   NSMutableString *result=[NSMutableString string];
   NSMutableArray  *args=[NSMutableArray array];
   NSInteger        i,count=[_arguments count];
   
   for(i=0;i<count;i++){
    NSExpression *check=[_arguments objectAtIndex:i];
    NSString     *precedence=[check description];
    
    if([check isKindOfClass:[NSExpression_operator class]])
     precedence=[NSString stringWithFormat:@"(%@)",precedence];

    [args addObject:precedence];
   }
   
   switch(_operator){

    case NSExpressionOperatorNegate:
     [result appendFormat:@"0 - %@",[args objectAtIndex:0]];
     break;

    case NSExpressionOperatorAdd:
     [result appendFormat:@"%@ + %@",[args objectAtIndex:0],[args objectAtIndex:1]];
     break;

    case NSExpressionOperatorSubtract:
     [result appendFormat:@"%@ - %@",[args objectAtIndex:0],[args objectAtIndex:1]];
     break;

    case NSExpressionOperatorMultiply:
     [result appendFormat:@"%@ * %@",[args objectAtIndex:0],[args objectAtIndex:1]];
     break;

    case NSExpressionOperatorDivide:
     [result appendFormat:@"%@ / %@",[args objectAtIndex:0],[args objectAtIndex:1]];
     break;

    case NSExpressionOperatorExp:
     [result appendFormat:@"%@ ** %@",[args objectAtIndex:0],[args objectAtIndex:1]];
     break;

    case NSExpressionOperatorAssign:
     [result appendFormat:@"%@ := %@",[args objectAtIndex:0],[args objectAtIndex:1]];
     break;

    case NSExpressionOperatorKeypath:
     [result appendFormat:@"%@.%@",[args objectAtIndex:0],[args objectAtIndex:1]];
     break;

    case NSExpressionOperatorIndex:
     [result appendFormat:@"%@[%@]",[args objectAtIndex:0],[args objectAtIndex:1]];
     break;

    case NSExpressionOperatorIndexFirst:
     [result appendFormat:@"%@[FIRST]",[args objectAtIndex:0]];
     break;

    case NSExpressionOperatorIndexLast:
     [result appendFormat:@"%@[LAST]",[args objectAtIndex:0]];
     break;

    case NSExpressionOperatorIndexSize:
     [result appendFormat:@"%@[SIZE]",[args objectAtIndex:0]];
     break;
   }
   
   return result;
}

-expressionValueWithObject:object context:(NSMutableDictionary *)context {
   id left=[[_arguments objectAtIndex:0] expressionValueWithObject:object context:context];
   if (_operator == NSExpressionOperatorNegate || _operator == NSExpressionOperatorAdd ||
       _operator == NSExpressionOperatorSubtract || _operator == NSExpressionOperatorMultiply ||
       _operator == NSExpressionOperatorDivide || _operator == NSExpressionOperatorExp) {
      id right = (_operator == NSExpressionOperatorNegate) ? nil
                   : [[_arguments objectAtIndex:1] expressionValueWithObject:object context:context];
      if (left == nil || (_operator != NSExpressionOperatorNegate && right == nil))
         return nil;
      if ([left isKindOfClass:[NSDecimalNumber class]] || [right isKindOfClass:[NSDecimalNumber class]]) {
         NSDecimalNumber *a = edenDecimalOf(left);
         NSDecimalNumber *b = right ? edenDecimalOf(right) : nil;
         /* host: -x prints/stores as 0 - x */
         NSDecimalNumber *zero = [NSDecimalNumber zero];
         switch (_operator) {
            case NSExpressionOperatorNegate: return [zero decimalNumberBySubtracting:a];
            case NSExpressionOperatorAdd: return [a decimalNumberByAdding:b];
            case NSExpressionOperatorSubtract: return [a decimalNumberBySubtracting:b];
            case NSExpressionOperatorMultiply: return [a decimalNumberByMultiplyingBy:b];
            case NSExpressionOperatorDivide: return [a decimalNumberByDividingBy:b];
            case NSExpressionOperatorExp: {
               double r = pow([a doubleValue], [b doubleValue]);
               return [NSNumber numberWithDouble:r]; }
            default: return nil;
         }
      }
      if (edenIsDoubleNumber(left) || edenIsDoubleNumber(right) || _operator == NSExpressionOperatorExp) {
         double a = [left doubleValue];
         double b = right ? [right doubleValue] : 0.0;
         double r;
         switch (_operator) {
            case NSExpressionOperatorNegate: r = -a; break;
            case NSExpressionOperatorAdd: r = a + b; break;
            case NSExpressionOperatorSubtract: r = a - b; break;
            case NSExpressionOperatorMultiply: r = a * b; break;
            case NSExpressionOperatorDivide: r = a / b; break;
            case NSExpressionOperatorExp: r = pow(a, b); break;
            default: r = 0; break;
         }
         return [NSNumber numberWithDouble:r];
      }
      {
         long long a = [left longLongValue];
         long long b = right ? [right longLongValue] : 0;
         long long r;
         switch (_operator) {
            case NSExpressionOperatorNegate: r = -a; break;
            case NSExpressionOperatorAdd: r = a + b; break;
            case NSExpressionOperatorSubtract: r = a - b; break;
            case NSExpressionOperatorMultiply: r = a * b; break;
            case NSExpressionOperatorDivide: r = b ? a / b : 0; break;
            case NSExpressionOperatorExp: r = (long long)pow((double)a, (double)b); break;
            default: r = 0; break;
         }
         return [NSNumber numberWithLongLong:r];
      }
   }
   switch(_operator){
    case NSExpressionOperatorKeypath: {
      NSExpression_keypath *right=[_arguments objectAtIndex:1];
      NSString *keyPath=[right isKindOfClass:[NSExpression_keypath class]] ? [right keyPath] : [right description];
      NSExpression_keypath *leftExpr=[_arguments objectAtIndex:0];
      if ([leftExpr isKindOfClass:[NSExpression_keypath class]] && [[leftExpr keyPath] hasPrefix:@"@"] && left != nil)
         return [left valueForKeyPath:[NSString stringWithFormat:@"%@.%@", [leftExpr keyPath], keyPath]];
      return left ? [left valueForKeyPath:keyPath] : nil;
     }
    case NSExpressionOperatorIndex: {
      id idx=[[_arguments objectAtIndex:1] expressionValueWithObject:object context:context];
      return [(NSArray *)left objectAtIndex:[idx unsignedIntegerValue]];
     }
    case NSExpressionOperatorIndexFirst:
      return [left count] ? [(NSArray *)left objectAtIndex:0] : nil;
    case NSExpressionOperatorIndexLast:
      return [left count] ? [(NSArray *)left objectAtIndex:[left count]-1] : nil;
    case NSExpressionOperatorIndexSize:
      return [NSNumber numberWithUnsignedInteger:[left count]];
    default:
      return [super expressionValueWithObject:object context:context];
   }
}

-(NSExpression *)_expressionWithSubstitutionVariables:(NSDictionary *)variables {
   NSMutableArray *array=[NSMutableArray array];
   NSInteger       i,count=[_arguments count];
      
   for(i=0;i<count;i++)
    [array addObject:[[_arguments objectAtIndex:i] _expressionWithSubstitutionVariables:variables]];

   return [NSExpression_operator expressionForOperator:_operator arguments:array];
}

@end
