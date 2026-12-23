/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <Foundation/NSURLConnection.h>
#import <Foundation/NSURLRequest.h>
#import <Foundation/NSURLProtocol.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSData.h>
#import <Foundation/NSRaise.h>
#import <Foundation/NSRunLoop.h>
#import <Foundation/NSStream.h>
#import <Foundation/NSValue.h>
#import <Foundation/NSHost.h>
#import <Foundation/NSURL.h>
#import <Foundation/NSURLError.h>
#import <Foundation/NSURLCache.h>
#import <Foundation/NSCachedURLResponse.h>
#import <Foundation/NSError.h>
#import "NSURLConnectionState.h"

@interface NSURLProtocol(private)
+(Class)_URLProtocolClassForRequest:(NSURLRequest *)request;
-(void)scheduleInRunLoop:(NSRunLoop *)runLoop forMode:(NSString *)mode;
-(void)unscheduleFromRunLoop:(NSRunLoop *)runLoop forMode:(NSString *)mode;
@end

@interface NSURLConnection(private) <NSURLProtocolClient>
@end

@implementation NSURLConnection {
   BOOL _isActive;
   BOOL _isCancelled;
   BOOL _isFinished;
}

+(BOOL)canHandleRequest:(NSURLRequest *)request {
   return ([NSURLProtocol _URLProtocolClassForRequest:request]!=nil)?YES:NO;
}

+(NSData *)sendSynchronousRequest:(NSURLRequest *)request returningResponse:(NSURLResponse **)responsep error:(NSError **)errorp {
   NSURLConnectionState *state=[[[NSURLConnectionState alloc] init] autorelease];
   NSURLConnection      *connection=[[self alloc] initWithRequest:request delegate:state startImmediately:NO];

   if(connection==nil){
    if(errorp!=NULL){
     *errorp=[NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorCannotConnectToHost userInfo:nil];
    }
    return nil;
   }

   NSString *mode=@"NSURLConnectionRequestMode";
   [connection scheduleInRunLoop:[NSRunLoop currentRunLoop] forMode:mode];
   [connection start];

   [state receiveAllDataInMode:mode];
   [connection unscheduleFromRunLoop:[NSRunLoop currentRunLoop] forMode:mode];
   [connection cancel];

   NSData *result=nil;

   if([state error]) {
    if (errorp) {
     *errorp=[state error];
    } else {
     NSLog(@"error occurred during request: %@", [state error]);
    }
   } else {
    result = [[connection->_mutableData retain] autorelease];
   }

   if(responsep!=NULL)
    *responsep=[[connection->_response retain] autorelease];

   [connection release];

   return result;
}

+(NSURLConnection *)connectionWithRequest:(NSURLRequest *)request delegate:delegate {
   return [[[self alloc] initWithRequest:request delegate:delegate] autorelease];
}

-initWithRequest:(NSURLRequest *)request delegate:delegate startImmediately:(BOOL)startLoading {
   self=[super init];
   if(self==nil)
    return nil;

   _request=[request copy];
   Class cls=[NSURLProtocol _URLProtocolClassForRequest:request];

   if((_protocol=[[cls alloc] initWithRequest:_request cachedResponse:[[NSURLCache sharedURLCache] cachedResponseForRequest:_request] client:self])==nil){
    [self release];
    return nil;
   }

   _delegate=[delegate retain];

   if(startLoading){
    [self scheduleInRunLoop:[NSRunLoop currentRunLoop] forMode:NSDefaultRunLoopMode];
    [self start];
   }

   return self;
}

-initWithRequest:(NSURLRequest *)request delegate:delegate {
   return [self initWithRequest:request delegate:delegate startImmediately:YES];
}

-(void)dealloc {
   [_request release];
   [_protocol release];
   [_delegate release];
   [_response release];
   [_mutableData release];
   [super dealloc];
}

-(void)start {
   NSURLProtocol *proto=nil;
   @synchronized(self){
    if(_isCancelled || _isFinished || _isActive)
     return;
    _isActive=YES;
    [self retain];
    proto=[_protocol retain];
   }
   [proto startLoading];
   [proto release];
}

-(void)cancel {
   id oldDelegate=nil;
   NSURLProtocol *proto=nil;
   BOOL shouldReleaseActive=NO;
   @synchronized(self){
    if(_isCancelled)
     return;
    _isCancelled=YES;
    oldDelegate=_delegate;
    _delegate=nil;
    proto=[_protocol retain];
    if(_isActive){
     _isActive=NO;
     shouldReleaseActive=YES;
    }
   }
   [proto stopLoading];
   [proto release];
   [oldDelegate release];
   if(shouldReleaseActive){
    [self autorelease];
   }
}

-(void)scheduleInRunLoop:(NSRunLoop *)runLoop forMode:(NSString *)mode {
   if([_protocol respondsToSelector:@selector(scheduleInRunLoop:forMode:)])
    [_protocol scheduleInRunLoop:runLoop forMode:mode];
}

-(void)unscheduleFromRunLoop:(NSRunLoop *)runLoop forMode:(NSString *)mode {
   if([_protocol respondsToSelector:@selector(unscheduleFromRunLoop:forMode:)])
    [_protocol unscheduleFromRunLoop:runLoop forMode:mode];
}

-(void)URLProtocol:(NSURLProtocol *)urlProtocol wasRedirectedToRequest:(NSURLRequest *)request redirectResponse:(NSURLResponse *)redirect {
   (void)urlProtocol;
#if DEBUG
   NSLog(@"wasRedirectedToRequest: %@", request);
#endif
   id del=nil;
   @synchronized(self){
    if(_isCancelled || _isFinished)
     return;
    del=[_delegate retain];
   }
   [self retain];
   if(del && [del respondsToSelector:@selector(connection:willSendRequest:redirectResponse:)]){
    [del connection:self willSendRequest:request redirectResponse:redirect];
   }
   [del release];
   [self release];
}

-(void)URLProtocol:(NSURLProtocol *)urlProtocol didReceiveAuthenticationChallenge:(NSURLAuthenticationChallenge *)challenge {
   (void)urlProtocol;
   (void)challenge;
#if DEBUG
   NSLog(@"didReceiveAuthenticationChallenge: %@", challenge);
#endif
}

-(void)URLProtocol:(NSURLProtocol *)urlProtocol didCancelAuthenticationChallenge:(NSURLAuthenticationChallenge *)challenge {
   (void)urlProtocol;
   (void)challenge;
#if DEBUG
   NSLog(@"didCancelAuthenticationChallenge: %@", challenge);
#endif
}

-(void)URLProtocol:(NSURLProtocol *)urlProtocol didReceiveResponse:(NSURLResponse *)response cacheStoragePolicy:(NSURLCacheStoragePolicy)policy {
   (void)urlProtocol;
#if DEBUG
   NSLog(@"didReceiveResponse: %@", response);
#endif
   id del=nil;
   @synchronized(self){
    if(_isCancelled || _isFinished)
     return;
    [_response release];
    _response=[response retain];
    _storagePolicy=policy;
    del=[_delegate retain];
   }
   [self retain];
   if(del && [del respondsToSelector:@selector(connection:didReceiveResponse:)]){
    [del connection:self didReceiveResponse:response];
   }
   [del release];
   [self release];
}

-(void)URLProtocol:(NSURLProtocol *)urlProtocol cachedResponseIsValid:(NSCachedURLResponse *)cachedResponse {
   (void)urlProtocol;
   (void)cachedResponse;
#if DEBUG
   NSLog(@"cachedResponseIsValid: %@", cachedResponse);
#endif
}

-(void)URLProtocol:(NSURLProtocol *)urlProtocol didLoadData:(NSData *)data {
   (void)urlProtocol;
#if DEBUG
   NSString *str = [[[NSString alloc] initWithData: data encoding: NSUTF8StringEncoding] autorelease];
   NSLog(@"didLoadData: %@", str);
#endif
   id del=nil;
   @synchronized(self){
    if(_isCancelled || _isFinished)
     return;
    if(_mutableData==nil)
     _mutableData=[[NSMutableData alloc] init];
    if(data!=nil)
     [_mutableData appendData:data];
    del=[_delegate retain];
   }
   [self retain];
   if(del && [del respondsToSelector:@selector(connection:didReceiveData:)]){
    [del connection:self didReceiveData:data];
   }
   [del release];
   [self release];
}

-(void)URLProtocol:(NSURLProtocol *)urlProtocol didFailWithError:(NSError *)error {
   (void)urlProtocol;
#if DEBUG
   NSLog(@"didFailWithError: %@", error);
#endif
   id del=nil;
   BOOL shouldReleaseActive=NO;
   @synchronized(self){
    if(_isCancelled || _isFinished)
     return;
    _isFinished=YES;
    del=_delegate;
    _delegate=nil;
    if(_isActive){
     _isActive=NO;
     shouldReleaseActive=YES;
    }
   }
   [self retain];
   if(del && [del respondsToSelector:@selector(connection:didFailWithError:)]){
    [del connection:self didFailWithError:error];
   }
   [del release];
   if(shouldReleaseActive){
    [self autorelease];
   }
   [self release];
}

-(void)URLProtocolDidFinishLoading:(NSURLProtocol *)urlProtocol {
   (void)urlProtocol;
#if DEBUG
   NSLog(@"URLProtocolDidFinishLoading: %@", urlProtocol);
#endif
   id del=nil;
   BOOL shouldReleaseActive=NO;
   NSURLCacheStoragePolicy storagePolicy=NSURLCacheStorageNotAllowed;
   NSURLResponse *resp=nil;
   NSMutableData *mutData=nil;
   NSURLRequest *req=nil;
   @synchronized(self){
    if(_isCancelled || _isFinished)
     return;
    _isFinished=YES;
    del=_delegate;
    _delegate=nil;
    storagePolicy=_storagePolicy;
    resp=[_response retain];
    mutData=[_mutableData retain];
    req=[_request retain];
    if(_isActive){
     _isActive=NO;
     shouldReleaseActive=YES;
    }
   }
   [self retain];

   if(storagePolicy==NSURLCacheStorageNotAllowed){
    [[NSURLCache sharedURLCache] removeCachedResponseForRequest:req];
   } else if(resp!=nil){
    NSCachedURLResponse *cachedResponse=[[[NSCachedURLResponse alloc] initWithResponse:resp data:mutData userInfo:nil storagePolicy:storagePolicy] autorelease];

    if(del && [del respondsToSelector:@selector(connection:willCacheResponse:)])
     cachedResponse=[del connection:self willCacheResponse:cachedResponse];

    if(cachedResponse!=nil){
     [[NSURLCache sharedURLCache] storeCachedResponse:cachedResponse forRequest:req];
    }
   }

   if(del && [del respondsToSelector:@selector(connectionDidFinishLoading:)]){
    [del connectionDidFinishLoading:self];
   }

   [req release];
   [mutData release];
   [resp release];
   [del release];
   if(shouldReleaseActive){
    [self autorelease];
   }
   [self release];
}

@end
