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

#include "../../CoreServices/pboard/pboard_proto.h"

NSString *const NSPasteboardTypeString = @"public.utf8-plain-text";
NSString *const NSPasteboardTypePDF = @"com.adobe.pdf";
NSString *const NSPasteboardTypeTIFF = @"public.tiff";
NSString *const NSPasteboardTypeRTF = @"public.rtf";
NSString *const NSPasteboardTypeRTFD = @"com.apple.flat-rtfd";
NSString *const NSPasteboardTypeHTML = @"public.html";
NSString *const NSPasteboardTypeTabularText = @"public.utf8-tab-separated-values-text";
NSString *const NSPasteboardTypeFont = @"com.apple.cocoa.pasteboard.character-formatting";
NSString *const NSPasteboardTypeRuler = @"com.apple.cocoa.pasteboard.paragraph-formatting";
NSString *const NSPasteboardTypeColor = @"com.apple.cocoa.pasteboard.color";
NSString *const NSPasteboardTypeFileURL = @"public.file-url";

NSString * const NSColorPboardType=@"NSColorPboardType";
NSString * const NSFileContentsPboardType=@"NSFileContentsPboardType";
NSString * const NSFilenamesPboardType=@"NSFilenamesPboardType";
NSString * const NSFontPboardType=@"NSFontPboardType";
NSString * const NSPDFPboardType=@"NSPDFPboardType";
NSString * const NSPICTPboardType=@"NSPICTPboardType";
NSString * const NSPostScriptPboardType=@"NSPostScriptPboardType";
NSString * const NSRTFDPboardType=@"NSRTFDPboardType";
NSString * const NSRTFPboardType=@"NSRTFPboardType";
NSString * const NSRulerPboardType=@"NSRulerPboardType";
NSString * const NSStringPboardType=@"NSStringPboardType";
NSString * const NSTabularTextPboardType=@"NSTabularTextPboardType";
NSString * const NSTIFFPboardType=@"NSTIFFPboardType";
NSString * const NSURLPboardType=@"NSURLPboardType";

NSString * const NSDragPboard=@"NSDragPboard";
NSString * const NSFindPboard=@"NSFindPboard";
NSString * const NSFontPboard=@"NSFontPboard";
NSString * const NSGeneralPboard=@"NSGeneralPboard";
NSString * const NSRulerPboard=@"NSRulerPboard";

NSPasteboardName const NSPasteboardNameDrag = @"Apple CFPasteboard drag";
NSPasteboardName const NSPasteboardNameFind = @"Apple CFPasteboard find";
NSPasteboardName const NSPasteboardNameGeneral = @"Apple CFPasteboard general";
NSPasteboardReadingOptionKey const NSPasteboardURLReadingFileURLsOnlyKey = @"NSPasteboardURLReadingFileURLsOnlyKey";

@interface _EdenPasteboard : NSPasteboard {
    NSString *_name;
    NSString *_canonicalName;
    NSMutableDictionary *_dataByType;
    NSMutableArray *_types;
    uint64_t _changeCount;
    mach_port_t _svcPort;
    BOOL _svcOpened;
}
- (instancetype)initWithName:(NSString *)name;
@end

static NSMutableDictionary *sPasteboards = nil;

static NSString *_edenCanonicalBoardName(NSString *name) {
    if (name == nil || [name length] == 0 ||
        [name isEqualToString:NSGeneralPboard] ||
        [name isEqualToString:@"Apple CFPasteboard general"]) {
        return @"com.apple.pasteboard.clipboard";
    }
    if ([name isEqualToString:NSFindPboard] ||
        [name isEqualToString:@"Apple CFPasteboard find"]) {
        return @"com.apple.pasteboard.find";
    }
    if ([name isEqualToString:NSFontPboard])
        return @"com.apple.pasteboard.font";
    if ([name isEqualToString:NSRulerPboard])
        return @"com.apple.pasteboard.ruler";
    if ([name isEqualToString:NSDragPboard] ||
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
        [type isEqualToString:@"com.apple.flat-rtfd"])
        return NSPasteboardTypeRTFD;
    if ([type isEqualToString:NSTIFFPboardType] ||
        [type isEqualToString:@"public.tiff"])
        return NSPasteboardTypeTIFF;
    if ([type isEqualToString:NSPDFPboardType] ||
        [type isEqualToString:@"com.adobe.pdf"])
        return NSPasteboardTypePDF;
    if ([type isEqualToString:NSURLPboardType] ||
        [type isEqualToString:@"public.file-url"])
        return NSPasteboardTypeFileURL;
    return type;
}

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
    }
    return self;
}

- (void)dealloc {
    if (_svcPort != MACH_PORT_NULL) {
        mach_port_deallocate(mach_task_self(), _svcPort);
        _svcPort = MACH_PORT_NULL;
    }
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

- (int)changeCount {
    if ([self _ensurePboardConnected]) {
        uint64_t cc = 0;
        uint32_t flags = 0;
        pb_status_t st = pboard_client_sync(_svcPort, [_canonicalName UTF8String],
                                            _changeCount, &cc, &flags);
        if (st == PB_OK) {
            _changeCount = cc;
            return (int)_changeCount;
        }
        [self _resetConnection];
    }
    return (int)_changeCount;
}

- (NSInteger)clearContents {
    [_dataByType removeAllObjects];
    [_types removeAllObjects];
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
                                NSString *uti = [NSString stringWithUTF8String:s];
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

- (int)declareTypes:(NSArray *)types owner:(id)owner {
    (void)owner;
    NSInteger cc = [self clearContents];
    if (types)
        [_types addObjectsFromArray:types];
    return (int)cc;
}

- (int)addTypes:(NSArray *)types owner:(id)owner {
    (void)owner;
    for (NSString *t in types) {
        if (![_types containsObject:t])
            [_types addObject:t];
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
    if (!string)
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

- (BOOL)writeObjects:(NSArray *)objects {
    if (!objects || [objects count] == 0)
        return NO;
    BOOL wrote = NO;
    for (id obj in objects) {
        if ([obj isKindOfClass:[NSString class]]) {
            wrote = [self setString:(NSString *)obj forType:NSPasteboardTypeString] || wrote;
        } else if ([obj isKindOfClass:[NSURL class]]) {
            wrote = [self setString:[(NSURL *)obj absoluteString] forType:NSPasteboardTypeFileURL] || wrote;
        } else if ([obj isKindOfClass:[NSData class]]) {
            wrote = [self setData:(NSData *)obj forType:NSPasteboardTypeString] || wrote;
        }
    }
    return wrote;
}

- (NSArray *)readObjectsForClasses:(NSArray *)classArray options:(NSDictionary *)options {
    BOOL fileURLsOnly = [[options objectForKey:NSPasteboardURLReadingFileURLsOnlyKey] boolValue];
    NSMutableArray *out = [NSMutableArray array];
    for (Class cls in classArray) {
        if (cls == [NSString class]) {
            NSString *s = [self stringForType:NSPasteboardTypeString];
            if (s)
                [out addObject:s];
        } else if (cls == [NSURL class]) {
            NSString *u = [self stringForType:NSPasteboardTypeFileURL];
            if (u) {
                NSURL *url = [NSURL URLWithString:u];
                if (url && (!fileURLsOnly || [url isFileURL]))
                    [out addObject:url];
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
    if (!sPasteboards)
        sPasteboards = [[NSMutableDictionary alloc] init];
    NSPasteboard *pb = [sPasteboards objectForKey:name];
    if (!pb) {
        pb = [[[_EdenPasteboard alloc] initWithName:name] autorelease];
        [sPasteboards setObject:pb forKey:name];
    }
    return pb;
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

-(NSString *)name { return NSGeneralPboard; }
-(int)changeCount { return 0; }
-(NSInteger)clearContents { return 0; }
-(NSArray *)types { return [NSArray array]; }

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

-(int)declareTypes:(NSArray *)types owner:(id)owner { (void)types; (void)owner; return 0; }
-(int)addTypes:(NSArray *)types owner:(id)owner { (void)types; (void)owner; return 0; }
-(BOOL)setData:(NSData *)data forType:(NSString *)type { (void)data; (void)type; return NO; }
-(BOOL)setString:(NSString *)string forType:(NSString *)type {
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
