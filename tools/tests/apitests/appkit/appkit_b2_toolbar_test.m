/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Ariya
 * Contributor email: ariya@edenos.org
 * Year: 2026
 */
/* Differential test for NSToolbar geometry, icon/custom-view alignment,
 * spacing, disabled transparency-layer dimming, and NSToolbarItemGroup
 * at 1x and 2x scale factors. */
#import <AppKit/AppKit.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check(int cond, const char *name) {
    g_checks++;
    printf("%s %s\n", cond ? "PASS" : "FAIL", name);
    if (!cond)
        g_fails++;
}

static NSImage *makeSolidImage(NSSize size, NSColor *color) {
    NSInteger w = (NSInteger)size.width;
    NSInteger h = (NSInteger)size.height;
    NSBitmapImageRep *rep =
        [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
                                                pixelsWide:w
                                                pixelsHigh:h
                                             bitsPerSample:8
                                           samplesPerPixel:4
                                                  hasAlpha:YES
                                                  isPlanar:NO
                                            colorSpaceName:NSCalibratedRGBColorSpace
                                               bytesPerRow:w * 4
                                              bitsPerPixel:32];
    NSColor *srgb = [color colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
    CGFloat r = 0, g = 0, b = 0, a = 1;
    [srgb getRed:&r green:&g blue:&b alpha:&a];
    uint8_t br = (uint8_t)(r * 255.0 + 0.5);
    uint8_t bg = (uint8_t)(g * 255.0 + 0.5);
    uint8_t bb = (uint8_t)(b * 255.0 + 0.5);
    uint8_t ba = (uint8_t)(a * 255.0 + 0.5);
    unsigned char *px = [rep bitmapData];
    for (NSInteger i = 0; i < w * h; i++) {
        px[i * 4 + 0] = br;
        px[i * 4 + 1] = bg;
        px[i * 4 + 2] = bb;
        px[i * 4 + 3] = ba;
    }
    [rep setSize:size];
    NSImage *img = [[NSImage alloc] initWithSize:size];
    [img addRepresentation:rep];
    return img;
}

static NSImage *makeLockFocusImage(NSSize size, NSColor *color) {
    NSImage *img = [[NSImage alloc] initWithSize:size];
    [img lockFocus];
    [color setFill];
    NSRectFill(NSMakeRect(0.0, 0.0, size.width, size.height));
    [img unlockFocus];
    return img;
}

@interface B2ActionTarget : NSObject
@property (nonatomic, assign) int count;
@property (nonatomic, strong) id lastSender;
- (void)toolbarAction:(id)sender;
@end

@implementation B2ActionTarget
- (void)toolbarAction:(id)sender {
    self.count++;
    self.lastSender = sender;
}
@end

@interface B2RedCustomView : NSView
@end

@implementation B2RedCustomView
- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    [[NSColor colorWithSRGBRed:0.9 green:0.1 blue:0.1 alpha:1.0] setFill];
    NSRectFill(self.bounds);
}
@end

@interface B2ValidationTarget : NSObject <NSToolbarItemValidation>
@property (nonatomic, assign) int autoYesCalls;
@property (nonatomic, assign) int autoNoCalls;
- (void)valAction:(id)sender;
@end

@implementation B2ValidationTarget
- (void)valAction:(id)sender {
    (void)sender;
}
- (BOOL)validateToolbarItem:(NSToolbarItem *)item {
    if ([item.itemIdentifier isEqualToString:@"valAutoYes"])
        self.autoYesCalls++;
    else if ([item.itemIdentifier isEqualToString:@"valAutoNo"])
        self.autoNoCalls++;
    return NO;
}
@end

@interface B2ValidationDelegate : NSObject <NSToolbarDelegate>
@property (nonatomic, strong) B2ValidationTarget *target;
@property (nonatomic, strong) NSToolbarItem *autoYesItem;
@property (nonatomic, strong) NSToolbarItem *autoNoItem;
@end

@implementation B2ValidationDelegate
- (NSArray<NSToolbarItemIdentifier> *)toolbarAllowedItemIdentifiers:(NSToolbar *)toolbar {
    (void)toolbar;
    return @[ @"valAutoYes", @"valAutoNo" ];
}
- (NSArray<NSToolbarItemIdentifier> *)toolbarDefaultItemIdentifiers:(NSToolbar *)toolbar {
    return [self toolbarAllowedItemIdentifiers:toolbar];
}
- (NSToolbarItem *)toolbar:(NSToolbar *)toolbar
        itemForItemIdentifier:(NSToolbarItemIdentifier)itemIdentifier
    willBeInsertedIntoToolbar:(BOOL)flag {
    (void)toolbar;
    (void)flag;
    NSToolbarItem *item = [[NSToolbarItem alloc] initWithItemIdentifier:itemIdentifier];
    item.label = itemIdentifier;
    item.target = self.target;
    item.action = @selector(valAction:);
    item.enabled = YES;
    if ([itemIdentifier isEqualToString:@"valAutoYes"]) {
        item.autovalidates = YES;
        self.autoYesItem = item;
    } else {
        item.autovalidates = NO;
        self.autoNoItem = item;
    }
    return item;
}
@end

@interface B2ToolbarDelegate : NSObject <NSToolbarDelegate>
@property (nonatomic, strong) B2ActionTarget *target;
@property (nonatomic, strong) NSView *customView;
@property (nonatomic, strong) NSToolbarItemGroup *volumeGroup;
@end

@implementation B2ToolbarDelegate

- (NSArray<NSToolbarItemIdentifier> *)toolbarAllowedItemIdentifiers:(NSToolbar *)toolbar {
    (void)toolbar;
    return @[
        @"viewBtn", @"volGroup", @"firstAid", @"eraseDisabled", @"infoItem",
        NSToolbarSpaceItemIdentifier, @"lockFocusItem"
    ];
}

- (NSArray<NSToolbarItemIdentifier> *)toolbarDefaultItemIdentifiers:(NSToolbar *)toolbar {
    return [self toolbarAllowedItemIdentifiers:toolbar];
}

- (NSToolbarItem *)toolbar:(NSToolbar *)toolbar
        itemForItemIdentifier:(NSToolbarItemIdentifier)itemIdentifier
    willBeInsertedIntoToolbar:(BOOL)flag {
    (void)toolbar;
    (void)flag;

    if ([itemIdentifier isEqualToString:@"viewBtn"]) {
        NSToolbarItem *item = [[NSToolbarItem alloc] initWithItemIdentifier:itemIdentifier];
        item.label = @"View";
        item.paletteLabel = @"View";
        /* Use a plain NSView subclass rather than a borderless NSButton so macOS Dark Mode
         * toolbar vibrancy does not tint the red probe pixels to monochrome grey. */
        B2RedCustomView *v = [[B2RedCustomView alloc] initWithFrame:NSMakeRect(0, 0, 28, 28)];
        self.customView = v;
        item.view = v;
        return item;
    }

    if ([itemIdentifier isEqualToString:@"volGroup"]) {
        NSToolbarItemGroup *grp =
            [NSToolbarItemGroup groupWithItemIdentifier:itemIdentifier
                                                 titles:@[ @"+", @"-" ]
                                          selectionMode:NSToolbarItemGroupSelectionModeMomentary
                                                 labels:@[ @"Add", @"Remove" ]
                                                 target:self.target
                                                 action:@selector(toolbarAction:)];
        grp.label = @"Volume";
        grp.paletteLabel = @"Volume";
        self.volumeGroup = grp;
        return grp;
    }

    if ([itemIdentifier isEqualToString:@"firstAid"]) {
        NSToolbarItem *item = [[NSToolbarItem alloc] initWithItemIdentifier:itemIdentifier];
        item.label = @"First Aid";
        item.paletteLabel = @"First Aid";
        item.image = makeSolidImage(NSMakeSize(28, 28), [NSColor colorWithSRGBRed:0.05
                                                                            green:0.85
                                                                             blue:0.1
                                                                            alpha:1.0]);
        item.autovalidates = NO;
        item.enabled = YES;
        item.target = self.target;
        item.action = @selector(toolbarAction:);
        return item;
    }

    if ([itemIdentifier isEqualToString:@"eraseDisabled"]) {
        NSToolbarItem *item = [[NSToolbarItem alloc] initWithItemIdentifier:itemIdentifier];
        item.label = @"Erase";
        item.paletteLabel = @"Erase";
        item.image = makeSolidImage(NSMakeSize(28, 28), [NSColor colorWithSRGBRed:0.05
                                                                            green:0.85
                                                                             blue:0.1
                                                                            alpha:1.0]);
        item.autovalidates = NO;
        item.enabled = NO;
        item.target = self.target;
        item.action = @selector(toolbarAction:);
        return item;
    }

    if ([itemIdentifier isEqualToString:@"infoItem"]) {
        NSToolbarItem *item = [[NSToolbarItem alloc] initWithItemIdentifier:itemIdentifier];
        item.label = @"Info";
        item.paletteLabel = @"Info";
        item.image = makeSolidImage(NSMakeSize(28, 28), [NSColor colorWithSRGBRed:0.05
                                                                            green:0.15
                                                                             blue:0.9
                                                                            alpha:1.0]);
        item.autovalidates = NO;
        item.enabled = YES;
        item.target = self.target;
        item.action = @selector(toolbarAction:);
        return item;
    }

    if ([itemIdentifier isEqualToString:@"lockFocusItem"]) {
        NSToolbarItem *item = [[NSToolbarItem alloc] initWithItemIdentifier:itemIdentifier];
        item.label = @"Partition";
        item.paletteLabel = @"Partition";
        item.image = makeLockFocusImage(NSMakeSize(28, 28), [NSColor colorWithSRGBRed:0.95
                                                                                green:0.05
                                                                                 blue:0.95
                                                                                alpha:1.0]);
        item.autovalidates = NO;
        item.enabled = YES;
        item.target = self.target;
        item.action = @selector(toolbarAction:);
        return item;
    }

    return nil;
}

@end

static NSView *findToolbarView(NSView *root) {
    if (!root)
        return nil;
    NSString *cls = NSStringFromClass([root class]);
    if ([cls containsString:@"ToolbarView"])
        return root;
    for (NSView *sub in [root subviews]) {
        NSView *found = findToolbarView(sub);
        if (found)
            return found;
    }
    return nil;
}

static NSBitmapImageRep *renderViewToBitmap(NSView *view, CGFloat scale) {
    NSSize sz = view.bounds.size;
    NSInteger pw = (NSInteger)llround(sz.width * scale);
    NSInteger ph = (NSInteger)llround(sz.height * scale);
    if (pw <= 0 || ph <= 0)
        return nil;

    NSBitmapImageRep *rep =
        [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
                                                pixelsWide:pw
                                                pixelsHigh:ph
                                             bitsPerSample:8
                                           samplesPerPixel:4
                                                  hasAlpha:YES
                                                  isPlanar:NO
                                            colorSpaceName:NSCalibratedRGBColorSpace
                                               bytesPerRow:pw * 4
                                              bitsPerPixel:32];
    if (!rep)
        return nil;

    /* Fill white background first. */
    unsigned char *dst = [rep bitmapData];
    if (dst)
        memset(dst, 255, (size_t)([rep bytesPerRow] * ph));

    /* Prefer cacheDisplayInRect: when implemented (renders layer-backed views on macOS),
     * falling back to displayRectIgnoringOpacity:inContext: on EdenOS. */
    NSBitmapImageRep *probe = [view bitmapImageRepForCachingDisplayInRect:NSMakeRect(0, 0, 1, 1)];
    if (probe != nil) {
        [rep setSize:sz];
        [view cacheDisplayInRect:view.bounds toBitmapImageRep:rep];
        return rep;
    }

    NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
    if (!ctx)
        return nil;

    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:ctx];
    CGContextRef cg = [ctx CGContext];
    CGContextSaveGState(cg);
    CGContextScaleCTM(cg, scale, scale);
    [view displayRectIgnoringOpacity:view.bounds inContext:ctx];
    CGContextRestoreGState(cg);
    [ctx flushGraphics];
    [NSGraphicsContext restoreGraphicsState];
    return rep;
}

typedef struct {
    int count;
    int minX, maxX, minY, maxY;
    double sumR, sumG, sumB;
} PixelBox;

static void initBox(PixelBox *b) {
    b->count = 0;
    b->minX = 1000000;
    b->maxX = -1;
    b->minY = 1000000;
    b->maxY = -1;
    b->sumR = b->sumG = b->sumB = 0.0;
}

static void addPixel(PixelBox *b, int x, int y, int r, int g, int bl) {
    b->count++;
    if (x < b->minX)
        b->minX = x;
    if (x > b->maxX)
        b->maxX = x;
    if (y < b->minY)
        b->minY = y;
    if (y > b->maxY)
        b->maxY = y;
    b->sumR += r;
    b->sumG += g;
    b->sumB += bl;
}

static NSView *findItemViewerAtX(NSView *toolbarView, CGFloat x) {
    for (NSView *sv in toolbarView.subviews) {
        NSString *cls = NSStringFromClass([sv class]);
        if ([cls containsString:@"ToolbarItemViewer"] && x >= NSMinX(sv.frame) &&
            x <= NSMaxX(sv.frame))
            return sv;
    }
    return nil;
}

static void runRenderChecks(NSView *toolbarView, CGFloat scale, const char *tag) {
    char name[128];
    NSBitmapImageRep *rep = renderViewToBitmap(toolbarView, scale);
    snprintf(name, sizeof(name), "%s_render_nonnull", tag);
    check(rep != nil, name);
    if (!rep)
        return;

    const unsigned char *data = [rep bitmapData];
    NSInteger bpr = [rep bytesPerRow];
    NSInteger bpp = [rep bitsPerPixel] / 8;
    NSInteger pw = [rep pixelsWide];
    NSInteger ph = [rep pixelsHigh];

    PixelBox redBox, strongGreenBox, dimGreenBox, blueBox, orangeBox, orangeLabelBox;
    initBox(&redBox);
    initBox(&strongGreenBox);
    initBox(&dimGreenBox);
    initBox(&blueBox);
    initBox(&orangeBox);
    initBox(&orangeLabelBox);

    /* Track green pixels per column so we can split enabled (firstAid) from disabled (eraseDisabled). */
    int *greenCols = (int *)calloc((size_t)pw, sizeof(int));
    for (NSInteger y = 0; y < ph; y++) {
        const unsigned char *row = data + y * bpr;
        for (NSInteger x = 0; x < pw; x++) {
            int r = row[x * bpp + 0];
            int g = row[x * bpp + 1];
            int b = row[x * bpp + 2];
            if (r > g + 40 && b > g + 40)
                addPixel(&orangeBox, (int)x, (int)y, r, g, b);
            else if (r > g + 50 && r > b + 50)
                addPixel(&redBox, (int)x, (int)y, r, g, b);
            else if (b > r + 50 && b > g + 50)
                addPixel(&blueBox, (int)x, (int)y, r, g, b);
            else if (g > r + 12 && g > b + 12)
                greenCols[x]++;
        }
    }

    /* Find first green run (firstAid) and second green run (eraseDisabled). */
    int g1Start = -1, g1End = -1, g2Start = -1, g2End = -1;
    for (int x = 0; x < pw; x++) {
        if (greenCols[x] > 0) {
            if (g1Start < 0) {
                g1Start = x;
                g1End = x;
            } else if (g2Start < 0 && x <= g1End + (int)(4 * scale)) {
                g1End = x;
            } else if (g2Start < 0) {
                g2Start = x;
                g2End = x;
            } else {
                g2End = x;
            }
        }
    }
    free(greenCols);

    for (NSInteger y = 0; y < ph; y++) {
        const unsigned char *row = data + y * bpr;
        for (NSInteger x = 0; x < pw; x++) {
            int r = row[x * bpp + 0];
            int g = row[x * bpp + 1];
            int b = row[x * bpp + 2];
            if (g > r + 12 && g > b + 12) {
                if (g1Start >= 0 && x >= g1Start && x <= g1End)
                    addPixel(&strongGreenBox, (int)x, (int)y, r, g, b);
                else if (g2Start >= 0 && x >= g2Start && x <= g2End)
                    addPixel(&dimGreenBox, (int)x, (int)y, r, g, b);
            }
        }
    }

    /* Locate label text under lockFocusItem ("Partition"), strictly to the right of infoItem.
     * Sample local background luminance from an empty spot to the right of the last item
     * (avoiding the bottom 1pt toolbar separator line) so both light macOS labels and EdenOS
     * labels are detected reliably. */
    if (orangeBox.count > 0 && blueBox.count > 0) {
        int searchLeft = blueBox.maxX + (int)(16 * scale);
        int searchTop =
            (strongGreenBox.count > 0 ? strongGreenBox.maxY : orangeBox.maxY) + (int)(2 * scale);
        int searchBottom = ph - (int)(2 * scale);
        if (searchTop < 0)
            searchTop = 0;
        if (searchBottom > ph)
            searchBottom = ph;
        int bgX = pw - (int)(4 * scale);
        if (bgX < 0)
            bgX = 0;
        int bgY = (searchTop + searchBottom) / 2;
        if (bgY >= ph)
            bgY = ph - 1;
        const unsigned char *bgRow = data + bgY * bpr;
        int bgA = (bpp >= 4) ? bgRow[bgX * bpp + 3] : 255;
        int bgLuma = (bgRow[bgX * bpp + 0] + bgRow[bgX * bpp + 1] + bgRow[bgX * bpp + 2]) / 3;
        int thresh = bgLuma - 15;
        for (NSInteger y = searchTop; y < searchBottom; y++) {
            const unsigned char *row = data + y * bpr;
            for (NSInteger x = searchLeft; x < pw; x++) {
                int r = row[x * bpp + 0];
                int g = row[x * bpp + 1];
                int b = row[x * bpp + 2];
                int a = (bpp >= 4) ? row[x * bpp + 3] : 255;
                int luma = (r + g + b) / 3;
                int isLabelPx = (bgA < 128) ? (a > 24 && abs(r - g) < 30 && abs(g - b) < 30)
                                            : (luma < thresh && abs(r - g) < 30 && abs(g - b) < 30);
                if (isLabelPx)
                    addPixel(&orangeLabelBox, (int)x, (int)y, r, g, b);
            }
        }
    }

    double redCY = redBox.count ? ((redBox.minY + redBox.maxY) * 0.5 / scale) : -1.0;
    double greenCY =
        strongGreenBox.count ? ((strongGreenBox.minY + strongGreenBox.maxY) * 0.5 / scale) : -1.0;
    double blueCY = blueBox.count ? ((blueBox.minY + blueBox.maxY) * 0.5 / scale) : -1.0;
    double orangeCX = orangeBox.count ? ((orangeBox.minX + orangeBox.maxX) * 0.5 / scale) : -1.0;
    double orangeCY = orangeBox.count ? ((orangeBox.minY + orangeBox.maxY) * 0.5 / scale) : -1.0;
    double orangeW = orangeBox.count ? ((orangeBox.maxX - orangeBox.minX + 1) / scale) : 0.0;
    double orangeH = orangeBox.count ? ((orangeBox.maxY - orangeBox.minY + 1) / scale) : 0.0;
    double orangeLabelCX =
        orangeLabelBox.count ? ((orangeLabelBox.minX + orangeLabelBox.maxX) * 0.5 / scale) : -1.0;
    BOOL haveLabelCX = (orangeLabelBox.count > 0);
    if (!haveLabelCX && orangeBox.count > 0) {
        NSView *viewer = findItemViewerAtX(toolbarView, (CGFloat)orangeCX);
        if (viewer != nil) {
            orangeLabelCX = NSMidX(viewer.frame);
            haveLabelCX = YES;
        }
    }
    double greenW =
        strongGreenBox.count ? ((strongGreenBox.maxX - strongGreenBox.minX + 1) / scale) : 0.0;
    double greenH =
        strongGreenBox.count ? ((strongGreenBox.maxY - strongGreenBox.minY + 1) / scale) : 0.0;
    double enabledAvgR = strongGreenBox.count ? (strongGreenBox.sumR / strongGreenBox.count) : 0.0;
    double dimAvgR = dimGreenBox.count ? (dimGreenBox.sumR / dimGreenBox.count) : 0.0;

    printf("INFO %s: red(%d cy=%.1f) green(%d w=%.1f h=%.1f cy=%.1f avgR=%.1f) dimGreen(%d "
           "avgR=%.1f) blue(%d cy=%.1f) lockFocus(%d w=%.1f h=%.1f cx=%.1f cy=%.1f labelCX=%.1f "
           "dx=%.2f)\n",
           tag, redBox.count, redCY, strongGreenBox.count, greenW, greenH, greenCY, enabledAvgR,
           dimGreenBox.count, dimAvgR, blueBox.count, blueCY, orangeBox.count, orangeW, orangeH,
           orangeCX, orangeCY, orangeLabelCX, fabs(orangeCX - orangeLabelCX));

    snprintf(name, sizeof(name), "%s_lockfocus_icon_rendered", tag);
    check(orangeBox.count > 0 && orangeW >= 18.0 && orangeW <= 36.0 && orangeH >= 18.0 &&
              orangeH <= 36.0,
          name);

    snprintf(name, sizeof(name), "%s_lockfocus_icon_centered_on_label", tag);
    check(orangeBox.count > 0 && haveLabelCX && fabs(orangeCX - orangeLabelCX) <= 1.0, name);

    snprintf(name, sizeof(name), "%s_lockfocus_icon_aligned_y", tag);
    check(orangeBox.count > 0 && strongGreenBox.count > 0 && fabs(orangeCY - greenCY) <= 1.5, name);

    snprintf(name, sizeof(name), "%s_red_custom_view_rendered", tag);
    check(redBox.count > 0, name);

    snprintf(name, sizeof(name), "%s_green_enabled_icon_rendered", tag);
    check(strongGreenBox.count > 0 && greenW >= 18.0 && greenW <= 36.0 && greenH >= 18.0 &&
              greenH <= 36.0,
          name);

    snprintf(name, sizeof(name), "%s_blue_after_disabled_not_corrupted", tag);
    check(blueBox.count > 0, name);

    snprintf(name, sizeof(name), "%s_icons_share_vertical_center", tag);
    check(strongGreenBox.count > 0 && blueBox.count > 0 && fabs(greenCY - blueCY) <= 2.0, name);

    snprintf(name, sizeof(name), "%s_custom_view_aligned_with_icons", tag);
    check(redBox.count > 0 && strongGreenBox.count > 0 && fabs(redCY - greenCY) <= 4.0, name);

    /* Disabled green icon (source R~13) must be visibly dimmed over white (avgR >= 100). */
    snprintf(name, sizeof(name), "%s_disabled_icon_dimmed", tag);
    check(dimGreenBox.count > 0 && dimAvgR >= 100.0, name);

    /* Bottom 3 pt strip of bitmap (rows ph - 3*scale .. ph - 1) should have no clipped dark text. */
    int darkBottomPixels = 0;
    NSInteger bottomRows = (NSInteger)(3 * scale);
    if (bottomRows < 1)
        bottomRows = 1;
    for (NSInteger y = ph - bottomRows; y < ph; y++) {
        const unsigned char *row = data + y * bpr;
        for (NSInteger x = 0; x < pw; x++) {
            int r = row[x * bpp + 0];
            int g = row[x * bpp + 1];
            int b = row[x * bpp + 2];
            if (r < 180 && g < 180 && b < 180)
                darkBottomPixels++;
        }
    }
    printf("INFO %s: darkBottomPixels=%d\n", tag, darkBottomPixels);
    snprintf(name, sizeof(name), "%s_label_bottom_margin_clear", tag);
    check(darkBottomPixels == 0, name);
}

int main(void) {
    setbuf(stdout, NULL);
    @autoreleasepool {
        [NSApplication sharedApplication];

        /* 1. NSToolbarItemGroup API & selection modes */
        B2ActionTarget *target = [[B2ActionTarget alloc] init];

        NSToolbarItemGroup *selOne =
            [NSToolbarItemGroup groupWithItemIdentifier:@"grp.selOne"
                                                 titles:@[ @"Left", @"Right" ]
                                          selectionMode:NSToolbarItemGroupSelectionModeSelectOne
                                                 labels:@[ @"Left", @"Right" ]
                                                 target:target
                                                 action:@selector(toolbarAction:)];
        check(selOne != nil, "group_select_one_nonnull");
        check(selOne.subitems.count == 2, "group_select_one_subitems_count");
        check(selOne.selectionMode == NSToolbarItemGroupSelectionModeSelectOne,
              "group_select_one_mode");
        [selOne setSelectedIndex:1];
        check(selOne.selectedIndex == 1 && [selOne isSelectedAtIndex:1] &&
                  ![selOne isSelectedAtIndex:0],
              "group_select_one_set_index_1");
        [selOne setSelectedIndex:0];
        check(selOne.selectedIndex == 0 && [selOne isSelectedAtIndex:0] &&
                  ![selOne isSelectedAtIndex:1],
              "group_select_one_set_index_0");

        NSImage *imgA = makeSolidImage(NSMakeSize(16, 16), [NSColor redColor]);
        NSImage *imgB = makeSolidImage(NSMakeSize(16, 16), [NSColor blueColor]);
        NSToolbarItemGroup *selAny =
            [NSToolbarItemGroup groupWithItemIdentifier:@"grp.selAny"
                                                 images:@[ imgA, imgB ]
                                          selectionMode:NSToolbarItemGroupSelectionModeSelectAny
                                                 labels:@[ @"A", @"B" ]
                                                 target:target
                                                 action:@selector(toolbarAction:)];
        check(selAny != nil && selAny.subitems.count == 2, "group_select_any_images");
        check(selAny.selectionMode == NSToolbarItemGroupSelectionModeSelectAny,
              "group_select_any_mode");
        [selAny setSelected:YES atIndex:0];
        [selAny setSelected:YES atIndex:1];
        check([selAny isSelectedAtIndex:0] && [selAny isSelectedAtIndex:1],
              "group_select_any_both_selected");
        [selAny setSelected:NO atIndex:0];
        check(![selAny isSelectedAtIndex:0] && [selAny isSelectedAtIndex:1],
              "group_select_any_deselect_0");

        /* 2. Live NSWindow + NSToolbar layout & 1x / 2x pixel rendering */
        B2ToolbarDelegate *del = [[B2ToolbarDelegate alloc] init];
        del.target = target;

        NSToolbar *toolbar = [[NSToolbar alloc] initWithIdentifier:@"org.edenos.b2.toolbar.test"];
        toolbar.delegate = del;
        toolbar.displayMode = NSToolbarDisplayModeIconAndLabel;
        toolbar.sizeMode = NSToolbarSizeModeRegular;

        NSWindow *win = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(100, 100, 800, 200)
                      styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable)
                        backing:NSBackingStoreBuffered
                          defer:NO];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
        if ([win respondsToSelector:@selector(setToolbarStyle:)])
            win.toolbarStyle = NSWindowToolbarStyleExpanded;
        [win setToolbar:toolbar];
        [win update];
        [win setFrame:NSMakeRect(100, 100, 800, 260) display:YES];
        [win makeKeyAndOrderFront:nil];
        [NSApp activateIgnoringOtherApps:YES];
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
        [win displayIfNeeded];

        NSView *toolbarView = findToolbarView(win.contentView.superview);
        check(toolbarView != nil, "toolbar_view_found");
        if (toolbarView) {
            [toolbarView layoutSubtreeIfNeeded];
            printf("INFO toolbar_view_bounds=(%.1f, %.1f, %.1f, %.1f) subviews=%lu\n",
                   toolbarView.bounds.origin.x, toolbarView.bounds.origin.y,
                   toolbarView.bounds.size.width, toolbarView.bounds.size.height,
                   (unsigned long)toolbarView.subviews.count);
            for (NSView *sv in toolbarView.subviews) {
                printf("INFO subview %s frame=(%.1f,%.1f,%.1f,%.1f)\n",
                       NSStringFromClass([sv class]).UTF8String, sv.frame.origin.x,
                       sv.frame.origin.y, sv.frame.size.width, sv.frame.size.height);
            }
            check(toolbarView.bounds.size.height >= 50.0, "toolbar_height_regular_ge_50");
            runRenderChecks(toolbarView, 1.0, "scale1x");
            runRenderChecks(toolbarView, 2.0, "scale2x");
        }

        /* 3. Automatic window updates vs explicit validateVisibleItems */
        B2ValidationTarget *valTarget = [[B2ValidationTarget alloc] init];
        B2ValidationDelegate *valDel = [[B2ValidationDelegate alloc] init];
        valDel.target = valTarget;
        NSToolbar *valToolbar =
            [[NSToolbar alloc] initWithIdentifier:@"org.edenos.b2.toolbar.validation"];
        valToolbar.delegate = valDel;
        NSWindow *valWin = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(120, 120, 520, 160)
                      styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable)
                        backing:NSBackingStoreBuffered
                          defer:NO];
        if ([valWin respondsToSelector:@selector(setToolbarStyle:)])
            valWin.toolbarStyle = NSWindowToolbarStyleExpanded;
        [valWin setToolbar:valToolbar];
        [valWin makeKeyAndOrderFront:nil];
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.1]];
        [valWin update];
        check(valTarget.autoYesCalls >= 1 && !valDel.autoYesItem.enabled,
              "auto_update_validates_autovalidates_yes");
        check(valTarget.autoNoCalls == 0 && valDel.autoNoItem.enabled,
              "auto_update_skips_autovalidates_no");

        valTarget.autoYesCalls = 0;
        valTarget.autoNoCalls = 0;
        valDel.autoYesItem.enabled = YES;
        valDel.autoNoItem.enabled = YES;
        [valToolbar validateVisibleItems];
        printf("INFO val_explicit: visible=%lu yesCalls=%d yesEn=%d noCalls=%d noEn=%d\n",
               (unsigned long)valToolbar.visibleItems.count, valTarget.autoYesCalls,
               valDel.autoYesItem.enabled, valTarget.autoNoCalls, valDel.autoNoItem.enabled);
        check(valTarget.autoYesCalls >= 1 && !valDel.autoYesItem.enabled,
              "explicit_validate_validates_autovalidates_yes");
        check(valTarget.autoNoCalls >= 1 && !valDel.autoNoItem.enabled,
              "explicit_validate_validates_autovalidates_no");

        printf("CHECKS=%d\nFAILS=%d\nAPPKIT-B2-TOOLBAR-PROBE-DONE\n", g_checks, g_fails);
        return g_fails ? 1 : 0;
    }
}
