/* SPDX-License-Identifier: MPL-2.0
 * EdenOS NSFileCoordinator / NSFileAccessIntent.
 *
 * Single-process coordination: accessors are serialized on one recursive
 * lock and registered NSFilePresenters are notified on their own operation
 * queue, in the order the macOS host uses (relinquish, save, and the
 * reacquirer deferred until the next claim on that presenter).
 */
#import <Foundation/NSFileCoordinator.h>
#import <Foundation/NSFilePresenter.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSMutableArray.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSError.h>
#import <Foundation/FoundationErrors.h>
#import <Foundation/NSLock.h>

#ifndef NSUserCancelledError
#define NSUserCancelledError 3072
#endif
#import <Foundation/NSOperation.h>
#import <Foundation/NSOperationQueue.h>
#import <Foundation/NSString.h>
#import <Foundation/NSURL.h>
#import <Foundation/NSFileManager.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSNull.h>
#import <Foundation/NSSet.h>
#include <Block.h>
#include <pthread.h>
#import <unistd.h>

static pthread_mutex_t gAccessMutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t gAccessCond = PTHREAD_COND_INITIALIZER;
static pthread_t gAccessOwner;
static unsigned int gAccessDepth = 0;
static NSMutableArray *gPresenters = nil;
static NSMutableArray *gPendingReacquirers = nil;
static unsigned long gPurposeCounter = 0;
static NSRecursiveLock *gPresenterLock = nil;

static void edenCoordinatorInit(void) {
    if (gPresenterLock == nil) {
        gPresenterLock = [[NSRecursiveLock alloc] init];
        gPresenters = [[NSMutableArray alloc] init];
        gPendingReacquirers = [[NSMutableArray alloc] init];
    }
}

static NSError *edenCancelledError(void) {
    return [NSError errorWithDomain:NSCocoaErrorDomain code:NSUserCancelledError userInfo:nil];
}

static void edenAccessUnlock(void) {
    pthread_mutex_lock(&gAccessMutex);
    if (gAccessDepth > 0) {
        gAccessDepth--;
        if (gAccessDepth == 0) {
            pthread_cond_broadcast(&gAccessCond);
        }
    }
    pthread_mutex_unlock(&gAccessMutex);
}

static void edenRunOnPresenterQueue(id<NSFilePresenter> presenter, void (^block)(void)) {
    NSOperationQueue *queue = [presenter presentedItemOperationQueue];
    if (queue == nil) { block(); return; }
    NSBlockOperation *operation = [NSBlockOperation blockOperationWithBlock:block];
    [queue addOperations:[NSArray arrayWithObject:operation] waitUntilFinished:YES];
}

static BOOL edenPathMatches(NSString *presented, NSString *path) {
    if (presented == nil || path == nil) return NO;
    if ([presented isEqualToString:path]) return YES;
    if ([presented hasSuffix:@"/"]) return [path hasPrefix:presented];
    return [path hasPrefix:[presented stringByAppendingString:@"/"]];
}

static NSUInteger edenPresenterIndex(id<NSFilePresenter> presenter) {
    NSUInteger i, count = [gPresenters count];
    for (i = 0; i < count; i++)
        if ([gPresenters objectAtIndex:i] == presenter) return i;
    return NSNotFound;
}

static id edenPendingFor(id<NSFilePresenter> presenter) {
    NSUInteger index = edenPresenterIndex(presenter);
    if (index == NSNotFound || index >= [gPendingReacquirers count]) return nil;
    id pending = [gPendingReacquirers objectAtIndex:index];
    return pending == [NSNull null] ? nil : pending;
}

static void edenSetPendingFor(id<NSFilePresenter> presenter, id block) {
    NSUInteger index = edenPresenterIndex(presenter);
    if (index == NSNotFound) return;
    [gPendingReacquirers replaceObjectAtIndex:index withObject:(block ?: (id)[NSNull null])];
}

static void edenFlushPending(id<NSFilePresenter> presenter) {
    id pending = edenPendingFor(presenter);
    if (pending == nil) return;
    void (^reacquirer)(void) = Block_copy(pending);
    edenSetPendingFor(presenter, nil);
    edenRunOnPresenterQueue(presenter, ^{ reacquirer(); });
    Block_release(reacquirer);
}

static void edenRelinquish(id<NSFilePresenter> presenter, BOOL toWriter) {
    if (toWriter) {
        if (![presenter respondsToSelector:@selector(relinquishPresentedItemToWriter:)]) return;
    } else {
        if (![presenter respondsToSelector:@selector(relinquishPresentedItemToReader:)]) return;
    }
    __block void (^reacquirer)(void) = nil;
    edenRunOnPresenterQueue(presenter, ^{
        void (^capture)(void (^)(void)) = ^(void (^re)(void)) {
            reacquirer = Block_copy(re);
        };
        if (toWriter)
            [presenter relinquishPresentedItemToWriter:capture];
        else
            [presenter relinquishPresentedItemToReader:capture];
    });
    if (reacquirer != nil) {
        edenSetPendingFor(presenter, reacquirer);
        Block_release(reacquirer);
    }
}

static void edenSaveChanges(id<NSFilePresenter> presenter) {
    if (![presenter respondsToSelector:@selector(savePresentedItemChangesWithCompletionHandler:)]) return;
    __block BOOL done = NO;
    NSCondition *condition = [[NSCondition alloc] init];
    edenRunOnPresenterQueue(presenter, ^{
        [presenter savePresentedItemChangesWithCompletionHandler:^(NSError *error) {
            [condition lock];
            done = YES;
            [condition signal];
            [condition unlock];
        }];
        [condition lock];
        done = YES;
        [condition signal];
        [condition unlock];
    });
    [condition lock];
    if (!done) [condition waitUntilDate:[NSDate dateWithTimeIntervalSinceNow:30]];
    [condition unlock];
    [condition release];
}

static void edenAccommodateDeletion(id<NSFilePresenter> presenter) {
    if (![presenter respondsToSelector:@selector(accommodatePresentedItemDeletionWithCompletionHandler:)]) return;
    __block BOOL done = NO;
    NSCondition *condition = [[NSCondition alloc] init];
    edenRunOnPresenterQueue(presenter, ^{
        [presenter accommodatePresentedItemDeletionWithCompletionHandler:^(NSError *error) {
            [condition lock];
            done = YES;
            [condition signal];
            [condition unlock];
        }];
        [condition lock];
        done = YES;
        [condition signal];
        [condition unlock];
    });
    [condition lock];
    if (!done) [condition waitUntilDate:[NSDate dateWithTimeIntervalSinceNow:30]];
    [condition unlock];
    [condition release];
}

@interface NSFileAccessIntent (EdenPrivate)
- (BOOL)_edenIsReading;
- (NSFileCoordinatorWritingOptions)_edenWritingOptions;
@end

@interface NSFileCoordinator (EdenPrivate)
- (NSArray *)_edenPresentersForPath:(NSString *)path excludingSelf:(BOOL)exclude;
- (void)_edenClaimURLs:(NSArray *)urls writer:(NSArray *)writers delete:(BOOL)isDelete withoutChanges:(BOOL)withoutChanges;
- (void)_edenFinishClaimURLs:(NSArray *)urls writer:(NSArray *)writers delete:(BOOL)isDelete;
@end

@implementation NSFileAccessIntent
+ (instancetype)readingIntentWithURL:(NSURL *)url options:(NSFileCoordinatorReadingOptions)options {
    NSFileAccessIntent *intent = [[[self alloc] init] autorelease];
    intent->_URL = [url copy];
    intent->_readingOptions = options;
    intent->_isReading = YES;
    return intent;
}
+ (instancetype)writingIntentWithURL:(NSURL *)url options:(NSFileCoordinatorWritingOptions)options {
    NSFileAccessIntent *intent = [[[self alloc] init] autorelease];
    intent->_URL = [url copy];
    intent->_writingOptions = options;
    intent->_isReading = NO;
    return intent;
}
- (void)dealloc { [_URL release]; [super dealloc]; }
- (NSURL *)URL { return _URL; }
- (BOOL)_edenIsReading { return _isReading; }
- (NSFileCoordinatorWritingOptions)_edenWritingOptions { return _writingOptions; }
@end

@implementation NSFileCoordinator

+ (void)initialize {
    if (self == [NSFileCoordinator class]) edenCoordinatorInit();
}

+ (void)addFilePresenter:(id<NSFilePresenter>)filePresenter {
    if (filePresenter == nil) return;
    edenCoordinatorInit();
    [gPresenterLock lock];
    if (edenPresenterIndex(filePresenter) == NSNotFound) {
        [gPresenters addObject:filePresenter];
        [gPendingReacquirers addObject:[NSNull null]];
    }
    [gPresenterLock unlock];
}

+ (void)removeFilePresenter:(id<NSFilePresenter>)filePresenter {
    if (filePresenter == nil) return;
    edenCoordinatorInit();
    [gPresenterLock lock];
    NSUInteger index = edenPresenterIndex(filePresenter);
    if (index != NSNotFound) {
        [gPresenters removeObjectAtIndex:index];
        [gPendingReacquirers removeObjectAtIndex:index];
    }
    [gPresenterLock unlock];
}

+ (NSArray *)filePresenters {
    edenCoordinatorInit();
    [gPresenterLock lock];
    NSArray *result = [NSArray arrayWithArray:gPresenters];
    [gPresenterLock unlock];
    return result;
}

- (instancetype)initWithFilePresenter:(id<NSFilePresenter>)filePresenterOrNil {
    self = [super init];
    if (self != nil) {
        edenCoordinatorInit();
        _filePresenter = filePresenterOrNil;
        _accessClaims = [[NSMutableDictionary alloc] init];
        _purposeIdentifier = [[NSString alloc] initWithFormat:@"NSFileCoordinator-%d-%lu", getpid(), gPurposeCounter++];
    }
    return self;
}

- (instancetype)init {
    return [self initWithFilePresenter:nil];
}

- (void)dealloc {
    [_purposeIdentifier release];
    [_accessClaims release];
    [super dealloc];
}

- (NSString *)purposeIdentifier { return _purposeIdentifier; }

- (void)setPurposeIdentifier:(NSString *)identifier {
    if (_purposeWasSet)
        [NSException raise:NSGenericException format:@"purposeIdentifier already set"];
    _purposeWasSet = YES;
    NSString *old = _purposeIdentifier;
    _purposeIdentifier = [identifier copy];
    [old release];
}

- (NSArray *)_edenPresentersForPath:(NSString *)path excludingSelf:(BOOL)exclude {
    NSMutableArray *result = [NSMutableArray array];
    [gPresenterLock lock];
    NSUInteger i, count = [gPresenters count];
    for (i = 0; i < count; i++) {
        id<NSFilePresenter> presenter = [gPresenters objectAtIndex:i];
        if (exclude && presenter == _filePresenter) continue;
        if (edenPathMatches([[presenter presentedItemURL] path], path))
            [result addObject:presenter];
    }
    [gPresenterLock unlock];
    return result;
}

- (void)_edenClaimURLs:(NSArray *)urls writer:(NSArray *)writers delete:(BOOL)isDelete withoutChanges:(BOOL)withoutChanges {
    NSUInteger i;
    for (i = 0; i < [urls count]; i++) {
        NSString *path = [[urls objectAtIndex:i] path];
        BOOL writing = (i < [writers count]) ? [[writers objectAtIndex:i] boolValue] : NO;
        NSArray *presenters = [self _edenPresentersForPath:path excludingSelf:YES];
        NSUInteger j;
        for (j = 0; j < [presenters count]; j++) {
            id<NSFilePresenter> presenter = [presenters objectAtIndex:j];
            edenFlushPending(presenter);
            edenRelinquish(presenter, writing);
            if (!writing && !withoutChanges) edenSaveChanges(presenter);
        }
    }
}

- (void)_edenFinishClaimURLs:(NSArray *)urls writer:(NSArray *)writers delete:(BOOL)isDelete {
    if (!isDelete) return;
    NSUInteger i;
    for (i = 0; i < [urls count]; i++) {
        NSArray *presenters = [self _edenPresentersForPath:[[urls objectAtIndex:i] path] excludingSelf:YES];
        NSUInteger j;
        for (j = 0; j < [presenters count]; j++)
            edenAccommodateDeletion([presenters objectAtIndex:j]);
    }
}

- (BOOL)_edenAcquireAccessLock:(NSError **)outError {
    pthread_t selfThread = pthread_self();
    pthread_mutex_lock(&gAccessMutex);
    while (gAccessDepth > 0 && !pthread_equal(gAccessOwner, selfThread)) {
        if (__atomic_load_n(&_isCancelled, __ATOMIC_ACQUIRE)) {
            pthread_mutex_unlock(&gAccessMutex);
            if (outError) *outError = edenCancelledError();
            return NO;
        }
        pthread_cond_wait(&gAccessCond, &gAccessMutex);
    }
    if (__atomic_load_n(&_isCancelled, __ATOMIC_ACQUIRE)) {
        pthread_mutex_unlock(&gAccessMutex);
        if (outError) *outError = edenCancelledError();
        return NO;
    }
    gAccessOwner = selfThread;
    gAccessDepth++;
    pthread_mutex_unlock(&gAccessMutex);
    return YES;
}

- (void)_edenRunReadingURL:(NSURL *)url options:(NSFileCoordinatorReadingOptions)options error:(NSError **)outError accessor:(void (^)(NSURL *))reader {
    if (![self _edenAcquireAccessLock:outError]) return;
    if (url == nil) {
        @try { reader(nil); }
        @finally { edenAccessUnlock(); }
        return;
    }
    NSURL *resolved = url;
    if ((options & NSFileCoordinatorReadingResolvesSymbolicLink) && [url isFileURL])
        resolved = [url URLByResolvingSymlinksInPath];
    [self _edenClaimURLs:[NSArray arrayWithObject:resolved] writer:[NSArray arrayWithObject:[NSNumber numberWithBool:NO]] delete:NO withoutChanges:(options & NSFileCoordinatorReadingWithoutChanges) ? YES : NO];
    @try { reader(resolved); }
    @finally { edenAccessUnlock(); }
}

- (void)coordinateReadingItemAtURL:(NSURL *)url options:(NSFileCoordinatorReadingOptions)options error:(NSError **)outError byAccessor:(void (^)(NSURL *))reader {
    if (outError) *outError = nil;
    [self _edenRunReadingURL:url options:options error:outError accessor:reader];
}

- (void)coordinateWritingItemAtURL:(NSURL *)url options:(NSFileCoordinatorWritingOptions)options error:(NSError **)outError byAccessor:(void (^)(NSURL *))writer {
    if (outError) *outError = nil;
    if (![self _edenAcquireAccessLock:outError]) return;
    if (url == nil) { edenAccessUnlock(); return; }
    [self _edenClaimURLs:[NSArray arrayWithObject:url] writer:[NSArray arrayWithObject:[NSNumber numberWithBool:YES]] delete:(options & NSFileCoordinatorWritingForDeleting) ? YES : NO withoutChanges:YES];
    @try { writer(url); }
    @finally {
        [self _edenFinishClaimURLs:[NSArray arrayWithObject:url] writer:[NSArray arrayWithObject:[NSNumber numberWithBool:YES]] delete:(options & NSFileCoordinatorWritingForDeleting) ? YES : NO];
        edenAccessUnlock();
    }
}

- (void)coordinateReadingItemAtURL:(NSURL *)readingURL options:(NSFileCoordinatorReadingOptions)readingOptions writingItemAtURL:(NSURL *)writingURL options:(NSFileCoordinatorWritingOptions)writingOptions error:(NSError **)outError byAccessor:(void (^)(NSURL *, NSURL *))readerWriter {
    if (outError) *outError = nil;
    if (![self _edenAcquireAccessLock:outError]) return;
    if (readingURL == nil || writingURL == nil) { edenAccessUnlock(); return; }
    NSURL *resolved = readingURL;
    if ((readingOptions & NSFileCoordinatorReadingResolvesSymbolicLink) && [readingURL isFileURL])
        resolved = [readingURL URLByResolvingSymlinksInPath];
    [self _edenClaimURLs:[NSArray arrayWithObjects:resolved, writingURL, nil]
                  writer:[NSArray arrayWithObjects:[NSNumber numberWithBool:NO], [NSNumber numberWithBool:YES], nil]
                  delete:NO
          withoutChanges:(readingOptions & NSFileCoordinatorReadingWithoutChanges) ? YES : NO];
    @try { readerWriter(resolved, writingURL); }
    @finally { edenAccessUnlock(); }
}

- (void)coordinateWritingItemAtURL:(NSURL *)url1 options:(NSFileCoordinatorWritingOptions)options1 writingItemAtURL:(NSURL *)url2 options:(NSFileCoordinatorWritingOptions)options2 error:(NSError **)outError byAccessor:(void (^)(NSURL *, NSURL *))writer {
    if (outError) *outError = nil;
    if (![self _edenAcquireAccessLock:outError]) return;
    if (url1 == nil || url2 == nil) { edenAccessUnlock(); return; }
    [self _edenClaimURLs:[NSArray arrayWithObjects:url1, url2, nil]
                  writer:[NSArray arrayWithObjects:[NSNumber numberWithBool:YES], [NSNumber numberWithBool:YES], nil]
                  delete:NO
          withoutChanges:YES];
    @try { writer(url1, url2); }
    @finally { edenAccessUnlock(); }
}

- (void)coordinateAccessWithIntents:(NSArray *)intents queue:(NSOperationQueue *)queue byAccessor:(void (^)(NSError *))accessor {
    NSMutableArray *urls = [NSMutableArray array];
    NSMutableArray *writers = [NSMutableArray array];
    BOOL anyDelete = NO;
    NSUInteger index;
    for (index = 0; index < [intents count]; index++) {
        NSFileAccessIntent *intent = [intents objectAtIndex:index];
        if ([intent URL] == nil) continue;
        [urls addObject:[intent URL]];
        BOOL writing = ![intent _edenIsReading];
        [writers addObject:[NSNumber numberWithBool:writing]];
        if (writing && ([intent _edenWritingOptions] & NSFileCoordinatorWritingForDeleting)) anyDelete = YES;
    }
    void (^run)(void) = ^{
        NSError *cancelErr = nil;
        if (![self _edenAcquireAccessLock:&cancelErr]) {
            accessor(cancelErr);
            return;
        }
        [self _edenClaimURLs:urls writer:writers delete:anyDelete withoutChanges:NO];
        @try { accessor(nil); }
        @finally {
            [self _edenFinishClaimURLs:urls writer:writers delete:anyDelete];
            edenAccessUnlock();
        }
    };
    if (queue != nil)
        [queue addOperation:[NSBlockOperation blockOperationWithBlock:run]];
    else
        run();
}

- (void)prepareForReadingItemsAtURLs:(NSArray *)readingURLs options:(NSFileCoordinatorReadingOptions)readingOptions writingItemsAtURLs:(NSArray *)writingURLs options:(NSFileCoordinatorWritingOptions)writingOptions error:(NSError **)outError byAccessor:(void (^)(void (^)(void)))batchAccessor {
    if (outError) *outError = nil;
    if (![self _edenAcquireAccessLock:outError]) return;
    NSMutableArray *urls = [NSMutableArray array];
    NSMutableArray *writers = [NSMutableArray array];
    for (NSURL *url in readingURLs) { [urls addObject:url]; [writers addObject:[NSNumber numberWithBool:NO]]; }
    for (NSURL *url in writingURLs) { [urls addObject:url]; [writers addObject:[NSNumber numberWithBool:YES]]; }
    [self _edenClaimURLs:urls writer:writers delete:(writingOptions & NSFileCoordinatorWritingForDeleting) ? YES : NO withoutChanges:(readingOptions & NSFileCoordinatorReadingWithoutChanges) ? YES : NO];
    __block BOOL finished = NO;
    batchAccessor(^{
        if (finished) return;
        finished = YES;
        [self _edenFinishClaimURLs:urls writer:writers delete:(writingOptions & NSFileCoordinatorWritingForDeleting) ? YES : NO];
        edenAccessUnlock();
    });
    if (!finished) {
        finished = YES;
        edenAccessUnlock();
    }
}

- (void)itemAtURL:(NSURL *)oldURL willMoveToURL:(NSURL *)newURL {
    if (oldURL == nil || newURL == nil) return;
    NSArray *presenters = [self _edenPresentersForPath:[oldURL path] excludingSelf:YES];
    for (id<NSFilePresenter> presenter in presenters) {
        edenFlushPending(presenter);
        NSString *presented = [[presenter presentedItemURL] path];
        BOOL isSubitem = ![[oldURL path] isEqualToString:presented];
        if (isSubitem) {
            if ([presenter respondsToSelector:@selector(presentedSubitemAtURL:didMoveToURL:)])
                edenRunOnPresenterQueue(presenter, ^{ [presenter presentedSubitemAtURL:oldURL didMoveToURL:newURL]; });
        } else {
            if ([presenter respondsToSelector:@selector(presentedItemDidMoveToURL:)])
                edenRunOnPresenterQueue(presenter, ^{ [presenter presentedItemDidMoveToURL:newURL]; });
        }
    }
}

- (void)itemAtURL:(NSURL *)oldURL didMoveToURL:(NSURL *)newURL {
}

- (void)itemAtURL:(NSURL *)url didChangeUbiquityAttributes:(NSSet *)attributes {
    if (url == nil) return;
    NSArray *presenters = [self _edenPresentersForPath:[url path] excludingSelf:YES];
    for (id<NSFilePresenter> presenter in presenters)
        if ([presenter respondsToSelector:@selector(presentedItemDidChangeUbiquityAttributes:)])
            edenRunOnPresenterQueue(presenter, ^{ [presenter presentedItemDidChangeUbiquityAttributes:attributes]; });
}

- (void)cancel {
    pthread_mutex_lock(&gAccessMutex);
    __atomic_store_n(&_isCancelled, YES, __ATOMIC_RELEASE);
    pthread_cond_broadcast(&gAccessCond);
    pthread_mutex_unlock(&gAccessMutex);
}

@end
