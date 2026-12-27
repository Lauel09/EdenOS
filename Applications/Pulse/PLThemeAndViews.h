/* SPDX-License-Identifier: GPL-3.0-only */
/* Additional permission: LICENSES/EdenOS-app-exception.txt */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
#ifndef PULSE_THEME_AND_VIEWS_H
#define PULSE_THEME_AND_VIEWS_H

#import <Cocoa/Cocoa.h>
#import "PLMetrics.h"

typedef NS_ENUM(NSInteger, PLTabIndex) {
    PLTabCPU = 0,
    PLTabMemory = 1,
    PLTabEnergy = 2,
    PLTabDisk = 3,
    PLTabNetwork = 4,
};

typedef NS_ENUM(NSInteger, PLToolbarGlyph) {
    PLToolbarGlyphQuit = 0,
    PLToolbarGlyphInfo = 1,
    PLToolbarGlyphActions = 2,
};

typedef NS_ENUM(NSInteger, PLRowIconKind) {
    PLRowIconPulse = 0,
    PLRowIconApp = 1,
    PLRowIconDaemon = 2,
    PLRowIconNetwork = 3,
};

@interface PLTheme : NSObject
@property (nonatomic, assign) BOOL dark;
@property (nonatomic, assign) BOOL inactive;
@property (nonatomic, strong) NSAppearance *appearance;

@property (nonatomic, strong) NSColor *toolbarTop;
@property (nonatomic, strong) NSColor *toolbarBottom;
@property (nonatomic, strong) NSColor *toolbarBorder;
@property (nonatomic, strong) NSColor *toolbarBtnBg;
@property (nonatomic, strong) NSColor *toolbarBtnBorder;
@property (nonatomic, strong) NSColor *toolbarBtnGlyph;
@property (nonatomic, strong) NSColor *toolbarBtnDisabledGlyph;

@property (nonatomic, strong) NSColor *tabSelectedBg;
@property (nonatomic, strong) NSColor *tabSelectedText;
@property (nonatomic, strong) NSColor *tabUnselectedBg;
@property (nonatomic, strong) NSColor *tabUnselectedText;
@property (nonatomic, strong) NSColor *tabBorder;

@property (nonatomic, strong) NSColor *headerBg;
@property (nonatomic, strong) NSColor *headerBorder;
@property (nonatomic, strong) NSColor *headerText;
@property (nonatomic, strong) NSColor *headerActiveText;

@property (nonatomic, strong) NSColor *rowEvenBg;
@property (nonatomic, strong) NSColor *rowOddBg;
@property (nonatomic, strong) NSColor *rowSelectedBg;
@property (nonatomic, strong) NSColor *primaryText;
@property (nonatomic, strong) NSColor *secondaryText;

@property (nonatomic, strong) NSColor *bottomBg;
@property (nonatomic, strong) NSColor *bottomCardBg;
@property (nonatomic, strong) NSColor *bottomCardBorder;
@property (nonatomic, strong) NSColor *bottomDivider;

@property (nonatomic, strong) NSColor *cpuSystemColor;
@property (nonatomic, strong) NSColor *cpuUserColor;
@property (nonatomic, strong) NSColor *memLowColor;
@property (nonatomic, strong) NSColor *memMidColor;
@property (nonatomic, strong) NSColor *memHighColor;

+ (BOOL)detectSystemDarkMode;
+ (void)invalidateThemeCache;
+ (void)setTestGlobalPrefsPath:(NSString *)path;
+ (instancetype)themeForDark:(BOOL)dark inactive:(BOOL)inactive;
@end

void PLDrawRowIcon(PLRowIconKind kind, NSRect rect, BOOL dark);

NSFont *PLTabularFont(CGFloat size, NSFontWeight weight);

@interface PLToolbarButton : NSControl
@property (nonatomic, assign) PLToolbarGlyph glyph;
@property (nonatomic, strong) PLTheme *theme;
@end

@interface PLTabBarControl : NSControl
@property (nonatomic, copy) NSArray<NSString *> *titles;
@property (nonatomic, assign) NSInteger selectedSegment;
@property (nonatomic, strong) PLTheme *theme;
@end

@interface PLToolbarView : NSView
@property (nonatomic, strong) PLTheme *theme;
@end

@interface PLTableHeaderCell : NSTableHeaderCell
@property (nonatomic, strong) PLTheme *theme;
@property (nonatomic, assign) BOOL sortActive;
@property (nonatomic, assign) BOOL sortAscending;
@end

@interface PLProcessNameCell : NSTextFieldCell
@property (nonatomic, assign) PLRowIconKind iconKind;
@property (nonatomic, assign) BOOL darkMode;
@end

@interface PLSummaryPanelView : NSView
@property (nonatomic, strong) PLTheme *theme;
@property (nonatomic, assign) PLTabIndex activeTab;
@property (nonatomic, strong) PLSystemSnapshot *snapshot;
- (void)pushSampleFromSnapshot:(PLSystemSnapshot *)snap;
@end

#endif /* PULSE_THEME_AND_VIEWS_H */
