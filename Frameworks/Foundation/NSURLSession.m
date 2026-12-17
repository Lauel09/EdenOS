// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 ravynOS contributors
//
// NSURLSession on top of the existing NSURLConnection/NSURLProtocol stack.
// Each task owns one NSURLConnection driven by a per-session worker thread
// with its own run loop; delegate messages and completion handlers are
// forwarded to the session's delegate queue. Stream and WebSocket tasks run
// on a per-task socket thread; task metrics are reported in host order (see
// Docs/compat/F63.md).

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
#import <Foundation/NSDateInterval.h>
#import <Foundation/NSData.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSFileManager.h>
#import <Foundation/NSError.h>
#import <Foundation/NSLock.h>
#import <Foundation/NSString.h>
#import <Foundation/NSValue.h>
#import <Foundation/NSNull.h>
#import <Foundation/NSCharacterSet.h>
#import <Foundation/NSProcessInfo.h>
#import <Foundation/NSPathUtilities.h>
#import <Foundation/NSPropertyList.h>
#import "NSURLSessionMetrics_Private.h"
#import <Foundation/NSURL.h>
#import <Foundation/NSURLProtectionSpace.h>
#import <Foundation/NSURLCredential.h>
#import <Foundation/NSURLAuthenticationChallenge.h>
#import <Foundation/NSNetServices.h>
#import <Foundation/NSStream.h>
#import <Foundation/NSInputStream.h>
#import <Foundation/NSOutputStream.h>
#import <Foundation/NSSocket.h>
#import "NSStream/NSInputStream_socket.h"
#import "NSStream/NSOutputStream_socket.h"
#import <Security/SecureTransport.h>
#import <Security/SecTrust.h>
#import <Security/SecPolicy.h>
#include <Block.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <netdb.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <pthread.h>
#include <CommonCrypto/CommonDigest.h>

@interface NSURLSessionTask (F63Private)
- (void)_setResumeData:(NSData *)data;
@end

const int64_t NSURLSessionTransferSizeUnknown = -1;
const float NSURLSessionTaskPriorityDefault = 0.5f;
const float NSURLSessionTaskPriorityLow = 0.25f;
const float NSURLSessionTaskPriorityHigh = 0.75f;

enum { F47TaskKindData = 0, F47TaskKindUpload = 1, F47TaskKindDownload = 2, F47TaskKindStream = 3, F47TaskKindWebSocket = 4 };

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
- (void)_deliverMetrics;
- (id)_effectiveDelegate;
- (void)_onDelegateQueue:(void (^)(void))block;
@end

@interface NSURLSessionStreamTask (F63Private)
- (void)_setStreamHost:(NSString *)host port:(NSInteger)port;
@end

@interface NSURLSessionStreamTask (F73TLSPrivate)
- (void)_setSecureFromStart:(BOOL)secure;
- (NSError *)_startTLS;
- (void)_stopTLS;
- (void)_failStreamTLS:(NSError *)error;
@end

@interface NSURLSessionTask (F73TLSPrivate)
- (BOOL)_proceedWithServerTrust:(SecTrustRef)trust;
@end

@interface NSURLSessionWebSocketTask (F63Private)
- (void)_setRequestedProtocols:(NSArray *)protocols;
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
    NSURLSessionDownloadTask *task = nil;
    id plist = [NSPropertyListSerialization propertyListWithData:resumeData options:0 format:NULL error:NULL];
    if ([plist isKindOfClass:[NSDictionary class]]) {
        NSString *urlString = [plist objectForKey:@"NSURLSessionDownloadTaskResumeData-URL"];
        NSData *partial = [plist objectForKey:@"NSURLSessionDownloadTaskResumeData-Bytes"];
        NSURL *url = urlString != nil ? [NSURL URLWithString:urlString] : nil;
        if (url != nil) {
            NSMutableURLRequest *request = [NSMutableURLRequest requestWithURL:url];
            if ([partial length] > 0)
                [request setValue:[NSString stringWithFormat:@"bytes=%lld-", (long long)[partial length]] forHTTPHeaderField:@"Range"];
            task = [self downloadTaskWithRequest:request];
            if ([partial length] > 0)
                [task _setResumeData:partial];
        }
    }
    return task;
}

- (NSURLSessionStreamTask *)streamTaskWithHostName:(NSString *)hostname port:(NSInteger)port
{
    if (hostname == nil)
        return nil;
    NSURL *url = [NSURL URLWithString:[NSString stringWithFormat:@"tcp://%@:%ld", hostname, (long)port]];
    NSURLRequest *request = [NSURLRequest requestWithURL:url];
    NSURLSessionStreamTask *task = [[NSURLSessionStreamTask alloc] _initWithSession:self request:request kind:F47TaskKindStream];
    [task _setStreamHost:hostname port:port];
    @synchronized(_tasks) {
        [task _setTaskIdentifier:++_nextTaskIdentifier];
        [_tasks addObject:task];
    }
    [self _taskCreated:task];
    [task release];
    return [[task retain] autorelease];
}

- (NSURLSessionStreamTask *)streamTaskWithNetService:(NSNetService *)service
{
    if (service == nil)
        return nil;
    NSString *host = [service hostName];
    if (host != nil)
        return [self streamTaskWithHostName:host port:[service port]];
    // NSNetService resolution is a no-op off Windows (bonjour.m), so an
    // unresolved service cannot be connected yet.
    NSURL *url = [NSURL URLWithString:[NSString stringWithFormat:@"tcp://%@:%ld", [service name] != nil ? [service name] : @"service", (long)[service port]]];
    NSURLSessionStreamTask *task = [[NSURLSessionStreamTask alloc] _initWithSession:self request:[NSURLRequest requestWithURL:url] kind:F47TaskKindStream];
    [task _setStreamHost:nil port:0];
    @synchronized(_tasks) {
        [task _setTaskIdentifier:++_nextTaskIdentifier];
        [_tasks addObject:task];
    }
    [self _taskCreated:task];
    [task _finishWithError:[NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorCannotFindHost userInfo:nil]];
    [task release];
    return [[task retain] autorelease];
}

- (NSURLSessionWebSocketTask *)webSocketTaskWithURL:(NSURL *)url
{
    return [self webSocketTaskWithRequest:[NSURLRequest requestWithURL:url]];
}

- (NSURLSessionWebSocketTask *)webSocketTaskWithURL:(NSURL *)url protocols:(NSArray *)protocols
{
    NSURLSessionWebSocketTask *task = [self webSocketTaskWithURL:url];
    [task _setRequestedProtocols:protocols];
    return task;
}

- (NSURLSessionWebSocketTask *)webSocketTaskWithRequest:(NSURLRequest *)request
{
    if (request == nil)
        return nil;
    NSURLSessionWebSocketTask *task = [[NSURLSessionWebSocketTask alloc] _initWithSession:self request:request kind:F47TaskKindWebSocket];
    @synchronized(_tasks) {
        [task _setTaskIdentifier:++_nextTaskIdentifier];
        [_tasks addObject:task];
    }
    [self _taskCreated:task];
    [task release];
    return [[task retain] autorelease];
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
    _taskMetrics = [[NSURLSessionTaskMetrics alloc] init];
    _transactionMetrics = [[NSURLSessionTaskTransactionMetrics alloc] init];
    [_transactionMetrics _setRequest:request];
    [_transactionMetrics _setFetchStartDate:[NSDate date]];
    [_taskMetrics _setTransactionMetrics:[NSArray arrayWithObject:_transactionMetrics]];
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
    [_taskMetrics release];
    [_transactionMetrics release];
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

- (void)_setResumeData:(NSData *)data
{
    [_receivedData release];
    _receivedData = [data mutableCopy];
    _resumeOffset = [data length];
    _countOfBytesReceived = _resumeOffset;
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

/* Server-trust challenge for TLS. Runs on the stream/socket thread and waits
   for the delegate's answer on the delegate queue (Apple asks there too). */
- (BOOL)_proceedWithServerTrust:(SecTrustRef)trust
{
    NSURLSessionAuthChallengeDisposition disposition = NSURLSessionAuthChallengePerformDefaultHandling;
    NSURLCredential *credential = nil;
    if (trust != NULL) {
        NSURL *url = [[self currentRequest] URL];
        NSString *host = [url host];
        NSString *protocol = [url scheme];
        NSURLProtectionSpace *space = [[NSURLProtectionSpace alloc] initWithHost:host != nil ? host : @"" port:(int)[[url port] integerValue] protocol:protocol != nil ? protocol : @"https" realm:nil authenticationMethod:NSURLAuthenticationMethodServerTrust];
        [space _setServerTrust:trust];
        NSURLAuthenticationChallenge *challenge = [[NSURLAuthenticationChallenge alloc] initWithProtectionSpace:space proposedCredential:nil previousFailureCount:0 failureResponse:nil error:nil sender:nil];
        NSCondition *condition = [[NSCondition alloc] init];
        __block BOOL answered = NO;
        __block NSURLSessionAuthChallengeDisposition answerDisposition = NSURLSessionAuthChallengePerformDefaultHandling;
        __block NSURLCredential *answerCredential = nil;
        [self _onDelegateQueue:^{
            id taskDelegate = _delegate;
            id sessionDelegate = [_session delegate];
            void (^completion)(NSURLSessionAuthChallengeDisposition, NSURLCredential *) = ^(NSURLSessionAuthChallengeDisposition d, NSURLCredential *c) {
                [condition lock];
                answerDisposition = d;
                answerCredential = [c retain];
                answered = YES;
                [condition broadcast];
                [condition unlock];
            };
            if ([taskDelegate respondsToSelector:@selector(URLSession:task:didReceiveChallenge:completionHandler:)])
                [taskDelegate URLSession:_session task:self didReceiveChallenge:challenge completionHandler:completion];
            else if ([sessionDelegate respondsToSelector:@selector(URLSession:task:didReceiveChallenge:completionHandler:)])
                [sessionDelegate URLSession:_session task:self didReceiveChallenge:challenge completionHandler:completion];
            else if ([sessionDelegate respondsToSelector:@selector(URLSession:didReceiveChallenge:completionHandler:)])
                [sessionDelegate URLSession:_session didReceiveChallenge:challenge completionHandler:completion];
            else
                completion(NSURLSessionAuthChallengePerformDefaultHandling, nil);
        }];
        [condition lock];
        if (!answered)
            [condition waitUntilDate:[NSDate dateWithTimeIntervalSinceNow:30]];
        [condition unlock];
        disposition = answerDisposition;
        credential = answerCredential;
        [challenge release];
        [space release];
        [condition release];
    }

    BOOL proceed = NO;
    if (disposition == NSURLSessionAuthChallengeUseCredential) {
        proceed = YES;
    } else if (disposition == NSURLSessionAuthChallengePerformDefaultHandling && trust != NULL) {
        CFErrorRef error = NULL;
        proceed = SecTrustEvaluateWithError(trust, &error) ? YES : NO;
        if (error != NULL)
            CFRelease(error);
    }
    [credential release];
    return proceed;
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
    [_transactionMetrics _setRequestStartDate:[NSDate date]];
    [connection scheduleInRunLoop:[_session _workerRunLoop] forMode:NSDefaultRunLoopMode];
    [connection start];
    [_transactionMetrics _setRequestEndDate:[NSDate date]];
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
            [self _deliverMetrics];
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
            [self _deliverMetrics];
            if (_completionHandler != nil)
                ((void (^)(NSData *, NSURLResponse *, NSError *))_completionHandler)(data, response, error);
            [progress setCompletedUnitCount:received];
            if (_completionHandler == nil && [[self _effectiveDelegate] respondsToSelector:@selector(URLSession:task:didCompleteWithError:)])
                [[self _effectiveDelegate] URLSession:_session task:self didCompleteWithError:error];
        }];
    }
}

- (void)_deliverMetrics
{
    BOOL deliver = NO;
    @synchronized(self) {
        if (!_metricsDelivered) {
            _metricsDelivered = YES;
            deliver = YES;
        }
    }
    if (deliver && _completionHandler == nil && [[self _effectiveDelegate] respondsToSelector:@selector(URLSession:task:didFinishCollectingMetrics:)])
        [[self _effectiveDelegate] URLSession:_session task:self didFinishCollectingMetrics:_taskMetrics];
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
    [_transactionMetrics _setResponse:response];
    [_transactionMetrics _setResponseStartDate:[NSDate date]];
    if ([response isKindOfClass:[NSHTTPURLResponse class]])
        [_transactionMetrics _setNetworkProtocolName:@"http/1.1"];
    _countOfBytesExpectedToReceive = [response expectedContentLength];
    [_progress setTotalUnitCount:_countOfBytesExpectedToReceive > 0 ? _countOfBytesExpectedToReceive : 0];

    NSInteger status = 0;
    if ([response isKindOfClass:[NSHTTPURLResponse class]])
        status = [(NSHTTPURLResponse *)response statusCode];

    if (_resumeOffset > 0 && status != 206) {
        [_receivedData release];
        _receivedData = nil;
        _countOfBytesReceived = 0;
        _resumeOffset = 0;
    }

    NSString *locationVal = nil;
    if (status >= 300 && status < 400 && [response isKindOfClass:[NSHTTPURLResponse class]]) {
        NSDictionary *rh = [(NSHTTPURLResponse *)response allHeaderFields];
        for (NSString *rk in rh) {
            if ([rk caseInsensitiveCompare:@"Location"] == NSOrderedSame) {
                locationVal = [rh objectForKey:rk];
                break;
            }
        }
    }
    if (locationVal != nil && [locationVal length] > 0) {
        NSURL *target = [[NSURL URLWithString:locationVal relativeToURL:[response URL]] absoluteURL];
        NSMutableURLRequest *next = [[_currentRequest mutableCopy] autorelease];
        [next setURL:target];
        if (status == 303 || ((status == 301 || status == 302) && [[next HTTPMethod] caseInsensitiveCompare:@"POST"] == NSOrderedSame)) {
            [next setHTTPMethod:@"GET"];
            [next setHTTPBody:nil];
        }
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
    NSDate *now = [NSDate date];
    [_transactionMetrics _setResponseEndDate:now];
    [_transactionMetrics _setResourceFetchType:NSURLSessionTaskMetricsResourceFetchTypeNetworkLoad];
    [_transactionMetrics _setCountOfResponseBodyBytesReceived:[_receivedData length]];
    [_transactionMetrics _setCountOfResponseBodyBytesAfterDecoding:[_receivedData length]];
    [_taskMetrics _setTaskInterval:[[[NSDateInterval alloc] initWithStartDate:[_transactionMetrics fetchStartDate] endDate:now] autorelease]];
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
        [_taskMetrics _setRedirectCount:[_taskMetrics redirectCount] + 1];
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
    NSData *resume = nil;
    @synchronized(self) {
        NSString *urlString = [[_currentRequest URL] absoluteString];
        if (!_finished && urlString != nil && [_receivedData length] > 0) {
            NSDictionary *plist = [NSDictionary dictionaryWithObjectsAndKeys:
                urlString, @"NSURLSessionDownloadTaskResumeData-URL",
                _receivedData, @"NSURLSessionDownloadTaskResumeData-Bytes",
                nil];
            resume = [NSPropertyListSerialization dataWithPropertyList:plist format:NSPropertyListBinaryFormat_v1_0 options:0 error:NULL];
            [resume retain];
        }
    }
    [self cancel];
    [self _deliverMetrics];
    if (completionHandler)
        completionHandler([resume autorelease]);
}
@end

/* ---- NSURLSessionStreamTask ---- */

enum { F63StreamOpRead = 1, F63StreamOpWrite = 2, F63StreamOpCapture = 3,
       F63StreamOpCloseWrite = 4, F63StreamOpCloseRead = 5, F63StreamOpSecure = 6,
       F63StreamOpInsecure = 7 };

@interface NSURLSessionStreamTask (F63StreamPrivate)
- (void)_streamThreadMain;
- (NSError *)_openStream;
- (void)_performOp:(NSArray *)op;
- (void)_performReadOp:(NSArray *)op;
- (void)_performWriteOp:(NSArray *)op;
- (void)_serviceQueuedWriteWhileReading;
- (void)_performCaptureOp;
- (void)_noteReadClosed;
- (void)_noteWriteClosed;
- (void)_maybeFinishStream;
- (void)_finishStream;
@end

static void *F63StreamThreadEntry(void *arg)
{
    NSURLSessionStreamTask *task = (NSURLSessionStreamTask *)arg;
    @autoreleasepool {
        [task _streamThreadMain];
    }
    [task release];
    return NULL;
}

static OSStatus F73TLSReadCallback(SSLConnectionRef connection, void *data, size_t *dataLength)
{
    int fd = (int)(intptr_t)connection;
    size_t want = *dataLength;
    size_t done = 0;
    uint8_t *dst = (uint8_t *)data;
    while (done < want) {
        ssize_t got = read(fd, dst + done, want - done);
        if (got > 0) {
            done += (size_t)got;
            continue;
        }
        if (got == 0) {
            *dataLength = done;
            return done > 0 ? 0 : errSSLClosedGraceful;
        }
        if (errno == EINTR)
            continue;
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            struct pollfd pfd;
            pfd.fd = fd;
            pfd.events = POLLIN;
            pfd.revents = 0;
            if (poll(&pfd, 1, 20000) > 0)
                continue;
            *dataLength = done;
            return errSSLClosedAbort;
        }
        *dataLength = done;
        return errSSLClosedAbort;
    }
    *dataLength = done;
    return 0;
}

static OSStatus F73TLSWriteCallback(SSLConnectionRef connection, const void *data, size_t *dataLength)
{
    int fd = (int)(intptr_t)connection;
    size_t want = *dataLength;
    size_t done = 0;
    const uint8_t *src = (const uint8_t *)data;
    while (done < want) {
        ssize_t sent = write(fd, src + done, want - done);
        if (sent > 0) {
            done += (size_t)sent;
            continue;
        }
        if (sent < 0 && errno == EINTR)
            continue;
        if (sent < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            struct pollfd pfd;
            pfd.fd = fd;
            pfd.events = POLLOUT;
            pfd.revents = 0;
            if (poll(&pfd, 1, 20000) > 0)
                continue;
            *dataLength = done;
            return errSSLClosedAbort;
        }
        *dataLength = done;
        return errSSLClosedAbort;
    }
    *dataLength = done;
    return 0;
}

@implementation NSURLSessionStreamTask

- (void)_setSecureFromStart:(BOOL)secure
{
    _streamSecureFromStart = secure;
}

- (NSError *)_startTLS
{
    if (_streamSSL != NULL)
        return nil;
    if (_streamFD < 0)
        return [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorCannotConnectToHost userInfo:nil];
    int flags = fcntl(_streamFD, F_GETFL, 0);
    if (flags >= 0)
        fcntl(_streamFD, F_SETFL, flags | O_NONBLOCK);
    SSLContextRef context = SSLCreateContext(kCFAllocatorDefault, kSSLClientSide, kSSLStreamType);
    if (context == NULL) {
        if (flags >= 0)
            fcntl(_streamFD, F_SETFL, flags);
        return [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorSecureConnectionFailed userInfo:nil];
    }
    SSLSetIOFuncs(context, F73TLSReadCallback, F73TLSWriteCallback);
    SSLSetConnection(context, (SSLConnectionRef)(intptr_t)_streamFD);
    const char *host = [_streamHost UTF8String];
    if (host != NULL)
        SSLSetPeerDomainName(context, host, strlen(host));
    SSLSetSessionOption(context, kSSLSessionOptionBreakOnServerAuth, true);
    _streamSSL = context;
    NSError *error = nil;
    for (;;) {
        if (_streamStopping) {
            error = [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorCancelled userInfo:nil];
            break;
        }
        OSStatus status = SSLHandshake(context);
        if (status == errSSLPeerAuthCompleted) {
            SecTrustRef trust = NULL;
            SSLCopyPeerTrust(context, &trust);
            BOOL proceed = [self _proceedWithServerTrust:trust];
            if (trust != NULL)
                CFRelease(trust);
            if (proceed)
                continue;
            error = [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorServerCertificateUntrusted userInfo:nil];
            break;
        }
        if (status == errSSLWouldBlock) {
            struct pollfd pfd;
            pfd.fd = _streamFD;
            pfd.events = POLLIN;
            pfd.revents = 0;
            poll(&pfd, 1, 100);
            continue;
        }
        if (status == 0)
            break;
        fprintf(stderr, "F73TLS handshake status=%d\n", (int)status);
        error = [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorSecureConnectionFailed userInfo:nil];
        break;
    }
    if (error != nil) {
        SSLDisposeContext(context);
        _streamSSL = NULL;
        if (flags >= 0)
            fcntl(_streamFD, F_SETFL, flags);
    }
    return error;
}

- (void)_stopTLS
{
    if (_streamSSL == NULL)
        return;
    SSLContextRef context = (SSLContextRef)_streamSSL;
    for (;;) {
        OSStatus status = SSLClose(context);
        if (status != errSSLWouldBlock)
            break;
        struct pollfd pfd;
        pfd.fd = _streamFD;
        pfd.events = POLLOUT;
        pfd.revents = 0;
        poll(&pfd, 1, 100);
    }
    SSLDisposeContext(context);
    _streamSSL = NULL;
    int flags = fcntl(_streamFD, F_GETFL, 0);
    if (flags >= 0)
        fcntl(_streamFD, F_SETFL, flags & ~O_NONBLOCK);
}

- (void)_failStreamTLS:(NSError *)error
{
    [_streamLock lock];
    _streamStopping = YES;
    [_streamLock broadcast];
    [_streamLock unlock];
    [self _finishWithError:error];
}

- (void)_setStreamHost:(NSString *)host port:(NSInteger)port
{
    _streamHost = [host copy];
    _streamPort = port;
    _streamFD = -1;
    _streamLock = [[NSCondition alloc] init];
    _streamOps = [[NSMutableArray alloc] init];
}

- (void)dealloc
{
    [_streamHost release];
    [_streamLock release];
    [_streamOps release];
    [super dealloc];
}

- (void)_beginOnWorker
{
    if (_streamThread != NULL)
        return;
    pthread_t thread;
    [self retain];
    if (pthread_create(&thread, NULL, F63StreamThreadEntry, self) != 0) {
        [self release];
        [self _finishWithError:[NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorCannotConnectToHost userInfo:nil]];
        return;
    }
    _streamThread = (void *)thread;
}

- (void)_cancelOnWorker
{
    [_streamLock lock];
    _streamStopping = YES;
    [_streamLock broadcast];
    [_streamLock unlock];
    if (_streamFD >= 0)
        shutdown(_streamFD, SHUT_RDWR);
    [super _cancelOnWorker];
}

- (NSError *)_openStream
{
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    char portStr[16];
    snprintf(portStr, sizeof portStr, "%ld", (long)_streamPort);
    if (getaddrinfo([_streamHost UTF8String], portStr, &hints, &res) != 0 || res == NULL)
        return [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorCannotFindHost userInfo:nil];
    int fd = -1;
    for (struct addrinfo *ai = res; ai != NULL; ai = ai->ai_next) {
        fd = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (fd < 0)
            continue;
        int one = 1;
        setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
        if (connect(fd, ai->ai_addr, ai->ai_addrlen) == 0)
            break;
        close(fd);
        fd = -1;
    }
    freeaddrinfo(res);
    if (fd < 0)
        return [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorCannotConnectToHost userInfo:nil];
    _streamFD = fd;
    _streamConnected = YES;
    if (_streamSecureFromStart)
        return [self _startTLS];
    return nil;
}

- (void)_streamThreadMain
{
    NSError *connectError = [self _openStream];
    for (;;) {
        [_streamLock lock];
        while (!_streamStopping && [_streamOps count] == 0)
            [_streamLock wait];
        if ([_streamOps count] == 0 && _streamStopping) {
            [_streamLock unlock];
            break;
        }
        NSArray *op = [[_streamOps objectAtIndex:0] retain];
        [_streamOps removeObjectAtIndex:0];
        [_streamLock unlock];
        if (connectError != nil) {
            NSInteger type = [[op objectAtIndex:0] integerValue];
            id handler = [op count] > 5 ? [op objectAtIndex:5] : nil;
            if (handler == [NSNull null])
                handler = nil;
            if (type == F63StreamOpRead && handler != nil) {
                void (^h)(NSData *, BOOL, NSError *) = handler;
                [self _onDelegateQueue:^{ h(nil, NO, connectError); }];
            } else if (type == F63StreamOpWrite && handler != nil) {
                void (^h)(NSError *) = handler;
                [self _onDelegateQueue:^{ h(connectError); }];
            }
        } else {
            [self _performOp:op];
        }
        [op release];
    }
    for (;;) {
        [_streamLock lock];
        NSArray *op = [_streamOps count] ? [[_streamOps objectAtIndex:0] retain] : nil;
        if (op != nil)
            [_streamOps removeObjectAtIndex:0];
        [_streamLock unlock];
        if (op == nil)
            break;
        NSInteger type = [[op objectAtIndex:0] integerValue];
        id handler = [op count] > 5 ? [op objectAtIndex:5] : nil;
        if (handler == [NSNull null])
            handler = nil;
        NSError *error = [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorCancelled userInfo:nil];
        if (type == F63StreamOpRead && handler != nil) {
            void (^h)(NSData *, BOOL, NSError *) = handler;
            [self _onDelegateQueue:^{ h(nil, NO, error); }];
        } else if (type == F63StreamOpWrite && handler != nil) {
            void (^h)(NSError *) = handler;
            [self _onDelegateQueue:^{ h(error); }];
        }
        [op release];
    }
    if (_streamFD >= 0) {
        close(_streamFD);
        _streamFD = -1;
    }
}

- (void)_performOp:(NSArray *)op
{
    switch ([[op objectAtIndex:0] integerValue]) {
        case F63StreamOpRead: [self _performReadOp:op]; break;
        case F63StreamOpWrite: [self _performWriteOp:op]; break;
        case F63StreamOpCapture: [self _performCaptureOp]; break;
        case F63StreamOpCloseWrite:
            shutdown(_streamFD, SHUT_WR);
            [self _noteWriteClosed];
            [self _maybeFinishStream];
            break;
        case F63StreamOpCloseRead:
            shutdown(_streamFD, SHUT_RD);
            [self _noteReadClosed];
            [self _maybeFinishStream];
            break;
        case F63StreamOpSecure: {
            NSError *error = [self _startTLS];
            if (error != nil)
                [self _failStreamTLS:error];
            break;
        }
        case F63StreamOpInsecure:
            [self _stopTLS];
            break;
    }
}

- (void)_serviceQueuedWriteWhileReading
{
    NSArray *op = nil;
    NSUInteger index;
    [_streamLock lock];
    for (index = 0; index < [_streamOps count]; index++) {
        if ([[[_streamOps objectAtIndex:index] objectAtIndex:0] integerValue] == F63StreamOpWrite) {
            op = [[_streamOps objectAtIndex:index] retain];
            [_streamOps removeObjectAtIndex:index];
            break;
        }
    }
    [_streamLock unlock];
    if (op != nil) {
        [self _performWriteOp:op];
        [op release];
    }
}

- (void)_performReadOp:(NSArray *)op
{
    NSUInteger minBytes = [[op objectAtIndex:2] unsignedIntegerValue];
    NSUInteger maxBytes = [[op objectAtIndex:3] unsignedIntegerValue];
    NSTimeInterval timeout = [[op objectAtIndex:4] doubleValue];
    id handlerObject = [op objectAtIndex:5];
    void (^handler)(NSData *, BOOL, NSError *) = handlerObject != [NSNull null] ? (void (^)(NSData *, BOOL, NSError *))handlerObject : nil;
    NSMutableData *data = [NSMutableData data];
    NSError *error = nil;
    BOOL atEOF = NO;
    NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:timeout];
    uint8_t buf[8192];
    while ([data length] < minBytes && [data length] < maxBytes) {
        NSTimeInterval remain = [deadline timeIntervalSinceNow];
        if (remain <= 0) {
            error = [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorTimedOut userInfo:nil];
            break;
        }
        if (_streamSSL != NULL) {
            struct pollfd pfd;
            pfd.fd = _streamFD;
            pfd.events = POLLIN;
            pfd.revents = 0;
            int ready = poll(&pfd, 1, (int)((remain > 0.05 ? 0.05 : remain) * 1000));
            if (ready == 0) {
                [self _serviceQueuedWriteWhileReading];
                continue;
            }
            if (ready < 0) {
                error = [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorNetworkConnectionLost userInfo:nil];
                break;
            }
            NSUInteger want = maxBytes - [data length];
            if (want > sizeof buf)
                want = sizeof buf;
            size_t processed = 0;
            OSStatus status = SSLRead((SSLContextRef)_streamSSL, buf, want, &processed);
            if (processed > 0)
                [data appendBytes:buf length:processed];
            if (status == 0)
                continue;
            if (status == errSSLWouldBlock)
                continue;
            if (status == errSSLClosedGraceful || status == errSSLClosedNoNotify) {
                atEOF = YES;
                break;
            }
            error = [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorNetworkConnectionLost userInfo:nil];
            break;
        }
        struct pollfd pfd;
        pfd.fd = _streamFD;
        pfd.events = POLLIN;
        pfd.revents = 0;
        int ready = poll(&pfd, 1, (int)((remain > 0.05 ? 0.05 : remain) * 1000));
        if (ready == 0) {
            [self _serviceQueuedWriteWhileReading];
            continue;
        }
        if (ready < 0) {
            error = [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorNetworkConnectionLost userInfo:nil];
            break;
        }
        NSUInteger want = maxBytes - [data length];
        if (want > sizeof buf)
            want = sizeof buf;
        ssize_t n = recv(_streamFD, buf, want, 0);
        if (n == 0) {
            atEOF = YES;
            break;
        }
        if (n < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK)
                continue;
            error = [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorNetworkConnectionLost userInfo:nil];
            break;
        }
        [data appendBytes:buf length:(NSUInteger)n];
    }
    if (handler != nil)
        [self _onDelegateQueue:^{ handler(data, atEOF, error); }];
}

- (void)_performWriteOp:(NSArray *)op
{
    NSData *payload = [op objectAtIndex:1];
    NSTimeInterval timeout = [[op objectAtIndex:4] doubleValue];
    id handlerObject = [op objectAtIndex:5];
    void (^handler)(NSError *) = handlerObject != [NSNull null] ? (void (^)(NSError *))handlerObject : nil;
    const uint8_t *bytes = [payload bytes];
    NSUInteger total = [payload length], sent = 0;
    NSError *error = nil;
    NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:timeout];
    while (sent < total) {
        NSTimeInterval remain = [deadline timeIntervalSinceNow];
        if (remain <= 0) {
            error = [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorTimedOut userInfo:nil];
            break;
        }
        if (_streamSSL != NULL) {
            struct pollfd pfd;
            pfd.fd = _streamFD;
            pfd.events = POLLOUT;
            pfd.revents = 0;
            int ready = poll(&pfd, 1, (int)((remain > 0.05 ? 0.05 : remain) * 1000));
            if (ready == 0)
                continue;
            if (ready < 0) {
                error = [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorNetworkConnectionLost userInfo:nil];
                break;
            }
            size_t processed = 0;
            OSStatus status = SSLWrite((SSLContextRef)_streamSSL, bytes + sent, total - sent, &processed);
            sent += processed;
            if (status == 0)
                continue;
            if (status == errSSLWouldBlock)
                continue;
            error = [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorNetworkConnectionLost userInfo:nil];
            break;
        }
        struct pollfd pfd;
        pfd.fd = _streamFD;
        pfd.events = POLLOUT;
        pfd.revents = 0;
        int ready = poll(&pfd, 1, (int)(remain * 1000));
        if (ready == 0) {
            error = [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorTimedOut userInfo:nil];
            break;
        }
        if (ready < 0) {
            error = [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorNetworkConnectionLost userInfo:nil];
            break;
        }
        ssize_t n = send(_streamFD, bytes + sent, total - sent, 0);
        if (n <= 0) {
            if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
                continue;
            error = [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorNetworkConnectionLost userInfo:nil];
            break;
        }
        sent += (NSUInteger)n;
    }
    if (handler != nil)
        [self _onDelegateQueue:^{ handler(error); }];
}

- (void)_performCaptureOp
{
    int readFD = dup(_streamFD), writeFD = dup(_streamFD);
    NSSocket *readSocket = [[NSSocket alloc] initWithFileDescriptor:readFD];
    NSSocket *writeSocket = [[NSSocket alloc] initWithFileDescriptor:writeFD];
    NSInputStream *input = [[NSInputStream_socket alloc] initWithSocket:readSocket streamStatus:NSStreamStatusOpen];
    NSOutputStream *output = [[NSOutputStream_socket alloc] initWithSocket:writeSocket streamStatus:NSStreamStatusOpen];
    [readSocket release];
    [writeSocket release];
    [self _onDelegateQueue:^{
        id delegate = [self _effectiveDelegate];
        if ([delegate respondsToSelector:@selector(URLSession:streamTask:didBecomeInputStream:outputStream:)])
            [delegate URLSession:_session streamTask:self didBecomeInputStream:input outputStream:output];
    }];
    [input release];
    [output release];
    [_streamLock lock];
    _streamStopping = YES;
    [_streamLock broadcast];
    [_streamLock unlock];
    [self _finishStream];
}

- (void)_noteReadClosed
{
    BOOL note = NO;
    [_streamLock lock];
    if (!_streamReadClosed) {
        _streamReadClosed = YES;
        note = YES;
    }
    [_streamLock unlock];
    if (note && [[self _effectiveDelegate] respondsToSelector:@selector(URLSession:readClosedForStreamTask:)])
        [self _onDelegateQueue:^{
            [(id)[self _effectiveDelegate] URLSession:_session readClosedForStreamTask:self];
        }];
}

- (void)_noteWriteClosed
{
    BOOL note = NO;
    [_streamLock lock];
    if (!_streamWriteClosed) {
        _streamWriteClosed = YES;
        note = YES;
    }
    [_streamLock unlock];
    if (note && [[self _effectiveDelegate] respondsToSelector:@selector(URLSession:writeClosedForStreamTask:)])
        [self _onDelegateQueue:^{
            [(id)[self _effectiveDelegate] URLSession:_session writeClosedForStreamTask:self];
        }];
}

- (void)_maybeFinishStream
{
    BOOL done = NO;
    [_streamLock lock];
    done = _streamReadClosed && _streamWriteClosed && !_streamStopping;
    if (done) {
        _streamStopping = YES;
        [_streamLock broadcast];
    }
    [_streamLock unlock];
    if (done)
        [self _finishWithError:nil];
}

- (void)_finishStream
{
    @synchronized(self) {
        if (_finished)
            return;
        _finished = YES;
        _state = NSURLSessionTaskStateCompleted;
    }
    [_session _taskDidFinish:self];
}

- (void)_enqueueOp:(NSArray *)op
{
    BOOL rejected = NO;
    [_streamLock lock];
    if (_streamStopping)
        rejected = YES;
    else
        [_streamOps addObject:op];
    [_streamLock broadcast];
    [_streamLock unlock];
    if (rejected) {
        NSInteger type = [[op objectAtIndex:0] integerValue];
        id handler = [op count] > 5 ? [op objectAtIndex:5] : nil;
        if (handler == [NSNull null])
            handler = nil;
        NSError *error = [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorCancelled userInfo:nil];
        if (type == F63StreamOpRead && handler != nil) {
            void (^h)(NSData *, BOOL, NSError *) = handler;
            [self _onDelegateQueue:^{ h(nil, NO, error); }];
        } else if (type == F63StreamOpWrite && handler != nil) {
            void (^h)(NSError *) = handler;
            [self _onDelegateQueue:^{ h(error); }];
        }
    }
}

- (void)readDataOfMinLength:(NSUInteger)minBytes maxLength:(NSUInteger)maxBytes timeout:(NSTimeInterval)timeout completionHandler:(void (^)(NSData *data, BOOL atEOF, NSError *error))completionHandler
{
    id handler = completionHandler != nil ? (id)Block_copy((void *)completionHandler) : nil;
    NSArray *op = [[NSArray alloc] initWithObjects:[NSNumber numberWithInteger:F63StreamOpRead], [NSNull null], [NSNumber numberWithUnsignedInteger:minBytes], [NSNumber numberWithUnsignedInteger:maxBytes], [NSNumber numberWithDouble:timeout], handler != nil ? handler : [NSNull null], nil];
    if (handler != nil)
        Block_release((void *)handler);
    [self _enqueueOp:op];
    [op release];
}

- (void)writeData:(NSData *)data timeout:(NSTimeInterval)timeout completionHandler:(void (^)(NSError *error))completionHandler
{
    id handler = completionHandler != nil ? (id)Block_copy((void *)completionHandler) : nil;
    NSArray *op = [[NSArray alloc] initWithObjects:[NSNumber numberWithInteger:F63StreamOpWrite], data != nil ? data : [NSNull null], [NSNumber numberWithUnsignedInteger:0], [NSNumber numberWithUnsignedInteger:0], [NSNumber numberWithDouble:timeout], handler != nil ? handler : [NSNull null], nil];
    if (handler != nil)
        Block_release((void *)handler);
    [self _enqueueOp:op];
    [op release];
}

- (void)captureStreams
{
    NSArray *op = [[NSArray alloc] initWithObjects:[NSNumber numberWithInteger:F63StreamOpCapture], nil];
    [self _enqueueOp:op];
    [op release];
}

- (void)closeWrite
{
    NSArray *op = [[NSArray alloc] initWithObjects:[NSNumber numberWithInteger:F63StreamOpCloseWrite], nil];
    [self _enqueueOp:op];
    [op release];
}

- (void)closeRead
{
    NSArray *op = [[NSArray alloc] initWithObjects:[NSNumber numberWithInteger:F63StreamOpCloseRead], nil];
    [self _enqueueOp:op];
    [op release];
}

- (void)startSecureConnection
{
    NSArray *op = [[NSArray alloc] initWithObjects:[NSNumber numberWithInteger:F63StreamOpSecure], nil];
    [self _enqueueOp:op];
    [op release];
}

- (void)stopSecureConnection
{
    NSArray *op = [[NSArray alloc] initWithObjects:[NSNumber numberWithInteger:F63StreamOpInsecure], nil];
    [self _enqueueOp:op];
    [op release];
}

@end

/* ---- NSURLSessionWebSocketTask ---- */

static NSString *F63Base64Encode(const unsigned char *data, NSUInteger len)
{
    static const char table[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    NSMutableString *result = [NSMutableString string];
    NSUInteger i;
    for (i = 0; i + 2 < len; i += 3) {
        unsigned int v = (data[i] << 16) | (data[i + 1] << 8) | data[i + 2];
        [result appendFormat:@"%c%c%c%c", table[(v >> 18) & 63], table[(v >> 12) & 63], table[(v >> 6) & 63], table[v & 63]];
    }
    if (i + 1 == len) {
        unsigned int v = data[i] << 16;
        [result appendFormat:@"%c%c==", table[(v >> 18) & 63], table[(v >> 12) & 63]];
    } else if (i + 2 == len) {
        unsigned int v = (data[i] << 16) | (data[i + 1] << 8);
        [result appendFormat:@"%c%c%c=", table[(v >> 18) & 63], table[(v >> 12) & 63], table[(v >> 6) & 63]];
    }
    return result;
}

static NSString *F63WebSocketAccept(NSString *key)
{
    NSString *joined = [key stringByAppendingString:@"258EAFA5-E914-47DA-95CA-C5AB0DC85B11"];
    NSData *data = [joined dataUsingEncoding:NSUTF8StringEncoding];
    unsigned char digest[CC_SHA1_DIGEST_LENGTH];
    CC_SHA1([data bytes], (CC_LONG)[data length], digest);
    return F63Base64Encode(digest, sizeof digest);
}

static NSUInteger F63HeaderEnd(NSData *data)
{
    const uint8_t *bytes = [data bytes];
    NSUInteger length = [data length], i;
    for (i = 0; i + 3 < length; i++)
        if (bytes[i] == '\r' && bytes[i+1] == '\n' && bytes[i+2] == '\r' && bytes[i+3] == '\n')
            return i + 4;
    return 0;
}

@interface F63WebSocketTransport : NSObject
@end

@implementation F63WebSocketTransport
@end

static F63WebSocketTransport *F63WebSocketTransportShared(void)
{
    static F63WebSocketTransport *shared = nil;
    if (shared == nil)
        shared = [[F63WebSocketTransport alloc] init];
    return shared;
}

@implementation NSURLSessionWebSocketMessage

- (instancetype)initWithData:(NSData *)data
{
    self = [super init];
    if (self != nil) {
        _type = NSURLSessionWebSocketMessageTypeData;
        _data = [data copy];
    }
    return self;
}

- (instancetype)initWithString:(NSString *)string
{
    self = [super init];
    if (self != nil) {
        _type = NSURLSessionWebSocketMessageTypeString;
        _string = [string copy];
    }
    return self;
}

- (void)dealloc
{
    [_data release];
    [_string release];
    [super dealloc];
}

- (NSURLSessionWebSocketMessageType)type { return _type; }
- (NSData *)data { return _data; }
- (NSString *)string { return _string; }

@end

@interface NSURLSessionWebSocketTask (F63WebSocketPrivate)
- (void)_startHandshake;
- (void)_readHandshake;
- (void)_processHandshake:(NSString *)header;
- (void)_readMore;
- (void)_parseFrames;
- (void)_handleFrameOpcode:(int)opcode fin:(BOOL)fin payload:(NSData *)payload;
- (void)_sendFrameOpcode:(int)opcode payload:(NSData *)payload completion:(void (^)(NSError *))completion;
- (void)_deliverOpen;
- (void)_deliverClose;
- (void)_failPendingWithError:(NSError *)error;
- (void)_failWithError:(NSError *)error;
- (void)_completeMessage;
@end

@implementation NSURLSessionWebSocketTask

- (void)_setRequestedProtocols:(NSArray *)protocols
{
    [_requestedProtocols release];
    _requestedProtocols = [protocols copy];
}

- (id)_initWithSession:(NSURLSession *)session request:(NSURLRequest *)request kind:(NSInteger)kind
{
    self = [super _initWithSession:session request:request kind:kind];
    if (self != nil) {
        _readBuffer = [[NSMutableData alloc] init];
        _messageBuffer = [[NSMutableData alloc] init];
        _receiveHandlers = [[NSMutableArray alloc] init];
        _completedMessages = [[NSMutableArray alloc] init];
        _pongHandlers = [[NSMutableArray alloc] init];
        _closeCode = NSURLSessionWebSocketCloseCodeInvalid;
        _maximumMessageSize = 1048576;
    }
    return self;
}

- (void)dealloc
{
    [_streamTask setDelegate:nil];
    [_streamTask release];
    [_requestedProtocols release];
    [_webSocketKey release];
    [_negotiatedProtocol release];
    [_closeReason release];
    [_readBuffer release];
    [_messageBuffer release];
    [_receiveHandlers release];
    [_completedMessages release];
    [_pongHandlers release];
    [super dealloc];
}

- (void)_beginOnWorker
{
    if (_opened || _closed)
        return;
    NSURL *url = [[self currentRequest] URL];
    NSString *host = [url host];
    NSString *scheme = [url scheme];
    NSInteger port = [[url port] integerValue];
    if (port == 0)
        port = [scheme isEqualToString:@"wss"] ? 443 : 80;
    if (host == nil) {
        [self _failWithError:[NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorBadURL userInfo:nil]];
        return;
    }
    BOOL secure = [scheme isEqualToString:@"wss"];
    _streamTask = [[_session streamTaskWithHostName:host port:port] retain];
    [_streamTask _setSecureFromStart:secure];
    [_streamTask setDelegate:(id)F63WebSocketTransportShared()];
    [_streamTask resume];
    [self _startHandshake];
}

- (void)_startHandshake
{
    NSURL *url = [[self currentRequest] URL];
    NSString *path = [url path];
    if ([path length] == 0)
        path = @"/";
    if ([url query] != nil)
        path = [path stringByAppendingFormat:@"?%@", [url query]];
    unsigned char raw[16];
    arc4random_buf(raw, sizeof raw);
    [_webSocketKey release];
    _webSocketKey = [F63Base64Encode(raw, sizeof raw) copy];
    NSInteger port = [[url port] integerValue];
    if (port == 0)
        port = [[url scheme] isEqualToString:@"wss"] ? 443 : 80;
    NSMutableString *request = [NSMutableString stringWithFormat:
        @"GET %@ HTTP/1.1\r\nHost: %@:%ld\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: %@\r\nSec-WebSocket-Version: 13\r\n",
        path, [url host], (long)port, _webSocketKey];
    if ([_requestedProtocols count] > 0)
        [request appendFormat:@"Sec-WebSocket-Protocol: %@\r\n", [_requestedProtocols componentsJoinedByString:@", "]];
    [request appendString:@"\r\n"];
    NSData *data = [request dataUsingEncoding:NSUTF8StringEncoding];
    [_streamTask writeData:data timeout:30 completionHandler:^(NSError *error) {
        if (error != nil) {
            [self _failWithError:error];
            return;
        }
        [self _readHandshake];
    }];
}

- (void)_readHandshake
{
    [_streamTask readDataOfMinLength:1 maxLength:4096 timeout:30 completionHandler:^(NSData *data, BOOL atEOF, NSError *error) {
        if (error != nil || [data length] == 0) {
            [self _failWithError:error != nil ? error : [NSError errorWithDomain:NSPOSIXErrorDomain code:ENOTCONN userInfo:nil]];
            return;
        }
        NSUInteger end;
        @synchronized(self) {
            [_readBuffer appendData:data];
            end = F63HeaderEnd(_readBuffer);
        }
        if (end == 0) {
            [self _readHandshake];
            return;
        }
        NSData *headerData;
        @synchronized(self) {
            headerData = [_readBuffer subdataWithRange:NSMakeRange(0, end)];
            [_readBuffer replaceBytesInRange:NSMakeRange(0, end) withBytes:NULL length:0];
        }
        NSString *header = [[[NSString alloc] initWithData:headerData encoding:NSUTF8StringEncoding] autorelease];
        [self _processHandshake:header];
    }];
}

- (void)_processHandshake:(NSString *)header
{
    NSArray *lines = [header componentsSeparatedByString:@"\r\n"];
    NSString *status = [lines count] > 0 ? [lines objectAtIndex:0] : @"";
    if ([status rangeOfString:@" 101 "].location == NSNotFound) {
        [self _failWithError:[NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorBadServerResponse userInfo:nil]];
        return;
    }
    NSMutableDictionary *fields = [NSMutableDictionary dictionary];
    NSUInteger index;
    for (index = 1; index < [lines count]; index++) {
        NSString *line = [lines objectAtIndex:index];
        NSRange colon = [line rangeOfString:@":"];
        if (colon.location == NSNotFound)
            continue;
        NSString *name = [[line substringToIndex:colon.location] lowercaseString];
        NSString *value = [[line substringFromIndex:colon.location + 1] stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
        [fields setObject:value forKey:name];
    }
    NSString *accept = [fields objectForKey:@"sec-websocket-accept"];
    if (![accept isEqualToString:F63WebSocketAccept(_webSocketKey)]) {
        [self _failWithError:[NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorBadServerResponse userInfo:nil]];
        return;
    }
    [_negotiatedProtocol release];
    _negotiatedProtocol = [[fields objectForKey:@"sec-websocket-protocol"] copy];
    _opened = YES;
    [self _deliverOpen];
    [self _parseFrames];
    [self _readMore];
}

- (void)_readMore
{
    if (_closed || _finished)
        return;
    [_streamTask readDataOfMinLength:1 maxLength:65536 timeout:300 completionHandler:^(NSData *data, BOOL atEOF, NSError *error) {
        if (error != nil || atEOF || [data length] == 0) {
            [self _failWithError:error != nil ? error : [NSError errorWithDomain:NSPOSIXErrorDomain code:ENOTCONN userInfo:nil]];
            return;
        }
        @synchronized(self) { [_readBuffer appendData:data]; }
        [self _parseFrames];
        [self _readMore];
    }];
}

- (void)_parseFrames
{
    for (;;) {
        NSData *payload = nil;
        int opcode = 0;
        BOOL fin = NO;
        @synchronized(self) {
            NSUInteger length = [_readBuffer length];
            const uint8_t *bytes = [_readBuffer bytes];
            if (length < 2)
                return;
            fin = (bytes[0] & 0x80) != 0;
            opcode = bytes[0] & 0x0f;
            BOOL masked = (bytes[1] & 0x80) != 0;
            uint64_t payloadLength = bytes[1] & 0x7f;
            NSUInteger pos = 2;
            if (payloadLength == 126) {
                if (length < 4) return;
                payloadLength = ((uint64_t)bytes[2] << 8) | bytes[3];
                pos = 4;
            } else if (payloadLength == 127) {
                if (length < 10) return;
                payloadLength = 0;
                int i;
                for (i = 0; i < 8; i++)
                    payloadLength = (payloadLength << 8) | bytes[2 + i];
                pos = 10;
            }
            uint8_t mask[4] = {0, 0, 0, 0};
            if (masked) {
                if (length < pos + 4) return;
                memcpy(mask, bytes + pos, 4);
                pos += 4;
            }
            if (length < pos + payloadLength) return;
            NSMutableData *data = [NSMutableData dataWithBytes:bytes + pos length:(NSUInteger)payloadLength];
            if (masked) {
                uint8_t *p = [data mutableBytes];
                uint64_t i;
                for (i = 0; i < payloadLength; i++)
                    p[i] ^= mask[i & 3];
            }
            [_readBuffer replaceBytesInRange:NSMakeRange(0, pos + (NSUInteger)payloadLength) withBytes:NULL length:0];
            payload = [data copy];
        }
        [self _handleFrameOpcode:opcode fin:fin payload:payload];
        [payload release];
        if (_closed)
            return;
    }
}

- (void)_handleFrameOpcode:(int)opcode fin:(BOOL)fin payload:(NSData *)payload
{
    switch (opcode) {
        case 9:
            [self _sendFrameOpcode:10 payload:payload completion:nil];
            break;
        case 10: {
            id handler = nil;
            @synchronized(self) {
                if ([_pongHandlers count] > 0) {
                    handler = [[_pongHandlers objectAtIndex:0] retain];
                    [_pongHandlers removeObjectAtIndex:0];
                }
            }
            if (handler != nil) {
                [self _onDelegateQueue:^{ ((void (^)(NSError *))handler)(nil); }];
                [handler release];
            }
            break;
        }
        case 8: {
            NSInteger code = NSURLSessionWebSocketCloseCodeInvalid;
            NSData *reason = nil;
            if ([payload length] >= 2) {
                const uint8_t *b = [payload bytes];
                code = (b[0] << 8) | b[1];
                if ([payload length] > 2)
                    reason = [payload subdataWithRange:NSMakeRange(2, [payload length] - 2)];
            }
            @synchronized(self) {
                if (_closed) return;
                _closed = YES;
                _closeCode = code;
                _closeReason = [reason copy];
            }
            [self _sendFrameOpcode:8 payload:payload completion:nil];
            [self _failPendingWithError:[NSError errorWithDomain:NSPOSIXErrorDomain code:ENOTCONN userInfo:nil]];
            [self _deliverClose];
            [self _finishWithError:nil];
            [_streamTask cancel];
            break;
        }
        case 1: case 2: case 0: {
            BOOL tooBig = NO;
            @synchronized(self) {
                if (opcode != 0)
                    _messageOpcode = opcode;
                [_messageBuffer appendData:payload];
                tooBig = [ _messageBuffer length] > (NSUInteger)_maximumMessageSize;
            }
            if (tooBig) {
                [self _failWithError:[NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorDataLengthExceedsMaximum userInfo:nil]];
                return;
            }
            if (fin)
                [self _completeMessage];
            break;
        }
        default:
            break;
    }
}

- (void)_completeMessage
{
    NSData *payload;
    NSInteger opcode;
    @synchronized(self) {
        payload = [_messageBuffer copy];
        opcode = _messageOpcode;
        [_messageBuffer setLength:0];
        _messageOpcode = 0;
    }
    NSURLSessionWebSocketMessage *message;
    if (opcode == 1) {
        NSString *text = [[[NSString alloc] initWithData:payload encoding:NSUTF8StringEncoding] autorelease];
        message = [[[NSURLSessionWebSocketMessage alloc] initWithString:text] autorelease];
    } else {
        message = [[[NSURLSessionWebSocketMessage alloc] initWithData:payload] autorelease];
    }
    [payload release];
    id handler = nil;
    @synchronized(self) {
        if ([_receiveHandlers count] > 0) {
            handler = [[_receiveHandlers objectAtIndex:0] retain];
            [_receiveHandlers removeObjectAtIndex:0];
        } else {
            [_completedMessages addObject:message];
        }
    }
    if (handler != nil) {
        [self _onDelegateQueue:^{ ((void (^)(NSURLSessionWebSocketMessage *, NSError *))handler)(message, nil); }];
        [handler release];
    }
}

- (void)_sendFrameOpcode:(int)opcode payload:(NSData *)payload completion:(void (^)(NSError *))completion
{
    if (_streamTask == nil) {
        if (completion != nil)
            [self _onDelegateQueue:^{ completion([NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorCancelled userInfo:nil]); }];
        return;
    }
    NSMutableData *frame = [NSMutableData data];
    uint8_t first = (uint8_t)(0x80 | (opcode & 0x0f));
    [frame appendBytes:&first length:1];
    NSUInteger length = [payload length];
    if (length < 126) {
        uint8_t second = (uint8_t)(0x80 | length);
        [frame appendBytes:&second length:1];
    } else if (length <= 65535) {
        uint8_t second = 0x80 | 126, ext[2] = { (uint8_t)(length >> 8), (uint8_t)length };
        [frame appendBytes:&second length:1];
        [frame appendBytes:ext length:2];
    } else {
        uint8_t second = 0x80 | 127, ext[8];
        int i;
        for (i = 0; i < 8; i++)
            ext[i] = (uint8_t)(length >> (8 * (7 - i)));
        [frame appendBytes:&second length:1];
        [frame appendBytes:ext length:8];
    }
    uint8_t mask[4];
    arc4random_buf(mask, sizeof mask);
    [frame appendBytes:mask length:4];
    const uint8_t *bytes = [payload bytes];
    NSUInteger i;
    for (i = 0; i < length; i++) {
        uint8_t c = bytes[i] ^ mask[i & 3];
        [frame appendBytes:&c length:1];
    }
    [_streamTask writeData:frame timeout:30 completionHandler:^(NSError *error) {
        if (completion != nil)
            [self _onDelegateQueue:^{ completion(error); }];
    }];
}

- (void)_deliverOpen
{
    id delegate = [self _effectiveDelegate];
    if ([delegate respondsToSelector:@selector(URLSession:webSocketTask:didOpenWithProtocol:)])
        [self _onDelegateQueue:^{ [delegate URLSession:_session webSocketTask:self didOpenWithProtocol:_negotiatedProtocol]; }];
}

- (void)_deliverClose
{
    NSInteger code;
    NSData *reason;
    @synchronized(self) {
        code = _closeCode;
        reason = [[_closeReason retain] autorelease];
    }
    id delegate = [self _effectiveDelegate];
    if ([delegate respondsToSelector:@selector(URLSession:webSocketTask:didCloseWithCode:reason:)])
        [self _onDelegateQueue:^{ [delegate URLSession:_session webSocketTask:self didCloseWithCode:code reason:reason]; }];
}

- (void)_failPendingWithError:(NSError *)error
{
    NSArray *handlers;
    @synchronized(self) {
        handlers = [[_receiveHandlers copy] autorelease];
        [_receiveHandlers removeAllObjects];
    }
    for (id handler in handlers)
        [self _onDelegateQueue:^{ ((void (^)(NSURLSessionWebSocketMessage *, NSError *))handler)(nil, error); }];
}

- (void)_failWithError:(NSError *)error
{
    @synchronized(self) {
        if (_closed || _finished)
            return;
        _closed = YES;
    }
    [self _failPendingWithError:error];
    [self _finishWithError:error];
    [_streamTask cancel];
}

- (void)sendMessage:(NSURLSessionWebSocketMessage *)message completionHandler:(void (^)(NSError *))completionHandler
{
    NSData *payload = nil;
    int opcode = 2;
    if ([message type] == NSURLSessionWebSocketMessageTypeString) {
        opcode = 1;
        payload = [[message string] dataUsingEncoding:NSUTF8StringEncoding];
    } else {
        payload = [message data];
    }
    [self _sendFrameOpcode:opcode payload:payload completion:completionHandler];
}

- (void)receiveMessageWithCompletionHandler:(void (^)(NSURLSessionWebSocketMessage *, NSError *))completionHandler
{
    NSURLSessionWebSocketMessage *ready = nil;
    @synchronized(self) {
        if ([_completedMessages count] > 0) {
            ready = [[_completedMessages objectAtIndex:0] retain];
            [_completedMessages removeObjectAtIndex:0];
        } else if (completionHandler != nil) {
            id handler = (id)Block_copy((void *)completionHandler);
            [_receiveHandlers addObject:handler];
            Block_release((void *)handler);
        }
    }
    if (ready != nil) {
        if (completionHandler != nil)
            [self _onDelegateQueue:^{ completionHandler(ready, nil); }];
        [ready release];
    }
}

- (void)sendPingWithPongReceiveHandler:(void (^)(NSError *))pongReceiveHandler
{
    if (pongReceiveHandler != nil) {
        id handler = (id)Block_copy((void *)pongReceiveHandler);
        @synchronized(self) { [_pongHandlers addObject:handler]; }
        Block_release((void *)handler);
    }
    [self _sendFrameOpcode:9 payload:[NSData data] completion:nil];
}

- (void)cancelWithCloseCode:(NSURLSessionWebSocketCloseCode)closeCode reason:(NSData *)reason
{
    @synchronized(self) {
        if (_closed || _finished)
            return;
        _closed = YES;
        _closeCode = closeCode;
        _closeReason = [reason copy];
    }
    NSMutableData *payload = [NSMutableData data];
    uint8_t code[2] = { (uint8_t)(closeCode >> 8), (uint8_t)closeCode };
    [payload appendBytes:code length:2];
    if (reason != nil)
        [payload appendData:reason];
    [self _sendFrameOpcode:8 payload:payload completion:nil];
    [self _failPendingWithError:[NSError errorWithDomain:NSPOSIXErrorDomain code:ENOTCONN userInfo:nil]];
    [self _deliverClose];
    [self _finishWithError:nil];
    [_streamTask cancel];
}

- (NSInteger)maximumMessageSize { return _maximumMessageSize; }
- (void)setMaximumMessageSize:(NSInteger)value { _maximumMessageSize = value; }
- (NSURLSessionWebSocketCloseCode)closeCode { return _closeCode; }
- (NSData *)closeReason { return _closeReason; }

@end
