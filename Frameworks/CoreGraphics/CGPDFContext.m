/* Copyright (c) 2009 Christopher J. W. Lloyd <cjwl@objc.net>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files(the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <CoreGraphics/CGPDFContext.h>
#import <Onyx2D/O2PDFContext.h>
#import <Onyx2D/O2PDFArray.h>
#import <Onyx2D/O2PDFDictionary.h>
#import <Foundation/NSData.h>
#import <Foundation/NSString.h>
#import <Foundation/NSDictionary.h>
#include "../Libraries/Libsystem/eden_unimpl.h"
#include <string.h>
#include <stdio.h>

/* Values measured from the macOS host constants. */
const CFStringRef kCGPDFContextMediaBox=(CFStringRef)@"MediaBox";
const CFStringRef kCGPDFContextCropBox=(CFStringRef)@"CropBox";
const CFStringRef kCGPDFContextBleedBox=(CFStringRef)@"BleedBox";
const CFStringRef kCGPDFContextTrimBox=(CFStringRef)@"TrimBox";
const CFStringRef kCGPDFContextArtBox=(CFStringRef)@"ArtBox";
const CFStringRef kCGPDFContextTitle=(CFStringRef)@"kCGPDFContextTitle";
const CFStringRef kCGPDFContextAuthor=(CFStringRef)@"kCGPDFContextAuthor";
const CFStringRef kCGPDFContextSubject=(CFStringRef)@"kCGPDFContextSubject";
const CFStringRef kCGPDFContextKeywords=(CFStringRef)@"kCGPDFContextKeywords";
const CFStringRef kCGPDFContextCreator=(CFStringRef)@"kCGPDFContextCreator";
const CFStringRef kCGPDFContextOwnerPassword=(CFStringRef)@"kCGPDFContextOwnerPassword";
const CFStringRef kCGPDFContextUserPassword=(CFStringRef)@"kCGPDFContextUserPassword";
const CFStringRef kCGPDFContextEncryptionKeyLength=(CFStringRef)@"kCGPDFContextEncryptionKeyLength";
const CFStringRef kCGPDFContextAllowsPrinting=(CFStringRef)@"kCGPDFContextAllowsPrinting";
const CFStringRef kCGPDFContextAllowsCopying=(CFStringRef)@"kCGPDFContextAllowsCopying";
const CFStringRef kCGPDFContextAccessPermissions=(CFStringRef)@"kCGPDFContextAccessPermissions";
const CGPDFTagProperty kCGPDFTagPropertyActualText=(CGPDFTagProperty)@"CGPDFTagPropertyActualText";
const CGPDFTagProperty kCGPDFTagPropertyAlternativeText=(CGPDFTagProperty)@"CGPDFTagPropertyAlternativeText";
const CGPDFTagProperty kCGPDFTagPropertyTitleText=(CGPDFTagProperty)@"CGPDFTagPropertyTitleText";
const CGPDFTagProperty kCGPDFTagPropertyLanguageText=(CGPDFTagProperty)@"CGPDFTagPropertyLanguageText";

/* Page/document box values travel as CFData containing a CGRect by value. */
static bool Z2BoxFromInfo(CFDictionaryRef info,CFStringRef key,CGRect *rect) {
   if(info==NULL)
    return false;
   CFDataRef data=(CFDataRef)CFDictionaryGetValue(info,key);
   if(data==NULL || CFDataGetLength(data)!=sizeof(CGRect))
    return false;
   memcpy(rect,CFDataGetBytePtr(data),sizeof(CGRect));
   return true;
}

static O2Rect Z2O2Rect(CGRect rect) {
   return O2RectMake(rect.origin.x,rect.origin.y,rect.size.width,rect.size.height);
}

/* 0: absent, 1: ASCII string, -1: present but not a representable string */
static int Z2ASCIIString(CFDictionaryRef info,CFStringRef key,NSString **value) {
   *value=nil;
   if(info==NULL)
    return 0;
   CFTypeRef object=CFDictionaryGetValue(info,key);
   char buffer[512];

   if(object==NULL)
    return 0;
   if(CFGetTypeID(object)!=CFStringGetTypeID())
    return -1;
   if(!CFStringGetCString((CFStringRef)object,buffer,sizeof(buffer),kCFStringEncodingASCII))
    return -1;
   *value=[NSString stringWithUTF8String:buffer];
   return 1;
}

static void Z2SetInfoStrings(O2PDFContext *context,CFDictionaryRef auxiliaryInfo) {
   static const struct { CFStringRef key; const char *pdfKey; } keys[] = {
    { NULL, "Title" },
    { NULL, "Author" },
    { NULL, "Subject" },
    { NULL, "Keywords" },
    { NULL, "Creator" },
   };
   CFStringRef cgKeys[5] = { kCGPDFContextTitle, kCGPDFContextAuthor, kCGPDFContextSubject,
                            kCGPDFContextKeywords, kCGPDFContextCreator };
   if (auxiliaryInfo == NULL)
    return;
   for (unsigned i = 0; i < 5; i++) {
       CFStringRef value = (CFStringRef)CFDictionaryGetValue(auxiliaryInfo, cgKeys[i]);
       if (value != NULL && CFGetTypeID(value) == CFStringGetTypeID())
           [context setInfoString:(NSString *)value forKey:keys[i].pdfKey];
   }
}

CGContextRef CGPDFContextCreate(CGDataConsumerRef consumer,const CGRect *mediaBox,CFDictionaryRef auxiliaryInfo) {
   CGRect box;
   if(mediaBox!=NULL)
    box=*mediaBox;
   else if(!Z2BoxFromInfo(auxiliaryInfo,kCGPDFContextMediaBox,&box))
    box=CGRectMake(0,0,612,792);

   O2PDFContext *context=[[O2PDFContext alloc] initWithConsumer:consumer
       mediaBox:&(O2Rect){ box.origin.x, box.origin.y, box.size.width, box.size.height }
       auxiliaryInfo:(NSDictionary *)auxiliaryInfo];
   Z2SetInfoStrings(context,auxiliaryInfo);

   NSString *owner=nil;
   int ownerState=Z2ASCIIString(auxiliaryInfo,kCGPDFContextOwnerPassword,&owner);
   if(ownerState<0){
    [context release];
    return NULL;
   }
   if(owner!=nil){
    NSString *user=nil;
    if(Z2ASCIIString(auxiliaryInfo,kCGPDFContextUserPassword,&user)<0){
     [context release];
     return NULL;
    }
    int keyLength=0;
    CFTypeRef value=CFDictionaryGetValue(auxiliaryInfo,kCGPDFContextEncryptionKeyLength);
    if(value!=NULL && CFGetTypeID(value)==CFNumberGetTypeID())
     CFNumberGetValue((CFNumberRef)value,kCFNumberIntType,&keyLength);
    BOOL allowsPrinting=YES,allowsCopying=YES;
    value=CFDictionaryGetValue(auxiliaryInfo,kCGPDFContextAllowsPrinting);
    if(value!=NULL && CFGetTypeID(value)==CFBooleanGetTypeID())
     allowsPrinting=CFBooleanGetValue((CFBooleanRef)value);
    value=CFDictionaryGetValue(auxiliaryInfo,kCGPDFContextAllowsCopying);
    if(value!=NULL && CFGetTypeID(value)==CFBooleanGetTypeID())
     allowsCopying=CFBooleanGetValue((CFBooleanRef)value);
    int64_t permissions=-1;
    value=CFDictionaryGetValue(auxiliaryInfo,kCGPDFContextAccessPermissions);
    if(value!=NULL && CFGetTypeID(value)==CFNumberGetTypeID())
     CFNumberGetValue((CFNumberRef)value,kCFNumberSInt64Type,&permissions);
    if(![context setEncryptionWithOwnerPassword:owner userPassword:user keyLength:keyLength
        allowsPrinting:allowsPrinting allowsCopying:allowsCopying permissions:permissions]){
     [context release];
     return NULL;
    }
   }
   return context;
}

CGContextRef CGPDFContextCreateWithURL(CFURLRef url,const CGRect *mediaBox,CFDictionaryRef auxiliaryInfo) {
   if(url==NULL)
    return NULL;
   CGDataConsumerRef consumer=CGDataConsumerCreateWithURL(url);
   if(consumer==NULL)
    return NULL;
   CGContextRef result=CGPDFContextCreate(consumer,mediaBox,auxiliaryInfo);
   CGDataConsumerRelease(consumer);
   return result;
}

void CGPDFContextClose(CGContextRef self) {
   [self close];
}

void CGPDFContextBeginPage(CGContextRef self,CFDictionaryRef pageInfo) {
   if(self==NULL || ![(id)self isKindOfClass:[O2PDFContext class]])
    return;
   O2PDFContext *context=(O2PDFContext *)self;
   CGRect box;
   if(!Z2BoxFromInfo(pageInfo,kCGPDFContextMediaBox,&box))
    box=(CGRect){ [context mediaBox].origin.x, [context mediaBox].origin.y,
                  [context mediaBox].size.width, [context mediaBox].size.height };
   O2Rect o2box=Z2O2Rect(box);
   [context beginPage:&o2box];

   CFStringRef boxKeys[4] = { kCGPDFContextCropBox, kCGPDFContextBleedBox, kCGPDFContextTrimBox, kCGPDFContextArtBox };
   const char *pdfKeys[4] = { "CropBox", "BleedBox", "TrimBox", "ArtBox" };
   for (unsigned i = 0; i < 4; i++) {
       CGRect other;
       if (Z2BoxFromInfo(pageInfo, boxKeys[i], &other))
           [context setPageObject:[O2PDFArray pdfArrayWithRect:Z2O2Rect(other)] forKey:pdfKeys[i]];
   }
}

void CGPDFContextEndPage(CGContextRef self) {
   if(self==NULL || ![(id)self isKindOfClass:[O2PDFContext class]])
    return;
   [(O2PDFContext *)self endPage];
}

void CGPDFContextAddDocumentMetadata(CGContextRef self,CFDataRef metadata) {
   if(self==NULL || ![(id)self isKindOfClass:[O2PDFContext class]] || metadata==NULL)
    return;
   [(O2PDFContext *)self setDocumentMetadata:(NSData *)metadata];
}

void CGPDFContextSetOutline(CGContextRef self,CFDictionaryRef outline) {
   if(self==NULL || ![(id)self isKindOfClass:[O2PDFContext class]])
    return;
   [(O2PDFContext *)self setCatalogObject:(O2PDFObject *)outline forKey:"Outlines"];
}

void CGPDFContextSetIDTree(CGContextRef self,CGPDFDictionaryRef idTree) {
   if(self==NULL || ![(id)self isKindOfClass:[O2PDFContext class]])
    return;
   [(O2PDFContext *)self setStructureTreeObject:(O2PDFObject *)idTree forKey:"IDTree"];
}

void CGPDFContextSetParentTree(CGContextRef self,CGPDFDictionaryRef parentTree) {
   if(self==NULL || ![(id)self isKindOfClass:[O2PDFContext class]])
    return;
   [(O2PDFContext *)self setStructureTreeObject:(O2PDFObject *)parentTree forKey:"ParentTree"];
}

void CGPDFContextSetPageTagStructureTree(CGContextRef self,CFDictionaryRef pageTagStructureTree) {
   if(self==NULL || pageTagStructureTree==NULL)
    return;
   EDEN_UNIMPL_LOG("CoreGraphics", CGPDFContextSetPageTagStructureTree);
}

const char *CGPDFTagTypeGetName(CGPDFTagType tagType) {
   switch(tagType){
    case CGPDFTagTypeDocument: return "/Document";
    case CGPDFTagTypePart: return "/Part";
    case CGPDFTagTypeArt: return "/Art";
    case CGPDFTagTypeSection: return "/Sect";
    case CGPDFTagTypeDiv: return "/Div";
    case CGPDFTagTypeBlockQuote: return "/BlockQuote";
    case CGPDFTagTypeCaption: return "/Caption";
    case CGPDFTagTypeTOC: return "/TOC";
    case CGPDFTagTypeTOCI: return "/TOCI";
    case CGPDFTagTypeIndex: return "/Index";
    case CGPDFTagTypeNonStructure: return "/NonStruct";
    case CGPDFTagTypePrivate: return "/Private";
    case CGPDFTagTypeParagraph: return "/P";
    case CGPDFTagTypeHeader: return "/H";
    case CGPDFTagTypeHeader1: return "/H1";
    case CGPDFTagTypeHeader2: return "/H2";
    case CGPDFTagTypeHeader3: return "/H3";
    case CGPDFTagTypeHeader4: return "/H4";
    case CGPDFTagTypeHeader5: return "/H5";
    case CGPDFTagTypeHeader6: return "/H6";
    case CGPDFTagTypeList: return "/L";
    case CGPDFTagTypeListItem: return "/LI";
    case CGPDFTagTypeLabel: return "/Lbl";
    case CGPDFTagTypeListBody: return "/LBody";
    case CGPDFTagTypeTable: return "/Table";
    case CGPDFTagTypeTableRow: return "/TR";
    case CGPDFTagTypeTableHeaderCell: return "/TH";
    case CGPDFTagTypeTableDataCell: return "/TD";
    case CGPDFTagTypeTableHeader: return "/THead";
    case CGPDFTagTypeTableBody: return "/TBody";
    case CGPDFTagTypeTableFooter: return "/TFoot";
    case CGPDFTagTypeSpan: return "/Span";
    case CGPDFTagTypeQuote: return "/Quote";
    case CGPDFTagTypeNote: return "/Note";
    case CGPDFTagTypeReference: return "/Reference";
    case CGPDFTagTypeBibliography: return "/BibEntry";
    case CGPDFTagTypeCode: return "/Code";
    case CGPDFTagTypeLink: return "/Link";
    case CGPDFTagTypeAnnotation: return "/Annot";
    case CGPDFTagTypeRuby: return "/Ruby";
    case CGPDFTagTypeRubyBaseText: return "/RB";
    case CGPDFTagTypeRubyAnnotationText: return "/RT";
    case CGPDFTagTypeRubyPunctuation: return "/RP";
    case CGPDFTagTypeWarichu: return "/Warichu";
    case CGPDFTagTypeWarichuText: return "/WT";
    case CGPDFTagTypeWarichuPunctiation: return "/WP";
    case CGPDFTagTypeFigure: return "/Figure";
    case CGPDFTagTypeFormula: return "/Formula";
    case CGPDFTagTypeForm: return "/Form";
    case CGPDFTagTypeObject: return "/OBJR";
    default: return NULL;
   }
}

void CGPDFContextBeginTag(CGContextRef self,CGPDFTagType tagType,CFDictionaryRef tagProperties) {
   if(self==NULL || ![(id)self isKindOfClass:[O2PDFContext class]])
    return;
   const char *name=CGPDFTagTypeGetName(tagType);
   if(name==NULL)
    return;
   NSMutableDictionary *properties=nil;
   if(tagProperties!=NULL){
    static const struct { CGPDFTagProperty key; const char *pdfKey; } keys[] = {
     { kCGPDFTagPropertyActualText, "ActualText" },
     { kCGPDFTagPropertyAlternativeText, "Alt" },
     { kCGPDFTagPropertyTitleText, "T" },
     { kCGPDFTagPropertyLanguageText, "Lang" },
    };
    for(unsigned i=0;i<sizeof(keys)/sizeof(keys[0]);i++){
     CFTypeRef value=CFDictionaryGetValue(tagProperties,keys[i].key);
     if(value==NULL || CFGetTypeID(value)!=CFStringGetTypeID())
      continue;
     if(properties==nil)
      properties=[NSMutableDictionary dictionary];
     [properties setObject:(NSString *)value forKey:[NSString stringWithUTF8String:keys[i].pdfKey]];
    }
   }
   [(O2PDFContext *)self beginTagWithName:name+1 properties:properties];
}

void CGPDFContextEndTag(CGContextRef self) {
   if(self==NULL || ![(id)self isKindOfClass:[O2PDFContext class]])
    return;
   [(O2PDFContext *)self endTag];
}

void CGPDFContextSetURLForRect(CGContextRef self,CFURLRef url,CGRect rect) {
   if(self==NULL || url==NULL || ![(id)self isKindOfClass:[O2PDFContext class]])
    return;
   CFStringRef string=CFURLGetString(url);
   char buffer[2048];

   if(string==NULL || !CFStringGetCString(string,buffer,sizeof(buffer),kCFStringEncodingUTF8))
    return;
   [(O2PDFContext *)self setURLForRect:rect URLString:[NSString stringWithUTF8String:buffer]];
}

void CGPDFContextAddDestinationAtPoint(CGContextRef self,CFStringRef name,CGPoint point) {
   if(self==NULL || name==NULL || ![(id)self isKindOfClass:[O2PDFContext class]])
    return;
   [(O2PDFContext *)self addDestinationAtPoint:point forName:(NSString *)name];
}

void CGPDFContextSetDestinationForRect(CGContextRef self,CFStringRef name,CGRect rect) {
   if(self==NULL || name==NULL || ![(id)self isKindOfClass:[O2PDFContext class]])
    return;
   [(O2PDFContext *)self setDestinationForRect:rect forName:(NSString *)name];
}
