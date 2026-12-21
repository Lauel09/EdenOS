/* SPDX-License-Identifier: MPL-2.0 */
/* EdenOS NSURLSession — libcurl curl_multi + libdispatch HTTP/1.1/2/3 engine,
 * RFC 6265 Cookie / Keychain Credential / RFC 9111 Cache / Proxy+PAC integration,
 * and Network.framework (nw_connection / nw_protocol_ws) StreamTask & WebSocketTask. */

#import <Foundation/NSURLSession.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSCachedURLResponse.h>
#import <Foundation/NSCharacterSet.h>
#import <Foundation/NSData.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSDateInterval.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSError.h>
#import <Foundation/NSFileManager.h>
#import <Foundation/NSHTTPCookie.h>
#import <Foundation/NSHTTPCookieStorage.h>
#import <Foundation/NSHTTPURLResponse.h>
#import <Foundation/NSLock.h>
#import <Foundation/NSNetServices.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSOperation.h>
#import <Foundation/NSPathUtilities.h>
#import <Foundation/NSProgress.h>
#import <Foundation/NSString.h>
#import <Foundation/NSURL.h>
#import <Foundation/NSURLAuthenticationChallenge.h>
#import <Foundation/NSURLCache.h>
#import <Foundation/NSURLCredential.h>
#import <Foundation/NSURLCredentialStorage.h>
#import <Foundation/NSURLError.h>
#import <Foundation/NSURLProtectionSpace.h>
#import <Foundation/NSURLRequest.h>
#import <Foundation/NSMutableURLRequest.h>
#ifndef NSURLCredentialPersistenceNone
enum { NSURLCredentialPersistenceNone = 0, NSURLCredentialPersistenceForSession = 1, NSURLCredentialPersistencePermanent = 2, NSURLCredentialPersistenceSynchronizable = 3 };
#endif
#import <Foundation/NSURLResponse.h>
#import <Foundation/NSUUID.h>

#import <CoreFoundation/CoreFoundation.h>
#import <CFNetwork/CFNetwork.h>
#import <Network/Network.h>
#import <Security/Security.h>
#import <dispatch/dispatch.h>
#import <curl/curl.h>
#import <openssl/ssl.h>
#import <openssl/x509.h>
#import <pthread.h>
#import <stdlib.h>
#import <string.h>
#import <strings.h>

extern NSString * const NSURLAuthenticationMethodDefault;
extern NSString * const NSURLAuthenticationMethodHTTPBasic;
extern NSString * const NSURLAuthenticationMethodHTTPDigest;
extern NSString * const NSURLAuthenticationMethodServerTrust;

const int64_t NSURLSessionTransferSizeUnknown = -1;
const float NSURLSessionTaskPriorityDefault = 0.5f;
const float NSURLSessionTaskPriorityLow = 0.0f;
const float NSURLSessionTaskPriorityHigh = 1.0f;

@interface NSHTTPURLResponse (EdenPrivate)
- (id)initWithURL:(NSURL *)url statusCode:(NSInteger)statusCode headers:(NSDictionary *)headers;
@end

@interface NSURLSessionTaskTransactionMetrics (EdenPrivate)
- (void)_setRequest:(NSURLRequest *)r;
- (void)_setResponse:(NSURLResponse *)r;
- (void)_setFetchStartDate:(NSDate *)d;
- (void)_setResponseEndDate:(NSDate *)d;
- (void)_setNetworkProtocolName:(NSString *)n;
- (void)_setProxyConnection:(BOOL)p;
- (void)_setReusedConnection:(BOOL)r;
- (void)_setResourceFetchType:(NSURLSessionTaskMetricsResourceFetchType)t;
- (void)_setCountOfResponseBodyBytesReceived:(int64_t)c;
@end

@interface NSURLSessionTaskMetrics (EdenPrivate)
- (void)_setTransactionMetrics:(NSArray *)v;
- (void)_setTaskInterval:(NSDateInterval *)v;
- (void)_setRedirectCount:(NSUInteger)v;
@end

enum {
    kEdenTaskKindData = 0,
    kEdenTaskKindUpload = 1,
    kEdenTaskKindDownload = 2,
    kEdenTaskKindStream = 3,
    kEdenTaskKindWebSocket = 4,
};

static pthread_once_t g_urlsession_curl_once = PTHREAD_ONCE_INIT;
static void _eden_urlsession_curl_init(void) {
    curl_global_init(CURL_GLOBAL_DEFAULT);
}

static NSString *_eden_ci_header(NSDictionary *headers, NSString *name) {
    if (!headers || !name) return nil;
    for (id k in headers) {
        if ([k isKindOfClass:[NSString class]] &&
            [(NSString *)k caseInsensitiveCompare:name] == NSOrderedSame) {
            id v = [headers objectForKey:k];
            return [v isKindOfClass:[NSString class]] ? (NSString *)v : [v description];
        }
    }
    return nil;
}

static NSInteger _eden_curl_err_to_nsurl(CURLcode code) {
    switch (code) {
        case CURLE_COULDNT_RESOLVE_HOST: return NSURLErrorCannotFindHost;
        case CURLE_COULDNT_CONNECT: return NSURLErrorCannotConnectToHost;
        case CURLE_OPERATION_TIMEDOUT: return NSURLErrorTimedOut;
        case CURLE_ABORTED_BY_CALLBACK: return NSURLErrorCancelled;
        case CURLE_PEER_FAILED_VERIFICATION:
        case CURLE_SSL_CERTPROBLEM:
        case CURLE_SSL_CACERT_BADFILE:
        case CURLE_SSL_CONNECT_ERROR: return NSURLErrorServerCertificateUntrusted;
        case CURLE_TOO_MANY_REDIRECTS: return NSURLErrorHTTPTooManyRedirects;
        default: return NSURLErrorUnknown;
    }
}

/* ============================================================================
 * NSURLSessionConfiguration
 * ============================================================================ */

@implementation NSURLSessionConfiguration

@synthesize identifier = _identifier;
@synthesize requestCachePolicy = _requestCachePolicy;
@synthesize timeoutIntervalForRequest = _timeoutIntervalForRequest;
@synthesize timeoutIntervalForResource = _timeoutIntervalForResource;
@synthesize networkServiceType = _networkServiceType;
@synthesize allowsCellularAccess = _allowsCellularAccess;
@synthesize allowsExpensiveNetworkAccess = _allowsExpensiveNetworkAccess;
@synthesize allowsConstrainedNetworkAccess = _allowsConstrainedNetworkAccess;
@synthesize waitsForConnectivity = _waitsForConnectivity;
@synthesize discretionary = _discretionary;
@synthesize sharedContainerIdentifier = _sharedContainerIdentifier;
@synthesize sessionSendsLaunchEvents = _sessionSendsLaunchEvents;
@synthesize connectionProxyDictionary = _connectionProxyDictionary;
@synthesize HTTPShouldUsePipelining = _HTTPShouldUsePipelining;
@synthesize HTTPShouldSetCookies = _HTTPShouldSetCookies;
@synthesize HTTPCookieAcceptPolicy = _HTTPCookieAcceptPolicy;
@synthesize HTTPAdditionalHeaders = _HTTPAdditionalHeaders;
@synthesize HTTPMaximumConnectionsPerHost = _HTTPMaximumConnectionsPerHost;
@synthesize HTTPCookieStorage = _HTTPCookieStorage;
@synthesize URLCredentialStorage = _URLCredentialStorage;
@synthesize URLCache = _URLCache;
@synthesize protocolClasses = _protocolClasses;

- (instancetype)init {
    if ((self = [super init])) {
        _requestCachePolicy = NSURLRequestUseProtocolCachePolicy;
        _timeoutIntervalForRequest = 60.0;
        _timeoutIntervalForResource = 7.0 * 86400.0;
        _allowsCellularAccess = YES;
        _allowsExpensiveNetworkAccess = YES;
        _allowsConstrainedNetworkAccess = YES;
        _HTTPShouldSetCookies = YES;
        _HTTPCookieAcceptPolicy = NSHTTPCookieAcceptPolicyAlways;
        _HTTPMaximumConnectionsPerHost = 6;
    }
    return self;
}

- (void)dealloc {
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

+ (NSURLSessionConfiguration *)defaultSessionConfiguration {
    NSURLSessionConfiguration *cfg = [[[NSURLSessionConfiguration alloc] init] autorelease];
    cfg.HTTPCookieStorage = [NSHTTPCookieStorage sharedHTTPCookieStorage];
    cfg.URLCredentialStorage = [NSURLCredentialStorage sharedCredentialStorage];
    cfg.URLCache = [NSURLCache sharedURLCache];
    cfg.HTTPMaximumConnectionsPerHost = 6;
    return cfg;
}

+ (NSURLSessionConfiguration *)ephemeralSessionConfiguration {
    NSURLSessionConfiguration *cfg = [[[NSURLSessionConfiguration alloc] init] autorelease];
    cfg.HTTPCookieStorage = nil;
    cfg.URLCredentialStorage = nil;
    cfg.URLCache = nil;
    cfg.HTTPMaximumConnectionsPerHost = 6;
    return cfg;
}

+ (NSURLSessionConfiguration *)backgroundSessionConfigurationWithIdentifier:(NSString *)identifier {
    NSURLSessionConfiguration *cfg = [self defaultSessionConfiguration];
    cfg->_identifier = [identifier copy];
    return cfg;
}

- (id)copyWithZone:(NSZone *)zone {
    NSURLSessionConfiguration *c = [[NSURLSessionConfiguration allocWithZone:zone] init];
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

@end

/* ============================================================================
 * Internal libcurl per-task transfer state
 * ============================================================================ */

@interface _EdenCurlTransfer : NSObject {
@public
    NSURLSessionTask *_task;
    NSURLSession *_session;
    CURL *_easy;
    struct curl_slist *_reqHeaders;
    NSData *_uploadBody;
    NSInteger _statusCode;
    NSMutableDictionary *_respHeaders;
    NSMutableArray *_setCookieLines;
    NSMutableData *_bodyData;
    NSString *_downloadPath;
    FILE *_downloadFP;
    NSCachedURLResponse *_conditionalCached;
    NSUInteger _redirectCount;
    NSUInteger _authAttempts;
    BOOL _triedStoredCred;
    BOOL _usedProxy;
    BOOL _cancelled;
    BOOL _tlsRejected;
    NSDate *_startDate;
    char _errBuf[CURL_ERROR_SIZE];
}
@end

@implementation _EdenCurlTransfer
- (instancetype)init {
    if ((self = [super init])) {
        _respHeaders = [[NSMutableDictionary alloc] init];
        _setCookieLines = [[NSMutableArray alloc] init];
        _bodyData = [[NSMutableData alloc] init];
        _startDate = [[NSDate date] retain];
    }
    return self;
}
- (void)dealloc {
    if (_downloadFP) { fclose(_downloadFP); _downloadFP = NULL; }
    if (_reqHeaders) { curl_slist_free_all(_reqHeaders); _reqHeaders = NULL; }
    if (_easy) { curl_easy_cleanup(_easy); _easy = NULL; }
    [_uploadBody release];
    [_respHeaders release];
    [_setCookieLines release];
    [_bodyData release];
    [_downloadPath release];
    [_conditionalCached release];
    [_startDate release];
    [super dealloc];
}
@end

/* Socket watcher entry for curl_multi + libdispatch */
typedef struct _eden_sock_entry {
    curl_socket_t fd;
    dispatch_source_t read_src;
    dispatch_source_t write_src;
    BOOL read_resumed;
    BOOL write_resumed;
    struct _eden_sock_entry *next;
} _eden_sock_entry_t;

@interface NSURLSession (EdenMultiInternal)
- (void)_enqueueDelegateBlock:(void (^)(void))block;
- (void)_startCurlTask:(NSURLSessionTask *)task request:(NSURLRequest *)req uploadData:(NSData *)uploadData;
- (void)_cancelCurlTask:(NSURLSessionTask *)task;
- (void)_taskFinished:(NSURLSessionTask *)task;
- (BOOL)_evaluateServerTrustChallenge:(SecTrustRef)trust host:(NSString *)host port:(int)port task:(NSURLSessionTask *)task;
- (void)_requestAuthChallenge:(NSURLProtectionSpace *)space task:(NSURLSessionTask *)task
            completionHandler:(void (^)(NSURLSessionAuthChallengeDisposition, NSURLCredential *))handler;
@end

@interface NSURLSessionTask (EdenInternal)
- (instancetype)_initWithSession:(NSURLSession *)session identifier:(NSUInteger)ident request:(NSURLRequest *)request kind:(NSInteger)kind completionHandler:(id)handler;
- (void)_setCurlTransfer:(_EdenCurlTransfer *)xfer;
- (_EdenCurlTransfer *)_curlTransfer;
- (void)_setUploadData:(NSData *)data;
- (NSData *)_uploadData;
- (NSInteger)_kind;
- (void)_addBytesReceived:(int64_t)n;
- (void)_setExpectedBytesToSend:(int64_t)n;
- (void)_setCurrentRequest:(NSURLRequest *)req;
- (void)_completeWithData:(NSData *)data downloadURL:(NSURL *)downloadURL response:(NSURLResponse *)response error:(NSError *)error metrics:(NSURLSessionTaskMetrics *)metrics;
@end

/* ============================================================================
 * NSURLSessionTask & Data/Upload/Download Subclasses
 * ============================================================================ */

@implementation NSURLSessionTask {
    _EdenCurlTransfer *_curlTransfer;
    NSData *_uploadData;
}

@synthesize taskIdentifier = _taskIdentifier;
@synthesize originalRequest = _originalRequest;
@synthesize currentRequest = _currentRequest;
@synthesize response = _response;
@synthesize delegate = _delegate;
@synthesize progress = _progress;
@synthesize earliestBeginDate = _earliestBeginDate;
@synthesize countOfBytesClientExpectsToSend = _countOfBytesClientExpectsToSend;
@synthesize countOfBytesClientExpectsToReceive = _countOfBytesClientExpectsToReceive;
@synthesize countOfBytesSent = _countOfBytesSent;
@synthesize countOfBytesReceived = _countOfBytesReceived;
@synthesize countOfBytesExpectedToSend = _countOfBytesExpectedToSend;
@synthesize countOfBytesExpectedToReceive = _countOfBytesExpectedToReceive;
@synthesize taskDescription = _taskDescription;
@synthesize state = _state;
@synthesize error = _error;
@synthesize priority = _priority;
@synthesize prefersIncrementalDelivery = _prefersIncrementalDelivery;

- (instancetype)_initWithSession:(NSURLSession *)session identifier:(NSUInteger)ident request:(NSURLRequest *)request kind:(NSInteger)kind completionHandler:(id)handler {
    if ((self = [super init])) {
        _session = [session retain];
        _taskIdentifier = ident;
        _originalRequest = [request copy];
        _currentRequest = [request copy];
        _kind = kind;
        _state = NSURLSessionTaskStateSuspended;
        _suspendCount = 1;
        _priority = NSURLSessionTaskPriorityDefault;
        _countOfBytesExpectedToSend = NSURLSessionTransferSizeUnknown;
        _countOfBytesExpectedToReceive = NSURLSessionTransferSizeUnknown;
        _completionHandler = [handler copy];
        _receivedData = [[NSMutableData alloc] init];
        _progress = [[NSProgress alloc] init];
    }
    return self;
}

- (void)dealloc {
    [_session release];
    [_originalRequest release];
    [_currentRequest release];
    [_response release];
    [_error release];
    [_delegate release];
    [_progress release];
    [_earliestBeginDate release];
    [_taskDescription release];
    [_receivedData release];
    [_completionHandler release];
    [_downloadLocation release];
    [_taskMetrics release];
    [_transactionMetrics release];
    [_curlTransfer release];
    [_uploadData release];
    [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone { return [self retain]; }
- (void)_setCurlTransfer:(_EdenCurlTransfer *)xfer { [_curlTransfer release]; _curlTransfer = [xfer retain]; }
- (_EdenCurlTransfer *)_curlTransfer { return _curlTransfer; }
- (void)_setUploadData:(NSData *)data { [_uploadData release]; _uploadData = [data copy]; }
- (NSData *)_uploadData { return _uploadData; }
- (NSInteger)_kind { return _kind; }
- (void)_addBytesReceived:(int64_t)n { _countOfBytesReceived += n; }
- (void)_setExpectedBytesToSend:(int64_t)n { _countOfBytesExpectedToSend = n; }
- (void)_setCurrentRequest:(NSURLRequest *)req { [_currentRequest release]; _currentRequest = [req copy]; }

- (void)suspend {
    @synchronized(self) {
        if (_state == NSURLSessionTaskStateCompleted || _state == NSURLSessionTaskStateCanceling) return;
        _suspendCount++;
        _state = NSURLSessionTaskStateSuspended;
    }
}

- (void)resume {
    BOOL shouldStart = NO;
    @synchronized(self) {
        if (_finished || _state == NSURLSessionTaskStateCompleted || _state == NSURLSessionTaskStateCanceling) return;
        if (_suspendCount > 0) _suspendCount--;
        if (_suspendCount == 0 && _state != NSURLSessionTaskStateRunning) {
            _state = NSURLSessionTaskStateRunning;
            shouldStart = YES;
        }
    }
    if (shouldStart) {
        [_session _startCurlTask:self request:_currentRequest uploadData:_uploadData];
    }
}

- (void)cancel {
    BOOL shouldCancel = NO;
    @synchronized(self) {
        if (_finished || _state == NSURLSessionTaskStateCompleted || _state == NSURLSessionTaskStateCanceling) return;
        _state = NSURLSessionTaskStateCanceling;
        shouldCancel = YES;
    }
    if (shouldCancel) {
        [_session _cancelCurlTask:self];
    }
}

- (void)_completeWithData:(NSData *)data downloadURL:(NSURL *)downloadURL response:(NSURLResponse *)response error:(NSError *)error metrics:(NSURLSessionTaskMetrics *)metrics {
    id handler = nil;
    NSURLSession *sess = nil;
    @synchronized(self) {
        if (_finished) return;
        _finished = YES;
        _state = NSURLSessionTaskStateCompleted;
        if (response) { [_response release]; _response = [response retain]; }
        if (error) { [_error release]; _error = [error retain]; }
        if (downloadURL) { [_downloadLocation release]; _downloadLocation = [downloadURL retain]; }
        if (metrics) { [_taskMetrics release]; _taskMetrics = [metrics retain]; }
        handler = [_completionHandler retain];
        [_completionHandler release];
        _completionHandler = nil;
        sess = [_session retain];
    }

    id del = _delegate ? _delegate : [sess delegate];
    [sess _enqueueDelegateBlock:^{
        if (metrics && [del respondsToSelector:@selector(URLSession:task:didFinishCollectingMetrics:)]) {
            [del URLSession:sess task:self didFinishCollectingMetrics:metrics];
        }
        if (handler) {
            if (_kind == kEdenTaskKindDownload) {
                void (^dh)(NSURL *, NSURLResponse *, NSError *) = handler;
                dh(downloadURL, response, error);
            } else {
                void (^ch)(NSData *, NSURLResponse *, NSError *) = handler;
                ch(data, response, error);
            }
        } else {
            if (!error) {
                if (_kind == kEdenTaskKindDownload && downloadURL &&
                    [del respondsToSelector:@selector(URLSession:downloadTask:didFinishDownloadingToURL:)]) {
                    [del URLSession:sess downloadTask:(NSURLSessionDownloadTask *)self didFinishDownloadingToURL:downloadURL];
                } else if ((_kind == kEdenTaskKindData || _kind == kEdenTaskKindUpload)) {
                    if (response && [del respondsToSelector:@selector(URLSession:dataTask:didReceiveResponse:completionHandler:)]) {
                        [del URLSession:sess dataTask:(NSURLSessionDataTask *)self didReceiveResponse:response completionHandler:^(NSURLSessionResponseDisposition disp) { (void)disp; }];
                    }
                    if (data && [data length] > 0 && [del respondsToSelector:@selector(URLSession:dataTask:didReceiveData:)]) {
                        [del URLSession:sess dataTask:(NSURLSessionDataTask *)self didReceiveData:data];
                    }
                }
            }
            if ([del respondsToSelector:@selector(URLSession:task:didCompleteWithError:)]) {
                [del URLSession:sess task:self didCompleteWithError:error];
            }
        }
        [handler release];
        [sess _taskFinished:self];
        [sess release];
    }];
}

@end

@implementation NSURLSessionDataTask
@end

@implementation NSURLSessionUploadTask
- (void)cancelByProducingResumeData:(void (^)(NSData *resumeData))completionHandler {
    [self cancel];
    if (completionHandler) completionHandler(nil);
}
@end

@implementation NSURLSessionDownloadTask
- (void)cancelByProducingResumeData:(void (^)(NSData *resumeData))completionHandler {
    [self cancel];
    if (completionHandler) completionHandler(nil);
}
@end

/* ============================================================================
 * NSURLSessionStreamTask (Network.framework nw_connection)
 * ============================================================================ */

@implementation NSURLSessionStreamTask {
    nw_connection_t _nwConn;
    dispatch_queue_t _nwQueue;
    NSNetService *_netService;
    BOOL _nwStarted;
    BOOL _nwCancelled;
    NSMutableArray *_pendingOps;
}

- (instancetype)_initStreamWithSession:(NSURLSession *)session identifier:(NSUInteger)ident host:(NSString *)host port:(NSInteger)port netService:(NSNetService *)service {
    if ((self = [super _initWithSession:session identifier:ident request:nil kind:kEdenTaskKindStream completionHandler:nil])) {
        _streamHost = [host copy];
        _streamPort = port;
        _netService = [service retain];
        _streamFD = -1;
        _streamLock = [[NSLock alloc] init];
        _nwQueue = dispatch_queue_create("com.edenos.urlsession.stream", DISPATCH_QUEUE_SERIAL);
        _pendingOps = [[NSMutableArray alloc] init];
    }
    return self;
}

- (void)dealloc {
    if (_nwConn) {
        nw_connection_cancel(_nwConn);
        nw_release(_nwConn);
        _nwConn = NULL;
    }
    if (_nwQueue) { dispatch_release(_nwQueue); _nwQueue = NULL; }
    [_streamHost release];
    [_netService release];
    [_streamLock release];
    [_pendingOps release];
    [super dealloc];
}

- (void)_ensureConnection {
    if (_nwStarted || _nwCancelled) return;
    _nwStarted = YES;

    nw_endpoint_t ep = NULL;
    if (_netService) {
        NSString *h = [_netService hostName];
        NSInteger p = [_netService port];
        if (h && [h length] > 0 && p > 0) {
            char pbuf[16];
            snprintf(pbuf, sizeof(pbuf), "%ld", (long)p);
            ep = nw_endpoint_create_host([h UTF8String], pbuf);
        } else {
            const char *n = [[_netService name] UTF8String];
            const char *t = [[_netService type] UTF8String];
            const char *d = [[_netService domain] UTF8String];
            ep = nw_endpoint_create_bonjour_service(n ? n : "", t ? t : "_tcp", d && d[0] ? d : "local.");
        }
    } else if (_streamHost) {
        char pbuf[16];
        snprintf(pbuf, sizeof(pbuf), "%ld", (long)_streamPort);
        ep = nw_endpoint_create_host([_streamHost UTF8String], pbuf);
    }
    if (!ep) return;

    nw_parameters_t params = NULL;
    if (_streamSecureFromStart) {
        NSURLSession *sess = _session;
        NSURLSessionStreamTask *selfTask = self;
        NSString *hostCopy = [_streamHost copy];
        int portVal = (int)_streamPort;
        params = nw_parameters_create_secure_tcp(^(nw_protocol_options_t tls_opts) {
            sec_protocol_options_t sec_opts = nw_tls_copy_sec_protocol_options(tls_opts);
            if (sec_opts) {
                if (hostCopy) sec_protocol_options_set_tls_server_name(sec_opts, [hostCopy UTF8String]);
                sec_protocol_options_set_verify_block(sec_opts, ^(sec_protocol_metadata_t meta, sec_trust_t trust, sec_protocol_verify_complete_t complete) {
                    (void)meta;
                    SecTrustRef st = sec_trust_copy_ref(trust);
                    BOOL ok = [sess _evaluateServerTrustChallenge:st host:hostCopy port:portVal task:selfTask];
                    if (st) CFRelease(st);
                    complete(ok);
                }, _nwQueue);
                nw_release(sec_opts);
            }
        }, NW_PARAMETERS_DEFAULT_CONFIGURATION);
        [hostCopy release];
    } else {
        params = nw_parameters_create_secure_tcp(NW_PARAMETERS_DISABLE_PROTOCOL, NW_PARAMETERS_DEFAULT_CONFIGURATION);
    }

    _nwConn = nw_connection_create(ep, params);
    nw_release(ep);
    nw_release(params);
    if (!_nwConn) return;

    nw_connection_set_queue(_nwConn, _nwQueue);
    nw_connection_set_state_changed_handler(_nwConn, ^(nw_connection_state_t st, nw_error_t err) {
        (void)err;
        if (st == nw_connection_state_ready) {
            _streamConnected = YES;
        } else if (st == nw_connection_state_failed || st == nw_connection_state_cancelled) {
            _streamConnected = NO;
        }
    });
    nw_connection_start(_nwConn);
}

- (void)resume {
    @synchronized(self) {
        if (_state == NSURLSessionTaskStateCompleted || _state == NSURLSessionTaskStateCanceling) return;
        _suspendCount = 0;
        _state = NSURLSessionTaskStateRunning;
    }
    dispatch_async(_nwQueue, ^{
        [self _ensureConnection];
    });
}

- (void)startSecureConnection {
    _streamSecureFromStart = YES;
}

- (void)stopSecureConnection {
    _streamSecureFromStart = NO;
}

- (void)readDataOfMinLength:(NSUInteger)minBytes maxLength:(NSUInteger)maxBytes timeout:(NSTimeInterval)timeout completionHandler:(void (^)(NSData *data, BOOL atEOF, NSError *error))completionHandler {
    (void)timeout;
    void (^cb)(NSData *, BOOL, NSError *) = [completionHandler copy];
    dispatch_async(_nwQueue, ^{
        [self _ensureConnection];
        if (!_nwConn || _nwCancelled) {
            NSError *e = [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorCancelled userInfo:nil];
            [_session _enqueueDelegateBlock:^{ if (cb) cb(nil, YES, e); [cb release]; }];
            return;
        }
        uint32_t mn = (uint32_t)(minBytes > 0 ? minBytes : 1);
        uint32_t mx = (uint32_t)(maxBytes >= mn ? maxBytes : mn);
        nw_connection_receive(_nwConn, mn, mx, ^(dispatch_data_t content, nw_content_context_t context, bool is_complete, nw_error_t err) {
            (void)context;
            NSData *nsData = nil;
            if (content) {
                NSMutableData *md = [NSMutableData data];
                dispatch_data_apply(content, ^bool(dispatch_data_t region, size_t offset, const void *buffer, size_t size) {
                    (void)region; (void)offset;
                    [md appendBytes:buffer length:size];
                    return true;
                });
                nsData = md;
            }
            NSError *nsErr = err ? [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorNetworkConnectionLost userInfo:nil] : nil;
            [_session _enqueueDelegateBlock:^{
                if (cb) cb(nsData, is_complete ? YES : NO, nsErr);
                [cb release];
            }];
        });
    });
}

- (void)writeData:(NSData *)data timeout:(NSTimeInterval)timeout completionHandler:(void (^)(NSError *error))completionHandler {
    (void)timeout;
    NSData *payload = [data copy];
    void (^cb)(NSError *) = [completionHandler copy];
    dispatch_async(_nwQueue, ^{
        [self _ensureConnection];
        if (!_nwConn || _nwCancelled) {
            NSError *e = [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorCancelled userInfo:nil];
            [_session _enqueueDelegateBlock:^{ if (cb) cb(e); [cb release]; }];
            [payload release];
            return;
        }
        dispatch_data_t ddata = dispatch_data_create([payload bytes], [payload length], _nwQueue, DISPATCH_DATA_DESTRUCTOR_DEFAULT);
        [payload release];
        nw_connection_send(_nwConn, ddata, NW_CONNECTION_DEFAULT_MESSAGE_CONTEXT, true, ^(nw_error_t err) {
            NSError *nsErr = err ? [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorNetworkConnectionLost userInfo:nil] : nil;
            [_session _enqueueDelegateBlock:^{
                if (cb) cb(nsErr);
                [cb release];
            }];
        });
        dispatch_release(ddata);
    });
}

- (void)closeRead { _streamReadClosed = YES; }
- (void)closeWrite { _streamWriteClosed = YES; }
- (void)captureStreams {}

- (void)cancel {
    @synchronized(self) {
        if (_state == NSURLSessionTaskStateCompleted) return;
        _state = NSURLSessionTaskStateCompleted;
        _finished = YES;
    }
    dispatch_async(_nwQueue, ^{
        _nwCancelled = YES;
        if (_nwConn) {
            nw_connection_cancel(_nwConn);
        }
    });
    [_session _taskFinished:self];
}

@end

/* ============================================================================
 * NSURLSessionWebSocketMessage & NSURLSessionWebSocketTask (nw_protocol_ws)
 * ============================================================================ */

@implementation NSURLSessionWebSocketMessage
@synthesize type = _type;
@synthesize data = _data;
@synthesize string = _string;

- (instancetype)initWithData:(NSData *)data {
    if ((self = [super init])) {
        _type = NSURLSessionWebSocketMessageTypeData;
        _data = [data copy];
    }
    return self;
}

- (instancetype)initWithString:(NSString *)string {
    if ((self = [super init])) {
        _type = NSURLSessionWebSocketMessageTypeString;
        _string = [string copy];
    }
    return self;
}

- (void)dealloc {
    [_data release];
    [_string release];
    [super dealloc];
}
@end

@implementation NSURLSessionWebSocketTask {
    nw_connection_t _wsConn;
    dispatch_queue_t _wsQueue;
    BOOL _wsStarted;
    BOOL _wsCancelled;
}

@synthesize maximumMessageSize = _maximumMessageSize;
@synthesize closeCode = _closeCode;
@synthesize closeReason = _closeReason;

- (instancetype)_initWSWithSession:(NSURLSession *)session identifier:(NSUInteger)ident request:(NSURLRequest *)request protocols:(NSArray *)protocols {
    if ((self = [super _initWithSession:session identifier:ident request:request kind:kEdenTaskKindWebSocket completionHandler:nil])) {
        _requestedProtocols = [protocols copy];
        _maximumMessageSize = 1024 * 1024;
        _wsQueue = dispatch_queue_create("com.edenos.urlsession.ws", DISPATCH_QUEUE_SERIAL);
    }
    return self;
}

- (void)dealloc {
    if (_wsConn) {
        nw_connection_cancel(_wsConn);
        nw_release(_wsConn);
        _wsConn = NULL;
    }
    if (_wsQueue) { dispatch_release(_wsQueue); _wsQueue = NULL; }
    [_requestedProtocols release];
    [_webSocketKey release];
    [_negotiatedProtocol release];
    [_closeReason release];
    [super dealloc];
}

- (void)_ensureWSConnection {
    if (_wsStarted || _wsCancelled) return;
    _wsStarted = YES;

    NSURL *url = [_currentRequest URL];
    if (!url) return;
    NSString *scheme = [[url scheme] lowercaseString];
    BOOL isTLS = ([scheme isEqualToString:@"wss"] || [scheme isEqualToString:@"https"]);
    NSString *host = [url host] ? [url host] : @"127.0.0.1";
    int port = [[url port] intValue];
    if (port <= 0) port = isTLS ? 443 : 80;

    nw_endpoint_t ep = nw_endpoint_create_url([[url absoluteString] UTF8String]);
    if (!ep) {
        char pbuf[16];
        snprintf(pbuf, sizeof(pbuf), "%d", port);
        ep = nw_endpoint_create_host([host UTF8String], pbuf);
    }

    nw_parameters_t params = NULL;
    if (isTLS) {
        NSURLSession *sess = _session;
        NSURLSessionWebSocketTask *selfTask = self;
        NSString *hostCopy = [host copy];
        params = nw_parameters_create_secure_tcp(^(nw_protocol_options_t tls_opts) {
            sec_protocol_options_t sec_opts = nw_tls_copy_sec_protocol_options(tls_opts);
            if (sec_opts) {
                sec_protocol_options_set_tls_server_name(sec_opts, [hostCopy UTF8String]);
                sec_protocol_options_set_verify_block(sec_opts, ^(sec_protocol_metadata_t meta, sec_trust_t trust, sec_protocol_verify_complete_t complete) {
                    (void)meta;
                    SecTrustRef st = sec_trust_copy_ref(trust);
                    BOOL ok = [sess _evaluateServerTrustChallenge:st host:hostCopy port:port task:selfTask];
                    if (st) CFRelease(st);
                    complete(ok);
                }, _wsQueue);
                nw_release(sec_opts);
            }
        }, NW_PARAMETERS_DEFAULT_CONFIGURATION);
        [hostCopy release];
    } else {
        params = nw_parameters_create_secure_tcp(NW_PARAMETERS_DISABLE_PROTOCOL, NW_PARAMETERS_DEFAULT_CONFIGURATION);
    }

    nw_protocol_options_t ws_opts = nw_ws_create_options(nw_ws_version_13);
    nw_ws_options_set_auto_reply_ping(ws_opts, true);
    if (_maximumMessageSize > 0) {
        nw_ws_options_set_maximum_message_size(ws_opts, (size_t)_maximumMessageSize);
    }
    for (NSString *proto in _requestedProtocols) {
        nw_ws_options_add_subprotocol(ws_opts, [proto UTF8String]);
    }

    /* Merge session HTTPAdditionalHeaders + request headers + Cookie jar */
    NSMutableDictionary *merged = [NSMutableDictionary dictionary];
    NSDictionary *sessHdrs = [[_session configuration] HTTPAdditionalHeaders];
    if (sessHdrs) [merged addEntriesFromDictionary:sessHdrs];
    NSDictionary *reqHdrs = [_currentRequest allHTTPHeaderFields];
    if (reqHdrs) [merged addEntriesFromDictionary:reqHdrs];

    if (!_eden_ci_header(merged, @"Cookie") &&
        [[_session configuration] HTTPShouldSetCookies] &&
        [[_session configuration] HTTPCookieStorage]) {
        NSArray *cookies = [[[_session configuration] HTTPCookieStorage] cookiesForURL:url];
        NSDictionary *ch = [NSHTTPCookie requestHeaderFieldsWithCookies:cookies];
        NSString *cval = [ch objectForKey:@"Cookie"];
        if (cval && [cval length] > 0) [merged setObject:cval forKey:@"Cookie"];
    }

    for (NSString *k in merged) {
        NSString *v = [[merged objectForKey:k] description];
        if (k && v) {
            nw_ws_options_add_additional_header(ws_opts, [k UTF8String], [v UTF8String]);
        }
    }

    nw_protocol_stack_t stack = nw_parameters_copy_default_protocol_stack(params);
    nw_protocol_stack_prepend_application_protocol(stack, ws_opts);
    nw_release(stack);
    nw_release(ws_opts);

    _wsConn = nw_connection_create(ep, params);
    nw_release(ep);
    nw_release(params);
    if (!_wsConn) return;

    nw_connection_set_queue(_wsConn, _wsQueue);
    NSURLSession *sess = _session;
    NSURLSessionWebSocketTask *selfTask = self;
    nw_connection_set_state_changed_handler(_wsConn, ^(nw_connection_state_t st, nw_error_t err) {
        (void)err;
        if (st == nw_connection_state_ready) {
            _opened = YES;
            id del = selfTask->_delegate ? selfTask->_delegate : [sess delegate];
            if ([del respondsToSelector:@selector(URLSession:webSocketTask:didOpenWithProtocol:)]) {
                [sess _enqueueDelegateBlock:^{
                    [del URLSession:sess webSocketTask:selfTask didOpenWithProtocol:selfTask->_negotiatedProtocol];
                }];
            }
        } else if (st == nw_connection_state_failed || st == nw_connection_state_cancelled) {
            _closed = YES;
            id del = selfTask->_delegate ? selfTask->_delegate : [sess delegate];
            if ([del respondsToSelector:@selector(URLSession:webSocketTask:didCloseWithCode:reason:)]) {
                [sess _enqueueDelegateBlock:^{
                    [del URLSession:sess webSocketTask:selfTask didCloseWithCode:selfTask->_closeCode reason:selfTask->_closeReason];
                }];
            }
        }
    });
    nw_connection_start(_wsConn);
}

- (void)resume {
    @synchronized(self) {
        if (_state == NSURLSessionTaskStateCompleted || _state == NSURLSessionTaskStateCanceling) return;
        _suspendCount = 0;
        _state = NSURLSessionTaskStateRunning;
    }
    dispatch_async(_wsQueue, ^{
        [self _ensureWSConnection];
    });
}

- (void)sendMessage:(NSURLSessionWebSocketMessage *)message completionHandler:(void (^)(NSError *error))completionHandler {
    void (^cb)(NSError *) = [completionHandler copy];
    NSData *payload = nil;
    nw_ws_opcode_t opcode = nw_ws_opcode_binary;
    if ([message type] == NSURLSessionWebSocketMessageTypeString) {
        opcode = nw_ws_opcode_text;
        payload = [[[message string] dataUsingEncoding:NSUTF8StringEncoding] copy];
    } else {
        opcode = nw_ws_opcode_binary;
        payload = [[message data] copy];
    }
    if (!payload) payload = [[NSData data] retain];

    dispatch_async(_wsQueue, ^{
        [self _ensureWSConnection];
        if (!_wsConn || _wsCancelled) {
            NSError *e = [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorCancelled userInfo:nil];
            [_session _enqueueDelegateBlock:^{ if (cb) cb(e); [cb release]; }];
            [payload release];
            return;
        }
        nw_protocol_metadata_t meta = nw_ws_create_metadata(opcode);
        nw_content_context_t ctx = nw_content_context_create("ws_send");
        nw_content_context_set_metadata_for_protocol(ctx, meta);
        dispatch_data_t ddata = dispatch_data_create([payload bytes], [payload length], _wsQueue, DISPATCH_DATA_DESTRUCTOR_DEFAULT);
        [payload release];

        nw_connection_send(_wsConn, ddata, ctx, true, ^(nw_error_t err) {
            NSError *nsErr = err ? [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorNetworkConnectionLost userInfo:nil] : nil;
            [_session _enqueueDelegateBlock:^{
                if (cb) cb(nsErr);
                [cb release];
            }];
        });
        dispatch_release(ddata);
        nw_release(ctx);
        nw_release(meta);
    });
}

- (void)receiveMessageWithCompletionHandler:(void (^)(NSURLSessionWebSocketMessage *message, NSError *error))completionHandler {
    void (^cb)(NSURLSessionWebSocketMessage *, NSError *) = [completionHandler copy];
    dispatch_async(_wsQueue, ^{
        [self _ensureWSConnection];
        if (!_wsConn || _wsCancelled) {
            NSError *e = [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorCancelled userInfo:nil];
            [_session _enqueueDelegateBlock:^{ if (cb) cb(nil, e); [cb release]; }];
            return;
        }
        nw_connection_receive_message(_wsConn, ^(dispatch_data_t content, nw_content_context_t context, bool is_complete, nw_error_t err) {
            (void)is_complete;
            if (err) {
                NSError *nsErr = [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorNetworkConnectionLost userInfo:nil];
                [_session _enqueueDelegateBlock:^{ if (cb) cb(nil, nsErr); [cb release]; }];
                return;
            }
            NSMutableData *md = [NSMutableData data];
            if (content) {
                dispatch_data_apply(content, ^bool(dispatch_data_t region, size_t offset, const void *buffer, size_t size) {
                    (void)region; (void)offset;
                    [md appendBytes:buffer length:size];
                    return true;
                });
            }
            nw_ws_opcode_t op = nw_ws_opcode_binary;
            if (context) {
                nw_protocol_definition_t ws_def = nw_protocol_copy_ws_definition();
                nw_protocol_metadata_t ws_meta = nw_content_context_copy_protocol_metadata(context, ws_def);
                if (ws_meta) {
                    op = nw_ws_metadata_get_opcode(ws_meta);
                    if (op == nw_ws_opcode_close) {
                        _closeCode = (NSURLSessionWebSocketCloseCode)nw_ws_metadata_get_close_code(ws_meta);
                    }
                    nw_release(ws_meta);
                }
                nw_release(ws_def);
            }
            NSURLSessionWebSocketMessage *msg = nil;
            if (op == nw_ws_opcode_text) {
                NSString *s = [[[NSString alloc] initWithData:md encoding:NSUTF8StringEncoding] autorelease];
                msg = [[[NSURLSessionWebSocketMessage alloc] initWithString:(s ? s : @"")] autorelease];
            } else {
                msg = [[[NSURLSessionWebSocketMessage alloc] initWithData:md] autorelease];
            }
            [_session _enqueueDelegateBlock:^{
                if (cb) cb(msg, nil);
                [cb release];
            }];
        });
    });
}

- (void)sendPingWithPongReceiveHandler:(void (^)(NSError *error))pongReceiveHandler {
    void (^cb)(NSError *) = [pongReceiveHandler copy];
    dispatch_async(_wsQueue, ^{
        [self _ensureWSConnection];
        if (!_wsConn || _wsCancelled) {
            NSError *e = [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorCancelled userInfo:nil];
            [_session _enqueueDelegateBlock:^{ if (cb) cb(e); [cb release]; }];
            return;
        }
        nw_protocol_metadata_t meta = nw_ws_create_metadata(nw_ws_opcode_ping);
        nw_content_context_t ctx = nw_content_context_create("ws_ping");
        nw_content_context_set_metadata_for_protocol(ctx, meta);
        nw_connection_send(_wsConn, NULL, ctx, true, ^(nw_error_t err) {
            NSError *nsErr = err ? [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorNetworkConnectionLost userInfo:nil] : nil;
            [_session _enqueueDelegateBlock:^{ if (cb) cb(nsErr); [cb release]; }];
        });
        nw_release(ctx);
        nw_release(meta);
    });
}

- (void)cancelWithCloseCode:(NSURLSessionWebSocketCloseCode)closeCode reason:(NSData *)reason {
    _closeCode = closeCode;
    [_closeReason release];
    _closeReason = [reason copy];
    @synchronized(self) {
        _state = NSURLSessionTaskStateCompleted;
        _finished = YES;
    }
    dispatch_async(_wsQueue, ^{
        _wsCancelled = YES;
        if (_wsConn) {
            nw_connection_cancel(_wsConn);
        }
    });
    [_session _taskFinished:self];
}

- (void)cancel {
    [self cancelWithCloseCode:NSURLSessionWebSocketCloseCodeGoingAway reason:nil];
}

@end

/* ============================================================================
 * NSURLSession — libcurl curl_multi + libdispatch Engine
 * ============================================================================ */

static NSURLSession *g_sharedURLSession = nil;

@implementation NSURLSession {
    CURLM *_multi;
    dispatch_queue_t _multiQueue;
    dispatch_source_t _multiTimer;
    _eden_sock_entry_t *_sockHead;
}

@synthesize delegateQueue = _delegateQueue;
@synthesize delegate = _delegate;
@synthesize configuration = _configuration;
@synthesize sessionDescription = _sessionDescription;

/* --- curl_multi + libdispatch callbacks --- */

static _eden_sock_entry_t *_find_sock_entry(NSURLSession *sess, curl_socket_t fd) {
    for (_eden_sock_entry_t *e = sess->_sockHead; e; e = e->next) {
        if (e->fd == fd) return e;
    }
    return NULL;
}

static void _remove_sock_entry(NSURLSession *sess, curl_socket_t fd) {
    _eden_sock_entry_t **pp = &sess->_sockHead;
    while (*pp) {
        _eden_sock_entry_t *e = *pp;
        if (e->fd == fd) {
            *pp = e->next;
            if (e->read_src) {
                if (!e->read_resumed) dispatch_resume(e->read_src);
                dispatch_source_cancel(e->read_src);
                dispatch_release(e->read_src);
            }
            if (e->write_src) {
                if (!e->write_resumed) dispatch_resume(e->write_src);
                dispatch_source_cancel(e->write_src);
                dispatch_release(e->write_src);
            }
            free(e);
            return;
        }
        pp = &e->next;
    }
}

static void _eden_check_multi_info(NSURLSession *sess);

static int _eden_curl_socket_cb(CURL *easy, curl_socket_t s, int what, void *userp, void *socketp) {
    (void)easy; (void)socketp;
    NSURLSession *sess = (NSURLSession *)userp;
    if (!sess || !sess->_multi) return 0;

    if (what == CURL_POLL_REMOVE) {
        _remove_sock_entry(sess, s);
        return 0;
    }

    _eden_sock_entry_t *e = _find_sock_entry(sess, s);
    if (!e) {
        e = calloc(1, sizeof(*e));
        e->fd = s;
        e->next = sess->_sockHead;
        sess->_sockHead = e;
    }

    BOOL wantRead = (what == CURL_POLL_IN || what == CURL_POLL_INOUT);
    BOOL wantWrite = (what == CURL_POLL_OUT || what == CURL_POLL_INOUT);

    if (wantRead) {
        if (!e->read_src) {
            e->read_src = dispatch_source_create(DISPATCH_SOURCE_TYPE_READ, (uintptr_t)s, 0, sess->_multiQueue);
            dispatch_source_set_event_handler(e->read_src, ^{
                @autoreleasepool {
                    int running = 0;
                    if (sess->_multi) {
                        curl_multi_socket_action(sess->_multi, s, CURL_CSELECT_IN, &running);
                        _eden_check_multi_info(sess);
                    }
                }
            });
            dispatch_resume(e->read_src);
            e->read_resumed = YES;
        } else if (!e->read_resumed) {
            dispatch_resume(e->read_src);
            e->read_resumed = YES;
        }
    } else if (e->read_src && e->read_resumed) {
        dispatch_suspend(e->read_src);
        e->read_resumed = NO;
    }

    if (wantWrite) {
        if (!e->write_src) {
            e->write_src = dispatch_source_create(DISPATCH_SOURCE_TYPE_WRITE, (uintptr_t)s, 0, sess->_multiQueue);
            dispatch_source_set_event_handler(e->write_src, ^{
                @autoreleasepool {
                    int running = 0;
                    if (sess->_multi) {
                        curl_multi_socket_action(sess->_multi, s, CURL_CSELECT_OUT, &running);
                        _eden_check_multi_info(sess);
                    }
                }
            });
            dispatch_resume(e->write_src);
            e->write_resumed = YES;
        } else if (!e->write_resumed) {
            dispatch_resume(e->write_src);
            e->write_resumed = YES;
        }
    } else if (e->write_src && e->write_resumed) {
        dispatch_suspend(e->write_src);
        e->write_resumed = NO;
    }

    return 0;
}

static int _eden_curl_timer_cb(CURLM *multi, long timeout_ms, void *userp) {
    (void)multi;
    NSURLSession *sess = (NSURLSession *)userp;
    if (!sess || !sess->_multiTimer) return 0;
    if (timeout_ms < 0) {
        dispatch_source_set_timer(sess->_multiTimer, DISPATCH_TIME_FOREVER, DISPATCH_TIME_FOREVER, 0);
    } else {
        uint64_t ns = (uint64_t)timeout_ms * NSEC_PER_MSEC;
        dispatch_time_t start = (timeout_ms == 0) ? DISPATCH_TIME_NOW : dispatch_time(DISPATCH_TIME_NOW, (int64_t)ns);
        dispatch_source_set_timer(sess->_multiTimer, start, DISPATCH_TIME_FOREVER, 1 * NSEC_PER_MSEC);
    }
    return 0;
}

/* --- OpenSSL TLS Server Trust Callback -> NSURLAuthenticationChallenge --- */

static int _eden_ssl_verify_cb(X509_STORE_CTX *store_ctx, void *arg) {
    _EdenCurlTransfer *xfer = (_EdenCurlTransfer *)arg;
    if (!xfer || !xfer->_session || !xfer->_task) {
        return X509_verify_cert(store_ctx);
    }
    NSURLSession *sess = xfer->_session;
    NSURLSessionTask *task = xfer->_task;
    id del = [task delegate] ? [task delegate] : [sess delegate];
    BOOL hasChallengeDel = [del respondsToSelector:@selector(URLSession:task:didReceiveChallenge:completionHandler:)] ||
                           [del respondsToSelector:@selector(URLSession:didReceiveChallenge:completionHandler:)];
    if (!hasChallengeDel) {
        return X509_verify_cert(store_ctx);
    }

    /* Build SecTrustRef from peer certificate chain */
    CFMutableArrayRef certArr = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    STACK_OF(X509) *chain = X509_STORE_CTX_get0_untrusted(store_ctx);
    X509 *leaf = X509_STORE_CTX_get0_cert(store_ctx);
    if (leaf) {
        unsigned char *der = NULL;
        int derLen = i2d_X509(leaf, &der);
        if (derLen > 0 && der) {
            CFDataRef d = CFDataCreate(kCFAllocatorDefault, der, derLen);
            SecCertificateRef sc = d ? SecCertificateCreateWithData(kCFAllocatorDefault, d) : NULL;
            if (sc) { CFArrayAppendValue(certArr, sc); CFRelease(sc); }
            if (d) CFRelease(d);
            OPENSSL_free(der);
        }
    }
    if (chain) {
        int n = sk_X509_num(chain);
        for (int i = 0; i < n; i++) {
            X509 *c = sk_X509_value(chain, i);
            if (!c || c == leaf) continue;
            unsigned char *der = NULL;
            int derLen = i2d_X509(c, &der);
            if (derLen > 0 && der) {
                CFDataRef d = CFDataCreate(kCFAllocatorDefault, der, derLen);
                SecCertificateRef sc = d ? SecCertificateCreateWithData(kCFAllocatorDefault, d) : NULL;
                if (sc) { CFArrayAppendValue(certArr, sc); CFRelease(sc); }
                if (d) CFRelease(d);
                OPENSSL_free(der);
            }
        }
    }

    NSURL *u = [[task currentRequest] URL];
    NSString *host = [u host] ? [u host] : @"";
    int port = [[u port] intValue];
    if (port <= 0) port = 443;

    CFStringRef cfHost = CFStringCreateWithCString(kCFAllocatorDefault, [host UTF8String], kCFStringEncodingUTF8);
    SecPolicyRef policy = SecPolicyCreateSSL(true, cfHost);
    if (cfHost) CFRelease(cfHost);
    SecTrustRef trust = NULL;
    if (CFArrayGetCount(certArr) > 0) {
        SecTrustCreateWithCertificates(certArr, policy, &trust);
    }
    if (policy) CFRelease(policy);
    CFRelease(certArr);

    BOOL ok = [sess _evaluateServerTrustChallenge:trust host:host port:port task:task];
    if (trust) CFRelease(trust);
    if (!ok) {
        xfer->_tlsRejected = YES;
        X509_STORE_CTX_set_error(store_ctx, X509_V_ERR_APPLICATION_VERIFICATION);
        return 0;
    }
    return 1;
}

static CURLcode _eden_ssl_ctx_cb(CURL *curl, void *ssl_ctx, void *userp) {
    (void)curl;
    SSL_CTX *ctx = (SSL_CTX *)ssl_ctx;
    if (ctx && userp) {
        SSL_CTX_set_cert_verify_callback(ctx, _eden_ssl_verify_cb, userp);
    }
    return CURLE_OK;
}

/* --- libcurl write & header callbacks --- */

static size_t _eden_curl_write_cb(char *ptr, size_t size, size_t nmemb, void *userdata) {
    _EdenCurlTransfer *xfer = (_EdenCurlTransfer *)userdata;
    if (!xfer || xfer->_cancelled) return 0;
    size_t n = size * nmemb;
    if (n == 0) return 0;
    if ([xfer->_task _kind] == kEdenTaskKindDownload) {
        if (!xfer->_downloadFP) {
            NSString *tmp = [NSTemporaryDirectory() stringByAppendingPathComponent:
                [NSString stringWithFormat:@"eden-dl-%@.tmp", [[NSUUID UUID] UUIDString]]];
            xfer->_downloadPath = [tmp copy];
            xfer->_downloadFP = fopen([xfer->_downloadPath UTF8String], "wb");
            if (!xfer->_downloadFP) return 0;
        }
        size_t w = fwrite(ptr, 1, n, xfer->_downloadFP);
        [xfer->_task _addBytesReceived:(int64_t)w];
        return w;
    } else {
        [xfer->_bodyData appendBytes:ptr length:n];
        [xfer->_task _addBytesReceived:(int64_t)n];
        return n;
    }
}

static size_t _eden_curl_header_cb(char *buffer, size_t size, size_t nitems, void *userdata) {
    _EdenCurlTransfer *xfer = (_EdenCurlTransfer *)userdata;
    if (!xfer || xfer->_cancelled) return 0;
    size_t n = size * nitems;
    size_t len = n;
    while (len > 0 && (buffer[len - 1] == '\r' || buffer[len - 1] == '\n')) len--;
    if (len == 0) return n;

    if (len >= 5 && strncasecmp(buffer, "HTTP/", 5) == 0) {
        [xfer->_respHeaders removeAllObjects];
        [xfer->_setCookieLines removeAllObjects];
        const char *sp = memchr(buffer, ' ', len);
        if (sp) xfer->_statusCode = strtol(sp + 1, NULL, 10);
        return n;
    }
    const char *colon = memchr(buffer, ':', len);
    if (colon) {
        NSString *k = [[[NSString alloc] initWithBytes:buffer length:(NSUInteger)(colon - buffer) encoding:NSUTF8StringEncoding] autorelease];
        const char *vs = colon + 1;
        while (vs < buffer + len && (*vs == ' ' || *vs == '\t')) vs++;
        NSString *v = [[[NSString alloc] initWithBytes:vs length:(NSUInteger)((buffer + len) - vs) encoding:NSUTF8StringEncoding] autorelease];
        if (k && v) {
            if ([k caseInsensitiveCompare:@"Set-Cookie"] == NSOrderedSame) {
                [xfer->_setCookieLines addObject:v];
            }
            NSString *existing = [xfer->_respHeaders objectForKey:k];
            if (existing) {
                if ([k caseInsensitiveCompare:@"Set-Cookie"] == NSOrderedSame) {
                    [xfer->_respHeaders setObject:[NSString stringWithFormat:@"%@\n%@", existing, v] forKey:k];
                } else {
                    [xfer->_respHeaders setObject:[NSString stringWithFormat:@"%@, %@", existing, v] forKey:k];
                }
            } else {
                [xfer->_respHeaders setObject:v forKey:k];
            }
        }
    }
    return n;
}

/* --- RFC 9111 Cache-Control helper --- */

static BOOL _eden_cache_check_fresh(NSCachedURLResponse *cached, NSURLRequest *req, BOOL *outNeedsRevalidate) {
    if (outNeedsRevalidate) *outNeedsRevalidate = NO;
    if (!cached || ![[cached response] isKindOfClass:[NSHTTPURLResponse class]]) return NO;
    NSDictionary *hdrs = [(NSHTTPURLResponse *)[cached response] allHeaderFields];
    NSString *cc = [_eden_ci_header(hdrs, @"Cache-Control") lowercaseString];
    if (cc) {
        if ([cc rangeOfString:@"no-store"].location != NSNotFound) return NO;
        if ([cc rangeOfString:@"no-cache"].location != NSNotFound) {
            if (outNeedsRevalidate) *outNeedsRevalidate = YES;
            return NO;
        }
        NSRange ma = [cc rangeOfString:@"max-age="];
        if (ma.location != NSNotFound) {
            const char *p = [[cc substringFromIndex:ma.location + ma.length] UTF8String];
            double maxAge = strtod(p, NULL);
            if (maxAge <= 0) {
                if (outNeedsRevalidate) *outNeedsRevalidate = YES;
                return NO;
            }
            NSNumber *storedAt = [[cached userInfo] objectForKey:@"_eden_stored_at"];
            double age = storedAt ? ([[NSDate date] timeIntervalSince1970] - [storedAt doubleValue]) : 0.0;
            if (age < maxAge) return YES;
            if (outNeedsRevalidate) *outNeedsRevalidate = YES;
            return NO;
        }
    }
    /* If ETag present without max-age, revalidate */
    if (_eden_ci_header(hdrs, @"ETag") != nil) {
        if (outNeedsRevalidate) *outNeedsRevalidate = YES;
        return NO;
    }
    return NO;
}

static void _eden_handle_transfer_done(NSURLSession *sess, _EdenCurlTransfer *xfer, CURLcode result) {
    NSURLSessionTask *task = [xfer->_task retain];
    NSURL *reqURL = [[task currentRequest] URL];
    NSDate *endDate = [NSDate date];

    long httpVer = CURL_HTTP_VERSION_1_1;
    long respCode = xfer->_statusCode;
    if (xfer->_easy) {
        curl_easy_getinfo(xfer->_easy, CURLINFO_HTTP_VERSION, &httpVer);
        if (respCode == 0) curl_easy_getinfo(xfer->_easy, CURLINFO_RESPONSE_CODE, &respCode);
    }

    NSString *protoName = @"http/1.1";
    if (httpVer == CURL_HTTP_VERSION_3) protoName = @"h3";
    else if (httpVer == CURL_HTTP_VERSION_2_0) protoName = @"h2";
    else if (httpVer == CURL_HTTP_VERSION_1_0) protoName = @"http/1.0";

    /* Remove handle from multi before cleanup/retry */
    if (xfer->_easy && sess->_multi) {
        curl_multi_remove_handle(sess->_multi, xfer->_easy);
    }

    if (xfer->_cancelled) {
        NSError *ce = [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorCancelled userInfo:nil];
        [task _completeWithData:nil downloadURL:nil response:nil error:ce metrics:nil];
        [task release];
        return;
    }

    if (result != CURLE_OK) {
        NSInteger code = xfer->_tlsRejected ? NSURLErrorServerCertificateUntrusted : _eden_curl_err_to_nsurl(result);
        const char *descStr = xfer->_errBuf[0] ? xfer->_errBuf : curl_easy_strerror(result);
        NSError *err = [NSError errorWithDomain:NSURLErrorDomain code:code
                                       userInfo:[NSDictionary dictionaryWithObject:[NSString stringWithUTF8String:descStr]
                                                                            forKey:NSLocalizedDescriptionKey]];
        [task _completeWithData:nil downloadURL:nil response:nil error:err metrics:nil];
        [task release];
        return;
    }

    /* Persist Set-Cookie headers if enabled */
    if ([[sess configuration] HTTPShouldSetCookies] &&
        [[sess configuration] HTTPCookieStorage] &&
        [xfer->_setCookieLines count] > 0) {
        NSDictionary *scDict = [NSDictionary dictionaryWithObject:xfer->_setCookieLines forKey:@"Set-Cookie"];
        NSArray *cookies = [NSHTTPCookie cookiesWithResponseHeaderFields:scDict forURL:reqURL];
        [[[sess configuration] HTTPCookieStorage] setCookies:cookies forURL:reqURL mainDocumentURL:[[task originalRequest] mainDocumentURL]];
    }

    NSHTTPURLResponse *httpResp = [[[NSHTTPURLResponse alloc] initWithURL:reqURL statusCode:(NSInteger)respCode headers:xfer->_respHeaders] autorelease];

    /* Handle HTTP 301/302/303/307/308 redirects */
    if ((respCode == 301 || respCode == 302 || respCode == 303 || respCode == 307 || respCode == 308) &&
        xfer->_redirectCount < 20) {
        NSString *loc = _eden_ci_header(xfer->_respHeaders, @"Location");
        if (loc && [loc length] > 0) {
            NSURL *nextURL = [NSURL URLWithString:loc relativeToURL:reqURL];
            if (nextURL) {
                NSMutableURLRequest *nextReq = [[[task currentRequest] mutableCopy] autorelease];
                [nextReq setURL:[nextURL absoluteURL]];
                if (respCode == 303 || ((respCode == 301 || respCode == 302) &&
                    [[[task currentRequest] HTTPMethod] caseInsensitiveCompare:@"POST"] == NSOrderedSame)) {
                    [nextReq setHTTPMethod:@"GET"];
                    [nextReq setHTTPBody:nil];
                }
                id del = [task delegate] ? [task delegate] : [sess delegate];
                if ([del respondsToSelector:@selector(URLSession:task:willPerformHTTPRedirection:newRequest:completionHandler:)]) {
                    NSUInteger nextRedir = xfer->_redirectCount + 1;
                    [sess _enqueueDelegateBlock:^{
                        [del URLSession:sess task:task willPerformHTTPRedirection:httpResp newRequest:nextReq completionHandler:^(NSURLRequest *approved) {
                            if (approved) {
                                [task _setCurrentRequest:approved];
                                [sess _startCurlTask:task request:approved uploadData:(respCode == 307 || respCode == 308 ? [task _uploadData] : nil)];
                                _EdenCurlTransfer *nx = [task _curlTransfer];
                                if (nx) nx->_redirectCount = nextRedir;
                            } else {
                                [task _completeWithData:xfer->_bodyData downloadURL:nil response:httpResp error:nil metrics:nil];
                            }
                        }];
                    }];
                    [task release];
                    return;
                } else {
                    NSUInteger nextRedir = xfer->_redirectCount + 1;
                    [task _setCurrentRequest:nextReq];
                    [sess _startCurlTask:task request:nextReq uploadData:(respCode == 307 || respCode == 308 ? [task _uploadData] : nil)];
                    _EdenCurlTransfer *nx = [task _curlTransfer];
                    if (nx) nx->_redirectCount = nextRedir;
                    [task release];
                    return;
                }
            }
        }
    }

    /* Handle HTTP 401 Basic/Digest auth challenge */
    if (respCode == 401 && xfer->_authAttempts < 2) {
        NSString *wwwAuth = _eden_ci_header(xfer->_respHeaders, @"WWW-Authenticate");
        NSString *method = NSURLAuthenticationMethodHTTPBasic;
        NSString *realm = nil;
        if (wwwAuth) {
            if ([[wwwAuth lowercaseString] rangeOfString:@"digest"].location != NSNotFound) {
                method = NSURLAuthenticationMethodHTTPDigest;
            }
            NSRange rr = [wwwAuth rangeOfString:@"realm=\"" options:NSCaseInsensitiveSearch];
            if (rr.location != NSNotFound) {
                NSString *tail = [wwwAuth substringFromIndex:rr.location + rr.length];
                NSRange endq = [tail rangeOfString:@"\""];
                if (endq.location != NSNotFound) realm = [tail substringToIndex:endq.location];
            }
        }
        int port = [[reqURL port] intValue];
        if (port <= 0) port = [[[reqURL scheme] lowercaseString] isEqualToString:@"https"] ? 443 : 80;
        NSURLProtectionSpace *space = [[[NSURLProtectionSpace alloc] initWithHost:[reqURL host]
                                                                            port:port
                                                                        protocol:[reqURL scheme]
                                                                           realm:realm
                                                            authenticationMethod:method] autorelease];

        /* First try URLCredentialStorage if not tried yet */
        NSURLCredentialStorage *cs = [[sess configuration] URLCredentialStorage];
        if (cs && !xfer->_triedStoredCred) {
            NSURLCredential *stored = [cs defaultCredentialForProtectionSpace:space];
            if (stored && [stored user] && [stored password]) {
                NSMutableURLRequest *authReq = [[[task currentRequest] mutableCopy] autorelease];
                NSString *pair = [NSString stringWithFormat:@"%@:%@", [stored user], [stored password]];
                NSData *pd = [pair dataUsingEncoding:NSUTF8StringEncoding];
                NSString *b64 = [pd base64EncodedStringWithOptions:0];
                [authReq setValue:[NSString stringWithFormat:@"Basic %@", b64] forHTTPHeaderField:@"Authorization"];
                NSUInteger nextAuth = xfer->_authAttempts + 1;
                [sess _startCurlTask:task request:authReq uploadData:[task _uploadData]];
                _EdenCurlTransfer *nx = [task _curlTransfer];
                if (nx) { nx->_authAttempts = nextAuth; nx->_triedStoredCred = YES; }
                [task release];
                return;
            }
        }

        /* Next ask delegate if available */
        id del = [task delegate] ? [task delegate] : [sess delegate];
        if ([del respondsToSelector:@selector(URLSession:task:didReceiveChallenge:completionHandler:)] ||
            [del respondsToSelector:@selector(URLSession:didReceiveChallenge:completionHandler:)]) {
            NSUInteger nextAuth = xfer->_authAttempts + 1;
            [sess _requestAuthChallenge:space task:task completionHandler:^(NSURLSessionAuthChallengeDisposition disp, NSURLCredential *cred) {
                if (disp == NSURLSessionAuthChallengeUseCredential && cred && [cred user] && [cred password]) {
                    if (cs && [cred persistence] != NSURLCredentialPersistenceNone) {
                        [cs setDefaultCredential:cred forProtectionSpace:space];
                    }
                    NSMutableURLRequest *authReq = [[[task currentRequest] mutableCopy] autorelease];
                    NSString *pair = [NSString stringWithFormat:@"%@:%@", [cred user], [cred password]];
                    NSString *b64 = [[pair dataUsingEncoding:NSUTF8StringEncoding] base64EncodedStringWithOptions:0];
                    [authReq setValue:[NSString stringWithFormat:@"Basic %@", b64] forHTTPHeaderField:@"Authorization"];
                    [sess _startCurlTask:task request:authReq uploadData:[task _uploadData]];
                    _EdenCurlTransfer *nx = [task _curlTransfer];
                    if (nx) { nx->_authAttempts = nextAuth; nx->_triedStoredCred = YES; }
                } else {
                    [task _completeWithData:xfer->_bodyData downloadURL:nil response:httpResp error:nil metrics:nil];
                }
            }];
            [task release];
            return;
        }
    }

    /* Handle 304 Not Modified revalidation */
    NSData *finalData = xfer->_bodyData;
    NSHTTPURLResponse *finalResp = httpResp;
    NSURLSessionTaskMetricsResourceFetchType fetchType = NSURLSessionTaskMetricsResourceFetchTypeNetworkLoad;
    if (respCode == 304 && xfer->_conditionalCached != nil) {
        finalData = [xfer->_conditionalCached data];
        NSMutableDictionary *mergedHdrs = [NSMutableDictionary dictionary];
        if ([[xfer->_conditionalCached response] isKindOfClass:[NSHTTPURLResponse class]]) {
            [mergedHdrs addEntriesFromDictionary:[(NSHTTPURLResponse *)[xfer->_conditionalCached response] allHeaderFields]];
        }
        [mergedHdrs addEntriesFromDictionary:xfer->_respHeaders];
        finalResp = [[[NSHTTPURLResponse alloc] initWithURL:reqURL statusCode:200 headers:mergedHdrs] autorelease];
        fetchType = NSURLSessionTaskMetricsResourceFetchTypeLocalCache;
        NSURLCache *cache = [[sess configuration] URLCache];
        if (cache) {
            NSCachedURLResponse *refreshed = [[[NSCachedURLResponse alloc] initWithResponse:finalResp data:finalData userInfo:nil storagePolicy:NSURLCacheStorageAllowed] autorelease];
            [cache storeCachedResponse:refreshed forRequest:[task currentRequest]];
        }
    } else if (respCode == 200 && [task _kind] == kEdenTaskKindData) {
        NSURLCache *cache = [[sess configuration] URLCache];
        NSString *m = [[[task currentRequest] HTTPMethod] uppercaseString];
        if (cache && (!m || [m isEqualToString:@"GET"] || [m isEqualToString:@"HEAD"])) {
            NSCachedURLResponse *cr = [[[NSCachedURLResponse alloc] initWithResponse:finalResp data:finalData userInfo:nil storagePolicy:NSURLCacheStorageAllowed] autorelease];
            [cache storeCachedResponse:cr forRequest:[task currentRequest]];
        }
    }

    NSURL *dlURL = nil;
    if ([task _kind] == kEdenTaskKindDownload) {
        if (xfer->_downloadFP) { fclose(xfer->_downloadFP); xfer->_downloadFP = NULL; }
        if (!xfer->_downloadPath) {
            NSString *tmp = [NSTemporaryDirectory() stringByAppendingPathComponent:
                [NSString stringWithFormat:@"eden-dl-%@.tmp", [[NSUUID UUID] UUIDString]]];
            [[NSData data] writeToFile:tmp atomically:YES];
            xfer->_downloadPath = [tmp copy];
        }
        dlURL = [NSURL fileURLWithPath:xfer->_downloadPath];
    }

    NSURLSessionTaskTransactionMetrics *tm = [[[NSURLSessionTaskTransactionMetrics alloc] init] autorelease];
    [tm _setRequest:[task currentRequest]];
    [tm _setResponse:finalResp];
    [tm _setFetchStartDate:xfer->_startDate];
    [tm _setResponseEndDate:endDate];
    [tm _setNetworkProtocolName:protoName];
    [tm _setProxyConnection:xfer->_usedProxy];
    [tm _setResourceFetchType:fetchType];
    [tm _setCountOfResponseBodyBytesReceived:(int64_t)[finalData length]];

    NSDateInterval *interval = [[[NSDateInterval alloc] initWithStartDate:xfer->_startDate endDate:endDate] autorelease];
    NSURLSessionTaskMetrics *metrics = [[[NSURLSessionTaskMetrics alloc] init] autorelease];
    [metrics _setTransactionMetrics:[NSArray arrayWithObject:tm]];
    [metrics _setTaskInterval:interval];
    [metrics _setRedirectCount:xfer->_redirectCount];

    [task _completeWithData:([task _kind] == kEdenTaskKindDownload ? nil : finalData)
                downloadURL:dlURL
                   response:finalResp
                      error:nil
                    metrics:metrics];
    [task release];
}

static void _eden_check_multi_info(NSURLSession *sess) {
    if (!sess || !sess->_multi) return;
    CURLMsg *msg = NULL;
    int msgs_left = 0;
    while ((msg = curl_multi_info_read(sess->_multi, &msgs_left)) != NULL) {
        if (msg->msg == CURLMSG_DONE) {
            CURL *easy = msg->easy_handle;
            CURLcode res = msg->data.result;
            _EdenCurlTransfer *xfer = nil;
            curl_easy_getinfo(easy, CURLINFO_PRIVATE, &xfer);
            if (xfer) {
                [xfer retain];
                _eden_handle_transfer_done(sess, xfer, res);
                [xfer release];
            }
        }
    }
}

/* --- Session lifecycle --- */

+ (NSURLSession *)sharedSession {
    @synchronized(self) {
        if (!g_sharedURLSession) {
            g_sharedURLSession = [[NSURLSession sessionWithConfiguration:[NSURLSessionConfiguration defaultSessionConfiguration]
                                                                delegate:nil
                                                           delegateQueue:nil] retain];
            g_sharedURLSession->_shared = YES;
        }
    }
    return g_sharedURLSession;
}

+ (NSURLSession *)sessionWithConfiguration:(NSURLSessionConfiguration *)configuration {
    return [self sessionWithConfiguration:configuration delegate:nil delegateQueue:nil];
}

+ (NSURLSession *)sessionWithConfiguration:(NSURLSessionConfiguration *)configuration delegate:(id <NSURLSessionDelegate>)delegate delegateQueue:(NSOperationQueue *)queue {
    NSURLSession *s = [[[NSURLSession alloc] init] autorelease];
    s->_configuration = configuration ? [configuration copy] : [[NSURLSessionConfiguration defaultSessionConfiguration] retain];
    s->_delegate = [delegate retain];
    if (queue) {
        s->_delegateQueue = [queue retain];
    } else {
        s->_delegateQueue = [[NSOperationQueue alloc] init];
        [s->_delegateQueue setMaxConcurrentOperationCount:1];
    }
    s->_tasks = [[NSMutableArray alloc] init];
    s->_nextTaskIdentifier = 1;
    s->_acceptingTasks = YES;

    pthread_once(&g_urlsession_curl_once, _eden_urlsession_curl_init);
    s->_multiQueue = dispatch_queue_create("com.edenos.urlsession.multi", DISPATCH_QUEUE_SERIAL);
    s->_multi = curl_multi_init();
    if (s->_multi) {
        curl_multi_setopt(s->_multi, CURLMOPT_SOCKETFUNCTION, _eden_curl_socket_cb);
        curl_multi_setopt(s->_multi, CURLMOPT_SOCKETDATA, s);
        curl_multi_setopt(s->_multi, CURLMOPT_TIMERFUNCTION, _eden_curl_timer_cb);
        curl_multi_setopt(s->_multi, CURLMOPT_TIMERDATA, s);
        long maxHost = (long)(s->_configuration.HTTPMaximumConnectionsPerHost > 0 ? s->_configuration.HTTPMaximumConnectionsPerHost : 6);
        curl_multi_setopt(s->_multi, CURLMOPT_MAX_HOST_CONNECTIONS, maxHost);
        curl_multi_setopt(s->_multi, CURLMOPT_PIPELINING, CURLPIPE_MULTIPLEX);
    }

    s->_multiTimer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, s->_multiQueue);
    dispatch_source_set_timer(s->_multiTimer, DISPATCH_TIME_FOREVER, DISPATCH_TIME_FOREVER, 0);
    dispatch_source_set_event_handler(s->_multiTimer, ^{
        @autoreleasepool {
            int running = 0;
            if (s->_multi) {
                curl_multi_socket_action(s->_multi, CURL_SOCKET_TIMEOUT, 0, &running);
                _eden_check_multi_info(s);
            }
        }
    });
    dispatch_resume(s->_multiTimer);

    return s;
}

- (void)dealloc {
    if (_multiTimer) {
        dispatch_source_cancel(_multiTimer);
        dispatch_release(_multiTimer);
        _multiTimer = NULL;
    }
    while (_sockHead) {
        _remove_sock_entry(self, _sockHead->fd);
    }
    if (_multi) { curl_multi_cleanup(_multi); _multi = NULL; }
    if (_multiQueue) { dispatch_release(_multiQueue); _multiQueue = NULL; }
    [_configuration release];
    [_delegate release];
    [_delegateQueue release];
    [_tasks release];
    [_sessionDescription release];
    [super dealloc];
}

- (void)_enqueueDelegateBlock:(void (^)(void))block {
    if (!block) return;
    [_delegateQueue addOperationWithBlock:block];
}

- (BOOL)_evaluateServerTrustChallenge:(SecTrustRef)trust host:(NSString *)host port:(int)port task:(NSURLSessionTask *)task {
    id del = [task delegate] ? [task delegate] : _delegate;
    BOOL hasTaskDel = [del respondsToSelector:@selector(URLSession:task:didReceiveChallenge:completionHandler:)];
    BOOL hasSessDel = [del respondsToSelector:@selector(URLSession:didReceiveChallenge:completionHandler:)];
    if (!hasTaskDel && !hasSessDel) {
        if (!trust) return NO;
        return SecTrustEvaluateWithError(trust, NULL);
    }

    NSURLProtectionSpace *space = [[[NSURLProtectionSpace alloc] initWithHost:host
                                                                        port:port
                                                                    protocol:@"https"
                                                                       realm:nil
                                                        authenticationMethod:NSURLAuthenticationMethodServerTrust] autorelease];
    if (trust) [space _setServerTrust:trust];
    NSURLAuthenticationChallenge *ch = [[[NSURLAuthenticationChallenge alloc] initWithProtectionSpace:space
                                                                                  proposedCredential:nil
                                                                                previousFailureCount:0
                                                                                     failureResponse:nil
                                                                                               error:nil
                                                                                              sender:nil] autorelease];

    __block NSURLSessionAuthChallengeDisposition outDisp = NSURLSessionAuthChallengePerformDefaultHandling;
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    [self _enqueueDelegateBlock:^{
        void (^done)(NSURLSessionAuthChallengeDisposition, NSURLCredential *) = ^(NSURLSessionAuthChallengeDisposition d, NSURLCredential *c) {
            (void)c;
            outDisp = d;
            dispatch_semaphore_signal(sem);
        };
        if (hasTaskDel) {
            [del URLSession:self task:task didReceiveChallenge:ch completionHandler:done];
        } else {
            [del URLSession:self didReceiveChallenge:ch completionHandler:done];
        }
    }];
    dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 15 * NSEC_PER_SEC));
    dispatch_release(sem);

    if (outDisp == NSURLSessionAuthChallengeUseCredential) return YES;
    if (outDisp == NSURLSessionAuthChallengeCancelAuthenticationChallenge ||
        outDisp == NSURLSessionAuthChallengeRejectProtectionSpace) return NO;
    return trust ? SecTrustEvaluateWithError(trust, NULL) : NO;
}

- (void)_requestAuthChallenge:(NSURLProtectionSpace *)space task:(NSURLSessionTask *)task
            completionHandler:(void (^)(NSURLSessionAuthChallengeDisposition, NSURLCredential *))handler {
    id del = [task delegate] ? [task delegate] : _delegate;
    NSURLAuthenticationChallenge *ch = [[[NSURLAuthenticationChallenge alloc] initWithProtectionSpace:space
                                                                                  proposedCredential:nil
                                                                                previousFailureCount:0
                                                                                     failureResponse:nil
                                                                                               error:nil
                                                                                              sender:nil] autorelease];
    void (^cb)(NSURLSessionAuthChallengeDisposition, NSURLCredential *) = [handler copy];
    [self _enqueueDelegateBlock:^{
        if ([del respondsToSelector:@selector(URLSession:task:didReceiveChallenge:completionHandler:)]) {
            [del URLSession:self task:task didReceiveChallenge:ch completionHandler:^(NSURLSessionAuthChallengeDisposition d, NSURLCredential *c) {
                if (cb) cb(d, c);
                [cb release];
            }];
        } else if ([del respondsToSelector:@selector(URLSession:didReceiveChallenge:completionHandler:)]) {
            [del URLSession:self didReceiveChallenge:ch completionHandler:^(NSURLSessionAuthChallengeDisposition d, NSURLCredential *c) {
                if (cb) cb(d, c);
                [cb release];
            }];
        } else {
            if (cb) cb(NSURLSessionAuthChallengePerformDefaultHandling, nil);
            [cb release];
        }
    }];
}

- (void)_startCurlTask:(NSURLSessionTask *)task request:(NSURLRequest *)req uploadData:(NSData *)uploadData {
    NSURL *url = [req URL];
    if (!url || ![[url absoluteString] length]) {
        NSError *e = [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorBadURL userInfo:nil];
        [task _completeWithData:nil downloadURL:nil response:nil error:e metrics:nil];
        return;
    }

    /* Step A: RFC 9111 Cache check for GET/HEAD */
    NSURLCache *cache = _configuration.URLCache;
    NSString *method = [req HTTPMethod] ? [[req HTTPMethod] uppercaseString] : @"GET";
    NSCachedURLResponse *conditionalCached = nil;
    NSURLRequestCachePolicy policy = [req cachePolicy];
    if (policy == NSURLRequestUseProtocolCachePolicy) policy = _configuration.requestCachePolicy;

    if (cache && [task _kind] == kEdenTaskKindData &&
        ([method isEqualToString:@"GET"] || [method isEqualToString:@"HEAD"]) &&
        policy != NSURLRequestReloadIgnoringLocalCacheData) {
        NSCachedURLResponse *cached = [cache cachedResponseForRequest:req];
        if (cached) {
            BOOL needsReval = NO;
            if (policy == NSURLRequestReturnCacheDataElseLoad ||
                policy == NSURLRequestReturnCacheDataDontLoad ||
                _eden_cache_check_fresh(cached, req, &needsReval)) {
                NSURLSessionTaskTransactionMetrics *tm = [[[NSURLSessionTaskTransactionMetrics alloc] init] autorelease];
                [tm _setRequest:req];
                [tm _setResponse:[cached response]];
                [tm _setFetchStartDate:[NSDate date]];
                [tm _setResponseEndDate:[NSDate date]];
                [tm _setNetworkProtocolName:@"cache"];
                [tm _setResourceFetchType:NSURLSessionTaskMetricsResourceFetchTypeLocalCache];
                [tm _setCountOfResponseBodyBytesReceived:(int64_t)[[cached data] length]];
                NSDateInterval *iv = [[[NSDateInterval alloc] initWithStartDate:[NSDate date] duration:0] autorelease];
                NSURLSessionTaskMetrics *m = [[[NSURLSessionTaskMetrics alloc] init] autorelease];
                [m _setTransactionMetrics:[NSArray arrayWithObject:tm]];
                [m _setTaskInterval:iv];
                [m _setRedirectCount:0];
                [task _completeWithData:[cached data] downloadURL:nil response:[cached response] error:nil metrics:m];
                return;
            }
            if (needsReval) {
                conditionalCached = cached;
            }
        } else if (policy == NSURLRequestReturnCacheDataDontLoad) {
            NSError *e = [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorResourceUnavailable userInfo:nil];
            [task _completeWithData:nil downloadURL:nil response:nil error:e metrics:nil];
            return;
        }
    }

    _EdenCurlTransfer *xfer = [[[_EdenCurlTransfer alloc] init] autorelease];
    xfer->_task = task;
    xfer->_session = self;
    xfer->_conditionalCached = [conditionalCached retain];
    xfer->_uploadBody = uploadData ? [uploadData copy] : [[req HTTPBody] copy];
    [task _setCurlTransfer:xfer];

    CURL *easy = curl_easy_init();
    if (!easy) {
        NSError *e = [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorUnknown userInfo:nil];
        [task _completeWithData:nil downloadURL:nil response:nil error:e metrics:nil];
        return;
    }
    xfer->_easy = easy;

    xfer->_errBuf[0] = '\0';
    curl_easy_setopt(easy, CURLOPT_ERRORBUFFER, xfer->_errBuf);
    curl_easy_setopt(easy, CURLOPT_URL, [[url absoluteString] UTF8String]);
    curl_easy_setopt(easy, CURLOPT_PRIVATE, xfer);
    curl_easy_setopt(easy, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(easy, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(easy, CURLOPT_FOLLOWLOCATION, 0L);
    curl_easy_setopt(easy, CURLOPT_WRITEFUNCTION, _eden_curl_write_cb);
    curl_easy_setopt(easy, CURLOPT_WRITEDATA, xfer);
    curl_easy_setopt(easy, CURLOPT_HEADERFUNCTION, _eden_curl_header_cb);
    curl_easy_setopt(easy, CURLOPT_HEADERDATA, xfer);
    curl_easy_setopt(easy, CURLOPT_PIPEWAIT, 1L);

    NSTimeInterval to = [req timeoutInterval] > 0 ? [req timeoutInterval] : _configuration.timeoutIntervalForRequest;
    if (to <= 0) to = 60.0;
    curl_easy_setopt(easy, CURLOPT_TIMEOUT_MS, (long)(to * 1000.0));
    curl_easy_setopt(easy, CURLOPT_CONNECTTIMEOUT_MS, (long)(to * 1000.0));

    /* HTTP/2 & HTTP/3 protocol version */
    NSString *h3Hint = _eden_ci_header([req allHTTPHeaderFields], @"X-Eden-HTTP3");
    if (h3Hint && [h3Hint caseInsensitiveCompare:@"only"] == NSOrderedSame) {
        curl_easy_setopt(easy, CURLOPT_HTTP_VERSION, (long)CURL_HTTP_VERSION_3ONLY);
    } else if (h3Hint && ([h3Hint isEqualToString:@"1"] || [h3Hint caseInsensitiveCompare:@"true"] == NSOrderedSame)) {
        curl_easy_setopt(easy, CURLOPT_HTTP_VERSION, (long)CURL_HTTP_VERSION_3);
    } else {
        curl_easy_setopt(easy, CURLOPT_HTTP_VERSION, (long)CURL_HTTP_VERSION_2TLS);
    }

    /* Method & body */
    if ([method isEqualToString:@"HEAD"]) {
        curl_easy_setopt(easy, CURLOPT_NOBODY, 1L);
    } else if (![method isEqualToString:@"GET"]) {
        curl_easy_setopt(easy, CURLOPT_CUSTOMREQUEST, [method UTF8String]);
    }
    if (xfer->_uploadBody && [xfer->_uploadBody length] > 0) {
        curl_easy_setopt(easy, CURLOPT_POSTFIELDS, [xfer->_uploadBody bytes]);
        curl_easy_setopt(easy, CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)[xfer->_uploadBody length]);
        [task _setExpectedBytesToSend:(int64_t)[xfer->_uploadBody length]];
    }

    /* Merge headers: session HTTPAdditionalHeaders < request allHTTPHeaderFields + Cookie + If-None-Match */
    NSMutableDictionary *merged = [NSMutableDictionary dictionary];
    if (_configuration.HTTPAdditionalHeaders) {
        [merged addEntriesFromDictionary:_configuration.HTTPAdditionalHeaders];
    }
    if ([req allHTTPHeaderFields]) {
        [merged addEntriesFromDictionary:[req allHTTPHeaderFields]];
    }
    if (conditionalCached && !_eden_ci_header(merged, @"If-None-Match")) {
        if ([[conditionalCached response] isKindOfClass:[NSHTTPURLResponse class]]) {
            NSString *etag = _eden_ci_header([(NSHTTPURLResponse *)[conditionalCached response] allHeaderFields], @"ETag");
            if (etag && [etag length] > 0) [merged setObject:etag forKey:@"If-None-Match"];
        }
    }
    if ([req HTTPShouldHandleCookies] && _configuration.HTTPShouldSetCookies && _configuration.HTTPCookieStorage &&
        !_eden_ci_header(merged, @"Cookie")) {
        NSArray *cookies = [_configuration.HTTPCookieStorage cookiesForURL:url];
        NSDictionary *ch = [NSHTTPCookie requestHeaderFieldsWithCookies:cookies];
        NSString *cval = [ch objectForKey:@"Cookie"];
        if (cval && [cval length] > 0) [merged setObject:cval forKey:@"Cookie"];
    }

    for (NSString *k in merged) {
        if ([k caseInsensitiveCompare:@"X-Eden-HTTP3"] == NSOrderedSame) continue;
        NSString *v = [[merged objectForKey:k] description];
        if (!v) continue;
        NSString *line = [NSString stringWithFormat:@"%@: %@", k, v];
        xfer->_reqHeaders = curl_slist_append(xfer->_reqHeaders, [line UTF8String]);
    }
    if (xfer->_reqHeaders) {
        curl_easy_setopt(easy, CURLOPT_HTTPHEADER, xfer->_reqHeaders);
    }

    /* TLS settings + ServerTrust challenge hook */
    id challengeDel = [task delegate] ? [task delegate] : _delegate;
    BOOL hasChallengeDel = [challengeDel respondsToSelector:@selector(URLSession:task:didReceiveChallenge:completionHandler:)] ||
                           [challengeDel respondsToSelector:@selector(URLSession:didReceiveChallenge:completionHandler:)];
    curl_easy_setopt(easy, CURLOPT_SSL_VERIFYPEER, 1L);
    /* When a challenge delegate is installed, _eden_ssl_verify_cb evaluates SecPolicyCreateSSL(host)
     * on PerformDefaultHandling and honors UseCredential without ossl_verifyhost overriding the delegate. */
    curl_easy_setopt(easy, CURLOPT_SSL_VERIFYHOST, hasChallengeDel ? 0L : 2L);
    curl_easy_setopt(easy, CURLOPT_CAINFO, "/etc/ssl/cert.pem");
    curl_easy_setopt(easy, CURLOPT_SSL_CTX_FUNCTION, _eden_ssl_ctx_cb);
    curl_easy_setopt(easy, CURLOPT_SSL_CTX_DATA, xfer);

    /* Proxy routing: connectionProxyDictionary -> CFNetworkCopySystemProxySettings */
    CFDictionaryRef proxyDict = NULL;
    if (_configuration.connectionProxyDictionary) {
        CFMutableDictionaryRef cfd = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        for (id k in _configuration.connectionProxyDictionary) {
            if (![k isKindOfClass:[NSString class]]) continue;
            CFStringRef cfk = CFStringCreateWithCString(kCFAllocatorDefault, [(NSString *)k UTF8String], kCFStringEncodingUTF8);
            if (!cfk) continue;
            id v = [_configuration.connectionProxyDictionary objectForKey:k];
            CFTypeRef cfv = NULL;
            if ([v isKindOfClass:[NSString class]]) {
                cfv = CFStringCreateWithCString(kCFAllocatorDefault, [(NSString *)v UTF8String], kCFStringEncodingUTF8);
            } else if ([v isKindOfClass:[NSNumber class]]) {
                int iv = [(NSNumber *)v intValue];
                cfv = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &iv);
            } else if ([v isKindOfClass:[NSArray class]]) {
                CFMutableArrayRef cfa = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
                for (id item in (NSArray *)v) {
                    if ([item isKindOfClass:[NSString class]]) {
                        CFStringRef cs = CFStringCreateWithCString(kCFAllocatorDefault, [(NSString *)item UTF8String], kCFStringEncodingUTF8);
                        if (cs) { CFArrayAppendValue(cfa, cs); CFRelease(cs); }
                    }
                }
                cfv = cfa;
            }
            if (cfv) { CFDictionarySetValue(cfd, cfk, cfv); CFRelease(cfv); }
            CFRelease(cfk);
        }
        proxyDict = cfd;
    } else {
        proxyDict = CFNetworkCopySystemProxySettings();
    }
    if (proxyDict) {
        CFStringRef cfUrlStr = CFStringCreateWithCString(kCFAllocatorDefault, [[url absoluteString] UTF8String], kCFStringEncodingUTF8);
        CFURLRef cfURL = cfUrlStr ? CFURLCreateWithString(kCFAllocatorDefault, cfUrlStr, NULL) : NULL;
        if (cfUrlStr) CFRelease(cfUrlStr);
        CFArrayRef proxies = cfURL ? CFNetworkCopyProxiesForURL(cfURL, proxyDict) : NULL;
        if (cfURL) CFRelease(cfURL);
        if (proxies && CFArrayGetCount(proxies) > 0) {
            CFDictionaryRef p0 = (CFDictionaryRef)CFArrayGetValueAtIndex(proxies, 0);
            CFStringRef ptype = (CFStringRef)CFDictionaryGetValue(p0, kCFProxyTypeKey);
            if (ptype && !CFEqual(ptype, kCFProxyTypeNone)) {
                CFStringRef phost = (CFStringRef)CFDictionaryGetValue(p0, kCFProxyHostNameKey);
                CFNumberRef pport = (CFNumberRef)CFDictionaryGetValue(p0, kCFProxyPortNumberKey);
                if (phost) {
                    char hb[256] = {0};
                    int port = 80;
                    CFStringGetCString(phost, hb, sizeof(hb), kCFStringEncodingUTF8);
                    if (pport) CFNumberGetValue(pport, kCFNumberIntType, &port);
                    char purl[320] = {0};
                    if (CFEqual(ptype, kCFProxyTypeSOCKS)) {
                        snprintf(purl, sizeof(purl), "socks5h://%s:%d", hb, port);
                    } else {
                        snprintf(purl, sizeof(purl), "http://%s:%d", hb, port);
                    }
                    curl_easy_setopt(easy, CURLOPT_PROXY, purl);
                    xfer->_usedProxy = YES;
                }
            }
        }
        if (proxies) CFRelease(proxies);
        CFRelease(proxyDict);
    }

    /* Submit to curl_multi on _multiQueue */
    dispatch_async(_multiQueue, ^{
        @autoreleasepool {
            if (!_multi || xfer->_cancelled) return;
            curl_multi_add_handle(_multi, easy);
            int running = 0;
            curl_multi_socket_action(_multi, CURL_SOCKET_TIMEOUT, 0, &running);
            _eden_check_multi_info(self);
        }
    });
}

- (void)_cancelCurlTask:(NSURLSessionTask *)task {
    _EdenCurlTransfer *xfer = [[task _curlTransfer] retain];
    if (xfer) {
        xfer->_cancelled = YES;
        dispatch_async(_multiQueue, ^{
            @autoreleasepool {
                if (_multi && xfer->_easy) {
                    curl_multi_remove_handle(_multi, xfer->_easy);
                }
                NSError *ce = [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorCancelled userInfo:nil];
                [task _completeWithData:nil downloadURL:nil response:nil error:ce metrics:nil];
                [xfer release];
            }
        });
    } else {
        NSError *ce = [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorCancelled userInfo:nil];
        [task _completeWithData:nil downloadURL:nil response:nil error:ce metrics:nil];
    }
}

- (void)_taskFinished:(NSURLSessionTask *)task {
    @synchronized(self) {
        [_tasks removeObject:task];
        if (!_acceptingTasks && [_tasks count] == 0 && !_invalidated) {
            _invalidated = YES;
            id del = [_delegate retain];
            [_delegate release];
            _delegate = nil;
            if ([del respondsToSelector:@selector(URLSession:didBecomeInvalidWithError:)]) {
                [self _enqueueDelegateBlock:^{
                    [del URLSession:self didBecomeInvalidWithError:nil];
                    [del release];
                }];
            } else {
                [del release];
            }
        }
    }
}

- (void)finishTasksAndInvalidate {
    @synchronized(self) {
        if (_shared) return;
        _acceptingTasks = NO;
        if ([_tasks count] == 0 && !_invalidated) {
            _invalidated = YES;
            id del = [_delegate retain];
            [_delegate release];
            _delegate = nil;
            if ([del respondsToSelector:@selector(URLSession:didBecomeInvalidWithError:)]) {
                [self _enqueueDelegateBlock:^{
                    [del URLSession:self didBecomeInvalidWithError:nil];
                    [del release];
                }];
            } else {
                [del release];
            }
        }
    }
}

- (void)invalidateAndCancel {
    NSArray *snapshot = nil;
    @synchronized(self) {
        if (_shared) return;
        _acceptingTasks = NO;
        snapshot = [[_tasks copy] autorelease];
    }
    for (NSURLSessionTask *t in snapshot) [t cancel];
    [self finishTasksAndInvalidate];
}

- (void)resetWithCompletionHandler:(void (^)(void))completionHandler {
    [_configuration.URLCache removeAllCachedResponses];
    if (completionHandler) [self _enqueueDelegateBlock:completionHandler];
}

- (void)flushWithCompletionHandler:(void (^)(void))completionHandler {
    if (completionHandler) [self _enqueueDelegateBlock:completionHandler];
}

- (void)getTasksWithCompletionHandler:(void (^)(NSArray *dataTasks, NSArray *uploadTasks, NSArray *downloadTasks))completionHandler {
    if (!completionHandler) return;
    NSMutableArray *dt = [NSMutableArray array], *ut = [NSMutableArray array], *dlt = [NSMutableArray array];
    @synchronized(self) {
        for (NSURLSessionTask *t in _tasks) {
            if ([t _kind] == kEdenTaskKindUpload) [ut addObject:t];
            else if ([t _kind] == kEdenTaskKindDownload) [dlt addObject:t];
            else if ([t _kind] == kEdenTaskKindData) [dt addObject:t];
        }
    }
    void (^cb)(NSArray *, NSArray *, NSArray *) = [completionHandler copy];
    [self _enqueueDelegateBlock:^{ cb(dt, ut, dlt); [cb release]; }];
}

- (void)getAllTasksWithCompletionHandler:(void (^)(NSArray *tasks))completionHandler {
    if (!completionHandler) return;
    NSArray *all = nil;
    @synchronized(self) { all = [[_tasks copy] autorelease]; }
    void (^cb)(NSArray *) = [completionHandler copy];
    [self _enqueueDelegateBlock:^{ cb(all); [cb release]; }];
}

/* --- Task factories --- */

- (NSUInteger)_allocTaskId {
    @synchronized(self) { return _nextTaskIdentifier++; }
}

- (void)_registerTask:(NSURLSessionTask *)task {
    @synchronized(self) { [_tasks addObject:task]; }
}

- (NSURLSessionDataTask *)dataTaskWithRequest:(NSURLRequest *)request {
    NSURLSessionDataTask *t = [[[NSURLSessionDataTask alloc] _initWithSession:self identifier:[self _allocTaskId] request:request kind:kEdenTaskKindData completionHandler:nil] autorelease];
    [self _registerTask:t];
    return t;
}

- (NSURLSessionDataTask *)dataTaskWithURL:(NSURL *)url {
    return [self dataTaskWithRequest:[NSURLRequest requestWithURL:url]];
}

- (NSURLSessionDataTask *)dataTaskWithRequest:(NSURLRequest *)request completionHandler:(void (^)(NSData *data, NSURLResponse *response, NSError *error))completionHandler {
    NSURLSessionDataTask *t = [[[NSURLSessionDataTask alloc] _initWithSession:self identifier:[self _allocTaskId] request:request kind:kEdenTaskKindData completionHandler:completionHandler] autorelease];
    [self _registerTask:t];
    return t;
}

- (NSURLSessionDataTask *)dataTaskWithURL:(NSURL *)url completionHandler:(void (^)(NSData *data, NSURLResponse *response, NSError *error))completionHandler {
    return [self dataTaskWithRequest:[NSURLRequest requestWithURL:url] completionHandler:completionHandler];
}

- (NSURLSessionUploadTask *)uploadTaskWithRequest:(NSURLRequest *)request fromData:(NSData *)bodyData {
    return [self uploadTaskWithRequest:request fromData:bodyData completionHandler:nil];
}

- (NSURLSessionUploadTask *)uploadTaskWithRequest:(NSURLRequest *)request fromData:(NSData *)bodyData completionHandler:(void (^)(NSData *data, NSURLResponse *response, NSError *error))completionHandler {
    NSURLSessionUploadTask *t = [[[NSURLSessionUploadTask alloc] _initWithSession:self identifier:[self _allocTaskId] request:request kind:kEdenTaskKindUpload completionHandler:completionHandler] autorelease];
    [t _setUploadData:bodyData];
    [self _registerTask:t];
    return t;
}

- (NSURLSessionUploadTask *)uploadTaskWithRequest:(NSURLRequest *)request fromFile:(NSURL *)fileURL {
    return [self uploadTaskWithRequest:request fromFile:fileURL completionHandler:nil];
}

- (NSURLSessionUploadTask *)uploadTaskWithRequest:(NSURLRequest *)request fromFile:(NSURL *)fileURL completionHandler:(void (^)(NSData *data, NSURLResponse *response, NSError *error))completionHandler {
    NSData *d = fileURL ? [NSData dataWithContentsOfURL:fileURL] : nil;
    return [self uploadTaskWithRequest:request fromData:d completionHandler:completionHandler];
}

- (NSURLSessionUploadTask *)uploadTaskWithStreamedRequest:(NSURLRequest *)request {
    return [self uploadTaskWithRequest:request fromData:nil completionHandler:nil];
}

- (NSURLSessionDownloadTask *)downloadTaskWithRequest:(NSURLRequest *)request {
    return [self downloadTaskWithRequest:request completionHandler:nil];
}

- (NSURLSessionDownloadTask *)downloadTaskWithURL:(NSURL *)url {
    return [self downloadTaskWithRequest:[NSURLRequest requestWithURL:url] completionHandler:nil];
}

- (NSURLSessionDownloadTask *)downloadTaskWithRequest:(NSURLRequest *)request completionHandler:(void (^)(NSURL *location, NSURLResponse *response, NSError *error))completionHandler {
    NSURLSessionDownloadTask *t = [[[NSURLSessionDownloadTask alloc] _initWithSession:self identifier:[self _allocTaskId] request:request kind:kEdenTaskKindDownload completionHandler:completionHandler] autorelease];
    [self _registerTask:t];
    return t;
}

- (NSURLSessionDownloadTask *)downloadTaskWithURL:(NSURL *)url completionHandler:(void (^)(NSURL *location, NSURLResponse *response, NSError *error))completionHandler {
    return [self downloadTaskWithRequest:[NSURLRequest requestWithURL:url] completionHandler:completionHandler];
}

- (NSURLSessionDownloadTask *)downloadTaskWithResumeData:(NSData *)resumeData {
    (void)resumeData;
    return [self downloadTaskWithRequest:nil completionHandler:nil];
}

- (NSURLSessionStreamTask *)streamTaskWithHostName:(NSString *)hostname port:(NSInteger)port {
    NSURLSessionStreamTask *t = [[[NSURLSessionStreamTask alloc] _initStreamWithSession:self identifier:[self _allocTaskId] host:hostname port:port netService:nil] autorelease];
    [self _registerTask:t];
    return t;
}

- (NSURLSessionStreamTask *)streamTaskWithNetService:(NSNetService *)service {
    NSURLSessionStreamTask *t = [[[NSURLSessionStreamTask alloc] _initStreamWithSession:self identifier:[self _allocTaskId] host:[service hostName] port:[service port] netService:service] autorelease];
    [self _registerTask:t];
    return t;
}

- (NSURLSessionWebSocketTask *)webSocketTaskWithURL:(NSURL *)url {
    return [self webSocketTaskWithRequest:[NSURLRequest requestWithURL:url]];
}

- (NSURLSessionWebSocketTask *)webSocketTaskWithURL:(NSURL *)url protocols:(NSArray *)protocols {
    NSURLSessionWebSocketTask *t = [[[NSURLSessionWebSocketTask alloc] _initWSWithSession:self identifier:[self _allocTaskId] request:[NSURLRequest requestWithURL:url] protocols:protocols] autorelease];
    [self _registerTask:t];
    return t;
}

- (NSURLSessionWebSocketTask *)webSocketTaskWithRequest:(NSURLRequest *)request {
    NSURLSessionWebSocketTask *t = [[[NSURLSessionWebSocketTask alloc] _initWSWithSession:self identifier:[self _allocTaskId] request:request protocols:nil] autorelease];
    [self _registerTask:t];
    return t;
}

@end
