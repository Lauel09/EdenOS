#import <Foundation/NSObject.h>
#import <CoreFoundation/CFDictionary.h>

@class NSSocket, NSError, NSMutableData, NSString;

@interface CFSSLHandler : NSObject {
    void *_sslContext;
    int _fd;
    BOOL _handshaked;
    BOOL _failed;
    BOOL _eof;
    BOOL _nonBlockingRead;
    NSString *_peerName;
    NSError *_lastError;
    NSMutableData *_readBuf;
    NSUInteger _readPos;
}

- initWithProperties:(CFDictionaryRef)properties;

- (BOOL)isHandshaking;
- (BOOL)isAtEnd;
- (BOOL)hasFailed;
- (NSError *)lastError;
- (void)close;

- (NSInteger)writePlaintext:(const uint8_t *)buffer maxLength:(NSUInteger)length;
- (NSInteger)writeBytesAvailable;
- (BOOL)wantsMoreIncoming;
- (NSInteger)readEncrypted:(uint8_t *)buffer maxLength:(NSUInteger)length;

- (NSInteger)writeEncrypted:(const uint8_t *)buffer maxLength:(NSUInteger)length;
- (NSInteger)readBytesAvailable;
- (NSInteger)readPlaintext:(uint8_t *)buffer maxLength:(NSUInteger)length;

- (NSInteger)transferOneBufferFromSSLToSocket:(NSSocket *)socket;
- (NSInteger)transferOneBufferFromSocketToSSL:(NSSocket *)socket;

- (void)runHandshakeIfNeeded:(NSSocket *)socket;
- (void)runWithSocket:(NSSocket *)socket;

@end
