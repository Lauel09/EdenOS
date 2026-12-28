/* Copyright (c) 2006-2007 Christopher J. W. Lloyd
 * Modified for EdenOS (SPDX-License-Identifier: MPL-2.0) — equality, hashing & auth constants. */
#import <Foundation/NSURLProtectionSpace.h>
#import <Foundation/NSString.h>

NSString * const NSURLAuthenticationMethodDefault = @"NSURLAuthenticationMethodDefault";
NSString * const NSURLAuthenticationMethodHTTPBasic = @"NSURLAuthenticationMethodHTTPBasic";
NSString * const NSURLAuthenticationMethodHTTPDigest = @"NSURLAuthenticationMethodHTTPDigest";
NSString * const NSURLAuthenticationMethodNTLM = @"NSURLAuthenticationMethodNTLM";
NSString * const NSURLAuthenticationMethodNegotiate = @"NSURLAuthenticationMethodNegotiate";
NSString * const NSURLAuthenticationMethodClientCertificate = @"NSURLAuthenticationMethodClientCertificate";
NSString * const NSURLAuthenticationMethodServerTrust = @"NSURLAuthenticationMethodServerTrust";

NSString * const NSURLProtectionSpaceHTTP = @"http";
NSString * const NSURLProtectionSpaceHTTPS = @"https";
NSString * const NSURLProtectionSpaceHTTPProxy = @"http";
NSString * const NSURLProtectionSpaceHTTPSProxy = @"https";

@implementation NSURLProtectionSpace

-initWithHost:(NSString *)host port:(NSInteger)port protocol:(NSString *)protocol realm:(NSString *)realm authenticationMethod:(NSString *)authenticationMethod {
    _host = [host copy];
    _port = port;
    _protocol = [protocol copy];
    _realm = [realm copy];
    _authenticationMethod = [authenticationMethod ? authenticationMethod : NSURLAuthenticationMethodDefault copy];
    _isProxy = NO;
    _serverTrust = NULL;
    return self;
}

-initWithProxyHost:(NSString *)host port:(NSInteger)port protocol:(NSString *)protocol realm:(NSString *)realm authenticationMethod:(NSString *)authenticationMethod {
    _host = [host copy];
    _port = port;
    _protocol = [protocol copy];
    _realm = [realm copy];
    _authenticationMethod = [authenticationMethod ? authenticationMethod : NSURLAuthenticationMethodDefault copy];
    _isProxy = YES;
    _serverTrust = NULL;
    return self;
}

-(void)dealloc {
    [_host release];
    [_protocol release];
    [_realm release];
    [_authenticationMethod release];
    if (_serverTrust != NULL) CFRelease(_serverTrust);
    [super dealloc];
}

-copyWithZone:(NSZone *)zone {
    return [self retain];
}

-(NSString *)host {
    return _host;
}

-(NSInteger)port {
    return _port;
}

-(NSString *)protocol {
    return _protocol;
}

-(NSString *)realm {
    return _realm;
}

-(NSString *)authenticationMethod {
    return _authenticationMethod;
}

-(NSString *)proxyType {
    return _isProxy ? _protocol : nil;
}

-(BOOL)receivesCredentialsSecurely {
    if (!_protocol) return NO;
    return ([_protocol caseInsensitiveCompare:@"https"] == NSOrderedSame ||
            [_protocol caseInsensitiveCompare:@"wss"] == NSOrderedSame);
}

-(BOOL)isProxy {
    return _isProxy;
}

-(SecTrustRef)serverTrust {
    return _serverTrust;
}

-(void)_setServerTrust:(SecTrustRef)trust {
    if (_serverTrust != NULL) CFRelease(_serverTrust);
    _serverTrust = (trust != NULL) ? (SecTrustRef)CFRetain(trust) : NULL;
}

-(BOOL)isEqual:(id)other {
    if (other == self) return YES;
    if (![other isKindOfClass:[NSURLProtectionSpace class]]) return NO;
    NSURLProtectionSpace *o = (NSURLProtectionSpace *)other;
    if (_port != o->_port || _isProxy != o->_isProxy) return NO;
    if (_host != o->_host && !([_host caseInsensitiveCompare:o->_host] == NSOrderedSame)) return NO;
    if (_protocol != o->_protocol && !([_protocol caseInsensitiveCompare:o->_protocol] == NSOrderedSame)) return NO;
    if (_realm != o->_realm && !(_realm && o->_realm && [_realm isEqualToString:o->_realm])) return NO;
    return YES;
}

-(NSUInteger)hash {
    return [[_host lowercaseString] hash] ^ (NSUInteger)_port ^ [[_protocol lowercaseString] hash] ^ [_realm hash];
}

@end
