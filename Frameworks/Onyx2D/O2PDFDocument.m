/* Copyright (c) 2007 Christopher J. W. Lloyd
 * Modifications for PDFium backing: SPDX-License-Identifier: MPL-2.0
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Onyx2D/O2PDFDocument.h>

#import <Onyx2D/O2PDFPage.h>
#import <Onyx2D/O2PDFxref.h>
#import <Onyx2D/O2PDFDictionary.h>
#import <Onyx2D/O2PDFArray.h>
#import <Onyx2D/O2PDFString.h>
#import <Onyx2D/O2PDFScanner.h>
#import <Onyx2D/O2DataProvider.h>
#import <Foundation/NSException.h>

#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <fpdfview.h>

static pthread_once_t sO2PDFiumInitOnce = PTHREAD_ONCE_INIT;
static const char *sO2PDFiumFontPaths[] = {
   "/System/Library/Fonts",
   "/System/Library/Fonts/TTF",
   "/System/Library/Fonts/Supplemental",
   "/Library/Fonts",
   "/usr/share/fonts",
   NULL
};

static void O2PDFEnsurePDFiumInitialized(void) {
   FPDF_LIBRARY_CONFIG config;
   memset(&config, 0, sizeof(config));
   config.version = 2;
   config.m_pUserFontPaths = sO2PDFiumFontPaths;
   config.m_pIsolate = NULL;
   config.m_v8EmbedderSlot = 0;
   FPDF_InitLibraryWithConfig(&config);
}

@implementation O2PDFDocument

- (void)_updateVersionFromPDFium {
   if (_fpdfDoc == NULL)
      return;
   int fv = 0;
   if (FPDF_GetFileVersion((FPDF_DOCUMENT)_fpdfDoc, &fv) && fv > 0) {
      _pdfiumVersion = fv;
      if (_version == nil) {
         char buf[16];
         snprintf(buf, sizeof(buf), "%d.%d", fv / 10, fv % 10);
         _version = [[O2PDFString pdfObjectWithCString:buf] retain];
      }
   }
}

- initWithData:(NSData *)data {
   if (data == nil || [data length] == 0) {
      [self dealloc];
      return nil;
   }

   pthread_once(&sO2PDFiumInitOnce, O2PDFEnsurePDFiumInitialized);

   pthread_mutexattr_t attr;
   pthread_mutexattr_init(&attr);
   pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
   pthread_mutex_init(&_pdfiumLock, &attr);
   pthread_mutexattr_destroy(&attr);
   _pdfiumLockInit = YES;

   _data = [data copy];
   _fpdfDoc = NULL;
   _pdfiumEncrypted = NO;
   _pdfiumUnlocked = NO;
   _pdfiumOwnerUnlocked = NO;
   _pdfiumVersion = 0;

   if (O2PDFScanVersion([_data bytes], [_data length], &_version)) {
      [_version retain];
   }

   FPDF_DOCUMENT doc = FPDF_LoadMemDocument64([_data bytes], [_data length], NULL);
   if (doc != NULL) {
      _fpdfDoc = doc;
      _pdfiumUnlocked = YES;
      int secRev = FPDF_GetSecurityHandlerRevision(doc);
      _pdfiumEncrypted = (secRev >= 0);
      [self _updateVersionFromPDFium];
   } else {
      unsigned long err = FPDF_GetLastError();
      if (err == FPDF_ERR_PASSWORD) {
         _pdfiumEncrypted = YES;
         _pdfiumUnlocked = NO;
      } else {
         /* Fall back to legacy parser only if PDFium rejected it and legacy succeeds */
         BOOL legacyOk = NO;
         if (_version != nil) {
            @try {
               legacyOk = O2PDFParse_xref(_data, &_xref);
            } @catch (NSException *exception) {
               (void)exception;
               legacyOk = NO;
               _xref = nil;
            }
         }
         if (!legacyOk || _xref == nil) {
            [self release];
            return nil;
         }
         [_xref retain];
         return self;
      }
   }

   /* Best-effort legacy xref parse for CGPDFDictionary/Array/Stream catalog/info inspection
      on classic PDFs; never fail document load on PDF 1.5+ XRef streams or AES-256 docs. */
   if (_xref == nil && _version != nil && !_pdfiumEncrypted) {
      O2PDFxref *legacyXref = nil;
      BOOL legacyOk = NO;
      @try {
         legacyOk = O2PDFParse_xref(_data, &legacyXref);
      } @catch (NSException *exception) {
         (void)exception;
         legacyOk = NO;
         legacyXref = nil;
      }
      if (legacyOk && legacyXref != nil) {
         _xref = [legacyXref retain];
      }
   }

   return self;
}

- initWithDataProvider:(O2DataProvider *)provider {
   if (provider == nil) {
      [self dealloc];
      return nil;
   }
   return [self initWithData:[provider data]];
}

- (void)dealloc {
   if (_pdfiumLockInit) {
      pthread_mutex_lock(&_pdfiumLock);
      if (_fpdfDoc != NULL) {
         FPDF_CloseDocument((FPDF_DOCUMENT)_fpdfDoc);
         _fpdfDoc = NULL;
      }
      pthread_mutex_unlock(&_pdfiumLock);
      pthread_mutex_destroy(&_pdfiumLock);
      _pdfiumLockInit = NO;
   }
   [_data release];
   [_version release];
   [_xref release];
   [super dealloc];
}

- (void *)fpdfDocument {
   return _fpdfDoc;
}

- (void)lockPDFium {
   if (_pdfiumLockInit)
      pthread_mutex_lock(&_pdfiumLock);
}

- (void)unlockPDFium {
   if (_pdfiumLockInit)
      pthread_mutex_unlock(&_pdfiumLock);
}

- (O2PDFxref *)xref {
   return _xref;
}

- (O2PDFDictionary *)trailer {
   return [_xref trailer];
}

- (O2PDFDictionary *)catalog {
   O2PDFDictionary *result = nil;

   if (![[self trailer] getDictionaryForKey:"Root" value:&result])
      return nil;

   return result;
}

- (O2PDFDictionary *)infoDictionary {
   O2PDFDictionary *result = nil;

   if (![[self trailer] getDictionaryForKey:"Info" value:&result])
      return nil;

   return result;
}

- (O2PDFDictionary *)encryptDictionary {
   O2PDFDictionary *result = nil;

   if (![[self trailer] getDictionaryForKey:"Encrypt" value:&result])
      return nil;

   return result;
}

- (BOOL)isEncrypted {
   if (_pdfiumEncrypted)
      return YES;
   if (_xref != nil)
      return [_xref isEncrypted];
   return NO;
}

- (BOOL)isUnlocked {
   if (_fpdfDoc != NULL)
      return _pdfiumUnlocked;
   if (_pdfiumEncrypted)
      return NO;
   if (_xref != nil)
      return [_xref isUnlocked];
   return NO;
}

- (BOOL)isOwnerUnlocked {
   if (_pdfiumOwnerUnlocked)
      return YES;
   if (_xref != nil)
      return [_xref isOwnerUnlocked];
   return NO;
}

- (BOOL)unlockWithPassword:(const char *)password {
   BOOL ok = NO;
   [self lockPDFium];
   if (!_pdfiumEncrypted && _fpdfDoc != NULL) {
      ok = YES;
   } else if (_data != nil) {
      FPDF_DOCUMENT doc = FPDF_LoadMemDocument64([_data bytes], [_data length], password ? password : "");
      if (doc != NULL) {
         if (_fpdfDoc != NULL)
            FPDF_CloseDocument((FPDF_DOCUMENT)_fpdfDoc);
         _fpdfDoc = doc;
         _pdfiumUnlocked = YES;
         unsigned long perms = FPDF_GetDocPermissions(doc);
         if (perms == 0xFFFFFFFFUL)
            _pdfiumOwnerUnlocked = YES;
         [self _updateVersionFromPDFium];
         ok = YES;
      }
   }
   [self unlockPDFium];

   if (_xref != nil) {
      BOOL xrefOk = [_xref unlockWithPassword:password];
      if (!ok)
         ok = xrefOk;
   }
   return ok;
}

- (int)permissions {
   [self lockPDFium];
   if (_fpdfDoc != NULL) {
      int perms = (int)FPDF_GetDocPermissions((FPDF_DOCUMENT)_fpdfDoc);
      [self unlockPDFium];
      return perms;
   }
   [self unlockPDFium];
   if (_xref != nil)
      return [_xref permissions];
   return 0;
}

- (void)getMajorVersion:(int *)majorVersion minorVersion:(int *)minorVersion {
   int major = 0, minor = 0;
   [self lockPDFium];
   if (_pdfiumVersion > 0) {
      major = _pdfiumVersion / 10;
      minor = _pdfiumVersion % 10;
   } else if (_version != nil) {
      const unsigned char *bytes = O2PDFStringGetBytePtr(_version);
      size_t length = O2PDFStringGetLength(_version);
      char buf[16];
      size_t n = length < sizeof(buf) - 1 ? length : sizeof(buf) - 1;
      for (size_t i = 0; i < n; i++)
         buf[i] = (char)bytes[i];
      buf[n] = 0;
      sscanf(buf, "%d.%d", &major, &minor);
   }
   [self unlockPDFium];
   if (majorVersion)
      *majorVersion = major;
   if (minorVersion)
      *minorVersion = minor;
}

- (O2PDFDictionary *)pagesRoot {
   O2PDFDictionary *result = nil;

   if (![[self catalog] getDictionaryForKey:"Pages" value:&result])
      return nil;

   return result;
}

- (int)pageCount {
   [self lockPDFium];
   if (_fpdfDoc != NULL) {
      int count = FPDF_GetPageCount((FPDF_DOCUMENT)_fpdfDoc);
      [self unlockPDFium];
      return count > 0 ? count : 0;
   }
   [self unlockPDFium];

   O2PDFInteger result = 0;
   if (![[self pagesRoot] getIntegerForKey:"Count" value:&result])
      return 0;
   return (int)result;
}

- (O2PDFDictionary *)_legacyPageDictionaryAtIndex:(int)pageIndex pages:(O2PDFDictionary *)pages pagesOffset:(int)pagesOffset {
   O2PDFArray *kids = nil;
   O2PDFInteger i, kidsCount, pageCount;

   if (pages == nil)
      return nil;
   if (![pages getArrayForKey:"Kids" value:&kids])
      return nil;
   if (![pages getIntegerForKey:"Count" value:&pageCount])
      return nil;

   kidsCount = [kids count];
   for (i = 0; i < kidsCount; i++) {
      O2PDFDictionary *check = nil;
      const char *type = NULL;

      if (![kids getDictionaryAtIndex:i value:&check])
         return nil;
      if (![check getNameForKey:"Type" value:&type])
         return nil;

      if (strcmp(type, "Page") == 0) {
         if (pagesOffset == pageIndex)
            return check;
         pagesOffset++;
      } else if (strcmp(type, "Pages") == 0) {
         O2PDFDictionary *found = [self _legacyPageDictionaryAtIndex:pageIndex pages:check pagesOffset:pagesOffset];
         if (found != nil)
            return found;
         O2PDFInteger checkCount = 0;
         if (![check getIntegerForKey:"Count" value:&checkCount])
            return nil;
         pagesOffset += (int)checkCount;
      } else {
         return nil;
      }
   }
   return nil;
}

- (O2PDFPage *)pageAtNumber:(int)pageNumber {
   int count = [self pageCount];
   if (pageNumber < 1 || pageNumber > count)
      return nil;

   O2PDFDictionary *dict = nil;
   if (_fpdfDoc == NULL && _xref != nil) {
      O2PDFDictionary *pages = [self pagesRoot];
      if (pages != nil)
         dict = [self _legacyPageDictionaryAtIndex:pageNumber - 1 pages:pages pagesOffset:0];
   }

   return [O2PDFPage pdfPageWithDocument:self pageNumber:pageNumber dictionary:dict];
}

@end
