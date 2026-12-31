/* SPDX-License-Identifier: MPL-2.0 */
#import "SSPaneViews.h"
#import "SSBackend.h"
#import "SSTheme.h"
#import <CoreFoundation/CoreFoundation.h>
#import <unistd.h>

/* ---- Shared UI Helper Functions ---- */

NSFont *SSUIFont(CGFloat size, NSFontWeight weight) {
    static NSMutableDictionary<NSString *, NSFont *> *sFontCache = nil;
    if (!sFontCache) {
        sFontCache = [NSMutableDictionary dictionary];
    }
    NSString *key = [NSString stringWithFormat:@"%.2f|%.3f", (double)size, (double)weight];
    NSFont *cached = sFontCache[key];
    if (cached)
        return cached;
    NSFont *f = nil;
    if ([NSFont respondsToSelector:@selector(systemFontOfSize:weight:)]) {
        f = [NSFont systemFontOfSize:size weight:weight];
    } else {
        f = (weight >= NSFontWeightSemibold) ? [NSFont boldSystemFontOfSize:size]
                                             : [NSFont systemFontOfSize:size];
    }
    if (f) {
        sFontCache[key] = f;
    }
    return f;
}

static NSTextField *SSMakeLabel(NSRect frame, NSString *text, CGFloat fontSize, NSFontWeight weight,
                                NSColor *color) {
    NSTextField *tf = [[NSTextField alloc] initWithFrame:frame];
    [tf setBezeled:NO];
    [tf setBordered:NO];
    [tf setDrawsBackground:NO];
    [tf setEditable:NO];
    [tf setSelectable:NO];
    [tf setStringValue:(text ?: @"")];
    [tf setFont:SSUIFont(fontSize, weight)];
    [tf setTextColor:(color ?: [NSColor labelColor])];
    return tf;
}

static SSFlippedView *SSMakeCard(NSRect frame) {
    SSTheme *th = [SSTheme currentTheme];
    SSFlippedView *card = [[SSFlippedView alloc] initWithFrame:frame];
    card.fillColor = th.cardBackground;
    card.borderColor = th.cardBorder;
    card.cornerRadius = 10.0;
    card.borderWidth = 1.0;
    [card setAutoresizingMask:NSViewWidthSizable];
    return card;
}

static NSView *SSMakeSeparator(NSRect frame) {
    SSFlippedView *sep = [[SSFlippedView alloc] initWithFrame:frame];
    sep.fillColor = [NSColor separatorColor];
    [sep setAutoresizingMask:NSViewWidthSizable];
    return sep;
}

/* Cross-SDK pixel-accurate aligned label (avoids Apple SDK vs EdenOS NSTextAlignment enum swap) */
@implementation SSAlignedLabelView

- (BOOL)isOpaque {
    return NO;
}

- (void)setStringValue:(NSString *)str {
    self.text = str ?: @"";
    [self setNeedsDisplay:YES];
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = [self bounds];
    NSString *s = self.text ?: @"";
    if (s.length == 0)
        return;
    NSDictionary *attrs = @{
        NSFontAttributeName : self.font ?: SSUIFont(13.0, NSFontWeightRegular),
        NSForegroundColorAttributeName : self.textColor ?: [NSColor labelColor]
    };
    NSSize sz = [s sizeWithAttributes:attrs];
    CGFloat x = 0.0;
    if (self.alignMode == 1) {
        x = floor((b.size.width - sz.width) * 0.5);
    } else if (self.alignMode == 2) {
        x = floor(b.size.width - sz.width);
    }
    if (x < 0.0)
        x = 0.0;
    CGFloat y = floor((b.size.height - sz.height) * 0.5);
    [s drawAtPoint:NSMakePoint(x, y) withAttributes:attrs];
}

@end

static SSAlignedLabelView *SSMakeAlignedLabel(NSRect frame, NSString *text, CGFloat fontSize,
                                              NSFontWeight weight, NSColor *color,
                                              NSInteger alignMode) {
    SSAlignedLabelView *lbl = [[SSAlignedLabelView alloc] initWithFrame:frame];
    lbl.text = text ?: @"";
    lbl.font = SSUIFont(fontSize, weight);
    lbl.textColor = color ?: [NSColor labelColor];
    lbl.alignMode = alignMode;
    return lbl;
}

void SSAddKeyValueRow(NSView *card, CGFloat y, CGFloat cardW, NSString *key, NSString *value,
                      BOOL addDivider) {
    /* Issue #100: draw both columns with the same centred label view and frame
     * geometry so the key and the value always share one centre line. */
    SSAlignedLabelView *k = SSMakeAlignedLabel(NSMakeRect(16, y + 10, 170, 20), key, 13.0,
                                               NSFontWeightRegular, [NSColor labelColor], 0);
    SSAlignedLabelView *v =
        SSMakeAlignedLabel(NSMakeRect(190, y + 10, cardW - 206, 20), value ?: @"—", 13.0,
                           NSFontWeightRegular, [NSColor secondaryLabelColor], 2);
    [v setAutoresizingMask:NSViewWidthSizable];
    [card addSubview:k];
    [card addSubview:v];
    if (addDivider) {
        [card addSubview:SSMakeSeparator(NSMakeRect(16, y + 39, cardW - 32, 1))];
    }
}

static void SSWakeMainRunLoopForPresent(void) {
    if (NSApp) {
        NSEvent *ev = [NSEvent otherEventWithType:NSEventTypeApplicationDefined
                                         location:NSZeroPoint
                                    modifierFlags:0
                                        timestamp:0
                                     windowNumber:0
                                          context:nil
                                          subtype:0
                                            data1:0
                                            data2:0];
        if (ev) {
            [NSApp postEvent:ev atStart:NO];
        }
        SEL wakeSel = NSSelectorFromString(@"_wakeUp");
        if ([NSApp respondsToSelector:wakeSel]) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
            [NSApp performSelector:wakeSel];
#pragma clang diagnostic pop
        }
    }
    CFRunLoopWakeUp(CFRunLoopGetMain());
}

static void SSPresentWindowForViewNow(NSView *view) {
    if (!view)
        return;
    NSWindow *win = [view window];
    if (!win || ![win isVisible]) {
        [view setNeedsDisplay:YES];
        return;
    }
    NSAppearance *app = [SSTheme currentAppearance];
    if (app) {
        [NSAppearance setCurrentAppearance:app];
    }
    [win disableFlushWindow];
    [view display];
    [win enableFlushWindow];
    [win flushWindow];
    [win setViewsNeedDisplay:NO];
    SSWakeMainRunLoopForPresent();
}

@interface SSToggleSwitch : NSSwitch {
    __weak id _ssTarget;
    SEL _ssAction;
    BOOL _ssDisabled;
}
@end

@implementation SSToggleSwitch
- (BOOL)isEnabled {
    return !_ssDisabled;
}
- (void)setEnabled:(BOOL)enabled {
    _ssDisabled = !enabled;
    [self setNeedsDisplay:YES];
}
- (id)target {
    return _ssTarget;
}
- (void)setTarget:(id)target {
    _ssTarget = target;
}
- (SEL)action {
    return _ssAction;
}
- (void)setAction:(SEL)action {
    _ssAction = action;
}
- (void)performClick:(id)sender {
    (void)sender;
    if (_ssDisabled)
        return;
    /* The action may rebuild the pane and release this switch synchronously
     * (clearRootSubviews), so keep self alive until the click has finished. */
    __attribute__((objc_precise_lifetime)) SSToggleSwitch *keepAlive = self;
    (void)keepAlive;
    [self setState:([self state] == NSControlStateValueOn ? NSControlStateValueOff
                                                          : NSControlStateValueOn)];
    [self setNeedsDisplay:YES];
    id target = _ssTarget;
    SEL action = _ssAction;
    if (target && action) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
        [target performSelector:action withObject:self];
#pragma clang diagnostic pop
    }
    if ([self window]) {
        SSPresentWindowForViewNow(self);
    }
}
- (BOOL)acceptsFirstMouse:(NSEvent *)event {
    (void)event;
    return YES;
}
- (void)mouseDown:(NSEvent *)event {
    (void)event;
    [self performClick:self];
}
- (void)mouseUp:(NSEvent *)event {
    (void)event;
}
- (void)rightMouseDown:(NSEvent *)event {
    (void)event;
}
- (void)rightMouseUp:(NSEvent *)event {
    (void)event;
}
- (BOOL)isOpaque {
    return NO;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = [self bounds];
    if (b.size.width < 12.0 || b.size.height < 10.0)
        return;

    BOOL isOn = ([self state] == NSControlStateValueOn);
    BOOL isDark = [SSTheme currentTheme].dark;
    CGFloat alphaMult = _ssDisabled ? 0.40 : 1.0;

    NSRect trackRect = NSInsetRect(b, 1.0, 1.0);
    CGFloat radius = trackRect.size.height * 0.5;
    NSBezierPath *trackPath = [NSBezierPath bezierPathWithRoundedRect:trackRect
                                                              xRadius:radius
                                                              yRadius:radius];

    if (isOn) {
        NSColor *accent =
            [[NSColor controlAccentColor] colorWithAlphaComponent:alphaMult];
        [accent setFill];
        [trackPath fill];
        [[[NSColor whiteColor] colorWithAlphaComponent:(isDark ? 0.22 : 0.14) * alphaMult]
            setStroke];
        [trackPath setLineWidth:0.75];
        [trackPath stroke];
    } else {
        NSColor *offFill = isDark ? [NSColor colorWithSRGBRed:0.30 green:0.29 blue:0.27 alpha:1.0]
                                  : [NSColor colorWithSRGBRed:0.82 green:0.80 blue:0.77 alpha:1.0];
        NSColor *offBorder = isDark
                                 ? [NSColor colorWithSRGBRed:0.68 green:0.66 blue:0.62 alpha:1.0]
                                 : [NSColor colorWithSRGBRed:0.56 green:0.54 blue:0.50 alpha:1.0];
        [[offBorder colorWithAlphaComponent:alphaMult] setFill];
        [trackPath fill];
        NSRect innerRect = NSInsetRect(trackRect, 1.25, 1.25);
        CGFloat innerR = innerRect.size.height * 0.5;
        NSBezierPath *innerPath = [NSBezierPath bezierPathWithRoundedRect:innerRect
                                                                  xRadius:innerR
                                                                  yRadius:innerR];
        [[offFill colorWithAlphaComponent:alphaMult] setFill];
        [innerPath fill];
    }

    CGFloat knobInset = 2.0;
    CGFloat knobD = MAX(6.0, trackRect.size.height - knobInset * 2.0);
    CGFloat knobX =
        isOn ? (NSMaxX(trackRect) - knobD - knobInset) : (NSMinX(trackRect) + knobInset);
    NSRect knobRect = NSMakeRect(knobX, NSMinY(trackRect) + knobInset, knobD, knobD);
    NSBezierPath *knobPath = [NSBezierPath bezierPathWithOvalInRect:knobRect];
    [[NSColor colorWithSRGBRed:0.98 green:0.98 blue:0.97 alpha:alphaMult] setFill];
    [knobPath fill];
    [[NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0
                         alpha:(isDark ? 0.35 : 0.18) * alphaMult] setStroke];
    [knobPath setLineWidth:0.75];
    [knobPath stroke];
}
@end

static NSSwitch *SSMakeSwitch(NSRect frame, BOOL on, id target, SEL action) {
    NSSwitch *sw = [[SSToggleSwitch alloc] initWithFrame:frame];
    [sw setState:(on ? NSControlStateValueOn : NSControlStateValueOff)];
    [sw setTarget:target];
    [sw setAction:action];
    [sw setAutoresizingMask:NSViewMinXMargin];
    return sw;
}

/* ---- Avatar Circle View (NON-FLIPPED) ---- */

@interface SSAvatarView : NSView
@property (nonatomic, copy) NSString *initials;
@property (nonatomic, strong) NSColor *circleColor;
@end

@implementation SSAvatarView

- (BOOL)isOpaque {
    return NO;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = NSInsetRect([self bounds], 1, 1);
    NSBezierPath *circle = [NSBezierPath bezierPathWithOvalInRect:b];

    NSColor *c1 = self.circleColor ?: [NSColor controlAccentColor];
    NSColor *c2 = [NSColor systemIndigoColor];
    NSGradient *grad = [[NSGradient alloc] initWithStartingColor:c1 endingColor:c2];
    [grad drawInBezierPath:circle angle:-90.0];

    [[[NSColor whiteColor] colorWithAlphaComponent:0.25] setStroke];
    [circle setLineWidth:0.75];
    [circle stroke];

    NSDictionary *attrs = @{
        NSFontAttributeName : SSUIFont(b.size.height * 0.40, NSFontWeightSemibold),
        NSForegroundColorAttributeName : [NSColor whiteColor]
    };
    NSString *txt = self.initials.length ? self.initials : @"U";
    NSSize sz = [txt sizeWithAttributes:attrs];
    NSPoint pt = NSMakePoint(floor(NSMidX(b) - sz.width * 0.5), floor(NSMidY(b) - sz.height * 0.5));
    [txt drawAtPoint:pt withAttributes:attrs];
}

@end

/* ---- About Emblem View (NON-FLIPPED for upright vector symbol) ---- */

@interface SSAboutEmblemView : NSView
@end

@implementation SSAboutEmblemView

- (BOOL)isOpaque {
    return NO;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = NSInsetRect([self bounds], 1, 1);
    NSBezierPath *bg = [NSBezierPath bezierPathWithRoundedRect:b xRadius:16.0 yRadius:16.0];
    NSGradient *grad = [[NSGradient alloc] initWithStartingColor:[NSColor systemBlueColor]
                                                     endingColor:[NSColor systemIndigoColor]];
    [grad drawInBezierPath:bg angle:-65.0];

    [[[NSColor whiteColor] colorWithAlphaComponent:0.28] setStroke];
    [bg setLineWidth:1.0];
    [bg stroke];

    NSImage *sym = SSSystemSymbolImage(@"desktopcomputer", 32.0, [NSColor whiteColor]);
    if (sym) {
        CGFloat sz = 32.0;
        NSRect r = NSMakeRect(floor(NSMidX(b) - sz * 0.5), floor(NSMidY(b) - sz * 0.5), sz, sz);
        [sym drawInRect:r
               fromRect:NSZeroRect
              operation:NSCompositingOperationSourceOver
               fraction:1.0];
    }
}

@end

/* ---- Light / Dark Appearance Preview Thumbnail (NON-FLIPPED) ---- */

@interface SSAppearanceSwatchView : NSView
@property (nonatomic, assign) BOOL previewDark;
@property (nonatomic, assign) BOOL selected;
@property (nonatomic, copy) NSString *title;
@property (nonatomic, weak) id target;
@property (nonatomic, assign) SEL action;
@end

@implementation SSAppearanceSwatchView

- (BOOL)isOpaque {
    return NO;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = [self bounds];
    NSRect thumb = NSMakeRect(5.0, 23.0, b.size.width - 10.0, b.size.height - 28.0);
    NSBezierPath *clipPath = [NSBezierPath bezierPathWithRoundedRect:thumb xRadius:7.5 yRadius:7.5];

    /* Crisp filled outer selection ring (immune to stroke clipping) */
    if (self.selected) {
        NSBezierPath *outerRing =
            [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(thumb, -3.5, -3.5)
                                            xRadius:10.5
                                            yRadius:10.5];
        [[NSColor controlAccentColor] setFill];
        [outerRing fill];
        NSBezierPath *innerGap =
            [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(thumb, -1.25, -1.25)
                                            xRadius:8.75
                                            yRadius:8.75];
        [[NSColor controlBackgroundColor] setFill];
        [innerGap fill];
    } else {
        NSBezierPath *outerBorder =
            [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(thumb, -1.0, -1.0)
                                            xRadius:8.5
                                            yRadius:8.5];
        [[NSColor separatorColor] setFill];
        [outerBorder fill];
    }

    [NSGraphicsContext saveGraphicsState];
    [clipPath addClip];

    /* Mini twilight desktop backdrop inside thumbnail */
    NSGradient *sky =
        self.previewDark
            ? [[NSGradient alloc] initWithColorsAndLocations:[NSColor colorWithSRGBRed:0.10
                                                                                 green:0.13
                                                                                  blue:0.26
                                                                                 alpha:1.0],
                                                             0.0,
                                                             [NSColor colorWithSRGBRed:0.26
                                                                                 green:0.20
                                                                                  blue:0.34
                                                                                 alpha:1.0],
                                                             0.55,
                                                             [NSColor colorWithSRGBRed:0.46
                                                                                 green:0.26
                                                                                  blue:0.28
                                                                                 alpha:1.0],
                                                             1.0, nil]
            : [[NSGradient alloc] initWithColorsAndLocations:[NSColor colorWithSRGBRed:0.24
                                                                                 green:0.38
                                                                                  blue:0.64
                                                                                 alpha:1.0],
                                                             0.0,
                                                             [NSColor colorWithSRGBRed:0.62
                                                                                 green:0.54
                                                                                  blue:0.68
                                                                                 alpha:1.0],
                                                             0.55,
                                                             [NSColor colorWithSRGBRed:0.96
                                                                                 green:0.66
                                                                                  blue:0.44
                                                                                 alpha:1.0],
                                                             1.0, nil];
    [sky drawInRect:thumb angle:-90.0];

    /* Mini menu bar strip at top */
    NSColor *mbCol = self.previewDark
                         ? [NSColor colorWithSRGBRed:0.13 green:0.12 blue:0.11 alpha:0.90]
                         : [NSColor colorWithSRGBRed:0.94 green:0.93 blue:0.90 alpha:0.92];
    [mbCol setFill];
    NSRectFillUsingOperation(NSMakeRect(thumb.origin.x, NSMaxY(thumb) - 7.0, thumb.size.width, 7.0),
                             NSCompositingOperationSourceOver);

    /* Mini Harmony window inside thumbnail */
    NSRect miniWin = NSMakeRect(thumb.origin.x + 12.0, thumb.origin.y + 6.0,
                                thumb.size.width - 20.0, thumb.size.height - 19.0);
    NSBezierPath *mwPath = [NSBezierPath bezierPathWithRoundedRect:miniWin xRadius:4.0 yRadius:4.0];
    NSColor *winBg = self.previewDark
                         ? [NSColor colorWithSRGBRed:0.11 green:0.106 blue:0.098 alpha:0.98]
                         : [NSColor colorWithSRGBRed:0.961 green:0.949 blue:0.925 alpha:0.98];
    [winBg setFill];
    [mwPath fill];

    /* Mini sidebar tint on left of mini-window */
    [NSGraphicsContext saveGraphicsState];
    [mwPath addClip];
    NSColor *sideBg = self.previewDark
                          ? [NSColor colorWithSRGBRed:0.082 green:0.078 blue:0.071 alpha:0.98]
                          : [NSColor colorWithSRGBRed:0.922 green:0.902 blue:0.863 alpha:0.98];
    [sideBg setFill];
    NSRectFill(NSMakeRect(miniWin.origin.x, miniWin.origin.y, 20.0, miniWin.size.height));

    /* Tiny Harmony geometric window controls (warm neutral rounded-square pills) */
    NSColor *ctrlFill = self.previewDark
                            ? [NSColor colorWithSRGBRed:0.96 green:0.95 blue:0.93 alpha:0.22]
                            : [NSColor colorWithSRGBRed:0.11 green:0.10 blue:0.09 alpha:0.14];
    NSColor *ctrlStroke = self.previewDark
                              ? [NSColor colorWithSRGBRed:0.96 green:0.95 blue:0.93 alpha:0.36]
                              : [NSColor colorWithSRGBRed:0.11 green:0.10 blue:0.09 alpha:0.26];
    for (NSUInteger i = 0; i < 3; i++) {
        NSRect cr = NSMakeRect(miniWin.origin.x + 3.5 + i * 5.0, NSMaxY(miniWin) - 7.0, 3.6, 3.6);
        NSBezierPath *cp = [NSBezierPath bezierPathWithRoundedRect:cr xRadius:1.1 yRadius:1.1];
        [ctrlFill setFill];
        [cp fill];
        [ctrlStroke setStroke];
        [cp setLineWidth:0.5];
        [cp stroke];
    }

    /* Tiny accent pill + content bars */
    [[NSColor controlAccentColor] setFill];
    [[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(miniWin.origin.x + 3.0,
                                                        NSMaxY(miniWin) - 16.0, 14.0, 4.5)
                                     xRadius:2.0
                                     yRadius:2.0] fill];

    NSColor *barCol = self.previewDark
                          ? [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:0.20]
                          : [NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:0.12];
    [barCol setFill];
    [[NSBezierPath
        bezierPathWithRoundedRect:NSMakeRect(miniWin.origin.x + 25.0, NSMaxY(miniWin) - 13.0,
                                             miniWin.size.width - 31.0, 4.0)
                          xRadius:2.0
                          yRadius:2.0] fill];
    [[NSBezierPath
        bezierPathWithRoundedRect:NSMakeRect(miniWin.origin.x + 25.0, NSMaxY(miniWin) - 21.0,
                                             miniWin.size.width - 41.0, 3.5)
                          xRadius:1.5
                          yRadius:1.5] fill];
    [NSGraphicsContext restoreGraphicsState];
    [NSGraphicsContext restoreGraphicsState];

    /* Selection ring & hairline border drawn cleanly behind clipped thumbnail above */

    /* Label underneath */
    NSString *lbl = self.title ?: (self.previewDark ? @"Dark" : @"Light");
    NSDictionary *attrs = @{
        NSFontAttributeName :
            SSUIFont(12.0, self.selected ? NSFontWeightSemibold : NSFontWeightRegular),
        NSForegroundColorAttributeName :
            (self.selected ? [NSColor labelColor] : [NSColor secondaryLabelColor])
    };
    NSSize lsz = [lbl sizeWithAttributes:attrs];
    [lbl drawAtPoint:NSMakePoint(floor((b.size.width - lsz.width) * 0.5), 2.0)
        withAttributes:attrs];
}

- (BOOL)acceptsFirstMouse:(NSEvent *)event {
    (void)event;
    return YES;
}

- (void)mouseDown:(NSEvent *)event {
    (void)event;
    /* The action can trigger a synchronous pane rebuild that removes and
     * releases this view; keep it alive for the rest of mouseDown:. */
    __attribute__((objc_precise_lifetime)) __typeof(self) keepAlive = self;
    (void)keepAlive;
    id target = self.target;
    SEL action = self.action;
    if (target && action) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
        [target performSelector:action withObject:self];
#pragma clang diagnostic pop
    }
}

- (void)mouseUp:(NSEvent *)event {
    (void)event;
}

- (void)rightMouseDown:(NSEvent *)event {
    (void)event;
}

- (void)rightMouseUp:(NSEvent *)event {
    (void)event;
}

@end

/* ---- Rounded Aspect-Fill Wallpaper Tile (NON-FLIPPED) ---- */

@interface SSWallpaperTileView : NSView
@property (nonatomic, strong) NSImage *thumbnail;
@property (nonatomic, copy) NSString *title;
@property (nonatomic, assign) BOOL selected;
@property (nonatomic, assign) NSInteger tileTag;
@property (nonatomic, weak) id target;
@property (nonatomic, assign) SEL action;
@end

@implementation SSWallpaperTileView

- (BOOL)isOpaque {
    return NO;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = [self bounds];
    NSRect imgRect = NSMakeRect(5.0, 24.0, b.size.width - 10.0, b.size.height - 29.0);
    NSBezierPath *clipPath = [NSBezierPath bezierPathWithRoundedRect:imgRect
                                                             xRadius:8.0
                                                             yRadius:8.0];

    /* Crisp filled outer selection ring */
    if (self.selected) {
        NSBezierPath *outerRing =
            [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(imgRect, -3.5, -3.5)
                                            xRadius:11.0
                                            yRadius:11.0];
        [[NSColor controlAccentColor] setFill];
        [outerRing fill];
        NSBezierPath *innerGap =
            [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(imgRect, -1.25, -1.25)
                                            xRadius:9.0
                                            yRadius:9.0];
        [[NSColor controlBackgroundColor] setFill];
        [innerGap fill];
    } else {
        NSBezierPath *outerBorder =
            [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(imgRect, -1.0, -1.0)
                                            xRadius:9.0
                                            yRadius:9.0];
        [[NSColor separatorColor] setFill];
        [outerBorder fill];
    }

    [NSGraphicsContext saveGraphicsState];
    [clipPath addClip];
    [[NSColor underPageBackgroundColor] setFill];
    NSRectFill(imgRect);

    if (self.thumbnail && self.thumbnail.size.width > 0 && self.thumbnail.size.height > 0) {
        /* Aspect-fill framing (crop excess without stretching) */
        NSSize isz = self.thumbnail.size;
        CGFloat scaleX = imgRect.size.width / isz.width;
        CGFloat scaleY = imgRect.size.height / isz.height;
        CGFloat scale = MAX(scaleX, scaleY);
        CGFloat drawW = isz.width * scale;
        CGFloat drawH = isz.height * scale;
        NSRect drawRect =
            NSMakeRect(imgRect.origin.x + (imgRect.size.width - drawW) * 0.5,
                       imgRect.origin.y + (imgRect.size.height - drawH) * 0.5, drawW, drawH);
        [self.thumbnail drawInRect:drawRect
                          fromRect:NSZeroRect
                         operation:NSCompositingOperationSourceOver
                          fraction:1.0];
    }
    [NSGraphicsContext restoreGraphicsState];

    /* Checkmark badge overlay on selected tile */
    if (self.selected) {
        NSRect chkBg = NSMakeRect(NSMaxX(imgRect) - 25.0, NSMaxY(imgRect) - 25.0, 19.0, 19.0);
        NSBezierPath *chkOuter =
            [NSBezierPath bezierPathWithOvalInRect:NSInsetRect(chkBg, -1.25, -1.25)];
        [[NSColor whiteColor] setFill];
        [chkOuter fill];
        NSBezierPath *chkCircle = [NSBezierPath bezierPathWithOvalInRect:chkBg];
        [[NSColor controlAccentColor] setFill];
        [chkCircle fill];

        NSImage *chkSym = SSSystemSymbolImage(@"checkmark", 10.0, [NSColor whiteColor]);
        if (chkSym) {
            NSRect sr =
                NSMakeRect(floor(NSMidX(chkBg) - 5.0), floor(NSMidY(chkBg) - 5.0), 10.0, 10.0);
            [chkSym drawInRect:sr
                      fromRect:NSZeroRect
                     operation:NSCompositingOperationSourceOver
                      fraction:1.0];
        }
    }

    /* Caption below thumbnail */
    NSString *lbl = self.title ?: @"Wallpaper";
    NSDictionary *attrs = @{
        NSFontAttributeName :
            SSUIFont(12.0, self.selected ? NSFontWeightSemibold : NSFontWeightRegular),
        NSForegroundColorAttributeName :
            (self.selected ? [NSColor labelColor] : [NSColor secondaryLabelColor])
    };
    NSSize lsz = [lbl sizeWithAttributes:attrs];
    [lbl drawAtPoint:NSMakePoint(floor((b.size.width - lsz.width) * 0.5), 3.0)
        withAttributes:attrs];
}

- (BOOL)acceptsFirstMouse:(NSEvent *)event {
    (void)event;
    return YES;
}

- (void)mouseDown:(NSEvent *)event {
    (void)event;
    /* The action can trigger a synchronous pane rebuild that removes and
     * releases this view; keep it alive for the rest of mouseDown:. */
    __attribute__((objc_precise_lifetime)) __typeof(self) keepAlive = self;
    (void)keepAlive;
    id target = self.target;
    SEL action = self.action;
    if (target && action) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
        [target performSelector:action withObject:self];
#pragma clang diagnostic pop
    }
    if ([self window]) {
        SSPresentWindowForViewNow(self);
    }
}

- (void)mouseUp:(NSEvent *)event {
    (void)event;
}

- (void)rightMouseDown:(NSEvent *)event {
    (void)event;
}

- (void)rightMouseUp:(NSEvent *)event {
    (void)event;
}

@end

/* ---- Base Pane Controller ---- */

@interface SSBasePaneController ()
@property (nonatomic, assign) CGFloat contentWidth;
@property (nonatomic, assign) BOOL rebuildScheduled;
- (void)scheduleRebuildUI;
@end

@implementation SSBasePaneController

/* Single-page default: no tab strip (P8-DIFF-3). */
- (NSUInteger)tabCount {
    return 0;
}

- (NSString *)tabTitleAtIndex:(NSUInteger)index {
    (void)index;
    return @"";
}

- (NSUInteger)selectedTabIndex {
    return 0;
}

- (void)selectTabIndex:(NSUInteger)index {
    (void)index;
}

- (instancetype)initWithWidth:(CGFloat)width {
    self = [super init];
    if (self) {
        _contentWidth = (width > 360.0) ? width : 580.0;
        SSFlippedView *v =
            [[SSFlippedView alloc] initWithFrame:NSMakeRect(0, 0, _contentWidth, 560)];
        v.fillColor = [SSTheme currentTheme].detailBackground;
        [v setAutoresizingMask:NSViewWidthSizable];
        _rootView = v;
    }
    return self;
}

- (NSView *)view {
    return self.rootView;
}

- (void)updateLayoutForWidth:(CGFloat)width {
    CGFloat clamped = (width > 360.0) ? width : 580.0;
    if (fabs(clamped - self.contentWidth) < 1.0 &&
        fabs(self.rootView.frame.size.width - clamped) < 1.0) {
        return;
    }
    self.contentWidth = clamped;
    NSRect f = self.rootView.frame;
    f.size.width = clamped;
    self.rootView.frame = f;
    [self rebuildUI];
}

- (void)rebuildUI {
    /* Subclasses override */
}

- (void)scheduleRebuildUI {
    if (self.rebuildScheduled)
        return;
    self.rebuildScheduled = YES;
    __weak SSBasePaneController *weakSelf = self;
    dispatch_async(dispatch_get_main_queue(), ^{
        SSBasePaneController *strongSelf = weakSelf;
        if (!strongSelf)
            return;
        strongSelf.rebuildScheduled = NO;
        [strongSelf rebuildUI];
        SSPresentWindowForViewNow(strongSelf.rootView);
    });
    SSWakeMainRunLoopForPresent();
}

- (void)reloadData {
    self.rebuildScheduled = NO;
    [self rebuildUI];
}

- (void)applyTheme {
    if ([self.rootView isKindOfClass:[SSFlippedView class]]) {
        ((SSFlippedView *)self.rootView).fillColor = [SSTheme currentTheme].detailBackground;
    }
    self.rebuildScheduled = NO;
    [self rebuildUI];
    [self.rootView setNeedsDisplay:YES];
    [[self.rootView superview] setNeedsDisplay:YES];
}

- (CGFloat)addIntroToView:(SSFlippedView *)container subtitle:(NSString *)subtitle {
    /* The page name is shown once, in the toolbar; the content starts with
       its one-line description instead of repeating the title. */
    if (subtitle.length == 0)
        return 24.0;
    CGFloat w = container.bounds.size.width;
    NSTextField *s = SSMakeLabel(NSMakeRect(24, 16, w - 48, 18), subtitle, 11.5,
                                 NSFontWeightRegular, [NSColor secondaryLabelColor]);
    [s setAutoresizingMask:NSViewWidthSizable];
    [container addSubview:s];
    return 44.0;
}

- (void)clearRootSubviews {
    NSArray *subs = [[self.rootView subviews] copy];
    for (NSView *v in subs) {
        [v removeFromSuperview];
    }
}

@end

/* ========================================================================= */
/* 1. General -> About Pane (Centered macOS About Hero + Grouped Spec Card)  */
/* ========================================================================= */

@implementation SSAboutPaneController

- (void)rebuildUI {
    [self clearRootSubviews];
    SSFlippedView *root = (SSFlippedView *)self.rootView;
    root.fillColor = [SSTheme currentTheme].detailBackground;

    CGFloat w = root.bounds.size.width;
    CGFloat cardW = w - 48.0;

    SSAboutInfo *info = [[SSBackend sharedBackend] readAboutInfo];

    /* Centered modern macOS About emblem + title */
    CGFloat y = 26.0;
    SSAboutEmblemView *emblem = [[SSAboutEmblemView alloc]
        initWithFrame:NSMakeRect(floor((w - 64.0) * 0.5), y, 64.0, 64.0)];
    [emblem setAutoresizingMask:(NSViewMinXMargin | NSViewMaxXMargin)];
    [root addSubview:emblem];
    y += 74.0;

    SSAlignedLabelView *osTitle =
        SSMakeAlignedLabel(NSMakeRect(24, y, cardW, 28), info.osName ?: @"EdenOS", 20.0,
                           NSFontWeightSemibold, [NSColor labelColor], 1);
    [osTitle setAutoresizingMask:NSViewWidthSizable];
    [root addSubview:osTitle];
    y += 28.0;

    SSAlignedLabelView *osSub =
        SSMakeAlignedLabel(NSMakeRect(24, y, cardW, 18),
                           [NSString stringWithFormat:@"Kernel %@ • %@ • %@", info.osRelease,
                                                      info.architecture, info.hostname],
                           11.5, NSFontWeightRegular, [NSColor secondaryLabelColor], 1);
    [osSub setAutoresizingMask:NSViewWidthSizable];
    [root addSubview:osSub];
    y += 32.0;

    /* Hardware & Storage grouped card */
    NSString *memStr = [SSBackend formatBytes:info.memoryBytes];
    NSString *cpuStr = [NSString stringWithFormat:@"%@ (%d cores)", info.cpuBrand, info.cpuCount];
    NSString *diskStr = [NSString stringWithFormat:@"%@ available of %@",
                                                   [SSBackend formatBytes:info.diskFreeBytes],
                                                   [SSBackend formatBytes:info.diskTotalBytes]];

    CGFloat rowH = 40.0;
    CGFloat cardH = rowH * 6.0;
    SSFlippedView *specCard = SSMakeCard(NSMakeRect(24, y, cardW, cardH));
    SSAddKeyValueRow(specCard, 0, cardW, @"Model", info.hwModel, YES);
    SSAddKeyValueRow(specCard, rowH * 1.0, cardW, @"Processor", cpuStr, YES);
    SSAddKeyValueRow(specCard, rowH * 2.0, cardW, @"Architecture", info.architecture, YES);
    SSAddKeyValueRow(specCard, rowH * 3.0, cardW, @"Memory", memStr, YES);
    SSAddKeyValueRow(specCard, rowH * 4.0, cardW, @"Storage (/)", diskStr, YES);
    SSAddKeyValueRow(specCard, rowH * 5.0, cardW, @"Display", info.displaySummary, NO);
    [root addSubview:specCard];
    y += cardH + 24.0;

    NSRect f = root.frame;
    /* Pages size to their content; the app fits the window (P8-DIFF-3). */
    f.size.height = y;
    root.frame = f;
}

@end

/* ---- Eden Accent Color Swatch View (NON-FLIPPED) ---- */

@interface SSAccentSwatchView : NSView
@property (nonatomic, strong) NSColor *swatchColor;
@property (nonatomic, copy) NSString *title;
@property (nonatomic, assign) BOOL selected;
@property (nonatomic, assign) NSInteger accentTag;
@property (nonatomic, weak) id target;
@property (nonatomic, assign) SEL action;
@end

@implementation SSAccentSwatchView

- (BOOL)isOpaque {
    return NO;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = [self bounds];
    CGFloat d = 24.0;
    NSRect circle = NSMakeRect(floor((b.size.width - d) * 0.5), 18.0, d, d);

    if (self.selected) {
        NSBezierPath *ring =
            [NSBezierPath bezierPathWithOvalInRect:NSInsetRect(circle, -3.0, -3.0)];
        [(self.swatchColor ?: [NSColor controlAccentColor]) setStroke];
        [ring setLineWidth:2.0];
        [ring stroke];
    }

    NSBezierPath *fill = [NSBezierPath bezierPathWithOvalInRect:circle];
    [(self.swatchColor ?: [NSColor controlAccentColor]) setFill];
    [fill fill];

    [[NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:0.15] setStroke];
    [fill setLineWidth:0.75];
    [fill stroke];

    if (self.selected) {
        NSRect dot = NSMakeRect(floor(NSMidX(circle) - 3.0), floor(NSMidY(circle) - 3.0), 6.0, 6.0);
        [[NSColor whiteColor] setFill];
        [[NSBezierPath bezierPathWithOvalInRect:dot] fill];
    }

    NSString *lbl = self.title ?: @"";
    NSDictionary *attrs = @{
        NSFontAttributeName :
            SSUIFont(10.5, self.selected ? NSFontWeightSemibold : NSFontWeightRegular),
        NSForegroundColorAttributeName :
            (self.selected ? [NSColor labelColor] : [NSColor secondaryLabelColor])
    };
    NSSize lsz = [lbl sizeWithAttributes:attrs];
    [lbl drawAtPoint:NSMakePoint(floor((b.size.width - lsz.width) * 0.5), 1.0)
        withAttributes:attrs];
}

- (BOOL)acceptsFirstMouse:(NSEvent *)event {
    (void)event;
    return YES;
}

- (void)mouseDown:(NSEvent *)event {
    (void)event;
    /* The action can trigger a synchronous pane rebuild that removes and
     * releases this view; keep it alive for the rest of mouseDown:. */
    __attribute__((objc_precise_lifetime)) __typeof(self) keepAlive = self;
    (void)keepAlive;
    id target = self.target;
    SEL action = self.action;
    if (target && action) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
        [target performSelector:action withObject:self];
#pragma clang diagnostic pop
    }
}

- (void)mouseUp:(NSEvent *)event {
    (void)event;
}

- (void)rightMouseDown:(NSEvent *)event {
    (void)event;
}

- (void)rightMouseUp:(NSEvent *)event {
    (void)event;
}

@end

/* ========================================================================= */
/* 2. Wallpaper & Appearance Pane                                            */
/* ========================================================================= */

@interface SSAppearancePaneController ()
@property (nonatomic, strong) NSArray<NSString *> *wallpaperPaths;
@property (nonatomic, strong) NSMutableDictionary<NSString *, NSImage *> *thumbnailCache;
@property (nonatomic, strong) NSMutableSet<NSString *> *loadingThumbnails;
@property (nonatomic, strong)
    NSMutableDictionary<NSString *, SSWallpaperTileView *> *tileViewsByPath;
@property (nonatomic, strong) SSAlignedLabelView *statusLabel;
@property (nonatomic, strong) NSSwitch *blurSwitch;
@property (nonatomic, assign) NSUInteger activeTab; /* 0=Theme, 1=Desktop (P8-DIFF-3) */
@end

@implementation SSAppearancePaneController

- (NSUInteger)tabCount {
    return 2;
}

- (NSString *)tabTitleAtIndex:(NSUInteger)index {
    return (index == 1) ? @"Desktop" : @"Theme";
}

- (NSUInteger)selectedTabIndex {
    return self.activeTab;
}

- (void)selectTabIndex:(NSUInteger)index {
    self.activeTab = (index < 2) ? index : 0;
}

- (void)selectLightMode:(id)sender {
    (void)sender;
    [[SSBackend sharedBackend] setDarkMode:NO];
}

- (void)selectDarkMode:(id)sender {
    (void)sender;
    [[SSBackend sharedBackend] setDarkMode:YES];
}

- (void)selectThemeFamilySegment:(NSSegmentedControl *)sender {
    NSInteger seg = [sender selectedSegment];
    NSArray<NSDictionary<NSString *, NSString *> *> *themes = [SSTheme installedThemes];
    if (seg >= 0 && (NSUInteger)seg < themes.count) {
        NSString *tid = themes[(NSUInteger)seg][@"id"];
        [[SSBackend sharedBackend] setHarmonyThemeId:tid];
    }
}

- (void)selectAccentSwatch:(SSAccentSwatchView *)sender {
    NSInteger tag = sender.accentTag;
    [[SSBackend sharedBackend] setHarmonyAccentColor:tag];
}

- (void)toggleBackdropBlur:(NSSwitch *)sender {
    BOOL en = ([sender state] == NSControlStateValueOn);
    [[SSBackend sharedBackend] setBackdropBlurEnabled:en];
}

- (void)selectWallpaperTile:(SSWallpaperTileView *)sender {
    NSInteger idx = sender.tileTag;
    if (idx < 0 || (NSUInteger)idx >= self.wallpaperPaths.count)
        return;
    NSString *path = self.wallpaperPaths[(NSUInteger)idx];
    [[SSBackend sharedBackend] setSelectedWallpaperPath:path];
    [self scheduleRebuildUI];
}

- (void)rebuildUI {
    [self clearRootSubviews];
    SSFlippedView *root = (SSFlippedView *)self.rootView;
    root.fillColor = [SSTheme currentTheme].detailBackground;

    CGFloat w = root.bounds.size.width;
    CGFloat cardW = w - 48.0;
    CGFloat y = [self
        addIntroToView:root
              subtitle:(self.activeTab == 0) ? @"Customize EdenOS Harmony theme, accent color, "
                                               @"and translucency"
                                             : @"Choose the desktop picture for Harmony"];

    if (self.activeTab == 0) {

        SSTheme *curTheme = [SSTheme currentTheme];
        BOOL dark = curTheme.dark;
        NSString *activeThemeId = curTheme.themeId ?: [SSTheme harmonyThemeId];
        NSInteger accentIdx = curTheme.accentIndex;
        BOOL blurEnabled = curTheme.backdropBlurEnabled;
        NSArray<NSDictionary<NSString *, NSString *> *> *themes = [SSTheme installedThemes];

        /* 1. Light / Dark Appearance Card (shown if active theme supports "appearance") */
        if ([SSTheme activeThemeSupportsOption:@"appearance"]) {
            SSFlippedView *appCard = SSMakeCard(NSMakeRect(24, y, cardW, 108));
            [appCard addSubview:SSMakeLabel(NSMakeRect(16, 28, 220, 20), @"Appearance", 13.0,
                                            NSFontWeightMedium, [NSColor labelColor])];
            [appCard addSubview:SSMakeLabel(NSMakeRect(16, 50, 240, 18),
                                            dark ? @"Warm obsidian dark palette"
                                                 : @"Warm parchment light palette",
                                            11.0, NSFontWeightRegular,
                                            [NSColor secondaryLabelColor])];

            CGFloat swatchW = 92.0;
            CGFloat swatchH = 78.0;
            SSAppearanceSwatchView *lightSwatch = [[SSAppearanceSwatchView alloc]
                initWithFrame:NSMakeRect(cardW - 16 - swatchW * 2 - 14, 15, swatchW, swatchH)];
            lightSwatch.previewDark = NO;
            lightSwatch.selected = !dark;
            lightSwatch.title = @"Light";
            lightSwatch.target = self;
            lightSwatch.action = @selector(selectLightMode:);
            [lightSwatch setAutoresizingMask:NSViewMinXMargin];
            [appCard addSubview:lightSwatch];

            SSAppearanceSwatchView *darkSwatch = [[SSAppearanceSwatchView alloc]
                initWithFrame:NSMakeRect(cardW - 16 - swatchW, 15, swatchW, swatchH)];
            darkSwatch.previewDark = YES;
            darkSwatch.selected = dark;
            darkSwatch.title = @"Dark";
            darkSwatch.target = self;
            darkSwatch.action = @selector(selectDarkMode:);
            [darkSwatch setAutoresizingMask:NSViewMinXMargin];
            [appCard addSubview:darkSwatch];

            [root addSubview:appCard];
            y += 120.0;
        }

        /* 2. Harmony Theme Card (populated dynamically from installed theme registry) */
        SSFlippedView *famCard = SSMakeCard(NSMakeRect(24, y, cardW, 64));
        [famCard addSubview:SSMakeLabel(NSMakeRect(16, 12, 240, 19), @"Theme Family", 13.0,
                                        NSFontWeightMedium, [NSColor labelColor])];
        [famCard addSubview:SSMakeLabel(NSMakeRect(16, 33, MAX(220.0, cardW - 210.0), 17),
                                        (curTheme.themeFamily == 1)
                                            ? @"Beveled chrome, 6pt corners, anchored shelf"
                                            : @"Unified surfaces, 10pt corners, floating dock",
                                        11.0, NSFontWeightRegular, [NSColor secondaryLabelColor])];

        NSUInteger tCount = themes.count;
        CGFloat segItemW = (tCount <= 2) ? 84.0 : floor(MIN(84.0, 260.0 / (CGFloat)tCount));
        CGFloat segTotalW = (tCount <= 2) ? 176.0 : (segItemW * (CGFloat)tCount + 8.0);
        NSSegmentedControl *famSeg = [[NSSegmentedControl alloc]
            initWithFrame:NSMakeRect(cardW - 16 - segTotalW, 18, segTotalW, 28)];
        [famSeg setSegmentCount:(NSInteger)tCount];
        NSInteger selSeg = 0;
        for (NSUInteger ti = 0; ti < tCount; ti++) {
            NSDictionary<NSString *, NSString *> *entry = themes[ti];
            [famSeg setLabel:(entry[@"name"] ?: entry[@"id"]) forSegment:(NSInteger)ti];
            [famSeg setWidth:segItemW forSegment:(NSInteger)ti];
            if ([entry[@"id"] isEqualToString:activeThemeId]) {
                selSeg = (NSInteger)ti;
            }
        }
        [famSeg setSelectedSegment:selSeg];
        [famSeg setTarget:self];
        [famSeg setAction:@selector(selectThemeFamilySegment:)];
        [famSeg setAutoresizingMask:NSViewMinXMargin];
        [famCard addSubview:famSeg];
        [root addSubview:famCard];
        y += 76.0;

        /* 3. Eden Accent Color Card (shown if active theme supports "accent") */
        if ([SSTheme activeThemeSupportsOption:@"accent"]) {
            SSFlippedView *accCard = SSMakeCard(NSMakeRect(24, y, cardW, 86));
            [accCard addSubview:SSMakeLabel(NSMakeRect(16, 10, 220, 19), @"Accent Color", 13.0,
                                            NSFontWeightMedium, [NSColor labelColor])];

            static NSString *const kAccentLabels[6] = {@"Teal",       @"Sage",   @"Amber",
                                                       @"Terracotta", @"Indigo", @"Graphite"};
            NSArray<NSColor *> *accentColors = @[
                [NSColor colorWithSRGBRed:0.059 green:0.463 blue:0.431 alpha:1.0],
                [NSColor colorWithSRGBRed:0.247 green:0.384 blue:0.071 alpha:1.0],
                [NSColor colorWithSRGBRed:0.706 green:0.325 blue:0.035 alpha:1.0],
                [NSColor colorWithSRGBRed:0.761 green:0.255 blue:0.047 alpha:1.0],
                [NSColor colorWithSRGBRed:0.216 green:0.188 blue:0.639 alpha:1.0],
                [NSColor colorWithSRGBRed:0.267 green:0.251 blue:0.235 alpha:1.0]
            ];
            CGFloat swCellW = floor((cardW - 32.0) / 6.0);
            for (NSInteger i = 0; i < 6; i++) {
                SSAccentSwatchView *sw = [[SSAccentSwatchView alloc]
                    initWithFrame:NSMakeRect(16.0 + i * swCellW, 32.0, swCellW, 48.0)];
                sw.swatchColor = accentColors[(NSUInteger)i];
                sw.title = kAccentLabels[i];
                sw.selected = (accentIdx == i);
                sw.accentTag = i;
                sw.target = self;
                sw.action = @selector(selectAccentSwatch:);
                [accCard addSubview:sw];
            }
            [root addSubview:accCard];
            y += 98.0;
        }

        /* 4. Opt-In Backdrop Blur Card (shown if active theme supports "backdropBlur") */
        if ([SSTheme activeThemeSupportsOption:@"backdropBlur"]) {
            SSFlippedView *blurCard = SSMakeCard(NSMakeRect(24, y, cardW, 64));
            [blurCard addSubview:SSMakeLabel(NSMakeRect(16, 12, 260, 19), @"Backdrop Blur (Opt-In)",
                                             13.0, NSFontWeightMedium, [NSColor labelColor])];
            [blurCard
                addSubview:
                    SSMakeLabel(
                        NSMakeRect(16, 33, cardW - 100, 17),
                        blurEnabled
                            ? @"Frosted translucency enabled behind sidebars, menus, and Dock"
                            : @"Off by default for crisp legibility and zero compositor blur overhead",
                        11.0, NSFontWeightRegular, [NSColor secondaryLabelColor])];

            NSSwitch *blurSw = SSMakeSwitch(NSMakeRect(cardW - 54, 21, 38, 22), blurEnabled, self,
                                            @selector(toggleBackdropBlur:));
            [blurCard addSubview:blurSw];
            self.blurSwitch = blurSw;
            [root addSubview:blurCard];
            y += 78.0;
        }
    } else {
        /* Desktop Pictures section header + rounded aspect-fill wallpaper grid */
        if (!self.wallpaperPaths) {
            self.wallpaperPaths = [[SSBackend sharedBackend] availableWallpaperPaths];
        }
        NSString *selected = [[SSBackend sharedBackend] selectedWallpaperPath];
        NSString *selName =
            selected ? [[selected lastPathComponent] stringByDeletingPathExtension] : @"None";

        [root addSubview:SSMakeAlignedLabel(NSMakeRect(26, y, 220, 20), @"Desktop Pictures", 13.0,
                                            NSFontWeightSemibold, [NSColor labelColor], 0)];
        self.statusLabel =
            SSMakeAlignedLabel(NSMakeRect(246, y, cardW - 222, 20),
                               [NSString stringWithFormat:@"Selected: %@", selName], 11.0,
                               NSFontWeightRegular, [NSColor secondaryLabelColor], 2);
        [self.statusLabel setAutoresizingMask:NSViewWidthSizable];
        [root addSubview:self.statusLabel];
        y += 26.0;

        NSUInteger cols = 2;
        NSUInteger rows = (self.wallpaperPaths.count + cols - 1) / cols;
        if (rows == 0)
            rows = 1;
        CGFloat tileW = floor((cardW - 48.0) / 2.0);
        CGFloat tileH = 128.0;
        CGFloat gridCardH = 16.0 + rows * (tileH + 14.0) + 6.0;

        SSFlippedView *wpCard = SSMakeCard(NSMakeRect(24, y, cardW, gridCardH));
        if (self.wallpaperPaths.count == 0) {
            [wpCard
                addSubview:SSMakeLabel(NSMakeRect(16, 20, cardW - 32, 20),
                                       @"No wallpapers found in /System/Library/Desktop Pictures",
                                       12.0, NSFontWeightRegular, [NSColor secondaryLabelColor])];
        } else {
            if (!self.thumbnailCache) {
                self.thumbnailCache = [NSMutableDictionary dictionary];
            }
            if (!self.loadingThumbnails) {
                self.loadingThumbnails = [NSMutableSet set];
            }
            self.tileViewsByPath = [NSMutableDictionary dictionary];
            for (NSUInteger i = 0; i < self.wallpaperPaths.count; i++) {
                NSString *path = self.wallpaperPaths[i];
                NSString *title = [[path lastPathComponent] stringByDeletingPathExtension];
                BOOL isSel = (selected && [selected isEqualToString:path]);

                NSUInteger r = i / cols;
                NSUInteger c = i % cols;
                CGFloat tx = 16.0 + c * (tileW + 16.0);
                CGFloat ty = 16.0 + r * (tileH + 14.0);

                SSWallpaperTileView *tile =
                    [[SSWallpaperTileView alloc] initWithFrame:NSMakeRect(tx, ty, tileW, tileH)];
                NSImage *thumb = self.thumbnailCache[path];
                tile.thumbnail = thumb;
                tile.title = title;
                tile.selected = isSel;
                tile.tileTag = (NSInteger)i;
                tile.target = self;
                tile.action = @selector(selectWallpaperTile:);
                self.tileViewsByPath[path] = tile;
                [wpCard addSubview:tile];

                if (!thumb && ![self.loadingThumbnails containsObject:path]) {
                    [self.loadingThumbnails addObject:path];
                    NSString *pathCopy = [path copy];
                    __weak SSAppearancePaneController *weakSelf = self;
                    static dispatch_queue_t sThumbQueue = nil;
                    static dispatch_once_t sThumbOnce;
                    dispatch_once(&sThumbOnce, ^{
                        dispatch_queue_attr_t attr = dispatch_queue_attr_make_with_qos_class(
                            DISPATCH_QUEUE_SERIAL, QOS_CLASS_UTILITY, 0);
                        sThumbQueue =
                            dispatch_queue_create("org.edenos.systemsettings.thumb", attr);
                    });
                    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(80 * NSEC_PER_MSEC)),
                                   sThumbQueue, ^{
                                       NSImage *decoded = [[SSBackend sharedBackend]
                                           thumbnailForWallpaperPath:pathCopy
                                                        maxPixelSize:360];
                                       dispatch_async(dispatch_get_main_queue(), ^{
                                           SSAppearancePaneController *strongSelf = weakSelf;
                                           if (!strongSelf)
                                               return;
                                           [strongSelf.loadingThumbnails removeObject:pathCopy];
                                           if (decoded) {
                                               strongSelf.thumbnailCache[pathCopy] = decoded;
                                               SSWallpaperTileView *liveTile =
                                                   strongSelf.tileViewsByPath[pathCopy];
                                               if (liveTile && [liveTile superview] != nil) {
                                                   liveTile.thumbnail = decoded;
                                                   SSPresentWindowForViewNow(liveTile);
                                               }
                                           }
                                       });
                                   });
                }
            }
        }

        [root addSubview:wpCard];
        y += gridCardH + 24.0;
    }

    NSRect f = root.frame;
    /* Pages size to their content; the app fits the window (P8-DIFF-3). */
    f.size.height = y;
    root.frame = f;
}

@end

/* ========================================================================= */
/* 3. Displays Pane (CoreGraphics + 15-second Revert Timer + NSSwitch)       */
/* ========================================================================= */

@interface SSDisplaysPaneController ()
@property (nonatomic, strong) NSArray<SSDisplayModeInfo *> *modes;
@property (nonatomic, assign) NSInteger selectedModeIndex;
@property (nonatomic, strong) NSSwitch *hidpiSwitch;
@property (nonatomic, strong) NSSlider *brightnessSlider;
@property (nonatomic, strong) SSAlignedLabelView *brightnessReadout;
@property (nonatomic, strong) NSTextField *statusLabel;
@property (nonatomic, copy) NSString *pendingStatusMessage;
@property (nonatomic, strong) SSFlippedView *revertBanner;
@property (nonatomic, strong) NSTextField *revertLabel;
@property (nonatomic, strong) NSTimer *revertTimer;
@property (nonatomic, strong) SSDisplayModeInfo *previousMode;
@property (nonatomic, assign) double previousScale;
@property (nonatomic, assign, readwrite) NSInteger revertCountdownSeconds;
@property (nonatomic, assign, readwrite) BOOL isRevertTimerActive;
@end

@implementation SSDisplaysPaneController

- (instancetype)initWithWidth:(CGFloat)width {
    self = [super initWithWidth:width];
    if (self) {
        _selectedModeIndex = -1;
    }
    return self;
}

- (void)dealloc {
    [self _cancelRevertTimer];
}

- (void)willDisappear {
    /* Keep auto-revert timer running if unconfirmed. */
}

- (void)_cancelRevertTimer {
    if (self.revertTimer) {
        [self.revertTimer invalidate];
        self.revertTimer = nil;
    }
    self.isRevertTimerActive = NO;
    self.revertCountdownSeconds = 0;
}

- (void)triggerRevertTimerForPreviousMode:(id)prevMode previousScale:(double)prevScale {
    [self _cancelRevertTimer];
    self.previousMode = (SSDisplayModeInfo *)prevMode;
    self.previousScale = prevScale;
    self.revertCountdownSeconds = 15;
    self.isRevertTimerActive = YES;
    NSTimer *timer = [NSTimer timerWithTimeInterval:1.0
                                             target:self
                                           selector:@selector(_onRevertTick:)
                                           userInfo:nil
                                            repeats:YES];
    self.revertTimer = timer;
    [[NSRunLoop mainRunLoop] addTimer:timer forMode:NSRunLoopCommonModes];
    [self scheduleRebuildUI];
}

- (void)_onRevertTick:(NSTimer *)timer {
    (void)timer;
    if (!self.isRevertTimerActive)
        return;
    self.revertCountdownSeconds -= 1;
    if (self.revertCountdownSeconds <= 0) {
        [self revertDisplayChange:nil];
    } else if (self.revertLabel) {
        [self.revertLabel
            setStringValue:[NSString stringWithFormat:@"Display settings changed. Reverting in %ld "
                                                      @"seconds unless confirmed.",
                                                      (long)self.revertCountdownSeconds]];
    }
}

- (void)confirmDisplayChange:(id)sender {
    (void)sender;
    [self _cancelRevertTimer];
    self.previousMode = nil;
    self.pendingStatusMessage = @"Display settings confirmed.";
    [self scheduleRebuildUI];
}

- (void)revertDisplayChange:(id)sender {
    (void)sender;
    SSDisplayModeInfo *prev = self.previousMode;
    double prevScale = self.previousScale;
    [self _cancelRevertTimer];
    self.previousMode = nil;
    if (prev) {
        [[SSBackend sharedBackend] applyDisplayMode:prev error:nil];
    }
    if (prevScale >= 1.0) {
        [[SSBackend sharedBackend] setDisplayScaleFactor:prevScale];
    }
    self.selectedModeIndex = -1;
    self.pendingStatusMessage = @"Reverted to previous display settings.";
    [self scheduleRebuildUI];
}

- (void)selectResolutionRow:(NSButton *)sender {
    NSInteger idx = [sender tag];
    if (idx < 0 || (NSUInteger)idx >= self.modes.count)
        return;
    self.selectedModeIndex = idx;
    [self scheduleRebuildUI];
}

- (void)hidpiSwitchToggled:(NSSwitch *)sender {
    (void)sender;
    /* State is read when Apply Display Mode is clicked. */
}

- (void)_updateBrightnessReadout {
    if (!self.brightnessSlider && !self.brightnessReadout)
        return;
    float value = [[SSBackend sharedBackend] displayBrightness];
    int percent = (int)(value * 100.0f + 0.5f);
    if (percent < 0)
        percent = 0;
    if (percent > 100)
        percent = 100;
    if (self.brightnessSlider)
        [self.brightnessSlider setFloatValue:(double)percent];
    if (self.brightnessReadout)
        [self.brightnessReadout setStringValue:[NSString stringWithFormat:@"%d%%", percent]];
}

- (void)brightnessChanged:(NSSlider *)sender {
    float value = [sender floatValue] / 100.0f;
    BOOL ok = [[SSBackend sharedBackend] setDisplayBrightness:value];
    if (!ok) {
        [self _updateBrightnessReadout];
        return;
    }
    int percent = (int)([sender floatValue] + 0.5f);
    if (percent < 0)
        percent = 0;
    if (percent > 100)
        percent = 100;
    if (self.brightnessReadout)
        [self.brightnessReadout setStringValue:[NSString stringWithFormat:@"%d%%", percent]];
}

- (void)applySelectedDisplaySettings:(id)sender {
    (void)sender;
    if (self.modes.count == 0)
        return;
    NSInteger idx = self.selectedModeIndex;
    if (idx < 0 || (NSUInteger)idx >= self.modes.count)
        idx = 0;

    SSDisplayModeInfo *chosen = self.modes[(NSUInteger)idx];
    double chosenScale =
        (self.hidpiSwitch && [self.hidpiSwitch state] == NSControlStateValueOn) ? 2.0 : 1.0;

    SSDisplayModeInfo *prevMode = [[SSBackend sharedBackend] currentDisplayMode];
    double prevScale = [[SSBackend sharedBackend] displayScaleFactor];

    NSString *err = nil;
    BOOL ok = [[SSBackend sharedBackend] applyDisplayMode:chosen error:&err];
    [[SSBackend sharedBackend] setDisplayScaleFactor:chosenScale];

    if (!ok && err.length > 0) {
        self.pendingStatusMessage = err;
    } else {
        self.pendingStatusMessage =
            [NSString stringWithFormat:@"Applied %@. Confirm within 15s.", [chosen label]];
    }
    [self triggerRevertTimerForPreviousMode:prevMode previousScale:prevScale];
}

- (void)rebuildUI {
    [self clearRootSubviews];
    self.brightnessSlider = nil;
    self.brightnessReadout = nil;
    SSFlippedView *root = (SSFlippedView *)self.rootView;
    SSTheme *th = [SSTheme currentTheme];
    root.fillColor = th.detailBackground;

    CGFloat w = root.bounds.size.width;
    CGFloat cardW = w - 48.0;
    CGFloat y = [self
        addIntroToView:root
              subtitle:@"Resolution, HiDPI Retina scaling, and safe 15-second mode confirmation"];

    if (self.isRevertTimerActive) {
        SSFlippedView *banner = [[SSFlippedView alloc] initWithFrame:NSMakeRect(24, y, cardW, 78)];
        banner.fillColor = th.bannerBackground;
        banner.borderColor = [[NSColor systemOrangeColor] colorWithAlphaComponent:0.45];
        banner.cornerRadius = 10.0;
        banner.borderWidth = 1.0;
        [banner setAutoresizingMask:NSViewWidthSizable];

        self.revertLabel = SSMakeLabel(
            NSMakeRect(16, 12, cardW - 32, 20),
            [NSString stringWithFormat:
                          @"Display settings changed. Reverting in %ld seconds unless confirmed.",
                          (long)self.revertCountdownSeconds],
            12.5, NSFontWeightSemibold, th.bannerText);
        [self.revertLabel setAutoresizingMask:NSViewWidthSizable];
        [banner addSubview:self.revertLabel];

        NSButton *keepBtn = [[NSButton alloc] initWithFrame:NSMakeRect(16, 40, 124, 26)];
        [keepBtn setTitle:@"Keep Changes"];
        [keepBtn setBezelStyle:NSBezelStyleRounded];
        [keepBtn setKeyEquivalent:@"\r"];
        [keepBtn setTarget:self];
        [keepBtn setAction:@selector(confirmDisplayChange:)];
        [banner addSubview:keepBtn];

        NSButton *revBtn = [[NSButton alloc] initWithFrame:NSMakeRect(150, 40, 112, 26)];
        [revBtn setTitle:@"Revert Now"];
        [revBtn setBezelStyle:NSBezelStyleRounded];
        [revBtn setTarget:self];
        [revBtn setAction:@selector(revertDisplayChange:)];
        [banner addSubview:revBtn];

        self.revertBanner = banner;
        [root addSubview:banner];
        y += 92.0;
    }

    SSBackend *be = [SSBackend sharedBackend];
    CGDirectDisplayID disp = [be mainDisplayID];
    SSDisplayModeInfo *cur = [be currentDisplayMode];
    self.modes = [be availableDisplayModes];
    double scale = [be displayScaleFactor];

    if (self.selectedModeIndex < 0 || (NSUInteger)self.selectedModeIndex >= self.modes.count) {
        self.selectedModeIndex = 0;
        for (NSUInteger i = 0; i < self.modes.count; i++) {
            SSDisplayModeInfo *m = self.modes[i];
            if (m.width == cur.width && m.height == cur.height) {
                self.selectedModeIndex = (NSInteger)i;
                break;
            }
        }
    }

    SSFlippedView *infoCard = SSMakeCard(NSMakeRect(24, y, cardW, 80));
    SSAddKeyValueRow(infoCard, 0, cardW, @"Active Display",
                     [NSString stringWithFormat:@"Display #%u (%lu × %lu)", (unsigned)disp,
                                                (unsigned long)cur.width,
                                                (unsigned long)cur.height],
                     YES);
    SSAddKeyValueRow(infoCard, 40, cardW, @"Scale Factor",
                     (scale >= 1.5) ? @"2.0× (HiDPI Retina)" : @"1.0× (Standard)", NO);
    [root addSubview:infoCard];
    y += 96.0;

    if ([be brightnessSupported]) {
        [root addSubview:SSMakeLabel(NSMakeRect(26, y, cardW, 20), @"Display Brightness", 13.0,
                                     NSFontWeightSemibold, [NSColor labelColor])];
        y += 24.0;

        SSFlippedView *brightCard = SSMakeCard(NSMakeRect(24, y, cardW, 76));
        [brightCard addSubview:SSMakeAlignedLabel(NSMakeRect(16, 14, 150, 20), @"Brightness", 13.0,
                                                  NSFontWeightRegular, [NSColor labelColor], 0)];
        self.brightnessReadout =
            SSMakeAlignedLabel(NSMakeRect(170, 14, cardW - 186, 20), @"", 12.5, NSFontWeightRegular,
                               [NSColor secondaryLabelColor], 2);
        [self.brightnessReadout setAutoresizingMask:NSViewWidthSizable];
        [brightCard addSubview:self.brightnessReadout];

        self.brightnessSlider = [[NSSlider alloc] initWithFrame:NSMakeRect(16, 40, cardW - 32, 24)];
        [self.brightnessSlider setMinValue:0.0];
        [self.brightnessSlider setMaxValue:100.0];
        [self.brightnessSlider setContinuous:YES];
        [self.brightnessSlider setTarget:self];
        [self.brightnessSlider setAction:@selector(brightnessChanged:)];
        [self.brightnessSlider setAutoresizingMask:NSViewWidthSizable];
        [brightCard addSubview:self.brightnessSlider];

        [root addSubview:brightCard];
        [self _updateBrightnessReadout];
        y += 96.0;
    }

    [root addSubview:SSMakeLabel(NSMakeRect(26, y, cardW, 20), @"Resolution & Scaling", 13.0,
                                 NSFontWeightSemibold, [NSColor labelColor])];
    y += 24.0;

    CGFloat modeRowsH = MAX((NSUInteger)1, self.modes.count) * 32.0;
    /* Long mode lists (some hosts expose 80+) scroll inside the card so the
     * page itself always fits (P8-DIFF-3 grid window resize-to-fit). */
    const NSUInteger kMaxVisibleModeRows = 6;
    NSUInteger visibleRows =
        (self.modes.count > kMaxVisibleModeRows) ? kMaxVisibleModeRows : self.modes.count;
    if (visibleRows == 0)
        visibleRows = 1;
    CGFloat modeListH = (CGFloat)visibleRows * 32.0;
    CGFloat ctrlH = 14.0 + modeListH + 102.0;
    SSFlippedView *ctrlCard = SSMakeCard(NSMakeRect(24, y, cardW, ctrlH));

    SSFlippedView *modeList =
        [[SSFlippedView alloc] initWithFrame:NSMakeRect(0, 0, cardW - 32, modeRowsH)];
    modeList.fillColor = nil;
    for (NSUInteger i = 0; i < self.modes.count; i++) {
        SSDisplayModeInfo *m = self.modes[i];
        BOOL isSel = ((NSInteger)i == self.selectedModeIndex);
        NSButton *rowBtn =
            [[NSButton alloc] initWithFrame:NSMakeRect(0, (CGFloat)i * 32.0, cardW - 32, 26)];
        [rowBtn setBezelStyle:NSBezelStyleRounded];
        [rowBtn setTitle:(isSel ? [NSString stringWithFormat:@"✓ %@", [m label]] : [m label])];
        [rowBtn setTag:(NSInteger)i];
        [rowBtn setTarget:self];
        [rowBtn setAction:@selector(selectResolutionRow:)];
        [rowBtn setAutoresizingMask:NSViewWidthSizable];
        [modeList addSubview:rowBtn];
    }

    if (self.modes.count > kMaxVisibleModeRows) {
        NSScrollView *modeScroll =
            [[NSScrollView alloc] initWithFrame:NSMakeRect(16, 12, cardW - 32, modeListH)];
        [modeScroll setDocumentView:modeList];
        [modeScroll setHasVerticalScroller:YES];
        [modeScroll setHasHorizontalScroller:NO];
        [modeScroll setAutohidesScrollers:YES];
        [modeScroll setBorderType:NSNoBorder];
        [modeScroll setDrawsBackground:NO];
        [ctrlCard addSubview:modeScroll];
    } else {
        [modeList setFrameOrigin:NSMakePoint(16, 12)];
        [ctrlCard addSubview:modeList];
    }

    CGFloat sepY = 18.0 + modeListH;
    [ctrlCard addSubview:SSMakeSeparator(NSMakeRect(16, sepY, cardW - 32, 1))];

    CGFloat swRowY = sepY + 10.0;
    [ctrlCard addSubview:SSMakeLabel(NSMakeRect(16, swRowY + 2, cardW - 88, 20),
                                     @"Enable HiDPI (2×) Retina Scaling", 13.0, NSFontWeightRegular,
                                     [NSColor labelColor])];
    self.hidpiSwitch = SSMakeSwitch(NSMakeRect(cardW - 54, swRowY, 38, 22), (scale >= 1.5), self,
                                    @selector(hidpiSwitchToggled:));
    [ctrlCard addSubview:self.hidpiSwitch];

    [ctrlCard addSubview:SSMakeSeparator(NSMakeRect(16, swRowY + 34, cardW - 32, 1))];

    CGFloat btnY = swRowY + 46.0;
    NSButton *applyBtn = [[NSButton alloc] initWithFrame:NSMakeRect(16, btnY, 160, 28)];
    [applyBtn setTitle:@"Apply Display Mode"];
    [applyBtn setBezelStyle:NSBezelStyleRounded];
    [applyBtn setKeyEquivalent:@"\r"];
    [applyBtn setTarget:self];
    [applyBtn setAction:@selector(applySelectedDisplaySettings:)];
    [ctrlCard addSubview:applyBtn];

    NSString *statusMsg = self.pendingStatusMessage.length
                              ? self.pendingStatusMessage
                              : @"Changes auto-revert in 15s if unconfirmed";
    self.statusLabel = SSMakeLabel(NSMakeRect(188, btnY + 5, cardW - 204, 18), statusMsg, 11.0,
                                   NSFontWeightRegular, [NSColor secondaryLabelColor]);
    [self.statusLabel setAutoresizingMask:NSViewWidthSizable];
    [ctrlCard addSubview:self.statusLabel];

    [root addSubview:ctrlCard];
    y += ctrlH + 24.0;

    NSRect f = root.frame;
    /* Pages size to their content; the app fits the window (P8-DIFF-3). */
    f.size.height = y;
    root.frame = f;
}

@end

/* ========================================================================= */
/* 4. Sound Pane (CoreAudio HAL + NSSwitch)                                  */
/* ========================================================================= */

@interface SSSoundPaneController ()
@property (nonatomic, strong) NSSlider *volumeSlider;
@property (nonatomic, strong) SSAlignedLabelView *volumeReadout;
@property (nonatomic, strong) NSSwitch *muteSwitch;
@property (nonatomic, strong) NSTextField *soundStatusLabel;
@property (nonatomic, strong) NSArray<SSAudioDeviceInfo *> *outputDevices;
@end

@implementation SSSoundPaneController

- (void)dealloc {
    [[SSBackend sharedBackend] stopAudioPropertyListener];
}

- (void)willDisappear {
    [[SSBackend sharedBackend] stopAudioPropertyListener];
}

- (void)_updateVolumeReadout {
    SSBackend *be = [SSBackend sharedBackend];
    float vol = [be masterVolumeScalar];
    float db = [be masterVolumeDecibels];
    BOOL muted = [be isMuted];
    if (self.volumeSlider)
        [self.volumeSlider setFloatValue:vol * 100.0f];
    if (self.muteSwitch)
        [self.muteSwitch setState:(muted ? NSControlStateValueOn : NSControlStateValueOff)];
    if (self.volumeReadout) {
        [self.volumeReadout setStringValue:[NSString stringWithFormat:@"%d%% (%.1f dB)%@",
                                                                      (int)roundf(vol * 100.0f), db,
                                                                      muted ? @" • Muted" : @""]];
    }
}

- (void)selectOutputDevice:(NSButton *)sender {
    NSInteger idx = sender.tag;
    if (idx < 0 || (NSUInteger)idx >= self.outputDevices.count)
        return;
    SSAudioDeviceInfo *dev = self.outputDevices[(NSUInteger)idx];
    BOOL ok = [[SSBackend sharedBackend] setDefaultOutputAudioDevice:dev.deviceID];
    [self rebuildUI];
    if (self.soundStatusLabel) {
        [self.soundStatusLabel
            setStringValue:ok ? [NSString stringWithFormat:@"Output switched to %@.", dev.name]
                              : [NSString stringWithFormat:@"Failed to switch output to %@.",
                                                           dev.name]];
    }
    SSPresentWindowForViewNow(self.rootView);
}

- (void)volumeChanged:(NSSlider *)sender {
    float scalar = [sender floatValue] / 100.0f;
    [[SSBackend sharedBackend] setMasterVolumeScalar:scalar];
    [self _updateVolumeReadout];
    SSPresentWindowForViewNow(self.rootView);
}

- (void)muteToggled:(NSSwitch *)sender {
    BOOL muted = ([sender state] == NSControlStateValueOn);
    [[SSBackend sharedBackend] setMuted:muted];
    [self _updateVolumeReadout];
    SSPresentWindowForViewNow(self.rootView);
}

- (void)playTestSound:(id)sender {
    (void)sender;
    BOOL ok = [[SSBackend sharedBackend] playTestAlertSound];
    if (self.soundStatusLabel) {
        [self.soundStatusLabel setStringValue:ok ? @"Played PCM alert chime via CoreAudio HAL."
                                                 : @"Audio output device unavailable."];
    }
    SSPresentWindowForViewNow(self.rootView);
}

- (void)rebuildUI {
    [self clearRootSubviews];
    SSFlippedView *root = (SSFlippedView *)self.rootView;
    root.fillColor = [SSTheme currentTheme].detailBackground;

    CGFloat w = root.bounds.size.width;
    CGFloat cardW = w - 48.0;
    CGFloat y =
        [self addIntroToView:root
                    subtitle:@"Output devices, master volume, and live CoreAudio HAL sync"];

    SSBackend *be = [SSBackend sharedBackend];
    NSArray<SSAudioDeviceInfo *> *devs = [be outputAudioDevices];
    self.outputDevices = devs;

    /* Output devices card */
    [root addSubview:SSMakeLabel(NSMakeRect(26, y, cardW, 20), @"Output Devices", 13.0,
                                 NSFontWeightSemibold, [NSColor labelColor])];
    y += 24.0;

    CGFloat devCardH = MAX((NSUInteger)1, devs.count) * 40.0;
    SSFlippedView *devCard = SSMakeCard(NSMakeRect(24, y, cardW, devCardH));
    if (devs.count == 0) {
        [devCard addSubview:SSMakeLabel(NSMakeRect(16, 10, cardW - 32, 20),
                                        @"No CoreAudio output devices detected", 13.0,
                                        NSFontWeightRegular, [NSColor secondaryLabelColor])];
    } else {
        for (NSUInteger i = 0; i < devs.count; i++) {
            SSAudioDeviceInfo *d = devs[i];
            CGFloat rowY = i * 40.0;
            NSString *val =
                d.isDefaultOutput
                    ? [NSString stringWithFormat:@"Active • ID %u", (unsigned)d.deviceID]
                    : [NSString stringWithFormat:@"ID %u", (unsigned)d.deviceID];
            SSAddKeyValueRow(devCard, rowY, cardW - 108.0, d.name, val, (i + 1 < devs.count));

            NSButton *useBtn =
                [[NSButton alloc] initWithFrame:NSMakeRect(cardW - 100.0, rowY + 7.0, 84.0, 26.0)];
            [useBtn setTitle:(d.isDefaultOutput ? @"Selected" : @"Use")];
            [useBtn setBezelStyle:NSBezelStyleRounded];
            [useBtn setEnabled:!d.isDefaultOutput];
            [useBtn setTag:(NSInteger)i];
            [useBtn setTarget:self];
            [useBtn setAction:@selector(selectOutputDevice:)];
            [devCard addSubview:useBtn];
        }
    }
    [root addSubview:devCard];
    y += devCardH + 20.0;

    /* Volume & Mute card */
    [root addSubview:SSMakeLabel(NSMakeRect(26, y, cardW, 20), @"Output Volume", 13.0,
                                 NSFontWeightSemibold, [NSColor labelColor])];
    y += 24.0;

    SSFlippedView *volCard = SSMakeCard(NSMakeRect(24, y, cardW, 166));
    [volCard addSubview:SSMakeAlignedLabel(NSMakeRect(16, 14, 150, 20), @"Master Volume", 13.0,
                                           NSFontWeightRegular, [NSColor labelColor], 0)];

    self.volumeReadout = SSMakeAlignedLabel(NSMakeRect(170, 14, cardW - 186, 20), @"", 12.5,
                                            NSFontWeightRegular, [NSColor secondaryLabelColor], 2);
    [self.volumeReadout setAutoresizingMask:NSViewWidthSizable];
    [volCard addSubview:self.volumeReadout];

    self.volumeSlider = [[NSSlider alloc] initWithFrame:NSMakeRect(16, 40, cardW - 32, 24)];
    [self.volumeSlider setMinValue:0.0];
    [self.volumeSlider setMaxValue:100.0];
    [self.volumeSlider setContinuous:YES];
    [self.volumeSlider setTarget:self];
    [self.volumeSlider setAction:@selector(volumeChanged:)];
    [self.volumeSlider setAutoresizingMask:NSViewWidthSizable];
    [volCard addSubview:self.volumeSlider];

    [volCard addSubview:SSMakeSeparator(NSMakeRect(16, 74, cardW - 32, 1))];

    [volCard addSubview:SSMakeLabel(NSMakeRect(16, 86, cardW - 88, 20), @"Mute Output", 13.0,
                                    NSFontWeightRegular, [NSColor labelColor])];
    self.muteSwitch =
        SSMakeSwitch(NSMakeRect(cardW - 54, 85, 38, 22), NO, self, @selector(muteToggled:));
    [volCard addSubview:self.muteSwitch];

    [volCard addSubview:SSMakeSeparator(NSMakeRect(16, 118, cardW - 32, 1))];

    NSButton *testBtn = [[NSButton alloc] initWithFrame:NSMakeRect(16, 128, 152, 28)];
    [testBtn setTitle:@"Test Alert Sound"];
    [testBtn setBezelStyle:NSBezelStyleRounded];
    [testBtn setTarget:self];
    [testBtn setAction:@selector(playTestSound:)];
    [volCard addSubview:testBtn];

    self.soundStatusLabel = SSMakeLabel(NSMakeRect(180, 134, cardW - 196, 18), @"", 11.0,
                                        NSFontWeightRegular, [NSColor secondaryLabelColor]);
    [self.soundStatusLabel setAutoresizingMask:NSViewWidthSizable];
    [volCard addSubview:self.soundStatusLabel];

    [root addSubview:volCard];
    y += 190.0;

    [self _updateVolumeReadout];

    __weak SSSoundPaneController *weakSelf = self;
    [be startAudioPropertyListenerWithCallback:^{
        [weakSelf _updateVolumeReadout];
    }];

    NSRect f = root.frame;
    /* Pages size to their content; the app fits the window (P8-DIFF-3). */
    f.size.height = y;
    root.frame = f;
}

@end

/* ========================================================================= */
/* 5. Network & Wi-Fi Pane (SystemConfiguration + getifaddrs + CoreWLAN)     */
/* ========================================================================= */

@interface SSNetworkPaneController ()
@property (nonatomic, strong) NSTextField *dnsServersField;
@property (nonatomic, strong) NSTextField *searchDomainsField;
@property (nonatomic, strong) NSTextField *dnsStatusLabel;
@property (nonatomic, copy) NSString *pendingDNSStatus;
@property (nonatomic, strong) NSTextField *wifiStatusLabel;
@property (nonatomic, strong) NSTextField *wifiSSIDField;
@property (nonatomic, strong) NSSecureTextField *wifiPassField;
@end

@implementation SSNetworkPaneController

static NSArray<NSString *> *SSSplitCSVOrSpaces(NSString *raw) {
    if (!raw || raw.length == 0)
        return @[];
    NSCharacterSet *sep = [NSCharacterSet characterSetWithCharactersInString:@", \t\n"];
    NSMutableArray<NSString *> *out = [NSMutableArray array];
    for (NSString *tok in [raw componentsSeparatedByCharactersInSet:sep]) {
        if (tok.length > 0)
            [out addObject:tok];
    }
    return out;
}

- (void)applyDNS:(id)sender {
    (void)sender;
    NSArray<NSString *> *servers = SSSplitCSVOrSpaces([self.dnsServersField stringValue]);
    NSArray<NSString *> *domains = SSSplitCSVOrSpaces([self.searchDomainsField stringValue]);
    NSString *err = nil;
    BOOL ok = [[SSBackend sharedBackend] setDNSServers:servers searchDomains:domains error:&err];
    self.pendingDNSStatus =
        ok ? @"Applied via SCDynamicStore → /etc/resolv.conf." : (err ?: @"Failed to update DNS.");
    [self.dnsStatusLabel setStringValue:self.pendingDNSStatus];
    SSPresentWindowForViewNow(self.rootView);
}

- (void)resetDNS:(id)sender {
    (void)sender;
    NSString *err = nil;
    BOOL ok = [[SSBackend sharedBackend] resetDNSToAutomaticWithError:&err];
    if (ok) {
        self.pendingDNSStatus = @"Reset DNS to automatic configuration.";
        [self scheduleRebuildUI];
    } else {
        self.pendingDNSStatus = (err ?: @"Failed to reset DNS.");
        [self.dnsStatusLabel setStringValue:self.pendingDNSStatus];
        SSPresentWindowForViewNow(self.rootView);
    }
}

- (void)scanWiFi:(id)sender {
    (void)sender;
    NSString *err = nil;
    NSArray<NSString *> *nets = [[SSBackend sharedBackend] scanWiFiSSIDs:&err];
    if (nets.count > 0) {
        [self.wifiStatusLabel
            setStringValue:[NSString stringWithFormat:@"Found: %@",
                                                      [nets componentsJoinedByString:@", "]]];
        [self.wifiSSIDField setStringValue:nets[0]];
    } else {
        [self.wifiStatusLabel setStringValue:(err ?: @"No Wi-Fi networks found.")];
    }
    SSPresentWindowForViewNow(self.rootView);
}

- (void)joinWiFi:(id)sender {
    (void)sender;
    NSString *err = nil;
    BOOL ok = [[SSBackend sharedBackend] joinWiFiSSID:[self.wifiSSIDField stringValue]
                                             password:[self.wifiPassField stringValue]
                                                error:&err];
    [self.wifiStatusLabel
        setStringValue:ok ? @"Connected to Wi-Fi network." : (err ?: @"Unable to join Wi-Fi.")];
    SSPresentWindowForViewNow(self.rootView);
}

- (void)rebuildUI {
    [self clearRootSubviews];
    SSFlippedView *root = (SSFlippedView *)self.rootView;
    root.fillColor = [SSTheme currentTheme].detailBackground;

    CGFloat w = root.bounds.size.width;
    CGFloat cardW = w - 48.0;
    CGFloat y =
        [self addIntroToView:root
                    subtitle:@"Active interfaces, atomic SystemConfiguration DNS, and CoreWLAN"];

    SSBackend *be = [SSBackend sharedBackend];
    NSArray<SSNetInterfaceInfo *> *ifaces = [be activeNetworkInterfaces];

    /* Active Interfaces card */
    [root addSubview:SSMakeLabel(NSMakeRect(26, y, cardW, 20), @"Active Interfaces", 13.0,
                                 NSFontWeightSemibold, [NSColor labelColor])];
    y += 24.0;

    CGFloat ifCardH = MAX((NSUInteger)1, ifaces.count) * 40.0;
    SSFlippedView *ifCard = SSMakeCard(NSMakeRect(24, y, cardW, ifCardH));
    if (ifaces.count == 0) {
        [ifCard addSubview:SSMakeLabel(NSMakeRect(16, 10, cardW - 32, 20), @"No active interfaces",
                                       13.0, NSFontWeightRegular, [NSColor secondaryLabelColor])];
    } else {
        for (NSUInteger i = 0; i < ifaces.count; i++) {
            SSNetInterfaceInfo *ni = ifaces[i];
            BOOL hasIP = (ni.ipv4Address.length > 0 && ![ni.ipv4Address hasPrefix:@"No IPv4"]);
            NSString *val =
                (hasIP && ni.router.length > 0 && ![ni.router isEqualToString:@"—"])
                    ? [NSString stringWithFormat:@"%@  •  Router %@", ni.ipv4Address, ni.router]
                    : (ni.ipv4Address ?: @"No IPv4 assigned");
            SSAddKeyValueRow(ifCard, i * 40.0, cardW,
                             [NSString stringWithFormat:@"%@ (%@)", ni.name,
                                                        ni.active ? @"Connected" : @"Inactive"],
                             val, (i + 1 < ifaces.count));
        }
    }
    [root addSubview:ifCard];
    y += ifCardH + 20.0;

    /* DNS Configuration card */
    [root addSubview:SSMakeLabel(NSMakeRect(26, y, cardW, 20), @"DNS Configuration", 13.0,
                                 NSFontWeightSemibold, [NSColor labelColor])];
    y += 24.0;

    SSFlippedView *dnsCard = SSMakeCard(NSMakeRect(24, y, cardW, 136));
    [dnsCard addSubview:SSMakeAlignedLabel(NSMakeRect(16, 13, 124, 24), @"DNS Servers", 13.0,
                                           NSFontWeightRegular, [NSColor labelColor], 0)];
    self.dnsServersField = [[NSTextField alloc] initWithFrame:NSMakeRect(144, 13, cardW - 160, 24)];
    [self.dnsServersField setStringValue:[[be dnsServers] componentsJoinedByString:@", "]];
    [self.dnsServersField setAutoresizingMask:NSViewWidthSizable];
    [dnsCard addSubview:self.dnsServersField];

    [dnsCard addSubview:SSMakeSeparator(NSMakeRect(16, 46, cardW - 32, 1))];

    [dnsCard addSubview:SSMakeAlignedLabel(NSMakeRect(16, 55, 124, 24), @"Search Domains", 13.0,
                                           NSFontWeightRegular, [NSColor labelColor], 0)];
    self.searchDomainsField =
        [[NSTextField alloc] initWithFrame:NSMakeRect(144, 55, cardW - 160, 24)];
    [self.searchDomainsField setStringValue:[[be dnsSearchDomains] componentsJoinedByString:@", "]];
    [self.searchDomainsField setAutoresizingMask:NSViewWidthSizable];
    [dnsCard addSubview:self.searchDomainsField];

    [dnsCard addSubview:SSMakeSeparator(NSMakeRect(16, 88, cardW - 32, 1))];

    NSButton *applyDnsBtn = [[NSButton alloc] initWithFrame:NSMakeRect(16, 98, 108, 26)];
    [applyDnsBtn setTitle:@"Apply DNS"];
    [applyDnsBtn setBezelStyle:NSBezelStyleRounded];
    [applyDnsBtn setKeyEquivalent:@"\r"];
    [applyDnsBtn setTarget:self];
    [applyDnsBtn setAction:@selector(applyDNS:)];
    [dnsCard addSubview:applyDnsBtn];

    NSButton *resetDnsBtn = [[NSButton alloc] initWithFrame:NSMakeRect(132, 98, 126, 26)];
    [resetDnsBtn setTitle:@"Reset Automatic"];
    [resetDnsBtn setBezelStyle:NSBezelStyleRounded];
    [resetDnsBtn setTarget:self];
    [resetDnsBtn setAction:@selector(resetDNS:)];
    [dnsCard addSubview:resetDnsBtn];

    self.dnsStatusLabel =
        SSMakeLabel(NSMakeRect(268, 103, cardW - 284, 18), self.pendingDNSStatus ?: @"", 11.0,
                    NSFontWeightRegular, [NSColor secondaryLabelColor]);
    [self.dnsStatusLabel setAutoresizingMask:NSViewWidthSizable];
    [dnsCard addSubview:self.dnsStatusLabel];

    [root addSubview:dnsCard];
    y += 156.0;

    /* Wi-Fi (CoreWLAN) card */
    [root addSubview:SSMakeLabel(NSMakeRect(26, y, cardW, 20), @"Wi-Fi (CoreWLAN)", 13.0,
                                 NSFontWeightSemibold, [NSColor labelColor])];
    y += 24.0;

    SSWiFiStatus *wifi = [be readWiFiStatus];
    SSFlippedView *wifiCard = SSMakeCard(NSMakeRect(24, y, cardW, wifi.available ? 132.0 : 48.0));
    self.wifiStatusLabel = SSMakeLabel(NSMakeRect(16, 14, cardW - 32, 20), wifi.statusText, 13.0,
                                       NSFontWeightRegular, [NSColor secondaryLabelColor]);
    [self.wifiStatusLabel setAutoresizingMask:NSViewWidthSizable];
    [wifiCard addSubview:self.wifiStatusLabel];

    if (wifi.available) {
        [wifiCard addSubview:SSMakeSeparator(NSMakeRect(16, 44, cardW - 32, 1))];
        self.wifiSSIDField = [[NSTextField alloc] initWithFrame:NSMakeRect(16, 54, 190, 24)];
        [self.wifiSSIDField setStringValue:(wifi.ssid ?: @"")];
        [wifiCard addSubview:self.wifiSSIDField];

        self.wifiPassField = [[NSSecureTextField alloc] initWithFrame:NSMakeRect(216, 54, 170, 24)];
        [wifiCard addSubview:self.wifiPassField];

        NSButton *scanBtn = [[NSButton alloc] initWithFrame:NSMakeRect(16, 92, 118, 26)];
        [scanBtn setTitle:@"Scan Networks"];
        [scanBtn setBezelStyle:NSBezelStyleRounded];
        [scanBtn setTarget:self];
        [scanBtn setAction:@selector(scanWiFi:)];
        [wifiCard addSubview:scanBtn];

        NSButton *joinBtn = [[NSButton alloc] initWithFrame:NSMakeRect(144, 92, 114, 26)];
        [joinBtn setTitle:@"Join Network"];
        [joinBtn setBezelStyle:NSBezelStyleRounded];
        [joinBtn setTarget:self];
        [joinBtn setAction:@selector(joinWiFi:)];
        [wifiCard addSubview:joinBtn];
    }

    [root addSubview:wifiCard];
    y += (wifi.available ? 156.0 : 72.0);

    NSRect f = root.frame;
    /* Pages size to their content; the app fits the window (P8-DIFF-3). */
    f.size.height = y;
    root.frame = f;
}

@end

/* ========================================================================= */
/* 6. Keyboard & Mouse/Trackpad Pane (IOKit HID + NSSwitch)                  */
/* ========================================================================= */

@interface SSKeyboardMousePaneController ()
@property (nonatomic, strong) NSSwitch *naturalScrollSwitch;
@property (nonatomic, strong) NSSlider *pointerSpeedSlider;
@property (nonatomic, strong) SSAlignedLabelView *pointerSpeedLabel;
@property (nonatomic, strong) NSSlider *keyRepeatSlider;
@property (nonatomic, strong) SSAlignedLabelView *keyRepeatLabel;
@property (nonatomic, strong) NSSlider *delayRepeatSlider;
@property (nonatomic, strong) SSAlignedLabelView *delayRepeatLabel;
@end

@implementation SSKeyboardMousePaneController

- (void)naturalScrollToggled:(NSSwitch *)sender {
    [[SSBackend sharedBackend]
        setNaturalScrollingEnabled:([sender state] == NSControlStateValueOn)];
    SSPresentWindowForViewNow(self.rootView);
}

- (void)pointerSpeedChanged:(NSSlider *)sender {
    double val = [sender doubleValue];
    [[SSBackend sharedBackend] setPointerTrackingSpeed:val];
    [self.pointerSpeedLabel setStringValue:[NSString stringWithFormat:@"%.2f×", val]];
    SSPresentWindowForViewNow(self.rootView);
}

- (void)keyRepeatChanged:(NSSlider *)sender {
    int64_t ms = (int64_t)llround([sender doubleValue]);
    [[SSBackend sharedBackend] setKeyRepeatNanoseconds:ms * 1000000LL];
    [self.keyRepeatLabel setStringValue:[NSString stringWithFormat:@"%lld ms", ms]];
    SSPresentWindowForViewNow(self.rootView);
}

- (void)delayRepeatChanged:(NSSlider *)sender {
    int64_t ms = (int64_t)llround([sender doubleValue]);
    [[SSBackend sharedBackend] setInitialKeyRepeatNanoseconds:ms * 1000000LL];
    [self.delayRepeatLabel setStringValue:[NSString stringWithFormat:@"%lld ms", ms]];
    SSPresentWindowForViewNow(self.rootView);
}

- (void)rebuildUI {
    [self clearRootSubviews];
    SSFlippedView *root = (SSFlippedView *)self.rootView;
    root.fillColor = [SSTheme currentTheme].detailBackground;

    CGFloat w = root.bounds.size.width;
    CGFloat cardW = w - 48.0;
    CGFloat y = [self
        addIntroToView:root
              subtitle:@"Live IOKit HID pointer tracking, scrolling, and key repeat settings"];

    SSBackend *be = [SSBackend sharedBackend];
    BOOL natScroll = [be isNaturalScrollingEnabled];
    double ptrSpeed = [be pointerTrackingSpeed];
    int64_t keyRepMs = [be keyRepeatNanoseconds] / 1000000LL;
    int64_t delayMs = [be initialKeyRepeatNanoseconds] / 1000000LL;

    /* Mouse & Trackpad card */
    [root addSubview:SSMakeLabel(NSMakeRect(26, y, cardW, 20), @"Mouse & Trackpad", 13.0,
                                 NSFontWeightSemibold, [NSColor labelColor])];
    y += 24.0;

    SSFlippedView *mouseCard = SSMakeCard(NSMakeRect(24, y, cardW, 134));
    [mouseCard addSubview:SSMakeLabel(NSMakeRect(16, 12, cardW - 88, 20), @"Natural Scrolling",
                                      13.0, NSFontWeightRegular, [NSColor labelColor])];
    [mouseCard addSubview:SSMakeLabel(NSMakeRect(16, 32, cardW - 88, 16),
                                      @"Content tracks finger movement", 11.0, NSFontWeightRegular,
                                      [NSColor secondaryLabelColor])];
    self.naturalScrollSwitch = SSMakeSwitch(NSMakeRect(cardW - 54, 19, 38, 22), natScroll, self,
                                            @selector(naturalScrollToggled:));
    [mouseCard addSubview:self.naturalScrollSwitch];

    [mouseCard addSubview:SSMakeSeparator(NSMakeRect(16, 58, cardW - 32, 1))];

    [mouseCard addSubview:SSMakeAlignedLabel(NSMakeRect(16, 68, 200, 20), @"Tracking Speed", 13.0,
                                             NSFontWeightRegular, [NSColor labelColor], 0)];
    self.pointerSpeedLabel = SSMakeAlignedLabel(
        NSMakeRect(220, 68, cardW - 236, 20), [NSString stringWithFormat:@"%.2f×", ptrSpeed], 12.5,
        NSFontWeightRegular, [NSColor secondaryLabelColor], 2);
    [self.pointerSpeedLabel setAutoresizingMask:NSViewWidthSizable];
    [mouseCard addSubview:self.pointerSpeedLabel];

    self.pointerSpeedSlider = [[NSSlider alloc] initWithFrame:NSMakeRect(16, 94, cardW - 32, 24)];
    [self.pointerSpeedSlider setMinValue:0.25];
    [self.pointerSpeedSlider setMaxValue:3.0];
    [self.pointerSpeedSlider setDoubleValue:ptrSpeed];
    [self.pointerSpeedSlider setTarget:self];
    [self.pointerSpeedSlider setAction:@selector(pointerSpeedChanged:)];
    [self.pointerSpeedSlider setAutoresizingMask:NSViewWidthSizable];
    [mouseCard addSubview:self.pointerSpeedSlider];

    [root addSubview:mouseCard];
    y += 154.0;

    /* Keyboard card */
    [root addSubview:SSMakeLabel(NSMakeRect(26, y, cardW, 20), @"Keyboard", 13.0,
                                 NSFontWeightSemibold, [NSColor labelColor])];
    y += 24.0;

    SSFlippedView *kbCard = SSMakeCard(NSMakeRect(24, y, cardW, 148));
    [kbCard addSubview:SSMakeAlignedLabel(NSMakeRect(16, 14, 200, 20), @"Key Repeat Rate", 13.0,
                                          NSFontWeightRegular, [NSColor labelColor], 0)];
    self.keyRepeatLabel = SSMakeAlignedLabel(NSMakeRect(220, 14, cardW - 236, 20),
                                             [NSString stringWithFormat:@"%lld ms", keyRepMs], 12.5,
                                             NSFontWeightRegular, [NSColor secondaryLabelColor], 2);
    [self.keyRepeatLabel setAutoresizingMask:NSViewWidthSizable];
    [kbCard addSubview:self.keyRepeatLabel];

    self.keyRepeatSlider = [[NSSlider alloc] initWithFrame:NSMakeRect(16, 40, cardW - 32, 24)];
    [self.keyRepeatSlider setMinValue:15.0];
    [self.keyRepeatSlider setMaxValue:150.0];
    [self.keyRepeatSlider setDoubleValue:(double)keyRepMs];
    [self.keyRepeatSlider setTarget:self];
    [self.keyRepeatSlider setAction:@selector(keyRepeatChanged:)];
    [self.keyRepeatSlider setAutoresizingMask:NSViewWidthSizable];
    [kbCard addSubview:self.keyRepeatSlider];

    [kbCard addSubview:SSMakeSeparator(NSMakeRect(16, 74, cardW - 32, 1))];

    [kbCard addSubview:SSMakeAlignedLabel(NSMakeRect(16, 84, 200, 20), @"Delay Until Repeat", 13.0,
                                          NSFontWeightRegular, [NSColor labelColor], 0)];
    self.delayRepeatLabel = SSMakeAlignedLabel(
        NSMakeRect(220, 84, cardW - 236, 20), [NSString stringWithFormat:@"%lld ms", delayMs], 12.5,
        NSFontWeightRegular, [NSColor secondaryLabelColor], 2);
    [self.delayRepeatLabel setAutoresizingMask:NSViewWidthSizable];
    [kbCard addSubview:self.delayRepeatLabel];

    self.delayRepeatSlider = [[NSSlider alloc] initWithFrame:NSMakeRect(16, 110, cardW - 32, 24)];
    [self.delayRepeatSlider setMinValue:150.0];
    [self.delayRepeatSlider setMaxValue:1200.0];
    [self.delayRepeatSlider setDoubleValue:(double)delayMs];
    [self.delayRepeatSlider setTarget:self];
    [self.delayRepeatSlider setAction:@selector(delayRepeatChanged:)];
    [self.delayRepeatSlider setAutoresizingMask:NSViewWidthSizable];
    [kbCard addSubview:self.delayRepeatSlider];

    [root addSubview:kbCard];
    y += 172.0;

    NSRect f = root.frame;
    /* Pages size to their content; the app fits the window (P8-DIFF-3). */
    f.size.height = y;
    root.frame = f;
}

@end

/* ========================================================================= */
/* 7. Users & Login Options Pane (NSSwitch)                                  */
/* ========================================================================= */

@interface SSUsersPaneController ()
@property (nonatomic, strong) SSUserInfo *userInfo;
@property (nonatomic, strong) NSSwitch *autoLoginSwitch;
@property (nonatomic, strong) NSTextField *userStatusLabel;
@property (nonatomic, strong) NSWindow *pwSheet;
@property (nonatomic, strong) NSSecureTextField *curPwField;
@property (nonatomic, strong) NSSecureTextField *updatedPwField;
@property (nonatomic, strong) NSSecureTextField *confirmPwField;
@property (nonatomic, strong) NSTextField *pwSheetErrorLabel;
@end

@implementation SSUsersPaneController

- (void)autoLoginToggled:(NSSwitch *)sender {
    if (geteuid() != 0) {
        BOOL actual =
            [[SSBackend sharedBackend] isAutoLoginEnabledForUser:self.userInfo.username];
        [sender setState:(actual ? NSControlStateValueOn : NSControlStateValueOff)];
        [self.userStatusLabel
            setStringValue:@"Automatic login requires administrator privileges."];
        SSPresentWindowForViewNow(self.rootView);
        return;
    }
    BOOL enable = ([sender state] == NSControlStateValueOn);
    NSString *err = nil;
    BOOL ok = [[SSBackend sharedBackend] setAutoLoginUser:(enable ? self.userInfo.username : nil)
                                                    error:&err];
    if (ok) {
        [self.userStatusLabel
            setStringValue:enable ? [NSString stringWithFormat:@"Automatic login enabled for %@.",
                                                               self.userInfo.username]
                                  : @"Automatic login disabled."];
    } else {
        [sender setState:(enable ? NSControlStateValueOff : NSControlStateValueOn)];
        [self.userStatusLabel
            setStringValue:(err ?: @"Unable to update automatic login settings.")];
    }
    SSPresentWindowForViewNow(self.rootView);
}

- (void)openChangePasswordSheet:(id)sender {
    (void)sender;
    if (geteuid() != 0)
        return;
    NSWindow *hostWin = [self.rootView window];

    NSWindow *sheet =
        [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 392, 236)
                                    styleMask:(NSTitledWindowMask | NSClosableWindowMask)
                                      backing:NSBackingStoreBuffered
                                        defer:NO];
    [sheet setTitle:@"Change Password"];
    [SSTheme applyAppearanceToWindow:sheet];

    SSFlippedView *cv = [[SSFlippedView alloc] initWithFrame:NSMakeRect(0, 0, 392, 236)];
    cv.fillColor = [NSColor windowBackgroundColor];
    [sheet setContentView:cv];

    [cv addSubview:SSMakeLabel(NSMakeRect(20, 18, 352, 22),
                               [NSString stringWithFormat:@"Update password for %@",
                                                          self.userInfo.username],
                               14.0, NSFontWeightSemibold, [NSColor labelColor])];

    [cv addSubview:SSMakeLabel(NSMakeRect(20, 54, 126, 20), @"Current Password", 12.5,
                               NSFontWeightRegular, [NSColor labelColor])];
    self.curPwField = [[NSSecureTextField alloc] initWithFrame:NSMakeRect(152, 50, 220, 24)];
    [cv addSubview:self.curPwField];

    [cv addSubview:SSMakeLabel(NSMakeRect(20, 90, 126, 20), @"New Password", 12.5,
                               NSFontWeightRegular, [NSColor labelColor])];
    self.updatedPwField = [[NSSecureTextField alloc] initWithFrame:NSMakeRect(152, 86, 220, 24)];
    [cv addSubview:self.updatedPwField];

    [cv addSubview:SSMakeLabel(NSMakeRect(20, 126, 126, 20), @"Verify Password", 12.5,
                               NSFontWeightRegular, [NSColor labelColor])];
    self.confirmPwField = [[NSSecureTextField alloc] initWithFrame:NSMakeRect(152, 122, 220, 24)];
    [cv addSubview:self.confirmPwField];

    self.pwSheetErrorLabel = SSMakeLabel(NSMakeRect(20, 156, 352, 18), @"", 11.0,
                                         NSFontWeightRegular, [NSColor secondaryLabelColor]);
    [cv addSubview:self.pwSheetErrorLabel];

    NSButton *cancelBtn = [[NSButton alloc] initWithFrame:NSMakeRect(184, 188, 88, 28)];
    [cancelBtn setTitle:@"Cancel"];
    [cancelBtn setBezelStyle:NSBezelStyleRounded];
    [cancelBtn setTarget:self];
    [cancelBtn setAction:@selector(cancelPasswordSheet:)];
    [cv addSubview:cancelBtn];

    NSButton *saveBtn = [[NSButton alloc] initWithFrame:NSMakeRect(280, 188, 92, 28)];
    [saveBtn setTitle:@"Change"];
    [saveBtn setBezelStyle:NSBezelStyleRounded];
    [saveBtn setKeyEquivalent:@"\r"];
    [saveBtn setTarget:self];
    [saveBtn setAction:@selector(commitPasswordSheet:)];
    [cv addSubview:saveBtn];

    self.pwSheet = sheet;
    if (hostWin) {
        [NSApp beginSheet:sheet
            modalForWindow:hostWin
             modalDelegate:nil
            didEndSelector:NULL
               contextInfo:NULL];
    } else {
        [sheet center];
        [sheet makeKeyAndOrderFront:nil];
    }
}

- (void)cancelPasswordSheet:(id)sender {
    (void)sender;
    if (self.pwSheet) {
        [NSApp endSheet:self.pwSheet];
        [self.pwSheet orderOut:nil];
        self.pwSheet = nil;
    }
}

- (void)commitPasswordSheet:(id)sender {
    (void)sender;
    if (geteuid() != 0) {
        [self.pwSheetErrorLabel setStringValue:@"Requires administrator privileges."];
        return;
    }
    NSString *curPw = [self.curPwField stringValue] ?: @"";
    NSString *newPw = [self.updatedPwField stringValue] ?: @"";
    NSString *cfmPw = [self.confirmPwField stringValue] ?: @"";
    if (newPw.length == 0) {
        [self.pwSheetErrorLabel setStringValue:@"New password cannot be empty."];
        return;
    }
    if (![newPw isEqualToString:cfmPw]) {
        [self.pwSheetErrorLabel setStringValue:@"New passwords do not match."];
        return;
    }
    NSString *err = nil;
    BOOL ok = [[SSBackend sharedBackend] changePasswordForUser:self.userInfo.username
                                               currentPassword:curPw
                                                   newPassword:newPw
                                                         error:&err];
    if (ok) {
        [self cancelPasswordSheet:nil];
        [self.userStatusLabel setStringValue:@"Password updated via /usr/libexec/eden-auth."];
    } else {
        [self.pwSheetErrorLabel setStringValue:(err ?: @"Password update failed.")];
    }
}

- (void)rebuildUI {
    [self clearRootSubviews];
    SSFlippedView *root = (SSFlippedView *)self.rootView;
    root.fillColor = [SSTheme currentTheme].detailBackground;

    CGFloat w = root.bounds.size.width;
    CGFloat cardW = w - 48.0;
    CGFloat y = [self
        addIntroToView:root
              subtitle:@"Account identity, password management via eden-auth, and automatic login"];

    SSBackend *be = [SSBackend sharedBackend];
    self.userInfo = [be currentUserInfo];
    BOOL canAdminister = (geteuid() == 0);

    /* User Profile card */
    SSFlippedView *profileCard = SSMakeCard(NSMakeRect(24, y, cardW, 212));
    SSAvatarView *avatar = [[SSAvatarView alloc] initWithFrame:NSMakeRect(16, 14, 52, 52)];
    avatar.initials = self.userInfo.initials;
    avatar.circleColor = [NSColor controlAccentColor];
    [profileCard addSubview:avatar];

    [profileCard addSubview:SSMakeLabel(NSMakeRect(82, 18, cardW - 98, 22), self.userInfo.fullName,
                                        16.0, NSFontWeightSemibold, [NSColor labelColor])];
    [profileCard addSubview:SSMakeLabel(NSMakeRect(82, 42, cardW - 98, 18),
                                        [NSString stringWithFormat:@"@%@ • UID %u • Local Account",
                                                                   self.userInfo.username,
                                                                   (unsigned)self.userInfo.uid],
                                        12.0, NSFontWeightRegular, [NSColor secondaryLabelColor])];

    [profileCard addSubview:SSMakeSeparator(NSMakeRect(16, 78, cardW - 32, 1))];
    SSAddKeyValueRow(profileCard, 80, cardW, @"Home Directory", self.userInfo.homeDirectory, YES);
    SSAddKeyValueRow(profileCard, 120, cardW, @"Login Shell", self.userInfo.loginShell, YES);

    NSButton *pwBtn = [[NSButton alloc] initWithFrame:NSMakeRect(16, 170, 152, 28)];
    [pwBtn setTitle:@"Change Password..."];
    [pwBtn setBezelStyle:NSBezelStyleRounded];
    [pwBtn setTarget:self];
    [pwBtn setAction:@selector(openChangePasswordSheet:)];
    [pwBtn setEnabled:canAdminister];
    if (!canAdminister) {
        [pwBtn setToolTip:@"Requires administrator privileges."];
        NSTextField *pwHint =
            SSMakeLabel(NSMakeRect(180, 176, MAX(120.0, cardW - 196.0), 18),
                        @"Requires administrator privileges.", 11.0,
                        NSFontWeightRegular, [NSColor secondaryLabelColor]);
        [pwHint setAutoresizingMask:NSViewWidthSizable];
        [profileCard addSubview:pwHint];
    }
    [profileCard addSubview:pwBtn];

    [root addSubview:profileCard];
    y += 230.0;

    /* Login Options card */
    [root addSubview:SSMakeLabel(NSMakeRect(26, y, cardW, 20), @"Login Options", 13.0,
                                 NSFontWeightSemibold, [NSColor labelColor])];
    y += 24.0;

    BOOL autoOn = [be isAutoLoginEnabledForUser:self.userInfo.username];
    SSFlippedView *loginCard = SSMakeCard(NSMakeRect(24, y, cardW, 86));
    [loginCard addSubview:SSMakeLabel(NSMakeRect(16, 12, cardW - 88, 20),
                                      [NSString stringWithFormat:@"Automatic Login as %@",
                                                                 self.userInfo.username],
                                      13.0, NSFontWeightRegular, [NSColor labelColor])];
    NSString *loginStatus = nil;
    if (!canAdminister) {
        loginStatus = @"Automatic login requires administrator privileges.";
    } else if (autoOn) {
        loginStatus = [NSString stringWithFormat:@"Automatic login is enabled for %@.",
                                                 self.userInfo.username];
    } else {
        loginStatus = @"Require password when signing in.";
    }
    self.userStatusLabel =
        SSMakeLabel(NSMakeRect(16, 34, cardW - 88, 18), loginStatus, 11.0, NSFontWeightRegular,
                    [NSColor secondaryLabelColor]);
    [self.userStatusLabel setAutoresizingMask:NSViewWidthSizable];
    [loginCard addSubview:self.userStatusLabel];

    self.autoLoginSwitch = SSMakeSwitch(NSMakeRect(cardW - 54, 21, 38, 22), autoOn, self,
                                        @selector(autoLoginToggled:));
    [self.autoLoginSwitch setEnabled:canAdminister];
    if (!canAdminister)
        [self.autoLoginSwitch setToolTip:@"Requires administrator privileges."];
    [loginCard addSubview:self.autoLoginSwitch];

    [root addSubview:loginCard];
    y += 110.0;

    NSRect f = root.frame;
    /* Pages size to their content; the app fits the window (P8-DIFF-3). */
    f.size.height = y;
    root.frame = f;
}

@end

/* ========================================================================= */
/* 8. Privacy & Security Pane (Opt-In by Default — Zero Lockdown/Phone-Home) */
/* ========================================================================= */

@interface SSPrivacyPaneController ()
@property (nonatomic, strong) NSSwitch *aiSwitch;
@property (nonatomic, strong) NSSwitch *locationSwitch;
@property (nonatomic, strong) NSSwitch *telemetrySwitch;
@property (nonatomic, strong) NSSwitch *cloudSyncSwitch;
@property (nonatomic, strong) NSTextField *aiSubtitleLabel;
@property (nonatomic, strong) NSTextField *locationSubtitleLabel;
@property (nonatomic, strong) NSTextField *telemetrySubtitleLabel;
@property (nonatomic, strong) NSTextField *cloudSyncSubtitleLabel;
@property (nonatomic, strong) SSAlignedLabelView *postureValueLabel;
@end

@implementation SSPrivacyPaneController

- (NSString *)_postureStringForCount:(NSInteger)enabledCount {
    return (enabledCount == 0) ? @"All optional services off (zero phone-home)"
                               : [NSString stringWithFormat:@"%ld of 4 opt-in services enabled",
                                                            (long)enabledCount];
}

- (NSString *)privacyPostureText {
    if (self.postureValueLabel && self.postureValueLabel.text.length > 0) {
        return self.postureValueLabel.text;
    }
    SSBackend *be = [SSBackend sharedBackend];
    NSInteger enabledCount =
        ([be isLocalAIEnabled] ? 1 : 0) + ([be isLocationServicesEnabled] ? 1 : 0) +
        ([be isDiagnosticsTelemetryEnabled] ? 1 : 0) + ([be isCloudSyncEnabled] ? 1 : 0);
    return [self _postureStringForCount:enabledCount];
}

- (void)_refreshPrivacyStatusViews {
    SSBackend *be = [SSBackend sharedBackend];
    BOOL aiOn = [be isLocalAIEnabled];
    BOOL locOn = [be isLocationServicesEnabled];
    BOOL telOn = [be isDiagnosticsTelemetryEnabled];
    BOOL cloudOn = [be isCloudSyncEnabled];

    [self.aiSwitch setState:(aiOn ? NSControlStateValueOn : NSControlStateValueOff)];
    [self.locationSwitch setState:(locOn ? NSControlStateValueOn : NSControlStateValueOff)];
    [self.telemetrySwitch setState:(telOn ? NSControlStateValueOn : NSControlStateValueOff)];
    [self.cloudSyncSwitch setState:(cloudOn ? NSControlStateValueOn : NSControlStateValueOff)];

    [self.aiSubtitleLabel
        setStringValue:aiOn ? @"Local on-device inference enabled (no cloud prompts)"
                            : @"Off by default. Zero background models or cloud prompts."];
    [self.locationSubtitleLabel
        setStringValue:locOn ? @"Apps may request device location with your permission"
                             : @"Off by default. No app or service accesses your location."];
    [self.telemetrySubtitleLabel
        setStringValue:telOn
                           ? @"Opted in to share anonymized diagnostic summaries"
                           : @"Off by default. Zero crash or analytics uploads; logs stay local."];
    [self.cloudSyncSubtitleLabel
        setStringValue:cloudOn
                           ? @"Opted in to sync preferences and files across devices"
                           : @"Off by default. All settings and data stay local to this device."];

    NSInteger enabledCount = (aiOn ? 1 : 0) + (locOn ? 1 : 0) + (telOn ? 1 : 0) + (cloudOn ? 1 : 0);
    [self.postureValueLabel setStringValue:[self _postureStringForCount:enabledCount]];

    SSPresentWindowForViewNow(self.rootView);
}

- (void)toggleLocalAI:(NSSwitch *)sender {
    BOOL enabled = ([sender state] == NSControlStateValueOn);
    [[SSBackend sharedBackend] setLocalAIEnabled:enabled];
    [self _refreshPrivacyStatusViews];
}

- (void)toggleLocationServices:(NSSwitch *)sender {
    BOOL enabled = ([sender state] == NSControlStateValueOn);
    [[SSBackend sharedBackend] setLocationServicesEnabled:enabled];
    [self _refreshPrivacyStatusViews];
}

- (void)toggleDiagnosticsTelemetry:(NSSwitch *)sender {
    BOOL enabled = ([sender state] == NSControlStateValueOn);
    [[SSBackend sharedBackend] setDiagnosticsTelemetryEnabled:enabled];
    [self _refreshPrivacyStatusViews];
}

- (void)toggleCloudSync:(NSSwitch *)sender {
    BOOL enabled = ([sender state] == NSControlStateValueOn);
    [[SSBackend sharedBackend] setCloudSyncEnabled:enabled];
    [self _refreshPrivacyStatusViews];
}

- (void)rebuildUI {
    [self clearRootSubviews];
    SSFlippedView *root = (SSFlippedView *)self.rootView;
    root.fillColor = [SSTheme currentTheme].detailBackground;

    CGFloat w = root.bounds.size.width;
    CGFloat cardW = w - 48.0;
    CGFloat y =
        [self addIntroToView:root
                    subtitle:@"Opt-in by default — all AI, location, telemetry, and cloud services "
                             @"stay off unless you enable them"];

    SSBackend *be = [SSBackend sharedBackend];
    BOOL aiOn = [be isLocalAIEnabled];
    BOOL locOn = [be isLocationServicesEnabled];
    BOOL telOn = [be isDiagnosticsTelemetryEnabled];
    BOOL cloudOn = [be isCloudSyncEnabled];

    [root addSubview:SSMakeLabel(NSMakeRect(26, y, cardW, 20), @"Optional Services (Opt-In)", 13.0,
                                 NSFontWeightSemibold, [NSColor labelColor])];
    y += 24.0;

    CGFloat rowH = 66.0;
    CGFloat cardH = rowH * 4.0;
    SSFlippedView *card = SSMakeCard(NSMakeRect(24, y, cardW, cardH));

    /* Row 0: AI & FoundationModels (Local/On-Device) */
    [card addSubview:SSMakeLabel(NSMakeRect(16, 12, cardW - 88, 20),
                                 @"AI & FoundationModels (Local/On-Device)", 13.0,
                                 NSFontWeightMedium, [NSColor labelColor])];
    self.aiSubtitleLabel =
        SSMakeLabel(NSMakeRect(16, 34, cardW - 88, 18),
                    aiOn ? @"Local on-device inference enabled (no cloud prompts)"
                         : @"Off by default. Zero background models or cloud prompts.",
                    11.0, NSFontWeightRegular, [NSColor secondaryLabelColor]);
    [card addSubview:self.aiSubtitleLabel];
    self.aiSwitch =
        SSMakeSwitch(NSMakeRect(cardW - 54, 22, 38, 22), aiOn, self, @selector(toggleLocalAI:));
    [card addSubview:self.aiSwitch];
    [card addSubview:SSMakeSeparator(NSMakeRect(16, rowH - 1.0, cardW - 32, 1))];

    /* Row 1: Location Services */
    CGFloat r1 = rowH;
    [card addSubview:SSMakeLabel(NSMakeRect(16, r1 + 12, cardW - 88, 20), @"Location Services",
                                 13.0, NSFontWeightMedium, [NSColor labelColor])];
    self.locationSubtitleLabel =
        SSMakeLabel(NSMakeRect(16, r1 + 34, cardW - 88, 18),
                    locOn ? @"Apps may request device location with your permission"
                          : @"Off by default. No app or service accesses your location.",
                    11.0, NSFontWeightRegular, [NSColor secondaryLabelColor]);
    [card addSubview:self.locationSubtitleLabel];
    self.locationSwitch = SSMakeSwitch(NSMakeRect(cardW - 54, r1 + 22, 38, 22), locOn, self,
                                       @selector(toggleLocationServices:));
    [card addSubview:self.locationSwitch];
    [card addSubview:SSMakeSeparator(NSMakeRect(16, r1 + rowH - 1.0, cardW - 32, 1))];

    /* Row 2: Diagnostics & Telemetry */
    CGFloat r2 = rowH * 2.0;
    [card
        addSubview:SSMakeLabel(NSMakeRect(16, r2 + 12, cardW - 88, 20), @"Diagnostics & Telemetry",
                               13.0, NSFontWeightMedium, [NSColor labelColor])];
    self.telemetrySubtitleLabel =
        SSMakeLabel(NSMakeRect(16, r2 + 34, cardW - 88, 18),
                    telOn ? @"Opted in to share anonymized diagnostic summaries"
                          : @"Off by default. Zero crash or analytics uploads; logs stay local.",
                    11.0, NSFontWeightRegular, [NSColor secondaryLabelColor]);
    [card addSubview:self.telemetrySubtitleLabel];
    self.telemetrySwitch = SSMakeSwitch(NSMakeRect(cardW - 54, r2 + 22, 38, 22), telOn, self,
                                        @selector(toggleDiagnosticsTelemetry:));
    [card addSubview:self.telemetrySwitch];
    [card addSubview:SSMakeSeparator(NSMakeRect(16, r2 + rowH - 1.0, cardW - 32, 1))];

    /* Row 3: Cloud Sync */
    CGFloat r3 = rowH * 3.0;
    [card addSubview:SSMakeLabel(NSMakeRect(16, r3 + 12, cardW - 88, 20), @"Cloud Sync", 13.0,
                                 NSFontWeightMedium, [NSColor labelColor])];
    self.cloudSyncSubtitleLabel =
        SSMakeLabel(NSMakeRect(16, r3 + 34, cardW - 88, 18),
                    cloudOn ? @"Opted in to sync preferences and files across devices"
                            : @"Off by default. All settings and data stay local to this device.",
                    11.0, NSFontWeightRegular, [NSColor secondaryLabelColor]);
    [card addSubview:self.cloudSyncSubtitleLabel];
    self.cloudSyncSwitch = SSMakeSwitch(NSMakeRect(cardW - 54, r3 + 22, 38, 22), cloudOn, self,
                                        @selector(toggleCloudSync:));
    [card addSubview:self.cloudSyncSwitch];

    [root addSubview:card];
    y += cardH + 20.0;

    NSInteger enabledCount = (aiOn ? 1 : 0) + (locOn ? 1 : 0) + (telOn ? 1 : 0) + (cloudOn ? 1 : 0);
    SSFlippedView *postureCard = SSMakeCard(NSMakeRect(24, y, cardW, 44));
    SSAlignedLabelView *postureKey =
        SSMakeAlignedLabel(NSMakeRect(16, 12, 170, 20), @"Privacy Posture", 13.0,
                           NSFontWeightRegular, [NSColor labelColor], 0);
    self.postureValueLabel = SSMakeAlignedLabel(
        NSMakeRect(190, 12, cardW - 206, 20), [self _postureStringForCount:enabledCount], 13.0,
        NSFontWeightRegular, [NSColor secondaryLabelColor], 2);
    [self.postureValueLabel setAutoresizingMask:NSViewWidthSizable];
    [postureCard addSubview:postureKey];
    [postureCard addSubview:self.postureValueLabel];
    [root addSubview:postureCard];
    y += 68.0;

    NSRect f = root.frame;
    /* Pages size to their content; the app fits the window (P8-DIFF-3). */
    f.size.height = y;
    root.frame = f;
}

@end

/* ========================================================================= */
/* 9. Battery & Power Pane (IOKit IOPMPowerSource / AppleSmartBattery)       */
/* ========================================================================= */

@implementation SSPowerPaneController

- (void)rebuildUI {
    [self clearRootSubviews];
    SSFlippedView *root = (SSFlippedView *)self.rootView;
    root.fillColor = [SSTheme currentTheme].detailBackground;

    CGFloat w = root.bounds.size.width;
    CGFloat cardW = w - 48.0;
    CGFloat y = [self addIntroToView:root
                            subtitle:@"Live IOKit power source and battery health telemetry"];

    SSBackend *be = [SSBackend sharedBackend];
    SSBatteryInfo *bat = [be readBatteryInfo];

    /* Power status card */
    [root addSubview:SSMakeLabel(NSMakeRect(26, y, cardW, 20), @"Power Source", 13.0,
                                 NSFontWeightSemibold, [NSColor labelColor])];
    y += 24.0;

    NSInteger rows = bat.hasBattery ? (bat.healthPercent > 0 ? 4 : 3) : 2;
    SSFlippedView *statusCard = SSMakeCard(NSMakeRect(24, y, cardW, (CGFloat)rows * 40.0));
    CGFloat ry = 0.0;
    SSAddKeyValueRow(statusCard, ry, cardW, @"Power Source",
                     bat.powerSourceName ?: @"AC Power (Desktop / VM)", YES);
    ry += 40.0;
    if (bat.hasBattery) {
        SSAddKeyValueRow(statusCard, ry, cardW, @"Charge Status",
                         [SSBackend formatBatteryStatus:bat], YES);
        ry += 40.0;
        SSAddKeyValueRow(statusCard, ry, cardW, @"Cycle Count",
                         [NSString stringWithFormat:@"%ld", (long)bat.cycleCount],
                         bat.healthPercent > 0);
        ry += 40.0;
        if (bat.healthPercent > 0) {
            SSAddKeyValueRow(statusCard, ry, cardW, @"Maximum Capacity",
                             [NSString stringWithFormat:@"%ld%%", (long)bat.healthPercent], NO);
        }
    } else {
        SSAddKeyValueRow(statusCard, ry, cardW, @"Battery", @"Not installed", NO);
    }
    [root addSubview:statusCard];
    y += (CGFloat)rows * 40.0 + 24.0;

    NSRect f = root.frame;
    f.size.height = y;
    root.frame = f;
}

@end

/* ========================================================================= */
/* 10. Date & Time Pane (com.apple.menuextra.clock + timezone)               */
/* ========================================================================= */

@interface SSDateTimePaneController ()
@property (nonatomic, strong) SSAlignedLabelView *liveClockLabel;
@property (nonatomic, strong) SSAlignedLabelView *tzValueLabel;
@property (nonatomic, strong) NSArray<NSString *> *timeZones;
@property (nonatomic, strong) NSSwitch *hour24Switch;
@property (nonatomic, strong) NSSwitch *secondsSwitch;
@property (nonatomic, strong) NSSwitch *dayOfWeekSwitch;
@property (nonatomic, strong) NSTimer *clockTimer;
@property (nonatomic, strong) NSTextField *statusLabel;
@property (nonatomic, copy) NSString *pendingStatusMessage;
@end

@implementation SSDateTimePaneController

- (void)dealloc {
    [self.clockTimer invalidate];
    self.clockTimer = nil;
}

- (void)willDisappear {
    [self.clockTimer invalidate];
    self.clockTimer = nil;
}

- (void)_updateLiveClock {
    SSBackend *be = [SSBackend sharedBackend];
    NSString *tzName = [be currentTimeZoneName];
    NSTimeZone *tz = [NSTimeZone timeZoneWithName:tzName] ?: [NSTimeZone systemTimeZone];
    NSString *sample = [SSBackend formatClockSampleFor24Hour:[be isClock24HourEnabled]
                                                 showSeconds:[be isClockShowSecondsEnabled]
                                               showDayOfWeek:[be isClockShowDayOfWeekEnabled]
                                                        date:[NSDate date]
                                                    timeZone:tz];
    if (self.liveClockLabel)
        [self.liveClockLabel setStringValue:sample];
    if (self.tzValueLabel)
        [self.tzValueLabel setStringValue:tzName ?: @"UTC"];
}

- (void)selectTimeZone:(NSButton *)sender {
    NSInteger idx = sender.tag;
    if (idx < 0 || (NSUInteger)idx >= self.timeZones.count)
        return;
    NSString *tzName = self.timeZones[(NSUInteger)idx];
    NSString *err = nil;
    BOOL ok = [[SSBackend sharedBackend] setTimeZoneName:tzName error:&err];
    self.pendingStatusMessage = ok ? [NSString stringWithFormat:@"Time zone set to %@.", tzName]
                                   : (err ?: @"Unable to update time zone.");
    [self rebuildUI];
    SSPresentWindowForViewNow(self.rootView);
}

- (void)hour24Toggled:(NSSwitch *)sender {
    [[SSBackend sharedBackend] setClock24HourEnabled:([sender state] == NSControlStateValueOn)];
    [self _updateLiveClock];
    SSPresentWindowForViewNow(self.rootView);
}

- (void)secondsToggled:(NSSwitch *)sender {
    [[SSBackend sharedBackend]
        setClockShowSecondsEnabled:([sender state] == NSControlStateValueOn)];
    [self _updateLiveClock];
    SSPresentWindowForViewNow(self.rootView);
}

- (void)dayOfWeekToggled:(NSSwitch *)sender {
    [[SSBackend sharedBackend]
        setClockShowDayOfWeekEnabled:([sender state] == NSControlStateValueOn)];
    [self _updateLiveClock];
    SSPresentWindowForViewNow(self.rootView);
}

- (void)rebuildUI {
    [self.clockTimer invalidate];
    self.clockTimer = nil;

    [self clearRootSubviews];
    SSFlippedView *root = (SSFlippedView *)self.rootView;
    root.fillColor = [SSTheme currentTheme].detailBackground;

    CGFloat w = root.bounds.size.width;
    CGFloat cardW = w - 48.0;
    CGFloat y = [self addIntroToView:root
                            subtitle:@"Live menu bar clock format and system time zone"];

    SSBackend *be = [SSBackend sharedBackend];
    NSString *curTZ = [be currentTimeZoneName];
    self.timeZones = [be commonTimeZoneNames];

    /* Live clock card */
    [root addSubview:SSMakeLabel(NSMakeRect(26, y, cardW, 20), @"Current Time", 13.0,
                                 NSFontWeightSemibold, [NSColor labelColor])];
    y += 24.0;

    SSFlippedView *nowCard = SSMakeCard(NSMakeRect(24, y, cardW, 82));
    [nowCard addSubview:SSMakeAlignedLabel(NSMakeRect(16, 10, 150, 20), @"Clock Preview", 13.0,
                                           NSFontWeightRegular, [NSColor labelColor], 0)];
    self.liveClockLabel = SSMakeAlignedLabel(NSMakeRect(170, 10, cardW - 186, 20), @"", 14.0,
                                             NSFontWeightSemibold, [NSColor labelColor], 2);
    [self.liveClockLabel setAutoresizingMask:NSViewWidthSizable];
    [nowCard addSubview:self.liveClockLabel];

    [nowCard addSubview:SSMakeSeparator(NSMakeRect(16, 40, cardW - 32, 1))];

    [nowCard addSubview:SSMakeAlignedLabel(NSMakeRect(16, 50, 150, 20), @"Current Time Zone", 13.0,
                                           NSFontWeightRegular, [NSColor labelColor], 0)];
    self.tzValueLabel =
        SSMakeAlignedLabel(NSMakeRect(170, 50, cardW - 186, 20), curTZ, 13.0, NSFontWeightRegular,
                           [NSColor secondaryLabelColor], 2);
    [self.tzValueLabel setAutoresizingMask:NSViewWidthSizable];
    [nowCard addSubview:self.tzValueLabel];

    [root addSubview:nowCard];
    y += 102.0;

    /* Menu bar clock format card */
    [root addSubview:SSMakeLabel(NSMakeRect(26, y, cardW, 20), @"Menu Bar Clock Format", 13.0,
                                 NSFontWeightSemibold, [NSColor labelColor])];
    y += 24.0;

    SSFlippedView *fmtCard = SSMakeCard(NSMakeRect(24, y, cardW, 174));
    [fmtCard addSubview:SSMakeLabel(NSMakeRect(16, 18, cardW - 88, 20), @"Use a 24-hour clock",
                                    13.0, NSFontWeightRegular, [NSColor labelColor])];
    self.hour24Switch = SSMakeSwitch(NSMakeRect(cardW - 54, 17, 38, 22), [be isClock24HourEnabled],
                                     self, @selector(hour24Toggled:));
    [fmtCard addSubview:self.hour24Switch];

    [fmtCard addSubview:SSMakeSeparator(NSMakeRect(16, 58, cardW - 32, 1))];

    [fmtCard addSubview:SSMakeLabel(NSMakeRect(16, 76, cardW - 88, 20),
                                    @"Display the time with seconds", 13.0, NSFontWeightRegular,
                                    [NSColor labelColor])];
    self.secondsSwitch =
        SSMakeSwitch(NSMakeRect(cardW - 54, 75, 38, 22), [be isClockShowSecondsEnabled], self,
                     @selector(secondsToggled:));
    [fmtCard addSubview:self.secondsSwitch];

    [fmtCard addSubview:SSMakeSeparator(NSMakeRect(16, 116, cardW - 32, 1))];

    [fmtCard addSubview:SSMakeLabel(NSMakeRect(16, 134, cardW - 88, 20), @"Show the day of the week",
                                    13.0, NSFontWeightRegular, [NSColor labelColor])];
    self.dayOfWeekSwitch =
        SSMakeSwitch(NSMakeRect(cardW - 54, 133, 38, 22), [be isClockShowDayOfWeekEnabled], self,
                     @selector(dayOfWeekToggled:));
    [fmtCard addSubview:self.dayOfWeekSwitch];

    [root addSubview:fmtCard];
    y += 194.0;

    /* Time zone picker card (direct button list, zero NSPopUpButton) */
    [root addSubview:SSMakeLabel(NSMakeRect(26, y, cardW, 20), @"Time Zone", 13.0,
                                 NSFontWeightSemibold, [NSColor labelColor])];
    y += 24.0;

    CGFloat rowH = 38.0;
    CGFloat totalListH = MAX((NSUInteger)1, self.timeZones.count) * rowH;
    CGFloat visibleListH = MIN(totalListH, 228.0);
    SSFlippedView *tzCard = SSMakeCard(NSMakeRect(24, y, cardW, visibleListH + 12.0));
    SSFlippedView *tzList =
        [[SSFlippedView alloc] initWithFrame:NSMakeRect(0, 0, cardW - 24.0, totalListH)];
    [tzList setAutoresizingMask:NSViewWidthSizable];

    for (NSUInteger i = 0; i < self.timeZones.count; i++) {
        NSString *name = self.timeZones[i];
        BOOL isCur = [name isEqualToString:curTZ];
        CGFloat rowY = (CGFloat)i * rowH;
        [tzList addSubview:SSMakeAlignedLabel(
                               NSMakeRect(12, rowY + 9, cardW - 140.0, 20), name, 13.0,
                               isCur ? NSFontWeightSemibold : NSFontWeightRegular,
                               [NSColor labelColor], 0)];
        NSButton *useBtn =
            [[NSButton alloc] initWithFrame:NSMakeRect(cardW - 118.0, rowY + 6.0, 84.0, 26.0)];
        [useBtn setTitle:(isCur ? @"Selected" : @"Use")];
        [useBtn setBezelStyle:NSBezelStyleRounded];
        [useBtn setEnabled:!isCur];
        [useBtn setTag:(NSInteger)i];
        [useBtn setTarget:self];
        [useBtn setAction:@selector(selectTimeZone:)];
        [tzList addSubview:useBtn];
        if (i + 1 < self.timeZones.count) {
            [tzList addSubview:SSMakeSeparator(NSMakeRect(12, rowY + rowH - 1.0, cardW - 48.0, 1))];
        }
    }

    NSScrollView *tzScroll =
        [[NSScrollView alloc] initWithFrame:NSMakeRect(12, 6, cardW - 24.0, visibleListH)];
    [tzScroll setDocumentView:tzList];
    [tzScroll setHasVerticalScroller:YES];
    [tzScroll setHasHorizontalScroller:NO];
    [tzScroll setAutohidesScrollers:YES];
    [tzScroll setBorderType:NSNoBorder];
    [tzScroll setDrawsBackground:NO];
    [tzCard addSubview:tzScroll];

    [root addSubview:tzCard];
    y += visibleListH + 24.0;

    self.statusLabel =
        SSMakeLabel(NSMakeRect(26, y, cardW - 8, 18), self.pendingStatusMessage ?: @"", 11.0,
                    NSFontWeightRegular, [NSColor secondaryLabelColor]);
    [root addSubview:self.statusLabel];
    y += 28.0;

    [self _updateLiveClock];

    __weak SSDateTimePaneController *weakSelf = self;
    self.clockTimer = [NSTimer scheduledTimerWithTimeInterval:1.0
                                                      repeats:YES
                                                        block:^(NSTimer *timer) {
                                                            (void)timer;
                                                            [weakSelf _updateLiveClock];
                                                        }];

    NSRect f = root.frame;
    f.size.height = y;
    root.frame = f;
}

@end

/* ========================================================================= */
/* 11. Dock & Menu Bar Pane (com.apple.dock)                                 */
/* ========================================================================= */

@interface SSDockPaneController ()
@property (nonatomic, strong) NSSlider *tileSizeSlider;
@property (nonatomic, strong) SSAlignedLabelView *tileSizeLabel;
@property (nonatomic, strong) NSSwitch *autoHideSwitch;
@property (nonatomic, strong) NSSwitch *magnificationSwitch;
@property (nonatomic, strong) NSSegmentedControl *orientationControl;
@end

@implementation SSDockPaneController

- (void)tileSizeChanged:(NSSlider *)sender {
    NSInteger sz = [SSBackend clampDockTileSize:(NSInteger)llround([sender doubleValue])];
    [[SSBackend sharedBackend] setDockTileSize:sz];
    [self.tileSizeLabel setStringValue:[NSString stringWithFormat:@"%ld pt", (long)sz]];
    SSPresentWindowForViewNow(self.rootView);
}

- (void)autoHideToggled:(NSSwitch *)sender {
    [[SSBackend sharedBackend] setDockAutoHideEnabled:([sender state] == NSControlStateValueOn)];
    SSPresentWindowForViewNow(self.rootView);
}

- (void)magnificationToggled:(NSSwitch *)sender {
    [[SSBackend sharedBackend]
        setDockMagnificationEnabled:([sender state] == NSControlStateValueOn)];
    SSPresentWindowForViewNow(self.rootView);
}

- (void)orientationChanged:(NSSegmentedControl *)sender {
    NSInteger seg = [sender selectedSegment];
    NSString *orient = (seg == 1) ? @"left" : ((seg == 2) ? @"right" : @"bottom");
    [[SSBackend sharedBackend] setDockOrientation:orient];
    SSPresentWindowForViewNow(self.rootView);
}

- (void)rebuildUI {
    [self clearRootSubviews];
    SSFlippedView *root = (SSFlippedView *)self.rootView;
    root.fillColor = [SSTheme currentTheme].detailBackground;

    CGFloat w = root.bounds.size.width;
    CGFloat cardW = w - 48.0;
    CGFloat y = [self addIntroToView:root
                            subtitle:@"Dock icon size, screen position, magnification, and auto-hide"];

    SSBackend *be = [SSBackend sharedBackend];
    NSInteger tileSize = [be dockTileSize];
    BOOL autoHide = [be isDockAutoHideEnabled];
    BOOL mag = [be isDockMagnificationEnabled];
    NSString *orient = [be dockOrientation];

    [root addSubview:SSMakeLabel(NSMakeRect(26, y, cardW, 20), @"Dock Appearance & Behavior", 13.0,
                                 NSFontWeightSemibold, [NSColor labelColor])];
    y += 24.0;

    SSFlippedView *card = SSMakeCard(NSMakeRect(24, y, cardW, 248));

    [card addSubview:SSMakeAlignedLabel(NSMakeRect(16, 14, 180, 20), @"Size", 13.0,
                                        NSFontWeightRegular, [NSColor labelColor], 0)];
    self.tileSizeLabel = SSMakeAlignedLabel(
        NSMakeRect(200, 14, cardW - 216, 20), [NSString stringWithFormat:@"%ld pt", (long)tileSize],
        12.5, NSFontWeightRegular, [NSColor secondaryLabelColor], 2);
    [self.tileSizeLabel setAutoresizingMask:NSViewWidthSizable];
    [card addSubview:self.tileSizeLabel];

    self.tileSizeSlider = [[NSSlider alloc] initWithFrame:NSMakeRect(16, 40, cardW - 32, 24)];
    [self.tileSizeSlider setMinValue:32.0];
    [self.tileSizeSlider setMaxValue:72.0];
    [self.tileSizeSlider setDoubleValue:(double)tileSize];
    [self.tileSizeSlider setContinuous:YES];
    [self.tileSizeSlider setTarget:self];
    [self.tileSizeSlider setAction:@selector(tileSizeChanged:)];
    [self.tileSizeSlider setAutoresizingMask:NSViewWidthSizable];
    [card addSubview:self.tileSizeSlider];

    [card addSubview:SSMakeSeparator(NSMakeRect(16, 74, cardW - 32, 1))];

    [card addSubview:SSMakeLabel(NSMakeRect(16, 86, 180, 20), @"Position on screen", 13.0,
                                 NSFontWeightRegular, [NSColor labelColor])];
    self.orientationControl = [[NSSegmentedControl alloc]
        initWithFrame:NSMakeRect(cardW - 226, 83, 210, 26)];
    [self.orientationControl setSegmentCount:3];
    [self.orientationControl setLabel:@"Bottom" forSegment:0];
    [self.orientationControl setLabel:@"Left" forSegment:1];
    [self.orientationControl setLabel:@"Right" forSegment:2];
    NSInteger seg = 0;
    if ([orient isEqualToString:@"left"])
        seg = 1;
    else if ([orient isEqualToString:@"right"])
        seg = 2;
    [self.orientationControl setSelectedSegment:seg];
    [self.orientationControl setTarget:self];
    [self.orientationControl setAction:@selector(orientationChanged:)];
    [card addSubview:self.orientationControl];

    [card addSubview:SSMakeSeparator(NSMakeRect(16, 124, cardW - 32, 1))];

    [card addSubview:SSMakeLabel(NSMakeRect(16, 136, cardW - 88, 20),
                                 @"Magnification on hover", 13.0, NSFontWeightRegular,
                                 [NSColor labelColor])];
    [card addSubview:SSMakeLabel(NSMakeRect(16, 156, cardW - 88, 16),
                                 @"Enlarge Dock icons as the pointer moves across them", 11.0,
                                 NSFontWeightRegular, [NSColor secondaryLabelColor])];
    self.magnificationSwitch = SSMakeSwitch(NSMakeRect(cardW - 54, 143, 38, 22), mag, self,
                                            @selector(magnificationToggled:));
    [card addSubview:self.magnificationSwitch];

    [card addSubview:SSMakeSeparator(NSMakeRect(16, 182, cardW - 32, 1))];

    [card addSubview:SSMakeLabel(NSMakeRect(16, 194, cardW - 88, 20),
                                 @"Automatically hide and show the Dock", 13.0, NSFontWeightRegular,
                                 [NSColor labelColor])];
    [card addSubview:SSMakeLabel(NSMakeRect(16, 214, cardW - 88, 16),
                                 @"Reveals Dock when the pointer reaches the screen edge", 11.0,
                                 NSFontWeightRegular, [NSColor secondaryLabelColor])];
    self.autoHideSwitch = SSMakeSwitch(NSMakeRect(cardW - 54, 201, 38, 22), autoHide, self,
                                       @selector(autoHideToggled:));
    [card addSubview:self.autoHideSwitch];

    [root addSubview:card];
    y += 272.0;

    NSRect f = root.frame;
    f.size.height = y;
    root.frame = f;
}

@end
