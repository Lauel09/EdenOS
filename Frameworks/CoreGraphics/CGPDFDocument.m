/* Copyright(c) 2008 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files(the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <CoreGraphics/CoreGraphics.h>
#import <Onyx2D/O2PDFDocument.h>
#import <Onyx2D/O2PDFPage.h>
#import <Onyx2D/O2PDFDictionary.h>
#import <Onyx2D/O2PDFString.h>
#import <Foundation/NSData.h>
#import <Foundation/NSURL.h>
#import <objc/runtime.h>
#include <stdio.h>
#include <stdlib.h>

CGPDFDocumentRef CGPDFDocumentRetain(CGPDFDocumentRef self) {
   return [self retain];
}

void CGPDFDocumentRelease(CGPDFDocumentRef self) {
   [self release];
}

CGPDFDocumentRef CGPDFDocumentCreateWithProvider(CGDataProviderRef provider) {
   return [[O2PDFDocument alloc] initWithDataProvider:provider];
}

size_t CGPDFDocumentGetNumberOfPages(CGPDFDocumentRef self) {
   return [self pageCount];
}

CGPDFPageRef CGPDFDocumentGetPage(CGPDFDocumentRef self,size_t pageNumber) {
   return [self pageAtNumber:pageNumber];
}

CGPDFDocumentRef CGPDFDocumentCreateWithURL(CFURLRef url) {
   if(url==NULL)
    return NULL;
   /* CFURL is not toll-free bridged to NSURL here, so resolve the file
      path through CF instead of messaging the CF object as NSURL. */
   char path[1024];
   NSData *data=nil;
   if(CFURLGetFileSystemRepresentation(url,true,(UInt8 *)path,sizeof path))
    data=[NSData dataWithContentsOfFile:[NSString stringWithUTF8String:path]];
   if(data==nil)
    data=[NSData dataWithContentsOfURL:(NSURL *)url];
   if(data==nil)
    return NULL;
   return [[O2PDFDocument alloc] initWithData:data];
}

void CGPDFDocumentGetVersion(CGPDFDocumentRef self, int *majorVersion, int *minorVersion) {
   O2PDFString *version = nil;
   Ivar iv = class_getInstanceVariable([O2PDFDocument class], "_version");
   if (iv != NULL)
       version = object_getIvar((id)self, iv);
   int major = 0, minor = 0;
   if (version != nil) {
       const unsigned char *bytes = O2PDFStringGetBytePtr(version);
       size_t length = O2PDFStringGetLength(version);
       char buf[16];
       size_t n = length < sizeof buf - 1 ? length : sizeof buf - 1;
       for (size_t i = 0; i < n; i++)
           buf[i] = (char)bytes[i];
       buf[n] = 0;
       sscanf(buf, "%d.%d", &major, &minor);
   }
   if (majorVersion)
       *majorVersion = major;
   if (minorVersion)
       *minorVersion = minor;
}

bool CGPDFDocumentIsEncrypted(CGPDFDocumentRef self) {
   return [self encryptDictionary] != nil ? true : false;
}

bool CGPDFDocumentUnlockWithPassword(CGPDFDocumentRef self, const char *password) {
   if (!CGPDFDocumentIsEncrypted(self))
    return true;
   fprintf(stderr, "EDEN-UNIMPL: CGPDFDocumentUnlockWithPassword: PDF decryption not implemented\n");
   return false;
}

bool CGPDFDocumentIsUnlocked(CGPDFDocumentRef self) {
   return !CGPDFDocumentIsEncrypted(self);
}

static CGPDFInteger documentPermissions(CGPDFDocumentRef self, CGPDFInteger allAllowed) {
   O2PDFDictionary *encrypt = [self encryptDictionary];
   O2PDFInteger p;
   if (encrypt == nil)
    return allAllowed;
   if (![encrypt getIntegerForKey:"P" value:&p])
    return allAllowed;
   return p;
}

bool CGPDFDocumentAllowsPrinting(CGPDFDocumentRef self) {
   return (documentPermissions(self, -4) & 4) != 0 ? true : false;
}

bool CGPDFDocumentAllowsCopying(CGPDFDocumentRef self) {
   return (documentPermissions(self, -4) & 16) != 0 ? true : false;
}

CGPDFDictionaryRef CGPDFDocumentGetCatalog(CGPDFDocumentRef self) {
   return (CGPDFDictionaryRef)[self catalog];
}

CGPDFDictionaryRef CGPDFDocumentGetInfo(CGPDFDocumentRef self) {
   return (CGPDFDictionaryRef)[self infoDictionary];
}

static CGRect documentBox(CGPDFDocumentRef self, int pageNumber, int box) {
   static const char *names[5] = { "MediaBox", "CropBox", "BleedBox", "TrimBox", "ArtBox" };
   CGRect result = CGRectZero;
   O2PDFPage *page = [self pageAtNumber:pageNumber];
   CGPDFDictionaryRef dictionary;
   CGPDFArrayRef array;
   CGPDFReal numbers[4];
   if (page == nil)
    return result;
   dictionary = CGPDFPageGetDictionary(page);
   if (dictionary == NULL || box < 0 || box > 4 ||
       !CGPDFDictionaryGetArray(dictionary, names[box], &array))
    return result;
   for (size_t i = 0; i < 4; i++)
    if (!CGPDFArrayGetNumber(array, i, &numbers[i]))
     return result;
   /* The host fills the CGRect fields with the four array numbers as-is
      (origin=(n0,n1), size=(n2,n3)), it does not convert corners to size. */
   result.origin.x = numbers[0];
   result.origin.y = numbers[1];
   result.size.width = numbers[2];
   result.size.height = numbers[3];
   return result;
}

CGRect CGPDFDocumentGetMediaBox(CGPDFDocumentRef self, int pageNumber) { return documentBox(self, pageNumber, 0); }
CGRect CGPDFDocumentGetCropBox(CGPDFDocumentRef self, int pageNumber) { return documentBox(self, pageNumber, 1); }
CGRect CGPDFDocumentGetBleedBox(CGPDFDocumentRef self, int pageNumber) { return documentBox(self, pageNumber, 2); }
CGRect CGPDFDocumentGetTrimBox(CGPDFDocumentRef self, int pageNumber) { return documentBox(self, pageNumber, 3); }
CGRect CGPDFDocumentGetArtBox(CGPDFDocumentRef self, int pageNumber) { return documentBox(self, pageNumber, 4); }

int CGPDFDocumentGetRotationAngle(CGPDFDocumentRef self, int pageNumber) {
   O2PDFPage *page = [self pageAtNumber:pageNumber];
   return page != nil ? [page rotationAngle] : 0;
}
