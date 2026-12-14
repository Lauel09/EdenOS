// SPDX-License-Identifier: MPL-2.0
#import <CoreData/NSFetchRequest.h>
#import <CoreData/NSPersistentStoreResult.h>
#import <Foundation/Foundation.h>

@implementation NSAsynchronousFetchRequest

- (instancetype)initWithFetchRequest:(NSFetchRequest *)request completionBlock:(NSPersistentStoreAsynchronousFetchResultCompletionBlock)block {
    _fetchRequest = [request retain];
    _completionBlock = [block copy];
    _estimatedResultCount = 0;
    return self;
}

- (void)dealloc {
    [_fetchRequest release];
    [_completionBlock release];
    [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone {
    NSAsynchronousFetchRequest *copy = NSCopyObject(self, 0, zone);
    copy->_fetchRequest = [_fetchRequest retain];
    copy->_completionBlock = [_completionBlock copy];
    return copy;
}

- (NSFetchRequest *)fetchRequest { return _fetchRequest; }
- (NSPersistentStoreAsynchronousFetchResultCompletionBlock)completionBlock { return _completionBlock; }
- (NSInteger)estimatedResultCount { return _estimatedResultCount; }
- (void)setEstimatedResultCount:(NSInteger)value { _estimatedResultCount = value; }

@end

@implementation NSPersistentStoreAsynchronousResult

- (NSManagedObjectContext *)managedObjectContext { return _managedObjectContext; }
- (NSError *)operationError { return _operationError; }
- (NSProgress *)progress { return _progress; }
- (void)cancel { _cancelled = YES; }
- (BOOL)_isCancelled { return _cancelled; }

- (void)_setOperationError:(NSError *)value {
    value = [value retain];
    [_operationError release];
    _operationError = value;
}

- (void)_setManagedObjectContext:(NSManagedObjectContext *)value {
    _managedObjectContext = value;
}

- (void)dealloc {
    [_operationError release];
    [_progress release];
    [super dealloc];
}

@end

@implementation NSAsynchronousFetchResult

- (id)fetchRequest { return _fetchRequest; }
- (NSArray *)finalResult { return _finalResult; }

- (void)_setFetchRequest:(id)value {
    value = [value retain];
    [_fetchRequest release];
    _fetchRequest = value;
}

- (void)_setFinalResult:(NSArray *)value {
    value = [value retain];
    [_finalResult release];
    _finalResult = value;
}

- (void)dealloc {
    [_fetchRequest release];
    [_finalResult release];
    [super dealloc];
}

@end

@interface NSAsynchronousFetchResult (F33Delivery)
+ (void)_f33RunFetch:(NSArray *)args;
@end

@implementation NSAsynchronousFetchResult (F33Delivery)

+ (void)_f33RunFetch:(NSArray *)args {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSAsynchronousFetchResult *result = [args objectAtIndex:0];
    NSAsynchronousFetchRequest *request = [args objectAtIndex:1];
    NSManagedObjectContext *context = [args objectAtIndex:2];
    NSError *error = nil;
    NSArray *final = [context executeFetchRequest:[request fetchRequest] error:&error];
    NSPersistentStoreAsynchronousFetchResultCompletionBlock block = [[request completionBlock] copy];
    /* delivery hops back asynchronously so cancel (and executeRequest returning) win first, like a context-queue dispatch */
    [NSThread sleepForTimeInterval:0.03];
    if ([result _isCancelled]) {
        [result _setFinalResult:[NSArray array]];
    } else if (error != nil) {
        [result _setOperationError:error];
    } else {
        [result _setFinalResult:final];
    }
    if (block != nil) {
        block(result);
        [block release];
    }
    [pool release];
}

+ (void)_f33StartFetchWithResult:(NSAsynchronousFetchResult *)result request:(NSAsynchronousFetchRequest *)request context:(NSManagedObjectContext *)context {
    NSArray *args = [NSArray arrayWithObjects:result, request, context, nil];
    [NSThread detachNewThreadSelector:@selector(_f33RunFetch:) toTarget:self withObject:args];
}

@end
