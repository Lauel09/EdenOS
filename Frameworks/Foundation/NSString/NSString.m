/* Copyright (c) 2006-2007 Christopher J. W. Lloyd <cjwl@objc.net>
                 2009 Markus Hitter <mah@jump-ing.de>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

/* For maximum subclassing compatibility with Mac OS X, this class should depend on the following NSString methods only:

-initWithCharactersNoCopy:(unichar *)characters length:(NSUInteger)length freeWhenDone:(BOOL)freeWhenDone;

-initWithBytes:(const void *)bytes length:(NSUInteger)length encoding:(NSStringEncoding)encoding;

-initWithFormat:(NSString *)format locale:(id)locale arguments:(va_list)arguments;

-(unichar)characterAtIndex:(NSUInteger)location;

-(NSUInteger)length;

 All other methods should use at most the above methods, at least as a fallback. */

#include <math.h>
#include <limits.h>
#include <pthread.h>

#include <unicode/unorm2.h>
#include <unicode/ubrk.h>
#include <unicode/ucol.h>
#include <unicode/ustring.h>
#include <unicode/uchar.h>

#include <CoreFoundation/CFString.h>

#import <Foundation/NSString.h>
#import <Foundation/NSCoder.h>
#import <Foundation/NSStringSymbol.h>
#import <Foundation/NSStringUTF8.h>
#import <Foundation/NSUnicodeCaseMapping.h>
#import <Foundation/NSPropertyListReader.h>
#import <Foundation/NSStringsFileParser.h>
#import <Foundation/NSRaise.h>

#import <Foundation/NSArray.h>
#import <Foundation/NSData.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSCharacterSet.h>
#import <Foundation/NSLocale.h>

#import <Foundation/NSStringFormatter.h>
#import <Foundation/NSAutoreleasePool-private.h>
#import <Foundation/NSStringFileIO.h>
#import <Foundation/NSKeyedUnarchiver.h>
#import <Foundation/NSKeyedArchiver.h>
#import <Foundation/NSStringHashing.h>
#import <Foundation/NSScanner.h>
#import <Foundation/NSAutoreleasePool.h>
#import <Foundation/NSRaiseException.h>
#import <Foundation/NSCFTypeID.h>
#import <Foundation/NSBundle.h>

#import "NSString_cString.h"
#import "NSString_nextstep.h"
#import "NSString_isoLatin1.h"
#import "NSString_win1252.h"
#import "NSString_placeholder.h"
#import "NSString_unicode.h"
#import "NSString_unicodePtr.h"
#import "NSString_defaultEncoding.h"

extern BOOL NSObjectIsKindOfClass(id object,Class kindOf);

const NSUInteger NSMaximumStringLength=INT_MAX-1;

NSString * const NSCharacterConversionException = @"NSCharacterConversionException";

extern int *__CFConstantStringClassReference;
extern int *__NSConstantStringClassReference;
extern NSString *NSCFStringNewWithBytes(NSZone *zone, const char *bytes,
        NSUInteger length);
extern unichar *NSBytesToUnicode(const char *, NSUInteger, NSStringEncoding,
        NSUInteger *, NSZone *);

@implementation NSString

+allocWithZone:(NSZone *)zone {
   /* A placeholder, like Apple's NSPlaceholderString: every initializer
    * frees it and returns the real (CF) string.  A raw NSCFString here had
    * no CF type ID, so retaining it before -init recursed forever. */
   if(self==objc_lookUpClass("NSString"))
    return NSAllocateObject(objc_lookUpClass("NSString_placeholder"),0,NULL);

   return NSAllocateObject(self,0,zone);
}

-initWithCharacters:(const unichar *)characters length:(NSUInteger)length {
   unichar *copy=NSZoneMalloc(NULL,length*sizeof(unichar));
   NSInteger i;

   for(i=0;i<length;i++)
    copy[i]=characters[i];

   return [self initWithCharactersNoCopy:copy length:length freeWhenDone:YES];
}

- initWithCharactersNoCopy:(unichar *)characters length:(NSUInteger)length freeWhenDone:(BOOL)freeWhenDone
{
    NSDeallocateObject(self);
    return (NSString *)NSCFStringNewWithCharacters(NULL, characters, length, freeWhenDone);
}

-init {
   return self;
}

-initWithCStringNoCopy:(char *)cString length:(NSUInteger)length freeWhenDone:(BOOL)freeWhenDone {
   NSString *string=[self initWithBytes:cString length:length encoding:defaultEncoding()];

   if(freeWhenDone)
    NSZoneFree(NSZoneFromPointer(cString),cString);

   return string;
}

-initWithCString:(const char *)cString length:(NSUInteger)length{
   return [self initWithBytes:cString length:length encoding:defaultEncoding()];
}

-initWithCString:(const char *)cString {
   return [self initWithBytes:cString length:strlen(cString) encoding:defaultEncoding()];
}

-initWithCString:(const char *)cString encoding:(NSStringEncoding)encoding {
   return [self initWithBytes:cString length:strlen(cString) encoding:encoding];
}

-initWithString:(NSString *)string {
   NSUInteger length=[string length];
   unichar *unicode=NSZoneMalloc(NULL,sizeof(unichar)*length);

   [string getCharacters:unicode];

   return [self initWithCharactersNoCopy:unicode length:length freeWhenDone:YES];
}

-initWithFormat:(NSString *)format locale:(id)locale arguments:(va_list)arguments {
    NSDeallocateObject(self);
    return NSStringNewWithFormat(format, locale, arguments, NULL);
}

-initWithFormat:(NSString *)format locale:(id)locale,... {
   va_list arguments;

   va_start(arguments,locale);
   id result=[self initWithFormat:format locale:locale arguments:arguments];
   va_end(arguments);

   return result;
}

-initWithFormat:(NSString *)format arguments:(va_list)arguments {
   return [self initWithFormat:format locale:nil arguments:arguments];
}

-initWithFormat:(NSString *)format,... {
   va_list arguments;

   va_start(arguments,format);
   id result=[self initWithFormat:format locale:nil arguments:arguments];
   va_end(arguments);

   return result;
}

-initWithData:(NSData *)data encoding:(NSStringEncoding)encoding {
   return [self initWithBytes:[data bytes] length:[data length] encoding:encoding];
}

-initWithFileData:(NSData *)data encoding:(NSStringEncoding)encoding error:(NSError **)error {
   NSString *string=[self initWithBytes:[data bytes] length:[data length] encoding:encoding];
   if (string==nil){
    //TODO: Should fill the NSError here with something about "encoding failed".
   }

   return string;
}

-initWithFileData:(NSData *)data usedEncoding:(NSStringEncoding *)encodingp error:(NSError **)error {
   NSStringEncoding encoding=NSNEXTSTEPStringEncoding;
   NSString *string;

   const unsigned char *bytes=[data bytes];
   NSUInteger length=[data length];

   // guess encoding
   if((length>=2) && ((bytes[0]==0xFE && bytes[1]==0xFF) || (bytes[0]==0xFF && bytes[1]==0xFE)))
    // UTF16 BOM
    encoding=NSUnicodeStringEncoding;

   // No BOM, (probably wrongly) assume NEXTSTEP encoding
   // TODO: check for UTF8, or assume UTF8 but use another one if it fails

   string=[self initWithBytes:bytes length:length encoding:encoding];
   if (string==nil){
    //TODO: Should fill the NSError here with something about "no encoding found".
   }

   if (encodingp!=NULL)
    *encodingp=encoding;

   return string;
}

-initWithUTF8String:(const char *)utf8 {
   return [self initWithBytes:utf8 length:strlen(utf8) encoding:NSUTF8StringEncoding];
}

-initWithBytes:(const void *)bytes length:(NSUInteger)length encoding:(NSStringEncoding)encoding {
    NSDeallocateObject(self);

    if (encoding == defaultEncoding()) {
        return (NSString_placeholder *)NSCFStringNewWithBytes(NULL, bytes, length);
    }

    switch(encoding) {
        NSUInteger resultLength;
        unichar *characters;

        case NSUnicodeStringEncoding:
            characters = NSUnicodeFromBytes(bytes, length, &resultLength);
            return (NSString_placeholder *)NSCFStringNewWithCharacters(NULL, characters, resultLength, YES);

        case NSNEXTSTEPStringEncoding:
            return (NSString_placeholder *)NSCFStringNewWithBytes(NULL, bytes, length);

// FIX, not nextstep
        case NSASCIIStringEncoding:
        case NSNonLossyASCIIStringEncoding:
            return (NSString_placeholder *)NSCFStringNewWithBytes(NULL, bytes, length);

        case NSISOLatin1StringEncoding:
            return (NSString_placeholder *)NSCFStringNewWithBytes(NULL, bytes, length);

        case NSSymbolStringEncoding:
            characters = NSSymbolToUnicode(bytes, length, &resultLength, NULL);
            return (NSString_placeholder *)NSCFStringNewWithCharacters(NULL, characters, resultLength, YES);

        case NSUTF8StringEncoding:
            characters = NSUTF8ToUnicode(bytes, length, &resultLength, NULL);
            return (NSString_placeholder *)NSCFStringNewWithCharacters(NULL, characters, resultLength, YES);

        case NSWindowsCP1252StringEncoding:
            return (NSString_placeholder *)NSCFStringNewWithBytes(NULL, bytes, length);

        case NSMacOSRomanStringEncoding:
            return (NSString_placeholder *)NSCFStringNewWithBytes(NULL, bytes, length);

        case NSUTF16LittleEndianStringEncoding:
            characters = NSUnicodeFromBytesUTF16LittleEndian(bytes, length, &resultLength);
            return (NSString_placeholder *)NSCFStringNewWithCharacters(NULL, characters, resultLength, YES);

        case NSUTF16BigEndianStringEncoding:
            characters = NSUnicodeFromBytesUTF16BigEndian(bytes, length, &resultLength);
            return (NSString_placeholder *)NSCFStringNewWithCharacters(NULL, characters, resultLength, YES);

        default: {
            // Let's convert the encoding to unicode and use that
            unichar *unicodePtr = NSBytesToUnicode(bytes, length, encoding, &resultLength, NULL);
            NSCLog("-[NSString_placeholder initWithBytes:] trying CoreFoundation fallback");
            int maxCharLen = length, usedCharLen = 0;
            CFStringEncodingBytesToUnicode(encoding, 0, bytes, length, &resultLength, unicodePtr, maxCharLen, &usedCharLen);
            if (unicodePtr) {
                return (NSString_placeholder *)NSCFStringNewWithCharacters(NULL, unicodePtr, resultLength, YES);
            }
        }
            break;
    }

    NSRaiseException(NSInvalidArgumentException, nil, _cmd, @"encoding %d not (yet) implemented", encoding);
    return nil;
}

-initWithBytesNoCopy:(void *)bytes length:(NSUInteger)length encoding:(NSStringEncoding)encoding freeWhenDone:(BOOL)freeWhenDone {
   NSString *string=[self initWithBytes:bytes length:length encoding:encoding];

   if(freeWhenDone)
    NSZoneFree(NSZoneFromPointer(bytes),bytes);

   return string;
}

-initWithContentsOfFile:(NSString *)path {
   return [self initWithContentsOfFile:path usedEncoding:NULL error:NULL];
}

-initWithContentsOfFile:(NSString *)path encoding:(NSStringEncoding)encoding error:(NSError **)error {
   NSData *data=[NSData dataWithContentsOfFile:path options:0 error:error];

   if(data==nil){
    [self dealloc];
    return nil; // error should contain the reason already.
   }

   return [self initWithFileData:data encoding:encoding error:error];
}

-initWithContentsOfFile:(NSString *)path usedEncoding:(NSStringEncoding *)encoding error:(NSError **)error {
   NSData *data=[NSData dataWithContentsOfFile:path options:0 error:error];

   if(data==nil){
    [self dealloc];
    return nil;
   }

   return [self initWithFileData:data usedEncoding:encoding error:error];
}

-initWithContentsOfURL:(NSURL *)url encoding:(NSStringEncoding)encoding error:(NSError **)error {
   NSData *data=[NSData dataWithContentsOfURL:url options:0 error:error];

   if(data==nil){
    [self dealloc];
    return nil;
   }

   return [self initWithFileData:data encoding:encoding error:error];
}

-initWithContentsOfURL:(NSURL *)url usedEncoding:(NSStringEncoding *)encoding error:(NSError **)error {
   NSData *data=[NSData dataWithContentsOfURL:url options:0 error:error];

   if(data==nil){
    [self dealloc];
    return nil;
   }

   return [self initWithFileData:data usedEncoding:encoding error:error];
}

+(const NSStringEncoding *)availableStringEncodings {
    static NSStringEncoding *stringEncodings = NULL;

    if (!stringEncodings) {
        NSString *path=[[NSBundle bundleForClass:self] pathForResource:@"NSStringEncodingNames" ofType:@"plist"];
        if(path!=nil){
            NSDictionary *plist=[[NSDictionary alloc] initWithContentsOfFile:path];

            stringEncodings = malloc(sizeof(NSStringEncoding) * [plist count] + 1);

            NSEnumerator *keyEnumerator = [plist keyEnumerator];
            int index = 0;
            NSString *key = nil;

            while ((key = [keyEnumerator nextObject])) {
                stringEncodings[index++] = [key intValue];
            }

            stringEncodings[index] = 0;

            [plist release];
        } else {
            stringEncodings = malloc(sizeof(NSStringEncoding) * 1);
            stringEncodings[0] = 0;
        }
    }

    return stringEncodings;
}

+(NSString *)localizedNameOfStringEncoding:(NSStringEncoding)encoding {
   NSString *result=[NSString stringWithFormat:@"0x%08X",encoding];
   NSString *path=[[NSBundle bundleForClass:self] pathForResource:@"NSStringEncodingNames" ofType:@"plist"];

   if(path!=nil){
    NSDictionary *plist=[[NSDictionary alloc] initWithContentsOfFile:path];
    NSString     *check=[plist objectForKey:result];

    if(check!=nil)
     result=[[check retain] autorelease];

    [plist release];
   }

   return result;
}

+stringWithCharacters:(const unichar *)unicode length:(NSUInteger)length {
   return [[[self allocWithZone:NULL] initWithCharacters:unicode length:length] autorelease];
}

+string {
   return [[[self allocWithZone:NULL] init] autorelease];
}

+stringWithCString:(const char *)cString length:(NSUInteger)length {
   return [[[self allocWithZone:NULL] initWithCString:cString length:length] autorelease];
}

+stringWithCString:(const char *)cString encoding:(NSStringEncoding)encoding {
   return [[[self allocWithZone:NULL] initWithCString:cString encoding:encoding] autorelease];
}

+stringWithCString:(const char *)cString {
   return [[[self allocWithZone:NULL] initWithCString:cString] autorelease];
}

+stringWithString:(NSString *)string {
   return [[[self allocWithZone:NULL] initWithString:string] autorelease];
}

+stringWithFormat:(NSString *)format,... {
   va_list arguments;

   va_start(arguments,format);
   id result;

   result=[[[self allocWithZone:NULL] initWithFormat:format arguments:arguments] autorelease];

   va_end(arguments);

   return result;
}

+stringWithContentsOfFile:(NSString *)path {
   return [[[self allocWithZone:NULL] initWithContentsOfFile:path] autorelease];
}

+stringWithContentsOfFile:(NSString *)path encoding:(NSStringEncoding)encoding error:(NSError **)error {
   return [[[self allocWithZone:NULL] initWithContentsOfFile:path encoding:encoding error:error] autorelease];
}

+stringWithContentsOfFile:(NSString *)path usedEncoding:(NSStringEncoding *)encoding error:(NSError **)error {
   return [[[self allocWithZone:NULL] initWithContentsOfFile:path usedEncoding:encoding error:error] autorelease];
}

+stringWithContentsOfURL:(NSURL *)url encoding:(NSStringEncoding)encoding error:(NSError **)error {
   return [[[self allocWithZone:NULL] initWithContentsOfURL:url encoding:encoding error:error] autorelease];
}

+stringWithContentsOfURL:(NSURL *)url usedEncoding:(NSStringEncoding *)encoding error:(NSError **)error {
   return [[[self allocWithZone:NULL] initWithContentsOfURL:url usedEncoding:encoding error:error] autorelease];
}

+stringWithUTF8String:(const char *)utf8 {
   return [[[NSString allocWithZone:NULL] initWithUTF8String:utf8] autorelease];
}

+localizedStringWithFormat:(NSString *)format,... {
   va_list arguments;

   va_start(arguments,format);

   id result=NSAutorelease(NSStringNewWithFormat(format,[NSLocale currentLocale],arguments,NULL));

   va_end(arguments);

   return result;
}

-copy {
   return [self retain];
}

-copyWithZone:(NSZone *)zone {
   return [self retain];
}

-mutableCopy {
   return [[NSMutableString allocWithZone:NULL] initWithString:self];
}

-mutableCopyWithZone:(NSZone *)zone {
   return [[NSMutableString allocWithZone:zone] initWithString:self];
}

-(Class)classForCoder {
   return objc_lookUpClass("NSString");
}

+ (BOOL)supportsSecureCoding {
   return YES;
}

-initWithCoder:(NSCoder *)coder {
   if([coder allowsKeyedCoding]){
    NSKeyedUnarchiver *keyed=(NSKeyedUnarchiver *)coder;
    NSString          *string=[keyed decodeObjectForKey:@"NS.string"];

    return [self initWithString:string];
   }
   else {
    NSUInteger length;
    char    *bytes;

    [self dealloc];

    bytes=[coder decodeBytesWithReturnedLength:&length];

    if(NSUTF8IsASCII(bytes,length))
     return NSString_cStringNewWithBytes(NULL,bytes,length);
    else {
     NSUInteger resultLength;
     unichar *characters=NSUTF8ToUnicode(bytes,length,&resultLength,NULL);

     return NSString_unicodePtrNewNoCopy(NULL,characters,resultLength,YES);
    }
   }
}

-(void)encodeWithCoder:(NSCoder *)coder {
   if([coder isKindOfClass:[NSKeyedArchiver class]]){
    NSKeyedArchiver *keyed=(NSKeyedArchiver *)coder;

    [keyed encodeObject:[NSString stringWithString:self] forKey:@"NS.string"];
   }
   else {
       NSUInteger length=[self length],utf8Length;
       unichar  *buffer = NSZoneMalloc(NULL,sizeof(unichar)*length);
       char    *utf8;
       
       [self getCharacters:buffer];
       utf8=NSUnicodeToUTF8(buffer,length,NO,&utf8Length,NULL,NO);
       [coder encodeBytes:utf8 length:utf8Length];
       NSZoneFree(NSZoneFromPointer(utf8),utf8);
       
       NSZoneFree(NULL,buffer);
   }
}

-(unichar)characterAtIndex:(NSUInteger)location {
   NSInvalidAbstractInvocation();
   return 0;
}

-(NSUInteger)length {
    printf("NSString length stub\n");
   return 0;
}

-(void)getCharacters:(unichar *)unicode range:(NSRange)range {
   NSInteger i,loc=range.location,len=range.length;

   for(i=0;i<len;i++)
    unicode[i]=[self characterAtIndex:loc+i];
}

-(void)getCharacters:(unichar *)unicode {
   NSRange range={0,[self length]};
   [self getCharacters:unicode range:range];
}

static inline BOOL isNumChar(unichar c)
{
   return ('0' <= c && c <= '9');
}


static inline unsigned uctoi(unichar *c, NSUInteger *len)
{
    NSUInteger i = 0;
    NSUInteger n = *len;
    char num[n + 1];

    while (i < n && isNumChar(c[i])) {
        num[i] = c[i];
        i++;
    }
    num[i] = '\0';
    *len = i;
    return atoi(num);
}


typedef struct {
   unichar    *chars;
   NSUInteger  length;
   NSUInteger *startMap;
   NSUInteger *endMap;
} NSFoldBuffer;

static void NSFoldBufferFree(NSFoldBuffer *folded) {
   NSZoneFree(NULL, folded->chars);
   NSZoneFree(NULL, folded->startMap);
   NSZoneFree(NULL, folded->endMap);
   folded->chars = NULL;
}

/* Case/diacritic folding with a folded-to-source index map.  Case folding is
   ICU's full mapping (sharp s -> ss, ligature fi -> fi); diacritic folding is
   canonical decomposition with combining marks dropped.  Both are what the
   host does for the corresponding compare/search options (F163 host golden). */
static BOOL NSIsTurkicLocale(NSLocale *locale) {
   if (locale == nil)
      return NO;
   NSString *ident = [locale localeIdentifier];
   if (ident == nil || [ident length] < 2)
      return NO;
   unichar c0 = [ident characterAtIndex:0];
   unichar c1 = [ident characterAtIndex:1];
   if (c0 >= 'A' && c0 <= 'Z') c0 += 32;
   if (c1 >= 'A' && c1 <= 'Z') c1 += 32;
   if ((c0 == 't' && c1 == 'r') || (c0 == 'a' && c1 == 'z')) {
      if ([ident length] == 2)
         return YES;
      unichar c2 = [ident characterAtIndex:2];
      return (c2 == '_' || c2 == '-' || c2 == '@');
   }
   return NO;
}

static NSFoldBuffer NSFoldSubstringWithLocale(NSString *string, NSRange range, NSStringCompareOptions options, NSLocale *locale, BOOL preservePrecomposedIfUnneeded) {
   NSFoldBuffer folded;
   NSUInteger   length = range.length;
   NSUInteger   capacity = length + 32;
   BOOL         foldCase = (options & NSCaseInsensitiveSearch) != 0;
   BOOL         stripMarks = (options & NSDiacriticInsensitiveSearch) != 0;
   BOOL         foldWidth = (options & NSWidthInsensitiveSearch) != 0;
   uint32_t     foldFlags = NSIsTurkicLocale(locale) ? U_FOLD_CASE_EXCLUDE_SPECIAL_I : U_FOLD_CASE_DEFAULT;

   folded.chars = NSZoneMalloc(NULL, sizeof(unichar) * capacity);
   folded.startMap = NSZoneMalloc(NULL, sizeof(NSUInteger) * capacity);
   folded.endMap = NSZoneMalloc(NULL, sizeof(NSUInteger) * capacity);
   folded.length = 0;
   if (length == 0)
      return folded;

   unichar *src = NSZoneMalloc(NULL, sizeof(unichar) * length);
   [string getCharacters:src range:range];

   UErrorCode normErr = U_ZERO_ERROR;
   const UNormalizer2 *normalizer = NULL;
   if (foldWidth) {
      normalizer = stripMarks ? unorm2_getNFKDInstance(&normErr) : unorm2_getNFKCInstance(&normErr);
   } else if (stripMarks || !preservePrecomposedIfUnneeded) {
      normalizer = unorm2_getNFDInstance(&normErr);
   }
   if (U_FAILURE(normErr))
      normalizer = NULL;

   NSUInteger i = 0;
   while (i < length) {
      if (folded.length + 32 > capacity) {
         capacity = capacity * 2 + 32;
         folded.chars = NSZoneRealloc(NULL, folded.chars, sizeof(unichar) * capacity);
         folded.startMap = NSZoneRealloc(NULL, folded.startMap, sizeof(NSUInteger) * capacity);
         folded.endMap = NSZoneRealloc(NULL, folded.endMap, sizeof(NSUInteger) * capacity);
      }
      NSUInteger srcLength = 1;
      if (src[i] >= 0xD800 && src[i] <= 0xDBFF && i + 1 < length &&
          src[i + 1] >= 0xDC00 && src[i + 1] <= 0xDFFF)
         srcLength = 2;
      unichar unit[2];
      unit[0] = src[i];
      if (srcLength == 2) unit[1] = src[i + 1];

      unichar decomposed[16];
      NSUInteger decomposedLength = srcLength;
      memcpy(decomposed, unit, sizeof(unichar) * srcLength);
      if (normalizer != NULL) {
         UErrorCode status = U_ZERO_ERROR;
         unichar normalized[16];
         int32_t n = unorm2_normalize(normalizer, (const UChar *)unit, (int32_t)srcLength,
                                      (UChar *)normalized, 16, &status);
         if (U_SUCCESS(status)) {
            decomposedLength = 0;
            for (int32_t k = 0; k < n; k++) {
               if (stripMarks) {
                  int8_t t = u_charType(normalized[k]);
                  if (t == U_NON_SPACING_MARK || t == U_ENCLOSING_MARK)
                     continue;
               }
               decomposed[decomposedLength++] = normalized[k];
            }
         }
      }

      unichar result[32];
      NSUInteger resultLength = decomposedLength;
      memcpy(result, decomposed, sizeof(unichar) * decomposedLength);
      if (foldCase) {
         UErrorCode status = U_ZERO_ERROR;
         int32_t n = u_strFoldCase((UChar *)result, 32, (const UChar *)decomposed,
                                   (int32_t)decomposedLength, foldFlags, &status);
         if (U_SUCCESS(status) && n >= 0)
            resultLength = n;
      }

      if (resultLength == 0 && stripMarks && folded.length > 0)
         folded.endMap[folded.length - 1] = range.location + i + srcLength;

      for (NSUInteger k = 0; k < resultLength; k++) {
         folded.chars[folded.length] = result[k];
         folded.startMap[folded.length] = range.location + i;
         folded.endMap[folded.length] = range.location + i + srcLength;
         folded.length++;
      }
      i += srcLength;
   }
   NSZoneFree(NULL, src);
   return folded;
}

static NSFoldBuffer NSFoldSubstring(NSString *string, NSRange range, NSStringCompareOptions options) {
   return NSFoldSubstringWithLocale(string, range, options, nil, NO);
}

static NSComparisonResult compareWithOptions(NSString *self,NSString *other,NSStringCompareOptions options,NSRange range){
   NSUInteger i,j,il,jl;
   int      numResult;
   NSFoldBuffer selfBuf = NSFoldSubstring(self, range, options);
   NSFoldBuffer otherBuf = NSFoldSubstring(other, NSMakeRange(0, [other length]), options);
   NSUInteger selfLength = selfBuf.length;
   NSUInteger otherLength = otherBuf.length;
   NSComparisonResult result;

   if(options&NSNumericSearch) {
    for(i=0,j=0;i<selfLength && j<otherLength;i++,j++) {
     if(isNumChar(selfBuf.chars[i]) && isNumChar(otherBuf.chars[j])) {
      il=selfLength-i;
      jl=otherLength-j;
      numResult=uctoi(&selfBuf.chars[i],&il)-uctoi(&otherBuf.chars[j],&jl);
      if(numResult<0) { result = NSOrderedAscending; goto done; }
      else if(numResult>0) { result = NSOrderedDescending; goto done; }
      i+=il;
      j+=jl;
     }
     if(selfBuf.chars[i]<otherBuf.chars[j]) { result = NSOrderedAscending; goto done; }
     else if(selfBuf.chars[i]>otherBuf.chars[j]) { result = NSOrderedDescending; goto done; }
    }
   }
   else {
   for(i=0;i<selfLength && i<otherLength;i++)
    if(selfBuf.chars[i]<otherBuf.chars[i]) { result = NSOrderedAscending; goto done; }
    else if(selfBuf.chars[i]>otherBuf.chars[i]) { result = NSOrderedDescending; goto done; }
   }

   result = (selfLength==otherLength) ? NSOrderedSame :
      ((i<otherLength) ? NSOrderedAscending : NSOrderedDescending);
done:
   NSFoldBufferFree(&selfBuf);
   NSFoldBufferFree(&otherBuf);
   return result;
}

-(NSComparisonResult)compare:(NSString *)other options:(NSStringCompareOptions)options range:(NSRange)range locale:(NSLocale *)locale {
   NSUnimplementedMethod();
   return 0;
}

-(NSComparisonResult)compare:(NSString *)other options:(NSStringCompareOptions)options range:(NSRange)range {
   return compareWithOptions(self,other,options,range);
}

// but improve the case conversion
-(NSComparisonResult)compare:(NSString *)other options:(NSStringCompareOptions)options {
   return compareWithOptions(self,other,options,NSMakeRange(0,[self length]));
}

-(NSComparisonResult)compare:(NSString *)other {
   return compareWithOptions(self,other,0,NSMakeRange(0,[self length]));
}

-(NSComparisonResult)caseInsensitiveCompare:(NSString *)other {
   return compareWithOptions(self,other,NSCaseInsensitiveSearch,NSMakeRange(0,[self length]));
}

static UCollator *NSICUCollatorForLocale(NSString *localeIdentifier, BOOL numeric) {
   static UCollator *cached = NULL;
   static NSString *cachedIdentifier = nil;
   static BOOL cachedNumeric = NO;
   if (cached != NULL && cachedNumeric == numeric &&
       [cachedIdentifier isEqualToString:localeIdentifier])
      return cached;
   if (cached != NULL) { ucol_close(cached); cached = NULL; }
   [cachedIdentifier release];
   cachedIdentifier = [localeIdentifier copy];
   cachedNumeric = numeric;
   NSString *name = localeIdentifier;
   NSRange at = [name rangeOfString:@"@"];
   if (at.location != NSNotFound) name = [name substringToIndex:at.location];
   name = [name stringByReplacingOccurrencesOfString:@"-" withString:@"_"];
   UErrorCode status = U_ZERO_ERROR;
   cached = ucol_open([name length] ? [name UTF8String] : "en_US", &status);
   if (cached == NULL || U_FAILURE(status)) {
      if (cached != NULL) { ucol_close(cached); cached = NULL; }
      status = U_ZERO_ERROR;
      cached = ucol_open("en_US", &status);
      if (U_FAILURE(status)) { if (cached) ucol_close(cached); return NULL; }
   }
   if (numeric) ucol_setAttribute(cached, UCOL_NUMERIC_COLLATION, UCOL_ON, &status);
   return cached;
}

-(NSComparisonResult)localizedCompare:(NSString *)other {
   if (other == nil) return NSOrderedDescending;
   UErrorCode status = U_ZERO_ERROR;
   UCollator *collator = NSICUCollatorForLocale([[NSLocale currentLocale] localeIdentifier], NO);
   if (collator == NULL)
      return compareWithOptions(self, other, NSCaseInsensitiveSearch, NSMakeRange(0, [self length]));
   unichar *a = NSZoneMalloc(NULL, ([self length] + 1) * sizeof(unichar));
   unichar *b = NSZoneMalloc(NULL, ([other length] + 1) * sizeof(unichar));
   [self getCharacters:a];
   [other getCharacters:b];
   int32_t r = ucol_strcoll(collator, a, (int32_t)[self length], b, (int32_t)[other length]);
   NSZoneFree(NULL, a);
   NSZoneFree(NULL, b);
   (void)status;
   return r < 0 ? NSOrderedAscending : r > 0 ? NSOrderedDescending : NSOrderedSame;
}

-(NSComparisonResult)localizedStandardCompare:(NSString *)other {
   if (other == nil) return NSOrderedDescending;
   UErrorCode status = U_ZERO_ERROR;
   UCollator *collator = NSICUCollatorForLocale([[NSLocale currentLocale] localeIdentifier], YES);
   if (collator == NULL)
      return compareWithOptions(self, other, NSCaseInsensitiveSearch | NSNumericSearch, NSMakeRange(0, [self length]));
   unichar *a = NSZoneMalloc(NULL, ([self length] + 1) * sizeof(unichar));
   unichar *b = NSZoneMalloc(NULL, ([other length] + 1) * sizeof(unichar));
   [self getCharacters:a];
   [other getCharacters:b];
   int32_t r = ucol_strcoll(collator, a, (int32_t)[self length], b, (int32_t)[other length]);
   NSZoneFree(NULL, a);
   NSZoneFree(NULL, b);
   (void)status;
   return r < 0 ? NSOrderedAscending : r > 0 ? NSOrderedDescending : NSOrderedSame;
}
-(NSComparisonResult)localizedCaseInsensitiveCompare:(NSString *)other {
   if (other == nil) return NSOrderedDescending;
   UCollator *collator = NSICUCollatorForLocale([[NSLocale currentLocale] localeIdentifier], NO);
   if (collator == NULL)
      return compareWithOptions(self, other, NSCaseInsensitiveSearch, NSMakeRange(0, [self length]));
   /* Case-insensitive localized order: primary + secondary (accents) only. */
   UErrorCode status = U_ZERO_ERROR;
   UColAttributeValue saved = ucol_getStrength(collator);
   ucol_setStrength(collator, UCOL_SECONDARY);
   unichar *a = NSZoneMalloc(NULL, ([self length] + 1) * sizeof(unichar));
   unichar *b = NSZoneMalloc(NULL, ([other length] + 1) * sizeof(unichar));
   [self getCharacters:a];
   [other getCharacters:b];
   int32_t r = ucol_strcoll(collator, a, (int32_t)[self length], b, (int32_t)[other length]);
   NSZoneFree(NULL, a);
   NSZoneFree(NULL, b);
   ucol_setStrength(collator, saved);
   (void)status;
   return r < 0 ? NSOrderedAscending : r > 0 ? NSOrderedDescending : NSOrderedSame;
}

-(NSUInteger)hash {
   NSRange  range={0,[self length]};
   unichar  unicode[NSHashStringLength];

   if(range.length>NSHashStringLength)
    range.length=NSHashStringLength;

   [self getCharacters:unicode range:range];

   return NSStringHashUnicode(unicode,range.length);
}

static inline BOOL isEqualString(NSString *str1,NSString *str2){
   if(str2==nil)
    return NO;
   if(str1==str2)
    return YES;
   else {
    NSUInteger length1=[str1 length],length2=[str2 length];

    if(length1!=length2)
     return NO;
    if(length1==0)
     return YES;
    else {
    unichar  *buffer1 = NSZoneMalloc(NULL, sizeof(unichar) * length1);
    unichar  *buffer2 = NSZoneMalloc(NULL, sizeof(unichar) * length2);

     int      i;

     [str1 getCharacters:buffer1];
     [str2 getCharacters:buffer2];

     for(i=0;i<length1;i++) {
         if(buffer1[i]!=buffer2[i]) {
             NSZoneFree(NULL, buffer1);
             NSZoneFree(NULL, buffer2);
           return NO;
         }
      }
     NSZoneFree(NULL, buffer1);
     NSZoneFree(NULL, buffer2);
     return YES;
    }
   }
}


-(BOOL)isEqual:other {
   if(self==other)
    return YES;

   if(other==nil)
    return NO;

   /* isEqual: can be reached from CF's variadic objc_msgSend dispatch
    * (CFRuntime.c CFTYPE_OBJC_FUNCDISPATCH1), which on arm64 leaves the
    * argument on the stack, so `other` may be no pointer at all.  Nothing
    * below the first page can be an object: reject it before touching it. */
   if((unsigned long)other<4096)
    return NO;

   /* A pure CF instance of a type with no ObjC face (e.g. CFNumber) has a
    * CFRuntimeClass as isa: never message it.  CFGetTypeID is safe for both
    * CF instances and ObjC objects, and _cfTypeID alone does not identify
    * a CFString (a Foundation-only NSString reports kNSCFTypeObject). */
   if(CFGetTypeID((CFTypeRef)other)!=CFStringGetTypeID())
    return NO;

   return isEqualString(self,other);
}


-(BOOL)isEqualToString:(NSString *)other {
   return isEqualString(self,other);
}

-(BOOL)hasPrefix:(NSString *)prefix {
    NSUInteger i,selfLength=[self length], prefixLength=[prefix length];
    unichar  *selfBuf = NSZoneMalloc(NULL, sizeof(unichar) * selfLength);
    unichar  *prefixBuf = NSZoneMalloc(NULL, sizeof(unichar) * prefixLength);
    
    if(prefixLength>selfLength) {
        NSZoneFree(NULL, selfBuf);
        NSZoneFree(NULL, prefixBuf);
        return NO;
    }
    
    [self getCharacters:selfBuf];
    [prefix getCharacters:prefixBuf];
    
    for(i=0;i<prefixLength;i++) {
        if(selfBuf[i]!=prefixBuf[i]) {
            NSZoneFree(NULL, selfBuf);
            NSZoneFree(NULL, prefixBuf);
            
            return NO;
        }
    }
    NSZoneFree(NULL, selfBuf);
    NSZoneFree(NULL, prefixBuf);
    return YES;
}


-(BOOL)hasSuffix:(NSString *)suffix {
    NSUInteger i,selfLength=[self length],suffixLength=[suffix length];
    NSUInteger offset=selfLength-suffixLength;
    unichar  *selfBuf = NSZoneMalloc(NULL, sizeof(unichar) * selfLength);
    unichar  *suffixBuf = NSZoneMalloc(NULL, sizeof(unichar) * suffixLength);
    
    
    [self getCharacters:selfBuf];
    [suffix getCharacters:suffixBuf];
    
    if(suffixLength>selfLength) {
        NSZoneFree(NULL, selfBuf);
        NSZoneFree(NULL, suffixBuf);
        return NO;
    }
    
    for(i=0;i<suffixLength;i++) {
        if(selfBuf[offset+i]!=suffixBuf[i]) {
            NSZoneFree(NULL, selfBuf);
            NSZoneFree(NULL, suffixBuf);
            return NO;
        }
    }
    
    NSZoneFree(NULL, selfBuf);
    NSZoneFree(NULL, suffixBuf);
    return YES;
}

// Knuth-Morris-Pratt string search
static inline void computeNext(NSInteger next[],unichar patbuffer[],NSInteger patlength){
    NSInteger i=0,j=-1;
    
    next[i]=j;
    while(i<patlength){
        while(j>=0 && patbuffer[j]!=patbuffer[i]) {
            j = next[j];
        }
        
        i++;
        j++;
        next[i]=j;
    }
}

static inline NSRange rangeOfPatternNext(unichar *buffer,unichar *patbuffer,NSInteger *next,NSUInteger patlength,NSRange range){
    NSInteger i=range.location,j=0;
    NSInteger end = range.location + range.length;
    
    while (i < end) {
        while (j >= 0 && buffer[i] != patbuffer[j]) {
            j = next[j];
        }
        
        i++;
        j++;
        
        if (j == patlength) {
            return NSMakeRange(i - patlength, patlength);
        }
    }
    
    return NSMakeRange(NSNotFound,0);
}

static inline void reverseString(unichar *buf, NSUInteger len) {
    NSUInteger i;
    NSUInteger half = len / 2;
    for (i = 0; i < half; i++) {
        unichar t = buf[len-1-i];
        buf[len-1-i] = buf[i];
        buf[i] = t;
    }
}

-(NSRange)rangeOfString:(NSString *)string options:(NSStringCompareOptions)options range:(NSRange)range locale:(NSLocale *)locale {
   NSUnimplementedMethod();
   return NSMakeRange(0,0);
}

-(NSRange)rangeOfString:(NSString *)pattern options:(NSStringCompareOptions)options range:(NSRange)range {
    NSUInteger length=[self length];
    NSUInteger patlength=[pattern length];
    NSInteger      next[patlength+1];
    
    if(patlength==0) {
        return NSMakeRange(NSNotFound,0);
    }
    
    if(range.location+range.length>[self length]) {
        [NSException raise:NSRangeException format:@"-[%@ %s] range %d,%d beyond length %d",object_getClass(self),sel_getName(_cmd),range.location,range.length,[self length]];
    }
    
    // it seems that this search is always literal anyway, so the NSLiteralSearch option can be ignored...?
    options &= ~((unsigned)NSLiteralSearch);

    NSFoldBuffer folded = NSFoldSubstring(self, NSMakeRange(0, length), options);
    NSFoldBuffer foldedPattern = NSFoldSubstring(pattern, NSMakeRange(0, patlength), options);
    NSUInteger foldedLength = folded.length;
    NSUInteger foldedPatLength = foldedPattern.length;
    unichar *buffer = folded.chars;
    unichar *patbuffer = foldedPattern.chars;

    if(foldedPatLength==0 || foldedPatLength > foldedLength) {
        NSFoldBufferFree(&folded);
        NSFoldBufferFree(&foldedPattern);
        return NSMakeRange(NSNotFound,0);
    }

    NSUInteger foldedRangeStart = 0, foldedRangeEnd = foldedLength;
    while(foldedRangeStart < foldedLength && folded.startMap[foldedRangeStart] < range.location)
        foldedRangeStart++;
    foldedRangeEnd = foldedRangeStart;
    while(foldedRangeEnd < foldedLength && folded.endMap[foldedRangeEnd] <= NSMaxRange(range))
        foldedRangeEnd++;
    NSRange foldedRange = NSMakeRange(foldedRangeStart, foldedRangeEnd - foldedRangeStart);

    if(options & NSBackwardsSearch) {
        reverseString(buffer, foldedLength);
        reverseString(patbuffer, foldedPatLength);
        foldedRange.location = foldedLength - (foldedRange.location + foldedRange.length);
    }
    
    computeNext(next,patbuffer,foldedPatLength);
    
    NSRange foundRange = rangeOfPatternNext(buffer,patbuffer,next,foldedPatLength,foldedRange);
    if(options & NSAnchoredSearch && foundRange.location != 0) {
        NSFoldBufferFree(&folded);
        NSFoldBufferFree(&foldedPattern);
        return NSMakeRange(NSNotFound,0);
    }
    
    if((options & NSBackwardsSearch) && foundRange.location != NSNotFound) {
        foundRange.location = foldedLength - foundRange.location - foundRange.length;
    }
    NSRange result = NSMakeRange(NSNotFound,0);
    if(foundRange.location != NSNotFound && foundRange.length > 0) {
        NSUInteger start = folded.startMap[foundRange.location];
        NSUInteger end = folded.endMap[foundRange.location + foundRange.length - 1];
        result = NSMakeRange(start, end - start);
    }
    NSFoldBufferFree(&folded);
    NSFoldBufferFree(&foldedPattern);
    return result;
}

-(NSRange)rangeOfString:(NSString *)string options:(NSStringCompareOptions)options {
   NSRange range=NSMakeRange(0,[self length]);

   return [self rangeOfString:string options:options range:range];
}

-(NSRange)rangeOfString:(NSString *)string {
   return [self rangeOfString:string options:0];
}

-(BOOL)containsString:(NSString *)string {
   return [self rangeOfString:string].location!=NSNotFound;
}

-(BOOL)isNSCFConstantString__ {
   return NO;
}

-(NSRange)rangeOfCharacterFromSet:(NSCharacterSet *)set
                          options:(NSStringCompareOptions)options range:(NSRange)range {
    NSRange  result=NSMakeRange(NSNotFound,0);
    
    if (range.length < 1)
        return result;
    
    unichar  *buffer = NSZoneMalloc(NULL, sizeof(unichar) * range.length);
    
    NSUInteger i;
    
    //unused
    //const BOOL isLiteral = (options & NSLiteralSearch) ? YES : NO;
    const BOOL isBackwards = (options & NSBackwardsSearch) ? YES : NO;
    options &= ~((unsigned)NSLiteralSearch);
    options &= ~((unsigned)NSBackwardsSearch);
    
    if(options != 0)
        NSUnimplementedMethod();
    
    [self getCharacters:buffer range:range];
    
    // Cocoa documentation suggests that the returned range's length is always expected to be 1?
    // The backwards search uses this assumption.
    
    if (isBackwards) {
        for(i = range.length; i > 0; i--) {
            if([set characterIsMember:buffer[i-1]]) {
                NSZoneFree(NULL, buffer);
                return NSMakeRange(range.location + (i-1), 1);
            }
        }
    }
    else {
        for(i=0;i<range.length;i++){
            if([set characterIsMember:buffer[i]]){
                NSZoneFree(NULL, buffer);
                return NSMakeRange(range.location+i, 1);
            }
        }
    }
    
    NSZoneFree(NULL, buffer);
    return NSMakeRange(NSNotFound,0);
}

// FIX
-(NSRange)rangeOfCharacterFromSet:(NSCharacterSet *)set
   options:(NSStringCompareOptions)options {
   return [self rangeOfCharacterFromSet:set options:options range:NSMakeRange(0,[self length])];
}

-(NSRange)rangeOfCharacterFromSet:(NSCharacterSet *)set {
   return [self rangeOfCharacterFromSet:set options:0];
}

-(void)getLineStart:(NSUInteger *)startp end:(NSUInteger *)endp contentsEnd:(NSUInteger *)contentsEndp forRange:(NSRange)range {
    NSUInteger start=range.location;
    NSUInteger maxRange = NSMaxRange(range);
    if (maxRange == 0) {
        maxRange = 1;
    }
    NSUInteger end=maxRange - 1;
    NSUInteger contentsEnd=end;
    NSUInteger length=[self length];
    unichar  *buffer = NSZoneMalloc(NULL, sizeof(unichar) * length);
    
    enum {
        scanning,gotR,done
    } state=scanning;
    
    [self getCharacters:buffer];
    
    /*
     U+000D (\r or CR), U+2028 (Unicode line separator), U+000A (\n or LF)
     U+2029 (Unicode paragraph separator), \r\n, in that order (also known as CRLF)
     */
    
    for(;start!=0;start--) {
        unichar check=buffer[start-1];
        
        if(check==0x2028 || check==0x000A || check==0x2029)
            break;
        
        if(check==0x000D && buffer[start]!=0x000A)
            break;
    }
    
    for(;end<length && state!=done;end++){
        unichar check=buffer[end];
        
        if(state==scanning){
            if(check==0x000D){
                contentsEnd=end;
                state=gotR;
            }
            // 0x0085 is undocumented, unicode next line
            else if(check==0x2028 || check==0x000A || check==0x2029 || check==0x0085){
                contentsEnd=end;
                state=done;
            }
        }
        else if(state==gotR){
            if(check!=0x000A){
                end--;
            }
            state=done;
        }
    }
    
    if((end >= length) && (state!=done))
    {
        contentsEnd = end;
    }
    
    if(startp!=NULL)
        *startp=start;
    if(endp!=NULL)
        *endp=end;
    if(contentsEndp!=NULL)
        *contentsEndp=contentsEnd;
    
    NSZoneFree(NULL, buffer);
}

-(NSRange)lineRangeForRange:(NSRange)range {
   NSRange  result;
   NSUInteger start,end;

   [self getLineStart:&start end:&end contentsEnd:NULL forRange:range];
   result.location=start;
   result.length=end-start;

   return result;
}

-(void)getParagraphStart:(NSUInteger *)startp end:(NSUInteger *)endp contentsEnd:(NSUInteger *)contentsEndp forRange:(NSRange)range {
/*
 Documentation does not specify exact getParagraphStart: behavior, only mentioning it is similar to getLineStart:
 The difference is that getParagraphStart: does not delimit on line terminators 0x0085 and 0x2028
 */
    NSUInteger start=range.location;
    NSUInteger maxRange = NSMaxRange(range);
    if (maxRange == 0) {
        maxRange = 1;
    }
    NSUInteger end=maxRange - 1;
    NSUInteger contentsEnd=end;
    NSUInteger length=[self length];
    unichar  *buffer = NSZoneMalloc(NULL, sizeof(unichar) * length);
    
    enum {
        scanning,gotR,done
    } state=scanning;
    
    [self getCharacters:buffer];
    
    for(;start!=0;start--) {
        unichar check=buffer[start-1];
        
        if(check==0x2028 || check==0x000A || check==0x2029)
            break;
        
        if(check==0x000D && buffer[start]!=0x000A)
            break;
    }
    
    for(;end<length && state!=done;end++){
        unichar check=buffer[end];
        
        if(state==scanning){
            if(check==0x000D){
                contentsEnd=end;
                state=gotR;
            }
            else if(check==0x000A || check==0x2029){
                contentsEnd=end;
                state=done;
            }
        }
        else if(state==gotR){
            if(check!=0x000A){
                end--;
            }
            state=done;
        }
    }
    
    if((end >= length) && (state!=done))
    {
        contentsEnd = end;
    }
    
    if(startp!=NULL)
        *startp=start;
    if(endp!=NULL)
        *endp=end;
    if(contentsEndp!=NULL)
        *contentsEndp=contentsEnd;
    
    NSZoneFree(NULL, buffer);
}

-(NSRange)paragraphRangeForRange:(NSRange)range {
   NSRange  result;
   NSUInteger start,end;

   [self getParagraphStart:&start end:&end contentsEnd:NULL forRange:range];
   result.location=start;
   result.length=end-start;

   return result;
}

-(NSString *)substringWithRange:(NSRange)range {
   unichar *unicode;

   if(NSMaxRange(range)>[self length])
    [NSException raise:NSInvalidArgumentException format:@"-[%@ %s] range %d,%d beyond length %d",object_getClass(self),sel_getName(_cmd),range.location,range.length,[self length]];

   if(range.length==0)
    return @"";

   unicode=NSZoneMalloc(NULL, sizeof(unichar)*range.length);

   [self getCharacters:unicode range:range];

   return [[[NSString alloc] initWithCharactersNoCopy:unicode length:range.length freeWhenDone:YES] autorelease];
}

-(NSString *)substringFromIndex:(NSUInteger)location {
   NSRange range={location,[self length]-location};

   if(location>[self length])
    [NSException raise:NSRangeException format:@"-[%@ %s] index %d beyond length %d",object_getClass(self),sel_getName(_cmd),location,[self length]];

   return [self substringWithRange:range];
}

-(NSString *)substringToIndex:(NSUInteger)location {
   NSRange range={0,location};

   if(location==[self length])
    return [[self copy] autorelease];

   if(location>[self length])
    [NSException raise:NSRangeException format:@"-[%@ %s] index %d beyond length %d",object_getClass(self),sel_getName(_cmd),location,[self length]];

   return [self substringWithRange:range];
}

-(BOOL)boolValue {
    NSUInteger i,length=[self length];
    
    if(length==0) {
        return NO;
    }
    unichar  *buffer = NSZoneMalloc(NULL, sizeof(unichar) * length);
    
    [self getCharacters:buffer];
    NSCharacterSet *set=[NSCharacterSet whitespaceCharacterSet];
    
    for(i=0;i<length;i++)
        if(![set characterIsMember:buffer[i]])
            break;
    
    if(i==length) {
        NSZoneFree(NULL, buffer);
        return NO;
    }
    
    if(buffer[i]=='Y' || buffer[i]=='y' || buffer[i]=='T' || buffer[i]=='t') {
        NSZoneFree(NULL, buffer);
        return YES;
    }
    
    if(buffer[i]=='-' || buffer[i]=='+')
        i++;
    
    for(;i<length;i++)
        if(buffer[i]!='0')
            break;
    
    if(i==length) {
        NSZoneFree(NULL, buffer);
        return NO;
    }
    
    if(buffer[i]>='1' && buffer[i]<='9') {
        NSZoneFree(NULL, buffer);
        return YES;
    }
    
    NSZoneFree(NULL, buffer);
    return NO;
}

-(int)intValue {
   long long llvalue=[self longLongValue];

   if(llvalue>INT_MAX)
    llvalue=INT_MAX;
   if(llvalue<INT_MIN)
    llvalue=INT_MIN;

   return llvalue;
}

-(NSInteger)integerValue {
   return [self intValue];
}

-(long long)longLongValue {
    NSUInteger pos,length=[self length];
    int        sign=1,overflow=0;
    long long  value=0;
    
    if(length==0)
        return 0;
    
    unichar  *unicode = NSZoneMalloc(NULL, sizeof(unichar) * length);
    [self getCharacters:unicode];
    
    for(pos=0;pos<length;pos++)
        if(unicode[pos]>' ')
            break;
    
    if(pos>=length){
        NSZoneFree(NULL, unicode);
        return 0;
    }
    
    if(unicode[pos]=='-'){
        sign=-1;
        pos++;
    }
    else if(unicode[pos]=='+'){
        sign=1;
        pos++;
    }
    
    for(;pos<length;pos++){
        int digit;
        
        if(unicode[pos]<'0' || unicode[pos]>'9')
            break;
        digit=unicode[pos]-'0';
        
        if(value > (LLONG_MAX-digit)/10)
            overflow=1;
        else
            value=value*10+digit;
    }
    
    NSZoneFree(NULL, unicode);
    if(overflow)
        return sign<0 ? LLONG_MIN : LLONG_MAX;
    return sign*value;
}

-(float)floatValue {
    return (float)[self doubleValue];
}

-(double)doubleValue {
    NSUInteger pos,length=[self length];
    double   sign=1,value=0;
    
    if(length==0)
        return 0.0;
    
    unichar  *unicode = NSZoneMalloc(NULL, sizeof(unichar) * length);
    
    [self getCharacters:unicode];
    
    // skip any leading whitespaces
    for(pos=0;pos<length;pos++)
        if(unicode[pos]>' ')
            break;
    
    if(pos>=length){
        NSZoneFree(NULL, unicode);
        return 0.0;
    }
    
    if(unicode[pos]=='-'){
        sign=-1;
        pos++;
    }
    else if(unicode[pos]=='+'){
        sign=1;
        pos++;
    }
    
    for(;pos<length;pos++){
        if(unicode[pos]<'0' || unicode[pos]>'9')
            break;
        
        value*=10;
        value+=unicode[pos]-'0';
    }
    
    if(pos<length && unicode[pos]=='.'){
        double multiplier=1;
        
        pos++;
        for(;pos<length;pos++){
            if(unicode[pos]<'0' || unicode[pos]>'9')
                break;
            
            multiplier/=10.0;
            value+=(unicode[pos]-'0')*multiplier;
        }
    }
    // Optional exponent part ([eE]{[+-]}nnnn)
    if (pos<length && (unicode[pos]=='e' || unicode[pos]=='E')) {
        pos++;
        
        double multiplier=1;
        int exponent = 0;
        int exponentSign = 1;
        if (pos<length && unicode[pos]=='-') {
            exponentSign=-1;
            pos++;
        } else if(pos<length && unicode[pos]=='+') {
            exponentSign=1;
            pos++;
        }
        
        for (;pos<length;pos++){
            if(unicode[pos]<'0' || unicode[pos]>'9') {
                break;
            }
            exponent *= 10;
            exponent += (unicode[pos]-'0');
        }
        value *= pow(10., exponent*exponentSign);
    }
    
    NSZoneFree(NULL, unicode);
    
    return sign*value;
}

-(NSString *)lowercaseString {
   NSUInteger length=[self length];
   unichar  *src = NSZoneMalloc(NULL, length*sizeof(unichar));
   /* Full case mappings can expand (I-dot -> i + combining dot). */
   unichar  *dst = NSZoneMalloc(NULL, (length*4+4)*sizeof(unichar));
   NSUInteger outLength;

   [self getCharacters:src];
   outLength=NSUnicodeFullLowercase(src,length,dst);
   NSString *ret=[NSString stringWithCharacters:dst length:outLength];
   NSZoneFree(NULL,src);
   NSZoneFree(NULL,dst);
   return ret;
}

-(NSString *)uppercaseString {
   NSUInteger length=[self length];
   unichar  *src = NSZoneMalloc(NULL, length*sizeof(unichar));
   unichar  *dst = NSZoneMalloc(NULL, (length*4+4)*sizeof(unichar));
   NSUInteger outLength;

   [self getCharacters:src];
   outLength=NSUnicodeFullUppercase(src,length,dst);
   NSString *ret=[NSString stringWithCharacters:dst length:outLength];
   NSZoneFree(NULL,src);
   NSZoneFree(NULL,dst);
   return ret;
}

-(NSString *)capitalizedString {
   NSUInteger length=[self length];
   unichar  *unicode = NSZoneMalloc(NULL, (length)*sizeof(unichar));
   unichar  *titled = NSZoneMalloc(NULL, (length*4+4)*sizeof(unichar));
   UErrorCode status = U_ZERO_ERROR;
   int32_t titledLength;

   [self getCharacters:unicode];
   titledLength = u_strToTitle((UChar *)titled, (int32_t)(length*4+4),
                               (const UChar *)unicode, (int32_t)length,
                               NULL, NULL, &status);
   NSString *ret;
   if (U_SUCCESS(status) && titledLength >= 0)
      ret = [NSString stringWithCharacters:titled length:(NSUInteger)titledLength];
   else {
      NSUnicodeToCapitalized(unicode,length);
      ret = [NSString stringWithCharacters:unicode length:length];
   }
   NSZoneFree(NULL, unicode);
   NSZoneFree(NULL, titled);
   return ret;
}

-(NSString *)stringByAppendingFormat:(NSString *)format,... {
   NSString *append,*result;
   va_list   list;

   va_start(list,format);

   append=[[NSString allocWithZone:NULL] initWithFormat:format arguments:list];
   result=[self stringByAppendingString:append];
   [append release];
   va_end(list);

   return result;
}

-(NSString *)stringByAppendingString:(NSString *)other {
   NSUInteger selfLength=[self length];
   NSUInteger otherLength=[other length];
   NSUInteger totalLength=selfLength+otherLength;
   unichar    *unicode=NSZoneMalloc(NULL,sizeof(unichar)*totalLength);

   [self getCharacters:unicode];
   [other getCharacters:unicode+selfLength];

   return [[[NSString alloc] initWithCharactersNoCopy:unicode length:totalLength freeWhenDone:YES] autorelease];
}

-(NSArray *)componentsSeparatedByString:(NSString *)pattern {
    NSMutableArray *result=[NSMutableArray array];
    NSUInteger        length=[self length];
    unichar        *buffer;
    unichar        *patbuffer;
    NSUInteger        patlength=[pattern length];
    NSInteger             next[patlength+1];
    NSRange         search=NSMakeRange(0,length),where;
    
    if (length == 0) {
        [result addObject:self];
        return result;
    }
    
    buffer=NSZoneMalloc(NULL,sizeof(unichar)*length);
    patbuffer=NSZoneMalloc(NULL,sizeof(unichar)*patlength+1);
    
    [self getCharacters:buffer];
    [pattern getCharacters:patbuffer];
    
    computeNext(next,patbuffer,patlength);
    
    do {
        where=rangeOfPatternNext(buffer,patbuffer,next,patlength,search);
        
        if(where.length>0){
            NSString *piece=[self substringWithRange:NSMakeRange(search.location,where.location-search.location)];
            
            [result addObject:piece];
            search.location=where.location+where.length;
            search.length=length-search.location;
        }
    }while(where.length>0);
    
    NSZoneFree(NULL,buffer);
    NSZoneFree(NULL,patbuffer);
    
    [result addObject:[self substringWithRange:search]];
    
    return result;
}

- (NSArray *) componentsSeparatedByCharactersInSet:(NSCharacterSet *)set
{
       NSAutoreleasePool * pool = [NSAutoreleasePool new];
       NSMutableArray * result = [NSMutableArray array];
       NSScanner * scanner = [NSScanner scannerWithString:self];
       NSString * chunk = nil;
       NSString * sepScan;
       BOOL found, sepFound;
       [scanner setCharactersToBeSkipped: nil];
       sepFound = [scanner scanCharactersFromSet: set intoString:&sepScan]; // skip any preceding separators
       if(sepFound)
               { // if initial separator(s), start with empty component(s)
               NSInteger sepCount = [sepScan length];
               while(sepCount--)
                       {
                       [result addObject:@""];
                       }
               }

       while((found = [scanner scanUpToCharactersFromSet: set intoString:&chunk]))
               {
               [result addObject:chunk];
               sepFound = [scanner scanCharactersFromSet: set intoString:&sepScan];
               if(sepFound)
                       {
                       NSInteger sepCount = [sepScan length]-1;
                       while(sepCount--)
                               {
                               [result addObject:@""];
                               }
                       }
               }
       if(sepFound)
               { // if final separator, end with empty component
               [result addObject: @""];
               }
       result = [result copy];
       [pool release];
       result = [result autorelease];
       return result;
}

-(NSString *)commonPrefixWithString:(NSString *)other options:(NSStringCompareOptions)options {
   NSUInteger length=[self length], otherLength=[other length];
   NSUInteger limit=length < otherLength ? length : otherLength, i=0;
   BOOL caseInsensitive=(options & NSCaseInsensitiveSearch)!=0;

   for (; i < limit; i++) {
      unichar a=[self characterAtIndex:i];
      unichar b=[other characterAtIndex:i];
      if (a == b)
         continue;
      if (caseInsensitive) {
         NSString *sa=[[NSString stringWithCharacters:&a length:1] lowercaseString];
         NSString *sb=[[NSString stringWithCharacters:&b length:1] lowercaseString];
         if ([sa isEqualToString:sb])
            continue;
      }
      break;
   }
   return [self substringToIndex:i];
}

-(NSString *)stringByPaddingToLength:(NSUInteger)length withString:(NSString *)padding startingAtIndex:(NSUInteger)index {
   NSUInteger selfLen=[self length];
   if (length <= selfLen) return [self substringToIndex:length];
   if ([padding length] == 0) return self;
   NSMutableString *result=[[self mutableCopy] autorelease];
   NSUInteger padLen=[padding length];
   NSUInteger at=index % padLen;
   while ([result length] < length) {
      unichar c=[padding characterAtIndex:at];
      [result appendString:[NSString stringWithCharacters:&c length:1]];
      if (++at >= padLen) at=0;
   }
   return result;
}

-(NSString *)stringByReplacingCharactersInRange:(NSRange)range withString:(NSString *)substitute {
   NSString *first=[self substringToIndex:range.location];
   NSString *last=[self substringFromIndex:NSMaxRange(range)];

   return [[first stringByAppendingString:substitute] stringByAppendingString:last];
}

-(NSString *)stringByReplacingOccurrencesOfString:(NSString *)original withString:(NSString *)substitute {
	NSMutableString* s=[self mutableCopy];
	[s replaceOccurrencesOfString:original withString:substitute options:0 range:NSMakeRange(0, [s length])];

   NSMutableString *ret=[[s copy] autorelease];
   [s release];
	return ret;
}

-(NSString *)stringByReplacingOccurrencesOfString:(NSString *)original withString:(NSString *)substitute options:(NSStringCompareOptions)options range:(NSRange)range {
	NSMutableString* s=[self mutableCopy];
	[s replaceOccurrencesOfString:original withString:substitute options:options range:range];

   NSMutableString *ret=[[s copy] autorelease];
   [s release];
	return ret;
}

-(NSString *)stringByFoldingWithOptions:(NSStringCompareOptions)options locale:(NSLocale *)locale {
   if ((options & (NSCaseInsensitiveSearch|NSDiacriticInsensitiveSearch|NSWidthInsensitiveSearch)) == 0)
      return [[self copy] autorelease];
   NSFoldBuffer folded = NSFoldSubstringWithLocale(self, NSMakeRange(0, [self length]), options, locale, YES);
   NSString *result = [NSString stringWithCharacters:folded.chars length:folded.length];
   NSFoldBufferFree(&folded);
   return result;
}

/* Per-thread ICU UBreakIterator pool (eliminates O(N^2) ubrk_open/ubrk_close
 * churn in rangeOfComposedCharacterSequenceAtIndex: and substring enumeration). */
typedef struct {
   UBreakIterator *iter[4]; /* 0:CHAR, 1:WORD, 2:LINE, 3:SENTENCE */
} NSICUBreakPool;

static pthread_key_t sBreakPoolKey;
static pthread_once_t sBreakPoolOnce = PTHREAD_ONCE_INIT;

static void NSICUBreakPoolDestroy(void *ptr) {
   NSICUBreakPool *pool = (NSICUBreakPool *)ptr;
   if (!pool) return;
   for (int i = 0; i < 4; i++) {
      if (pool->iter[i]) ubrk_close(pool->iter[i]);
   }
   free(pool);
}

static void NSICUBreakPoolInitKey(void) {
   pthread_key_create(&sBreakPoolKey, NSICUBreakPoolDestroy);
}

static UBreakIterator *NSICUBreakIteratorForType(UBreakIteratorType type, const unichar *chars, NSUInteger length) {
   int slot = 0;
   switch (type) {
      case UBRK_CHARACTER: slot = 0; break;
      case UBRK_WORD:      slot = 1; break;
      case UBRK_LINE:      slot = 2; break;
      case UBRK_SENTENCE:  slot = 3; break;
      default: return NULL;
   }
   pthread_once(&sBreakPoolOnce, NSICUBreakPoolInitKey);
   NSICUBreakPool *pool = (NSICUBreakPool *)pthread_getspecific(sBreakPoolKey);
   if (!pool) {
      pool = (NSICUBreakPool *)calloc(1, sizeof(NSICUBreakPool));
      if (!pool) return NULL;
      pthread_setspecific(sBreakPoolKey, pool);
   }
   UErrorCode status = U_ZERO_ERROR;
   if (!pool->iter[slot]) {
      pool->iter[slot] = ubrk_open(type, "", NULL, 0, &status);
      if (U_FAILURE(status)) {
         pool->iter[slot] = NULL;
         return NULL;
      }
   }
   status = U_ZERO_ERROR;
   ubrk_setText(pool->iter[slot], (const UChar *)chars, (int32_t)length, &status);
   if (U_FAILURE(status))
      return NULL;
   return pool->iter[slot];
}

static NSRange NSComposedCharacterRange(NSString *self, NSUInteger index, NSRange range, BOOL forRange) {
   NSUInteger length = [self length];
   if (index >= length)
      return NSMakeRange(length, 0);
   unichar stackBuf[256];
   unichar *chars = (length <= 256) ? stackBuf : NSZoneMalloc(NULL, length * sizeof(unichar));
   [self getCharacters:chars];
   UBreakIterator *iterator = NSICUBreakIteratorForType(UBRK_CHARACTER, chars, length);
   NSRange result = NSMakeRange(index, 0);
   if (iterator != NULL) {
      int32_t start = ubrk_isBoundary(iterator, (int32_t)index) ?
         (int32_t)index : ubrk_preceding(iterator, (int32_t)index + 1);
      int32_t end = ubrk_following(iterator, (int32_t)index);
      if (forRange && range.length > 0) {
         start = ubrk_preceding(iterator, (int32_t)range.location + 1);
         end = ubrk_following(iterator, (int32_t)NSMaxRange(range) - 1);
      }
      if (start >= 0 && end > start)
         result = NSMakeRange((NSUInteger)start, (NSUInteger)(end - start));
   }
   if (chars != stackBuf)
      NSZoneFree(NULL, chars);
   return result;
}

-(NSRange)rangeOfComposedCharacterSequenceAtIndex:(NSUInteger)index {
   return NSComposedCharacterRange(self, index, NSMakeRange(index, 0), NO);
}

-(NSRange)rangeOfComposedCharacterSequencesForRange:(NSRange)range {
   return NSComposedCharacterRange(self, range.location, range, YES);
}

enum {
   kNSEnumByLines = 0,
   kNSEnumByParagraphs = 1,
   kNSEnumByComposedCharacterSequences = 2,
   kNSEnumByWords = 3,
   kNSEnumBySentences = 4,
   kNSEnumReverse = (1UL << 8),
   kNSEnumSubstringNotRequired = (1UL << 9),
   kNSEnumLocalized = (1UL << 10)
};

-(void)enumerateSubstringsInRange:(NSRange)range options:(NSUInteger)opts usingBlock:(void (^)(NSString *substring, NSRange substringRange, NSRange enclosingRange, BOOL *stop))block {
   if (!block) return;
   NSUInteger totalLen = [self length];
   if (NSMaxRange(range) > totalLen)
      [NSException raise:NSRangeException format:@"-[%@ %s] range {%lu, %lu} beyond length %lu", object_getClass(self), sel_getName(_cmd), (unsigned long)range.location, (unsigned long)range.length, (unsigned long)totalLen];
   if (range.length == 0)
      return;

   NSUInteger unit = opts & 0xFF;
   BOOL reverse = (opts & kNSEnumReverse) != 0;
   BOOL skipSub = (opts & kNSEnumSubstringNotRequired) != 0;
   BOOL stop = NO;

   if (unit == kNSEnumByLines || unit == kNSEnumByParagraphs) {
      NSUInteger cap = 32, count = 0;
      NSRange *subRanges = (NSRange *)malloc(cap * sizeof(NSRange));
      NSRange *encRanges = (NSRange *)malloc(cap * sizeof(NSRange));
      NSUInteger pos = range.location;
      NSUInteger endLimit = NSMaxRange(range);
      while (pos < endLimit) {
         NSUInteger s = 0, e = 0, ce = 0;
         if (unit == kNSEnumByLines)
            [self getLineStart:&s end:&e contentsEnd:&ce forRange:NSMakeRange(pos, 1)];
         else
            [self getParagraphStart:&s end:&e contentsEnd:&ce forRange:NSMakeRange(pos, 1)];
         if (s < range.location) s = range.location;
         if (e > endLimit) e = endLimit;
         if (ce > endLimit) ce = endLimit;
         if (ce < s) ce = s;
         if (count == cap) {
            cap *= 2;
            subRanges = (NSRange *)realloc(subRanges, cap * sizeof(NSRange));
            encRanges = (NSRange *)realloc(encRanges, cap * sizeof(NSRange));
         }
         subRanges[count] = NSMakeRange(s, ce - s);
         encRanges[count] = NSMakeRange(s, e - s);
         count++;
         if (e <= pos) break;
         pos = e;
      }
      if (reverse) {
         for (NSUInteger idx = count; idx > 0 && !stop; idx--) {
            NSRange sr = subRanges[idx - 1];
            NSRange er = encRanges[idx - 1];
            NSString *sub = skipSub ? nil : [self substringWithRange:sr];
            block(sub, sr, er, &stop);
         }
      } else {
         for (NSUInteger idx = 0; idx < count && !stop; idx++) {
            NSRange sr = subRanges[idx];
            NSRange er = encRanges[idx];
            NSString *sub = skipSub ? nil : [self substringWithRange:sr];
            block(sub, sr, er, &stop);
         }
      }
      free(subRanges);
      free(encRanges);
      return;
   }

   UBreakIteratorType brkType = UBRK_CHARACTER;
   if (unit == kNSEnumByWords) brkType = UBRK_WORD;
   else if (unit == kNSEnumBySentences) brkType = UBRK_SENTENCE;
   else brkType = UBRK_CHARACTER;

   unichar stackBuf[256];
   unichar *chars = (range.length <= 256) ? stackBuf : NSZoneMalloc(NULL, range.length * sizeof(unichar));
   [self getCharacters:chars range:range];

   UBreakIterator *it = NSICUBreakIteratorForType(brkType, chars, range.length);
   NSUInteger cap = 32, count = 0;
   NSRange *subRanges = (NSRange *)malloc(cap * sizeof(NSRange));
   NSRange *encRanges = (NSRange *)malloc(cap * sizeof(NSRange));

   if (it != NULL) {
      int32_t prev = ubrk_first(it);
      int32_t next = ubrk_next(it);
      while (next != UBRK_DONE) {
         BOOL keep = YES;
         if (brkType == UBRK_WORD) {
            int32_t rule = ubrk_getRuleStatus(it);
            if (rule == UBRK_WORD_NONE) keep = NO;
         }
         if (keep && next > prev) {
            if (count == cap) {
               cap *= 2;
               subRanges = (NSRange *)realloc(subRanges, cap * sizeof(NSRange));
               encRanges = (NSRange *)realloc(encRanges, cap * sizeof(NSRange));
            }
            NSRange r = NSMakeRange(range.location + (NSUInteger)prev, (NSUInteger)(next - prev));
            subRanges[count] = r;
            encRanges[count] = r;
            count++;
         }
         prev = next;
         next = ubrk_next(it);
      }
   }

   if (chars != stackBuf)
      NSZoneFree(NULL, chars);

   if (reverse) {
      for (NSUInteger idx = count; idx > 0 && !stop; idx--) {
         NSRange sr = subRanges[idx - 1];
         NSRange er = encRanges[idx - 1];
         NSString *sub = skipSub ? nil : [self substringWithRange:sr];
         block(sub, sr, er, &stop);
      }
   } else {
      for (NSUInteger idx = 0; idx < count && !stop; idx++) {
         NSRange sr = subRanges[idx];
         NSRange er = encRanges[idx];
         NSString *sub = skipSub ? nil : [self substringWithRange:sr];
         block(sub, sr, er, &stop);
      }
   }
   free(subRanges);
   free(encRanges);
}

typedef enum {
   NSNormalizationNFC,
   NSNormalizationNFD,
   NSNormalizationNFKC,
   NSNormalizationNFKD
} NSNormalizationForm2;

static NSString *NSNormalizedString(NSString *self, NSNormalizationForm2 form) {
   UErrorCode status = U_ZERO_ERROR;
   const UNormalizer2 *normalizer;

   switch (form) {
      case NSNormalizationNFC: normalizer = unorm2_getNFCInstance(&status); break;
      case NSNormalizationNFD: normalizer = unorm2_getNFDInstance(&status); break;
      case NSNormalizationNFKC: normalizer = unorm2_getNFKCInstance(&status); break;
      default: normalizer = unorm2_getNFKDInstance(&status); break;
   }
   if (U_FAILURE(status))
      return nil;

   NSUInteger length = [self length];
   if (length == 0)
      return @"";

   unichar *chars = NSZoneMalloc(NULL, length * sizeof(unichar));
   [self getCharacters:chars];
   int32_t needed = unorm2_normalize(normalizer, chars, (int32_t)length, NULL, 0, &status);
   if (status != U_BUFFER_OVERFLOW_ERROR && U_FAILURE(status)) {
      NSZoneFree(NULL, chars);
      return nil;
   }
   status = U_ZERO_ERROR;
   unichar *resultChars = NSZoneMalloc(NULL, (needed + 1) * sizeof(unichar));
   int32_t used = unorm2_normalize(normalizer, chars, (int32_t)length, resultChars, needed + 1, &status);
   NSString *result = nil;
   if (U_SUCCESS(status))
      result = [NSString stringWithCharacters:resultChars length:used];
   NSZoneFree(NULL, resultChars);
   NSZoneFree(NULL, chars);
   return result;
}

-(NSString *)precomposedStringWithCanonicalMapping {
   return NSNormalizedString(self, NSNormalizationNFC);
}

-(NSString *)decomposedStringWithCanonicalMapping {
   return NSNormalizedString(self, NSNormalizationNFD);
}

-(NSString *)precomposedStringWithCompatibilityMapping {
   return NSNormalizedString(self, NSNormalizationNFKC);
}

-(NSString *)decomposedStringWithCompatibilityMapping {
   return NSNormalizedString(self, NSNormalizationNFKD);
}

-(NSString *)description {
   return self;
}

-propertyList {
   return [NSPropertyListReader propertyListFromString:self];
}

-(NSDictionary *)propertyListFromStringsFileFormat {
   return NSDictionaryFromStringsFormatString(self);
}

-(BOOL)writeToFile:(NSString *)path atomically:(BOOL)atomically {
   NSData *data=[self dataUsingEncoding:[NSString defaultCStringEncoding]];
   return [data writeToFile:path atomically:atomically];
}

-(BOOL)writeToFile:(NSString *)path atomically:(BOOL)atomically encoding:(NSStringEncoding)encoding error:(NSError **)error {
   NSData *data=[self dataUsingEncoding:encoding];
   NSUInteger options=0;
   if (atomically) options=NSAtomicWrite;
   return [data writeToFile:path options:options error:error];
}

-(BOOL)writeToURL:(NSURL *)url atomically:(BOOL)atomically encoding:(NSStringEncoding)encoding error:(NSError **)error {
   NSData *data=[self dataUsingEncoding:encoding];
   NSUInteger options=0;
   if (atomically) options=NSAtomicWrite;
   return [data writeToURL:url options:options error:error];
}

-(NSStringEncoding)fastestEncoding {
   NSUnimplementedMethod();
   return 0;
}

-(NSStringEncoding)smallestEncoding {
   NSUnimplementedMethod();
   return 0;
}

-(BOOL)canBeConvertedToEncoding:(NSStringEncoding)encoding {
   return ([self dataUsingEncoding:encoding]!=nil)?YES:NO;
}

-(NSUInteger)lengthOfBytesUsingEncoding:(NSStringEncoding)encoding {
    switch (encoding) {
        case NSUnicodeStringEncoding:
        case NSUTF16BigEndianStringEncoding:
        case NSUTF16LittleEndianStringEncoding:
            return [self length]*sizeof(unichar);
        default:
            return [[self dataUsingEncoding:encoding] length];
    }
}

-(NSUInteger)maximumLengthOfBytesUsingEncoding:(NSStringEncoding)encoding {
   NSUInteger length=[self length];
   switch (encoding) {
      case NSUTF8StringEncoding:
         return length*3;
      case NSUnicodeStringEncoding:
      case NSUTF16BigEndianStringEncoding:
      case NSUTF16LittleEndianStringEncoding:
         return length*sizeof(unichar);
      case NSASCIIStringEncoding:
      case NSISOLatin1StringEncoding:
      case NSISOLatin2StringEncoding:
      case NSMacOSRomanStringEncoding:
      case NSNEXTSTEPStringEncoding:
      case NSWindowsCP1250StringEncoding:
      case NSWindowsCP1251StringEncoding:
      case NSWindowsCP1252StringEncoding:
      case NSWindowsCP1253StringEncoding:
      case NSWindowsCP1254StringEncoding:
         return length;
      default:
         return [self lengthOfBytesUsingEncoding:encoding];
   }
}

// FIX, not complete
-(NSData *)dataUsingEncoding:(NSStringEncoding)encoding allowLossyConversion:(BOOL)lossy {
   NSZone  *zone=[self zone];
   NSUInteger length=[self length];
   unichar  *buffer = NSZoneMalloc(NULL, (1+length)*sizeof(unichar));
   unichar  *unicode=buffer+1;
   NSUInteger byteLength=0;
   char    *bytes=NULL;

   [self getCharacters:unicode];
    if(encoding == NSUnicodeStringEncoding)
    {
        buffer[0]=0xFEFF;
        NSData* result = [NSData dataWithBytes:buffer length:(1+length)*sizeof(unichar)];
        NSZoneFree(NULL, buffer);
        return result;
    }
    else {
        bytes=NSString_unicodeToAnyCString(encoding,unicode,length,lossy,&byteLength,zone,NO);
    }
    if(bytes==NULL) {
       NSZoneFree(NULL, buffer);
      return nil;
    }

    NSData* result =  [NSData dataWithBytesNoCopy:bytes length:byteLength];
    NSZoneFree(NULL, buffer);
    return result;
}

-(NSData *)dataUsingEncoding:(NSStringEncoding)encoding {
   return [self dataUsingEncoding:encoding allowLossyConversion:NO];
}


- (BOOL)getBytes:(void *)buffer maxLength:(NSUInteger)maxLength usedLength:(NSUInteger *)usedLength encoding:(NSStringEncoding)encoding options:(NSStringEncodingConversionOptions)options range:(NSRange)range remainingRange:(NSRange *)remainingRange
{
    unichar *unibuffer = NSZoneMalloc(NULL, (1 + range.length) * sizeof(unichar));
    char *bytes = NULL;
    NSUInteger byteLength = 0;

    [self getCharacters:unibuffer range:range];

    bytes = NSString_unicodeToAnyCString(encoding, unibuffer, range.length, options & NSStringEncodingConversionAllowLossy ? YES : NO, &byteLength, [self zone], NO);
    if (bytes == NULL) {
        NSZoneFree(NULL, unibuffer);
        return NO;
    }

    if (usedLength != NULL) {
        *usedLength = maxLength < byteLength ? maxLength : byteLength;
    }
    if (remainingRange != NULL) {
        remainingRange->length = 0;
        if (maxLength < byteLength) {
            remainingRange->length = byteLength - maxLength;
        }
        remainingRange->location = range.location + range.length - remainingRange->length;
    }

    memcpy(buffer, bytes, maxLength < byteLength ? maxLength : byteLength);
    NSZoneFree(NULL, unibuffer);
    NSZoneFree(NULL, bytes);

    return YES;
}


- (const char *)UTF8String
{
    NSZone *zone = [self zone];
    NSUInteger length = [self length];
    unichar *buffer = NSZoneMalloc(NULL, (1 + length) * sizeof(unichar));
    NSUInteger byteLength = 0;
    char *bytes = NULL;

    [self getCharacters:buffer];
    bytes = NSString_unicodeToAnyCString(NSUTF8StringEncoding, buffer, length, NO, &byteLength, zone, YES);
    if (bytes == NULL) {
        NSZoneFree(NULL, buffer);
        return NULL;
    }

    // FIXME obviously the char* shall be handled by the autorelease pool or garbage collector
    //       that's bad design
    NSData* result = [NSData dataWithBytesNoCopy:bytes length:byteLength];
    NSZoneFree(NULL, buffer);
    return [result bytes];
}

-(NSString *)stringByReplacingPercentEscapesUsingEncoding:(NSStringEncoding)encoding {
	// Note : this is supposed to return nil if the escaped char don't make a valid string
	// for the encoding - this is not checked
	enum {
		STATE_NORMAL,
		STATE_PERCENT,
		STATE_HEX1,
	} state=STATE_NORMAL;
	
    // TODO : this is only really working for 8-bits encoding, but we usually want UTF-8 here
	NSString *string = nil;
	NSData  *data = [self dataUsingEncoding: encoding];
	if (data) {
		NSUInteger length = [data length], resultLength = 0;
		const unsigned char* buffer = [data bytes];
		unsigned char firstCharacter=0,firstNibble=0;
		unsigned char *result = NSZoneMalloc(NULL,sizeof(unsigned char)*length); // We can't grow
        if (result == NULL) {
            NSLog(@"%@: failed to allocate buffer of size %d", NSStringFromSelector(_cmd), length);
        } else {
            
            for(NSUInteger i=0;i<length;i++){
                unsigned char check=buffer[i];
                switch(state){
                    case STATE_NORMAL:
                        if(check=='%')
                            state=STATE_PERCENT;
                        else
                            result[resultLength++]=check;
                        break;
                        
                    case STATE_PERCENT:
                        state=STATE_HEX1;
                        if(check>='0' && check<='9'){
                            firstCharacter=check;
                            firstNibble=(firstCharacter-'0');
                        }
                        else if(check>='a' && check<='f'){
                            firstCharacter=check;
                            firstNibble=(firstCharacter-'a')+10;
                        }
                        else if(check>='A' && check<='F'){
                            firstCharacter=check;
                            firstNibble=(firstCharacter-'A')+10;
                        }
                        else {
                            result[resultLength++]='%';
                            result[resultLength++]=check;
                            state=STATE_NORMAL;
                        }
                        break;
                        
                    case STATE_HEX1:
                        if(check>='0' && check<='9')
                            result[resultLength++]=firstNibble*16+check-'0';
                        else if(check>='a' && check<='f')
                            result[resultLength++]=firstNibble*16+(check-'a')+10;
                        else if(check>='A' && check<='F')
                            result[resultLength++]=firstNibble*16+(check-'A')+10;
                        else {
                            result[resultLength++]='%';
                            result[resultLength++]=firstCharacter;
                            result[resultLength++]=check;
                        }
                        state=STATE_NORMAL;
                        break;
                }
            }
            string = [[[NSString alloc] initWithBytes:result length:resultLength encoding:encoding] autorelease];
            NSZoneFree(NULL,result);
        }
	}
	return string;
}

static int percentHexDigit(unsigned char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

-(NSString *)stringByRemovingPercentEncoding {
    NSData *data = [self dataUsingEncoding: NSUTF8StringEncoding];
    if (data == nil)
        return nil;
    NSUInteger length = [data length];
    const unsigned char *bytes = [data bytes];
    unsigned char *decoded = NSZoneMalloc(NULL, length + 1);
    if (decoded == NULL)
        return nil;
    NSUInteger decodedLength = 0;
    BOOL valid = YES;
    for (NSUInteger i = 0; i < length; i++) {
        unsigned char check = bytes[i];
        int high, low;
        if (check != '%') {
            decoded[decodedLength++] = check;
            continue;
        }
        if (i + 2 >= length) {
            valid = NO;
            break;
        }
        high = percentHexDigit(bytes[i + 1]);
        low = percentHexDigit(bytes[i + 2]);
        if (high < 0 || low < 0) {
            valid = NO;
            break;
        }
        decoded[decodedLength++] = (unsigned char)(high * 16 + low);
        i += 2;
    }
    NSString *string = nil;
    if (valid)
        string = [[[NSString alloc] initWithBytes: decoded length: decodedLength
                                    encoding: NSUTF8StringEncoding] autorelease];
    NSZoneFree(NULL, decoded);
    return string;
}

-(NSString *)stringByAddingPercentEscapesUsingEncoding:(NSStringEncoding)encoding {
    const char *hex="0123456789ABCDEF";
    
    // TODO : this is only really working for 8-bits encoding, but we usually want UTF-8 here
    NSString *string = nil;
    NSData  *data = [self dataUsingEncoding: encoding];
    if (data) {
        NSUInteger length = [data length], resultLength = 0;
        const unsigned char* buffer = [data bytes];
        unsigned char result[length*3];
        
        for(NSUInteger i=0;i<length;i++){
            char code=buffer[i];
            
            if((code<=0x20) || (code==0x22) || (code==0x23) || (code==0x25) || (code==0x3C) ||
               (code==0x3E) || (code==0x5B) || (code==0x5C) || (code==0x5D) || (code==0x5E) ||
               (code==0x60) || (code==0x7B) || (code==0x7C) || (code==0x7D) || (code&0x80)) {
                result[resultLength++]='%';
                result[resultLength++]=hex[(code>>4)&0xF];
                result[resultLength++]=hex[code&0xF];
            }
            else {
                result[resultLength++]=code;
            }
        }
        string = [[[NSString alloc] initWithBytes:result length:resultLength encoding:NSASCIIStringEncoding] autorelease];
    }
    return string;
}

-(NSString *)stringByAddingPercentEncodingWithAllowedCharacters:(NSCharacterSet *)allowedCharacters {
    static const char hex[]="0123456789ABCDEF";
    NSData *utf8=[self dataUsingEncoding:NSUTF8StringEncoding];
    const unsigned char *bytes=[utf8 bytes];
    NSUInteger i,length=[utf8 length];
    NSMutableData *result=[NSMutableData dataWithCapacity:length];

    for(i=0;i<length;i++){
        unsigned char code=bytes[i];

        if(code<0x80 && [allowedCharacters characterIsMember:(unichar)code]){
            [result appendBytes:&code length:1];
        }
        else {
            char escaped[3];
            escaped[0]='%';
            escaped[1]=hex[(code>>4)&0xF];
            escaped[2]=hex[code&0xF];
            [result appendBytes:escaped length:3];
        }
    }
    return [[[NSString alloc] initWithBytes:[result bytes] length:[result length] encoding:NSASCIIStringEncoding] autorelease];
}

-(void)enumerateLinesUsingBlock:(void (^)(NSString *line, BOOL *stop))block {
    NSUInteger length=[self length];
    NSUInteger start=0,i;
    BOOL stop=NO;

    if(length==0)
        return;

    for(i=0;i<length && !stop;i++){
        unichar code=[self characterAtIndex:i];
        BOOL separator=(code=='\n' || code=='\r' || code==0x2028 || code==0x2029 || code==0x0085);

        if(separator){
            block([self substringWithRange:NSMakeRange(start,i-start)],&stop);
            if(code=='\r' && i+1<length && [self characterAtIndex:i+1]=='\n')
                i++;
            start=i+1;
        }
    }
    if(start<length && !stop)
        block([self substringWithRange:NSMakeRange(start,length-start)],&stop);
}

-(NSString *)stringByTrimmingCharactersInSet:(NSCharacterSet *)set {
   NSUInteger length=[self length];
   NSUInteger location=0;
   unichar  *buffer = NSZoneMalloc(NULL,length*sizeof(unichar));

   [self getCharacters:buffer];
   for(;location<length;location++)
    if(![set characterIsMember:buffer[location]])
     break;

   while(length>location) {
    if(![set characterIsMember:buffer[length-1]])
     break;

    length--;
   }
   NSZoneFree(NULL, buffer);

   return [self substringWithRange:NSMakeRange(location,length-location)];
}


- (const char *)cStringUsingEncoding:(NSStringEncoding)encoding
{
    NSUInteger length = [self length];
    unichar *buffer = NSZoneMalloc(NULL, length * sizeof(unichar));
    NSUInteger resultLength;

    [self getCharacters:buffer];
    char *cstr = NSString_unicodeToAnyCString(encoding, buffer, length, NO, &resultLength, NULL, YES);

    NSZoneFree(NULL, buffer);
    
    if (cstr) {
        // FIXME obviously the char* should be handled by the autorelease pool or garbage collector
        //       that's bad design
        //NSData *data=
        NSData *data= [NSData dataWithBytesNoCopy:cstr length:resultLength freeWhenDone:YES];
        return cstr;
    }
    else {
        return NULL;
    }
}

-(BOOL)getCString:(char *)cString maxLength:(NSUInteger)maxLength encoding:(NSStringEncoding)encoding {
    NSRange range={0,[self length]};    
    unichar  *unicode = NSZoneMalloc(NULL,range.length*sizeof(unichar));
    NSUInteger location;
    [self getCharacters:unicode range:range];
    if (NSGetAnyCStringWithMaxLength(encoding, unicode,range.length,&range.location,cString,maxLength, NO) == NSNotFound) {
        NSZoneFree(NULL, unicode);
        return NO;
    }
    NSZoneFree(NULL, unicode);
    return YES;
}


+(NSStringEncoding)defaultCStringEncoding {
   return defaultEncoding();
}

-(void)getCString:(char *)cString maxLength:(NSUInteger)maxLength range:(NSRange)range remainingRange:(NSRange *)leftoverRange {
   unichar  *unicode = NSZoneMalloc(NULL,range.length*sizeof(unichar));
   NSUInteger location;

   [self getCharacters:unicode range:range];

   if (NSGetCStringWithMaxLength(unicode,range.length,&location,cString,maxLength+1, NO) == NSNotFound) {
       NSZoneFree(NULL, unicode);
       
       [NSException raise:NSCharacterConversionException format:@"Can't get cString from Unicode string"];
   }
    
   NSZoneFree(NULL, unicode);

   if(leftoverRange!=NULL){
    leftoverRange->location=range.location+location;
    leftoverRange->length=range.length-location;
   }
}

-(void)getCString:(char *)cString maxLength:(NSUInteger)maxLength {
   NSRange range={0,[self length]};
   [self getCString:cString maxLength:maxLength+1 range:range remainingRange:NULL];
}

-(void)getCString:(char *)cString {
   NSInteger  length=[self length];
   NSUInteger location;
   unichar  *unicode = NSZoneMalloc(NULL,length*sizeof(unichar));

   [self getCharacters:unicode];

   if (NSGetCStringWithMaxLength(unicode,length,&location,cString,NSMaximumStringLength+1, NO) == NSNotFound) {
       NSZoneFree(NULL, unicode);
       
       [NSException raise:NSCharacterConversionException format:@"Can't get cString from Unicode string"];
   }
   NSZoneFree(NULL, unicode);
}

-(NSUInteger)cStringLength {
    NSUInteger length=[self length];
    unichar  *unicode = NSZoneMalloc(NULL,length*sizeof(unichar));
    if (unicode == NULL) {
        NSLog(@"%@: failed to allocate buffer of size %d", NSStringFromSelector(_cmd), length);
        return 0;
     }

    NSUInteger cStringLength;
    char    *cString;
    
    [self getCharacters:unicode];
    
    cString=NSString_cStringFromCharacters(unicode,length,YES,&cStringLength,NULL,NO);
    
    NSZoneFree(NULL, unicode);
    
    if (cString) {
        NSZoneFree(NULL,cString);
    }
    else {
        [NSException raise:NSCharacterConversionException format:@"Can't get cString from Unicode string"];
    }
    
    return cStringLength;
}

-(const char *)cString {
    return [self cStringUsingEncoding:defaultEncoding()];
}


- (const char *)lossyCString
{
    NSUInteger length = [self length];
    unichar *buffer = NSZoneMalloc(NULL, length * sizeof(unichar));
    NSUInteger resultLength;

    [self getCharacters:buffer];
    char *cstr=NSString_unicodeToAnyCString(defaultEncoding(), buffer,length,YES,&resultLength,NULL,YES);
    NSZoneFree(NULL, buffer);

    if (cstr) {
        NSData *data=[NSData dataWithBytesNoCopy:cstr length:resultLength freeWhenDone:YES];
        return cstr;
    }
    else {
        [NSException raise:NSCharacterConversionException format:@"Can't get cString from Unicode string"];
        return NULL;
    }
}


@end

#import <Foundation/NSCFTypeID.h>

@implementation NSString (CFTypeID)

- (unsigned) _cfTypeID
{
   return kNSCFTypeString;
}

@end
