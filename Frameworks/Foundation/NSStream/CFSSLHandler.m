/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/CFSSLHandler.h>
#import <Foundation/NSSocket.h>
#import <Foundation/NSError.h>
#import <Foundation/NSURLError.h>
#import <Foundation/NSData.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSString.h>
#import <CoreFoundation/CFString.h>
#import <Security/SecureTransport.h>
#import <Security/SecTrust.h>

#include <errno.h>
#include <poll.h>
#include <stdint.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

extern const CFStringRef kCFStreamPropertySSLSettings = CFSTR("kCFStreamPropertySSLSettings");

@interface CFSSLHandler (InternalIO)
- (int)_sslFd;
- (BOOL)_sslNonBlockingRead;
@end

static OSStatus CFSSLReadFunc(SSLConnectionRef connection, void *data, size_t *dataLength) {
    CFSSLHandler *handler = (CFSSLHandler *)connection;
    int fd = [handler _sslFd];
    BOOL nonBlocking = [handler _sslNonBlockingRead];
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
            if (done == 0 && nonBlocking) {
                *dataLength = 0;
                return errSSLWouldBlock;
            }
            struct pollfd pfd;
            pfd.fd = fd;
            pfd.events = POLLIN;
            pfd.revents = 0;
            int pr = poll(&pfd, 1, 20000);
            if (pr > 0)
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

static OSStatus CFSSLWriteFunc(SSLConnectionRef connection, const void *data, size_t *dataLength) {
    CFSSLHandler *handler = (CFSSLHandler *)connection;
    int fd = [handler _sslFd];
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
            int pr = poll(&pfd, 1, 20000);
            if (pr > 0)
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

static NSError *CFSSLErrorFromOSStatus(OSStatus st) {
    NSInteger code = NSURLErrorSecureConnectionFailed;
    if (st == errSSLHostNameMismatch || st == errSSLXCertChainInvalid ||
        st == errSSLBadCert || st == errSSLUnknownRootCert ||
        st == errSSLCertExpired || st == errSSLCertNotYetValid) {
        code = NSURLErrorServerCertificateUntrusted;
    }
    NSDictionary *info = [NSDictionary dictionaryWithObject:
        [NSString stringWithFormat:@"TLS error (OSStatus=%d)", (int)st]
        forKey:NSLocalizedDescriptionKey];
    return [NSError errorWithDomain:NSURLErrorDomain code:code userInfo:info];
}

@implementation CFSSLHandler

- initWithProperties:(CFDictionaryRef)properties {
    self = [super init];
    if (self != nil) {
        _sslContext = NULL;
        _fd = -1;
        _handshaked = NO;
        _failed = NO;
        _eof = NO;
        _nonBlockingRead = NO;
        _readBuf = [[NSMutableData alloc] init];
        _readPos = 0;
        if (properties != NULL) {
            NSDictionary *dict = (NSDictionary *)properties;
            id peer = [dict objectForKey:@"kCFStreamSSLPeerName"];
            if ([peer isKindOfClass:[NSString class]] && [peer length] > 0)
                _peerName = [peer copy];
        }
    }
    return self;
}

- (void)close {
    if (_sslContext != NULL) {
        SSLContextRef ctx = (SSLContextRef)_sslContext;
        if (_handshaked && !_failed)
            SSLClose(ctx);
        SSLDisposeContext(ctx);
        _sslContext = NULL;
    }
}

- (void)dealloc {
    [self close];
    [_peerName release];
    [_lastError release];
    [_readBuf release];
    [super dealloc];
}

- (int)_sslFd {
    return _fd;
}

- (BOOL)_sslNonBlockingRead {
    return _nonBlockingRead;
}

- (BOOL)isHandshaking {
    return (!_handshaked && !_failed);
}

- (BOOL)isAtEnd {
    return _eof;
}

- (BOOL)hasFailed {
    return _failed;
}

- (NSError *)lastError {
    return _lastError;
}

- (void)runHandshakeIfNeeded:(NSSocket *)socket {
    if (_handshaked || _failed)
        return;
    _fd = [socket fileDescriptor];
    if (_fd < 0) {
        _failed = YES;
        [_lastError release];
        _lastError = [[NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorCannotConnectToHost userInfo:nil] retain];
        return;
    }
    int soErr = 0;
    socklen_t soLen = sizeof(soErr);
    if (getsockopt(_fd, SOL_SOCKET, SO_ERROR, &soErr, &soLen) == 0 && soErr != 0) {
        _failed = YES;
        [_lastError release];
        _lastError = [[NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorCannotConnectToHost userInfo:nil] retain];
        return;
    }
    SSLContextRef ctx = SSLCreateContext(kCFAllocatorDefault, kSSLClientSide, kSSLStreamType);
    if (ctx == NULL) {
        _failed = YES;
        [_lastError release];
        _lastError = [[NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorSecureConnectionFailed userInfo:nil] retain];
        return;
    }
    SSLSetIOFuncs(ctx, CFSSLReadFunc, CFSSLWriteFunc);
    SSLSetConnection(ctx, (SSLConnectionRef)self);
    if (_peerName != nil && [_peerName length] > 0) {
        const char *host = [_peerName UTF8String];
        if (host != NULL && host[0] != '\0')
            SSLSetPeerDomainName(ctx, host, strlen(host));
    }
    _nonBlockingRead = NO;
    OSStatus st = SSLHandshake(ctx);
    if (st != 0) {
        SSLDisposeContext(ctx);
        _failed = YES;
        [_lastError release];
        _lastError = [CFSSLErrorFromOSStatus(st) retain];
        return;
    }
    _sslContext = ctx;
    _handshaked = YES;
}

- (void)runWithSocket:(NSSocket *)socket {
    [self runHandshakeIfNeeded:socket];
}

- (NSInteger)writePlaintext:(const uint8_t *)buffer maxLength:(NSUInteger)length {
    if (_failed || !_handshaked || _sslContext == NULL)
        return -1;
    if (length == 0)
        return 0;
    SSLContextRef ctx = (SSLContextRef)_sslContext;
    NSUInteger total = 0;
    while (total < length) {
        size_t processed = 0;
        OSStatus st = SSLWrite(ctx, buffer + total, length - total, &processed);
        if (processed > 0)
            total += processed;
        if (st != 0) {
            _failed = YES;
            [_lastError release];
            _lastError = [CFSSLErrorFromOSStatus(st) retain];
            return -1;
        }
    }
    return (NSInteger)total;
}

- (NSInteger)writeBytesAvailable {
    return 0;
}

- (BOOL)wantsMoreIncoming {
    return (!_eof && !_failed);
}

- (NSInteger)readEncrypted:(uint8_t *)buffer maxLength:(NSUInteger)length {
    return 0;
}

- (NSInteger)writeEncrypted:(const uint8_t *)buffer maxLength:(NSUInteger)length {
    return 0;
}

- (NSInteger)readBytesAvailable {
    NSUInteger len = [_readBuf length];
    if (_readPos >= len)
        return 0;
    return (NSInteger)(len - _readPos);
}

- (NSInteger)transferOneBufferFromSSLToSocket:(NSSocket *)socket {
    (void)socket;
    return 0;
}

- (NSInteger)transferOneBufferFromSocketToSSL:(NSSocket *)socket {
    if (_failed)
        return -1;
    if (!_handshaked) {
        [self runHandshakeIfNeeded:socket];
        if (_failed)
            return -1;
        if (![socket hasBytesAvailable])
            return 0;
    }
    if (_eof || _sslContext == NULL)
        return 0;
    uint8_t tmp[8192];
    size_t processed = 0;
    _nonBlockingRead = YES;
    OSStatus st = SSLRead((SSLContextRef)_sslContext, tmp, sizeof(tmp), &processed);
    _nonBlockingRead = NO;
    if (processed > 0) {
        [_readBuf appendBytes:tmp length:processed];
        return (NSInteger)processed;
    }
    if (st == errSSLClosedGraceful || st == errSSLClosedNoNotify || (st == 0 && processed == 0)) {
        _eof = YES;
        return 0;
    }
    if (st == errSSLWouldBlock)
        return 0;
    _failed = YES;
    [_lastError release];
    _lastError = [CFSSLErrorFromOSStatus(st) retain];
    return -1;
}

- (NSInteger)readPlaintext:(uint8_t *)buffer maxLength:(NSUInteger)length {
    if (_failed)
        return -1;
    NSInteger avail = [self readBytesAvailable];
    if (avail > 0) {
        NSUInteger take = (NSUInteger)avail < length ? (NSUInteger)avail : length;
        memcpy(buffer, (const uint8_t *)[_readBuf bytes] + _readPos, take);
        _readPos += take;
        if (_readPos >= [_readBuf length]) {
            [_readBuf setLength:0];
            _readPos = 0;
        }
        return (NSInteger)take;
    }
    if (_eof || _sslContext == NULL)
        return 0;
    size_t processed = 0;
    _nonBlockingRead = YES;
    OSStatus st = SSLRead((SSLContextRef)_sslContext, buffer, length, &processed);
    _nonBlockingRead = NO;
    if (processed > 0)
        return (NSInteger)processed;
    if (st == errSSLClosedGraceful || st == errSSLClosedNoNotify || (st == 0 && processed == 0)) {
        _eof = YES;
        return 0;
    }
    if (st == errSSLWouldBlock)
        return 0;
    _failed = YES;
    [_lastError release];
    _lastError = [CFSSLErrorFromOSStatus(st) retain];
    return -1;
}

@end
