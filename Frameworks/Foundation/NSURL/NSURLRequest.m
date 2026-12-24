/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <Foundation/NSURLRequest.h>
#import <Foundation/NSMutableURLRequest.h>
#import <Foundation/NSURL.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSStream.h>
#import <Foundation/NSData.h>
#import <Foundation/NSCoder.h>
#import <Foundation/NSSet.h>
#import <Foundation/NSRaise.h>

@implementation NSURLRequest

-initWithURLRequest:(NSURLRequest *)other {
   _url=[[other URL] copy];
   _cachePolicy=[other cachePolicy];
   _timeoutInterval=[other timeoutInterval];
   
   NSData *data=[other HTTPBody];
   if(data!=nil)
    _bodyDataOrStream=[data copy];
   else
    _bodyDataOrStream=[[other HTTPBodyStream] retain];
   
   _headerFields=[[other allHTTPHeaderFields] mutableCopy];
   if(_headerFields==nil)
    _headerFields=[NSMutableDictionary new];
   _method=[[other HTTPMethod] copy];
   if(_method==nil)
    _method=[@"GET" copy];
   _mainDocumentURL=[[other mainDocumentURL] copy];
   _handleCookies=[other HTTPShouldHandleCookies];
   _shouldUsePipelining=[other HTTPShouldUsePipelining];
   _networkServiceType=[other networkServiceType];
   _attribution=[other attribution];
   _allowsCellularAccess=[other allowsCellularAccess];
   _allowsExpensiveNetworkAccess=[other allowsExpensiveNetworkAccess];
   _allowsConstrainedNetworkAccess=[other allowsConstrainedNetworkAccess];
   _assumesHTTP3Capable=[other assumesHTTP3Capable];
   _requiresDNSSECValidation=[other requiresDNSSECValidation];
   _allowsPersistentDNS=[other allowsPersistentDNS];
   return self;
}

-initWithURL:(NSURL *)url {
// apparently the default is 4 minutes
   return [self initWithURL:url cachePolicy:NSURLRequestUseProtocolCachePolicy timeoutInterval:60*4];
}

-initWithURL:(NSURL *)url cachePolicy:(NSURLRequestCachePolicy)cachePolicy timeoutInterval:(NSTimeInterval)timeout {
   _url=[url copy];
   _cachePolicy=cachePolicy;
   _timeoutInterval=timeout;
   _bodyDataOrStream=nil;
   _headerFields=[NSMutableDictionary new];
   _method=[@"GET" copy];
   _mainDocumentURL=nil;
   _handleCookies=YES;
   _shouldUsePipelining=NO;
   _networkServiceType=NSURLNetworkServiceTypeDefault;
   _attribution=NSURLRequestAttributionDeveloper;
   _allowsCellularAccess=YES;
   _allowsExpensiveNetworkAccess=YES;
   _allowsConstrainedNetworkAccess=YES;
   _assumesHTTP3Capable=NO;
   _requiresDNSSECValidation=NO;
   _allowsPersistentDNS=NO;
   return self;
}

-init {
   return [self initWithURL:nil];
}

-(void)dealloc {
   [_url release];
   [_bodyDataOrStream release];
   [_headerFields release];
   [_method release];
   [_mainDocumentURL release];
   [super dealloc];
}

+requestWithURL:(NSURL *)url {
   return [[[self alloc] initWithURL:url] autorelease];
}

+requestWithURL:(NSURL *)url cachePolicy:(NSURLRequestCachePolicy)cachePolicy timeoutInterval:(NSTimeInterval)timeout {
   return [[[self alloc] initWithURL:url cachePolicy:cachePolicy timeoutInterval:timeout] autorelease];
}

+ (BOOL)supportsSecureCoding {
   return YES;
}

- (void)encodeWithCoder:(NSCoder *)coder {
   if ([coder allowsKeyedCoding]) {
      if (_url != nil) {
         NSString *urlString = [_url absoluteString];
         if (urlString != nil)
            [coder encodeObject:urlString forKey:@"NSURLRequestURLString"];
      }
      [coder encodeInteger:(NSInteger)_cachePolicy forKey:@"NSURLRequestCachePolicy"];
      [coder encodeDouble:_timeoutInterval forKey:@"NSURLRequestTimeoutInterval"];
      if (_method != nil)
         [coder encodeObject:_method forKey:@"NSURLRequestHTTPMethod"];
      if ([_bodyDataOrStream isKindOfClass:[NSData class]])
         [coder encodeObject:_bodyDataOrStream forKey:@"NSURLRequestHTTPBody"];
      if (_headerFields != nil)
         [coder encodeObject:_headerFields forKey:@"NSURLRequestHTTPHeaders"];
      if (_mainDocumentURL != nil) {
         NSString *mainDocString = [_mainDocumentURL absoluteString];
         if (mainDocString != nil)
            [coder encodeObject:mainDocString forKey:@"NSURLRequestMainDocumentURLString"];
      }
      [coder encodeBool:_handleCookies forKey:@"NSURLRequestHTTPShouldHandleCookies"];
      [coder encodeInteger:(NSInteger)_networkServiceType forKey:@"NSURLRequestNetworkServiceType"];
      [coder encodeBool:_allowsCellularAccess forKey:@"NSURLRequestAllowsCellularAccess"];
      [coder encodeBool:_allowsExpensiveNetworkAccess forKey:@"NSURLRequestAllowsExpensiveNetworkAccess"];
      [coder encodeBool:_allowsConstrainedNetworkAccess forKey:@"NSURLRequestAllowsConstrainedNetworkAccess"];
      [coder encodeBool:_assumesHTTP3Capable forKey:@"NSURLRequestAssumesHTTP3Capable"];
      [coder encodeInteger:(NSInteger)_attribution forKey:@"NSURLRequestAttribution"];
      [coder encodeBool:_requiresDNSSECValidation forKey:@"NSURLRequestRequiresDNSSECValidation"];
      [coder encodeBool:_allowsPersistentDNS forKey:@"NSURLRequestAllowsPersistentDNS"];
   }
}

- (instancetype)initWithCoder:(NSCoder *)coder {
   if (![coder allowsKeyedCoding]) {
      [self release];
      return nil;
   }
   NSString *urlString = [coder decodeObjectOfClass:[NSString class] forKey:@"NSURLRequestURLString"];
   NSURL *url = (urlString != nil) ? [NSURL URLWithString:urlString] : nil;
   NSURLRequestCachePolicy policy = (NSURLRequestCachePolicy)[coder decodeIntegerForKey:@"NSURLRequestCachePolicy"];
   NSTimeInterval timeout = [coder containsValueForKey:@"NSURLRequestTimeoutInterval"]
                                ? [coder decodeDoubleForKey:@"NSURLRequestTimeoutInterval"]
                                : 60 * 4;
   self = [self initWithURL:url cachePolicy:policy timeoutInterval:timeout];
   if (self == nil)
      return nil;

   NSString *method = [coder decodeObjectOfClass:[NSString class] forKey:@"NSURLRequestHTTPMethod"];
   if (method != nil) {
      [_method release];
      _method = [method copy];
   }
   NSData *body = [coder decodeObjectOfClass:[NSData class] forKey:@"NSURLRequestHTTPBody"];
   if (body != nil) {
      [_bodyDataOrStream release];
      _bodyDataOrStream = [body copy];
   }
   NSSet *headerClasses = [NSSet setWithObjects:[NSDictionary class], [NSString class], nil];
   NSDictionary *headers = [coder decodeObjectOfClasses:headerClasses forKey:@"NSURLRequestHTTPHeaders"];
   if ([headers isKindOfClass:[NSDictionary class]]) {
      [_headerFields release];
      _headerFields = [headers mutableCopy];
   }
   NSString *mainDocString = [coder decodeObjectOfClass:[NSString class] forKey:@"NSURLRequestMainDocumentURLString"];
   NSURL *mainDoc = (mainDocString != nil) ? [NSURL URLWithString:mainDocString] : nil;
   if (mainDoc != nil) {
      [_mainDocumentURL release];
      _mainDocumentURL = [mainDoc copy];
   }
   if ([coder containsValueForKey:@"NSURLRequestHTTPShouldHandleCookies"])
      _handleCookies = [coder decodeBoolForKey:@"NSURLRequestHTTPShouldHandleCookies"];
   if ([coder containsValueForKey:@"NSURLRequestNetworkServiceType"])
      _networkServiceType = (NSURLRequestNetworkServiceType)[coder decodeIntegerForKey:@"NSURLRequestNetworkServiceType"];
   if ([coder containsValueForKey:@"NSURLRequestAllowsCellularAccess"])
      _allowsCellularAccess = [coder decodeBoolForKey:@"NSURLRequestAllowsCellularAccess"];
   if ([coder containsValueForKey:@"NSURLRequestAllowsExpensiveNetworkAccess"])
      _allowsExpensiveNetworkAccess = [coder decodeBoolForKey:@"NSURLRequestAllowsExpensiveNetworkAccess"];
   if ([coder containsValueForKey:@"NSURLRequestAllowsConstrainedNetworkAccess"])
      _allowsConstrainedNetworkAccess = [coder decodeBoolForKey:@"NSURLRequestAllowsConstrainedNetworkAccess"];
   if ([coder containsValueForKey:@"NSURLRequestAssumesHTTP3Capable"])
      _assumesHTTP3Capable = [coder decodeBoolForKey:@"NSURLRequestAssumesHTTP3Capable"];
   if ([coder containsValueForKey:@"NSURLRequestAttribution"])
      _attribution = (NSURLRequestAttribution)[coder decodeIntegerForKey:@"NSURLRequestAttribution"];
   if ([coder containsValueForKey:@"NSURLRequestRequiresDNSSECValidation"])
      _requiresDNSSECValidation = [coder decodeBoolForKey:@"NSURLRequestRequiresDNSSECValidation"];
   if ([coder containsValueForKey:@"NSURLRequestAllowsPersistentDNS"])
      _allowsPersistentDNS = [coder decodeBoolForKey:@"NSURLRequestAllowsPersistentDNS"];
   return self;
}

-copyWithZone:(NSZone *)zone {
   return [self retain];
}

-mutableCopyWithZone:(NSZone *)zone {
   return [[NSMutableURLRequest alloc] initWithURLRequest:self];
}

static BOOL NSURLRequestObjectsEqual(id a, id b) {
   if (a == b)
      return YES;
   if (a == nil || b == nil)
      return NO;
   return [a isEqual:b];
}

- (BOOL)isEqual:(id)other {
   if (self == other)
      return YES;
   if (![other isKindOfClass:[NSURLRequest class]])
      return NO;
   NSURLRequest *req = (NSURLRequest *)other;
   if (_cachePolicy != req->_cachePolicy)
      return NO;
   if (_timeoutInterval != req->_timeoutInterval)
      return NO;
   if (_handleCookies != req->_handleCookies)
      return NO;
   if (_allowsCellularAccess != req->_allowsCellularAccess)
      return NO;
   if (_allowsExpensiveNetworkAccess != req->_allowsExpensiveNetworkAccess)
      return NO;
   if (_allowsConstrainedNetworkAccess != req->_allowsConstrainedNetworkAccess)
      return NO;
   if (_assumesHTTP3Capable != req->_assumesHTTP3Capable)
      return NO;
   if (_attribution != req->_attribution)
      return NO;
   if (_requiresDNSSECValidation != req->_requiresDNSSECValidation)
      return NO;
   if (_allowsPersistentDNS != req->_allowsPersistentDNS)
      return NO;
   if (!NSURLRequestObjectsEqual(_url, req->_url))
      return NO;
   if (!NSURLRequestObjectsEqual(_method, req->_method))
      return NO;
   if (!NSURLRequestObjectsEqual(_mainDocumentURL, req->_mainDocumentURL))
      return NO;
   if (!NSURLRequestObjectsEqual(_bodyDataOrStream, req->_bodyDataOrStream))
      return NO;
   if (!NSURLRequestObjectsEqual(_headerFields, req->_headerFields))
      return NO;
   return YES;
}

- (NSUInteger)hash {
   NSUInteger h = [_url hash] ^ [_method hash] ^ (NSUInteger)_cachePolicy;
   h ^= ((NSUInteger)_allowsCellularAccess << 1) |
        ((NSUInteger)_allowsExpensiveNetworkAccess << 2) |
        ((NSUInteger)_allowsConstrainedNetworkAccess << 3) |
        ((NSUInteger)_assumesHTTP3Capable << 4) |
        ((NSUInteger)_attribution << 5);
   return h;
}

-(NSURL *)URL {
   return _url;
}

-(NSURLRequestCachePolicy)cachePolicy {
   return _cachePolicy;
}

-(NSTimeInterval)timeoutInterval {
   return _timeoutInterval;
}

-(NSString *)HTTPMethod {
   return _method;
}

-(NSData *)HTTPBody {
   if([_bodyDataOrStream isKindOfClass:[NSData class]])
    return _bodyDataOrStream;
    
   return nil;
}

-(NSInputStream *)HTTPBodyStream {
   if([_bodyDataOrStream isKindOfClass:[NSInputStream class]])
    return _bodyDataOrStream;
    
   return nil;
}

-(NSDictionary *)allHTTPHeaderFields {
   return _headerFields;
}

-(NSString *)valueForHTTPHeaderField:(NSString *)field {
   field=[field uppercaseString];
   
   return [_headerFields objectForKey:field];
}

-(NSURL *)mainDocumentURL {
   return _mainDocumentURL;
}

-(BOOL)HTTPShouldHandleCookies {
   return _handleCookies;
}

-(BOOL)HTTPShouldUsePipelining {
   return _shouldUsePipelining;
}

-(NSURLRequestNetworkServiceType)networkServiceType {
   return _networkServiceType;
}

-(BOOL)allowsCellularAccess {
   return _allowsCellularAccess;
}

-(BOOL)allowsExpensiveNetworkAccess {
   return _allowsExpensiveNetworkAccess;
}

-(BOOL)allowsConstrainedNetworkAccess {
   return _allowsConstrainedNetworkAccess;
}

-(BOOL)assumesHTTP3Capable {
   return _assumesHTTP3Capable;
}

-(NSURLRequestAttribution)attribution {
   return _attribution;
}

-(BOOL)requiresDNSSECValidation {
   return _requiresDNSSECValidation;
}

-(BOOL)allowsPersistentDNS {
   return _allowsPersistentDNS;
}

-(NSString *)description {
   return [NSString stringWithFormat:@"<%@ %x: url=%@>",object_getClass(self),self,_url];
}

@end
