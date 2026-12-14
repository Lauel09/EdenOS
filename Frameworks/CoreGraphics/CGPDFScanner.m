/* SPDX-License-Identifier: MPL-2.0 */
/*
 * CGPDFScanner/CGPDFOperatorTable/CGPDFContentStream over Onyx2D's PDF
 * parser.  O2 callbacks receive the O2 scanner; the CG table's callbacks
 * receive the CG scanner wrapper, so a subclass of the O2 table records the
 * operator name and dispatches through a trampoline.
 */
#import <CoreGraphics/CGPDFScanner.h>
#import <CoreGraphics/CGPDFContentStream.h>
#import <CoreGraphics/CGPDFOperatorTable.h>
#import <Onyx2D/O2PDFScanner.h>
#import <Onyx2D/O2PDFOperatorTable.h>
#import <Onyx2D/O2PDFContentStream.h>
#import <Onyx2D/O2PDFObject.h>
#import <Onyx2D/O2PDFArray.h>
#import <Onyx2D/O2PDFDictionary.h>
#import <Onyx2D/O2PDFString.h>
#import <Onyx2D/O2PDFStream.h>
#import <Foundation/NSObject.h>
#import <Foundation/NSString.h>
#import <Foundation/NSMapTable.h>
#import <Foundation/NSValue.h>
#include <string.h>
#include <stdlib.h>

@interface Z2PDFOperatorTable : NSObject {
    NSMapTable *_callbacks;
}
- (CGPDFOperatorCallback)callbackForName:(const char *)name;
- (void)setCallback:(CGPDFOperatorCallback)callback forName:(const char *)name;
@end

@interface Z2PDFScanner : NSObject {
  @public
    O2PDFScanner *_scanner;
    Z2PDFOperatorTable *_table;
    void *_info;
    char *_pendingName;
    BOOL _stopped;
}
- (BOOL)scan;
@end

@interface Z2PDFScannerTable : O2PDFOperatorTable {
    Z2PDFScanner *_scanner;
}
- initWithScanner:(Z2PDFScanner *)scanner;
@end

static void Z2PDFScannerTrampoline(O2PDFScanner *o2, void *info) {
    Z2PDFScanner *scanner = (Z2PDFScanner *)info;
    if (scanner->_stopped)
        return;
    CGPDFOperatorCallback callback = [scanner->_table callbackForName:scanner->_pendingName];
    if (callback != NULL)
        callback((CGPDFScannerRef)scanner, scanner->_info);
}

@implementation Z2PDFOperatorTable
- init {
    if ((self = [super init]) != nil)
        _callbacks = NSCreateMapTable(NSObjectMapKeyCallBacks, NSObjectMapValueCallBacks, 0);
    return self;
}
- (void)dealloc {
    if (_callbacks != NULL)
        NSFreeMapTable(_callbacks);
    [super dealloc];
}
- (CGPDFOperatorCallback)callbackForName:(const char *)name {
    if (name == NULL || _callbacks == NULL)
        return NULL;
    NSString *key = [NSString stringWithUTF8String:name];
    NSValue *value = (NSValue *)NSMapGet(_callbacks, key);
    return value != nil ? (CGPDFOperatorCallback)[value pointerValue] : NULL;
}
- (void)setCallback:(CGPDFOperatorCallback)callback forName:(const char *)name {
    if (name == NULL || _callbacks == NULL)
        return;
    NSString *key = [NSString stringWithUTF8String:name];
    if (callback == NULL)
        NSMapRemove(_callbacks, key);
    else
        NSMapInsert(_callbacks, key, [NSValue valueWithPointer:(void *)callback]);
}
@end

@implementation Z2PDFScanner
- (void)dealloc {
    [_scanner release];
    [_table release];
    free(_pendingName);
    [super dealloc];
}
- (BOOL)scan {
    if (_scanner == nil)
        return NO;
    return [_scanner scan] ? YES : NO;
}
@end

@implementation Z2PDFScannerTable
- initWithScanner:(Z2PDFScanner *)scanner {
    if ((self = [super init]) != nil)
        _scanner = scanner;
    return self;
}
- (O2PDFOperatorCallback)callbackForName:(const char *)name {
    if (_scanner == nil)
        return NULL;
    free(_scanner->_pendingName);
    _scanner->_pendingName = name != NULL ? strdup(name) : NULL;
    /* Only dispatch when a CG callback is registered; the O2 scanner
       treats a NULL callback as unhandled (discards operands). */
    if (_scanner->_table == nil || [_scanner->_table callbackForName:name] == NULL)
        return NULL;
    return Z2PDFScannerTrampoline;
}
@end

CGPDFScannerRef CGPDFScannerCreate(CGPDFContentStreamRef cs, CGPDFOperatorTableRef table, void *info) {
    if (cs == NULL)
        return NULL;
    Z2PDFScanner *scanner = [[Z2PDFScanner alloc] init];
    scanner->_table = (Z2PDFOperatorTable *)(table != NULL ? [(id)table retain]
        : [[Z2PDFOperatorTable alloc] init]);
    scanner->_info = info;
    Z2PDFScannerTable *o2table = [[Z2PDFScannerTable alloc] initWithScanner:scanner];
    scanner->_scanner = [[O2PDFScanner alloc] initWithContentStream:(O2PDFContentStream *)cs
        operatorTable:o2table info:scanner];
    [o2table release];
    return (CGPDFScannerRef)scanner;
}

CGPDFScannerRef CGPDFScannerRetain(CGPDFScannerRef scanner) {
    return (CGPDFScannerRef)[(id)scanner retain];
}

void CGPDFScannerRelease(CGPDFScannerRef scanner) {
    [(id)scanner release];
}

bool CGPDFScannerScan(CGPDFScannerRef scanner) {
    if (scanner == NULL)
        return false;
    return [(Z2PDFScanner *)scanner scan] ? true : false;
}

CGPDFContentStreamRef CGPDFScannerGetContentStream(CGPDFScannerRef scanner) {
    if (scanner == NULL)
        return NULL;
    return (CGPDFContentStreamRef)[((Z2PDFScanner *)scanner)->_scanner contentStream];
}

bool CGPDFScannerPopObject(CGPDFScannerRef scanner, CGPDFObjectRef *value) {
    if (scanner == NULL)
        return false;
    O2PDFObject *object = NULL;
    if (!O2PDFScannerPopObject(((Z2PDFScanner *)scanner)->_scanner, &object))
        return false;
    if (value != NULL)
        *value = (CGPDFObjectRef)object;
    return true;
}

bool CGPDFScannerPopBoolean(CGPDFScannerRef scanner, CGPDFBoolean *value) {
    if (scanner == NULL)
        return false;
    O2PDFBoolean v = 0;
    if (!O2PDFScannerPopBoolean(((Z2PDFScanner *)scanner)->_scanner, &v))
        return false;
    if (value != NULL)
        *value = (CGPDFBoolean)v;
    return true;
}

bool CGPDFScannerPopInteger(CGPDFScannerRef scanner, CGPDFInteger *value) {
    if (scanner == NULL)
        return false;
    O2PDFInteger v = 0;
    if (!O2PDFScannerPopInteger(((Z2PDFScanner *)scanner)->_scanner, &v))
        return false;
    if (value != NULL)
        *value = (CGPDFInteger)v;
    return true;
}

bool CGPDFScannerPopNumber(CGPDFScannerRef scanner, CGPDFReal *value) {
    if (scanner == NULL)
        return false;
    O2PDFReal v = 0;
    if (!O2PDFScannerPopNumber(((Z2PDFScanner *)scanner)->_scanner, &v))
        return false;
    if (value != NULL)
        *value = (CGPDFReal)v;
    return true;
}

bool CGPDFScannerPopName(CGPDFScannerRef scanner, const char **value) {
    if (scanner == NULL)
        return false;
    const char *v = NULL;
    if (!O2PDFScannerPopName(((Z2PDFScanner *)scanner)->_scanner, &v))
        return false;
    if (value != NULL)
        *value = v;
    return true;
}

bool CGPDFScannerPopString(CGPDFScannerRef scanner, CGPDFStringRef *value) {
    if (scanner == NULL)
        return false;
    O2PDFString *v = nil;
    if (!O2PDFScannerPopString(((Z2PDFScanner *)scanner)->_scanner, &v))
        return false;
    if (value != NULL)
        *value = (CGPDFStringRef)v;
    return true;
}

bool CGPDFScannerPopArray(CGPDFScannerRef scanner, CGPDFArrayRef *value) {
    if (scanner == NULL)
        return false;
    O2PDFArray *v = nil;
    if (!O2PDFScannerPopArray(((Z2PDFScanner *)scanner)->_scanner, &v))
        return false;
    if (value != NULL)
        *value = (CGPDFArrayRef)v;
    return true;
}

bool CGPDFScannerPopDictionary(CGPDFScannerRef scanner, CGPDFDictionaryRef *value) {
    if (scanner == NULL)
        return false;
    O2PDFDictionary *v = nil;
    if (!O2PDFScannerPopDictionary(((Z2PDFScanner *)scanner)->_scanner, &v))
        return false;
    if (value != NULL)
        *value = (CGPDFDictionaryRef)v;
    return true;
}

bool CGPDFScannerPopStream(CGPDFScannerRef scanner, CGPDFStreamRef *value) {
    if (scanner == NULL)
        return false;
    O2PDFStream *v = nil;
    if (!O2PDFScannerPopStream(((Z2PDFScanner *)scanner)->_scanner, &v))
        return false;
    if (value != NULL)
        *value = (CGPDFStreamRef)v;
    return true;
}

void CGPDFScannerStop(CGPDFScannerRef scanner) {
    if (scanner == NULL)
        return;
    Z2PDFScanner *s = (Z2PDFScanner *)scanner;
    s->_stopped = YES;
    [s->_scanner stop];
}

CGPDFContentStreamRef CGPDFContentStreamCreateWithPage(CGPDFPageRef page) {
    if (page == NULL)
        return NULL;
    return (CGPDFContentStreamRef)[[O2PDFContentStream alloc] initWithPage:(O2PDFPage *)page];
}

CGPDFContentStreamRef CGPDFContentStreamCreateWithStream(CGPDFStreamRef stream,
        CGPDFDictionaryRef streamResources, CGPDFContentStreamRef parent) {
    if (stream == NULL)
        return NULL;
    return (CGPDFContentStreamRef)[[O2PDFContentStream alloc] initWithStream:(O2PDFStream *)stream
        resources:(O2PDFDictionary *)streamResources parent:(O2PDFContentStream *)parent];
}

CGPDFContentStreamRef CGPDFContentStreamRetain(CGPDFContentStreamRef cs) {
    return (CGPDFContentStreamRef)[(id)cs retain];
}

void CGPDFContentStreamRelease(CGPDFContentStreamRef cs) {
    [(id)cs release];
}

CFArrayRef CGPDFContentStreamGetStreams(CGPDFContentStreamRef cs) {
    if (cs == NULL)
        return NULL;
    return (CFArrayRef)[(O2PDFContentStream *)cs streams];
}

CGPDFObjectRef CGPDFContentStreamGetResource(CGPDFContentStreamRef cs,
        const char *category, const char *name) {
    if (cs == NULL)
        return NULL;
    return (CGPDFObjectRef)[(O2PDFContentStream *)cs resourceForCategory:category name:name];
}

CGPDFOperatorTableRef CGPDFOperatorTableCreate(void) {
    return (CGPDFOperatorTableRef)[[Z2PDFOperatorTable alloc] init];
}

CGPDFOperatorTableRef CGPDFOperatorTableRetain(CGPDFOperatorTableRef table) {
    return (CGPDFOperatorTableRef)[(id)table retain];
}

void CGPDFOperatorTableRelease(CGPDFOperatorTableRef table) {
    [(id)table release];
}

void CGPDFOperatorTableSetCallback(CGPDFOperatorTableRef table, const char *name,
        CGPDFOperatorCallback callback) {
    if (table == NULL)
        return;
    [(Z2PDFOperatorTable *)table setCallback:callback forName:name];
}
