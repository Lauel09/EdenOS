/*
 * Copyright (c) 2007 Christopher J. W. Lloyd
 * Copyright (c) 2026 EdenOS Contributors
 * SPDX-License-Identifier: MPL-2.0
 */

#import <Foundation/NSArray.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSException.h>
#import <Foundation/NSNotification.h>
#import <Foundation/NSObject.h>
#import <Foundation/NSOperationQueue.h>
#import <Foundation/NSPredicate.h>
#import <Foundation/NSSortDescriptor.h>
#import <Foundation/NSString.h>
#import <Foundation/NSURL.h>

FOUNDATION_EXPORT NSString *const NSMetadataQueryDidStartGatheringNotification;
FOUNDATION_EXPORT NSString *const NSMetadataQueryGatheringProgressNotification;
FOUNDATION_EXPORT NSString *const NSMetadataQueryDidFinishGatheringNotification;
FOUNDATION_EXPORT NSString *const NSMetadataQueryDidUpdateNotification;

@interface NSMetadataItem : NSObject
- (instancetype)initWithURL:(NSURL *)url;
- (id)valueForAttribute:(NSString *)key;
@end

/* Privacy-first NSMetadataQuery: never runs background Spotlight indexing or
 * unsolicited filesystem crawls. Evaluates only explicitly supplied
 * searchItems (if any) and otherwise finishes gathering cleanly with 0 results. */
@interface NSMetadataQuery : NSObject {
    id _delegate;
    NSPredicate *_predicate;
    NSArray *_sortDescriptors;
    NSArray *_valueListAttributes;
    NSArray *_groupingAttributes;
    NSTimeInterval _notificationBatchingInterval;
    NSArray *_searchScopes;
    NSArray *_searchItems;
    NSOperationQueue *_operationQueue;
    NSMutableArray *_results;
    BOOL _started;
    BOOL _gathering;
    BOOL _stopped;
    NSInteger _disableUpdatesCount;
}

- (id)delegate;
- (void)setDelegate:(id)delegate;
- (NSPredicate *)predicate;
- (void)setPredicate:(NSPredicate *)predicate;
- (NSArray *)sortDescriptors;
- (void)setSortDescriptors:(NSArray *)descriptors;
- (NSArray *)valueListAttributes;
- (void)setValueListAttributes:(NSArray *)attrs;
- (NSArray *)groupingAttributes;
- (void)setGroupingAttributes:(NSArray *)attrs;
- (NSTimeInterval)notificationBatchingInterval;
- (void)setNotificationBatchingInterval:(NSTimeInterval)ti;
- (NSArray *)searchScopes;
- (void)setSearchScopes:(NSArray *)scopes;
- (NSArray *)searchItems;
- (void)setSearchItems:(NSArray *)items;
- (NSOperationQueue *)operationQueue;
- (void)setOperationQueue:(NSOperationQueue *)queue;

- (BOOL)startQuery;
- (void)stopQuery;
- (BOOL)isStarted;
- (BOOL)isGathering;
- (BOOL)isStopped;
- (void)disableUpdates;
- (void)enableUpdates;

- (NSUInteger)resultCount;
- (id)resultAtIndex:(NSUInteger)idx;
- (void)enumerateResultsUsingBlock:(void (^)(id result, NSUInteger idx, BOOL *stop))block;
- (void)enumerateResultsWithOptions:(NSEnumerationOptions)opts
                         usingBlock:(void (^)(id result, NSUInteger idx, BOOL *stop))block;
- (NSArray *)results;
- (NSUInteger)indexOfResult:(id)result;
- (NSDictionary *)valueLists;
- (NSArray *)groupedResults;
- (id)valueOfAttribute:(NSString *)attrName forResultAtIndex:(NSUInteger)idx;

@end

@implementation NSMetadataQuery

- (instancetype)init {
    self = [super init];
    if (self == nil) {
        return nil;
    }
    _sortDescriptors = [[NSArray alloc] init];
    _valueListAttributes = [[NSArray alloc] init];
    _searchScopes = [[NSArray alloc] init];
    _notificationBatchingInterval = 1.0;
    _results = [[NSMutableArray alloc] init];
    _started = NO;
    _gathering = NO;
    _stopped = NO;
    _disableUpdatesCount = 0;
    return self;
}

- (void)dealloc {
    [_predicate release];
    [_sortDescriptors release];
    [_valueListAttributes release];
    [_groupingAttributes release];
    [_searchScopes release];
    [_searchItems release];
    [_operationQueue release];
    [_results release];
    [super dealloc];
}

- (id)delegate {
    return _delegate;
}

- (void)setDelegate:(id)delegate {
    _delegate = delegate;
}

- (NSPredicate *)predicate {
    return _predicate;
}

- (void)setPredicate:(NSPredicate *)predicate {
    if (_predicate != predicate) {
        [_predicate release];
        _predicate = [predicate copy];
    }
}

- (NSArray *)sortDescriptors {
    return _sortDescriptors;
}

- (void)setSortDescriptors:(NSArray *)descriptors {
    if (_sortDescriptors != descriptors) {
        [_sortDescriptors release];
        _sortDescriptors = descriptors != nil ? [descriptors copy] : [[NSArray alloc] init];
    }
}

- (NSArray *)valueListAttributes {
    return _valueListAttributes;
}

- (void)setValueListAttributes:(NSArray *)attrs {
    if (_valueListAttributes != attrs) {
        [_valueListAttributes release];
        _valueListAttributes = attrs != nil ? [attrs copy] : [[NSArray alloc] init];
    }
}

- (NSArray *)groupingAttributes {
    return _groupingAttributes;
}

- (void)setGroupingAttributes:(NSArray *)attrs {
    if (_groupingAttributes != attrs) {
        [_groupingAttributes release];
        _groupingAttributes = [attrs copy];
    }
}

- (NSTimeInterval)notificationBatchingInterval {
    return _notificationBatchingInterval;
}

- (void)setNotificationBatchingInterval:(NSTimeInterval)ti {
    _notificationBatchingInterval = ti;
}

- (NSArray *)searchScopes {
    return _searchScopes;
}

- (void)setSearchScopes:(NSArray *)scopes {
    if (_searchScopes != scopes) {
        [_searchScopes release];
        _searchScopes = scopes != nil ? [scopes copy] : [[NSArray alloc] init];
    }
}

- (NSArray *)searchItems {
    return _searchItems;
}

- (void)setSearchItems:(NSArray *)items {
    if (_searchItems != items) {
        [_searchItems release];
        _searchItems = [items copy];
    }
}

- (NSOperationQueue *)operationQueue {
    return _operationQueue;
}

- (void)setOperationQueue:(NSOperationQueue *)queue {
    if (_operationQueue != queue) {
        [_operationQueue release];
        _operationQueue = [queue retain];
    }
}

- (void)_postNotificationNamed:(NSString *)name {
    NSNotificationCenter *nc = [NSNotificationCenter defaultCenter];
    if (_operationQueue != nil) {
        [self retain];
        [_operationQueue addOperationWithBlock:^{
            [nc postNotificationName:name object:self];
            [self release];
        }];
    } else {
        [nc postNotificationName:name object:self];
    }
}

- (BOOL)startQuery {
    if (_started && !_stopped) {
        return NO;
    }
    _started = YES;
    _stopped = NO;
    _gathering = YES;

    [_results removeAllObjects];
    if (_searchItems != nil) {
        for (id entry in _searchItems) {
            NSMetadataItem *item = nil;
            if ([entry isKindOfClass:[NSMetadataItem class]]) {
                item = (NSMetadataItem *)entry;
            } else if ([entry isKindOfClass:[NSURL class]]) {
                item = [[[NSMetadataItem alloc] initWithURL:(NSURL *)entry] autorelease];
            }
            if (item == nil) {
                continue;
            }
            if (_predicate != nil) {
                @try {
                    if (![_predicate evaluateWithObject:item]) {
                        continue;
                    }
                } @catch (NSException *ex) {
                    (void)ex;
                    continue;
                }
            }
            [_results addObject:item];
        }
        if ([_sortDescriptors count] > 0 && [_results count] > 1) {
            [_results sortUsingDescriptors:_sortDescriptors];
        }
    }

    [self _postNotificationNamed:NSMetadataQueryDidStartGatheringNotification];
    _gathering = NO;
    [self _postNotificationNamed:NSMetadataQueryDidFinishGatheringNotification];
    return YES;
}

- (void)stopQuery {
    if (!_started) {
        return;
    }
    _gathering = NO;
    _stopped = YES;
}

- (BOOL)isStarted {
    return _started;
}

- (BOOL)isGathering {
    return _gathering;
}

- (BOOL)isStopped {
    return _stopped;
}

- (void)disableUpdates {
    _disableUpdatesCount++;
}

- (void)enableUpdates {
    if (_disableUpdatesCount > 0) {
        _disableUpdatesCount--;
    }
}

- (NSUInteger)resultCount {
    return [_results count];
}

- (id)resultAtIndex:(NSUInteger)idx {
    return [_results objectAtIndex:idx];
}

- (void)enumerateResultsUsingBlock:(void (^)(id result, NSUInteger idx, BOOL *stop))block {
    if (block == NULL) {
        return;
    }
    NSUInteger count = [_results count];
    BOOL stop = NO;
    for (NSUInteger i = 0; i < count; i++) {
        block([_results objectAtIndex:i], i, &stop);
        if (stop) {
            break;
        }
    }
}

- (void)enumerateResultsWithOptions:(NSEnumerationOptions)opts
                         usingBlock:(void (^)(id result, NSUInteger idx, BOOL *stop))block {
    (void)opts;
    [self enumerateResultsUsingBlock:block];
}

- (NSArray *)results {
    return [[_results copy] autorelease];
}

- (NSUInteger)indexOfResult:(id)result {
    return [_results indexOfObject:result];
}

- (NSDictionary *)valueLists {
    return [NSDictionary dictionary];
}

- (NSArray *)groupedResults {
    return [NSArray array];
}

- (id)valueOfAttribute:(NSString *)attrName forResultAtIndex:(NSUInteger)idx {
    id item = [_results objectAtIndex:idx];
    if ([item respondsToSelector:@selector(valueForAttribute:)]) {
        return [item valueForAttribute:attrName];
    }
    return nil;
}

@end
