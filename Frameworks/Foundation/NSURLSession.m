// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 ravynOS contributors
//
// NSURLSession on top of the existing NSURLConnection/NSURLProtocol stack.
// Each task owns one NSURLConnection driven by a per-session worker thread
// with its own run loop; delegate messages and completion handlers are
// forwarded to the session's delegate queue. Stream/WebSocket tasks and
// metrics are not implemented (see Docs/compat/F47.md).

#import <Foundation/NSURLSession.h>
#import <Foundation/NSURLConnection.h>
#import <Foundation/NSURLRequest.h>
#import <Foundation/NSMutableURLRequest.h>
#import <Foundation/NSHTTPURLResponse.h>
#import <Foundation/NSURLResponse.h>
#import <Foundation/NSURLError.h>
#import <Foundation/NSOperationQueue.h>
#import <Foundation/NSOperation.h>
#import <Foundation/NSProgress.h>
#import <Foundation/NSThread.h>
#import <Foundation/NSRunLoop.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSData.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSFileManager.h>
#import <Foundation/NSError.h>
#import <Foundation/NSLock.h>
#import <Foundation/NSString.h>
#import <Foundation/NSValue.h>
#import <Foundation/NSProcessInfo.h>
#import <Foundation/NSPathUtilities.h>
#include <Block.h>
#include <stdio.h>
#include <stdlib.h>

const int64_t NSURLSessionTransferSizeUnknown = -1;
const float NSURLSessionTaskPriorityDefault = 0.5f;
const float NSURLSessionTaskPriorityLow = 0.25f;
const float NSURLSessionTaskPriorityHigh = 0.75f;

enum { F47TaskKindData = 0, F47TaskKindUpload = 1, F47TaskKindDownload = 2 };

@interface NSURLSession (F47Private)
- (void)_performOnWorker:(SEL)selector object:(id)object;
- (void)_taskDidFinish:(NSURLSessionTask *)task;
- (void)_taskCreated:(NSURLSessionTask *)task;
- (void)_invalidateIfNeeded;
- (NSRunLoop *)_workerRunLoop;
@end

@interface NSURLSessionTask (F47Private)
- (id)_initWithSession:(NSURLSession *)session request:(NSURLRequest *)request kind:(NSInteger)kind;
- (void)_setCompletionHandler:(id)handler;
- (void)_setTaskIdentifier:(NSUInteger)identifier;
- (void)_beginOnWorker;
- (void)_cancelOnWorker;
- (void)_finishWithError:(NSError *)error;
- (void)_deliverFinish;
- (void)_onDelegateQueue:(void (^)(void))block;
@end

@implementation NSURLSessionConfiguration

static NSURLSessionConfiguration *F47NewConfiguration(void)
{
    return [[[NSURLSessionConfiguration alloc] init] autorelease];
}

+ (NSURLSessionConfiguration *)defaultSessionConfiguration
{
    NSURLSessionConfiguration *c = F47NewConfiguration();
    c->_requestCachePolicy = NSURLRequestUseProtocolCachePolicy;
    c->_timeoutIntervalForRequest = 60.0;
    c->_timeoutIntervalForResource = 604800.0;
    c->_networkServiceType = NSURLNetworkServiceTypeDefault;
    c->_allowsCellularAccess = YES;
    c->_allowsExpensiveNetworkAccess = YES;
    c->_allowsConstrainedNetworkAccess = YES;
    c->_waitsForConnectivity = NO;
    c->_discretionary = NO;
    c->_sessionSendsLaunchEvents = NO;
    c->_HTTPShouldUsePipelining = NO;
    c->_HTTPShouldSetCookies = YES;
    c->_HTTPCookieAcceptPolicy = NSHTTPCookieAcceptPolicyOnlyFromMainDocumentDomain;
    c->_HTTPMaximumConnectionsPerHost = 6;
    c->_HTTPCookieStorage = nil;
    c->_URLCredentialStorage = nil;
    c->_URLCache = [[NSURLCache sharedURLCache] retain];
    return c;
}

+ (NSURLSessionConfiguration *)ephemeralSessionConfiguration
{
    NSURLSessionConfiguration *c = [self defaultSessionConfiguration];
    [c->_URLCredentialStorage release];
    c->_URLCredentialStorage = nil;
    return c;
}

+ (NSURLSessionConfiguration *)backgroundSessionConfigurationWithIdentifier:(NSString *)identifier
{
    NSURLSessionConfiguration *c = [self defaultSessionConfiguration];
    c->_identifier = [identifier copy];
    c->_discretionary = YES;
    c->_sessionSendsLaunchEvents = YES;
    return c;
}

- (void)dealloc
{
    [_identifier release];
    [_sharedContainerIdentifier release];
    [_connectionProxyDictionary release];
    [_HTTPAdditionalHeaders release];
    [_HTTPCookieStorage release];
    [_URLCredentialStorage release];
    [_URLCache release];
    [_protocolClasses release];
    [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone
{
    NSURLSessionConfiguration *c = [[NSURLSessionConfiguration alloc] init];
    c->_identifier = [_identifier copy];
    c->_requestCachePolicy = _requestCachePolicy;
    c->_timeoutIntervalForRequest = _timeoutIntervalForRequest;
    c->_timeoutIntervalForResource = _timeoutIntervalForResource;
    c->_networkServiceType = _networkServiceType;
    c->_allowsCellularAccess = _allowsCellularAccess;
    c->_allowsExpensiveNetworkAccess = _allowsExpensiveNetworkAccess;
    c->_allowsConstrainedNetworkAccess = _allowsConstrainedNetworkAccess;
    c->_waitsForConnectivity = _waitsForConnectivity;
    c->_discretionary = _discretionary;
    c->_sharedContainerIdentifier = [_sharedContainerIdentifier copy];
    c->_sessionSendsLaunchEvents = _sessionSendsLaunchEvents;
    c->_connectionProxyDictionary = [_connectionProxyDictionary copy];
    c->_HTTPShouldUsePipelining = _HTTPShouldUsePipelining;
    c->_HTTPShouldSetCookies = _HTTPShouldSetCookies;
    c->_HTTPCookieAcceptPolicy = _HTTPCookieAcceptPolicy;
    c->_HTTPAdditionalHeaders = [_HTTPAdditionalHeaders copy];
    c->_HTTPMaximumConnectionsPerHost = _HTTPMaximumConnectionsPerHost;
    c->_HTTPCookieStorage = [_HTTPCookieStorage retain];
    c->_URLCredentialStorage = [_URLCredentialStorage retain];
    c->_URLCache = [_URLCache retain];
    c->_protocolClasses = [_protocolClasses copy];
    return c;
}

- (NSString *)identifier { return _identifier; }
- (NSURLRequestCachePolicy)requestCachePolicy { return _requestCachePolicy; }
- (void)setRequestCachePolicy:(NSURLRequestCachePolicy)v { _requestCachePolicy = v; }
- (NSTimeInterval)timeoutIntervalForRequest { return _timeoutIntervalForRequest; }
- (void)setTimeoutIntervalForRequest:(NSTimeInterval)v { _timeoutIntervalForRequest = v; }
- (NSTimeInterval)timeoutIntervalForResource { return _timeoutIntervalForResource; }
- (void)setTimeoutIntervalForResource:(NSTimeInterval)v { _timeoutIntervalForResource = v; }
- (NSURLRequestNetworkServiceType)networkServiceType { return _networkServiceType; }
- (void)setNetworkServiceType:(NSURLRequestNetworkServiceType)v { _networkServiceType = v; }
- (BOOL)allowsCellularAccess { return _allowsCellularAccess; }
- (void)setAllowsCellularAccess:(BOOL)v { _allowsCellularAccess = v; }
- (BOOL)allowsExpensiveNetworkAccess { return _allowsExpensiveNetworkAccess; }
- (void)setAllowsExpensiveNetworkAccess:(BOOL)v { _allowsExpensiveNetworkAccess = v; }
- (BOOL)allowsConstrainedNetworkAccess { return _allowsConstrainedNetworkAccess; }
- (void)setAllowsConstrainedNetworkAccess:(BOOL)v { _allowsConstrainedNetworkAccess = v; }
- (BOOL)waitsForConnectivity { return _waitsForConnectivity; }
- (void)setWaitsForConnectivity:(BOOL)v { _waitsForConnectivity = v; }
- (BOOL)isDiscretionary { return _discretionary; }
- (void)setDiscretionary:(BOOL)v { _discretionary = v; }
- (NSString *)sharedContainerIdentifier { return _sharedContainerIdentifier; }
- (void)setSharedContainerIdentifier:(NSString *)v { [_sharedContainerIdentifier release]; _sharedContainerIdentifier = [v copy]; }
- (BOOL)sessionSendsLaunchEvents { return _sessionSendsLaunchEvents; }
- (void)setSessionSendsLaunchEvents:(BOOL)v { _sessionSendsLaunchEvents = v; }
- (NSDictionary *)connectionProxyDictionary { return _connectionProxyDictionary; }
- (void)setConnectionProxyDictionary:(NSDictionary *)v { [_connectionProxyDictionary release]; _connectionProxyDictionary = [v copy]; }
- (BOOL)HTTPShouldUsePipelining { return _HTTPShouldUsePipelining; }
- (void)setHTTPShouldUsePipelining:(BOOL)v { _HTTPShouldUsePipelining = v; }
- (BOOL)HTTPShouldSetCookies { return _HTTPShouldSetCookies; }
- (void)setHTTPShouldSetCookies:(BOOL)v { _HTTPShouldSetCookies = v; }
- (NSHTTPCookieAcceptPolicy)HTTPCookieAcceptPolicy { return _HTTPCookieAcceptPolicy; }
- (void)setHTTPCookieAcceptPolicy:(NSHTTPCookieAcceptPolicy)v { _HTTPCookieAcceptPolicy = v; }
- (NSDictionary *)HTTPAdditionalHeaders { return _HTTPAdditionalHeaders; }
- (void)setHTTPAdditionalHeaders:(NSDictionary *)v { [_HTTPAdditionalHeaders release]; _HTTPAdditionalHeaders = [v copy]; }
- (NSInteger)HTTPMaximumConnectionsPerHost { return _HTTPMaximumConnectionsPerHost; }
- (void)setHTTPMaximumConnectionsPerHost:(NSInteger)v { _HTTPMaximumConnectionsPerHost = v; }
- (NSHTTPCookieStorage *)HTTPCookieStorage { return _HTTPCookieStorage; }
- (void)setHTTPCookieStorage:(NSHTTPCookieStorage *)v { [v retain]; [_HTTPCookieStorage release]; _HTTPCookieStorage = v; }
- (NSURLCredentialStorage *)URLCredentialStorage { return _URLCredentialStorage; }
- (void)setURLCredentialStorage:(NSURLCredentialStorage *)v { [v retain]; [_URLCredentialStorage release]; _URLCredentialStorage = v; }
- (NSURLCache *)URLCache { return _URLCache; }
- (void)setURLCache:(NSURLCache *)v { [v retain]; [_URLCache release]; _URLCache = v; }
- (NSArray *)protocolClasses { return _protocolClasses; }
- (void)setProtocolClasses:(NSArray *)v { [_protocolClasses release]; _protocolClasses = [v copy]; }

@end

@implementation NSURLSession

static NSURLSession *F47SharedSession = nil;

+ (NSURLSession *)sharedSession
{
    @synchronized(self) {
        if (F47SharedSession == nil) {
            F47SharedSession = [[NSURLSession alloc] _initWithConfiguration:[NSURLSessionConfiguration defaultSessionConfiguration]
                                                                  delegate:nil queue:nil shared:YES];
        }
    }
    return F47SharedSession;
}

+ (NSURLSession *)sessionWithConfiguration:(NSURLSessionConfiguration *)configuration
{
    return [self sessionWithConfiguration:configuration delegate:nil delegateQueue:nil];
}

+ (NSURLSession *)sessionWithConfiguration:(NSURLSessionConfiguration *)configuration delegate:(id <NSURLSessionDelegate>)delegate delegateQueue:(NSOperationQueue *)queue
{
    return [[[NSURLSession alloc] _initWithConfiguration:configuration delegate:delegate queue:queue shared:NO] autorelease];
}

- (id)_initWithConfiguration:(NSURLSessionConfiguration *)configuration delegate:(id <NSURLSessionDelegate>)delegate queue:(NSOperationQueue *)queue shared:(BOOL)shared
{
    self = [super init];
    if (self == nil)
        return nil;
    _configuration = [configuration copy];
    _delegate = [delegate retain];
    if (queue == nil) {
        queue = [[[NSOperationQueue alloc] init] autorelease];
        [queue setMaxConcurrentOperationCount:1];
    }
    _delegateQueue = [queue retain];
    _tasks = [[NSMutableArray alloc] init];
    _nextTaskIdentifier = 0;
    _acceptingTasks = YES;
    _shared = shared;
    _workerCondition = [[NSCondition alloc] init];
    [self retain];
    [NSThread detachNewThreadSelector:@selector(_workerMain) toTarget:self withObject:nil];
    [_workerCondition lock];
    while (!_workerReady)
        [_workerCondition wait];
    [_workerCondition unlock];
    return self;
}

- (void)dealloc
{
    [_configuration release];
    [_delegate release];
    [_delegateQueue release];
    [_tasks release];
    [_sessionDescription release];
    [_workerCondition release];
    [_workerThread release];
    [_workerRunLoop release];
    [super dealloc];
}

- (void)_workerMain
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [_workerCondition lock];
    _workerThread = [[NSThread currentThread] retain];
    _workerRunLoop = [[NSRunLoop currentRunLoop] retain];
    _workerReady = YES;
    [_workerCondition broadcast];
    [_workerCondition unlock];
    while (!_workerStop) {
        [pool release];
        pool = [[NSAutoreleasePool alloc] init];
        [_workerRunLoop runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.5]];
    }
    [pool release];
    [self release];
}

- (NSRunLoop *)_workerRunLoop { return _workerRunLoop; }

- (void)_performOnWorker:(SEL)selector object:(id)object
{
    [self performSelector:selector onThread:_workerThread withObject:object waitUntilDone:NO modes:[NSArray arrayWithObject:NSDefaultRunLoopMode]];
}

- (void)_beginTask:(NSURLSessionTask *)task { [task _beginOnWorker]; }
- (void)_rescheduleTask:(NSURLSessionTask *)task { [task _rescheduleOnWorker]; }
- (void)_unscheduleTask:(NSURLSessionTask *)task { [task _unscheduleOnWorker]; }
- (void)_cancelTask:(NSURLSessionTask *)task { [task _cancelOnWorker]; }

- (void)_stopWorker
{
    _workerStop = YES;
}

- (void)_taskCreated:(NSURLSessionTask *)task
{
    if ([_delegate respondsToSelector:@selector(URLSession:didCreateTask:)])
        [_delegateQueue addOperation:[NSBlockOperation blockOperationWithBlock:^{
            [_delegate URLSession:self didCreateTask:task];
        }]];
}

- (void)_taskDidFinish:(NSURLSessionTask *)task
{
    BOOL deliver = NO;
    @synchronized(_tasks) {
        if ([_tasks containsObject:task])
            [_tasks removeObject:task];
        deliver = ([_tasks count] == 0 && _invalidated);
    }
    if (deliver)
        [self _invalidateIfNeeded];
}

- (void)_invalidateIfNeeded
{
    @synchronized(self) {
        if (_shared || !_invalidated || _delegate == nil)
            return;
        id <NSURLSessionDelegate> delegate = _delegate;
        _delegate = nil;
        [_delegateQueue addOperation:[NSBlockOperation blockOperationWithBlock:^{
            if ([delegate respondsToSelector:@selector(URLSession:didBecomeInvalidWithError:)])
                [delegate URLSession:self didBecomeInvalidWithError:nil];
        }]];
    }
}

- (void)finishTasksAndInvalidate
{
    @synchronized(self) {
        _acceptingTasks = NO;
        _invalidated = YES;
    }
    [self _invalidateIfNeeded];
}

- (void)invalidateAndCancel
{
    NSArray *tasks;
    @synchronized(self) {
        _acceptingTasks = NO;
        _invalidated = YES;
        tasks = [[_tasks copy] autorelease];
    }
    [tasks makeObjectsPerformSelector:@selector(cancel)];
    [self _invalidateIfNeeded];
}

- (void)resetWithCompletionHandler:(void (^)(void))completionHandler
{
    [self flushWithCompletionHandler:completionHandler];
}

- (void)flushWithCompletionHandler:(void (^)(void))completionHandler
{
    [_delegateQueue addOperation:[NSBlockOperation blockOperationWithBlock:^{
        if (completionHandler)
            completionHandler();
    }]];
}

- (void)getTasksWithCompletionHandler:(void (^)(NSArray *dataTasks, NSArray *uploadTasks, NSArray *downloadTasks))completionHandler
{
    NSMutableArray *data = [NSMutableArray array], *upload = [NSMutableArray array], *download = [NSMutableArray array];
    @synchronized(_tasks) {
        for (NSURLSessionTask *t in _tasks) {
            if ([t state] == NSURLSessionTaskStateCompleted)
                continue;
            if ([t isKindOfClass:[NSURLSessionUploadTask class]]) [upload addObject:t];
            else if ([t isKindOfClass:[NSURLSessionDownloadTask class]]) [download addObject:t];
            else [data addObject:t];
        }
    }
    [_delegateQueue addOperation:[NSBlockOperation blockOperationWithBlock:^{
        completionHandler(data, upload, download);
    }]];
}

- (void)getAllTasksWithCompletionHandler:(void (^)(NSArray *tasks))completionHandler
{
    NSArray *all;
    @synchronized(_tasks) {
        all = [[_tasks copy] autorelease];
    }
    [_delegateQueue addOperation:[NSBlockOperation blockOperationWithBlock:^{
        completionHandler(all);
    }]];
}

- (NSOperationQueue *)delegateQueue { return _delegateQueue; }
- (id <NSURLSessionDelegate>)delegate { return _delegate; }
- (NSURLSessionConfiguration *)configuration { return _configuration; }
- (NSString *)sessionDescription { return _sessionDescription; }
- (void)setSessionDescription:(NSString *)v { [v retain]; [_sessionDescription release]; _sessionDescription = v; }

- (id)_newTaskWithRequest:(NSURLRequest *)request kind:(NSInteger)kind
{
    Class cls = NSURLSessionDataTask.class;
    if (kind == F47TaskKindUpload) cls = NSURLSessionUploadTask.class;
    else if (kind == F47TaskKindDownload) cls = NSURLSessionDownloadTask.class;
    if (request == nil)
        return nil;
    NSURLSessionTask *task = [[cls alloc] _initWithSession:self request:request kind:kind];
    if (task == nil)
        return nil;
    @synchronized(_tasks) {
        [task _setTaskIdentifier:++_nextTaskIdentifier];
        [_tasks addObject:task];
    }
    [self _taskCreated:task];
    [task release];
    return [[task retain] autorelease];
}

- (NSURLSessionDataTask *)dataTaskWithRequest:(NSURLRequest *)request
{
    return [self _newTaskWithRequest:request kind:F47TaskKindData];
}

- (NSURLSessionDataTask *)dataTaskWithURL:(NSURL *)url
{
    return [self dataTaskWithRequest:[NSURLRequest requestWithURL:url]];
}

- (NSURLSessionUploadTask *)uploadTaskWithRequest:(NSURLRequest *)request fromFile:(NSURL *)fileURL
{
    NSData *body = [NSData dataWithContentsOfURL:fileURL];
    return [self uploadTaskWithRequest:request fromData:body];
}

- (NSURLSessionUploadTask *)uploadTaskWithRequest:(NSURLRequest *)request fromData:(NSData *)bodyData
{
    NSMutableURLRequest *mutable = [[request mutableCopy] autorelease];
    if (bodyData != nil)
        [mutable setHTTPBody:bodyData];
    return [self _newTaskWithRequest:mutable kind:F47TaskKindUpload];
}

- (NSURLSessionUploadTask *)uploadTaskWithStreamedRequest:(NSURLRequest *)request
{
    return [self _newTaskWithRequest:request kind:F47TaskKindUpload];
}

- (NSURLSessionDownloadTask *)downloadTaskWithRequest:(NSURLRequest *)request
{
    return [self _newTaskWithRequest:request kind:F47TaskKindDownload];
}

- (NSURLSessionDownloadTask *)downloadTaskWithURL:(NSURL *)url
{
    return [self downloadTaskWithRequest:[NSURLRequest requestWithURL:url]];
}

- (NSURLSessionDownloadTask *)downloadTaskWithResumeData:(NSData *)resumeData
{
    return nil;
}

- (NSURLSessionDataTask *)dataTaskWithRequest:(NSURLRequest *)request completionHandler:(void (^)(NSData *data, NSURLResponse *response, NSError *error))completionHandler
{
    NSURLSessionDataTask *task = [self dataTaskWithRequest:request];
    [task _setCompletionHandler:completionHandler];
    return task;
}

- (NSURLSessionDataTask *)dataTaskWithURL:(NSURL *)url completionHandler:(void (^)(NSData *data, NSURLResponse *response, NSError *error))completionHandler
{
    return [self dataTaskWithRequest:[NSURLRequest requestWithURL:url] completionHandler:completionHandler];
}

- (NSURLSessionUploadTask *)uploadTaskWithRequest:(NSURLRequest *)request fromFile:(NSURL *)fileURL completionHandler:(void (^)(NSData *data, NSURLResponse *response, NSError *error))completionHandler
{
    NSURLSessionUploadTask *task = [self uploadTaskWithRequest:request fromFile:fileURL];
    [task _setCompletionHandler:completionHandler];
    return task;
}

- (NSURLSessionUploadTask *)uploadTaskWithRequest:(NSURLRequest *)request fromData:(NSData *)bodyData completionHandler:(void (^)(NSData *data, NSURLResponse *response, NSError *error))completionHandler
{
    NSURLSessionUploadTask *task = [self uploadTaskWithRequest:request fromData:bodyData];
    [task _setCompletionHandler:completionHandler];
    return task;
}

- (NSURLSessionDownloadTask *)downloadTaskWithRequest:(NSURLRequest *)request completionHandler:(void (^)(NSURL *location, NSURLResponse *response, NSError *error))completionHandler
{
    NSURLSessionDownloadTask *task = [self downloadTaskWithRequest:request];
    [task _setCompletionHandler:completionHandler];
    return task;
}

- (NSURLSessionDownloadTask *)downloadTaskWithURL:(NSURL *)url completionHandler:(void (^)(NSURL *location, NSURLResponse *response, NSError *error))completionHandler
{
    return [self downloadTaskWithRequest:[NSURLRequest requestWithURL:url] completionHandler:completionHandler];
}

@end

@implementation NSURLSessionTask

- (id)_initWithSession:(NSURLSession *)session request:(NSURLRequest *)request kind:(NSInteger)kind
{
    self = [super init];
    if (self == nil)
        return nil;
    _session = session;
    _originalRequest = [request copy];
    _currentRequest = [request copy];
    _kind = kind;
    _state = NSURLSessionTaskStateSuspended;
    _suspendCount = 0;
    _priority = NSURLSessionTaskPriorityDefault;
    _prefersIncrementalDelivery = YES;
    _countOfBytesClientExpectsToSend = NSURLSessionTransferSizeUnknown;
    _countOfBytesClientExpectsToReceive = NSURLSessionTransferSizeUnknown;
    _countOfBytesExpectedToSend = [[request HTTPBody] length];
    _countOfBytesExpectedToReceive = 0;
    _progress = [[NSProgress progressWithTotalUnitCount:0] retain];
    return self;
}

- (void)dealloc
{
    [_originalRequest release];
    [_currentRequest release];
    [_response release];
    [_error release];
    [_delegate release];
    [_progress release];
    [_earliestBeginDate release];
    [_taskDescription release];
    [_connection release];
    [_receivedData release];
    if (_completionHandler != nil)
        Block_release((void *)_completionHandler);
    if (_downloadLocation != nil)
        [[NSFileManager defaultManager] removeItemAtURL:_downloadLocation error:NULL];
    [_downloadLocation release];
    [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone
{
    return [self retain];
}

- (void)_setCompletionHandler:(id)handler
{
    if (_completionHandler != nil)
        Block_release((void *)_completionHandler);
    _completionHandler = handler != nil ? (id)Block_copy((void *)handler) : nil;
    _prefersIncrementalDelivery = NO;
}

- (void)_setTaskIdentifier:(NSUInteger)identifier
{
    _taskIdentifier = identifier;
}

- (NSUInteger)taskIdentifier { return _taskIdentifier; }
- (NSURLRequest *)originalRequest { return _originalRequest; }
- (NSURLRequest *)currentRequest { return _currentRequest; }
- (NSURLResponse *)response { return _response; }
- (id <NSURLSessionTaskDelegate>)delegate { return _delegate; }
- (void)setDelegate:(id <NSURLSessionTaskDelegate>)d { [d retain]; [_delegate release]; _delegate = d; }
- (NSProgress *)progress { return _progress; }
- (NSDate *)earliestBeginDate { return _earliestBeginDate; }
- (void)setEarliestBeginDate:(NSDate *)d { [_earliestBeginDate release]; _earliestBeginDate = [d copy]; }
- (int64_t)countOfBytesClientExpectsToSend { return _countOfBytesClientExpectsToSend; }
- (void)setCountOfBytesClientExpectsToSend:(int64_t)v { _countOfBytesClientExpectsToSend = v; }
- (int64_t)countOfBytesClientExpectsToReceive { return _countOfBytesClientExpectsToReceive; }
- (void)setCountOfBytesClientExpectsToReceive:(int64_t)v { _countOfBytesClientExpectsToReceive = v; }
- (int64_t)countOfBytesSent { return _countOfBytesSent; }
- (int64_t)countOfBytesReceived { return _countOfBytesReceived; }
- (int64_t)countOfBytesExpectedToSend { return _countOfBytesExpectedToSend; }
- (int64_t)countOfBytesExpectedToReceive { return _countOfBytesExpectedToReceive; }
- (NSString *)taskDescription { return _taskDescription; }
- (void)setTaskDescription:(NSString *)v { [_taskDescription release]; _taskDescription = [v copy]; }
- (NSURLSessionTaskState)state { return _state; }
- (NSError *)error { return _error; }
- (float)priority { return _priority; }
- (void)setPriority:(float)v { _priority = v; }
- (BOOL)prefersIncrementalDelivery { return _prefersIncrementalDelivery; }
- (void)setPrefersIncrementalDelivery:(BOOL)v { _prefersIncrementalDelivery = v; }

- (id)_effectiveDelegate
{
    return _delegate != nil ? (id)_delegate : (id)[_session delegate];
}

- (void)_onDelegateQueue:(void (^)(void))block
{
    // The wrapper runs asynchronously; keep the task (and its ivars the block
    // reads) alive even if the last external reference goes away first.
    // The caller's block is a stack block: copy it for the wrapper's lifetime
    // (MRR does not copy captured block variables the way ARC does).
    void (^copied)(void) = Block_copy(block);
    const char *debugPath = getenv("F47_BLOCKDEBUG");
    if (debugPath != NULL) {
        FILE *f = fopen(debugPath, "a");
        if (f != NULL) {
            fprintf(f, "QUEUE self=%p block=%p copied=%p\n", (void *)self, (void *)block, (void *)copied);
            fclose(f);
        }
    }
    [self retain];
    [[_session delegateQueue] addOperation:[NSBlockOperation blockOperationWithBlock:^{
        copied();
        Block_release(copied);
        [self release];
    }]];
}

- (void)resume
{
    BOOL start = NO, reschedule = NO;
    @synchronized(self) {
        if (_finished)
            return;
        if (_suspendCount > 0)
            _suspendCount--;
        if (_suspendCount == 0 && _state == NSURLSessionTaskStateSuspended) {
            _state = NSURLSessionTaskStateRunning;
            if (_connection != nil)
                reschedule = YES;
            else
                start = YES;
        }
    }
    if (start)
        [_session _performOnWorker:@selector(_beginTask:) object:self];
    else if (reschedule)
        [_session _performOnWorker:@selector(_rescheduleTask:) object:self];
}

- (void)suspend
{
    BOOL unschedule = NO;
    @synchronized(self) {
        if (_finished)
            return;
        _suspendCount++;
        if (_state == NSURLSessionTaskStateRunning) {
            _state = NSURLSessionTaskStateSuspended;
            unschedule = (_connection != nil);
        }
    }
    if (unschedule)
        [_session _performOnWorker:@selector(_unscheduleTask:) object:self];
}

- (void)cancel
{
    @synchronized(self) {
        if (_finished || _state == NSURLSessionTaskStateCanceling)
            return;
        _state = NSURLSessionTaskStateCanceling;
    }
    [_session _performOnWorker:@selector(_cancelTask:) object:self];
}

- (void)_beginOnWorker
{
    if (_state != NSURLSessionTaskStateRunning || _connection != nil)
        return;
    NSURLConnection *connection = [[NSURLConnection alloc] initWithRequest:_currentRequest delegate:self startImmediately:NO];
    if (connection == nil) {
        [self _finishWithError:[NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorCannotConnectToHost userInfo:nil]];
        return;
    }
    _connection = connection;
    [connection scheduleInRunLoop:[_session _workerRunLoop] forMode:NSDefaultRunLoopMode];
    [connection start];
    if (_countOfBytesExpectedToSend > 0) {
        _countOfBytesSent = _countOfBytesExpectedToSend;
        if ([[self _effectiveDelegate] respondsToSelector:@selector(URLSession:task:didSendBodyData:totalBytesSent:totalBytesExpectedToSend:)])
            [self _onDelegateQueue:^{
                [[self _effectiveDelegate] URLSession:_session task:self didSendBodyData:_countOfBytesExpectedToSend totalBytesSent:_countOfBytesExpectedToSend totalBytesExpectedToSend:_countOfBytesExpectedToSend];
            }];
    }
}

- (void)_rescheduleOnWorker
{
    [_connection scheduleInRunLoop:[_session _workerRunLoop] forMode:NSDefaultRunLoopMode];
}

- (void)_unscheduleOnWorker
{
    [_connection unscheduleFromRunLoop:[_session _workerRunLoop] forMode:NSDefaultRunLoopMode];
}

- (void)_cancelOnWorker
{
    [_connection cancel];
    [self _finishWithError:[NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorCancelled userInfo:nil]];
}

- (void)_finishWithError:(NSError *)error
{
    @synchronized(self) {
        if (_finished)
            return;
        _finished = YES;
        _state = NSURLSessionTaskStateCompleted;
        if (error != nil)
            _error = [error retain];
    }
    if (_connection != nil && error == nil) {
        // connection finished on its own
    }
    [self _deliverFinish];
    [_session _taskDidFinish:self];
}

- (void)_deliverFinish
{
    NSData *data = _receivedData;
    NSURLResponse *response = _response;
    NSError *error = _error;
    NSProgress *progress = _progress;
    int64_t received = _countOfBytesReceived;

    if (_kind == F47TaskKindDownload) {
        NSURL *location = nil;
        if (error == nil && data != nil) {
            NSString *name = [[NSProcessInfo processInfo] globallyUniqueString];
            NSString *path = [NSTemporaryDirectory() stringByAppendingPathComponent:name];
            [data writeToFile:path atomically:YES];
            location = [NSURL fileURLWithPath:path];
            _downloadLocation = [location retain];
        }
        [self _onDelegateQueue:^{
            if (error == nil) {
                id <NSURLSessionDownloadDelegate> d = (id)[self _effectiveDelegate];
                if (_completionHandler == nil && [d respondsToSelector:@selector(URLSession:downloadTask:didFinishDownloadingToURL:)])
                    [d URLSession:_session downloadTask:(NSURLSessionDownloadTask *)self didFinishDownloadingToURL:location];
                if (_completionHandler != nil)
                    ((void (^)(NSURL *, NSURLResponse *, NSError *))_completionHandler)(location, response, nil);
            }
            if (_completionHandler != nil && error != nil)
                ((void (^)(NSURL *, NSURLResponse *, NSError *))_completionHandler)(nil, response, error);
            [progress setCompletedUnitCount:received];
            if (_completionHandler == nil && [[self _effectiveDelegate] respondsToSelector:@selector(URLSession:task:didCompleteWithError:)])
                [[self _effectiveDelegate] URLSession:_session task:self didCompleteWithError:error];
        }];
    } else {
        [self _onDelegateQueue:^{
            if (_completionHandler != nil)
                ((void (^)(NSData *, NSURLResponse *, NSError *))_completionHandler)(data, response, error);
            [progress setCompletedUnitCount:received];
            if (_completionHandler == nil && [[self _effectiveDelegate] respondsToSelector:@selector(URLSession:task:didCompleteWithError:)])
                [[self _effectiveDelegate] URLSession:_session task:self didCompleteWithError:error];
        }];
    }
}

/* ---- NSURLConnection delegate (worker thread) ---- */

- (void)connection:(NSURLConnection *)connection didReceiveResponse:(NSURLResponse *)response
{
    if (connection != _connection)
        return;
    if (_response != nil) {
        [_response release];
        _response = nil;
    }
    _response = [response retain];
    _countOfBytesExpectedToReceive = [response expectedContentLength];
    [_progress setTotalUnitCount:_countOfBytesExpectedToReceive > 0 ? _countOfBytesExpectedToReceive : 0];

    NSInteger status = 0;
    if ([response isKindOfClass:[NSHTTPURLResponse class]])
        status = [(NSHTTPURLResponse *)response statusCode];

    if (status >= 300 && status < 400 && [[(NSHTTPURLResponse *)response allHeaderFields] objectForKey:@"Location"] != nil) {
        NSURL *target = [NSURL URLWithString:[[(NSHTTPURLResponse *)response allHeaderFields] objectForKey:@"Location"] relativeToURL:[response URL]];
        NSMutableURLRequest *next = [[_currentRequest mutableCopy] autorelease];
        [next setURL:target];
        NSURLRequest *chosen = next;
        if ([[self _effectiveDelegate] respondsToSelector:@selector(URLSession:task:willPerformHTTPRedirection:newRequest:completionHandler:)]) {
            NSCondition *cond = [[NSCondition alloc] init];
            __block NSURLRequest *answer = nil;
            __block BOOL answered = NO;
            [self _onDelegateQueue:^{
                [[self _effectiveDelegate] URLSession:_session task:self willPerformHTTPRedirection:(NSHTTPURLResponse *)response newRequest:next completionHandler:^(NSURLRequest *request) {
                    [cond lock];
                    answer = [request retain];
                    answered = YES;
                    [cond signal];
                    [cond unlock];
                }];
            }];
            [cond lock];
            while (!answered)
                [cond wait];
            [cond unlock];
            [cond release];
            chosen = [answer autorelease];
        }
        if (chosen != nil) {
            NSURLConnection *stale = _connection;
            _connection = nil;
            [stale cancel];
            [stale release];
            [_currentRequest release];
            _currentRequest = [chosen copy];
            [_receivedData release];
            _receivedData = nil;
            [_response release];
            _response = nil;
            _countOfBytesReceived = 0;
            _countOfBytesExpectedToReceive = 0;
            [_session _performOnWorker:@selector(_beginTask:) object:self];
            return;
        }
    }

    if (_completionHandler == nil && _kind != F47TaskKindDownload && [[self _effectiveDelegate] respondsToSelector:@selector(URLSession:dataTask:didReceiveResponse:completionHandler:)]) {
        NSCondition *cond = [[NSCondition alloc] init];
        __block NSInteger disposition = NSURLSessionResponseAllow;
        __block BOOL answered = NO;
        [self _onDelegateQueue:^{
            [(id <NSURLSessionDataDelegate>)[self _effectiveDelegate] URLSession:_session dataTask:(NSURLSessionDataTask *)self didReceiveResponse:response completionHandler:^(NSURLSessionResponseDisposition d) {
                [cond lock];
                disposition = d;
                answered = YES;
                [cond signal];
                [cond unlock];
            }];
        }];
        [cond lock];
        while (!answered)
            [cond wait];
        [cond unlock];
        [cond release];
        if (disposition == NSURLSessionResponseCancel) {
            [self cancel];
            return;
        }
    }
}

- (void)connection:(NSURLConnection *)connection didReceiveData:(NSData *)data
{
    if (connection != _connection)
        return;
    if (_receivedData == nil)
        _receivedData = [[NSMutableData alloc] init];
    [_receivedData appendData:data];
    _countOfBytesReceived += [data length];
    [_progress setCompletedUnitCount:_countOfBytesReceived];

    if (_kind == F47TaskKindDownload) {
        if (_completionHandler == nil && [[self _effectiveDelegate] respondsToSelector:@selector(URLSession:downloadTask:didWriteData:totalBytesWritten:totalBytesExpectedToWrite:)])
            [self _onDelegateQueue:^{
                [(id <NSURLSessionDownloadDelegate>)[self _effectiveDelegate] URLSession:_session downloadTask:(NSURLSessionDownloadTask *)self didWriteData:[data length] totalBytesWritten:_countOfBytesReceived totalBytesExpectedToWrite:_countOfBytesExpectedToReceive];
            }];
    } else if (_completionHandler == nil && [[self _effectiveDelegate] respondsToSelector:@selector(URLSession:dataTask:didReceiveData:)]) {
        [self _onDelegateQueue:^{
            [(id <NSURLSessionDataDelegate>)[self _effectiveDelegate] URLSession:_session dataTask:(NSURLSessionDataTask *)self didReceiveData:data];
        }];
    }
}

- (void)connectionDidFinishLoading:(NSURLConnection *)connection
{
    if (connection != _connection)
        return;
    [self _finishWithError:nil];
}

- (void)connection:(NSURLConnection *)connection didFailWithError:(NSError *)error
{
    if (connection != _connection)
        return;
    [self _finishWithError:error];
}

- (NSURLRequest *)connection:(NSURLConnection *)connection willSendRequest:(NSURLRequest *)request redirectResponse:(NSURLResponse *)redirectResponse
{
    if (connection != _connection)
        return request;
    if (redirectResponse != nil) {
        [_currentRequest release];
        _currentRequest = [request copy];
    }
    return request;
}

- (NSCachedURLResponse *)connection:(NSURLConnection *)connection willCacheResponse:(NSCachedURLResponse *)proposedResponse
{
    return proposedResponse;
}

@end

@implementation NSURLSessionDataTask
@end

@implementation NSURLSessionUploadTask
- (void)cancelByProducingResumeData:(void (^)(NSData *resumeData))completionHandler
{
    [self cancel];
    if (completionHandler)
        completionHandler(nil);
}
@end

@implementation NSURLSessionDownloadTask
- (void)cancelByProducingResumeData:(void (^)(NSData *resumeData))completionHandler
{
    [self cancel];
    if (completionHandler)
        completionHandler(nil);
}
@end
