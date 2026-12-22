/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <CoreGraphics/CGFont.h>
#import <Onyx2D/O2Font.h>
#import <Foundation/NSData.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSString.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../Libraries/Libsystem/eden_unimpl.h"

CGFontRef CGFontCreateWithFontName(CFStringRef name) {
   return O2FontCreateWithFontName((NSString *)name);
}

CGFontRef CGFontCreateWithDataProvider(CGDataProviderRef provider) {
   if(provider==NULL) return NULL;
   return O2FontCreateWithDataProvider(provider);
}

CGFontRef CGFontRetain(CGFontRef self) {
   return O2FontRetain(self);
}

void      CGFontRelease(CGFontRef self) {
   O2FontRelease(self);
}

CFStringRef CGFontCopyFullName(CGFontRef self) {
   return (CFStringRef)O2FontCopyFullName(self);
}

int       CGFontGetUnitsPerEm(CGFontRef self) {
   return O2FontGetUnitsPerEm(self);
}

int       CGFontGetAscent(CGFontRef self) {
   return O2FontGetAscent(self);
}

int       CGFontGetDescent(CGFontRef self) {
   return O2FontGetDescent(self);
}

int       CGFontGetLeading(CGFontRef self) {
   return O2FontGetLeading(self);
}

int       CGFontGetCapHeight(CGFontRef self) {
   return O2FontGetCapHeight(self);
}

int       CGFontGetXHeight(CGFontRef self) {
   return O2FontGetXHeight(self);
}

CGFloat   CGFontGetItalicAngle(CGFontRef self) {
   return O2FontGetItalicAngle(self);
}

CGFloat   CGFontGetStemV(CGFontRef self) {
   return O2FontGetStemV(self);
}

CGRect    CGFontGetFontBBox(CGFontRef self) {
   return O2FontGetFontBBox(self);
}

size_t    CGFontGetNumberOfGlyphs(CGFontRef self) {
   return O2FontGetNumberOfGlyphs(self);
}

bool      CGFontGetGlyphAdvances(CGFontRef self,const CGGlyph *glyphs,size_t count,int *advances) {
   return O2FontGetGlyphAdvances(self,glyphs,count,advances);
}

CGGlyph   CGFontGetGlyphWithGlyphName(CGFontRef self,CFStringRef name) {
   return O2FontGetGlyphWithGlyphName(self,name);
}

CFStringRef CGFontCopyGlyphNameForGlyph(CGFontRef self,CGGlyph glyph) {
   return (CFStringRef)O2FontCopyGlyphNameForGlyph(self,glyph);
}

CFDataRef CGFontCopyTableForTag(CGFontRef self,uint32_t tag) {
   return (CFDataRef)O2FontCopyTableForTag(self,tag);
}

const CFStringRef kCGFontVariationAxisName = CFSTR("kCGFontVariationAxisName");
const CFStringRef kCGFontVariationAxisMinValue = CFSTR("kCGFontVariationAxisMinValue");
const CFStringRef kCGFontVariationAxisMaxValue = CFSTR("kCGFontVariationAxisMaxValue");
const CFStringRef kCGFontVariationAxisDefaultValue = CFSTR("kCGFontVariationAxisDefaultValue");

CFStringRef CGFontCopyPostScriptName(CGFontRef self) {
   return (CFStringRef)O2FontCopyPostScriptName(self);
}

/* The host array holds the tags as raw integer values, not CF objects
   (CFGetTypeID on an element traps), so build it with NULL callbacks. */
CFArrayRef CGFontCopyTableTags(CGFontRef self) {
   NSArray *tags=O2FontCopyTableTags(self);
   CFIndex count,i;
   const void **values;
   CFArrayRef result;

   if(tags==NULL)
    return NULL;
   count=[tags count];
   values=malloc(sizeof(void *)*(count?count:1));
   for(i=0;i<count;i++)
    values[i]=(const void *)(uintptr_t)[[tags objectAtIndex:i] unsignedIntValue];
   result=CFArrayCreate(NULL,values,count,NULL);
   free(values);
   [tags release];
   return result;
}

bool CGFontGetGlyphBBoxes(CGFontRef self,const CGGlyph *glyphs,size_t count,CGRect *bboxes) {
   size_t i;

   if(self==NULL)
    return false;
   for(i=0;i<count;i++)
    bboxes[i]=[(O2Font *)self inkBoundsForGlyph:glyphs[i]];
   return true;
}

CFArrayRef CGFontCopyVariationAxes(CGFontRef self) {
   return (CFArrayRef)O2FontCopyVariationAxes(self);
}

CFDictionaryRef CGFontCopyVariations(CGFontRef self) {
   return (CFDictionaryRef)O2FontCopyVariations(self);
}

CGFontRef CGFontCreateCopyWithVariations(CGFontRef self,CFDictionaryRef variations) {
   return O2FontCreateCopyWithVariations(self,(NSDictionary *)variations);
}

CGFontRef CGFontCreateWithPlatformFont(void *platformFontReference) {
   (void)platformFontReference;
   EDEN_UNIMPL_LOG("CoreGraphics", CGFontCreateWithPlatformFont);
   return NULL;
}

bool CGFontCanCreatePostScriptSubset(CGFontRef self,CGFontPostScriptFormat format) {
   NSData *glyf;

   if(self==NULL)
    return false;
   switch(format){
    case kCGFontPostScriptFormatType1:
     return true;
    case kCGFontPostScriptFormatType3:
     return false;
    case kCGFontPostScriptFormatType42:
     glyf=(NSData *)O2FontCopyTableForTag(self,'glyf');
     if(glyf==NULL)
      return false;
     [glyf release];
     return true;
    default:
     return false;
   }
}

/* Host format: the default .notdef fill line, then one "dup code /name put"
   line per named glyph in code order. Only glyf-backed fonts get the final
   blank line; CFF fonts end after the last dup line. */
CFDataRef CGFontCreatePostScriptEncoding(CGFontRef self,const CGGlyph encoding[256]) {
   NSMutableData *result=[NSMutableData data];
   const char *head="256 array 0 1 255 {1 index exch/.notdef put} for\n";
   NSData *glyf;
   int code;

   [result appendBytes:head length:strlen(head)];
   for(code=0;code<256;code++){
    CFStringRef name;
    char line[512];
    char nameBuffer[256];
    int length;

    if(encoding[code]==0)
     continue;
    name=CGFontCopyGlyphNameForGlyph(self,encoding[code]);
    if(name==NULL)
     continue;
    if(!CFStringGetCString(name,nameBuffer,sizeof(nameBuffer),kCFStringEncodingUTF8)){
     CFRelease(name);
     continue;
    }
    CFRelease(name);
    length=snprintf(line,sizeof(line),"dup %d /%s put\n",code,nameBuffer);
    [result appendBytes:line length:length];
   }
   glyf=(NSData *)O2FontCopyTableForTag(self,'glyf');
   if(glyf!=NULL){
    [result appendBytes:"\n" length:1];
    [glyf release];
   }
   return (CFDataRef)[result copy];
}

bool CGFontRenderingGetFontSmoothingDisabled(void) {
   /* Host macOS disables subpixel font smoothing by default. */
   return true;
}
