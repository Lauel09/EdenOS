/* SPDX-License-Identifier: MPL-2.0 */
#import "WKLiteHTMLContainer.h"
#include <litehtml/el_style.h>
#include <litehtml/el_script.h>
#include <cctype>
#include <cmath>
#include <cstring>

namespace {

static inline CGRect WKLHToCGRect(const litehtml::position& pos, CGFloat vpH) {
    return CGRectMake((CGFloat)pos.x,
                      vpH - (CGFloat)pos.y - (CGFloat)pos.height,
                      (CGFloat)pos.width,
                      (CGFloat)pos.height);
}

static inline void WKLHSetFillColor(CGContextRef ctx, const litehtml::web_color& c) {
    CGContextSetRGBFillColor(ctx,
                             (CGFloat)c.red / 255.0,
                             (CGFloat)c.green / 255.0,
                             (CGFloat)c.blue / 255.0,
                             (CGFloat)c.alpha / 255.0);
}

static inline void WKLHSetStrokeColor(CGContextRef ctx, const litehtml::web_color& c) {
    CGContextSetRGBStrokeColor(ctx,
                               (CGFloat)c.red / 255.0,
                               (CGFloat)c.green / 255.0,
                               (CGFloat)c.blue / 255.0,
                               (CGFloat)c.alpha / 255.0);
}

static bool WKLHHasRadius(const litehtml::border_radiuses& r) {
    return r.top_left_x > 0 || r.top_left_y > 0 ||
           r.top_right_x > 0 || r.top_right_y > 0 ||
           r.bottom_right_x > 0 || r.bottom_right_y > 0 ||
           r.bottom_left_x > 0 || r.bottom_left_y > 0;
}

static CGPathRef WKLHCreateRoundedRectPath(CGRect rect, const litehtml::border_radiuses& r) {
    CGMutablePathRef path = CGPathCreateMutable();
    CGFloat x = CGRectGetMinX(rect);
    CGFloat y = CGRectGetMinY(rect);
    CGFloat w = CGRectGetWidth(rect);
    CGFloat h = CGRectGetHeight(rect);
    if (w <= 0 || h <= 0) {
        return path;
    }

    /* In bottom-up CG coordinates:
     * CG top (maxY) corresponds to CSS top; CG bottom (minY) corresponds to CSS bottom. */
    CGFloat tl = fmin(fmin((CGFloat)r.top_left_x, (CGFloat)r.top_left_y), fmin(w, h) * 0.5);
    CGFloat tr = fmin(fmin((CGFloat)r.top_right_x, (CGFloat)r.top_right_y), fmin(w, h) * 0.5);
    CGFloat br = fmin(fmin((CGFloat)r.bottom_right_x, (CGFloat)r.bottom_right_y), fmin(w, h) * 0.5);
    CGFloat bl = fmin(fmin((CGFloat)r.bottom_left_x, (CGFloat)r.bottom_left_y), fmin(w, h) * 0.5);

    CGPathMoveToPoint(path, NULL, x + bl, y);
    CGPathAddLineToPoint(path, NULL, x + w - br, y);
    if (br > 0) CGPathAddArcToPoint(path, NULL, x + w, y, x + w, y + br, br);
    CGPathAddLineToPoint(path, NULL, x + w, y + h - tr);
    if (tr > 0) CGPathAddArcToPoint(path, NULL, x + w, y + h, x + w - tr, y + h, tr);
    CGPathAddLineToPoint(path, NULL, x + tl, y + h);
    if (tl > 0) CGPathAddArcToPoint(path, NULL, x, y + h, x, y + h - tl, tl);
    CGPathAddLineToPoint(path, NULL, x, y + bl);
    if (bl > 0) CGPathAddArcToPoint(path, NULL, x, y, x + bl, y, bl);
    CGPathCloseSubpath(path);
    return path;
}

/* Custom <script> element so litehtml captures script bodies in document order */
class WKLHScriptElement : public litehtml::html_tag {
public:
    WKLHScriptElement(const std::shared_ptr<litehtml::document>& doc, WKLiteHTMLContainer* container)
        : litehtml::html_tag(doc), m_container(container) {}

    bool appendChild(const litehtml::element::ptr& el) override {
        if (el) {
            std::string chunk;
            el->get_text(chunk);
            m_scriptText += chunk;
            return litehtml::html_tag::appendChild(el);
        }
        return false;
    }

    void parse_attributes() override {
        if (m_container && !m_scriptText.empty()) {
            m_container->addScript(m_scriptText);
        }
    }

    const std::string& scriptText() const { return m_scriptText; }

private:
    WKLiteHTMLContainer* m_container;
    std::string m_scriptText;
};

/* Custom <style> element that delegates to litehtml::el_style AND records author CSS for dynamic DOM mutations */
class WKLHStyleElement : public litehtml::el_style {
public:
    WKLHStyleElement(const std::shared_ptr<litehtml::document>& doc, WKLiteHTMLContainer* container)
        : litehtml::el_style(doc), m_container(container) {}

    bool appendChild(const litehtml::element::ptr& el) override {
        if (el) {
            std::string chunk;
            el->get_text(chunk);
            m_cssCopy += chunk;
        }
        return litehtml::el_style::appendChild(el);
    }

    void parse_attributes() override {
        if (m_container && !m_cssCopy.empty()) {
            m_container->addAuthorStylesheet(m_cssCopy);
        }
        litehtml::el_style::parse_attributes();
    }

private:
    WKLiteHTMLContainer* m_container;
    std::string m_cssCopy;
};

static CTFontRef WKLHCreateCTFont(const litehtml::font_description& descr) {
    CGFloat sz = descr.size > 0 ? (CGFloat)descr.size : 16.0;
    bool bold = (descr.weight >= 600);
    bool italic = (descr.style == litehtml::font_style_italic);

    /* Check for monospace / serif / sans-serif hints in CSS font-family list */
    std::string lowerFam = descr.family;
    for (char& ch : lowerFam) ch = (char)std::tolower((unsigned char)ch);

    CTFontRef font = NULL;
    if (lowerFam.find("mono") != std::string::npos ||
        lowerFam.find("courier") != std::string::npos ||
        lowerFam.find("menlo") != std::string::npos) {
        CFStringRef name = bold ? CFSTR("Courier-Bold") : CFSTR("Courier");
        font = CTFontCreateWithName(name, sz, NULL);
    } else if (lowerFam.find("times") != std::string::npos ||
               (lowerFam.find("serif") != std::string::npos &&
                lowerFam.find("sans-serif") == std::string::npos)) {
        CFStringRef name = bold ? CFSTR("Times-Bold") : CFSTR("Times-Roman");
        font = CTFontCreateWithName(name, sz, NULL);
    }

    if (!font) {
        CFStringRef primary = bold ? (italic ? CFSTR("Inter-BoldItalic") : CFSTR("Inter-Bold"))
                                   : (italic ? CFSTR("Inter-Italic") : CFSTR("Inter-Regular"));
        font = CTFontCreateWithName(primary, sz, NULL);
    }
    if (!font) {
        CFStringRef fallback = bold ? CFSTR("Helvetica-Bold") : CFSTR("Helvetica");
        font = CTFontCreateWithName(fallback, sz, NULL);
    }
    if (!font) {
        font = CTFontCreateWithName(CFSTR("Helvetica"), sz, NULL);
    }
    return font;
}

static void WKLHDrawBorderEdge(CGContextRef ctx,
                               CGPoint p1,
                               CGPoint p2,
                               const litehtml::border& b) {
    if (b.width <= 0 || b.style == litehtml::border_style_none || b.style == litehtml::border_style_hidden) {
        return;
    }
    if (b.color.alpha == 0) return;

    CGContextSaveGState(ctx);
    WKLHSetStrokeColor(ctx, b.color);
    CGContextSetLineWidth(ctx, (CGFloat)b.width);
    CGContextSetLineCap(ctx, kCGLineCapButt);

    if (b.style == litehtml::border_style_dashed) {
        CGFloat dash[2] = { fmax(2.0, (CGFloat)b.width * 3.0), fmax(2.0, (CGFloat)b.width * 2.0) };
        CGContextSetLineDash(ctx, 0.0, dash, 2);
    } else if (b.style == litehtml::border_style_dotted) {
        CGFloat dot[2] = { fmax(1.0, (CGFloat)b.width), fmax(1.0, (CGFloat)b.width) };
        CGContextSetLineDash(ctx, 0.0, dot, 2);
    }

    CGContextBeginPath(ctx);
    CGContextMoveToPoint(ctx, p1.x, p1.y);
    CGContextAddLineToPoint(ctx, p2.x, p2.y);
    CGContextStrokePath(ctx);
    CGContextRestoreGState(ctx);
}

} // anonymous namespace

WKLiteHTMLContainer::WKLiteHTMLContainer(NSURL *baseURL,
                                         WKWebViewConfiguration *config,
                                         WKWebView *webView)
    : m_viewport(CGSizeMake(320.0, 240.0)),
      m_baseURL(baseURL.absoluteString ? baseURL.absoluteString.UTF8String : "about:blank"),
      m_webView(webView),
      m_config(config) {
}

WKLiteHTMLContainer::~WKLiteHTMLContainer() {
    for (auto& kv : m_imageCache) {
        if (kv.second) {
            CGImageRelease(kv.second);
        }
    }
    m_imageCache.clear();
}

void WKLiteHTMLContainer::setViewportSize(CGSize vp) {
    if (vp.width > 0 && vp.height > 0) {
        m_viewport = vp;
    }
}

#pragma mark - Font & Text

litehtml::uint_ptr WKLiteHTMLContainer::create_font(const litehtml::font_description& descr,
                                                    const litehtml::document* /*doc*/,
                                                    litehtml::font_metrics* fm) {
    WKLHFontHandle* fh = new WKLHFontHandle();
    fh->size = descr.size > 0 ? (float)descr.size : 16.0f;
    fh->ctFont = WKLHCreateCTFont(descr);
    fh->decorationLine = descr.decoration_line;
    fh->decorationStyle = descr.decoration_style;
    fh->decorationColor = descr.decoration_color;

    CGFloat asc = fh->ctFont ? CTFontGetAscent(fh->ctFont) : 0.0;
    CGFloat desc = fh->ctFont ? CTFontGetDescent(fh->ctFont) : 0.0;
    CGFloat lead = fh->ctFont ? CTFontGetLeading(fh->ctFont) : 0.0;
    if (asc <= 0.0) asc = fh->size * 0.80;
    if (desc <= 0.0) desc = fh->size * 0.20;
    fh->ascent = (float)asc;
    fh->descent = (float)desc;

    if (fm) {
        fm->font_size = fh->size;
        fm->ascent = fh->ascent;
        fm->descent = fh->descent;
        fm->height = (litehtml::pixel_t)ceilf(fh->ascent + fh->descent + (float)lead);
        if (fm->height < fh->size) fm->height = fh->size;
        CGFloat xh = fh->ctFont ? CTFontGetXHeight(fh->ctFont) : 0.0;
        fm->x_height = (xh > 0.0) ? (litehtml::pixel_t)xh : (fh->size * 0.5f);
        fm->ch_width = text_width("0", (litehtml::uint_ptr)fh);
        if (fm->ch_width <= 0) fm->ch_width = fh->size * 0.55f;
        fm->draw_spaces = true;
        fm->sub_shift = fh->size / 5.0f;
        fm->super_shift = fh->size / 3.0f;
    }

    return (litehtml::uint_ptr)fh;
}

void WKLiteHTMLContainer::delete_font(litehtml::uint_ptr hFont) {
    if (!hFont) return;
    WKLHFontHandle* fh = reinterpret_cast<WKLHFontHandle*>(hFont);
    fh->ctFont = nil;
    delete fh;
}

litehtml::pixel_t WKLiteHTMLContainer::text_width(const char* text, litehtml::uint_ptr hFont) {
    if (!text || !text[0]) return 0;
    WKLHFontHandle* fh = reinterpret_cast<WKLHFontHandle*>(hFont);
    float sz = (fh && fh->size > 0) ? fh->size : 16.0f;
    if (!fh || !fh->ctFont) {
        return (litehtml::pixel_t)(strlen(text) * sz * 0.55f);
    }

    @autoreleasepool {
        NSString *str = [NSString stringWithUTF8String:text];
        if (!str) {
            str = [[NSString alloc] initWithBytes:text length:strlen(text) encoding:NSISOLatin1StringEncoding];
        }
        if (!str.length) return 0;

        const void *keys[] = { kCTFontAttributeName };
        const void *vals[] = { (__bridge const void *)fh->ctFont };
        CFDictionaryRef attrs = CFDictionaryCreate(kCFAllocatorDefault, keys, vals, 1,
                                                   &kCFTypeDictionaryKeyCallBacks,
                                                   &kCFTypeDictionaryValueCallBacks);
        CFAttributedStringRef astr = CFAttributedStringCreate(kCFAllocatorDefault, (__bridge CFStringRef)str, attrs);
        CTLineRef line = astr ? CTLineCreateWithAttributedString(astr) : NULL;
        CGFloat w = 0.0;
        if (line) {
            CGFloat asc = 0, desc = 0, lead = 0;
            w = CTLineGetTypographicBounds(line, &asc, &desc, &lead);
            CFRelease(line);
        }
        if (astr) CFRelease(astr);
        if (attrs) CFRelease(attrs);
        if (w <= 0.0) {
            w = (CGFloat)str.length * (CGFloat)sz * 0.55;
        }
        return (litehtml::pixel_t)w;
    }
}

void WKLiteHTMLContainer::draw_text(litehtml::uint_ptr hdc,
                                    const char* text,
                                    litehtml::uint_ptr hFont,
                                    litehtml::web_color color,
                                    const litehtml::position& pos) {
    WKLHDrawContext* dc = reinterpret_cast<WKLHDrawContext*>(hdc);
    if (!dc || !dc->ctx || !text || !text[0]) return;
    WKLHFontHandle* fh = reinterpret_cast<WKLHFontHandle*>(hFont);
    if (!fh || !fh->ctFont) return;

    @autoreleasepool {
        NSString *str = [NSString stringWithUTF8String:text];
        if (!str) {
            str = [[NSString alloc] initWithBytes:text length:strlen(text) encoding:NSISOLatin1StringEncoding];
        }
        if (!str.length) return;

        CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
        CGFloat comps[4] = {
            (CGFloat)color.red / 255.0,
            (CGFloat)color.green / 255.0,
            (CGFloat)color.blue / 255.0,
            (CGFloat)color.alpha / 255.0
        };
        CGColorRef fgColor = CGColorCreate(cs, comps);
        CGColorSpaceRelease(cs);

        const void *keys[] = { kCTFontAttributeName, kCTForegroundColorAttributeName };
        const void *vals[] = { (__bridge const void *)fh->ctFont, (const void *)fgColor };
        CFDictionaryRef attrs = CFDictionaryCreate(kCFAllocatorDefault, keys, vals, 2,
                                                   &kCFTypeDictionaryKeyCallBacks,
                                                   &kCFTypeDictionaryValueCallBacks);
        CFAttributedStringRef astr = CFAttributedStringCreate(kCFAllocatorDefault, (__bridge CFStringRef)str, attrs);
        CTLineRef line = astr ? CTLineCreateWithAttributedString(astr) : NULL;

        if (line) {
            CGContextSaveGState(dc->ctx);
            WKLHSetFillColor(dc->ctx, color);
            CGContextSetTextMatrix(dc->ctx, CGAffineTransformIdentity);

            CGFloat baselineFromTop = (CGFloat)pos.y + (CGFloat)fh->ascent;
            CGFloat cgY = dc->viewportHeight - baselineFromTop;
            CGContextSetTextPosition(dc->ctx, (CGFloat)pos.x, cgY);
            CTLineDraw(line, dc->ctx);

            if (fh->decorationLine != litehtml::text_decoration_line_none) {
                litehtml::web_color dcol = fh->decorationColor.is_current_color ? color : fh->decorationColor;
                WKLHSetStrokeColor(dc->ctx, dcol);
                CGContextSetLineWidth(dc->ctx, fmax(1.0, (CGFloat)fh->size / 14.0));
                if (fh->decorationLine & litehtml::text_decoration_line_underline) {
                    CGFloat uy = cgY - fmax(1.0, (CGFloat)fh->descent * 0.4);
                    CGContextBeginPath(dc->ctx);
                    CGContextMoveToPoint(dc->ctx, (CGFloat)pos.x, uy);
                    CGContextAddLineToPoint(dc->ctx, (CGFloat)pos.right(), uy);
                    CGContextStrokePath(dc->ctx);
                }
                if (fh->decorationLine & litehtml::text_decoration_line_line_through) {
                    CGFloat sy = cgY + (CGFloat)fh->ascent * 0.35;
                    CGContextBeginPath(dc->ctx);
                    CGContextMoveToPoint(dc->ctx, (CGFloat)pos.x, sy);
                    CGContextAddLineToPoint(dc->ctx, (CGFloat)pos.right(), sy);
                    CGContextStrokePath(dc->ctx);
                }
                if (fh->decorationLine & litehtml::text_decoration_line_overline) {
                    CGFloat oy = cgY + (CGFloat)fh->ascent;
                    CGContextBeginPath(dc->ctx);
                    CGContextMoveToPoint(dc->ctx, (CGFloat)pos.x, oy);
                    CGContextAddLineToPoint(dc->ctx, (CGFloat)pos.right(), oy);
                    CGContextStrokePath(dc->ctx);
                }
            }

            CGContextRestoreGState(dc->ctx);
            CFRelease(line);
        }

        if (astr) CFRelease(astr);
        if (attrs) CFRelease(attrs);
        if (fgColor) CGColorRelease(fgColor);
    }
}

litehtml::pixel_t WKLiteHTMLContainer::pt_to_px(float pt) const {
    return (litehtml::pixel_t)(pt * 96.0f / 72.0f);
}

litehtml::pixel_t WKLiteHTMLContainer::get_default_font_size() const {
    return 16.0f;
}

const char* WKLiteHTMLContainer::get_default_font_name() const {
    return "Inter, Helvetica, sans-serif";
}

#pragma mark - Backgrounds, Borders, Gradients, List Markers

void WKLiteHTMLContainer::draw_solid_fill(litehtml::uint_ptr hdc,
                                          const litehtml::background_layer& layer,
                                          const litehtml::web_color& color) {
    WKLHDrawContext* dc = reinterpret_cast<WKLHDrawContext*>(hdc);
    if (!dc || !dc->ctx || color.alpha == 0) return;

    CGContextSaveGState(dc->ctx);
    WKLHSetFillColor(dc->ctx, color);

    if (layer.is_root) {
        CGContextFillRect(dc->ctx, CGRectMake(0, 0, dc->viewportWidth, dc->viewportHeight));
        CGContextRestoreGState(dc->ctx);
        return;
    }

    if (layer.clip_box.width > 0 && layer.clip_box.height > 0) {
        CGContextClipToRect(dc->ctx, WKLHToCGRect(layer.clip_box, dc->viewportHeight));
    }

    CGRect box = WKLHToCGRect(layer.border_box, dc->viewportHeight);
    if (WKLHHasRadius(layer.border_radius)) {
        CGPathRef path = WKLHCreateRoundedRectPath(box, layer.border_radius);
        CGContextAddPath(dc->ctx, path);
        CGContextFillPath(dc->ctx);
        CGPathRelease(path);
    } else {
        CGContextFillRect(dc->ctx, box);
    }
    CGContextRestoreGState(dc->ctx);
}

void WKLiteHTMLContainer::draw_linear_gradient(litehtml::uint_ptr hdc,
                                               const litehtml::background_layer& layer,
                                               const litehtml::background_layer::linear_gradient& gradient) {
    WKLHDrawContext* dc = reinterpret_cast<WKLHDrawContext*>(hdc);
    if (!dc || !dc->ctx || gradient.color_points.empty()) return;

    size_t n = gradient.color_points.size();
    std::vector<CGFloat> comps(n * 4);
    std::vector<CGFloat> locs(n);
    for (size_t i = 0; i < n; i++) {
        const auto& cp = gradient.color_points[i];
        comps[i * 4 + 0] = (CGFloat)cp.color.red / 255.0;
        comps[i * 4 + 1] = (CGFloat)cp.color.green / 255.0;
        comps[i * 4 + 2] = (CGFloat)cp.color.blue / 255.0;
        comps[i * 4 + 3] = (CGFloat)cp.color.alpha / 255.0;
        locs[i] = (CGFloat)cp.offset;
    }

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGGradientRef cgGrad = WKLHGradientCreateWithColorComponents(cs, comps.data(), locs.data(), n);
    CGColorSpaceRelease(cs);
    if (!cgGrad) return;

    CGContextSaveGState(dc->ctx);
    CGRect clipRect = WKLHToCGRect(layer.border_box, dc->viewportHeight);
    if (WKLHHasRadius(layer.border_radius)) {
        CGPathRef path = WKLHCreateRoundedRectPath(clipRect, layer.border_radius);
        CGContextAddPath(dc->ctx, path);
        CGContextClip(dc->ctx);
        CGPathRelease(path);
    } else {
        CGContextClipToRect(dc->ctx, clipRect);
    }

    CGPoint startPt = CGPointMake((CGFloat)gradient.start.x, dc->viewportHeight - (CGFloat)gradient.start.y);
    CGPoint endPt   = CGPointMake((CGFloat)gradient.end.x,   dc->viewportHeight - (CGFloat)gradient.end.y);
    CGContextDrawLinearGradient(dc->ctx, cgGrad, startPt, endPt,
                                kCGGradientDrawsBeforeStartLocation | kCGGradientDrawsAfterEndLocation);
    CGContextRestoreGState(dc->ctx);
    WKLHGradientRelease(cgGrad);
}

void WKLiteHTMLContainer::draw_radial_gradient(litehtml::uint_ptr hdc,
                                               const litehtml::background_layer& layer,
                                               const litehtml::background_layer::radial_gradient& gradient) {
    WKLHDrawContext* dc = reinterpret_cast<WKLHDrawContext*>(hdc);
    if (!dc || !dc->ctx || gradient.color_points.empty()) return;

    size_t n = gradient.color_points.size();
    std::vector<CGFloat> comps(n * 4);
    std::vector<CGFloat> locs(n);
    for (size_t i = 0; i < n; i++) {
        const auto& cp = gradient.color_points[i];
        comps[i * 4 + 0] = (CGFloat)cp.color.red / 255.0;
        comps[i * 4 + 1] = (CGFloat)cp.color.green / 255.0;
        comps[i * 4 + 2] = (CGFloat)cp.color.blue / 255.0;
        comps[i * 4 + 3] = (CGFloat)cp.color.alpha / 255.0;
        locs[i] = (CGFloat)cp.offset;
    }

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGGradientRef cgGrad = WKLHGradientCreateWithColorComponents(cs, comps.data(), locs.data(), n);
    CGColorSpaceRelease(cs);
    if (!cgGrad) return;

    CGContextSaveGState(dc->ctx);
    CGRect clipRect = WKLHToCGRect(layer.border_box, dc->viewportHeight);
    CGContextClipToRect(dc->ctx, clipRect);
    CGPoint center = CGPointMake((CGFloat)gradient.position.x, dc->viewportHeight - (CGFloat)gradient.position.y);
    CGFloat radius = fmax((CGFloat)gradient.radius.x, (CGFloat)gradient.radius.y);
    CGContextDrawRadialGradient(dc->ctx, cgGrad, center, 0.0, center, radius,
                                kCGGradientDrawsBeforeStartLocation | kCGGradientDrawsAfterEndLocation);
    CGContextRestoreGState(dc->ctx);
    WKLHGradientRelease(cgGrad);
}

void WKLiteHTMLContainer::draw_conic_gradient(litehtml::uint_ptr hdc,
                                              const litehtml::background_layer& layer,
                                              const litehtml::background_layer::conic_gradient& gradient) {
    if (!gradient.color_points.empty()) {
        draw_solid_fill(hdc, layer, gradient.color_points.front().color);
    }
}

void WKLiteHTMLContainer::draw_borders(litehtml::uint_ptr hdc,
                                       const litehtml::borders& borders,
                                       const litehtml::position& draw_pos,
                                       bool /*root*/) {
    WKLHDrawContext* dc = reinterpret_cast<WKLHDrawContext*>(hdc);
    if (!dc || !dc->ctx) return;

    CGRect r = WKLHToCGRect(draw_pos, dc->viewportHeight);
    CGFloat x1 = CGRectGetMinX(r);
    CGFloat y1 = CGRectGetMinY(r); /* bottom in CSS */
    CGFloat x2 = CGRectGetMaxX(r);
    CGFloat y2 = CGRectGetMaxY(r); /* top in CSS */

    /* Uniform solid rounded border fast-path */
    if (WKLHHasRadius(borders.radius) &&
        borders.top.width > 0 &&
        borders.top.width == borders.right.width &&
        borders.top.width == borders.bottom.width &&
        borders.top.width == borders.left.width &&
        borders.top.color == borders.right.color &&
        borders.top.color == borders.bottom.color &&
        borders.top.color == borders.left.color) {
        CGContextSaveGState(dc->ctx);
        WKLHSetStrokeColor(dc->ctx, borders.top.color);
        CGFloat bw = (CGFloat)borders.top.width;
        CGRect inset = CGRectInset(r, bw * 0.5, bw * 0.5);
        CGPathRef path = WKLHCreateRoundedRectPath(inset, borders.radius);
        CGContextAddPath(dc->ctx, path);
        CGContextSetLineWidth(dc->ctx, bw);
        CGContextStrokePath(dc->ctx);
        CGPathRelease(path);
        CGContextRestoreGState(dc->ctx);
        return;
    }

    if (borders.top.width > 0) {
        CGFloat half = (CGFloat)borders.top.width * 0.5;
        WKLHDrawBorderEdge(dc->ctx, CGPointMake(x1, y2 - half), CGPointMake(x2, y2 - half), borders.top);
    }
    if (borders.bottom.width > 0) {
        CGFloat half = (CGFloat)borders.bottom.width * 0.5;
        WKLHDrawBorderEdge(dc->ctx, CGPointMake(x1, y1 + half), CGPointMake(x2, y1 + half), borders.bottom);
    }
    if (borders.left.width > 0) {
        CGFloat half = (CGFloat)borders.left.width * 0.5;
        WKLHDrawBorderEdge(dc->ctx, CGPointMake(x1 + half, y1), CGPointMake(x1 + half, y2), borders.left);
    }
    if (borders.right.width > 0) {
        CGFloat half = (CGFloat)borders.right.width * 0.5;
        WKLHDrawBorderEdge(dc->ctx, CGPointMake(x2 - half, y1), CGPointMake(x2 - half, y2), borders.right);
    }
}

void WKLiteHTMLContainer::draw_list_marker(litehtml::uint_ptr hdc, const litehtml::list_marker& marker) {
    WKLHDrawContext* dc = reinterpret_cast<WKLHDrawContext*>(hdc);
    if (!dc || !dc->ctx) return;

    CGRect r = WKLHToCGRect(marker.pos, dc->viewportHeight);
    CGContextSaveGState(dc->ctx);
    WKLHSetFillColor(dc->ctx, marker.color);
    WKLHSetStrokeColor(dc->ctx, marker.color);

    switch (marker.marker_type) {
    case litehtml::list_style_type_disc:
        CGContextFillEllipseInRect(dc->ctx, r);
        break;
    case litehtml::list_style_type_circle:
        CGContextSetLineWidth(dc->ctx, 1.0);
        CGContextStrokeEllipseInRect(dc->ctx, r);
        break;
    case litehtml::list_style_type_square:
        CGContextFillRect(dc->ctx, r);
        break;
    default:
        break;
    }
    CGContextRestoreGState(dc->ctx);
}

#pragma mark - Subresource Fetching (CFNetwork / NSURLSession / WKURLSchemeHandler / ImageIO)

NSURL *WKLiteHTMLContainer::resolveURL(const char* url, const char* baseurl) const {
    if (!url || !url[0]) return nil;
    NSString *urlStr = [NSString stringWithUTF8String:url];
    if (!urlStr.length) return nil;

    const char* effectiveBase = (baseurl && baseurl[0]) ? baseurl : m_baseURL.c_str();
    NSURL *base = (effectiveBase && effectiveBase[0])
        ? [NSURL URLWithString:[NSString stringWithUTF8String:effectiveBase]]
        : nil;
    NSURL *resolved = base ? [NSURL URLWithString:urlStr relativeToURL:base] : [NSURL URLWithString:urlStr];
    return resolved.absoluteURL ?: resolved;
}

NSData *WKLiteHTMLContainer::fetchResourceSync(NSURL *url) const {
    if (!url) return nil;
    NSString *scheme = [url.scheme lowercaseString] ?: @"";

    if ([scheme isEqualToString:@"data"]) {
        NSString *abs = url.absoluteString ?: @"";
        NSRange comma = [abs rangeOfString:@","];
        if (comma.location == NSNotFound) return nil;
        NSString *meta = [abs substringToIndex:comma.location];
        NSString *payload = [abs substringFromIndex:comma.location + 1];
        if ([meta rangeOfString:@";base64" options:NSCaseInsensitiveSearch].location != NSNotFound) {
            return [[NSData alloc] initWithBase64EncodedString:payload
                                                       options:NSDataBase64DecodingIgnoreUnknownCharacters];
        }
        NSString *decoded = [payload stringByRemovingPercentEncoding] ?: payload;
        return [decoded dataUsingEncoding:NSUTF8StringEncoding];
    }

    if ([scheme isEqualToString:@"file"]) {
        return [NSData dataWithContentsOfURL:url];
    }

    if (m_config) {
        id<WKURLSchemeHandler> customHandler = [m_config urlSchemeHandlerForURLScheme:scheme];
        if (customHandler) {
            WKURLSchemeTaskImpl *task = [[WKURLSchemeTaskImpl alloc] initWithRequest:[NSURLRequest requestWithURL:url]];
            __block NSData *outData = nil;
            __block BOOL done = NO;
            task.onComplete = ^(NSURLResponse *resp, NSData *data, NSError *err) {
                (void)resp;
                if (!err) outData = data;
                done = YES;
            };
            [customHandler webView:m_webView startURLSchemeTask:task];
            NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:2.0];
            while (!done && [deadline timeIntervalSinceNow] > 0.0) {
                [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                         beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
            }
            return outData;
        }
    }

    if ([scheme isEqualToString:@"http"] || [scheme isEqualToString:@"https"]) {
        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        __block NSData *result = nil;
        NSURLSessionDataTask *task = [[NSURLSession sharedSession] dataTaskWithURL:url
                                                                 completionHandler:^(NSData *data, NSURLResponse *resp, NSError *err) {
            (void)resp;
            if (!err && data) result = data;
            dispatch_semaphore_signal(sem);
        }];
        [task resume];
        dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, (int64_t)(3 * NSEC_PER_SEC)));
        return result;
    }

    return nil;
}

CGImageRef WKLiteHTMLContainer::cachedImageForURL(const char* src, const char* baseurl) {
    @autoreleasepool {
        NSURL *resolved = resolveURL(src, baseurl);
        if (!resolved || !resolved.absoluteString.length) return NULL;
        std::string key(resolved.absoluteString.UTF8String);
        auto it = m_imageCache.find(key);
        if (it != m_imageCache.end()) {
            return it->second;
        }

        NSData *data = fetchResourceSync(resolved);
        CGImageRef img = NULL;
        if (data.length > 0) {
            CGImageSourceRef source = CGImageSourceCreateWithData((__bridge CFDataRef)data, NULL);
            if (source) {
                if (CGImageSourceGetCount(source) > 0) {
                    img = CGImageSourceCreateImageAtIndex(source, 0, NULL);
                }
                CFRelease(source);
            }
        }
        m_imageCache[key] = img;
        return img;
    }
}

void WKLiteHTMLContainer::load_image(const char* src, const char* baseurl, bool /*redraw_on_ready*/) {
    (void)cachedImageForURL(src, baseurl);
}

void WKLiteHTMLContainer::get_image_size(const char* src, const char* baseurl, litehtml::size& sz) {
    CGImageRef img = cachedImageForURL(src, baseurl);
    if (img) {
        sz.width = (litehtml::pixel_t)CGImageGetWidth(img);
        sz.height = (litehtml::pixel_t)CGImageGetHeight(img);
    } else {
        sz.width = 0;
        sz.height = 0;
    }
}

void WKLiteHTMLContainer::draw_image(litehtml::uint_ptr hdc,
                                     const litehtml::background_layer& layer,
                                     const std::string& url,
                                     const std::string& base_url) {
    WKLHDrawContext* dc = reinterpret_cast<WKLHDrawContext*>(hdc);
    if (!dc || !dc->ctx) return;
    CGImageRef img = cachedImageForURL(url.c_str(), base_url.c_str());
    if (!img) return;

    CGContextSaveGState(dc->ctx);
    if (layer.clip_box.width > 0 && layer.clip_box.height > 0) {
        CGContextClipToRect(dc->ctx, WKLHToCGRect(layer.clip_box, dc->viewportHeight));
    }
    CGRect dst = WKLHToCGRect(layer.origin_box.width > 0 ? layer.origin_box : layer.border_box,
                              dc->viewportHeight);
    CGContextDrawImage(dc->ctx, dst, img);
    CGContextRestoreGState(dc->ctx);
}

void WKLiteHTMLContainer::import_css(litehtml::string& text,
                                     const litehtml::string& url,
                                     litehtml::string& baseurl) {
    @autoreleasepool {
        NSURL *resolved = resolveURL(url.c_str(), baseurl.c_str());
        NSData *data = fetchResourceSync(resolved);
        if (data.length > 0) {
            NSString *css = [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding]
                ?: [[NSString alloc] initWithData:data encoding:NSISOLatin1StringEncoding];
            if (css) {
                text = css.UTF8String;
                addAuthorStylesheet(text);
                if (resolved.URLByDeletingLastPathComponent.absoluteString) {
                    baseurl = resolved.URLByDeletingLastPathComponent.absoluteString.UTF8String;
                }
            }
        }
    }
}

#pragma mark - Document Callbacks & Metadata

void WKLiteHTMLContainer::set_caption(const char* caption) {
    m_caption = caption ? caption : "";
}

void WKLiteHTMLContainer::set_base_url(const char* base_url) {
    if (base_url && base_url[0]) {
        m_baseURL = base_url;
    }
}

void WKLiteHTMLContainer::link(const std::shared_ptr<litehtml::document>& /*doc*/,
                               const litehtml::element::ptr& /*el*/) {
}

void WKLiteHTMLContainer::on_anchor_click(const char* /*url*/, const litehtml::element::ptr& /*el*/) {
}

void WKLiteHTMLContainer::on_mouse_event(const litehtml::element::ptr& /*el*/, litehtml::mouse_event /*event*/) {
}

void WKLiteHTMLContainer::set_cursor(const char* /*cursor*/) {
}

void WKLiteHTMLContainer::transform_text(litehtml::string& text, litehtml::text_transform tt) {
    if (text.empty()) return;
    switch (tt) {
    case litehtml::text_transform_uppercase:
        for (char& c : text) c = (char)std::toupper((unsigned char)c);
        break;
    case litehtml::text_transform_lowercase:
        for (char& c : text) c = (char)std::tolower((unsigned char)c);
        break;
    case litehtml::text_transform_capitalize: {
        bool wordStart = true;
        for (char& c : text) {
            if (std::isspace((unsigned char)c)) {
                wordStart = true;
            } else if (wordStart) {
                c = (char)std::toupper((unsigned char)c);
                wordStart = false;
            }
        }
        break;
    }
    default:
        break;
    }
}

void WKLiteHTMLContainer::set_clip(const litehtml::position& /*pos*/,
                                   const litehtml::border_radiuses& /*bdr_radius*/) {
    /* Handled per-layer in draw_solid_fill / draw_image; no-op when hdc is unavailable */
}

void WKLiteHTMLContainer::del_clip() {
}

void WKLiteHTMLContainer::get_viewport(litehtml::position& viewport) const {
    viewport.x = 0;
    viewport.y = 0;
    viewport.width = (litehtml::pixel_t)m_viewport.width;
    viewport.height = (litehtml::pixel_t)m_viewport.height;
}

litehtml::element::ptr WKLiteHTMLContainer::create_element(const char* tag_name,
                                                           const litehtml::string_map& /*attributes*/,
                                                           const std::shared_ptr<litehtml::document>& doc) {
    if (!tag_name) return nullptr;
    if (strcmp(tag_name, "script") == 0) {
        return std::make_shared<WKLHScriptElement>(doc, this);
    }
    if (strcmp(tag_name, "style") == 0) {
        return std::make_shared<WKLHStyleElement>(doc, this);
    }
    return nullptr;
}

void WKLiteHTMLContainer::get_media_features(litehtml::media_features& media) const {
    media.type = litehtml::media_type_screen;
    media.width = (litehtml::pixel_t)m_viewport.width;
    media.height = (litehtml::pixel_t)m_viewport.height;
    media.device_width = (litehtml::pixel_t)m_viewport.width;
    media.device_height = (litehtml::pixel_t)m_viewport.height;
    media.color = 8;
    media.color_index = 0;
    media.monochrome = 0;
    media.resolution = 96;
}

void WKLiteHTMLContainer::get_language(litehtml::string& language, litehtml::string& culture) const {
    language = "en";
    culture = "US";
}
