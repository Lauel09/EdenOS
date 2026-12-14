/* Copyright(c) 2008 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files(the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <CoreGraphics/CoreGraphics.h>
#import <Onyx2D/O2PDFDocument.h>
#import <Onyx2D/O2PDFPage.h>
#import <Onyx2D/O2PDFDictionary.h>
#import <Onyx2D/O2PDFArray.h>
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

const CFStringRef kCGPDFOutlineTitle=(CFStringRef)@"Title";
const CFStringRef kCGPDFOutlineChildren=(CFStringRef)@"Children";
const CFStringRef kCGPDFOutlineDestination=(CFStringRef)@"Destination";
const CFStringRef kCGPDFOutlineDestinationRect=(CFStringRef)@"DestinationRect";

bool CGPDFDocumentIsEncrypted(CGPDFDocumentRef self) {
   return [self isEncrypted];
}

bool CGPDFDocumentUnlockWithPassword(CGPDFDocumentRef self, const char *password) {
   return [self unlockWithPassword:password];
}

bool CGPDFDocumentIsUnlocked(CGPDFDocumentRef self) {
   return [self isUnlocked];
}

CGPDFAccessPermissions CGPDFDocumentGetAccessPermissions(CGPDFDocumentRef self) {
   CGPDFAccessPermissions result = 0;
   int p;

   if (!CGPDFDocumentIsEncrypted(self))
    return 255;
   if (!CGPDFDocumentIsUnlocked(self))
    return 0;
   if ([self isOwnerUnlocked])
    return 255;
   p = [self permissions];
   if (p & (4 | 2048))
    result |= kCGPDFAllowsLowQualityPrinting | kCGPDFAllowsHighQualityPrinting;
   if (p & (8 | 32 | 256 | 1024))
    result |= kCGPDFAllowsDocumentChanges;
   if (p & (8 | 1024))
    result |= kCGPDFAllowsDocumentAssembly;
   if (p & 16)
    result |= kCGPDFAllowsContentCopying | kCGPDFAllowsContentAccessibility;
   if (p & 512)
    result |= kCGPDFAllowsContentAccessibility;
   if (p & 32)
    result |= kCGPDFAllowsCommenting;
   if (p & 256)
    result |= kCGPDFAllowsFormFieldEntry;
   return result;
}

bool CGPDFDocumentAllowsPrinting(CGPDFDocumentRef self) {
   return (CGPDFDocumentGetAccessPermissions(self) & (kCGPDFAllowsLowQualityPrinting | kCGPDFAllowsHighQualityPrinting)) != 0;
}

bool CGPDFDocumentAllowsCopying(CGPDFDocumentRef self) {
   return (CGPDFDocumentGetAccessPermissions(self) & kCGPDFAllowsContentCopying) != 0;
}

CGPDFArrayRef CGPDFDocumentGetID(CGPDFDocumentRef self) {
   O2PDFArray *result = nil;

   [[self trailer] getArrayForKey:"ID" value:&result];
   return (CGPDFArrayRef)result;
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

static CFStringRef outlineTitle(O2PDFString *string) {
   const unsigned char *bytes = O2PDFStringGetBytePtr(string);
   size_t length = O2PDFStringGetLength(string);

   if (length >= 2 && bytes[0] == 0xFE && bytes[1] == 0xFF)
    return CFStringCreateWithBytes(NULL, bytes + 2, length - 2, kCFStringEncodingUTF16BE, false);
   return CFStringCreateWithBytes(NULL, bytes, length, kCFStringEncodingUTF8, false);
}

static int outlinePageNumber(CGPDFDocumentRef self, O2PDFDictionary *target) {
   size_t count = CGPDFDocumentGetNumberOfPages(self);

   for (size_t i = 1; i <= count; i++) {
    CGPDFPageRef page = CGPDFDocumentGetPage(self, i);

    if (page != NULL && (O2PDFDictionary *)CGPDFPageGetDictionary(page) == target)
     return (int)i;
   }
   return 0;
}

static void outlineDestination(CGPDFDocumentRef self, O2PDFArray *destination, CFMutableDictionaryRef item) {
   O2PDFDictionary *page = nil;
   const char *type = NULL;

   if (destination == NULL || [destination count] < 1)
    return;
   if (![destination getDictionaryAtIndex:0 value:&page])
    return;
   int pageNumber = outlinePageNumber(self, page);
   if (pageNumber > 0) {
    CFNumberRef number = CFNumberCreate(NULL, kCFNumberIntType, &pageNumber);

    CFDictionarySetValue(item, kCGPDFOutlineDestination, number);
    CFRelease(number);
   }
   if ([destination getNameAtIndex:1 value:&type] && strcmp(type, "XYZ") == 0) {
    O2PDFReal x = 0, y = 0;

    [destination getNumberAtIndex:2 value:&x];
    [destination getNumberAtIndex:3 value:&y];
    CFDictionaryRef rect = CGRectCreateDictionaryRepresentation(CGRectMake(x, y, 0, 0));

    CFDictionarySetValue(item, kCGPDFOutlineDestinationRect, rect);
    CFRelease(rect);
   }
}

static void outlineAction(CGPDFDocumentRef self, O2PDFDictionary *action, CFMutableDictionaryRef item) {
   const char *type = NULL;

   if (![action getNameForKey:"S" value:&type])
    return;
   if (strcmp(type, "URI") == 0) {
    O2PDFString *uri = nil;

    if ([action getStringForKey:"URI" value:&uri]) {
     CFURLRef url = CFURLCreateWithBytes(NULL, O2PDFStringGetBytePtr(uri), O2PDFStringGetLength(uri), kCFStringEncodingUTF8, NULL);

     if (url != NULL) {
      CFDictionarySetValue(item, kCGPDFOutlineDestination, url);
      CFRelease(url);
     }
    }
   } else if (strcmp(type, "GoTo") == 0) {
    O2PDFArray *destination = nil;

    if ([action getArrayForKey:"D" value:&destination])
     outlineDestination(self, destination, item);
   }
}

static CFDictionaryRef outlineItem(CGPDFDocumentRef self, O2PDFDictionary *node);

static CFArrayRef outlineChildren(CGPDFDocumentRef self, O2PDFDictionary *parent) {
   O2PDFDictionary *child = nil;
   CFMutableArrayRef result;

   if (![parent getDictionaryForKey:"First" value:&child])
    return NULL;
   result = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
   while (child != nil) {
    CFDictionaryRef item = outlineItem(self, child);
    O2PDFDictionary *next = nil;

    if (item != NULL) {
     CFArrayAppendValue(result, item);
     CFRelease(item);
    }
    if (![child getDictionaryForKey:"Next" value:&next])
     break;
    child = next;
   }
   return result;
}

static CFDictionaryRef outlineItem(CGPDFDocumentRef self, O2PDFDictionary *node) {
   O2PDFString *title = nil;
   O2PDFArray *destination = nil;
   O2PDFDictionary *action = nil;
   CFMutableDictionaryRef item;

   if (![node getStringForKey:"Title" value:&title])
    return NULL;
   item = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
   CFStringRef titleString = outlineTitle(title);
   if (titleString != NULL) {
    CFDictionarySetValue(item, kCGPDFOutlineTitle, titleString);
    CFRelease(titleString);
   }
   if ([node getArrayForKey:"Dest" value:&destination])
    outlineDestination(self, destination, item);
   else if ([node getDictionaryForKey:"A" value:&action])
    outlineAction(self, action, item);
   if (!CFDictionaryContainsKey(item, kCGPDFOutlineDestination)) {
    CFRelease(item);
    return NULL;
   }
   CFArrayRef children = outlineChildren(self, node);
   if (children != NULL) {
    if (CFArrayGetCount(children) > 0)
     CFDictionarySetValue(item, kCGPDFOutlineChildren, children);
    CFRelease(children);
   }
   return item;
}

CFDictionaryRef CGPDFDocumentGetOutline(CGPDFDocumentRef self) {
   CGPDFDictionaryRef catalog = CGPDFDocumentGetCatalog(self);
   CGPDFDictionaryRef outlines = NULL;
   CFArrayRef children;
   CFMutableDictionaryRef root;

   if (catalog == NULL || !CGPDFDictionaryGetDictionary(catalog, "Outlines", &outlines))
    return NULL;
   children = outlineChildren(self, (O2PDFDictionary *)outlines);
   if (children == NULL)
    return NULL;
   root = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
   CFDictionarySetValue(root, kCGPDFOutlineChildren, children);
   CFRelease(children);
   return root;
}
