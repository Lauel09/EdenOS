/* Copyright (c) 2006-2007 Christopher J. W. Lloyd
 * Copyright (c) 2026 EdenOS Contributors
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#import <AppKit/NSPasteboard.h>
#import <AppKit/NSDisplay.h>
#import <AppKit/NSRaise.h>
#import <Foundation/Foundation.h>

#include <pthread.h>
#include <stdint.h>
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wcast-qual"
#include "../../CoreServices/pboard/pboard_proto.h"
#pragma clang diagnostic pop

NSString *const NSPasteboardTypeString = @"public.utf8-plain-text";
NSString *const NSPasteboardTypePDF = @"com.adobe.pdf";
NSString *const NSPasteboardTypeTIFF = @"public.tiff";
NSString *const NSPasteboardTypePNG = @"public.png";
NSString *const NSPasteboardTypeRTF = @"public.rtf";
NSString *const NSPasteboardTypeRTFD = @"com.apple.flat-rtfd";
NSString *const NSPasteboardTypeHTML = @"public.html";
NSString *const NSPasteboardTypeTabularText = @"public.utf8-tab-separated-values-text";
NSString *const NSPasteboardTypeFont = @"com.apple.cocoa.pasteboard.character-formatting";
NSString *const NSPasteboardTypeRuler = @"com.apple.cocoa.pasteboard.paragraph-formatting";
NSString *const NSPasteboardTypeColor = @"com.apple.cocoa.pasteboard.color";
NSString *const NSPasteboardTypeFileURL = @"public.file-url";
NSString *const NSPasteboardTypeURL = @"public.url";
NSString *const NSPasteboardTypeFilePromiseContentType = @"com.apple.pasteboard.promised-file-content-type";
NSString *const NSPasteboardTypeFilePromiseURL = @"com.apple.pasteboard.promised-file-url";
NSString *const NSPasteboardTypeMultipleTextSelection = @"com.apple.cocoa.pasteboard.multiple-text-selection";

NSString * const NSColorPboardType=@"NSColor pasteboard type";
NSString * const NSFileContentsPboardType=@"NXFileContentsPboardType";
NSString * const NSFilenamesPboardType=@"NSFilenamesPboardType";
NSString * const NSFontPboardType=@"NeXT font pasteboard type";
NSString * const NSPDFPboardType=@"Apple PDF pasteboard type";
NSString * const NSPICTPboardType=@"Apple PICT pasteboard type";
NSString * const NSPostScriptPboardType=@"NeXT Encapsulated PostScript v1.2 pasteboard type";
NSString * const NSRTFDPboardType=@"NeXT RTFD pasteboard type";
NSString * const NSRTFPboardType=@"NeXT Rich Text Format v1.0 pasteboard type";
NSString * const NSRulerPboardType=@"NeXT ruler pasteboard type";
NSString * const NSStringPboardType=@"NSStringPboardType";
NSString * const NSTabularTextPboardType=@"NeXT tabular text pasteboard type";
NSString * const NSTIFFPboardType=@"NeXT TIFF v4.0 pasteboard type";
NSString * const NSURLPboardType=@"Apple URL pasteboard type";

NSString * const NSDragPboard=@"Apple CFPasteboard drag";
NSString * const NSFindPboard=@"Apple CFPasteboard find";
NSString * const NSFontPboard=@"Apple CFPasteboard font";
NSString * const NSGeneralPboard=@"Apple CFPasteboard general";
NSString * const NSRulerPboard=@"Apple CFPasteboard ruler";

NSPasteboardName const NSPasteboardNameDrag = @"Apple CFPasteboard drag";
NSPasteboardName const NSPasteboardNameFind = @"Apple CFPasteboard find";
NSPasteboardName const NSPasteboardNameFont = @"Apple CFPasteboard font";
NSPasteboardName const NSPasteboardNameGeneral = @"Apple CFPasteboard general";
NSPasteboardReadingOptionKey const NSPasteboardURLReadingFileURLsOnlyKey = @"NSPasteboardURLReadingFileURLsOnlyKey";

@interface NSPasteboardItem (_EdenPrivate)
- (void)_attachToPasteboard:(NSPasteboard *)pb itemID:(uint64_t)itemID;
- (uint64_t)_itemID;
- (void)_addRemoteType:(NSString *)type;
- (id<NSPasteboardItemDataProvider>)_providerForType:(NSString *)type;
- (NSData *)_localDataForType:(NSString *)type;
@end

@interface NSPasteboard (_EdenPrivate)
- (NSString *)_canonicalName;
- (NSData *)_dataForItemID:(uint64_t)itemID type:(NSString *)type;
- (BOOL)_setDropDestinationURL:(NSURL *)url;
- (NSURL *)_dropDestinationURL;
@end

@interface _EdenPasteboard : NSPasteboard {
@public
    NSString *_name;
    NSString *_canonicalName;
    NSMutableDictionary *_dataByType;
    NSMutableArray *_types;
    uint64_t _changeCount;
    mach_port_t _svcPort;
    BOOL _svcOpened;
    BOOL _isUnique;
    pthread_mutex_t _lock;
}
- (instancetype)initWithName:(NSString *)name;
@end

static pthread_mutex_t sPasteboardsLock = PTHREAD_MUTEX_INITIALIZER;
static NSMutableDictionary *sPasteboards = nil;

/* Process-wide lazy promise callback server (P8-DSK-1) */
@interface _EdenPromiseEntry : NSObject {
@public
    NSPasteboard *pasteboard;
    NSPasteboardItem *item;
    id provider; /* id<NSPasteboardItemDataProvider>, id<NSPasteboardWriting>, or legacy owner */
    BOOL isLegacyOwner;
    BOOL isWriterObject;
    uint64_t itemID;
    NSString *boardName;
    NSString *uti;
}
@end

@implementation _EdenPromiseEntry
- (void)dealloc {
    [item release];
    [provider release];
    [boardName release];
    [uti release];
    [super dealloc];
}
@end

static pthread_mutex_t sPromiseLock = PTHREAD_MUTEX_INITIALIZER;
static NSMutableDictionary *sPromiseRegistry = nil; /* key: "board|itemID|uti" -> _EdenPromiseEntry */
static mach_port_t sPromiseRecvPort = MACH_PORT_NULL;
static BOOL sPromiseThreadStarted = NO;
static BOOL sPromisePortRegistered = NO;

static NSString *_edenPromiseKey(NSString *boardName, uint64_t itemID, NSString *uti) {
    return [NSString stringWithFormat:@"%@|%llu|%@",
            boardName ? boardName : @"",
            (unsigned long long)(itemID ? itemID : 1ULL),
            uti ? uti : @""];
}

static void _edenClearPromisesForBoard(NSString *boardName) {
    if (!boardName) return;
    pthread_mutex_lock(&sPromiseLock);
    if (sPromiseRegistry) {
        NSString *prefix = [boardName stringByAppendingString:@"|"];
        NSMutableArray *toRemove = [NSMutableArray array];
        for (NSString *k in [sPromiseRegistry allKeys]) {
            if ([k hasPrefix:prefix])
                [toRemove addObject:k];
        }
        for (NSString *k in toRemove)
            [sPromiseRegistry removeObjectForKey:k];
    }
    pthread_mutex_unlock(&sPromiseLock);
}

static void _edenRegisterPromiseEntry(_EdenPromiseEntry *entry) {
    if (!entry) return;
    pthread_mutex_lock(&sPromiseLock);
    if (!sPromiseRegistry)
        sPromiseRegistry = [[NSMutableDictionary alloc] init];
    NSString *k = _edenPromiseKey(entry->boardName, entry->itemID, entry->uti);
    [sPromiseRegistry setObject:entry forKey:k];
    pthread_mutex_unlock(&sPromiseLock);
}

static NSData *_edenSerializePropertyList(id plist, NSString *uti) {
    if (!plist) return nil;
    if ([plist isKindOfClass:[NSData class]])
        return (NSData *)plist;
    if ([plist isKindOfClass:[NSString class]])
        return [(NSString *)plist dataUsingEncoding:NSUTF8StringEncoding];
    if ([plist isKindOfClass:[NSURL class]])
        return [[(NSURL *)plist absoluteString] dataUsingEncoding:NSUTF8StringEncoding];
    (void)uti;
    NSString *err = nil;
    return [NSPropertyListSerialization dataFromPropertyList:plist
                                                      format:NSPropertyListXMLFormat_v1_0
                                            errorDescription:&err];
}

typedef struct {
    pb_mach_cb_req_t msg;
    mach_msg_trailer_t trailer;
} _eden_cb_req_rcv_t;

static void *_edenPromiseServerMain(void *arg) {
    (void)arg;
    for (;;) {
        _eden_cb_req_rcv_t rcv;
        memset(&rcv, 0, sizeof(rcv));
        kern_return_t kr = mach_msg(&rcv.msg.hdr, MACH_RCV_MSG,
                                    0, sizeof(rcv), sPromiseRecvPort,
                                    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        if (kr != KERN_SUCCESS)
            continue;
        if (rcv.msg.hdr.msgh_id != PBOARD_MSG_ID_CB_REQ)
            continue;

        NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
        mach_port_t replyPort = rcv.msg.hdr.msgh_remote_port;
        char bname[PBOARD_NAME_MAX];
        char utiBuf[PBOARD_UTI_MAX];
        memcpy(bname, rcv.msg.name, sizeof(bname));
        bname[sizeof(bname) - 1] = '\0';
        memcpy(utiBuf, rcv.msg.uti, sizeof(utiBuf));
        utiBuf[sizeof(utiBuf) - 1] = '\0';
        uint64_t itemID = rcv.msg.item_id ? rcv.msg.item_id : 1ULL;

        NSString *nsBoard = [NSString stringWithUTF8String:bname];
        NSString *nsUti = [NSString stringWithUTF8String:utiBuf];

        _EdenPromiseEntry *entry = nil;
        pthread_mutex_lock(&sPromiseLock);
        if (sPromiseRegistry) {
            entry = [[sPromiseRegistry objectForKey:_edenPromiseKey(nsBoard, itemID, nsUti)] retain];
        }
        pthread_mutex_unlock(&sPromiseLock);

        NSData *resultData = nil;
        if (entry != nil) {
            if (entry->isWriterObject) {
                if ([entry->provider respondsToSelector:@selector(pasteboardPropertyListForType:)]) {
                    id plist = [entry->provider pasteboardPropertyListForType:nsUti];
                    resultData = _edenSerializePropertyList(plist, nsUti);
                }
            } else if (entry->isLegacyOwner) {
                if ([entry->provider respondsToSelector:@selector(pasteboard:provideDataForType:)]) {
                    [entry->provider pasteboard:entry->pasteboard provideDataForType:nsUti];
                }
                if (entry->item)
                    resultData = [entry->item _localDataForType:nsUti];
                if (!resultData && entry->pasteboard) {
                    /* Legacy owner called [pb setData:forType:] */
                    resultData = [((_EdenPasteboard *)entry->pasteboard)->_dataByType objectForKey:nsUti];
                }
            } else {
                if ([entry->provider respondsToSelector:@selector(pasteboard:item:provideDataForType:)]) {
                    [entry->provider pasteboard:entry->pasteboard item:entry->item provideDataForType:nsUti];
                }
                if (entry->item)
                    resultData = [entry->item _localDataForType:nsUti];
            }
            [entry release];
        }

        if (replyPort != MACH_PORT_NULL) {
            pb_mach_cb_rep_t rep;
            memset(&rep, 0, sizeof(rep));
            rep.hdr.msgh_bits = MACH_MSGH_BITS_COMPLEX |
                                MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
            rep.hdr.msgh_size = sizeof(rep);
            rep.hdr.msgh_remote_port = replyPort;
            rep.hdr.msgh_local_port = MACH_PORT_NULL;
            rep.hdr.msgh_id = PBOARD_MSG_ID_CB_REP;
            rep.body.msgh_descriptor_count = 1;
            rep.ool.type = MACH_MSG_OOL_DESCRIPTOR;
            rep.ool.deallocate = FALSE;
            rep.ool.copy = MACH_MSG_VIRTUAL_COPY;
            if (resultData != nil) {
                rep.status = PB_OK;
                rep.data_len = (uint32_t)[resultData length];
                rep.ool.address = ([resultData length] > 0) ? (void *)(uintptr_t)[resultData bytes] : NULL;
                rep.ool.size = (mach_msg_size_t)[resultData length];
            } else {
                rep.status = PB_ERR_PROMISE_FAILED;
                rep.data_len = 0;
                rep.ool.address = NULL;
                rep.ool.size = 0;
            }
            (void)mach_msg(&rep.hdr, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                           sizeof(rep), 0, MACH_PORT_NULL, 2000, MACH_PORT_NULL);
        }
        [pool drain];
    }
    return NULL;
}

static void _edenEnsurePromiseServerRegistered(mach_port_t svc) {
    if (svc == MACH_PORT_NULL) return;
    pthread_mutex_lock(&sPromiseLock);
    if (sPromiseRecvPort == MACH_PORT_NULL) {
        if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE,
                               &sPromiseRecvPort) != KERN_SUCCESS) {
            sPromiseRecvPort = MACH_PORT_NULL;
            pthread_mutex_unlock(&sPromiseLock);
            return;
        }
    }
    if (!sPromiseThreadStarted) {
        pthread_t th;
        if (pthread_create(&th, NULL, _edenPromiseServerMain, NULL) == 0) {
            pthread_detach(th);
            sPromiseThreadStarted = YES;
        }
    }
    mach_port_t port = sPromiseRecvPort;
    BOOL needReg = !sPromisePortRegistered;
    pthread_mutex_unlock(&sPromiseLock);

    if (needReg && port != MACH_PORT_NULL) {
        if (pboard_client_register_promise_port(svc, port) == PB_OK) {
            pthread_mutex_lock(&sPromiseLock);
            sPromisePortRegistered = YES;
            pthread_mutex_unlock(&sPromiseLock);
        }
    }
}

static NSString *_edenCanonicalBoardName(NSString *name) {
    if (name == nil || [name length] == 0 ||
        [name isEqualToString:NSGeneralPboard] ||
        [name isEqualToString:@"NSGeneralPboard"] ||
        [name isEqualToString:@"Apple CFPasteboard general"]) {
        return @"com.apple.pasteboard.clipboard";
    }
    if ([name isEqualToString:NSFindPboard] ||
        [name isEqualToString:@"NSFindPboard"] ||
        [name isEqualToString:@"Apple CFPasteboard find"]) {
        return @"com.apple.pasteboard.find";
    }
    if ([name isEqualToString:NSFontPboard] ||
        [name isEqualToString:@"NSFontPboard"] ||
        [name isEqualToString:@"Apple CFPasteboard font"])
        return @"com.apple.pasteboard.font";
    if ([name isEqualToString:NSRulerPboard] ||
        [name isEqualToString:@"NSRulerPboard"] ||
        [name isEqualToString:@"Apple CFPasteboard ruler"])
        return @"com.apple.pasteboard.ruler";
    if ([name isEqualToString:NSDragPboard] ||
        [name isEqualToString:@"NSDragPboard"] ||
        [name isEqualToString:@"Apple CFPasteboard drag"])
        return @"com.apple.pasteboard.drag";
    return name;
}

static NSString *_edenNormalizeType(NSString *type) {
    if (type == nil)
        return NSPasteboardTypeString;
    if ([type isEqualToString:NSStringPboardType] ||
        [type isEqualToString:@"public.utf8-plain-text"] ||
        [type isEqualToString:@"NSStringPboardType"])
        return NSPasteboardTypeString;
    if ([type isEqualToString:NSRTFPboardType] ||
        [type isEqualToString:@"public.rtf"] ||
        [type isEqualToString:@"NSRTFPboardType"])
        return NSPasteboardTypeRTF;
    if ([type isEqualToString:NSRTFDPboardType] ||
        [type isEqualToString:@"com.apple.flat-rtfd"] ||
        [type isEqualToString:@"NSRTFDPboardType"])
        return NSPasteboardTypeRTFD;
    if ([type isEqualToString:NSTIFFPboardType] ||
        [type isEqualToString:@"public.tiff"] ||
        [type isEqualToString:@"NSTIFFPboardType"])
        return NSPasteboardTypeTIFF;
    if ([type isEqualToString:NSPDFPboardType] ||
        [type isEqualToString:@"com.adobe.pdf"] ||
        [type isEqualToString:@"NSPDFPboardType"])
        return NSPasteboardTypePDF;
    if ([type isEqualToString:NSURLPboardType] ||
        [type isEqualToString:@"public.url"] ||
        [type isEqualToString:@"NSURLPboardType"])
        return NSPasteboardTypeURL;
    if ([type isEqualToString:NSFilenamesPboardType] ||
        [type isEqualToString:@"public.file-url"])
        return NSPasteboardTypeFileURL;
    if ([type isEqualToString:NSColorPboardType] ||
        [type isEqualToString:@"com.apple.cocoa.pasteboard.color"] ||
        [type isEqualToString:@"NSColorPboardType"])
        return NSPasteboardTypeColor;
    if ([type isEqualToString:NSFontPboardType] ||
        [type isEqualToString:@"com.apple.cocoa.pasteboard.character-formatting"] ||
        [type isEqualToString:@"NSFontPboardType"])
        return NSPasteboardTypeFont;
    if ([type isEqualToString:NSRulerPboardType] ||
        [type isEqualToString:@"com.apple.cocoa.pasteboard.paragraph-formatting"] ||
        [type isEqualToString:@"NSRulerPboardType"])
        return NSPasteboardTypeRuler;
    if ([type isEqualToString:NSTabularTextPboardType] ||
        [type isEqualToString:@"public.utf8-tab-separated-values-text"] ||
        [type isEqualToString:@"NSTabularTextPboardType"])
        return NSPasteboardTypeTabularText;
    if ([type isEqualToString:@"public.png"])
        return NSPasteboardTypePNG;
    return type;
}

@implementation NSPasteboardItem

- (instancetype)init {
    self = [super init];
    if (self) {
        _types = [[NSMutableArray alloc] init];
        _dataByType = [[NSMutableDictionary alloc] init];
        _providersByType = [[NSMutableDictionary alloc] init];
        _pasteboard = nil;
        _itemID = 0;
    }
    return self;
}

- (void)dealloc {
    [_types release];
    [_dataByType release];
    [_providersByType release];
    [super dealloc];
}

- (void)_attachToPasteboard:(NSPasteboard *)pb itemID:(uint64_t)itemID {
    _pasteboard = pb;
    _itemID = itemID;
}

- (uint64_t)_itemID {
    return _itemID;
}

- (id<NSPasteboardItemDataProvider>)_providerForType:(NSString *)type {
    NSString *norm = _edenNormalizeType(type);
    return [_providersByType objectForKey:norm];
}

- (NSData *)_localDataForType:(NSString *)type {
    NSString *norm = _edenNormalizeType(type);
    NSData *d = [_dataByType objectForKey:norm];
    if (!d && type)
        d = [_dataByType objectForKey:type];
    return d;
}

- (NSArray *)types {
    return [[_types copy] autorelease];
}

- (NSPasteboardType)availableTypeFromArray:(NSArray *)types {
    if (_pasteboard == nil)
        return nil;
    for (NSString *t in types) {
        NSString *norm = _edenNormalizeType(t);
        if ([_types containsObject:t] || [_types containsObject:norm])
            return t;
    }
    return nil;
}

- (BOOL)setDataProvider:(id<NSPasteboardItemDataProvider>)dataProvider forTypes:(NSArray *)types {
    if (!dataProvider || !types || [types count] == 0)
        return NO;
    for (NSString *t in types) {
        NSString *norm = _edenNormalizeType(t);
        if (![_types containsObject:norm])
            [_types addObject:norm];
        [_providersByType setObject:dataProvider forKey:norm];
        [_dataByType removeObjectForKey:norm];
    }
    return YES;
}

- (BOOL)setData:(NSData *)data forType:(NSPasteboardType)type {
    if (!type)
        return NO;
    if (!data) {
        [NSException raise:NSInvalidArgumentException
                    format:@"Calling -setData:forType: on NSPasteboardItem with nil `data` for type %@.", type];
    }
    NSString *norm = _edenNormalizeType(type);
    [_types addObject:norm];
    [_dataByType setObject:data forKey:norm];
    return YES;
}

- (void)_addRemoteType:(NSString *)type {
    if (type && ![_types containsObject:type])
        [_types addObject:type];
}

- (BOOL)setString:(NSString *)string forType:(NSPasteboardType)type {
    if (string == nil) {
        [NSException raise:NSInternalInconsistencyException
                    format:@"Invalid parameter not satisfying: %s", "string"];
    }
    if (!type)
        return NO;
    NSData *d = [string dataUsingEncoding:NSUTF8StringEncoding];
    return [self setData:d forType:type];
}

- (BOOL)setPropertyList:(id)propertyList forType:(NSPasteboardType)type {
    if (propertyList == nil) {
        [NSException raise:NSInternalInconsistencyException
                    format:@"Invalid parameter not satisfying: %s",
                           "propertyList"];
    }
    if (!type)
        return NO;
    NSData *d = _edenSerializePropertyList(propertyList, type);
    return d ? [self setData:d forType:type] : NO;
}

- (NSData *)dataForType:(NSPasteboardType)type {
    if (!type) return nil;
    NSString *norm = _edenNormalizeType(type);
    NSData *local = [_dataByType objectForKey:norm];
    if (local)
        return local;
    if (_pasteboard && _itemID > 0) {
        return [_pasteboard _dataForItemID:_itemID type:norm];
    }
    id<NSPasteboardItemDataProvider> prov = [_providersByType objectForKey:norm];
    if (prov && [prov respondsToSelector:@selector(pasteboard:item:provideDataForType:)]) {
        [prov pasteboard:_pasteboard item:self provideDataForType:norm];
        return [_dataByType objectForKey:norm];
    }
    return nil;
}

- (NSString *)stringForType:(NSPasteboardType)type {
    NSData *d = [self dataForType:type];
    if (!d) return nil;
    NSString *s = [[[NSString alloc] initWithData:d encoding:NSUTF8StringEncoding] autorelease];
    if (!s)
        s = [[[NSString alloc] initWithData:d encoding:NSUnicodeStringEncoding] autorelease];
    return s;
}

- (id)propertyListForType:(NSPasteboardType)type {
    NSData *d = [self dataForType:type];
    if (!d) return nil;
    NSString *err = nil;
    id plist = [NSPropertyListSerialization propertyListFromData:d
                                                mutabilityOption:NSPropertyListImmutable
                                                          format:NULL
                                                errorDescription:&err];
    if (plist && err == nil)
        return plist;
    return [[[NSString alloc] initWithData:d encoding:NSUTF8StringEncoding] autorelease];
}

- (NSArray *)writableTypesForPasteboard:(NSPasteboard *)pasteboard {
    (void)pasteboard;
    return [self types];
}

- (NSPasteboardWritingOptions)writingOptionsForType:(NSPasteboardType)type pasteboard:(NSPasteboard *)pasteboard {
    (void)pasteboard;
    NSString *norm = _edenNormalizeType(type);
    if ([_providersByType objectForKey:norm] != nil && [_dataByType objectForKey:norm] == nil)
        return NSPasteboardWritingPromised;
    return 0;
}

- (id)pasteboardPropertyListForType:(NSPasteboardType)type {
    return [self dataForType:type];
}

+ (NSArray *)readableTypesForPasteboard:(NSPasteboard *)pasteboard {
    return [pasteboard types];
}

- (id)initWithPasteboardPropertyList:(id)propertyList ofType:(NSPasteboardType)type {
    self = [self init];
    if (self && propertyList && type) {
        NSData *d = _edenSerializePropertyList(propertyList, type);
        if (d) [self setData:d forType:type];
    }
    return self;
}

@end

@implementation _EdenPasteboard

- (instancetype)initWithName:(NSString *)name {
    self = [super init];
    if (self) {
        _name = [name copy];
        _canonicalName = [_edenCanonicalBoardName(name) copy];
        _dataByType = [[NSMutableDictionary alloc] init];
        _types = [[NSMutableArray alloc] init];
        _changeCount = 1;
        _svcPort = MACH_PORT_NULL;
        _svcOpened = NO;
        pthread_mutexattr_t attr;
        pthread_mutexattr_init(&attr);
        pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
        pthread_mutex_init(&_lock, &attr);
        pthread_mutexattr_destroy(&attr);
    }
    return self;
}

- (void)dealloc {
    if (_svcPort != MACH_PORT_NULL) {
        mach_port_deallocate(mach_task_self(), _svcPort);
        _svcPort = MACH_PORT_NULL;
    }
    pthread_mutex_destroy(&_lock);
    [_name release];
    [_canonicalName release];
    [_dataByType release];
    [_types release];
    [super dealloc];
}

- (BOOL)_ensurePboardConnected {
    if (_svcPort != MACH_PORT_NULL && _svcOpened)
        return YES;
    if (_svcPort == MACH_PORT_NULL) {
        if (pboard_client_connect(&_svcPort) != KERN_SUCCESS || _svcPort == MACH_PORT_NULL) {
            _svcPort = MACH_PORT_NULL;
            _svcOpened = NO;
            return NO;
        }
    }
    char openedName[PBOARD_NAME_MAX] = {0};
    uint64_t cc = 0;
    pb_status_t st = pboard_client_open(_svcPort, [_canonicalName UTF8String],
                                        openedName, sizeof(openedName), &cc);
    if (st == PB_OK) {
        _svcOpened = YES;
        if (cc > _changeCount)
            _changeCount = cc;
        return YES;
    }
    mach_port_deallocate(mach_task_self(), _svcPort);
    _svcPort = MACH_PORT_NULL;
    _svcOpened = NO;
    return NO;
}

- (void)_resetConnection {
    if (_svcPort != MACH_PORT_NULL) {
        mach_port_deallocate(mach_task_self(), _svcPort);
        _svcPort = MACH_PORT_NULL;
    }
    _svcOpened = NO;
}

- (NSString *)_backingFilePath {
    NSString *safe = [_name stringByReplacingOccurrencesOfString:@"/" withString:@"_"];
    return [NSString stringWithFormat:@"/tmp/eden-pboard-%@.utf8", safe ? safe : @"general"];
}

- (NSString *)name {
    return _name;
}

- (NSString *)_canonicalName {
    return _canonicalName;
}

- (void)releaseGlobally {
    if (_isUnique && [self _ensurePboardConnected]) {
        pb_mach_req_t req;
        pb_mach_rep_t rep;
        memset(&req, 0, sizeof(req));
        req.op = PB_OP_RELEASE_UNIQUE;
        snprintf(req.name, sizeof(req.name), "%s", [_canonicalName UTF8String]);
        (void)pboard_call(_svcPort, &req, NULL, 0, &rep, NULL, NULL);
    }
    _edenClearPromisesForBoard(_canonicalName);
    pthread_mutex_lock(&sPasteboardsLock);
    if (sPasteboards && _name)
        [sPasteboards removeObjectForKey:_name];
    pthread_mutex_unlock(&sPasteboardsLock);
}

- (BOOL)_setDropDestinationURL:(NSURL *)url {
    if (![self _ensurePboardConnected])
        return NO;
    const char *ustr = url ? [[url absoluteString] UTF8String] : "";
    return pboard_client_set_drop_destination(_svcPort, [_canonicalName UTF8String], ustr) == PB_OK;
}

- (NSURL *)_dropDestinationURL {
    if (![self _ensurePboardConnected])
        return nil;
    char buf[1024];
    if (pboard_client_get_drop_destination(_svcPort, [_canonicalName UTF8String],
                                           buf, sizeof(buf)) == PB_OK && buf[0] != '\0') {
        NSString *s = [NSString stringWithUTF8String:buf];
        return s ? [NSURL URLWithString:s] : nil;
    }
    return nil;
}

- (NSData *)_dataForItemID:(uint64_t)itemID type:(NSString *)type {
    NSString *norm = _edenNormalizeType(type);
    if ([self _ensurePboardConnected]) {
        uint8_t *buf = NULL;
        size_t len = 0;
        uint32_t flags = 0;
        pb_status_t st = pboard_client_get_flavor_data(_svcPort, [_canonicalName UTF8String],
                                                       itemID ? itemID : 1ULL,
                                                       [norm UTF8String],
                                                       &buf, &len, &flags);
        if (st == PB_OK) {
            NSData *out = [NSData dataWithBytes:(buf ? buf : (const uint8_t *)"") length:len];
            free(buf);
            return out;
        }
        free(buf);
        return nil;
    }
    return [_dataByType objectForKey:norm];
}

- (NSInteger)changeCount {
    if ([self _ensurePboardConnected]) {
        uint64_t cc = 0;
        uint32_t flags = 0;
        pb_status_t st = pboard_client_sync(_svcPort, [_canonicalName UTF8String],
                                            _changeCount, &cc, &flags);
        if (st == PB_OK) {
            _changeCount = cc;
            return (NSInteger)_changeCount;
        }
        [self _resetConnection];
    }
    return (NSInteger)_changeCount;
}

- (NSInteger)clearContents {
    [_dataByType removeAllObjects];
    [_types removeAllObjects];
    _edenClearPromisesForBoard(_canonicalName);
    if ([self _ensurePboardConnected]) {
        uint64_t cc = 0;
        pb_status_t st = pboard_client_clear(_svcPort, [_canonicalName UTF8String], &cc);
        if (st == PB_OK) {
            _changeCount = cc;
            return (NSInteger)_changeCount;
        }
        [self _resetConnection];
    }
    _changeCount++;
    return (NSInteger)_changeCount;
}

- (NSArray *)types {
    if ([self _ensurePboardConnected]) {
        uint32_t itemCount = 0;
        pb_status_t st = pboard_client_get_item_count(_svcPort, [_canonicalName UTF8String], &itemCount);
        if (st == PB_OK) {
            NSMutableArray *result = [NSMutableArray array];
            if (itemCount > 0) {
                uint64_t itemId = 0;
                if (pboard_client_get_item_id(_svcPort, [_canonicalName UTF8String], 0, &itemId) == PB_OK) {
                    pb_mach_req_t req;
                    pb_mach_rep_t rep;
                    memset(&req, 0, sizeof(req));
                    req.op = PB_OP_COPY_FLAVORS;
                    req.item_id = itemId;
                    snprintf(req.name, sizeof(req.name), "%s", [_canonicalName UTF8String]);
                    uint8_t *buf = NULL;
                    size_t len = 0;
                    if (pboard_call(_svcPort, &req, NULL, 0, &rep, &buf, &len) == PB_OK && buf != NULL) {
                        size_t off = 0;
                        while (off < len) {
                            const char *s = (const char *)(buf + off);
                            size_t slen = strnlen(s, len - off);
                            if (slen > 0) {
                                NSString *uti = [[[NSString alloc] initWithBytes:s length:slen encoding:NSUTF8StringEncoding] autorelease];
                                if (uti != nil) {
                                    if (![result containsObject:uti])
                                        [result addObject:uti];
                                    if ([uti isEqualToString:NSPasteboardTypeString] &&
                                        ![result containsObject:NSStringPboardType])
                                        [result addObject:NSStringPboardType];
                                    if ([uti isEqualToString:NSPasteboardTypeRTF] &&
                                        ![result containsObject:NSRTFPboardType])
                                        [result addObject:NSRTFPboardType];
                                }
                            }
                            off += slen + 1;
                        }
                        free(buf);
                    }
                }
            }
            return result;
        }
        [self _resetConnection];
    }
    if ([_types count] == 0) {
        NSData *disk = [NSData dataWithContentsOfFile:[self _backingFilePath]];
        if (disk && [disk length] > 0) {
            [_dataByType setObject:disk forKey:NSPasteboardTypeString];
            [_types addObject:NSPasteboardTypeString];
            [_types addObject:NSStringPboardType];
        }
    }
    return [[_types copy] autorelease];
}

- (NSInteger)declareTypes:(NSArray *)types owner:(id)owner {
    NSInteger cc = [self clearContents];
    if (types)
        [_types addObjectsFromArray:types];
    if (owner != nil && [types count] > 0 && [self _ensurePboardConnected]) {
        _edenEnsurePromiseServerRegistered(_svcPort);
        const char *cname = [_canonicalName UTF8String];
        for (NSString *t in types) {
            NSString *norm = _edenNormalizeType(t);
            _EdenPromiseEntry *entry = [[_EdenPromiseEntry alloc] init];
            entry->pasteboard = self;
            entry->provider = [owner retain];
            entry->isLegacyOwner = YES;
            entry->itemID = 1ULL;
            entry->boardName = [_canonicalName copy];
            entry->uti = [norm copy];
            _edenRegisterPromiseEntry(entry);
            [entry release];
            (void)pboard_client_put_flavor(_svcPort, cname, 1ULL, [norm UTF8String],
                                           NULL, 0, PB_FLAVOR_PROMISED);
        }
    }
    return cc;
}

- (NSInteger)addTypes:(NSArray *)types owner:(id)owner {
    for (NSString *t in types) {
        if (![_types containsObject:t])
            [_types addObject:t];
    }
    if (owner != nil && [types count] > 0 && [self _ensurePboardConnected]) {
        _edenEnsurePromiseServerRegistered(_svcPort);
        const char *cname = [_canonicalName UTF8String];
        for (NSString *t in types) {
            NSString *norm = _edenNormalizeType(t);
            _EdenPromiseEntry *entry = [[_EdenPromiseEntry alloc] init];
            entry->pasteboard = self;
            entry->provider = [owner retain];
            entry->isLegacyOwner = YES;
            entry->itemID = 1ULL;
            entry->boardName = [_canonicalName copy];
            entry->uti = [norm copy];
            _edenRegisterPromiseEntry(entry);
            [entry release];
            (void)pboard_client_put_flavor(_svcPort, cname, 1ULL, [norm UTF8String],
                                           NULL, 0, PB_FLAVOR_PROMISED);
        }
    }
    return [self changeCount];
}

- (BOOL)setData:(NSData *)data forType:(NSString *)type {
    if (!data)
        return NO;
    NSString *norm = _edenNormalizeType(type);
    [_dataByType setObject:data forKey:norm];
    if (type && ![_types containsObject:type])
        [_types addObject:type];
    if (![_types containsObject:norm])
        [_types addObject:norm];

    if ([self _ensurePboardConnected]) {
        const char *cname = [_canonicalName UTF8String];
        const char *cuti = [norm UTF8String];
        pb_status_t st = pboard_client_put_flavor(_svcPort, cname, 1, cuti,
                                                  [data bytes], [data length], 0);
        if (st == PB_ERR_NOT_OWNER || st == PB_ERR_DUPLICATE_FLAVOR) {
            uint64_t cc = 0;
            if (pboard_client_clear(_svcPort, cname, &cc) == PB_OK) {
                _changeCount = cc;
                for (NSString *k in [_dataByType allKeys]) {
                    NSData *v = [_dataByType objectForKey:k];
                    (void)pboard_client_put_flavor(_svcPort, cname, 1, [k UTF8String],
                                                   [v bytes], [v length], 0);
                }
                st = PB_OK;
            }
        }
        if (st == PB_OK) {
            uint64_t cc = 0;
            uint32_t flags = 0;
            if (pboard_client_sync(_svcPort, cname, _changeCount, &cc, &flags) == PB_OK)
                _changeCount = cc;
            return YES;
        }
        [self _resetConnection];
    }

    if ([norm isEqualToString:NSPasteboardTypeString]) {
        [data writeToFile:[self _backingFilePath] atomically:NO];
    }
    _changeCount++;
    return YES;
}

- (NSData *)dataForType:(NSString *)type {
    NSString *norm = _edenNormalizeType(type);
    if ([self _ensurePboardConnected]) {
        const char *cname = [_canonicalName UTF8String];
        uint32_t itemCount = 0;
        pb_status_t st = pboard_client_get_item_count(_svcPort, cname, &itemCount);
        if (st == PB_OK) {
            if (itemCount == 0)
                return nil;
            uint64_t itemId = 0;
            if (pboard_client_get_item_id(_svcPort, cname, 0, &itemId) != PB_OK)
                return nil;
            uint8_t *buf = NULL;
            size_t len = 0;
            uint32_t flags = 0;
            st = pboard_client_get_flavor_data(_svcPort, cname, itemId, [norm UTF8String],
                                               &buf, &len, &flags);
            if (st == PB_OK && buf != NULL) {
                NSData *out = [NSData dataWithBytes:buf length:len];
                free(buf);
                return out;
            }
            if (buf != NULL)
                free(buf);
            return nil;
        }
        [self _resetConnection];
    }

    NSData *d = [_dataByType objectForKey:norm];
    if (!d && [norm isEqualToString:NSPasteboardTypeString]) {
        d = [NSData dataWithContentsOfFile:[self _backingFilePath]];
        if (d)
            [_dataByType setObject:d forKey:norm];
    }
    return d;
}

- (BOOL)setString:(NSString *)string forType:(NSString *)type {
    if (!string || !type)
        return NO;
    NSData *data = [string dataUsingEncoding:NSUTF8StringEncoding];
    return [self setData:data forType:type];
}

- (NSString *)stringForType:(NSString *)type {
    NSData *data = [self dataForType:type];
    if (!data)
        return nil;
    NSString *s = [[[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding] autorelease];
    if (!s)
        s = [[[NSString alloc] initWithData:data encoding:NSUnicodeStringEncoding] autorelease];
    return s;
}

- (NSArray *)pasteboardItems {
    NSMutableArray *items = [NSMutableArray array];
    if ([self _ensurePboardConnected]) {
        const char *cname = [_canonicalName UTF8String];
        uint32_t itemCount = 0;
        if (pboard_client_get_item_count(_svcPort, cname, &itemCount) == PB_OK) {
            for (uint32_t i = 0; i < itemCount; i++) {
                uint64_t iid = 0;
                if (pboard_client_get_item_id(_svcPort, cname, i, &iid) != PB_OK)
                    continue;
                NSPasteboardItem *item = [[[NSPasteboardItem alloc] init] autorelease];
                [item _attachToPasteboard:self itemID:iid];
                char **utis = NULL;
                uint32_t ucount = 0;
                if (pboard_client_copy_flavors(_svcPort, cname, iid, &utis, &ucount) == PB_OK) {
                    for (uint32_t j = 0; j < ucount; j++) {
                        NSString *u = [NSString stringWithUTF8String:utis[j]];
                        [item _addRemoteType:u];
                        free(utis[j]);
                    }
                    free(utis);
                }
                [items addObject:item];
            }
            return items;
        }
        [self _resetConnection];
    }
    if ([_types count] > 0) {
        NSPasteboardItem *fallback = [[[NSPasteboardItem alloc] init] autorelease];
        for (NSString *k in [_dataByType allKeys]) {
            [fallback setData:[_dataByType objectForKey:k] forType:k];
        }
        [items addObject:fallback];
    }
    return items;
}

- (BOOL)writeObjects:(NSArray *)objects {
    if (!objects || [objects count] == 0)
        return NO;

    pthread_mutex_lock(&_lock);
    BOOL connected = [self _ensurePboardConnected];
    if (connected) {
        /* Ensure we own the board if not already cleared */
        uint64_t cc = 0;
        uint32_t sflags = 0;
        if (pboard_client_sync(_svcPort, [_canonicalName UTF8String], _changeCount, &cc, &sflags) == PB_OK) {
            if ((sflags & PB_SYNC_CLIENT_IS_OWNER) == 0) {
                [self clearContents];
                connected = [self _ensurePboardConnected];
            }
        } else {
            [self _resetConnection];
            connected = NO;
        }
    }

    const char *cname = [_canonicalName UTF8String];
    BOOL wrote = NO;
    uint64_t nextItemID = 1ULL;

    for (id obj in objects) {
        uint64_t itemID = nextItemID++;

        if ([obj isKindOfClass:[NSPasteboardItem class]]) {
            NSPasteboardItem *item = (NSPasteboardItem *)obj;
            [item _attachToPasteboard:self itemID:itemID];
            for (NSString *rawType in [item types]) {
                NSString *norm = _edenNormalizeType(rawType);
                NSData *eagerData = [item _localDataForType:norm];
                id<NSPasteboardItemDataProvider> prov = [item _providerForType:norm];
                if (prov != nil && eagerData == nil) {
                    if (connected) {
                        _edenEnsurePromiseServerRegistered(_svcPort);
                        _EdenPromiseEntry *entry = [[_EdenPromiseEntry alloc] init];
                        entry->pasteboard = self;
                        entry->item = [item retain];
                        entry->provider = [prov retain];
                        entry->isLegacyOwner = NO;
                        entry->isWriterObject = NO;
                        entry->itemID = itemID;
                        entry->boardName = [_canonicalName copy];
                        entry->uti = [norm copy];
                        _edenRegisterPromiseEntry(entry);
                        [entry release];
                        if (pboard_client_put_flavor(_svcPort, cname, itemID, [norm UTF8String],
                                                     NULL, 0, PB_FLAVOR_PROMISED) == PB_OK) {
                            wrote = YES;
                        }
                    }
                    if (![_types containsObject:norm]) [_types addObject:norm];
                } else if (eagerData != nil) {
                    [_dataByType setObject:eagerData forKey:norm];
                    if (![_types containsObject:norm]) [_types addObject:norm];
                    if (connected) {
                        if (pboard_client_put_flavor(_svcPort, cname, itemID, [norm UTF8String],
                                                     [eagerData bytes], [eagerData length], 0) == PB_OK) {
                            wrote = YES;
                        }
                    } else {
                        wrote = YES;
                    }
                }
            }
        } else if ([obj isKindOfClass:[NSString class]]) {
            NSData *d = [(NSString *)obj dataUsingEncoding:NSUTF8StringEncoding];
            if (d) {
                [_dataByType setObject:d forKey:NSPasteboardTypeString];
                if (![_types containsObject:NSPasteboardTypeString]) [_types addObject:NSPasteboardTypeString];
                if (connected) {
                    if (pboard_client_put_flavor(_svcPort, cname, itemID,
                                                 [NSPasteboardTypeString UTF8String],
                                                 [d bytes], [d length], 0) == PB_OK)
                        wrote = YES;
                } else {
                    wrote = YES;
                }
            }
        } else if ([obj isKindOfClass:[NSURL class]]) {
            NSData *d = [[(NSURL *)obj absoluteString] dataUsingEncoding:NSUTF8StringEncoding];
            if (d) {
                [_dataByType setObject:d forKey:NSPasteboardTypeFileURL];
                if (![_types containsObject:NSPasteboardTypeFileURL]) [_types addObject:NSPasteboardTypeFileURL];
                if (connected) {
                    if (pboard_client_put_flavor(_svcPort, cname, itemID,
                                                 [NSPasteboardTypeFileURL UTF8String],
                                                 [d bytes], [d length], 0) == PB_OK)
                        wrote = YES;
                } else {
                    wrote = YES;
                }
            }
        } else if ([obj isKindOfClass:[NSData class]]) {
            NSData *d = (NSData *)obj;
            [_dataByType setObject:d forKey:NSPasteboardTypeString];
            if (![_types containsObject:NSPasteboardTypeString]) [_types addObject:NSPasteboardTypeString];
            if (connected) {
                if (pboard_client_put_flavor(_svcPort, cname, itemID,
                                             [NSPasteboardTypeString UTF8String],
                                             [d bytes], [d length], 0) == PB_OK)
                    wrote = YES;
            } else {
                wrote = YES;
            }
        } else if ([obj respondsToSelector:@selector(writableTypesForPasteboard:)]) {
            NSArray *wtypes = [obj writableTypesForPasteboard:self];
            for (NSString *rawType in wtypes) {
                NSString *norm = _edenNormalizeType(rawType);
                NSPasteboardWritingOptions opts = 0;
                if ([obj respondsToSelector:@selector(writingOptionsForType:pasteboard:)]) {
                    opts = [obj writingOptionsForType:norm pasteboard:self];
                }
                if ((opts & NSPasteboardWritingPromised) != 0) {
                    if (connected) {
                        _edenEnsurePromiseServerRegistered(_svcPort);
                        _EdenPromiseEntry *entry = [[_EdenPromiseEntry alloc] init];
                        entry->pasteboard = self;
                        entry->provider = [obj retain];
                        entry->isWriterObject = YES;
                        entry->itemID = itemID;
                        entry->boardName = [_canonicalName copy];
                        entry->uti = [norm copy];
                        _edenRegisterPromiseEntry(entry);
                        [entry release];
                        if (pboard_client_put_flavor(_svcPort, cname, itemID, [norm UTF8String],
                                                     NULL, 0, PB_FLAVOR_PROMISED) == PB_OK) {
                            wrote = YES;
                        }
                    }
                    if (![_types containsObject:norm]) [_types addObject:norm];
                } else if ([obj respondsToSelector:@selector(pasteboardPropertyListForType:)]) {
                    id plist = [obj pasteboardPropertyListForType:norm];
                    NSData *d = _edenSerializePropertyList(plist, norm);
                    if (d) {
                        [_dataByType setObject:d forKey:norm];
                        if (![_types containsObject:norm]) [_types addObject:norm];
                        if (connected) {
                            if (pboard_client_put_flavor(_svcPort, cname, itemID, [norm UTF8String],
                                                         [d bytes], [d length], 0) == PB_OK)
                                wrote = YES;
                        } else {
                            wrote = YES;
                        }
                    }
                }
            }
        }
    }
    pthread_mutex_unlock(&_lock);
    return wrote;
}

- (NSArray *)readObjectsForClasses:(NSArray *)classArray options:(NSDictionary *)options {
    BOOL fileURLsOnly = [[options objectForKey:NSPasteboardURLReadingFileURLsOnlyKey] boolValue];
    NSMutableArray *out = [NSMutableArray array];
    NSArray *items = [self pasteboardItems];

    for (NSPasteboardItem *item in items) {
        for (Class cls in classArray) {
            if (cls == [NSPasteboardItem class]) {
                [out addObject:item];
                break;
            } else if (cls == [NSString class]) {
                NSString *s = [item stringForType:NSPasteboardTypeString];
                if (s) {
                    [out addObject:s];
                    break;
                }
            } else if (cls == [NSURL class]) {
                NSString *u = [item stringForType:NSPasteboardTypeFileURL];
                if (!u) u = [item stringForType:NSPasteboardTypeURL];
                if (u) {
                    NSURL *url = [NSURL URLWithString:u];
                    if (url && (!fileURLsOnly || [url isFileURL])) {
                        [out addObject:url];
                        break;
                    }
                }
            } else if ([cls respondsToSelector:@selector(readableTypesForPasteboard:)]) {
                NSArray *rtypes = [cls readableTypesForPasteboard:self];
                NSString *avail = [item availableTypeFromArray:rtypes];
                if (avail != nil) {
                    id prop = nil;
                    NSPasteboardReadingOptions ropts = NSPasteboardReadingAsData;
                    if ([cls respondsToSelector:@selector(readingOptionsForType:pasteboard:)]) {
                        ropts = [cls readingOptionsForType:avail pasteboard:self];
                    }
                    if (ropts == NSPasteboardReadingAsString)
                        prop = [item stringForType:avail];
                    else if (ropts == NSPasteboardReadingAsPropertyList)
                        prop = [item propertyListForType:avail];
                    else
                        prop = [item dataForType:avail];
                    if (prop != nil) {
                        id instance = [[cls alloc] initWithPasteboardPropertyList:prop ofType:avail];
                        if (instance != nil) {
                            if ([instance respondsToSelector:@selector(_attachToPasteboard:itemID:)]) {
                                [instance _attachToPasteboard:self itemID:[item _itemID]];
                            }
                            [out addObject:[instance autorelease]];
                            break;
                        }
                    }
                }
            }
        }
    }
    return out;
}

@end

@implementation NSPasteboard

+ (NSPasteboard *)_edenPasteboardWithName:(NSString *)name {
    if (!name)
        name = NSGeneralPboard;
    pthread_mutex_lock(&sPasteboardsLock);
    if (!sPasteboards)
        sPasteboards = [[NSMutableDictionary alloc] init];
    NSPasteboard *pb = [[sPasteboards objectForKey:name] retain];
    if (!pb) {
        pb = [[_EdenPasteboard alloc] initWithName:name];
        [sPasteboards setObject:pb forKey:name];
    }
    pthread_mutex_unlock(&sPasteboardsLock);
    return [pb autorelease];
}

+(NSPasteboard *)generalPasteboard {
   return [self pasteboardWithName:NSGeneralPboard];
}

+(NSPasteboard *)pasteboardWithName:(NSString *)name {
   NSPasteboard *pb = [[NSDisplay currentDisplay] pasteboardWithName:name];
   if (!pb)
      pb = [self _edenPasteboardWithName:name];
   return pb;
}

+(NSPasteboard *)pasteboardWithUniqueName {
   mach_port_t svc = MACH_PORT_NULL;
   char outName[PBOARD_NAME_MAX] = {0};
   uint64_t cc = 0;
   if (pboard_client_connect(&svc) == KERN_SUCCESS && svc != MACH_PORT_NULL) {
      pb_status_t st = pboard_client_open(svc, NULL, outName, sizeof(outName), &cc);
      mach_port_deallocate(mach_task_self(), svc);
      if (st == PB_OK && outName[0] != '\0') {
         NSString *uname = [NSString stringWithUTF8String:outName];
         _EdenPasteboard *epb = (_EdenPasteboard *)[self _edenPasteboardWithName:uname];
         epb->_isUnique = YES;
         epb->_changeCount = cc;
         return epb;
      }
   }
   static uint64_t sLocalUnique = 1;
   NSString *fallback = [NSString stringWithFormat:@"com.apple.pasteboard.unique.local.%d.%llu",
                         (int)getpid(), (unsigned long long)sLocalUnique++];
   _EdenPasteboard *epb = (_EdenPasteboard *)[self _edenPasteboardWithName:fallback];
   epb->_isUnique = YES;
   return epb;
}

-(NSString *)name { return NSGeneralPboard; }
-(void)releaseGlobally {}
-(NSInteger)changeCount { return 0; }
-(NSInteger)clearContents { return 0; }
-(NSArray *)types { return [NSArray array]; }
-(NSArray *)pasteboardItems { return [NSArray array]; }
-(NSString *)_canonicalName { return _edenCanonicalBoardName([self name]); }
-(NSData *)_dataForItemID:(uint64_t)itemID type:(NSString *)type { (void)itemID; return [self dataForType:type]; }
-(BOOL)_setDropDestinationURL:(NSURL *)url { (void)url; return NO; }
-(NSURL *)_dropDestinationURL { return nil; }

-(NSString *)availableTypeFromArray:(NSArray *)types {
   NSArray *available=[self types];
   int      i,count=[types count];

   for(i=0;i<count;i++){
    NSString *check=[types objectAtIndex:i];

    if([available containsObject:check])
     return check;
   }

   return nil;
}

-(NSData *)dataForType:(NSString *)type { (void)type; return nil; }
-(NSString *)stringForType:(NSString *)type {
   NSData *data=[self dataForType:type];
   if (!data) return nil;
   return [[[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding] autorelease];
}

-(id)propertyListForType:(NSString *)type {
	NSData* data = [self dataForType: type];
	if (!data) return nil;
	NSString* errorDesc = nil;
	id plist = [NSPropertyListSerialization propertyListFromData: data mutabilityOption: NSPropertyListImmutable format: NULL errorDescription: &errorDesc];
	if (plist && errorDesc == nil) {
		return plist;
	}
	return nil;
}

-(NSInteger)declareTypes:(NSArray *)types owner:(id)owner {
   NSInvalidAbstractInvocation();
   return 0;
}
-(NSInteger)addTypes:(NSArray *)types owner:(id)owner {
   NSInvalidAbstractInvocation();
   return 0;
}
-(BOOL)setData:(NSData *)data forType:(NSString *)type { (void)data; (void)type; return NO; }
-(BOOL)setString:(NSString *)string forType:(NSString *)type {
   if (!string || !type)
       return NO;
   NSData *data=[string dataUsingEncoding:NSUTF8StringEncoding];
   return [self setData:data forType:type];
}

-(BOOL)setPropertyList:(id)plist forType:(NSString *)type {
	NSString* errorDesc = nil;
	NSData* data = [NSPropertyListSerialization dataFromPropertyList: plist format: NSPropertyListXMLFormat_v1_0 errorDescription: &errorDesc];
	if (data && errorDesc == nil) {
		return [self setData: data forType: type]; 
	}
   return NO;
}

-(BOOL)writeObjects:(NSArray *)objects { (void)objects; return NO; }
-(NSArray *)readObjectsForClasses:(NSArray *)classArray options:(NSDictionary *)options { (void)classArray; (void)options; return [NSArray array]; }

@end
