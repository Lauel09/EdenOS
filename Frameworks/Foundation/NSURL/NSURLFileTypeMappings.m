/*
 * Copyright (c) 2026 EdenOS Contributors
 * SPDX-License-Identifier: MPL-2.0
 */

#import <Foundation/NSArray.h>
#import <Foundation/NSCharacterSet.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSObject.h>
#import <Foundation/NSString.h>

@interface NSURLFileTypeMappings : NSObject {
@private
    NSDictionary *_extensionToMIME;
    NSDictionary *_mimeToExtensions;
}

+ (NSURLFileTypeMappings *)sharedMappings;
- (NSString *)MIMETypeForExtension:(NSString *)extension;
- (NSString *)preferredExtensionForMIMEType:(NSString *)mimeType;
- (NSArray *)extensionsForMIMEType:(NSString *)mimeType;

@end

@implementation NSURLFileTypeMappings

+ (NSURLFileTypeMappings *)sharedMappings {
    static NSURLFileTypeMappings *shared = nil;
    @synchronized(self) {
        if (shared == nil) {
            shared = [[self alloc] init];
        }
    }
    return shared;
}

- (instancetype)init {
    self = [super init];
    if (self == nil) {
        return nil;
    }

    NSMutableDictionary *extMap = [[NSMutableDictionary alloc] init];
    NSMutableDictionary *mimeMap = [[NSMutableDictionary alloc] init];

    struct MappingEntry {
        const char *mime;
        const char *exts[5];
    };

    static const struct MappingEntry kEntries[] = {
        {"text/html", {"html", "htm", "shtml", "jhtml", NULL}},
        {"text/plain", {"txt", "text", "conf", NULL, NULL}},
        {"text/css", {"css", NULL, NULL, NULL, NULL}},
        {"text/xml", {"xml", "xsl", "xsd", NULL, NULL}},
        {"text/csv", {"csv", NULL, NULL, NULL, NULL}},
        {"application/x-javascript", {"js", "mjs", NULL, NULL, NULL}},
        {"application/json", {"json", NULL, NULL, NULL, NULL}},
        {"application/pdf", {"pdf", NULL, NULL, NULL, NULL}},
        {"application/xhtml+xml", {"xhtml", "xht", NULL, NULL, NULL}},
        {"application/zip", {"zip", NULL, NULL, NULL, NULL}},
        {"application/gzip", {"gz", NULL, NULL, NULL, NULL}},
        {"application/x-tar", {"tar", NULL, NULL, NULL, NULL}},
        {"application/wasm", {"wasm", NULL, NULL, NULL, NULL}},
        {"application/rtf", {"rtf", NULL, NULL, NULL, NULL}},
        {"application/octet-stream", {"bin", "exe", "dmg", NULL, NULL}},
        {"image/png", {"png", NULL, NULL, NULL, NULL}},
        {"image/jpeg", {"jpg", "jpeg", "jpe", NULL, NULL}},
        {"image/gif", {"gif", NULL, NULL, NULL, NULL}},
        {"image/svg+xml", {"svg", "svgz", NULL, NULL, NULL}},
        {"image/webp", {"webp", NULL, NULL, NULL, NULL}},
        {"image/x-icon", {"ico", NULL, NULL, NULL, NULL}},
        {"image/bmp", {"bmp", NULL, NULL, NULL, NULL}},
        {"image/tiff", {"tiff", "tif", NULL, NULL, NULL}},
        {"video/mp4", {"mp4", "m4v", NULL, NULL, NULL}},
        {"video/webm", {"webm", NULL, NULL, NULL, NULL}},
        {"video/ogg", {"ogv", NULL, NULL, NULL, NULL}},
        {"video/quicktime", {"mov", "qt", NULL, NULL, NULL}},
        {"video/x-msvideo", {"avi", NULL, NULL, NULL, NULL}},
        {"video/x-matroska", {"mkv", NULL, NULL, NULL, NULL}},
        {"audio/mpeg", {"mp3", "mpga", NULL, NULL, NULL}},
        {"audio/mp4", {"m4a", NULL, NULL, NULL, NULL}},
        {"audio/ogg", {"ogg", "oga", "opus", NULL, NULL}},
        {"audio/x-wav", {"wav", NULL, NULL, NULL, NULL}},
        {"audio/flac", {"flac", NULL, NULL, NULL, NULL}},
        {"audio/aac", {"aac", NULL, NULL, NULL, NULL}},
        {"font/woff", {"woff", NULL, NULL, NULL, NULL}},
        {"font/woff2", {"woff2", NULL, NULL, NULL, NULL}},
        {"font/ttf", {"ttf", NULL, NULL, NULL, NULL}},
        {"font/otf", {"otf", NULL, NULL, NULL, NULL}},
    };

    size_t count = sizeof(kEntries) / sizeof(kEntries[0]);
    for (size_t i = 0; i < count; i++) {
        NSString *mime = [NSString stringWithUTF8String:kEntries[i].mime];
        NSMutableArray *extList = [[NSMutableArray alloc] init];
        for (size_t j = 0; j < 5 && kEntries[i].exts[j] != NULL; j++) {
            NSString *ext = [NSString stringWithUTF8String:kEntries[i].exts[j]];
            [extList addObject:ext];
            if ([extMap objectForKey:ext] == nil) {
                [extMap setObject:mime forKey:ext];
            }
        }
        NSArray *immutableExts = [extList copy];
        [mimeMap setObject:immutableExts forKey:mime];
        [immutableExts release];
        [extList release];
    }

    NSArray *jsExts = [mimeMap objectForKey:@"application/x-javascript"];
    if (jsExts != nil) {
        [mimeMap setObject:jsExts forKey:@"application/javascript"];
        [mimeMap setObject:jsExts forKey:@"text/javascript"];
    }

    _extensionToMIME = [extMap copy];
    _mimeToExtensions = [mimeMap copy];
    [extMap release];
    [mimeMap release];
    return self;
}

- (void)dealloc {
    [_extensionToMIME release];
    [_mimeToExtensions release];
    [super dealloc];
}

- (NSString *)MIMETypeForExtension:(NSString *)extension {
    if (extension == nil || [extension length] == 0) {
        return nil;
    }
    NSString *clean = extension;
    while ([clean hasPrefix:@"."]) {
        clean = [clean substringFromIndex:1];
    }
    if ([clean length] == 0) {
        return nil;
    }
    return [_extensionToMIME objectForKey:[clean lowercaseString]];
}

- (NSArray *)extensionsForMIMEType:(NSString *)mimeType {
    if (mimeType == nil || [mimeType length] == 0) {
        return nil;
    }
    NSString *clean = mimeType;
    NSRange semi = [clean rangeOfString:@";"];
    if (semi.location != NSNotFound) {
        clean = [clean substringToIndex:semi.location];
    }
    clean = [clean stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    if ([clean length] == 0) {
        return nil;
    }
    return [_mimeToExtensions objectForKey:[clean lowercaseString]];
}

- (NSString *)preferredExtensionForMIMEType:(NSString *)mimeType {
    NSArray *exts = [self extensionsForMIMEType:mimeType];
    if (exts == nil || [exts count] == 0) {
        return nil;
    }
    return [exts objectAtIndex:0];
}

@end
