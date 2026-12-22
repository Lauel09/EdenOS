// SPDX-License-Identifier: MPL-2.0
// FLInspectorPanel.m -- Floating Get Info (Cmd+I) inspector panel for Filer.app.

#import "FLInspectorPanel.h"
#import "FLSidebarView.h"

/* Non-flipped header view for crisp upright 44pt CoreGlyphs symbol + title */
@interface FLInspectorHeaderView : NSView
@property (nonatomic, strong) FLFileItem *item;
@end

@implementation FLInspectorHeaderView

- (BOOL)isOpaque {
    return NO;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = [self bounds];

    if (self.item) {
        NSColor *tint = FLIconTintColor(self.item.iconCategory);
        NSImage *sym = FLSystemSymbolImage(self.item.symbolName, 40.0, tint);
        if (sym) {
            NSRect iconRect = NSMakeRect(18.0, floor((b.size.height - 44.0) * 0.5), 44.0, 44.0);
            [sym drawInRect:iconRect
                   fromRect:NSZeroRect
                  operation:NSCompositingOperationSourceOver
                   fraction:1.0];
        }

        CGFloat tx = 74.0;
        CGFloat tw = MAX(40.0, b.size.width - tx - 16.0);
        NSMutableParagraphStyle *ps = [[NSMutableParagraphStyle alloc] init];
        [ps setLineBreakMode:NSLineBreakByTruncatingTail];

        NSDictionary *nameAttrs = @{
            NSFontAttributeName : [NSFont systemFontOfSize:14.0 weight:NSFontWeightSemibold],
            NSForegroundColorAttributeName : [NSColor labelColor],
            NSParagraphStyleAttributeName : ps,
        };
        NSDictionary *subAttrs = @{
            NSFontAttributeName : [NSFont systemFontOfSize:11.5],
            NSForegroundColorAttributeName : [NSColor secondaryLabelColor],
            NSParagraphStyleAttributeName : ps,
        };

        NSString *name = self.item.name ?: @"";
        NSString *sub = [NSString
            stringWithFormat:@"%@  •  %@", self.item.kind ?: @"Item", [self.item formattedSize]];

        [name drawInRect:NSMakeRect(tx, floor(b.size.height * 0.5) + 2.0, tw, 20.0)
            withAttributes:nameAttrs];
        [sub drawInRect:NSMakeRect(tx, floor(b.size.height * 0.5) - 17.0, tw, 18.0)
            withAttributes:subAttrs];
    }

    /* Bottom hairline */
    [[NSColor separatorColor] setFill];
    NSRectFillUsingOperation(NSMakeRect(0, 0, b.size.width, 1.0), NSCompositingOperationSourceOver);
}

@end

/* Non-flipped metadata card view drawing hairline-separated key/value rows */
@interface FLInspectorCardView : NSView
@property (nonatomic, strong) NSArray<NSArray<NSString *> *> *rows;
@end

@implementation FLInspectorCardView

- (BOOL)isOpaque {
    return NO;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = [self bounds];

    /* Rounded semantic card background + 1px separator border */
    NSRect cardRect = NSInsetRect(b, 0.5, 0.5);
    NSBezierPath *card = [NSBezierPath bezierPathWithRoundedRect:cardRect xRadius:8.0 yRadius:8.0];
    [[NSColor controlBackgroundColor] setFill];
    [card fill];
    [[NSColor separatorColor] setStroke];
    [card setLineWidth:1.0];
    [card stroke];

    NSUInteger count = self.rows.count;
    if (count == 0)
        return;

    CGFloat rowH = floor(b.size.height / (CGFloat)count);
    NSMutableParagraphStyle *valPS = [[NSMutableParagraphStyle alloc] init];
    [valPS setLineBreakMode:NSLineBreakByTruncatingMiddle];

    NSDictionary *keyAttrs = @{
        NSFontAttributeName : [NSFont systemFontOfSize:11.5 weight:NSFontWeightMedium],
        NSForegroundColorAttributeName : [NSColor secondaryLabelColor],
    };
    NSDictionary *valAttrs = @{
        NSFontAttributeName : [NSFont systemFontOfSize:12.0],
        NSForegroundColorAttributeName : [NSColor labelColor],
        NSParagraphStyleAttributeName : valPS,
    };

    CGFloat keyRightX = 96.0;
    CGFloat valX = 108.0;
    CGFloat valW = MAX(40.0, b.size.width - valX - 14.0);

    for (NSUInteger i = 0; i < count; i++) {
        NSArray<NSString *> *pair = self.rows[i];
        /* Top-down in non-flipped coordinates */
        CGFloat y = b.size.height - (CGFloat)(i + 1) * rowH;

        if (i > 0) {
            [[NSColor separatorColor] setFill];
            NSRectFillUsingOperation(NSMakeRect(12.0, y + rowH - 1.0, b.size.width - 24.0, 1.0),
                                     NSCompositingOperationSourceOver);
        }

        NSString *k = pair.count > 0 ? pair[0] : @"";
        NSString *v = pair.count > 1 ? pair[1] : @"";
        NSSize kSz = [k sizeWithAttributes:keyAttrs];
        CGFloat kx = MAX(10.0, keyRightX - ceil(kSz.width));
        CGFloat ky = y + floor((rowH - kSz.height) * 0.5);
        CGFloat vy = y + floor((rowH - 16.0) * 0.5);

        [k drawAtPoint:NSMakePoint(kx, ky) withAttributes:keyAttrs];
        [v drawInRect:NSMakeRect(valX, vy, valW, 17.0) withAttributes:valAttrs];
    }
}

@end

@interface FLInspectorWindow : NSPanel
@property (nonatomic, weak, nullable) NSWindow *ownerBrowserWindow;
@end

@implementation FLInspectorWindow

- (BOOL)canBecomeKeyWindow {
    return YES;
}

- (void)_dismissInspectorPanel {
    [self orderOut:nil];
    NSWindow *owner = self.ownerBrowserWindow;
    if (owner && [owner isVisible]) {
        [owner makeKeyAndOrderFront:nil];
    }
}

- (void)cancelOperation:(nullable id)sender {
    (void)sender;
    [self _dismissInspectorPanel];
}

- (void)performClose:(nullable id)sender {
    (void)sender;
    [self _dismissInspectorPanel];
}

- (void)keyDown:(NSEvent *)event {
    unsigned short kc = [event keyCode];
    NSString *chars = [event charactersIgnoringModifiers] ?: @"";
    if (kc == 53 || [chars isEqualToString:@"\x1b"]) {
        [self cancelOperation:self];
        return;
    }
    [super keyDown:event];
}

- (BOOL)performKeyEquivalent:(NSEvent *)event {
    unsigned short kc = [event keyCode];
    NSString *chars = [[event charactersIgnoringModifiers] lowercaseString] ?: @"";
    if (kc == 53 || [chars isEqualToString:@"\x1b"]) {
        [self cancelOperation:self];
        return YES;
    }
    NSEventModifierFlags flags =
        [event modifierFlags] & NSEventModifierFlagDeviceIndependentFlagsMask;
    BOOL cmdOnly =
        ((flags & NSEventModifierFlagCommand) != 0 && (flags & NSEventModifierFlagShift) == 0 &&
         (flags & NSEventModifierFlagOption) == 0 && (flags & NSEventModifierFlagControl) == 0);
    if (cmdOnly && ([chars isEqualToString:@"w"] || [chars isEqualToString:@"i"])) {
        [self performClose:self];
        return YES;
    }
    return [super performKeyEquivalent:event];
}

@end

@interface FLInspectorPanel ()
@property (nonatomic, readwrite, strong) NSPanel *panel;
@property (nonatomic, readwrite, strong, nullable) FLFileItem *currentItem;
@property (nonatomic, strong) NSVisualEffectView *headerEffect;
@property (nonatomic, strong) FLInspectorHeaderView *headerView;
@property (nonatomic, strong) FLInspectorCardView *cardView;
@end

@implementation FLInspectorPanel

- (void)_ensurePanel {
    if (self.panel)
        return;

    NSRect frame = NSMakeRect(180, 180, 344, 346);
    NSUInteger mask =
        NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskUtilityWindow;
    self.panel = [[FLInspectorWindow alloc] initWithContentRect:frame
                                                      styleMask:mask
                                                        backing:NSBackingStoreBuffered
                                                          defer:NO];
    [self.panel setTitle:@"Info"];
    [self.panel setReleasedWhenClosed:NO];
    [self.panel setBackgroundColor:[NSColor windowBackgroundColor]];
    FLApplyAppearance(FLIsDarkMode(), self.panel);

    NSView *content = [self.panel contentView];
    NSRect cb = [content bounds];

    /* Top frosted header bar (76pt) */
    CGFloat hdrH = 76.0;
    self.headerEffect = [[NSVisualEffectView alloc]
        initWithFrame:NSMakeRect(0, cb.size.height - hdrH, cb.size.width, hdrH)];
    [self.headerEffect setMaterial:NSVisualEffectMaterialHeaderView];
    [self.headerEffect setBlendingMode:NSVisualEffectBlendingModeWithinWindow];
    [self.headerEffect setState:NSVisualEffectStateFollowsWindowActiveState];
    [self.headerEffect setAutoresizingMask:(NSViewWidthSizable | NSViewMinYMargin)];

    self.headerView = [[FLInspectorHeaderView alloc] initWithFrame:[self.headerEffect bounds]];
    [self.headerView setAutoresizingMask:(NSViewWidthSizable | NSViewHeightSizable)];
    [self.headerEffect addSubview:self.headerView];
    [content addSubview:self.headerEffect];

    /* Metadata card */
    self.cardView = [[FLInspectorCardView alloc]
        initWithFrame:NSMakeRect(14, 14, cb.size.width - 28, cb.size.height - hdrH - 28)];
    [self.cardView setAutoresizingMask:(NSViewWidthSizable | NSViewHeightSizable)];
    [content addSubview:self.cardView];
}

- (void)inspectItem:(FLFileItem *)item relativeToWindow:(nullable NSWindow *)parentWindow {
    if (!item)
        return;
    [self _ensurePanel];
    self.currentItem = item;

    [self.panel setTitle:[NSString stringWithFormat:@"%@ Info", item.name ?: @"Item"]];
    self.headerView.item = item;

    NSString *whereDir = [item.path stringByDeletingLastPathComponent];
    if (whereDir.length == 0)
        whereDir = @"/";
    NSString *ownerPerm =
        [NSString stringWithFormat:@"%@  (%@:%@)", [item formattedPermissions],
                                   item.ownerName ?: @"root", item.groupName ?: @"wheel"];
    NSString *sizeDetail;
    if (item.isDirectory && !item.isPackage) {
        sizeDetail = @"Folder";
    } else if (item.sizeBytes < 1024) {
        sizeDetail = [item formattedSize];
    } else {
        sizeDetail =
            [NSString stringWithFormat:@"%@ (%llu bytes)", [item formattedSize], item.sizeBytes];
    }

    self.cardView.rows = @[
        @[ @"Kind:", item.kind ?: @"Item" ],
        @[ @"Size:", sizeDetail ],
        @[ @"Where:", whereDir ],
        @[ @"Created:", [item formattedCreatedDate] ],
        @[ @"Modified:", [item formattedModifiedDate] ],
        @[ @"Permissions:", ownerPerm ],
    ];

    if ([self.panel isKindOfClass:[FLInspectorWindow class]]) {
        ((FLInspectorWindow *)self.panel).ownerBrowserWindow = parentWindow;
    }
    if (parentWindow) {
        NSRect pf = [parentWindow frame];
        NSRect sf = [self.panel frame];
        CGFloat x = MIN(NSMaxX(pf) - sf.size.width - 24.0, pf.origin.x + pf.size.width * 0.62);
        CGFloat y = pf.origin.y + floor((pf.size.height - sf.size.height) * 0.55);
        [self.panel setFrameOrigin:NSMakePoint(MAX(20.0, x), MAX(40.0, y))];
    }

    [self applyTheme];
    [self.panel makeKeyAndOrderFront:nil];
    [self.panel makeFirstResponder:self.panel];
    [self.panel displayIfNeeded];
}

- (void)dealloc {
    if (_panel) {
        [_panel setDelegate:nil];
        [_panel orderOut:nil];
    }
}

- (void)closePanel {
    if ([self.panel isKindOfClass:[FLInspectorWindow class]]) {
        [(FLInspectorWindow *)self.panel performClose:nil];
    } else if (self.panel) {
        [self.panel orderOut:nil];
    }
}

- (BOOL)isVisible {
    return (self.panel != nil && [self.panel isVisible]);
}

- (void)applyTheme {
    if (!self.panel)
        return;
    FLApplyAppearance(FLIsDarkMode(), self.panel);
    [self.panel setBackgroundColor:[NSColor windowBackgroundColor]];
    NSView *themeFrame = [[self.panel contentView] superview];
    if (themeFrame) {
        if ([self.panel isVisible] && [themeFrame lockFocusIfCanDraw]) {
            NSRect tb = [themeFrame bounds];
            CGFloat titleH = 34.0;
            NSRect titleBarRect = NSMakeRect(0.0, MAX(0.0, tb.size.height - titleH), tb.size.width,
                                             MIN(titleH, tb.size.height));
            CGContextRef ctx = (CGContextRef)[[NSGraphicsContext currentContext] graphicsPort];
            if (ctx) {
                CGContextClearRect(ctx, NSRectToCGRect(titleBarRect));
            }
            [themeFrame unlockFocus];
        }
        [themeFrame setNeedsDisplay:YES];
    }
    [self.headerEffect setNeedsDisplay:YES];
    [self.headerView setNeedsDisplay:YES];
    [self.cardView setNeedsDisplay:YES];
    [[self.panel contentView] setNeedsDisplay:YES];
    if ([self.panel isVisible]) {
        [self.panel display];
    }
}

@end
