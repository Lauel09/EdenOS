/* Copyright (c) 2006-2007 Christopher J. W. Lloyd
 * Copyright (c) 2026 EdenOS Contributors
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 * ...
 */

#import <AppKit/NSPasteboard.h>
#import <AppKit/NSDisplay.h>
#import <AppKit/NSRaise.h>
#import <Foundation/Foundation.h>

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

@interface _EdenPasteboard : NSPasteboard {
    NSString *_name;
    NSMutableDictionary *_dataByType;
    NSMutableArray *_types;
    int _changeCount;
}
- (instancetype)initWithName:(NSString *)name;
@end

static NSMutableDictionary *sPasteboards = nil;

static NSString *_edenNormalizeType(NSString *type) {
    if (type == nil)
        return NSPasteboardTypeString;
    if ([type isEqualToString:NSStringPboardType] ||
        [type isEqualToString:@"public.utf8-plain-text"] ||
        [type isEqualToString:@"NSStringPboardType"])
        return NSPasteboardTypeString;
    return type;
}

@implementation _EdenPasteboard

- (instancetype)initWithName:(NSString *)name {
    self = [super init];
    if (self) {
        _name = [name copy];
        _dataByType = [[NSMutableDictionary alloc] init];
        _types = [[NSMutableArray alloc] init];
        _changeCount = 1;
    }
    return self;
}

- (void)dealloc {
    [_name release];
    [_dataByType release];
    [_types release];
    [super dealloc];
}

- (NSString *)_backingFilePath {
    NSString *safe = [_name stringByReplacingOccurrencesOfString:@"/" withString:@"_"];
    return [NSString stringWithFormat:@"/tmp/eden-pboard-%@.utf8", safe ? safe : @"general"];
}

- (NSString *)name {
    return _name;
}

- (int)changeCount {
    return _changeCount;
}

- (NSInteger)clearContents {
    [_dataByType removeAllObjects];
    [_types removeAllObjects];
    _changeCount++;
    return _changeCount;
}

- (NSArray *)types {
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
    [_dataByType removeAllObjects];
    [_types removeAllObjects];
    if (types)
        [_types addObjectsFromArray:types];
    _changeCount++;
    return _changeCount;
}

- (int)addTypes:(NSArray *)types owner:(id)owner {
    (void)owner;
    for (NSString *t in types) {
        if (![_types containsObject:t])
            [_types addObject:t];
    }
    _changeCount++;
    return _changeCount;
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
    if ([norm isEqualToString:NSPasteboardTypeString]) {
        [data writeToFile:[self _backingFilePath] atomically:NO];
    }
    _changeCount++;
    return YES;
}

- (NSData *)dataForType:(NSString *)type {
    NSString *norm = _edenNormalizeType(type);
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
    (void)options;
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
                if (url)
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
