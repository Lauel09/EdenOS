/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <CoreFoundation/CoreFoundation.h>
#import <Foundation/Foundation.h>
#import <Foundation/NSKeyedUnarchiver.h>
#import <Foundation/NSKeyedArchiver.h>
#import <Foundation/NSRaise.h>
#import <Foundation/NSPropertyList.h>
#import <Foundation/FoundationErrors.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <unistd.h>
#include <errno.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/param.h>
#include <sys/mount.h>
#include <sys/attr.h>

NSString * const NSURLFileScheme = @"file";

FOUNDATION_EXPORT NSString * const NSURLNameKey = @"NSURLNameKey";
FOUNDATION_EXPORT NSString * const NSURLIsDirectoryKey = @"NSURLIsDirectoryKey";
FOUNDATION_EXPORT NSString * const NSURLIsRegularFileKey = @"NSURLIsRegularFileKey";
FOUNDATION_EXPORT NSString * const NSURLIsSymbolicLinkKey = @"NSURLIsSymbolicLinkKey";
FOUNDATION_EXPORT NSString * const NSURLIsHiddenKey = @"NSURLIsHiddenKey";
FOUNDATION_EXPORT NSString * const NSURLIsReadableKey = @"NSURLIsReadableKey";
FOUNDATION_EXPORT NSString * const NSURLIsWritableKey = @"NSURLIsWritableKey";
FOUNDATION_EXPORT NSString * const NSURLIsExecutableKey = @"NSURLIsExecutableKey";
FOUNDATION_EXPORT NSString * const NSURLFileSizeKey = @"NSURLFileSizeKey";
FOUNDATION_EXPORT NSString * const NSURLTotalFileAllocatedSizeKey = @"NSURLTotalFileAllocatedSizeKey";
FOUNDATION_EXPORT NSString * const NSURLCreationDateKey = @"NSURLCreationDateKey";
FOUNDATION_EXPORT NSString * const NSURLContentModificationDateKey = @"NSURLContentModificationDateKey";
FOUNDATION_EXPORT NSString * const NSURLFileResourceTypeKey = @"NSURLFileResourceTypeKey";
FOUNDATION_EXPORT NSString * const NSURLCanonicalPathKey = @"NSURLCanonicalPathKey";
FOUNDATION_EXPORT NSString * const NSURLVolumeURLKey = @"NSURLVolumeURLKey";

FOUNDATION_EXPORT NSString * const NSURLFileResourceTypeNamedPipe = @"NSURLFileResourceTypeNamedPipe";
FOUNDATION_EXPORT NSString * const NSURLFileResourceTypeCharacterSpecial = @"NSURLFileResourceTypeCharacterSpecial";
FOUNDATION_EXPORT NSString * const NSURLFileResourceTypeDirectory = @"NSURLFileResourceTypeDirectory";
FOUNDATION_EXPORT NSString * const NSURLFileResourceTypeBlockSpecial = @"NSURLFileResourceTypeBlockSpecial";
FOUNDATION_EXPORT NSString * const NSURLFileResourceTypeRegular = @"NSURLFileResourceTypeRegular";
FOUNDATION_EXPORT NSString * const NSURLFileResourceTypeSymbolicLink = @"NSURLFileResourceTypeSymbolicLink";
FOUNDATION_EXPORT NSString * const NSURLFileResourceTypeSocket = @"NSURLFileResourceTypeSocket";
FOUNDATION_EXPORT NSString * const NSURLFileResourceTypeUnknown = @"NSURLFileResourceTypeUnknown";

/* RFC 1808, no IPV6

   RFC1808 says ? is part of net_loc prior to / abs_path
   Apple treats ? in net_loc as a query without /, seems reasonable
 */

@interface NSURL () {
   CFURLRef _cfurlCache;
}
@end

@implementation NSURL

typedef struct {
   NSString *original;
   NSInteger length;
   unichar  *unicode;
   NSInteger position;
   unichar  *part;
   NSInteger partLength;
   NSInteger partPosition;
} urlScanner;

static void initScanner(urlScanner *scanner,NSString *string){
   scanner->original=string;
   scanner->length=[string length];
   scanner->unicode=NSZoneMalloc(NULL,sizeof(unichar)*scanner->length);
   [string getCharacters:scanner->unicode];
   scanner->position=0;
   scanner->part=NSZoneMalloc(NULL,sizeof(unichar)*scanner->length);
   scanner->partLength=0;
   scanner->partPosition=0;
}

static void deallocScanner(urlScanner *scanner){
   NSZoneFree(NULL,scanner->unicode);
   NSZoneFree(NULL,scanner->part);
}

static BOOL isPercentHexDigit(unichar c){
   return (c>='0' && c<='9') || (c>='a' && c<='f') || (c>='A' && c<='F');
}

/* Apple's NSURL percent-encodes a '%' that does not start a valid escape:
   "http://x/%zz" round-trips as "http://x/%25zz" while -path stays "/%zz".
   Host probe: F142-pct url-invalid. */
static NSString *URLStringByEncodingInvalidPercents(NSString *string){
   NSUInteger length=[string length];
   unichar *chars=NSZoneMalloc(NULL,sizeof(unichar)*(length*3+1));
   NSUInteger count=0;
   for(NSUInteger i=0;i<length;i++){
    unichar c=[string characterAtIndex:i];
    if(c=='%' && !(i+2<length && isPercentHexDigit([string characterAtIndex:i+1]) &&
                   isPercentHexDigit([string characterAtIndex:i+2]))){
     chars[count++]='%'; chars[count++]='2'; chars[count++]='5';
    }
    else
     chars[count++]=c;
   }
   NSString *result=[NSString stringWithCharacters:chars length:count];
   NSZoneFree(NULL,chars);
   return result;
}

static void beginPartScan(urlScanner *scanner){
   scanner->partLength=0;
   scanner->partPosition=scanner->position;
}

static BOOL resetPartScan(urlScanner *scanner){
   scanner->position=scanner->partPosition;
   return NO;
}

static BOOL more_characters(urlScanner *scanner){
   return (scanner->position<scanner->length)?YES:NO;
}

static int peekCharacter(urlScanner *scanner){
   if(!more_characters(scanner))
    return -1;

   return scanner->unicode[scanner->position];
}

static int nextCharacter(urlScanner *scanner){
   if(!more_characters(scanner))
    return -1;
    
   return scanner->unicode[scanner->position++];
}

static void backupCharacter(urlScanner *scanner){
   if(scanner->position==0)
    [NSException raise:@"NSURLInternalErrorException" format:@"scanning before string in backupCharacter()"];

   scanner->position--;
}

static void internPartCharacter(urlScanner *scanner,unichar code){
   scanner->part[scanner->partLength++]=code;
}

static void consume_next(urlScanner *scanner){
   internPartCharacter(scanner,nextCharacter(scanner));
}

static NSString *allocPart(urlScanner *scanner){
	if (scanner->partLength > 0) return [[NSString alloc] initWithCharacters:scanner->part length:scanner->partLength];
	else return nil;
}

static BOOL consume_reserved(urlScanner *scanner){
   BOOL result=NO;
   
   while(more_characters(scanner)){
    unichar check=peekCharacter(scanner);
    
    if((check==';') || (check=='/') || (check=='?') || (check==':') || (check=='@') || (check=='&') || (check=='=')){
     result=YES;
     consume_next(scanner);
    }
    else
     break;
   }
   
   return result;
}

static BOOL consume_extra(urlScanner *scanner){
   BOOL result=NO;
   
   while(more_characters(scanner)){
    unichar check=peekCharacter(scanner);
    
    if((check=='!') || (check=='*') || (check=='\'') || (check=='(') || (check==')') || (check==',')){
     result=YES;
     consume_next(scanner);
    }
    else
     break;
   }
   
   return result;
}

static BOOL consume_safe(urlScanner *scanner){
   BOOL result=NO;
   
   while(more_characters(scanner)){
    unichar check=peekCharacter(scanner);
    
    if((check=='$') || (check=='-') || (check=='_') || (check=='.') || (check=='+')){
     result=YES;
     consume_next(scanner);
    }
    else
     break;
   }
   
   return result;
}

static BOOL consume_digit(urlScanner *scanner){
   BOOL result=NO;
   
   while(more_characters(scanner)){
    unichar check=peekCharacter(scanner);
    
    if(check>='0' && check<='9'){
     result=YES;
     consume_next(scanner);
    }
    else
     break;
   }
   
   return result;
}

static BOOL consume_alpha(urlScanner *scanner){
   BOOL result=NO;
   
   while(more_characters(scanner)){
    unichar check=peekCharacter(scanner);
    
    if((check>='A' && check<='Z') || (check>='a' && check<='z')){
     result=YES;
     consume_next(scanner);
    }
    else
     break;
   }
   
   return result;
}

static BOOL isHex(unichar code){   
   if(code>='a' && code<='f')
    return YES;
   if(code>='A' && code<='F')
    return YES;
   if(code>='0' && code<='9')
    return YES;

   return NO;
}

static BOOL consume_escape_hex(urlScanner *scanner){
   if(!more_characters(scanner))
    return NO;
   if(!isHex(peekCharacter(scanner)))
    return NO;
   
   consume_next(scanner);

   if(!more_characters(scanner))
    return NO;
   if(!isHex(peekCharacter(scanner)))
    return NO;

   consume_next(scanner);

   return YES;
}


static BOOL consume_unreserved(urlScanner *scanner){
   BOOL result=NO;

   while(more_characters(scanner)){
    BOOL alpha=consume_alpha(scanner);
    BOOL digit=consume_digit(scanner);
    BOOL safe=consume_safe(scanner);
    BOOL extra=consume_extra(scanner);
    
    if(alpha || digit || safe || extra)
     result=YES;
    else
     break;
   }
   return result;
}

static BOOL consume_uchar(urlScanner *scanner){
   BOOL result=NO;
 
   while(more_characters(scanner)){
    if(consume_unreserved(scanner))
     result=YES;
    else {
     if(peekCharacter(scanner)=='%'){
      consume_next(scanner);
      if(!consume_escape_hex(scanner))
       return NO;
      else
       result=YES;
     }
     else
      break;
    }
   }
   
   return result;
}

static BOOL consume_pchar(urlScanner *scanner){
   BOOL result=NO;
   
   while(more_characters(scanner)){
    if(consume_uchar(scanner))
     result=YES;
    
    unichar code=peekCharacter(scanner);
    if(code==':' || code=='@' || code=='&' || code=='='){
     result=YES;
     consume_next(scanner);
    }
    else
     break;
   }
   
   return result;
}

static void scan_fragment(urlScanner *scanner,NSURL *url){
   if(peekCharacter(scanner)!='#')
    return;
    
   nextCharacter(scanner);
   
   beginPartScan(scanner);
   
   while(more_characters(scanner)){
    BOOL uchar=consume_uchar(scanner);
    BOOL reserved=consume_reserved(scanner);

    if(!(uchar || reserved))
     break;
   }
   
   url->_fragment=allocPart(scanner);
}

static void scan_query(urlScanner *scanner,NSURL *url){
   if(peekCharacter(scanner)!='?')
    return;
    
   nextCharacter(scanner);
   
   beginPartScan(scanner);
   
   while(more_characters(scanner)){
    BOOL uchar=consume_uchar(scanner);
    BOOL reserved=consume_reserved(scanner);
    
    if(!(uchar || reserved))
     break;
   }
   
   url->_query=allocPart(scanner);
}

static void scan_net_loc(urlScanner *scanner,NSURL *url){
   if(peekCharacter(scanner)!='/')
    return;
    
   nextCharacter(scanner);
   if(peekCharacter(scanner)!='/'){
    backupCharacter(scanner);
    return;
   }
   nextCharacter(scanner);

   beginPartScan(scanner);

   while(more_characters(scanner)){
    consume_pchar(scanner);
    
    unichar code=peekCharacter(scanner);
 
    if(code==';')
     consume_next(scanner);
    else if(code=='[' || code==']')
     consume_next(scanner);  /* RFC 3986 IP-literal delimiters */
    else
     break;
   }

// split into user:pw@host:port
   NSInteger hostEnd=scanner->partLength;
   int host=0;
   int login;
   
   for(login=0;login<scanner->partLength;login++)
    if(scanner->part[login]=='@')
     break;
   
   if(login<scanner->partLength){
    host=login+1;

    int user;
    
    for(user=0;user<login;user++)
     if(scanner->part[user]==':')
      break;
      
    url->_user=[[NSString alloc] initWithCharacters:scanner->part length:user];
    if(user<login)
     url->_password=[[NSString alloc] initWithCharacters:scanner->part+user+1 length:login-(user+1)];
   }

   NSInteger portEnd=scanner->partLength;   
   int port;
   BOOL bracketed=NO;
   int hostStart=host;

   if(host<scanner->partLength && scanner->part[host]=='['){
    int close;

    for(close=host+1;close<scanner->partLength;close++)
     if(scanner->part[close]==']')
      break;

    if(close<scanner->partLength){
     bracketed=YES;
     hostStart=host+1;
     hostEnd=close;
     for(port=close+1;port<scanner->partLength;port++)
      if(scanner->part[port]==':')
       break;
    }
    else
     port=scanner->partLength;
   }
   else {
    for(port=host;port<scanner->partLength;port++)
     if(scanner->part[port]==':')
      break;
   }
   
   if(port<scanner->partLength){
    if(!bracketed)
     hostEnd=port;
    
    port++;
    NSString  *string=[[NSString alloc] initWithCharacters:scanner->part+port length:portEnd-port];
    NSScanner *portScanner=[[NSScanner alloc] initWithString:string];
    int        portNumber;
    
    if([portScanner scanInt:&portNumber] && [portScanner isAtEnd])
     url->_port=[[NSNumber alloc] initWithInt:portNumber];

    [portScanner release];
    [string release];
   }
   
   if(hostEnd-hostStart>0)
    url->_host=[[NSString alloc] initWithCharacters:scanner->part+hostStart length:hostEnd-hostStart];
}

static BOOL scan_scheme(urlScanner *scanner,NSURL *url){
   beginPartScan(scanner);

   while(more_characters(scanner)){
    BOOL alpha=consume_alpha(scanner);
    BOOL digit=consume_digit(scanner);
    
    if(!(alpha || digit)){
     unichar check=peekCharacter(scanner);
     
     if((check=='+') || (check=='-') || (check=='.'))
      consume_next(scanner);
     else if(check==':'){
      nextCharacter(scanner);
      url->_scheme=allocPart(scanner);
      return YES;
     }
     else
      break;
    }
   }
   
   resetPartScan(scanner);
   return NO;
}

static void scan_rel_path(urlScanner *scanner,NSURL *url){
   beginPartScan(scanner);

   while(more_characters(scanner)){
    consume_pchar(scanner);

    unichar check=peekCharacter(scanner);
    /* RFC 3986 sub-delims stay in the path; Apple keeps ";" and "," there
       (host: ftp ;type=i, data: base64 payload). */
    if(check=='/' || check==';' || check==',')
     consume_next(scanner);
    else
     break;
   }

   url->_path=allocPart(scanner);

   /* Apple keeps ";params" in the path (parameterString is always nil
      since 10.15; host probe: ftp://...;type=i). */
   scan_query(scanner,url);
}

static void scan_abs_path(urlScanner *scanner,NSURL *url){
   scan_rel_path(scanner,url);
}

static void scan_net_path(urlScanner *scanner,NSURL *url){
   scan_net_loc(scanner,url);
   scan_abs_path(scanner,url);
}

static BOOL scanURL(urlScanner *scanner,NSURL *url){
   scan_scheme(scanner,url);
   scan_net_path(scanner,url);
   scan_fragment(scanner,url);

   return more_characters(scanner)?NO:YES;
}

-initWithScheme:(NSString *)scheme host:(NSString *)host path:(NSString *)path {
   _scheme=[scheme copy];
   _host=[host copy];
   _path=[path copy];
   return self;
}

-initFileURLWithPath:(NSString *)path {
	if (![path hasPrefix: @"/"])
     path = [@"/" stringByAppendingString: path];

	// Apple stores the path percent-encoded: -absoluteString shows %20,
	// -path decodes it (host probe: urlhost).
	path = [path stringByAddingPercentEscapesUsingEncoding:NSUTF8StringEncoding];

	// Apple: a file URL has no host; -description is "file:///path", not
	// "file://localhost/path" (host probe: Y3-fprobe url_file/url_append).
	return [self initWithScheme: NSURLFileScheme host: nil path:path];
}

-initFileURLWithPath:(NSString *)path isDirectory:(BOOL)isDirectory {
	if (path == nil || [path length] == 0) {
		[self dealloc];
		return nil;
	}
	if (![path isAbsolutePath])
		path = [[[NSFileManager defaultManager] currentDirectoryPath] stringByAppendingPathComponent:path];
	if (isDirectory) {
		if (![path hasSuffix:@"/"])
			path = [path stringByAppendingString:@"/"];
	}
	else {
		while ([path length] > 1 && [path hasSuffix:@"/"])
			path = [path substringToIndex:[path length] - 1];
	}
	return [self initFileURLWithPath:path];
}

+fileURLWithPath:(NSString *)path isDirectory:(BOOL)isDirectory {
   return [[[self alloc] initFileURLWithPath:path isDirectory:isDirectory] autorelease];
}

-initWithString:(NSString *)string {
   return [self initWithString:string relativeToURL:nil];
}

-initWithString:(NSString *)string relativeToURL:(NSURL *)parent {
   urlScanner scannerStruct,*scanner=&scannerStruct;

   if(string==nil){
    [NSException raise:NSInvalidArgumentException format:@"-[%@ %s] string == nil",object_getClass(self),sel_getName(_cmd)];
   }

   /* Host tolerates spaces in path/query (percent-encoded) but rejects a
      space (or control char) in the authority: "http://exa mple.com" is nil. */
   {
      NSRange schemeEnd = [string rangeOfString:@"://"];
      if (schemeEnd.location != NSNotFound && string.length > schemeEnd.location + 3) {
         NSUInteger authStart = schemeEnd.location + 3;
         NSUInteger authEnd = [string length];
         NSUInteger i;
         for (i = authStart; i < [string length]; i++) {
            unichar c = [string characterAtIndex:i];
            if (c == '/' || c == '?' || c == '#') { authEnd = i; break; }
            if (c <= 0x20 || c == 0x7f) { [self dealloc]; return nil; }
            /* RFC 3986: a percent sign must begin a valid escape */
            if (c == '%') {
               if (i + 2 >= [string length] ||
                   !isHex([string characterAtIndex:i + 1]) ||
                   !isHex([string characterAtIndex:i + 2])) {
                  [self dealloc]; return nil;
               }
            }
         }
         (void)authEnd;
      }
   }
   // Apple's NSURL tolerates spaces in a URL string and percent-encodes them
   // in -absoluteString (host probe: urlhost).
   string = [string stringByReplacingOccurrencesOfString:@" " withString:@"%20"];
   string = URLStringByEncodingInvalidPercents(string);

   initScanner(scanner,string);

   if(!scanURL(scanner,self)){
    [self dealloc];
    return nil;
   }

   /* RFC 3986: the first segment of a relative-path reference cannot hold
      ":" (host: "%20http://example.com", "1a:b" are nil; "a/b:c" is fine). */
   if(_scheme==nil && _host==nil && _path!=nil){
    NSRange slash=[_path rangeOfString:@"/"];
    NSString *first=(slash.location==NSNotFound) ? _path :
        [_path substringToIndex:slash.location];

    if([first rangeOfString:@":"].location!=NSNotFound){
     [self dealloc];
     return nil;
    }
   }

   _baseURL=[parent copy];
   _string=[string copy];
   
   deallocScanner(scanner);
   return self;
}

+fileURLWithPath:(NSString *)path {
   return [[[self alloc] initFileURLWithPath:path] autorelease];
}

+URLWithString:(NSString *)string {
   return [[[self alloc] initWithString:string] autorelease];
}

+URLWithString:(NSString *)string relativeToURL:(NSURL *)parent {
   return [[[self alloc] initWithString:string relativeToURL:parent] autorelease];
}

-(void)dealloc {
   CFURLRef cached = (CFURLRef)__atomic_exchange_n(&_cfurlCache, NULL, __ATOMIC_ACQ_REL);
   if (cached != NULL)
      CFRelease(cached);
   [_baseURL release];
   [_string release];
   [_scheme release];
   [_host release];
   [_user release];
   [_password release];
   [_fragment release];
   [_path release];
   [_port release];
   [_query release];
   [super dealloc];
}

-(CFURLRef)_cfurl {
   CFURLRef cached = (CFURLRef)__atomic_load_n(&_cfurlCache, __ATOMIC_ACQUIRE);
   if (cached != NULL)
      return cached;

   CFURLRef baseCF = (_baseURL != nil) ? [_baseURL _cfurl] : NULL;
   NSString *urlStr = (baseCF != NULL) ? [self relativeString] : [self absoluteString];
   if (urlStr == nil)
      return NULL;

   const char *utf8 = [urlStr UTF8String];
   if (utf8 == NULL)
      return NULL;

   CFStringRef cfStr = CFStringCreateWithCString(kCFAllocatorDefault, utf8, kCFStringEncodingUTF8);
   if (cfStr == NULL)
      return NULL;

   CFURLRef created = CFURLCreateWithString(kCFAllocatorDefault, cfStr, baseCF);
   CFRelease(cfStr);
   if (created == NULL)
      return NULL;

   CFURLRef expected = NULL;
   if (!__atomic_compare_exchange_n(&_cfurlCache, &expected, created, false,
                                    __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
      CFRelease(created);
      return expected;
   }
   return created;
}

-copyWithZone:(NSZone *)zone {
   return [self retain];
}

+ (BOOL)supportsSecureCoding {
   return YES;
}

-initWithCoder:(NSCoder *)coder {
   if([coder allowsKeyedCoding]){
    NSKeyedUnarchiver *keyed=(NSKeyedUnarchiver *)coder;
    NSString          *rel=[keyed decodeObjectForKey:@"NS.relative"];
    
    BOOL isLocalFileURL = NO;
    if (rel) {
      NSRange range;
      if ((range = [rel rangeOfString:@"file://localhost"]).location == 0) {
        rel = [rel substringFromIndex:range.length];
        isLocalFileURL = YES;
      }
    }
    if (isLocalFileURL)
      [self initFileURLWithPath:rel];
    else
      [self initWithString:rel relativeToURL:[keyed decodeObjectForKey:@"NS.base"]];
    
    return self;
   }
   else {
    NSLog(@"NSURL only supports keyed unarchiving");
   [self release];
   return nil;
   }
}

-(void)encodeWithCoder:(NSCoder *)coder {
   if([coder isKindOfClass:[NSKeyedArchiver class]]){
     NSKeyedArchiver *keyed=(NSKeyedArchiver *)coder;
     NSString        *rel=_string;
    
     if ([self isFileURL] && [_path length] > 0) {
       NSString *path = _path;
       if ( ![path hasPrefix:@"/"])
         path = [@"/" stringByAppendingString:path];
          
       rel = [NSString stringWithFormat:@"file://localhost%@", path];
     }
     
     if (_baseURL)  [keyed encodeObject:_baseURL forKey:@"NS.base"];
     if (rel)       [keyed encodeObject:rel forKey:@"NS.relative"];
   }
   else {
    NSLog(@"NSURL only supports keyed archiving");
   }
}


-(NSUInteger)hash {
	return [_path hash];
}

-(BOOL)isEqual:other {
   NSURL *otherURL;
   
	if (self == other) return YES;
	
   if(![other isKindOfClass:[NSURL class]])
    return NO;
    
   otherURL=other;
   if(![otherURL->_scheme isEqual:_scheme])
    return NO;
   
   if(otherURL->_host!=_host && ![otherURL->_host isEqual:_host])
    return NO;
    
   if(otherURL->_path!=_path && ![otherURL->_path isEqual:_path])
    return NO;
    
   return YES;
}

-(NSString *)_baseHost  {
   if (!_scheme && !_host)
    return [_baseURL _baseHost];
    
   else return _host;
}

-(NSString *)_baseUser  {
   if (!_user && !_host && !_scheme )
     return [_baseURL _baseUser];
     
   else return _user;
}

-(NSString *)_basePassword  {
	if (!_password && !_user && !_host && !_scheme)
      return [_baseURL _basePassword];
	
    return _password;
}

static NSString *NormalizePath( NSString *path )
{
	NSArray *components = [path componentsSeparatedByString: @"/"];
	NSMutableArray *actualComponents = [NSMutableArray arrayWithCapacity: [components count]];
	
	NSString *lastComponent = [components lastObject];
	if (![lastComponent isEqualToString: @".."]) components = [components subarrayWithRange: NSMakeRange( 0, [components count] - 1 )];
	
	for (NSString *part in components) {
		if ([part isEqualToString: @".."]) {
			if ([actualComponents count] > 0 && ![[actualComponents lastObject] isEqualToString: @".."]) [actualComponents removeLastObject];
			else [actualComponents addObject: part];
		} else if (![part isEqualToString: @"."] && ![part isEqualToString: @""]) {
			[actualComponents addObject: part];
		}
	}
	
	if ([lastComponent isEqualToString: @"."] || [lastComponent isEqualToString: @".."]) {
		[actualComponents addObject: @""];
	} else {
		[actualComponents addObject: lastComponent];
	}
	
	return [actualComponents componentsJoinedByString: @"/"];	
}

-(NSString *)_basePath 
{
	NSString *result = _path;

	if (!_host && !_scheme && _baseURL && ![_path hasPrefix: @"/"]) {
		result = [_baseURL _basePath];

		if (_path ) {
			if (![result hasSuffix:@"/"]) result = [result stringByDeletingLastPathComponent];
			result = [result stringByAppendingFormat: @"/%@", _path];    
		}
		
		result = NormalizePath( result );
		
		result = [@"/" stringByAppendingString: result];
	} 

	return result;
}

static void AppendValueWithPrefix( NSMutableString *orig, NSString *prefix, NSString *value )
{
	if (nil != value) {
		[orig appendString: prefix];
		[orig appendString: value];
	}
}

static NSMutableString *AssembleResourceSpecifier( NSMutableString *result, NSString *host, NSNumber *port, NSString *user, NSString *password, NSString *path, NSString *parameterString, NSString * query, NSString *fragment )
{
	if (host) {
		[result appendString:@"//"];
		if (user) {
			[result appendString: user];
			if (password) {
				[result appendString: @":"];
				[result appendString: password];
			}
			[result appendString: @"@"];
		}
		[result appendString: host];
		if (port) {
			[result appendFormat:@":%@", port];
		}
	}
	
	if (path)
		[result appendString: path];
	
	AppendValueWithPrefix( result, @";", parameterString );
	AppendValueWithPrefix( result, @"?", query );
	AppendValueWithPrefix( result, @"#", fragment );
	
	return result;
}

-(NSString *)_buildResourceSpecifier 
{
	NSString *host = [self _baseHost];
	NSNumber *port = [self port];
	NSString *user = [self _baseUser];
	NSString *password = [self _basePassword];
	NSString *path = [self _basePath];
	NSString *parameterString = [self parameterString];
	NSString *query = [self query];
	NSString *fragment = [self fragment];
	
	NSMutableString *spec = AssembleResourceSpecifier( [NSMutableString string], host, port, user, password, path, parameterString, query, fragment );
	// A file URL has no host, but Apple still emits the "file://" delimiter.
	if (host == nil && [self isFileURL] && ![spec hasPrefix:@"//"])
		[spec insertString:@"//" atIndex:0];
	return spec;
}

-(NSString *)absoluteString 
{
   if(_scheme && _string) {
	   return _string;   
   } else {
	   NSMutableString *result = [NSMutableString string];
   
	   NSString *scheme = [self scheme];
	   if(scheme){
		   [result appendString: scheme];
		   [result appendString: @":"];
	   }
	   [result appendString: [self _buildResourceSpecifier]];

	   return result;
   }
}

-(NSString *)parameterString 
{
	if (!_scheme && !_host && !_path && !_parameter) return [_baseURL parameterString];
	else return _parameter;
}

-propertyForKey:(NSString *)key {
   id val = nil;
   if ([self isFileURL] && key != nil && [self getResourceValue:&val forKey:key error:NULL])
      return val;
   return nil;
}

-(NSString *)scheme 
{
	if (!_scheme) return [_baseURL scheme];
	else return _scheme;
}

-(NSString *)host {
   return [self _baseHost];
}

-(NSString *)user {
   return [self _baseUser];
}

-(NSString *)password {
   return [self _basePassword];
}

-(NSString *)fragment  {
	if (!_fragment && !_query && !_parameter && !_path && !_scheme && !_host)
      return [_baseURL fragment];
	else return _fragment;
}

-(NSString *)path {
   /* Apple: an opaque URL (scheme with no authority, e.g. mailto:) has no path. */
   if(_scheme!=nil && _host==nil && _path!=nil &&
      ![_scheme isEqualToString:NSURLFileScheme] && ![_path hasPrefix:@"/"])
    return nil;

   NSString *result=[[self _basePath] stringByReplacingPercentEscapesUsingEncoding:NSUTF8StringEncoding];
   
   if([result length]>1 && [result hasSuffix:@"/"])
    result=[result substringToIndex:[result length]-1];

   /* Apple: a hierarchical URL with an authority has an empty path, not nil. */
   if(result==nil && _host!=nil)
    result=@"";

   return result;
}

-(NSNumber *)port {
   if(_port==nil && !_scheme && !_host)
    return [_baseURL port];

   return _port;
}

-(NSString *)query 
{
	if (!_scheme && !_host && !_path && !_parameter && !_query) return [_baseURL query];
	else return _query;
}

-(NSString *)relativePath {
   NSString *result=[_path stringByReplacingPercentEscapesUsingEncoding:NSUTF8StringEncoding];

   if([result length]>1 && [result hasSuffix:@"/"])
    result=[result substringToIndex:[result length]-1];
   
   return result;
}

-(NSString *)relativeString {
   return _string ? _string : [self absoluteString];
}

-(NSString *)resourceSpecifier 
{
   if (_baseURL && !_scheme ) return _string;
   else return [self _buildResourceSpecifier];
}

-(BOOL)isFileURL {
   return [_scheme isEqualToString:NSURLFileScheme];
}

-(BOOL)isFileReferenceURL {
   if (_baseURL != nil && _scheme == nil)
      return [_baseURL isFileReferenceURL];
   return [self isFileURL] && [_path hasPrefix:@"/.file/id="];
}

-(BOOL)getFileSystemRepresentation:(char *)buffer maxLength:(NSUInteger)maxLength {
   return [[self path] getFileSystemRepresentation:buffer maxLength:maxLength];
}

-(BOOL)checkResourceIsReachableAndReturnError:(NSError **)error {
   if (![self isFileURL]) {
      if (error != NULL)
         *error = [NSError errorWithDomain:NSCocoaErrorDomain code:NSFileReadUnsupportedSchemeError userInfo:nil];
      return NO;
   }
   const char *path = [[self path] fileSystemRepresentation];
   if (path != NULL && access(path, F_OK) == 0)
      return YES;
   if (error != NULL) {
      int err = (path == NULL) ? ENOENT : errno;
      NSInteger code = NSFileReadUnknownError;
      if (err == ENOENT || err == ENOTDIR) code = NSFileReadNoSuchFileError;
      else if (err == EACCES || err == EPERM) code = NSFileReadNoPermissionError;
      *error = [NSError errorWithDomain:NSCocoaErrorDomain code:code userInfo:nil];
   }
   return NO;
}

/* RFC 3986 remove_dot_segments, keeping empty components ("a//b" stays). */
static NSString *StandardizePathComponents(NSString *path){
   NSArray *components=[path componentsSeparatedByString:@"/"];
   NSMutableArray *stack=[NSMutableArray arrayWithCapacity:[components count]];

   for(NSString *part in components){
    if([part isEqualToString:@"."])
     continue;
    if([part isEqualToString:@".."]){
     if([stack count]>0)
      [stack removeLastObject];
     continue;
    }
    [stack addObject:part];
   }
   return [stack componentsJoinedByString:@"/"];
}

-(NSURL *)standardizedURL {
   /* Host truth (F166 host probe): scheme/host/path are standardized
      independently; the path keeps interior empty components and drops
      "."/".." segments; a scheme with a path but no authority gets "//". */
   NSString *string=[self absoluteString];

   if(string==nil)
    return self;

   NSString *scheme=nil;
   NSString *rest=string;
   NSUInteger colon=[string rangeOfString:@":"].location;
   NSUInteger slash=[string rangeOfString:@"/"].location;
   NSUInteger qmark=[string rangeOfCharacterFromSet:[NSCharacterSet characterSetWithCharactersInString:@"?#"]].location;

   if(colon!=NSNotFound &&
      (slash==NSNotFound || colon<slash) &&
      (qmark==NSNotFound || colon<qmark)){
    scheme=[string substringToIndex:colon];
    rest=[string substringFromIndex:colon+1];
   }

   NSString *tail=@"";
   NSRange tailRange=[rest rangeOfCharacterFromSet:[NSCharacterSet characterSetWithCharactersInString:@"?#"]];
   if(tailRange.location!=NSNotFound){
    tail=[rest substringFromIndex:tailRange.location];
    rest=[rest substringToIndex:tailRange.location];
   }

   NSString *authority=nil;
   NSString *path=rest;

   if([rest hasPrefix:@"//"]){
    NSRange next=[[rest substringFromIndex:2] rangeOfString:@"/"];
    if(next.location==NSNotFound){
     authority=[rest substringFromIndex:2];
     path=@"";
    }
    else {
     authority=[rest substringWithRange:NSMakeRange(2,next.location)];
     path=[rest substringFromIndex:2+next.location];
    }
   }

   if([path length]==0 && scheme==nil && authority==nil)
    return self;

   NSString *normalized=[path length] ? StandardizePathComponents(path) : path;

   NSMutableString *result=[NSMutableString string];

   if(scheme!=nil){
    [result appendString:scheme];
    [result appendString:@":"];
    if(authority!=nil){
     [result appendString:@"//"];
     [result appendString:authority];
    }
    else if([normalized hasPrefix:@"/"]){
     [result appendString:@"//"];
    }
    [result appendString:normalized];
   }
   else {
    if(authority!=nil)
     [result appendString:authority];
    [result appendString:normalized];
   }
   [result appendString:tail];

   return [NSURL URLWithString:result];
}

- (NSString *)description;
{
	if (_baseURL != nil && _string != nil)
		return [NSString stringWithFormat:@"%@ -- %@", _string, [[self baseURL] absoluteString]];
	return [self absoluteString];
}

-(NSURL *)absoluteURL {
   if(_baseURL==nil)
    return self;

   return [NSURL URLWithString:[self absoluteString]];
}

-(NSURL *)baseURL {
   return _baseURL;
}

-(BOOL)setProperty:property forKey:(NSString *)key {
   if ([self isFileURL] && key != nil)
      return [self setResourceValue:property forKey:key error:NULL];
   return NO;
}

-(BOOL)setResourceData:(NSData *)data {
   if ([self isFileURL] && data != nil && [self path] != nil)
      return [data writeToFile:[self path] atomically:YES];
   return NO;
}

-(NSData *)resourceDataUsingCache:(BOOL)useCache {
   (void)useCache;
   if ([self isFileURL] && [self path] != nil)
      return [NSData dataWithContentsOfFile:[self path]];
   return nil;
}

-(NSURLHandle *)URLHandleUsingCache:(BOOL)useCache {
   (void)useCache;
   return nil;
}

-(void)loadResourceDataNotifyingClient:client usingCache:(BOOL)useCache {
   (void)client;
   (void)useCache;
}

static NSError *NSURLErrorForErrno(int err, BOOL writing) {
   NSInteger code = writing ? NSFileWriteUnknownError : NSFileReadUnknownError;
   if (err == ENOENT || err == ENOTDIR)
      code = writing ? NSFileNoSuchFileError : NSFileReadNoSuchFileError;
   else if (err == EACCES || err == EPERM)
      code = writing ? NSFileWriteNoPermissionError : NSFileReadNoPermissionError;
   return [NSError errorWithDomain:NSCocoaErrorDomain code:code userInfo:nil];
}

static NSString *NSURLVolumeUUIDStringForPath(const char *cpath) {
   struct statfs sfs;
   if (statfs(cpath, &sfs) != 0)
      return @"";
   struct attrlist al;
   memset(&al, 0, sizeof(al));
   al.bitmapcount = ATTR_BIT_MAP_COUNT;
   al.volattr = ATTR_VOL_INFO | ATTR_VOL_UUID;
   struct {
      uint32_t length;
      uint8_t uuid[16];
   } __attribute__((packed)) volBuf;
   memset(&volBuf, 0, sizeof(volBuf));
   if (getattrlist(sfs.f_mntonname, &al, &volBuf, sizeof(volBuf), 0) == 0 &&
       volBuf.length >= sizeof(volBuf)) {
      const uint8_t *u = volBuf.uuid;
      return [NSString stringWithFormat:
          @"%02X%02X%02X%02X-%02X%02X-%02X%02X-%02X%02X-%02X%02X%02X%02X%02X%02X",
          u[0], u[1], u[2], u[3], u[4], u[5], u[6], u[7],
          u[8], u[9], u[10], u[11], u[12], u[13], u[14], u[15]];
   }
   return [NSString stringWithFormat:@"%08X-%08X",
       (unsigned)sfs.f_fsid.val[0], (unsigned)sfs.f_fsid.val[1]];
}

static id NSURLValueForResourceKey(NSString *path, const char *cpath, const struct stat *lst, NSString *key) {
   if ([key isEqualToString:NSURLNameKey]) {
      return [path lastPathComponent];
   } else if ([key isEqualToString:NSURLIsDirectoryKey]) {
      return [NSNumber numberWithBool:S_ISDIR(lst->st_mode) ? YES : NO];
   } else if ([key isEqualToString:NSURLIsRegularFileKey]) {
      return [NSNumber numberWithBool:S_ISREG(lst->st_mode) ? YES : NO];
   } else if ([key isEqualToString:NSURLIsSymbolicLinkKey]) {
      return [NSNumber numberWithBool:S_ISLNK(lst->st_mode) ? YES : NO];
   } else if ([key isEqualToString:NSURLIsHiddenKey]) {
      BOOL hidden = NO;
#ifdef UF_HIDDEN
      if ((lst->st_flags & UF_HIDDEN) != 0)
         hidden = YES;
#endif
      NSString *name = [path lastPathComponent];
      if (!hidden && [name hasPrefix:@"."] && ![name isEqualToString:@"."] && ![name isEqualToString:@".."])
         hidden = YES;
      return [NSNumber numberWithBool:hidden];
   } else if ([key isEqualToString:NSURLIsReadableKey]) {
      return [NSNumber numberWithBool:(access(cpath, R_OK) == 0) ? YES : NO];
   } else if ([key isEqualToString:NSURLIsWritableKey]) {
      return [NSNumber numberWithBool:(access(cpath, W_OK) == 0) ? YES : NO];
   } else if ([key isEqualToString:NSURLIsExecutableKey]) {
      return [NSNumber numberWithBool:(access(cpath, X_OK) == 0) ? YES : NO];
   } else if ([key isEqualToString:NSURLFileSizeKey]) {
      if (S_ISREG(lst->st_mode))
         return [NSNumber numberWithUnsignedLongLong:(unsigned long long)lst->st_size];
      return nil;
   } else if ([key isEqualToString:NSURLTotalFileAllocatedSizeKey]) {
      if (S_ISREG(lst->st_mode))
         return [NSNumber numberWithUnsignedLongLong:(unsigned long long)lst->st_blocks * 512ULL];
      return nil;
   } else if ([key isEqualToString:NSURLCreationDateKey]) {
      if (lst->st_birthtimespec.tv_sec > 0)
         return [NSDate dateWithTimeIntervalSince1970:(double)lst->st_birthtimespec.tv_sec +
                                                      (double)lst->st_birthtimespec.tv_nsec / 1e9];
      return [NSDate dateWithTimeIntervalSince1970:(double)lst->st_mtimespec.tv_sec +
                                                   (double)lst->st_mtimespec.tv_nsec / 1e9];
   } else if ([key isEqualToString:NSURLContentModificationDateKey]) {
      return [NSDate dateWithTimeIntervalSince1970:(double)lst->st_mtimespec.tv_sec +
                                                   (double)lst->st_mtimespec.tv_nsec / 1e9];
   } else if ([key isEqualToString:NSURLFileResourceTypeKey]) {
      if (S_ISREG(lst->st_mode)) return NSURLFileResourceTypeRegular;
      if (S_ISDIR(lst->st_mode)) return NSURLFileResourceTypeDirectory;
      if (S_ISLNK(lst->st_mode)) return NSURLFileResourceTypeSymbolicLink;
      if (S_ISFIFO(lst->st_mode)) return NSURLFileResourceTypeNamedPipe;
      if (S_ISCHR(lst->st_mode)) return NSURLFileResourceTypeCharacterSpecial;
      if (S_ISBLK(lst->st_mode)) return NSURLFileResourceTypeBlockSpecial;
      if (S_ISSOCK(lst->st_mode)) return NSURLFileResourceTypeSocket;
      return NSURLFileResourceTypeUnknown;
   } else if ([key isEqualToString:NSURLCanonicalPathKey]) {
      char resolved[PATH_MAX];
      if (realpath(cpath, resolved) != NULL)
         return [NSString stringWithUTF8String:resolved];
      return [path stringByStandardizingPath];
   } else if ([key isEqualToString:NSURLVolumeURLKey]) {
      struct statfs sfs;
      if (statfs(cpath, &sfs) == 0)
         return [NSURL fileURLWithPath:[NSString stringWithUTF8String:sfs.f_mntonname] isDirectory:YES];
      return [NSURL fileURLWithPath:@"/" isDirectory:YES];
   }
   return nil;
}

- (BOOL)getResourceValue:(out id *)value forKey:(NSString *)key error:(out NSError **)error {
   if (value != NULL)
      *value = nil;
   if (![self isFileURL]) {
      if (error != NULL)
         *error = [NSError errorWithDomain:NSCocoaErrorDomain code:NSFileReadUnsupportedSchemeError userInfo:nil];
      return NO;
   }
   NSString *path = [self path];
   const char *cpath = [path fileSystemRepresentation];
   struct stat lst;
   if (cpath == NULL || lstat(cpath, &lst) != 0) {
      if (error != NULL)
         *error = NSURLErrorForErrno(cpath == NULL ? ENOENT : errno, NO);
      return NO;
   }
   if (value != NULL && [key isKindOfClass:[NSString class]])
      *value = NSURLValueForResourceKey(path, cpath, &lst, key);
   return YES;
}

- (NSDictionary *)resourceValuesForKeys:(NSArray *)keys error:(NSError **)error {
   if (![self isFileURL]) {
      if (error != NULL)
         *error = [NSError errorWithDomain:NSCocoaErrorDomain code:NSFileReadUnsupportedSchemeError userInfo:nil];
      return nil;
   }
   NSString *path = [self path];
   const char *cpath = [path fileSystemRepresentation];
   struct stat lst;
   if (cpath == NULL || lstat(cpath, &lst) != 0) {
      if (error != NULL)
         *error = NSURLErrorForErrno(cpath == NULL ? ENOENT : errno, NO);
      return nil;
   }
   NSMutableDictionary *result = [NSMutableDictionary dictionary];
   for (id key in keys) {
      if (![key isKindOfClass:[NSString class]])
         continue;
      id val = NSURLValueForResourceKey(path, cpath, &lst, (NSString *)key);
      if (val != nil)
         [result setObject:val forKey:key];
   }
   return result;
}

- (BOOL)setResourceValue:(id)value forKey:(NSString *)key error:(NSError **)error {
   if (![self isFileURL]) {
      if (error != NULL)
         *error = [NSError errorWithDomain:NSCocoaErrorDomain code:NSFileWriteUnknownError userInfo:nil];
      return NO;
   }
   NSString *path = [self path];
   const char *cpath = [path fileSystemRepresentation];
   struct stat lst;
   if (cpath == NULL || lstat(cpath, &lst) != 0) {
      if (error != NULL)
         *error = NSURLErrorForErrno(cpath == NULL ? ENOENT : errno, YES);
      return NO;
   }
   if ([key isEqualToString:NSURLContentModificationDateKey]) {
      if (![value isKindOfClass:[NSDate class]]) {
         if (error != NULL)
            *error = [NSError errorWithDomain:NSCocoaErrorDomain code:NSFileWriteUnknownError userInfo:nil];
         return NO;
      }
      double ts = [(NSDate *)value timeIntervalSince1970];
      time_t sec = (time_t)ts;
      suseconds_t usec = (suseconds_t)((ts - (double)sec) * 1e6);
      if (usec < 0) { sec -= 1; usec += 1000000; }
      struct timeval tv[2];
      tv[0].tv_sec = lst.st_atimespec.tv_sec;
      tv[0].tv_usec = (suseconds_t)(lst.st_atimespec.tv_nsec / 1000);
      tv[1].tv_sec = sec;
      tv[1].tv_usec = usec;
      if (utimes(cpath, tv) != 0) {
         if (error != NULL)
            *error = NSURLErrorForErrno(errno, YES);
         return NO;
      }
      return YES;
   } else if ([key isEqualToString:NSURLCreationDateKey]) {
      if (![value isKindOfClass:[NSDate class]]) {
         if (error != NULL)
            *error = [NSError errorWithDomain:NSCocoaErrorDomain code:NSFileWriteUnknownError userInfo:nil];
         return NO;
      }
      double ts = [(NSDate *)value timeIntervalSince1970];
      struct timespec cr;
      cr.tv_sec = (time_t)ts;
      cr.tv_nsec = (long)((ts - (double)cr.tv_sec) * 1e9);
      if (cr.tv_nsec < 0) { cr.tv_sec -= 1; cr.tv_nsec += 1000000000L; }
      struct attrlist al;
      memset(&al, 0, sizeof(al));
      al.bitmapcount = ATTR_BIT_MAP_COUNT;
      al.commonattr = ATTR_CMN_CRTIME;
      if (setattrlist(cpath, &al, &cr, sizeof(cr), 0) != 0 && errno != ENOTSUP) {
         if (error != NULL)
            *error = NSURLErrorForErrno(errno, YES);
         return NO;
      }
      return YES;
   } else if ([key isEqualToString:NSURLIsHiddenKey]) {
#ifdef UF_HIDDEN
      uint32_t newFlags = lst.st_flags;
      if ([value boolValue])
         newFlags |= UF_HIDDEN;
      else
         newFlags &= ~((uint32_t)UF_HIDDEN);
      if (chflags(cpath, newFlags) != 0 && errno != ENOTSUP) {
         if (error != NULL)
            *error = NSURLErrorForErrno(errno, YES);
         return NO;
      }
#endif
      return YES;
   }
   return YES;
}

- (BOOL)setResourceValues:(NSDictionary *)keyedValues error:(NSError **)error {
   for (NSString *key in keyedValues) {
      if (![self setResourceValue:[keyedValues objectForKey:key] forKey:key error:error])
         return NO;
   }
   return YES;
}

/* FREEDOM: Zero sandbox/TCC lockdown on security-scoped resources. */
- (BOOL)startAccessingSecurityScopedResource {
   return YES;
}

- (void)stopAccessingSecurityScopedResource {
   /* Intentional FREEDOM no-op. */
}

- (NSData *)bookmarkDataWithOptions:(NSUInteger)options
     includingResourceValuesForKeys:(NSArray *)keys
                      relativeToURL:(NSURL *)relativeURL
                              error:(NSError **)error {
   (void)options;
   if (![self isFileURL]) {
      if (error != NULL)
         *error = [NSError errorWithDomain:NSCocoaErrorDomain code:NSFileReadUnsupportedSchemeError userInfo:nil];
      return nil;
   }
   NSString *path = [self path];
   const char *cpath = [path fileSystemRepresentation];
   struct stat lst;
   if (cpath == NULL || lstat(cpath, &lst) != 0) {
      if (error != NULL)
         *error = NSURLErrorForErrno(cpath == NULL ? ENOENT : errno, NO);
      return nil;
   }
   NSString *storedPath = [path stringByStandardizingPath];
   if (!S_ISLNK(lst.st_mode)) {
      char resolved[PATH_MAX];
      if (realpath(cpath, resolved) != NULL)
         storedPath = [NSString stringWithUTF8String:resolved];
   }
   NSMutableDictionary *payload = [NSMutableDictionary dictionary];
   [payload setObject:[NSNumber numberWithInt:1] forKey:@"v"];
   [payload setObject:storedPath forKey:@"path"];
   [payload setObject:[NSNumber numberWithUnsignedLongLong:(unsigned long long)lst.st_dev] forKey:@"dev"];
   [payload setObject:[NSNumber numberWithUnsignedLongLong:(unsigned long long)lst.st_ino] forKey:@"ino"];
   [payload setObject:[NSNumber numberWithBool:S_ISDIR(lst.st_mode) ? YES : NO] forKey:@"isDir"];
   [payload setObject:NSURLVolumeUUIDStringForPath(cpath) forKey:@"volUUID"];

   if (relativeURL != nil && [relativeURL isFileURL] && [[relativeURL path] length] > 0) {
      NSString *relBase = [[relativeURL path] stringByStandardizingPath];
      char relResolved[PATH_MAX];
      if (realpath([relBase fileSystemRepresentation], relResolved) != NULL)
         relBase = [NSString stringWithUTF8String:relResolved];
      if (![relBase hasSuffix:@"/"])
         relBase = [relBase stringByAppendingString:@"/"];
      if ([storedPath hasPrefix:relBase])
         [payload setObject:[storedPath substringFromIndex:[relBase length]] forKey:@"relPath"];
   }

   if ([keys count] > 0) {
      NSDictionary *vals = [self resourceValuesForKeys:keys error:NULL];
      if ([vals count] > 0)
         [payload setObject:vals forKey:@"rv"];
   }

   return [NSPropertyListSerialization dataWithPropertyList:payload
                                                     format:NSPropertyListBinaryFormat_v1_0
                                                    options:0
                                                      error:error];
}

+ (instancetype)URLByResolvingBookmarkData:(NSData *)bookmarkData
                                   options:(NSUInteger)options
                             relativeToURL:(NSURL *)relativeURL
                       bookmarkDataIsStale:(BOOL *)isStale
                                     error:(NSError **)error {
   return [[[self alloc] initByResolvingBookmarkData:bookmarkData
                                             options:options
                                       relativeToURL:relativeURL
                                 bookmarkDataIsStale:isStale
                                               error:error] autorelease];
}

- (instancetype)initByResolvingBookmarkData:(NSData *)bookmarkData
                                    options:(NSUInteger)options
                              relativeToURL:(NSURL *)relativeURL
                        bookmarkDataIsStale:(BOOL *)isStale
                                      error:(NSError **)error {
   (void)options;
   if (isStale != NULL)
      *isStale = NO;
   if (bookmarkData == nil || [bookmarkData length] == 0) {
      if (error != NULL)
         *error = [NSError errorWithDomain:NSCocoaErrorDomain code:NSFileReadCorruptFileError userInfo:nil];
      [self dealloc];
      return nil;
   }
   id obj = [NSPropertyListSerialization propertyListWithData:bookmarkData
                                                      options:NSPropertyListImmutable
                                                       format:NULL
                                                        error:error];
   if (![obj isKindOfClass:[NSDictionary class]]) {
      if (error != NULL && *error == nil)
         *error = [NSError errorWithDomain:NSCocoaErrorDomain code:NSFileReadCorruptFileError userInfo:nil];
      [self dealloc];
      return nil;
   }
   NSDictionary *payload = (NSDictionary *)obj;
   NSString *storedPath = [payload objectForKey:@"path"];
   NSString *relPath = [payload objectForKey:@"relPath"];
   NSString *targetPath = nil;

   if (relativeURL != nil && [relativeURL isFileURL] && [relPath length] > 0) {
      NSString *candidate = [[relativeURL path] stringByAppendingPathComponent:relPath];
      struct stat cst;
      if (lstat([candidate fileSystemRepresentation], &cst) == 0)
         targetPath = candidate;
   }
   if (targetPath == nil)
      targetPath = storedPath;

   if (![targetPath isKindOfClass:[NSString class]] || [targetPath length] == 0) {
      if (error != NULL)
         *error = [NSError errorWithDomain:NSCocoaErrorDomain code:NSFileReadCorruptFileError userInfo:nil];
      [self dealloc];
      return nil;
   }

   const char *cpath = [targetPath fileSystemRepresentation];
   struct stat lst;
   if (cpath == NULL || lstat(cpath, &lst) != 0) {
      if (error != NULL)
         *error = NSURLErrorForErrno(cpath == NULL ? ENOENT : errno, NO);
      [self dealloc];
      return nil;
   }

   NSNumber *storedIno = [payload objectForKey:@"ino"];
   if (isStale != NULL && storedIno != nil) {
      if ([storedIno unsignedLongLongValue] != (unsigned long long)lst.st_ino)
         *isStale = YES;
   }

   return [self initFileURLWithPath:targetPath isDirectory:S_ISDIR(lst.st_mode) ? YES : NO];
}

- (NSURL *)URLByAppendingPathComponent:(NSString *)pathComponent
{
    NSString *escaped = [pathComponent stringByAddingPercentEscapesUsingEncoding:NSUTF8StringEncoding];
    NSString *url = [[self absoluteString] stringByAppendingPathComponent:escaped];
    return [NSURL URLWithString:url];
}

- (NSURL *)URLByAppendingPathExtension:(NSString *)pathExtension
{
    NSString *url = [[self absoluteString] stringByAppendingPathExtension:pathExtension];
    return [NSURL URLWithString:url];
}

- (NSURL *)URLByDeletingLastPathComponent
{
    NSString *url = [[self absoluteString] stringByDeletingLastPathComponent];
    if (![url hasSuffix:@"/"])
        url = [url stringByAppendingString:@"/"];
    return [NSURL URLWithString:url];
}

- (NSURL *)URLByDeletingPathExtension
{
    NSString *url = [[self absoluteString] stringByDeletingPathExtension];
    return [NSURL URLWithString:url];
}

- (NSString *)lastPathComponent
{
    NSString *path = [self path];
    if (path == nil) return nil;
    if ([path length] == 0) return @"";
    if ([path isEqualToString:@"/"]) return @"/";
    return [path lastPathComponent];
}

- (NSString *)pathExtension
{
    NSString *path = [self path];
    if (path == nil) return nil;
    if ([path length] <= 1) return @"";
    return [path pathExtension];
}

- (BOOL)hasDirectoryPath
{
    /* The raw path keeps the trailing slash that -path strips. */
    NSString *rawPath = [self _basePath];
    if (rawPath != nil && [rawPath length] > 0 && [rawPath hasSuffix:@"/"])
        return YES;
    NSString *path = [self path];
    if (path == nil || [path length] == 0) return NO;
    if ([self isFileURL]) {
        BOOL isDirectory = NO;
        if ([[NSFileManager defaultManager] fileExistsAtPath:path isDirectory:&isDirectory])
            return isDirectory;
    }
    return NO;
}

@end

@implementation NSURL (NSURLPathUtilities)

+ (NSURL *)fileURLWithPathComponents:(NSArray *)components {
    return [NSURL fileURLWithPath:[NSString pathWithComponents:components]];
}

- (NSArray *)pathComponents {
    return [[self path] pathComponents];
}

- (NSURL *)URLByAppendingPathComponent:(NSString *)pathComponent isDirectory:(BOOL)isDirectory {
    NSURL *result = [self URLByAppendingPathComponent:pathComponent];
    if (isDirectory && ![[result absoluteString] hasSuffix:@"/"])
        return [NSURL URLWithString:[[result absoluteString] stringByAppendingString:@"/"]];
    return result;
}

- (NSURL *)URLByStandardizingPath {
    return [NSURL fileURLWithPath:[[self path] stringByStandardizingPath]];
}

- (NSURL *)URLByResolvingSymlinksInPath {
    char resolved[PATH_MAX];
    const char *path = [[self path] fileSystemRepresentation];
    if (path != NULL && realpath(path, resolved) != NULL)
        return [NSURL fileURLWithPath:[NSString stringWithUTF8String:resolved]];
    return self;
}

@end
