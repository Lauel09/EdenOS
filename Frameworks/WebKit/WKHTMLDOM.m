/* SPDX-License-Identifier: MPL-2.0 */
#import "WKInternal.h"
#import <ctype.h>

#pragma mark - HTML Entity Decoding

static NSString *WKDecodeHTMLEntities(NSString *input) {
    if (!input || [input rangeOfString:@"&"].location == NSNotFound) {
        return input ?: @"";
    }
    NSMutableString *out = [NSMutableString stringWithCapacity:input.length];
    NSUInteger len = input.length;
    NSUInteger i = 0;
    while (i < len) {
        unichar c = [input characterAtIndex:i];
        if (c == '&') {
            NSUInteger rem = len - i - 1;
            NSRange semi = [input rangeOfString:@";" options:0 range:NSMakeRange(i + 1, rem < 12 ? rem : 12)];
            if (semi.location != NSNotFound) {
                NSString *ent = [input substringWithRange:NSMakeRange(i + 1, semi.location - i - 1)];
                NSString *rep = nil;
                if ([ent isEqualToString:@"amp"]) rep = @"&";
                else if ([ent isEqualToString:@"lt"]) rep = @"<";
                else if ([ent isEqualToString:@"gt"]) rep = @">";
                else if ([ent isEqualToString:@"quot"]) rep = @"\"";
                else if ([ent isEqualToString:@"apos"] || [ent isEqualToString:@"#39"]) rep = @"'";
                else if ([ent isEqualToString:@"nbsp"]) rep = @" ";
                else if ([ent isEqualToString:@"mdash"]) rep = @"\u2014";
                else if ([ent isEqualToString:@"ndash"]) rep = @"\u2013";
                else if ([ent isEqualToString:@"copy"]) rep = @"\u00A9";
                else if ([ent hasPrefix:@"#x"] || [ent hasPrefix:@"#X"]) {
                    unsigned int cp = 0;
                    NSScanner *sc = [NSScanner scannerWithString:[ent substringFromIndex:2]];
                    if ([sc scanHexInt:&cp] && cp > 0 && cp <= 0x10FFFF) {
                        if (cp <= 0xFFFF) {
                            unichar uc = (unichar)cp;
                            rep = [NSString stringWithCharacters:&uc length:1];
                        } else {
                            uint32_t v = cp - 0x10000;
                            unichar pair[2] = { (unichar)(0xD800 + (v >> 10)), (unichar)(0xDC00 + (v & 0x3FF)) };
                            rep = [NSString stringWithCharacters:pair length:2];
                        }
                    }
                } else if ([ent hasPrefix:@"#"]) {
                    int cp = [[ent substringFromIndex:1] intValue];
                    if (cp > 0 && cp <= 0x10FFFF) {
                        if (cp <= 0xFFFF) {
                            unichar uc = (unichar)cp;
                            rep = [NSString stringWithCharacters:&uc length:1];
                        } else {
                            uint32_t v = (uint32_t)cp - 0x10000;
                            unichar pair[2] = { (unichar)(0xD800 + (v >> 10)), (unichar)(0xDC00 + (v & 0x3FF)) };
                            rep = [NSString stringWithCharacters:pair length:2];
                        }
                    }
                }
                if (rep) {
                    [out appendString:rep];
                    i = semi.location + 1;
                    continue;
                }
            }
        }
        [out appendFormat:@"%C", c];
        i++;
    }
    return out;
}

static NSString *WKEscapeHTMLText(NSString *s) {
    if (!s.length) return @"";
    NSMutableString *m = [s mutableCopy];
    [m replaceOccurrencesOfString:@"&" withString:@"&amp;" options:0 range:NSMakeRange(0, m.length)];
    [m replaceOccurrencesOfString:@"<" withString:@"&lt;" options:0 range:NSMakeRange(0, m.length)];
    [m replaceOccurrencesOfString:@">" withString:@"&gt;" options:0 range:NSMakeRange(0, m.length)];
    return m;
}

static BOOL WKIsVoidTag(NSString *tag) {
    static NSSet *sVoid = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        sVoid = [NSSet setWithObjects:
            @"area", @"base", @"br", @"col", @"embed", @"hr", @"img", @"input",
            @"link", @"meta", @"param", @"source", @"track", @"wbr", nil];
    });
    return [sVoid containsObject:tag];
}

#pragma mark - CSS Color & Declaration Parsing

WKCSSColor WKParseCSSColor(NSString *rawValue) {
    WKCSSColor invalid = { 0, 0, 0, 0, NO };
    if (!rawValue) return invalid;
    NSString *val = [[rawValue stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]] lowercaseString];
    if (!val.length) return invalid;

    if ([val isEqualToString:@"transparent"]) {
        WKCSSColor c = { 0, 0, 0, 0, YES };
        return c;
    }

    if ([val hasPrefix:@"#"]) {
        NSString *hex = [val substringFromIndex:1];
        unsigned int r = 0, g = 0, b = 0, a = 255;
        if (hex.length == 3) {
            unsigned int v = 0;
            if ([[NSScanner scannerWithString:hex] scanHexInt:&v]) {
                r = ((v >> 8) & 0xF) * 17;
                g = ((v >> 4) & 0xF) * 17;
                b = (v & 0xF) * 17;
                WKCSSColor c = { r / 255.0, g / 255.0, b / 255.0, 1.0, YES };
                return c;
            }
        } else if (hex.length == 6) {
            unsigned int v = 0;
            if ([[NSScanner scannerWithString:hex] scanHexInt:&v]) {
                r = (v >> 16) & 0xFF;
                g = (v >> 8) & 0xFF;
                b = v & 0xFF;
                WKCSSColor c = { r / 255.0, g / 255.0, b / 255.0, 1.0, YES };
                return c;
            }
        } else if (hex.length == 8) {
            unsigned int v = 0;
            if ([[NSScanner scannerWithString:hex] scanHexInt:&v]) {
                r = (v >> 24) & 0xFF;
                g = (v >> 16) & 0xFF;
                b = (v >> 8) & 0xFF;
                a = v & 0xFF;
                WKCSSColor c = { r / 255.0, g / 255.0, b / 255.0, a / 255.0, YES };
                return c;
            }
        }
        return invalid;
    }

    if ([val hasPrefix:@"rgb("] || [val hasPrefix:@"rgba("]) {
        NSRange lp = [val rangeOfString:@"("];
        NSRange rp = [val rangeOfString:@")"];
        if (lp.location != NSNotFound && rp.location != NSNotFound && rp.location > lp.location) {
            NSString *inner = [val substringWithRange:NSMakeRange(lp.location + 1, rp.location - lp.location - 1)];
            NSArray *parts = [inner componentsSeparatedByString:@","];
            if (parts.count >= 3) {
                CGFloat r = [parts[0] doubleValue] / 255.0;
                CGFloat g = [parts[1] doubleValue] / 255.0;
                CGFloat b = [parts[2] doubleValue] / 255.0;
                CGFloat a = (parts.count >= 4) ? [parts[3] doubleValue] : 1.0;
                WKCSSColor c = {
                    fmax(0.0, fmin(1.0, r)),
                    fmax(0.0, fmin(1.0, g)),
                    fmax(0.0, fmin(1.0, b)),
                    fmax(0.0, fmin(1.0, a)),
                    YES
                };
                return c;
            }
        }
        return invalid;
    }

    static NSDictionary *sNamed = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        sNamed = @{
            @"black": @"#000000", @"white": @"#ffffff", @"red": @"#ff0000",
            @"green": @"#008000", @"lime": @"#00ff00", @"blue": @"#0000ff",
            @"yellow": @"#ffff00", @"cyan": @"#00ffff", @"aqua": @"#00ffff",
            @"magenta": @"#ff00ff", @"fuchsia": @"#ff00ff", @"silver": @"#c0c0c0",
            @"gray": @"#808080", @"grey": @"#808080", @"maroon": @"#800000",
            @"olive": @"#808000", @"purple": @"#800080", @"teal": @"#008080",
            @"navy": @"#000080", @"orange": @"#ffa500", @"coral": @"#ff7f50",
            @"crimson": @"#dc143c", @"gold": @"#ffd700", @"indigo": @"#4b0082",
            @"pink": @"#ffc0cb", @"tomato": @"#ff6347", @"steelblue": @"#4682b4",
            @"dodgerblue": @"#1e90ff", @"forestgreen": @"#228b22", @"slategray": @"#708090",
            @"lightgray": @"#d3d3d3", @"lightgrey": @"#d3d3d3", @"darkgray": @"#a9a9a9",
            @"darkblue": @"#00008b", @"darkgreen": @"#006400", @"darkred": @"#8b0000",
            @"rebeccapurple": @"#663399", @"midnightblue": @"#191970",
        };
    });
    NSString *mapped = sNamed[val];
    if (mapped) {
        return WKParseCSSColor(mapped);
    }
    return invalid;
}

NSDictionary *WKParseCSSDeclarations(NSString *cssText) {
    NSMutableDictionary *decls = [NSMutableDictionary dictionary];
    if (!cssText.length) return decls;
    NSArray *parts = [cssText componentsSeparatedByString:@";"];
    for (NSString *part in parts) {
        NSRange colon = [part rangeOfString:@":"];
        if (colon.location == NSNotFound) continue;
        NSString *prop = [[[part substringToIndex:colon.location]
            stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]] lowercaseString];
        NSString *val = [[part substringFromIndex:colon.location + 1]
            stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
        /* Strip trailing !important */
        NSRange imp = [val rangeOfString:@"!important" options:NSCaseInsensitiveSearch];
        if (imp.location != NSNotFound) {
            val = [[val substringToIndex:imp.location]
                stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
        }
        if (prop.length > 0 && val.length > 0) {
            decls[prop] = val;
        }
    }
    return decls;
}

static CGFloat WKParseCSSLength(NSString *raw, CGFloat fallback) {
    if (!raw.length) return fallback;
    NSString *s = [[raw stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]] lowercaseString];
    if ([s isEqualToString:@"auto"]) return -1.0;
    double v = [s doubleValue];
    if ([s hasSuffix:@"em"] || [s hasSuffix:@"rem"]) {
        return (CGFloat)(v * 16.0);
    }
    if ([s hasSuffix:@"pt"]) {
        return (CGFloat)(v * 1.333333);
    }
    return (CGFloat)v;
}

#pragma mark - WKComputedStyle

@implementation WKComputedStyle

- (instancetype)init {
    self = [super init];
    if (self) {
        _display = WKCSSDisplayBlock;
        _color = (WKCSSColor){ 0.0, 0.0, 0.0, 1.0, YES };
        _backgroundColor = (WKCSSColor){ 0.0, 0.0, 0.0, 0.0, NO };
        _fontSize = 16.0;
        _fontBold = NO;
        _width = -1.0;
        _height = -1.0;
        _borderWidth = 0.0;
        _borderColor = (WKCSSColor){ 0.0, 0.0, 0.0, 0.0, NO };
        _textAlign = WKCSSTextAlignLeft;
        _flexColumn = NO;
    }
    return self;
}

@end

#pragma mark - WKCSSRule

@implementation WKCSSRule
@end

#pragma mark - WKDOMNode

@implementation WKDOMNode

- (instancetype)initWithType:(WKDOMNodeType)type tagName:(NSString *)tagName {
    self = [super init];
    if (self) {
        _nodeType = type;
        _tagName = [tagName lowercaseString] ?: @"";
        _textValue = @"";
        _attributes = [NSMutableDictionary dictionary];
        _inlineStyles = [NSMutableDictionary dictionary];
        _children = [NSMutableArray array];
        _layoutRect = CGRectZero;
    }
    return self;
}

- (void)appendChild:(WKDOMNode *)child {
    if (!child || child == self) return;
    if (child.parent) {
        [child.parent removeChild:child];
    }
    child.parent = self;
    [_children addObject:child];
}

- (void)removeChild:(WKDOMNode *)child {
    if (!child) return;
    NSUInteger idx = [_children indexOfObjectIdenticalTo:child];
    if (idx != NSNotFound) {
        child.parent = nil;
        [_children removeObjectAtIndex:idx];
    }
}

- (NSString *)textContent {
    if (_nodeType == WKDOMNodeTypeText) {
        return _textValue ?: @"";
    }
    NSMutableString *buf = [NSMutableString string];
    for (WKDOMNode *ch in _children) {
        if (ch.nodeType == WKDOMNodeTypeComment) continue;
        [buf appendString:[ch textContent]];
    }
    return buf;
}

- (void)setTextContent:(NSString *)text {
    if (_nodeType == WKDOMNodeTypeText) {
        _textValue = [text copy] ?: @"";
        return;
    }
    for (WKDOMNode *ch in _children) {
        ch.parent = nil;
    }
    [_children removeAllObjects];
    if (text.length > 0) {
        WKDOMNode *tn = [[WKDOMNode alloc] initWithType:WKDOMNodeTypeText tagName:@"#text"];
        tn.textValue = [text copy];
        [self appendChild:tn];
    }
}

- (NSString *)_serializeNode {
    if (_nodeType == WKDOMNodeTypeText) {
        return WKEscapeHTMLText(_textValue);
    }
    if (_nodeType == WKDOMNodeTypeComment) {
        return [NSString stringWithFormat:@"<!--%@-->", _textValue ?: @""];
    }
    NSMutableString *s = [NSMutableString stringWithFormat:@"<%@", _tagName];
    for (NSString *k in _attributes) {
        [s appendFormat:@" %@=\"%@\"", k, _attributes[k]];
    }
    if (WKIsVoidTag(_tagName)) {
        [s appendString:@">"];
        return s;
    }
    [s appendString:@">"];
    [s appendString:[self innerHTML]];
    [s appendFormat:@"</%@>", _tagName];
    return s;
}

- (NSString *)innerHTML {
    if (_nodeType == WKDOMNodeTypeText) {
        return _textValue ?: @"";
    }
    NSMutableString *s = [NSMutableString string];
    for (WKDOMNode *ch in _children) {
        [s appendString:[ch _serializeNode]];
    }
    return s;
}

- (void)setInnerHTML:(NSString *)html {
    for (WKDOMNode *ch in _children) {
        ch.parent = nil;
    }
    [_children removeAllObjects];
    if (!html.length) return;
    WKDOMDocument *frag = [WKDOMDocument parseHTML:html urlString:@"about:blank"];
    WKDOMNode *src = frag.bodyNode ?: frag.rootNode;
    NSArray *kids = [src.children copy];
    for (WKDOMNode *ch in kids) {
        [self appendChild:ch];
    }
}

- (NSString *)attributeForName:(NSString *)name {
    if (!name.length) return nil;
    return _attributes[[name lowercaseString]];
}

- (void)setAttribute:(NSString *)name value:(NSString *)value {
    if (!name.length) return;
    NSString *key = [name lowercaseString];
    _attributes[key] = [value copy] ?: @"";
    if ([key isEqualToString:@"style"]) {
        [_inlineStyles removeAllObjects];
        [_inlineStyles addEntriesFromDictionary:WKParseCSSDeclarations(value)];
    }
}

- (void)removeAttribute:(NSString *)name {
    if (!name.length) return;
    NSString *key = [name lowercaseString];
    [_attributes removeObjectForKey:key];
    if ([key isEqualToString:@"style"]) {
        [_inlineStyles removeAllObjects];
    }
}

- (NSArray *)elementChildren {
    NSMutableArray *res = [NSMutableArray array];
    for (WKDOMNode *ch in _children) {
        if (ch.nodeType == WKDOMNodeTypeElement) {
            [res addObject:ch];
        }
    }
    return res;
}

@end

#pragma mark - HTML5 Parser

static void WKParseAttributes(NSString *attrStr, WKDOMNode *node) {
    NSUInteger len = attrStr.length;
    NSUInteger i = 0;
    while (i < len) {
        while (i < len && isspace([attrStr characterAtIndex:i])) i++;
        if (i >= len) break;
        unichar c = [attrStr characterAtIndex:i];
        if (c == '/' || c == '>') break;

        NSUInteger nameStart = i;
        while (i < len) {
            unichar ch = [attrStr characterAtIndex:i];
            if (isspace(ch) || ch == '=' || ch == '>' || ch == '/') break;
            i++;
        }
        NSString *name = [[attrStr substringWithRange:NSMakeRange(nameStart, i - nameStart)] lowercaseString];
        while (i < len && isspace([attrStr characterAtIndex:i])) i++;

        NSString *val = @"";
        if (i < len && [attrStr characterAtIndex:i] == '=') {
            i++;
            while (i < len && isspace([attrStr characterAtIndex:i])) i++;
            if (i < len) {
                unichar q = [attrStr characterAtIndex:i];
                if (q == '"' || q == '\'') {
                    i++;
                    NSUInteger valStart = i;
                    while (i < len && [attrStr characterAtIndex:i] != q) i++;
                    val = WKDecodeHTMLEntities([attrStr substringWithRange:NSMakeRange(valStart, i - valStart)]);
                    if (i < len) i++;
                } else {
                    NSUInteger valStart = i;
                    while (i < len && !isspace([attrStr characterAtIndex:i]) && [attrStr characterAtIndex:i] != '>') i++;
                    val = WKDecodeHTMLEntities([attrStr substringWithRange:NSMakeRange(valStart, i - valStart)]);
                }
            }
        }
        if (name.length > 0) {
            [node setAttribute:name value:val];
        }
    }
}

static void WKRegisterSubtree(WKDOMDocument *doc, WKDOMNode *node) {
    [doc registerNode:node];
    for (WKDOMNode *ch in node.children) {
        WKRegisterSubtree(doc, ch);
    }
}

#pragma mark - CSS Selector Matching

static BOOL WKMatchSimpleSelector(WKDOMNode *node, NSString *sel) {
    if (!node || node.nodeType != WKDOMNodeTypeElement || !sel.length) return NO;
    if ([sel isEqualToString:@"*"]) return YES;

    /* Parse tag, #id, .class1.class2, [attr=val] */
    NSUInteger len = sel.length;
    NSUInteger i = 0;

    /* Optional tag name at start */
    if (i < len) {
        unichar c = [sel characterAtIndex:i];
        if (c != '#' && c != '.' && c != '[') {
            NSUInteger start = i;
            while (i < len) {
                unichar ch = [sel characterAtIndex:i];
                if (ch == '#' || ch == '.' || ch == '[' || ch == ':') break;
                i++;
            }
            NSString *tag = [[sel substringWithRange:NSMakeRange(start, i - start)] lowercaseString];
            if (tag.length > 0 && ![tag isEqualToString:@"*"] && ![node.tagName isEqualToString:tag]) {
                return NO;
            }
        }
    }

    while (i < len) {
        unichar c = [sel characterAtIndex:i];
        if (c == '#') {
            i++;
            NSUInteger start = i;
            while (i < len) {
                unichar ch = [sel characterAtIndex:i];
                if (ch == '#' || ch == '.' || ch == '[' || ch == ':') break;
                i++;
            }
            NSString *wantId = [sel substringWithRange:NSMakeRange(start, i - start)];
            NSString *haveId = [node attributeForName:@"id"];
            if (![haveId isEqualToString:wantId]) return NO;
        } else if (c == '.') {
            i++;
            NSUInteger start = i;
            while (i < len) {
                unichar ch = [sel characterAtIndex:i];
                if (ch == '#' || ch == '.' || ch == '[' || ch == ':') break;
                i++;
            }
            NSString *wantCls = [sel substringWithRange:NSMakeRange(start, i - start)];
            NSString *haveCls = [node attributeForName:@"class"] ?: @"";
            NSArray *tokens = [haveCls componentsSeparatedByCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
            if (![tokens containsObject:wantCls]) return NO;
        } else if (c == '[') {
            NSRange close = [sel rangeOfString:@"]" options:0 range:NSMakeRange(i + 1, len - i - 1)];
            if (close.location == NSNotFound) return NO;
            NSString *inside = [sel substringWithRange:NSMakeRange(i + 1, close.location - i - 1)];
            NSRange eq = [inside rangeOfString:@"="];
            if (eq.location == NSNotFound) {
                NSString *attrName = [inside stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
                if (![node attributeForName:attrName]) return NO;
            } else {
                NSString *attrName = [[inside substringToIndex:eq.location] stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
                NSString *attrVal = [[inside substringFromIndex:eq.location + 1] stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
                if (attrVal.length >= 2 && (([attrVal hasPrefix:@"\""] && [attrVal hasSuffix:@"\""]) || ([attrVal hasPrefix:@"'"] && [attrVal hasSuffix:@"'"]))) {
                    attrVal = [attrVal substringWithRange:NSMakeRange(1, attrVal.length - 2)];
                }
                NSString *actual = [node attributeForName:attrName];
                if (![actual isEqualToString:attrVal]) return NO;
            }
            i = close.location + 1;
        } else if (c == ':') {
            /* Skip pseudo-classes for now */
            break;
        } else {
            i++;
        }
    }
    return YES;
}

static BOOL WKMatchSingleSelector(WKDOMNode *node, NSString *selector) {
    NSString *trimmed = [selector stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    if (!trimmed.length) return NO;

    /* Handle '>' child combinator and whitespace descendant combinator */
    NSMutableArray *parts = [NSMutableArray array];
    NSMutableArray *isChild = [NSMutableArray array];

    NSString *norm = [trimmed stringByReplacingOccurrencesOfString:@">" withString:@" > "];
    NSArray *rawTokens = [norm componentsSeparatedByCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    BOOL nextDirectChild = NO;
    for (NSString *tok in rawTokens) {
        if (!tok.length) continue;
        if ([tok isEqualToString:@">"]) {
            nextDirectChild = YES;
            continue;
        }
        [parts addObject:tok];
        [isChild addObject:@(nextDirectChild)];
        nextDirectChild = NO;
    }
    if (parts.count == 0) return NO;

    if (!WKMatchSimpleSelector(node, parts.lastObject)) return NO;

    WKDOMNode *cur = node;
    for (NSInteger idx = (NSInteger)parts.count - 2; idx >= 0; idx--) {
        BOOL direct = [isChild[(NSUInteger)(idx + 1)] boolValue];
        NSString *want = parts[(NSUInteger)idx];
        if (direct) {
            cur = cur.parent;
            if (!cur || !WKMatchSimpleSelector(cur, want)) return NO;
        } else {
            BOOL found = NO;
            cur = cur.parent;
            while (cur) {
                if (WKMatchSimpleSelector(cur, want)) {
                    found = YES;
                    break;
                }
                cur = cur.parent;
            }
            if (!found) return NO;
        }
    }
    return YES;
}

static BOOL WKMatchSelectorList(WKDOMNode *node, NSString *selectorList) {
    NSArray *sels = [selectorList componentsSeparatedByString:@","];
    for (NSString *sel in sels) {
        if (WKMatchSingleSelector(node, sel)) return YES;
    }
    return NO;
}

static NSInteger WKSelectorSpecificity(NSString *sel) {
    NSInteger spec = 0;
    for (NSUInteger i = 0; i < sel.length; i++) {
        unichar c = [sel characterAtIndex:i];
        if (c == '#') spec += 100;
        else if (c == '.' || c == '[') spec += 10;
    }
    NSString *trimmed = [sel stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    if (trimmed.length > 0) {
        unichar first = [trimmed characterAtIndex:0];
        if (isalpha(first)) spec += 1;
    }
    return spec;
}

#pragma mark - WKDOMDocument

@implementation WKDOMDocument

- (instancetype)init {
    self = [super init];
    if (self) {
        _rootNode = [[WKDOMNode alloc] initWithType:WKDOMNodeTypeDocument tagName:@"#document"];
        _title = @"";
        _urlString = @"about:blank";
        _readyState = @"loading";
        _styleRules = [NSMutableArray array];
        _nodeRegistry = [NSMutableDictionary dictionary];
        _nextNodeId = 1;
        _layoutDirty = YES;
        [self registerNode:_rootNode];
    }
    return self;
}

- (WKDOMNode *)registerNode:(WKDOMNode *)node {
    if (!node) return node;
    if (node.nodeId == 0) {
        node.nodeId = _nextNodeId++;
        _nodeRegistry[@(node.nodeId)] = node;
    }
    return node;
}

- (WKDOMNode *)nodeForId:(NSInteger)nodeId {
    return _nodeRegistry[@(nodeId)];
}

- (WKDOMNode *)createElement:(NSString *)tagName {
    WKDOMNode *n = [[WKDOMNode alloc] initWithType:WKDOMNodeTypeElement tagName:tagName ?: @"div"];
    [self registerNode:n];
    return n;
}

- (WKDOMNode *)createTextNode:(NSString *)text {
    WKDOMNode *n = [[WKDOMNode alloc] initWithType:WKDOMNodeTypeText tagName:@"#text"];
    n.textValue = text ?: @"";
    [self registerNode:n];
    return n;
}

+ (instancetype)parseHTML:(NSString *)html urlString:(NSString *)urlString {
    WKDOMDocument *doc = [[WKDOMDocument alloc] init];
    doc.urlString = urlString ?: @"about:blank";
    NSString *src = html ?: @"";
    NSUInteger len = src.length;
    NSUInteger i = 0;

    NSMutableArray *stack = [NSMutableArray arrayWithObject:doc.rootNode];

    while (i < len) {
        unichar c = [src characterAtIndex:i];
        if (c == '<') {
            /* Comment <!-- ... --> */
            if (i + 3 < len && [[src substringWithRange:NSMakeRange(i, 4)] isEqualToString:@"<!--"]) {
                NSRange end = [src rangeOfString:@"-->" options:0 range:NSMakeRange(i + 4, len - (i + 4))];
                NSUInteger endPos = (end.location != NSNotFound) ? end.location : len;
                NSString *comment = [src substringWithRange:NSMakeRange(i + 4, endPos - (i + 4))];
                WKDOMNode *cn = [[WKDOMNode alloc] initWithType:WKDOMNodeTypeComment tagName:@"#comment"];
                cn.textValue = comment;
                [doc registerNode:cn];
                [stack.lastObject appendChild:cn];
                i = (end.location != NSNotFound) ? end.location + 3 : len;
                continue;
            }
            /* DOCTYPE or processing instruction */
            if (i + 1 < len && ([src characterAtIndex:i + 1] == '!' || [src characterAtIndex:i + 1] == '?')) {
                NSRange gt = [src rangeOfString:@">" options:0 range:NSMakeRange(i + 2, len - (i + 2))];
                i = (gt.location != NSNotFound) ? gt.location + 1 : len;
                continue;
            }
            /* Closing tag </tag> */
            if (i + 1 < len && [src characterAtIndex:i + 1] == '/') {
                NSRange gt = [src rangeOfString:@">" options:0 range:NSMakeRange(i + 2, len - (i + 2))];
                NSUInteger endPos = (gt.location != NSNotFound) ? gt.location : len;
                NSString *tag = [[[src substringWithRange:NSMakeRange(i + 2, endPos - (i + 2))]
                    stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]] lowercaseString];
                for (NSInteger s = (NSInteger)stack.count - 1; s >= 1; s--) {
                    WKDOMNode *sn = stack[(NSUInteger)s];
                    if ([sn.tagName isEqualToString:tag]) {
                        while ((NSInteger)stack.count > s) {
                            [stack removeLastObject];
                        }
                        break;
                    }
                }
                i = (gt.location != NSNotFound) ? gt.location + 1 : len;
                continue;
            }
            /* Opening tag <tag ...> */
            NSUInteger tagStart = i + 1;
            if (tagStart < len && isalpha([src characterAtIndex:tagStart])) {
                NSUInteger t = tagStart;
                while (t < len) {
                    unichar tc = [src characterAtIndex:t];
                    if (isspace(tc) || tc == '>' || tc == '/') break;
                    t++;
                }
                NSString *tagName = [[src substringWithRange:NSMakeRange(tagStart, t - tagStart)] lowercaseString];

                /* Find closing '>' respecting quoted attribute values */
                NSUInteger scan = t;
                unichar inQuote = 0;
                while (scan < len) {
                    unichar sc = [src characterAtIndex:scan];
                    if (inQuote) {
                        if (sc == inQuote) inQuote = 0;
                    } else {
                        if (sc == '"' || sc == '\'') inQuote = sc;
                        else if (sc == '>') break;
                    }
                    scan++;
                }
                BOOL selfClosing = (scan > t && [src characterAtIndex:scan - 1] == '/');
                NSUInteger attrEnd = selfClosing ? (scan - 1) : scan;
                NSString *attrStr = (attrEnd > t) ? [src substringWithRange:NSMakeRange(t, attrEnd - t)] : @"";

                WKDOMNode *elem = [doc createElement:tagName];
                WKParseAttributes(attrStr, elem);
                [stack.lastObject appendChild:elem];

                i = (scan < len) ? scan + 1 : len;

                /* Raw text elements: <script> and <style> */
                if (!selfClosing && ([tagName isEqualToString:@"script"] || [tagName isEqualToString:@"style"])) {
                    NSString *closePat = [NSString stringWithFormat:@"</%@", tagName];
                    NSRange closeR = [src rangeOfString:closePat options:NSCaseInsensitiveSearch range:NSMakeRange(i, len - i)];
                    NSUInteger rawEnd = (closeR.location != NSNotFound) ? closeR.location : len;
                    NSString *rawText = [src substringWithRange:NSMakeRange(i, rawEnd - i)];
                    if (rawText.length > 0) {
                        WKDOMNode *tn = [doc createTextNode:rawText];
                        [elem appendChild:tn];
                    }
                    if (closeR.location != NSNotFound) {
                        NSRange closeGt = [src rangeOfString:@">" options:0 range:NSMakeRange(closeR.location, len - closeR.location)];
                        i = (closeGt.location != NSNotFound) ? closeGt.location + 1 : len;
                    } else {
                        i = len;
                    }
                    continue;
                }

                if (!selfClosing && !WKIsVoidTag(tagName)) {
                    [stack addObject:elem];
                }
                continue;
            }
        }

        /* Text run until next '<' */
        NSUInteger textStart = i;
        i++;
        while (i < len && [src characterAtIndex:i] != '<') i++;
        NSString *text = WKDecodeHTMLEntities([src substringWithRange:NSMakeRange(textStart, i - textStart)]);
        if (text.length > 0) {
            WKDOMNode *tn = [doc createTextNode:text];
            [stack.lastObject appendChild:tn];
        }
    }

    /* Locate or synthesize <html>, <head>, <body> */
    NSArray *htmls = [doc getElementsByTagName:@"html" root:doc.rootNode];
    if (htmls.count > 0) {
        doc.htmlNode = htmls.firstObject;
    } else {
        doc.htmlNode = [doc createElement:@"html"];
        NSArray *existing = [doc.rootNode.children copy];
        for (WKDOMNode *ch in existing) {
            [doc.htmlNode appendChild:ch];
        }
        [doc.rootNode appendChild:doc.htmlNode];
    }

    NSArray *heads = [doc getElementsByTagName:@"head" root:doc.htmlNode];
    if (heads.count > 0) {
        doc.headNode = heads.firstObject;
    } else {
        doc.headNode = [doc createElement:@"head"];
        [doc.htmlNode appendChild:doc.headNode];
    }

    NSArray *bodies = [doc getElementsByTagName:@"body" root:doc.htmlNode];
    if (bodies.count > 0) {
        doc.bodyNode = bodies.firstObject;
    } else {
        doc.bodyNode = [doc createElement:@"body"];
        NSArray *htmlKids = [doc.htmlNode.children copy];
        for (WKDOMNode *ch in htmlKids) {
            if (ch != doc.headNode && ch != doc.bodyNode) {
                [doc.bodyNode appendChild:ch];
            }
        }
        [doc.htmlNode appendChild:doc.bodyNode];
    }

    /* Extract <title> */
    NSArray *titles = [doc getElementsByTagName:@"title" root:doc.rootNode];
    if (titles.count > 0) {
        doc.title = [[titles.firstObject textContent]
            stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    }

    WKRegisterSubtree(doc, doc.rootNode);
    [doc rebuildStyleRules];
    [doc resolveStyles];
    return doc;
}

- (void)_walkNode:(WKDOMNode *)node block:(BOOL (^)(WKDOMNode *n))block {
    if (!node) return;
    if (!block(node)) return;
    for (WKDOMNode *ch in node.children) {
        [self _walkNode:ch block:block];
    }
}

- (WKDOMNode *)getElementById:(NSString *)elementId {
    if (!elementId.length) return nil;
    __block WKDOMNode *found = nil;
    [self _walkNode:_rootNode block:^BOOL(WKDOMNode *n) {
        if (found) return NO;
        if (n.nodeType == WKDOMNodeTypeElement && [[n attributeForName:@"id"] isEqualToString:elementId]) {
            found = n;
            return NO;
        }
        return YES;
    }];
    return found;
}

- (NSArray *)getElementsByTagName:(NSString *)tagName root:(WKDOMNode *)root {
    NSString *want = [tagName lowercaseString];
    BOOL wild = [want isEqualToString:@"*"];
    NSMutableArray *res = [NSMutableArray array];
    WKDOMNode *start = root ?: _rootNode;
    [self _walkNode:start block:^BOOL(WKDOMNode *n) {
        if (n != start && n.nodeType == WKDOMNodeTypeElement && (wild || [n.tagName isEqualToString:want])) {
            [res addObject:n];
        }
        return YES;
    }];
    return res;
}

- (NSArray *)getElementsByClassName:(NSString *)className root:(WKDOMNode *)root {
    if (!className.length) return @[];
    NSArray *wants = [className componentsSeparatedByCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    NSMutableArray *res = [NSMutableArray array];
    WKDOMNode *start = root ?: _rootNode;
    [self _walkNode:start block:^BOOL(WKDOMNode *n) {
        if (n != start && n.nodeType == WKDOMNodeTypeElement) {
            NSString *cls = [n attributeForName:@"class"] ?: @"";
            NSArray *have = [cls componentsSeparatedByCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
            BOOL all = YES;
            for (NSString *w in wants) {
                if (w.length > 0 && ![have containsObject:w]) { all = NO; break; }
            }
            if (all) [res addObject:n];
        }
        return YES;
    }];
    return res;
}

- (WKDOMNode *)querySelector:(NSString *)selector root:(WKDOMNode *)root {
    if (!selector.length) return nil;
    __block WKDOMNode *found = nil;
    WKDOMNode *start = root ?: _rootNode;
    [self _walkNode:start block:^BOOL(WKDOMNode *n) {
        if (found) return NO;
        if (n != start && n.nodeType == WKDOMNodeTypeElement && WKMatchSelectorList(n, selector)) {
            found = n;
            return NO;
        }
        return YES;
    }];
    return found;
}

- (NSArray *)querySelectorAll:(NSString *)selector root:(WKDOMNode *)root {
    if (!selector.length) return @[];
    NSMutableArray *res = [NSMutableArray array];
    WKDOMNode *start = root ?: _rootNode;
    [self _walkNode:start block:^BOOL(WKDOMNode *n) {
        if (n != start && n.nodeType == WKDOMNodeTypeElement && WKMatchSelectorList(n, selector)) {
            [res addObject:n];
        }
        return YES;
    }];
    return res;
}

- (NSArray *)collectScriptSources {
    NSMutableArray *scripts = [NSMutableArray array];
    NSArray *nodes = [self getElementsByTagName:@"script" root:_rootNode];
    for (WKDOMNode *sn in nodes) {
        NSString *src = [sn textContent];
        if (src.length > 0) {
            [scripts addObject:src];
        }
    }
    return scripts;
}

- (void)rebuildStyleRules {
    [_styleRules removeAllObjects];
    NSArray *styleNodes = [self getElementsByTagName:@"style" root:_rootNode];
    NSInteger order = 0;
    for (WKDOMNode *sn in styleNodes) {
        NSString *css = [sn textContent];
        if (!css.length) continue;
        /* Strip CSS block comments */
        NSMutableString *clean = [css mutableCopy];
        while (YES) {
            NSRange s = [clean rangeOfString:@"/*"];
            if (s.location == NSNotFound) break;
            NSRange e = [clean rangeOfString:@"*/" options:0 range:NSMakeRange(s.location + 2, clean.length - s.location - 2)];
            if (e.location == NSNotFound) {
                [clean deleteCharactersInRange:NSMakeRange(s.location, clean.length - s.location)];
                break;
            }
            [clean deleteCharactersInRange:NSMakeRange(s.location, e.location + 2 - s.location)];
        }

        NSUInteger pos = 0;
        NSUInteger len = clean.length;
        while (pos < len) {
            NSRange lb = [clean rangeOfString:@"{" options:0 range:NSMakeRange(pos, len - pos)];
            if (lb.location == NSNotFound) break;
            NSRange rb = [clean rangeOfString:@"}" options:0 range:NSMakeRange(lb.location + 1, len - lb.location - 1)];
            if (rb.location == NSNotFound) break;

            NSString *selList = [[clean substringWithRange:NSMakeRange(pos, lb.location - pos)]
                stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
            NSString *body = [clean substringWithRange:NSMakeRange(lb.location + 1, rb.location - lb.location - 1)];
            NSDictionary *decls = WKParseCSSDeclarations(body);

            if (selList.length > 0 && decls.count > 0 && ![selList hasPrefix:@"@"]) {
                for (NSString *singleSel in [selList componentsSeparatedByString:@","]) {
                    NSString *ts = [singleSel stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
                    if (!ts.length) continue;
                    WKCSSRule *rule = [[WKCSSRule alloc] init];
                    rule.selector = ts;
                    rule.declarations = decls;
                    rule.specificity = WKSelectorSpecificity(ts);
                    rule.order = order++;
                    [_styleRules addObject:rule];
                }
            }
            pos = rb.location + 1;
        }
    }
}

static void WKApplyDeclarationsToStyle(NSDictionary *decls, WKComputedStyle *st) {
    for (NSString *prop in decls) {
        NSString *val = decls[prop];
        NSString *lval = [val lowercaseString];
        if ([prop isEqualToString:@"display"]) {
            if ([lval isEqualToString:@"none"]) st.display = WKCSSDisplayNone;
            else if ([lval isEqualToString:@"inline"] || [lval isEqualToString:@"inline-block"]) st.display = WKCSSDisplayInline;
            else if ([lval isEqualToString:@"flex"]) st.display = WKCSSDisplayFlex;
            else st.display = WKCSSDisplayBlock;
        } else if ([prop isEqualToString:@"flex-direction"]) {
            st.flexColumn = [lval hasPrefix:@"column"];
        } else if ([prop isEqualToString:@"color"]) {
            WKCSSColor c = WKParseCSSColor(val);
            if (c.valid) st.color = c;
        } else if ([prop isEqualToString:@"background-color"] || [prop isEqualToString:@"background"]) {
            /* Take first valid color token */
            WKCSSColor c = WKParseCSSColor(val);
            if (!c.valid) {
                for (NSString *tok in [val componentsSeparatedByCharactersInSet:[NSCharacterSet whitespaceCharacterSet]]) {
                    c = WKParseCSSColor(tok);
                    if (c.valid) break;
                }
            }
            if (c.valid) st.backgroundColor = c;
        } else if ([prop isEqualToString:@"font-size"]) {
            CGFloat fs = WKParseCSSLength(val, st.fontSize);
            if (fs > 0) st.fontSize = fs;
        } else if ([prop isEqualToString:@"font-weight"]) {
            if ([lval isEqualToString:@"bold"] || [lval isEqualToString:@"bolder"] || [lval intValue] >= 600) {
                st.fontBold = YES;
            } else {
                st.fontBold = NO;
            }
        } else if ([prop isEqualToString:@"width"]) {
            st.width = WKParseCSSLength(val, -1.0);
        } else if ([prop isEqualToString:@"height"]) {
            st.height = WKParseCSSLength(val, -1.0);
        } else if ([prop isEqualToString:@"margin"]) {
            NSArray *parts = [val componentsSeparatedByCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
            NSMutableArray *nums = [NSMutableArray array];
            for (NSString *p in parts) {
                if (p.length) [nums addObject:@(WKParseCSSLength(p, 0.0))];
            }
            if (nums.count == 1) {
                st.marginTop = st.marginRight = st.marginBottom = st.marginLeft = [nums[0] doubleValue];
            } else if (nums.count == 2) {
                st.marginTop = st.marginBottom = [nums[0] doubleValue];
                st.marginLeft = st.marginRight = [nums[1] doubleValue];
            } else if (nums.count >= 4) {
                st.marginTop = [nums[0] doubleValue];
                st.marginRight = [nums[1] doubleValue];
                st.marginBottom = [nums[2] doubleValue];
                st.marginLeft = [nums[3] doubleValue];
            }
        } else if ([prop isEqualToString:@"margin-top"]) { st.marginTop = WKParseCSSLength(val, 0); }
        else if ([prop isEqualToString:@"margin-right"]) { st.marginRight = WKParseCSSLength(val, 0); }
        else if ([prop isEqualToString:@"margin-bottom"]) { st.marginBottom = WKParseCSSLength(val, 0); }
        else if ([prop isEqualToString:@"margin-left"]) { st.marginLeft = WKParseCSSLength(val, 0); }
        else if ([prop isEqualToString:@"padding"]) {
            NSArray *parts = [val componentsSeparatedByCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
            NSMutableArray *nums = [NSMutableArray array];
            for (NSString *p in parts) {
                if (p.length) [nums addObject:@(WKParseCSSLength(p, 0.0))];
            }
            if (nums.count == 1) {
                st.paddingTop = st.paddingRight = st.paddingBottom = st.paddingLeft = [nums[0] doubleValue];
            } else if (nums.count == 2) {
                st.paddingTop = st.paddingBottom = [nums[0] doubleValue];
                st.paddingLeft = st.paddingRight = [nums[1] doubleValue];
            } else if (nums.count >= 4) {
                st.paddingTop = [nums[0] doubleValue];
                st.paddingRight = [nums[1] doubleValue];
                st.paddingBottom = [nums[2] doubleValue];
                st.paddingLeft = [nums[3] doubleValue];
            }
        } else if ([prop isEqualToString:@"padding-top"]) { st.paddingTop = WKParseCSSLength(val, 0); }
        else if ([prop isEqualToString:@"padding-right"]) { st.paddingRight = WKParseCSSLength(val, 0); }
        else if ([prop isEqualToString:@"padding-bottom"]) { st.paddingBottom = WKParseCSSLength(val, 0); }
        else if ([prop isEqualToString:@"padding-left"]) { st.paddingLeft = WKParseCSSLength(val, 0); }
        else if ([prop isEqualToString:@"border"]) {
            for (NSString *tok in [val componentsSeparatedByCharactersInSet:[NSCharacterSet whitespaceCharacterSet]]) {
                if (!tok.length) continue;
                WKCSSColor c = WKParseCSSColor(tok);
                if (c.valid) {
                    st.borderColor = c;
                } else if ([tok hasSuffix:@"px"] || isdigit([tok characterAtIndex:0])) {
                    st.borderWidth = WKParseCSSLength(tok, 1.0);
                }
            }
            if (st.borderWidth > 0 && !st.borderColor.valid) {
                st.borderColor = st.color;
            }
        } else if ([prop isEqualToString:@"border-width"]) {
            st.borderWidth = WKParseCSSLength(val, 0);
        } else if ([prop isEqualToString:@"border-color"]) {
            WKCSSColor c = WKParseCSSColor(val);
            if (c.valid) st.borderColor = c;
        } else if ([prop isEqualToString:@"text-align"]) {
            if ([lval isEqualToString:@"center"]) st.textAlign = WKCSSTextAlignCenter;
            else if ([lval isEqualToString:@"right"]) st.textAlign = WKCSSTextAlignRight;
            else st.textAlign = WKCSSTextAlignLeft;
        }
    }
}

- (void)_resolveNode:(WKDOMNode *)node parentStyle:(nullable WKComputedStyle *)parentStyle {
    WKComputedStyle *st = [[WKComputedStyle alloc] init];
    if (parentStyle) {
        /* Inheritable CSS properties */
        st.color = parentStyle.color;
        st.fontSize = parentStyle.fontSize;
        st.fontBold = parentStyle.fontBold;
        st.textAlign = parentStyle.textAlign;
    }

    if (node.nodeType == WKDOMNodeTypeElement) {
        NSString *t = node.tagName;
        if ([t isEqualToString:@"head"] || [t isEqualToString:@"style"] ||
            [t isEqualToString:@"script"] || [t isEqualToString:@"title"] ||
            [t isEqualToString:@"meta"] || [t isEqualToString:@"link"]) {
            st.display = WKCSSDisplayNone;
        } else if ([t isEqualToString:@"span"] || [t isEqualToString:@"a"] ||
                   [t isEqualToString:@"strong"] || [t isEqualToString:@"b"] ||
                   [t isEqualToString:@"em"] || [t isEqualToString:@"i"] ||
                   [t isEqualToString:@"code"]) {
            st.display = WKCSSDisplayInline;
            if ([t isEqualToString:@"strong"] || [t isEqualToString:@"b"]) {
                st.fontBold = YES;
            }
        } else if ([t isEqualToString:@"body"]) {
            st.marginTop = st.marginRight = st.marginBottom = st.marginLeft = 8.0;
        } else if ([t isEqualToString:@"h1"]) {
            st.fontSize = 32.0;
            st.fontBold = YES;
            st.marginTop = st.marginBottom = 10.0;
        } else if ([t isEqualToString:@"h2"]) {
            st.fontSize = 24.0;
            st.fontBold = YES;
            st.marginTop = st.marginBottom = 8.0;
        } else if ([t isEqualToString:@"h3"]) {
            st.fontSize = 18.0;
            st.fontBold = YES;
            st.marginTop = st.marginBottom = 6.0;
        } else if ([t isEqualToString:@"p"]) {
            st.marginTop = st.marginBottom = 8.0;
        }

        /* Collect matching stylesheet rules sorted by (specificity, order) */
        NSMutableArray *matched = [NSMutableArray array];
        for (WKCSSRule *rule in _styleRules) {
            if (WKMatchSingleSelector(node, rule.selector)) {
                [matched addObject:rule];
            }
        }
        [matched sortUsingComparator:^NSComparisonResult(WKCSSRule *a, WKCSSRule *b) {
            if (a.specificity != b.specificity) {
                return (a.specificity < b.specificity) ? NSOrderedAscending : NSOrderedDescending;
            }
            return (a.order < b.order) ? NSOrderedAscending : NSOrderedDescending;
        }];
        for (WKCSSRule *rule in matched) {
            WKApplyDeclarationsToStyle(rule.declarations, st);
        }

        /* Apply inline styles (highest specificity) */
        if (node.inlineStyles.count > 0) {
            WKApplyDeclarationsToStyle(node.inlineStyles, st);
        }
    }

    node.computedStyle = st;
    for (WKDOMNode *ch in node.children) {
        [self _resolveNode:ch parentStyle:st];
    }
}

- (void)resolveStyles {
    [self _resolveNode:_rootNode parentStyle:nil];
    _layoutDirty = YES;
}

@end
