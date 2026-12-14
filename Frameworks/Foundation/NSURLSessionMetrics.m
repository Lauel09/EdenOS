// SPDX-License-Identifier: MPL-2.0
#import <Foundation/NSURLSession.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSDateInterval.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSString.h>
#import <Foundation/NSURLRequest.h>
#import <Foundation/NSURLResponse.h>

@implementation NSURLSessionTaskTransactionMetrics
- (id)request { return _request; }
- (void)_setRequest:(id)v { id old = _request; _request = [v copy]; [old release]; }
- (id)response { return _response; }
- (void)_setResponse:(id)v { id old = _response; _response = [v copy]; [old release]; }
- (id)fetchStartDate { return _fetchStartDate; }
- (void)_setFetchStartDate:(id)v { id old = _fetchStartDate; _fetchStartDate = [v copy]; [old release]; }
- (id)domainLookupStartDate { return _domainLookupStartDate; }
- (void)_setDomainLookupStartDate:(id)v { id old = _domainLookupStartDate; _domainLookupStartDate = [v copy]; [old release]; }
- (id)domainLookupEndDate { return _domainLookupEndDate; }
- (void)_setDomainLookupEndDate:(id)v { id old = _domainLookupEndDate; _domainLookupEndDate = [v copy]; [old release]; }
- (id)connectStartDate { return _connectStartDate; }
- (void)_setConnectStartDate:(id)v { id old = _connectStartDate; _connectStartDate = [v copy]; [old release]; }
- (id)secureConnectionStartDate { return _secureConnectionStartDate; }
- (void)_setSecureConnectionStartDate:(id)v { id old = _secureConnectionStartDate; _secureConnectionStartDate = [v copy]; [old release]; }
- (id)secureConnectionEndDate { return _secureConnectionEndDate; }
- (void)_setSecureConnectionEndDate:(id)v { id old = _secureConnectionEndDate; _secureConnectionEndDate = [v copy]; [old release]; }
- (id)connectEndDate { return _connectEndDate; }
- (void)_setConnectEndDate:(id)v { id old = _connectEndDate; _connectEndDate = [v copy]; [old release]; }
- (id)requestStartDate { return _requestStartDate; }
- (void)_setRequestStartDate:(id)v { id old = _requestStartDate; _requestStartDate = [v copy]; [old release]; }
- (id)requestEndDate { return _requestEndDate; }
- (void)_setRequestEndDate:(id)v { id old = _requestEndDate; _requestEndDate = [v copy]; [old release]; }
- (id)responseStartDate { return _responseStartDate; }
- (void)_setResponseStartDate:(id)v { id old = _responseStartDate; _responseStartDate = [v copy]; [old release]; }
- (id)responseEndDate { return _responseEndDate; }
- (void)_setResponseEndDate:(id)v { id old = _responseEndDate; _responseEndDate = [v copy]; [old release]; }
- (id)networkProtocolName { return _networkProtocolName; }
- (void)_setNetworkProtocolName:(id)v { id old = _networkProtocolName; _networkProtocolName = [v copy]; [old release]; }
- (BOOL)isProxyConnection { return _proxyConnection; }
- (void)_setProxyConnection:(BOOL)v { _proxyConnection = v; }
- (BOOL)isReusedConnection { return _reusedConnection; }
- (void)_setReusedConnection:(BOOL)v { _reusedConnection = v; }
- (NSURLSessionTaskMetricsResourceFetchType)resourceFetchType { return _resourceFetchType; }
- (void)_setResourceFetchType:(NSURLSessionTaskMetricsResourceFetchType)v { _resourceFetchType = v; }
- (int64_t)countOfRequestHeaderBytesSent { return _countOfRequestHeaderBytesSent; }
- (void)_setCountOfRequestHeaderBytesSent:(int64_t)v { _countOfRequestHeaderBytesSent = v; }
- (int64_t)countOfRequestBodyBytesSent { return _countOfRequestBodyBytesSent; }
- (void)_setCountOfRequestBodyBytesSent:(int64_t)v { _countOfRequestBodyBytesSent = v; }
- (int64_t)countOfRequestBodyBytesBeforeEncoding { return _countOfRequestBodyBytesBeforeEncoding; }
- (void)_setCountOfRequestBodyBytesBeforeEncoding:(int64_t)v { _countOfRequestBodyBytesBeforeEncoding = v; }
- (int64_t)countOfResponseHeaderBytesReceived { return _countOfResponseHeaderBytesReceived; }
- (void)_setCountOfResponseHeaderBytesReceived:(int64_t)v { _countOfResponseHeaderBytesReceived = v; }
- (int64_t)countOfResponseBodyBytesReceived { return _countOfResponseBodyBytesReceived; }
- (void)_setCountOfResponseBodyBytesReceived:(int64_t)v { _countOfResponseBodyBytesReceived = v; }
- (int64_t)countOfResponseBodyBytesAfterDecoding { return _countOfResponseBodyBytesAfterDecoding; }
- (void)_setCountOfResponseBodyBytesAfterDecoding:(int64_t)v { _countOfResponseBodyBytesAfterDecoding = v; }
- (id)localAddress { return _localAddress; }
- (void)_setLocalAddress:(id)v { id old = _localAddress; _localAddress = [v copy]; [old release]; }
- (id)localPort { return _localPort; }
- (void)_setLocalPort:(id)v { id old = _localPort; _localPort = [v copy]; [old release]; }
- (id)remoteAddress { return _remoteAddress; }
- (void)_setRemoteAddress:(id)v { id old = _remoteAddress; _remoteAddress = [v copy]; [old release]; }
- (id)remotePort { return _remotePort; }
- (void)_setRemotePort:(id)v { id old = _remotePort; _remotePort = [v copy]; [old release]; }
- (id)negotiatedTLSProtocolVersion { return _negotiatedTLSProtocolVersion; }
- (void)_setNegotiatedTLSProtocolVersion:(id)v { id old = _negotiatedTLSProtocolVersion; _negotiatedTLSProtocolVersion = [v copy]; [old release]; }
- (id)negotiatedTLSCipherSuite { return _negotiatedTLSCipherSuite; }
- (void)_setNegotiatedTLSCipherSuite:(id)v { id old = _negotiatedTLSCipherSuite; _negotiatedTLSCipherSuite = [v copy]; [old release]; }
- (BOOL)isCellular { return _cellular; }
- (void)_setCellular:(BOOL)v { _cellular = v; }
- (BOOL)isExpensive { return _expensive; }
- (void)_setExpensive:(BOOL)v { _expensive = v; }
- (BOOL)isConstrained { return _constrained; }
- (void)_setConstrained:(BOOL)v { _constrained = v; }
- (BOOL)isMultipath { return _multipath; }
- (void)_setMultipath:(BOOL)v { _multipath = v; }
- (NSURLSessionTaskMetricsDomainResolutionProtocol)domainResolutionProtocol { return _domainResolutionProtocol; }
- (void)_setDomainResolutionProtocol:(NSURLSessionTaskMetricsDomainResolutionProtocol)v { _domainResolutionProtocol = v; }
@end

@implementation NSURLSessionTaskMetrics
- (NSArray *)transactionMetrics { return _transactionMetrics; }
- (void)_setTransactionMetrics:(NSArray *)v { NSArray *old = _transactionMetrics; _transactionMetrics = [v copy]; [old release]; }
- (NSDateInterval *)taskInterval { return _taskInterval; }
- (void)_setTaskInterval:(NSDateInterval *)v { NSDateInterval *old = _taskInterval; _taskInterval = [v copy]; [old release]; }
- (NSUInteger)redirectCount { return _redirectCount; }
- (void)_setRedirectCount:(NSUInteger)v { _redirectCount = v; }
@end
