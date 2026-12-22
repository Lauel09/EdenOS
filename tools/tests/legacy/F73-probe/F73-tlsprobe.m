// SPDX-License-Identifier: MPL-2.0
// F73 TLS probe: NSURLSessionStreamTask start/stopSecureConnection and wss
// WebSocket against a TLS server; the server trust comes from a delegate.

#import <Foundation/Foundation.h>
#import <Foundation/NSURLProtectionSpace.h>
#import <Foundation/NSURLAuthenticationChallenge.h>
#import <Foundation/NSURLCredential.h>
#import <Security/Security.h>
#include <pthread.h>
#include <unistd.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <signal.h>

static NSCondition *gCond = nil;
static NSMutableArray *gEvents = nil;
static NSUInteger gCursor = 0;
static SecCertificateRef gAnchor = NULL;

static void addEvent(NSString *event)
{
    [gCond lock];
    [gEvents addObject:event];
    [gCond broadcast];
    [gCond unlock];
}

static NSString *waitEvent(NSString *prefix)
{
    NSString *result = nil;
    NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:15];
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

@interface F73TLSRecorder : NSObject <NSURLSessionStreamDelegate, NSURLSessionWebSocketDelegate, NSURLSessionTaskDelegate> {
    BOOL _trustServer;
}
- (id)initWithTrust:(BOOL)trust;
@end

@implementation F73TLSRecorder

- (id)initWithTrust:(BOOL)trust
{
    self = [super init];
    if (self != nil)
        _trustServer = trust;
    return self;
}

- (void)URLSession:(NSURLSession *)session task:(NSURLSessionTask *)task didReceiveChallenge:(NSURLAuthenticationChallenge *)challenge completionHandler:(void (^)(NSURLSessionAuthChallengeDisposition, NSURLCredential *))completionHandler
{
    NSURLProtectionSpace *space = [challenge protectionSpace];
    SecTrustRef trust = [space serverTrust];
    addEvent([NSString stringWithFormat:@"challenge method=%@ trust=%d", [space authenticationMethod], trust != NULL]);
    if (_trustServer && trust != NULL && gAnchor != NULL && [[space authenticationMethod] isEqualToString:NSURLAuthenticationMethodServerTrust]) {
        const void *values[] = { gAnchor };
        CFArrayRef anchors = CFArrayCreate(NULL, values, 1, &kCFTypeArrayCallBacks);
        SecTrustSetAnchorCertificates(trust, anchors);
        SecTrustSetAnchorCertificatesOnly(trust, true);
        CFRelease(anchors);
        CFErrorRef error = NULL;
        BOOL ok = SecTrustEvaluateWithError(trust, &error);
        addEvent([NSString stringWithFormat:@"trust evaluate=%d err=%ld", ok, error != NULL ? (long)CFErrorGetCode(error) : 0]);
        if (error != NULL) {
            CFStringRef desc = CFErrorCopyDescription(error);
            addEvent([NSString stringWithFormat:@"trust error=%@", desc != NULL ? (NSString *)desc : @"nil"]);
            if (desc != NULL)
                CFRelease(desc);
            CFRelease(error);
        }
        if (ok) {
            completionHandler(NSURLSessionAuthChallengeUseCredential, [NSURLCredential credentialForTrust:trust]);
            return;
        }
    }
    completionHandler(NSURLSessionAuthChallengePerformDefaultHandling, nil);
}

- (void)URLSession:(NSURLSession *)session readClosedForStreamTask:(NSURLSessionStreamTask *)streamTask
{
    addEvent(@"delegate read-closed");
}

- (void)URLSession:(NSURLSession *)session writeClosedForStreamTask:(NSURLSessionStreamTask *)streamTask
{
    addEvent(@"delegate write-closed");
}

- (void)URLSession:(NSURLSession *)session webSocketTask:(NSURLSessionWebSocketTask *)task didOpenWithProtocol:(NSString *)protocol
{
    addEvent([NSString stringWithFormat:@"delegate open protocol=%@", protocol != nil ? protocol : @"nil"]);
}

- (void)URLSession:(NSURLSession *)session webSocketTask:(NSURLSessionWebSocketTask *)task didCloseWithCode:(NSURLSessionWebSocketCloseCode)closeCode reason:(NSData *)reason
{
    NSString *text = reason != nil ? [[[NSString alloc] initWithData:reason encoding:NSUTF8StringEncoding] autorelease] : @"nil";
    addEvent([NSString stringWithFormat:@"delegate close code=%ld reason=%@", (long)closeCode, text]);
}

- (void)URLSession:(NSURLSession *)session task:(NSURLSessionTask *)task didCompleteWithError:(NSError *)error
{
    addEvent([NSString stringWithFormat:@"delegate complete(%s/%ld)", error ? [[error domain] UTF8String] : "nil", error ? (long)[error code] : 0]);
}

@end

static NSURLSession *makeSession(F73TLSRecorder *recorder, NSOperationQueue **queueOut)
{
    NSOperationQueue *queue = [[NSOperationQueue alloc] init];
    [queue setMaxConcurrentOperationCount:1];
    NSURLSession *session = [NSURLSession sessionWithConfiguration:[NSURLSessionConfiguration defaultSessionConfiguration] delegate:recorder delegateQueue:queue];
    *queueOut = queue;
    return session;
}

static void endSession(NSURLSession *session, NSOperationQueue *queue, F73TLSRecorder *recorder)
{
    [session invalidateAndCancel];
    [session release];
    [queue release];
    [recorder release];
}

static void testStream(NSString *host, NSInteger port)
{
    F73TLSRecorder *recorder = [[F73TLSRecorder alloc] initWithTrust:YES];
    NSOperationQueue *queue = nil;
    NSURLSession *session = makeSession(recorder, &queue);
    NSURLSessionStreamTask *task = [session streamTaskWithHostName:host port:port];
    printf("STREAM task=%d\n", task != nil);
    [task resume];
    [task startSecureConnection];
    [task writeData:[@"hello" dataUsingEncoding:NSUTF8StringEncoding] timeout:10 completionHandler:^(NSError *error) {
        addEvent(error == nil ? @"WRITE ok" : [NSString stringWithFormat:@"WRITE err=%ld", (long)[error code]]);
    }];
    printf("WAIT %s\n", [waitEvent(@"WRITE") UTF8String]);
    [task readDataOfMinLength:5 maxLength:5 timeout:10 completionHandler:^(NSData *data, BOOL atEOF, NSError *error) {
        NSString *text = data != nil ? [[[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding] autorelease] : @"";
        addEvent([NSString stringWithFormat:@"READ len=%lu data=%@ eof=%d err=%ld", (unsigned long)[data length], text, atEOF, error ? (long)[error code] : 0]);
    }];
    printf("WAIT %s\n", [waitEvent(@"READ") UTF8String]);
    [task stopSecureConnection];
    [task cancel];
    printf("WAIT %s\n", [waitEvent(@"delegate complete") UTF8String]);
    endSession(session, queue, recorder);
}

static void testWebSocket(NSString *host, NSInteger port, BOOL trust)
{
    F73TLSRecorder *recorder = [[F73TLSRecorder alloc] initWithTrust:trust];
    NSOperationQueue *queue = nil;
    NSURLSession *session = makeSession(recorder, &queue);
    NSURL *url = [NSURL URLWithString:[NSString stringWithFormat:@"wss://%@:%ld/socket", host, (long)port]];
    NSURLSessionWebSocketTask *task = [session webSocketTaskWithURL:url];
    printf("WSS task=%d trust=%d\n", task != nil, trust);
    [task resume];
    if (trust) {
        printf("WAIT %s\n", [waitEvent(@"delegate open") UTF8String]);
        [task receiveMessageWithCompletionHandler:^(NSURLSessionWebSocketMessage *message, NSError *error) {
            addEvent([NSString stringWithFormat:@"receive type=%ld text=%@ err=%ld", (long)(message != nil ? [message type] : -1), [message string] != nil ? [message string] : @"nil", error ? (long)[error code] : 0]);
        }];
        printf("WAIT %s\n", [waitEvent(@"receive") UTF8String]);
        [task sendMessage:[[[NSURLSessionWebSocketMessage alloc] initWithString:@"echo-me"] autorelease] completionHandler:^(NSError *error) {
            addEvent([NSString stringWithFormat:@"send err=%ld", error ? (long)[error code] : 0]);
        }];
        printf("WAIT %s\n", [waitEvent(@"send") UTF8String]);
        [task receiveMessageWithCompletionHandler:^(NSURLSessionWebSocketMessage *message, NSError *error) {
            addEvent([NSString stringWithFormat:@"receive type=%ld text=%@ err=%ld", (long)(message != nil ? [message type] : -1), [message string] != nil ? [message string] : @"nil", error ? (long)[error code] : 0]);
        }];
        printf("WAIT %s\n", [waitEvent(@"receive") UTF8String]);
        [task receiveMessageWithCompletionHandler:^(NSURLSessionWebSocketMessage *message, NSError *error) {
            addEvent([NSString stringWithFormat:@"receive type=%ld text=%@ err=%s/%ld", (long)(message != nil ? [message type] : -1), [message string] != nil ? [message string] : @"nil", error ? [[error domain] UTF8String] : "nil", error ? (long)[error code] : 0]);
        }];
        printf("WAIT %s\n", [waitEvent(@"receive") UTF8String]);
    }
    if (trust) {
        printf("WAIT %s\n", [waitEvent(@"delegate close") UTF8String]);
        printf("CLOSE code=%ld reason=%s\n", (long)[task closeCode], [task closeReason] != nil ? "set" : "nil");
    }
    printf("WAIT %s\n", [waitEvent(@"delegate complete") UTF8String]);
    endSession(session, queue, recorder);
}

int main(int argc, char **argv)
{
    @autoreleasepool {
        setvbuf(stdout, NULL, _IONBF, 0);
        signal(SIGPIPE, SIG_IGN);
        if (argc < 5) {
            printf("usage: F73-tlsprobe host wss-port stream-port cert\n");
            return 2;
        }
        NSString *host = [NSString stringWithUTF8String:argv[1]];
        NSInteger wssPort = atoi(argv[2]);
        NSInteger streamPort = atoi(argv[3]);
        NSData *certData = [NSData dataWithContentsOfFile:[NSString stringWithUTF8String:argv[4]]];
        gAnchor = certData != nil ? SecCertificateCreateWithData(NULL, (CFDataRef)certData) : NULL;
        printf("ANCHOR loaded=%d\n", gAnchor != NULL);
        gCond = [[NSCondition alloc] init];
        gEvents = [[NSMutableArray alloc] init];

        testStream(host, streamPort);
        testWebSocket(host, wssPort, YES);
        testWebSocket(host, wssPort, NO);

        NSUInteger i;
        for (i = 0; i < [gEvents count]; i++)
            printf("EVENT %s\n", [[gEvents objectAtIndex:i] UTF8String]);
        printf("F73-TLS DONE\n");

        [gEvents release];
        [gCond release];
        if (gAnchor != NULL)
            CFRelease(gAnchor);
    }
    return 0;
}
