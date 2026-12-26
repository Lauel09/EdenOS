/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
#import "SSGridView.h"
#import "SSPaneViews.h"
#import <eden/HarmonyMetrics.h>

/* ---- Hand-drawn vector icons (56pt design box, distinct silhouettes) ---- */

/* Filled arc band between radii rIn..rOut over a0..a1 degrees (y-up math
 * angles). Filled geometry only: EdenOS NSBezierPath -stroke of open/curve
 * paths does not paint reliably, so arcs are closed polylines. */
static void SSIconPathAppendArcBand(NSBezierPath *path, NSPoint c, CGFloat rIn, CGFloat rOut,
                                    CGFloat a0, CGFloat a1) {
    const NSInteger steps = 22;
    for (NSInteger i = 0; i <= steps; i++) {
        CGFloat t = (CGFloat)i / (CGFloat)steps;
        CGFloat a = (a0 + (a1 - a0) * t) * (CGFloat)M_PI / 180.0;
        NSPoint pt = NSMakePoint(c.x + rOut * (CGFloat)cos(a), c.y + rOut * (CGFloat)sin(a));
        if (i == 0)
            [path moveToPoint:pt];
        else
            [path lineToPoint:pt];
    }
    for (NSInteger i = steps; i >= 0; i--) {
        CGFloat t = (CGFloat)i / (CGFloat)steps;
        CGFloat a = (a0 + (a1 - a0) * t) * (CGFloat)M_PI / 180.0;
        [path lineToPoint:NSMakePoint(c.x + rIn * (CGFloat)cos(a), c.y + rIn * (CGFloat)sin(a))];
    }
    [path closePath];
}

static void SSIconPathAppendTeeth(NSBezierPath *path, NSRect box, NSInteger teeth) {
    /* Rectangular cog teeth around a circle, drawn as one closed polygon. */
    CGFloat cx = NSMidX(box), cy = NSMidY(box);
    CGFloat rOuter = NSMidX(box) - NSMinX(box);
    CGFloat rInner = rOuter * 0.78;
    CGFloat toothHalf = (CGFloat)(M_PI / (double)teeth) * 0.34;
    for (NSInteger i = 0; i < teeth; i++) {
        CGFloat a = (CGFloat)((double)i * 2.0 * M_PI / (double)teeth);
        CGFloat a0 = a - toothHalf, a1 = a + toothHalf;
        NSPoint p0 = NSMakePoint(cx + cos(a0) * rInner, cy + sin(a0) * rInner);
        NSPoint p1 = NSMakePoint(cx + cos(a0) * rOuter, cy + sin(a0) * rOuter);
        NSPoint p2 = NSMakePoint(cx + cos(a1) * rOuter, cy + sin(a1) * rOuter);
        NSPoint p3 = NSMakePoint(cx + cos(a1) * rInner, cy + sin(a1) * rInner);
        if (i == 0) {
            [path moveToPoint:p0];
        } else {
            [path lineToPoint:p0];
        }
        [path lineToPoint:p1];
        [path lineToPoint:p2];
        [path lineToPoint:p3];
    }
    [path closePath];
}

void SSDrawSettingsIcon(NSRect iconRect, SSIconKind kind, NSColor *tint) {
    NSColor *main = tint ?: [NSColor controlAccentColor];
    NSColor *shade = [[NSColor blackColor] colorWithAlphaComponent:0.22];
    NSColor *gloss = [[NSColor whiteColor] colorWithAlphaComponent:0.28];
    NSBezierPath *p = nil;

    switch (kind) {
    case SSIconKindGeneral: {
        /* Cog: toothed ring + darker hub. */
        NSRect box = NSInsetRect(iconRect, 4.0, 4.0);
        p = [NSBezierPath bezierPath];
        SSIconPathAppendTeeth(p, box, 8);
        [main setFill];
        [p fill];
        NSBezierPath *hub = [NSBezierPath
            bezierPathWithOvalInRect:NSInsetRect(box, 0.30 * NSWidth(box), 0.30 * NSHeight(box))];
        [shade setFill];
        [hub fill];
        NSBezierPath *hole = [NSBezierPath
            bezierPathWithOvalInRect:NSInsetRect(box, 0.40 * NSWidth(box), 0.40 * NSHeight(box))];
        [gloss setFill];
        [hole fill];
        break;
    }
    case SSIconKindAppearance: {
        /* Brush: angled handle, ferrule, bristle blob and a paint drop. */
        NSPoint handleA = NSMakePoint(NSMinX(iconRect) + 8.0, NSMaxY(iconRect) - 10.0);
        NSPoint handleB = NSMakePoint(NSMinX(iconRect) + 26.0, NSMinY(iconRect) + 22.0);
        p = [NSBezierPath bezierPath];
        [p moveToPoint:handleA];
        [p lineToPoint:NSMakePoint(handleA.x + 5.0, handleA.y + 5.0)];
        [p lineToPoint:NSMakePoint(handleB.x + 5.0, handleB.y + 5.0)];
        [p lineToPoint:handleB];
        [p closePath];
        [shade setFill];
        [p fill];
        NSBezierPath *ferrule = [NSBezierPath bezierPath];
        [ferrule moveToPoint:NSMakePoint(handleB.x + 3.0, handleB.y + 8.0)];
        [ferrule lineToPoint:NSMakePoint(handleB.x + 12.0, handleB.y - 1.0)];
        [ferrule lineToPoint:NSMakePoint(handleB.x + 17.0, handleB.y + 4.0)];
        [ferrule lineToPoint:NSMakePoint(handleB.x + 8.0, handleB.y + 13.0)];
        [ferrule closePath];
        [gloss setFill];
        [ferrule fill];
        NSBezierPath *bristles =
            [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(NSMaxX(iconRect) - 16.0,
                                                              NSMinY(iconRect) + 2.0, 14.0, 14.0)];
        [main setFill];
        [bristles fill];
        NSBezierPath *drop =
            [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(NSMaxX(iconRect) - 8.0,
                                                              NSMaxY(iconRect) - 18.0, 7.0, 7.0)];
        [main setFill];
        [drop fill];
        break;
    }
    case SSIconKindPrivacy: {
        /* Shield with keyhole. */
        CGFloat cx = NSMidX(iconRect);
        p = [NSBezierPath bezierPath];
        [p moveToPoint:NSMakePoint(NSMinX(iconRect) + 7.0, NSMaxY(iconRect) - 8.0)];
        [p lineToPoint:NSMakePoint(cx, NSMaxY(iconRect) - 4.0)];
        [p lineToPoint:NSMakePoint(NSMaxX(iconRect) - 7.0, NSMaxY(iconRect) - 8.0)];
        [p lineToPoint:NSMakePoint(NSMaxX(iconRect) - 9.0, NSMinY(iconRect) + 18.0)];
        [p lineToPoint:NSMakePoint(cx, NSMinY(iconRect) + 4.0)];
        [p lineToPoint:NSMakePoint(NSMinX(iconRect) + 9.0, NSMinY(iconRect) + 18.0)];
        [p closePath];
        [main setFill];
        [p fill];
        NSBezierPath *keyhole = [NSBezierPath bezierPath];
        [keyhole moveToPoint:NSMakePoint(cx - 2.4, NSMaxY(iconRect) - 22.0)];
        [keyhole lineToPoint:NSMakePoint(cx + 2.4, NSMaxY(iconRect) - 22.0)];
        [keyhole lineToPoint:NSMakePoint(cx + 1.2, NSMaxY(iconRect) - 30.0)];
        [keyhole lineToPoint:NSMakePoint(cx + 3.0, NSMaxY(iconRect) - 34.0)];
        [keyhole lineToPoint:NSMakePoint(cx - 3.0, NSMaxY(iconRect) - 34.0)];
        [keyhole lineToPoint:NSMakePoint(cx - 1.2, NSMaxY(iconRect) - 30.0)];
        [keyhole closePath];
        [gloss setFill];
        [keyhole fill];
        break;
    }
    case SSIconKindDisplays: {
        /* Monitor: rounded screen with sheen + neck + base. */
        NSRect screen = NSMakeRect(NSMinX(iconRect) + 4.0, NSMinY(iconRect) + 20.0,
                                   NSWidth(iconRect) - 8.0, NSHeight(iconRect) - 30.0);
        NSBezierPath *bez = [NSBezierPath bezierPathWithRoundedRect:screen xRadius:6.0 yRadius:6.0];
        [main setFill];
        [bez fill];
        NSRect sheen =
            NSMakeRect(screen.origin.x + 5.0, NSMaxY(screen) - 8.0, NSWidth(screen) * 0.4, 4.0);
        [gloss setFill];
        [[NSBezierPath bezierPathWithRoundedRect:sheen xRadius:2.0 yRadius:2.0] fill];
        NSBezierPath *neck =
            [NSBezierPath bezierPathWithRect:NSMakeRect(NSMidX(iconRect) - 3.0,
                                                        NSMinY(iconRect) + 10.0, 6.0, 10.0)];
        [shade setFill];
        [neck fill];
        NSBezierPath *base =
            [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(NSMidX(iconRect) - 12.0,
                                                               NSMinY(iconRect) + 4.0, 24.0, 6.0)
                                            xRadius:3.0
                                            yRadius:3.0];
        [shade setFill];
        [base fill];
        break;
    }
    case SSIconKindSound: {
        /* Speaker cone + two sound arcs. */
        p = [NSBezierPath bezierPath];
        [p moveToPoint:NSMakePoint(NSMinX(iconRect) + 7.0, NSMinY(iconRect) + 21.0)];
        [p lineToPoint:NSMakePoint(NSMinX(iconRect) + 14.0, NSMinY(iconRect) + 21.0)];
        [p lineToPoint:NSMakePoint(NSMinX(iconRect) + 23.0, NSMinY(iconRect) + 12.0)];
        [p lineToPoint:NSMakePoint(NSMinX(iconRect) + 23.0, NSMaxY(iconRect) - 12.0)];
        [p lineToPoint:NSMakePoint(NSMinX(iconRect) + 14.0, NSMaxY(iconRect) - 21.0)];
        [p lineToPoint:NSMakePoint(NSMinX(iconRect) + 7.0, NSMaxY(iconRect) - 21.0)];
        [p closePath];
        [main setFill];
        [p fill];
        NSPoint wave = NSMakePoint(NSMinX(iconRect) + 23.0, NSMidY(iconRect));
        NSBezierPath *arc1 = [NSBezierPath bezierPath];
        SSIconPathAppendArcBand(arc1, wave, 9.25, 12.75, -42.0, 42.0);
        [main setFill];
        [arc1 fill];
        NSBezierPath *arc2 = [NSBezierPath bezierPath];
        SSIconPathAppendArcBand(arc2, wave, 16.5, 19.5, -40.0, 40.0);
        [main setFill];
        [arc2 fill];
        break;
    }
    case SSIconKindKeyboard: {
        /* Rounded keyboard body + two key rows + long space bar. */
        NSRect body = NSMakeRect(NSMinX(iconRect) + 3.0, NSMinY(iconRect) + 10.0,
                                 NSWidth(iconRect) - 6.0, NSHeight(iconRect) - 24.0);
        NSBezierPath *bez = [NSBezierPath bezierPathWithRoundedRect:body xRadius:6.0 yRadius:6.0];
        [main setFill];
        [bez fill];
        for (NSInteger row = 0; row < 2; row++) {
            CGFloat y = NSMaxY(body) - 12.0 - (CGFloat)row * 9.0;
            for (NSInteger k = 0; k < 6; k++) {
                CGFloat x = NSMinX(body) + 5.0 + (CGFloat)k * 7.6;
                NSRect key = NSMakeRect(x, y, 5.6, 5.0);
                [gloss setFill];
                [[NSBezierPath bezierPathWithRoundedRect:key xRadius:1.5 yRadius:1.5] fill];
            }
        }
        NSRect space = NSMakeRect(NSMinX(body) + 5.0, NSMinY(body) + 4.0, 26.0, 5.0);
        [gloss setFill];
        [[NSBezierPath bezierPathWithRoundedRect:space xRadius:1.5 yRadius:1.5] fill];
        break;
    }
    case SSIconKindNetwork: {
        /* Signal: dot + three ascending arcs. */
        NSBezierPath *dot =
            [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(NSMidX(iconRect) - 3.5,
                                                              NSMinY(iconRect) + 8.0, 7.0, 7.0)];
        [main setFill];
        [dot fill];
        NSPoint hub = NSMakePoint(NSMidX(iconRect), NSMinY(iconRect) + 9.0);
        CGFloat radii[3] = {9.0, 17.0, 25.0};
        for (NSInteger i = 0; i < 3; i++) {
            NSBezierPath *arc = [NSBezierPath bezierPath];
            SSIconPathAppendArcBand(arc, hub, radii[i] - 2.0, radii[i] + 2.0, 35.0, 145.0);
            [main setFill];
            [arc fill];
        }
        break;
    }
    case SSIconKindUsers: {
        /* Person bust: head circle + shoulders dome. */
        NSBezierPath *head =
            [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(NSMidX(iconRect) - 8.0,
                                                              NSMaxY(iconRect) - 24.0, 16.0, 16.0)];
        [main setFill];
        [head fill];
        NSBezierPath *bust = [NSBezierPath bezierPath];
        [bust moveToPoint:NSMakePoint(NSMinX(iconRect) + 8.0, NSMinY(iconRect) + 8.0)];
        [bust curveToPoint:NSMakePoint(NSMidX(iconRect), NSMinY(iconRect) + 20.0)
             controlPoint1:NSMakePoint(NSMinX(iconRect) + 12.0, NSMinY(iconRect) + 18.0)
             controlPoint2:NSMakePoint(NSMidX(iconRect) - 8.0, NSMinY(iconRect) + 20.0)];
        [bust curveToPoint:NSMakePoint(NSMaxX(iconRect) - 8.0, NSMinY(iconRect) + 8.0)
             controlPoint1:NSMakePoint(NSMidX(iconRect) + 8.0, NSMinY(iconRect) + 20.0)
             controlPoint2:NSMakePoint(NSMaxX(iconRect) - 12.0, NSMinY(iconRect) + 18.0)];
        [bust lineToPoint:NSMakePoint(NSMinX(iconRect) + 8.0, NSMinY(iconRect) + 8.0)];
        [bust closePath];
        [main setFill];
        [bust fill];
        break;
    }
    }
}

/* ---- Tile ---- */

@implementation SSGridTileView {
    NSString *_ssAccessibilityLabel;
}

@synthesize accessibilityLabel = _ssAccessibilityLabel;

- (BOOL)isOpaque {
    return NO;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = [self bounds];

    if (self.focused) {
        /* Filled even-odd ring (EdenOS stroke of rounded paths is unreliable). */
        NSRect outer = NSInsetRect(b, 1.0, 1.0);
        NSRect inner = NSInsetRect(outer, HM_SS_FOCUS_RING_PT, HM_SS_FOCUS_RING_PT);
        NSBezierPath *ring = [NSBezierPath bezierPathWithRoundedRect:outer
                                                             xRadius:HM_CORNER_RADIUS_CONTROL_PT
                                                             yRadius:HM_CORNER_RADIUS_CONTROL_PT];
        NSBezierPath *hole = [NSBezierPath
            bezierPathWithRoundedRect:inner
                              xRadius:HM_CORNER_RADIUS_CONTROL_PT - HM_SS_FOCUS_RING_PT
                              yRadius:HM_CORNER_RADIUS_CONTROL_PT - HM_SS_FOCUS_RING_PT];
        [ring appendBezierPath:hole];
        [ring setWindingRule:NSEvenOddWindingRule];
        [[NSColor controlAccentColor] setFill];
        [ring fill];
    }

    if (self.dimmed) {
        /* Composite the tile at 25% via an offscreen rep (NSGraphicsContext on
         * EdenOS has no -setAlpha:; lockFocus keeps this portable to both SDKs). */
        NSRect b = [self bounds];
        NSImage *rep = [[NSImage alloc] initWithSize:b.size];
        [rep lockFocus];
        [self drawIconAndTitleInRect:NSMakeRect(0.0, 0.0, b.size.width, b.size.height)];
        [rep unlockFocus];
        [rep drawInRect:b
               fromRect:NSZeroRect
              operation:NSCompositingOperationSourceOver
               fraction:0.25];
    } else {
        [self drawIconAndTitleInRect:[self bounds]];
    }
}

- (void)drawIconAndTitleInRect:(NSRect)b {
    CGFloat iconSize = HM_SS_TILE_ICON_PT;
    NSRect iconRect =
        NSMakeRect(floor(NSMidX(b) - iconSize * 0.5), NSMinY(b) + 2.0, iconSize, iconSize);
    SSDrawSettingsIcon(iconRect, self.iconKind, self.iconTint);

    NSString *t = self.title ?: @"";
    NSDictionary *attrs = @{
        NSFontAttributeName : [NSFont systemFontOfSize:11.0],
        NSForegroundColorAttributeName : [NSColor labelColor]
    };
    NSSize tsz = [t sizeWithAttributes:attrs];
    if (tsz.width > b.size.width - 2.0) {
        NSMutableString *trunc = [t mutableCopy];
        NSDictionary *ellipsisAttrs = attrs;
        while (tsz.width > b.size.width - 10.0 && trunc.length > 1) {
            [trunc deleteCharactersInRange:NSMakeRange(trunc.length - 1, 1)];
            tsz = [[trunc stringByAppendingString:@"…"] sizeWithAttributes:ellipsisAttrs];
        }
        t = [trunc stringByAppendingString:@"…"];
        tsz = [t sizeWithAttributes:ellipsisAttrs];
    }
    [t drawAtPoint:NSMakePoint(floor(NSMidX(b) - tsz.width * 0.5),
                               NSMinY(b) + HM_SS_TILE_ICON_PT + 6.0)
        withAttributes:attrs];
}

- (BOOL)acceptsFirstMouse:(NSEvent *)event {
    (void)event;
    return YES;
}

- (void)mouseDown:(NSEvent *)event {
    (void)event;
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

/* ---- Grid ---- */

@interface SSGridView () {
    NSMutableArray<SSGridTileView *> *_tiles; /* reading order */
    NSMutableArray<NSMutableArray<SSGridTileView *> *> *_groups;
    SSGridTileView *_focusedTile;
    SSAlignedLabelView *_noResultsLabel;
    CGFloat _columnOriginX;
    BOOL _showsNoResults;
}
@end

@implementation SSGridView

- (instancetype)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self) {
        _tiles = [NSMutableArray array];
        _groups = [NSMutableArray array];
        _columnOriginX = 0.0;
    }
    return self;
}

- (BOOL)isFlipped {
    return YES;
}

- (BOOL)isOpaque {
    return NO;
}

- (BOOL)acceptsFirstMouse:(NSEvent *)event {
    (void)event;
    return YES;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = [self bounds];
    SSTheme *th = [SSTheme currentTheme];

    /* Hairlines between bands, spanning the full view width. */
    [[NSColor separatorColor] setFill];
    for (NSUInteger g = 0; g + 1 < [self groupCount]; g++) {
        CGFloat y = hm_ss_band_y_pt(g + 1) - HM_SS_GRID_HAIRLINE_PT;
        NSRectFill(NSMakeRect(0.0, floor(y), b.size.width, HM_SS_GRID_HAIRLINE_PT));
    }

    /* Group labels at each band's top-left, above the icons. */
    for (NSUInteger g = 0; g < [self groupCount] && g < self.groupTitles.count; g++) {
        NSString *title = self.groupTitles[g] ?: @"";
        NSDictionary *attrs = @{
            NSFontAttributeName : [NSFont systemFontOfSize:12.5 weight:NSFontWeightSemibold],
            NSForegroundColorAttributeName : th.secondaryText
        };
        [title drawAtPoint:NSMakePoint(_columnOriginX + HM_SS_CONTENT_X_PT,
                                       hm_ss_band_y_pt(g) + 5.0)
            withAttributes:attrs];
    }
}

- (NSUInteger)groupCount {
    return self.groupTitles.count;
}

- (void)addTile:(SSGridTileView *)tile group:(NSUInteger)groupIndex slot:(NSUInteger)slotIndex {
    while (_groups.count <= groupIndex) {
        [_groups addObject:[NSMutableArray array]];
    }
    [_groups[groupIndex] addObject:tile];
    [_tiles addObject:tile];
    tile.accessibilityLabel = tile.title;
    if ([tile respondsToSelector:@selector(setAccessibilityRoleDescription:)]) {
        [tile setAccessibilityRoleDescription:@"settings page"];
    }
    [self addSubview:tile];
    [self layoutTilesForWidth:[self bounds].size.width];
    (void)slotIndex;
}

- (NSArray<SSGridTileView *> *)tiles {
    return [_tiles copy];
}

- (NSArray<SSGridTileView *> *)tilesInGroup:(NSUInteger)groupIndex {
    return (groupIndex < _groups.count) ? [_groups[groupIndex] copy] : @[];
}

- (NSUInteger)groupIndexOfTile:(SSGridTileView *)tile {
    for (NSUInteger g = 0; g < _groups.count; g++) {
        if ([_groups[g] containsObject:tile]) {
            return g;
        }
    }
    return NSUIntegerMax;
}

- (void)layoutTilesForWidth:(CGFloat)width {
    _columnOriginX = (width > HM_SS_WIN_WIDTH_PT) ? floor((width - HM_SS_WIN_WIDTH_PT) * 0.5) : 0.0;
    for (NSUInteger g = 0; g < _groups.count; g++) {
        NSArray<SSGridTileView *> *group = _groups[g];
        for (NSUInteger s = 0; s < group.count; s++) {
            NSRect f = NSMakeRect(_columnOriginX + hm_ss_tile_x_pt((unsigned)s),
                                  hm_ss_tile_y_pt((unsigned)g), HM_SS_TILE_W_PT, HM_SS_TILE_H_PT);
            [group[s] setFrame:f];
        }
    }
    if (_noResultsLabel) {
        NSRect nf =
            NSMakeRect(_columnOriginX, hm_ss_band_y_pt(1), HM_SS_WIN_WIDTH_PT, HM_SS_TILE_H_PT);
        [_noResultsLabel setFrame:nf];
    }
    [self setNeedsDisplay:YES];
}

- (void)setTilesDimmed:(BOOL)dimmed exceptIdentifiers:(NSSet<NSString *> *)matchedIDs {
    for (SSGridTileView *tile in _tiles) {
        BOOL match = (matchedIDs == nil || [matchedIDs containsObject:tile.paneIdentifier]);
        tile.dimmed = (dimmed && !match);
        [tile setNeedsDisplay:YES];
    }
}

- (SSGridTileView *)focusedTile {
    return _focusedTile;
}

- (void)clearFocus {
    SSGridTileView *prev = _focusedTile;
    _focusedTile = nil;
    if (prev) {
        prev.focused = NO;
        [prev setNeedsDisplay:YES];
    }
}

- (void)setFocusedInternal:(SSGridTileView *)tile {
    if (_focusedTile == tile) {
        return;
    }
    [self clearFocus];
    _focusedTile = tile;
    if (tile) {
        tile.focused = YES;
        [tile setNeedsDisplay:YES];
    }
}

- (SSGridTileView *)firstNonDimmedTile {
    for (SSGridTileView *tile in _tiles) {
        if (!tile.dimmed) {
            return tile;
        }
    }
    return nil;
}

- (void)moveFocusFromTile:(SSGridTileView *)origin
              groupOffset:(NSInteger)groupOffset
                  lateral:(NSInteger)lateralSteps {
    if ([self tiles].count == 0) {
        return;
    }
    if (!_focusedTile) {
        SSGridTileView *first = [self firstNonDimmedTile] ?: _tiles[0];
        [self setFocusedInternal:first];
        return;
    }
    NSUInteger group = [self groupIndexOfTile:_focusedTile];
    if (groupOffset != 0) {
        /* Vertical: nearest tile in the next/previous band by x distance. */
        NSInteger targetGroup = (NSInteger)group + groupOffset;
        if (targetGroup < 0 || (NSUInteger)targetGroup >= _groups.count) {
            return;
        }
        NSArray<SSGridTileView *> *band = _groups[(NSUInteger)targetGroup];
        CGFloat x = NSMidX(_focusedTile.frame);
        SSGridTileView *best = nil;
        CGFloat bestDist = 1e9;
        for (SSGridTileView *tile in band) {
            if (tile.dimmed) {
                continue;
            }
            CGFloat dist = fabs(NSMidX(tile.frame) - x);
            if (dist < bestDist) {
                bestDist = dist;
                best = tile;
            }
        }
        if (best) {
            [self setFocusedInternal:best];
        }
        return;
    }
    /* Lateral: step |lateralSteps| times within the same band, skipping dimmed tiles. */
    NSArray<SSGridTileView *> *band = _groups[group];
    NSInteger idx = (NSInteger)[band indexOfObject:_focusedTile];
    NSInteger step = (lateralSteps > 0) ? 1 : -1;
    NSInteger remaining = (lateralSteps > 0) ? lateralSteps : -lateralSteps;
    NSInteger target = idx;
    while (remaining-- > 0) {
        target += step;
        while (target >= 0 && (NSUInteger)target < band.count && band[(NSUInteger)target].dimmed) {
            target += step;
        }
        if (target < 0 || (NSUInteger)target >= band.count)
            return;
    }
    if (target != idx) {
        [self setFocusedInternal:band[(NSUInteger)target]];
    }
}

- (void)setShowsNoResults:(BOOL)show {
    _showsNoResults = show;
    if (show && !_noResultsLabel) {
        _noResultsLabel = [[SSAlignedLabelView alloc]
            initWithFrame:NSMakeRect(_columnOriginX, hm_ss_band_y_pt(1), HM_SS_WIN_WIDTH_PT,
                                     HM_SS_TILE_H_PT)];
        _noResultsLabel.text = @"No matching settings";
        _noResultsLabel.font = [NSFont systemFontOfSize:14.0 weight:NSFontWeightMedium];
        _noResultsLabel.textColor = [NSColor secondaryLabelColor];
        _noResultsLabel.alignMode = 1;
        [self addSubview:_noResultsLabel];
    } else if (!show && _noResultsLabel) {
        [_noResultsLabel removeFromSuperview];
        _noResultsLabel = nil;
    }
    if (_noResultsLabel) {
        _noResultsLabel.hidden = !show;
    }
}

@end
