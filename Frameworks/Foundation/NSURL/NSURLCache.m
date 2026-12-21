/* Copyright (c) 2006-2007 Christopher J. W. Lloyd
 * Modified for EdenOS (SPDX-License-Identifier: MPL-2.0) — RFC 9111 memory + disk NSURLCache. */
#import <Foundation/NSURLCache.h>
#import <Foundation/NSProcessInfo.h>
#import <Foundation/NSCachedURLResponse.h>
#import <Foundation/NSURLRequest.h>
#import <Foundation/NSString.h>
#import <Foundation/NSPathUtilities.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSCharacterSet.h>
#import <Foundation/NSData.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSHTTPURLResponse.h>
#import <Foundation/NSFileManager.h>
#import <Foundation/NSMutableSet.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSSortDescriptor.h>
#import <Foundation/NSURL.h>
#import <CoreFoundation/CFUUID.h>

@interface NSHTTPURLResponse(private)
-initWithURL:(NSURL *)url statusCode:(NSInteger)statusCode headers:(NSDictionary *)headers;
@end

static NSString *_eden_header_ci(NSDictionary *headers, NSString *name) {
    if (!headers || !name) return nil;
    for (id k in headers) {
        if ([k isKindOfClass:[NSString class]] &&
            [(NSString *)k caseInsensitiveCompare:name] == NSOrderedSame) {
            id v = [headers objectForKey:k];
            return [v isKindOfClass:[NSString class]] ? (NSString *)v : [v description];
        }
    }
    return nil;
}

@implementation NSURLCache

static NSURLCache *shared = nil;

+(NSURLCache *)sharedURLCache {
    @synchronized(self) {
        if (shared == nil) {
            NSString *path = [NSSearchPathForDirectoriesInDomains(NSCachesDirectory, NSUserDomainMask, YES) lastObject];
            if (!path || [path length] == 0) path = @"/tmp";
            path = [path stringByAppendingPathComponent:@"NSURLCache"];
            [[NSFileManager defaultManager] createDirectoryAtPath:path withIntermediateDirectories:YES attributes:nil error:NULL];
            shared = [[NSURLCache alloc] initWithMemoryCapacity:4 * 1024 * 1024 diskCapacity:20 * 1024 * 1024 diskPath:path];
        }
    }
    return shared;
}

+(void)setSharedURLCache:(NSURLCache *)cache {
    @synchronized(self) {
        cache = [cache retain];
        [shared release];
        shared = cache;
    }
}

-initWithMemoryCapacity:(NSUInteger)memoryCapacity diskCapacity:(NSUInteger)diskCapacity diskPath:(NSString *)diskPath {
    _path = [diskPath copy];
    _memoryCapacity = memoryCapacity;
    _diskCapacity = diskCapacity;
    _currentMemoryUsage = 0;
    _currentDiskUsage = 0;
    _memoryCache = [[NSMutableDictionary alloc] init];
    _memoryAccess = [[NSMutableArray alloc] init];

    if (_path) {
        [[NSFileManager defaultManager] createDirectoryAtPath:_path withIntermediateDirectories:YES attributes:nil error:NULL];
        _diskCache = [[NSMutableDictionary alloc] initWithContentsOfFile:[_path stringByAppendingPathComponent:@"cache"]];
    }
    if (_diskCache == nil) {
        _diskCache = [[NSMutableDictionary alloc] init];
    } else {
        for (NSString *k in _diskCache) {
            NSDictionary *props = [_diskCache objectForKey:k];
            _currentDiskUsage += (NSUInteger)[[props objectForKey:@"size"] integerValue];
        }
    }
    return self;
}

-(void)dealloc {
    [_path release];
    [_memoryCache release];
    [_memoryAccess release];
    [_diskCache release];
    [super dealloc];
}

-(NSUInteger)memoryCapacity { return _memoryCapacity; }
-(NSUInteger)diskCapacity { return _diskCapacity; }
-(NSUInteger)currentDiskUsage { @synchronized(self) { return _currentDiskUsage; } }
-(NSUInteger)currentMemoryUsage { @synchronized(self) { return _currentMemoryUsage; } }

-(void)setMemoryCapacity:(NSUInteger)memoryCapacity {
    @synchronized(self) {
        _memoryCapacity = memoryCapacity;
        if (_memoryCapacity == 0) {
            [_memoryCache removeAllObjects];
            [_memoryAccess removeAllObjects];
            _currentMemoryUsage = 0;
        }
    }
}

-(void)setDiskCapacity:(NSUInteger)diskCapacity {
    @synchronized(self) {
        _diskCapacity = diskCapacity;
    }
}

static BOOL _eden_vary_matches(NSCachedURLResponse *cached, NSURLRequest *request) {
    if (![[cached response] isKindOfClass:[NSHTTPURLResponse class]]) return YES;
    NSDictionary *respHeaders = [(NSHTTPURLResponse *)[cached response] allHeaderFields];
    NSString *vary = _eden_header_ci(respHeaders, @"Vary");
    if (!vary || [vary length] == 0) return YES;
    if ([[vary stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]] isEqualToString:@"*"]) return NO;
    NSDictionary *savedReqHeaders = [[cached userInfo] objectForKey:@"_eden_vary_headers"];
    if (!savedReqHeaders) return YES;
    NSArray *fields = [vary componentsSeparatedByString:@","];
    for (NSString *raw in fields) {
        NSString *f = [raw stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
        if ([f length] == 0) continue;
        NSString *a = [savedReqHeaders objectForKey:[f lowercaseString]];
        NSString *b = [request valueForHTTPHeaderField:f];
        if (!a) a = @"";
        if (!b) b = @"";
        if (![a isEqualToString:b]) return NO;
    }
    return YES;
}

-(NSCachedURLResponse *)cachedResponseForRequest:(NSURLRequest *)request {
    NSString *key = [[request URL] absoluteString];
    if (!key) return nil;

    @synchronized(self) {
        NSCachedURLResponse *result = [_memoryCache objectForKey:key];
        if (result != nil) {
            if (_eden_vary_matches(result, request)) return [[result retain] autorelease];
            return nil;
        }

        if (_path && _diskCapacity > 0) {
            NSMutableDictionary *properties = [_diskCache objectForKey:key];
            if (properties != nil) {
                NSString *file = [properties objectForKey:@"file"];
                NSString *dataPath = [[_path stringByAppendingPathComponent:file] stringByAppendingPathExtension:@"data"];
                NSString *headerPath = [[_path stringByAppendingPathComponent:file] stringByAppendingPathExtension:@"headers"];
                NSData *data = [NSData dataWithContentsOfFile:dataPath];
                NSDictionary *headers = [NSDictionary dictionaryWithContentsOfFile:headerPath];
                NSInteger statusCode = [properties objectForKey:@"statusCode"] ? [[properties objectForKey:@"statusCode"] integerValue] : 200;
                NSDictionary *userInfo = [properties objectForKey:@"userInfo"];

                if (data != nil && headers != nil) {
                    NSHTTPURLResponse *response = [[[NSHTTPURLResponse alloc] initWithURL:[request URL] statusCode:statusCode headers:headers] autorelease];
                    result = [[[NSCachedURLResponse alloc] initWithResponse:response data:data userInfo:userInfo storagePolicy:NSURLCacheStorageAllowed] autorelease];
                    if (!_eden_vary_matches(result, request)) return nil;

                    properties = [[properties mutableCopy] autorelease];
                    [properties setObject:[NSString stringWithFormat:@"%f", [[NSDate date] timeIntervalSinceReferenceDate]] forKey:@"lastAccess"];
                    [_diskCache setObject:properties forKey:key];
                    [_diskCache writeToFile:[_path stringByAppendingPathComponent:@"cache"] atomically:YES];
                    return result;
                }
            }
        }
    }
    return nil;
}

-(NSString *)nextFileForDiskCache {
    CFUUIDRef uuid = CFUUIDCreate(NULL);
    NSString *result = [(NSString *)CFUUIDCreateString(NULL, uuid) autorelease];
    CFRelease(uuid);
    return result;
}

-(void)reduceDiskCacheForSize:(NSUInteger)chunk {
    if (!_path || _diskCapacity == 0) return;
    NSMutableArray *bySize = [[[_diskCache allValues] mutableCopy] autorelease];
    NSSortDescriptor *sort = [NSSortDescriptor sortDescriptorWithKey:@"lastAccess" ascending:NO];
    [bySize sortUsingDescriptors:[NSArray arrayWithObject:sort]];

    NSInteger i, count = (NSInteger)[bySize count];
    NSUInteger total = 0;
    for (i = 0; i < count; i++) {
        NSDictionary *check = [bySize objectAtIndex:(NSUInteger)i];
        NSUInteger size = (NSUInteger)[[check objectForKey:@"size"] integerValue];
        if (total + size + chunk > _diskCapacity) break;
        total += size;
    }
    for (; i < count; i++) {
        NSDictionary *check = [bySize objectAtIndex:(NSUInteger)i];
        NSString *u = [check objectForKey:@"url"];
        if (u) [_diskCache removeObjectForKey:u];
    }
    _currentDiskUsage = total;

    NSMutableSet *allValidFiles = [[[NSMutableSet alloc] init] autorelease];
    [allValidFiles addObject:@"cache"];
    for (NSString *key in _diskCache) {
        NSDictionary *properties = [_diskCache objectForKey:key];
        NSString *f = [properties objectForKey:@"file"];
        if (f) {
            [allValidFiles addObject:[f stringByAppendingPathExtension:@"headers"]];
            [allValidFiles addObject:[f stringByAppendingPathExtension:@"data"]];
        }
    }
    NSArray *allFiles = [[NSFileManager defaultManager] contentsOfDirectoryAtPath:_path error:NULL];
    for (NSString *check in allFiles) {
        if (![allValidFiles containsObject:check]) {
            [[NSFileManager defaultManager] removeItemAtPath:[_path stringByAppendingPathComponent:check] error:NULL];
        }
    }
}

-(void)storeDiskCachedResponse:(NSCachedURLResponse *)cachedResponse forRequest:(NSURLRequest *)request {
    if (!_path || _diskCapacity == 0) return;
    NSString *key = [[request URL] absoluteString];
    if (!key) return;
    NSURLResponse *response = [cachedResponse response];
    NSData *data = [cachedResponse data];
    if (!data || [data length] > _diskCapacity) return;

    [self reduceDiskCacheForSize:[data length]];

    NSMutableDictionary *properties = [NSMutableDictionary dictionary];
    [properties setObject:[NSString stringWithFormat:@"%lu", (unsigned long)[data length]] forKey:@"size"];
    NSString *file = [self nextFileForDiskCache];
    [properties setObject:file forKey:@"file"];
    [properties setObject:[NSString stringWithFormat:@"%f", [[NSDate date] timeIntervalSinceReferenceDate]] forKey:@"lastAccess"];
    [properties setObject:key forKey:@"url"];
    if ([response isKindOfClass:[NSHTTPURLResponse class]]) {
        [properties setObject:[NSNumber numberWithInteger:[(NSHTTPURLResponse *)response statusCode]] forKey:@"statusCode"];
    }
    if ([cachedResponse userInfo]) {
        [properties setObject:[cachedResponse userInfo] forKey:@"userInfo"];
    }

    NSString *headersPath = [[_path stringByAppendingPathComponent:file] stringByAppendingPathExtension:@"headers"];
    NSString *dataPath = [[_path stringByAppendingPathComponent:file] stringByAppendingPathExtension:@"data"];

    NSDictionary *hdrs = [response isKindOfClass:[NSHTTPURLResponse class]]
        ? [(NSHTTPURLResponse *)response allHeaderFields] : [NSDictionary dictionary];
    if (![hdrs writeToFile:headersPath atomically:YES]) return;
    if (![data writeToFile:dataPath atomically:YES]) return;

    [_diskCache setObject:properties forKey:key];
    _currentDiskUsage += [data length];
    [_diskCache writeToFile:[_path stringByAppendingPathComponent:@"cache"] atomically:YES];
}

-(void)storeCachedResponse:(NSCachedURLResponse *)response forRequest:(NSURLRequest *)request {
    if (!response || !request || ![request URL]) return;
    if ([response storagePolicy] == NSURLCacheStorageNotAllowed) return;

    /* Respect Cache-Control: no-store */
    if ([[response response] isKindOfClass:[NSHTTPURLResponse class]]) {
        NSString *cc = _eden_header_ci([(NSHTTPURLResponse *)[response response] allHeaderFields], @"Cache-Control");
        if (cc && [[cc lowercaseString] rangeOfString:@"no-store"].location != NSNotFound) {
            return;
        }
    }

    /* Attach storedAt timestamp + Vary header values into userInfo */
    NSMutableDictionary *ui = [response userInfo] ? [[[response userInfo] mutableCopy] autorelease] : [NSMutableDictionary dictionary];
    if (![ui objectForKey:@"_eden_stored_at"]) {
        [ui setObject:[NSNumber numberWithDouble:[[NSDate date] timeIntervalSince1970]] forKey:@"_eden_stored_at"];
    }
    if ([[response response] isKindOfClass:[NSHTTPURLResponse class]]) {
        NSString *vary = _eden_header_ci([(NSHTTPURLResponse *)[response response] allHeaderFields], @"Vary");
        if (vary && [vary length] > 0) {
            NSMutableDictionary *vh = [NSMutableDictionary dictionary];
            for (NSString *raw in [vary componentsSeparatedByString:@","]) {
                NSString *f = [raw stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
                if ([f length] > 0) {
                    NSString *val = [request valueForHTTPHeaderField:f];
                    [vh setObject:(val ? val : @"") forKey:[f lowercaseString]];
                }
            }
            [ui setObject:vh forKey:@"_eden_vary_headers"];
        }
    }

    NSCachedURLResponse *wrapped = [[[NSCachedURLResponse alloc] initWithResponse:[response response]
                                                                             data:[response data]
                                                                         userInfo:ui
                                                                    storagePolicy:[response storagePolicy]] autorelease];

    NSString *key = [[request URL] absoluteString];
    NSUInteger sz = [[wrapped data] length];

    @synchronized(self) {
        if (_memoryCapacity > 0 && sz <= _memoryCapacity) {
            NSCachedURLResponse *prev = [_memoryCache objectForKey:key];
            if (prev) {
                _currentMemoryUsage = (_currentMemoryUsage >= [[prev data] length]) ? (_currentMemoryUsage - [[prev data] length]) : 0;
                [_memoryAccess removeObject:key];
            }
            while (_currentMemoryUsage + sz > _memoryCapacity && [_memoryAccess count] > 0) {
                NSString *evictKey = [_memoryAccess objectAtIndex:0];
                NSCachedURLResponse *ev = [_memoryCache objectForKey:evictKey];
                if (ev) {
                    NSUInteger esz = [[ev data] length];
                    _currentMemoryUsage = (_currentMemoryUsage >= esz) ? (_currentMemoryUsage - esz) : 0;
                    [_memoryCache removeObjectForKey:evictKey];
                }
                [_memoryAccess removeObjectAtIndex:0];
            }
            [_memoryCache setObject:wrapped forKey:key];
            [_memoryAccess addObject:key];
            _currentMemoryUsage += sz;
        }

        if ([wrapped storagePolicy] == NSURLCacheStorageAllowed) {
            [self storeDiskCachedResponse:wrapped forRequest:request];
        }
    }
}

-(void)removeAllCachedResponses {
    @synchronized(self) {
        [_memoryCache removeAllObjects];
        [_memoryAccess removeAllObjects];
        _currentMemoryUsage = 0;

        [_diskCache removeAllObjects];
        _currentDiskUsage = 0;

        if (_path) {
            NSArray *allFiles = [[NSFileManager defaultManager] contentsOfDirectoryAtPath:_path error:NULL];
            for (NSString *check in allFiles) {
                [[NSFileManager defaultManager] removeItemAtPath:[_path stringByAppendingPathComponent:check] error:NULL];
            }
        }
    }
}

-(void)removeCachedResponseForRequest:(NSURLRequest *)request {
    NSString *key = [[request URL] absoluteString];
    if (!key) return;
    @synchronized(self) {
        NSCachedURLResponse *prev = [_memoryCache objectForKey:key];
        if (prev) {
            NSUInteger esz = [[prev data] length];
            _currentMemoryUsage = (_currentMemoryUsage >= esz) ? (_currentMemoryUsage - esz) : 0;
            [_memoryCache removeObjectForKey:key];
            [_memoryAccess removeObject:key];
        }
        NSDictionary *dprev = [_diskCache objectForKey:key];
        if (dprev) {
            NSUInteger dsz = (NSUInteger)[[dprev objectForKey:@"size"] integerValue];
            _currentDiskUsage = (_currentDiskUsage >= dsz) ? (_currentDiskUsage - dsz) : 0;
            NSString *file = [dprev objectForKey:@"file"];
            if (_path && file) {
                [[NSFileManager defaultManager] removeItemAtPath:[[_path stringByAppendingPathComponent:file] stringByAppendingPathExtension:@"data"] error:NULL];
                [[NSFileManager defaultManager] removeItemAtPath:[[_path stringByAppendingPathComponent:file] stringByAppendingPathExtension:@"headers"] error:NULL];
            }
            [_diskCache removeObjectForKey:key];
            if (_path) [_diskCache writeToFile:[_path stringByAppendingPathComponent:@"cache"] atomically:YES];
        }
    }
}

@end
