/* Copyright (c) 2009 Christopher J. W. Lloyd
 * Type0 / CIDFontType2 / ToUnicode / FontFile2 upgrade: SPDX-License-Identifier: MPL-2.0
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Onyx2D/O2Font+PDF.h>
#import <Onyx2D/O2Font_freetype.h>
#import <Onyx2D/O2PDFArray.h>
#import <Onyx2D/O2PDFDictionary.h>
#import <Onyx2D/O2PDFStream.h>
#import <Onyx2D/O2PDFString.h>
#import <Onyx2D/O2PDFContext.h>
#import <Onyx2D/O2DataProvider.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSData.h>
#import <Foundation/NSString.h>
#import "O2Encoding.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

@implementation O2Font(PDF)

extern NSString *O2MacRomanGlyphNames[256];

uint8_t O2PDFMacRomanPositionOfGlyphName(NSString *name){
   static NSDictionary *map=nil;
   
   if(map==nil){
    NSMutableDictionary *mutmap=[NSMutableDictionary new];
    int i;
    for(i=0;i<256;i++)
     [mutmap setObject:[NSNumber numberWithInt:i] forKey:O2MacRomanGlyphNames[i]];
     map=mutmap;
   }
   
   return [[map objectForKey:name] intValue];
}

O2PDFArray *O2FontCreatePDFWidthsWithEncoding(O2FontRef self,O2Encoding *encoding){
   CGFloat       unitsPerEm=O2FontGetUnitsPerEm(self);
   O2PDFArray   *result=[[O2PDFArray alloc] init];
   O2Glyph       glyphs[256];
   int           widths[256];
   int           i;
   
   [encoding getGlyphs:glyphs];

   O2FontGetGlyphAdvances(self,glyphs,256,widths);

   for(i=32;i<256;i++){
    O2PDFReal width=(widths[i]/unitsPerEm)*1000; // normalized to 1000
    
    [result addNumber:width];
   }
   
    return result;
}

// this is overriden for GDI
-(void)getMacRomanBytes:(unsigned char *)bytes forGlyphs:(const O2Glyph *)glyphs length:(unsigned)length {
   int i;
   
   for(i=0;i<length;i++){
    NSString *name=O2FontCopyGlyphNameForGlyph(self,glyphs[i]);

    bytes[i]=O2PDFMacRomanPositionOfGlyphName(name);

    [name release];
   }
}

-(const char *)pdfFontName {
   NSString *base = self->_name != nil ? self->_name : @"Helvetica";
   NSString *clean = [[base componentsSeparatedByString:@" "] componentsJoinedByString:@"-"];
   const char *cs = [clean UTF8String];
   return (cs != NULL && cs[0] != '\0') ? cs : "Helvetica";
}

-(BOOL)pdfIsType0Font {
   if (self->_provider == nil)
      return NO;
   size_t len = [self->_provider length];
   const unsigned char *bytes = (const unsigned char *)[self->_provider bytes];
   if (bytes == NULL || len < 12)
      return NO;
   /* TrueType SFNT: 00 01 00 00 or 'true' */
   if ((bytes[0] == 0x00 && bytes[1] == 0x01 && bytes[2] == 0x00 && bytes[3] == 0x00) ||
       (bytes[0] == 't'  && bytes[1] == 'r'  && bytes[2] == 'u'  && bytes[3] == 'e')) {
      return YES;
   }
   return NO;
}

static O2PDFStream *O2PDFFlateStreamWithData(NSData *rawData, BOOL includeLength1) {
   if (rawData == nil || [rawData length] == 0)
      return nil;

   uLongf srcLen = (uLongf)[rawData length];
   uLongf dstLen = compressBound(srcLen);
   NSMutableData *compressed = [NSMutableData dataWithLength:dstLen];
   int zrc = compress2((Bytef *)[compressed mutableBytes], &dstLen,
                       (const Bytef *)[rawData bytes], srcLen, Z_DEFAULT_COMPRESSION);

   O2PDFStream *stream;
   if (zrc == Z_OK && dstLen < srcLen) {
      [compressed setLength:dstLen];
      stream = [O2PDFStream pdfStreamWithData:compressed];
      [[stream dictionary] setNameForKey:"Filter" value:"FlateDecode"];
   } else {
      stream = [O2PDFStream pdfStreamWithData:rawData];
   }
   if (includeLength1)
      [[stream dictionary] setIntegerForKey:"Length1" value:(O2PDFInteger)srcLen];
   return stream;
}

-(O2PDFDictionary *)_pdfFontDescriptorWithSize:(CGFloat)size embedFontFile2:(BOOL)embedFontFile2 context:(O2PDFContext *)context {
   O2PDFDictionary *result = [O2PDFDictionary pdfDictionary];

   [result setNameForKey:"Type" value:"FontDescriptor"];
   [result setNameForKey:"FontName" value:[self pdfFontName]];
   [result setIntegerForKey:"Flags" value:32]; /* Nonsymbolic */

   CGFloat unitsPerEm = O2FontGetUnitsPerEm(self);
   if (unitsPerEm <= 0)
      unitsPerEm = 1000.0;
   double scale = 1000.0 / (double)unitsPerEm;

   O2Rect bRect = O2FontGetFontBBox(self);
   O2PDFReal bbox[4];
   bbox[0] = (O2PDFReal)round(bRect.origin.x * scale);
   bbox[1] = (O2PDFReal)round(bRect.origin.y * scale);
   bbox[2] = (O2PDFReal)round((bRect.origin.x + bRect.size.width) * scale);
   bbox[3] = (O2PDFReal)round((bRect.origin.y + bRect.size.height) * scale);
   [result setObjectForKey:"FontBBox" value:[O2PDFArray pdfArrayWithNumbers:bbox count:4]];
   [result setIntegerForKey:"ItalicAngle" value:(O2PDFInteger)round(O2FontGetItalicAngle(self))];
   [result setIntegerForKey:"Ascent" value:(O2PDFInteger)round(O2FontGetAscent(self) * scale)];
   [result setIntegerForKey:"Descent" value:(O2PDFInteger)round(O2FontGetDescent(self) * scale)];
   [result setIntegerForKey:"CapHeight" value:(O2PDFInteger)round(O2FontGetCapHeight(self) * scale)];
   [result setIntegerForKey:"StemV" value:80];

   if (embedFontFile2 && self->_provider != nil) {
      NSData *fontData = [self->_provider data];
      O2PDFStream *ff2 = O2PDFFlateStreamWithData(fontData, YES);
      if (ff2 != nil) {
         [result setObjectForKey:"FontFile2" value:[context encodeIndirectPDFObject:ff2]];
      }
   }

   return result;
}

-(O2PDFStream *)_pdfToUnicodeCMapStream {
   NSMutableString *cmap = [NSMutableString stringWithCapacity:4096];
   [cmap appendString:
      @"/CIDInit /ProcSet findresource begin\n"
       "12 dict begin\n"
       "begincmap\n"
       "/CIDSystemInfo << /Registry (Adobe) /Ordering (UCS) /Supplement 0 >> def\n"
       "/CMapName /Adobe-Identity-UCS def\n"
       "/CMapType 2 def\n"
       "1 begincodespacerange\n"
       "<0000> <FFFF>\n"
       "endcodespacerange\n"];

#ifdef FREETYPE_PRESENT
   if ([self isKindOfClass:[O2Font_freetype class]]) {
      O2Font_freetype *ftFont = (O2Font_freetype *)self;
      FT_Face face = O2FontFreeTypeFace(ftFont);
      pthread_mutex_t *lock = O2FontFreeTypeFaceLock(ftFont);
      size_t numGlyphs = O2FontGetNumberOfGlyphs(self);
      if (face != NULL && numGlyphs > 0 && numGlyphs <= 65536) {
         uint32_t *gidToUni = (uint32_t *)calloc(numGlyphs, sizeof(uint32_t));
         if (gidToUni != NULL) {
            if (lock != NULL) pthread_mutex_lock(lock);
            FT_UInt gindex = 0;
            FT_ULong charcode = FT_Get_First_Char(face, &gindex);
            while (gindex != 0) {
               if (gindex < numGlyphs && gidToUni[gindex] == 0 && charcode > 0 && charcode <= 0x10FFFF) {
                  gidToUni[gindex] = (uint32_t)charcode;
               }
               charcode = FT_Get_Next_Char(face, charcode, &gindex);
            }
            if (lock != NULL) pthread_mutex_unlock(lock);

            /* Emit in chunks of at most 100 entries per beginbfchar block */
            NSMutableArray *entries = [NSMutableArray arrayWithCapacity:256];
            for (size_t g = 1; g < numGlyphs; g++) {
               uint32_t cp = gidToUni[g];
               if (cp == 0)
                  continue;
               if (cp <= 0xFFFF) {
                  [entries addObject:[NSString stringWithFormat:@"<%04X> <%04X>\n", (unsigned)g, (unsigned)cp]];
               } else {
                  uint32_t v = cp - 0x10000;
                  uint16_t hi = (uint16_t)(0xD800 + (v >> 10));
                  uint16_t lo = (uint16_t)(0xDC00 + (v & 0x3FF));
                  [entries addObject:[NSString stringWithFormat:@"<%04X> <%04X%04X>\n", (unsigned)g, (unsigned)hi, (unsigned)lo]];
               }
            }
            free(gidToUni);

            NSUInteger total = [entries count];
            NSUInteger idx = 0;
            while (idx < total) {
               NSUInteger chunk = total - idx;
               if (chunk > 100) chunk = 100;
               [cmap appendFormat:@"%lu beginbfchar\n", (unsigned long)chunk];
               for (NSUInteger k = 0; k < chunk; k++) {
                  [cmap appendString:[entries objectAtIndex:idx + k]];
               }
               [cmap appendString:@"endbfchar\n"];
               idx += chunk;
            }
         }
      }
   }
#endif

   [cmap appendString:
      @"endcmap\n"
       "CMapName currentdict /CMap defineresource pop\n"
       "end\n"
       "end\n"];

   NSData *cmapData = [cmap dataUsingEncoding:NSASCIIStringEncoding];
   return O2PDFFlateStreamWithData(cmapData, NO);
}

-(O2PDFArray *)_pdfCIDWidthsArrayWithDefaultWidth:(O2PDFInteger *)outDW {
   CGFloat unitsPerEm = O2FontGetUnitsPerEm(self);
   if (unitsPerEm <= 0)
      unitsPerEm = 1000.0;
   double scale = 1000.0 / (double)unitsPerEm;

   size_t numGlyphs = O2FontGetNumberOfGlyphs(self);
   if (numGlyphs == 0) {
      if (outDW) *outDW = 1000;
      return [O2PDFArray pdfArray];
   }
   if (numGlyphs > 65535)
      numGlyphs = 65535;

   O2Glyph *glyphs = (O2Glyph *)malloc(sizeof(O2Glyph) * numGlyphs);
   int *advances = (int *)calloc(numGlyphs, sizeof(int));
   if (glyphs == NULL || advances == NULL) {
      free(glyphs);
      free(advances);
      if (outDW) *outDW = 1000;
      return [O2PDFArray pdfArray];
   }
   for (size_t i = 0; i < numGlyphs; i++)
      glyphs[i] = (O2Glyph)i;
   O2FontGetGlyphAdvances(self, glyphs, numGlyphs, advances);

   O2PDFInteger dw = (O2PDFInteger)llround((double)advances[0] * scale);
   if (dw <= 0) dw = 1000;
   if (outDW) *outDW = dw;

   O2PDFArray *wArray = [O2PDFArray pdfArray];
   size_t i = 0;
   while (i < numGlyphs) {
      O2PDFInteger w = (O2PDFInteger)llround((double)advances[i] * scale);
      if (w == dw) {
         i++;
         continue;
      }
      size_t start = i;
      O2PDFArray *run = [O2PDFArray pdfArray];
      while (i < numGlyphs && [run count] < 256) {
         O2PDFInteger wi = (O2PDFInteger)llround((double)advances[i] * scale);
         if (wi == dw && (i + 1 < numGlyphs) && (O2PDFInteger)llround((double)advances[i + 1] * scale) == dw)
            break;
         [run addInteger:wi];
         i++;
      }
      [wArray addInteger:(O2PDFInteger)start];
      [wArray addObject:run];
   }

   free(glyphs);
   free(advances);
   return wArray;
}

-(O2PDFObject *)encodeReferenceWithContext:(O2PDFContext *)context size:(CGFloat)size {
   if ([self pdfIsType0Font]) {
      NSString *cacheKey = self->_name != nil ? self->_name : @"Type0Font";
      O2PDFObject *reference = [context referenceForFontWithName:cacheKey size:0.0f];
      if (reference != nil)
         return reference;

      O2PDFDictionary *descriptor = [self _pdfFontDescriptorWithSize:size embedFontFile2:YES context:context];
      O2PDFObject *descriptorRef = [context encodeIndirectPDFObject:descriptor];

      O2PDFDictionary *cidSystemInfo = [O2PDFDictionary pdfDictionary];
      [cidSystemInfo setObjectForKey:"Registry" value:[O2PDFString pdfObjectWithCString:"Adobe"]];
      [cidSystemInfo setObjectForKey:"Ordering" value:[O2PDFString pdfObjectWithCString:"Identity"]];
      [cidSystemInfo setIntegerForKey:"Supplement" value:0];

      O2PDFInteger dw = 1000;
      O2PDFArray *wArray = [self _pdfCIDWidthsArrayWithDefaultWidth:&dw];

      O2PDFDictionary *cidFont = [O2PDFDictionary pdfDictionary];
      [cidFont setNameForKey:"Type" value:"Font"];
      [cidFont setNameForKey:"Subtype" value:"CIDFontType2"];
      [cidFont setNameForKey:"BaseFont" value:[self pdfFontName]];
      [cidFont setObjectForKey:"CIDSystemInfo" value:cidSystemInfo];
      [cidFont setObjectForKey:"FontDescriptor" value:descriptorRef];
      [cidFont setNameForKey:"CIDToGIDMap" value:"Identity"];
      [cidFont setIntegerForKey:"DW" value:dw];
      if ([wArray count] > 0)
         [cidFont setObjectForKey:"W" value:[context encodeIndirectPDFObject:wArray]];

      O2PDFObject *cidFontRef = [context encodeIndirectPDFObject:cidFont];
      O2PDFArray *descendants = [O2PDFArray pdfArray];
      [descendants addObject:cidFontRef];

      O2PDFStream *toUnicode = [self _pdfToUnicodeCMapStream];
      O2PDFObject *toUnicodeRef = (toUnicode != nil) ? [context encodeIndirectPDFObject:toUnicode] : nil;

      O2PDFDictionary *type0 = [O2PDFDictionary pdfDictionary];
      [type0 setNameForKey:"Type" value:"Font"];
      [type0 setNameForKey:"Subtype" value:"Type0"];
      [type0 setNameForKey:"BaseFont" value:[self pdfFontName]];
      [type0 setNameForKey:"Encoding" value:"Identity-H"];
      [type0 setObjectForKey:"DescendantFonts" value:descendants];
      if (toUnicodeRef != nil)
         [type0 setObjectForKey:"ToUnicode" value:toUnicodeRef];

      reference = [context encodeIndirectPDFObject:type0];
      [context setReference:reference forFontWithName:cacheKey size:0.0f];
      return reference;
   }

   /* Legacy simple TrueType / MacRoman fallback for non-SFNT fonts */
   O2PDFObject *reference=[context referenceForFontWithName:self->_name size:size];
   
   if(reference==nil){
    O2PDFDictionary *result=[O2PDFDictionary pdfDictionary];
    O2Encoding      *encoding=[self createEncodingForTextEncoding:kO2EncodingMacRoman];
     
    [result setNameForKey:"Type" value:"Font"];
    [result setNameForKey:"Subtype" value:"TrueType"];
    [result setNameForKey:"BaseFont" value:[self pdfFontName]];
    [result setIntegerForKey:"FirstChar" value:32];
    [result setIntegerForKey:"LastChar" value:255];
    O2PDFArray *widths=O2FontCreatePDFWidthsWithEncoding(self,encoding);
    [encoding release];
    [result setObjectForKey:"Widths" value:[context encodeIndirectPDFObject:widths]];
    [widths release];
    
    [result setObjectForKey:"FontDescriptor" value:[context encodeIndirectPDFObject:[self _pdfFontDescriptorWithSize:size embedFontFile2:NO context:context]]];

    [result setNameForKey:"Encoding" value:"MacRomanEncoding"];

    reference=[context encodeIndirectPDFObject:result];
    [context setReference:reference forFontWithName:self->_name size:size];
   }
   
   return reference;
}

@end
