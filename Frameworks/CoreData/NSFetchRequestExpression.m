// SPDX-License-Identifier: MPL-2.0
#import <CoreData/NSFetchRequestExpression.h>
#import <CoreData/NSFetchRequest.h>
#import <CoreData/NSManagedObjectContext.h>
#import <Foundation/NSNumber.h>

@implementation NSFetchRequestExpression

+ (NSExpression *)expressionForFetch:(NSExpression *)fetch context:(NSExpression *)context countOnly:(BOOL)countFlag {
    return [[[self alloc] _initForFetch:fetch context:context countOnly:countFlag] autorelease];
}

- (id)_initForFetch:(NSExpression *)fetch context:(NSExpression *)context countOnly:(BOOL)countFlag {
    self = [super initWithExpressionType:NSFetchRequestExpressionType];
    if (self) {
        _requestExpression = [fetch retain];
        _contextExpression = [context retain];
        _countOnlyRequest = countFlag;
    }
    return self;
}

- (void)dealloc {
    [_requestExpression release];
    [_contextExpression release];
    [super dealloc];
}

- (NSExpression *)requestExpression { return _requestExpression; }
- (NSExpression *)contextExpression { return _contextExpression; }
- (BOOL)isCountOnlyRequest { return _countOnlyRequest; }

- (id)expressionValueWithObject:object context:(NSMutableDictionary *)context {
    NSFetchRequest *request = [_requestExpression expressionValueWithObject:object context:context];
    NSManagedObjectContext *managedObjectContext = [_contextExpression expressionValueWithObject:object context:context];

    if (_countOnlyRequest)
        return [NSNumber numberWithUnsignedInteger:[managedObjectContext countForFetchRequest:request error:NULL]];
    return [managedObjectContext executeFetchRequest:request error:NULL];
}

- (id)copyWithZone:(NSZone *)zone {
    return [[NSFetchRequestExpression allocWithZone:zone] _initForFetch:_requestExpression context:_contextExpression countOnly:_countOnlyRequest];
}

@end
