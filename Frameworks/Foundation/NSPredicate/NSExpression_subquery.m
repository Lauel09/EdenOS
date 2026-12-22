/* SPDX-License-Identifier: MPL-2.0 */
#import "NSExpression_subquery.h"
#import <Foundation/NSArray.h>
#import <Foundation/NSCoder.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSEnumerator.h>
#import <Foundation/NSMutableArray.h>
#import <Foundation/NSMutableDictionary.h>
#import <Foundation/NSSet.h>
#import <Foundation/NSString.h>

@implementation NSExpression_subquery

+ (BOOL)supportsSecureCoding {
   return YES;
}

- initWithExpression:(NSExpression *)expression variable:(NSString *)variable predicate:(NSPredicate *)predicate {
   [super initWithExpressionType:NSSubqueryExpressionType];
   _expression = [expression retain];
   _variable = [variable copy];
   _predicate = [predicate retain];
   return self;
}

- (id)initWithCoder:(NSCoder *)coder {
   self = [super initWithCoder:coder];
   if (self == nil)
      return nil;
   _type = NSSubqueryExpressionType;
   if ([coder allowsKeyedCoding]) {
      _expression = [[coder decodeObjectOfClass:[NSExpression class] forKey:@"NSSubqueryExpression"] retain];
      _variable = [[coder decodeObjectOfClass:[NSString class] forKey:@"NSSubqueryVariable"] copy];
      _predicate = [[coder decodeObjectOfClass:[NSPredicate class] forKey:@"NSSubqueryPredicate"] retain];
   } else {
      _expression = [[coder decodeObject] retain];
      _variable = [[coder decodeObject] copy];
      _predicate = [[coder decodeObject] retain];
   }
   return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
   [super encodeWithCoder:coder];
   if ([coder allowsKeyedCoding]) {
      [coder encodeObject:_expression forKey:@"NSSubqueryExpression"];
      [coder encodeObject:_variable forKey:@"NSSubqueryVariable"];
      [coder encodeObject:_predicate forKey:@"NSSubqueryPredicate"];
   } else {
      [coder encodeObject:_expression];
      [coder encodeObject:_variable];
      [coder encodeObject:_predicate];
   }
}

- (void)allowEvaluation {
   [_expression allowEvaluation];
   [_predicate allowEvaluation];
}

- (void)dealloc {
   [_expression release];
   [_variable release];
   [_predicate release];
   [super dealloc];
}

-expressionValueWithObject:object context:(NSMutableDictionary *)context {
    id collection = [_expression expressionValueWithObject:object context:context];
    NSMutableArray *result = [NSMutableArray array];
    if (collection == nil)
        return result;
    NSEnumerator *e = [collection objectEnumerator];
    id item;
    while ((item = [e nextObject]) != nil) {
        NSMutableDictionary *inner = context ? [NSMutableDictionary dictionaryWithDictionary:context]
                                           : [NSMutableDictionary dictionary];
        if (_variable != nil)
            [inner setObject:item forKey:_variable];
        if ([_predicate evaluateWithObject:item substitutionVariables:inner])
            [result addObject:item];
    }
    return result;
}

-(NSString *)description {
    return [NSString stringWithFormat:@"SUBQUERY(%@, $%@, %@)", _expression, _variable, [_predicate predicateFormat]];
}

-(NSExpression *)_expressionWithSubstitutionVariables:(NSDictionary *)variables {
    NSExpression *expr = [_expression _expressionWithSubstitutionVariables:variables];
    NSPredicate *pred = [_predicate predicateWithSubstitutionVariables:variables];
    return [[[NSExpression_subquery allocWithZone:NULL] initWithExpression:expr variable:_variable predicate:pred] autorelease];
}

@end
