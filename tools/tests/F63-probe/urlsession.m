// SPDX-License-Identifier: MPL-2.0
// F63 NSURLSession probe: task metrics delivery and download resume data,
// against a loopback HTTP server that honours Range requests.

#import <Foundation/Foundation.h>
#include <pthread.h>
#include <unistd.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <signal.h>
#include <netinet/in.h>
#include <sys/socket.h>

static int gServerFD = -1;
static int gPort = 0;
static NSCondition *gCond = nil;
static int gSignals = 0;
static int gGeneration = 0;
static NSData *gBody = nil;
static int gRangeRequests = 0;

static void beginTest(void)
{
    [gCond lock]; gGeneration++; gSignals = 0; [gCond unlock];
}
static void signalDone(void)
{
    [gCond lock]; gSignals++; [gCond broadcast]; [gCond unlock];
}
static void waitDone(void)
{
    [gCond lock];
    int generation = gGeneration;
    NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:30];
    while (gSignals == 0 && gGeneration == generation && [deadline timeIntervalSinceNow] > 0)
        [gCond waitUntilDate:deadline];
    gSignals--;
    [gCond unlock];
}

static void sendAll(int fd, const void *buf, size_t len)
{
    const char *p = buf;
    while (len > 0) {
        ssize_t n = write(fd, p, len);
        if (n <= 0) return;
        p += n; len -= (size_t)n;
    }
}

static void *serverMain(void *arg)
{
    for (;;) {
        int fd = accept(gServerFD, NULL, NULL);
        if (fd < 0) break;
        char req[32768];
        size_t total = 0;
        char *hdrEnd = NULL;
        for (;;) {
            ssize_t n = recv(fd, req + total, sizeof(req) - 1 - total, 0);
            if (n <= 0) break;
            total += (size_t)n; req[total] = 0;
            if (!hdrEnd) hdrEnd = strstr(req, "\r\n\r\n");
            if (hdrEnd) break;
        }
        long rangeStart = -1;
        if (hdrEnd) {
            char *range = strcasestr(req, "Range: bytes=");
            if (range) rangeStart = atol(range + 13);
        }
        if (rangeStart >= 0) {
            gRangeRequests++;
            size_t remain = [gBody length] - (size_t)rangeStart;
            char hdr[512];
            int h = snprintf(hdr, sizeof hdr,
                "HTTP/1.1 206 Partial Content\r\nContent-Type: application/octet-stream\r\n"
                "Content-Length: %zu\r\nContent-Range: bytes %ld-%lu/%lu\r\n"
                "ETag: \"f63body\"\r\nAccept-Ranges: bytes\r\nConnection: close\r\n\r\n",
                remain, rangeStart, (unsigned long)[gBody length] - 1, (unsigned long)[gBody length]);
            sendAll(fd, hdr, (size_t)h);
            const char *bytes = [gBody bytes];
            size_t sent = 0;
            while (sent < remain) {
                size_t chunk = remain - sent > 8192 ? 8192 : remain - sent;
                sendAll(fd, bytes + rangeStart + sent, chunk);
                sent += chunk;
                usleep(2000);
            }
        } else {
            char hdr[512];
            int h = snprintf(hdr, sizeof hdr,
                "HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\n"
                "Content-Length: %lu\r\nETag: \"f63body\"\r\nAccept-Ranges: bytes\r\nConnection: close\r\n\r\n",
                (unsigned long)[gBody length]);
            sendAll(fd, hdr, (size_t)h);
            const char *bytes = [gBody bytes];
            size_t sent = 0, len = [gBody length];
            while (sent < len) {
                size_t chunk = len - sent > 8192 ? 8192 : len - sent;
                sendAll(fd, bytes + sent, chunk);
                sent += chunk;
                usleep(2000);
            }
        }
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

@interface F63Recorder : NSObject <NSURLSessionTaskDelegate, NSURLSessionDownloadDelegate> {
    NSMutableArray *_events;
    NSLock *_lock;
    NSData *_resumeData;
    BOOL _cancelRequested;
    NSURLSessionTask *_resumedTask;
}
- (NSArray *)events;
- (NSData *)resumeData;
- (void)setResumedTask:(NSURLSessionTask *)task;
@end

@implementation F63Recorder

- (id)init
{
    self = [super init];
    if (self) {
        _events = [[NSMutableArray alloc] init];
        _lock = [[NSLock alloc] init];
    }
    return self;
}

- (void)dealloc { [_events release]; [_lock release]; [_resumeData release]; [super dealloc]; }

- (void)add:(NSString *)event
{
    [_lock lock]; [_events addObject:event]; [_lock unlock];
}

- (NSArray *)events
{
    NSArray *result;
    [_lock lock]; result = [[_events copy] autorelease]; [_lock unlock];
    return result;
}

- (NSData *)resumeData
{
    NSData *result;
    [_lock lock]; result = _resumeData; [_lock unlock];
    return result;
}

- (void)setResumedTask:(NSURLSessionTask *)task
{
    [_lock lock]; _resumedTask = task; [_lock unlock];
}

- (void)URLSession:(NSURLSession *)session task:(NSURLSessionTask *)task didFinishCollectingMetrics:(NSURLSessionTaskMetrics *)metrics
{
    NSArray *transactions = [metrics transactionMetrics];
    NSURLSessionTaskTransactionMetrics *t = [transactions count] ? [transactions objectAtIndex:0] : nil;
    NSDate *fetch = [t fetchStartDate], *responseStart = [t responseStartDate], *responseEnd = [t responseEndDate];
    BOOL ordered = fetch != nil && responseStart != nil && responseEnd != nil
        && [fetch compare:responseStart] != NSOrderedDescending
        && [responseStart compare:responseEnd] != NSOrderedDescending;
    if (task == _resumedTask) {
        [self add:[NSString stringWithFormat:@"metrics-resumed count=%lu ordered=%d interval=%d",
            (unsigned long)[transactions count], ordered, [metrics taskInterval] != nil]];
    } else if (_cancelRequested) {
        [self add:[NSString stringWithFormat:@"metrics-canceled rend=%d", responseEnd != nil]];
    } else {
        [self add:[NSString stringWithFormat:@"metrics count=%lu req=%d fetch=%d rstart=%d rend=%d ordered=%d proto=%@ type=%ld body=%lld interval=%d redirects=%lu",
            (unsigned long)[transactions count],
            t != nil && [[[t request] URL] isEqual:[[task originalRequest] URL]],
            fetch != nil, responseStart != nil, responseEnd != nil, ordered,
            t != nil ? [t networkProtocolName] : nil,
            t != nil ? (long)[t resourceFetchType] : -1,
            t != nil ? [t countOfResponseBodyBytesReceived] : -1,
            [metrics taskInterval] != nil,
            (unsigned long)[metrics redirectCount]]];
    }
}

- (void)URLSession:(NSURLSession *)session task:(NSURLSessionTask *)task didCompleteWithError:(NSError *)error
{
    [self add:[NSString stringWithFormat:@"complete(%s/%ld)", error ? [[error domain] UTF8String] : "nil", error ? (long)[error code] : 0]];
    signalDone();
}

- (void)URLSession:(NSURLSession *)session downloadTask:(NSURLSessionDownloadTask *)task didFinishDownloadingToURL:(NSURL *)location
{
    NSData *content = [NSData dataWithContentsOfURL:location];
    BOOL same = [[gBody subdataWithRange:NSMakeRange(0, [content length] < [gBody length] ? [content length] : [gBody length])] isEqual:content]
        && [content length] == [gBody length];
    [self add:[NSString stringWithFormat:@"finish(len=%lu same=%d)", (unsigned long)[content length], same]];
}

- (void)URLSession:(NSURLSession *)session downloadTask:(NSURLSessionDownloadTask *)task didWriteData:(int64_t)bytesWritten totalBytesWritten:(int64_t)totalBytesWritten totalBytesExpectedToWrite:(int64_t)totalBytesExpectedToWrite
{
    BOOL cancel = NO;
    [_lock lock];
    if (!_cancelRequested && totalBytesWritten > 0) { _cancelRequested = YES; cancel = YES; }
    [_lock unlock];
    if (cancel) {
        [task cancelByProducingResumeData:^(NSData *data) {
            [_lock lock];
            _resumeData = [data copy];
            [_lock unlock];
            [self add:[NSString stringWithFormat:@"resume-data(%d)", data != nil]];
        }];
    }
}

@end

int main(void)
{
    @autoreleasepool {
        setvbuf(stdout, NULL, _IONBF, 0);
        signal(SIGPIPE, SIG_IGN);
        gCond = [[NSCondition alloc] init];
        NSMutableData *body = [NSMutableData data];
        int i;
        for (i = 0; i < 200000; i++) {
            char c = (char)('a' + (i % 26));
            [body appendBytes:&c length:1];
        }
        gBody = [body retain];
        startServer();

        NSURLSessionConfiguration *config = [NSURLSessionConfiguration defaultSessionConfiguration];
        F63Recorder *recorder = [[F63Recorder alloc] init];
        NSOperationQueue *queue = [[NSOperationQueue alloc] init];
        [queue setMaxConcurrentOperationCount:1];
        NSURLSession *session = [NSURLSession sessionWithConfiguration:config delegate:recorder delegateQueue:queue];

        beginTest();
        NSURLSessionDataTask *dataTask = [session dataTaskWithURL:serverURL("/data")];
        [dataTask resume];
        waitDone();

        beginTest();
        NSURLSessionDownloadTask *download = [session downloadTaskWithURL:serverURL("/file")];
        [download resume];
        waitDone();

        NSData *resume = [recorder resumeData];
        printf("RESUME data=%d\n", resume != nil);
        if (resume != nil) {
            beginTest();
            NSURLSessionDownloadTask *second = [session downloadTaskWithResumeData:resume];
            printf("RESUME task=%d\n", second != nil);
            [recorder setResumedTask:second];
            [second resume];
            waitDone();
        }
        printf("RESUME range-requests=%d\n", gRangeRequests > 0);

        for (NSString *event in [recorder events])
            printf("EVENT %s\n", [event UTF8String]);
        printf("F63-URLSESSION DONE\n");
        [session invalidateAndCancel];
        [session release];
        [queue release];
        [recorder release];
    }
    return 0;
}
