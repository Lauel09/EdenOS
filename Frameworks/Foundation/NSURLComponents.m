/* ravynOS NSURLComponents/NSURLQueryItem, clean-room from the public
   Foundation/NSURL.h interface (RFC 3986) and host behaviour probes. */
#import <Foundation/NSURLComponents.h>
#import <Foundation/NSURL.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSMutableArray.h>
#import <Foundation/NSMutableString.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSException.h>
#import <Foundation/NSZone.h>
#include <stdlib.h>
#include <string.h>

static const char *kUnreserved = "-._~";
static const char *kPathExtra = "/:@!$&'()*+,;=";
static const char *kQueryExtra = "/?:@!$&'()*+,;=";
static const char *kUserExtra = ":!$&'()*+,;=";
static const char *kHostExtra = ":[]!$&'()*+,;=";
static const char *kItemExtra = "!$'()*+,;:@/?";

static int hexval(int c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static BOOL isHexPair(const char *p) {
    return p[0] && p[1] && hexval((unsigned char)p[0]) >= 0 && hexval((unsigned char)p[1]) >= 0;
}

static BOOL allowedChar(unsigned char c, const char *extra) {
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) return YES;
    if (strchr(kUnreserved, c)) return YES;
    return extra != NULL && strchr(extra, c) != NULL;
}

static BOOL hasInvalidPercent(NSString *s) {
    if (s == nil) return NO;
    const char *utf8 = [s UTF8String];
    NSUInteger n = strlen(utf8);
    for (NSUInteger i = 0; i < n; i++) {
        if (utf8[i] != '%') continue;
        if (i + 2 >= n || !isHexPair(utf8 + i + 1)) return YES;
        i += 2;
    }
    return NO;
}

static void validatePercentEncoded(NSString *s) {
    if (hasInvalidPercent(s))
        [NSException raise:NSInvalidArgumentException format:@"invalid percent-encoded string %@", s];
}

static NSString *normalizeComponent(NSString *s, const char *extra) {
    if (s == nil) return nil;
    const char *utf8 = [s UTF8String];
    NSUInteger n = strlen(utf8);
    char *out = malloc(n * 3 + 1);
    NSUInteger o = 0;
    for (NSUInteger i = 0; i < n; i++) {
        unsigned char c = (unsigned char)utf8[i];
        if (c == '%' && i + 2 < n && isHexPair(utf8 + i + 1)) {
            out[o++] = '%';
        } else if (allowedChar(c, extra)) {
            out[o++] = (char)c;
        } else {
            static const char hex[] = "0123456789ABCDEF";
            out[o++] = '%';
            out[o++] = hex[c >> 4];
            out[o++] = hex[c & 0xF];
        }
    }
    out[o] = 0;
    NSString *r = [NSString stringWithUTF8String:out];
    free(out);
    return r;
}

static NSString *decodeComponent(NSString *s) {
    if (s == nil) return nil;
    const char *utf8 = [s UTF8String];
    NSUInteger n = strlen(utf8);
    char *out = malloc(n + 1);
    NSUInteger o = 0;
    for (NSUInteger i = 0; i < n; i++) {
        if (utf8[i] == '%' && i + 2 < n && isHexPair(utf8 + i + 1)) {
            out[o++] = (char)((hexval(utf8[i + 1]) << 4) | hexval(utf8[i + 2]));
            i += 2;
        } else {
            out[o++] = utf8[i];
        }
    }
    out[o] = 0;
    NSString *r = [NSString stringWithUTF8String:out];
    free(out);
    return r;
}

@implementation NSURLQueryItem

+ (instancetype)queryItemWithName:(NSString *)name value:(NSString *)value {
    return [[[self alloc] initWithName:name value:value] autorelease];
}
- (instancetype)initWithName:(NSString *)name value:(NSString *)value {
    self = [super init];
    if (self) {
        _name = [name copy];
        _value = [value copy];
    }
    return self;
}
- (void)dealloc {
    [_name release];
    [_value release];
    [super dealloc];
}
- (NSString *)name { return _name; }
- (NSString *)value { return _value; }
- (id)copyWithZone:(NSZone *)zone {
    return [[NSURLQueryItem allocWithZone:zone] initWithName:_name value:_value];
}
+ (BOOL)supportsSecureCoding { return YES; }

@end

@implementation NSURLComponents

- (instancetype)init {
    return [super init];
}

- (void)dealloc {
    [_scheme release];
    [_user release];
    [_password release];
    [_host release];
    [_port release];
    [_path release];
    [_query release];
    [_fragment release];
    [super dealloc];
}

static BOOL isValidScheme(NSString *scheme) {
    if ([scheme length] == 0) return NO;
    for (NSUInteger i = 0; i < [scheme length]; i++) {
        unichar c = [scheme characterAtIndex:i];
        BOOL alpha = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        if (i == 0 && !alpha) return NO;
        if (!alpha && !(c >= '0' && c <= '9') && c != '+' && c != '-' && c != '.') return NO;
    }
    return YES;
}

- (BOOL)parseAuthority:(NSString *)authority {
    NSString *hostport = authority;
    NSRange at = [authority rangeOfString:@"@" options:NSBackwardsSearch];
    if (at.location != NSNotFound) {
        NSString *userinfo = [authority substringToIndex:at.location];
        hostport = [authority substringFromIndex:at.location + 1];
        NSRange colon = [userinfo rangeOfString:@":"];
        if (colon.location != NSNotFound) {
            _user = [normalizeComponent([userinfo substringToIndex:colon.location], kUserExtra) retain];
            _password = [normalizeComponent([userinfo substringFromIndex:colon.location + 1], kUserExtra) retain];
        } else {
            _user = [normalizeComponent(userinfo, kUserExtra) retain];
        }
    }
    NSString *host = hostport;
    NSString *port = nil;
    if ([hostport hasPrefix:@"["]) {
        NSRange close = [hostport rangeOfString:@"]"];
        if (close.location != NSNotFound) {
            host = [hostport substringToIndex:close.location + 1];
            NSString *rest = [hostport substringFromIndex:close.location + 1];
            if ([rest hasPrefix:@":"]) port = [rest substringFromIndex:1];
        }
    } else {
        NSRange colon = [hostport rangeOfString:@":" options:NSBackwardsSearch];
        if (colon.location != NSNotFound) {
            host = [hostport substringToIndex:colon.location];
            port = [hostport substringFromIndex:colon.location + 1];
        }
    }
    if (![self validateHost:host]) return NO;
    _host = [normalizeComponent(host, kHostExtra) retain];
    if (port != nil && [port length] > 0) {
        _port = [[NSNumber alloc] initWithInteger:atoi([port UTF8String])];
    }
    return YES;
}

- (BOOL)validateHost:(NSString *)host {
    const char *utf8 = [host UTF8String];
    NSUInteger n = strlen(utf8);
    for (NSUInteger i = 0; i < n; i++) {
        unsigned char c = (unsigned char)utf8[i];
        if (c == '%' && i + 2 < n && isHexPair(utf8 + i + 1)) { i += 2; continue; }
        if (!allowedChar(c, kHostExtra)) return NO;
    }
    return YES;
}

- (BOOL)parseString:(NSString *)URLString {
    if (URLString == nil) return NO;
    NSUInteger n = [URLString length];
    NSUInteger i = 0;
    NSRange colon = [URLString rangeOfString:@":"];
    if (colon.location != NSNotFound) {
        NSString *maybe = [URLString substringToIndex:colon.location];
        if (isValidScheme(maybe)) {
            _scheme = [maybe copy];
            i = colon.location + 1;
        }
    }
    NSString *rest = [URLString substringFromIndex:i];
    NSUInteger r = 0;
    if ([rest hasPrefix:@"//"]) {
        r = 2;
        NSUInteger end = r;
        while (end < [rest length]) {
            unichar c = [rest characterAtIndex:end];
            if (c == '/' || c == '?' || c == '#') break;
            end++;
        }
        NSString *authority = [rest substringWithRange:NSMakeRange(r, end - r)];
        if (![self parseAuthority:authority]) return NO;
        r = end;
    }
    rest = [rest substringFromIndex:r];
    NSRange q = [rest rangeOfString:@"?"];
    NSRange h = [rest rangeOfString:@"#"];
    NSUInteger pathEnd = [rest length];
    if (q.location != NSNotFound && q.location < pathEnd) pathEnd = q.location;
    if (h.location != NSNotFound && h.location < pathEnd) pathEnd = h.location;
    if (pathEnd > 0 || _host == nil) {
        _path = [normalizeComponent([rest substringToIndex:pathEnd], kPathExtra) retain];
    } else {
        _path = [@"" retain];
    }
    NSUInteger pos = pathEnd;
    if (pos < [rest length] && [rest characterAtIndex:pos] == '?') {
        NSUInteger end = pos + 1;
        while (end < [rest length] && [rest characterAtIndex:end] != '#') end++;
        _query = [normalizeComponent([rest substringWithRange:NSMakeRange(pos + 1, end - pos - 1)], kQueryExtra) retain];
        pos = end;
    }
    if (pos < [rest length] && [rest characterAtIndex:pos] == '#') {
        _fragment = [normalizeComponent([rest substringFromIndex:pos + 1], kQueryExtra) retain];
    }
    return YES;
}

- (instancetype)initWithString:(NSString *)URLString {
    self = [self init];
    if (self) {
        if (![self parseString:URLString]) {
            [self release];
            return nil;
        }
    }
    return self;
}
+ (instancetype)componentsWithString:(NSString *)URLString {
    return [[[self alloc] initWithString:URLString] autorelease];
}

- (instancetype)initWithURL:(NSURL *)url resolvingAgainstBaseURL:(BOOL)resolve {
    NSString *s;
    if (resolve && [url scheme] == nil && [url baseURL] != nil)
        s = [[url absoluteURL] absoluteString];
    else
        s = [url absoluteString];
    return [self initWithString:s];
}
+ (instancetype)componentsWithURL:(NSURL *)url resolvingAgainstBaseURL:(BOOL)resolve {
    return [[[self alloc] initWithURL:url resolvingAgainstBaseURL:resolve] autorelease];
}

- (NSString *)scheme { return _scheme; }
- (void)setScheme:(NSString *)scheme {
    if (scheme != nil && !isValidScheme(scheme))
        [NSException raise:NSInvalidArgumentException format:@"invalid scheme %@", scheme];
    [_scheme release];
    _scheme = [scheme copy];
}
- (NSString *)user { return decodeComponent(_user); }
- (void)setUser:(NSString *)user {
    [_user release];
    _user = [normalizeComponent(user, kUserExtra) retain];
}
- (NSString *)password { return decodeComponent(_password); }
- (void)setPassword:(NSString *)password {
    [_password release];
    _password = [normalizeComponent(password, kUserExtra) retain];
}
- (NSString *)host { return decodeComponent(_host); }
- (void)setHost:(NSString *)host {
    [_host release];
    _host = [normalizeComponent(host, kHostExtra) retain];
}
- (NSNumber *)port { return _port; }
- (void)setPort:(NSNumber *)port {
    if (port != nil && [port integerValue] < 0)
        [NSException raise:NSInvalidArgumentException format:@"invalid port %@", port];
    [_port release];
    _port = [port copy];
}
- (NSString *)path { return decodeComponent(_path); }
- (void)setPath:(NSString *)path {
    [_path release];
    _path = [normalizeComponent(path, kPathExtra) retain];
}
- (NSString *)query { return decodeComponent(_query); }
- (void)setQuery:(NSString *)query {
    [_query release];
    _query = [normalizeComponent(query, kQueryExtra) retain];
}
- (NSString *)fragment { return decodeComponent(_fragment); }
- (void)setFragment:(NSString *)fragment {
    [_fragment release];
    _fragment = [normalizeComponent(fragment, kQueryExtra) retain];
}

- (NSString *)percentEncodedPath { return _path; }
- (void)setPercentEncodedPath:(NSString *)path {
    validatePercentEncoded(path);
    [_path release];
    _path = [normalizeComponent(path, kPathExtra) retain];
}
- (NSString *)percentEncodedQuery { return _query; }
- (void)setPercentEncodedQuery:(NSString *)query {
    validatePercentEncoded(query);
    [_query release];
    _query = [normalizeComponent(query, kQueryExtra) retain];
}
- (NSString *)percentEncodedFragment { return _fragment; }
- (void)setPercentEncodedFragment:(NSString *)fragment {
    validatePercentEncoded(fragment);
    [_fragment release];
    _fragment = [normalizeComponent(fragment, kQueryExtra) retain];
}
- (NSString *)percentEncodedUser { return _user; }
- (void)setPercentEncodedUser:(NSString *)user {
    validatePercentEncoded(user);
    [_user release];
    _user = [normalizeComponent(user, kUserExtra) retain];
}
- (NSString *)percentEncodedPassword { return _password; }
- (void)setPercentEncodedPassword:(NSString *)password {
    validatePercentEncoded(password);
    [_password release];
    _password = [normalizeComponent(password, kUserExtra) retain];
}
- (NSString *)percentEncodedHost { return _host; }
- (void)setPercentEncodedHost:(NSString *)host {
    validatePercentEncoded(host);
    [_host release];
    _host = [normalizeComponent(host, kHostExtra) retain];
}

- (NSArray *)queryItems {
    if (_query == nil) return nil;
    if ([_query length] == 0) return [NSArray array];
    NSMutableArray *items = [NSMutableArray array];
    for (NSString *pair in [_query componentsSeparatedByString:@"&"]) {
        NSRange eq = [pair rangeOfString:@"="];
        if (eq.location == NSNotFound) {
            [items addObject:[NSURLQueryItem queryItemWithName:decodeComponent(pair) value:nil]];
        } else {
            [items addObject:[NSURLQueryItem queryItemWithName:
                decodeComponent([pair substringToIndex:eq.location])
                value:decodeComponent([pair substringFromIndex:eq.location + 1])]];
        }
    }
    return items;
}
- (void)setQueryItems:(NSArray *)queryItems {
    NSMutableString *s = [NSMutableString string];
    BOOL first = YES;
    for (NSURLQueryItem *item in queryItems) {
        if (!first) [s appendString:@"&"];
        first = NO;
        [s appendString:normalizeComponent([item name], kItemExtra)];
        if ([item value] != nil) {
            [s appendString:@"="];
            [s appendString:normalizeComponent([item value], kItemExtra)];
        }
    }
    [_query release];
    _query = [s copy];
}

- (NSString *)string {
    BOOL authority = _user != nil || _password != nil || _host != nil || _port != nil;
    if (authority && _path != nil && [_path length] > 0 && ![_path hasPrefix:@"/"]) return nil;
    if (!authority && _path != nil && [_path hasPrefix:@"//"]) return nil;
    NSMutableString *s = [NSMutableString string];
    if (_scheme != nil) [s appendFormat:@"%@:", _scheme];
    if (authority) {
        [s appendString:@"//"];
        if (_user != nil) {
            [s appendString:_user];
            if (_password != nil) [s appendFormat:@":%@", _password];
            [s appendString:@"@"];
        }
        if (_host != nil) [s appendString:_host];
        if (_port != nil) [s appendFormat:@":%@", _port];
    }
    if (_path != nil) [s appendString:_path];
    if (_query != nil) [s appendFormat:@"?%@", _query];
    if (_fragment != nil) [s appendFormat:@"#%@", _fragment];
    return s;
}

- (NSURL *)URL { return [NSURL URLWithString:[self string]]; }
- (NSURL *)URLRelativeToURL:(NSURL *)baseURL {
    return [NSURL URLWithString:[self string] relativeToURL:baseURL];
}

- (id)copyWithZone:(NSZone *)zone {
    NSURLComponents *c = [[NSURLComponents allocWithZone:zone] init];
    c->_scheme = [_scheme copy];
    c->_user = [_user copy];
    c->_password = [_password copy];
    c->_host = [_host copy];
    c->_port = [_port copy];
    c->_path = [_path copy];
    c->_query = [_query copy];
    c->_fragment = [_fragment copy];
    return c;
}

@end
