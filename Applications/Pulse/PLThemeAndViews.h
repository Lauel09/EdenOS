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
    PLRowIconNone = 0,
    PLRowIconPulse = 1,
    PLRowIconApp = 2,
    PLRowIconSystemUI = 3,
    PLRowIconNetwork = 4,
};

@interface PLTheme : NSObject
@property (nonatomic, assign) BOOL dark;
@property (nonatomic, assign) BOOL inactive;
@property (nonatomic, strong) NSAppearance *appearance;

@property (nonatomic, strong) NSColor *toolbarTop;
@property (nonatomic, strong) NSColor *toolbarBottom;
@property (nonatomic, strong) NSColor *toolbarBorder;
@property (nonatomic, strong) NSColor *titleText;
@property (nonatomic, strong) NSColor *toolbarBtnBg;
@property (nonatomic, strong) NSColor *toolbarBtnBorder;
@property (nonatomic, strong) NSColor *toolbarBtnGlyph;
@property (nonatomic, strong) NSColor *toolbarBtnDisabledGlyph;

@property (nonatomic, strong) NSColor *tabSelectedBg;
@property (nonatomic, strong) NSColor *tabSelectedText;
@property (nonatomic, strong) NSColor *tabUnselectedTop;
@property (nonatomic, strong) NSColor *tabUnselectedBottom;
@property (nonatomic, strong) NSColor *tabUnselectedText;
@property (nonatomic, strong) NSColor *tabBorder;
@property (nonatomic, strong) NSColor *searchBg;

@property (nonatomic, strong) NSColor *headerTop;
@property (nonatomic, strong) NSColor *headerBottom;
@property (nonatomic, strong) NSColor *headerDivider;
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
@property (nonatomic, strong) NSColor *bottomRowRule;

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

NSFont *PLTabularFont(CGFloat size, NSFontWeight weight);
NSFont *PLSystemFont(CGFloat size, NSFontWeight weight);
NSString *PLFormatGroupedUInt64(uint64_t value);
void PLDrawRowIcon(PLRowIconKind kind, NSRect rect, BOOL dark);

@interface PLToolbarButton : NSControl
@property (nonatomic, assign) PLToolbarGlyph glyph;
@property (nonatomic, strong) PLTheme *theme;
@end

@interface PLTabBarControl : NSControl
@property (nonatomic, copy) NSArray<NSString *> *titles;
@property (nonatomic, assign) NSInteger selectedSegment;
@property (nonatomic, strong) PLTheme *theme;
@end

@interface PLSearchField : NSSearchField
@property (nonatomic, strong) PLTheme *theme;
@end

@interface PLTableHeaderView : NSTableHeaderView
@property (nonatomic, copy) NSMenu *(^contextMenuProvider)(NSEvent *event);
@end

@interface PLToolbarView : NSView
@property (nonatomic, strong) PLTheme *theme;
@end

@interface PLTableView : NSTableView
@property (nonatomic, strong) PLTheme *theme;
@end

@interface PLTableHeaderCell : NSTableHeaderCell
@property (nonatomic, strong) PLTheme *theme;
@property (nonatomic, assign) BOOL sortActive;
@property (nonatomic, assign) BOOL sortAscending;
@property (nonatomic, assign) BOOL rightAligned;
@property (nonatomic, assign) BOOL isLastColumn;
@end

@interface PLProcessNameCell : NSTextFieldCell
@property (nonatomic, assign) PLRowIconKind iconKind;
@property (nonatomic, assign) BOOL darkMode;
@end

@interface PLNumericCell : NSTextFieldCell
@property (nonatomic, assign) BOOL rightAligned;
@property (nonatomic, assign) BOOL isLastColumn;
@end

@interface PLSummaryPanelView : NSView
@property (nonatomic, strong) PLTheme *theme;
@property (nonatomic, assign) PLTabIndex activeTab;
@property (nonatomic, strong) PLSystemSnapshot *snapshot;
@property (nonatomic, copy) void (^onCPUHistoryClicked)(void);
- (void)pushSampleFromSnapshot:(PLSystemSnapshot *)snap;
@end

@interface PLCPUHistoryWindowController : NSObject <NSWindowDelegate>
@property (nonatomic, strong, readonly) NSWindow *window;
- (instancetype)initWithCoreCount:(NSUInteger)coreCount theme:(PLTheme *)theme;
- (void)pushSampleFromSnapshot:(PLSystemSnapshot *)snap;
- (void)applyTheme:(PLTheme *)theme;
- (void)showWindow;
@end

@interface PLInspectorWindowController : NSObject <NSWindowDelegate>
@property (nonatomic, strong, readonly) NSWindow *window;
@property (nonatomic, assign, readonly) pid_t pid;
@property (nonatomic, copy) void (^onInspectParentPID)(pid_t parentPID);
@property (nonatomic, copy) void (^onQuitProcess)(PLProcessInfo *proc);
@property (nonatomic, copy) void (^onWindowClosed)(pid_t pid);
- (instancetype)initWithProcess:(PLProcessInfo *)proc
                      parentName:(NSString *)parentName
                           theme:(PLTheme *)theme;
- (void)updateWithProcess:(PLProcessInfo *)proc parentName:(NSString *)parentName;
- (void)applyTheme:(PLTheme *)theme;
- (void)showWindow;
@end

#endif /* PULSE_THEME_AND_VIEWS_H */
