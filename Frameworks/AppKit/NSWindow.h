/* Copyright (c) 2006-2007 Christopher J. W. Lloyd
                 2010 Markus Hitter <mah@jump-ing.de>
                 2024 Zoe Knox <zoe@ravynsoft.com>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

// Reviewed for API completeness against 10.6.

#import <AppKit/NSResponder.h>
#import <AppKit/AppKitExport.h>
#import <AppKit/NSAppearance.h>
#import <AppKit/NSView.h>
#import <AppKit/NSDisplay.h>
#import <ApplicationServices/ApplicationServices.h>

@class NSView, NSViewController, NSEvent, NSColor, NSColorSpace, NSCursor, NSImage, NSScreen, NSText, NSTextView, CGWindow, NSPasteboard, NSSheetContext, NSUndoManager, NSButton, NSButtonCell, NSDrawer, NSDockTile, NSToolbar, NSWindowAnimationContext, NSTrackingArea, NSThemeFrame, NSWindowController, NSMenuItem, CARenderer, NSWindowTabGroup;

typedef NS_OPTIONS(NSUInteger, NSWindowStyleMask) {
    NSWindowStyleMaskBorderless = 0,
    NSWindowStyleMaskTitled = 1 << 0,
    NSWindowStyleMaskClosable = 1 << 1,
    NSWindowStyleMaskMiniaturizable = 1 << 2,
    NSWindowStyleMaskResizable = 1 << 3,
    NSWindowStyleMaskTexturedBackground = 1 << 8,
    NSWindowStyleMaskFullScreen = 1 << 14,
    NSWindowStyleMaskFullSizeContentView = 1 << 15,
};

enum {
    NSBorderlessWindowMask = NSWindowStyleMaskBorderless,
    NSTitledWindowMask = NSWindowStyleMaskTitled,
    NSClosableWindowMask = NSWindowStyleMaskClosable,
    NSMiniaturizableWindowMask = NSWindowStyleMaskMiniaturizable,
    NSResizableWindowMask = NSWindowStyleMaskResizable,
    NSTexturedBackgroundWindowMask = NSWindowStyleMaskTexturedBackground,
    NSFullScreenWindowMask = NSWindowStyleMaskFullScreen,
    NSFullSizeContentViewWindowMask = NSWindowStyleMaskFullSizeContentView,
};

typedef NS_ENUM(NSInteger, NSWindowTitleVisibility) {
    NSWindowTitleVisible = 0,
    NSWindowTitleHidden = 1,
};

typedef NS_ENUM(NSInteger, NSWindowToolbarStyle) {
    NSWindowToolbarStyleAutomatic = 0,
    NSWindowToolbarStyleExpanded = 1,
    NSWindowToolbarStylePreference = 2,
    NSWindowToolbarStyleUnified = 3,
    NSWindowToolbarStyleUnifiedCompact = 4,
};

#ifndef EDEN_NS_TITLEBAR_SEPARATOR_STYLE_DEFINED
#define EDEN_NS_TITLEBAR_SEPARATOR_STYLE_DEFINED
typedef NS_ENUM(NSInteger, NSTitlebarSeparatorStyle) {
    NSTitlebarSeparatorStyleAutomatic = 0,
    NSTitlebarSeparatorStyleNone = 1,
    NSTitlebarSeparatorStyleLine = 2,
    NSTitlebarSeparatorStyleShadow = 3,
};
#endif

typedef NS_ENUM(NSUInteger, NSBackingStoreType) {
    NSBackingStoreRetained = 0,
    NSBackingStoreNonretained = 1,
    NSBackingStoreBuffered = 2,
};

typedef NS_ENUM(NSUInteger, NSWindowButton) {
    NSWindowCloseButton,
    NSWindowMiniaturizeButton,
    NSWindowZoomButton,
    NSWindowToolbarButton,
    NSWindowDocumentIconButton,
};

enum {
    NSWindowNumberListAllApplications = 0x01,
    NSWindowNumberListAllSpaces = 0x10
};
typedef NSUInteger NSWindowNumberListOptions;

enum {
    NSWindowBackingLocationDefault = 0x00,
    NSWindowBackingLocationVideoMemory = 0x01,
    NSWindowBackingLocationMainMemory = 0x02
};
typedef NSUInteger NSWindowBackingLocation;

/* Real CGWindowLevel values (CGWindowLevelForKey(kCG*WindowLevelKey)), not the
 * CGWindowLevelKey enum indices: a key is not a window level.  AppKit clients
 * send these to SkyLight via SLSSetWindowLevel. */
enum {
    NSNormalWindowLevel = 0,
    NSFloatingWindowLevel = 3,
    NSSubmenuWindowLevel = 3,
    NSTornOffMenuWindowLevel = 3,
    NSMainMenuWindowLevel = 24,
    NSStatusWindowLevel = 25,
    NSModalPanelWindowLevel = 8,
    NSPopUpMenuWindowLevel = 101,
    NSScreenSaverWindowLevel = 1000,
};

enum {
    NSWindowCollectionBehaviorDefault = 0x00,
    NSWindowCollectionBehaviorCanJoinAllSpaces = 0x01,
    NSWindowCollectionBehaviorMoveToActiveSpace = 0x02,
    NSWindowCollectionBehaviorManaged = 0x04,
    NSWindowCollectionBehaviorTransient = 0x08,
    NSWindowCollectionBehaviorStationary = 0x10,
    NSWindowCollectionBehaviorParticipatesInCycle = 0x20,
    NSWindowCollectionBehaviorIgnoresCycle = 0x40
};
typedef NSUInteger NSWindowCollectionBehavior;

typedef NS_ENUM(NSInteger, NSWindowAnimationBehavior) {
    NSWindowAnimationBehaviorDefault = 0,
    NSWindowAnimationBehaviorNone = 2,
    NSWindowAnimationBehaviorDocumentWindow = 3,
    NSWindowAnimationBehaviorUtilityWindow = 4,
    NSWindowAnimationBehaviorAlertPanel = 5
};

enum {
    NSWindowSharingNone = 0x00,
    NSWindowSharingReadOnly = 0x01,
    NSWindowSharingReadWrite = 0x02
};
typedef NSUInteger NSWindowSharingType;

typedef NS_ENUM(NSUInteger, NSSelectionDirection) {
    NSDirectSelection = 0,
    NSSelectingNext,
    NSSelectingPrevious,
};

typedef NS_ENUM(NSInteger, NSWindowTabbingMode) {
    NSWindowTabbingModeAutomatic = 0,
    NSWindowTabbingModePreferred = 1,
    NSWindowTabbingModeDisallowed = 2
};

typedef NS_ENUM(NSInteger, NSWindowUserTabbingPreference) {
    NSWindowUserTabbingPreferenceManual = 0,
    NSWindowUserTabbingPreferenceAlways = 1,
    NSWindowUserTabbingPreferenceInFullScreen = 2
};

APPKIT_EXPORT NSString *const NSWindowDidBecomeKeyNotification;
APPKIT_EXPORT NSString *const NSWindowDidResignKeyNotification;
APPKIT_EXPORT NSString *const NSWindowDidBecomeMainNotification;
APPKIT_EXPORT NSString *const NSWindowDidResignMainNotification;
APPKIT_EXPORT NSString *const NSWindowWillMiniaturizeNotification;
APPKIT_EXPORT NSString *const NSWindowDidMiniaturizeNotification;
APPKIT_EXPORT NSString *const NSWindowDidDeminiaturizeNotification;
APPKIT_EXPORT NSString *const NSWindowWillMoveNotification;
APPKIT_EXPORT NSString *const NSWindowDidMoveNotification;
APPKIT_EXPORT NSString *const NSWindowDidResizeNotification;
APPKIT_EXPORT NSString *const NSWindowDidUpdateNotification;
APPKIT_EXPORT NSString *const NSWindowWillCloseNotification;
APPKIT_EXPORT NSString *const NSWindowWillStartLiveResizeNotification;
APPKIT_EXPORT NSString *const NSWindowDidEndLiveResizeNotification;
APPKIT_EXPORT NSString *const NSWindowDidChangeOcclusionStateNotification;
APPKIT_EXPORT NSString *const NSWindowDidChangeScreenNotification;
APPKIT_EXPORT NSString *const NSWindowDidChangeScreenProfileNotification;
APPKIT_EXPORT NSString *const NSWindowDidEnterFullScreenNotification;
APPKIT_EXPORT NSString *const NSWindowDidExitFullScreenNotification;
APPKIT_EXPORT NSString *const NSWindowWillEnterFullScreenNotification;
APPKIT_EXPORT NSString *const NSWindowWillExitFullScreenNotification;
APPKIT_EXPORT NSString *const NSWindowWillBeginSheetNotification;
APPKIT_EXPORT NSString *const NSWindowDidEndSheetNotification;

@interface NSWindow : NSResponder <NSAppearanceCustomization> {
    NSInteger _number;
    //CGLContextObj _cglContext;
    //CAWindowOpenGLContext *_caContext;
    NSDisplay *_display;
    O2Context *_context;

    NSMutableDictionary *_deviceDictionary;
    BOOL _isZoomed;
    BOOL _isMiniaturized;

    void *_ioSurface;
    unsigned int _slsWindowID;
    int _slsConnection;
    int _shellBackdropMaterial;
    int _shellBackdropAppearance;
    float _shellBackdropBlurRadiusPt;
    float _shellBackdropCornerRadiusPt;
    float _shellBackdropTintOpacity;
    NSString *bundleID;

    NSRect _frame;
    NSUInteger _styleMask;
    NSBackingStoreType _backingType;
    NSInteger _level;

    NSSize _minSize;
    NSSize _maxSize;
    NSSize _contentMinSize;
    NSSize _contentMaxSize;

    NSWindow *_parentWindow;
    NSMutableArray *_childWindows;

    NSString *_representedFilename;
    NSString *_title;
    NSString *_miniwindowTitle;
    NSImage *_miniwindowImage;

    NSThemeFrame *_backgroundView;
    NSMenu *_menu;
    NSView *_menuView;
    NSView *_contentView;
    NSColor *_backgroundColor;

    id _delegate;
    NSResponder *_firstResponder;

    NSTextView *_sharedFieldEditor;
    NSTextView *_currentFieldEditor;
    NSArray *_draggedTypes;

    NSMutableArray *_trackingAreas;

    NSSheetContext *_sheetContext;

    NSSize _resizeInfo;

    int _cursorRectsDisabled;
    int _flushDisabled;

    BOOL _isOpaque;
    BOOL _isVisible;
    BOOL _isDocumentEdited;
    BOOL _makeSureIsOnAScreen;

    BOOL _acceptsMouseMovedEvents;
    BOOL _excludedFromWindowsMenu;
    BOOL _isDeferred;
    BOOL _dynamicDepthLimit;
    BOOL _canStoreColor;
    BOOL _isOneShot;
    BOOL _useOptimizedDrawing;
    BOOL _releaseWhenClosed;
    BOOL _hidesOnDeactivate;
    BOOL _hiddenForDeactivate;
    BOOL _isActive;
    BOOL _viewsNeedDisplay;
    BOOL _flushNeeded;
    BOOL _isFlushWindowDisabled;
    BOOL _isAutodisplay;
    BOOL _canHide;
    BOOL _displaysWhenScreenProfileChanges;

    CGFloat _alphaValue;
    BOOL _hasShadow;
    BOOL _showsResizeIndicator;
    BOOL _showsToolbarButton;
    BOOL _ignoresMouseEvents;
    BOOL _isMovableByWindowBackground;
    BOOL _allowsToolTipsWhenApplicationIsInactive;
    BOOL _defaultButtonCellKeyEquivalentDisabled;
    BOOL _autorecalculatesKeyViewLoop;
    BOOL _hasBeenOnScreen;

    BOOL _isInLiveResize;
    BOOL _preservesContentDuringLiveResize;
    unsigned _orderSeq;
    NSSize _resizeIncrements;
    NSSize _contentResizeIncrements;

    NSString *_autosaveFrameName;

    NSMutableDictionary *_threadToContext;

    NSUndoManager *_undoManager;
    NSView *_initialFirstResponder;
    NSButtonCell *_defaultButtonCell;

    NSWindowController *_windowController;
    NSMutableArray *_drawers;
    NSToolbar *_toolbar;
    NSWindowAnimationContext *_animationContext;

    NSRect _savedFrame;
    NSPoint _mouseDownLocationInWindow;

    NSScreen *_preferredScreen;
    NSWindowCollectionBehavior _collectionBehavior;
    NSWindowAnimationBehavior _animationBehavior;
    NSColorSpace *_colorSpace;
}

+ (NSWindowDepth)defaultDepthLimit;

+ (NSRect)frameRectForContentRect:(NSRect)contentRect styleMask:(NSWindowStyleMask)styleMask;
+ (NSRect)contentRectForFrameRect:(NSRect)frameRect styleMask:(NSWindowStyleMask)styleMask;
+ (CGFloat)minFrameWidthWithTitle:(NSString *)title styleMask:(NSWindowStyleMask)styleMask;
+ (NSInteger)windowNumberAtPoint:(NSPoint)point belowWindowWithWindowNumber:(NSInteger)window;
+ (NSArray *)windowNumbersWithOptions:(NSWindowNumberListOptions)options;
+ (void)removeFrameUsingName:(NSString *)name;

+ (NSButton *)standardWindowButton:(NSWindowButton)button forStyleMask:(NSWindowStyleMask)styleMask;
+ (void)menuChanged:(NSMenu *)menu;

+ (instancetype)windowWithContentViewController:(NSViewController *)contentViewController;

- (id)initWithContentRect:(NSRect)contentRect styleMask:(NSWindowStyleMask)styleMask backing:(NSBackingStoreType)backing defer:(BOOL)defer;
- (id)initWithContentRect:(NSRect)contentRect styleMask:(NSWindowStyleMask)styleMask backing:(NSBackingStoreType)backing defer:(BOOL)defer screen:(NSScreen *)screen;
- (NSWindow *)initWithWindowRef:(void *)carbonRef;

- (NSGraphicsContext *)graphicsContext;
- (NSDictionary *)deviceDescription;
- (void *)windowRef;
- (BOOL)allowsConcurrentViewDrawing;
- (void)setAllowsConcurrentViewDrawing:(BOOL)allows;

- (NSView *)contentView;
- (NSViewController *)contentViewController;
- (void)setContentViewController:(NSViewController *)contentViewController;
- (id)delegate;

- (NSString *)title;
- (NSString *)representedFilename;
- (NSURL *)representedURL;

- (NSInteger)level;
- (NSRect)frame;
- (NSWindowStyleMask)styleMask;
- (NSBackingStoreType)backingType;
- (NSWindowBackingLocation)preferredBackingLocation;
- (void)setPreferredBackingLocation:(NSWindowBackingLocation)location;
- (NSWindowBackingLocation)backingLocation;

- (NSSize)minSize;
- (NSSize)maxSize;
- (NSSize)contentMinSize;
- (NSSize)contentMaxSize;

- (BOOL)isOneShot;
- (BOOL)isOpaque;
- (BOOL)hasDynamicDepthLimit;
- (BOOL)isReleasedWhenClosed;
- (BOOL)preventsApplicationTerminationWhenModal;
- (void)setPreventsApplicationTerminationWhenModal:(BOOL)prevents;
- (BOOL)hidesOnDeactivate;
- (BOOL)worksWhenModal;
- (BOOL)isSheet;
- (BOOL)acceptsMouseMovedEvents;
- (BOOL)isExcludedFromWindowsMenu;
- (BOOL)isAutodisplay;
- (BOOL)isFlushWindowDisabled;
- (NSString *)frameAutosaveName;
- (BOOL)hasShadow;
- (BOOL)ignoresMouseEvents;
- (NSSize)aspectRatio;
- (NSSize)contentAspectRatio;
- (BOOL)autorecalculatesKeyViewLoop;
- (BOOL)canHide;
- (BOOL)canStoreColor;
- (BOOL)showsResizeIndicator;
- (BOOL)showsToolbarButton;
- (BOOL)displaysWhenScreenProfileChanges;
- (BOOL)isMovableByWindowBackground;
- (BOOL)allowsToolTipsWhenApplicationIsInactive;

- (BOOL)autorecalculatesContentBorderThicknessForEdge:(NSRectEdge)edge;
- (CGFloat)contentBorderThicknessForEdge:(NSRectEdge)edge;

- (NSImage *)miniwindowImage;
- (NSString *)miniwindowTitle;
- (NSDockTile *)dockTile;
- (NSColor *)backgroundColor;
- (CGFloat)alphaValue;
- (NSWindowDepth)depthLimit;
- (NSSize)resizeIncrements;
- (NSSize)contentResizeIncrements;
- (BOOL)preservesContentDuringLiveResize;
- (NSToolbar *)toolbar;
- (NSView *)initialFirstResponder;

- (void)setDelegate:delegate;
- (void)setFrame:(NSRect)frame display:(BOOL)display;
- (void)setFrame:(NSRect)frame display:(BOOL)display animate:(BOOL)flag;
- (void)setContentSize:(NSSize)contentSize;
- (void)setFrameOrigin:(NSPoint)point;
- (void)setFrameTopLeftPoint:(NSPoint)point;
- (void)setStyleMask:(NSUInteger)styleMask;
- (void)setMinSize:(NSSize)size;
- (void)setMaxSize:(NSSize)size;
- (void)setContentMinSize:(NSSize)value;
- (void)setContentMaxSize:(NSSize)value;
- (void)setContentBorderThickness:(CGFloat)thickness forEdge:(NSRectEdge)edge;
- (void)setMovable:(BOOL)movable;

- (void)setBackingType:(NSBackingStoreType)value;
- (void)setDynamicDepthLimit:(BOOL)value;
- (void)setOneShot:(BOOL)flag;
- (void)setReleasedWhenClosed:(BOOL)flag;
- (void)setHidesOnDeactivate:(BOOL)flag;
- (void)setAcceptsMouseMovedEvents:(BOOL)flag;
- (void)setExcludedFromWindowsMenu:(BOOL)value;
- (void)setAutodisplay:(BOOL)value;
- (void)setAutorecalculatesContentBorderThickness:(BOOL)automatic forEdge:(NSRectEdge)edge;
- (void)setTitle:(NSString *)title;
- (void)setTitleWithRepresentedFilename:(NSString *)filename;
- (void)setContentView:(NSView *)view;

- (void)setInitialFirstResponder:(NSView *)view;
- (void)setMiniwindowImage:(NSImage *)image;
- (void)setMiniwindowTitle:(NSString *)title;
- (void)setBackgroundColor:(NSColor *)color;
- (void)setAlphaValue:(CGFloat)value;
- (void)setToolbar:(NSToolbar *)toolbar;
- (void)setDefaultButtonCell:(NSButtonCell *)cell;
- (void)setWindowController:(NSWindowController *)value;
- (void)setDocumentEdited:(BOOL)flag;
- (void)setContentAspectRatio:(NSSize)value;
- (void)setHasShadow:(BOOL)value;
- (void)setIgnoresMouseEvents:(BOOL)value;
- (void)setAspectRatio:(NSSize)value;
- (void)setAutorecalculatesKeyViewLoop:(BOOL)value;
- (void)setCanHide:(BOOL)value;
- (void)setCanBecomeVisibleWithoutLogin:(BOOL)flag;
- (void)setCollectionBehavior:(NSWindowCollectionBehavior)behavior;
- (void)setAnimationBehavior:(NSWindowAnimationBehavior)newAnimationBehavior;
- (void)setLevel:(NSInteger)value;
- (void)setOpaque:(BOOL)value;
- (void)setParentWindow:(NSWindow *)value;
- (void)setPreservesContentDuringLiveResize:(BOOL)value;
- (void)setRepresentedFilename:(NSString *)value;
- (void)setRepresentedURL:(NSURL *)newURL;
- (void)setResizeIncrements:(NSSize)value;
- (void)setShowsResizeIndicator:(BOOL)value;
- (void)setShowsToolbarButton:(BOOL)value;
- (void)setContentResizeIncrements:(NSSize)value;
- (void)setDepthLimit:(NSWindowDepth)value;
- (void)setDisplaysWhenScreenProfileChanges:(BOOL)value;
- (void)setMovableByWindowBackground:(BOOL)value;
- (void)setAllowsToolTipsWhenApplicationIsInactive:(BOOL)value;

- (BOOL)setFrameUsingName:(NSString *)name;
- (BOOL)setFrameUsingName:(NSString *)name force:(BOOL)force;
- (BOOL)setFrameAutosaveName:(NSString *)name;
- (void)saveFrameUsingName:(NSString *)name;
- (void)setFrameFromString:(NSString *)value;
- (NSString *)stringWithSavedFrame;

- (NSUInteger)resizeFlags;
- (CGFloat)userSpaceScaleFactor;
- (CGFloat)backingScaleFactor;
- (NSRect)convertRectToBacking:(NSRect)rect;
- (NSRect)convertRectFromBacking:(NSRect)rect;
- (NSRect)backingAlignedRect:(NSRect)rect options:(NSAlignmentOptions)options;
- (NSSize)convertSizeToBacking:(NSSize)size;
- (NSSize)convertSizeFromBacking:(NSSize)size;
- (NSPoint)convertPointToBacking:(NSPoint)point;
- (NSPoint)convertPointFromBacking:(NSPoint)point;
- (NSResponder *)firstResponder;

- (NSButton *)standardWindowButton:(NSWindowButton)value;
- (NSButtonCell *)defaultButtonCell;
- (NSWindow *)attachedSheet;
- (NSWindow *)sheetParent;
- (NSArray *)sheets;
- (void)beginSheet:(NSWindow *)sheetWindow completionHandler:(void (^)(NSInteger returnCode))handler;
- (void)beginCriticalSheet:(NSWindow *)sheetWindow completionHandler:(void (^)(NSInteger returnCode))handler;
- (void)endSheet:(NSWindow *)sheetWindow;
- (void)endSheet:(NSWindow *)sheetWindow returnCode:(NSInteger)returnCode;

+ (BOOL)allowsAutomaticWindowTabbing;
+ (void)setAllowsAutomaticWindowTabbing:(BOOL)flag;
+ (NSWindowUserTabbingPreference)userTabbingPreference;
- (NSWindowTabbingMode)tabbingMode;
- (void)setTabbingMode:(NSWindowTabbingMode)mode;
- (NSString *)tabbingIdentifier;
- (void)setTabbingIdentifier:(NSString *)identifier;
- (NSWindowTabGroup *)tabGroup;
- (NSArray *)tabbedWindows;
- (void)addTabbedWindow:(NSWindow *)window ordered:(NSWindowOrderingMode)ordered;
- (void)selectNextTab:(id)sender;
- (void)selectPreviousTab:(id)sender;
- (void)moveTabToNewWindow:(id)sender;
- (void)mergeAllWindows:(id)sender;
- (void)toggleTabBar:(id)sender;
- (void)toggleTabOverview:(id)sender;

- (id)windowController;
- (NSArray *)drawers;

- (NSInteger)windowNumber;
- (NSInteger)gState;
- (NSScreen *)screen;
- (NSScreen *)deepestScreen;
- (NSColorSpace *)colorSpace;
- (void)setColorSpace:(NSColorSpace *)newColorSpace;
- (BOOL)isOnActiveSpace;
- (NSWindowSharingType)sharingType;
- (void)setSharingType:(NSWindowSharingType)type;

- (BOOL)isDocumentEdited;
- (BOOL)isZoomed;
- (BOOL)isVisible;
- (BOOL)isKeyWindow;
- (BOOL)isMainWindow;
- (BOOL)isMiniaturized;
- (BOOL)isMovable;
- (BOOL)inLiveResize;
- (BOOL)canBecomeKeyWindow;
- (BOOL)canBecomeMainWindow;
- (BOOL)canBecomeVisibleWithoutLogin;
- (NSWindowCollectionBehavior)collectionBehavior;
- (NSWindowAnimationBehavior)animationBehavior;

- (NSPoint)convertBaseToScreen:(NSPoint)point;
- (NSPoint)convertScreenToBase:(NSPoint)point;
- (NSPoint)convertPointToScreen:(NSPoint)point;
- (NSPoint)convertPointFromScreen:(NSPoint)point;
- (NSRect)convertRectToScreen:(NSRect)rect;
- (NSRect)convertRectFromScreen:(NSRect)rect;

- (NSRect)frameRectForContentRect:(NSRect)rect;
- (NSRect)contentRectForFrameRect:(NSRect)rect;
- (NSRect)contentLayoutRect;
- (NSRect)constrainFrameRect:(NSRect)rect toScreen:(NSScreen *)screen;

- (NSWindow *)parentWindow;
- (NSArray *)childWindows;
- (void)addChildWindow:(NSWindow *)child ordered:(NSWindowOrderingMode)ordered;
- (void)removeChildWindow:(NSWindow *)child;

- (BOOL)makeFirstResponder:(NSResponder *)responder;

- (void)makeKeyWindow;
- (void)makeMainWindow;

- (void)becomeKeyWindow;
- (void)resignKeyWindow;
- (void)becomeMainWindow;
- (void)resignMainWindow;

- (NSTimeInterval)animationResizeTime:(NSRect)frame;

- (void)selectNextKeyView:sender;
- (void)selectPreviousKeyView:sender;
- (void)selectKeyViewFollowingView:(NSView *)view;
- (void)selectKeyViewPrecedingView:(NSView *)view;
- (void)recalculateKeyViewLoop;
- (NSSelectionDirection)keyViewSelectionDirection;

- (void)disableKeyEquivalentForDefaultButtonCell;
- (void)enableKeyEquivalentForDefaultButtonCell;

- (NSText *)fieldEditor:(BOOL)create forObject:object;
- (void)endEditingFor:object;

- (void)disableScreenUpdatesUntilFlush;
- (void)useOptimizedDrawing:(BOOL)flag;
- (BOOL)viewsNeedDisplay;
- (void)setViewsNeedDisplay:(BOOL)flag;
- (void)disableFlushWindow;
- (void)enableFlushWindow;
- (void)flushWindow;
- (void)flushWindowIfNeeded;
- (void)layoutIfNeeded;
- (void)displayIfNeeded;
- (void)display;

- (void)invalidateShadow;

- (void)cacheImageInRect:(NSRect)rect;
- (void)restoreCachedImage;
- (void)discardCachedImage;

- (BOOL)areCursorRectsEnabled;
- (void)disableCursorRects;
- (void)enableCursorRects;
- (void)discardCursorRects;
- (void)resetCursorRects;
- (void)invalidateCursorRectsForView:(NSView *)view;

- (void)close;
- (void)center;
- (void)orderWindow:(NSWindowOrderingMode)place relativeTo:(NSInteger)relativeTo;
- (void)orderFrontRegardless;

- (NSPoint)mouseLocationOutsideOfEventStream;

- (NSEvent *)currentEvent;
- (NSEvent *)nextEventMatchingMask:(NSUInteger)mask;
- (NSEvent *)nextEventMatchingMask:(NSUInteger)mask untilDate:(NSDate *)untilDate inMode:(NSString *)mode dequeue:(BOOL)dequeue;
- (void)discardEventsMatchingMask:(NSUInteger)mask beforeEvent:(NSEvent *)event;

- (void)sendEvent:(NSEvent *)event;
- (void)postEvent:(NSEvent *)event atStart:(BOOL)atStart;

- (BOOL)tryToPerform:(SEL)selector with:object;
- (void)keyDown:(NSEvent *)event;

- (NSPoint)cascadeTopLeftFromPoint:(NSPoint)topLeftPoint;

- (NSData *)dataWithEPSInsideRect:(NSRect)rect;
- (NSData *)dataWithPDFInsideRect:(NSRect)rect;

- (void)registerForDraggedTypes:(NSArray *)types;
- (void)unregisterDraggedTypes;

- (void)dragImage:(NSImage *)image at:(NSPoint)location offset:(NSSize)offset event:(NSEvent *)event pasteboard:(NSPasteboard *)pasteboard source:source slideBack:(BOOL)slideBack;

- (id)validRequestorForSendType:(NSString *)sendType returnType:(NSString *)returnType;

- (void)update;

- (void)makeKeyAndOrderFront:sender;
- (void)orderFront:sender;
- (void)orderBack:sender;
- (void)orderOut:sender;

- (void)performClose:sender;
- (void)performMiniaturize:sender;
- (void)performZoom:sender;

- (void)zoom:sender;
- (void)miniaturize:sender;
- (void)deminiaturize:sender;
- (void)print:sender;

- (void)toggleToolbarShown:sender;
- (void)runToolbarCustomizationPalette:sender;

@end

@interface NSObject (NSWindow_delegate)

- (void)windowWillBeginSheet:(NSNotification *)note;
- (void)windowDidEndSheet:(NSNotification *)note;
- (NSRect)window:(NSWindow *)window willPositionSheet:(NSWindow *)sheet usingRect:(NSRect)rect;

- (void)windowDidChangeScreen:(NSNotification *)note;
- (void)windowDidChangeScreenProfile:(NSNotification *)note;
- (void)windowDidExpose:(NSNotification *)note;
- (BOOL)windowShouldZoom:(NSWindow *)sender toFrame:(NSRect)frame;

- (id)windowWillReturnFieldEditor:(NSWindow *)sender toObject:object;

- (NSRect)windowWillUseStandardFrame:(NSWindow *)sender defaultFrame:(NSRect)frame;

- (NSUndoManager *)windowWillReturnUndoManager:(NSWindow *)window;
- (void)windowDidBecomeKey:(NSNotification *)note;
- (void)windowDidResignKey:(NSNotification *)note;
- (void)windowDidBecomeMain:(NSNotification *)note;
- (void)windowDidResignMain:(NSNotification *)note;
- (void)windowWillMiniaturize:(NSNotification *)note;
- (void)windowDidMiniaturize:(NSNotification *)note;
- (void)windowDidDeminiaturize:(NSNotification *)note;
- (void)windowWillMove:(NSNotification *)note;
- (void)windowDidMove:(NSNotification *)note;
- (NSSize)windowWillResize:(NSWindow *)sender toSize:(NSSize)size;
- (void)windowDidResize:(NSNotification *)note;
- (void)windowDidUpdate:(NSNotification *)note;
- (BOOL)windowShouldClose:sender;
- (void)windowWillClose:(NSNotification *)note;
- (void)window:(NSWindow *)window willEncodeRestorableState:(NSCoder *)state;
- (void)window:(NSWindow *)window didDecodeRestorableState:(NSCoder *)state;

@end

@protocol NSWindowRestoration <NSObject>
+ (void)restoreWindowWithIdentifier:(NSString *)identifier
                              state:(NSCoder *)state
                  completionHandler:(void (^)(NSWindow *window, NSError *error))completionHandler;
@end

@interface NSWindow (NSUserInterfaceRestoration)
- (BOOL)isRestorable;
- (void)setRestorable:(BOOL)flag;
- (Class)restorationClass;
- (void)setRestorationClass:(Class)restorationClass;
- (void)disableSnapshotRestoration;
- (void)enableSnapshotRestoration;
@end

//private
APPKIT_EXPORT NSString *const NSWindowWillAnimateNotification;
APPKIT_EXPORT NSString *const NSWindowAnimatingNotification;
APPKIT_EXPORT NSString *const NSWindowDidAnimateNotification;
