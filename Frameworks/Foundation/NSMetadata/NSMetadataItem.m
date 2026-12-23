/*
 * Copyright (c) 2007 Christopher J. W. Lloyd
 * Copyright (c) 2026 EdenOS Contributors
 * SPDX-License-Identifier: MPL-2.0
 */

#import <Foundation/NSArray.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSFileManager.h>
#import <Foundation/NSObject.h>
#import <Foundation/NSString.h>
#import <Foundation/NSURL.h>
#import <Foundation/NSValue.h>

FOUNDATION_EXPORT NSString *const NSMetadataItemURLKey;
FOUNDATION_EXPORT NSString *const NSMetadataItemPathKey;
FOUNDATION_EXPORT NSString *const NSMetadataItemFSNameKey;
FOUNDATION_EXPORT NSString *const NSMetadataItemDisplayNameKey;
FOUNDATION_EXPORT NSString *const NSMetadataItemFSSizeKey;
FOUNDATION_EXPORT NSString *const NSMetadataItemFSCreationDateKey;
FOUNDATION_EXPORT NSString *const NSMetadataItemFSContentChangeDateKey;
FOUNDATION_EXPORT NSString *const NSMetadataItemIsUbiquitousKey;

@interface NSMetadataItem : NSObject {
    NSURL *_url;
    NSDictionary *_attributes;
}

- (instancetype)initWithURL:(NSURL *)url;
- (id)valueForAttribute:(NSString *)key;
- (NSDictionary *)valuesForAttributes:(NSArray *)keys;
- (NSArray *)attributes;

@end

@implementation NSMetadataItem

- (instancetype)init {
    self = [super init];
    if (self == nil) {
        return nil;
    }
    _attributes = [[NSDictionary alloc] init];
    return self;
}

- (instancetype)initWithURL:(NSURL *)url {
    if (url == nil || ![url isFileURL]) {
        [self release];
        return nil;
    }
    NSString *path = [url path];
    NSFileManager *fm = [NSFileManager defaultManager];
    if (path == nil || ![fm fileExistsAtPath:path]) {
        [self release];
        return nil;
    }

    self = [super init];
    if (self == nil) {
        return nil;
    }

    _url = [url copy];
    NSMutableDictionary *dict = [[NSMutableDictionary alloc] init];
    [dict setObject:_url forKey:NSMetadataItemURLKey];
    [dict setObject:path forKey:NSMetadataItemPathKey];
    NSString *fsName = [path lastPathComponent];
    if (fsName != nil) {
        [dict setObject:fsName forKey:NSMetadataItemFSNameKey];
        [dict setObject:fsName forKey:NSMetadataItemDisplayNameKey];
    }
    [dict setObject:[NSNumber numberWithBool:NO] forKey:NSMetadataItemIsUbiquitousKey];

    NSDictionary *fileAttrs = [fm attributesOfItemAtPath:path error:NULL];
    if (fileAttrs != nil) {
        id sz = [fileAttrs objectForKey:NSFileSize];
        if (sz != nil) {
            [dict setObject:sz forKey:NSMetadataItemFSSizeKey];
        }
        id cdate = [fileAttrs objectForKey:NSFileCreationDate];
        if (cdate != nil) {
            [dict setObject:cdate forKey:NSMetadataItemFSCreationDateKey];
        }
        id mdate = [fileAttrs objectForKey:NSFileModificationDate];
        if (mdate != nil) {
            [dict setObject:mdate forKey:NSMetadataItemFSContentChangeDateKey];
        }
    }

    _attributes = [dict copy];
    [dict release];
    return self;
}

- (void)dealloc {
    [_url release];
    [_attributes release];
    [super dealloc];
}

- (id)valueForAttribute:(NSString *)key {
    if (key == nil) {
        return nil;
    }
    return [_attributes objectForKey:key];
}

- (NSDictionary *)valuesForAttributes:(NSArray *)keys {
    if (keys == nil) {
        return [NSDictionary dictionary];
    }
    NSMutableDictionary *out = [NSMutableDictionary dictionaryWithCapacity:[keys count]];
    for (NSString *key in keys) {
        id val = [_attributes objectForKey:key];
        if (val != nil) {
            [out setObject:val forKey:key];
        }
    }
    return out;
}

- (NSArray *)attributes {
    return [_attributes allKeys];
}

@end
