/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * Clean-room CryptoTokenKit.framework implementation for EdenOS.
 */

#import "CryptoTokenKit.h"

NSString *const TKErrorDomain = @"CryptoTokenKit";

@implementation TKTokenWatcherTokenInfo {
    NSString *_tokenID;
    NSString *_slotName;
    NSString *_driverName;
}

- (instancetype)_initWithTokenID:(NSString *)tokenID
                        slotName:(nullable NSString *)slotName
                      driverName:(nullable NSString *)driverName {
    self = [super init];
    if (self != nil) {
        _tokenID = [tokenID copy];
        _slotName = [slotName copy];
        _driverName = [driverName copy];
    }
    return self;
}

- (void)dealloc {
    [_tokenID release];
    [_slotName release];
    [_driverName release];
    [super dealloc];
}

- (NSString *)tokenID {
    return _tokenID;
}

- (nullable NSString *)slotName {
    return _slotName;
}

- (nullable NSString *)driverName {
    return _driverName;
}

@end

@implementation TKTokenWatcher {
    NSLock *_lock;
    NSMutableDictionary *_tokenInfos;
    NSMutableDictionary *_removalHandlers;
    void (^_insertionHandler)(NSString *);
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _lock = [[NSLock alloc] init];
        _tokenInfos = [[NSMutableDictionary alloc] init];
        _removalHandlers = [[NSMutableDictionary alloc] init];
        _insertionHandler = nil;
    }
    return self;
}

- (instancetype)initWithInsertionHandler:(void (^)(NSString *tokenID))insertionHandler {
    self = [self init];
    if (self != nil && insertionHandler != nil) {
        [self setInsertionHandler:insertionHandler];
    }
    return self;
}

- (void)dealloc {
    [_lock lock];
    void (^handler)(NSString *) = _insertionHandler;
    _insertionHandler = nil;
    [_removalHandlers removeAllObjects];
    [_tokenInfos removeAllObjects];
    [_lock unlock];

    [handler release];
    [_removalHandlers release];
    [_tokenInfos release];
    [_lock release];
    [super dealloc];
}

- (NSArray *)tokenIDs {
    [_lock lock];
    NSArray *ids = [[_tokenInfos allKeys] copy];
    [_lock unlock];
    if (ids == nil) {
        return [NSArray array];
    }
    return [ids autorelease];
}

- (void)setInsertionHandler:(void (^)(NSString *tokenID))insertionHandler {
    NSArray *existingIDs = nil;
    void (^oldHandler)(NSString *) = nil;
    void (^newHandler)(NSString *) = insertionHandler != nil ? [insertionHandler copy] : nil;

    [_lock lock];
    oldHandler = _insertionHandler;
    _insertionHandler = newHandler;
    if (newHandler != nil && [_tokenInfos count] > 0) {
        existingIDs = [[_tokenInfos allKeys] copy];
    }
    [_lock unlock];

    [oldHandler release];

    if (newHandler != nil && existingIDs != nil) {
        for (NSString *tid in existingIDs) {
            newHandler(tid);
        }
    }
    [existingIDs release];
}

- (void)addRemovalHandler:(void (^)(NSString *tokenID))removalHandler
               forTokenID:(NSString *)tokenID {
    if (removalHandler == nil || tokenID == nil) {
        return;
    }

    BOOL exists = NO;
    [_lock lock];
    exists = ([_tokenInfos objectForKey:tokenID] != nil);
    if (exists) {
        void (^copied)(NSString *) = [removalHandler copy];
        [_removalHandlers setObject:copied forKey:tokenID];
        [copied release];
    }
    [_lock unlock];

    if (!exists) {
        removalHandler(tokenID);
    }
}

- (nullable TKTokenWatcherTokenInfo *)tokenInfoForTokenID:(NSString *)tokenID {
    if (tokenID == nil) {
        return nil;
    }
    [_lock lock];
    TKTokenWatcherTokenInfo *info = [[_tokenInfos objectForKey:tokenID] retain];
    [_lock unlock];
    return [info autorelease];
}

@end
