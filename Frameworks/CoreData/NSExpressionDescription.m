/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreData/NSExpressionDescription.h>
#import <Foundation/NSKeyedUnarchiver.h>
#import <Foundation/NSException.h>

@implementation NSExpressionDescription

-initWithCoder:(NSCoder *)coder {
   if(![coder allowsKeyedCoding])
    [NSException raise: NSInvalidArgumentException format: @"%@ can not initWithCoder:%@", [self class], [coder class]];

   [super initWithCoder:coder];

   return self;
}

-(void)dealloc {
   [_expression release];
   [super dealloc];
}

-(NSExpression *)expression {
   return _expression;
}

-(NSAttributeType)expressionResultType {
   return _expressionResultType;
}

-(void)setExpression:(NSExpression *)value {
   value = [value retain];
   [_expression release];
   _expression = value;
}

-(void)setExpressionResultType:(NSAttributeType)value {
   _expressionResultType = value;
}

@end
