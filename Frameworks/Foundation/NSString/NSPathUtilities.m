/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Foundation/NSPathUtilities.h>
#import <Foundation/NSFileManager.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSData.h>
#import <Foundation/NSProcessInfo.h>
#import <Foundation/NSPlatform.h>
#import <Foundation/NSRaise.h>

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <pwd.h>
#include <unistd.h>
#include <limits.h>


/*  The rule of slash is to always use / for slash. All calls to platform API's must convert between
    the / and the platform slash. All public API, down to the Objective-C C string image name calls must use /.

    As of now, this is not true, but that is where it is going. The main reason being that URL's
    expect all paths to use /, and there is a trend in Cocoa code to mix filesystem path strings
    and NSURL strings. If we accept \ in file system path strings at the Cocoa layer, you end up
    with broken URL's.

    We understand \ when present in a string to be a /, but we don't put them in strings.

 */

#define ISSLASH(X)  ((X)=='/' || (X)=='\\')

#define SLASH '/'

@implementation NSString(NSStringPathUtilities)

+(NSString *)pathWithComponents:(NSArray *)components {
   return [components componentsJoinedByString:@"/"];
}

-(NSArray *)pathComponents {
   NSMutableArray *array=[NSMutableArray array];
   NSUInteger length=[self length];
   unichar  unicode[length];
   NSString *string;
   int b,e;

   [self getCharacters:unicode];

   if(length>0 && unicode[0]=='/')
    [array addObject:@"/"];

   e=0;
   do{
    b=e;
    while(e<length && unicode[e]!='\\' && unicode[e]!='/')
     e++;
    string=[NSString stringWithCharacters:unicode+b length:e-b];
	if ([string length])
   	 [array addObject:string];
    e++; // skip sepchar
   }while(e<length);

   return array;
}

-(NSString *)lastPathComponent {
   NSUInteger length=[self length];
   unichar  buffer[length];
   NSInteger      i;

   [self getCharacters:buffer];

   if(length>1 && ISSLASH(buffer[length-1]))
    length--;

   for(i=length;--i>=0;)
    if(ISSLASH(buffer[i]) && i<length-1)
     return [NSString stringWithCharacters:buffer+i+1 length:(length-i)-1];

   return [NSString stringWithCharacters:buffer length:length];
}

-(NSString *)pathExtension {
   NSUInteger length=[self length];
   unichar  buffer[length];
   NSInteger      i,start=0;

   [self getCharacters:buffer];

   if(length>0 && ISSLASH(buffer[length-1]))
    length--;

   for(i=length;--i>=0;)
    if(ISSLASH(buffer[i])){
     start=i+1;
     break;
    }

   for(i=length;--i>=start;){
    if(buffer[i]=='.'){
     NSInteger j;
     if(i==start)
      return @"";
     for(j=i+1;j<(NSInteger)length;j++)
      if(buffer[j]==' ')
       return @"";
     return [NSString stringWithCharacters:buffer+i+1 length:(length-i)-1];
    }
   }

   return @"";
}


- (NSString *)stringByAppendingPathComponent:(NSString *)other
{
    NSUInteger selfLength = [self length];

    if (selfLength == 0)
        return other ? other : @"";

    NSUInteger baseEnd = selfLength;
    while (baseEnd > 0 && ISSLASH([self characterAtIndex:baseEnd - 1]))
        baseEnd--;
    if (baseEnd == 0)
        baseEnd = 1;

    NSUInteger otherLength = [other length];
    if (otherLength == 0)
        return [self substringToIndex:baseEnd];

    NSUInteger otherStart = 0;
    while (otherStart < otherLength && ISSLASH([other characterAtIndex:otherStart]))
        otherStart++;
    NSUInteger otherEnd = otherLength;
    while (otherEnd > otherStart && ISSLASH([other characterAtIndex:otherEnd - 1]))
        otherEnd--;

    if (otherEnd == otherStart)
        return [self substringToIndex:baseEnd];

    NSString *base = [self substringToIndex:baseEnd];
    NSString *tail = [other substringWithRange:NSMakeRange(otherStart, otherEnd - otherStart)];

    if (ISSLASH([self characterAtIndex:baseEnd - 1]))
        return [base stringByAppendingString:tail];
    return [base stringByAppendingFormat:@"/%@", tail];
}


-(NSString *)stringByAppendingPathExtension:(NSString *)other {
    if ([other length] > 0) {
        NSUInteger selfLength=[self length];
        if(selfLength && [self characterAtIndex:selfLength-1]==SLASH)
            selfLength--;
        NSUInteger otherLength=[other length];
        NSUInteger totalLength=selfLength+1+otherLength;
        unichar  characters[totalLength];
        
        [self getCharacters:characters];
        characters[selfLength]='.';
        [other getCharacters:characters+selfLength+1];
        
        return [NSString stringWithCharacters:characters length:totalLength];
    }
    else {
        return self;
    }
}

-(NSString *)stringByDeletingLastPathComponent {
   NSUInteger length=[self length];
   unichar  buffer[length];
   NSInteger      i;

   [self getCharacters:buffer];

   for(i=length;--i>=0;)
    if(ISSLASH(buffer[i])){
     if(i==0)
      return @"/";
     else if(i+1<length)
      return [NSString stringWithCharacters:buffer length:i];
    }

   return @"";
}

-(NSString *)stringByDeletingPathExtension {
   NSUInteger length=[self length];
   unichar  buffer[length];
   NSInteger      i;

   [self getCharacters:buffer];

   if (length>1 && ISSLASH(buffer[length-1]))
    length--;

   for(i=length;--i>0;){
    if(ISSLASH(buffer[i]) || ISSLASH(buffer[i-1]))
     break;
    else if(buffer[i]=='.')
     return [NSString stringWithCharacters:buffer length:i];
   }

   return [NSString stringWithCharacters:buffer length:length];
}

-(NSString *)stringByExpandingTildeInPath {
   NSString *homedir,*rest;
   NSUInteger  length=[self length];
   unichar   buffer[length];
   int       i;

   [self getCharacters:buffer];

   if(length==0)
    return @"";
   else if(buffer[0]!='~')
    return [NSString stringWithCharacters:buffer length:length];

   for(i=1;!ISSLASH(buffer[i]) && i<length;i++)
    ;

   if(i==1)
    homedir=NSHomeDirectory();
   else{
    NSString *user=[NSString stringWithCharacters:buffer+1 length:i-1];
    homedir=NSHomeDirectoryForUser(user);
   }

   if(homedir==nil)
    return [NSString stringWithCharacters:buffer length:length];

   rest=[NSString stringWithCharacters:buffer+i length:length-i];

   return [homedir stringByAppendingString:rest];
}

-(NSString *)stringByAbbreviatingWithTildeInPath {
   NSString *homedir=NSHomeDirectory(),*rest;
   NSUInteger  length=[self length],homelength=[homedir length];
   unichar   buffer[length],homebuffer[homelength];
   int       i;

   [self getCharacters:buffer];
   if(homedir==nil)
    return [NSString stringWithCharacters:buffer length:length];

   [homedir getCharacters:homebuffer];

   if(length<homelength || (length>homelength && !ISSLASH(buffer[homelength])))
    return [NSString stringWithCharacters:buffer length:length];

   for(i=0;i<homelength;i++)
    if(buffer[i]!=homebuffer[i])
     return [NSString stringWithCharacters:buffer length:length];

   rest=[NSString stringWithCharacters:buffer+homelength
                                length:length-homelength];

   return [@"~" stringByAppendingString:rest];
}

extern char *NSString_unicodeToAnyCString(NSStringEncoding encoding,
                const unichar *characters, NSUInteger length, BOOL lossy, 
                NSUInteger *resultLength, NSZone *zone, BOOL zeroTerminate);

-(NSString *)stringByStandardizingPath {
    NSString *standardPath = self;
    if ([self length] < 1)
        return @"";

    // Expand a leading ~ before normalising.
    if ([self characterAtIndex:0] == '~')
        standardPath = [standardPath stringByExpandingTildeInPath];

    // Apple resolves `..` and `.` components, collapses repeated slashes and
    // drops a trailing slash.  The old GNUstep code only collapsed `//` and
    // `./`, so /a/../b stayed uncollapsed.  host probe: X5-fprobe
    // S2_standardize.
    BOOL absolute = [standardPath isAbsolutePath] && [standardPath length] > 0
                    && [standardPath characterAtIndex:0] == '/';
    NSArray *parts = [standardPath componentsSeparatedByString:@"/"];
    NSMutableArray *stack = [NSMutableArray arrayWithCapacity:[parts count]];
    for (NSString *part in parts) {
        if ([part length] == 0 || [part isEqualToString:@"."])
            continue;
        if ([part isEqualToString:@".."]) {
            if ([stack count] > 0 && ![[stack lastObject] isEqualToString:@".."])
                [stack removeLastObject];
            else if (!absolute)
                [stack addObject:part];
            continue;
        }
        [stack addObject:part];
    }

    NSString *result = [stack componentsJoinedByString:@"/"];
    if (absolute)
        result = [@"/" stringByAppendingString:result];
    if ([result length] == 0)
        result = absolute ? @"/" : @".";
    return result;
}

-(NSString *)stringByResolvingSymlinksInPath {
   if ([self length] == 0)
      return @"";
   NSString *expanded = [self stringByExpandingTildeInPath];
   char resolved[PATH_MAX];
   const char *fsPath = [expanded fileSystemRepresentation];
   if (fsPath != NULL && realpath(fsPath, resolved) != NULL)
      return [NSString stringWithUTF8String:resolved];

   NSString *standard = [expanded stringByStandardizingPath];
   NSString *prefix = standard;
   NSMutableArray *tail = [NSMutableArray array];
   while ([prefix length] > 0 && ![prefix isEqualToString:@"/"]) {
      const char *prefixPath = [prefix fileSystemRepresentation];
      if (prefixPath != NULL && realpath(prefixPath, resolved) != NULL)
         break;
      NSString *last = [prefix lastPathComponent];
      if ([last length] == 0 || [last isEqualToString:@"/"])
         break;
      [tail insertObject:last atIndex:0];
      NSString *parent = [prefix stringByDeletingLastPathComponent];
      if ([parent length] == 0 || [parent isEqualToString:prefix])
         break;
      prefix = parent;
   }
   const char *prefixPath = [prefix fileSystemRepresentation];
   if (prefixPath != NULL && realpath(prefixPath, resolved) != NULL) {
      NSString *resolvedPrefix = [NSString stringWithUTF8String:resolved];
      if ([tail count] == 0)
         return resolvedPrefix;
      return [resolvedPrefix stringByAppendingPathComponent:[tail componentsJoinedByString:@"/"]];
   }
   return standard;
}

-(BOOL)isAbsolutePath {
   if([self length]>0){
    if(ISSLASH([self characterAtIndex:0]))
     return YES;

    if([self length]>1){
     if([self characterAtIndex:1]==':')
      return YES;
    }
   }

   return NO;
}

-(const char *)fileSystemRepresentation {
   return [[NSFileManager defaultManager] fileSystemRepresentationWithPath:self];
}

-(BOOL)getFileSystemRepresentation:(char *)buffer maxLength:(NSUInteger)maxLength {
   NSData *data=[[self decomposedStringWithCanonicalMapping] dataUsingEncoding:NSUTF8StringEncoding];
   NSUInteger length=[data length];

   if(buffer==NULL || maxLength==0 || length==0 || length+1>maxLength)
    return NO;

   memcpy(buffer,[data bytes],length);
   buffer[length]='\0';
   return YES;
}

-(NSArray *)stringsByAppendingPaths:(NSArray *)paths {
   NSUInteger i,count=[paths count];
   NSMutableArray *result=[NSMutableArray arrayWithCapacity:count];

   for(i=0;i<count;i++)
    [result addObject:[self stringByAppendingPathComponent:[paths objectAtIndex:i]]];

   return result;
}

-(NSUInteger)completePathIntoString:(NSString **)outputName caseSensitive:(BOOL)caseSensitive matchesIntoArray:(NSArray **)outputArray filterTypes:(NSArray *)filterTypes {
   NSUInteger length=[self length];

   if(length==0){
    if(outputName!=NULL)
     *outputName=nil;
    if(outputArray!=NULL)
     *outputArray=[NSArray array];
    return 0;
   }

   NSString *parent,*partial;
   if(ISSLASH([self characterAtIndex:length-1])){
    NSUInteger end=length;
    while(end>0 && ISSLASH([self characterAtIndex:end-1]))
     end--;
    parent=(end>0)?[self substringToIndex:end]:@"/";
    partial=@"";
   }
   else {
    parent=[self stringByDeletingLastPathComponent];
    partial=[self lastPathComponent];
   }

   NSArray *names=[[NSFileManager defaultManager] contentsOfDirectoryAtPath:([parent length]>0)?parent:@"." error:NULL];
   NSMutableArray *matches=[NSMutableArray array];
   NSUInteger i,j,count=[names count];

   for(i=0;i<count;i++){
    NSString *name=[names objectAtIndex:i];
    BOOL matchesPrefix;

    if([partial length]==0)
     matchesPrefix=YES;
    else if(caseSensitive)
     matchesPrefix=[name hasPrefix:partial];
    else
     matchesPrefix=[name rangeOfString:partial options:(NSCaseInsensitiveSearch|NSAnchoredSearch)].location!=NSNotFound;

    if(!matchesPrefix)
     continue;

    if(filterTypes!=nil && [filterTypes count]>0){
     NSString *extension=[name pathExtension];
     BOOL matchesType=NO;

     for(j=0;j<[filterTypes count];j++)
      if([extension caseInsensitiveCompare:[filterTypes objectAtIndex:j]]==NSOrderedSame){
       matchesType=YES;
       break;
      }

     if(!matchesType)
      continue;
    }

    [matches addObject:name];
   }

   NSMutableArray *paths=[NSMutableArray arrayWithCapacity:[matches count]];
   for(i=0;i<[matches count];i++){
    NSString *name=[matches objectAtIndex:i];

    if([parent length]==0)
     [paths addObject:name];
    else
     [paths addObject:[parent stringByAppendingPathComponent:name]];
   }

   NSString *common=nil;
   if([paths count]>0){
    common=[paths objectAtIndex:0];

    for(i=1;i<[paths count];i++){
     NSString *other=[paths objectAtIndex:i];
     NSUInteger max=[common length]<[other length]?[common length]:[other length];
     NSUInteger position=0;

     while(position<max){
      NSString *a=[common substringWithRange:NSMakeRange(position,1)];
      NSString *b=[other substringWithRange:NSMakeRange(position,1)];

      if(caseSensitive ? ![a isEqualToString:b] : [a caseInsensitiveCompare:b]!=NSOrderedSame)
       break;
      position++;
     }

     common=[common substringToIndex:position];
    }
   }

   if(outputName!=NULL)
    *outputName=common;
   if(outputArray!=NULL)
    *outputArray=paths;

   return [paths count];
}

-(const uint16_t *)fileSystemRepresentationW {
   return [[NSFileManager defaultManager] fileSystemRepresentationWithPathW:self];
}

-(BOOL)localizedCaseInsensitiveContainsString:(NSString *)string {
   if (string == nil)
      return NO;
   return [self rangeOfString:string options:NSCaseInsensitiveSearch].location != NSNotFound;
}

-(NSString *)localizedLowercaseString {
   return [self lowercaseString];
}

-(NSString *)localizedUppercaseString {
   return [self uppercaseString];
}

-(NSString *)localizedCapitalizedString {
   return [self capitalizedString];
}

@end

NSArray *NSSearchPathForDirectoriesInDomains(NSSearchPathDirectory directory,NSSearchPathDomainMask mask,BOOL expand) {
   if(mask!=NSUserDomainMask)
    NSUnimplementedFunction();

/* Callers expect the directories to exist, so create them if needed.
 */

	if(directory==NSLibraryDirectory){
		NSString *path=[[NSPlatform currentPlatform] libraryDirectory];

		[[NSFileManager defaultManager] createDirectoryAtPath:path withIntermediateDirectories:YES attributes:nil error:NULL];

		return [NSArray arrayWithObject:path];
	}

   if(directory==NSCachesDirectory){
    NSString *path=[[[NSPlatform currentPlatform] libraryDirectory] stringByAppendingPathComponent:@"Caches"];

    [[NSFileManager defaultManager] createDirectoryAtPath:path withIntermediateDirectories:YES attributes:nil error:NULL];

    return [NSArray arrayWithObject:path];
   }

   if(directory==NSApplicationSupportDirectory){
    NSString *path=[[[NSPlatform currentPlatform] libraryDirectory] stringByAppendingPathComponent:@"Application Support"];

    [[NSFileManager defaultManager] createDirectoryAtPath:path withIntermediateDirectories:YES attributes:nil error:NULL];

    return [NSArray arrayWithObject:path];
   }

    return nil;
}

NSString *NSHomeDirectory(void) {
   // Apple honours $HOME when it is set (host probe: NSHomeDirectory ==
   // getenv("HOME")), and falls back to the passwd entry otherwise.
   const char *home = getenv("HOME");

   if (home != NULL && home[0] != '\0')
      return [NSString stringWithUTF8String:home];
   return [[NSPlatform currentPlatform] homeDirectory];
}

NSString *NSHomeDirectoryForUser(NSString *userName) {
   struct passwd pw;
   struct passwd *result = NULL;
   char buf[4096];
   if (userName == nil) {
      if (getpwuid_r(getuid(), &pw, buf, sizeof(buf), &result) != 0 || result == NULL)
         return nil;
   } else {
      const char *cname = [userName UTF8String];
      if (cname == NULL || cname[0] == '\0')
         return nil;
      if (getpwnam_r(cname, &pw, buf, sizeof(buf), &result) != 0 || result == NULL)
         return nil;
   }
   if (result->pw_dir == NULL || result->pw_dir[0] == '\0')
      return nil;
   return [NSString stringWithUTF8String:result->pw_dir];
}

NSString *NSTemporaryDirectory(void) {
   return [[NSPlatform currentPlatform] temporaryDirectory];
}

NSString *NSUserName(void) {
   return [[NSPlatform currentPlatform] userName];
}

NSString *NSFullUserName(void) {
   return [[NSPlatform currentPlatform] fullUserName];
}

