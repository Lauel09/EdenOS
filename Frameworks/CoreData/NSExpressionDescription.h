/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreData/NSPropertyDescription.h>
#import <CoreData/NSAttributeDescription.h>

@class NSExpression;

@interface NSExpressionDescription : NSPropertyDescription {
    NSExpression *_expression;
    NSAttributeType _expressionResultType;
}

- (NSExpression *)expression;
- (NSAttributeType)expressionResultType;

- (void)setExpression:(NSExpression *)value;
- (void)setExpressionResultType:(NSAttributeType)value;

@end
