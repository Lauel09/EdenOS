/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef DU_LAYOUT_METRICS_H
#define DU_LAYOUT_METRICS_H

#import <CoreGraphics/CoreGraphics.h>
#include <eden/HarmonyMetrics.h>

/*
 * Centralized layout constants for Disk Utility (all values in logical points).
 * Values marked PROVISIONAL are standard AppKit defaults pending measurement
 * against macOS reference screenshots (see Docs/design/disk-utility-spec.md).
 */

/* Main window geometry (PROVISIONAL) */
static const CGFloat kDUMainWindowDefaultWidth = 860.0;
static const CGFloat kDUMainWindowDefaultHeight = 520.0;
static const CGFloat kDUMainWindowMinWidth = 680.0;
static const CGFloat kDUMainWindowMinHeight = 420.0;

/* Split view & sidebar geometry (PROVISIONAL) */
static const CGFloat kDUSidebarDefaultWidth = 228.0;
static const CGFloat kDUSidebarMinWidth = 180.0;
static const CGFloat kDUSidebarMaxWidth = 320.0;
static const CGFloat kDUDetailMinWidth = 440.0;

/* Sidebar outline rows & cells (PROVISIONAL) */
static const CGFloat kDUSidebarGroupRowHeight = 22.0;
static const CGFloat kDUSidebarGroupTopInset = 2.0;
static const CGFloat kDUSidebarItemRowHeight = 28.0;
static const CGFloat kDUSidebarIndentPerLevel = 16.0;
static const CGFloat kDUSidebarCellHorizontalPad = 8.0;
static const CGFloat kDUSidebarIconSize = 18.0;
static const CGFloat kDUSidebarIconTextGap = 6.0;
static const CGFloat kDUSidebarEjectButtonSize = 18.0;
static const CGFloat kDUSidebarTextVerticalPad = 5.0;
static const CGFloat kDUSidebarGroupFontSize = HM_FONT_CAPTION_PT;
static const CGFloat kDUSidebarItemFontSize = HM_FONT_BODY_PT;

/* Toolbar item metrics (PROVISIONAL) */
static const CGFloat kDUToolbarIconSize = 18.0;
static const CGFloat kDUToolbarViewPopupWidth = 86.0;
static const CGFloat kDUToolbarViewPopupHeight = 24.0;
static const CGFloat kDUToolbarButtonMinWidth = 44.0;

/* Detail pane layout (PROVISIONAL) */
static const CGFloat kDUDetailMarginTop = 20.0;
static const CGFloat kDUDetailMarginSide = 24.0;
static const CGFloat kDUDetailMarginBottom = 20.0;
static const CGFloat kDUDetailHeaderHeight = 64.0;
static const CGFloat kDUDetailHeaderTextTopInset = 8.0;
static const CGFloat kDUDetailHeaderTitleExtraH = 8.0;
static const CGFloat kDUDetailHeaderSubtitleExtraH = 6.0;
static const CGFloat kDUDetailHeaderTitleSubGap = 2.0;
static const CGFloat kDUDetailHeroIconSize = 56.0;
static const CGFloat kDUDetailHeroTextGap = 14.0;
static const CGFloat kDUDetailTitleFontSize = HM_FONT_TITLE2_PT;
static const CGFloat kDUDetailSubtitleFontSize = HM_FONT_BODY_PT;
static const CGFloat kDUDetailSectionGap = 16.0;
static const CGFloat kDUDetailDividerHeight = 1.0;

/* Usage bar & legend (PROVISIONAL) */
static const CGFloat kDUUsageBarViewHeight = 68.0;
static const CGFloat kDUUsageBarHeight = 20.0;
static const CGFloat kDUUsageBarMinFillWidth = 2.0;
static const CGFloat kDUUsageBarCornerRadius = 4.0;
static const CGFloat kDUUsageBarBorderWidth = 1.0;
static const CGFloat kDUUsageBarLegendGap = 10.0;
static const CGFloat kDUUsageBarSwatchSize = 10.0;
static const CGFloat kDUUsageBarSwatchTopInset = 2.0;
static const CGFloat kDUUsageBarSwatchRadius = 2.0;
static const CGFloat kDUUsageBarLegendItemGap = 24.0;
static const CGFloat kDUUsageBarLegendItemMinWidth = 100.0;
static const CGFloat kDUUsageBarLegendLineHeight = 16.0;
static const CGFloat kDUUsageBarLegendValueOffsetY = 15.0;
static const CGFloat kDUUsageBarStatusTextHeight = 32.0;
static const CGFloat kDUUsageBarLegendFontSize = HM_FONT_CAPTION_PT;
static const CGFloat kDUUsageBarLegendValueFontSize = HM_FONT_CAPTION_PT;

/* Detail metadata two-column grid (PROVISIONAL) */
static const CGFloat kDUMetadataColumnGap = 16.0;
static const CGFloat kDUMetadataRowHeight = 22.0;
static const CGFloat kDUMetadataLabelWidth = 96.0;
static const CGFloat kDUMetadataLabelValueGap = 8.0;
static const CGFloat kDUMetadataFontSize = HM_FONT_BODY_PT;

/* Empty-state placeholder (PROVISIONAL) */
static const CGFloat kDUEmptyStateFontSize = HM_FONT_HEADLINE_PT;
static const CGFloat kDUEmptyStateHeight = 28.0;

/* Info panel (Cmd+I) geometry (PROVISIONAL) */
static const CGFloat kDUInfoPanelWidth = 440.0;
static const CGFloat kDUInfoPanelHeight = 480.0;
static const CGFloat kDUInfoPanelMinWidth = 360.0;
static const CGFloat kDUInfoPanelMinHeight = 300.0;
static const CGFloat kDUInfoPanelPadding = 16.0;
static const CGFloat kDUInfoPanelRowHeight = 22.0;
static const CGFloat kDUInfoPanelKeyColumnWidth = 172.0;
static const CGFloat kDUInfoPanelKeyColumnMinWidth = 120.0;
static const CGFloat kDUInfoPanelKeyColumnMaxWidth = 240.0;
static const CGFloat kDUInfoPanelValColumnMinWidth = 140.0;
static const CGFloat kDUInfoPanelFontSize = HM_FONT_BODY_PT;

#endif /* DU_LAYOUT_METRICS_H */
