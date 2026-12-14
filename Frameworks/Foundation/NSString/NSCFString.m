/*
 * Copyright (c) 2026 Zoe Knox.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of
 * this software and associated documentation files (the "Software"), to deal in
 * the Software without restriction, including without limitation the rights to
 * use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies
 * of the Software, and to permit persons to whom the Software is furnished to do
 * so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#include "NSCFString.h"
#include <stdio.h>
#include <sys/param.h>

#import <Foundation/NSException.h>
#import <Foundation/NSStringHashing.h>
#import <Foundation/NSRaiseException.h>

#define TRACE(...) do { printf("%s: ", object_getClassName(self)); printf(__VA_ARGS__); } while(0);

extern unichar *NSUTF8ToUnicode(const char *,NSUInteger,NSUInteger *,NSZone *);
extern char *NSUnicodeToUTF8(const unichar *,NSUInteger,BOOL,NSUInteger *,NSZone *,BOOL);

@implementation NSCFString

/*
 * CF builds the string (UTF-16 kept as UTF-16, 8-bit text decoded with its
 * real encoding).  These used to copy NSUnicodeToUTF8() output -- whose
 * length counts the NUL terminator -- into a hand-made 8-bit CFString, so
 * every such string was one character too long and non-ASCII text was
 * misread as CF's 8-bit encoding.
 */
NSString *NSCFStringNewWithCharacters(NSZone *zone, const unichar *characters,
        NSUInteger length, BOOL freeWhenDone)
{
    NSString *string = (NSString *)CFStringCreateWithCharacters(NULL,
        (const UniChar *)characters, (CFIndex)length);
    if (freeWhenDone)
        NSZoneFree(NULL, (void *)characters);
    return string;
}

NSString *NSCFStringNewWithBytes(NSZone *zone, const char *bytes,
         NSUInteger length)
{
    return (NSString *)CFStringCreateWithBytes(NULL, (const UInt8 *)bytes,
        (CFIndex)length, kCFStringEncodingUTF8, false);
}

NSUInteger NSGetCFStringWithMaxLength(const unichar *characters, 
        NSUInteger length, NSUInteger *location, char *cString, 
        NSUInteger maxLength, BOOL lossy)
{
    NSUInteger i, result = 0;

    if (length + 1 > maxLength) {
        cString[0] = '\0';
        return NSNotFound;
    }

    for (i = 0; i < length && result <= maxLength; i++) {
        const unichar code = characters[i];

        if (code < 256)
            cString[result++] = code;
        else {
            if(lossy)
                cString[result++] = '\0';
            else {
                return NSNotFound;
            }
        }
    }
    cString[result]='\0';

    if (location)
        *location = i;
    return result;
}

/*
 * NSCFString instances are CFStrings: their lifetime is CF's reference
 * count, as with Apple's __NSCFString.  These used to be no-ops (strings
 * were immortal), which was harmless only while Foundation built its own
 * fake CFStrings; real ones are freed by CF when their count reaches zero, so
 * an un-retained -copy followed by CFRelease() freed strings still in use.
 */
/* A real CFString carries CFString's type ID in its cfinfo; anything else
 * of this class (an object from NSAllocateObject) is counted by the ObjC
 * runtime, or CFRetain would hand it straight back here. */
static inline BOOL isCFString(NSCFString *s) {
    uint32_t info = *(uint32_t *)s->_cfinfo;
    return ((info >> 8) & 0x3FF) == (uint32_t)CFStringGetTypeID();
}

extern CFTypeRef _CFNonObjCRetain(CFTypeRef cf);
extern void _CFNonObjCRelease(CFTypeRef cf);
extern CFIndex _CFNonObjCGetRetainCount(CFTypeRef cf);

-retain {
    if (!isCFString(self))
        return [super retain];
    _CFNonObjCRetain((CFTypeRef)self);
    return self;
}

- (oneway void)release
{
    if (!isCFString(self)) {
        [super release];
        return;
    }
    _CFNonObjCRelease((CFTypeRef)self);
}

-(NSUInteger)retainCount {
    if (!isCFString(self))
        return [super retainCount];
    return (NSUInteger)_CFNonObjCGetRetainCount((CFTypeRef)self);
}

-copyWithZone:(NSZone *)zone {
    if (!(self->_cfinfo[CF_INFO_BITS] & kNSCFMutable))
        return [self retain];
    /* Mutable: an immutable snapshot (CFStringCreateCopy would dispatch back
     * to -copy, so copy the characters through the non-dispatching getter). */
    NSUInteger length = [self length];
    unichar *buffer = NSZoneMalloc(NULL, (length ? length : 1) * sizeof(unichar));
    [self getCharacters:buffer range:NSMakeRange(0, length)];
    return NSCFStringNewWithCharacters(NULL, buffer, length, YES);
}

-copy {
    return [self copyWithZone:NULL];
}

-(void)dealloc {
    return;
    [super dealloc];
}

- initWithCharactersNoCopy:(unichar *)characters length:(NSUInteger)length freeWhenDone:(BOOL)freeWhenDone
{
    NSDeallocateObject(self);
    return NSCFStringNewWithCharacters(NULL, characters, length, freeWhenDone);
}

/*
 * The primitives use CoreFoundation's own non-dispatching accessors, as
 * Apple's __NSCFString does (CFString.c: "This one is for NSCFString").  They
 * used to re-parse CF's private string layout here and got it wrong: lengths
 * were masked to 8 bits, length-byte strings were read from the wrong offset,
 * and CF-made substrings came back one character long with a trailing NUL.
 */
extern CFIndex _CFStringGetLength2(CFStringRef str);
extern int _CFStringCheckAndGetCharacterAtIndex(CFStringRef str, CFIndex idx, UniChar *ch);
extern int _CFStringCheckAndGetCharacters(CFStringRef str, CFRange range, UniChar *buffer);

-(NSUInteger)length {
    return (NSUInteger)_CFStringGetLength2((CFStringRef)self);
}

-(unichar)characterAtIndex:(NSUInteger)location {
    UniChar ch = 0;

    if (location >= [self length] ||
        _CFStringCheckAndGetCharacterAtIndex((CFStringRef)self, (CFIndex)location, &ch) != 0) {
        NSRaiseException(NSRangeException, self, _cmd,
            @"index %d beyond length %d", location, [self length]);
    }
    return ch;
}

-(NSStringEncoding)fastestEncoding {
    return [self _encodingCantBeStoredInEightBitCFString] ?
        NSUnicodeStringEncoding : NSUTF8StringEncoding;
}

/* "Fast" means no conversion; NULL tells the caller (CFStringGetCStringPtr,
 * CFStringGetCharactersPtr) to copy instead, which the API allows. */
-(const char *)_fastCStringContents:(BOOL)getContents {
    return NULL;
}

-(unichar *)_fastCharacterContents {
    return NULL;
}

-(BOOL)_encodingCantBeStoredInEightBitCFString {
    uint8_t infobits = self->_cfinfo[CF_INFO_BITS];
    if (infobits & kNSCFUnichar)
        return YES;
    return NO;
}


-(void)getCharacters:(unichar *)buffer {
    return [self getCharacters:buffer range:NSMakeRange(0, [self length])];
}

-(void)getCharacters:(unichar *)buffer range:(NSRange)range {
    if (!buffer)
        return;

    if (NSMaxRange(range) > [self length] ||
        _CFStringCheckAndGetCharacters((CFStringRef)self,
            CFRangeMake((CFIndex)range.location, (CFIndex)range.length), buffer) != 0) {
        NSRaiseException(NSRangeException, self, _cmd,
            @"range %@ beyond length %d",
            NSStringFromRange(range), [self length]);
    }
}

-(NSUInteger)hash {
    NSUInteger length = [self length];
    NSUInteger max = MIN(length, NSHashStringLength);
    unichar buffer[NSHashStringLength];
    [self getCharacters:buffer range:NSMakeRange(0, max)];
    return NSStringHashUnicode(buffer, max);
}

@end

/* Host: the compiler's constant-string class is __NSCFConstantString, a
 * subclass of __NSCFString.  The __CFConstantStringClassReference slot is
 * pointed at it at process start (NSProcessInfo.m). */
@implementation __NSCFConstantString

- (BOOL)isNSCFConstantString__ {
    return YES;
}

@end
