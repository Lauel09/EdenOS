// SPDX-License-Identifier: MPL-2.0
#import <Foundation/NSExpression.h>

@class NSFetchRequest, NSManagedObjectContext;

static const NSExpressionType NSFetchRequestExpressionType = (NSExpressionType)50;

@interface NSFetchRequestExpression : NSExpression {
    NSExpression *_requestExpression;
    NSExpression *_contextExpression;
    BOOL _countOnlyRequest;
}

+ (NSExpression *)expressionForFetch:(NSExpression *)fetch context:(NSExpression *)context countOnly:(BOOL)countFlag;

@property (readonly, strong) NSExpression *requestExpression;
@property (readonly, strong) NSExpression *contextExpression;
@property (getter=isCountOnlyRequest, readonly) BOOL countOnlyRequest;

@end
