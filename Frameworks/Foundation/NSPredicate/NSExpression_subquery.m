/* SPDX-License-Identifier: MPL-2.0 */
#import "NSExpression_subquery.h"
#import <Foundation/NSArray.h>
#import <Foundation/NSMutableArray.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSMutableDictionary.h>
#import <Foundation/NSEnumerator.h>
#import <Foundation/NSString.h>

@implementation NSExpression_subquery

- initWithExpression:(NSExpression *)expression variable:(NSString *)variable predicate:(NSPredicate *)predicate {
    [super initWithExpressionType:NSFunctionExpressionType];
    _expression = [expression retain];
    _variable = [variable copy];
    _predicate = [predicate retain];
    return self;
}

-(void)dealloc {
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
