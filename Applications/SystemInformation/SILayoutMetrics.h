/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import <Cocoa/Cocoa.h>
#include <eden/HarmonyMetrics.h>
#include "SIZoomMetrics.h"

/*
 * Layout geometry and sRGB colour tokens for System Information, measured at 2x
 * from the macOS 10.15 Catalina System Information reference (Issue #142):
 *   - Total window frame: 750 x 520 pt (750 x 498 pt content area on a 22 pt
 *     classic titlebar; HM_FONT_CAPTION_PT used for 11 pt caption typography).
 *   - Sidebar: 163 pt wide, white background, 1 pt vertical divider, 16 pt rows.
 *   - Sidebar rows: non-bold group rows with disclosure triangle at 7.5..16.0 pt
 *     and title at 20.0 pt; child rows indented to 35.5 pt. Selected row has
 *     full-width solid blue highlight (#2465D9) with white text and triangle.
 *   - Detail pane: white background; bold "Hardware Overview:" heading at
 *     15.5 pt from divider, 10.0 pt top padding; label column at 22.0 pt and
 *     value column at 186.0 pt from divider, 13.0 pt line height.
 *   - Bottom status bar: 20.0 pt content height + 1.0 pt top border (21.0 pt
 *     total), light grey (#ECECEC), 14x11 pt computer icon at x=7.0 pt, then
 *     `computer name › section` at x=26.5 pt.
 */

static const CGFloat kSIWindowDefaultWidth = 750.0;
static const CGFloat kSIWindowDefaultContentHeight = 498.0;
static const CGFloat kSIWindowMinWidth = 560.0;
static const CGFloat kSIWindowMinHeight = 360.0;

/* Sidebar metrics (logical points) */
static const CGFloat kSISidebarDefaultWidth = 163.0;
static const CGFloat kSISidebarMinWidth = 130.0;
static const CGFloat kSISidebarMaxWidth = 280.0;
static const CGFloat kSIDividerThickness = 1.0;
static const CGFloat kSISidebarRowHeight = 16.0;
static const CGFloat kSISidebarFontSize = HM_FONT_CAPTION_PT;
static const CGFloat kSISidebarTriangleLeft = 7.5;
static const CGFloat kSISidebarTriangleWidth = 8.5;
static const CGFloat kSISidebarTriangleHeight = 7.5;
static const CGFloat kSISidebarGroupLabelX = 20.0;
static const CGFloat kSISidebarChildLabelX = 35.5;
static const CGFloat kSISidebarRightInset = 6.0;

/* Right detail pane metrics (logical points from the 1 pt divider) */
static const CGFloat kSIDetailMinWidth = 360.0;
static const CGFloat kSIDetailHeadingX = 15.5;
static const CGFloat kSIDetailTopPadding = 10.0;
static const CGFloat kSIDetailHeadingAfterSpacing = 13.0;
static const CGFloat kSIDetailLabelX = 22.0;
static const CGFloat kSIDetailValueX = 186.0;
static const CGFloat kSIDetailHeadingFontSize = HM_FONT_CAPTION_PT;
static const CGFloat kSIDetailBodyFontSize = HM_FONT_CAPTION_PT;
static const CGFloat kSIDetailLineHeight = 13.0;

/* Bottom bar metrics (logical points) */
static const CGFloat kSIBottomBarBorderHeight = 1.0;
static const CGFloat kSIBottomBarContentHeight = 20.0;
static const CGFloat kSIBottomBarTotalHeight = 21.0;
static const CGFloat kSIBottomBarIconX = 7.0;
static const CGFloat kSIBottomBarIconWidth = 14.0;
static const CGFloat kSIBottomBarIconHeight = 11.0;
static const CGFloat kSIBottomBarLabelX = 26.5;
static const CGFloat kSIBottomBarFontSize = HM_FONT_CAPTION_PT;

static inline BOOL SIIsDarkAppearance(NSView *view) {
    NSAppearance *app = view ? [view effectiveAppearance] : [NSApp effectiveAppearance];
    if (app != nil) {
        NSString *name = [app name];
        if (name != nil) {
            return
                [name rangeOfString:@"Dark" options:NSCaseInsensitiveSearch].location != NSNotFound;
        }
    }
    NSString *style = [[NSUserDefaults standardUserDefaults] stringForKey:@"AppleInterfaceStyle"];
    return (style != nil && [style caseInsensitiveCompare:@"Dark"] == NSOrderedSame);
}

static inline NSColor *SIColorHex(uint32_t rgb, CGFloat alpha) {
    CGFloat r = (CGFloat)((rgb >> 16) & 0xFF) / 255.0;
    CGFloat g = (CGFloat)((rgb >> 8) & 0xFF) / 255.0;
    CGFloat b = (CGFloat)(rgb & 0xFF) / 255.0;
    return [NSColor colorWithSRGBRed:r green:g blue:b alpha:alpha];
}

static inline NSColor *SIAdaptiveColor(BOOL dark, uint32_t lightHex, uint32_t darkHex) {
    return SIColorHex(dark ? darkHex : lightHex, 1.0);
}

/* Catalina System Information sRGB palette tokens + dark-mode equivalents */
static inline NSColor *SIPaneBackgroundColor(BOOL dark) {
    return SIAdaptiveColor(dark, 0xFFFFFF, 0x1E1E1E);
}

static inline NSColor *SIDividerColor(BOOL dark) {
    return SIAdaptiveColor(dark, 0xD5D5D5, 0x3A3A3C);
}

static inline NSColor *SISidebarSelectedFillColor(BOOL dark, BOOL active) {
    if (!active) {
        return SIAdaptiveColor(dark, 0xDCDCDC, 0x3A3A3C);
    }
    return SIAdaptiveColor(dark, 0x2465D9, 0x1F59C4);
}

static inline NSColor *SISidebarTextColor(BOOL dark, BOOL selected, BOOL active) {
    if (selected && active) {
        return SIColorHex(0xFFFFFF, 1.0);
    }
    return SIAdaptiveColor(dark, 0x262626, 0xE5E5EA);
}

static inline NSColor *SISidebarTriangleColor(BOOL dark, BOOL selected, BOOL active) {
    if (selected && active) {
        return SIColorHex(0xFFFFFF, 1.0);
    }
    return SIAdaptiveColor(dark, 0x737373, 0x9E9EA4);
}

static inline NSColor *SIDetailTextColor(BOOL dark) {
    return SIAdaptiveColor(dark, 0x000000, 0xEAEAEA);
}

static inline NSColor *SIBottomBarFillColor(BOOL dark) {
    return SIAdaptiveColor(dark, 0xECECEC, 0x2A2A2C);
}

static inline NSColor *SIBottomBarTextColor(BOOL dark) {
    return SIAdaptiveColor(dark, 0x757575, 0xA8A8AE);
}
