/* ravynOS NSURLSession: API per macOS SDK Foundation/NSURLSession.h (core session, task, data/upload/download tasks, configuration and delegate protocols). */
#import <Foundation/NSObject.h>
#import <Foundation/NSURLRequest.h>
#import <Foundation/NSHTTPCookieStorage.h>

@class NSArray, NSCachedURLResponse, NSCondition, NSData, NSDate, NSDateInterval, NSDictionary, NSError, NSHTTPURLResponse, NSInputStream, NSOutputStream, NSMutableArray, NSMutableData, NSNumber, NSOperationQueue, NSRunLoop, NSThread, NSProgress, NSURLAuthenticationChallenge, NSURLCache, NSURLCredential, NSURLCredentialStorage, NSHTTPCookieStorage, NSURL, NSURLConnection, NSURLResponse, NSURLSession, NSURLSessionStreamTask, NSURLSessionWebSocketTask, NSURLSessionConfiguration, NSURLSessionTask, NSURLSessionTaskMetrics, NSURLSessionTaskTransactionMetrics, NSURLSessionDataTask, NSURLSessionUploadTask, NSURLSessionDownloadTask, NSNetService;

FOUNDATION_EXPORT const int64_t NSURLSessionTransferSizeUnknown;

typedef NSInteger NSURLSessionTaskState;
enum {
    NSURLSessionTaskStateRunning = 0,
    NSURLSessionTaskStateSuspended = 1,
    NSURLSessionTaskStateCanceling = 2,
    NSURLSessionTaskStateCompleted = 3,
};

typedef NSInteger NSURLSessionDelayedRequestDisposition;
enum {
    NSURLSessionDelayedRequestContinueLoading = 0,
    NSURLSessionDelayedRequestUseNewRequest = 1,
    NSURLSessionDelayedRequestCancel = 2,
};

typedef NSInteger NSURLSessionAuthChallengeDisposition;
enum {
    NSURLSessionAuthChallengeUseCredential = 0,
    NSURLSessionAuthChallengePerformDefaultHandling = 1,
    NSURLSessionAuthChallengeCancelAuthenticationChallenge = 2,
    NSURLSessionAuthChallengeRejectProtectionSpace = 3,
};

typedef NSInteger NSURLSessionResponseDisposition;
enum {
    NSURLSessionResponseCancel = 0,
    NSURLSessionResponseAllow = 1,
    NSURLSessionResponseBecomeDownload = 2,
    NSURLSessionResponseBecomeStream = 3,
};

@protocol NSURLSessionDelegate;
@protocol NSURLSessionTaskDelegate;

@interface NSURLSession : NSObject {
    NSURLSessionConfiguration *_configuration;
    id <NSURLSessionDelegate> _delegate;
    NSOperationQueue *_delegateQueue;
    NSMutableArray *_tasks;
    NSUInteger _nextTaskIdentifier;
    NSThread *_workerThread;
    NSRunLoop *_workerRunLoop;
    NSCondition *_workerCondition;
    BOOL _workerReady;
    BOOL _workerStop;
    BOOL _invalidated;
    BOOL _acceptingTasks;
    BOOL _shared;
    NSString *_sessionDescription;
}

@property (class, readonly, strong) NSURLSession *sharedSession;

+ (NSURLSession *)sessionWithConfiguration:(NSURLSessionConfiguration *)configuration;
+ (NSURLSession *)sessionWithConfiguration:(NSURLSessionConfiguration *)configuration delegate:(id <NSURLSessionDelegate>)delegate delegateQueue:(NSOperationQueue *)queue;

@property (readonly, retain) NSOperationQueue *delegateQueue;
@property (nullable, readonly, retain) id <NSURLSessionDelegate> delegate;
@property (readonly, copy) NSURLSessionConfiguration *configuration;
@property (nullable, copy) NSString *sessionDescription;

- (void)finishTasksAndInvalidate;
- (void)invalidateAndCancel;
- (void)resetWithCompletionHandler:(void (^)(void))completionHandler;
- (void)flushWithCompletionHandler:(void (^)(void))completionHandler;
- (void)getTasksWithCompletionHandler:(void (^)(NSArray *dataTasks, NSArray *uploadTasks, NSArray *downloadTasks))completionHandler;
- (void)getAllTasksWithCompletionHandler:(void (^)(NSArray *tasks))completionHandler;

- (NSURLSessionDataTask *)dataTaskWithRequest:(NSURLRequest *)request;
- (NSURLSessionDataTask *)dataTaskWithURL:(NSURL *)url;
- (NSURLSessionUploadTask *)uploadTaskWithRequest:(NSURLRequest *)request fromFile:(NSURL *)fileURL;
- (NSURLSessionUploadTask *)uploadTaskWithRequest:(NSURLRequest *)request fromData:(NSData *)bodyData;
- (NSURLSessionUploadTask *)uploadTaskWithStreamedRequest:(NSURLRequest *)request;
- (NSURLSessionDownloadTask *)downloadTaskWithRequest:(NSURLRequest *)request;
- (NSURLSessionDownloadTask *)downloadTaskWithURL:(NSURL *)url;
- (NSURLSessionDownloadTask *)downloadTaskWithResumeData:(NSData *)resumeData;
- (NSURLSessionStreamTask *)streamTaskWithHostName:(NSString *)hostname port:(NSInteger)port;
- (NSURLSessionStreamTask *)streamTaskWithNetService:(NSNetService *)service;
- (NSURLSessionWebSocketTask *)webSocketTaskWithURL:(NSURL *)url;
- (NSURLSessionWebSocketTask *)webSocketTaskWithURL:(NSURL *)url protocols:(NSArray *)protocols;
- (NSURLSessionWebSocketTask *)webSocketTaskWithRequest:(NSURLRequest *)request;

@end

@interface NSURLSession (NSURLSessionAsynchronousConvenience)
- (NSURLSessionDataTask *)dataTaskWithRequest:(NSURLRequest *)request completionHandler:(void (^)(NSData *data, NSURLResponse *response, NSError *error))completionHandler;
- (NSURLSessionDataTask *)dataTaskWithURL:(NSURL *)url completionHandler:(void (^)(NSData *data, NSURLResponse *response, NSError *error))completionHandler;
- (NSURLSessionUploadTask *)uploadTaskWithRequest:(NSURLRequest *)request fromFile:(NSURL *)fileURL completionHandler:(void (^)(NSData *data, NSURLResponse *response, NSError *error))completionHandler;
- (NSURLSessionUploadTask *)uploadTaskWithRequest:(NSURLRequest *)request fromData:(NSData *)bodyData completionHandler:(void (^)(NSData *data, NSURLResponse *response, NSError *error))completionHandler;
- (NSURLSessionDownloadTask *)downloadTaskWithRequest:(NSURLRequest *)request completionHandler:(void (^)(NSURL *location, NSURLResponse *response, NSError *error))completionHandler;
- (NSURLSessionDownloadTask *)downloadTaskWithURL:(NSURL *)url completionHandler:(void (^)(NSURL *location, NSURLResponse *response, NSError *error))completionHandler;
@end

@interface NSURLSessionTask : NSObject <NSCopying> {
    NSURLSession *_session;
    NSUInteger _taskIdentifier;
    NSURLRequest *_originalRequest;
    NSURLRequest *_currentRequest;
    NSURLResponse *_response;
    NSError *_error;
    NSURLSessionTaskState _state;
    NSInteger _suspendCount;
    id <NSURLSessionTaskDelegate> _delegate;
    NSProgress *_progress;
    NSDate *_earliestBeginDate;
    int64_t _countOfBytesClientExpectsToSend;
    int64_t _countOfBytesClientExpectsToReceive;
    int64_t _countOfBytesSent;
    int64_t _countOfBytesReceived;
    int64_t _countOfBytesExpectedToSend;
    int64_t _countOfBytesExpectedToReceive;
    NSString *_taskDescription;
    float _priority;
    BOOL _prefersIncrementalDelivery;
    NSURLConnection *_connection;
    NSMutableData *_receivedData;
    id _completionHandler;
    NSURL *_downloadLocation;
    NSInteger _kind;
    BOOL _finished;
    BOOL _metricsDelivered;
    int64_t _resumeOffset;
    NSURLSessionTaskMetrics *_taskMetrics;
    NSURLSessionTaskTransactionMetrics *_transactionMetrics;
}

@property (readonly) NSUInteger taskIdentifier;
@property (nullable, readonly, copy) NSURLRequest *originalRequest;
@property (nullable, readonly, copy) NSURLRequest *currentRequest;
@property (nullable, readonly, copy) NSURLResponse *response;
@property (nullable, retain) id <NSURLSessionTaskDelegate> delegate;
@property (readonly, strong) NSProgress *progress;
@property (nullable, copy) NSDate *earliestBeginDate;
@property int64_t countOfBytesClientExpectsToSend;
@property int64_t countOfBytesClientExpectsToReceive;
@property (readonly) int64_t countOfBytesSent;
@property (readonly) int64_t countOfBytesReceived;
@property (readonly) int64_t countOfBytesExpectedToSend;
@property (readonly) int64_t countOfBytesExpectedToReceive;
@property (nullable, copy) NSString *taskDescription;
- (void)cancel;
@property (readonly) NSURLSessionTaskState state;
@property (nullable, readonly, copy) NSError *error;
- (void)suspend;
- (void)resume;
@property float priority;
@property BOOL prefersIncrementalDelivery;

@end

@interface NSURLSessionDataTask : NSURLSessionTask
@end

@interface NSURLSessionUploadTask : NSURLSessionDataTask
- (void)cancelByProducingResumeData:(void (^)(NSData *resumeData))completionHandler;
@end

@interface NSURLSessionDownloadTask : NSURLSessionTask
- (void)cancelByProducingResumeData:(void (^)(NSData *resumeData))completionHandler;
@end

@interface NSURLSessionStreamTask : NSURLSessionTask {
    NSString *_streamHost;
    NSInteger _streamPort;
    int _streamFD;
    id _streamLock;
    NSMutableArray *_streamOps;
    BOOL _streamStopping;
    BOOL _streamConnected;
    BOOL _streamReadClosed;
    BOOL _streamWriteClosed;
    void *_streamThread;
    void *_streamSSL;
    BOOL _streamSecureFromStart;
}
- (void)readDataOfMinLength:(NSUInteger)minBytes maxLength:(NSUInteger)maxBytes timeout:(NSTimeInterval)timeout completionHandler:(void (^)(NSData *data, BOOL atEOF, NSError *error))completionHandler;
- (void)writeData:(NSData *)data timeout:(NSTimeInterval)timeout completionHandler:(void (^)(NSError *error))completionHandler;
- (void)captureStreams;
- (void)closeWrite;
- (void)closeRead;
- (void)startSecureConnection;
- (void)stopSecureConnection;
@end

typedef NSInteger NSURLSessionWebSocketMessageType;
enum {
    NSURLSessionWebSocketMessageTypeData = 0,
    NSURLSessionWebSocketMessageTypeString = 1,
};

@interface NSURLSessionWebSocketMessage : NSObject {
    NSURLSessionWebSocketMessageType _type;
    NSData *_data;
    NSString *_string;
}
- (instancetype)initWithData:(NSData *)data;
- (instancetype)initWithString:(NSString *)string;
@property (readonly) NSURLSessionWebSocketMessageType type;
@property (nullable, readonly, copy) NSData *data;
@property (nullable, readonly, copy) NSString *string;
@end

typedef NSInteger NSURLSessionWebSocketCloseCode;
enum {
    NSURLSessionWebSocketCloseCodeInvalid = 0,
    NSURLSessionWebSocketCloseCodeNormalClosure = 1000,
    NSURLSessionWebSocketCloseCodeGoingAway = 1001,
    NSURLSessionWebSocketCloseCodeProtocolError = 1002,
    NSURLSessionWebSocketCloseCodeUnsupportedData = 1003,
    NSURLSessionWebSocketCloseCodeNoStatusReceived = 1005,
    NSURLSessionWebSocketCloseCodeAbnormalClosure = 1006,
    NSURLSessionWebSocketCloseCodeInvalidFramePayloadData = 1007,
    NSURLSessionWebSocketCloseCodePolicyViolation = 1008,
    NSURLSessionWebSocketCloseCodeMessageTooBig = 1009,
    NSURLSessionWebSocketCloseCodeMandatoryExtensionMissing = 1010,
    NSURLSessionWebSocketCloseCodeInternalServerError = 1011,
    NSURLSessionWebSocketCloseCodeTLSHandshakeFailure = 1015,
};

@protocol NSURLSessionWebSocketDelegate;

@interface NSURLSessionWebSocketTask : NSURLSessionTask {
    NSURLSessionStreamTask *_streamTask;
    NSArray *_requestedProtocols;
    NSString *_webSocketKey;
    NSString *_negotiatedProtocol;
    NSURLSessionWebSocketCloseCode _closeCode;
    NSData *_closeReason;
    NSInteger _maximumMessageSize;
    NSMutableData *_readBuffer;
    NSMutableData *_messageBuffer;
    NSInteger _messageOpcode;
    NSMutableArray *_receiveHandlers;
    NSMutableArray *_completedMessages;
    NSMutableArray *_pongHandlers;
    BOOL _opened;
    BOOL _closed;
}
- (void)sendMessage:(NSURLSessionWebSocketMessage *)message completionHandler:(void (^)(NSError *error))completionHandler;
- (void)receiveMessageWithCompletionHandler:(void (^)(NSURLSessionWebSocketMessage *message, NSError *error))completionHandler;
- (void)sendPingWithPongReceiveHandler:(void (^)(NSError *error))pongReceiveHandler;
- (void)cancelWithCloseCode:(NSURLSessionWebSocketCloseCode)closeCode reason:(NSData *)reason;
@property NSInteger maximumMessageSize;
@property (readonly) NSURLSessionWebSocketCloseCode closeCode;
@property (nullable, readonly, copy) NSData *closeReason;
@end

@interface NSURLSessionConfiguration : NSObject <NSCopying> {
    NSString *_identifier;
    NSURLRequestCachePolicy _requestCachePolicy;
    NSTimeInterval _timeoutIntervalForRequest;
    NSTimeInterval _timeoutIntervalForResource;
    NSURLRequestNetworkServiceType _networkServiceType;
    BOOL _allowsCellularAccess;
    BOOL _allowsExpensiveNetworkAccess;
    BOOL _allowsConstrainedNetworkAccess;
    BOOL _waitsForConnectivity;
    BOOL _discretionary;
    NSString *_sharedContainerIdentifier;
    BOOL _sessionSendsLaunchEvents;
    NSDictionary *_connectionProxyDictionary;
    BOOL _HTTPShouldUsePipelining;
    BOOL _HTTPShouldSetCookies;
    NSHTTPCookieAcceptPolicy _HTTPCookieAcceptPolicy;
    NSDictionary *_HTTPAdditionalHeaders;
    NSInteger _HTTPMaximumConnectionsPerHost;
    NSHTTPCookieStorage *_HTTPCookieStorage;
    NSURLCredentialStorage *_URLCredentialStorage;
    NSURLCache *_URLCache;
    NSArray *_protocolClasses;
}

@property (class, readonly, strong) NSURLSessionConfiguration *defaultSessionConfiguration;
@property (class, readonly, strong) NSURLSessionConfiguration *ephemeralSessionConfiguration;
+ (NSURLSessionConfiguration *)backgroundSessionConfigurationWithIdentifier:(NSString *)identifier;

@property (nullable, readonly, copy) NSString *identifier;
@property NSURLRequestCachePolicy requestCachePolicy;
@property NSTimeInterval timeoutIntervalForRequest;
@property NSTimeInterval timeoutIntervalForResource;
@property NSURLRequestNetworkServiceType networkServiceType;
@property BOOL allowsCellularAccess;
@property BOOL allowsExpensiveNetworkAccess;
@property BOOL allowsConstrainedNetworkAccess;
@property BOOL waitsForConnectivity;
@property (getter=isDiscretionary) BOOL discretionary;
@property (nullable, copy) NSString *sharedContainerIdentifier;
@property BOOL sessionSendsLaunchEvents;
@property (nullable, copy) NSDictionary *connectionProxyDictionary;
@property BOOL HTTPShouldUsePipelining;
@property BOOL HTTPShouldSetCookies;
@property NSHTTPCookieAcceptPolicy HTTPCookieAcceptPolicy;
@property (nullable, copy) NSDictionary *HTTPAdditionalHeaders;
@property NSInteger HTTPMaximumConnectionsPerHost;
@property (nullable, retain) NSHTTPCookieStorage *HTTPCookieStorage;
@property (nullable, retain) NSURLCredentialStorage *URLCredentialStorage;
@property (nullable, retain) NSURLCache *URLCache;
@property (nullable, copy) NSArray *protocolClasses;

@end

FOUNDATION_EXPORT const float NSURLSessionTaskPriorityDefault;
FOUNDATION_EXPORT const float NSURLSessionTaskPriorityLow;
FOUNDATION_EXPORT const float NSURLSessionTaskPriorityHigh;

@protocol NSURLSessionDelegate <NSObject>
@optional
- (void)URLSession:(NSURLSession *)session didBecomeInvalidWithError:(NSError *)error;
- (void)URLSession:(NSURLSession *)session didReceiveChallenge:(NSURLAuthenticationChallenge *)challenge completionHandler:(void (^)(NSURLSessionAuthChallengeDisposition disposition, NSURLCredential *credential))completionHandler;
- (void)URLSessionDidFinishEventsForBackgroundURLSession:(NSURLSession *)session;
@end

@protocol NSURLSessionTaskDelegate <NSURLSessionDelegate>
@optional
- (void)URLSession:(NSURLSession *)session didCreateTask:(NSURLSessionTask *)task;
- (void)URLSession:(NSURLSession *)session task:(NSURLSessionTask *)task willBeginDelayedRequest:(NSURLRequest *)request completionHandler:(void (^)(NSURLSessionDelayedRequestDisposition disposition, NSURLRequest *newRequest))completionHandler;
- (void)URLSession:(NSURLSession *)session taskIsWaitingForConnectivity:(NSURLSessionTask *)task;
- (void)URLSession:(NSURLSession *)session task:(NSURLSessionTask *)task willPerformHTTPRedirection:(NSHTTPURLResponse *)response newRequest:(NSURLRequest *)request completionHandler:(void (^)(NSURLRequest *request))completionHandler;
- (void)URLSession:(NSURLSession *)session task:(NSURLSessionTask *)task didReceiveChallenge:(NSURLAuthenticationChallenge *)challenge completionHandler:(void (^)(NSURLSessionAuthChallengeDisposition disposition, NSURLCredential *credential))completionHandler;
- (void)URLSession:(NSURLSession *)session task:(NSURLSessionTask *)task needNewBodyStream:(void (^)(NSInputStream *bodyStream))completionHandler;
- (void)URLSession:(NSURLSession *)session task:(NSURLSessionTask *)task didSendBodyData:(int64_t)bytesSent totalBytesSent:(int64_t)totalBytesSent totalBytesExpectedToSend:(int64_t)totalBytesExpectedToSend;
- (void)URLSession:(NSURLSession *)session task:(NSURLSessionTask *)task didFinishCollectingMetrics:(NSURLSessionTaskMetrics *)metrics;
- (void)URLSession:(NSURLSession *)session task:(NSURLSessionTask *)task didCompleteWithError:(NSError *)error;
@end

@protocol NSURLSessionDataDelegate <NSURLSessionTaskDelegate>
@optional
- (void)URLSession:(NSURLSession *)session dataTask:(NSURLSessionDataTask *)dataTask didReceiveResponse:(NSURLResponse *)response completionHandler:(void (^)(NSURLSessionResponseDisposition disposition))completionHandler;
- (void)URLSession:(NSURLSession *)session dataTask:(NSURLSessionDataTask *)dataTask didBecomeDownloadTask:(NSURLSessionDownloadTask *)downloadTask;
- (void)URLSession:(NSURLSession *)session dataTask:(NSURLSessionDataTask *)dataTask didReceiveData:(NSData *)data;
- (void)URLSession:(NSURLSession *)session dataTask:(NSURLSessionDataTask *)dataTask willCacheResponse:(NSCachedURLResponse *)proposedResponse completionHandler:(void (^)(NSCachedURLResponse *cachedResponse))completionHandler;
@end

@protocol NSURLSessionDownloadDelegate <NSURLSessionTaskDelegate>
- (void)URLSession:(NSURLSession *)session downloadTask:(NSURLSessionDownloadTask *)downloadTask didFinishDownloadingToURL:(NSURL *)location;
@optional
- (void)URLSession:(NSURLSession *)session downloadTask:(NSURLSessionDownloadTask *)downloadTask didWriteData:(int64_t)bytesWritten totalBytesWritten:(int64_t)totalBytesWritten totalBytesExpectedToWrite:(int64_t)totalBytesExpectedToWrite;
- (void)URLSession:(NSURLSession *)session downloadTask:(NSURLSessionDownloadTask *)downloadTask didResumeAtOffset:(int64_t)fileOffset expectedTotalBytes:(int64_t)expectedTotalBytes;
@end

@protocol NSURLSessionWebSocketDelegate <NSURLSessionTaskDelegate>
@optional
- (void)URLSession:(NSURLSession *)session webSocketTask:(NSURLSessionWebSocketTask *)webSocketTask didOpenWithProtocol:(NSString *)protocol;
- (void)URLSession:(NSURLSession *)session webSocketTask:(NSURLSessionWebSocketTask *)webSocketTask didCloseWithCode:(NSURLSessionWebSocketCloseCode)closeCode reason:(NSData *)reason;
@end

@protocol NSURLSessionStreamDelegate <NSURLSessionTaskDelegate>
@optional
- (void)URLSession:(NSURLSession *)session readClosedForStreamTask:(NSURLSessionStreamTask *)streamTask;
- (void)URLSession:(NSURLSession *)session writeClosedForStreamTask:(NSURLSessionStreamTask *)streamTask;
- (void)URLSession:(NSURLSession *)session betterRouteDiscoveredForStreamTask:(NSURLSessionStreamTask *)streamTask;
- (void)URLSession:(NSURLSession *)session streamTask:(NSURLSessionStreamTask *)streamTask didBecomeInputStream:(NSInputStream *)inputStream outputStream:(NSOutputStream *)outputStream;
@end

typedef NSInteger NSURLSessionTaskMetricsResourceFetchType;
enum {
    NSURLSessionTaskMetricsResourceFetchTypeUnknown = 0,
    NSURLSessionTaskMetricsResourceFetchTypeNetworkLoad = 1,
    NSURLSessionTaskMetricsResourceFetchTypeServerPush = 2,
    NSURLSessionTaskMetricsResourceFetchTypeLocalCache = 3,
};

typedef NSInteger NSURLSessionTaskMetricsDomainResolutionProtocol;
enum {
    NSURLSessionTaskMetricsDomainResolutionProtocolUnknown = 0,
    NSURLSessionTaskMetricsDomainResolutionProtocolUDP = 1,
    NSURLSessionTaskMetricsDomainResolutionProtocolTCP = 2,
    NSURLSessionTaskMetricsDomainResolutionProtocolTLS = 3,
    NSURLSessionTaskMetricsDomainResolutionProtocolHTTPS = 4,
};

@interface NSURLSessionTaskTransactionMetrics : NSObject {
    NSURLRequest * _request;
    NSURLResponse * _response;
    NSDate * _fetchStartDate;
    NSDate * _domainLookupStartDate;
    NSDate * _domainLookupEndDate;
    NSDate * _connectStartDate;
    NSDate * _secureConnectionStartDate;
    NSDate * _secureConnectionEndDate;
    NSDate * _connectEndDate;
    NSDate * _requestStartDate;
    NSDate * _requestEndDate;
    NSDate * _responseStartDate;
    NSDate * _responseEndDate;
    NSString * _networkProtocolName;
    BOOL _proxyConnection;
    BOOL _reusedConnection;
    NSURLSessionTaskMetricsResourceFetchType _resourceFetchType;
    int64_t _countOfRequestHeaderBytesSent;
    int64_t _countOfRequestBodyBytesSent;
    int64_t _countOfRequestBodyBytesBeforeEncoding;
    int64_t _countOfResponseHeaderBytesReceived;
    int64_t _countOfResponseBodyBytesReceived;
    int64_t _countOfResponseBodyBytesAfterDecoding;
    NSString * _localAddress;
    NSNumber * _localPort;
    NSString * _remoteAddress;
    NSNumber * _remotePort;
    NSNumber * _negotiatedTLSProtocolVersion;
    NSNumber * _negotiatedTLSCipherSuite;
    BOOL _cellular;
    BOOL _expensive;
    BOOL _constrained;
    BOOL _multipath;
    NSURLSessionTaskMetricsDomainResolutionProtocol _domainResolutionProtocol;
}
@property (nullable, readonly) NSURLRequest *request;
@property (nullable, readonly) NSURLResponse *response;
@property (nullable, readonly) NSDate *fetchStartDate;
@property (nullable, readonly) NSDate *domainLookupStartDate;
@property (nullable, readonly) NSDate *domainLookupEndDate;
@property (nullable, readonly) NSDate *connectStartDate;
@property (nullable, readonly) NSDate *secureConnectionStartDate;
@property (nullable, readonly) NSDate *secureConnectionEndDate;
@property (nullable, readonly) NSDate *connectEndDate;
@property (nullable, readonly) NSDate *requestStartDate;
@property (nullable, readonly) NSDate *requestEndDate;
@property (nullable, readonly) NSDate *responseStartDate;
@property (nullable, readonly) NSDate *responseEndDate;
@property (nullable, readonly) NSString *networkProtocolName;
@property (getter=isProxyConnection, readonly) BOOL proxyConnection;
@property (getter=isReusedConnection, readonly) BOOL reusedConnection;
@property (readonly) NSURLSessionTaskMetricsResourceFetchType resourceFetchType;
@property (readonly) int64_t countOfRequestHeaderBytesSent;
@property (readonly) int64_t countOfRequestBodyBytesSent;
@property (readonly) int64_t countOfRequestBodyBytesBeforeEncoding;
@property (readonly) int64_t countOfResponseHeaderBytesReceived;
@property (readonly) int64_t countOfResponseBodyBytesReceived;
@property (readonly) int64_t countOfResponseBodyBytesAfterDecoding;
@property (nullable, readonly) NSString *localAddress;
@property (nullable, readonly) NSNumber *localPort;
@property (nullable, readonly) NSString *remoteAddress;
@property (nullable, readonly) NSNumber *remotePort;
@property (nullable, readonly) NSNumber *negotiatedTLSProtocolVersion;
@property (nullable, readonly) NSNumber *negotiatedTLSCipherSuite;
@property (getter=isCellular, readonly) BOOL cellular;
@property (getter=isExpensive, readonly) BOOL expensive;
@property (getter=isConstrained, readonly) BOOL constrained;
@property (getter=isMultipath, readonly) BOOL multipath;
@property (readonly) NSURLSessionTaskMetricsDomainResolutionProtocol domainResolutionProtocol;
@end

@interface NSURLSessionTaskMetrics : NSObject {
    NSArray *_transactionMetrics;
    NSDateInterval *_taskInterval;
    NSUInteger _redirectCount;
}
@property (copy, readonly) NSArray *transactionMetrics;
@property (copy, readonly) NSDateInterval *taskInterval;
@property (assign, readonly) NSUInteger redirectCount;
@end
