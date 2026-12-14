// SPDX-License-Identifier: MPL-2.0
// F47 NSURLSession differential probe. Runs against the host Foundation, and
// against ravynOS Foundation with DYLD_FRAMEWORK_PATH. A loopback HTTP server
// (pthread + BSD sockets) gives deterministic responses.

#import <Foundation/Foundation.h>
#include <pthread.h>
#include <unistd.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <signal.h>
#include <execinfo.h>
#include <netinet/in.h>
#include <sys/socket.h>

static int gServerFD = -1;
static int gPort = 0;
static pthread_mutex_t gLock = PTHREAD_MUTEX_INITIALIZER;
static char gLastPath[256] = "";
static char gLastMethod[16] = "";
static char gLastBody[1024];
static size_t gLastBodyLen = 0;

static NSCondition *gCond = nil;
static int gSignals = 0;
static int gGeneration = 0;
static NSURL *gDownloadURL = nil;

static void oncrash(int sig)
{
    void *frames[64];
    int n = backtrace(frames, 64);
    backtrace_symbols_fd(frames, n, 2);
    _exit(128 + sig);
}

static void beginTest(void)
{
    [gCond lock];
    gGeneration++;
    gSignals = 0;
    [gCond unlock];
}

static void signalDone(void)
{
    [gCond lock];
    gSignals++;
    [gCond broadcast];
    [gCond unlock];
}

static void waitDone(void)
{
    [gCond lock];
    int generation = gGeneration;
    while (gSignals == 0 && gGeneration == generation)
        [gCond wait];
    gSignals--;
    [gCond unlock];
}

static void sendAll(int fd, const void *buf, size_t len)
{
    const char *p = buf;
    while (len > 0) {
        ssize_t n = write(fd, p, len);
        if (n <= 0)
            return;
        p += n;
        len -= (size_t)n;
    }
}

static void respond(int fd, int code, const char *reason, const char *ctype, const void *body, size_t len, const char *extra)
{
    char hdr[1024];
    int h = snprintf(hdr, sizeof hdr, "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nConnection: close\r\n%s\r\n",
                     code, reason, ctype, len, extra ? extra : "");
    sendAll(fd, hdr, (size_t)h);
    if (len)
        sendAll(fd, body, len);
}

static void *serverMain(void *arg)
{
    for (;;) {
        int fd = accept(gServerFD, NULL, NULL);
        if (fd < 0)
            break;
        char req[32768];
        size_t total = 0;
        long contentLength = -1;
        char *hdrEnd = NULL;
        for (;;) {
            ssize_t n = recv(fd, req + total, sizeof(req) - 1 - total, 0);
            if (n <= 0)
                break;
            total += (size_t)n;
            req[total] = 0;
            if (!hdrEnd)
                hdrEnd = strstr(req, "\r\n\r\n");
            if (hdrEnd && contentLength < 0) {
                char *cl = strcasestr(req, "Content-Length:");
                contentLength = cl ? atol(cl + 15) : 0;
            }
            if (hdrEnd && contentLength >= 0 && (long)(total - (size_t)(hdrEnd + 4 - req)) >= contentLength)
                break;
        }
        char method[16] = "?", path[256] = "/";
        if (total)
            sscanf(req, "%15s %255s", method, path);
        const char *body = "";
        size_t bodyLen = 0;
        if (hdrEnd && contentLength > 0) {
            body = hdrEnd + 4;
            bodyLen = (size_t)contentLength;
        }
        pthread_mutex_lock(&gLock);
        snprintf(gLastMethod, sizeof gLastMethod, "%s", method);
        snprintf(gLastPath, sizeof gLastPath, "%s", path);
        size_t copy = bodyLen < sizeof gLastBody ? bodyLen : sizeof gLastBody;
        memcpy(gLastBody, body, copy);
        gLastBodyLen = copy;
        pthread_mutex_unlock(&gLock);

        if (strcmp(path, "/redirect") == 0)
            respond(fd, 302, "Found", "text/plain", "moved", 5, "Location: /hello\r\n");
        else if (strcmp(path, "/missing") == 0)
            respond(fd, 404, "Not Found", "text/plain", "not found", 9, NULL);
        else if (strcmp(path, "/echo") == 0)
            respond(fd, 200, "OK", "application/octet-stream", body, bodyLen, NULL);
        else if (strcmp(path, "/slow") == 0) {
            usleep(400000);
            respond(fd, 200, "OK", "text/plain", "slow", 4, NULL);
        } else
            respond(fd, 200, "OK", "text/plain", "hello world", 11, NULL);
        close(fd);
    }
    return NULL;
}

static void startServer(void)
{
    gServerFD = socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    setsockopt(gServerFD, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof addr);
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    bind(gServerFD, (struct sockaddr *)&addr, sizeof addr);
    socklen_t alen = sizeof addr;
    getsockname(gServerFD, (struct sockaddr *)&addr, &alen);
    gPort = ntohs(addr.sin_port);
    listen(gServerFD, 16);
    pthread_t th;
    pthread_create(&th, NULL, serverMain, NULL);
    pthread_detach(th);
}

static NSURL *serverURL(const char *path)
{
    return [NSURL URLWithString:[NSString stringWithFormat:@"http://127.0.0.1:%d%s", gPort, path]];
}

@interface F47Recorder : NSObject <NSURLSessionDataDelegate, NSURLSessionDownloadDelegate> {
    NSMutableArray *_events;
    NSLock *_lock;
}
- (void)add:(NSString *)event;
- (NSArray *)events;
- (void)clear;
@end

@implementation F47Recorder

- (id)init
{
    self = [super init];
    if (self) {
        _events = [[NSMutableArray alloc] init];
        _lock = [[NSLock alloc] init];
    }
    return self;
}

- (void)add:(NSString *)event
{
    [_lock lock];
    [_events addObject:event];
    [_lock unlock];
}

- (NSArray *)events
{
    NSArray *result;
    [_lock lock];
    result = [_events copy];
    [_lock unlock];
    return result;
}

- (void)clear
{
    [_lock lock];
    [_events removeAllObjects];
    [_lock unlock];
}

- (void)URLSession:(NSURLSession *)session dataTask:(NSURLSessionDataTask *)task didReceiveResponse:(NSURLResponse *)response completionHandler:(void (^)(NSURLSessionResponseDisposition))completionHandler
{
    [self add:[NSString stringWithFormat:@"response(%ld)", (long)[(NSHTTPURLResponse *)response statusCode]]];
    completionHandler(NSURLSessionResponseAllow);
}

- (void)URLSession:(NSURLSession *)session dataTask:(NSURLSessionDataTask *)task didReceiveData:(NSData *)data
{
    [self add:[NSString stringWithFormat:@"data(%lu)", (unsigned long)[data length]]];
}

- (void)URLSession:(NSURLSession *)session task:(NSURLSessionTask *)task willPerformHTTPRedirection:(NSHTTPURLResponse *)response newRequest:(NSURLRequest *)request completionHandler:(void (^)(NSURLRequest *))completionHandler
{
    [self add:[NSString stringWithFormat:@"redirect(%ld %s)", (long)[response statusCode], [[[request URL] path] UTF8String]]];
    completionHandler(request);
}

- (void)URLSession:(NSURLSession *)session task:(NSURLSessionTask *)task didSendBodyData:(int64_t)bytesSent totalBytesSent:(int64_t)totalBytesSent totalBytesExpectedToSend:(int64_t)totalBytesExpectedToSend
{
    [self add:[NSString stringWithFormat:@"send(%lld/%lld)", totalBytesSent, totalBytesExpectedToSend]];
}

- (void)URLSession:(NSURLSession *)session task:(NSURLSessionTask *)task didCompleteWithError:(NSError *)error
{
    [self add:[NSString stringWithFormat:@"complete(%s/%ld)", error ? [[error domain] UTF8String] : "nil", error ? (long)[error code] : 0]];
    signalDone();
}

- (void)URLSession:(NSURLSession *)session downloadTask:(NSURLSessionDownloadTask *)task didFinishDownloadingToURL:(NSURL *)location
{
    NSString *content = [NSString stringWithContentsOfURL:location encoding:NSUTF8StringEncoding error:NULL];
    gDownloadURL = location;
    [self add:[NSString stringWithFormat:@"finish(exists=%d content=%@)", [[NSFileManager defaultManager] fileExistsAtPath:[location path]], content]];
}

- (void)URLSession:(NSURLSession *)session downloadTask:(NSURLSessionDownloadTask *)task didWriteData:(int64_t)bytesWritten totalBytesWritten:(int64_t)totalBytesWritten totalBytesExpectedToWrite:(int64_t)totalBytesExpectedToWrite
{
    [self add:@"write"];
}

- (void)URLSession:(NSURLSession *)session didBecomeInvalidWithError:(NSError *)error
{
    [self add:[NSString stringWithFormat:@"invalid(%s/%ld)", error ? [[error domain] UTF8String] : "nil", error ? (long)[error code] : 0]];
    signalDone();
}

@end

static NSString *joinEvents(NSArray *events)
{
    NSMutableArray *kept = [NSMutableArray array];
    NSString *previousHead = nil;
    for (NSString *e in events) {
        NSRange r = [e rangeOfString:@"("];
        NSString *head = r.location == NSNotFound ? e : [e substringToIndex:r.location];
        BOOL collapsible = [head isEqualToString:@"data"] || [head isEqualToString:@"write"] || [head isEqualToString:@"send"];
        if (collapsible && [previousHead isEqualToString:head]) {
            [kept removeLastObject];
            [kept addObject:[head isEqualToString:@"data"] || [head isEqualToString:@"write"] ? head : e];
        } else {
            [kept addObject:collapsible ? head : e];
        }
        previousHead = head;
    }
    return [kept componentsJoinedByString:@","];
}

static void printURLResponse(const char *label, NSURLResponse *response)
{
    if (response == nil) {
        printf("U %s=nil\n", label);
        return;
    }
    printf("U %s=%ld %s %lld %s\n", label, [response isKindOfClass:[NSHTTPURLResponse class]] ? (long)[(NSHTTPURLResponse *)response statusCode] : 0L,
           [[response MIMEType] UTF8String] ?: "nil", (long long)[response expectedContentLength],
           [[[response URL] path] UTF8String] ?: "nil");
}

int main(void)
{
    @autoreleasepool {
        setvbuf(stdout, NULL, _IONBF, 0);
        signal(SIGSEGV, oncrash);
        signal(SIGBUS, oncrash);
        gCond = [[NSCondition alloc] init];
        startServer();

        NSURLSessionConfiguration *def = [NSURLSessionConfiguration defaultSessionConfiguration];
        printf("U cfg.cachePolicy=%ld\n", (long)[def requestCachePolicy]);
        printf("U cfg.timeoutRequest=%.1f\n", [def timeoutIntervalForRequest]);
        printf("U cfg.timeoutResource=%.1f\n", [def timeoutIntervalForResource]);
        printf("U cfg.allowsCellular=%d\n", [def allowsCellularAccess]);
        printf("U cfg.allowsExpensive=%d\n", [def allowsExpensiveNetworkAccess]);
        printf("U cfg.allowsConstrained=%d\n", [def allowsConstrainedNetworkAccess]);
        printf("U cfg.waitsForConnectivity=%d\n", [def waitsForConnectivity]);
        printf("U cfg.discretionary=%d\n", [def isDiscretionary]);
        printf("U cfg.pipelining=%d\n", [def HTTPShouldUsePipelining]);
        printf("U cfg.setCookies=%d\n", [def HTTPShouldSetCookies]);
        printf("U cfg.cookieAccept=%ld\n", (long)[def HTTPCookieAcceptPolicy]);
        printf("U cfg.maxConnPerHost=%ld\n", (long)[def HTTPMaximumConnectionsPerHost]);
        printf("U cfg.identifier=%s\n", [def identifier] ? "set" : "nil");
        printf("U cfg.headers=%s\n", [def HTTPAdditionalHeaders] ? "set" : "nil");
        printf("U cfg.newEachTime=%d\n", [NSURLSessionConfiguration defaultSessionConfiguration] != [NSURLSessionConfiguration defaultSessionConfiguration]);
        def.timeoutIntervalForRequest = 12.5;
        NSURLSessionConfiguration *cfgCopy = [def copy];
        def.timeoutIntervalForRequest = 99;
        printf("U cfg.copyIndependent=%d copyTimeout=%.1f\n", [cfgCopy timeoutIntervalForRequest] != [def timeoutIntervalForRequest], [cfgCopy timeoutIntervalForRequest]);

        NSURLSession *shared = [NSURLSession sharedSession];
        printf("U shared.same=%d delegateNil=%d queueSerial=%d\n", shared == [NSURLSession sharedSession], [shared delegate] == nil,
               [[shared delegateQueue] maxConcurrentOperationCount] == 1);
        printf("U priority=%.2f/%.2f/%.2f sizeUnknown=%lld\n", NSURLSessionTaskPriorityDefault, NSURLSessionTaskPriorityLow, NSURLSessionTaskPriorityHigh, (long long)NSURLSessionTransferSizeUnknown);

        F47Recorder *rec = [[F47Recorder alloc] init];
        NSOperationQueue *queue = [[NSOperationQueue alloc] init];
        [queue setMaxConcurrentOperationCount:1];
        NSURLSession *session = [NSURLSession sessionWithConfiguration:[NSURLSessionConfiguration defaultSessionConfiguration] delegate:rec delegateQueue:queue];

        NSURLSessionDataTask *t1 = [session dataTaskWithURL:serverURL("/hello") completionHandler:^(NSData *data, NSURLResponse *response, NSError *error) {
            printf("U handler.data=%.*s\n", (int)[data length], (const char *)[data bytes]);
            printURLResponse("handler.response", response);
            printf("U handler.err=%s/%ld\n", error ? [[error domain] UTF8String] : "nil", error ? (long)[error code] : 0);
            printf("U handler.incremental=%d\n", [t1 prefersIncrementalDelivery]);
            signalDone();
        }];
        printf("U task.initial id=%lu state=%ld toReceive=%lld incremental=%d\n", (unsigned long)[t1 taskIdentifier], (long)[t1 state],
               (long long)[t1 countOfBytesExpectedToReceive], [t1 prefersIncrementalDelivery]);
        beginTest();
        [t1 resume];
        waitDone();
        printf("U handler.delegateEvents=%s\n", [joinEvents([rec events]) UTF8String]);
        printf("U task.after state=%ld received=%lld expected=%lld err=%s\n", (long)[t1 state], (long long)[t1 countOfBytesReceived],
               (long long)[t1 countOfBytesExpectedToReceive], [t1 error] ? "set" : "nil");

        [rec clear];
        NSURLSessionDataTask *t2 = [session dataTaskWithURL:serverURL("/hello")];
        printf("U task2.id=%lu incremental=%d priority=%.2f desc=%s\n", (unsigned long)[t2 taskIdentifier], [t2 prefersIncrementalDelivery], [t2 priority], [t2 taskDescription] ? "set" : "nil");
        beginTest();
        [t2 resume];
        waitDone();
        printf("U delegate.events=%s\n", [joinEvents([rec events]) UTF8String]);
        printURLResponse("delegate.response", [t2 response]);

        [rec clear];
        NSURLSessionDataTask *t3 = [session dataTaskWithURL:serverURL("/missing")];
        beginTest();
        [t3 resume];
        waitDone();
        printf("U missing.events=%s\n", [joinEvents([rec events]) UTF8String]);
        printf("U missing.status=%ld len=%lld\n", (long)[(NSHTTPURLResponse *)[t3 response] statusCode], (long long)[t3 countOfBytesReceived]);

        [rec clear];
        NSURLSessionDataTask *t4 = [session dataTaskWithURL:serverURL("/redirect")];
        beginTest();
        [t4 resume];
        waitDone();
        printf("U redirect.events=%s final=%s\n", [joinEvents([rec events]) UTF8String], [[[[t4 response] URL] path] UTF8String]);

        [rec clear];
        NSURLSessionDataTask *t5 = [session dataTaskWithURL:serverURL("/slow")];
        beginTest();
        [t5 resume];
        [t5 cancel];
        waitDone();
        printf("U cancel.events=%s state=%ld\n", [joinEvents([rec events]) UTF8String], (long)[t5 state]);

        [rec clear];
        NSURLSessionDataTask *t6 = [session dataTaskWithURL:[NSURL URLWithString:@"http://127.0.0.1:1/"]];
        beginTest();
        [t6 resume];
        waitDone();
        printf("U refused.events=%s\n", [joinEvents([rec events]) UTF8String]);

        [rec clear];
        NSMutableURLRequest *up = [NSMutableURLRequest requestWithURL:serverURL("/echo")];
        [up setHTTPMethod:@"POST"];
        NSURLSessionUploadTask *t7 = [session uploadTaskWithRequest:up fromData:[@"hello-upload" dataUsingEncoding:NSUTF8StringEncoding]];
        beginTest();
        [t7 resume];
        waitDone();
        pthread_mutex_lock(&gLock);
        printf("U upload.server=%s body=%.*s\n", gLastMethod, (int)gLastBodyLen, gLastBody);
        pthread_mutex_unlock(&gLock);
        printf("U upload.events=%s sent=%lld expected=%lld\n", [joinEvents([rec events]) UTF8String], (long long)[t7 countOfBytesSent], (long long)[t7 countOfBytesExpectedToSend]);

        [rec clear];
        NSURLSessionDownloadTask *t8 = [session downloadTaskWithURL:serverURL("/hello")];
        beginTest();
        [t8 resume];
        waitDone();
        printf("U download.events=%s afterExists=%d\n", [joinEvents([rec events]) UTF8String], gDownloadURL ? [[NSFileManager defaultManager] fileExistsAtPath:[gDownloadURL path]] : -1);

        [rec clear];
        beginTest();
        __block NSURL *handlerDownload = nil;
        NSURLSessionDownloadTask *t11 = [session downloadTaskWithURL:serverURL("/hello") completionHandler:^(NSURL *location, NSURLResponse *response, NSError *error) {
            handlerDownload = location;
            printf("U downloadHandler.inside exists=%d\n", location ? [[NSFileManager defaultManager] fileExistsAtPath:[location path]] : -1);
            signalDone();
        }];
        [t11 resume];
        waitDone();
        printf("U downloadHandler.delegateEvents=%s\n", [joinEvents([rec events]) UTF8String]);
        printf("U downloadHandler.after exists=%d\n", handlerDownload ? [[NSFileManager defaultManager] fileExistsAtPath:[handlerDownload path]] : -1);

        [rec clear];
        beginTest();
        NSURLSessionDataTask *t9 = [session dataTaskWithURL:serverURL("/hello")];
        printf("U suspend.state0=%ld\n", (long)[t9 state]);
        [t9 suspend];
        printf("U suspend.state1=%ld\n", (long)[t9 state]);
        [t9 resume];
        printf("U suspend.state2=%ld\n", (long)[t9 state]);
        [t9 resume];
        printf("U suspend.state3=%ld\n", (long)[t9 state]);
        waitDone();
        printf("U suspend.state4=%ld events=%s\n", (long)[t9 state], [joinEvents([rec events]) UTF8String]);

        [rec clear];
        beginTest();
        NSURLSessionDataTask *t10 = [session dataTaskWithURL:serverURL("/slow")];
        [t10 resume];
        __block NSUInteger dataCount = 0;
        [session getTasksWithCompletionHandler:^(NSArray *dataTasks, NSArray *uploadTasks, NSArray *downloadTasks) {
            dataCount = [dataTasks count];
            signalDone();
        }];
        waitDone();
        printf("U getTasks.dataCount=%lu\n", (unsigned long)dataCount);
        waitDone();
        printf("U slow.events=%s\n", [joinEvents([rec events]) UTF8String]);

        [rec clear];
        [session invalidateAndCancel];
        waitDone();
        printf("U invalidate.events=%s\n", [joinEvents([rec events]) UTF8String]);

    }
    return 0;
}
