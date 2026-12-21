/* Copyright (c) 2006-2007 Christopher J. W. Lloyd
                 2009 Markus Hitter <mah@jump-ing.de>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#include <stdio.h>

#import <Foundation/NSData.h>
#import <Foundation/NSKeyedUnarchiver.h>
#import <Foundation/NSKeyedArchiver.h>
#import <Foundation/NSAutoreleasePool-private.h>
#import <Foundation/NSRaise.h>
#import <Foundation/NSPlatform.h>
#import <Foundation/NSCoder.h>
#import <Foundation/NSURL.h>
#import <Foundation/NSRaiseException.h>
#import <Foundation/NSURLConnection.h>
#import <Foundation/NSURLRequest.h>
#import <Foundation/NSURLError.h>
#import <Foundation/NSCFTypeID.h>
#import <Foundation/NSError.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSString.h>

#import "NSString_cString.h"
#import "NSData_concrete.h"
#import "NSData_mapped.h"
#include <errno.h>

@implementation NSData

+allocWithZone:(NSZone *)zone {
   if(self==objc_lookUpClass("NSData"))
    return NSAllocateObject([NSData_concrete class],0,zone);

   return NSAllocateObject(self,0,zone);
}

-initWithBytesNoCopy:(void *)bytes length:(NSUInteger)length freeWhenDone:(BOOL)freeWhenDone {
   NSInvalidAbstractInvocation();
   return nil;
}

-initWithBytesNoCopy:(void *)bytes length:(NSUInteger)length {
   return [self initWithBytesNoCopy:bytes length:length freeWhenDone:YES];
}

-initWithBytes:(const void *)bytes length:(NSUInteger)length {
   return [self initWithBytesNoCopy:NSBytesReplicate(bytes,length,NSZoneFromPointer(self)) length:length];
}

-initWithData:(NSData *)data {
   return [self initWithBytes:[data bytes] length:[data length]];
}

-initWithContentsOfFile:(NSString *)path {
   return [self initWithContentsOfFile:path options:0 error:NULL];
}

-initWithContentsOfMappedFile:(NSString *)path {
   return [self initWithContentsOfFile:path options:NSMappedRead error:NULL];
}

-initWithContentsOfURL:(NSURL *)url {
   return [self initWithContentsOfURL:url options:0 error:NULL];
}

-initWithContentsOfFile:(NSString *)path options:(NSUInteger)options error:(NSError **)errorp {
   NSUInteger length;
   void *bytes=NULL;

   if (options&NSUncachedRead)
    NSLog(@"-[%@ %s] option NSUncachedRead currently ignored.",[self class],sel_getName(_cmd));

   if (options&NSMappedRead) {
    bytes=[[NSPlatform currentPlatform] mapContentsOfFile:path length:&length];
    if (bytes!=NULL) {
     /* NSData_mapped munmaps on dealloc; NSData_concrete would free() it. */
     NSData_mapped *result=[[NSData_mapped alloc] initWithMappedBytes:bytes length:length];
     [self dealloc];
     return result;
    }
    /* Mapping failed (or empty file): fall back to a plain read. */
   }
   bytes=NSPlatformContentsOfFile(path,&length);

   if(bytes==NULL){

    if(errorp!=NULL){
     int err=errno;
     /* Host-pinned (F168 survey): missing file 260, directory/other 256,
        unreadable 257, all in NSCocoaErrorDomain. */
     NSInteger code=(err==ENOENT) ? 260 : ((err==EACCES || err==EPERM) ? 257 : 256);
     NSDictionary *userInfo=[NSDictionary dictionaryWithObjectsAndKeys:
        [NSString stringWithFormat:@"Could not open file %@", path], NSLocalizedDescriptionKey,
        path, NSFilePathErrorKey, nil];

     *errorp=[NSError errorWithDomain:NSCocoaErrorDomain code:code userInfo:userInfo];
    }

    [self dealloc];
    return nil;
   }

   return [self initWithBytesNoCopy:bytes length:length];
}

-initWithContentsOfURL:(NSURL *)url options:(NSUInteger)options error:(NSError **)errorp {

   if(![url isFileURL]){

	   if ( [[url scheme] isEqual:@"http"] || [[url scheme] isEqual:@"https"]) {
		   NSError *error=nil;
		   NSURLResponse *response=nil;

		   NSData *data = [NSURLConnection sendSynchronousRequest:[NSURLRequest requestWithURL:url] returningResponse:&response error:&error];
		   if (data == nil) {
			   if (errorp != NULL) {
				   *errorp = error;
			   }
			   [self dealloc];
			   return nil;
		   }
		   return [self initWithData:data];
	   } else {
		   [self dealloc];

           if(errorp!=NULL){
            NSDictionary *userInfo=[NSDictionary dictionaryWithObject:[NSString stringWithFormat:@"Could not open url %@", url] forKey:NSLocalizedDescriptionKey];

            *errorp=[NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorBadURL userInfo:userInfo];
	   }
    return nil;
   }
   }

   return [self initWithContentsOfFile:[url path] options:options error:errorp];
}

-copyWithZone:(NSZone *)zone {
   return [self retain];
}

-mutableCopyWithZone:(NSZone *)zone {
   return [[NSMutableData allocWithZone:zone] initWithData:self];
}

-(Class)classForCoder {
   return [NSData class];
}

+ (BOOL)supportsSecureCoding {
   return YES;
}

-initWithCoder:(NSCoder *)coder {
   if([coder allowsKeyedCoding]){
    NSKeyedUnarchiver *keyed=(NSKeyedUnarchiver *)coder;
    NSData            *data=[keyed decodeObjectForKey:@"NS.data"];

    return [self initWithData:data];
   }
   else {
    [self dealloc];
    return [[coder decodeDataObject] retain];
   }
}

-(void)encodeWithCoder:(NSCoder *)coder {
   if([coder isKindOfClass:[NSKeyedArchiver class]]){
    NSKeyedArchiver *keyed=(NSKeyedArchiver *)coder;

    [keyed encodeObject:self forKey:@"NS.data"];
   }
   else {
    [coder encodeDataObject:self];
   }
}

+data {
   return [[[self allocWithZone:NULL] init] autorelease];
}

+dataWithBytesNoCopy:(void *)bytes length:(NSUInteger)length freeWhenDone:(BOOL)freeWhenDone{
   return [[[self allocWithZone:NULL] initWithBytesNoCopy:bytes length:length freeWhenDone:freeWhenDone] autorelease];
}

+dataWithBytesNoCopy:(void *)bytes length:(NSUInteger)length {
   return [[[self allocWithZone:NULL] initWithBytesNoCopy:bytes length:length] autorelease];
}

+dataWithBytes:(const void *)bytes length:(NSUInteger)length {
   return [[[self allocWithZone:NULL] initWithBytes:bytes length:length] autorelease];
}

+dataWithData:(NSData *)data {
   return [[[self allocWithZone:NULL] initWithBytes:[data bytes] length:[data length]] autorelease];
}

+dataWithContentsOfFile:(NSString *)path {
   return [[[self allocWithZone:NULL] initWithContentsOfFile:path] autorelease];
}

+dataWithContentsOfMappedFile:(NSString *)path {
   return [[[self allocWithZone:NULL] initWithContentsOfMappedFile:path] autorelease];
}

+dataWithContentsOfURL:(NSURL *)url {
   return [[[self allocWithZone:NULL] initWithContentsOfURL:url] autorelease];
}

+dataWithContentsOfFile:(NSString *)path options:(NSUInteger)options error:(NSError **)errorp {
   return [[[self alloc] initWithContentsOfFile:path options:options error:errorp] autorelease];
}

+dataWithContentsOfURL:(NSURL *)url options:(NSUInteger)options error:(NSError **)errorp {
   return [[[self alloc] initWithContentsOfURL:url options:options error:errorp] autorelease];
}

-(const void *)bytes {
   NSInvalidAbstractInvocation();
   return NULL;
}

-(NSUInteger)length {
   NSInvalidAbstractInvocation();
   return 0;
}

-(NSUInteger)hash {
	return [self length];
}

-(BOOL)isEqual:other {
   if(self==other)
    return YES;

   if(![other isKindOfClass:objc_lookUpClass("NSData")])
    return NO;

   return [self isEqualToData:other];
}

-(BOOL)isEqualToData:(NSData *)other {
   NSUInteger length;

   if(self==other)
    return YES;

   length=[self length];
   if(length!=[other length])
    return NO;

   return NSBytesEqual([self bytes],[other bytes],length);
}

-(void)getBytes:(void *)result range:(NSRange)range {
   const char *bytes=[self bytes];
   NSUInteger    i;

   if(NSMaxRange(range)>[self length]){
    NSRaiseException(NSRangeException,self,_cmd,@"range %@ beyond length %d",
     NSStringFromRange(range),[self length]);
   }

   for(i=0;i<range.length;i++)
    ((char *)result)[i]=bytes[range.location+i];
}

-(void)getBytes:(void *)result {
   NSRange range={0,[self length]};
   [self getBytes:result range:range];
}

-(void)getBytes:(void *)result length:(NSUInteger)length {
   NSRange range={0,length};
   [self getBytes:result range:range];
}

-(NSData *)subdataWithRange:(NSRange)range {
   void *buffer;

   if(NSMaxRange(range)>[self length]){
    NSRaiseException(NSRangeException,self,_cmd,@"range %@ beyond length %d",
     NSStringFromRange(range),[self length]);
   }

   buffer=NSZoneCalloc(NSZoneFromPointer(self),range.length,sizeof(char));

   [self getBytes:buffer range:range];

   return NSAutorelease(NSData_concreteNewNoCopy(NULL,buffer,range.length));
}

- (NSRange)rangeOfData:(NSData *)dataToFind options:(NSUInteger)mask range:(NSRange)searchRange {
   NSUInteger    length=[self length];
   const unsigned char *bytes=[self bytes];
   NSUInteger    findLength=[dataToFind length];
   const unsigned char *find=[dataToFind bytes];

   if(NSMaxRange(searchRange)>length)
    NSRaiseException(NSRangeException,self,_cmd,@"range %@ beyond length %d",
     NSStringFromRange(searchRange),[self length]);

   if(findLength==0 || findLength>searchRange.length)
    return NSMakeRange(NSNotFound,0);

   if(mask&NSDataSearchAnchored){
    NSUInteger at=(mask&NSDataSearchBackwards) ? NSMaxRange(searchRange)-findLength : searchRange.location;
    if(memcmp(bytes+at,find,findLength)==0)
     return NSMakeRange(at,findLength);
    return NSMakeRange(NSNotFound,0);
   }

   if(mask&NSDataSearchBackwards){
    NSUInteger at=NSMaxRange(searchRange)-findLength;
    for(;;){
     if(memcmp(bytes+at,find,findLength)==0)
      return NSMakeRange(at,findLength);
     if(at==searchRange.location)
      break;
     at--;
    }
   }
   else {
    NSUInteger at=searchRange.location,limit=NSMaxRange(searchRange)-findLength;
    for(;at<=limit;at++){
     if(memcmp(bytes+at,find,findLength)==0)
      return NSMakeRange(at,findLength);
    }
   }
   return NSMakeRange(NSNotFound,0);
}

-(BOOL)writeToFile:(NSString *)path atomically:(BOOL)atomically {
   NSUInteger options=0;
   if (atomically) options=NSAtomicWrite;
   return [self writeToFile:path options:options error:(NSError **)0];
}

-(BOOL)writeToURL:(NSURL *)url atomically:(BOOL)atomically {
   NSUInteger options=0;
   if (atomically) options=NSAtomicWrite;
   return [self writeToURL:url options:options error:(NSError **)0];
}

-(BOOL)writeToFile:(NSString *)path options:(NSUInteger)options error:(NSError **)errorp {
   BOOL result=[[NSPlatform currentPlatform] writeContentsOfFile:path bytes:[self bytes] length:[self length] options:options error:errorp];

   /* Host-pinned (F168 survey): a missing parent directory reports
      NSCocoaErrorDomain/NSFileNoSuchFileError, not the POSIX error. */
   if (!result && errorp!=NULL && *errorp!=NULL &&
       [[*errorp domain] isEqualToString:NSPOSIXErrorDomain] && [*errorp code]==ENOENT)
    *errorp=[NSError errorWithDomain:NSCocoaErrorDomain code:4 userInfo:[*errorp userInfo]];
   return result;
}

-(BOOL)writeToURL:(NSURL *)url options:(NSUInteger)options error:(NSError **)errorp {
  if(![url isFileURL]){
   NSLog(@"-[%@ %s]: Only file: URLs are supported so far.",[self class],sel_getName(_cmd));
   return NO;
  }
  return [self writeToFile:[url path] options:options error:errorp];
}

-(NSString *)description {
   static const char hex[]="0123456789abcdef";
   const unsigned char *bytes=[self bytes];
   NSUInteger length=[self length];
   BOOL truncated=(length>24);
   int headerLength=snprintf(NULL,0,"{length = %lu, bytes = 0x",(unsigned long)length);
   NSUInteger capacity=headerLength+(truncated?58:length*2)+1;
   char *cString;
   NSString *string=NSAutorelease(NSString_cStringNewWithCapacity(NULL,capacity,&cString));
   NSUInteger pos=0,i;

   /* Host format (F145 probe): all bytes below 25; above that the first 16
      and last 8 bytes in groups of four, separated by "... ". */
   snprintf(cString,capacity+1,"{length = %lu, bytes = 0x",(unsigned long)length);
   pos=headerLength;
   for(i=0;i<(truncated?24:length);i++){
    NSUInteger index=(truncated && i>=16)?(length-8+i-16):i;

    cString[pos++]=hex[bytes[index]>>4];
    cString[pos++]=hex[bytes[index]&0x0F];
    if(truncated && (i%4)==3)
     cString[pos++]=' ';
    if(truncated && i==15){
     memcpy(cString+pos,"... ",4);
     pos+=4;
    }
   }
   cString[pos++]='}';

   return string;
}

- (unsigned) _cfTypeID {
   return kNSCFTypeData;
}

@end

/* E8: NSData base64 (SDK: Foundation/NSData.h, NSDataBase64Encoding category).
 * Behaviour pinned by tools/tests/E8-base64-fuzz.host.txt on the host Mac:
 * RFC 4648 alphabet, '=' padding, line endings only BETWEEN wrapped chunks,
 * default CRLF, and ignore-unknown filtering followed by strict validation. */
@implementation NSData (NSDataBase64Encoding)

static const char E8Base64Alphabet[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static int E8Base64Value(unsigned char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

static int E8Base64Digit(unsigned char c) {
    int v = E8Base64Value(c);
    return (v < 0) ? 0 : v;         /* padding '=' contributes zero bits */
}

- (NSString *)base64EncodedStringWithOptions:(NSDataBase64EncodingOptions)options
{
    NSUInteger n = [self length];
    const unsigned char *src = [self bytes];
    NSUInteger rawlen = ((n + 2) / 3) * 4;
    char *raw = (char *)malloc(rawlen + 1);
    if (raw == NULL) return nil;

    NSUInteger si = 0, di = 0;
    while (si + 3 <= n) {
        unsigned long v = ((unsigned long)src[si] << 16) |
                          ((unsigned long)src[si + 1] << 8) |
                          (unsigned long)src[si + 2];
        si += 3;
        raw[di++] = E8Base64Alphabet[(v >> 18) & 63];
        raw[di++] = E8Base64Alphabet[(v >> 12) & 63];
        raw[di++] = E8Base64Alphabet[(v >> 6) & 63];
        raw[di++] = E8Base64Alphabet[v & 63];
    }
    if (si < n) {
        unsigned long v = (unsigned long)src[si] << 16;
        int have = 1;
        si++;
        if (si < n) { v |= (unsigned long)src[si] << 8; have = 2; }
        raw[di++] = E8Base64Alphabet[(v >> 18) & 63];
        raw[di++] = E8Base64Alphabet[(v >> 12) & 63];
        raw[di++] = (have == 2) ? E8Base64Alphabet[(v >> 6) & 63] : '=';
        raw[di++] = '=';
    }
    raw[di] = 0;

    NSUInteger lineLen = 0;
    const char *eol = "\r\n";
    NSUInteger eollen = 2;
    if (options & NSDataBase64Encoding64CharacterLineLength) lineLen = 64;
    else if (options & NSDataBase64Encoding76CharacterLineLength) lineLen = 76;
    BOOL cr = (options & NSDataBase64EncodingEndLineWithCarriageReturn) != 0;
    BOOL lf = (options & NSDataBase64EncodingEndLineWithLineFeed) != 0;
    if (cr && !lf) { eol = "\r"; eollen = 1; }
    else if (lf && !cr) { eol = "\n"; eollen = 1; }

    NSUInteger breaks = 0;
    if (lineLen != 0 && di > lineLen) breaks = (di - 1) / lineLen;
    NSUInteger total = di + breaks * eollen;
    char *out = (char *)malloc(total + 1);
    if (out == NULL) { free(raw); return nil; }
    NSUInteger r = 0, w = 0, line = 0;
    while (r < di) {
        out[w++] = raw[r++];
        if (lineLen != 0) {
            line++;
            if (line == lineLen && r < di) {
                memcpy(out + w, eol, eollen);
                w += eollen;
                line = 0;
            }
        }
    }
    out[w] = 0;
    free(raw);
    NSString *result = [NSString stringWithCString:out length:w];
    free(out);
    return result;
}

- (NSData *)base64EncodedDataWithOptions:(NSDataBase64EncodingOptions)options
{
    NSString *s = [self base64EncodedStringWithOptions:options];
    if (s == nil) return nil;
    return [s dataUsingEncoding:NSUTF8StringEncoding];
}

- initWithBase64EncodedData:(NSData *)base64Data
                    options:(NSDataBase64DecodingOptions)options
{
    NSUInteger n = [base64Data length];
    const unsigned char *src = [base64Data bytes];
    char *clean = (char *)malloc(n + 1);
    if (clean == NULL) { [self release]; return nil; }
    NSUInteger cn = 0, i;
    for (i = 0; i < n; i++) {
        unsigned char c = src[i];
        if (E8Base64Value(c) >= 0 || c == '=') clean[cn++] = (char)c;
        else if (!(options & NSDataBase64DecodingIgnoreUnknownCharacters)) {
            free(clean); [self release]; return nil;
        }
    }
    if (cn == 0) {
        free(clean);
        return [self initWithBytes:"" length:0];
    }
    if ((cn % 4) != 0) { free(clean); [self release]; return nil; }
    NSUInteger pad = 0;
    while (pad < cn && clean[cn - 1 - pad] == '=') pad++;
    if (pad > 2) { free(clean); [self release]; return nil; }
    for (i = 0; i < cn - pad; i++) {
        if (E8Base64Value((unsigned char)clean[i]) < 0) {
            free(clean); [self release]; return nil;
        }
    }
    NSUInteger outlen = (cn / 4) * 3 - pad;
    unsigned char *out = (unsigned char *)malloc(outlen + 1);
    if (out == NULL) { free(clean); [self release]; return nil; }
    NSUInteger oi = 0;
    for (i = 0; i < cn; i += 4) {
        unsigned long v = ((unsigned long)E8Base64Digit((unsigned char)clean[i]) << 18) |
                          ((unsigned long)E8Base64Digit((unsigned char)clean[i + 1]) << 12) |
                          ((unsigned long)E8Base64Digit((unsigned char)clean[i + 2]) << 6) |
                          (unsigned long)E8Base64Digit((unsigned char)clean[i + 3]);
        if (oi < outlen) out[oi++] = (unsigned char)(v >> 16);
        if (oi < outlen) out[oi++] = (unsigned char)((v >> 8) & 0xFF);
        if (oi < outlen) out[oi++] = (unsigned char)(v & 0xFF);
    }
    free(clean);
    id result = [self initWithBytes:out length:oi];
    free(out);
    return result;
}

- initWithBase64EncodedString:(NSString *)base64String
                      options:(NSDataBase64DecodingOptions)options
{
    NSData *bytes = [base64String dataUsingEncoding:NSUTF8StringEncoding];
    if (bytes == nil) { [self release]; return nil; }
    return [self initWithBase64EncodedData:bytes options:options];
}

@end

#include <compression.h>

/* P8-ACCEL-4: NSDataCompression (SDK: Foundation/NSData.h, macOS 10.15+).
 * Backed by /usr/lib/libcompression.dylib streaming API in 64 KiB chunks.
 * Host-verified error codes: NSCocoaErrorDomain 5376 (NSCompressionFailedError)
 * and 5377 (NSDecompressionFailedError); unrecognized algorithm raises
 * NSInvalidArgumentException. */
@implementation NSData (NSDataCompression)

static compression_algorithm _NSDataMapCompressionAlgorithm(NSDataCompressionAlgorithm alg) {
    switch (alg) {
        case NSDataCompressionAlgorithmLZFSE: return COMPRESSION_LZFSE;
        case NSDataCompressionAlgorithmLZ4:   return COMPRESSION_LZ4;
        case NSDataCompressionAlgorithmLZMA:  return COMPRESSION_LZMA;
        case NSDataCompressionAlgorithmZlib:  return COMPRESSION_ZLIB;
        default:
            [NSException raise:NSInvalidArgumentException
                        format:@"Unrecognized compression algorithm value: %ld", (long)alg];
            return (compression_algorithm)0;
    }
}

- (NSData *)_edenRunCompressionOperation:(compression_stream_operation)operation
                               algorithm:(NSDataCompressionAlgorithm)algorithm
                                   error:(NSError **)error
{
    compression_algorithm calg = _NSDataMapCompressionAlgorithm(algorithm);
    compression_stream stream;
    if (compression_stream_init(&stream, operation, calg) != COMPRESSION_STATUS_OK) {
        if (error != NULL) {
            NSInteger code = (operation == COMPRESSION_STREAM_ENCODE) ? 5376 : 5377;
            NSString *msg = (operation == COMPRESSION_STREAM_ENCODE)
                ? @"Failed to initialize compression stream."
                : @"Failed to initialize decompression stream.";
            *error = [NSError errorWithDomain:NSCocoaErrorDomain
                                         code:code
                                     userInfo:[NSDictionary dictionaryWithObject:msg
                                                                          forKey:NSLocalizedDescriptionKey]];
        }
        return nil;
    }

    const size_t kChunkSize = 65536;
    uint8_t *dstBuf = (uint8_t *)malloc(kChunkSize);
    if (dstBuf == NULL) {
        compression_stream_destroy(&stream);
        if (error != NULL) {
            NSInteger code = (operation == COMPRESSION_STREAM_ENCODE) ? 5376 : 5377;
            *error = [NSError errorWithDomain:NSCocoaErrorDomain
                                         code:code
                                     userInfo:[NSDictionary dictionaryWithObject:@"Out of memory during compression."
                                                                          forKey:NSLocalizedDescriptionKey]];
        }
        return nil;
    }

    NSMutableData *result = [NSMutableData data];
    const uint8_t *srcPtr = (const uint8_t *)[self bytes];
    size_t srcRem = (size_t)[self length];
    if (srcPtr == NULL) {
        srcPtr = (const uint8_t *)"";
        srcRem = 0;
    }

    stream.src_ptr = srcPtr;
    stream.src_size = srcRem;

    compression_status status = COMPRESSION_STATUS_OK;
    while (status == COMPRESSION_STATUS_OK) {
        stream.dst_ptr = dstBuf;
        stream.dst_size = kChunkSize;
        status = compression_stream_process(&stream, COMPRESSION_STREAM_FINALIZE);
        size_t produced = kChunkSize - stream.dst_size;
        if (produced > 0) {
            [result appendBytes:dstBuf length:produced];
        }
        if (status == COMPRESSION_STATUS_OK && produced == 0 && stream.src_size == 0) {
            status = COMPRESSION_STATUS_ERROR;
            break;
        }
    }

    free(dstBuf);
    compression_stream_destroy(&stream);

    if (status != COMPRESSION_STATUS_END) {
        if (error != NULL) {
            NSInteger code = (operation == COMPRESSION_STREAM_ENCODE) ? 5376 : 5377;
            NSString *msg = (operation == COMPRESSION_STREAM_ENCODE)
                ? @"Data compression failed."
                : @"Data decompression failed.";
            *error = [NSError errorWithDomain:NSCocoaErrorDomain
                                         code:code
                                     userInfo:[NSDictionary dictionaryWithObject:msg
                                                                          forKey:NSLocalizedDescriptionKey]];
        }
        return nil;
    }

    return [NSData dataWithData:result];
}

- (NSData *)compressedDataUsingAlgorithm:(NSDataCompressionAlgorithm)algorithm error:(NSError **)error
{
    return [self _edenRunCompressionOperation:COMPRESSION_STREAM_ENCODE algorithm:algorithm error:error];
}

- (NSData *)decompressedDataUsingAlgorithm:(NSDataCompressionAlgorithm)algorithm error:(NSError **)error
{
    return [self _edenRunCompressionOperation:COMPRESSION_STREAM_DECODE algorithm:algorithm error:error];
}

@end
