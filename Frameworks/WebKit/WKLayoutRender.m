/* SPDX-License-Identifier: MPL-2.0 */
#import "WKInternal.h"

#pragma mark - Text Measurement & Wrapping

static CTFontRef WKCreateFontForStyle(WKComputedStyle *style) {
    CGFloat sz = (style && style.fontSize > 0) ? style.fontSize : 16.0;
    BOOL bold = (style && style.fontBold);
    static NSMutableDictionary *sFontCache = nil;
    if (!sFontCache) {
        sFontCache = [NSMutableDictionary dictionary];
    }
    NSString *key = [NSString stringWithFormat:@"%d-%.1f", bold ? 1 : 0, (double)sz];
    id cached = sFontCache[key];
    if (cached) {
        return (CTFontRef)cached;
    }
    CFStringRef primary = bold ? CFSTR("Inter-Bold") : CFSTR("Inter-Regular");
    CTFontRef font = CTFontCreateWithName(primary, sz, NULL);
    if (!font) {
        font = CTFontCreateWithName(bold ? CFSTR("Helvetica-Bold") : CFSTR("Helvetica"), sz, NULL);
    }
    if (!font) {
        font = CTFontCreateWithName(CFSTR("Helvetica"), sz, NULL);
    }
    if (font) {
        sFontCache[key] = (id)font;
    }
    return font;
}

static NSString *WKCollapseWhitespace(NSString *raw) {
    if (!raw.length) return @"";
    NSMutableString *out = [NSMutableString stringWithCapacity:raw.length];
    BOOL inSpace = NO;
    for (NSUInteger i = 0; i < raw.length; i++) {
        unichar c = [raw characterAtIndex:i];
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
            if (!inSpace) {
                [out appendString:@" "];
                inSpace = YES;
            }
        } else {
            [out appendFormat:@"%C", c];
            inSpace = NO;
        }
    }
    return [out stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
}

static CGFloat WKMeasureLineWidth(NSString *text, WKComputedStyle *style) {
    if (!text.length) return 0.0;
    CGFloat sz = (style && style.fontSize > 0) ? style.fontSize : 16.0;
    CTFontRef font = WKCreateFontForStyle(style);
    if (!font) return (CGFloat)text.length * sz * 0.55;

    const void *keys[] = { kCTFontAttributeName };
    const void *vals[] = { (__bridge const void *)font };
    CFDictionaryRef attrs = CFDictionaryCreate(kCFAllocatorDefault, keys, vals, 1,
                                               &kCFTypeDictionaryKeyCallBacks,
                                               &kCFTypeDictionaryValueCallBacks);
    CFAttributedStringRef astr = CFAttributedStringCreate(kCFAllocatorDefault, (__bridge CFStringRef)text, attrs);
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
        w = (CGFloat)text.length * sz * 0.55;
    }
    return w;
}

static NSArray *WKWrapTextLines(NSString *text, CGFloat maxWidth, WKComputedStyle *style) {
    NSString *clean = WKCollapseWhitespace(text);
    if (!clean.length) return @[];
    if (maxWidth <= 20.0) return @[clean];

    NSArray *words = [clean componentsSeparatedByString:@" "];
    NSMutableArray *lines = [NSMutableArray array];
    NSMutableString *cur = [NSMutableString string];

    for (NSString *w in words) {
        if (!w.length) continue;
        NSString *candidate = cur.length ? [NSString stringWithFormat:@"%@ %@", cur, w] : w;
        if (cur.length > 0 && WKMeasureLineWidth(candidate, style) > maxWidth) {
            [lines addObject:[cur copy]];
            [cur setString:w];
        } else {
            [cur setString:candidate];
        }
    }
    if (cur.length > 0) {
        [lines addObject:[cur copy]];
    }
    return lines;
}

#pragma mark - Box-Model Layout

static CGFloat WKLayoutNode(WKDOMNode *node, CGFloat x, CGFloat y, CGFloat availWidth) {
    if (!node) return 0.0;
    WKComputedStyle *st = node.computedStyle ?: [[WKComputedStyle alloc] init];
    if (st.display == WKCSSDisplayNone) {
        node.layoutRect = CGRectZero;
        return 0.0;
    }

    if (node.nodeType == WKDOMNodeTypeText) {
        NSArray *lines = WKWrapTextLines(node.textValue, availWidth, st);
        if (lines.count == 0) {
            node.layoutRect = CGRectZero;
            return 0.0;
        }
        CGFloat lineH = ceil(st.fontSize * 1.35);
        CGFloat totalH = lineH * (CGFloat)lines.count;
        node.layoutRect = CGRectMake(x, y, availWidth, totalH);
        return totalH;
    }

    if (node.nodeType == WKDOMNodeTypeComment) {
        node.layoutRect = CGRectZero;
        return 0.0;
    }

    CGFloat boxX = x + st.marginLeft;
    CGFloat boxY = y + st.marginTop;
    CGFloat outerW = (st.width >= 0.0)
        ? (st.width + st.paddingLeft + st.paddingRight + st.borderWidth * 2.0)
        : fmax(0.0, availWidth - st.marginLeft - st.marginRight);
    CGFloat contentX = boxX + st.borderWidth + st.paddingLeft;
    CGFloat contentY = boxY + st.borderWidth + st.paddingTop;
    CGFloat contentW = fmax(0.0, outerW - st.borderWidth * 2.0 - st.paddingLeft - st.paddingRight);

    CGFloat contentH = 0.0;

    if (st.display == WKCSSDisplayFlex && !st.flexColumn) {
        /* Horizontal flex row */
        NSMutableArray *visible = [NSMutableArray array];
        for (WKDOMNode *ch in node.children) {
            if (ch.nodeType == WKDOMNodeTypeComment) continue;
            if (ch.nodeType == WKDOMNodeTypeText && WKCollapseWhitespace(ch.textValue).length == 0) continue;
            if (ch.computedStyle && ch.computedStyle.display == WKCSSDisplayNone) continue;
            [visible addObject:ch];
        }
        if (visible.count > 0) {
            CGFloat slotW = contentW / (CGFloat)visible.count;
            CGFloat curX = contentX;
            CGFloat maxH = 0.0;
            for (WKDOMNode *ch in visible) {
                CGFloat chAvailW = (ch.computedStyle && ch.computedStyle.width >= 0.0)
                    ? (ch.computedStyle.width + ch.computedStyle.paddingLeft + ch.computedStyle.paddingRight + ch.computedStyle.borderWidth * 2.0 + ch.computedStyle.marginLeft + ch.computedStyle.marginRight)
                    : slotW;
                CGFloat h = WKLayoutNode(ch, curX, contentY, chAvailW);
                if (h > maxH) maxH = h;
                curX += chAvailW;
            }
            contentH = maxH;
        }
    } else {
        /* Vertical block / flex-column flow */
        CGFloat curY = contentY;
        for (WKDOMNode *ch in node.children) {
            CGFloat h = WKLayoutNode(ch, contentX, curY, contentW);
            curY += h;
        }
        contentH = curY - contentY;
    }

    CGFloat finalInnerH = (st.height >= 0.0) ? st.height : contentH;
    CGFloat boxH = finalInnerH + st.paddingTop + st.paddingBottom + st.borderWidth * 2.0;

    node.layoutRect = CGRectMake(boxX, boxY, outerW, boxH);
    return st.marginTop + boxH + st.marginBottom;
}

void WKComputeLayout(WKDOMDocument *doc, CGSize viewportSize) {
    if (!doc) return;
    if (doc.layoutDirty) {
        [doc resolveStyles];
    }
    CGFloat w = viewportSize.width > 0 ? viewportSize.width : 320.0;
    CGFloat h = viewportSize.height > 0 ? viewportSize.height : 240.0;
    WKDOMNode *root = doc.bodyNode ?: doc.htmlNode ?: doc.rootNode;
    if (root) {
        WKLayoutNode(root, 0.0, 0.0, w);
        /* Ensure body covers at least viewport height if it has a background */
        if (root.layoutRect.size.height < h) {
            CGRect r = root.layoutRect;
            r.size.height = h;
            root.layoutRect = r;
        }
    }
    doc.layoutDirty = NO;
}

#pragma mark - CoreGraphics + CoreText Rendering

static void WKDrawTextNode(WKDOMNode *node, CGContextRef ctx, CGSize viewportSize) {
    WKComputedStyle *st = node.computedStyle ?: [[WKComputedStyle alloc] init];
    CGRect rect = node.layoutRect;
    if (rect.size.width <= 0 || rect.size.height <= 0) return;

    NSArray *lines = WKWrapTextLines(node.textValue, rect.size.width, st);
    if (lines.count == 0) return;

    CTFontRef font = WKCreateFontForStyle(st);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGFloat comps[4] = { st.color.r, st.color.g, st.color.b, st.color.a };
    CGColorRef fgColor = CGColorCreate(cs, comps);
    CGColorSpaceRelease(cs);

    CGFloat lineH = ceil(st.fontSize * 1.35);
    CGFloat yTop = rect.origin.y;

    CGContextSaveGState(ctx);
    CGContextSetRGBFillColor(ctx, st.color.r, st.color.g, st.color.b, st.color.a);
    CGContextSetTextMatrix(ctx, CGAffineTransformIdentity);

    for (NSString *lineStr in lines) {
        const void *keys[] = { kCTFontAttributeName, kCTForegroundColorAttributeName };
        const void *vals[] = { (__bridge const void *)font, fgColor };
        CFDictionaryRef attrs = CFDictionaryCreate(kCFAllocatorDefault, keys, vals, 2,
                                                   &kCFTypeDictionaryKeyCallBacks,
                                                   &kCFTypeDictionaryValueCallBacks);
        CFAttributedStringRef astr = CFAttributedStringCreate(kCFAllocatorDefault, (__bridge CFStringRef)lineStr, attrs);
        CTLineRef ctLine = astr ? CTLineCreateWithAttributedString(astr) : NULL;
        if (ctLine) {
            CGFloat asc = 0, desc = 0, lead = 0;
            CGFloat lw = CTLineGetTypographicBounds(ctLine, &asc, &desc, &lead);
            CGFloat drawX = rect.origin.x;
            if (st.textAlign == WKCSSTextAlignCenter && lw < rect.size.width) {
                drawX += (rect.size.width - lw) * 0.5;
            } else if (st.textAlign == WKCSSTextAlignRight && lw < rect.size.width) {
                drawX += (rect.size.width - lw);
            }
            CGFloat baselineFromTop = yTop + (asc > 0 ? asc : st.fontSize * 0.85);
            CGFloat cgY = viewportSize.height - baselineFromTop;
            CGContextSetTextPosition(ctx, drawX, cgY);
            CTLineDraw(ctLine, ctx);
            CFRelease(ctLine);
        }
        if (astr) CFRelease(astr);
        if (attrs) CFRelease(attrs);
        yTop += lineH;
    }

    CGContextRestoreGState(ctx);
    if (fgColor) CGColorRelease(fgColor);
}

static void WKPaintNode(WKDOMNode *node, CGContextRef ctx, CGSize viewportSize) {
    if (!node) return;
    WKComputedStyle *st = node.computedStyle;
    if (st && st.display == WKCSSDisplayNone) return;

    if (node.nodeType == WKDOMNodeTypeText) {
        WKDrawTextNode(node, ctx, viewportSize);
        return;
    }

    if (node.nodeType == WKDOMNodeTypeElement && st) {
        CGRect r = node.layoutRect;
        if (r.size.width > 0 && r.size.height > 0) {
            CGRect cgRect = CGRectMake(r.origin.x,
                                       viewportSize.height - r.origin.y - r.size.height,
                                       r.size.width,
                                       r.size.height);
            if (st.backgroundColor.valid && st.backgroundColor.a > 0.0) {
                CGContextSaveGState(ctx);
                CGContextSetRGBFillColor(ctx,
                                         st.backgroundColor.r,
                                         st.backgroundColor.g,
                                         st.backgroundColor.b,
                                         st.backgroundColor.a);
                CGContextFillRect(ctx, cgRect);
                CGContextRestoreGState(ctx);
            }
            if (st.borderWidth > 0.0 && st.borderColor.valid && st.borderColor.a > 0.0) {
                CGContextSaveGState(ctx);
                CGContextSetRGBStrokeColor(ctx,
                                           st.borderColor.r,
                                           st.borderColor.g,
                                           st.borderColor.b,
                                           st.borderColor.a);
                CGFloat inset = st.borderWidth * 0.5;
                CGRect strokeRect = CGRectInset(cgRect, inset, inset);
                CGContextStrokeRectWithWidth(ctx, strokeRect, st.borderWidth);
                CGContextRestoreGState(ctx);
            }
        }
    }

    for (WKDOMNode *ch in node.children) {
        WKPaintNode(ch, ctx, viewportSize);
    }
}

void WKRenderDocumentInContext(WKDOMDocument *doc, CGContextRef ctx, CGSize viewportSize, CGRect clipRect) {
    if (!ctx) return;
    CGFloat w = viewportSize.width > 0 ? viewportSize.width : 320.0;
    CGFloat h = viewportSize.height > 0 ? viewportSize.height : 240.0;
    CGSize vp = CGSizeMake(w, h);

    /* Fill default opaque white canvas background (or body/html background if set) */
    WKCSSColor pageBg = { 1.0, 1.0, 1.0, 1.0, YES };
    if (doc) {
        if (doc.layoutDirty) {
            WKComputeLayout(doc, vp);
        }
        if (doc.htmlNode.computedStyle.backgroundColor.valid && doc.htmlNode.computedStyle.backgroundColor.a > 0.0) {
            pageBg = doc.htmlNode.computedStyle.backgroundColor;
        }
        if (doc.bodyNode.computedStyle.backgroundColor.valid && doc.bodyNode.computedStyle.backgroundColor.a > 0.0) {
            pageBg = doc.bodyNode.computedStyle.backgroundColor;
        }
    }

    CGContextSaveGState(ctx);
    CGContextSetRGBFillColor(ctx, pageBg.r, pageBg.g, pageBg.b, pageBg.a);
    CGContextFillRect(ctx, CGRectMake(0, 0, w, h));

    if (doc) {
        WKDOMNode *root = doc.bodyNode ?: doc.htmlNode ?: doc.rootNode;
        WKPaintNode(root, ctx, vp);
    }
    CGContextRestoreGState(ctx);
}
