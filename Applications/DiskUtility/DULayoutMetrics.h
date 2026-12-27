/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import <Cocoa/Cocoa.h>

/*
 * Central layout geometry and El Capitan sRGB colour tokens for Disk Utility.
 *
 * Geometry comes from the approved macOS 26.3.1 Disk Utility measurements
 * (1144 x 485 pt default, 256 pt sidebar, unified toolbar, 40 pt sidebar rows,
 * 56 pt hero icon, capacity box, 24 pt usage bar, 5-row outlined details table).
 * Minimum window size (760 x 476 pt) is chosen so no toolbar item, header,
 * usage legend, or details row overlaps or clips.
 *
 * Colours come from the ICC-converted sRGB samples of the OS X El Capitan
 * Disk Utility reference (light) paired with calibrated dark-mode equivalents.
 */

/* Window geometry */
static const CGFloat kDUMainWindowDefaultWidth = 1144.0;
static const CGFloat kDUMainWindowDefaultHeight = 485.0;
static const CGFloat kDUMainWindowMinWidth = 760.0;
static const CGFloat kDUMainWindowMinHeight = 476.0;

/* Toolbar geometry */
static const CGFloat kDUToolbarIconSize = 18.0;
static const CGFloat kDUToolbarViewIconWidth = 32.0;
static const CGFloat kDUToolbarViewIconHeight = 15.0;
static const CGFloat kDUToolbarViewButtonWidth = 44.0;
static const CGFloat kDUToolbarViewButtonHeight = 24.0;
static const CGFloat kDUToolbarTitleWidth = 104.0;
static const CGFloat kDUToolbarTitleHeight = 24.0;
static const CGFloat kDUToolbarTitleFontSize = 15.5;
static const CGFloat kDUToolbarVolumeControlWidth = 48.0;
static const CGFloat kDUToolbarVolumeControlHeight = 22.0;

/* Sidebar geometry */
static const CGFloat kDUSidebarDefaultWidth = 256.0;
static const CGFloat kDUSidebarMinWidth = 220.0;
static const CGFloat kDUSidebarMaxWidth = 320.0;
static const CGFloat kDUDetailMinWidth = 500.0;

static const CGFloat kDUSidebarGroupRowHeight = 24.0;
static const CGFloat kDUSidebarItemRowHeight = 40.0;
static const CGFloat kDUSidebarIndentPerLevel = 16.0;
static const CGFloat kDUSidebarIconSize = 18.0;
static const CGFloat kDUSidebarCellLeftInset = 14.0;
static const CGFloat kDUSidebarCellRightInset = 12.0;
static const CGFloat kDUSidebarIconTitleGap = 12.0;
static const CGFloat kDUSidebarEjectButtonSize = 18.0;
static const CGFloat kDUSidebarGroupFontSize = 11.0;
static const CGFloat kDUSidebarItemFontSize = 14.0;
static const CGFloat kDUSidebarSuffixFontSize = 11.0;
static const CGFloat kDUSidebarGroupTopInset = 5.0;

/* Detail pane geometry */
static const CGFloat kDUDetailMarginX = 32.0;
static const CGFloat kDUDetailTopInset = 24.0;
static const CGFloat kDUDetailHeroIconSize = 56.0;
static const CGFloat kDUDetailHeroTextGap = 20.0;
static const CGFloat kDUDetailTitleFontSize = 26.0;
static const CGFloat kDUDetailTitleHeight = 31.0;
static const CGFloat kDUDetailSubtitle1FontSize = 13.0;
static const CGFloat kDUDetailSubtitle1Height = 17.0;
static const CGFloat kDUDetailSubtitle1Gap = 4.0;
static const CGFloat kDUDetailSubtitle2FontSize = 12.0;
static const CGFloat kDUDetailSubtitle2Height = 16.0;
static const CGFloat kDUDetailSubtitle2Gap = 3.0;

/* Capacity box (top-right of header) */
static const CGFloat kDUCapacityBoxWidth = 120.0;
static const CGFloat kDUCapacityBoxHeight = 39.0;
static const CGFloat kDUCapacityBoxCornerRadius = 4.0;
static const CGFloat kDUCapacityBoxFontSize = 19.0;
static const CGFloat kDUCapacityBoxCaptionFontSize = 9.0;
static const CGFloat kDUCapacityBoxCaptionGap = 4.5;
static const CGFloat kDUCapacityBoxCaptionHeight = 12.0;
static const CGFloat kDUCapacityBoxMinGapFromTitle = 16.0;

/* Header separator & vertical rhythm */
static const CGFloat kDUHeaderBottomGap = 20.0;
static const CGFloat kDUDetailDividerHeight = 1.0;
static const CGFloat kDUUsageBarTopGap = 22.0;

/* Usage bar & 3-column legend */
static const CGFloat kDUUsageBarHeight = 24.0;
static const CGFloat kDUUsageBarCornerRadius = 4.0;
static const CGFloat kDUUsageLegendTopGap = 11.0;
static const CGFloat kDUUsageLegendSwatchSize = 10.0;
static const CGFloat kDUUsageLegendSwatchGap = 6.5;
static const CGFloat kDUUsageLegendLabelFontSize = 12.0;
static const CGFloat kDUUsageLegendValueFontSize = 11.5;
static const CGFloat kDUUsageLegendValueTopGap = 17.0;
static const CGFloat kDUUsageBarViewHeight = 76.0;

/* Outlined 5-row two-column details table */
static const CGFloat kDUDetailsTableTopGap = 18.0;
static const NSUInteger kDUDetailsTableRowCount = 5;
static const CGFloat kDUDetailsTableFirstRowHeight = 32.0;
static const CGFloat kDUDetailsTableRowHeight = 31.0;
static const CGFloat kDUDetailsTableTotalHeight = 156.0;
static const CGFloat kDUDetailsTableCornerRadius = 4.0;
static const CGFloat kDUDetailsTableCenterDividerInset = 8.0;
static const CGFloat kDUDetailsTableLabelInset = 11.0;
static const CGFloat kDUDetailsTableValueInset = 10.0;
static const CGFloat kDUDetailsTableFontSize = 13.0;
static const CGFloat kDUDetailsTableMinLabelValueGap = 8.0;

/* Status line below details table */
static const CGFloat kDUStatusTopGap = 10.0;
static const CGFloat kDUStatusHeight = 18.0;

/* Info window geometry */
static const CGFloat kDUInfoPanelWidth = 420.0;
static const CGFloat kDUInfoPanelHeight = 460.0;
static const CGFloat kDUInfoPanelMinWidth = 340.0;
static const CGFloat kDUInfoPanelMinHeight = 320.0;
static const CGFloat kDUInfoPanelKeyColumnWidth = 150.0;
static const CGFloat kDUInfoPanelKeyColumnMinWidth = 110.0;
static const CGFloat kDUInfoPanelKeyColumnMaxWidth = 220.0;
static const CGFloat kDUInfoPanelValColumnMinWidth = 160.0;
static const CGFloat kDUInfoPanelPadding = 16.0;
static const CGFloat kDUInfoPanelRowHeight = 22.0;
static const CGFloat kDUInfoPanelFontSize = 12.0;

/* sRGB El Capitan colour helpers (Light + calibrated Dark) */
static inline BOOL DUIsDarkAppearance(NSView *view) {
    NSAppearance *app = view ? [view effectiveAppearance] : [NSApp effectiveAppearance];
    if (app != nil) {
        NSString *name = [app name];
        if (name != nil &&
            [name rangeOfString:@"Dark" options:NSCaseInsensitiveSearch].location != NSNotFound) {
            return YES;
        }
    }
    NSString *style = [[NSUserDefaults standardUserDefaults] stringForKey:@"AppleInterfaceStyle"];
    return (style != nil && [style caseInsensitiveCompare:@"Dark"] == NSOrderedSame);
}

static inline NSColor *DUColorHex(uint32_t rgb, CGFloat alpha) {
    CGFloat r = (CGFloat)((rgb >> 16) & 0xFF) / 255.0;
    CGFloat g = (CGFloat)((rgb >> 8) & 0xFF) / 255.0;
    CGFloat b = (CGFloat)(rgb & 0xFF) / 255.0;
    return [NSColor colorWithSRGBRed:r green:g blue:b alpha:alpha];
}

static inline NSColor *DUAdaptiveColor(BOOL dark, uint32_t lightHex, uint32_t darkHex) {
    return DUColorHex(dark ? darkHex : lightHex, 1.0);
}

/* El Capitan sRGB palette tokens */
static inline NSColor *DUDetailCanvasColor(BOOL dark) {
    return DUAdaptiveColor(dark, 0xECECEC, 0x1D1D20);
}

static inline NSColor *DUSidebarBgColor(BOOL dark) {
    return DUAdaptiveColor(dark, 0xF6F6F6, 0x232326);
}

static inline NSColor *DUHeaderDividerColor(BOOL dark) {
    return DUAdaptiveColor(dark, 0xD4D4D4, 0x38383C);
}

static inline NSColor *DUCardFillColor(BOOL dark) {
    return DUAdaptiveColor(dark, 0xFFFFFF, 0x262629);
}

static inline NSColor *DUCardBorderColor(BOOL dark) {
    return DUAdaptiveColor(dark, 0xC0C0C0, 0x46464B);
}

static inline NSColor *DUCardInnerDividerColor(BOOL dark) {
    return DUAdaptiveColor(dark, 0xE2E2E2, 0x38383C);
}

static inline NSColor *DUUsageBarBorderColor(BOOL dark) {
    return DUAdaptiveColor(dark, 0xDADADA, 0x4A4A4F);
}

static inline NSColor *DUUsageBarFreeTrackColor(BOOL dark) {
    return DUAdaptiveColor(dark, 0xFFFFFF, 0x2B2B2F);
}

static inline NSColor *DUUsageBarFreeDotColor(BOOL dark) {
    return DUAdaptiveColor(dark, 0xFFFFFF, 0x4A4A50);
}

static inline NSColor *DUUsageBarUsedColor(BOOL dark) {
    return DUAdaptiveColor(dark, 0x12BBFA, 0x28C6FF);
}

static inline NSColor *DUUsageBarOtherColor(BOOL dark) {
    return DUAdaptiveColor(dark, 0xFFD300, 0xF0C614);
}
