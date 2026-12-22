// SPDX-License-Identifier: MPL-2.0
// F63 NSURLSessionStreamTask probe: TCP read/write/close/capture against a
// loopback server.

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
static NSMutableArray *gEvents = nil;
static NSUInteger gCursor = 0;
static int gConnections = 0;

static void addEvent(NSString *event)
{
    [gCond lock];
    [gEvents addObject:event];
    [gCond broadcast];
    [gCond unlock];
}

static void serverConnection(int fd)
{
    char buf[64];
    size_t got = 0;
    while (got < 5) {
        ssize_t n = read(fd, buf + got, 5 - got);
        if (n <= 0) return;
        got += (size_t)n;
    }
    write(fd, "world", 5);
    for (;;) {
        ssize_t n = read(fd, buf, sizeof buf);
        if (n <= 0) break;
    }
    write(fd, "bye", 3);
    usleep(50000);
    close(fd);
}

static void *serverMain(void *arg)
{
    for (;;) {
        int fd = accept(gServerFD, NULL, NULL);
        if (fd < 0) break;
        gConnections++;
        if (gConnections == 1) {
            serverConnection(fd);
        } else {
            char buf[64];
            while (read(fd, buf, sizeof buf) > 0) { }
            close(fd);
        }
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

static NSString *waitEvent(NSString *prefix)
{
    NSString *result = nil;
    NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:10];
    [gCond lock];
    while (deadline != nil) {
        NSUInteger i;
        for (i = gCursor; i < [gEvents count]; i++) {
            NSString *event = [gEvents objectAtIndex:i];
            if ([event hasPrefix:prefix]) {
                result = event;
                gCursor = i + 1;
                break;
            }
        }
        if (result != nil || [deadline timeIntervalSinceNow] <= 0)
            break;
        [gCond waitUntilDate:deadline];
    }
    [gCond unlock];
    return result != nil ? result : [prefix stringByAppendingString:@"-TIMEOUT"];
}

@interface F63StreamRecorder : NSObject <NSURLSessionStreamDelegate> {
    NSInputStream *_capturedInput;
    NSOutputStream *_capturedOutput;
}
- (NSInputStream *)capturedInput;
- (NSOutputStream *)capturedOutput;
@end

@implementation F63StreamRecorder

- (void)dealloc
{
    [_capturedInput release];
    [_capturedOutput release];
    [super dealloc];
}

- (NSInputStream *)capturedInput { return _capturedInput; }
- (NSOutputStream *)capturedOutput { return _capturedOutput; }

- (void)URLSession:(NSURLSession *)session readClosedForStreamTask:(NSURLSessionStreamTask *)streamTask
{
    addEvent(@"delegate read-closed");
}

- (void)URLSession:(NSURLSession *)session writeClosedForStreamTask:(NSURLSessionStreamTask *)streamTask
{
    addEvent(@"delegate write-closed");
}

- (void)URLSession:(NSURLSession *)session streamTask:(NSURLSessionStreamTask *)streamTask didBecomeInputStream:(NSInputStream *)inputStream outputStream:(NSOutputStream *)outputStream
{
    [_capturedInput release];
    [_capturedOutput release];
    _capturedInput = [inputStream retain];
    _capturedOutput = [outputStream retain];
    addEvent([NSString stringWithFormat:@"delegate capture in=%@ out=%@", inputStream != nil ? @"yes" : @"no", outputStream != nil ? @"yes" : @"no"]);
}

- (void)URLSession:(NSURLSession *)session task:(NSURLSessionTask *)task didCompleteWithError:(NSError *)error
{
    addEvent([NSString stringWithFormat:@"delegate complete(%s/%ld)", error ? [[error domain] UTF8String] : "nil", error ? (long)[error code] : 0]);
}

@end

int main(void)
{
    @autoreleasepool {
        setvbuf(stdout, NULL, _IONBF, 0);
        signal(SIGPIPE, SIG_IGN);
        gCond = [[NSCondition alloc] init];
        gEvents = [[NSMutableArray alloc] init];
        startServer();

        F63StreamRecorder *recorder = [[F63StreamRecorder alloc] init];
        NSOperationQueue *queue = [[NSOperationQueue alloc] init];
        [queue setMaxConcurrentOperationCount:1];
        NSURLSession *session = [NSURLSession sessionWithConfiguration:[NSURLSessionConfiguration defaultSessionConfiguration] delegate:recorder delegateQueue:queue];

        NSURLSessionStreamTask *task = [session streamTaskWithHostName:@"127.0.0.1" port:gPort];
        printf("TASK created=%d\n", task != nil);
        [task resume];

        [task writeData:[@"hello" dataUsingEncoding:NSUTF8StringEncoding] timeout:5 completionHandler:^(NSError *error) {
            addEvent(error == nil ? @"WRITE ok" : [NSString stringWithFormat:@"WRITE err=%ld", (long)[error code]]);
        }];
        printf("WAIT %s\n", [waitEvent(@"WRITE") UTF8String]);

        [task readDataOfMinLength:5 maxLength:5 timeout:5 completionHandler:^(NSData *data, BOOL atEOF, NSError *error) {
            NSString *text = data != nil ? [[[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding] autorelease] : @"";
            addEvent([NSString stringWithFormat:@"READ len=%lu data=%@ eof=%d err=%ld", (unsigned long)[data length], text, atEOF, error ? (long)[error code] : 0]);
        }];
        printf("WAIT %s\n", [waitEvent(@"READ") UTF8String]);

        [task closeWrite];
        printf("WAIT %s\n", [waitEvent(@"delegate write-closed") UTF8String]);

        [task readDataOfMinLength:1 maxLength:100 timeout:5 completionHandler:^(NSData *data, BOOL atEOF, NSError *error) {
            NSString *text = data != nil ? [[[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding] autorelease] : @"";
            addEvent([NSString stringWithFormat:@"READ len=%lu data=%@ eof=%d err=%ld", (unsigned long)[data length], text, atEOF, error ? (long)[error code] : 0]);
        }];
        printf("WAIT %s\n", [waitEvent(@"READ") UTF8String]);

        [task readDataOfMinLength:1 maxLength:100 timeout:5 completionHandler:^(NSData *data, BOOL atEOF, NSError *error) {
            addEvent([NSString stringWithFormat:@"READ len=%lu eof=%d err=%ld", (unsigned long)[data length], atEOF, error ? (long)[error code] : 0]);
        }];
        printf("WAIT %s\n", [waitEvent(@"READ") UTF8String]);
        [task closeRead];
        printf("WAIT %s\n", [waitEvent(@"delegate read-closed") UTF8String]);
        [task cancel];
        printf("WAIT %s\n", [waitEvent(@"delegate complete") UTF8String]);

        NSURLSessionStreamTask *capture = [session streamTaskWithHostName:@"127.0.0.1" port:gPort];
        [capture resume];
        [capture captureStreams];
        printf("WAIT %s\n", [waitEvent(@"delegate capture") UTF8String]);
        printf("STREAMS in=%d out=%d\n", [recorder capturedInput] != nil, [recorder capturedOutput] != nil);
        [capture cancel];

        NSUInteger i;
        for (i = 0; i < [gEvents count]; i++)
            printf("EVENT %s\n", [[gEvents objectAtIndex:i] UTF8String]);
        printf("F63-STREAM DONE\n");
        [session invalidateAndCancel];
        [session release];
        [queue release];
        [recorder release];
    }
    return 0;
}
