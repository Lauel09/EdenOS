/* Copyright (c) 2006-2007 Christopher J. W. Lloyd
 * Modified for EdenOS (SPDX-License-Identifier: MPL-2.0) — RFC 6265 cookie parsing & matching. */
#import <Foundation/NSHTTPCookie.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSCharacterSet.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSString.h>
#import <Foundation/NSURL.h>
#import <string.h>
#import <strings.h>
#import <stdlib.h>
#import <time.h>

NSString *const NSHTTPCookieSecure = @"Secure";
NSString *const NSHTTPCookieDiscard = @"Discard";
NSString *const NSHTTPCookieExpires = @"Expires";
NSString *const NSHTTPCookieMaximumAge = @"MaximumAge";
NSString *const NSHTTPCookieOriginURL = @"OriginURL";

NSString *const NSHTTPCookieVersion = @"Version";
NSString *const NSHTTPCookieDomain = @"Domain";
NSString *const NSHTTPCookiePath = @"Path";
NSString *const NSHTTPCookieName = @"Name";
NSString *const NSHTTPCookiePort = @"Port";
NSString *const NSHTTPCookieValue = @"Value";

NSString *const NSHTTPCookieComment = @"Comment";
NSString *const NSHTTPCookieCommentURL = @"CommentURL";

static NSString *const kEdenCookieHTTPOnlyKey = @"HttpOnly";

static NSDate *_eden_parse_http_date(NSString *str) {
    if (!str || [str length] == 0) return nil;
    const char *cstr = [str UTF8String];
    if (!cstr) return nil;
    struct tm tmval;
    memset(&tmval, 0, sizeof(tmval));
    const char *fmts[] = {
        "%a, %d %b %Y %H:%M:%S GMT",
        "%a, %d-%b-%Y %H:%M:%S GMT",
        "%a, %d %b %y %H:%M:%S GMT",
        "%a, %d-%b-%y %H:%M:%S GMT",
        "%A, %d-%b-%y %H:%M:%S GMT",
        "%a %b %d %H:%M:%S %Y",
        NULL
    };
    for (int i = 0; fmts[i] != NULL; i++) {
        memset(&tmval, 0, sizeof(tmval));
        if (strptime(cstr, fmts[i], &tmval) != NULL) {
            time_t t = timegm(&tmval);
            if (t != (time_t)-1) {
                return [NSDate dateWithTimeIntervalSince1970:(NSTimeInterval)t];
            }
        }
    }
    return nil;
}

static NSString *_eden_default_path_for_url(NSURL *url) {
    NSString *p = [url path];
    if (!p || [p length] == 0 || ![p hasPrefix:@"/"]) return @"/";
    NSRange lastSlash = [p rangeOfString:@"/" options:NSBackwardsSearch];
    if (lastSlash.location == NSNotFound || lastSlash.location == 0) return @"/";
    return [p substringToIndex:lastSlash.location];
}

/* Split a combined Set-Cookie header value into individual cookie strings
 * without breaking on commas inside Expires=Wed, 09 Jun 2026 ... */
static NSArray *_eden_split_set_cookie_header(NSString *raw) {
    NSMutableArray *out = [NSMutableArray array];
    if (!raw || [raw length] == 0) return out;
    /* First split by newlines (libcurl / Foundation multi-header join) */
    NSArray *lines = [raw componentsSeparatedByString:@"\n"];
    for (NSString *line in lines) {
        NSString *trimmed = [line stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
        if ([trimmed length] == 0) continue;
        /* Check for comma-separated cookies (skipping weekday commas like "Mon, ") */
        NSUInteger len = [trimmed length];
        NSUInteger start = 0;
        for (NSUInteger i = 0; i < len; i++) {
            if ([trimmed characterAtIndex:i] == ',') {
                /* Heuristic: if the previous 3 chars look like a weekday after "expires=", skip */
                NSString *before = [[trimmed substringWithRange:NSMakeRange(start, i - start)] lowercaseString];
                BOOL insideExpires = NO;
                NSRange expRange = [before rangeOfString:@"expires=" options:NSBackwardsSearch];
                if (expRange.location != NSNotFound) {
                    NSString *afterExp = [before substringFromIndex:expRange.location + expRange.length];
                    if ([afterExp rangeOfString:@";"].location == NSNotFound && [afterExp length] <= 12) {
                        insideExpires = YES;
                    }
                }
                if (!insideExpires) {
                    NSString *part = [[trimmed substringWithRange:NSMakeRange(start, i - start)]
                        stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
                    if ([part length] > 0) [out addObject:part];
                    start = i + 1;
                }
            }
        }
        if (start < len) {
            NSString *part = [[trimmed substringFromIndex:start]
                stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
            if ([part length] > 0) [out addObject:part];
        }
    }
    return out;
}

@implementation NSHTTPCookie

+(NSArray *)cookiesWithResponseHeaderFields:(NSDictionary *)headerFields forURL:(NSURL *)url {
    NSMutableArray *result = [NSMutableArray array];
    if (!headerFields) return result;

    NSMutableArray *rawCookies = [NSMutableArray array];
    for (id key in headerFields) {
        if ([key isKindOfClass:[NSString class]] &&
            [(NSString *)key caseInsensitiveCompare:@"Set-Cookie"] == NSOrderedSame) {
            id val = [headerFields objectForKey:key];
            if ([val isKindOfClass:[NSString class]]) {
                [rawCookies addObjectsFromArray:_eden_split_set_cookie_header((NSString *)val)];
            } else if ([val isKindOfClass:[NSArray class]]) {
                for (id item in (NSArray *)val) {
                    if ([item isKindOfClass:[NSString class]]) {
                        [rawCookies addObjectsFromArray:_eden_split_set_cookie_header((NSString *)item)];
                    }
                }
            }
        }
    }

    NSString *defaultHost = [[url host] lowercaseString];
    NSString *defaultPath = _eden_default_path_for_url(url);

    for (NSString *cookieStr in rawCookies) {
        NSArray *parts = [cookieStr componentsSeparatedByString:@";"];
        if ([parts count] == 0) continue;

        NSString *nameVal = [[parts objectAtIndex:0]
            stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
        NSRange eq = [nameVal rangeOfString:@"="];
        if (eq.location == NSNotFound || eq.location == 0) continue;

        NSString *name = [[nameVal substringToIndex:eq.location]
            stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
        NSString *value = [[nameVal substringFromIndex:eq.location + 1]
            stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
        if ([name length] == 0) continue;

        NSMutableDictionary *props = [NSMutableDictionary dictionary];
        [props setObject:name forKey:NSHTTPCookieName];
        [props setObject:value forKey:NSHTTPCookieValue];
        if (url) [props setObject:url forKey:NSHTTPCookieOriginURL];
        if (defaultHost) [props setObject:defaultHost forKey:NSHTTPCookieDomain];
        [props setObject:defaultPath forKey:NSHTTPCookiePath];
        [props setObject:@"0" forKey:NSHTTPCookieVersion];

        BOOL hasExplicitExpiry = NO;
        BOOL hasMaxAge = NO;

        for (NSUInteger i = 1; i < [parts count]; i++) {
            NSString *attr = [[parts objectAtIndex:i]
                stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
            if ([attr length] == 0) continue;
            NSRange aeq = [attr rangeOfString:@"="];
            NSString *akey = (aeq.location == NSNotFound) ? attr : [attr substringToIndex:aeq.location];
            NSString *aval = (aeq.location == NSNotFound) ? @"" : [attr substringFromIndex:aeq.location + 1];
            akey = [[akey stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]] lowercaseString];
            aval = [aval stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];

            if ([akey isEqualToString:@"domain"]) {
                if ([aval length] > 0) {
                    NSString *dom = [aval lowercaseString];
                    if (![dom hasPrefix:@"."]) dom = [@"." stringByAppendingString:dom];
                    [props setObject:dom forKey:NSHTTPCookieDomain];
                }
            } else if ([akey isEqualToString:@"path"]) {
                if ([aval length] > 0 && [aval hasPrefix:@"/"]) {
                    [props setObject:aval forKey:NSHTTPCookiePath];
                }
            } else if ([akey isEqualToString:@"max-age"]) {
                long long secs = strtoll([aval UTF8String], NULL, 10);
                [props setObject:aval forKey:NSHTTPCookieMaximumAge];
                NSDate *exp = (secs <= 0)
                    ? [NSDate dateWithTimeIntervalSince1970:0]
                    : [NSDate dateWithTimeIntervalSinceNow:(NSTimeInterval)secs];
                [props setObject:exp forKey:NSHTTPCookieExpires];
                hasMaxAge = YES;
                hasExplicitExpiry = YES;
            } else if ([akey isEqualToString:@"expires"]) {
                if (!hasMaxAge) {
                    NSDate *exp = _eden_parse_http_date(aval);
                    if (exp) {
                        [props setObject:exp forKey:NSHTTPCookieExpires];
                        hasExplicitExpiry = YES;
                    }
                }
            } else if ([akey isEqualToString:@"secure"]) {
                [props setObject:@"TRUE" forKey:NSHTTPCookieSecure];
            } else if ([akey isEqualToString:@"httponly"]) {
                [props setObject:@"TRUE" forKey:kEdenCookieHTTPOnlyKey];
            } else if ([akey isEqualToString:@"version"]) {
                [props setObject:aval forKey:NSHTTPCookieVersion];
            } else if ([akey isEqualToString:@"comment"]) {
                [props setObject:aval forKey:NSHTTPCookieComment];
            } else if ([akey isEqualToString:@"discard"]) {
                [props setObject:@"TRUE" forKey:NSHTTPCookieDiscard];
            }
        }

        if (!hasExplicitExpiry) {
            [props setObject:@"TRUE" forKey:NSHTTPCookieDiscard];
        }

        NSHTTPCookie *cookie = [NSHTTPCookie cookieWithProperties:props];
        if (cookie) [result addObject:cookie];
    }

    return result;
}

+(NSDictionary *)requestHeaderFieldsWithCookies:(NSArray *)cookies {
    if (!cookies || [cookies count] == 0) return [NSDictionary dictionary];
    NSMutableArray *pairs = [NSMutableArray arrayWithCapacity:[cookies count]];
    for (NSHTTPCookie *c in cookies) {
        NSString *n = [c name];
        NSString *v = [c value];
        if (n && [n length] > 0) {
            [pairs addObject:[NSString stringWithFormat:@"%@=%@", n, v ? v : @""]];
        }
    }
    if ([pairs count] == 0) return [NSDictionary dictionary];
    return [NSDictionary dictionaryWithObject:[pairs componentsJoinedByString:@"; "] forKey:@"Cookie"];
}

+cookieWithProperties:(NSDictionary *)properties {
    return [[[self alloc] initWithProperties:properties] autorelease];
}

-initWithProperties:(NSDictionary *)properties {
    if (!properties) {
        [self release];
        return nil;
    }
    NSMutableDictionary *norm = [[properties mutableCopy] autorelease];
    NSString *name = [norm objectForKey:NSHTTPCookieName];
    NSString *value = [norm objectForKey:NSHTTPCookieValue];
    if (!name || !value) {
        [self release];
        return nil;
    }
    if (![norm objectForKey:NSHTTPCookieDomain]) {
        id origin = [norm objectForKey:NSHTTPCookieOriginURL];
        NSURL *u = [origin isKindOfClass:[NSURL class]] ? origin
                 : ([origin isKindOfClass:[NSString class]] ? [NSURL URLWithString:origin] : nil);
        if ([u host]) [norm setObject:[[u host] lowercaseString] forKey:NSHTTPCookieDomain];
    }
    if (![norm objectForKey:NSHTTPCookiePath]) {
        [norm setObject:@"/" forKey:NSHTTPCookiePath];
    }
    if (![norm objectForKey:NSHTTPCookieExpires]) {
        id maxAge = [norm objectForKey:NSHTTPCookieMaximumAge];
        if (maxAge) {
            double secs = [maxAge doubleValue];
            [norm setObject:[NSDate dateWithTimeIntervalSinceNow:secs] forKey:NSHTTPCookieExpires];
        }
    }
    _properties = [norm copy];
    return self;
}

-(void)dealloc {
    [_properties release];
    [super dealloc];
}

-copyWithZone:(NSZone *)zone {
    return [self retain];
}

-(NSDictionary *)properties {
    return _properties;
}

-(BOOL)isSecure {
    id v = [_properties objectForKey:NSHTTPCookieSecure];
    if (!v) return NO;
    if ([v isKindOfClass:[NSNumber class]]) return [v boolValue];
    if ([v isKindOfClass:[NSString class]]) {
        return [(NSString *)v caseInsensitiveCompare:@"TRUE"] == NSOrderedSame ||
               [(NSString *)v isEqualToString:@"1"] ||
               [(NSString *)v caseInsensitiveCompare:@"YES"] == NSOrderedSame;
    }
    return NO;
}

-(BOOL)isHTTPOnly {
    id v = [_properties objectForKey:kEdenCookieHTTPOnlyKey];
    if (!v) return NO;
    if ([v isKindOfClass:[NSNumber class]]) return [v boolValue];
    if ([v isKindOfClass:[NSString class]]) {
        return [(NSString *)v caseInsensitiveCompare:@"TRUE"] == NSOrderedSame ||
               [(NSString *)v isEqualToString:@"1"] ||
               [(NSString *)v caseInsensitiveCompare:@"YES"] == NSOrderedSame;
    }
    return NO;
}

-(BOOL)isSessionOnly {
    id discard = [_properties objectForKey:NSHTTPCookieDiscard];
    if ([discard isKindOfClass:[NSNumber class]] && [discard boolValue]) return YES;
    if ([discard isKindOfClass:[NSString class]] &&
        ([(NSString *)discard caseInsensitiveCompare:@"TRUE"] == NSOrderedSame ||
         [(NSString *)discard isEqualToString:@"1"])) {
        return YES;
    }
    return ([self expiresDate] == nil);
}

-(NSDate *)expiresDate {
    id v = [_properties objectForKey:NSHTTPCookieExpires];
    if ([v isKindOfClass:[NSDate class]]) return (NSDate *)v;
    if ([v isKindOfClass:[NSString class]]) return _eden_parse_http_date((NSString *)v);
    return nil;
}

-(NSUInteger)version {
    id v = [_properties objectForKey:NSHTTPCookieVersion];
    return v ? (NSUInteger)[v integerValue] : 0;
}

-(NSString *)domain {
    return [_properties objectForKey:NSHTTPCookieDomain];
}

-(NSString *)path {
    NSString *p = [_properties objectForKey:NSHTTPCookiePath];
    return p ? p : @"/";
}

-(NSString *)name {
    return [_properties objectForKey:NSHTTPCookieName];
}

-(NSArray *)portList {
    id v = [_properties objectForKey:NSHTTPCookiePort];
    if ([v isKindOfClass:[NSArray class]]) return (NSArray *)v;
    if ([v isKindOfClass:[NSString class]] && [(NSString *)v length] > 0) {
        NSArray *parts = [(NSString *)v componentsSeparatedByString:@","];
        NSMutableArray *nums = [NSMutableArray array];
        for (NSString *p in parts) [nums addObject:[NSNumber numberWithInteger:[p integerValue]]];
        return nums;
    }
    return nil;
}

-(NSString *)value {
    return [_properties objectForKey:NSHTTPCookieValue];
}

-(NSString *)comment {
    return [_properties objectForKey:NSHTTPCookieComment];
}

-(NSURL *)commentURL {
    id v = [_properties objectForKey:NSHTTPCookieCommentURL];
    if ([v isKindOfClass:[NSURL class]]) return (NSURL *)v;
    if ([v isKindOfClass:[NSString class]]) return [NSURL URLWithString:(NSString *)v];
    return nil;
}

-(BOOL)isEqual:(id)other {
    if (other == self) return YES;
    if (![other isKindOfClass:[NSHTTPCookie class]]) return NO;
    NSHTTPCookie *o = (NSHTTPCookie *)other;
    return [[self name] isEqualToString:[o name]] &&
           [[self domain] caseInsensitiveCompare:[o domain]] == NSOrderedSame &&
           [[self path] isEqualToString:[o path]];
}

-(NSUInteger)hash {
    return [[self name] hash] ^ [[[self domain] lowercaseString] hash] ^ [[self path] hash];
}

@end
