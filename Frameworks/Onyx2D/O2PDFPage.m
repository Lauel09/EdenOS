/* Copyright (c) 2007 Christopher J. W. Lloyd
 * Modifications for PDFium backing: SPDX-License-Identifier: MPL-2.0
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Onyx2D/O2PDFPage.h>
#import <Onyx2D/O2PDFContentStream.h>
#import <Onyx2D/O2PDFOperatorTable.h>
#import <Onyx2D/O2PDFScanner.h>
#import <Onyx2D/O2PDFDocument.h>
#import <Onyx2D/O2PDFDictionary.h>
#import <Onyx2D/O2PDFArray.h>
#import <Onyx2D/O2Context.h>
#import <Onyx2D/O2Image.h>
#import <Onyx2D/O2ColorSpace.h>
#import <Onyx2D/O2DataProvider.h>
#import <Foundation/NSData.h>
#import <Foundation/NSException.h>

#include <math.h>
#include <string.h>
#include <fpdfview.h>
#include <fpdf_edit.h>
#include <fpdf_transformpage.h>

@implementation O2PDFPage

- initWithDocument:(O2PDFDocument *)document pageNumber:(int)pageNumber dictionary:(O2PDFDictionary *)dictionary {
   _document = [document retain];
   _pageNumber = pageNumber;
   _dictionary = [dictionary retain];
   return self;
}

- (void)dealloc {
   [_document release];
   [_dictionary release];
   [super dealloc];
}

+ (O2PDFPage *)pdfPageWithDocument:(O2PDFDocument *)document pageNumber:(int)pageNumber dictionary:(O2PDFDictionary *)dictionary {
   return [[[self alloc] initWithDocument:document pageNumber:pageNumber dictionary:dictionary] autorelease];
}

- (O2PDFDocument *)document {
   return _document;
}

- (int)pageNumber {
   return _pageNumber;
}

- (O2PDFDictionary *)dictionary {
   return _dictionary;
}

BOOL O2PDFGetPageObjectForKey(O2PDFPage *page, const char *key, O2PDFObject **object) {
   O2PDFDictionary *dictionary = [page dictionary];
   if (dictionary == nil)
      return NO;

   do {
      O2PDFObject *check;

      if ([dictionary getObjectForKey:key value:&check]) {
         *object = check;
         return YES;
      }

   } while ([dictionary getDictionaryForKey:"Parent" value:&dictionary]);

   return NO;
}

BOOL O2PDFGetPageArrayForKey(O2PDFPage *page, const char *key, O2PDFArray **arrayp) {
   O2PDFObject *check;

   if (!O2PDFGetPageObjectForKey(page, key, &check))
      return NO;

   return [check checkForType:kO2PDFObjectTypeArray value:arrayp];
}

static BOOL O2PDFQueryPDFiumBox(FPDF_PAGE fpage, O2PDFBox box, O2Rect *rect) {
   float left = 0, bottom = 0, right = 0, top = 0;
   FPDF_BOOL ok = 0;

   switch (box) {
      case kO2PDFMediaBox: ok = FPDFPage_GetMediaBox(fpage, &left, &bottom, &right, &top); break;
      case kO2PDFCropBox:  ok = FPDFPage_GetCropBox(fpage, &left, &bottom, &right, &top);  break;
      case kO2PDFBleedBox: ok = FPDFPage_GetBleedBox(fpage, &left, &bottom, &right, &top); break;
      case kO2PDFTrimBox:  ok = FPDFPage_GetTrimBox(fpage, &left, &bottom, &right, &top);  break;
      case kO2PDFArtBox:   ok = FPDFPage_GetArtBox(fpage, &left, &bottom, &right, &top);   break;
   }

   if (!ok) {
      if (box == kO2PDFMediaBox) {
         float w = FPDF_GetPageWidthF(fpage);
         float h = FPDF_GetPageHeightF(fpage);
         if (w <= 0 || h <= 0)
            return NO;
         rect->origin.x = 0;
         rect->origin.y = 0;
         rect->size.width = w;
         rect->size.height = h;
         return YES;
      }
      if (box == kO2PDFCropBox)
         return O2PDFQueryPDFiumBox(fpage, kO2PDFMediaBox, rect);
      return O2PDFQueryPDFiumBox(fpage, kO2PDFCropBox, rect);
   }

   rect->origin.x = left;
   rect->origin.y = bottom;
   rect->size.width = right - left;
   rect->size.height = top - bottom;
   return YES;
}

- (BOOL)getRect:(O2Rect *)rect forBox:(O2PDFBox)box {
   if (rect == NULL)
      return NO;

   [_document lockPDFium];
   FPDF_DOCUMENT fdoc = (FPDF_DOCUMENT)[_document fpdfDocument];
   if (fdoc != NULL && _pageNumber >= 1) {
      FPDF_PAGE fpage = FPDF_LoadPage(fdoc, _pageNumber - 1);
      if (fpage != NULL) {
         BOOL ok = O2PDFQueryPDFiumBox(fpage, box, rect);
         FPDF_ClosePage(fpage);
         [_document unlockPDFium];
         return ok;
      }
   }
   [_document unlockPDFium];

   const char *string = NULL;
   O2PDFArray *array;
   O2PDFReal *numbers;
   unsigned count;

   switch (box) {
      case kO2PDFMediaBox: string = "MediaBox"; break;
      case kO2PDFCropBox:  string = "CropBox"; break;
      case kO2PDFBleedBox: string = "BleedBox"; break;
      case kO2PDFTrimBox:  string = "TrimBox"; break;
      case kO2PDFArtBox:   string = "ArtBox"; break;
   }

   if (string == NULL)
      return NO;
   if (!O2PDFGetPageArrayForKey(self, string, &array)) {
      if (box == kO2PDFMediaBox)
         return NO;
      if (box == kO2PDFCropBox)
         return [self getRect:rect forBox:kO2PDFMediaBox];
      return [self getRect:rect forBox:kO2PDFCropBox];
   }

   if (![array getNumbers:&numbers count:&count])
      return NO;

   if (count != 4) {
      NSZoneFree(NULL, numbers);
      return NO;
   }

   rect->origin.x = numbers[0];
   rect->origin.y = numbers[1];
   rect->size.width = numbers[2] - numbers[0];
   rect->size.height = numbers[3] - numbers[1];

   NSZoneFree(NULL, numbers);
   return YES;
}

- (int)rotationAngle {
   [_document lockPDFium];
   FPDF_DOCUMENT fdoc = (FPDF_DOCUMENT)[_document fpdfDocument];
   if (fdoc != NULL && _pageNumber >= 1) {
      FPDF_PAGE fpage = FPDF_LoadPage(fdoc, _pageNumber - 1);
      if (fpage != NULL) {
         int rot = FPDFPage_GetRotation(fpage);
         FPDF_ClosePage(fpage);
         [_document unlockPDFium];
         return (rot & 3) * 90;
      }
   }
   [_document unlockPDFium];

   O2PDFObject *object;
   O2PDFInteger value;

   if (O2PDFGetPageObjectForKey(self, "Rotate", &object) &&
       [object checkForType:kO2PDFObjectTypeInteger value:&value])
      return (int)value;
   return 0;
}

O2AffineTransform O2PDFPageGetDrawingTransform(O2PDFPageRef self, O2PDFBox box, O2Rect rect, int clockwiseDegrees, bool preserveAspectRatio) {
   O2AffineTransform result = O2AffineTransformIdentity;
   O2Rect boxRect, mediaRect;
   O2Float ra = 1, rb = 0, rc = 0, rd = 1;
   O2Float sx, sy, bcx, bcy, cx, cy;
   int rotation;

   if (![self getRect:&boxRect forBox:box])
      return result;
   if ([self getRect:&mediaRect forBox:kO2PDFMediaBox])
      boxRect = O2RectIntersection(boxRect, mediaRect);

   rotation = ([self rotationAngle] + clockwiseDegrees) % 360;
   if (rotation < 0)
      rotation += 360;
   rotation -= rotation % 90;

   O2Float rotWidth = boxRect.size.width, rotHeight = boxRect.size.height;
   if (rotation == 90 || rotation == 270) {
      O2Float swap = rotWidth; rotWidth = rotHeight; rotHeight = swap;
   }

   sx = rotWidth > 0 ? rect.size.width / rotWidth : 0;
   sy = rotHeight > 0 ? rect.size.height / rotHeight : 0;
   if (sx > 1) sx = 1;
   if (sy > 1) sy = 1;
   if (preserveAspectRatio) {
      O2Float scale = sx < sy ? sx : sy;
      sx = scale; sy = scale;
   }

   switch (rotation) {
      case 90:  ra = 0; rb = -1; rc = 1; rd = 0; break;
      case 180: ra = -1; rb = 0; rc = 0; rd = -1; break;
      case 270: ra = 0; rb = 1; rc = -1; rd = 0; break;
      default: break;
   }

   result.a = sx * ra;
   result.b = sy * rb;
   result.c = sx * rc;
   result.d = sy * rd;

   bcx = boxRect.origin.x + boxRect.size.width / 2;
   bcy = boxRect.origin.y + boxRect.size.height / 2;
   cx = rect.origin.x + rect.size.width / 2;
   cy = rect.origin.y + rect.size.height / 2;
   result.tx = cx - (result.a * bcx + result.c * bcy);
   result.ty = cy - (result.b * bcx + result.d * bcy);

   return result;
}

- (void)drawInContext:(O2Context *)context {
   if (context == nil)
      return;

   O2Rect cropRect = O2RectZero;
   O2Rect mediaRect = O2RectZero;
   BOOL hasMedia = [self getRect:&mediaRect forBox:kO2PDFMediaBox];
   BOOL hasCrop = [self getRect:&cropRect forBox:kO2PDFCropBox];
   if (!hasCrop)
      cropRect = mediaRect;
   if (hasMedia && hasCrop)
      cropRect = O2RectIntersection(cropRect, mediaRect);
   if (cropRect.size.width <= 0 || cropRect.size.height <= 0)
      return;

   /* Compute effective device-space pixel scale (supports 1x, 2x HiDPI, zoom, etc.) */
   O2AffineTransform devTx = O2ContextGetUserSpaceToDeviceSpaceTransform(context);
   double sx = hypot((double)devTx.a, (double)devTx.b);
   double sy = hypot((double)devTx.c, (double)devTx.d);
   if (sx < 0.01) sx = 1.0;
   if (sy < 0.01) sy = 1.0;

   int bmpW = (int)ceil((double)cropRect.size.width * sx);
   int bmpH = (int)ceil((double)cropRect.size.height * sy);
   if (bmpW < 1) bmpW = 1;
   if (bmpH < 1) bmpH = 1;
   /* Cap maximum raster dimension to avoid excessive allocations */
   const int kMaxDim = 8192;
   if (bmpW > kMaxDim || bmpH > kMaxDim) {
      double clamp = (double)kMaxDim / (double)(bmpW > bmpH ? bmpW : bmpH);
      bmpW = (int)ceil((double)bmpW * clamp);
      bmpH = (int)ceil((double)bmpH * clamp);
      if (bmpW < 1) bmpW = 1;
      if (bmpH < 1) bmpH = 1;
   }

   NSData *pixelData = nil;
   int stride = 0;

   [_document lockPDFium];
   FPDF_DOCUMENT fdoc = (FPDF_DOCUMENT)[_document fpdfDocument];
   if (fdoc != NULL && _pageNumber >= 1) {
      FPDF_PAGE fpage = FPDF_LoadPage(fdoc, _pageNumber - 1);
      if (fpage != NULL) {
         FPDF_BITMAP bitmap = FPDFBitmap_CreateEx(bmpW, bmpH, FPDFBitmap_BGRA, NULL, 0);
         if (bitmap != NULL) {
            /* Fill transparent so PDF page transparency/SMask composites over context background */
            FPDFBitmap_FillRect(bitmap, 0, 0, bmpW, bmpH, 0x00000000);
            /* Undo intrinsic page /Rotate so CTM (e.g. CGPDFPageGetDrawingTransform) controls rotation */
            int pageRot = FPDFPage_GetRotation(fpage);
            int undoRot = (4 - (pageRot & 3)) & 3;
            FPDF_RenderPageBitmap(bitmap, fpage, 0, 0, bmpW, bmpH, undoRot, FPDF_ANNOT);

            const void *buf = FPDFBitmap_GetBuffer(bitmap);
            stride = FPDFBitmap_GetStride(bitmap);
            if (buf != NULL && stride > 0) {
               /* Premultiply BGRA in a copy so O2Image kO2ImageAlphaPremultipliedFirst composites cleanly */
               size_t totalBytes = (size_t)stride * (size_t)bmpH;
               NSMutableData *copy = [[NSMutableData alloc] initWithBytes:buf length:totalBytes];
               uint8_t *px = (uint8_t *)[copy mutableBytes];
               for (int y = 0; y < bmpH; y++) {
                  uint8_t *row = px + (size_t)y * (size_t)stride;
                  for (int x = 0; x < bmpW; x++) {
                     uint8_t a = row[x * 4 + 3];
                     if (a == 0) {
                        row[x * 4 + 0] = 0;
                        row[x * 4 + 1] = 0;
                        row[x * 4 + 2] = 0;
                     } else if (a < 255) {
                        row[x * 4 + 0] = (uint8_t)(((unsigned)row[x * 4 + 0] * a + 127) / 255);
                        row[x * 4 + 1] = (uint8_t)(((unsigned)row[x * 4 + 1] * a + 127) / 255);
                        row[x * 4 + 2] = (uint8_t)(((unsigned)row[x * 4 + 2] * a + 127) / 255);
                     }
                  }
               }
               pixelData = copy;
            }
            FPDFBitmap_Destroy(bitmap);
         }
         FPDF_ClosePage(fpage);
      }
   }
   [_document unlockPDFium];

   if (pixelData != nil) {
      O2ColorSpaceRef cs = O2ColorSpaceCreateDeviceRGB();
      O2DataProviderRef dp = O2DataProviderCreateWithCFData((CFDataRef)pixelData);
      O2ImageRef img = O2ImageCreate((size_t)bmpW, (size_t)bmpH, 8, 32, (size_t)stride, cs,
                                     kO2ImageAlphaPremultipliedFirst | kO2BitmapByteOrder32Little,
                                     dp, NULL, YES, kO2RenderingIntentDefault);
      if (img != NULL) {
         O2ContextDrawImage(context, cropRect, img);
         O2ImageRelease(img);
      }
      O2DataProviderRelease(dp);
      O2ColorSpaceRelease(cs);
      [pixelData release];
      return;
   }

   /* Legacy fallback if PDFium handle is absent */
   if (_dictionary != nil) {
      @try {
         O2PDFContentStream *contentStream = [[[O2PDFContentStream alloc] initWithPage:self] autorelease];
         O2PDFOperatorTable *operatorTable = [O2PDFOperatorTable renderingOperatorTable];
         O2PDFScanner *scanner = [[[O2PDFScanner alloc] initWithContentStream:contentStream operatorTable:operatorTable info:context] autorelease];
         [scanner scan];
      } @catch (NSException *exception) {
         (void)exception;
      }
   }
}

@end
