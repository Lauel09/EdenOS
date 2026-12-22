// SPDX-License-Identifier: MPL-2.0
// F63 NSURLSessionWebSocketTask probe against a loopback WebSocket server.

#import <Foundation/Foundation.h>
#include <CommonCrypto/CommonDigest.h>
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
static int gPongOK = 0;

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

static NSString *base64(const unsigned char *data, size_t len)
{
    static const char table[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    NSMutableString *result = [NSMutableString string];
    size_t i;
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

static NSString *acceptForKey(NSString *key)
{
    NSString *joined = [key stringByAppendingString:@"258EAFA5-E914-47DA-95CA-C5AB0DC85B11"];
    NSData *data = [joined dataUsingEncoding:NSUTF8StringEncoding];
    unsigned char digest[CC_SHA1_DIGEST_LENGTH];
    CC_SHA1([data bytes], (CC_LONG)[data length], digest);
    return base64(digest, sizeof digest);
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

static void sendFrame(int fd, int opcode, const char *payload, size_t len)
{
    unsigned char header[4];
    size_t headerLen;
    header[0] = (unsigned char)(0x80 | opcode);
    if (len < 126) { header[1] = (unsigned char)len; headerLen = 2; }
    else { header[1] = 126; header[2] = (unsigned char)(len >> 8); header[3] = (unsigned char)len; headerLen = 4; }
    sendAll(fd, header, headerLen);
    sendAll(fd, payload, len);
}

static int readFrame(int fd, int *opcode, char *payload, size_t capacity)
{
    unsigned char header[2];
    if (read(fd, header, 2) != 2) return -1;
    *opcode = header[0] & 0x0f;
    size_t len = header[1] & 0x7f;
    int masked = (header[1] & 0x80) != 0;
    if (len == 126) {
        unsigned char ext[2];
        if (read(fd, ext, 2) != 2) return -1;
        len = ((size_t)ext[0] << 8) | ext[1];
    }
    unsigned char mask[4] = {0, 0, 0, 0};
    if (masked && read(fd, mask, 4) != 4) return -1;
    if (len >= capacity) return -1;
    size_t got = 0;
    while (got < len) {
        ssize_t n = read(fd, payload + got, len - got);
        if (n <= 0) return -1;
        got += (size_t)n;
    }
    if (masked) {
        size_t i;
        for (i = 0; i < len; i++) payload[i] ^= mask[i & 3];
    }
    payload[len] = 0;
    return (int)len;
}

static void serverConnection(int fd)
{
    char request[8192];
    size_t total = 0;
    while (total < sizeof request - 1) {
        ssize_t n = read(fd, request + total, sizeof request - 1 - total);
        if (n <= 0) return;
        total += (size_t)n;
        request[total] = 0;
        if (strstr(request, "\r\n\r\n") != NULL) break;
    }
    char *keyLine = strcasestr(request, "Sec-WebSocket-Key:");
    if (keyLine == NULL) return;
    char *keyStart = keyLine + strlen("Sec-WebSocket-Key:");
    while (*keyStart == ' ') keyStart++;
    char *keyEnd = strstr(keyStart, "\r\n");
    NSString *key = [[NSString alloc] initWithBytes:keyStart length:(NSUInteger)(keyEnd - keyStart) encoding:NSUTF8StringEncoding];
    NSString *accept = acceptForKey(key);
    [key release];
    NSString *response = [NSString stringWithFormat:
        @"HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: %@\r\n\r\n", accept];
    NSData *responseData = [response dataUsingEncoding:NSUTF8StringEncoding];
    sendAll(fd, [responseData bytes], [responseData length]);

    sendFrame(fd, 1, "hello", 5);
    char payload[256];
    int opcode;
    if (readFrame(fd, &opcode, payload, sizeof payload) >= 0)
        sendFrame(fd, opcode, payload, strlen(payload));
    sendFrame(fd, 9, "p1", 2);
    if (readFrame(fd, &opcode, payload, sizeof payload) >= 0 && opcode == 10 && strcmp(payload, "p1") == 0)
        gPongOK = 1;
    sendFrame(fd, 8, "\x03\xe8" "bye", 5);
    readFrame(fd, &opcode, payload, sizeof payload);
    usleep(50000);
    close(fd);
}

static void *serverMain(void *arg)
{
    for (;;) {
        int fd = accept(gServerFD, NULL, NULL);
        if (fd < 0) break;
        serverConnection(fd);
        break;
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
    listen(gServerFD, 8);
    pthread_t th;
    pthread_create(&th, NULL, serverMain, NULL);
    pthread_detach(th);
}

@interface F63WSRecorder : NSObject <NSURLSessionWebSocketDelegate>
@end

@implementation F63WSRecorder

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

int main(void)
{
    @autoreleasepool {
        setvbuf(stdout, NULL, _IONBF, 0);
        signal(SIGPIPE, SIG_IGN);
        gCond = [[NSCondition alloc] init];
        gEvents = [[NSMutableArray alloc] init];
        startServer();

        F63WSRecorder *recorder = [[F63WSRecorder alloc] init];
        NSOperationQueue *queue = [[NSOperationQueue alloc] init];
        [queue setMaxConcurrentOperationCount:1];
        NSURLSession *session = [NSURLSession sessionWithConfiguration:[NSURLSessionConfiguration defaultSessionConfiguration] delegate:recorder delegateQueue:queue];
        NSURL *url = [NSURL URLWithString:[NSString stringWithFormat:@"ws://127.0.0.1:%d/socket", gPort]];
        NSURLSessionWebSocketTask *task = [session webSocketTaskWithURL:url];
        printf("TASK created=%d maxMessage=%ld\n", task != nil, (long)[task maximumMessageSize]);
        [task resume];
        printf("WAIT %s\n", [waitEvent(@"delegate open") UTF8String]);

        [task receiveMessageWithCompletionHandler:^(NSURLSessionWebSocketMessage *message, NSError *error) {
            addEvent([NSString stringWithFormat:@"receive type=%ld text=%@ err=%ld", (long)[message type], [message string] != nil ? [message string] : @"nil", error ? (long)[error code] : 0]);
        }];
        printf("WAIT %s\n", [waitEvent(@"receive") UTF8String]);

        [task sendMessage:[[[NSURLSessionWebSocketMessage alloc] initWithString:@"echo-me"] autorelease] completionHandler:^(NSError *error) {
            addEvent([NSString stringWithFormat:@"send err=%ld", error ? (long)[error code] : 0]);
        }];
        printf("WAIT %s\n", [waitEvent(@"send") UTF8String]);
        [task receiveMessageWithCompletionHandler:^(NSURLSessionWebSocketMessage *message, NSError *error) {
            addEvent([NSString stringWithFormat:@"receive type=%ld text=%@ err=%ld", (long)[message type], [message string] != nil ? [message string] : @"nil", error ? (long)[error code] : 0]);
        }];
        printf("WAIT %s\n", [waitEvent(@"receive") UTF8String]);

        [task receiveMessageWithCompletionHandler:^(NSURLSessionWebSocketMessage *message, NSError *error) {
            addEvent([NSString stringWithFormat:@"receive type=%ld text=%@ err=%s/%ld", (long)(message != nil ? [message type] : -1), [message string] != nil ? [message string] : @"nil", error ? [[error domain] UTF8String] : "nil", error ? (long)[error code] : 0]);
        }];
        printf("WAIT %s\n", [waitEvent(@"receive") UTF8String]);
        printf("WAIT %s\n", [waitEvent(@"delegate close") UTF8String]);
        printf("WAIT %s\n", [waitEvent(@"delegate complete") UTF8String]);
        printf("CLOSE code=%ld reason=%s\n", (long)[task closeCode], [task closeReason] != nil ? "set" : "nil");
        printf("PING pong=%d\n", gPongOK);

        NSUInteger i;
        for (i = 0; i < [gEvents count]; i++)
            printf("EVENT %s\n", [[gEvents objectAtIndex:i] UTF8String]);
        printf("F63-WEBSOCKET DONE\n");
        [session invalidateAndCancel];
        [session release];
        [queue release];
        [recorder release];
    }
    return 0;
}
