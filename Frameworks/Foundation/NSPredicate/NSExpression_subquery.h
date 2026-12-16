/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/NSExpression.h>
#import <Foundation/NSPredicate.h>

@interface NSExpression_subquery : NSExpression {
    NSExpression *_expression;
    NSString *_variable;
    NSPredicate *_predicate;
}

- initWithExpression:(NSExpression *)expression variable:(NSString *)variable predicate:(NSPredicate *)predicate;

@end
