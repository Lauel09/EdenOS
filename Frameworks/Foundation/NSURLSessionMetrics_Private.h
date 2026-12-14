// SPDX-License-Identifier: MPL-2.0
#import <Foundation/NSURLSession.h>

@interface NSURLSessionTaskTransactionMetrics (F63Private)
- (void)_setRequest:(id)v;
- (void)_setResponse:(id)v;
- (void)_setFetchStartDate:(id)v;
- (void)_setDomainLookupStartDate:(id)v;
- (void)_setDomainLookupEndDate:(id)v;
- (void)_setConnectStartDate:(id)v;
- (void)_setSecureConnectionStartDate:(id)v;
- (void)_setSecureConnectionEndDate:(id)v;
- (void)_setConnectEndDate:(id)v;
- (void)_setRequestStartDate:(id)v;
- (void)_setRequestEndDate:(id)v;
- (void)_setResponseStartDate:(id)v;
- (void)_setResponseEndDate:(id)v;
- (void)_setNetworkProtocolName:(id)v;
- (void)_setProxyConnection:(BOOL)v;
- (void)_setReusedConnection:(BOOL)v;
- (void)_setResourceFetchType:(NSURLSessionTaskMetricsResourceFetchType)v;
- (void)_setCountOfRequestHeaderBytesSent:(int64_t)v;
- (void)_setCountOfRequestBodyBytesSent:(int64_t)v;
- (void)_setCountOfRequestBodyBytesBeforeEncoding:(int64_t)v;
- (void)_setCountOfResponseHeaderBytesReceived:(int64_t)v;
- (void)_setCountOfResponseBodyBytesReceived:(int64_t)v;
- (void)_setCountOfResponseBodyBytesAfterDecoding:(int64_t)v;
- (void)_setLocalAddress:(id)v;
- (void)_setLocalPort:(id)v;
- (void)_setRemoteAddress:(id)v;
- (void)_setRemotePort:(id)v;
- (void)_setNegotiatedTLSProtocolVersion:(id)v;
- (void)_setNegotiatedTLSCipherSuite:(id)v;
- (void)_setCellular:(BOOL)v;
- (void)_setExpensive:(BOOL)v;
- (void)_setConstrained:(BOOL)v;
- (void)_setMultipath:(BOOL)v;
- (void)_setDomainResolutionProtocol:(NSURLSessionTaskMetricsDomainResolutionProtocol)v;
@end

@interface NSURLSessionTaskMetrics (F63Private)
- (void)_setTransactionMetrics:(NSArray *)v;
- (void)_setTaskInterval:(NSDateInterval *)v;
- (void)_setRedirectCount:(NSUInteger)v;
@end
