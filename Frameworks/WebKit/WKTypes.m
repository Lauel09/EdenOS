/* SPDX-License-Identifier: MPL-2.0 */
#import "WKInternal.h"
#import "WKWPEBridge.h"

@interface _WKMainBlockRunner : NSObject
+ (void)runBlock:(id)blockObj;
@end
@implementation _WKMainBlockRunner
+ (void)runBlock:(id)blockObj {
    if (blockObj) {
        void (^b)(void) = blockObj;
        b();
    }
}
@end

void WKDispatchMain(void (^block)(void)) {
    if (!block) return;
    id copy = [block copy];
    NSRunLoop *rl = [NSRunLoop mainRunLoop];
    if (rl) {
        [rl performSelector:@selector(runBlock:)
                     target:[_WKMainBlockRunner class]
                   argument:copy
                      order:0
                      modes:@[NSDefaultRunLoopMode, NSRunLoopCommonModes]];
    } else {
        [_WKMainBlockRunner performSelectorOnMainThread:@selector(runBlock:)
                                             withObject:copy
                                          waitUntilDone:NO
                                                  modes:@[NSDefaultRunLoopMode, NSRunLoopCommonModes]];
    }
}

CGGradientRef WKLHGradientCreateWithColorComponents(CGColorSpaceRef space,
                                                    const CGFloat *components,
                                                    const CGFloat *locations,
                                                    size_t count) {
    return CGGradientCreateWithColorComponents(space, components, locations, count);
}

void WKLHGradientRelease(CGGradientRef gradient) {
    if (gradient) {
        CGGradientRelease(gradient);
    }
}

NSString * const WKErrorDomain = @"WKErrorDomain";

NSString * const WKWebsiteDataTypeDiskCache = @"WKWebsiteDataTypeDiskCache";
NSString * const WKWebsiteDataTypeMemoryCache = @"WKWebsiteDataTypeMemoryCache";
NSString * const WKWebsiteDataTypeOfflineWebApplicationCache = @"WKWebsiteDataTypeOfflineWebApplicationCache";
NSString * const WKWebsiteDataTypeCookies = @"WKWebsiteDataTypeCookies";
NSString * const WKWebsiteDataTypeSessionStorage = @"WKWebsiteDataTypeSessionStorage";
NSString * const WKWebsiteDataTypeLocalStorage = @"WKWebsiteDataTypeLocalStorage";
NSString * const WKWebsiteDataTypeWebSQLDatabases = @"WKWebsiteDataTypeWebSQLDatabases";
NSString * const WKWebsiteDataTypeIndexedDBDatabases = @"WKWebsiteDataTypeIndexedDBDatabases";

#pragma mark - WKNavigation

@implementation WKNavigation {
    WKContentMode _effectiveContentMode;
    BOOL _cancelled;
    NSURL *_targetURL;
}

- (WKContentMode)_effectiveContentMode { return _effectiveContentMode; }
- (void)set_effectiveContentMode:(WKContentMode)m { _effectiveContentMode = m; }
- (BOOL)_cancelled { return _cancelled; }
- (void)set_cancelled:(BOOL)c { _cancelled = c; }
- (NSURL *)_targetURL { return _targetURL; }
- (void)set_targetURL:(NSURL *)u { _targetURL = [u copy]; }

- (WKContentMode)effectiveContentMode {
    return _effectiveContentMode;
}

@end

#pragma mark - WKSecurityOrigin

@implementation WKSecurityOrigin {
    NSString *_protocol;
    NSString *_host;
    NSInteger _port;
}

- (instancetype)_initWithURL:(NSURL *)url {
    self = [super init];
    if (self) {
        _protocol = [url.scheme copy] ?: @"";
        _host = [url.host copy] ?: @"";
        _port = url.port ? [url.port integerValue] : 0;
    }
    return self;
}

- (NSString *)protocol { return _protocol; }
- (NSString *)host { return _host; }
- (NSInteger)port { return _port; }

@end

#pragma mark - WKFrameInfo

@implementation WKFrameInfo {
    BOOL _mainFrame;
    NSURLRequest *_request;
    WKSecurityOrigin *_securityOrigin;
    __weak WKWebView *_webView;
}

- (instancetype)_initWithRequest:(NSURLRequest *)request
                       mainFrame:(BOOL)mainFrame
                         webView:(WKWebView *)webView {
    self = [super init];
    if (self) {
        _request = [request copy] ?: [[NSURLRequest alloc] initWithURL:[NSURL URLWithString:@"about:blank"]];
        _mainFrame = mainFrame;
        _securityOrigin = [[WKSecurityOrigin alloc] _initWithURL:_request.URL];
        _webView = webView;
    }
    return self;
}

- (BOOL)isMainFrame { return _mainFrame; }
- (NSURLRequest *)request { return _request; }
- (WKSecurityOrigin *)securityOrigin { return _securityOrigin; }
- (WKWebView *)webView { return _webView; }

- (id)copyWithZone:(NSZone *)zone {
    return [[WKFrameInfo allocWithZone:zone] _initWithRequest:_request
                                                    mainFrame:_mainFrame
                                                      webView:_webView];
}

@end

#pragma mark - WKNavigationAction

@implementation WKNavigationAction {
    WKFrameInfo *_sourceFrame;
    WKFrameInfo *_targetFrame;
    WKNavigationType _navigationType;
    NSURLRequest *_request;
}

- (instancetype)_initWithRequest:(NSURLRequest *)request
                  navigationType:(WKNavigationType)navType
                     sourceFrame:(WKFrameInfo *)sourceFrame
                     targetFrame:(WKFrameInfo *)targetFrame {
    self = [super init];
    if (self) {
        _request = [request copy];
        _navigationType = navType;
        _sourceFrame = [sourceFrame copy];
        _targetFrame = [targetFrame copy];
    }
    return self;
}

- (WKFrameInfo *)sourceFrame { return _sourceFrame; }
- (WKFrameInfo *)targetFrame { return _targetFrame; }
- (WKNavigationType)navigationType { return _navigationType; }
- (NSURLRequest *)request { return _request; }
- (BOOL)shouldPerformDownload { return NO; }
- (NSEventModifierFlags)modifierFlags { return 0; }
- (NSInteger)buttonNumber { return 0; }

@end

#pragma mark - WKNavigationResponse

@implementation WKNavigationResponse {
    BOOL _forMainFrame;
    NSURLResponse *_response;
    BOOL _canShowMIMEType;
}

- (instancetype)_initWithResponse:(NSURLResponse *)response
                     forMainFrame:(BOOL)forMainFrame
                  canShowMIMEType:(BOOL)canShow {
    self = [super init];
    if (self) {
        _response = [response copy];
        _forMainFrame = forMainFrame;
        _canShowMIMEType = canShow;
    }
    return self;
}

- (BOOL)isForMainFrame { return _forMainFrame; }
- (NSURLResponse *)response { return _response; }
- (BOOL)canShowMIMEType { return _canShowMIMEType; }

@end

#pragma mark - WKWindowFeatures

@implementation WKWindowFeatures
@end

#pragma mark - WKContentWorld

@implementation WKContentWorld {
    NSString *_name;
}

- (instancetype)_initWithName:(nullable NSString *)name {
    self = [super init];
    if (self) {
        _name = [name copy];
    }
    return self;
}

+ (WKContentWorld *)pageWorld {
    static WKContentWorld *sPageWorld = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        sPageWorld = [[WKContentWorld alloc] _initWithName:nil];
    });
    return sPageWorld;
}

+ (WKContentWorld *)defaultClientWorld {
    static WKContentWorld *sClientWorld = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        sClientWorld = [[WKContentWorld alloc] _initWithName:@"__defaultClientWorld"];
    });
    return sClientWorld;
}

+ (WKContentWorld *)worldWithName:(NSString *)name {
    return [[WKContentWorld alloc] _initWithName:name];
}

- (NSString *)name { return _name; }

@end

#pragma mark - WKUserScript

@implementation WKUserScript {
    NSString *_source;
    WKUserScriptInjectionTime _injectionTime;
    BOOL _forMainFrameOnly;
    WKContentWorld *_contentWorld;
}

- (instancetype)initWithSource:(NSString *)source
                 injectionTime:(WKUserScriptInjectionTime)injectionTime
              forMainFrameOnly:(BOOL)forMainFrameOnly {
    return [self initWithSource:source
                  injectionTime:injectionTime
               forMainFrameOnly:forMainFrameOnly
                 inContentWorld:[WKContentWorld pageWorld]];
}

- (instancetype)initWithSource:(NSString *)source
                 injectionTime:(WKUserScriptInjectionTime)injectionTime
              forMainFrameOnly:(BOOL)forMainFrameOnly
                inContentWorld:(WKContentWorld *)contentWorld {
    self = [super init];
    if (self) {
        _source = [source copy] ?: @"";
        _injectionTime = injectionTime;
        _forMainFrameOnly = forMainFrameOnly;
        _contentWorld = contentWorld ?: [WKContentWorld pageWorld];
    }
    return self;
}

- (NSString *)source { return _source; }
- (WKUserScriptInjectionTime)injectionTime { return _injectionTime; }
- (BOOL)isForMainFrameOnly { return _forMainFrameOnly; }

- (id)copyWithZone:(NSZone *)zone {
    return [[WKUserScript allocWithZone:zone] initWithSource:_source
                                               injectionTime:_injectionTime
                                            forMainFrameOnly:_forMainFrameOnly
                                              inContentWorld:_contentWorld];
}

@end

#pragma mark - WKScriptMessage

@implementation WKScriptMessage {
    id _body;
    __weak WKWebView *_webView;
    WKFrameInfo *_frameInfo;
    NSString *_name;
    WKContentWorld *_world;
}

- (instancetype)_initWithName:(NSString *)name
                         body:(id)body
                      webView:(WKWebView *)webView
                    frameInfo:(WKFrameInfo *)frameInfo
                        world:(WKContentWorld *)world {
    self = [super init];
    if (self) {
        _name = [name copy] ?: @"";
        _body = [body respondsToSelector:@selector(copyWithZone:)] ? [body copy] : body;
        _webView = webView;
        _frameInfo = [frameInfo copy];
        _world = world ?: [WKContentWorld pageWorld];
    }
    return self;
}

- (id)body { return _body; }
- (WKWebView *)webView { return _webView; }
- (WKFrameInfo *)frameInfo { return _frameInfo; }
- (NSString *)name { return _name; }
- (WKContentWorld *)world { return _world; }

@end

#pragma mark - WKUserContentController

@implementation WKUserContentController {
    NSMutableArray *_scripts;
    NSMutableDictionary *_handlers;
    NSMutableDictionary *_replyHandlers;
    NSMutableArray *_contentRuleLists;
    NSHashTable *_attachedBridges;
}

+ (BOOL)supportsSecureCoding { return YES; }

- (instancetype)init {
    self = [super init];
    if (self) {
        _scripts = [NSMutableArray array];
        _handlers = [NSMutableDictionary dictionary];
        _replyHandlers = [NSMutableDictionary dictionary];
        _contentRuleLists = [NSMutableArray array];
        _attachedBridges = [NSHashTable weakObjectsHashTable];
    }
    return self;
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    return [self init];
}

- (void)encodeWithCoder:(NSCoder *)coder {
}

- (NSArray *)userScripts {
    return [_scripts copy];
}

- (void)addUserScript:(WKUserScript *)userScript {
    if (userScript) {
        [_scripts addObject:userScript];
    }
}

- (void)removeAllUserScripts {
    [_scripts removeAllObjects];
}

- (void)addScriptMessageHandler:(id<WKScriptMessageHandler>)scriptMessageHandler
                   contentWorld:(WKContentWorld *)world
                           name:(NSString *)name {
    (void)world;
    if (scriptMessageHandler && name.length > 0) {
        _handlers[name] = scriptMessageHandler;
    }
}

- (void)addScriptMessageHandler:(id<WKScriptMessageHandler>)scriptMessageHandler
                           name:(NSString *)name {
    [self addScriptMessageHandler:scriptMessageHandler
                     contentWorld:[WKContentWorld pageWorld]
                             name:name];
}

- (void)addScriptMessageHandlerWithReply:(id<WKScriptMessageHandlerWithReply>)scriptMessageHandlerWithReply
                            contentWorld:(WKContentWorld *)world
                                    name:(NSString *)name {
    (void)world;
    if (scriptMessageHandlerWithReply && name.length > 0) {
        _replyHandlers[name] = scriptMessageHandlerWithReply;
    }
}

- (void)removeScriptMessageHandlerForName:(NSString *)name
                             contentWorld:(WKContentWorld *)contentWorld {
    (void)contentWorld;
    if (name.length > 0) {
        [_handlers removeObjectForKey:name];
        [_replyHandlers removeObjectForKey:name];
    }
}

- (void)removeScriptMessageHandlerForName:(NSString *)name {
    [self removeScriptMessageHandlerForName:name contentWorld:[WKContentWorld pageWorld]];
}

- (void)removeAllScriptMessageHandlersFromContentWorld:(WKContentWorld *)contentWorld {
    (void)contentWorld;
    [_handlers removeAllObjects];
    [_replyHandlers removeAllObjects];
}

- (void)removeAllScriptMessageHandlers {
    [_handlers removeAllObjects];
    [_replyHandlers removeAllObjects];
}

- (void)addContentRuleList:(WKContentRuleList *)contentRuleList {
    if (!contentRuleList) return;
    if (![_contentRuleLists containsObject:contentRuleList]) {
        [_contentRuleLists addObject:contentRuleList];
    }
    WKWPEContentFilterBridge *fb = [contentRuleList _filterBridge];
    if (fb) {
        for (WKWPEBridge *bridge in [_attachedBridges allObjects]) {
            [bridge addContentFilter:fb];
        }
    }
}

- (void)removeContentRuleList:(WKContentRuleList *)contentRuleList {
    if (!contentRuleList) return;
    [_contentRuleLists removeObject:contentRuleList];
    WKWPEContentFilterBridge *fb = [contentRuleList _filterBridge];
    if (fb) {
        for (WKWPEBridge *bridge in [_attachedBridges allObjects]) {
            [bridge removeContentFilter:fb];
        }
    }
}

- (void)removeAllContentRuleLists {
    [_contentRuleLists removeAllObjects];
    for (WKWPEBridge *bridge in [_attachedBridges allObjects]) {
        [bridge removeAllContentFilters];
    }
}

- (NSDictionary *)_allMessageHandlers {
    return [_handlers copy];
}

- (id<WKScriptMessageHandler>)_messageHandlerForName:(NSString *)name {
    return name ? _handlers[name] : nil;
}

- (NSDictionary *)_allReplyMessageHandlers {
    return [_replyHandlers copy];
}

- (id<WKScriptMessageHandlerWithReply>)_replyMessageHandlerForName:(NSString *)name {
    return name ? _replyHandlers[name] : nil;
}

- (NSArray *)_allContentRuleLists {
    return [_contentRuleLists copy];
}

- (void)_attachWPEBridge:(WKWPEBridge *)bridge {
    if (bridge) {
        [_attachedBridges addObject:bridge];
    }
}

- (void)_detachWPEBridge:(WKWPEBridge *)bridge {
    if (bridge) {
        [_attachedBridges removeObject:bridge];
    }
}

@end

#pragma mark - WKPreferences

@implementation WKPreferences {
    BOOL _javaScriptEnabled;
    BOOL _javaEnabled;
    BOOL _plugInsEnabled;
}

+ (BOOL)supportsSecureCoding { return YES; }

- (instancetype)init {
    self = [super init];
    if (self) {
        _minimumFontSize = 0.0;
        _javaScriptCanOpenWindowsAutomatically = NO;
        _fraudulentWebsiteWarningEnabled = YES;
        _shouldPrintBackgrounds = NO;
        _tabFocusesLinks = NO;
        _textInteractionEnabled = YES;
        _siteSpecificQuirksModeEnabled = YES;
        _elementFullscreenEnabled = NO;
        _javaScriptEnabled = YES;
        _javaEnabled = NO;
        _plugInsEnabled = NO;
    }
    return self;
}

- (BOOL)javaScriptEnabled { return _javaScriptEnabled; }
- (void)setJavaScriptEnabled:(BOOL)v { _javaScriptEnabled = v; }
- (BOOL)javaEnabled { return _javaEnabled; }
- (void)setJavaEnabled:(BOOL)v { _javaEnabled = v; }
- (BOOL)plugInsEnabled { return _plugInsEnabled; }
- (void)setPlugInsEnabled:(BOOL)v { _plugInsEnabled = v; }

- (instancetype)initWithCoder:(NSCoder *)coder { return [self init]; }
- (void)encodeWithCoder:(NSCoder *)coder {}

@end

#pragma mark - WKWebpagePreferences

@implementation WKWebpagePreferences

- (instancetype)init {
    self = [super init];
    if (self) {
        _preferredContentMode = WKContentModeRecommended;
        _allowsContentJavaScript = YES;
        _lockdownModeEnabled = NO;
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone {
    WKWebpagePreferences *copy = [[WKWebpagePreferences allocWithZone:zone] init];
    copy.preferredContentMode = self.preferredContentMode;
    copy.allowsContentJavaScript = self.allowsContentJavaScript;
    copy.lockdownModeEnabled = self.lockdownModeEnabled;
    return copy;
}

@end

#pragma mark - WKHTTPCookieStore

@implementation WKHTTPCookieStore {
    __weak WKWPEDataStoreBridge *_bridge;
    NSHashTable *_observers;
    WKCookiePolicy _policy;
}

- (instancetype)_initWithDataStoreBridge:(WKWPEDataStoreBridge *)bridge {
    self = [super init];
    if (self) {
        _bridge = bridge;
        _observers = [NSHashTable weakObjectsHashTable];
        _policy = WKCookiePolicyAllow;
    }
    return self;
}

- (void)_notifyObservers {
    for (id<WKHTTPCookieStoreObserver> obs in [_observers allObjects]) {
        if ([obs respondsToSelector:@selector(cookiesDidChangeInCookieStore:)]) {
            [obs cookiesDidChangeInCookieStore:self];
        }
    }
}

- (void)getAllCookies:(void (^)(NSArray *))completionHandler {
    if (!completionHandler) return;
    WKWPEDataStoreBridge *b = _bridge;
    if (b) {
        [b getAllCookies:completionHandler];
    } else {
        WKDispatchMain(^{ completionHandler(@[]); });
    }
}

- (void)setCookie:(NSHTTPCookie *)cookie completionHandler:(void (^)(void))completionHandler {
    WKWPEDataStoreBridge *b = _bridge;
    if (b && cookie) {
        __weak WKHTTPCookieStore *weakSelf = self;
        [b setCookie:cookie completionHandler:^{
            [weakSelf _notifyObservers];
            if (completionHandler) {
                completionHandler();
            }
        }];
        return;
    }
    if (completionHandler) {
        WKDispatchMain(^{ completionHandler(); });
    }
}

- (void)deleteCookie:(NSHTTPCookie *)cookie completionHandler:(void (^)(void))completionHandler {
    WKWPEDataStoreBridge *b = _bridge;
    if (b && cookie) {
        __weak WKHTTPCookieStore *weakSelf = self;
        [b deleteCookie:cookie completionHandler:^{
            [weakSelf _notifyObservers];
            if (completionHandler) {
                completionHandler();
            }
        }];
        return;
    }
    if (completionHandler) {
        WKDispatchMain(^{ completionHandler(); });
    }
}

- (void)addObserver:(id<WKHTTPCookieStoreObserver>)observer {
    if (observer) [_observers addObject:observer];
}

- (void)removeObserver:(id<WKHTTPCookieStoreObserver>)observer {
    if (observer) [_observers removeObject:observer];
}

- (void)setCookiePolicy:(WKCookiePolicy)policy completionHandler:(void (^)(void))completionHandler {
    _policy = policy;
    WKWPEDataStoreBridge *b = _bridge;
    if (b) {
        [b setCookiePolicy:policy completionHandler:completionHandler];
    } else if (completionHandler) {
        WKDispatchMain(^{ completionHandler(); });
    }
}

- (void)getCookiePolicy:(void (^)(WKCookiePolicy))completionHandler {
    WKCookiePolicy p = _policy;
    if (completionHandler) {
        WKDispatchMain(^{ completionHandler(p); });
    }
}

@end

#pragma mark - WKWebsiteDataRecord & WKWebsiteDataStore

@implementation WKWebsiteDataRecord
@end

@implementation WKWebsiteDataStore {
    BOOL _persistent;
    WKWPEDataStoreBridge *_bridge;
    WKHTTPCookieStore *_cookieStore;
    NSUUID *_identifier;
}

+ (BOOL)supportsSecureCoding { return YES; }

- (instancetype)_initPersistent:(BOOL)persistent {
    self = [super init];
    if (self) {
        _persistent = persistent;
        _bridge = [[WKWPEDataStoreBridge alloc] initPersistent:persistent];
        _cookieStore = [[WKHTTPCookieStore alloc] _initWithDataStoreBridge:_bridge];
    }
    return self;
}

- (WKWPEDataStoreBridge *)_wpeDataStoreBridge {
    return _bridge;
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    return [self _initPersistent:YES];
}

- (void)encodeWithCoder:(NSCoder *)coder {}

+ (WKWebsiteDataStore *)defaultDataStore {
    static WKWebsiteDataStore *sDefault = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        sDefault = [[WKWebsiteDataStore alloc] _initPersistent:YES];
    });
    return sDefault;
}

+ (WKWebsiteDataStore *)nonPersistentDataStore {
    return [[WKWebsiteDataStore alloc] _initPersistent:NO];
}

- (BOOL)isPersistent { return _persistent; }
- (WKHTTPCookieStore *)httpCookieStore { return _cookieStore; }
- (NSUUID *)identifier { return _identifier; }

+ (NSSet *)allWebsiteDataTypes {
    return [NSSet setWithObjects:
        WKWebsiteDataTypeDiskCache,
        WKWebsiteDataTypeMemoryCache,
        WKWebsiteDataTypeOfflineWebApplicationCache,
        WKWebsiteDataTypeCookies,
        WKWebsiteDataTypeSessionStorage,
        WKWebsiteDataTypeLocalStorage,
        WKWebsiteDataTypeWebSQLDatabases,
        WKWebsiteDataTypeIndexedDBDatabases,
        nil];
}

- (void)fetchDataRecordsOfTypes:(NSSet *)dataTypes
              completionHandler:(void (^)(NSArray *))completionHandler {
    (void)dataTypes;
    if (completionHandler) {
        WKDispatchMain(^{ completionHandler(@[]); });
    }
}

- (void)removeDataOfTypes:(NSSet *)dataTypes
           forDataRecords:(NSArray *)dataRecords
        completionHandler:(void (^)(void))completionHandler {
    (void)dataRecords;
    [_bridge removeDataOfTypes:dataTypes modifiedSince:[NSDate distantPast] completionHandler:completionHandler];
}

- (void)removeDataOfTypes:(NSSet *)dataTypes
            modifiedSince:(NSDate *)date
        completionHandler:(void (^)(void))completionHandler {
    [_bridge removeDataOfTypes:dataTypes modifiedSince:date completionHandler:completionHandler];
}

@end

#pragma mark - WKBackForwardListItem & WKBackForwardList

@implementation WKBackForwardListItem {
    NSURL *_URL;
    NSURL *_initialURL;
    NSString *_title;
    NSString *_cachedHTML;
    NSURL *_cachedBaseURL;
}

- (NSString *)_title { return _title; }
- (void)set_title:(NSString *)t { _title = [t copy]; }
- (NSString *)_cachedHTML { return _cachedHTML; }
- (void)set_cachedHTML:(NSString *)h { _cachedHTML = [h copy]; }
- (NSURL *)_cachedBaseURL { return _cachedBaseURL; }
- (void)set_cachedBaseURL:(NSURL *)u { _cachedBaseURL = [u copy]; }

- (instancetype)_initWithURL:(NSURL *)url
                  initialURL:(NSURL *)initialURL
                       title:(NSString *)title
                        html:(NSString *)html
                     baseURL:(NSURL *)baseURL {
    self = [super init];
    if (self) {
        _URL = [url copy];
        _initialURL = [initialURL copy] ?: [url copy];
        _title = [title copy];
        _cachedHTML = [html copy];
        _cachedBaseURL = [baseURL copy];
    }
    return self;
}

- (NSURL *)URL { return _URL; }
- (NSURL *)initialURL { return _initialURL; }
- (NSString *)title { return _title; }

@end

@implementation WKBackForwardList {
    NSMutableArray *_items;
    NSInteger _currentIndex;
}

- (instancetype)init {
    self = [super init];
    if (self) {
        _items = [NSMutableArray array];
        _currentIndex = -1;
    }
    return self;
}

- (WKBackForwardListItem *)currentItem {
    if (_currentIndex >= 0 && _currentIndex < (NSInteger)_items.count) {
        return _items[(NSUInteger)_currentIndex];
    }
    return nil;
}

- (WKBackForwardListItem *)backItem {
    if (_currentIndex > 0 && _currentIndex - 1 < (NSInteger)_items.count) {
        return _items[(NSUInteger)(_currentIndex - 1)];
    }
    return nil;
}

- (WKBackForwardListItem *)forwardItem {
    if (_currentIndex >= 0 && _currentIndex + 1 < (NSInteger)_items.count) {
        return _items[(NSUInteger)(_currentIndex + 1)];
    }
    return nil;
}

- (WKBackForwardListItem *)itemAtIndex:(NSInteger)index {
    NSInteger target = _currentIndex + index;
    if (_currentIndex < 0 || target < 0 || target >= (NSInteger)_items.count) {
        return nil;
    }
    return _items[(NSUInteger)target];
}

- (NSArray *)backList {
    if (_currentIndex <= 0) return @[];
    return [_items subarrayWithRange:NSMakeRange(0, (NSUInteger)_currentIndex)];
}

- (NSArray *)forwardList {
    if (_currentIndex < 0 || _currentIndex + 1 >= (NSInteger)_items.count) return @[];
    NSUInteger start = (NSUInteger)(_currentIndex + 1);
    return [_items subarrayWithRange:NSMakeRange(start, _items.count - start)];
}

- (void)_pushItem:(WKBackForwardListItem *)item {
    if (!item) return;
    if (_currentIndex >= 0 && _currentIndex + 1 < (NSInteger)_items.count) {
        NSUInteger start = (NSUInteger)(_currentIndex + 1);
        [_items removeObjectsInRange:NSMakeRange(start, _items.count - start)];
    }
    [_items addObject:item];
    _currentIndex = (NSInteger)_items.count - 1;
}

- (BOOL)_goToItem:(WKBackForwardListItem *)item {
    NSUInteger idx = [_items indexOfObjectIdenticalTo:item];
    if (idx == NSNotFound) return NO;
    _currentIndex = (NSInteger)idx;
    return YES;
}

- (void)_updateCurrentTitle:(NSString *)title {
    WKBackForwardListItem *cur = self.currentItem;
    if (cur) {
        cur._title = title;
    }
}

- (void)_replaceWithBackItems:(NSArray *)backItems
                  currentItem:(WKBackForwardListItem *)currentItem
                 forwardItems:(NSArray *)forwardItems {
    [_items removeAllObjects];
    if (backItems.count > 0) {
        [_items addObjectsFromArray:backItems];
    }
    if (currentItem) {
        _currentIndex = (NSInteger)_items.count;
        [_items addObject:currentItem];
    } else {
        _currentIndex = -1;
    }
    if (forwardItems.count > 0) {
        [_items addObjectsFromArray:forwardItems];
    }
}

- (NSInteger)_offsetForItem:(WKBackForwardListItem *)item {
    if (!item || _currentIndex < 0) return NSNotFound;
    NSUInteger idx = [_items indexOfObjectIdenticalTo:item];
    if (idx == NSNotFound) {
        for (NSUInteger i = 0; i < _items.count; i++) {
            WKBackForwardListItem *cand = _items[i];
            if ([cand.URL isEqual:item.URL]) {
                idx = i;
                break;
            }
        }
    }
    if (idx == NSNotFound) return NSNotFound;
    return (NSInteger)idx - _currentIndex;
}

- (BOOL)_canGoBack {
    return _currentIndex > 0;
}

- (BOOL)_canGoForward {
    return _currentIndex >= 0 && (_currentIndex + 1) < (NSInteger)_items.count;
}

@end

#pragma mark - WKSnapshotConfiguration

@implementation WKSnapshotConfiguration

- (instancetype)init {
    self = [super init];
    if (self) {
        _rect = CGRectNull;
        _snapshotWidth = nil;
        _afterScreenUpdates = YES;
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone {
    WKSnapshotConfiguration *copy = [[WKSnapshotConfiguration allocWithZone:zone] init];
    copy.rect = self.rect;
    copy.snapshotWidth = self.snapshotWidth;
    copy.afterScreenUpdates = self.afterScreenUpdates;
    return copy;
}

@end

#pragma mark - WKFindConfiguration, WKFindResult & WKPDFConfiguration

@implementation WKFindConfiguration

- (instancetype)init {
    self = [super init];
    if (self) {
        _backwards = NO;
        _caseSensitive = NO;
        _wraps = YES;
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone {
    WKFindConfiguration *copy = [[WKFindConfiguration allocWithZone:zone] init];
    copy.backwards = self.backwards;
    copy.caseSensitive = self.caseSensitive;
    copy.wraps = self.wraps;
    return copy;
}

@end

@implementation WKFindResult {
    BOOL _matchFound;
    NSUInteger _matchCount;
}

- (instancetype)_initWithMatchFound:(BOOL)matchFound matchCount:(NSUInteger)matchCount {
    self = [super init];
    if (self) {
        _matchFound = matchFound;
        _matchCount = matchCount;
    }
    return self;
}

- (BOOL)matchFound { return _matchFound; }
- (NSUInteger)matchCount { return _matchCount; }

@end

@implementation WKPDFConfiguration

- (instancetype)init {
    self = [super init];
    if (self) {
        _rect = CGRectNull;
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone {
    WKPDFConfiguration *copy = [[WKPDFConfiguration allocWithZone:zone] init];
    copy.rect = self.rect;
    return copy;
}

@end

#pragma mark - WKProcessPool & WKWebViewConfiguration

@implementation WKProcessPool
+ (BOOL)supportsSecureCoding { return YES; }
- (instancetype)initWithCoder:(NSCoder *)coder { return [self init]; }
- (void)encodeWithCoder:(NSCoder *)coder {}
@end

@implementation WKWebViewConfiguration {
    NSMutableDictionary *_schemeHandlers;
    WKWebpagePreferences *_defaultWebpagePreferences;
}

+ (BOOL)supportsSecureCoding { return YES; }

- (instancetype)init {
    self = [super init];
    if (self) {
        _processPool = [[WKProcessPool alloc] init];
        _preferences = [[WKPreferences alloc] init];
        _userContentController = [[WKUserContentController alloc] init];
        _websiteDataStore = [WKWebsiteDataStore defaultDataStore];
        _defaultWebpagePreferences = [[WKWebpagePreferences alloc] init];
        _schemeHandlers = [NSMutableDictionary dictionary];
        _mediaTypesRequiringUserActionForPlayback = WKAudiovisualMediaTypeNone;
        _userInterfaceDirectionPolicy = WKUserInterfaceDirectionPolicyContent;
    }
    return self;
}

- (instancetype)initWithCoder:(NSCoder *)coder { return [self init]; }
- (void)encodeWithCoder:(NSCoder *)coder {}

- (WKWebpagePreferences *)defaultWebpagePreferences {
    if (!_defaultWebpagePreferences) {
        _defaultWebpagePreferences = [[WKWebpagePreferences alloc] init];
    }
    return _defaultWebpagePreferences;
}

- (void)setDefaultWebpagePreferences:(WKWebpagePreferences *)prefs {
    _defaultWebpagePreferences = prefs ? [prefs copy] : [[WKWebpagePreferences alloc] init];
}

- (void)setURLSchemeHandler:(id<WKURLSchemeHandler>)urlSchemeHandler
               forURLScheme:(NSString *)urlScheme {
    if (!urlScheme.length) return;
    NSString *key = [urlScheme lowercaseString];
    if (urlSchemeHandler) {
        _schemeHandlers[key] = urlSchemeHandler;
    } else {
        [_schemeHandlers removeObjectForKey:key];
    }
}

- (id<WKURLSchemeHandler>)urlSchemeHandlerForURLScheme:(NSString *)urlScheme {
    if (!urlScheme.length) return nil;
    return _schemeHandlers[[urlScheme lowercaseString]];
}

- (NSDictionary *)_schemeHandlers {
    return [_schemeHandlers copy];
}

- (id)copyWithZone:(NSZone *)zone {
    WKWebViewConfiguration *copy = [[WKWebViewConfiguration allocWithZone:zone] init];
    copy.processPool = self.processPool;
    copy.preferences = self.preferences;
    copy.userContentController = self.userContentController;
    copy.websiteDataStore = self.websiteDataStore;
    copy.suppressesIncrementalRendering = self.suppressesIncrementalRendering;
    copy.applicationNameForUserAgent = self.applicationNameForUserAgent;
    copy.allowsAirPlayForMediaPlayback = self.allowsAirPlayForMediaPlayback;
    copy.upgradeKnownHostsToHTTPS = self.upgradeKnownHostsToHTTPS;
    copy.mediaTypesRequiringUserActionForPlayback = self.mediaTypesRequiringUserActionForPlayback;
    copy.defaultWebpagePreferences = self.defaultWebpagePreferences;
    copy.limitsNavigationsToAppBoundDomains = self.limitsNavigationsToAppBoundDomains;
    copy.userInterfaceDirectionPolicy = self.userInterfaceDirectionPolicy;
    for (NSString *scheme in _schemeHandlers) {
        [copy setURLSchemeHandler:_schemeHandlers[scheme] forURLScheme:scheme];
    }
    return copy;
}

@end

#pragma mark - WKURLSchemeTaskImpl

@implementation WKURLSchemeTaskImpl

- (instancetype)initWithRequest:(NSURLRequest *)request {
    self = [super init];
    if (self) {
        _request = [request copy];
        _receivedData = [NSMutableData data];
    }
    return self;
}

- (void)didReceiveResponse:(NSURLResponse *)response {
    if (_stopped || _finished) return;
    _receivedResponse = [response copy];
}

- (void)didReceiveData:(NSData *)data {
    if (_stopped || _finished || !data) return;
    [_receivedData appendData:data];
}

- (void)didFinish {
    if (_stopped || _finished) return;
    _finished = YES;
    void (^cb)(NSURLResponse *, NSData *, NSError *) = _onComplete;
    _onComplete = nil;
    if (cb) {
        cb(_receivedResponse, [_receivedData copy], nil);
    }
}

- (void)didFailWithError:(NSError *)error {
    if (_stopped || _finished) return;
    _finished = YES;
    void (^cb)(NSURLResponse *, NSData *, NSError *) = _onComplete;
    _onComplete = nil;
    if (cb) {
        cb(_receivedResponse, nil, error ?: [NSError errorWithDomain:WKErrorDomain code:WKErrorUnknown userInfo:nil]);
    }
}

@end
