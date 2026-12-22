/* SPDX-License-Identifier: MPL-2.0 */
#import "WKWPEBridge.h"
#import "WKInternal.h"

extern "C" {
#include <IOSurface/IOSurfaceRef.h>
}
#include <gio/gio.h>
#include <glib.h>
#include <math.h>
#include <poll.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <wpe/webkit.h>
#include <wpe/wpe-platform-eden.h>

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

#pragma mark - JSCValue to Objective-C Conversion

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

static void WKWPEEnsureEnvironment(void) {
    setenv("WEBKIT_EXEC_PATH", "/usr/libexec/wpe-webkit-2.0", 0);
    setenv("WPE_DISPLAY", "eden", 0);
    setenv("WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS", "1", 0);
    setenv("WEBKIT_DISABLE_DMABUF_RENDERER", "1", 0);
    setenv("WEBKIT_DISABLE_COMPOSITING_MODE", "1", 0);
    setenv("WEBKIT_SKIA_ENABLE_CPU_RENDERING", "1", 0);
}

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
- (void)_handleURISchemeRequest:(WebKitURISchemeRequest *)request;
- (void)_handleWebProcessTerminated:(WebKitWebProcessTerminationReason)reason;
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

static void WKWPEScriptMessageCB(WebKitUserContentManager *manager,
                                 JSCValue *value,
                                 gpointer user_data) {
    (void)manager;
    WKWPEScriptMsgCtx *ctx = static_cast<WKWPEScriptMsgCtx *>(user_data);
    if (ctx && ctx->bridge && ctx->handlerName) {
        [ctx->bridge _handleScriptMessage:value handlerName:ctx->handlerName];
    }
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
    NSMutableSet *_registeredHandlers;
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

    _networkSession = webkit_network_session_new_ephemeral();
    _userContentManager = webkit_user_content_manager_new();
    [self _installUserContent:_configuration.userContentController];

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
    g_signal_connect(_wpeWebView, "notify::title", G_CALLBACK(WKWPEPropNotifyCB), (__bridge void *)self);
    g_signal_connect(_wpeWebView, "notify::uri", G_CALLBACK(WKWPEPropNotifyCB), (__bridge void *)self);
    g_signal_connect(
        _wpeWebView, "notify::estimated-load-progress", G_CALLBACK(WKWPEPropNotifyCB), (__bridge void *)self);
    g_signal_connect(_wpeWebView, "notify::is-loading", G_CALLBACK(WKWPEPropNotifyCB), (__bridge void *)self);
    g_signal_connect(
        _wpeWebView, "web-process-terminated", G_CALLBACK(WKWPEProcessTerminatedCB), (__bridge void *)self);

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
}

- (void)invalidate {
    if (_invalidated) {
        return;
    }
    _invalidated = YES;

    if (_framePollId != 0) {
        g_source_remove(_framePollId);
        _framePollId = 0;
    }

    if (_wpeWebView) {
        g_signal_handlers_disconnect_by_data(_wpeWebView, (__bridge void *)self);
    }
    if (_userContentManager) {
        for (NSString *name in _registeredHandlers) {
            webkit_user_content_manager_unregister_script_message_handler(
                _userContentManager, [name UTF8String], NULL);
        }
        [_registeredHandlers removeAllObjects];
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

#pragma mark - Navigation & Sizing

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

- (void)pumpEventsOnce {
    [_WKWPEGlibPump pumpOnce];
    [self _drainFrames];
}

#pragma mark - Signal Handlers

- (void)_syncPropertiesFromWPE {
    if (_invalidated || !_wpeWebView) {
        return;
    }
    WKWebView *wv = _webView;
    if (!wv) {
        return;
    }

    const gchar *cTitle = webkit_web_view_get_title(_wpeWebView);
    NSString *title = cTitle ? [NSString stringWithUTF8String:cTitle] : @"";
    const gchar *cURI = webkit_web_view_get_uri(_wpeWebView);
    NSURL *url = (cURI && cURI[0] != '\0') ? [NSURL URLWithString:[NSString stringWithUTF8String:cURI]] : nil;
    BOOL loading = webkit_web_view_is_loading(_wpeWebView) ? YES : NO;
    double progress = (double)webkit_web_view_get_estimated_load_progress(_wpeWebView);

    [wv _wpeSyncTitle:title URL:url loading:loading estimatedProgress:progress];
}

- (void)_handleLoadChanged:(WebKitLoadEvent)event {
    if (_invalidated) {
        return;
    }
    WKWebView *wv = _webView;
    if (!wv) {
        return;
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
            [wv _wpeDidCommitNavigation];
            break;
        case WEBKIT_LOAD_FINISHED:
            [wv _wpeDidFinishNavigation];
            break;
    }
}

- (BOOL)_handleLoadFailed:(WebKitLoadEvent)event uri:(const gchar *)uri error:(GError *)error {
    if (_invalidated) {
        return TRUE;
    }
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
    int fd = wpe_view_eden_get_peer_fd(_edenView);
    if (fd >= 0) {
        struct pollfd pfd;
        pfd.fd = fd;
        pfd.events = POLLIN;
        pfd.revents = 0;

        while (poll(&pfd, 1, 0) > 0 && (pfd.revents & POLLIN)) {
            WPEEdenFramePacket pkt;
            ssize_t n = recv(fd, &pkt, sizeof(pkt), MSG_DONTWAIT);
            if (n != (ssize_t)sizeof(pkt)) {
                break;
            }
            if (pkt.magic == WPE_EDEN_FRAME_MAGIC && pkt.version == WPE_EDEN_FRAME_VERSION && pkt.surface_id != 0) {
                IOSurfaceRef surf = IOSurfaceLookup((IOSurfaceID)pkt.surface_id);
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
