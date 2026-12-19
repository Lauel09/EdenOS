/* SPDX-License-Identifier: MPL-2.0 */
#import "WKLiteHTMLContainer.h"
#include <litehtml/el_text.h>
#include <litehtml/el_space.h>
#include <litehtml/el_comment.h>
#include <litehtml/render_item.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <memory>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {

static std::string WKLHTrim(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && std::isspace((unsigned char)s[a])) a++;
    size_t b = s.size();
    while (b > a && std::isspace((unsigned char)s[b - 1])) b--;
    return s.substr(a, b - a);
}

static std::string WKLHLower(const std::string& s) {
    std::string out = s;
    for (char& c : out) c = (char)std::tolower((unsigned char)c);
    return out;
}

static std::string WKLHEscapeHTML(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        switch (c) {
        case '&': out += "&amp;"; break;
        case '<': out += "&lt;"; break;
        case '>': out += "&gt;"; break;
        case '"': out += "&quot;"; break;
        default: out.push_back(c); break;
        }
    }
    return out;
}

static std::vector<std::string> WKLHSplitSelectorList(const std::string& sel) {
    std::vector<std::string> parts;
    std::string cur;
    int depthParen = 0;
    int depthBracket = 0;
    char quote = 0;
    for (size_t i = 0; i < sel.size(); i++) {
        char c = sel[i];
        if (quote) {
            cur.push_back(c);
            if (c == quote) quote = 0;
            continue;
        }
        if (c == '"' || c == '\'') {
            quote = c;
            cur.push_back(c);
        } else if (c == '(') {
            depthParen++;
            cur.push_back(c);
        } else if (c == ')') {
            if (depthParen > 0) depthParen--;
            cur.push_back(c);
        } else if (c == '[') {
            depthBracket++;
            cur.push_back(c);
        } else if (c == ']') {
            if (depthBracket > 0) depthBracket--;
            cur.push_back(c);
        } else if (c == ',' && depthParen == 0 && depthBracket == 0) {
            std::string t = WKLHTrim(cur);
            if (!t.empty()) parts.push_back(t);
            cur.clear();
        } else {
            cur.push_back(c);
        }
    }
    std::string t = WKLHTrim(cur);
    if (!t.empty()) parts.push_back(t);
    return parts;
}

static bool WKLHIsElementNode(const litehtml::element::ptr& el) {
    if (!el) return false;
    if (el->is_text() || el->is_space() || el->is_comment()) return false;
    const char* tn = el->get_tagName();
    return tn && tn[0] != '\0';
}

static std::string WKLHFormatColor(const litehtml::web_color& c) {
    char buf[64];
    if (c.alpha == 255) {
        snprintf(buf, sizeof(buf), "rgb(%u, %u, %u)",
                 (unsigned)c.red, (unsigned)c.green, (unsigned)c.blue);
    } else if (c.alpha == 0) {
        return "rgba(0, 0, 0, 0)";
    } else {
        snprintf(buf, sizeof(buf), "rgba(%u, %u, %u, %.3g)",
                 (unsigned)c.red, (unsigned)c.green, (unsigned)c.blue,
                 (double)c.alpha / 255.0);
    }
    return std::string(buf);
}

static const char* WKLHDisplayString(litehtml::style_display d) {
    switch (d) {
    case litehtml::display_none: return "none";
    case litehtml::display_block: return "block";
    case litehtml::display_inline: return "inline";
    case litehtml::display_inline_block: return "inline-block";
    case litehtml::display_inline_table: return "inline-table";
    case litehtml::display_list_item: return "list-item";
    case litehtml::display_table: return "table";
    case litehtml::display_table_caption: return "table-caption";
    case litehtml::display_table_cell: return "table-cell";
    case litehtml::display_table_column: return "table-column";
    case litehtml::display_table_column_group: return "table-column-group";
    case litehtml::display_table_footer_group: return "table-footer-group";
    case litehtml::display_table_header_group: return "table-header-group";
    case litehtml::display_table_row: return "table-row";
    case litehtml::display_table_row_group: return "table-row-group";
    case litehtml::display_flex: return "flex";
    case litehtml::display_inline_flex: return "inline-flex";
    default: return "inline";
    }
}

static std::string WKLHSerializeElement(const litehtml::element::ptr& el) {
    if (!el) return "";
    if (el->is_comment()) return "";
    if (el->is_text() || el->is_space()) {
        std::string txt;
        el->get_text(txt);
        return WKLHEscapeHTML(txt);
    }
    const char* tn = el->get_tagName();
    std::string tag = tn ? tn : "div";
    std::string out = "<" + tag;
    auto attrs = el->dump_get_attrs();
    for (const auto& kv : attrs) {
        out += " " + std::get<0>(kv) + "=\"" + WKLHEscapeHTML(std::get<1>(kv)) + "\"";
    }
    out += ">";
    for (const auto& ch : el->children()) {
        out += WKLHSerializeElement(ch);
    }
    out += "</" + tag + ">";
    return out;
}

static std::unordered_map<std::string, std::string> WKLHParseInlineStyle(const char* raw) {
    std::unordered_map<std::string, std::string> map;
    if (!raw || !raw[0]) return map;
    std::string s(raw);
    size_t pos = 0;
    while (pos < s.size()) {
        size_t semi = s.find(';', pos);
        if (semi == std::string::npos) semi = s.size();
        std::string decl = s.substr(pos, semi - pos);
        size_t colon = decl.find(':');
        if (colon != std::string::npos) {
            std::string k = WKLHLower(WKLHTrim(decl.substr(0, colon)));
            std::string v = WKLHTrim(decl.substr(colon + 1));
            if (!k.empty()) map[k] = v;
        }
        pos = semi + 1;
    }
    return map;
}

static std::string WKLHFormatInlineStyle(const std::unordered_map<std::string, std::string>& map) {
    std::string out;
    for (const auto& kv : map) {
        if (!kv.second.empty()) {
            out += kv.first + ": " + kv.second + "; ";
        }
    }
    return out;
}

} // anonymous namespace

@implementation WKLiteHTMLDocument {
    std::unique_ptr<WKLiteHTMLContainer> _container;
    litehtml::document::ptr _doc;
    litehtml::css _masterCSS;
    litehtml::css _authorCSS;
    std::unordered_map<NSInteger, litehtml::element::ptr> _idToElement;
    std::unordered_map<const litehtml::element*, NSInteger> _elementToId;
    std::unordered_map<const litehtml::element*, std::unordered_set<std::string>> _removedAttrs;
    NSInteger _nextNodeId;
}

- (instancetype)init {
    self = [super init];
    if (self) {
        _title = @"";
        _urlString = @"about:blank";
        _readyState = @"loading";
        _layoutDirty = YES;
        _lastViewportSize = CGSizeMake(320.0, 240.0);
        _nextNodeId = 1;
    }
    return self;
}

+ (instancetype)documentWithHTML:(NSString *)html
                       urlString:(NSString *)urlString
                   configuration:(WKWebViewConfiguration *)configuration
                         webView:(WKWebView *)webView {
    WKLiteHTMLDocument *wrapper = [[WKLiteHTMLDocument alloc] init];
    wrapper.urlString = urlString ?: @"about:blank";
    NSURL *baseURL = [NSURL URLWithString:wrapper.urlString];

    wrapper->_container = std::make_unique<WKLiteHTMLContainer>(baseURL, configuration, webView);
    wrapper->_container->setViewportSize(wrapper.lastViewportSize);

    std::string htmlStr = html ? std::string(html.UTF8String) : std::string("<html><head></head><body></body></html>");
    if (htmlStr.empty()) {
        htmlStr = "<html><head></head><body></body></html>";
    }

    wrapper->_doc = litehtml::document::createFromString(htmlStr,
                                                         wrapper->_container.get(),
                                                         litehtml::master_css);

    if (wrapper->_doc) {
        wrapper->_masterCSS.parse_css_stylesheet(std::string(litehtml::master_css), "", wrapper->_doc);
        wrapper->_masterCSS.sort_selectors();
        for (const auto& cssText : wrapper->_container->authorStylesheets()) {
            wrapper->_authorCSS.parse_css_stylesheet(cssText, wrapper->_container->baseURLString(), wrapper->_doc);
        }
        wrapper->_authorCSS.sort_selectors();
    }

    if (!wrapper->_container->caption().empty()) {
        wrapper.title = [NSString stringWithUTF8String:wrapper->_container->caption().c_str()] ?: @"";
    } else {
        wrapper.title = @"";
    }

    wrapper.layoutDirty = YES;
    return wrapper;
}

- (NSInteger)_registerElement:(const litehtml::element::ptr&)el {
    if (!el) return 0;
    auto it = _elementToId.find(el.get());
    if (it != _elementToId.end()) {
        return it->second;
    }
    NSInteger nid = _nextNodeId++;
    _elementToId[el.get()] = nid;
    _idToElement[nid] = el;
    return nid;
}

- (litehtml::element::ptr)_elementForId:(NSInteger)nodeId {
    auto it = _idToElement.find(nodeId);
    if (it != _idToElement.end()) {
        return it->second;
    }
    return nullptr;
}

- (litehtml::element::ptr)_rootElement {
    return _doc ? _doc->root() : nullptr;
}

- (void)_refreshElementStylesAndRenderTree:(const litehtml::element::ptr&)el {
    if (!el || !_doc) return;
    el->apply_stylesheet(_masterCSS);
    el->parse_attributes();
    el->apply_stylesheet(_authorCSS);
    el->refresh_styles();
    el->compute_styles(true);

    auto parent = el->parent();
    if (parent) {
        auto parentRender = parent->get_render_item();
        if (parentRender && !el->get_render_item()) {
            auto childRender = el->create_render_item(parentRender);
            if (childRender) {
                childRender = childRender->init();
                parentRender->add_child(childRender);
            }
        }
    }
    self.layoutDirty = YES;
}

#pragma mark - Document Root Nodes & Scripts

- (NSInteger)htmlNodeId {
    return [self _registerElement:[self _rootElement]];
}

- (NSInteger)headNodeId {
    auto root = [self _rootElement];
    if (!root) return 0;
    auto head = root->select_one("head");
    return [self _registerElement:head];
}

- (NSInteger)bodyNodeId {
    auto root = [self _rootElement];
    if (!root) return 0;
    auto body = root->select_one("body");
    return [self _registerElement:body];
}

- (NSArray *)collectScriptSources {
    NSMutableArray *out = [NSMutableArray array];
    if (_container) {
        for (const auto& s : _container->scripts()) {
            NSString *ns = [NSString stringWithUTF8String:s.c_str()];
            if (ns.length > 0) {
                [out addObject:ns];
            }
        }
    }
    return out;
}

#pragma mark - Node Inspection & Traversal

- (BOOL)hasNodeForId:(NSInteger)nodeId {
    return [self _elementForId:nodeId] != nullptr;
}

- (WKDOMNodeType)nodeTypeForId:(NSInteger)nodeId {
    auto el = [self _elementForId:nodeId];
    if (!el) return WKDOMNodeTypeElement;
    if (el->is_comment()) return WKDOMNodeTypeComment;
    if (el->is_text() || el->is_space()) return WKDOMNodeTypeText;
    return WKDOMNodeTypeElement;
}

- (NSString *)tagNameForId:(NSInteger)nodeId {
    auto el = [self _elementForId:nodeId];
    if (!el) return @"";
    if (el->is_comment()) return @"#comment";
    if (el->is_text() || el->is_space()) return @"#text";
    const char* tn = el->get_tagName();
    return tn ? [[NSString stringWithUTF8String:tn] uppercaseString] : @"";
}

- (NSInteger)parentIdForId:(NSInteger)nodeId {
    auto el = [self _elementForId:nodeId];
    if (!el) return 0;
    auto par = el->parent();
    return par ? [self _registerElement:par] : 0;
}

- (NSArray *)childIdsForId:(NSInteger)nodeId {
    auto el = [self _elementForId:nodeId];
    if (!el) return @[];
    NSMutableArray *ids = [NSMutableArray array];
    for (const auto& ch : el->children()) {
        if (ch) {
            [ids addObject:@([self _registerElement:ch])];
        }
    }
    return ids;
}

- (NSArray *)elementChildIdsForId:(NSInteger)nodeId {
    auto el = [self _elementForId:nodeId];
    if (!el) return @[];
    NSMutableArray *ids = [NSMutableArray array];
    for (const auto& ch : el->children()) {
        if (WKLHIsElementNode(ch)) {
            [ids addObject:@([self _registerElement:ch])];
        }
    }
    return ids;
}

#pragma mark - DOM Queries (Backed by Upstream litehtml CSS3 Selector Engine)

static litehtml::element::ptr WKLHFindById(const litehtml::element::ptr& node, const std::string& targetId) {
    if (!node) return nullptr;
    if (WKLHIsElementNode(node)) {
        const char* idAttr = node->get_attr("id");
        if (idAttr && targetId == idAttr) {
            return node;
        }
    }
    for (const auto& ch : node->children()) {
        auto found = WKLHFindById(ch, targetId);
        if (found) return found;
    }
    return nullptr;
}

static void WKLHFindByTag(const litehtml::element::ptr& node,
                          const std::string& lowerTag,
                          bool matchAll,
                          std::vector<litehtml::element::ptr>& out) {
    if (!node) return;
    if (WKLHIsElementNode(node)) {
        const char* tn = node->get_tagName();
        if (matchAll || (tn && WKLHLower(tn) == lowerTag)) {
            out.push_back(node);
        }
    }
    for (const auto& ch : node->children()) {
        WKLHFindByTag(ch, lowerTag, matchAll, out);
    }
}

static void WKLHFindByClass(const litehtml::element::ptr& node,
                            const std::string& targetClass,
                            std::vector<litehtml::element::ptr>& out) {
    if (!node) return;
    if (WKLHIsElementNode(node)) {
        const char* clsAttr = node->get_attr("class");
        if (clsAttr && clsAttr[0]) {
            std::istringstream iss(clsAttr);
            std::string tok;
            while (iss >> tok) {
                if (tok == targetClass) {
                    out.push_back(node);
                    break;
                }
            }
        }
    }
    for (const auto& ch : node->children()) {
        WKLHFindByClass(ch, targetClass, out);
    }
}

- (NSInteger)elementIdById:(NSString *)elementId {
    if (!elementId.length) return 0;
    auto root = [self _rootElement];
    if (!root) return 0;
    auto found = WKLHFindById(root, std::string(elementId.UTF8String));
    return found ? [self _registerElement:found] : 0;
}

- (NSArray *)elementIdsByTagName:(NSString *)tagName rootId:(NSInteger)rootId {
    auto root = (rootId == 0) ? [self _rootElement] : [self _elementForId:rootId];
    if (!root || !tagName.length) return @[];
    std::string lower = WKLHLower(tagName.UTF8String);
    bool matchAll = (lower == "*");
    std::vector<litehtml::element::ptr> found;
    for (const auto& ch : root->children()) {
        WKLHFindByTag(ch, lower, matchAll, found);
    }
    if (rootId == 0 && (matchAll || (root->get_tagName() && WKLHLower(root->get_tagName()) == lower))) {
        found.insert(found.begin(), root);
    }
    NSMutableArray *ids = [NSMutableArray arrayWithCapacity:found.size()];
    for (const auto& el : found) {
        [ids addObject:@([self _registerElement:el])];
    }
    return ids;
}

- (NSArray *)elementIdsByClassName:(NSString *)className rootId:(NSInteger)rootId {
    auto root = (rootId == 0) ? [self _rootElement] : [self _elementForId:rootId];
    if (!root || !className.length) return @[];
    std::string target = WKLHTrim(className.UTF8String);
    std::vector<litehtml::element::ptr> found;
    for (const auto& ch : root->children()) {
        WKLHFindByClass(ch, target, found);
    }
    NSMutableArray *ids = [NSMutableArray arrayWithCapacity:found.size()];
    for (const auto& el : found) {
        [ids addObject:@([self _registerElement:el])];
    }
    return ids;
}

- (NSInteger)querySelector:(NSString *)selector rootId:(NSInteger)rootId {
    auto root = (rootId == 0) ? [self _rootElement] : [self _elementForId:rootId];
    if (!root || !selector.length) return 0;
    auto parts = WKLHSplitSelectorList(selector.UTF8String);
    for (const auto& part : parts) {
        auto hit = root->select_one(part);
        if (hit && (rootId == 0 || hit != root)) {
            return [self _registerElement:hit];
        }
        if (hit == root && rootId != 0) {
            for (const auto& ch : root->children()) {
                auto sub = ch->select_one(part);
                if (sub) return [self _registerElement:sub];
            }
        }
    }
    return 0;
}

- (NSArray *)querySelectorAll:(NSString *)selector rootId:(NSInteger)rootId {
    auto root = (rootId == 0) ? [self _rootElement] : [self _elementForId:rootId];
    if (!root || !selector.length) return @[];
    auto parts = WKLHSplitSelectorList(selector.UTF8String);
    std::unordered_set<const litehtml::element*> seen;
    NSMutableArray *ids = [NSMutableArray array];
    for (const auto& part : parts) {
        litehtml::elements_list hits = root->select_all(part);
        for (const auto& el : hits) {
            if (!el) continue;
            if (rootId != 0 && el == root) continue;
            if (seen.insert(el.get()).second) {
                [ids addObject:@([self _registerElement:el])];
            }
        }
    }
    return ids;
}

#pragma mark - DOM Mutations

- (NSInteger)createElement:(NSString *)tagName {
    if (!_doc) return 0;
    std::string tag = tagName.length ? WKLHLower(tagName.UTF8String) : "div";
    litehtml::string_map emptyAttrs;
    auto el = _doc->create_element(tag.c_str(), emptyAttrs);
    if (!el) return 0;
    el->apply_stylesheet(_masterCSS);
    el->parse_attributes();
    el->apply_stylesheet(_authorCSS);
    el->compute_styles(false);
    return [self _registerElement:el];
}

- (NSInteger)createTextNode:(NSString *)text {
    if (!_doc) return 0;
    std::string s = text ? std::string(text.UTF8String) : std::string("");
    auto el = std::make_shared<litehtml::el_text>(s.c_str(), _doc);
    return [self _registerElement:el];
}

- (void)appendChildId:(NSInteger)childId toParentId:(NSInteger)parentId {
    auto parent = [self _elementForId:parentId];
    auto child = [self _elementForId:childId];
    if (!parent || !child) return;

    auto oldParent = child->parent();
    if (oldParent) {
        oldParent->removeChild(child);
    }
    parent->appendChild(child);
    [self _refreshElementStylesAndRenderTree:child];
}

- (void)removeChildId:(NSInteger)childId fromParentId:(NSInteger)parentId {
    auto parent = [self _elementForId:parentId];
    auto child = [self _elementForId:childId];
    if (!parent || !child) return;

    auto childRender = child->get_render_item();
    auto parentRender = parent->get_render_item();
    if (parentRender && childRender) {
        parentRender->children().remove(childRender);
    }
    parent->removeChild(child);
    self.layoutDirty = YES;
}

- (NSString *)textContentForId:(NSInteger)nodeId {
    auto el = [self _elementForId:nodeId];
    if (!el) return @"";
    std::string txt;
    el->get_text(txt);
    return [NSString stringWithUTF8String:txt.c_str()] ?: @"";
}

- (void)setTextContent:(NSString *)text forId:(NSInteger)nodeId {
    auto el = [self _elementForId:nodeId];
    if (!el || !_doc) return;
    std::string raw = text ? std::string(text.UTF8String) : std::string("");
    if (el->is_text() || el->is_space()) {
        el->set_data(raw.c_str());
        self.layoutDirty = YES;
        return;
    }

    if (el->get_render_item()) {
        std::string escaped = WKLHEscapeHTML(raw);
        _doc->append_children_from_string(*el, escaped.c_str(), true);
    } else {
        el->clearRecursive();
        if (!raw.empty()) {
            auto tn = std::make_shared<litehtml::el_text>(raw.c_str(), _doc);
            el->appendChild(tn);
        }
    }
    self.layoutDirty = YES;
}

- (NSString *)innerHTMLForId:(NSInteger)nodeId {
    auto el = [self _elementForId:nodeId];
    if (!el) return @"";
    std::string out;
    for (const auto& ch : el->children()) {
        out += WKLHSerializeElement(ch);
    }
    return [NSString stringWithUTF8String:out.c_str()] ?: @"";
}

- (void)setInnerHTML:(NSString *)html forId:(NSInteger)nodeId {
    auto el = [self _elementForId:nodeId];
    if (!el || !_doc) return;
    std::string raw = html ? std::string(html.UTF8String) : std::string("");
    if (el->get_render_item()) {
        _doc->append_children_from_string(*el, raw.c_str(), true);
    } else {
        el->clearRecursive();
        auto tn = std::make_shared<litehtml::el_text>(raw.c_str(), _doc);
        el->appendChild(tn);
    }
    self.layoutDirty = YES;
}

- (NSString *)attributeNamed:(NSString *)name forId:(NSInteger)nodeId {
    auto el = [self _elementForId:nodeId];
    if (!el || !name.length) return nil;
    std::string lower = WKLHLower(name.UTF8String);
    auto remIt = _removedAttrs.find(el.get());
    if (remIt != _removedAttrs.end() && remIt->second.count(lower) > 0) {
        return nil;
    }
    const char* val = el->get_attr(lower.c_str());
    if (!val) return nil;
    return [NSString stringWithUTF8String:val] ?: @"";
}

- (void)setAttributeNamed:(NSString *)name value:(NSString *)value forId:(NSInteger)nodeId {
    auto el = [self _elementForId:nodeId];
    if (!el || !name.length) return;
    std::string lower = WKLHLower(name.UTF8String);
    std::string val = value ? std::string(value.UTF8String) : std::string("");
    auto remIt = _removedAttrs.find(el.get());
    if (remIt != _removedAttrs.end()) {
        remIt->second.erase(lower);
    }
    el->set_attr(lower.c_str(), val.c_str());
    [self _refreshElementStylesAndRenderTree:el];
}

- (void)removeAttributeNamed:(NSString *)name forId:(NSInteger)nodeId {
    auto el = [self _elementForId:nodeId];
    if (!el || !name.length) return;
    std::string lower = WKLHLower(name.UTF8String);
    _removedAttrs[el.get()].insert(lower);
    el->set_attr(lower.c_str(), "");
    [self _refreshElementStylesAndRenderTree:el];
}

- (NSString *)inlineStyleNamed:(NSString *)kebabProperty forId:(NSInteger)nodeId {
    auto el = [self _elementForId:nodeId];
    if (!el || !kebabProperty.length) return @"";
    std::string prop = WKLHLower(kebabProperty.UTF8String);
    auto map = WKLHParseInlineStyle(el->get_attr("style"));
    auto it = map.find(prop);
    if (it == map.end()) return @"";
    return [NSString stringWithUTF8String:it->second.c_str()] ?: @"";
}

- (void)setInlineStyleNamed:(NSString *)kebabProperty value:(NSString *)value forId:(NSInteger)nodeId {
    auto el = [self _elementForId:nodeId];
    if (!el || !kebabProperty.length) return;
    std::string prop = WKLHLower(kebabProperty.UTF8String);
    std::string val = value ? WKLHTrim(value.UTF8String) : std::string("");
    auto map = WKLHParseInlineStyle(el->get_attr("style"));
    if (val.empty()) {
        map.erase(prop);
    } else {
        map[prop] = val;
    }
    std::string rebuilt = WKLHFormatInlineStyle(map);
    el->set_attr("style", rebuilt.c_str());
    [self _refreshElementStylesAndRenderTree:el];
}

#pragma mark - Layout Geometry & Computed Styles (Upstream litehtml)

- (NSDictionary *)boundingClientRectForId:(NSInteger)nodeId {
    auto el = [self _elementForId:nodeId];
    if (!el) {
        return @{ @"x": @0, @"y": @0, @"left": @0, @"top": @0, @"width": @0, @"height": @0, @"right": @0, @"bottom": @0 };
    }
    if (self.layoutDirty) {
        [self layoutForViewportSize:self.lastViewportSize];
    }
    litehtml::position pos = el->get_placement();
    return @{
        @"x": @((double)pos.x),
        @"y": @((double)pos.y),
        @"left": @((double)pos.x),
        @"top": @((double)pos.y),
        @"width": @((double)pos.width),
        @"height": @((double)pos.height),
        @"right": @((double)pos.right()),
        @"bottom": @((double)pos.bottom()),
    };
}

- (NSString *)computedStyleProperty:(NSString *)kebabProperty forId:(NSInteger)nodeId {
    auto el = [self _elementForId:nodeId];
    if (!el || !kebabProperty.length) return @"";
    if (self.layoutDirty) {
        [self layoutForViewportSize:self.lastViewportSize];
    }
    std::string prop = WKLHLower(kebabProperty.UTF8String);
    const litehtml::css_properties& css = el->css();

    if (prop == "color") {
        std::string s = WKLHFormatColor(css.get_color());
        return [NSString stringWithUTF8String:s.c_str()];
    }
    if (prop == "background-color") {
        std::string s = WKLHFormatColor(css.get_bg().m_color);
        return [NSString stringWithUTF8String:s.c_str()];
    }
    if (prop == "display") {
        return [NSString stringWithUTF8String:WKLHDisplayString(css.get_display())];
    }
    if (prop == "font-size") {
        return [NSString stringWithFormat:@"%gpx", (double)css.get_font_size()];
    }
    if (prop == "flex-direction") {
        switch (css.get_flex_direction()) {
        case litehtml::flex_direction_row: return @"row";
        case litehtml::flex_direction_row_reverse: return @"row-reverse";
        case litehtml::flex_direction_column: return @"column";
        case litehtml::flex_direction_column_reverse: return @"column-reverse";
        }
    }
    if (prop == "width") {
        litehtml::position pos = el->get_placement();
        return [NSString stringWithFormat:@"%gpx", (double)pos.width];
    }
    if (prop == "height") {
        litehtml::position pos = el->get_placement();
        return [NSString stringWithFormat:@"%gpx", (double)pos.height];
    }
    if (prop == "visibility") {
        switch (css.get_visibility()) {
        case litehtml::visibility_visible: return @"visible";
        case litehtml::visibility_hidden: return @"hidden";
        case litehtml::visibility_collapse: return @"collapse";
        }
    }
    if (prop == "text-align") {
        switch (css.get_text_align()) {
        case litehtml::text_align_left: return @"left";
        case litehtml::text_align_right: return @"right";
        case litehtml::text_align_center: return @"center";
        case litehtml::text_align_justify: return @"justify";
        }
    }
    return [self inlineStyleNamed:kebabProperty forId:nodeId];
}

#pragma mark - Layout & CoreGraphics/CoreText Rendering

- (void)layoutForViewportSize:(CGSize)viewportSize {
    if (!_doc || !_container) return;
    CGFloat w = viewportSize.width > 0 ? viewportSize.width : 320.0;
    CGFloat h = viewportSize.height > 0 ? viewportSize.height : 240.0;
    self.lastViewportSize = CGSizeMake(w, h);
    _container->setViewportSize(self.lastViewportSize);
    _doc->render((litehtml::pixel_t)w);
    self.layoutDirty = NO;
}

- (void)renderInContext:(CGContextRef)ctx viewportSize:(CGSize)viewportSize clipRect:(CGRect)clipRect {
    if (!ctx) return;
    CGFloat w = viewportSize.width > 0 ? viewportSize.width : 320.0;
    CGFloat h = viewportSize.height > 0 ? viewportSize.height : 240.0;
    CGSize vp = CGSizeMake(w, h);

    if (self.layoutDirty ||
        fabs(self.lastViewportSize.width - vp.width) > 0.5 ||
        fabs(self.lastViewportSize.height - vp.height) > 0.5) {
        [self layoutForViewportSize:vp];
    }

    /* Default opaque white page canvas underneath HTML/body backgrounds */
    CGContextSaveGState(ctx);
    CGContextSetRGBFillColor(ctx, 1.0, 1.0, 1.0, 1.0);
    CGContextFillRect(ctx, CGRectMake(0, 0, w, h));

    if (_doc) {
        WKLHDrawContext dc;
        dc.ctx = ctx;
        dc.viewportWidth = w;
        dc.viewportHeight = h;
        dc.clipDepth = 0;

        litehtml::position clip(0, 0, (litehtml::pixel_t)w, (litehtml::pixel_t)h);
        if (!CGRectIsEmpty(clipRect) && !CGRectIsNull(clipRect)) {
            clip.x = (litehtml::pixel_t)fmax(0.0, clipRect.origin.x);
            clip.y = (litehtml::pixel_t)fmax(0.0, clipRect.origin.y);
            clip.width = (litehtml::pixel_t)fmin(w, clipRect.size.width);
            clip.height = (litehtml::pixel_t)fmin(h, clipRect.size.height);
        }
        _doc->draw((litehtml::uint_ptr)&dc, 0, 0, &clip);
    }

    CGContextRestoreGState(ctx);
}

@end
