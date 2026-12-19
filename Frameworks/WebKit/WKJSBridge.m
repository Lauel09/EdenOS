/* SPDX-License-Identifier: MPL-2.0 */
#import "WKInternal.h"

#pragma mark - JSValue <-> Foundation Conversion

static id WKConvertJSValueToFoundation(JSValue *val, int depth) {
    if (!val || depth > 32) return nil;
    if (val.isUndefined) return nil;
    if (val.isNull) return [NSNull null];
    if (val.isBoolean) return @([val toBool]);
    if (val.isNumber) return @([val toDouble]);
    if (val.isString) return [val toString] ?: @"";
    if (val.isArray) {
        NSArray *raw = [val toArray];
        if (!raw) return @[];
        NSMutableArray *arr = [NSMutableArray arrayWithCapacity:raw.count];
        for (id item in raw) {
            if ([item isKindOfClass:[JSValue class]]) {
                id conv = WKConvertJSValueToFoundation(item, depth + 1);
                [arr addObject:conv ?: [NSNull null]];
            } else {
                [arr addObject:item ?: [NSNull null]];
            }
        }
        return arr;
    }
    if (val.isDate) {
        return [val toDate];
    }
    if (val.isObject) {
        NSDictionary *raw = [val toDictionary];
        if (raw) {
            NSMutableDictionary *dict = [NSMutableDictionary dictionaryWithCapacity:raw.count];
            for (id k in raw) {
                id v = raw[k];
                if ([v isKindOfClass:[JSValue class]]) {
                    id conv = WKConvertJSValueToFoundation(v, depth + 1);
                    if (conv) dict[k] = conv;
                } else if (v) {
                    dict[k] = v;
                }
            }
            return dict;
        }
    }
    return [val toObject];
}

static NSString *WKCamelToKebab(NSString *prop) {
    NSMutableString *out = [NSMutableString stringWithCapacity:prop.length + 4];
    for (NSUInteger i = 0; i < prop.length; i++) {
        unichar c = [prop characterAtIndex:i];
        if (c >= 'A' && c <= 'Z') {
            [out appendFormat:@"-%c", (char)(c + ('a' - 'A'))];
        } else {
            [out appendFormat:@"%C", c];
        }
    }
    return out;
}

#pragma mark - JS DOM Runtime Bootstrap

static NSString *const kWKDOMBootstrapJS =
@"(function() {\n"
"  var _cache = Object.create(null);\n"
"  var _listeners = Object.create(null);\n"
"  function _wrap(id) {\n"
"    if (!id || id <= 0) return null;\n"
"    if (_cache[id]) return _cache[id];\n"
"    var info = __edenDOM('nodeInfo', id);\n"
"    if (!info) return null;\n"
"    var obj = (info.nodeType === 3) ? new Text(id) : new Element(id);\n"
"    _cache[id] = obj;\n"
"    return obj;\n"
"  }\n"
"  function _wrapList(ids) {\n"
"    if (!ids) return [];\n"
"    var out = [];\n"
"    for (var i = 0; i < ids.length; i++) {\n"
"      var w = _wrap(ids[i]);\n"
"      if (w) out.push(w);\n"
"    }\n"
"    return out;\n"
"  }\n"
"  function Event(type, init) {\n"
"    this.type = String(type || '');\n"
"    this.bubbles = !!(init && init.bubbles);\n"
"    this.cancelable = !!(init && init.cancelable);\n"
"    this.defaultPrevented = false;\n"
"    this.target = null;\n"
"    this.currentTarget = null;\n"
"    this.detail = (init && init.detail !== undefined) ? init.detail : null;\n"
"  }\n"
"  Event.prototype.preventDefault = function() { this.defaultPrevented = true; };\n"
"  Event.prototype.stopPropagation = function() {};\n"
"  function CustomEvent(type, init) { Event.call(this, type, init); }\n"
"  CustomEvent.prototype = Object.create(Event.prototype);\n"
"  CustomEvent.prototype.constructor = CustomEvent;\n"
"\n"
"  function Node(id) { this.__id = id; }\n"
"  Object.defineProperties(Node.prototype, {\n"
"    nodeType: { get: function() { return __edenDOM('nodeType', this.__id); } },\n"
"    nodeName: { get: function() { return __edenDOM('tagName', this.__id); } },\n"
"    textContent: {\n"
"      get: function() { return __edenDOM('getText', this.__id); },\n"
"      set: function(v) { __edenDOM('setText', this.__id, String(v === null || v === undefined ? '' : v)); }\n"
"    },\n"
"    parentNode: { get: function() { return _wrap(__edenDOM('parentId', this.__id)); } },\n"
"    childNodes: { get: function() { return _wrapList(__edenDOM('childIds', this.__id)); } },\n"
"    firstChild: { get: function() { var a = this.childNodes; return a.length ? a[0] : null; } },\n"
"    lastChild: { get: function() { var a = this.childNodes; return a.length ? a[a.length - 1] : null; } }\n"
"  });\n"
"  Node.prototype.appendChild = function(child) {\n"
"    if (child && child.__id) __edenDOM('appendChild', this.__id, child.__id);\n"
"    return child;\n"
"  };\n"
"  Node.prototype.removeChild = function(child) {\n"
"    if (child && child.__id) __edenDOM('removeChild', this.__id, child.__id);\n"
"    return child;\n"
"  };\n"
"  Node.prototype.addEventListener = function(type, fn) {\n"
"    if (!fn) return;\n"
"    var key = this.__id + ':' + type;\n"
"    if (!_listeners[key]) _listeners[key] = [];\n"
"    _listeners[key].push(fn);\n"
"  };\n"
"  Node.prototype.removeEventListener = function(type, fn) {\n"
"    var key = this.__id + ':' + type;\n"
"    var arr = _listeners[key];\n"
"    if (!arr) return;\n"
"    var idx = arr.indexOf(fn);\n"
"    if (idx >= 0) arr.splice(idx, 1);\n"
"  };\n"
"  Node.prototype.dispatchEvent = function(ev) {\n"
"    if (!ev || !ev.type) return false;\n"
"    ev.target = this;\n"
"    ev.currentTarget = this;\n"
"    var key = this.__id + ':' + ev.type;\n"
"    var arr = _listeners[key];\n"
"    if (arr) {\n"
"      for (var i = 0; i < arr.length; i++) {\n"
"        if (typeof arr[i] === 'function') arr[i].call(this, ev);\n"
"      }\n"
"    }\n"
"    return !ev.defaultPrevented;\n"
"  };\n"
"\n"
"  function Text(id) { Node.call(this, id); }\n"
"  Text.prototype = Object.create(Node.prototype);\n"
"  Text.prototype.constructor = Text;\n"
"\n"
"  function Element(id) {\n"
"    Node.call(this, id);\n"
"    var selfId = id;\n"
"    this.style = new Proxy({}, {\n"
"      get: function(t, prop) {\n"
"        if (typeof prop !== 'string') return undefined;\n"
"        return __edenDOM('getStyle', selfId, prop) || '';\n"
"      },\n"
"      set: function(t, prop, val) {\n"
"        if (typeof prop === 'string') {\n"
"          __edenDOM('setStyle', selfId, prop, String(val === null || val === undefined ? '' : val));\n"
"        }\n"
"        return true;\n"
"      }\n"
"    });\n"
"  }\n"
"  Element.prototype = Object.create(Node.prototype);\n"
"  Element.prototype.constructor = Element;\n"
"  Object.defineProperties(Element.prototype, {\n"
"    tagName: { get: function() { return __edenDOM('tagName', this.__id); } },\n"
"    id: {\n"
"      get: function() { return __edenDOM('getAttr', this.__id, 'id') || ''; },\n"
"      set: function(v) { __edenDOM('setAttr', this.__id, 'id', String(v)); }\n"
"    },\n"
"    className: {\n"
"      get: function() { return __edenDOM('getAttr', this.__id, 'class') || ''; },\n"
"      set: function(v) { __edenDOM('setAttr', this.__id, 'class', String(v)); }\n"
"    },\n"
"    innerHTML: {\n"
"      get: function() { return __edenDOM('getInnerHTML', this.__id); },\n"
"      set: function(v) { __edenDOM('setInnerHTML', this.__id, String(v === null || v === undefined ? '' : v)); }\n"
"    },\n"
"    innerText: {\n"
"      get: function() { return __edenDOM('getText', this.__id); },\n"
"      set: function(v) { __edenDOM('setText', this.__id, String(v === null || v === undefined ? '' : v)); }\n"
"    },\n"
"    children: { get: function() { return _wrapList(__edenDOM('elemChildIds', this.__id)); } }\n"
"  });\n"
"  Element.prototype.getAttribute = function(k) { return __edenDOM('getAttr', this.__id, String(k)); };\n"
"  Element.prototype.setAttribute = function(k, v) { __edenDOM('setAttr', this.__id, String(k), String(v)); };\n"
"  Element.prototype.removeAttribute = function(k) { __edenDOM('removeAttr', this.__id, String(k)); };\n"
"  Element.prototype.hasAttribute = function(k) { return __edenDOM('getAttr', this.__id, String(k)) !== null; };\n"
"  Element.prototype.querySelector = function(sel) { return _wrap(__edenDOM('qs', this.__id, String(sel))); };\n"
"  Element.prototype.querySelectorAll = function(sel) { return _wrapList(__edenDOM('qsa', this.__id, String(sel))); };\n"
"  Element.prototype.getElementsByTagName = function(t) { return _wrapList(__edenDOM('byTag', this.__id, String(t))); };\n"
"  Element.prototype.getElementsByClassName = function(c) { return _wrapList(__edenDOM('byClass', this.__id, String(c))); };\n"
"\n"
"  var documentObj = {\n"
"    __id: 0,\n"
"    nodeType: 9,\n"
"    get title() { return __edenDOM('getTitle', 0); },\n"
"    set title(v) { __edenDOM('setTitle', 0, String(v === null || v === undefined ? '' : v)); },\n"
"    get URL() { return __edenDOM('getURL', 0); },\n"
"    get documentURI() { return __edenDOM('getURL', 0); },\n"
"    get readyState() { return __edenDOM('getReadyState', 0); },\n"
"    get documentElement() { return _wrap(__edenDOM('htmlId', 0)); },\n"
"    get head() { return _wrap(__edenDOM('headId', 0)); },\n"
"    get body() { return _wrap(__edenDOM('bodyId', 0)); },\n"
"    get location() { return locationObj; },\n"
"    getElementById: function(id) { return _wrap(__edenDOM('byId', 0, String(id))); },\n"
"    getElementsByTagName: function(t) { return _wrapList(__edenDOM('byTag', 0, String(t))); },\n"
"    getElementsByClassName: function(c) { return _wrapList(__edenDOM('byClass', 0, String(c))); },\n"
"    querySelector: function(sel) { return _wrap(__edenDOM('qs', 0, String(sel))); },\n"
"    querySelectorAll: function(sel) { return _wrapList(__edenDOM('qsa', 0, String(sel))); },\n"
"    createElement: function(tag) { return _wrap(__edenDOM('createElem', 0, String(tag))); },\n"
"    createTextNode: function(text) { return _wrap(__edenDOM('createText', 0, String(text === null || text === undefined ? '' : text))); },\n"
"    addEventListener: Node.prototype.addEventListener,\n"
"    removeEventListener: Node.prototype.removeEventListener,\n"
"    dispatchEvent: Node.prototype.dispatchEvent\n"
"  };\n"
"  var locationObj = {\n"
"    get href() { return __edenDOM('getURL', 0); },\n"
"    toString: function() { return __edenDOM('getURL', 0); }\n"
"  };\n"
"  var messageHandlersProxy = new Proxy({}, {\n"
"    get: function(target, name) {\n"
"      if (typeof name !== 'string') return undefined;\n"
"      if (!__edenHasHandler(name)) return undefined;\n"
"      return {\n"
"        postMessage: function(body) {\n"
"          __edenPostMessage(name, body);\n"
"        }\n"
"      };\n"
"    }\n"
"  });\n"
"  globalThis.window = globalThis;\n"
"  globalThis.self = globalThis;\n"
"  globalThis.document = documentObj;\n"
"  globalThis.location = locationObj;\n"
"  globalThis.Node = Node;\n"
"  globalThis.Element = Element;\n"
"  globalThis.HTMLElement = Element;\n"
"  globalThis.Text = Text;\n"
"  globalThis.Event = Event;\n"
"  globalThis.CustomEvent = CustomEvent;\n"
"  globalThis.navigator = { userAgent: 'Mozilla/5.0 (Macintosh; EdenOS) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.0 Safari/605.1.15' };\n"
"  globalThis.console = {\n"
"    log: function() {}, warn: function() {}, error: function() {}, info: function() {}\n"
"  };\n"
"  globalThis.webkit = { messageHandlers: messageHandlersProxy };\n"
"})();\n";

#pragma mark - WKJSPageContext

@implementation WKJSPageContext

- (instancetype)initWithWebView:(WKWebView *)webView
                       document:(WKDOMDocument *)document
          userContentController:(WKUserContentController *)ucc {
    self = [super init];
    if (self) {
        _webView = webView;
        _document = document;
        _userContentController = ucc;
        _jsContext = [[JSContext alloc] init];
    }
    return self;
}

- (void)installDOMAndMessageHandlers {
    __weak WKJSPageContext *weakSelf = self;

    [_jsContext.globalObject setValue:^id(NSString *op, NSInteger nodeId, id arg1, id arg2) {
        WKJSPageContext *strongSelf = weakSelf;
        if (!strongSelf) return nil;
        WKDOMDocument *doc = strongSelf.document;

        if ([op isEqualToString:@"getTitle"]) return doc.title ?: @"";
        if ([op isEqualToString:@"setTitle"]) {
            doc.title = [arg1 isKindOfClass:[NSString class]] ? arg1 : @"";
            return nil;
        }
        if ([op isEqualToString:@"getURL"]) return doc.urlString ?: @"about:blank";
        if ([op isEqualToString:@"getReadyState"]) return doc.readyState ?: @"complete";
        if ([op isEqualToString:@"htmlId"]) return @(doc.htmlNode.nodeId);
        if ([op isEqualToString:@"headId"]) return @(doc.headNode.nodeId);
        if ([op isEqualToString:@"bodyId"]) return @(doc.bodyNode.nodeId);

        if ([op isEqualToString:@"byId"]) {
            WKDOMNode *n = [doc getElementById:[arg1 isKindOfClass:[NSString class]] ? arg1 : @""];
            return n ? @(n.nodeId) : @(0);
        }
        if ([op isEqualToString:@"createElem"]) {
            WKDOMNode *n = [doc createElement:[arg1 isKindOfClass:[NSString class]] ? arg1 : @"div"];
            return @(n.nodeId);
        }
        if ([op isEqualToString:@"createText"]) {
            WKDOMNode *n = [doc createTextNode:[arg1 isKindOfClass:[NSString class]] ? arg1 : @""];
            return @(n.nodeId);
        }

        WKDOMNode *rootNode = (nodeId == 0) ? doc.rootNode : [doc nodeForId:nodeId];
        if ([op isEqualToString:@"byTag"]) {
            NSArray *list = [doc getElementsByTagName:[arg1 isKindOfClass:[NSString class]] ? arg1 : @"" root:rootNode];
            NSMutableArray *ids = [NSMutableArray arrayWithCapacity:list.count];
            for (WKDOMNode *n in list) [ids addObject:@(n.nodeId)];
            return ids;
        }
        if ([op isEqualToString:@"byClass"]) {
            NSArray *list = [doc getElementsByClassName:[arg1 isKindOfClass:[NSString class]] ? arg1 : @"" root:rootNode];
            NSMutableArray *ids = [NSMutableArray arrayWithCapacity:list.count];
            for (WKDOMNode *n in list) [ids addObject:@(n.nodeId)];
            return ids;
        }
        if ([op isEqualToString:@"qs"]) {
            WKDOMNode *n = [doc querySelector:[arg1 isKindOfClass:[NSString class]] ? arg1 : @"" root:rootNode];
            return n ? @(n.nodeId) : @(0);
        }
        if ([op isEqualToString:@"qsa"]) {
            NSArray *list = [doc querySelectorAll:[arg1 isKindOfClass:[NSString class]] ? arg1 : @"" root:rootNode];
            NSMutableArray *ids = [NSMutableArray arrayWithCapacity:list.count];
            for (WKDOMNode *n in list) [ids addObject:@(n.nodeId)];
            return ids;
        }

        WKDOMNode *node = [doc nodeForId:nodeId];
        if (!node) return nil;

        if ([op isEqualToString:@"nodeInfo"]) {
            return @{ @"nodeType": @(node.nodeType), @"tagName": [node.tagName uppercaseString] };
        }
        if ([op isEqualToString:@"nodeType"]) return @(node.nodeType);
        if ([op isEqualToString:@"tagName"]) {
            return (node.nodeType == WKDOMNodeTypeElement) ? [node.tagName uppercaseString] : node.tagName;
        }
        if ([op isEqualToString:@"parentId"]) {
            return (node.parent && node.parent.nodeType != WKDOMNodeTypeDocument) ? @(node.parent.nodeId) : @(0);
        }
        if ([op isEqualToString:@"childIds"]) {
            NSMutableArray *ids = [NSMutableArray arrayWithCapacity:node.children.count];
            for (WKDOMNode *ch in node.children) {
                [doc registerNode:ch];
                [ids addObject:@(ch.nodeId)];
            }
            return ids;
        }
        if ([op isEqualToString:@"elemChildIds"]) {
            NSArray *kids = [node elementChildren];
            NSMutableArray *ids = [NSMutableArray arrayWithCapacity:kids.count];
            for (WKDOMNode *ch in kids) {
                [doc registerNode:ch];
                [ids addObject:@(ch.nodeId)];
            }
            return ids;
        }
        if ([op isEqualToString:@"getText"]) return [node textContent];
        if ([op isEqualToString:@"setText"]) {
            [node setTextContent:[arg1 isKindOfClass:[NSString class]] ? arg1 : @""];
            for (WKDOMNode *ch in node.children) [doc registerNode:ch];
            doc.layoutDirty = YES;
            return nil;
        }
        if ([op isEqualToString:@"getInnerHTML"]) return [node innerHTML];
        if ([op isEqualToString:@"setInnerHTML"]) {
            [node setInnerHTML:[arg1 isKindOfClass:[NSString class]] ? arg1 : @""];
            /* Register any newly parsed children */
            NSMutableArray *q = [NSMutableArray arrayWithArray:node.children];
            while (q.count > 0) {
                WKDOMNode *cur = q.firstObject;
                [q removeObjectAtIndex:0];
                [doc registerNode:cur];
                [q addObjectsFromArray:cur.children];
            }
            [doc rebuildStyleRules];
            [doc resolveStyles];
            doc.layoutDirty = YES;
            return nil;
        }
        if ([op isEqualToString:@"getAttr"]) {
            NSString *val = [node attributeForName:[arg1 isKindOfClass:[NSString class]] ? arg1 : @""];
            return val ?: [NSNull null];
        }
        if ([op isEqualToString:@"setAttr"]) {
            NSString *k = [arg1 isKindOfClass:[NSString class]] ? arg1 : @"";
            NSString *v = [arg2 isKindOfClass:[NSString class]] ? arg2 : @"";
            [node setAttribute:k value:v];
            [doc resolveStyles];
            doc.layoutDirty = YES;
            return nil;
        }
        if ([op isEqualToString:@"removeAttr"]) {
            [node removeAttribute:[arg1 isKindOfClass:[NSString class]] ? arg1 : @""];
            [doc resolveStyles];
            doc.layoutDirty = YES;
            return nil;
        }
        if ([op isEqualToString:@"appendChild"]) {
            NSInteger childId = [arg1 respondsToSelector:@selector(integerValue)] ? [arg1 integerValue] : 0;
            WKDOMNode *child = [doc nodeForId:childId];
            if (child) {
                [node appendChild:child];
                [doc resolveStyles];
                doc.layoutDirty = YES;
            }
            return nil;
        }
        if ([op isEqualToString:@"removeChild"]) {
            NSInteger childId = [arg1 respondsToSelector:@selector(integerValue)] ? [arg1 integerValue] : 0;
            WKDOMNode *child = [doc nodeForId:childId];
            if (child) {
                [node removeChild:child];
                doc.layoutDirty = YES;
            }
            return nil;
        }
        if ([op isEqualToString:@"getStyle"]) {
            NSString *k = WKCamelToKebab([arg1 isKindOfClass:[NSString class]] ? arg1 : @"");
            return node.inlineStyles[k] ?: @"";
        }
        if ([op isEqualToString:@"setStyle"]) {
            NSString *k = WKCamelToKebab([arg1 isKindOfClass:[NSString class]] ? arg1 : @"");
            NSString *v = [arg2 isKindOfClass:[NSString class]] ? arg2 : @"";
            if (v.length > 0) node.inlineStyles[k] = v;
            else [node.inlineStyles removeObjectForKey:k];
            [doc resolveStyles];
            doc.layoutDirty = YES;
            return nil;
        }
        return nil;
    } forProperty:@"__edenDOM"];

    [_jsContext.globalObject setValue:^BOOL(NSString *name) {
        WKJSPageContext *strongSelf = weakSelf;
        if (!strongSelf || !name.length) return NO;
        return [strongSelf.userContentController _messageHandlerForName:name] != nil;
    } forProperty:@"__edenHasHandler"];

    [_jsContext.globalObject setValue:^(NSString *name, JSValue *jsBody) {
        WKJSPageContext *strongSelf = weakSelf;
        if (!strongSelf || !name.length) return;
        id<WKScriptMessageHandler> handler = [strongSelf.userContentController _messageHandlerForName:name];
        if (!handler) return;

        id body = WKConvertJSValueToFoundation(jsBody, 0);
        if (!body) body = [NSNull null];

        WKWebView *wv = strongSelf.webView;
        NSURL *curURL = [NSURL URLWithString:strongSelf.document.urlString ?: @"about:blank"];
        NSURLRequest *req = [NSURLRequest requestWithURL:curURL ?: [NSURL URLWithString:@"about:blank"]];
        WKFrameInfo *fi = [[WKFrameInfo alloc] _initWithRequest:req mainFrame:YES webView:wv];
        WKScriptMessage *msg = [[WKScriptMessage alloc] _initWithName:name
                                                                 body:body
                                                              webView:wv
                                                            frameInfo:fi
                                                                world:[WKContentWorld pageWorld]];
        WKUserContentController *ucc = strongSelf.userContentController;
        if ([NSThread isMainThread]) {
            [handler userContentController:ucc didReceiveScriptMessage:msg];
        } else {
            WKDispatchMain(^{
                [handler userContentController:ucc didReceiveScriptMessage:msg];
            });
        }
    } forProperty:@"__edenPostMessage"];

    [_jsContext evaluateScript:kWKDOMBootstrapJS];
}

- (void)runUserScriptsForInjectionTime:(WKUserScriptInjectionTime)injectionTime {
    for (WKUserScript *us in _userContentController.userScripts) {
        if (us.injectionTime == injectionTime && us.source.length > 0) {
            _jsContext.exception = nil;
            [_jsContext evaluateScript:us.source];
        }
    }
}

- (void)executeDocumentScripts {
    NSArray *scripts = [_document collectScriptSources];
    for (NSString *src in scripts) {
        _jsContext.exception = nil;
        [_jsContext evaluateScript:src];
    }
}

- (id)evaluateScript:(NSString *)script error:(NSError **)outError {
    if (!script) {
        if (outError) *outError = nil;
        return nil;
    }
    _jsContext.exception = nil;
    JSValue *result = [_jsContext evaluateScript:script];
    JSValue *exc = _jsContext.exception;
    if (exc && !exc.isUndefined && !exc.isNull) {
        NSString *msg = [exc toString] ?: @"JavaScript exception occurred";
        _jsContext.exception = nil;
        if (outError) {
            *outError = [NSError errorWithDomain:WKErrorDomain
                                            code:WKErrorJavaScriptExceptionOccurred
                                        userInfo:@{
                                            NSLocalizedDescriptionKey: @"A JavaScript exception occurred",
                                            @"WKJavaScriptExceptionMessage": msg,
                                        }];
        }
        return nil;
    }
    if (outError) *outError = nil;
    return WKConvertJSValueToFoundation(result, 0);
}

@end
