/* SPDX-License-Identifier: MPL-2.0 */
#import "WKWPEBridge.h"
#import "WKInternal.h"

extern "C" {
#include <IOSurface/IOSurfaceRef.h>
}
#include <gio/gio.h>
#include <glib.h>
#include <libsoup/soup.h>
#include <math.h>
#include <poll.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <wpe/webkit.h>
#include <wpe/wpe-platform-eden.h>
#include <wpe/wpe-platform.h>

#pragma mark - Shared GLib / Cocoa RunLoop Pump

@interface _WKWPEGlibPump : NSObject
+ (void)retainPump;
+ (void)releasePump;
+ (void)pumpOnce;
@end

static NSInteger sPumpRefCount = 0;
static NSTimer *sPumpTimer = nil;

@implementation _WKWPEGlibPump

+ (void)_tick:(NSTimer *)timer {
    (void)timer;
    [self pumpOnce];
}

+ (void)pumpOnce {
    GMainContext *ctx = g_main_context_default();
    if (!ctx) {
        return;
    }
    int budget = 64;
    while (budget-- > 0 && g_main_context_iteration(ctx, FALSE)) {
    }
}

+ (void)retainPump {
    sPumpRefCount++;
    if (sPumpRefCount == 1 && !sPumpTimer) {
        sPumpTimer = [NSTimer timerWithTimeInterval:0.01
                                             target:self
                                           selector:@selector(_tick:)
                                           userInfo:nil
                                            repeats:YES];
        NSRunLoop *rl = [NSRunLoop mainRunLoop];
        if (rl) {
            [rl addTimer:sPumpTimer forMode:NSDefaultRunLoopMode];
            [rl addTimer:sPumpTimer forMode:NSRunLoopCommonModes];
        }
    }
}

+ (void)releasePump {
    if (sPumpRefCount > 0) {
        sPumpRefCount--;
    }
    if (sPumpRefCount == 0 && sPumpTimer) {
        [sPumpTimer invalidate];
        sPumpTimer = nil;
    }
}

@end

#pragma mark - Environment & Value Conversion Helpers

static void WKWPEEnsureEnvironment(void) {
    setenv("WEBKIT_EXEC_PATH", "/usr/libexec/wpe-webkit-2.0", 0);
    setenv("WPE_DISPLAY", "eden", 0);
    setenv("WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS", "1", 0);
    setenv("WEBKIT_DISABLE_DMABUF_RENDERER", "1", 0);
    setenv("WEBKIT_DISABLE_COMPOSITING_MODE", "1", 0);
    setenv("WEBKIT_SKIA_ENABLE_CPU_RENDERING", "1", 0);
}

static id WKWPEConvertJSCValueDepth(JSCValue *val, int depth) {
    if (!val || depth > 32) {
        return nil;
    }
    if (jsc_value_is_undefined(val)) {
        return nil;
    }
    if (jsc_value_is_null(val)) {
        return [NSNull null];
    }
    if (jsc_value_is_boolean(val)) {
        return @(jsc_value_to_boolean(val) ? YES : NO);
    }
    if (jsc_value_is_number(val)) {
        return @(jsc_value_to_double(val));
    }
    if (jsc_value_is_string(val)) {
        char *str = jsc_value_to_string(val);
        NSString *ns = str ? [NSString stringWithUTF8String:str] : @"";
        g_free(str);
        return ns ?: @"";
    }
    if (jsc_value_is_array(val)) {
        JSCValue *lenVal = jsc_value_object_get_property(val, "length");
        guint len = 0;
        if (lenVal) {
            if (jsc_value_is_number(lenVal)) {
                double d = jsc_value_to_double(lenVal);
                if (d > 0.0 && d < 65536.0) {
                    len = (guint)d;
                }
            }
            g_object_unref(lenVal);
        }
        NSMutableArray *arr = [NSMutableArray arrayWithCapacity:len];
        for (guint i = 0; i < len; i++) {
            JSCValue *elem = jsc_value_object_get_property_at_index(val, i);
            id obj = WKWPEConvertJSCValueDepth(elem, depth + 1);
            if (elem) {
                g_object_unref(elem);
            }
            [arr addObject:obj ?: [NSNull null]];
        }
        return [arr copy];
    }
    if (jsc_value_is_object(val)) {
        gchar **props = jsc_value_object_enumerate_properties(val);
        NSMutableDictionary *dict = [NSMutableDictionary dictionary];
        if (props) {
            for (gchar **p = props; *p != NULL; p++) {
                NSString *key = [NSString stringWithUTF8String:*p];
                if (!key) {
                    continue;
                }
                JSCValue *child = jsc_value_object_get_property(val, *p);
                id obj = WKWPEConvertJSCValueDepth(child, depth + 1);
                if (child) {
                    g_object_unref(child);
                }
                if (obj) {
                    dict[key] = obj;
                }
            }
            g_strfreev(props);
        }
        return [dict copy];
    }
    return nil;
}

static JSCValue *WKWPECreateJSCValueFromObjC(JSCContext *ctx, id obj, int depth) {
    if (!ctx) {
        return NULL;
    }
    if (!obj || depth > 32) {
        return jsc_value_new_undefined(ctx);
    }
    if ([obj isKindOfClass:[NSNull class]]) {
        return jsc_value_new_null(ctx);
    }
    if ([obj isKindOfClass:[NSNumber class]]) {
        NSNumber *num = (NSNumber *)obj;
        const char *enc = [num objCType];
        if (enc && (strcmp(enc, @encode(BOOL)) == 0 || strcmp(enc, "c") == 0 || strcmp(enc, "B") == 0)) {
            if (num == (id)kCFBooleanTrue || num == (id)kCFBooleanFalse || strcmp(enc, "B") == 0) {
                return jsc_value_new_boolean(ctx, [num boolValue] ? TRUE : FALSE);
            }
        }
        return jsc_value_new_number(ctx, [num doubleValue]);
    }
    if ([obj isKindOfClass:[NSString class]]) {
        return jsc_value_new_string(ctx, [(NSString *)obj UTF8String] ?: "");
    }
    if ([obj isKindOfClass:[NSArray class]]) {
        NSArray *arr = (NSArray *)obj;
        JSCValue *jsArr = jsc_value_new_array(ctx, G_TYPE_NONE);
        for (NSUInteger i = 0; i < arr.count; i++) {
            JSCValue *elem = WKWPECreateJSCValueFromObjC(ctx, arr[i], depth + 1);
            if (elem) {
                jsc_value_object_set_property_at_index(jsArr, (guint)i, elem);
                g_object_unref(elem);
            }
        }
        return jsArr;
    }
    if ([obj isKindOfClass:[NSDictionary class]]) {
        NSDictionary *dict = (NSDictionary *)obj;
        JSCValue *jsObj = jsc_value_new_object(ctx, NULL, NULL);
        for (id key in dict) {
            NSString *kstr = [key isKindOfClass:[NSString class]] ? (NSString *)key : [key description];
            const char *ckey = [kstr UTF8String];
            if (!ckey) {
                continue;
            }
            JSCValue *val = WKWPECreateJSCValueFromObjC(ctx, dict[key], depth + 1);
            if (val) {
                jsc_value_object_set_property(jsObj, ckey, val);
                g_object_unref(val);
            }
        }
        return jsObj;
    }
    return jsc_value_new_string(ctx, [[obj description] UTF8String] ?: "");
}

static WKNavigationType WKWPEMapNavigationType(WebKitNavigationType t) {
    switch (t) {
        case WEBKIT_NAVIGATION_TYPE_LINK_CLICKED:
            return WKNavigationTypeLinkActivated;
        case WEBKIT_NAVIGATION_TYPE_FORM_SUBMITTED:
            return WKNavigationTypeFormSubmitted;
        case WEBKIT_NAVIGATION_TYPE_BACK_FORWARD:
            return WKNavigationTypeBackForward;
        case WEBKIT_NAVIGATION_TYPE_RELOAD:
            return WKNavigationTypeReload;
        case WEBKIT_NAVIGATION_TYPE_FORM_RESUBMITTED:
            return WKNavigationTypeFormResubmitted;
        default:
            return WKNavigationTypeOther;
    }
}

static WPEModifiers WKWPEMapModifiers(NSEventModifierFlags flags) {
    guint mods = 0;
    if (flags & NSControlKeyMask) {
        mods |= WPE_MODIFIER_KEYBOARD_CONTROL;
    }
    if (flags & NSShiftKeyMask) {
        mods |= WPE_MODIFIER_KEYBOARD_SHIFT;
    }
    if (flags & NSAlternateKeyMask) {
        mods |= WPE_MODIFIER_KEYBOARD_ALT;
    }
    if (flags & NSCommandKeyMask) {
        mods |= WPE_MODIFIER_KEYBOARD_META;
    }
    if (flags & NSAlphaShiftKeyMask) {
        mods |= WPE_MODIFIER_KEYBOARD_CAPS_LOCK;
    }
    return (WPEModifiers)mods;
}

static guint WKWPEMapKeyval(NSString *characters, NSString *unmodifiedChars, unsigned short keyCode) {
    NSString *src = (characters.length > 0) ? characters : unmodifiedChars;
    if (src.length > 0) {
        unichar ch = [src characterAtIndex:0];
        switch (ch) {
            case '\r':
            case '\n':
            case 0x0003:
                return WPE_KEY_Return;
            case '\t':
                return WPE_KEY_Tab;
            case 0x0019:
                return WPE_KEY_ISO_Left_Tab;
            case 0x0008:
            case 0x007F:
                return WPE_KEY_BackSpace;
            case 0x001B:
                return WPE_KEY_Escape;
            case 0xF700:
                return WPE_KEY_Up;
            case 0xF701:
                return WPE_KEY_Down;
            case 0xF702:
                return WPE_KEY_Left;
            case 0xF703:
                return WPE_KEY_Right;
            case 0xF728:
                return WPE_KEY_Delete;
            case 0xF729:
                return WPE_KEY_Home;
            case 0xF72B:
                return WPE_KEY_End;
            case 0xF72C:
                return WPE_KEY_Page_Up;
            case 0xF72D:
                return WPE_KEY_Page_Down;
            default:
                break;
        }
        if (ch >= 0x20 && ch <= 0x7E) {
            return (guint)ch;
        }
        if (ch >= 0xA0 && ch <= 0xFF) {
            return (guint)ch;
        }
        if (ch >= 0x100) {
            return (guint)(0x01000000U | (guint)ch);
        }
    }

    switch (keyCode) {
        case 36:
        case 76:
            return WPE_KEY_Return;
        case 48:
            return WPE_KEY_Tab;
        case 49:
            return WPE_KEY_space;
        case 51:
            return WPE_KEY_BackSpace;
        case 53:
            return WPE_KEY_Escape;
        case 117:
            return WPE_KEY_Delete;
        case 123:
            return WPE_KEY_Left;
        case 124:
            return WPE_KEY_Right;
        case 125:
            return WPE_KEY_Down;
        case 126:
            return WPE_KEY_Up;
        default:
            return WPE_KEY_VoidSymbol;
    }
}

static guint32 WKWPETimestampMs(NSTimeInterval ts) {
    if (ts <= 0.0) {
        return (guint32)(g_get_monotonic_time() / 1000);
    }
    return (guint32)(ts * 1000.0);
}

#pragma mark - SoupCookie <-> NSHTTPCookie Helpers

static SoupCookie *WKWPECreateSoupCookie(NSHTTPCookie *cookie) {
    if (!cookie || cookie.name.length == 0) {
        return NULL;
    }
    const char *name = [cookie.name UTF8String] ?: "";
    const char *value = [cookie.value UTF8String] ?: "";
    const char *domain = (cookie.domain.length > 0) ? [cookie.domain UTF8String] : "localhost";
    const char *path = (cookie.path.length > 0) ? [cookie.path UTF8String] : "/";
    int maxAge = -1;
    if (cookie.expiresDate) {
        NSTimeInterval delta = [cookie.expiresDate timeIntervalSinceNow];
        maxAge = (delta > 0.0) ? (int)ceil(delta) : 0;
    }
    SoupCookie *sc = soup_cookie_new(name, value, domain, path, maxAge);
    if (sc) {
        soup_cookie_set_secure(sc, cookie.isSecure ? TRUE : FALSE);
        BOOL httpOnly = (cookie.properties && cookie.properties[@"HttpOnly"] != nil);
        soup_cookie_set_http_only(sc, httpOnly ? TRUE : FALSE);
    }
    return sc;
}

static NSHTTPCookie *WKWPEConvertSoupCookie(SoupCookie *sc) {
    if (!sc) {
        return nil;
    }
    const char *cName = soup_cookie_get_name(sc);
    const char *cValue = soup_cookie_get_value(sc);
    const char *cDomain = soup_cookie_get_domain(sc);
    const char *cPath = soup_cookie_get_path(sc);
    if (!cName || cName[0] == '\0') {
        return nil;
    }

    NSMutableDictionary *props = [NSMutableDictionary dictionary];
    props[NSHTTPCookieName] = [NSString stringWithUTF8String:cName] ?: @"";
    props[NSHTTPCookieValue] = cValue ? ([NSString stringWithUTF8String:cValue] ?: @"") : @"";
    props[NSHTTPCookieDomain] = (cDomain && cDomain[0] != '\0') ? [NSString stringWithUTF8String:cDomain] : @"localhost";
    props[NSHTTPCookiePath] = (cPath && cPath[0] != '\0') ? [NSString stringWithUTF8String:cPath] : @"/";
    if (soup_cookie_get_secure(sc)) {
        props[NSHTTPCookieSecure] = @"TRUE";
    }
    GDateTime *exp = soup_cookie_get_expires(sc);
    if (exp) {
        gint64 unixSec = g_date_time_to_unix(exp);
        props[NSHTTPCookieExpires] = [NSDate dateWithTimeIntervalSince1970:(NSTimeInterval)unixSec];
    }
    return [NSHTTPCookie cookieWithProperties:props];
}

#pragma mark - WKWPEContentFilterBridge & WKWPEContentRuleListStoreBridge

static NSString *const kWKWPEFallbackRuleSuffix = @".wkcr.json";

static NSArray *WKWPEParseAndValidateRuleJSON(NSString *encodedJSON, NSError **outErr) {
    if (encodedJSON.length == 0) {
        if (outErr) {
            *outErr = [NSError errorWithDomain:WKErrorDomain
                                          code:WKErrorContentRuleListStoreCompileFailed
                                      userInfo:@{ NSLocalizedDescriptionKey : @"Empty content rule list JSON" }];
        }
        return nil;
    }
    NSData *data = [encodedJSON dataUsingEncoding:NSUTF8StringEncoding];
    NSError *jsonErr = nil;
    id obj = [NSJSONSerialization JSONObjectWithData:data options:0 error:&jsonErr];
    if (![obj isKindOfClass:[NSArray class]]) {
        if (outErr) {
            *outErr = jsonErr ?: [NSError errorWithDomain:WKErrorDomain
                                                     code:WKErrorContentRuleListStoreCompileFailed
                                                 userInfo:@{ NSLocalizedDescriptionKey : @"Content rule list must be a JSON array" }];
        }
        return nil;
    }
    NSArray *arr = (NSArray *)obj;
    NSMutableArray *validated = [NSMutableArray arrayWithCapacity:arr.count];
    for (id item in arr) {
        if (![item isKindOfClass:[NSDictionary class]]) {
            if (outErr) {
                *outErr = [NSError errorWithDomain:WKErrorDomain
                                              code:WKErrorContentRuleListStoreCompileFailed
                                          userInfo:@{ NSLocalizedDescriptionKey : @"Each content rule must be an object" }];
            }
            return nil;
        }
        NSDictionary *rule = (NSDictionary *)item;
        NSDictionary *trigger = [rule[@"trigger"] isKindOfClass:[NSDictionary class]] ? rule[@"trigger"] : nil;
        NSDictionary *action = [rule[@"action"] isKindOfClass:[NSDictionary class]] ? rule[@"action"] : nil;
        NSString *urlFilter = [trigger[@"url-filter"] isKindOfClass:[NSString class]] ? trigger[@"url-filter"] : nil;
        NSString *actionType = [action[@"type"] isKindOfClass:[NSString class]] ? action[@"type"] : nil;
        if (urlFilter.length == 0 || actionType.length == 0) {
            if (outErr) {
                *outErr = [NSError errorWithDomain:WKErrorDomain
                                              code:WKErrorContentRuleListStoreCompileFailed
                                          userInfo:@{ NSLocalizedDescriptionKey : @"Rule missing trigger.url-filter or action.type" }];
            }
            return nil;
        }
        NSError *rxErr = nil;
        NSRegularExpression *rx = [NSRegularExpression regularExpressionWithPattern:urlFilter options:0 error:&rxErr];
        if (!rx || rxErr) {
            if (outErr) {
                *outErr = rxErr ?: [NSError errorWithDomain:WKErrorDomain
                                                       code:WKErrorContentRuleListStoreCompileFailed
                                                   userInfo:@{ NSLocalizedDescriptionKey : @"Invalid trigger.url-filter regex" }];
            }
            return nil;
        }
        [validated addObject:rule];
    }
    return [validated copy];
}

static void WKWPECleanupOrphanRuleTemps(NSString *storagePath) {
    if (storagePath.length == 0) {
        return;
    }
    NSFileManager *fm = [NSFileManager defaultManager];
    NSArray *entries = [fm contentsOfDirectoryAtPath:storagePath error:nil];
    for (NSString *name in entries) {
        if ([name hasPrefix:@"ContentRuleList-"]) {
            [fm removeItemAtPath:[storagePath stringByAppendingPathComponent:name] error:nil];
        }
    }
}

static NSString *WKWPEFallbackRulePath(NSString *storagePath, NSString *identifier) {
    return [storagePath stringByAppendingPathComponent:[identifier stringByAppendingString:kWKWPEFallbackRuleSuffix]];
}

@implementation WKWPEContentFilterBridge {
    WebKitUserContentFilter *_filter;
    NSString *_identifier;
    NSArray *_fallbackRules;
}

- (instancetype)initWithWPEFilter:(WebKitUserContentFilter *)filter identifier:(nullable NSString *)identifier {
    self = [super init];
    if (self) {
        if (filter) {
            _filter = webkit_user_content_filter_ref(filter);
        }
        if (identifier.length > 0) {
            _identifier = [identifier copy];
        } else if (filter) {
            const char *cid = webkit_user_content_filter_get_identifier(filter);
            _identifier = cid ? [NSString stringWithUTF8String:cid] : @"";
        } else {
            _identifier = @"";
        }
    }
    return self;
}

- (instancetype)initWithIdentifier:(NSString *)identifier fallbackRules:(NSArray *)rules {
    self = [super init];
    if (self) {
        _identifier = [identifier copy] ?: @"";
        _fallbackRules = [rules copy];
    }
    return self;
}

- (void)dealloc {
    if (_filter) {
        webkit_user_content_filter_unref(_filter);
        _filter = NULL;
    }
}

- (NSString *)identifier {
    return _identifier;
}

- (nullable NSArray *)fallbackRules {
    return _fallbackRules;
}

- (nullable void *)wpeFilterPtr {
    return (void *)_filter;
}

@end

struct WKWPEFilterAsyncCtx {
    NSString *identifier;
    NSString *storagePath;
    NSString *encodedJSON;
    void (^completion)(WKWPEContentFilterBridge * _Nullable, NSError * _Nullable);
};

struct WKWPEErrorAsyncCtx {
    BOOL removedLocally;
    void (^completion)(NSError * _Nullable);
};

struct WKWPEIdsAsyncCtx {
    NSString *storagePath;
    void (^completion)(NSArray * _Nullable);
};

static NSError *WKWPEMakeGError(GError *err, NSInteger fallbackCode, NSString *fallbackMsg) {
    NSString *msg = (err && err->message) ? [NSString stringWithUTF8String:err->message] : fallbackMsg;
    return [NSError errorWithDomain:WKErrorDomain
                               code:err ? (NSInteger)err->code : fallbackCode
                           userInfo:@{ NSLocalizedDescriptionKey : msg ?: fallbackMsg }];
}

static void WKWPEFilterSaveFinishedCB(GObject *source, GAsyncResult *res, gpointer user_data) {
    WKWPEFilterAsyncCtx *ctx = static_cast<WKWPEFilterAsyncCtx *>(user_data);
    GError *err = NULL;
    WebKitUserContentFilter *wf = webkit_user_content_filter_store_save_finish(
        WEBKIT_USER_CONTENT_FILTER_STORE(source), res, &err);
    WKWPEContentFilterBridge *bridge = nil;
    NSError *nsErr = nil;
    if (wf) {
        bridge = [[WKWPEContentFilterBridge alloc] initWithWPEFilter:wf identifier:ctx ? ctx->identifier : nil];
        webkit_user_content_filter_unref(wf);
    } else {
        BOOL isIOError = (err && err->message && strstr(err->message, "I/O") != NULL);
        if (isIOError && ctx && ctx->storagePath.length > 0 && ctx->encodedJSON.length > 0) {
            WKWPECleanupOrphanRuleTemps(ctx->storagePath);
            NSError *parseErr = nil;
            NSArray *rules = WKWPEParseAndValidateRuleJSON(ctx->encodedJSON, &parseErr);
            if (rules && !parseErr) {
                NSString *path = WKWPEFallbackRulePath(ctx->storagePath, ctx->identifier);
                NSError *writeErr = nil;
                if ([ctx->encodedJSON writeToFile:path atomically:YES encoding:NSUTF8StringEncoding error:&writeErr]) {
                    bridge = [[WKWPEContentFilterBridge alloc] initWithIdentifier:ctx->identifier fallbackRules:rules];
                } else {
                    nsErr = writeErr;
                }
            } else {
                nsErr = parseErr;
            }
        }
        if (!bridge && !nsErr) {
            nsErr = WKWPEMakeGError(err, WKErrorContentRuleListStoreCompileFailed, @"Content rule list compile failed");
        }
        g_clear_error(&err);
    }
    void (^cb)(WKWPEContentFilterBridge * _Nullable, NSError * _Nullable) = nil;
    if (ctx) {
        cb = ctx->completion;
    }
    delete ctx;
    if (cb) {
        cb(bridge, nsErr);
    }
}

static void WKWPEFilterLoadFinishedCB(GObject *source, GAsyncResult *res, gpointer user_data) {
    WKWPEFilterAsyncCtx *ctx = static_cast<WKWPEFilterAsyncCtx *>(user_data);
    GError *err = NULL;
    WebKitUserContentFilter *wf = webkit_user_content_filter_store_load_finish(
        WEBKIT_USER_CONTENT_FILTER_STORE(source), res, &err);
    WKWPEContentFilterBridge *bridge = nil;
    NSError *nsErr = nil;
    if (wf) {
        bridge = [[WKWPEContentFilterBridge alloc] initWithWPEFilter:wf identifier:ctx ? ctx->identifier : nil];
        webkit_user_content_filter_unref(wf);
    } else {
        if (ctx && ctx->storagePath.length > 0 && ctx->identifier.length > 0) {
            NSString *path = WKWPEFallbackRulePath(ctx->storagePath, ctx->identifier);
            NSString *json = [NSString stringWithContentsOfFile:path encoding:NSUTF8StringEncoding error:nil];
            if (json.length > 0) {
                NSArray *rules = WKWPEParseAndValidateRuleJSON(json, NULL);
                if (rules) {
                    bridge = [[WKWPEContentFilterBridge alloc] initWithIdentifier:ctx->identifier fallbackRules:rules];
                }
            }
        }
        if (!bridge) {
            nsErr = WKWPEMakeGError(err, WKErrorContentRuleListStoreLookUpFailed, @"Content rule list lookup failed");
        }
        g_clear_error(&err);
    }
    void (^cb)(WKWPEContentFilterBridge * _Nullable, NSError * _Nullable) = nil;
    if (ctx) {
        cb = ctx->completion;
    }
    delete ctx;
    if (cb) {
        cb(bridge, nsErr);
    }
}

static void WKWPEFilterRemoveFinishedCB(GObject *source, GAsyncResult *res, gpointer user_data) {
    WKWPEErrorAsyncCtx *ctx = static_cast<WKWPEErrorAsyncCtx *>(user_data);
    GError *err = NULL;
    gboolean ok = webkit_user_content_filter_store_remove_finish(
        WEBKIT_USER_CONTENT_FILTER_STORE(source), res, &err);
    NSError *nsErr = nil;
    if (!ok) {
        if (!(ctx && ctx->removedLocally)) {
            nsErr = WKWPEMakeGError(err, WKErrorContentRuleListStoreRemoveFailed, @"Content rule list remove failed");
        }
        g_clear_error(&err);
    }
    void (^cb)(NSError * _Nullable) = nil;
    if (ctx) {
        cb = ctx->completion;
    }
    delete ctx;
    if (cb) {
        cb(nsErr);
    }
}

static void WKWPEFilterFetchIdsFinishedCB(GObject *source, GAsyncResult *res, gpointer user_data) {
    WKWPEIdsAsyncCtx *ctx = static_cast<WKWPEIdsAsyncCtx *>(user_data);
    gchar **ids = webkit_user_content_filter_store_fetch_identifiers_finish(
        WEBKIT_USER_CONTENT_FILTER_STORE(source), res);
    NSMutableOrderedSet *result = [NSMutableOrderedSet orderedSet];
    if (ids) {
        for (gchar **p = ids; *p != NULL; p++) {
            NSString *s = [NSString stringWithUTF8String:*p];
            if (s.length > 0 && ![s hasPrefix:@"ContentRuleList-"] && ![s hasSuffix:kWKWPEFallbackRuleSuffix]) {
                [result addObject:s];
            }
        }
        g_strfreev(ids);
    }
    if (ctx && ctx->storagePath.length > 0) {
        NSArray *entries = [[NSFileManager defaultManager] contentsOfDirectoryAtPath:ctx->storagePath error:nil];
        for (NSString *entry in entries) {
            if ([entry hasSuffix:kWKWPEFallbackRuleSuffix] && entry.length > kWKWPEFallbackRuleSuffix.length) {
                NSString *ident = [entry substringToIndex:entry.length - kWKWPEFallbackRuleSuffix.length];
                if (ident.length > 0) {
                    [result addObject:ident];
                }
            }
        }
    }
    void (^cb)(NSArray * _Nullable) = nil;
    if (ctx) {
        cb = ctx->completion;
    }
    delete ctx;
    if (cb) {
        cb([result array]);
    }
}

@implementation WKWPEContentRuleListStoreBridge {
    WebKitUserContentFilterStore *_store;
    NSString *_storagePath;
    BOOL _pumpRetained;
}

- (instancetype)initWithStoragePath:(NSString *)storagePath {
    self = [super init];
    if (!self) {
        return nil;
    }
    WKWPEEnsureEnvironment();
    NSString *dir = storagePath.length > 0
                        ? storagePath
                        : [NSTemporaryDirectory() stringByAppendingPathComponent:@"eden-webkit-content-rules"];
    [[NSFileManager defaultManager] createDirectoryAtPath:dir
                              withIntermediateDirectories:YES
                                               attributes:nil
                                                    error:nil];
    _storagePath = [dir copy];
    _store = webkit_user_content_filter_store_new([dir UTF8String]);
    [_WKWPEGlibPump retainPump];
    _pumpRetained = YES;
    return self;
}

- (void)dealloc {
    g_clear_object(&_store);
    if (_pumpRetained) {
        _pumpRetained = NO;
        [_WKWPEGlibPump releasePump];
    }
}

- (void)compileRuleListForIdentifier:(NSString *)identifier
                         encodedJSON:(NSString *)encodedJSON
                   completionHandler:(void (^ _Nullable)(WKWPEContentFilterBridge * _Nullable, NSError * _Nullable))completionHandler {
    if (!_store || identifier.length == 0 || encodedJSON.length == 0) {
        if (completionHandler) {
            NSError *err = [NSError errorWithDomain:WKErrorDomain
                                               code:WKErrorContentRuleListStoreCompileFailed
                                           userInfo:@{ NSLocalizedDescriptionKey : @"Invalid rule list parameters" }];
            WKDispatchMain(^{ completionHandler(nil, err); });
        }
        return;
    }
    NSData *utf8 = [encodedJSON dataUsingEncoding:NSUTF8StringEncoding];
    GBytes *bytes = g_bytes_new(utf8.bytes ?: "", utf8.length);
    WKWPEFilterAsyncCtx *ctx = new WKWPEFilterAsyncCtx();
    ctx->identifier = [identifier copy];
    ctx->storagePath = [_storagePath copy];
    ctx->encodedJSON = [encodedJSON copy];
    ctx->completion = [completionHandler copy];
    webkit_user_content_filter_store_save(_store, [identifier UTF8String], bytes, NULL, WKWPEFilterSaveFinishedCB, ctx);
    g_bytes_unref(bytes);
}

- (void)lookUpRuleListForIdentifier:(NSString *)identifier
                  completionHandler:(void (^)(WKWPEContentFilterBridge * _Nullable, NSError * _Nullable))completionHandler {
    if (!_store || identifier.length == 0) {
        if (completionHandler) {
            NSError *err = [NSError errorWithDomain:WKErrorDomain
                                               code:WKErrorContentRuleListStoreLookUpFailed
                                           userInfo:@{ NSLocalizedDescriptionKey : @"Invalid rule list identifier" }];
            WKDispatchMain(^{ completionHandler(nil, err); });
        }
        return;
    }
    WKWPEFilterAsyncCtx *ctx = new WKWPEFilterAsyncCtx();
    ctx->identifier = [identifier copy];
    ctx->storagePath = [_storagePath copy];
    ctx->completion = [completionHandler copy];
    webkit_user_content_filter_store_load(_store, [identifier UTF8String], NULL, WKWPEFilterLoadFinishedCB, ctx);
}

- (void)removeRuleListForIdentifier:(NSString *)identifier
                  completionHandler:(void (^ _Nullable)(NSError * _Nullable))completionHandler {
    if (!_store || identifier.length == 0) {
        if (completionHandler) {
            NSError *err = [NSError errorWithDomain:WKErrorDomain
                                               code:WKErrorContentRuleListStoreRemoveFailed
                                           userInfo:@{ NSLocalizedDescriptionKey : @"Invalid rule list identifier" }];
            WKDispatchMain(^{ completionHandler(err); });
        }
        return;
    }
    BOOL removedLocal = NO;
    if (_storagePath.length > 0) {
        NSString *path = WKWPEFallbackRulePath(_storagePath, identifier);
        if ([[NSFileManager defaultManager] fileExistsAtPath:path]) {
            removedLocal = [[NSFileManager defaultManager] removeItemAtPath:path error:nil];
        }
    }
    WKWPEErrorAsyncCtx *ctx = new WKWPEErrorAsyncCtx();
    ctx->removedLocally = removedLocal;
    ctx->completion = [completionHandler copy];
    webkit_user_content_filter_store_remove(_store, [identifier UTF8String], NULL, WKWPEFilterRemoveFinishedCB, ctx);
}

- (void)fetchIdentifiersWithCompletionHandler:(void (^)(NSArray * _Nullable))completionHandler {
    if (!completionHandler) {
        return;
    }
    if (!_store) {
        WKDispatchMain(^{ completionHandler(@[]); });
        return;
    }
    WKWPEIdsAsyncCtx *ctx = new WKWPEIdsAsyncCtx();
    ctx->storagePath = [_storagePath copy];
    ctx->completion = [completionHandler copy];
    webkit_user_content_filter_store_fetch_identifiers(_store, NULL, WKWPEFilterFetchIdsFinishedCB, ctx);
}

@end

#pragma mark - WKWPEDataStoreBridge

struct WKWPEVoidAsyncCtx {
    void (^completion)(void);
};

struct WKWPECookieListAsyncCtx {
    void (^completion)(NSArray *);
};

static void WKWPECookieAddFinishedCB(GObject *source, GAsyncResult *res, gpointer user_data) {
    WKWPEVoidAsyncCtx *ctx = static_cast<WKWPEVoidAsyncCtx *>(user_data);
    GError *err = NULL;
    webkit_cookie_manager_add_cookie_finish(WEBKIT_COOKIE_MANAGER(source), res, &err);
    g_clear_error(&err);
    void (^cb)(void) = nil;
    if (ctx) {
        cb = ctx->completion;
    }
    delete ctx;
    if (cb) {
        cb();
    }
}

static void WKWPECookieDeleteFinishedCB(GObject *source, GAsyncResult *res, gpointer user_data) {
    WKWPEVoidAsyncCtx *ctx = static_cast<WKWPEVoidAsyncCtx *>(user_data);
    GError *err = NULL;
    webkit_cookie_manager_delete_cookie_finish(WEBKIT_COOKIE_MANAGER(source), res, &err);
    g_clear_error(&err);
    void (^cb)(void) = nil;
    if (ctx) {
        cb = ctx->completion;
    }
    delete ctx;
    if (cb) {
        cb();
    }
}

static void WKWPECookieGetAllFinishedCB(GObject *source, GAsyncResult *res, gpointer user_data) {
    WKWPECookieListAsyncCtx *ctx = static_cast<WKWPECookieListAsyncCtx *>(user_data);
    GError *err = NULL;
    GList *list = webkit_cookie_manager_get_all_cookies_finish(WEBKIT_COOKIE_MANAGER(source), res, &err);
    g_clear_error(&err);

    NSMutableArray *result = [NSMutableArray array];
    for (GList *l = list; l != NULL; l = l->next) {
        SoupCookie *sc = static_cast<SoupCookie *>(l->data);
        NSHTTPCookie *nc = WKWPEConvertSoupCookie(sc);
        if (nc) {
            [result addObject:nc];
        }
    }
    if (list) {
        g_list_free_full(list, (GDestroyNotify)soup_cookie_free);
    }

    void (^cb)(NSArray *) = nil;
    if (ctx) {
        cb = ctx->completion;
    }
    delete ctx;
    if (cb) {
        cb([result copy]);
    }
}

static void WKWPEDataClearFinishedCB(GObject *source, GAsyncResult *res, gpointer user_data) {
    WKWPEVoidAsyncCtx *ctx = static_cast<WKWPEVoidAsyncCtx *>(user_data);
    GError *err = NULL;
    webkit_website_data_manager_clear_finish(WEBKIT_WEBSITE_DATA_MANAGER(source), res, &err);
    g_clear_error(&err);
    void (^cb)(void) = nil;
    if (ctx) {
        cb = ctx->completion;
    }
    delete ctx;
    if (cb) {
        cb();
    }
}

@implementation WKWPEDataStoreBridge {
    WebKitNetworkSession *_session;
    BOOL _persistent;
    BOOL _pumpRetained;
}

- (instancetype)initPersistent:(BOOL)persistent {
    self = [super init];
    if (!self) {
        return nil;
    }

    WKWPEEnsureEnvironment();
    _persistent = persistent;

    if (persistent) {
        NSString *baseDir = [NSTemporaryDirectory() stringByAppendingPathComponent:@"eden-webkit-default"];
        NSString *dataDir = [baseDir stringByAppendingPathComponent:@"data"];
        NSString *cacheDir = [baseDir stringByAppendingPathComponent:@"cache"];
        NSFileManager *fm = [NSFileManager defaultManager];
        [fm createDirectoryAtPath:dataDir withIntermediateDirectories:YES attributes:nil error:nil];
        [fm createDirectoryAtPath:cacheDir withIntermediateDirectories:YES attributes:nil error:nil];
        _session = webkit_network_session_new([dataDir UTF8String], [cacheDir UTF8String]);
        if (_session) {
            WebKitCookieManager *cm = webkit_network_session_get_cookie_manager(_session);
            if (cm) {
                NSString *cookiePath = [dataDir stringByAppendingPathComponent:@"cookies.sqlite"];
                webkit_cookie_manager_set_persistent_storage(
                    cm, [cookiePath UTF8String], WEBKIT_COOKIE_PERSISTENT_STORAGE_SQLITE);
            }
        }
    } else {
        _session = webkit_network_session_new_ephemeral();
    }

    [_WKWPEGlibPump retainPump];
    _pumpRetained = YES;

    return self;
}

- (void)dealloc {
    g_clear_object(&_session);
    if (_pumpRetained) {
        _pumpRetained = NO;
        [_WKWPEGlibPump releasePump];
    }
}

- (nullable void *)networkSessionPtr {
    return (void *)_session;
}

- (void)getAllCookies:(void (^)(NSArray *))completionHandler {
    if (!completionHandler) {
        return;
    }
    WebKitCookieManager *cm = _session ? webkit_network_session_get_cookie_manager(_session) : NULL;
    if (!cm) {
        WKDispatchMain(^{ completionHandler(@[]); });
        return;
    }
    WKWPECookieListAsyncCtx *ctx = new WKWPECookieListAsyncCtx();
    ctx->completion = [completionHandler copy];
    webkit_cookie_manager_get_all_cookies(cm, NULL, WKWPECookieGetAllFinishedCB, ctx);
}

- (void)setCookie:(NSHTTPCookie *)cookie completionHandler:(void (^ _Nullable)(void))completionHandler {
    WebKitCookieManager *cm = _session ? webkit_network_session_get_cookie_manager(_session) : NULL;
    SoupCookie *sc = WKWPECreateSoupCookie(cookie);
    if (!cm || !sc) {
        if (sc) {
            soup_cookie_free(sc);
        }
        if (completionHandler) {
            WKDispatchMain(^{ completionHandler(); });
        }
        return;
    }
    WKWPEVoidAsyncCtx *ctx = new WKWPEVoidAsyncCtx();
    ctx->completion = [completionHandler copy];
    webkit_cookie_manager_add_cookie(cm, sc, NULL, WKWPECookieAddFinishedCB, ctx);
    soup_cookie_free(sc);
}

- (void)deleteCookie:(NSHTTPCookie *)cookie completionHandler:(void (^ _Nullable)(void))completionHandler {
    WebKitCookieManager *cm = _session ? webkit_network_session_get_cookie_manager(_session) : NULL;
    SoupCookie *sc = WKWPECreateSoupCookie(cookie);
    if (!cm || !sc) {
        if (sc) {
            soup_cookie_free(sc);
        }
        if (completionHandler) {
            WKDispatchMain(^{ completionHandler(); });
        }
        return;
    }
    WKWPEVoidAsyncCtx *ctx = new WKWPEVoidAsyncCtx();
    ctx->completion = [completionHandler copy];
    webkit_cookie_manager_delete_cookie(cm, sc, NULL, WKWPECookieDeleteFinishedCB, ctx);
    soup_cookie_free(sc);
}

- (void)setCookiePolicy:(WKCookiePolicy)policy completionHandler:(void (^ _Nullable)(void))completionHandler {
    WebKitCookieManager *cm = _session ? webkit_network_session_get_cookie_manager(_session) : NULL;
    if (cm) {
        WebKitCookieAcceptPolicy wpePolicy = (policy == WKCookiePolicyDisallow)
                                                 ? WEBKIT_COOKIE_POLICY_ACCEPT_NEVER
                                                 : WEBKIT_COOKIE_POLICY_ACCEPT_ALWAYS;
        webkit_cookie_manager_set_accept_policy(cm, wpePolicy);
    }
    if (completionHandler) {
        WKDispatchMain(^{ completionHandler(); });
    }
}

- (void)removeDataOfTypes:(NSSet *)dataTypes
            modifiedSince:(NSDate *)date
        completionHandler:(void (^ _Nullable)(void))completionHandler {
    WebKitWebsiteDataManager *wdm = _session ? webkit_network_session_get_website_data_manager(_session) : NULL;
    if (!wdm || dataTypes.count == 0) {
        if (completionHandler) {
            WKDispatchMain(^{ completionHandler(); });
        }
        return;
    }

    guint typesMask = 0;
    if ([dataTypes containsObject:WKWebsiteDataTypeMemoryCache]) {
        typesMask |= WEBKIT_WEBSITE_DATA_MEMORY_CACHE;
    }
    if ([dataTypes containsObject:WKWebsiteDataTypeDiskCache]) {
        typesMask |= WEBKIT_WEBSITE_DATA_DISK_CACHE;
    }
    if ([dataTypes containsObject:WKWebsiteDataTypeOfflineWebApplicationCache]) {
        typesMask |= WEBKIT_WEBSITE_DATA_OFFLINE_APPLICATION_CACHE;
    }
    if ([dataTypes containsObject:WKWebsiteDataTypeSessionStorage]) {
        typesMask |= WEBKIT_WEBSITE_DATA_SESSION_STORAGE;
    }
    if ([dataTypes containsObject:WKWebsiteDataTypeLocalStorage]) {
        typesMask |= WEBKIT_WEBSITE_DATA_LOCAL_STORAGE;
    }
    if ([dataTypes containsObject:WKWebsiteDataTypeIndexedDBDatabases]) {
        typesMask |= WEBKIT_WEBSITE_DATA_INDEXEDDB_DATABASES;
    }
    if ([dataTypes containsObject:WKWebsiteDataTypeCookies]) {
        typesMask |= WEBKIT_WEBSITE_DATA_COOKIES;
    }
    if (typesMask == 0) {
        if (completionHandler) {
            WKDispatchMain(^{ completionHandler(); });
        }
        return;
    }

    GTimeSpan timespan = 0;
    if (date) {
        NSTimeInterval age = -[date timeIntervalSinceNow];
        if (age > 0.0 && age < 1e9) {
            timespan = (GTimeSpan)(age * (double)G_USEC_PER_SEC);
        }
    }

    WKWPEVoidAsyncCtx *ctx = new WKWPEVoidAsyncCtx();
    ctx->completion = [completionHandler copy];
    webkit_website_data_manager_clear(wdm, (WebKitWebsiteDataTypes)typesMask, timespan, NULL, WKWPEDataClearFinishedCB, ctx);
}

@end

#pragma mark - Callback Context Structs

struct WKWPEScriptMsgCtx {
    __unsafe_unretained WKWPEBridge *bridge;
    char *handlerName;
};

static void WKWPEScriptMsgCtxDestroy(gpointer data, GClosure *closure) {
    (void)closure;
    WKWPEScriptMsgCtx *ctx = static_cast<WKWPEScriptMsgCtx *>(data);
    if (ctx) {
        g_free(ctx->handlerName);
        delete ctx;
    }
}

struct WKWPEEvalJSCtx {
    void (^completion)(id _Nullable, NSError * _Nullable);
};

#pragma mark - WKWPEBridge Private Interface

@interface WKWPEBridge ()
- (void)_handleLoadChanged:(WebKitLoadEvent)event;
- (BOOL)_handleLoadFailed:(WebKitLoadEvent)event uri:(const gchar *)uri error:(GError *)error;
- (BOOL)_handleDecidePolicy:(WebKitPolicyDecision *)decision type:(WebKitPolicyDecisionType)type;
- (void)_handleScriptMessage:(JSCValue *)value handlerName:(const char *)name;
- (BOOL)_handleScriptMessageWithReply:(JSCValue *)value
                                reply:(WebKitScriptMessageReply *)reply
                          handlerName:(const char *)name;
- (void)_handleURISchemeRequest:(WebKitURISchemeRequest *)request;
- (void)_handleWebProcessTerminated:(WebKitWebProcessTerminationReason)reason;
- (BOOL)_handleScriptDialog:(WebKitScriptDialog *)dialog;
- (nullable WebKitWebView *)_handleCreateWebView:(WebKitNavigationAction *)action;
- (void)_handleBackForwardChanged;
- (void)_handleFindFound:(guint)matchCount;
- (void)_handleFindFailed;
- (void)_syncPropertiesFromWPE;
- (void)_drainFrames;
@end

#pragma mark - GLib Signal Trampolines

static void WKWPELoadChangedCB(WebKitWebView *view, WebKitLoadEvent event, gpointer user_data) {
    (void)view;
    WKWPEBridge *bridge = (__bridge WKWPEBridge *)user_data;
    [bridge _handleLoadChanged:event];
}

static gboolean WKWPELoadFailedCB(WebKitWebView *view,
                                  WebKitLoadEvent event,
                                  const gchar *failing_uri,
                                  GError *error,
                                  gpointer user_data) {
    (void)view;
    WKWPEBridge *bridge = (__bridge WKWPEBridge *)user_data;
    return [bridge _handleLoadFailed:event uri:failing_uri error:error] ? TRUE : FALSE;
}

static gboolean WKWPEDecidePolicyCB(WebKitWebView *view,
                                    WebKitPolicyDecision *decision,
                                    WebKitPolicyDecisionType decision_type,
                                    gpointer user_data) {
    (void)view;
    WKWPEBridge *bridge = (__bridge WKWPEBridge *)user_data;
    return [bridge _handleDecidePolicy:decision type:decision_type] ? TRUE : FALSE;
}

static void WKWPEPropNotifyCB(GObject *obj, GParamSpec *pspec, gpointer user_data) {
    (void)obj;
    (void)pspec;
    WKWPEBridge *bridge = (__bridge WKWPEBridge *)user_data;
    [bridge _syncPropertiesFromWPE];
}

static void WKWPEProcessTerminatedCB(WebKitWebView *view,
                                     WebKitWebProcessTerminationReason reason,
                                     gpointer user_data) {
    (void)view;
    WKWPEBridge *bridge = (__bridge WKWPEBridge *)user_data;
    [bridge _handleWebProcessTerminated:reason];
}

static gboolean WKWPEScriptDialogCB(WebKitWebView *view, WebKitScriptDialog *dialog, gpointer user_data) {
    (void)view;
    WKWPEBridge *bridge = (__bridge WKWPEBridge *)user_data;
    return [bridge _handleScriptDialog:dialog] ? TRUE : FALSE;
}

static WebKitWebView *WKWPECreateWebViewCB(WebKitWebView *view, WebKitNavigationAction *action, gpointer user_data) {
    (void)view;
    WKWPEBridge *bridge = (__bridge WKWPEBridge *)user_data;
    return [bridge _handleCreateWebView:action];
}

static void WKWPEBackForwardChangedCB(WebKitBackForwardList *list,
                                      WebKitBackForwardListItem *itemAdded,
                                      gpointer itemsRemoved,
                                      gpointer user_data) {
    (void)list;
    (void)itemAdded;
    (void)itemsRemoved;
    WKWPEBridge *bridge = (__bridge WKWPEBridge *)user_data;
    [bridge _handleBackForwardChanged];
}

static void WKWPEFindFoundCB(WebKitFindController *fc, guint match_count, gpointer user_data) {
    (void)fc;
    WKWPEBridge *bridge = (__bridge WKWPEBridge *)user_data;
    [bridge _handleFindFound:match_count];
}

static void WKWPEFindFailedCB(WebKitFindController *fc, gpointer user_data) {
    (void)fc;
    WKWPEBridge *bridge = (__bridge WKWPEBridge *)user_data;
    [bridge _handleFindFailed];
}

static void WKWPEScriptMessageCB(WebKitUserContentManager *manager,
                                 JSCValue *value,
                                 gpointer user_data) {
    (void)manager;
    WKWPEScriptMsgCtx *ctx = static_cast<WKWPEScriptMsgCtx *>(user_data);
    if (ctx && ctx->bridge && ctx->handlerName) {
        [ctx->bridge _handleScriptMessage:value handlerName:ctx->handlerName];
    }
}

static gboolean WKWPEScriptMessageWithReplyCB(WebKitUserContentManager *manager,
                                              JSCValue *value,
                                              WebKitScriptMessageReply *reply,
                                              gpointer user_data) {
    (void)manager;
    WKWPEScriptMsgCtx *ctx = static_cast<WKWPEScriptMsgCtx *>(user_data);
    if (ctx && ctx->bridge && ctx->handlerName) {
        return [ctx->bridge _handleScriptMessageWithReply:value reply:reply handlerName:ctx->handlerName] ? TRUE : FALSE;
    }
    return FALSE;
}

static void WKWPEURISchemeCB(WebKitURISchemeRequest *request, gpointer user_data) {
    WKWPEBridge *bridge = (__bridge WKWPEBridge *)user_data;
    [bridge _handleURISchemeRequest:request];
}

static gboolean WKWPEFramePollCB(gpointer user_data) {
    WKWPEBridge *bridge = (__bridge WKWPEBridge *)user_data;
    [bridge _drainFrames];
    return G_SOURCE_CONTINUE;
}

static void WKWPEEvalJSFinishedCB(GObject *source, GAsyncResult *res, gpointer user_data) {
    WKWPEEvalJSCtx *ctx = static_cast<WKWPEEvalJSCtx *>(user_data);
    GError *err = NULL;
    JSCValue *val = webkit_web_view_evaluate_javascript_finish(WEBKIT_WEB_VIEW(source), res, &err);

    id objcResult = nil;
    NSError *objcErr = nil;
    if (!val) {
        NSString *msg = (err && err->message)
                            ? [NSString stringWithUTF8String:err->message]
                            : @"JavaScript evaluation failed";
        objcErr = [NSError errorWithDomain:WKErrorDomain
                                      code:WKErrorJavaScriptExceptionOccurred
                                  userInfo:@{ NSLocalizedDescriptionKey : msg ?: @"JavaScript error" }];
        g_clear_error(&err);
    } else {
        objcResult = WKWPEConvertJSCValueDepth(val, 0);
        g_object_unref(val);
    }

    void (^cb)(id _Nullable, NSError * _Nullable) = nil;
    if (ctx) {
        cb = ctx->completion;
    }
    delete ctx;
    if (cb) {
        cb(objcResult, objcErr);
    }
}

#pragma mark - WKWPEBridge Implementation

@implementation WKWPEBridge {
    __weak WKWebView *_webView;
    WKWebViewConfiguration *_configuration;
    WPEDisplay *_display;
    WPEToplevel *_toplevel;
    WebKitWebContext *_webContext;
    WebKitNetworkSession *_networkSession;
    WebKitUserContentManager *_userContentManager;
    WebKitWebView *_wpeWebView;
    WPEViewEden *_edenView;
    IOSurfaceRef _latestSurface;
    WPEEdenFramePacket _lastPacket;
    uint64_t _frameCount;
    guint _framePollId;
    BOOL _invalidated;
    BOOL _pumpRetained;
    NSEventModifierFlags _lastModifiers;
    NSMutableSet *_registeredHandlers;
    NSMutableSet *_registeredReplyHandlers;
    NSMutableArray *_fallbackFilters;
    WebKitUserScript *_fallbackFilterScript;
    WebKitUserStyleSheet *_fallbackFilterStyleSheet;
    BOOL _findSignalsConnected;
    void (^_pendingFindCompletion)(BOOL, NSUInteger);
    uint64_t _loadGeneration;
    BOOL _pendingFinishDispatch;
    uint64_t _pendingFinishGeneration;
    NSString *_resolvedFallbackTitle;
}

- (nullable instancetype)initWithWebView:(WKWebView *)webView
                           configuration:(WKWebViewConfiguration *)configuration
                             initialSize:(CGSize)size
                                   scale:(CGFloat)scale {
    self = [super init];
    if (!self) {
        return nil;
    }

    WKWPEEnsureEnvironment();

    _webView = webView;
    _configuration = configuration;
    _registeredHandlers = [NSMutableSet set];
    _registeredReplyHandlers = [NSMutableSet set];
    _fallbackFilters = [NSMutableArray array];

    _display = wpe_display_eden_new();
    if (!_display) {
        return nil;
    }

    double effScale = (scale > 0.0) ? (double)scale : 2.0;
    wpe_display_eden_set_scale(WPE_DISPLAY_EDEN(_display), effScale);

    GError *err = NULL;
    if (!wpe_display_connect(_display, &err)) {
        g_clear_error(&err);
        g_clear_object(&_display);
        return nil;
    }

    _webContext = webkit_web_context_new();
    NSDictionary *schemeHandlers = [_configuration _schemeHandlers];
    for (NSString *scheme in schemeHandlers) {
        const char *cscheme = [scheme UTF8String];
        if (cscheme && cscheme[0] != '\0') {
            webkit_web_context_register_uri_scheme(
                _webContext, cscheme, WKWPEURISchemeCB, (__bridge void *)self, NULL);
        }
    }

    WKWPEDataStoreBridge *dsBridge = [_configuration.websiteDataStore _wpeDataStoreBridge];
    WebKitNetworkSession *sharedSession =
        dsBridge ? static_cast<WebKitNetworkSession *>([dsBridge networkSessionPtr]) : NULL;
    if (sharedSession) {
        _networkSession = WEBKIT_NETWORK_SESSION(g_object_ref(sharedSession));
    } else {
        _networkSession = webkit_network_session_new_ephemeral();
    }

    _userContentManager = webkit_user_content_manager_new();
    [self _installUserContent:_configuration.userContentController];
    [_configuration.userContentController _attachWPEBridge:self];

    _wpeWebView = WEBKIT_WEB_VIEW(g_object_new(WEBKIT_TYPE_WEB_VIEW,
                                               "display",
                                               _display,
                                               "web-context",
                                               _webContext,
                                               "network-session",
                                               _networkSession,
                                               "user-content-manager",
                                               _userContentManager,
                                               NULL));
    if (!_wpeWebView) {
        [self invalidate];
        return nil;
    }

    WebKitSettings *settings = webkit_web_view_get_settings(_wpeWebView);
    if (settings) {
        BOOL jsEnabled = _configuration.defaultWebpagePreferences.allowsContentJavaScript &&
                         _configuration.preferences.javaScriptEnabled;
        webkit_settings_set_enable_javascript(settings, jsEnabled ? TRUE : FALSE);
        if (_configuration.applicationNameForUserAgent.length > 0) {
            webkit_settings_set_user_agent_with_application_details(
                settings, [_configuration.applicationNameForUserAgent UTF8String], NULL);
        }
    }

    WPEView *wpeView = webkit_web_view_get_wpe_view(_wpeWebView);
    if (wpeView && WPE_IS_VIEW_EDEN(wpeView)) {
        _edenView = WPE_VIEW_EDEN(wpeView);
    }

    int initW = (size.width >= 1.0) ? (int)ceil(size.width) : 320;
    int initH = (size.height >= 1.0) ? (int)ceil(size.height) : 240;
    _toplevel = wpe_display_create_toplevel(_display, 1);
    if (_toplevel) {
        wpe_toplevel_resize(_toplevel, initW, initH);
        if (wpeView) {
            wpe_view_set_toplevel(wpeView, _toplevel);
        }
    }

    g_signal_connect(_wpeWebView, "load-changed", G_CALLBACK(WKWPELoadChangedCB), (__bridge void *)self);
    g_signal_connect(_wpeWebView, "load-failed", G_CALLBACK(WKWPELoadFailedCB), (__bridge void *)self);
    g_signal_connect(_wpeWebView, "decide-policy", G_CALLBACK(WKWPEDecidePolicyCB), (__bridge void *)self);
    g_signal_connect(_wpeWebView, "script-dialog", G_CALLBACK(WKWPEScriptDialogCB), (__bridge void *)self);
    g_signal_connect(_wpeWebView, "create", G_CALLBACK(WKWPECreateWebViewCB), (__bridge void *)self);
    g_signal_connect(_wpeWebView, "notify::title", G_CALLBACK(WKWPEPropNotifyCB), (__bridge void *)self);
    g_signal_connect(_wpeWebView, "notify::uri", G_CALLBACK(WKWPEPropNotifyCB), (__bridge void *)self);
    g_signal_connect(
        _wpeWebView, "notify::estimated-load-progress", G_CALLBACK(WKWPEPropNotifyCB), (__bridge void *)self);
    g_signal_connect(_wpeWebView, "notify::is-loading", G_CALLBACK(WKWPEPropNotifyCB), (__bridge void *)self);
    g_signal_connect(
        _wpeWebView, "web-process-terminated", G_CALLBACK(WKWPEProcessTerminatedCB), (__bridge void *)self);

    WebKitBackForwardList *bfList = webkit_web_view_get_back_forward_list(_wpeWebView);
    if (bfList) {
        g_signal_connect(bfList, "changed", G_CALLBACK(WKWPEBackForwardChangedCB), (__bridge void *)self);
    }

    WebKitFindController *fc = webkit_web_view_get_find_controller(_wpeWebView);
    if (fc) {
        g_signal_connect(fc, "found-text", G_CALLBACK(WKWPEFindFoundCB), (__bridge void *)self);
        g_signal_connect(fc, "failed-to-find-text", G_CALLBACK(WKWPEFindFailedCB), (__bridge void *)self);
        _findSignalsConnected = YES;
    }

    _framePollId = g_timeout_add(16, WKWPEFramePollCB, (__bridge void *)self);

    [_WKWPEGlibPump retainPump];
    _pumpRetained = YES;

    return self;
}

- (void)_installUserContent:(WKUserContentController *)ucc {
    if (!ucc || !_userContentManager) {
        return;
    }

    for (WKUserScript *us in ucc.userScripts) {
        const char *src = [us.source UTF8String];
        if (!src) {
            continue;
        }
        WebKitUserContentInjectedFrames frames = us.isForMainFrameOnly
                                                     ? WEBKIT_USER_CONTENT_INJECT_TOP_FRAME
                                                     : WEBKIT_USER_CONTENT_INJECT_ALL_FRAMES;
        WebKitUserScriptInjectionTime inj = (us.injectionTime == WKUserScriptInjectionTimeAtDocumentStart)
                                                ? WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START
                                                : WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_END;
        WebKitUserScript *wpeScript = webkit_user_script_new(src, frames, inj, NULL, NULL);
        if (wpeScript) {
            webkit_user_content_manager_add_script(_userContentManager, wpeScript);
            webkit_user_script_unref(wpeScript);
        }
    }

    NSDictionary *handlers = [ucc _allMessageHandlers];
    for (NSString *name in handlers) {
        const char *cname = [name UTF8String];
        if (!cname || cname[0] == '\0' || [_registeredHandlers containsObject:name]) {
            continue;
        }
        NSString *sig = [NSString stringWithFormat:@"script-message-received::%@", name];
        WKWPEScriptMsgCtx *ctx = new WKWPEScriptMsgCtx();
        ctx->bridge = self;
        ctx->handlerName = g_strdup(cname);
        g_signal_connect_data(_userContentManager,
                              [sig UTF8String],
                              G_CALLBACK(WKWPEScriptMessageCB),
                              ctx,
                              WKWPEScriptMsgCtxDestroy,
                              (GConnectFlags)0);
        webkit_user_content_manager_register_script_message_handler(_userContentManager, cname, NULL);
        [_registeredHandlers addObject:name];
    }

    NSDictionary *replyHandlers = [ucc _allReplyMessageHandlers];
    for (NSString *name in replyHandlers) {
        const char *cname = [name UTF8String];
        if (!cname || cname[0] == '\0' || [_registeredReplyHandlers containsObject:name]) {
            continue;
        }
        NSString *sig = [NSString stringWithFormat:@"script-message-with-reply-received::%@", name];
        WKWPEScriptMsgCtx *ctx = new WKWPEScriptMsgCtx();
        ctx->bridge = self;
        ctx->handlerName = g_strdup(cname);
        g_signal_connect_data(_userContentManager,
                              [sig UTF8String],
                              G_CALLBACK(WKWPEScriptMessageWithReplyCB),
                              ctx,
                              WKWPEScriptMsgCtxDestroy,
                              (GConnectFlags)0);
        webkit_user_content_manager_register_script_message_handler_with_reply(_userContentManager, cname, NULL);
        [_registeredReplyHandlers addObject:name];
    }

    for (WKContentRuleList *ruleList in [ucc _allContentRuleLists]) {
        WKWPEContentFilterBridge *fb = [ruleList _filterBridge];
        if (fb) {
            [self addContentFilter:fb];
        }
    }
}

- (void)invalidate {
    if (_invalidated) {
        return;
    }
    _invalidated = YES;
    _loadGeneration++;
    _pendingFinishDispatch = NO;
    _resolvedFallbackTitle = nil;
    _pendingFindCompletion = nil;

    [_configuration.userContentController _detachWPEBridge:self];

    if (_framePollId != 0) {
        g_source_remove(_framePollId);
        _framePollId = 0;
    }

    if (_wpeWebView) {
        if (_findSignalsConnected) {
            WebKitFindController *fc = webkit_web_view_get_find_controller(_wpeWebView);
            if (fc) {
                g_signal_handlers_disconnect_by_data(fc, (__bridge void *)self);
            }
            _findSignalsConnected = NO;
        }
        WebKitBackForwardList *bfList = webkit_web_view_get_back_forward_list(_wpeWebView);
        if (bfList) {
            g_signal_handlers_disconnect_by_data(bfList, (__bridge void *)self);
        }
        g_signal_handlers_disconnect_by_data(_wpeWebView, (__bridge void *)self);
    }
    if (_userContentManager) {
        if (_fallbackFilterScript) {
            webkit_user_content_manager_remove_script(_userContentManager, _fallbackFilterScript);
            webkit_user_script_unref(_fallbackFilterScript);
            _fallbackFilterScript = NULL;
        }
        if (_fallbackFilterStyleSheet) {
            webkit_user_content_manager_remove_style_sheet(_userContentManager, _fallbackFilterStyleSheet);
            webkit_user_style_sheet_unref(_fallbackFilterStyleSheet);
            _fallbackFilterStyleSheet = NULL;
        }
        [_fallbackFilters removeAllObjects];
        for (NSString *name in _registeredHandlers) {
            webkit_user_content_manager_unregister_script_message_handler(
                _userContentManager, [name UTF8String], NULL);
        }
        [_registeredHandlers removeAllObjects];
        for (NSString *name in _registeredReplyHandlers) {
            webkit_user_content_manager_unregister_script_message_handler(
                _userContentManager, [name UTF8String], NULL);
        }
        [_registeredReplyHandlers removeAllObjects];
    }

    if (_latestSurface) {
        CFRelease(_latestSurface);
        _latestSurface = NULL;
    }

    _edenView = NULL;
    g_clear_object(&_wpeWebView);
    g_clear_object(&_toplevel);
    g_clear_object(&_userContentManager);
    g_clear_object(&_networkSession);
    g_clear_object(&_webContext);
    g_clear_object(&_display);

    if (_pumpRetained) {
        _pumpRetained = NO;
        [_WKWPEGlibPump releasePump];
    }
}

- (void)dealloc {
    [self invalidate];
}

- (nullable void *)wpeWebViewPtr {
    return _invalidated ? NULL : (void *)_wpeWebView;
}

#pragma mark - Navigation, History & Sizing

- (void)resizeToSize:(CGSize)size scale:(CGFloat)scale {
    if (_invalidated || !_display) {
        return;
    }
    if (scale > 0.0) {
        wpe_display_eden_set_scale(WPE_DISPLAY_EDEN(_display), (double)scale);
    }
    if (_toplevel && size.width >= 1.0 && size.height >= 1.0) {
        wpe_toplevel_resize(_toplevel, (int)ceil(size.width), (int)ceil(size.height));
    }
}

- (void)loadHTMLString:(NSString *)html baseURL:(nullable NSURL *)baseURL {
    if (_invalidated || !_wpeWebView) {
        return;
    }
    const char *cHTML = [html UTF8String] ?: "";
    const char *cBase = baseURL.absoluteString.length > 0 ? [baseURL.absoluteString UTF8String] : NULL;
    webkit_web_view_load_html(_wpeWebView, cHTML, cBase);
}

- (void)loadRequest:(NSURLRequest *)request {
    if (_invalidated || !_wpeWebView || !request.URL) {
        return;
    }
    const char *uri = [request.URL.absoluteString UTF8String];
    if (!uri) {
        return;
    }
    WebKitURIRequest *wpeReq = webkit_uri_request_new(uri);
    webkit_web_view_load_request(_wpeWebView, wpeReq);
    g_object_unref(wpeReq);
}

- (void)loadData:(NSData *)data
                 MIMEType:(nullable NSString *)mimeType
    characterEncodingName:(nullable NSString *)encoding
                  baseURL:(nullable NSURL *)baseURL {
    if (_invalidated || !_wpeWebView) {
        return;
    }
    GBytes *bytes = g_bytes_new(data.bytes ?: "", data.length);
    const char *cMime = mimeType.length > 0 ? [mimeType UTF8String] : "text/html";
    const char *cEnc = encoding.length > 0 ? [encoding UTF8String] : "UTF-8";
    const char *cBase = baseURL.absoluteString.length > 0 ? [baseURL.absoluteString UTF8String] : NULL;
    webkit_web_view_load_bytes(_wpeWebView, bytes, cMime, cEnc, cBase);
    g_bytes_unref(bytes);
}

- (void)stopLoading {
    _loadGeneration++;
    _pendingFinishDispatch = NO;
    _resolvedFallbackTitle = nil;
    if (!_invalidated && _wpeWebView) {
        webkit_web_view_stop_loading(_wpeWebView);
    }
}

- (void)reloadFromOrigin:(BOOL)fromOrigin {
    if (_invalidated || !_wpeWebView) {
        return;
    }
    if (fromOrigin) {
        webkit_web_view_reload_bypass_cache(_wpeWebView);
    } else {
        webkit_web_view_reload(_wpeWebView);
    }
}

- (void)goBack {
    if (!_invalidated && _wpeWebView) {
        webkit_web_view_go_back(_wpeWebView);
    }
}

- (void)goForward {
    if (!_invalidated && _wpeWebView) {
        webkit_web_view_go_forward(_wpeWebView);
    }
}

- (BOOL)canGoBack {
    return (!_invalidated && _wpeWebView && webkit_web_view_can_go_back(_wpeWebView)) ? YES : NO;
}

- (BOOL)canGoForward {
    return (!_invalidated && _wpeWebView && webkit_web_view_can_go_forward(_wpeWebView)) ? YES : NO;
}

- (BOOL)goToBackForwardListOffset:(NSInteger)offset {
    if (_invalidated || !_wpeWebView) {
        return NO;
    }
    WebKitBackForwardList *wpeList = webkit_web_view_get_back_forward_list(_wpeWebView);
    if (!wpeList) {
        return NO;
    }
    WebKitBackForwardListItem *wpeItem = webkit_back_forward_list_get_nth_item(wpeList, (gint)offset);
    if (!wpeItem) {
        return NO;
    }
    webkit_web_view_go_to_back_forward_list_item(_wpeWebView, wpeItem);
    return YES;
}

static WKBackForwardListItem *WKWPEWrapBackForwardItem(WebKitBackForwardListItem *wpeItem) {
    if (!wpeItem) {
        return nil;
    }
    const char *cURI = webkit_back_forward_list_item_get_uri(wpeItem);
    const char *cOrigURI = webkit_back_forward_list_item_get_original_uri(wpeItem);
    const char *cTitle = webkit_back_forward_list_item_get_title(wpeItem);
    NSURL *url = (cURI && cURI[0] != '\0') ? [NSURL URLWithString:[NSString stringWithUTF8String:cURI]]
                                           : [NSURL URLWithString:@"about:blank"];
    NSURL *origURL = (cOrigURI && cOrigURI[0] != '\0')
                         ? [NSURL URLWithString:[NSString stringWithUTF8String:cOrigURI]]
                         : url;
    NSString *title = cTitle ? [NSString stringWithUTF8String:cTitle] : nil;
    return [[WKBackForwardListItem alloc] _initWithURL:url ?: [NSURL URLWithString:@"about:blank"]
                                            initialURL:origURL ?: (url ?: [NSURL URLWithString:@"about:blank"])
                                                 title:title
                                                  html:nil
                                               baseURL:url];
}

- (void)syncBackForwardList:(WKBackForwardList *)list {
    if (_invalidated || !_wpeWebView || !list) {
        return;
    }
    WebKitBackForwardList *wpeList = webkit_web_view_get_back_forward_list(_wpeWebView);
    if (!wpeList) {
        return;
    }

    /* WPE returns back_list most-recent-first; reverse into Apple oldest-first order. */
    NSMutableArray *backItems = [NSMutableArray array];
    GList *wpeBack = webkit_back_forward_list_get_back_list(wpeList);
    for (GList *l = g_list_last(wpeBack); l != NULL; l = l->prev) {
        WKBackForwardListItem *wrapped = WKWPEWrapBackForwardItem(WEBKIT_BACK_FORWARD_LIST_ITEM(l->data));
        if (wrapped) {
            [backItems addObject:wrapped];
        }
    }
    if (wpeBack) {
        g_list_free(wpeBack);
    }

    WebKitBackForwardListItem *wpeCur = webkit_back_forward_list_get_current_item(wpeList);
    WKBackForwardListItem *curItem = WKWPEWrapBackForwardItem(wpeCur);

    NSMutableArray *forwardItems = [NSMutableArray array];
    GList *wpeFwd = webkit_back_forward_list_get_forward_list(wpeList);
    for (GList *l = wpeFwd; l != NULL; l = l->next) {
        WKBackForwardListItem *wrapped = WKWPEWrapBackForwardItem(WEBKIT_BACK_FORWARD_LIST_ITEM(l->data));
        if (wrapped) {
            [forwardItems addObject:wrapped];
        }
    }
    if (wpeFwd) {
        g_list_free(wpeFwd);
    }

    [list _replaceWithBackItems:backItems currentItem:curItem forwardItems:forwardItems];
}

- (void)evaluateJavaScript:(NSString *)script
                 worldName:(nullable NSString *)worldName
         completionHandler:(void (^ _Nullable)(id _Nullable, NSError * _Nullable))completionHandler {
    if (_invalidated || !_wpeWebView) {
        if (completionHandler) {
            NSError *err = [NSError errorWithDomain:WKErrorDomain
                                               code:WKErrorUnknown
                                           userInfo:@{ NSLocalizedDescriptionKey : @"WebView invalidated" }];
            WKDispatchMain(^{ completionHandler(nil, err); });
        }
        return;
    }
    WKWPEEvalJSCtx *ctx = new WKWPEEvalJSCtx();
    ctx->completion = [completionHandler copy];
    const char *cScript = [script UTF8String] ?: "";
    const char *cWorld = worldName.length > 0 ? [worldName UTF8String] : NULL;
    webkit_web_view_evaluate_javascript(
        _wpeWebView, cScript, -1, cWorld, NULL, NULL, WKWPEEvalJSFinishedCB, ctx);
}

- (void)setCustomUserAgent:(nullable NSString *)userAgent {
    if (_invalidated || !_wpeWebView) {
        return;
    }
    WebKitSettings *settings = webkit_web_view_get_settings(_wpeWebView);
    if (settings) {
        webkit_settings_set_user_agent(settings, userAgent.length > 0 ? [userAgent UTF8String] : NULL);
    }
}

- (void)setPageZoom:(CGFloat)zoom {
    if (!_invalidated && _wpeWebView && zoom > 0.0) {
        webkit_web_view_set_zoom_level(_wpeWebView, (gdouble)zoom);
    }
}

- (void)setMagnification:(CGFloat)magnification {
    if (!_invalidated && _wpeWebView && magnification > 0.0) {
        webkit_web_view_set_magnification(_wpeWebView, (gdouble)magnification);
    }
}

#pragma mark - Input & Editing Forwarding

- (void)setFocused:(BOOL)focused {
    if (_invalidated || !_wpeWebView) {
        return;
    }
    WPEView *wpeView = webkit_web_view_get_wpe_view(_wpeWebView);
    if (!wpeView) {
        return;
    }
    if (focused) {
        wpe_view_focus_in(wpeView);
    } else {
        wpe_view_focus_out(wpeView);
    }
}

- (void)sendPointerButton:(NSInteger)button
                  pressed:(BOOL)pressed
                  atPoint:(CGPoint)point
               clickCount:(NSInteger)clickCount
                modifiers:(NSEventModifierFlags)modifiers
                timestamp:(NSTimeInterval)timestamp {
    if (_invalidated || !_wpeWebView) {
        return;
    }
    WPEView *wpeView = webkit_web_view_get_wpe_view(_wpeWebView);
    if (!wpeView) {
        return;
    }
    if (pressed) {
        wpe_view_focus_in(wpeView);
    }
    guint wpeBtn = WPE_BUTTON_PRIMARY;
    if (button == 1) {
        wpeBtn = WPE_BUTTON_SECONDARY;
    } else if (button == 2) {
        wpeBtn = WPE_BUTTON_MIDDLE;
    }
    guint presses = pressed ? ((clickCount > 0) ? (guint)clickCount : 1U) : 0U;
    WPEEvent *ev = wpe_event_pointer_button_new(pressed ? WPE_EVENT_POINTER_DOWN : WPE_EVENT_POINTER_UP,
                                                wpeView,
                                                WPE_INPUT_SOURCE_MOUSE,
                                                WKWPETimestampMs(timestamp),
                                                WKWPEMapModifiers(modifiers),
                                                wpeBtn,
                                                (double)point.x,
                                                (double)point.y,
                                                presses);
    if (ev) {
        wpe_view_event(wpeView, ev);
        wpe_event_unref(ev);
    }
}

- (void)sendPointerMoveToPoint:(CGPoint)point
                        deltaX:(CGFloat)deltaX
                        deltaY:(CGFloat)deltaY
                     modifiers:(NSEventModifierFlags)modifiers
                     timestamp:(NSTimeInterval)timestamp {
    if (_invalidated || !_wpeWebView) {
        return;
    }
    WPEView *wpeView = webkit_web_view_get_wpe_view(_wpeWebView);
    if (!wpeView) {
        return;
    }
    WPEEvent *ev = wpe_event_pointer_move_new(WPE_EVENT_POINTER_MOVE,
                                              wpeView,
                                              WPE_INPUT_SOURCE_MOUSE,
                                              WKWPETimestampMs(timestamp),
                                              WKWPEMapModifiers(modifiers),
                                              (double)point.x,
                                              (double)point.y,
                                              (double)deltaX,
                                              (double)deltaY);
    if (ev) {
        wpe_view_event(wpeView, ev);
        wpe_event_unref(ev);
    }
}

- (void)sendScrollDeltaX:(CGFloat)deltaX
                  deltaY:(CGFloat)deltaY
                 precise:(BOOL)precise
                 atPoint:(CGPoint)point
               modifiers:(NSEventModifierFlags)modifiers
               timestamp:(NSTimeInterval)timestamp {
    if (_invalidated || !_wpeWebView) {
        return;
    }
    WPEView *wpeView = webkit_web_view_get_wpe_view(_wpeWebView);
    if (!wpeView) {
        return;
    }
    WPEEvent *ev = wpe_event_scroll_new(wpeView,
                                        WPE_INPUT_SOURCE_MOUSE,
                                        WKWPETimestampMs(timestamp),
                                        WKWPEMapModifiers(modifiers),
                                        (double)deltaX,
                                        (double)deltaY,
                                        precise ? TRUE : FALSE,
                                        FALSE,
                                        (double)point.x,
                                        (double)point.y);
    if (ev) {
        wpe_view_event(wpeView, ev);
        wpe_event_unref(ev);
    }
}

- (void)sendKeyDown:(BOOL)isDown
         characters:(nullable NSString *)characters
    unmodifiedChars:(nullable NSString *)unmodifiedChars
            keyCode:(unsigned short)keyCode
          modifiers:(NSEventModifierFlags)modifiers
          timestamp:(NSTimeInterval)timestamp {
    if (_invalidated || !_wpeWebView) {
        return;
    }
    WPEView *wpeView = webkit_web_view_get_wpe_view(_wpeWebView);
    if (!wpeView) {
        return;
    }
    guint keyval = WKWPEMapKeyval(characters, unmodifiedChars, keyCode);
    guint hwCode = (keyCode > 0) ? ((guint)keyCode + 8U) : 0U;
    WPEEvent *ev = wpe_event_keyboard_new(isDown ? WPE_EVENT_KEYBOARD_KEY_DOWN : WPE_EVENT_KEYBOARD_KEY_UP,
                                          wpeView,
                                          WPE_INPUT_SOURCE_KEYBOARD,
                                          WKWPETimestampMs(timestamp),
                                          WKWPEMapModifiers(modifiers),
                                          hwCode,
                                          keyval);
    if (ev) {
        wpe_view_event(wpeView, ev);
        wpe_event_unref(ev);
    }
}

- (void)sendFlagsChanged:(NSEventModifierFlags)modifiers
                 keyCode:(unsigned short)keyCode
               timestamp:(NSTimeInterval)timestamp {
    if (_invalidated || !_wpeWebView) {
        return;
    }
    WPEView *wpeView = webkit_web_view_get_wpe_view(_wpeWebView);
    if (!wpeView) {
        return;
    }
    NSEventModifierFlags changed = _lastModifiers ^ modifiers;
    _lastModifiers = modifiers;

    struct ModEntry {
        NSEventModifierFlags mask;
        guint keyval;
    };
    static const ModEntry kMods[] = {
        { NSShiftKeyMask, WPE_KEY_Shift_L },
        { NSControlKeyMask, WPE_KEY_Control_L },
        { NSAlternateKeyMask, WPE_KEY_Alt_L },
        { NSCommandKeyMask, WPE_KEY_Meta_L },
        { NSAlphaShiftKeyMask, WPE_KEY_Caps_Lock },
    };

    guint32 ts = WKWPETimestampMs(timestamp);
    WPEModifiers wpeMods = WKWPEMapModifiers(modifiers);
    guint hwCode = (keyCode > 0) ? ((guint)keyCode + 8U) : 0U;

    for (size_t i = 0; i < sizeof(kMods) / sizeof(kMods[0]); i++) {
        if (changed & kMods[i].mask) {
            BOOL pressed = (modifiers & kMods[i].mask) != 0;
            WPEEvent *ev = wpe_event_keyboard_new(pressed ? WPE_EVENT_KEYBOARD_KEY_DOWN : WPE_EVENT_KEYBOARD_KEY_UP,
                                                  wpeView,
                                                  WPE_INPUT_SOURCE_KEYBOARD,
                                                  ts,
                                                  wpeMods,
                                                  hwCode,
                                                  kMods[i].keyval);
            if (ev) {
                wpe_view_event(wpeView, ev);
                wpe_event_unref(ev);
            }
        }
    }
}

- (void)executeEditingCommand:(NSString *)command {
    if (_invalidated || !_wpeWebView || command.length == 0) {
        return;
    }
    webkit_web_view_execute_editing_command(_wpeWebView, [command UTF8String]);
}

- (void)insertText:(NSString *)text {
    if (_invalidated || !_wpeWebView || text.length == 0) {
        return;
    }
    webkit_web_view_execute_editing_command_with_argument(_wpeWebView, "InsertText", [text UTF8String]);
}

- (void)_rebuildFallbackContentFilters {
    if (!_userContentManager) {
        return;
    }
    if (_fallbackFilterScript) {
        webkit_user_content_manager_remove_script(_userContentManager, _fallbackFilterScript);
        webkit_user_script_unref(_fallbackFilterScript);
        _fallbackFilterScript = NULL;
    }
    if (_fallbackFilterStyleSheet) {
        webkit_user_content_manager_remove_style_sheet(_userContentManager, _fallbackFilterStyleSheet);
        webkit_user_style_sheet_unref(_fallbackFilterStyleSheet);
        _fallbackFilterStyleSheet = NULL;
    }
    if (_fallbackFilters.count == 0) {
        return;
    }

    NSMutableArray *blockPatterns = [NSMutableArray array];
    NSMutableArray *hideSelectors = [NSMutableArray array];
    for (WKWPEContentFilterBridge *fb in _fallbackFilters) {
        for (NSDictionary *rule in fb.fallbackRules) {
            NSDictionary *trigger = [rule[@"trigger"] isKindOfClass:[NSDictionary class]] ? rule[@"trigger"] : nil;
            NSDictionary *action = [rule[@"action"] isKindOfClass:[NSDictionary class]] ? rule[@"action"] : nil;
            NSString *urlFilter = [trigger[@"url-filter"] isKindOfClass:[NSString class]] ? trigger[@"url-filter"] : nil;
            NSString *actionType = [action[@"type"] isKindOfClass:[NSString class]] ? action[@"type"] : nil;
            if ([actionType isEqualToString:@"block"] && urlFilter.length > 0) {
                [blockPatterns addObject:urlFilter];
            } else if ([actionType isEqualToString:@"css-display-none"]) {
                NSString *sel = [action[@"selector"] isKindOfClass:[NSString class]] ? action[@"selector"] : nil;
                if (sel.length > 0) {
                    [hideSelectors addObject:sel];
                }
            }
        }
    }

    if (blockPatterns.count > 0) {
        NSData *jsonBytes = [NSJSONSerialization dataWithJSONObject:blockPatterns options:0 error:nil];
        NSString *patternsJSON = jsonBytes ? [[NSString alloc] initWithData:jsonBytes encoding:NSUTF8StringEncoding] : @"[]";
        NSString *js = [NSString stringWithFormat:
            @"(function(){"
             "var pats=(%@).map(function(p){try{return new RegExp(p);}catch(e){return null;}}).filter(Boolean);"
             "function absUrl(u){try{return new URL(String(u),location.href).href;}catch(e){return String(u||'');}}"
             "function blocked(u){var s=absUrl(u);for(var i=0;i<pats.length;i++){if(pats[i].test(s))return true;}return false;}"
             "document.addEventListener('beforeload',function(e){if(e&&e.url&&blocked(e.url)){e.preventDefault();}},true);"
             "var origFetch=window.fetch;"
             "if(origFetch){window.fetch=function(input,init){var u=(typeof input==='string')?input:(input&&input.url?input.url:'');"
             "if(blocked(u))return Promise.reject(new TypeError('Blocked by content rule list'));return origFetch.apply(this,arguments);};}"
             "var origOpen=XMLHttpRequest.prototype.open;"
             "XMLHttpRequest.prototype.open=function(m,u){this.__wkBlocked=blocked(u);return origOpen.apply(this,arguments);};"
             "var origSend=XMLHttpRequest.prototype.send;"
             "XMLHttpRequest.prototype.send=function(){if(this.__wkBlocked){throw new DOMException('Blocked by content rule list','NetworkError');}return origSend.apply(this,arguments);};"
             "var origSetAttr=Element.prototype.setAttribute;"
             "Element.prototype.setAttribute=function(k,v){if((k==='src'||k==='href')&&blocked(v))return;return origSetAttr.apply(this,arguments);};"
             "['HTMLScriptElement','HTMLImageElement','HTMLIFrameElement'].forEach(function(cls){"
             "var proto=window[cls]&&window[cls].prototype;if(!proto)return;"
             "var desc=Object.getOwnPropertyDescriptor(proto,'src');if(!desc||!desc.set)return;"
             "Object.defineProperty(proto,'src',{configurable:true,get:desc.get,set:function(v){if(blocked(v))return;desc.set.call(this,v);}});});"
             "})();",
            patternsJSON ?: @"[]"];
        _fallbackFilterScript = webkit_user_script_new(
            [js UTF8String], WEBKIT_USER_CONTENT_INJECT_ALL_FRAMES, WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START, NULL, NULL);
        if (_fallbackFilterScript) {
            webkit_user_content_manager_add_script(_userContentManager, _fallbackFilterScript);
        }
    }

    if (hideSelectors.count > 0) {
        NSString *css = [NSString stringWithFormat:@"%@ { display: none !important; }",
                                                   [hideSelectors componentsJoinedByString:@", "]];
        _fallbackFilterStyleSheet = webkit_user_style_sheet_new(
            [css UTF8String], WEBKIT_USER_CONTENT_INJECT_ALL_FRAMES, WEBKIT_USER_STYLE_LEVEL_USER, NULL, NULL);
        if (_fallbackFilterStyleSheet) {
            webkit_user_content_manager_add_style_sheet(_userContentManager, _fallbackFilterStyleSheet);
        }
    }
}

- (BOOL)_fallbackBlocksURLString:(NSString *)urlStr {
    if (urlStr.length == 0 || _fallbackFilters.count == 0) {
        return NO;
    }
    NSRange fullRange = NSMakeRange(0, urlStr.length);
    for (WKWPEContentFilterBridge *fb in _fallbackFilters) {
        for (NSDictionary *rule in fb.fallbackRules) {
            NSDictionary *trigger = [rule[@"trigger"] isKindOfClass:[NSDictionary class]] ? rule[@"trigger"] : nil;
            NSDictionary *action = [rule[@"action"] isKindOfClass:[NSDictionary class]] ? rule[@"action"] : nil;
            NSString *urlFilter = [trigger[@"url-filter"] isKindOfClass:[NSString class]] ? trigger[@"url-filter"] : nil;
            NSString *actionType = [action[@"type"] isKindOfClass:[NSString class]] ? action[@"type"] : nil;
            if ([actionType isEqualToString:@"block"] && urlFilter.length > 0) {
                NSRegularExpression *rx = [NSRegularExpression regularExpressionWithPattern:urlFilter options:0 error:nil];
                if (rx && [rx firstMatchInString:urlStr options:0 range:fullRange] != nil) {
                    return YES;
                }
            }
        }
    }
    return NO;
}

- (void)addContentFilter:(WKWPEContentFilterBridge *)filter {
    if (_invalidated || !_userContentManager || !filter) {
        return;
    }
    WebKitUserContentFilter *wf = static_cast<WebKitUserContentFilter *>([filter wpeFilterPtr]);
    if (wf) {
        webkit_user_content_manager_add_filter(_userContentManager, wf);
    } else if (filter.fallbackRules.count > 0) {
        [_fallbackFilters removeObject:filter];
        [_fallbackFilters addObject:filter];
        [self _rebuildFallbackContentFilters];
    }
}

- (void)removeContentFilter:(WKWPEContentFilterBridge *)filter {
    if (_invalidated || !_userContentManager || !filter) {
        return;
    }
    WebKitUserContentFilter *wf = static_cast<WebKitUserContentFilter *>([filter wpeFilterPtr]);
    if (wf) {
        webkit_user_content_manager_remove_filter(_userContentManager, wf);
    } else if (filter.identifier.length > 0) {
        webkit_user_content_manager_remove_filter_by_id(_userContentManager, [filter.identifier UTF8String]);
    }
    BOOL removedFallback = NO;
    for (NSInteger i = (NSInteger)_fallbackFilters.count - 1; i >= 0; i--) {
        WKWPEContentFilterBridge *fb = _fallbackFilters[(NSUInteger)i];
        if (fb == filter || (filter.identifier.length > 0 && [fb.identifier isEqualToString:filter.identifier])) {
            [_fallbackFilters removeObjectAtIndex:(NSUInteger)i];
            removedFallback = YES;
        }
    }
    if (removedFallback) {
        [self _rebuildFallbackContentFilters];
    }
}

- (void)removeAllContentFilters {
    if (_invalidated || !_userContentManager) {
        return;
    }
    webkit_user_content_manager_remove_all_filters(_userContentManager);
    if (_fallbackFilters.count > 0) {
        [_fallbackFilters removeAllObjects];
        [self _rebuildFallbackContentFilters];
    }
}

- (void)findString:(NSString *)string
         backwards:(BOOL)backwards
     caseSensitive:(BOOL)caseSensitive
             wraps:(BOOL)wraps
 completionHandler:(void (^)(BOOL matchFound, NSUInteger matchCount))completionHandler {
    if (_invalidated || !_wpeWebView || string.length == 0) {
        if (completionHandler) {
            WKDispatchMain(^{ completionHandler(NO, 0); });
        }
        return;
    }
    WebKitFindController *fc = webkit_web_view_get_find_controller(_wpeWebView);
    if (!fc) {
        if (completionHandler) {
            WKDispatchMain(^{ completionHandler(NO, 0); });
        }
        return;
    }
    _pendingFindCompletion = [completionHandler copy];
    guint32 opts = WEBKIT_FIND_OPTIONS_NONE;
    if (!caseSensitive) {
        opts |= WEBKIT_FIND_OPTIONS_CASE_INSENSITIVE;
    }
    if (backwards) {
        opts |= WEBKIT_FIND_OPTIONS_BACKWARDS;
    }
    if (wraps) {
        opts |= WEBKIT_FIND_OPTIONS_WRAP_AROUND;
    }
    webkit_find_controller_search(fc, [string UTF8String], opts, 1000U);
}

- (void)_handleFindFound:(guint)matchCount {
    void (^cb)(BOOL, NSUInteger) = _pendingFindCompletion;
    _pendingFindCompletion = nil;
    if (cb) {
        cb(matchCount > 0, (NSUInteger)matchCount);
    }
}

- (void)_handleFindFailed {
    void (^cb)(BOOL, NSUInteger) = _pendingFindCompletion;
    _pendingFindCompletion = nil;
    if (cb) {
        cb(NO, 0);
    }
}

- (void)pumpEventsOnce {
    [_WKWPEGlibPump pumpOnce];
    [self _drainFrames];
}

#pragma mark - Signal Handlers

- (void)_completePendingFinishNavigationForGeneration:(uint64_t)generation
                                        fallbackTitle:(nullable NSString *)fallbackTitle {
    if (_invalidated || !_pendingFinishDispatch || generation != _loadGeneration ||
        generation != _pendingFinishGeneration) {
        return;
    }
    _pendingFinishDispatch = NO;
    if (fallbackTitle.length > 0) {
        const gchar *cTitle = _wpeWebView ? webkit_web_view_get_title(_wpeWebView) : NULL;
        if (!cTitle || cTitle[0] == '\0') {
            _resolvedFallbackTitle = [fallbackTitle copy];
        }
    }
    [self _syncPropertiesFromWPE];
    [self _drainFrames];
    WKWebView *wv = _webView;
    if (wv) {
        [wv _wpeSyncBackForwardList];
        [wv _wpeDidFinishNavigation];
    }
}

- (void)_syncPropertiesFromWPE {
    if (_invalidated || !_wpeWebView) {
        return;
    }
    WKWebView *wv = _webView;
    if (!wv) {
        return;
    }

    const gchar *cTitle = webkit_web_view_get_title(_wpeWebView);
    NSString *title = nil;
    if (cTitle && cTitle[0] != '\0') {
        title = [NSString stringWithUTF8String:cTitle] ?: @"";
        _resolvedFallbackTitle = nil;
    } else if (_resolvedFallbackTitle.length > 0) {
        title = _resolvedFallbackTitle;
    } else {
        title = @"";
    }
    const gchar *cURI = webkit_web_view_get_uri(_wpeWebView);
    NSURL *url = (cURI && cURI[0] != '\0') ? [NSURL URLWithString:[NSString stringWithUTF8String:cURI]] : nil;
    BOOL loading = webkit_web_view_is_loading(_wpeWebView) ? YES : NO;
    double progress = (double)webkit_web_view_get_estimated_load_progress(_wpeWebView);

    [wv _wpeSyncTitle:title URL:url loading:loading estimatedProgress:progress];

    if (_pendingFinishDispatch && cTitle && cTitle[0] != '\0') {
        [self _completePendingFinishNavigationForGeneration:_pendingFinishGeneration fallbackTitle:nil];
    }
}

- (void)_handleBackForwardChanged {
    if (_invalidated) {
        return;
    }
    WKWebView *wv = _webView;
    if (wv) {
        [wv _wpeSyncBackForwardList];
    }
}

- (void)_handleLoadChanged:(WebKitLoadEvent)event {
    if (_invalidated) {
        return;
    }
    WKWebView *wv = _webView;
    if (!wv) {
        return;
    }
    if (event == WEBKIT_LOAD_STARTED) {
        _loadGeneration++;
        _pendingFinishDispatch = NO;
        _resolvedFallbackTitle = nil;
    } else if (event == WEBKIT_LOAD_COMMITTED) {
        _pendingFinishDispatch = NO;
        _resolvedFallbackTitle = nil;
    }
    [self _syncPropertiesFromWPE];
    [self _drainFrames];

    switch (event) {
        case WEBKIT_LOAD_STARTED:
            [wv _wpeDidStartProvisionalNavigation];
            break;
        case WEBKIT_LOAD_REDIRECTED:
            [wv _wpeDidReceiveServerRedirect];
            break;
        case WEBKIT_LOAD_COMMITTED:
            [wv _wpeSyncBackForwardList];
            [wv _wpeDidCommitNavigation];
            break;
        case WEBKIT_LOAD_FINISHED: {
            const gchar *cTitle = _wpeWebView ? webkit_web_view_get_title(_wpeWebView) : NULL;
            if ((!cTitle || cTitle[0] == '\0') && _resolvedFallbackTitle.length == 0 && _wpeWebView) {
                /*
                 * WebCore::Document::updateTitle() queues a DOMManipulation task to call
                 * documentLoader->setTitle(), so on fast single-chunk loads (such as
                 * loadHTMLString:) WEBKIT_LOAD_FINISHED can arrive before DidReceiveTitleForFrame.
                 * Query document.title once asynchronously so wv.title is synced before
                 * webView:didFinishNavigation: fires (matching macOS WKWebView).
                 */
                uint64_t gen = _loadGeneration;
                _pendingFinishDispatch = YES;
                _pendingFinishGeneration = gen;
                __weak WKWPEBridge *weakSelf = self;
                [self evaluateJavaScript:@"document.title"
                               worldName:nil
                       completionHandler:^(id result, NSError *error) {
                           (void)error;
                           WKWPEBridge *strongSelf = weakSelf;
                           if (!strongSelf) {
                               return;
                           }
                           NSString *jsTitle = [result isKindOfClass:[NSString class]] ? (NSString *)result : nil;
                           [strongSelf _completePendingFinishNavigationForGeneration:gen fallbackTitle:jsTitle];
                       }];
                break;
            }
            [wv _wpeSyncBackForwardList];
            [wv _wpeDidFinishNavigation];
            break;
        }
    }
}

- (BOOL)_handleLoadFailed:(WebKitLoadEvent)event uri:(const gchar *)uri error:(GError *)error {
    if (_invalidated) {
        return TRUE;
    }
    _loadGeneration++;
    _pendingFinishDispatch = NO;
    _resolvedFallbackTitle = nil;
    WKWebView *wv = _webView;
    if (!wv) {
        return TRUE;
    }
    [self _syncPropertiesFromWPE];

    NSString *desc = (error && error->message)
                         ? [NSString stringWithUTF8String:error->message]
                         : @"Navigation failed";
    NSMutableDictionary *info = [NSMutableDictionary dictionary];
    info[NSLocalizedDescriptionKey] = desc ?: @"Navigation failed";
    if (uri && uri[0] != '\0') {
        info[@"NSErrorFailingURLStringKey"] = [NSString stringWithUTF8String:uri];
    }
    NSError *nsErr = [NSError errorWithDomain:WKErrorDomain
                                         code:error ? (NSInteger)error->code : WKErrorUnknown
                                     userInfo:info];
    BOOL isProvisional = (event == WEBKIT_LOAD_STARTED || event == WEBKIT_LOAD_REDIRECTED);
    [wv _wpeDidFailNavigation:nsErr provisional:isProvisional];
    return TRUE;
}

- (BOOL)_handleDecidePolicy:(WebKitPolicyDecision *)decision type:(WebKitPolicyDecisionType)type {
    if (_invalidated || type != WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION) {
        return FALSE;
    }
    if (_fallbackFilters.count > 0) {
        WebKitNavigationPolicyDecision *navDec0 = WEBKIT_NAVIGATION_POLICY_DECISION(decision);
        WebKitNavigationAction *wpeAct0 = webkit_navigation_policy_decision_get_navigation_action(navDec0);
        WebKitURIRequest *wpeReq0 = wpeAct0 ? webkit_navigation_action_get_request(wpeAct0) : NULL;
        const char *cURI0 = wpeReq0 ? webkit_uri_request_get_uri(wpeReq0) : NULL;
        if (cURI0 && cURI0[0] != '\0' && [self _fallbackBlocksURLString:[NSString stringWithUTF8String:cURI0]]) {
            webkit_policy_decision_ignore(decision);
            return TRUE;
        }
    }
    WKWebView *wv = _webView;
    id<WKNavigationDelegate> del = wv.navigationDelegate;
    if (!wv || !del) {
        return FALSE;
    }
    BOOL hasPrefsSel = [del respondsToSelector:@selector(webView:decidePolicyForNavigationAction:preferences:decisionHandler:)];
    BOOL hasBasicSel = [del respondsToSelector:@selector(webView:decidePolicyForNavigationAction:decisionHandler:)];
    if (!hasPrefsSel && !hasBasicSel) {
        return FALSE;
    }

    WebKitNavigationPolicyDecision *navDec = WEBKIT_NAVIGATION_POLICY_DECISION(decision);
    WebKitNavigationAction *wpeAct = webkit_navigation_policy_decision_get_navigation_action(navDec);
    WebKitURIRequest *wpeReq = wpeAct ? webkit_navigation_action_get_request(wpeAct) : NULL;
    const char *cURI = wpeReq ? webkit_uri_request_get_uri(wpeReq) : NULL;
    NSURL *url = (cURI && cURI[0] != '\0')
                     ? [NSURL URLWithString:[NSString stringWithUTF8String:cURI]]
                     : [NSURL URLWithString:@"about:blank"];
    NSURLRequest *nsReq = [NSURLRequest requestWithURL:url ?: [NSURL URLWithString:@"about:blank"]];
    WKFrameInfo *frame = [[WKFrameInfo alloc] _initWithRequest:nsReq mainFrame:YES webView:wv];
    WKNavigationType navType = wpeAct ? WKWPEMapNavigationType(webkit_navigation_action_get_navigation_type(wpeAct))
                                      : WKNavigationTypeOther;
    WKNavigationAction *action = [[WKNavigationAction alloc] _initWithRequest:nsReq
                                                               navigationType:navType
                                                                  sourceFrame:frame
                                                                  targetFrame:frame];

    g_object_ref(decision);
    __block BOOL decided = NO;
    void (^applyPolicy)(WKNavigationActionPolicy) = ^(WKNavigationActionPolicy policy) {
        if (decided) {
            return;
        }
        decided = YES;
        if (policy == WKNavigationActionPolicyCancel) {
            webkit_policy_decision_ignore(decision);
        } else if (policy == WKNavigationActionPolicyDownload) {
            webkit_policy_decision_download(decision);
        } else {
            webkit_policy_decision_use(decision);
        }
        g_object_unref(decision);
    };

    if (hasPrefsSel) {
        WKWebpagePreferences *prefs = [_configuration.defaultWebpagePreferences copy];
        [del webView:wv
            decidePolicyForNavigationAction:action
                                preferences:prefs
                            decisionHandler:^(WKNavigationActionPolicy policy, WKWebpagePreferences *updated) {
                                (void)updated;
                                applyPolicy(policy);
                            }];
    } else {
        [del webView:wv decidePolicyForNavigationAction:action decisionHandler:applyPolicy];
    }
    return TRUE;
}

- (BOOL)_handleScriptDialog:(WebKitScriptDialog *)dialog {
    if (_invalidated || !dialog) {
        return FALSE;
    }
    WKWebView *wv = _webView;
    id<WKUIDelegate> uiDel = wv.UIDelegate;
    if (!wv || !uiDel) {
        return FALSE;
    }

    NSURL *curURL = wv.URL ?: [NSURL URLWithString:@"about:blank"];
    WKFrameInfo *frame = [[WKFrameInfo alloc] _initWithRequest:[NSURLRequest requestWithURL:curURL]
                                                     mainFrame:YES
                                                       webView:wv];
    const char *cMsg = webkit_script_dialog_get_message(dialog);
    NSString *msg = cMsg ? [NSString stringWithUTF8String:cMsg] : @"";
    WebKitScriptDialogType dtype = webkit_script_dialog_get_dialog_type(dialog);

    if (dtype == WEBKIT_SCRIPT_DIALOG_ALERT) {
        if (![uiDel respondsToSelector:@selector(webView:runJavaScriptAlertPanelWithMessage:initiatedByFrame:completionHandler:)]) {
            return FALSE;
        }
        __block BOOL done = NO;
        __block BOOL inSignal = YES;
        [uiDel webView:wv
            runJavaScriptAlertPanelWithMessage:msg
                              initiatedByFrame:frame
                             completionHandler:^{
                                 if (done) {
                                     return;
                                 }
                                 done = YES;
                                 if (!inSignal) {
                                     webkit_script_dialog_close(dialog);
                                     webkit_script_dialog_unref(dialog);
                                 }
                             }];
        inSignal = NO;
        if (!done) {
            webkit_script_dialog_ref(dialog);
        }
        return TRUE;
    }

    if (dtype == WEBKIT_SCRIPT_DIALOG_CONFIRM || dtype == WEBKIT_SCRIPT_DIALOG_BEFORE_UNLOAD_CONFIRM) {
        if (![uiDel respondsToSelector:@selector(webView:runJavaScriptConfirmPanelWithMessage:initiatedByFrame:completionHandler:)]) {
            return FALSE;
        }
        __block BOOL done = NO;
        __block BOOL inSignal = YES;
        [uiDel webView:wv
            runJavaScriptConfirmPanelWithMessage:msg
                                initiatedByFrame:frame
                               completionHandler:^(BOOL confirmed) {
                                   if (done) {
                                       return;
                                   }
                                   done = YES;
                                   webkit_script_dialog_confirm_set_confirmed(dialog, confirmed ? TRUE : FALSE);
                                   if (!inSignal) {
                                       webkit_script_dialog_close(dialog);
                                       webkit_script_dialog_unref(dialog);
                                   }
                               }];
        inSignal = NO;
        if (!done) {
            webkit_script_dialog_ref(dialog);
        }
        return TRUE;
    }

    if (dtype == WEBKIT_SCRIPT_DIALOG_PROMPT) {
        if (![uiDel respondsToSelector:@selector(webView:runJavaScriptTextInputPanelWithPrompt:defaultText:initiatedByFrame:completionHandler:)]) {
            return FALSE;
        }
        const char *cDef = webkit_script_dialog_prompt_get_default_text(dialog);
        NSString *defText = cDef ? [NSString stringWithUTF8String:cDef] : nil;
        __block BOOL done = NO;
        __block BOOL inSignal = YES;
        [uiDel webView:wv
            runJavaScriptTextInputPanelWithPrompt:msg
                                      defaultText:defText
                                 initiatedByFrame:frame
                                completionHandler:^(NSString * _Nullable result) {
                                    if (done) {
                                        return;
                                    }
                                    done = YES;
                                    webkit_script_dialog_prompt_set_text(dialog, result ? [result UTF8String] : NULL);
                                    if (!inSignal) {
                                        webkit_script_dialog_close(dialog);
                                        webkit_script_dialog_unref(dialog);
                                    }
                                }];
        inSignal = NO;
        if (!done) {
            webkit_script_dialog_ref(dialog);
        }
        return TRUE;
    }

    return FALSE;
}

- (nullable WebKitWebView *)_handleCreateWebView:(WebKitNavigationAction *)action {
    if (_invalidated) {
        return NULL;
    }
    WKWebView *wv = _webView;
    id<WKUIDelegate> uiDel = wv.UIDelegate;
    if (!wv || !uiDel ||
        ![uiDel respondsToSelector:@selector(webView:createWebViewWithConfiguration:forNavigationAction:windowFeatures:)]) {
        return NULL;
    }

    WebKitURIRequest *wpeReq = action ? webkit_navigation_action_get_request(action) : NULL;
    const char *cURI = wpeReq ? webkit_uri_request_get_uri(wpeReq) : NULL;
    NSURL *url = (cURI && cURI[0] != '\0') ? [NSURL URLWithString:[NSString stringWithUTF8String:cURI]]
                                           : [NSURL URLWithString:@"about:blank"];
    NSURLRequest *nsReq = [NSURLRequest requestWithURL:url ?: [NSURL URLWithString:@"about:blank"]];
    WKFrameInfo *srcFrame = [[WKFrameInfo alloc] _initWithRequest:nsReq mainFrame:YES webView:wv];
    WKNavigationType navType =
        action ? WKWPEMapNavigationType(webkit_navigation_action_get_navigation_type(action)) : WKNavigationTypeOther;
    WKNavigationAction *nsAct = [[WKNavigationAction alloc] _initWithRequest:nsReq
                                                              navigationType:navType
                                                                 sourceFrame:srcFrame
                                                                 targetFrame:nil];
    WKWindowFeatures *features = [[WKWindowFeatures alloc] init];
    WKWebViewConfiguration *childCfg = [_configuration copy];
    WKWebView *created = [uiDel webView:wv
        createWebViewWithConfiguration:childCfg
                   forNavigationAction:nsAct
                        windowFeatures:features];
    if (!created) {
        return NULL;
    }
    return static_cast<WebKitWebView *>([[created _wpeBridge] wpeWebViewPtr]);
}

- (void)_handleScriptMessage:(JSCValue *)value handlerName:(const char *)name {
    if (_invalidated || !name) {
        return;
    }
    WKWebView *wv = _webView;
    if (!wv) {
        return;
    }
    NSString *nsName = [NSString stringWithUTF8String:name];
    id<WKScriptMessageHandler> handler = [_configuration.userContentController _messageHandlerForName:nsName];
    if (!handler) {
        return;
    }

    id body = WKWPEConvertJSCValueDepth(value, 0) ?: [NSNull null];
    NSURL *curURL = wv.URL ?: [NSURL URLWithString:@"about:blank"];
    WKFrameInfo *frame = [[WKFrameInfo alloc] _initWithRequest:[NSURLRequest requestWithURL:curURL]
                                                     mainFrame:YES
                                                       webView:wv];
    WKScriptMessage *msg = [[WKScriptMessage alloc] _initWithName:nsName
                                                             body:body
                                                          webView:wv
                                                        frameInfo:frame
                                                            world:[WKContentWorld pageWorld]];
    [handler userContentController:_configuration.userContentController didReceiveScriptMessage:msg];
}

- (BOOL)_handleScriptMessageWithReply:(JSCValue *)value
                                reply:(WebKitScriptMessageReply *)reply
                          handlerName:(const char *)name {
    if (_invalidated || !name || !reply) {
        return FALSE;
    }
    WKWebView *wv = _webView;
    if (!wv) {
        return FALSE;
    }
    NSString *nsName = [NSString stringWithUTF8String:name];
    id<WKScriptMessageHandlerWithReply> handler =
        [_configuration.userContentController _replyMessageHandlerForName:nsName];
    if (!handler) {
        return FALSE;
    }

    id body = WKWPEConvertJSCValueDepth(value, 0) ?: [NSNull null];
    NSURL *curURL = wv.URL ?: [NSURL URLWithString:@"about:blank"];
    WKFrameInfo *frame = [[WKFrameInfo alloc] _initWithRequest:[NSURLRequest requestWithURL:curURL]
                                                     mainFrame:YES
                                                       webView:wv];
    WKScriptMessage *msg = [[WKScriptMessage alloc] _initWithName:nsName
                                                             body:body
                                                          webView:wv
                                                        frameInfo:frame
                                                            world:[WKContentWorld pageWorld]];

    JSCContext *jscCtx = value ? jsc_value_get_context(value) : NULL;
    if (jscCtx) {
        g_object_ref(jscCtx);
    } else {
        jscCtx = jsc_context_new();
    }
    webkit_script_message_reply_ref(reply);

    __block BOOL replied = NO;
    [handler userContentController:_configuration.userContentController
           didReceiveScriptMessage:msg
                      replyHandler:^(id _Nullable replyObj, NSString * _Nullable errorMessage) {
                          if (replied) {
                              return;
                          }
                          replied = YES;
                          if (errorMessage) {
                              webkit_script_message_reply_return_error_message(
                                  reply, [errorMessage UTF8String] ?: "Reply error");
                          } else {
                              JSCValue *jsReply = WKWPECreateJSCValueFromObjC(jscCtx, replyObj, 0);
                              if (jsReply) {
                                  webkit_script_message_reply_return_value(reply, jsReply);
                                  g_object_unref(jsReply);
                              } else {
                                  webkit_script_message_reply_return_error_message(reply, "Failed to encode reply");
                              }
                          }
                          webkit_script_message_reply_unref(reply);
                          if (jscCtx) {
                              g_object_unref(jscCtx);
                          }
                      }];
    return TRUE;
}

- (void)_handleURISchemeRequest:(WebKitURISchemeRequest *)request {
    if (_invalidated || !request) {
        return;
    }
    WKWebView *wv = _webView;
    const char *cScheme = webkit_uri_scheme_request_get_scheme(request);
    const char *cURI = webkit_uri_scheme_request_get_uri(request);
    if (!wv || !cScheme || !cURI) {
        GError *gerr = g_error_new_literal(g_quark_from_string("WKErrorDomain"), WKErrorUnknown, "Invalid scheme request");
        webkit_uri_scheme_request_finish_error(request, gerr);
        g_error_free(gerr);
        return;
    }

    NSString *scheme = [NSString stringWithUTF8String:cScheme];
    id<WKURLSchemeHandler> handler = [_configuration urlSchemeHandlerForURLScheme:scheme];
    if (!handler) {
        GError *gerr = g_error_new_literal(g_quark_from_string("WKErrorDomain"), WKErrorUnknown, "No scheme handler");
        webkit_uri_scheme_request_finish_error(request, gerr);
        g_error_free(gerr);
        return;
    }

    NSURL *url = [NSURL URLWithString:[NSString stringWithUTF8String:cURI]];
    NSMutableURLRequest *nsReq = [NSMutableURLRequest requestWithURL:url ?: [NSURL URLWithString:@"about:blank"]];
    const char *method = webkit_uri_scheme_request_get_http_method(request);
    if (method && method[0] != '\0') {
        nsReq.HTTPMethod = [NSString stringWithUTF8String:method];
    }

    g_object_ref(request);
    WKURLSchemeTaskImpl *task = [[WKURLSchemeTaskImpl alloc] initWithRequest:nsReq];
    task.onComplete = ^(NSURLResponse *resp, NSData *data, NSError *err) {
        if (err) {
            const char *msg = [err.localizedDescription UTF8String] ?: "Scheme handler error";
            GError *gerr = g_error_new_literal(g_quark_from_string("WKErrorDomain"), (gint)err.code, msg);
            webkit_uri_scheme_request_finish_error(request, gerr);
            g_error_free(gerr);
        } else {
            NSData *payload = data ?: [NSData data];
            GBytes *bytes = g_bytes_new(payload.bytes ?: "", payload.length);
            GInputStream *stream = g_memory_input_stream_new_from_bytes(bytes);
            const char *mime = (resp.MIMEType.length > 0) ? [resp.MIMEType UTF8String] : "text/html";
            webkit_uri_scheme_request_finish(request, stream, (gint64)payload.length, mime);
            g_object_unref(stream);
            g_bytes_unref(bytes);
        }
        g_object_unref(request);
    };

    [handler webView:wv startURLSchemeTask:task];
}

- (void)_handleWebProcessTerminated:(WebKitWebProcessTerminationReason)reason {
    (void)reason;
    _loadGeneration++;
    _pendingFinishDispatch = NO;
    _resolvedFallbackTitle = nil;
    WKWebView *wv = _webView;
    id<WKNavigationDelegate> del = wv.navigationDelegate;
    if (wv && del && [del respondsToSelector:@selector(webViewWebContentProcessDidTerminate:)]) {
        [del webViewWebContentProcessDidTerminate:wv];
    }
}

#pragma mark - WPEBufferIOSurface Frame Presentation & Snapshot

- (void)_drainFrames {
    if (_invalidated || !_edenView) {
        return;
    }

    BOOL updated = NO;
    mach_port_t mport = wpe_view_eden_get_mach_port(_edenView);
    if (mport != MACH_PORT_NULL) {
        struct {
            WPEEdenFrameMachMsg msg;
            mach_msg_trailer_t trailer;
        } rbuf;
        while (mach_msg(&rbuf.msg.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf),
                        mport, 0, MACH_PORT_NULL) == KERN_SUCCESS) {
            mach_port_t sport = MACH_PORT_NULL;
            if ((rbuf.msg.header.msgh_bits & MACH_MSGH_BITS_COMPLEX) &&
                rbuf.msg.body.msgh_descriptor_count >= 1) {
                sport = rbuf.msg.surface_port.name;
            }
            const WPEEdenFramePacket &pkt = rbuf.msg.packet;
            if (pkt.magic == WPE_EDEN_FRAME_MAGIC && pkt.version == WPE_EDEN_FRAME_VERSION &&
                sport != MACH_PORT_NULL) {
                IOSurfaceRef surf = IOSurfaceLookupFromMachPort(sport);
                if (surf) {
                    if (_latestSurface) {
                        CFRelease(_latestSurface);
                    }
                    _latestSurface = surf;
                    _lastPacket = pkt;
                    _frameCount++;
                    updated = YES;
                }
            }
            if (sport != MACH_PORT_NULL) {
                mach_port_deallocate(mach_task_self(), sport);
            }
        }
    }

    uint64_t viewFrames = wpe_view_eden_get_frame_count(_edenView);
    if (viewFrames > _frameCount) {
        WPEBufferIOSurface *buf = wpe_view_eden_get_last_buffer(_edenView);
        if (buf) {
            IOSurfaceRef surf = wpe_buffer_iosurface_get_iosurface(buf);
            if (surf) {
                CFRetain(surf);
                if (_latestSurface) {
                    CFRelease(_latestSurface);
                }
                _latestSurface = surf;
                _frameCount = viewFrames;
                updated = YES;
            }
        }
    }

    if (updated) {
        WKWebView *wv = _webView;
        if (wv) {
            [wv setNeedsDisplay:YES];
        }
    }
}

- (uint64_t)frameCount {
    [self _drainFrames];
    return _frameCount;
}

- (CGSize)latestFramePixelSize {
    [self _drainFrames];
    if (!_latestSurface) {
        return CGSizeZero;
    }
    return CGSizeMake((CGFloat)IOSurfaceGetWidth(_latestSurface), (CGFloat)IOSurfaceGetHeight(_latestSurface));
}

- (nullable IOSurfaceRef)copyLatestIOSurface {
    [self _drainFrames];
    if (!_latestSurface) {
        return NULL;
    }
    CFRetain(_latestSurface);
    return _latestSurface;
}

- (nullable CGImageRef)createCurrentFrameCGImage {
    IOSurfaceRef surf = [self copyLatestIOSurface];
    if (!surf) {
        return NULL;
    }

    size_t w = IOSurfaceGetWidth(surf);
    size_t h = IOSurfaceGetHeight(surf);
    size_t srcBpr = IOSurfaceGetBytesPerRow(surf);
    CGImageRef cgImg = NULL;

    uint32_t seed = 0;
    if (w > 0 && h > 0 && srcBpr >= w * 4U && IOSurfaceLock(surf, kIOSurfaceLockReadOnly, &seed) == 0) {
        const uint8_t *srcBase = static_cast<const uint8_t *>(IOSurfaceGetBaseAddress(surf));
        if (srcBase) {
            CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
            CGBitmapInfo info = (CGBitmapInfo)kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little;
            CGContextRef bmp = CGBitmapContextCreate(NULL, w, h, 8, w * 4U, cs, info);
            CGColorSpaceRelease(cs);
            if (bmp) {
                uint8_t *dstBase = static_cast<uint8_t *>(CGBitmapContextGetData(bmp));
                size_t dstBpr = CGBitmapContextGetBytesPerRow(bmp);
                if (dstBase) {
                    for (size_t y = 0; y < h; y++) {
                        memcpy(dstBase + y * dstBpr, srcBase + y * srcBpr, w * 4U);
                    }
                    cgImg = CGBitmapContextCreateImage(bmp);
                }
                CGContextRelease(bmp);
            }
        }
        IOSurfaceUnlock(surf, kIOSurfaceLockReadOnly, &seed);
    }

    CFRelease(surf);
    return cgImg;
}

- (nullable CGImageRef)createSnapshotCGImageForRect:(CGRect)rect
                                        outputWidth:(size_t)outW
                                       outputHeight:(size_t)outH {
    (void)rect;
    [self pumpEventsOnce];
    CGImageRef frameImg = [self createCurrentFrameCGImage];

    size_t w = outW > 0 ? outW : (frameImg ? CGImageGetWidth(frameImg) : 320);
    size_t h = outH > 0 ? outH : (frameImg ? CGImageGetHeight(frameImg) : 240);

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGBitmapInfo info = (CGBitmapInfo)kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big;
    CGContextRef bmp = CGBitmapContextCreate(NULL, w, h, 8, w * 4U, cs, info);
    CGColorSpaceRelease(cs);

    if (!bmp) {
        if (frameImg) {
            CGImageRelease(frameImg);
        }
        return NULL;
    }

    CGContextSetRGBFillColor(bmp, 1.0, 1.0, 1.0, 1.0);
    CGContextFillRect(bmp, CGRectMake(0, 0, (CGFloat)w, (CGFloat)h));
    if (frameImg) {
        CGContextDrawImage(bmp, CGRectMake(0, 0, (CGFloat)w, (CGFloat)h), frameImg);
        CGImageRelease(frameImg);
    }

    CGImageRef outImg = CGBitmapContextCreateImage(bmp);
    CGContextRelease(bmp);
    return outImg;
}

@end
