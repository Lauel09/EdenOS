/*
 * Copyright (c) 2006-2007 Christopher J. W. Lloyd <cjwl@objc.net>
 *               2009 Markus Hitter <mah@jump-ing.de>
 * Copyright (C) 2024 Zoe Knox <zoe@ravynsoft.com>
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to
 * deal in the Software without restriction, including without limitation the
 * rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
 * sell copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
 * IN THE SOFTWARE.
 */

#include <fcntl.h>
#include <errno.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/param.h>
#include <sys/types.h>
#include <sys/mman.h>
#include <eden/HarmonyMetrics.h>

#import <CoreGraphics/CGDirectDisplay.h>
#import <Onyx2D/O2Surface.h>
#import <Onyx2D/O2GraphicsState.h>
#import <AppKit/NSWindow.h>
#import <AppKit/NSWindow-Private.h>
#import <AppKit/NSWindowTabGroup.h>
#import <AppKit/NSThemeFrame.h>
#import <AppKit/NSSheetContext.h>
#import <AppKit/NSApplication.h>
#import <AppKit/NSScreen.h>
#import <AppKit/NSEvent.h>
#import <AppKit/NSEvent_CoreGraphics.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSColorSpace.h>
#import <ApplicationServices/ApplicationServices.h>
#import <AppKit/NSGraphics.h>
#import <AppKit/NSGraphicsContext.h>
#import <AppKit/NSMenu.h>
#import <AppKit/NSMenuItem.h>
#import <AppKit/NSPanel.h>
#import <AppKit/NSPopover.h>
#import <AppKit/NSView.h>
#import <AppKit/NSViewController.h>
#import <AppKit/NSView+AutoLayout.h>
#import <AppKit/NSStringDrawing.h>
#import <AppKit/NSImage.h>
#import <objc/runtime.h>

extern uint64_t _edenWindowAppearanceSignature(NSWindow *window);
#import <AppKit/NSDraggingManager.h>
#import <AppKit/NSCursor.h>
#import <AppKit/NSTextView.h>
#import <AppKit/NSTrackingArea.h>
#import <AppKit/NSToolbar.h>
#import <AppKit/NSWindowAnimationContext.h>
#import <AppKit/NSToolTipWindow.h>
#import <AppKit/NSDisplay.h>
#import <AppKit/NSRaise.h>
#import <AppKit/NSControl.h>
#import <AppKit/NSOpenGLView.h>
#import <AppKit/NSDocument.h>
#import <AppKit/NSDockTile.h>
#import <AppKit/NSPasteboard.h>
#import <AppKit/NSBitmapImageRep.h>
#import <AppKit/NSVisualEffectView.h>
#import <AppKit/NSAppearance.h>
#import <AppKit/NSButton.h>
#import <objc/runtime.h>
#import <CoreUI/HarmonyTheme.h>
#import <SkyLight/SkyLight.h>
#import <IOSurface/IOSurfaceRef.h>
#import <Onyx2D/O2Context_builtin.h>
#import <AppKit/NSDrawer.h>
#import <AppKit/NSWindowController.h>
#include <eden/HarmonyMetrics.h>
#include <math.h>
#include <eden/WindowShadowPolicy.h>

@interface NSPopover (EdenFocusTracking)
+ (void)_edenNoteFocusedWindow:(NSWindow *)window;
@end

@interface NSView (EdenCursorRectHit)
-(NSCursor *)_edenCursorForWindowPoint:(NSPoint)windowPoint;
@end

@interface NSWindow (P1Live72SizeLimits)
- (void)_effectiveMinSize:(NSSize *)outMin maxSize:(NSSize *)outMax;
- (void)_pushSizeLimitsToSkyLight;
@end

@interface NSVisualEffectView (EdenWindowSync)
- (BOOL)_isEffectivelyActive;
- (void)_resolveSkyLightMaterial:(int32_t *)outMaterial
                      appearance:(int32_t *)outAppearance
                      blurRadius:(float *)outBlur
                    cornerRadius:(float *)outCorner
                     tintOpacity:(float *)outTint;
@end

NSString * const NSWindowDidBecomeKeyNotification=@"NSWindowDidBecomeKeyNotification";
NSString * const NSWindowDidResignKeyNotification=@"NSWindowDidResignKeyNotification";
NSString * const NSWindowDidBecomeMainNotification=@"NSWindowDidBecomeMainNotification";
NSString * const NSWindowDidResignMainNotification=@"NSWindowDidResignMainNotification";
NSString * const NSWindowWillMiniaturizeNotification=@"NSWindowWillMiniaturizeNotification";
NSString * const NSWindowDidMiniaturizeNotification=@"NSWindowDidMiniaturizeNotification";
NSString * const NSWindowDidDeminiaturizeNotification=@"NSWindowDidDeminiaturizeNotification";
NSString * const NSWindowDidMoveNotification=@"NSWindowDidMoveNotification";
NSString * const NSWindowDidResizeNotification=@"NSWindowDidResizeNotification";
NSString * const NSWindowDidUpdateNotification=@"NSWindowDidUpdateNotification";
NSString * const NSWindowWillCloseNotification=@"NSWindowWillCloseNotification";
NSString * const NSWindowWillMoveNotification=@"NSWindowWillMoveNotification";
NSString * const NSWindowWillStartLiveResizeNotification=@"NSWindowWillStartLiveResizeNotification";
NSString * const NSWindowDidEndLiveResizeNotification=@"NSWindowDidEndLiveResizeNotification";
NSString * const NSWindowDidChangeOcclusionStateNotification = @"NSWindowDidChangeOcclusionStateNotification";
NSString * const NSWindowDidChangeScreenNotification = @"NSWindowDidChangeScreenNotification";
NSString * const NSWindowDidChangeScreenProfileNotification = @"NSWindowDidChangeScreenProfileNotification";
NSString * const NSWindowDidEnterFullScreenNotification = @"NSWindowDidEnterFullScreenNotification";
NSString * const NSWindowDidExitFullScreenNotification = @"NSWindowDidExitFullScreenNotification";
NSString * const NSWindowWillEnterFullScreenNotification = @"NSWindowWillEnterFullScreenNotification";
NSString * const NSWindowWillExitFullScreenNotification = @"NSWindowWillExitFullScreenNotification";
NSString * const NSWindowWillBeginSheetNotification = @"NSWindowWillBeginSheetNotification";
NSString * const NSWindowDidEndSheetNotification = @"NSWindowDidEndSheetNotification";

NSString * const NSWindowWillAnimateNotification=@"NSWindowWillAnimateNotification";
NSString * const NSWindowAnimatingNotification=@"NSWindowAnimatingNotification";
NSString * const NSWindowDidAnimateNotification=@"NSWindowDidAnimateNotification";

static BOOL sEdenAllowsAutomaticWindowTabbing = YES;
static char kEdenSheetParentKey;
static char kEdenSheetCompletionKey;
static char kEdenSheetListKey;
static char kEdenSheetUnderlyingContextsKey;
static char kEdenTabbingModeKey;
static char kEdenTabbingIdentifierKey;
static char kEdenWindowPreferredBackingLocationKey;
static char kEdenWindowRepresentedURLKey;
static char kEdenWindowPreventsTerminationKey;
static char kEdenWindowDockTileKey;
static char kEdenWindowMovableKey;
static char kEdenWindowCanBecomeVisibleWithoutLoginKey;
static char kEdenWindowDepthLimitKey;
static char kEdenWindowBorderThicknessKey;
static char kEdenWindowAutoBorderThicknessKey;
static char kEdenWindowSharingTypeKey;
static char kEdenWindowConcurrentDrawingKey;
static char kEdenWindowCachedImageKey;
static char kEdenWindowPropertiesKey;
static char kEdenWindowParentFrameKey;
static char kEdenWindowAppearanceKey;
extern NSWindowTabGroup *_edenWindowGetTabGroup(NSWindow *window);
extern void _edenWindowSetTabGroup(NSWindow *window, NSWindowTabGroup *group);

// All measurements in logical points. Keep in sync with HarmonyMetrics.h and SkyLightServer.
extern const float WSWindowTitleHeight;
const float WSWindowTitleHeight = HM_CSD_TITLEBAR_HEIGHT_PT;
extern const float WSWindowEdgePad;
const float WSWindowEdgePad = 2;

@interface NSToolbar (NSToolbar_privateForWindow)
- (void)_setWindow:(NSWindow *)window;
- (NSView *)_view;
-(CGFloat)visibleHeight;
-(void)layoutFrameSizeWithWidth:(CGFloat)width;
-(void)_autovalidateVisibleItems;
@end

static BOOL EdenContentLayoutUsesFullFrame(NSUInteger styleMask) {
    return (styleMask & (NSWindowStyleMaskFullSizeContentView | NSWindowStyleMaskFullScreen)) != 0;
}

@interface NSWindow ()

- (NSRect) zoomedFrame;
- (void)_updatePlatformShadow;

@end

@interface NSApplication(private)
-(void)_setMainWindow:(NSWindow *)window;
-(void)_setKeyWindow:(NSWindow *)window;
@end

@interface _NSKeyViewPosition : NSObject {
    NSView *_view;
    NSRect  _rect;
}

+(NSArray *)sortedKeyViewPositionsWithView:(NSView *)view;

-(id)initWithView:(NSView *)view;

-(NSView *)view;

-(NSComparisonResult)compareKeyViewPosition:(_NSKeyViewPosition *)other;

@end

@implementation _NSKeyViewPosition

+(void)addKeyViewPositionsWithView:(NSView *)view toArray:(NSMutableArray *)array {
    [array addObject:[[[_NSKeyViewPosition alloc] initWithView:view] autorelease]];

    for(NSView *child in [view subviews])
        [self addKeyViewPositionsWithView:child toArray:array];
}

+(NSArray *)sortedKeyViewPositionsWithView:(NSView *)view {
    NSMutableArray *result=[NSMutableArray array];

    [self addKeyViewPositionsWithView:view toArray:result];
    [result sortUsingSelector:@selector(compareKeyViewPosition:)];

    return result;
}

-(id)initWithView:(NSView *)view {
    _view=view;
    _rect=[[_view superview] convertRect:[_view frame] toView:nil];
    return self;
}

-(NSView *)view {
    return _view;
}

-(NSComparisonResult)compareKeyViewPosition:(_NSKeyViewPosition *)other {

    // Sort by larger Y (cartesian coordinates)
    if(NSMaxY(_rect)<NSMaxY(other->_rect))
        return NSOrderedDescending;
    else {
        // Then sort by smaller X
        if(NSMinX(_rect)<NSMinX(other->_rect))
            return NSOrderedAscending;
        else
            return NSOrderedDescending;
    }
}

@end

@interface O2Context (EdenStagingSurface)
-(O2Surface *)surface;
@end

@interface NSView (EdenFullDisplay)
-(BOOL)_needsFullDisplay;
@end

@interface NSThemeFrame (EdenTitlebarRect)
-(NSRect)_titleBarRect;
@end

@interface NSApplication (EdenWakeUp)
-(int)_wakeUp;
@end

static char kWindowContentViewControllerKey;

@interface NSApplication (EdenOcclusionState)
- (void)_edenPostOcclusionStateIfChanged;
@end

@interface NSApplication (EdenWindowPrivate)
- (void)_removeWindow:(NSWindow *)window;
@end

@interface NSView (EdenWindowAppearancePrivate)
- (void)_propagateEffectiveAppearanceChange;
@end

@interface NSWindow (EdenDoubleBufferTimer)
- (void)_releaseBackSurfaceForIdleOrHide;
@end

@interface _EdenWindowDoubleBufferState : NSObject {
@public
    NSWindow *owner; /* unretained; cleared in _resetDoubleBufferState / dealloc */
    IOSurfaceRef backSurface;
    NSTimer *idleTimer;
    BOOL serverLiveResizing;
    BOOL hasPendingDirty;
    NSRect pendingDirtyLogical;
    BOOL backNeedsFullCopy;
    BOOL hasPrevDirtyPx;
    int32_t prevX0;
    int32_t prevY0;
    int32_t prevX1;
    int32_t prevY1;
}
- (void)cancelIdleTimer;
- (void)scheduleIdleReleaseForWindow:(NSWindow *)win;
- (void)releaseBackSurface;
@end

@implementation _EdenWindowDoubleBufferState
- (instancetype)init {
    self = [super init];
    if (self != nil) {
        owner = nil;
        backSurface = NULL;
        idleTimer = nil;
        serverLiveResizing = NO;
        hasPendingDirty = NO;
        pendingDirtyLogical = NSZeroRect;
        backNeedsFullCopy = YES;
        hasPrevDirtyPx = NO;
    }
    return self;
}
- (void)cancelIdleTimer {
    if (idleTimer != nil) {
        [idleTimer invalidate];
        [idleTimer release];
        idleTimer = nil;
    }
}
- (void)_idleTimerFired:(NSTimer *)timer {
    (void)timer;
    [self cancelIdleTimer];
    NSWindow *w = owner;
    if (w != nil) {
        [w _releaseBackSurfaceForIdleOrHide];
    }
}
- (void)scheduleIdleReleaseForWindow:(NSWindow *)win {
    owner = win;
    NSDate *fireDate = [NSDate dateWithTimeIntervalSinceNow:2.0];
    if (idleTimer != nil && [idleTimer isValid]) {
        [idleTimer setFireDate:fireDate];
        return;
    }
    [self cancelIdleTimer];
    idleTimer = [[NSTimer timerWithTimeInterval:2.0
                                         target:self
                                       selector:@selector(_idleTimerFired:)
                                       userInfo:nil
                                        repeats:NO] retain];
    NSRunLoop *rl = [NSRunLoop mainRunLoop];
    if (rl == nil)
        rl = [NSRunLoop currentRunLoop];
    if (rl != nil) {
        [rl addTimer:idleTimer forMode:NSDefaultRunLoopMode];
        [rl addTimer:idleTimer forMode:NSRunLoopCommonModes];
    }
}
- (void)releaseBackSurface {
    [self cancelIdleTimer];
    if (backSurface != NULL) {
        CFRelease(backSurface);
        backSurface = NULL;
    }
    backNeedsFullCopy = YES;
    hasPrevDirtyPx = NO;
    hasPendingDirty = NO;
    pendingDirtyLogical = NSZeroRect;
}
- (void)dealloc {
    owner = nil;
    [self releaseBackSurface];
    [super dealloc];
}
@end

@implementation NSWindow

+(instancetype)windowWithContentViewController:(NSViewController *)contentViewController {
   NSRect rect = NSMakeRect(120, 120, 480, 320);
   NSView *v = [contentViewController view];
   if(v != nil && [v frame].size.width > 0 && [v frame].size.height > 0)
    rect.size = [v frame].size;
   NSWindow *win = [[[self alloc] initWithContentRect:rect
                                            styleMask:(NSTitledWindowMask|NSClosableWindowMask|NSMiniaturizableWindowMask|NSResizableWindowMask)
                                              backing:NSBackingStoreBuffered
                                                defer:NO] autorelease];
   [win setContentViewController:contentViewController];
   if([contentViewController title] != nil)
    [win setTitle:[contentViewController title]];
   return win;
}

+(NSWindowDepth)defaultDepthLimit {
   return NSWindowDepthTwentyfourBitRGB;
}

+(NSRect)frameRectForContentRect:(NSRect)contentRect styleMask:(NSWindowStyleMask)styleMask {
   if (EdenContentLayoutUsesFullFrame(styleMask)) {
      return contentRect;
   }
   return CGOutsetRectForNativeWindowBorder(contentRect,styleMask);
}

+(NSRect)contentRectForFrameRect:(NSRect)frameRect styleMask:(NSWindowStyleMask)styleMask {
   if (EdenContentLayoutUsesFullFrame(styleMask)) {
      return frameRect;
   }
   return CGInsetRectForNativeWindowBorder(frameRect,styleMask);
}

+ (CGFloat)minFrameWidthWithTitle:(NSString *)title styleMask:(NSWindowStyleMask)styleMask {
   CGFloat width=0.0;
   if(styleMask & NSTitledWindowMask)
    width+=70.0;
   if(styleMask & (NSClosableWindowMask|NSMiniaturizableWindowMask))
    width+=20.0;
   if([title length]>0)
    width+=ceil([title sizeWithAttributes:nil].width)+16.0;
   return width;
}

+ (NSInteger)windowNumberAtPoint:(NSPoint)point belowWindowWithWindowNumber:(NSInteger)window {
   NSArray *ordered=[NSApp orderedWindows];
   BOOL found=(window==0);
   for(NSWindow *check in ordered){
    if(!found){
     if([check windowNumber]==window)
      found=YES;
     continue;
    }
    if(![check isVisible])
     continue;
    if(NSPointInRect(point,[check frame]))
     return [check windowNumber];
   }
   return 0;
}

+ (NSArray *)windowNumbersWithOptions:(NSWindowNumberListOptions)options {
   (void)options;
   NSMutableArray *result=[NSMutableArray array];
   for(NSWindow *check in [NSApp orderedWindows]){
    if(![check isVisible])
     continue;
    [result addObject:[NSNumber numberWithInteger:[check windowNumber]]];
   }
   return result;
}

+ (void)removeFrameUsingName:(NSString *)name {
   if(name==nil)
    return;
   NSUserDefaults *defaults=[NSUserDefaults standardUserDefaults];
   if([NSScreen screens]!=nil){
    for(NSScreen *screen in [NSScreen screens]){
     NSString *key=[NSString stringWithFormat:@"NSWindow frame %@ %@",name,NSStringFromRect([screen frame])];
     [defaults removeObjectForKey:key];
    }
   } else {
    [defaults removeObjectForKey:[NSString stringWithFormat:@"NSWindow frame %@",name]];
   }
}

static char kEdenStandardWindowButtonsKey;

+(NSButton *)standardWindowButton:(NSWindowButton)button forStyleMask:(NSWindowStyleMask)styleMask {
   NSButton *btn = [[[NSButton alloc] initWithFrame:NSMakeRect(0, 0, 16, 16)] autorelease];
   [btn setBordered:NO];
   [btn setTitle:@""];
   [btn setButtonType:NSMomentaryChangeButton];
   switch (button) {
      case NSWindowCloseButton:
         [btn setAction:@selector(performClose:)];
         [btn setEnabled:((styleMask & NSClosableWindowMask) != 0)];
         break;
      case NSWindowMiniaturizeButton:
         [btn setAction:@selector(performMiniaturize:)];
         [btn setEnabled:((styleMask & NSMiniaturizableWindowMask) != 0)];
         break;
      case NSWindowZoomButton:
         [btn setAction:@selector(performZoom:)];
         [btn setEnabled:((styleMask & NSResizableWindowMask) != 0)];
         break;
      default:
         return nil;
   }
   return btn;
}

+ (void)menuChanged:(NSMenu *)menu {
   (void)menu;
   for(NSWindow *window in [NSApp windows])
    [window setViewsNeedDisplay:YES];
}

-(void)encodeWithCoder:(NSCoder *)coder {
   if([super respondsToSelector:@selector(encodeWithCoder:)])
    [super encodeWithCoder:coder];
   if(coder==nil || ![coder allowsKeyedCoding])
    return;
   [coder encodeRect:_frame forKey:@"NSFrame"];
   [coder encodeInteger:(NSInteger)_styleMask forKey:@"NSStyleMask"];
   [coder encodeInteger:(NSInteger)_backingType forKey:@"NSBackingStoreType"];
   [coder encodeInteger:_level forKey:@"NSLevel"];
   [coder encodeBool:_isVisible forKey:@"NSVisible"];
   [coder encodeBool:_isMiniaturized forKey:@"NSMiniaturized"];
   [coder encodeBool:_releaseWhenClosed forKey:@"NSReleasedWhenClosed"];
   [coder encodeBool:_isOpaque forKey:@"NSOpaque"];
   [coder encodeBool:_hasShadow forKey:@"NSHasShadow"];
   [coder encodeDouble:_alphaValue forKey:@"NSAlphaValue"];
   [coder encodeDouble:_minSize.width forKey:@"NSMinWidth"];
   [coder encodeDouble:_minSize.height forKey:@"NSMinHeight"];
   [coder encodeDouble:_maxSize.width forKey:@"NSMaxWidth"];
   [coder encodeDouble:_maxSize.height forKey:@"NSMaxHeight"];
   if(_title!=nil)
    [coder encodeObject:_title forKey:@"NSTitle"];
   if(_representedFilename!=nil)
    [coder encodeObject:_representedFilename forKey:@"NSRepresentedFilename"];
   if(_autosaveFrameName!=nil)
    [coder encodeObject:_autosaveFrameName forKey:@"NSFrameAutosaveName"];
   if(_contentView!=nil)
    [coder encodeObject:_contentView forKey:@"NSContentView"];
}

+(Class)frameViewClassForStyleMask:(NSWindowStyleMask)styleMask {
   return [NSThemeFrame class];
}

-(id)init {
    return [self initWithContentRect:NSMakeRect(100,100,100,100) styleMask:NSTitledWindowMask backing:NSBackingStoreBuffered defer:NO];
}

-(id)initWithCoder:(NSCoder *)coder {
  [NSException raise:NSInvalidArgumentException format:@"-[%@ %s] is not implemented for coder %@",[self class],sel_getName(_cmd),coder];
   return self;
}

void _appkit_window_logical_to_skylight_origin(NSRect logicalFrame, double physScreenH, double backingScale, float *outSlX, float *outSlY);
__attribute__((visibility("default"))) void
_appkit_window_logical_to_skylight_origin(NSRect logicalFrame, double physScreenH,
                                          double backingScale, float *outSlX,
                                          float *outSlY) {
    double s = (backingScale >= 1.0 && backingScale <= 4.0) ? backingScale : 1.0;
    float slX = (float)(logicalFrame.origin.x * s);
    float slY = (float)(physScreenH - (logicalFrame.origin.y + logicalFrame.size.height) * s);
    if (outSlX)
        *outSlX = slX;
    if (outSlY)
        *outSlY = slY;
}

void _appkit_skylight_origin_to_logical_origin(double slX, double slY, NSSize logicalSize, double physScreenH, double backingScale, NSPoint *outOrigin);
__attribute__((visibility("default"))) void
_appkit_skylight_origin_to_logical_origin(double slX, double slY,
                                          NSSize logicalSize, double physScreenH,
                                          double backingScale, NSPoint *outOrigin) {
    double s = (backingScale >= 1.0 && backingScale <= 4.0) ? backingScale : 1.0;
    double logX = slX / s;
    double logY = (physScreenH - slY) / s - logicalSize.height;
    if (outOrigin) {
        outOrigin->x = (CGFloat)logX;
        outOrigin->y = (CGFloat)logY;
    }
}

CGRect _appkit_window_logical_to_skylight_local_rect(NSSize logicalSize, double backingScale);
__attribute__((visibility("default"))) CGRect
_appkit_window_logical_to_skylight_local_rect(NSSize logicalSize, double backingScale) {
    double s = (backingScale >= 1.0 && backingScale <= 4.0) ? backingScale : 1.0;
    double w = ceil(logicalSize.width * s);
    double h = ceil(logicalSize.height * s);
    if (w < 1.0)
        w = 1.0;
    if (h < 1.0)
        h = 1.0;
    return CGRectMake(0.0, 0.0, w, h);
}

-(CGFloat)_slsScreenHeight {
    CGDirectDisplayID did = SLMainDisplayID();
    size_t h = (did != 0) ? SLDisplayPixelsHigh(did) : 0;
    if(h == 0) {
        NSScreen *s = [NSScreen mainScreen];
        if(s != nil) {
            CGFloat sScale = [s backingScaleFactor];
            if(sScale < 1.0)
                sScale = 1.0;
            h = (size_t)llround([s frame].size.height * sScale);
        }
    }
    return (h > 0) ? (CGFloat)h : 800.0;
}

-(id)initWithContentRect:(NSRect)contentRect styleMask:(NSWindowStyleMask)styleMask backing:(NSBackingStoreType)backing defer:(BOOL)defer screen:(NSScreen *)screen {
    static NSInteger sNextWindowNumber = 0;
    NSRect backgroundFrame;
    NSRect contentViewFrame;

    _styleMask=styleMask;
    _hasShadow=sl_window_default_has_shadow([self isKindOfClass:[NSPanel class]] ? 1 : 0,
                                            (uint32_t)styleMask) ? YES : NO;
    _preferredScreen = [screen retain];
    _frame=[self frameRectForContentRect:contentRect];
    if((_styleMask & NSAppKitPrivateWindow) == 0)
        _frame=[self constrainFrameRect: _frame toScreen: [NSScreen mainScreen]];
    _level=NSNormalWindowLevel;
    _alphaValue=1.0;
    _isOpaque=YES;
    _shellBackdropMaterial = 0;
    _shellBackdropAppearance = 0;
    _shellBackdropBlurRadiusPt = 0.0f;
    _shellBackdropCornerRadiusPt = 0.0f;
    _shellBackdropTintOpacity = -1.0f;

    _slsConnection = SLSMainConnectionID();
    _slsWindowID = 0;
    _ioSurface = NULL;
    if(_slsConnection != 0) {
        CGFloat screenH = [self _slsScreenHeight];
        double scale = (double)[self backingScaleFactor];
        float slX = 0.0f;
        float slY = 0.0f;
        _appkit_window_logical_to_skylight_origin(_frame, (double)screenH, scale, &slX, &slY);
        CGRect localR = _appkit_window_logical_to_skylight_local_rect(_frame.size, scale);
        CGSRegionRef rgn = NULL;
        if(SLSNewRegionWithRect(&localR, &rgn) == kSLSErrorSuccess && rgn != NULL) {
            CGSWindowID wid = 0;
            if(SLSNewWindow(_slsConnection, 2, slX, slY, rgn, &wid) == kSLSErrorSuccess && wid != 0)
                _slsWindowID = wid;
            SLSReleaseRegion(rgn);
        }
        [self _updatePlatformShadow];
    }
    _number = (_slsWindowID != 0) ? (int)_slsWindowID : ++sNextWindowNumber;
    if (_slsWindowID != 0)
        [self _pushSizeLimitsToSkyLight];

   backgroundFrame.origin=NSMakePoint(0,0);
   backgroundFrame.size=_frame.size;
   contentViewFrame=[self contentRectForFrameRect:backgroundFrame];

   _savedFrame = _frame;

   _backingType=backing;
   _minSize=NSMakeSize(0,0);
    // "The default maximum size of a window is {FLT_MAX, FLT_MAX}"
   _maxSize=NSMakeSize(FLT_MAX,FLT_MAX);

   _title=@"";
   _miniwindowTitle=@"";

   _menu=nil;

   _backgroundView=[[[[self class] frameViewClassForStyleMask:styleMask] alloc] initWithFrame:backgroundFrame];
   [_backgroundView setAutoresizesSubviews:YES];
   [_backgroundView setAutoresizingMask:NSViewWidthSizable|NSViewHeightSizable];
   [_backgroundView _setWindow:self];
   [_backgroundView setNextResponder:self];

   _contentView=[[NSView alloc] initWithFrame:contentViewFrame];
   [_contentView setAutoresizesSubviews:YES];
   [_contentView setAutoresizingMask:NSViewWidthSizable|NSViewHeightSizable];

   _backgroundColor=[[NSColor windowBackgroundColor] copy];

   _delegate=nil;
   _firstResponder=self;
   _sharedFieldEditor=nil;
   _currentFieldEditor=nil;
   _draggedTypes=nil;

   _trackingAreas=nil;
   _allowsToolTipsWhenApplicationIsInactive=NO;

   _sheetContext=nil;

   _isVisible=NO;
   _isDocumentEdited=NO;

   _makeSureIsOnAScreen=YES;

   _acceptsMouseMovedEvents=NO;
   _excludedFromWindowsMenu=NO;
   _isDeferred=defer;
   _isOneShot=NO;
   _useOptimizedDrawing=NO;
   _releaseWhenClosed=YES;
   _hidesOnDeactivate=NO;
   _viewsNeedDisplay=YES;
   _flushNeeded=YES;

   _isInLiveResize=NO;

   _resizeIncrements=NSMakeSize(1,1);
   _contentResizeIncrements=NSMakeSize(1,1);

   _autosaveFrameName=nil;

   _threadToContext=[[NSMutableDictionary alloc] init];

   [_backgroundView addSubview:_contentView];
   [_backgroundView setNeedsDisplay:YES];
    if (!(_styleMask & NSAppKitPrivateWindow)) {
        [[NSApplication sharedApplication] _addWindow:self];
    }

    _deviceDictionary = [NSMutableDictionary new];
    //_cglContext = NULL;
    //_caContext = NULL;
    _display = [NSDisplay currentDisplay];
    _isZoomed = NO;
    _isMiniaturized = NO;

    bundleID = [[[NSBundle mainBundle] bundleIdentifier] retain];
    if(bundleID == nil)
        bundleID = [[NSString stringWithFormat:@"unix.%u", getpid()] retain];

    _context = [self cgContext];
    [[NSDraggingManager draggingManager] registerWindow:self dragTypes:nil];
    return self;
}

// FIX, relocate contentRect
-(id)initWithContentRect:(NSRect)contentRect styleMask:(NSWindowStyleMask)styleMask backing:(NSBackingStoreType)backing defer:(BOOL)defer {
   return [self initWithContentRect:contentRect styleMask:styleMask backing:backing defer:defer screen:nil];
}

-(NSWindow *)initWithWindowRef:(void *)carbonRef {
   if(carbonRef==NULL)
    return [self initWithContentRect:NSMakeRect(0,0,100,100) styleMask:NSTitledWindowMask backing:NSBackingStoreBuffered defer:NO];
   return nil;
}

-(void)dealloc {
    [[NSDraggingManager draggingManager] unregisterWindow:self];
    NSArray *sheetList = objc_getAssociatedObject(self, &kEdenSheetListKey);
    for (NSWindow *sheet in sheetList) {
        if (objc_getAssociatedObject(sheet, &kEdenSheetParentKey) == self)
            objc_setAssociatedObject(sheet, &kEdenSheetParentKey, nil,
                                     OBJC_ASSOCIATION_ASSIGN);
    }
    [[NSNotificationCenter defaultCenter] removeObserver:self];
    if(_context) {
        [_context release];
        _context = nil;
    }
    if(_slsConnection != 0 && _slsWindowID != 0) {
        SLSOrderWindow(_slsConnection, _slsWindowID, kCGSOrderOut, 0);
        SLSReleaseWindow(_slsConnection, _slsWindowID);
        _slsWindowID = 0;
    }
    if(_ioSurface != NULL) {
        CFRelease((IOSurfaceRef)_ioSurface);
        _ioSurface = NULL;
    }
    [self _resetDoubleBufferState];
    [bundleID release]; bundleID = nil;
    [_deviceDictionary release];
    [_childWindows release];
    [_title release];
    [_miniwindowTitle release];
    [_miniwindowImage release];
    [_contentView _edenTeardownLayoutEngine];
    [_backgroundView _edenTeardownLayoutEngine];
    [_backgroundView _setWindow:nil];
    [_backgroundView release];
    [_menu release];
    [_contentView release];
    [_backgroundColor release];
    [_sharedFieldEditor release];
    [_draggedTypes release];
    [_trackingAreas release];
    [_autosaveFrameName release];
    [_threadToContext release];
    [_undoManager release];
    [_colorSpace release];
    _colorSpace = nil;
    [_preferredScreen release];
    _preferredScreen = nil;
    [NSApp _removeWindow:self];

    [super dealloc];
}

-(IOSurfaceRef)_createBackingIOSurfaceForWidth:(int)w height:(int)h {
    int32_t iw = (w > 0) ? w : 1;
    int32_t ih = (h > 0) ? h : 1;
    int32_t bpe = 4;
    int32_t bpr = iw * bpe;
    int32_t pfmt = 0x42475241; /* 'BGRA' */

    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 5, &kCFTypeDictionaryKeyCallBacks,
        &kCFTypeDictionaryValueCallBacks);
    if(dict == NULL)
        return NULL;
    CFNumberRef nw = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &iw);
    CFNumberRef nh = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &ih);
    CFNumberRef nbpe = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &bpe);
    CFNumberRef nbpr = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &bpr);
    CFNumberRef npfmt = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &pfmt);
    CFDictionarySetValue(dict, kIOSurfaceWidth, nw);
    CFDictionarySetValue(dict, kIOSurfaceHeight, nh);
    CFDictionarySetValue(dict, kIOSurfaceBytesPerElement, nbpe);
    CFDictionarySetValue(dict, kIOSurfaceBytesPerRow, nbpr);
    CFDictionarySetValue(dict, kIOSurfacePixelFormat, npfmt);
    IOSurfaceRef surf = IOSurfaceCreate(dict);
    CFRelease(nw); CFRelease(nh); CFRelease(nbpe); CFRelease(nbpr); CFRelease(npfmt);
    CFRelease(dict);
    return surf;
}

static char kEdenWindowBackingScaleKey;

-(CGFloat)backingScaleFactor {
    NSNumber *override = objc_getAssociatedObject(self, &kEdenWindowBackingScaleKey);
    if (override != nil) {
        CGFloat s = (CGFloat)[override doubleValue];
        if (s >= 1.0) return s;
    }
    NSScreen *scr = [self screen];
    if (scr == nil) scr = [NSScreen mainScreen];
    CGFloat s = (scr != nil) ? [scr backingScaleFactor] : 1.0;
    return (s >= 1.0) ? s : 1.0;
}

-(void)_setBackingScaleFactor:(CGFloat)scale {
    if (scale <= 0.0) {
        objc_setAssociatedObject(self, &kEdenWindowBackingScaleKey, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    } else {
        if (scale < 1.0) scale = 1.0;
        if (scale > 4.0) scale = 4.0;
        objc_setAssociatedObject(self, &kEdenWindowBackingScaleKey, [NSNumber numberWithDouble:(double)scale], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    }
    [self _pushSizeLimitsToSkyLight];
    [self invalidateContextsWithNewSize:_frame.size forceRebuild:YES];
    if (_contentView != nil && [_contentView respondsToSelector:@selector(viewDidChangeBackingProperties)]) {
        [_contentView performSelector:@selector(viewDidChangeBackingProperties)];
    }
    [_backgroundView setNeedsDisplay:YES];
}

extern NSRect _appkit_align_rect_with_options(NSRect rect, NSAlignmentOptions options);

-(NSRect)convertRectToBacking:(NSRect)rect {
    CGFloat s = [self backingScaleFactor];
    return NSMakeRect(rect.origin.x * s, rect.origin.y * s,
                      rect.size.width * s, rect.size.height * s);
}

-(NSRect)convertRectFromBacking:(NSRect)rect {
    CGFloat s = [self backingScaleFactor];
    return NSMakeRect(rect.origin.x / s, rect.origin.y / s,
                      rect.size.width / s, rect.size.height / s);
}

-(NSRect)backingAlignedRect:(NSRect)rect options:(NSAlignmentOptions)options {
    NSRect backing = [self convertRectToBacking:rect];
    NSRect aligned = _appkit_align_rect_with_options(backing, options);
    return [self convertRectFromBacking:aligned];
}

-(NSPoint)convertPointToBacking:(NSPoint)point {
    CGFloat s = [self backingScaleFactor];
    return NSMakePoint(point.x * s, point.y * s);
}

-(NSPoint)convertPointFromBacking:(NSPoint)point {
    CGFloat s = [self backingScaleFactor];
    return NSMakePoint(point.x / s, point.y / s);
}

-(NSSize)convertSizeToBacking:(NSSize)size {
    CGFloat s = [self backingScaleFactor];
    return NSMakeSize(size.width * s, size.height * s);
}

-(NSSize)convertSizeFromBacking:(NSSize)size {
    CGFloat s = [self backingScaleFactor];
    return NSMakeSize(size.width / s, size.height / s);
}

static char kEdenWindowIOSurfaceAttachedKey;
static char kEdenWindowHasGLContentKey;
static char kEdenWindowDoubleBufferKey;

__attribute__((visibility("default")))
BOOL _appkit_window_copy_staging_rect(const void *srcBytes, size_t srcWidth, size_t srcHeight, size_t srcBytesPerRow, void *dstBytes, size_t dstWidth, size_t dstHeight, size_t dstBytesPerRow, int32_t x0, int32_t y0, int32_t x1, int32_t y1);
BOOL _appkit_window_copy_staging_rect(const void *srcBytes, size_t srcWidth, size_t srcHeight,
                                      size_t srcBytesPerRow, void *dstBytes, size_t dstWidth,
                                      size_t dstHeight, size_t dstBytesPerRow, int32_t x0,
                                      int32_t y0, int32_t x1, int32_t y1) {
    if (srcBytes == NULL || dstBytes == NULL || srcWidth == 0 || srcHeight == 0 ||
        dstWidth == 0 || dstHeight == 0)
        return NO;
    size_t maxW = srcWidth < dstWidth ? srcWidth : dstWidth;
    size_t maxH = srcHeight < dstHeight ? srcHeight : dstHeight;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > (int32_t)maxW) x1 = (int32_t)maxW;
    if (y1 > (int32_t)maxH) y1 = (int32_t)maxH;
    if (x1 <= x0 || y1 <= y0)
        return YES;
    size_t startColBytes = (size_t)x0 * 4u;
    size_t rowBytes = (size_t)(x1 - x0) * 4u;
    if (srcBytesPerRow < startColBytes + rowBytes || dstBytesPerRow < startColBytes + rowBytes)
        return NO;
    const uint8_t *src = (const uint8_t *)srcBytes + startColBytes;
    uint8_t *dst = (uint8_t *)dstBytes + startColBytes;
    for (int32_t y = y0; y < y1; y++) {
        memcpy(dst + (size_t)y * dstBytesPerRow, src + (size_t)y * srcBytesPerRow, rowBytes);
    }
    return YES;
}

__attribute__((visibility("default")))
BOOL _appkit_window_copy_staging_pixels(const void *srcBytes, size_t srcWidth, size_t srcHeight, size_t srcBytesPerRow, void *dstBytes, size_t dstWidth, size_t dstHeight, size_t dstBytesPerRow);
BOOL _appkit_window_copy_staging_pixels(const void *srcBytes, size_t srcWidth, size_t srcHeight,
                                        size_t srcBytesPerRow, void *dstBytes, size_t dstWidth,
                                        size_t dstHeight, size_t dstBytesPerRow) {
    size_t copyW = srcWidth < dstWidth ? srcWidth : dstWidth;
    size_t copyH = srcHeight < dstHeight ? srcHeight : dstHeight;
    return _appkit_window_copy_staging_rect(srcBytes, srcWidth, srcHeight, srcBytesPerRow,
                                            dstBytes, dstWidth, dstHeight, dstBytesPerRow,
                                            0, 0, (int32_t)copyW, (int32_t)copyH);
}

__attribute__((visibility("default")))
BOOL _appkit_window_dirty_rect_to_skylight_px(NSRect dirtyLogical, NSSize winSize, double scale, size_t surfW, size_t surfH, int32_t *outX0, int32_t *outY0, int32_t *outX1, int32_t *outY1);
BOOL _appkit_window_dirty_rect_to_skylight_px(NSRect dirtyLogical, NSSize winSize, double scale,
                                              size_t surfW, size_t surfH, int32_t *outX0,
                                              int32_t *outY0, int32_t *outX1, int32_t *outY1) {
    if (surfW == 0 || surfH == 0 || winSize.width <= 0.0 || winSize.height <= 0.0)
        return NO;
    double s = (scale >= 1.0 && scale <= 4.0) ? scale : 1.0;
    double lx0 = (double)dirtyLogical.origin.x;
    double ly0 = (double)dirtyLogical.origin.y;
    double lx1 = lx0 + (double)dirtyLogical.size.width;
    double ly1 = ly0 + (double)dirtyLogical.size.height;
    if (lx1 <= lx0 || ly1 <= ly0)
        return NO;
    double topPt = (double)winSize.height - ly1;
    double botPt = (double)winSize.height - ly0;
    int32_t px0 = (int32_t)floor(lx0 * s);
    int32_t px1 = (int32_t)ceil(lx1 * s);
    int32_t py0 = (int32_t)floor(topPt * s);
    int32_t py1 = (int32_t)ceil(botPt * s);
    if (px0 < 0) px0 = 0;
    if (py0 < 0) py0 = 0;
    if (px1 > (int32_t)surfW) px1 = (int32_t)surfW;
    if (py1 > (int32_t)surfH) py1 = (int32_t)surfH;
    if (px1 <= px0 || py1 <= py0)
        return NO;
    if (outX0) *outX0 = px0;
    if (outY0) *outY0 = py0;
    if (outX1) *outX1 = px1;
    if (outY1) *outY1 = py1;
    return YES;
}

-(_EdenWindowDoubleBufferState *)_doubleBufferState {
    _EdenWindowDoubleBufferState *st =
        objc_getAssociatedObject(self, &kEdenWindowDoubleBufferKey);
    if (st == nil) {
        st = [[[_EdenWindowDoubleBufferState alloc] init] autorelease];
        objc_setAssociatedObject(self, &kEdenWindowDoubleBufferKey, st,
                                 OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    }
    return st;
}

-(void)_resetDoubleBufferState {
    _EdenWindowDoubleBufferState *st =
        objc_getAssociatedObject(self, &kEdenWindowDoubleBufferKey);
    if (st != nil) {
        st->owner = nil;
        [st releaseBackSurface];
        objc_setAssociatedObject(self, &kEdenWindowDoubleBufferKey, nil,
                                 OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    }
}

-(void)_releaseBackSurfaceForIdleOrHide {
    _EdenWindowDoubleBufferState *st =
        objc_getAssociatedObject(self, &kEdenWindowDoubleBufferKey);
    if (st == nil)
        return;
    [st cancelIdleTimer];
    BOOL hadBack = (st->backSurface != NULL);
    if (st->backSurface != NULL) {
        CFRelease(st->backSurface);
        st->backSurface = NULL;
    }
    st->backNeedsFullCopy = YES;
    st->hasPrevDirtyPx = NO;
    if (hadBack && _slsConnection != 0 && _slsWindowID != 0) {
        SLSDropWindowCachedSurface(_slsConnection, _slsWindowID);
    }
}

-(BOOL)_isBackingCGContext:(CGContextRef)ctx {
    return (ctx != NULL && _context != nil && (CGContextRef)_context == ctx);
}

-(BOOL)_isIOSurfaceAttached {
    NSNumber *n = objc_getAssociatedObject(self, &kEdenWindowIOSurfaceAttachedKey);
    return n != nil && [n boolValue];
}

-(void)_setIOSurfaceAttached:(BOOL)attached {
    objc_setAssociatedObject(self, &kEdenWindowIOSurfaceAttachedKey,
                             attached ? @YES : nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

-(BOOL)_hasGLContent {
    NSNumber *n = objc_getAssociatedObject(self, &kEdenWindowHasGLContentKey);
    return n != nil && [n boolValue];
}

-(void)_setHasGLContent:(BOOL)hasGL {
    objc_setAssociatedObject(self, &kEdenWindowHasGLContentKey,
                             hasGL ? @YES : nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

-(void)_attachIOSurfaceIfNeeded {
    if (_ioSurface == NULL || _slsConnection == 0 || _slsWindowID == 0)
        return;
    if (![self _isIOSurfaceAttached]) {
        SLSSetWindowSurface(_slsConnection, _slsWindowID, (IOSurfaceRef)_ioSurface);
        [self _setIOSurfaceAttached:YES];
    }
}

extern void CGNativeBorderFrameWidthsForStyle(unsigned styleMask, CGFloat *top, CGFloat *left,
                                              CGFloat *bottom, CGFloat *right);

-(BOOL)_presentStagingSurfaceToIOSurfaceReturningDirtyRect:(CGRect *)outDirtyRect
                                                  swapped:(BOOL *)outSwapped {
    if (outSwapped != NULL)
        *outSwapped = NO;
    if (_context == nil || _ioSurface == NULL)
        return NO;
    O2Surface *staging = nil;
    if ([_context respondsToSelector:@selector(surface)])
        staging = [_context surface];
    if (staging == nil) {
        [self _attachIOSurfaceIfNeeded];
        return NO;
    }

    _EdenWindowDoubleBufferState *st = [self _doubleBufferState];
    IOSurfaceRef frontSurf = (IOSurfaceRef)_ioSurface;
    size_t dstW = IOSurfaceGetWidth(frontSurf);
    size_t dstH = IOSurfaceGetHeight(frontSurf);
    BOOL hasGL = [self _hasGLContent];

    int32_t curX0 = 0, curY0 = 0, curX1 = (int32_t)dstW, curY1 = (int32_t)dstH;
    if (!hasGL && !st->backNeedsFullCopy && st->hasPendingDirty) {
        if (!_appkit_window_dirty_rect_to_skylight_px(st->pendingDirtyLogical, _frame.size,
                                                      (double)[self backingScaleFactor],
                                                      dstW, dstH, &curX0, &curY0, &curX1, &curY1)) {
            st->hasPendingDirty = NO;
            st->pendingDirtyLogical = NSZeroRect;
            return NO;
        }
    }
    st->hasPendingDirty = NO;
    st->pendingDirtyLogical = NSZeroRect;

    BOOL liveResizing = (_isInLiveResize || st->serverLiveResizing);
    if (liveResizing && st->backSurface != NULL) {
        [self _releaseBackSurfaceForIdleOrHide];
    }
    BOOL canDoubleBuffer = (!hasGL && !liveResizing && !_isMiniaturized &&
                            [self _isIOSurfaceAttached] &&
                            _slsConnection != 0 && _slsWindowID != 0 && _isVisible);
    IOSurfaceRef targetSurf = frontSurf;
    BOOL swapped = NO;
    int32_t copyX0 = curX0, copyY0 = curY0, copyX1 = curX1, copyY1 = curY1;

    if (canDoubleBuffer) {
        if (st->backSurface == NULL ||
            IOSurfaceGetWidth(st->backSurface) != dstW ||
            IOSurfaceGetHeight(st->backSurface) != dstH) {
            if (st->backSurface != NULL) {
                CFRelease(st->backSurface);
                st->backSurface = NULL;
            }
            st->backSurface = [self _createBackingIOSurfaceForWidth:(int)dstW height:(int)dstH];
            st->backNeedsFullCopy = YES;
        }
        if (st->backSurface != NULL) {
            targetSurf = st->backSurface;
            swapped = YES;
            if (st->backNeedsFullCopy || !st->hasPrevDirtyPx) {
                copyX0 = 0;
                copyY0 = 0;
                copyX1 = (int32_t)dstW;
                copyY1 = (int32_t)dstH;
            } else {
                if (st->prevX0 < copyX0) copyX0 = st->prevX0;
                if (st->prevY0 < copyY0) copyY0 = st->prevY0;
                if (st->prevX1 > copyX1) copyX1 = st->prevX1;
                if (st->prevY1 > copyY1) copyY1 = st->prevY1;
            }
        }
    } else if (!hasGL && st->backNeedsFullCopy) {
        copyX0 = 0;
        copyY0 = 0;
        copyX1 = (int32_t)dstW;
        copyY1 = (int32_t)dstH;
    }

    CFRetain(targetSurf);
    if (swapped) {
        /* Wait briefly if SkyLightServer is still compositing the previous
         * front buffer so continuous drawing never overwrites an in-flight
         * frame. Capped at ~20 ms so an external use-count cannot deadlock. */
        for (int waitIter = 0; waitIter < 40 && IOSurfaceIsInUse(targetSurf); waitIter++) {
            usleep(500);
        }
    }
    O2SurfaceLock(staging);
    void *srcBytes = O2SurfaceGetPixelBytes(staging);
    size_t srcW = O2SurfaceGetWidth(staging);
    size_t srcH = O2SurfaceGetHeight(staging);
    size_t srcBpr = O2SurfaceGetBytesPerRow(staging);
    if (srcBytes != NULL && srcW > 0 && srcH > 0 &&
        IOSurfaceLock(targetSurf, 0, NULL) == KERN_SUCCESS) {
        void *dstBytes = IOSurfaceGetBaseAddress(targetSurf);
        size_t tW = IOSurfaceGetWidth(targetSurf);
        size_t tH = IOSurfaceGetHeight(targetSurf);
        size_t tBpr = IOSurfaceGetBytesPerRow(targetSurf);
        if (hasGL) {
            CGFloat top = 0, left = 0, bottom = 0, right = 0;
            CGNativeBorderFrameWidthsForStyle(_styleMask, &top, &left, &bottom, &right);
            double scale = (double)[self backingScaleFactor];
            if (scale < 1.0) scale = 1.0;
            if (scale > 4.0) scale = 4.0;
            size_t titleRows = (size_t)llround((double)top * scale);
            size_t copyH = titleRows < tH ? titleRows : tH;
            if (copyH > 0) {
                _appkit_window_copy_staging_rect(srcBytes, srcW, srcH, srcBpr,
                                                 dstBytes, tW, copyH, tBpr,
                                                 0, 0, (int32_t)tW, (int32_t)copyH);
            }
        } else {
            _appkit_window_copy_staging_rect(srcBytes, srcW, srcH, srcBpr,
                                             dstBytes, tW, tH, tBpr,
                                             copyX0, copyY0, copyX1, copyY1);
        }
        IOSurfaceUnlock(targetSurf, 0, NULL);
    }
    O2SurfaceUnlock(staging);
    CFRelease(targetSurf);

    if (swapped) {
        st->backSurface = frontSurf;
        _ioSurface = targetSurf;
        st->backNeedsFullCopy = NO;
        st->hasPrevDirtyPx = YES;
        st->prevX0 = curX0;
        st->prevY0 = curY0;
        st->prevX1 = curX1;
        st->prevY1 = curY1;
        [st scheduleIdleReleaseForWindow:self];
        if (outSwapped != NULL)
            *outSwapped = YES;
    } else {
        /* Any non-swapping present writes only the front surface, so the
         * back surface is now behind and must take a full copy on next swap. */
        st->backNeedsFullCopy = YES;
        st->hasPrevDirtyPx = NO;
        [self _attachIOSurfaceIfNeeded];
    }

    if (outDirtyRect != NULL) {
        *outDirtyRect = CGRectMake((CGFloat)curX0, (CGFloat)curY0,
                                   (CGFloat)(curX1 - curX0), (CGFloat)(curY1 - curY0));
    }
    return YES;
}

-(void)_presentStagingSurfaceToIOSurface {
    (void)[self _presentStagingSurfaceToIOSurfaceReturningDirtyRect:NULL swapped:NULL];
}

-(void)_invalidateTitlebar {
    if (_backgroundView == nil)
        return;
    if ([_backgroundView respondsToSelector:@selector(_titleBarRect)]) {
        NSRect titleRect = [(id)_backgroundView _titleBarRect];
        if (titleRect.size.width > 0 && titleRect.size.height > 0) {
            [_backgroundView setNeedsDisplayInRect:titleRect];
            return;
        }
    }
    if ((_styleMask & NSTitledWindowMask) != 0) {
        NSRect bounds = [_backgroundView bounds];
        CGFloat tbH = 38.0;
        if (tbH > bounds.size.height)
            tbH = bounds.size.height;
        NSRect titleRect = NSMakeRect(bounds.origin.x, NSMaxY(bounds) - tbH,
                                      bounds.size.width, tbH);
        [_backgroundView setNeedsDisplayInRect:titleRect];
    }
}

-(O2Context *) createCGContextIfNeeded
{
    if(_context == nil) {
        CGFloat scale = [self backingScaleFactor];
        if (scale < 1.0) scale = 1.0;
        int w = (int)ceil(_frame.size.width * scale);
        int h = (int)ceil(_frame.size.height * scale);
        if(w < 1) w = 1;
        if(h < 1) h = 1;

        if(_ioSurface != NULL) {
            CFRelease((IOSurfaceRef)_ioSurface);
            _ioSurface = NULL;
        }
        [self _resetDoubleBufferState];
        [self _setIOSurfaceAttached:NO];
        [self _setHasGLContent:NO];
        IOSurfaceRef ioSurf = [self _createBackingIOSurfaceForWidth:w height:h];
        if(ioSurf != NULL) {
            _ioSurface = ioSurf;
            if(IOSurfaceLock(ioSurf, 0, NULL) == KERN_SUCCESS) {
                void *base = IOSurfaceGetBaseAddress(ioSurf);
                size_t bpr = IOSurfaceGetBytesPerRow(ioSurf);
                if(base != NULL)
                    memset(base, 0, bpr * (size_t)h);
                IOSurfaceUnlock(ioSurf, 0, NULL);
            }
        }

        O2ColorSpaceRef colorSpace = O2ColorSpaceCreateDeviceRGB();
        O2Surface *surface = [[O2Surface alloc] initWithBytes:NULL
                width:w height:h
                bitsPerComponent:8 bytesPerRow:(size_t)w * 4 colorSpace:colorSpace
                bitmapInfo:kO2BitmapByteOrder32Little|kCGImageAlphaPremultipliedFirst];
        _context = [[O2Context_builtin alloc] initWithSurface:surface flipped:NO];
        [surface release];
        O2ColorSpaceRelease(colorSpace);

        NSGraphicsContext *gc = [NSGraphicsContext graphicsContextWithGraphicsPort:_context flipped:NO];
        [NSGraphicsContext setCurrentContext:gc];
        NSValue *key = [NSValue valueWithPointer:[NSThread currentThread]];
        [_threadToContext setObject:gc forKey:key];
    }
    return _context;
}

-(CGContextRef)cgContext {
    return [self createCGContextIfNeeded];
}

-(void)setStyleMask:(NSUInteger)mask {
    _styleMask = mask;
    [self _updatePlatformShadow];
    [_backgroundView resizeSubviewsWithOldSize:[_backgroundView frame].size];
    [_backgroundView setNeedsDisplay:YES]; // FIXME: verify this is done
    [self _updateVisualEffectBackdrop];
}

-(void)postNotificationName:(NSString *)name {
   [[NSNotificationCenter defaultCenter] postNotificationName:name
     object:self];
}

/* FIXME: I have no idea why this is using a different store for the context
 * than is used in NSGraphicsContext.m. _threadToContext only seems to be
 * used here. Leave it for now but also set the other one, because NSThemeFrame
 * and others use that.
 */
-(NSGraphicsContext *)graphicsContext {
   NSValue           *key=[NSValue valueWithPointer:[NSThread currentThread]];
   NSGraphicsContext *result=[_threadToContext objectForKey:key];

   if(result==nil){
    result=[NSGraphicsContext graphicsContextWithWindow:self];
    [_threadToContext setObject:result forKey:key];
    [NSGraphicsContext setCurrentContext:result];
   }

   return result;
}

-(NSDictionary *)deviceDescription {
   NSValue *resolution=[NSValue valueWithSize:NSMakeSize(96.0,96.0)];
   NSValue *size=[NSValue valueWithSize:[self frame].size];

   return [NSDictionary dictionaryWithObjectsAndKeys:
    resolution,NSDeviceResolution,
    NSDeviceRGBColorSpace,NSDeviceColorSpaceName,
    [NSNumber numberWithInt:8],NSDeviceBitsPerSample,
    [NSNumber numberWithBool:YES],NSDeviceIsScreen,
    size,NSDeviceSize,
    nil];
}

-(void *)windowRef {
   return (_slsWindowID!=0) ? (void *)(uintptr_t)_slsWindowID : NULL;
}

-(BOOL)allowsConcurrentViewDrawing {
   return [objc_getAssociatedObject(self,&kEdenWindowConcurrentDrawingKey) boolValue];
}

-(void)setAllowsConcurrentViewDrawing:(BOOL)allows {
   objc_setAssociatedObject(self,&kEdenWindowConcurrentDrawingKey,[NSNumber numberWithBool:allows],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

-(NSView *)contentView {
   return _contentView;
}

-(NSViewController *)contentViewController {
   return objc_getAssociatedObject(self, &kWindowContentViewControllerKey);
}

-(void)setContentViewController:(NSViewController *)contentViewController {
   NSViewController *prev = objc_getAssociatedObject(self, &kWindowContentViewControllerKey);
   if(prev == contentViewController)
    return;
   if(prev != nil){
    [prev viewWillDisappear];
    [prev viewDidDisappear];
   }
   objc_setAssociatedObject(self, &kWindowContentViewControllerKey, contentViewController, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   if(contentViewController != nil){
    NSView *view = [contentViewController view];
    if(view != nil){
     [contentViewController viewWillAppear];
     [self setContentView:view];
     [contentViewController viewDidAppear];
    }
    if([contentViewController title] != nil && ([_title length] == 0))
     [self setTitle:[contentViewController title]];
   }
}

-(id)delegate {
   return _delegate;
}

-(NSString *)title {
   return _title;
}

-(NSString *)representedFilename {
   return _representedFilename;
}

-(NSURL *)representedURL {
   return objc_getAssociatedObject(self,&kEdenWindowRepresentedURLKey);
}

-(NSInteger)level {
   return _level;
}
-(void)setLevel:(NSInteger)value {
    _level = value;
    [self _updateWSState];
    [self _updateVisualEffectBackdrop];
    [self _invalidateTitlebar];
}

-(NSRect)frame {
   return _frame;
}

-(NSWindowStyleMask)styleMask {
   return _styleMask;
}

-(NSBackingStoreType)backingType {
   return _backingType;
}

-(NSWindowBackingLocation)preferredBackingLocation {
   NSNumber *value=objc_getAssociatedObject(self,&kEdenWindowPreferredBackingLocationKey);
   return value!=nil ? [value unsignedIntegerValue] : NSWindowBackingLocationDefault;
}

-(void)setPreferredBackingLocation:(NSWindowBackingLocation)location {
   objc_setAssociatedObject(self,&kEdenWindowPreferredBackingLocationKey,[NSNumber numberWithUnsignedInteger:location],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

-(NSWindowBackingLocation)backingLocation {
   NSWindowBackingLocation preferred=[self preferredBackingLocation];
   if(preferred!=NSWindowBackingLocationDefault)
    return preferred;
   return NSWindowBackingLocationMainMemory;
}

-(NSSize)minSize {
   return _minSize;
}

-(NSSize)maxSize {
   return _maxSize;
}

-(NSSize)contentMinSize {
   return _contentMinSize;
}

-(NSSize)contentMaxSize {
   return _contentMaxSize;
}

-(BOOL)isOneShot {
   return _isOneShot;
}

-(BOOL)isOpaque {
   return _isOpaque;
}

-(BOOL)hasDynamicDepthLimit {
   return _dynamicDepthLimit;
}

-(BOOL)isReleasedWhenClosed {
   return _releaseWhenClosed;
}

-(BOOL)preventsApplicationTerminationWhenModal {
   return [objc_getAssociatedObject(self,&kEdenWindowPreventsTerminationKey) boolValue];
}

-(void)setPreventsApplicationTerminationWhenModal:(BOOL)prevents {
   objc_setAssociatedObject(self,&kEdenWindowPreventsTerminationKey,[NSNumber numberWithBool:prevents],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

-(BOOL)hidesOnDeactivate {
   return _hidesOnDeactivate;
}

-(BOOL)worksWhenModal {
    // We do work when we're running a modal session
    return (_sheetContext && [_sheetContext modalSession] != nil);
}

-(BOOL)isSheet {
  return (objc_getAssociatedObject(self, &kEdenSheetParentKey) != nil) ||
         ((_styleMask & NSDocModalWindowMask) ? YES : NO);
}

-(BOOL)acceptsMouseMovedEvents {
   return _acceptsMouseMovedEvents;
}

-(BOOL)isExcludedFromWindowsMenu {
   return _excludedFromWindowsMenu;
}

-(BOOL)isAutodisplay {
   return _isAutodisplay;
}

-(BOOL)isFlushWindowDisabled {
   return _isFlushWindowDisabled;
}

-(NSString *)frameAutosaveName {
   return _autosaveFrameName;
}

-(BOOL)hasShadow {
   return _hasShadow;
}

-(BOOL)ignoresMouseEvents {
   return _ignoresMouseEvents;
}

-(NSSize)aspectRatio {
   return NSMakeSize(1.0,_resizeIncrements.height/_resizeIncrements.width);
}

-(NSSize)contentAspectRatio {
   return NSMakeSize(1.0,_contentResizeIncrements.height/_contentResizeIncrements.width);
}

-(BOOL)autorecalculatesKeyViewLoop {
    return _autorecalculatesKeyViewLoop;
}

-(BOOL)canHide {
   return _canHide;
}

-(BOOL)canStoreColor {
   return _canStoreColor;
}

-(BOOL)showsResizeIndicator {
   return _showsResizeIndicator;
}

-(BOOL)showsToolbarButton {
   return _showsToolbarButton;
}

-(BOOL)displaysWhenScreenProfileChanges {
   return _displaysWhenScreenProfileChanges;
}

-(BOOL)isMovableByWindowBackground {
   return _isMovableByWindowBackground;
}

-(BOOL)allowsToolTipsWhenApplicationIsInactive {
   return _allowsToolTipsWhenApplicationIsInactive;
}

-(NSImage *)miniwindowImage {
   return _miniwindowImage;
}

-(NSString *)miniwindowTitle {
   return _miniwindowTitle;
}

-(NSDockTile *)dockTile {
   NSDockTile *tile=objc_getAssociatedObject(self,&kEdenWindowDockTileKey);
   if(tile==nil){
    tile=[[NSDockTile alloc] init];
    objc_setAssociatedObject(self,&kEdenWindowDockTileKey,tile,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    [tile release];
   }
   return tile;
}

-(NSColor *)backgroundColor {
   return _backgroundColor;
}

-(CGFloat)alphaValue {
   return _alphaValue;
}

-(NSWindowDepth)depthLimit {
   NSNumber *value=objc_getAssociatedObject(self,&kEdenWindowDepthLimitKey);
   if(value!=nil)
    return (NSWindowDepth)[value intValue];
   return [[self class] defaultDepthLimit];
}

-(NSSize)resizeIncrements {
   return _resizeIncrements;
}

-(NSSize)contentResizeIncrements {
   return _contentResizeIncrements;
}

-(BOOL)preservesContentDuringLiveResize {
   return _preservesContentDuringLiveResize;
}

-(NSToolbar *)toolbar {
    return _toolbar;
}

-(NSView *)initialFirstResponder {
   return _initialFirstResponder;
}

-(void)removeObserver:(NSString *)name selector:(SEL)selector {
    if([_delegate respondsToSelector:selector]){
     [[NSNotificationCenter defaultCenter] removeObserver:_delegate
       name:name object:self];
    }
}

-(void)addObserver:(NSString *)name selector:(SEL)selector {
    if([_delegate respondsToSelector:selector]){
     [[NSNotificationCenter defaultCenter] addObserver:_delegate
       selector:selector name:name object:self];
    }
}

-(void)setDelegate:delegate {
   struct {
    NSString *name;
    SEL       selector;
   } notes[]={
    { NSWindowDidBecomeKeyNotification,@selector(windowDidBecomeKey:) },
    { NSWindowDidBecomeMainNotification,@selector(windowDidBecomeMain:) },
    { NSWindowDidDeminiaturizeNotification,@selector(windowDidDeminiaturize:) },
    { NSWindowDidMiniaturizeNotification,@selector(windowDidMiniaturize:) },
    { NSWindowDidMoveNotification,@selector(windowDidMove:) },
    { NSWindowDidResignKeyNotification,@selector(windowDidResignKey:) },
    { NSWindowDidResignMainNotification,@selector(windowDidResignMain:) },
    { NSWindowDidResizeNotification,@selector(windowDidResize:) },
    { NSWindowWillStartLiveResizeNotification,@selector(windowWillStartLiveResize:) },
    { NSWindowDidEndLiveResizeNotification,@selector(windowDidEndLiveResize:) },
    { NSWindowDidUpdateNotification,@selector(windowDidUpdate:) },
    { NSWindowWillCloseNotification,@selector(windowWillClose:) },
    { NSWindowWillMiniaturizeNotification,@selector(windowWillMiniaturize:) },
    { NSWindowWillMoveNotification,@selector(windowWillMove:) },
    { nil, NULL }
   };
   int i;

   if(_delegate!=nil)
    for(i=0;notes[i].name!=nil;i++)
     [self removeObserver:notes[i].name selector:notes[i].selector];

   _delegate=delegate;

   for(i=0;notes[i].name!=nil;i++)
    [self addObserver:notes[i].name selector:notes[i].selector];
}

-(void)_makeSureIsOnAScreen {
   if(_makeSureIsOnAScreen && [self isVisible] && ![self isMiniaturized]){
    NSRect   frame=_frame;
    NSArray *screens=[NSScreen screens];
    int      i,count=[screens count];
    BOOL     changed=NO;

    BOOL     tooFarLeft=YES,tooFarRight=YES,tooFarUp=YES,tooFarDown=YES;
    float    leastX=0,maxX=0,leastY=0,maxY=0;

    for(i=0;i<count;i++){
     NSRect check=[[screens objectAtIndex:i] frame];

     if(NSMaxX(frame)>check.origin.x+20)
      tooFarLeft=NO;
     if(frame.origin.x<NSMaxX(check)-20)
      tooFarRight=NO;
     if(frame.origin.y<NSMaxY(check)-20)
      tooFarUp=NO;
     if(NSMaxY(frame)>check.origin.y+20)
      tooFarDown=NO;

     if(check.origin.x<leastX)
      leastX=check.origin.x;
     if(check.origin.y<leastY)
      leastY=check.origin.y;
     if(NSMaxX(check)>maxX)
      maxX=NSMaxX(check);
     if(NSMaxY(check)>maxY)
      maxY=NSMaxY(check);
    }

    if(tooFarLeft){
     frame.origin.x=(leastX+20)-frame.size.width;
     changed=YES;
    }
    if(tooFarRight){
     frame.origin.x=maxX-20;
     changed=YES;
    }
    if(tooFarUp){
     frame.origin.y=(maxY-20)-frame.size.height;
     changed=YES;
    }
    if(tooFarDown){
     changed=YES;
     frame.origin.y=(leastY+20)-frame.size.height;
    }

       if(changed){
        [self setFrame:frame display:YES];
       }

    _makeSureIsOnAScreen=NO;
   }
}

-(void)setFrame:(NSRect)frame display:(BOOL)display {
   [self setFrame:frame display:display animate:NO];
}

- (void)_animateWithContext:(NSWindowAnimationContext *)context
{
    NSRect frame = [self frame];
    NSDictionary *userInfo = [NSDictionary dictionaryWithObjectsAndKeys:context, @"NSWindowAnimationContext", nil];

    if (_animationContext == nil)
        _animationContext = [context retain];

    if (_animationContext != context)
        [NSException raise:NSInvalidArgumentException
                    format:@"-[%@ %@]: attempt to animate frame while animation still in progress",
            [self class], NSStringFromSelector(_cmd)];

    [[NSNotificationCenter defaultCenter] postNotificationName:NSWindowWillAnimateNotification object:self userInfo:userInfo];

    [context decrement];

    if ([context stepCount] > 0) {
        frame.origin.x += [context stepRect].origin.x;
        frame.origin.y += [context stepRect].origin.y;
        frame.size.width += [context stepRect].size.width;
        frame.size.height += [context stepRect].size.height;
    }
    else
        frame = [context targetRect];

    [self setFrame:frame display:[context display]];

    [[NSNotificationCenter defaultCenter] postNotificationName:NSWindowAnimatingNotification object:self userInfo:userInfo];

    if ([context stepCount] > 0) {
        [self performSelector:_cmd withObject:context afterDelay:[context stepInterval]];
    }
    else {
        [[NSNotificationCenter defaultCenter] postNotificationName:NSWindowDidAnimateNotification object:self userInfo:userInfo];

        [_animationContext release];
        _animationContext = nil;
#if 0
        if ([_backgroundView cachesImageForAnimation])
            [_backgroundView invalidateCachedImage];
#endif
    }
}

- (NSWindowAnimationContext *)_animationContext
{
    return _animationContext;
}

-(void)_invalidateContextsWithNewSize:(NSSize)size forceRebuild:(BOOL)forceRebuild tellWS:(BOOL)tellWS {
    if(!NSEqualSizes(_frame.size,size) || forceRebuild) {
        _frame.size = size;
        if(tellWS) {
            if(_slsConnection != 0 && _slsWindowID != 0) {
                CGFloat screenH = [self _slsScreenHeight];
                double scale = (double)[self backingScaleFactor];
                float slX = 0.0f;
                float slY = 0.0f;
                _appkit_window_logical_to_skylight_origin(_frame, (double)screenH, scale, &slX,
                                                          &slY);
                CGRect localR = _appkit_window_logical_to_skylight_local_rect(_frame.size, scale);
                CGSRegionRef rgn = NULL;
                if(SLSNewRegionWithRect(&localR, &rgn) == kSLSErrorSuccess && rgn != NULL) {
                    SLSSetWindowShape(_slsConnection, _slsWindowID, slX, slY, rgn);
                    SLSReleaseRegion(rgn);
                }
            }
        }

        [_context release];
        _context = nil;
        [self cgContext];
    }

    [self cgContext];
}

-(void)invalidateContextsWithNewSize:(NSSize)size forceRebuild:(BOOL)forceRebuild {
    [self _invalidateContextsWithNewSize:size forceRebuild:forceRebuild tellWS:YES];
}

-(void)invalidateContextsWithNewSize:(NSSize)size {
    [self invalidateContextsWithNewSize:size forceRebuild:NO];
}

-(void)invalidate {
    [_threadToContext removeAllObjects];
}


-(void)setFrame:(NSRect)newFrame display:(BOOL)display animate:(BOOL)animate  {
    [self setFrame:newFrame display:display animate:animate tellWS:YES];
}

-(void)_effectiveMinSize:(NSSize *)outMin maxSize:(NSSize *)outMax {
    NSSize effMin = _minSize;
    NSSize effMax = _maxSize;
    if (_contentMinSize.width > 0.0 || _contentMinSize.height > 0.0) {
        NSRect cMinFrame = [self frameRectForContentRect:NSMakeRect(0, 0, _contentMinSize.width, _contentMinSize.height)];
        if (_contentMinSize.width > 0.0)
            effMin.width = MAX(effMin.width, cMinFrame.size.width);
        if (_contentMinSize.height > 0.0)
            effMin.height = MAX(effMin.height, cMinFrame.size.height);
    }
    if (_contentMaxSize.width > 0.0 || _contentMaxSize.height > 0.0) {
        NSRect cMaxFrame = [self frameRectForContentRect:NSMakeRect(0, 0, _contentMaxSize.width, _contentMaxSize.height)];
        if (_contentMaxSize.width > 0.0 && _contentMaxSize.width < (CGFloat)(FLT_MAX * 0.5))
            effMax.width = MIN(effMax.width, cMaxFrame.size.width);
        if (_contentMaxSize.height > 0.0 && _contentMaxSize.height < (CGFloat)(FLT_MAX * 0.5))
            effMax.height = MIN(effMax.height, cMaxFrame.size.height);
    }
    if (effMax.width > 0.0 && effMax.width < (CGFloat)(FLT_MAX * 0.5) && effMax.width < effMin.width)
        effMax.width = effMin.width;
    if (effMax.height > 0.0 && effMax.height < (CGFloat)(FLT_MAX * 0.5) && effMax.height < effMin.height)
        effMax.height = effMin.height;
    if (outMin != NULL)
        *outMin = effMin;
    if (outMax != NULL)
        *outMax = effMax;
}

-(void)_pushSizeLimitsToSkyLight {
    if (_slsConnection == 0 || _slsWindowID == 0)
        return;
    NSSize effMin = NSZeroSize;
    NSSize effMax = NSMakeSize(FLT_MAX, FLT_MAX);
    [self _effectiveMinSize:&effMin maxSize:&effMax];
    double scale = (double)[self backingScaleFactor];
    if (scale < 1.0)
        scale = 1.0;
    CGSize pxMin = CGSizeMake(
        effMin.width > 0.0 ? (CGFloat)hm_pt_to_px((double)effMin.width, scale) : 0.0,
        effMin.height > 0.0 ? (CGFloat)hm_pt_to_px((double)effMin.height, scale) : 0.0);
    CGSize pxMax = CGSizeMake(
        (effMax.width > 0.0 && effMax.width < 1e7) ? (CGFloat)hm_pt_to_px((double)effMax.width, scale) : 0.0,
        (effMax.height > 0.0 && effMax.height < 1e7) ? (CGFloat)hm_pt_to_px((double)effMax.height, scale) : 0.0);
    SLSSetWindowSizeLimits(_slsConnection, _slsWindowID, pxMin, pxMax);
}

-(void)setFrame:(NSRect)newFrame display:(BOOL)display animate:(BOOL)animate tellWS:(BOOL)tellWS {
    NSSize requestedSize = newFrame.size;
    NSSize effMin = NSZeroSize;
    NSSize effMax = NSMakeSize(FLT_MAX, FLT_MAX);
    [self _effectiveMinSize:&effMin maxSize:&effMax];
    if (effMin.width > 0.0)
        newFrame.size.width = MAX(NSWidth(newFrame), effMin.width);
    if (effMin.height > 0.0)
        newFrame.size.height = MAX(NSHeight(newFrame), effMin.height);
    if (effMax.width > 0.0 && effMax.width < (CGFloat)(FLT_MAX * 0.5))
        newFrame.size.width = MIN(NSWidth(newFrame), effMax.width);
    if (effMax.height > 0.0 && effMax.height < (CGFloat)(FLT_MAX * 0.5))
        newFrame.size.height = MIN(NSHeight(newFrame), effMax.height);
    if (!tellWS && !NSEqualSizes(newFrame.size, requestedSize))
        tellWS = YES;

    if (tellWS &&
        (_styleMask & NSTitledWindowMask) != 0 &&
        (_styleMask & (NSAppKitPrivateWindow | NSWindowStyleMaskFullScreen)) == 0 &&
        _level < NSMainMenuWindowLevel) {
        NSScreen *constrainScreen = [self screen];
        if (constrainScreen == nil)
            constrainScreen = [NSScreen mainScreen];
        if (constrainScreen != nil)
            newFrame = [self constrainFrameRect:newFrame toScreen:constrainScreen];
    }

    BOOL didSize=NSEqualSizes(newFrame.size,_frame.size)?NO:YES;
    BOOL didMove=NSEqualPoints(newFrame.origin,_frame.origin)?NO:YES;

    _frame=newFrame;
    _makeSureIsOnAScreen=YES;
    if (didSize || didMove) {
        _isZoomed = NO;
    }

    if(didSize) {
        [_backgroundView setFrameSize:_frame.size];
        if (_contentView != nil) {
            NSRect contentFrame = [self contentRectForFrameRect:NSMakeRect(0, 0, _frame.size.width, _frame.size.height)];
            if (!NSEqualRects([_contentView frame], contentFrame)) {
                [_contentView setFrame:contentFrame];
            }
            [_contentView _edenLiveResizeToSize:[_contentView bounds].size];
            [_contentView layoutSubtreeIfNeeded];
        }
        [self _invalidateContextsWithNewSize:_frame.size forceRebuild:YES tellWS:tellWS];
        [self resetCursorRects];
        [self saveFrameUsingName:_autosaveFrameName];
        [self postNotificationName:NSWindowDidResizeNotification];
    }

    if(didMove) {
        [self saveFrameUsingName:_autosaveFrameName];
        [self postNotificationName:NSWindowDidMoveNotification];
    }

    // Sync WS metadata (and origin only on move-without-resize; resize already
    // applied origin and size atomically in a single SLSSetWindowShape request).
    if(tellWS) {
        [self _updateWSStateMovingOrigin:(didMove && !didSize)];
        if(didSize)
            [self _updateVisualEffectBackdrop];
    }

    // If you setFrame:display:YES before rearranging views with only setFrame:
    // calls (which do not mark the view for display) Cocoa will properly
    // redisplay the views So, doing a hard display right here is not the right
    // thing to do, delay it

    if(display)
        [_backgroundView setNeedsDisplay:YES];

    if(animate) {
        NSWindowAnimationContext *context;

        context = [NSWindowAnimationContext contextToTransformWindow:self startRect:[self frame] targetRect:newFrame resizeTime:    [self animationResizeTime:newFrame] display:display];

        [self _animateWithContext:context];
    }

    [self _setSheetOriginAndFront];
    [_childWindows makeObjectsPerformSelector:@selector(_parentWindowDidChangeFrame:) withObject:self];
    [_drawers makeObjectsPerformSelector:@selector(parentWindowDidChangeFrame:) withObject:self];
}

-(void)setContentSize:(NSSize)size {
   NSRect frame,content=[self contentRectForFrameRect:[self frame]];

   content.size=size;

   frame=[self frameRectForContentRect:content];

   [self setFrame:frame display:YES];
}

-(void)setFrameOrigin:(NSPoint)point {
   NSRect frame=[self frame];

   frame.origin=point;
   [self setFrame:frame display:NO];
}

-(void)setFrameTopLeftPoint:(NSPoint)point {
   NSRect frame=[self frame];

   frame.origin.x=point.x;
   frame.origin.y=point.y-frame.size.height;

   [self setFrame:frame display:NO];
}

-(void)setMinSize:(NSSize)size {
   _minSize=size;
   [self _pushSizeLimitsToSkyLight];
}

-(void)setMaxSize:(NSSize)size {
   _maxSize=size;
   [self _pushSizeLimitsToSkyLight];
}

-(void)setContentMinSize:(NSSize)value {
   _contentMinSize=value;
   [self _pushSizeLimitsToSkyLight];
}

-(void)setContentMaxSize:(NSSize)value {
   _contentMaxSize=value;
   [self _pushSizeLimitsToSkyLight];
}

-(void)setContentBorderThickness:(CGFloat)thickness forEdge:(NSRectEdge)edge {
   NSMutableDictionary *dict=objc_getAssociatedObject(self,&kEdenWindowBorderThicknessKey);
   if(dict==nil){
    dict=[NSMutableDictionary dictionary];
    objc_setAssociatedObject(self,&kEdenWindowBorderThicknessKey,dict,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   }
   [dict setObject:[NSNumber numberWithDouble:thickness] forKey:[NSNumber numberWithUnsignedInteger:edge]];
   [self setViewsNeedDisplay:YES];
}

-(void)setMovable:(BOOL)movable {
   objc_setAssociatedObject(self,&kEdenWindowMovableKey,[NSNumber numberWithBool:movable],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

-(void)setBackingType:(NSBackingStoreType)value {
   _backingType=value;
   [self setViewsNeedDisplay:YES];
}

-(void)setDynamicDepthLimit:(BOOL)value {
   _dynamicDepthLimit=value;
}

-(void)setOneShot:(BOOL)flag {
   _isOneShot=flag;
}

-(void)setReleasedWhenClosed:(BOOL)flag {
   _releaseWhenClosed=flag;
}

-(void)setHidesOnDeactivate:(BOOL)flag {
   _hidesOnDeactivate=flag;
}

-(void)setAcceptsMouseMovedEvents:(BOOL)flag {
   _acceptsMouseMovedEvents=flag;
}

-(void)setExcludedFromWindowsMenu:(BOOL)value {
   _excludedFromWindowsMenu=value;
}

-(void)setAutodisplay:(BOOL)value {
   _isAutodisplay=value;
}

-(void)setAutorecalculatesContentBorderThickness:(BOOL)automatic forEdge:(NSRectEdge)edge {
   NSMutableDictionary *dict=objc_getAssociatedObject(self,&kEdenWindowAutoBorderThicknessKey);
   if(dict==nil){
    dict=[NSMutableDictionary dictionary];
    objc_setAssociatedObject(self,&kEdenWindowAutoBorderThicknessKey,dict,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   }
   [dict setObject:[NSNumber numberWithBool:automatic] forKey:[NSNumber numberWithUnsignedInteger:edge]];
   [self setViewsNeedDisplay:YES];
}

-(BOOL)_isApplicationWindow {
   return (![self isKindOfClass:[NSPanel class]] && [self isVisible] && ![self isExcludedFromWindowsMenu])?YES:NO;
}

-(void)_updatePlatformWindowTitle {
    [self _updateWSState];
    [self _invalidateTitlebar];
    if ([self _isApplicationWindow])
        [NSApp changeWindowsItem:self title:(_title ? _title : @"") filename:NO];
}

-(void)setTitle:(NSString *)title {
    title=[title copy];
    [_title release];
    _title=title;

    [_miniwindowTitle release];
    _miniwindowTitle=[title copy];

    [self _updatePlatformWindowTitle];
}

-(void)setTitleWithRepresentedFilename:(NSString *)filename {
   [self setTitle:[NSString stringWithFormat:@"%@  --  %@",
      [filename lastPathComponent],
      [filename stringByDeletingLastPathComponent]]];

   if ([self _isApplicationWindow])
        [NSApp changeWindowsItem:self title:filename filename:YES];
}

-(void)setContentView:(NSView *)view {
   view=[view retain];
   NSRect contentFrame = (_frame.size.width > 0 && _frame.size.height > 0)
       ? [self contentRectForFrameRect:NSMakeRect(0, 0, _frame.size.width, _frame.size.height)]
       : [_contentView frame];
   [view setFrame:contentFrame];
   [view setAutoresizingMask:NSViewWidthSizable|NSViewHeightSizable];

   [_contentView removeFromSuperview];
   [_contentView release];

   _contentView=view;

   [_backgroundView addSubview:_contentView];
   if ([_backgroundView respondsToSelector:@selector(_edenSyncJoinedTitlebarOverlay)]) {
      [(id)_backgroundView _edenSyncJoinedTitlebarOverlay];
   }
}

-(void)setInitialFirstResponder:(NSView *)view {
    _initialFirstResponder = view;
}

-(void)setMiniwindowImage:(NSImage *)image {
   image=[image retain];
   [_miniwindowImage release];
   _miniwindowImage=image;
}

-(void)setMiniwindowTitle:(NSString *)title {
   title=[title copy];
   [_miniwindowTitle release];
   _miniwindowTitle=title;

   [self _updatePlatformWindowTitle];
}

-(void)setBackgroundColor:(NSColor *)color {
   if (color==nil) color = [NSColor windowBackgroundColor];
   color=[color copy];
   [_backgroundColor release];
   _backgroundColor=color;
   [_backgroundView setNeedsDisplay:YES];
}

-(void)setAlphaValue:(CGFloat)value {
   _alphaValue=value;
}

-(void)_toolbarSizeDidChangeFromOldHeight:(CGFloat)oldHeight {
   NSView *toolbarView=[_toolbar _view];
   NSUInteger mask=[[self contentView] autoresizingMask];
   NSRect frame=[self frame];
   BOOL fullSizeContent=EdenContentLayoutUsesFullFrame([self styleMask]);

   [_toolbar layoutFrameSizeWithWidth:NSWidth([[self _backgroundView] bounds])];
   CGFloat newHeight=(_toolbar==nil)?0.0:[_toolbar visibleHeight];
   CGFloat contentHeightDelta=newHeight-oldHeight;

   if (!fullSizeContent) {
      frame.size.height+=contentHeightDelta;
      frame.origin.y-=contentHeightDelta;
   }

   NSPoint toolbarOrigin;
   NSRect backgroundBounds=[self _backgroundView].bounds;
   toolbarOrigin.x=backgroundBounds.origin.x;
   toolbarOrigin.y=NSMaxY([[self contentView] frame])-(fullSizeContent?newHeight:contentHeightDelta);
   [toolbarView setFrameOrigin:toolbarOrigin];

   if (!fullSizeContent) {
      [[self contentView] setAutoresizingMask:NSViewNotSizable];
      [self setFrame:frame display:NO animate:NO];
      [[self contentView] setAutoresizingMask:mask];
   }
}

-(void)setToolbar:(NSToolbar *)toolbar {
   if(toolbar!=_toolbar){
    CGFloat oldHeight=0;

    toolbar=[toolbar retain];

    if(_toolbar!=nil){
     oldHeight=[_toolbar visibleHeight];
     [_toolbar _setWindow:nil];
     [[_toolbar _view] removeFromSuperview];
     [_toolbar release];
     [[self _backgroundView] setNeedsDisplay:YES];
    }

    _toolbar = toolbar;

    if(_toolbar!=nil){
     [_toolbar _setWindow:self];
     [[self _backgroundView] addSubview:[_toolbar _view]];
     [[self _backgroundView] setNeedsDisplay:YES];
    }
    [self _toolbarSizeDidChangeFromOldHeight:oldHeight];
   }
}

- (void)setDefaultButtonCell:(NSButtonCell *)buttonCell {
    [_defaultButtonCell autorelease];
    _defaultButtonCell = [buttonCell retain];
    [_defaultButtonCell setKeyEquivalent:@"\r"];
    [[_defaultButtonCell controlView] setNeedsDisplay:YES];
}

-(void)setWindowController:(NSWindowController *)value {
   _windowController=value;
/*
   Cocoa does not setReleasedWhenClosed:NO when setWindowController: is called.
   The NSWindowController class does setReleasedWhenClosed:NO in conjunction with setWindowController:

   However, there is one application (AC), which calls setWindowController: standalone and does
   _something else_ which also does setReleasedWhenClosed:NO. Perhaps some byproduct of NSDOcument, NSWindowController or NSWindow.
   THis hasn't been figured out yet. So, in the meantime we do setReleasedWhenClosed:NO since all cases which do call setWindowCOntroller: also
   want setReleasedWhenClosed:NO.
 */
   [self setReleasedWhenClosed:NO];
}

-(void)setDocumentEdited:(BOOL)flag {
   _isDocumentEdited=flag;
   [self _updatePlatformWindowTitle];
}

-(void)setContentAspectRatio:(NSSize)value {
   _resizeIncrements.width=1.0;
   _resizeIncrements.height=value.height/value.width;
}

-(void)setHasShadow:(BOOL)value {
   _hasShadow=value;
   [self _updatePlatformShadow];
}

-(void)setIgnoresMouseEvents:(BOOL)value {
   _ignoresMouseEvents=value;
   if(_slsConnection != 0 && _slsWindowID != 0)
       SLSSetWindowIgnoresMouseEvents(_slsConnection, _slsWindowID, value ? true : false);
}

-(void)setAspectRatio:(NSSize)value {
   _resizeIncrements.width=1.0;
   _resizeIncrements.height=value.height/value.width;
}

-(void)setAutorecalculatesKeyViewLoop:(BOOL)value {
    _autorecalculatesKeyViewLoop=value;
}

-(void)setCanHide:(BOOL)value {
   _canHide=value;
}

-(void)setCanBecomeVisibleWithoutLogin:(BOOL)flag {
   objc_setAssociatedObject(self,&kEdenWindowCanBecomeVisibleWithoutLoginKey,[NSNumber numberWithBool:flag],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

-(void)setCollectionBehavior:(NSWindowCollectionBehavior)behavior {
   _collectionBehavior = behavior;
}

-(void)setAnimationBehavior:(NSWindowAnimationBehavior)newAnimationBehavior {
   _animationBehavior = newAnimationBehavior;
}

-(void)setOpaque:(BOOL)value {
   _isOpaque=value;
   if(_slsConnection != 0 && _slsWindowID != 0) {
      BOOL effectiveOpaque = _isOpaque && ![self _hasActiveBehindWindowVisualEffectView];
      SLSSetWindowOpacity(_slsConnection, _slsWindowID, effectiveOpaque ? true : false);
   }
}

-(void)setParentWindow:(NSWindow *)value {
   _parentWindow=value;
}

-(void)setPreservesContentDuringLiveResize:(BOOL)value {
   _preservesContentDuringLiveResize=value;
}

-(void)setRepresentedFilename:(NSString *)value {
   value=[value copy];
   [_representedFilename release];
   _representedFilename=value;
}

-(void)setRepresentedURL:(NSURL *)newURL {
   NSURL *copied=[newURL copy];
   objc_setAssociatedObject(self,&kEdenWindowRepresentedURLKey,copied,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   [copied release];
   if(newURL!=nil)
    [self setRepresentedFilename:[newURL path]];
   [self _invalidateTitlebar];
}

-(void)setResizeIncrements:(NSSize)value {
   _resizeIncrements=value;
}

-(void)setShowsResizeIndicator:(BOOL)value {
   _showsResizeIndicator=value;
   [self _invalidateTitlebar];
}

-(void)setShowsToolbarButton:(BOOL)value {
   _showsToolbarButton=value;
   [self _invalidateTitlebar];
}

-(void)setContentResizeIncrements:(NSSize)value {
   _contentResizeIncrements=value;
}

-(void)setDepthLimit:(NSWindowDepth)value {
   objc_setAssociatedObject(self,&kEdenWindowDepthLimitKey,[NSNumber numberWithInt:(int)value],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   _dynamicDepthLimit=(value==0);
   [self setViewsNeedDisplay:YES];
}

-(void)setDisplaysWhenScreenProfileChanges:(BOOL)value {
   _displaysWhenScreenProfileChanges=value;
}

-(void)setMovableByWindowBackground:(BOOL)value {
   _isMovableByWindowBackground=value;
}

-(void)setAllowsToolTipsWhenApplicationIsInactive:(BOOL)value {
   _allowsToolTipsWhenApplicationIsInactive=value;
}

-(BOOL)autorecalculatesContentBorderThicknessForEdge:(NSRectEdge)edge {
   NSDictionary *dict=objc_getAssociatedObject(self,&kEdenWindowAutoBorderThicknessKey);
   NSNumber *value=[dict objectForKey:[NSNumber numberWithUnsignedInteger:edge]];
   return value!=nil ? [value boolValue] : YES;
}

-(CGFloat)contentBorderThicknessForEdge:(NSRectEdge)edge {
   NSDictionary *dict=objc_getAssociatedObject(self,&kEdenWindowBorderThicknessKey);
   NSNumber *value=[dict objectForKey:[NSNumber numberWithUnsignedInteger:edge]];
   if(value!=nil)
    return [value doubleValue];
   if([self autorecalculatesContentBorderThicknessForEdge:edge]){
    if(edge==NSMinYEdge)
     return 0.0;
    if(edge==NSMaxYEdge)
     return (_styleMask & NSTitledWindowMask) ? 28.0 : 0.0;
   }
   return 0.0;
}

-(NSString *)_autosaveFrameKeyWithName:(NSString *)name {
   return [NSString stringWithFormat:@"NSWindow frame %@ %@",name, NSStringFromRect([[self screen] frame])];
}

-(BOOL)setFrameUsingName:(NSString *)name {
   return [self setFrameUsingName:name force:NO];
}

-(BOOL)setFrameUsingName:(NSString *)name force:(BOOL)force {
   NSString *key=[self _autosaveFrameKeyWithName:name];
   NSString *value=[[NSUserDefaults standardUserDefaults] objectForKey:key];

   if([value length]==0)
    return NO;

   [self setFrameFromString:value];

   return YES;
}

-(void)_setFrameAutosaveNameNoIO:(NSString *)name {
   name=[name copy];
   [_autosaveFrameName release];
   _autosaveFrameName=name;
}

-(BOOL)setFrameAutosaveName:(NSString *)name {
   [self _setFrameAutosaveNameNoIO:name];

   [self setFrameUsingName:_autosaveFrameName];
   [self saveFrameUsingName:_autosaveFrameName];
   return YES;
}

-(void)postAwakeFromNib {
/*
  We  do this after awakeFromNib because a saved frame is also post awakeFromNib. If awakeFromNib modifies
  the windows adornments we need to wait until here to actually set it.
 */
   if([_autosaveFrameName length]>0){
    [self setFrameUsingName:_autosaveFrameName];
    [self saveFrameUsingName:_autosaveFrameName];
   }
}

-(void)saveFrameUsingName:(NSString *)name {
   if([name length]>0){
    NSString *key=[self _autosaveFrameKeyWithName:name];
    NSString *value=[self stringWithSavedFrame];

    [[NSUserDefaults standardUserDefaults] setObject:value forKey:key];
   }
}

-(void)setFrameFromString:(NSString *)value {
   NSRect rect=NSRectFromString(value);

   if(!NSIsEmptyRect(rect)){
    [self setFrame:rect display:YES];
   }
}

-(NSString *)stringWithSavedFrame {
   return NSStringFromRect([self frame]);
}

-(NSUInteger)resizeFlags {
   return _isInLiveResize ? 1 : 0;
}

-(CGFloat)userSpaceScaleFactor {
   return 1.0;
}

-(NSResponder *)firstResponder {
   if ([_firstResponder isKindOfClass:[NSDrawer class]])
    return [_firstResponder nextResponder];
   else
    return _firstResponder;
}

-(NSButton *)standardWindowButton:(NSWindowButton)value {
   if (value != NSWindowCloseButton &&
       value != NSWindowMiniaturizeButton &&
       value != NSWindowZoomButton)
      return nil;

   NSMutableDictionary *map = objc_getAssociatedObject(self, &kEdenStandardWindowButtonsKey);
   if (map == nil) {
      map = [NSMutableDictionary dictionaryWithCapacity:3];
      objc_setAssociatedObject(self, &kEdenStandardWindowButtonsKey, map, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   }
   NSNumber *key = [NSNumber numberWithInteger:(NSInteger)value];
   NSButton *btn = [map objectForKey:key];
   if (btn == nil) {
      btn = [[self class] standardWindowButton:value forStyleMask:_styleMask];
      if (btn != nil) {
         [btn setTarget:self];
         [map setObject:btn forKey:key];
      }
   }
   return btn;
}

-(NSButtonCell *)defaultButtonCell {
    return _defaultButtonCell;
}

-(NSWindow *)attachedSheet {
   return [_sheetContext sheet];
}

-(NSWindow *)sheetParent {
   return objc_getAssociatedObject(self, &kEdenSheetParentKey);
}

-(NSArray *)sheets {
   NSArray *list = objc_getAssociatedObject(self, &kEdenSheetListKey);
   return list != nil ? [NSArray arrayWithArray:list] : [NSArray array];
}

-(void)beginSheet:(NSWindow *)sheetWindow completionHandler:(void (^)(NSInteger returnCode))handler {
   if (sheetWindow == nil || sheetWindow == self)
      return;
   NSMutableArray *list = objc_getAssociatedObject(self, &kEdenSheetListKey);
   if (list == nil) {
      list = [NSMutableArray array];
      objc_setAssociatedObject(self, &kEdenSheetListKey, list,
                               OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   }
   if ([list containsObject:sheetWindow] || [sheetWindow sheetParent] != nil)
      return;
   if (handler != nil)
      objc_setAssociatedObject(sheetWindow, &kEdenSheetCompletionKey, handler,
                               OBJC_ASSOCIATION_COPY_NONATOMIC);
   else
      objc_setAssociatedObject(sheetWindow, &kEdenSheetCompletionKey, nil,
                               OBJC_ASSOCIATION_COPY_NONATOMIC);
   objc_setAssociatedObject(sheetWindow, &kEdenSheetParentKey, self,
                            OBJC_ASSOCIATION_ASSIGN);
   if ([self attachedSheet] != nil) {
      [list addObject:sheetWindow];
      return;
   }
   [list insertObject:sheetWindow atIndex:0];
   NSSheetContext *context = [NSSheetContext sheetContextWithSheet:sheetWindow
                                                      modalDelegate:nil
                                                      didEndSelector:NULL
                                                         contextInfo:NULL
                                                               frame:[sheetWindow frame]];
   [[NSNotificationCenter defaultCenter] postNotificationName:NSWindowWillBeginSheetNotification
                                                       object:self];
   [self _attachSheetContextOrderFrontAndAnimate:context];
}

-(void)beginCriticalSheet:(NSWindow *)sheetWindow completionHandler:(void (^)(NSInteger returnCode))handler {
   if (sheetWindow == nil || sheetWindow == self)
      return;
   NSMutableArray *list = objc_getAssociatedObject(self, &kEdenSheetListKey);
   if (list == nil) {
      list = [NSMutableArray array];
      objc_setAssociatedObject(self, &kEdenSheetListKey, list,
                               OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   }
   if ([list containsObject:sheetWindow] || [sheetWindow sheetParent] != nil)
      return;
   if (handler != nil)
      objc_setAssociatedObject(sheetWindow, &kEdenSheetCompletionKey, handler,
                               OBJC_ASSOCIATION_COPY_NONATOMIC);
   else
      objc_setAssociatedObject(sheetWindow, &kEdenSheetCompletionKey, nil,
                               OBJC_ASSOCIATION_COPY_NONATOMIC);
   objc_setAssociatedObject(sheetWindow, &kEdenSheetParentKey, self,
                            OBJC_ASSOCIATION_ASSIGN);
   if ([self attachedSheet] != nil) {
      NSMutableArray *underlying = objc_getAssociatedObject(self, &kEdenSheetUnderlyingContextsKey);
      if (underlying == nil) {
         underlying = [NSMutableArray array];
         objc_setAssociatedObject(self, &kEdenSheetUnderlyingContextsKey, underlying,
                                  OBJC_ASSOCIATION_RETAIN_NONATOMIC);
      }
      if (_sheetContext != nil)
         [underlying addObject:_sheetContext];
   }
   [list insertObject:sheetWindow atIndex:0];
   NSSheetContext *context = [NSSheetContext sheetContextWithSheet:sheetWindow
                                                      modalDelegate:nil
                                                      didEndSelector:NULL
                                                         contextInfo:NULL
                                                               frame:[sheetWindow frame]];
   [[NSNotificationCenter defaultCenter] postNotificationName:NSWindowWillBeginSheetNotification
                                                       object:self];
   [self _attachSheetContextOrderFrontAndAnimate:context];
}

-(void)_attachNextQueuedSheetIfNeeded {
   if ([self attachedSheet] != nil)
      return;
   NSMutableArray *list = objc_getAssociatedObject(self, &kEdenSheetListKey);
   if (list == nil || [list count] == 0)
      return;
   NSWindow *nextSheet = [list objectAtIndex:0];
   NSSheetContext *nextContext =
       [NSSheetContext sheetContextWithSheet:nextSheet
                               modalDelegate:nil
                             didEndSelector:NULL
                                contextInfo:NULL
                                      frame:[nextSheet frame]];
   [[NSNotificationCenter defaultCenter] postNotificationName:NSWindowWillBeginSheetNotification
                                                       object:self];
   [self _attachSheetContextOrderFrontAndAnimate:nextContext];
}

-(void)endSheet:(NSWindow *)sheetWindow returnCode:(NSInteger)returnCode {
   if (sheetWindow == nil)
      return;
   NSMutableArray *list = objc_getAssociatedObject(self, &kEdenSheetListKey);
   if ([self attachedSheet] != sheetWindow) {
      if (list == nil || ![list containsObject:sheetWindow])
         return;
      void (^handler)(NSInteger) = objc_getAssociatedObject(sheetWindow, &kEdenSheetCompletionKey);
      [sheetWindow retain];
      if (handler != nil)
         handler = [handler copy];
      objc_setAssociatedObject(sheetWindow, &kEdenSheetCompletionKey, nil,
                               OBJC_ASSOCIATION_COPY_NONATOMIC);
      objc_setAssociatedObject(sheetWindow, &kEdenSheetParentKey, nil,
                               OBJC_ASSOCIATION_ASSIGN);
      [list removeObject:sheetWindow];
      if (handler != nil)
         handler(returnCode);
      if (handler != nil)
         [handler release];
      [sheetWindow release];
      return;
   }
   NSMutableArray *underlying = objc_getAssociatedObject(self, &kEdenSheetUnderlyingContextsKey);
   void (^handler)(NSInteger) = objc_getAssociatedObject(sheetWindow, &kEdenSheetCompletionKey);
   [sheetWindow retain];
   if (handler != nil)
      handler = [handler copy];
   objc_setAssociatedObject(sheetWindow, &kEdenSheetCompletionKey, nil,
                            OBJC_ASSOCIATION_COPY_NONATOMIC);
   objc_setAssociatedObject(sheetWindow, &kEdenSheetParentKey, nil,
                            OBJC_ASSOCIATION_ASSIGN);
   [list removeObject:sheetWindow];
   [self _detachSheetContextAnimateAndOrderOut];

   if (underlying != nil && [underlying count] > 0) {
      NSSheetContext *previous = [[underlying lastObject] retain];
      [underlying removeLastObject];
      [_sheetContext release];
      _sheetContext = previous;
      if (_sheetContext != nil) {
         NSWindow *previousSheet = [_sheetContext sheet];
         [self _setSheetOrigin];
         [previousSheet orderFront:nil];
         [previousSheet becomeKeyWindow];
      }
      if (handler != nil)
         handler(returnCode);
      [[NSNotificationCenter defaultCenter] postNotificationName:NSWindowDidEndSheetNotification
                                                          object:self];
   } else {
      [self _attachNextQueuedSheetIfNeeded];
      if (handler != nil)
         handler(returnCode);
      [[NSNotificationCenter defaultCenter] postNotificationName:NSWindowDidEndSheetNotification
                                                          object:self];
      [self _attachNextQueuedSheetIfNeeded];
   }
   if (handler != nil)
      [handler release];
   [sheetWindow release];
}

-(void)endSheet:(NSWindow *)sheetWindow {
   [self endSheet:sheetWindow returnCode:-1000];
}

+ (BOOL)allowsAutomaticWindowTabbing {
   return sEdenAllowsAutomaticWindowTabbing;
}

+ (void)setAllowsAutomaticWindowTabbing:(BOOL)flag {
   sEdenAllowsAutomaticWindowTabbing = flag ? YES : NO;
}

+ (NSWindowUserTabbingPreference)userTabbingPreference {
   return NSWindowUserTabbingPreferenceInFullScreen;
}

-(NSWindowTabbingMode)tabbingMode {
   NSNumber *value = objc_getAssociatedObject(self, &kEdenTabbingModeKey);
   return value != nil ? (NSWindowTabbingMode)[value integerValue]
                       : NSWindowTabbingModeAutomatic;
}

-(void)setTabbingMode:(NSWindowTabbingMode)mode {
   objc_setAssociatedObject(self, &kEdenTabbingModeKey,
                            [NSNumber numberWithInteger:(NSInteger)mode],
                            OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

-(NSString *)tabbingIdentifier {
   NSString *identifier = objc_getAssociatedObject(self, &kEdenTabbingIdentifierKey);
   return identifier != nil ? identifier : [self title];
}

-(void)setTabbingIdentifier:(NSString *)identifier {
   objc_setAssociatedObject(self, &kEdenTabbingIdentifierKey, identifier,
                            OBJC_ASSOCIATION_COPY_NONATOMIC);
}

-(NSWindowTabGroup *)tabGroup {
   return _edenWindowGetTabGroup(self);
}

-(NSArray *)tabbedWindows {
   NSWindowTabGroup *group = [self tabGroup];
   if (group == nil || [[group windows] count] <= 1)
      return nil;
   return [group windows];
}

-(void)addTabbedWindow:(NSWindow *)window ordered:(NSWindowOrderingMode)ordered {
   if (window == nil || window == self || [window tabbingMode] == NSWindowTabbingModeDisallowed)
      return;
   NSWindowTabGroup *group = [self tabGroup];
   if (group == nil) {
      group = [[[NSWindowTabGroup alloc] initWithTabbingIdentifier:[self tabbingIdentifier]] autorelease];
      _edenWindowSetTabGroup(self, group);
   }
   if (![[group windows] containsObject:self])
      [group addWindow:self];
   NSInteger index = (NSInteger)[[group windows] indexOfObject:self];
   if (index == NSNotFound)
      index = (NSInteger)[[group windows] count];
   if (ordered == NSWindowBelow)
      [group insertWindow:window atIndex:index];
   else
      [group insertWindow:window atIndex:index + 1];
   [group setSelectedWindow:window];
}

-(void)selectNextTab:(id)sender {
   (void)sender;
   NSWindowTabGroup *group = [self tabGroup];
   NSArray *windows = [group windows];
   if ([windows count] < 2)
      return;
   NSUInteger index = [windows indexOfObject:[group selectedWindow]];
   if (index == NSNotFound)
      index = 0;
   [group setSelectedWindow:[windows objectAtIndex:(index + 1) % [windows count]]];
}

-(void)selectPreviousTab:(id)sender {
   (void)sender;
   NSWindowTabGroup *group = [self tabGroup];
   NSArray *windows = [group windows];
   if ([windows count] < 2)
      return;
   NSUInteger index = [windows indexOfObject:[group selectedWindow]];
   NSUInteger count = [windows count];
   if (index == NSNotFound)
      index = 0;
   [group setSelectedWindow:[windows objectAtIndex:(index + count - 1) % count]];
}

-(void)moveTabToNewWindow:(id)sender {
   (void)sender;
   NSWindowTabGroup *group = [self tabGroup];
   if (group == nil || ![[group windows] containsObject:self])
      return;
   NSRect frame = [self frame];
   [group removeWindow:self];
   [self setFrame:NSOffsetRect(frame, 24.0, -24.0) display:YES];
   [self makeKeyAndOrderFront:nil];
   [[[self contentView] superview] setNeedsDisplay:YES];
}

-(void)mergeAllWindows:(id)sender {
   (void)sender;
   NSArray *windows = [NSArray arrayWithArray:[NSApp windows]];
   for (NSWindow *window in windows) {
      if (window == self || ![window isVisible])
         continue;
      if (([window styleMask] & NSTitledWindowMask) == 0)
         continue;
      if ([window isKindOfClass:[NSPanel class]])
         continue;
      if ([window tabbingMode] == NSWindowTabbingModeDisallowed)
         continue;
      if ([window attachedSheet] != nil)
         continue;
      [self addTabbedWindow:window ordered:NSWindowAbove];
   }
   [[self tabGroup] setSelectedWindow:self];
}

-(void)toggleTabBar:(id)sender {
   (void)sender;
   NSWindowTabGroup *group = [self tabGroup];
   if (group == nil)
      return;
   [group setShouldShowTabBarWithOneItem:![group shouldShowTabBarWithOneItem]];
}

-(void)toggleTabOverview:(id)sender {
   (void)sender;
   NSWindowTabGroup *group = [self tabGroup];
   if (group == nil)
      return;
   [group setOverviewVisible:![group isOverviewVisible]];
}

-(id)windowController {
   return _windowController;
}

-(NSArray *)drawers {
    return _drawers;
}

-(NSInteger)windowNumber {
    return _number;
}

-(NSInteger)gState {
   return 0;
}

-(NSScreen *)screen {
   NSArray  *screens=[NSScreen screens];
   int       i,count=[screens count];
   NSRect    mostRect=NSZeroRect;
   NSScreen *mostScreen=nil;

   for(i=0;i<count;i++){
    NSScreen *check=[screens objectAtIndex:i];
    NSRect    intersect=NSIntersectionRect([check frame],_frame);

    if(intersect.size.width*intersect.size.height>mostRect.size.width*mostRect.size.height){
     mostRect=intersect;
     mostScreen=check;
    }
   }

   return mostScreen;
}

-(NSScreen *)deepestScreen {
   NSScreen *best=nil;
   NSInteger bestDepth=-1;
   for(NSScreen *check in [NSScreen screens]){
    NSInteger depth=(NSInteger)[check depth];
    if(depth>bestDepth){
     bestDepth=depth;
     best=check;
    }
   }
   if(best!=nil)
    return best;
   return [self screen];
}

-(NSColorSpace *)colorSpace {
   if (_colorSpace != nil)
      return _colorSpace;
   NSColorSpace *cs = [[self screen] colorSpace];
   if (cs == nil)
      cs = [[NSScreen mainScreen] colorSpace];
   if (cs == nil)
      cs = [NSColorSpace sRGBColorSpace];
   return cs;
}

-(void)setColorSpace:(NSColorSpace *)newColorSpace {
   if (_colorSpace == newColorSpace)
      return;
   NSColorSpace *retained = [newColorSpace retain];
   [_colorSpace release];
   _colorSpace = retained;
}

-(BOOL)isOnActiveSpace {
   return _isActive || [self isVisible] || _slsWindowID==0;
}

-(NSWindowSharingType)sharingType {
   NSNumber *value=objc_getAssociatedObject(self,&kEdenWindowSharingTypeKey);
   return value!=nil ? [value unsignedIntegerValue] : NSWindowSharingNone;
}

-(void)setSharingType:(NSWindowSharingType)type {
   objc_setAssociatedObject(self,&kEdenWindowSharingTypeKey,[NSNumber numberWithUnsignedInteger:type],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

-(BOOL)isDocumentEdited {
   return _isDocumentEdited;
}

-(BOOL)isZoomed {
    if (_isZoomed)
        return YES;
    NSRect zoomedFrame = [self zoomedFrame];
    return NSEqualRects( _frame, zoomedFrame );
}

-(BOOL)isVisible {
   return _isVisible;
}

-(BOOL)isKeyWindow {
   return ([NSApp keyWindow]==self)?YES:NO;
}

-(BOOL)isMainWindow {
   return ([NSApp mainWindow]==self)?YES:NO;
}

-(BOOL)isMiniaturized {
    return _isMiniaturized;
}

-(BOOL)isMovable {
   NSNumber *value=objc_getAssociatedObject(self,&kEdenWindowMovableKey);
   if(value!=nil)
    return [value boolValue];
   return (_styleMask & NSTitledWindowMask)!=0;
}

-(BOOL)inLiveResize {
   return _isInLiveResize;
}

-(BOOL)canBecomeKeyWindow {
    // The NSWindow implementation returns YES if the window has a title bar or a resize bar, or NO otherwise
    return (_styleMask & (NSTitledWindowMask|NSResizableWindowMask)) != 0;
}

-(BOOL)canBecomeMainWindow {
    // The NSWindow implementation returns YES if the window is visible and has a title bar or a resize mechanism. Otherwise it returns NO
    return [self isVisible] && (_styleMask & (NSTitledWindowMask|NSResizableWindowMask));
}

-(BOOL)canBecomeVisibleWithoutLogin {
   return [objc_getAssociatedObject(self,&kEdenWindowCanBecomeVisibleWithoutLoginKey) boolValue];
}

-(NSWindowCollectionBehavior)collectionBehavior {
   return _collectionBehavior;
}

-(NSWindowAnimationBehavior)animationBehavior {
   return _animationBehavior;
}

-(NSPoint)convertBaseToScreen:(NSPoint)point {
   NSRect frame=[self frame];

   point.x+=frame.origin.x;
   point.y+=frame.origin.y;

   return point;
}

-(NSPoint)convertScreenToBase:(NSPoint)point {
   NSRect frame=[self frame];

   point.x-=frame.origin.x;
   point.y-=frame.origin.y;

   return point;
}

-(NSRect)frameRectForContentRect:(NSRect)contentRect {
   unsigned styleMask=[self styleMask];
   NSRect result=EdenContentLayoutUsesFullFrame(styleMask)
                     ? contentRect
                     : CGOutsetRectForNativeWindowBorder(contentRect,styleMask);
   if (!EdenContentLayoutUsesFullFrame(styleMask) && _toolbar!=nil &&
       [_toolbar _view]!=nil && ![[_toolbar _view] isHidden]) {
      result.size.height+=[[_toolbar _view] frame].size.height;
   }
   return result;
}

-(NSRect)contentRectForFrameRect:(NSRect)frameRect {
   unsigned styleMask=[self styleMask];
   NSRect result=EdenContentLayoutUsesFullFrame(styleMask)
                     ? frameRect
                     : CGInsetRectForNativeWindowBorder(frameRect,styleMask);
   if (!EdenContentLayoutUsesFullFrame(styleMask) && _toolbar!=nil &&
       [_toolbar _view]!=nil && ![[_toolbar _view] isHidden]) {
      result.size.height-=[[_toolbar _view] frame].size.height;
   }
   return result;
}

-(NSRect)constrainFrameRect:(NSRect)rect toScreen:(NSScreen *)screen {
   if ( !screen) return rect;
   if ((_styleMask & NSTitledWindowMask) == 0 ||
       (_styleMask & NSWindowStyleMaskFullScreen) != 0 ||
       _level >= NSMainMenuWindowLevel) {
    return rect;
   }
   NSRect visRect = [screen visibleFrame];
   if (NSIsEmptyRect(visRect))
    return rect;

   if (rect.size.height > visRect.size.height) {
    rect.size.height = visRect.size.height;
   }
   if (NSMaxX(rect) > NSMaxX(visRect)) {
    rect.origin.x = NSMaxX(visRect) - rect.size.width;
   }
   if (NSMinX(rect) < NSMinX(visRect)) {
    rect.origin.x = NSMinX(visRect);
   }
   if (NSMinY(rect) < NSMinY(visRect)) {
    rect.origin.y = NSMinY(visRect);
   }
   if (NSMaxY(rect) > NSMaxY(visRect)) {
    rect.origin.y = NSMaxY(visRect) - rect.size.height;
   }
   return rect;
}

-(NSWindow *)parentWindow {
   return _parentWindow;
}

-(NSArray *)childWindows {
   return _childWindows;
}

-(void)addChildWindow:(NSWindow *)child ordered:(NSWindowOrderingMode)ordered {
   if(_childWindows==nil)
    _childWindows=[NSMutableArray new];

   [_childWindows addObject:child];
   [child setParentWindow:self];
   objc_setAssociatedObject(child,&kEdenWindowParentFrameKey,
                            [NSValue valueWithRect:[self frame]],
                            OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   if (ordered != NSWindowOut)
    [child orderWindow:ordered relativeTo:[self windowNumber]];
}

-(void)removeChildWindow:(NSWindow *)child {
   [child orderOut:nil];
   [child setParentWindow:nil];
   [_childWindows removeObjectIdenticalTo:child];
}

-(void)_parentWindowDidClose:(NSWindow *)parent {
   [self orderOut:nil];
}

-(void)_parentWindowDidActivate:(NSWindow *)parent {
   [self orderWindow:NSWindowAbove relativeTo:[_parentWindow windowNumber]];
}

-(void)_parentWindowDidDeactivate:(NSWindow *)parent {
   [self orderWindow:NSWindowAbove relativeTo:[_parentWindow windowNumber]];
}

-(void)_parentWindowDidMiniaturize:(NSWindow *)parent {
   [self orderOut:nil];
}

-(void)_parentWindowDidChangeFrame:(NSWindow *)parent {
   if(parent==nil)
    return;
   NSRect parentFrame=[parent frame];
   NSValue *oldValue=objc_getAssociatedObject(self,&kEdenWindowParentFrameKey);
   objc_setAssociatedObject(self,&kEdenWindowParentFrameKey,
                            [NSValue valueWithRect:parentFrame],
                            OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   if(oldValue==nil)
    return;
   NSRect oldParentFrame=[oldValue rectValue];
   CGFloat dx=parentFrame.origin.x-oldParentFrame.origin.x;
   CGFloat dy=parentFrame.origin.y-oldParentFrame.origin.y;
   if(dx==0.0 && dy==0.0)
    return;
   NSRect frame=[self frame];
   frame.origin.x+=dx;
   frame.origin.y+=dy;
   [self setFrameOrigin:frame.origin];
}

-(void)_parentWindowDidExitMove:(NSWindow *)parent {
   [self orderWindow:NSWindowAbove relativeTo:[_parentWindow windowNumber]];
}

-(BOOL)acceptsFirstResponder {
   return YES;
}

-(BOOL)makeFirstResponder:(NSResponder *)responder {
   if (responder == nil)
    responder = self;

   if(_firstResponder==responder ||
      ([responder isKindOfClass:[NSControl class]] && _firstResponder==[(NSControl *)responder currentEditor])) {
    [NSPopover _edenNoteFocusedWindow:self];
    return YES;
   }

   NSResponder *oldResponder = _firstResponder;
   if(![oldResponder resignFirstResponder])
    return NO;

   if ([oldResponder respondsToSelector:@selector(inputContext)]) {
    id oldCtx = [(id)oldResponder performSelector:@selector(inputContext)];
    if (oldCtx != nil && [oldCtx respondsToSelector:@selector(deactivate)])
     [oldCtx performSelector:@selector(deactivate)];
   }

   _firstResponder=responder;

   if([_firstResponder becomeFirstResponder]) {
    [NSPopover _edenNoteFocusedWindow:self];
    if ([_firstResponder respondsToSelector:@selector(inputContext)]) {
     id newCtx = [(id)_firstResponder performSelector:@selector(inputContext)];
     if (newCtx != nil && [newCtx respondsToSelector:@selector(activate)])
      [newCtx performSelector:@selector(activate)];
    }
    return YES;
   }

   _firstResponder=self;

   return NO;
}

-(void)makeKeyWindow {
    if(!_hasBeenOnScreen){
        _hasBeenOnScreen=YES;

        // Ref. http://www.cocoadev.com/index.pl?KeyViewLoopGuidelines

        // If there is an initial first responder there is a manual key view loop and we don't calculate one
        if([self initialFirstResponder]!=nil)
            [self makeFirstResponder:[self initialFirstResponder]];
        else {
            // otherwise calculate one and set the first responder
            if ([self autorecalculatesKeyViewLoop]) {
                [self recalculateKeyViewLoop];
            }
            if([self firstResponder]==self)
                [self makeFirstResponder:[_contentView nextValidKeyView]];
        }
    }
}

-(void)makeMainWindow {
   [self becomeMainWindow];
}

static void _invalidateSubtreeForKeyState(NSView *view) {
    if (view == nil)
        return;
    [view setNeedsDisplay:YES];
    for (NSView *sub in [view subviews]) {
        _invalidateSubtreeForKeyState(sub);
    }
}

-(void)becomeKeyWindow {

    // become key
    [self makeKeyWindow];

   if([self isKeyWindow]) // if we don't return early we may resign ourself
    return;

// Become key window before the previous key window resigns so that the new key window is valid
// before NSWindowDidResignKeyNotification is sent.
   NSWindow *keyWindow=[NSApp keyWindow];

   [NSApp _setKeyWindow:self];
   if (_slsConnection != 0 && _slsWindowID != 0)
       SLSWindowPerformWMAction(_slsConnection, _slsWindowID, 16u, 0, 0, NULL);
   [NSPopover _edenNoteFocusedWindow:self];

   [keyWindow resignKeyWindow];

   if(_firstResponder!=self && [_firstResponder respondsToSelector:_cmd])
    [_firstResponder performSelector:_cmd];

   /* Repaint only the titlebar strip on _backgroundView (never a full-frame
    * wipe), while marking _contentView subviews for active/inactive tinting
    * into the offscreen staging surface. */
   [self _updateVisualEffectBackdrop];
   [self _invalidateTitlebar];
   if (![self _hasGLContent])
       _invalidateSubtreeForKeyState(_contentView);
   [self _updatePlatformShadow];
   [self postNotificationName:NSWindowDidBecomeKeyNotification];
}

-(void)resignKeyWindow {
   if(_firstResponder!=self && [_firstResponder respondsToSelector:_cmd])
    [_firstResponder performSelector:_cmd];

   [self _updateVisualEffectBackdrop];
   [self _invalidateTitlebar];
   if (![self _hasGLContent])
       _invalidateSubtreeForKeyState(_contentView);
   [self _updatePlatformShadow];
   [self postNotificationName:NSWindowDidResignKeyNotification];
}

-(void)becomeMainWindow {
    if([self isMainWindow])
        return;

    NSWindow *mainWindow=[NSApp mainWindow];
    [NSApp _setMainWindow:self];
    [mainWindow resignMainWindow];

    [self _updateVisualEffectBackdrop];
    [self _invalidateTitlebar];
    if (![self _hasGLContent])
        _invalidateSubtreeForKeyState(_contentView);
    [self _updatePlatformShadow];
    [self postNotificationName:NSWindowDidBecomeMainNotification];
}

-(void)resignMainWindow {
    [self _updateVisualEffectBackdrop];
    [self _invalidateTitlebar];
    if (![self _hasGLContent])
        _invalidateSubtreeForKeyState(_contentView);
    [self _updatePlatformShadow];
    [self postNotificationName:NSWindowDidResignMainNotification];
}

- (NSTimeInterval)animationResizeTime:(NSRect)frame {
    return 0.20;
}

-(void)selectNextKeyView:sender {
   if([_firstResponder isKindOfClass:[NSView class]]){
    NSView *view=(NSView *)_firstResponder;

    [self selectKeyViewFollowingView:view];
   }
}

-(void)selectPreviousKeyView:sender {
   if([_firstResponder isKindOfClass:[NSView class]]){
    NSView *view=(NSView *)_firstResponder;

    [self selectKeyViewPrecedingView:view];
   }
}

-(void)selectKeyViewFollowingView:(NSView *)view {
   NSView *next=[view nextValidKeyView];

   [self makeFirstResponder:next];
}

-(void)selectKeyViewPrecedingView:(NSView *)view {
   NSView *next=[view previousValidKeyView];

   [self makeFirstResponder:next];
}

-(void)recalculateKeyViewLoopIfNeeded {
    if(YES){
      //  _needsKeyViewLoop=NO;

        NSArray *sorted=[_NSKeyViewPosition sortedKeyViewPositionsWithView:_contentView];
        NSUInteger i,count=[sorted count];

        for(i=0;i<count;i++){
            _NSKeyViewPosition *position=[sorted objectAtIndex:i];

            if(i+1<count){
                [[position view] setNextKeyView:[[sorted objectAtIndex:i+1] view]];
            }
            else {
                [[position view] setNextKeyView:[[sorted objectAtIndex:0] view]];
            }
        }
    }
}

-(void)recalculateKeyViewLoop {
    //_needsKeyViewLoop=YES;
    // This should be deferred
    [self recalculateKeyViewLoopIfNeeded];
}

-(NSSelectionDirection)keyViewSelectionDirection {
   return NSDirectSelection;
}

- (void)disableKeyEquivalentForDefaultButtonCell {
    _defaultButtonCellKeyEquivalentDisabled = YES;
}

- (void)enableKeyEquivalentForDefaultButtonCell {
    _defaultButtonCellKeyEquivalentDisabled = NO;
}

-(NSText *)fieldEditor:(BOOL)create forObject:object {
   NSTextView *newFieldEditor = nil;
   if([_delegate respondsToSelector:@selector(windowWillReturnFieldEditor:toObject:)])
      newFieldEditor = [_delegate windowWillReturnFieldEditor:self toObject:object];

   if(create && newFieldEditor == nil && _sharedFieldEditor == nil)
      newFieldEditor = _sharedFieldEditor = [[NSTextView alloc] init];

   if (newFieldEditor)
      _currentFieldEditor = newFieldEditor;
   else
      _currentFieldEditor = _sharedFieldEditor;

   if (_currentFieldEditor) {
      [_currentFieldEditor setHorizontallyResizable:NO];
      [_currentFieldEditor setVerticallyResizable:NO];
      [_currentFieldEditor setFieldEditor:YES];
      [_currentFieldEditor setAutoresizingMask:NSViewWidthSizable|NSViewHeightSizable];
   }

   return _currentFieldEditor;
}

-(void)endEditingFor:object {
   (void)object;
   if (_currentFieldEditor) {
      if ((NSResponder *)_currentFieldEditor == _firstResponder) {
         _firstResponder = self;
         [_currentFieldEditor resignFirstResponder];
      }
      [_currentFieldEditor setDelegate:nil];
      [_currentFieldEditor removeFromSuperview];
      [_currentFieldEditor setString:@""];
      _currentFieldEditor = nil;
   }
}

-(void)disableScreenUpdatesUntilFlush {
   [self disableFlushWindow];
   _flushNeeded=YES;
}

-(void)useOptimizedDrawing:(BOOL)flag {
   _useOptimizedDrawing=flag;
}

-(BOOL)viewsNeedDisplay {
   return _viewsNeedDisplay;
}

-(void)setViewsNeedDisplay:(BOOL)flag {
   if(flag && !_viewsNeedDisplay){
    // NSApplication does a _displayAllWindowsIfNeeded before every event, but there are some things which wont generate
    // an event such as performOnMainThread, so we do the callout here too. There is probably a better way to do this
       [[NSRunLoop currentRunLoop] cancelPerformSelector:@selector(_displayAllWindowsIfNeeded) target:NSApp argument:nil]; // Be sure we don't accumulate unneeded perform operations
       [[NSRunLoop currentRunLoop] performSelector:@selector(_displayAllWindowsIfNeeded) target:NSApp argument:nil order:0 modes:[NSArray arrayWithObjects:NSDefaultRunLoopMode, NSModalPanelRunLoopMode, NSEventTrackingRunLoopMode, nil]];
       if (NSApp != nil)
           [NSApp _wakeUp];
   }
    _viewsNeedDisplay=flag;
}

-(void)disableFlushWindow {
   _flushDisabled++;
}

-(void)enableFlushWindow {
   _flushDisabled--;
}

static char kEdenWindowAppearanceFlushSigKey;
static char kEdenWindowDrawnAppearanceSigKey;

-(BOOL)_edenHasFreshAppearanceFlush {
    NSNumber *sig = objc_getAssociatedObject(self, &kEdenWindowAppearanceFlushSigKey);
    return sig != nil && [sig unsignedLongLongValue] == _edenWindowAppearanceSignature(self);
}

-(void)_edenInvalidateAppearanceFlush {
    objc_setAssociatedObject(self, &kEdenWindowAppearanceFlushSigKey, nil,
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

-(void)_edenNoteRedrawFromView:(NSView *)view rect:(NSRect)rect {
    if (view == nil)
        return;
    NSRect drawn = [view convertRect:rect toView:nil];
    NSRect winBounds = NSMakeRect(0.0, 0.0, _frame.size.width, _frame.size.height);
    NSRect clipped = NSIntersectionRect(drawn, winBounds);
    if (!NSIsEmptyRect(clipped)) {
        _EdenWindowDoubleBufferState *st = [self _doubleBufferState];
        if (st->hasPendingDirty)
            st->pendingDirtyLogical = NSUnionRect(st->pendingDirtyLogical, clipped);
        else {
            st->pendingDirtyLogical = clipped;
            st->hasPendingDirty = YES;
        }
    }
    if (_contentView == nil || _backgroundView == nil)
        return;
    NSRect contentRect = [_contentView convertRect:[_contentView bounds] toView:nil];
    NSRect frameRect = [_backgroundView convertRect:[_backgroundView bounds] toView:nil];
    if (!NSContainsRect(drawn, contentRect) && !NSContainsRect(drawn, frameRect))
        return;
    uint64_t sig = _edenWindowAppearanceSignature(self);
    objc_setAssociatedObject(self, &kEdenWindowDrawnAppearanceSigKey,
                             [NSNumber numberWithUnsignedLongLong:sig],
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

-(void)flushWindow {
    if(_flushDisabled > 0)
        _flushNeeded=YES;
    else {
        _flushNeeded=NO;

        /* E9 stage trace: opt-in only, so ordinary AppKit runs stay quiet. */
        if(getenv("RV_E9_TRACE") != NULL)
            NSLog(@"E9-FLUSH window=%ld", (long)_number);

        if(!([self isOpaque] && [_contentView isKindOfClass:[NSOpenGLView class]] && [_contentView isOpaque])) {
            if(_slsConnection != 0 && _slsWindowID != 0 && _isVisible) {
                [self _syncFrameFromSkyLight];
            }
            O2ContextFlush(_context);
            CGRect dirtyRect = _appkit_window_logical_to_skylight_local_rect(
                _frame.size, (double)[self backingScaleFactor]);
            BOOL swapped = NO;
            BOOL presented = [self _presentStagingSurfaceToIOSurfaceReturningDirtyRect:&dirtyRect
                                                                               swapped:&swapped];
            if(_slsConnection != 0 && _slsWindowID != 0 && _isVisible) {
                if (swapped && _ioSurface != NULL) {
                    SLSSetWindowSurfaceInRect(_slsConnection, _slsWindowID,
                                              (IOSurfaceRef)_ioSurface, dirtyRect);
                } else if (presented) {
                    SLSFlushWindow(_slsConnection, _slsWindowID, NULL, dirtyRect);
                }
                /* Only remember the appearance of content actually drawn;
                 * a flush with stale pixels must not look up to date. */
                NSNumber *drawn =
                    objc_getAssociatedObject(self, &kEdenWindowDrawnAppearanceSigKey);
                objc_setAssociatedObject(self, &kEdenWindowAppearanceFlushSigKey, drawn,
                                         OBJC_ASSOCIATION_RETAIN_NONATOMIC);
            }
        }
    }
}

extern int CGLCopyContextFramebufferBGRA(void *context, uint32_t *dst, int dst_w, int dst_h, int dst_stride_px);
extern void CGNativeBorderFrameWidthsForStyle(unsigned styleMask, CGFloat *top, CGFloat *left,
                                              CGFloat *bottom, CGFloat *right);

__attribute__((visibility("default")))
BOOL _appkit_gl_compute_blit_rect(int surfW, int surfH, int stridePx, unsigned styleMask, double backingScale, int *outX, int *outY, int *outW, int *outH);
BOOL _appkit_gl_compute_blit_rect(int surfW, int surfH, int stridePx,
                                  unsigned styleMask, double backingScale,
                                  int *outX, int *outY, int *outW, int *outH) {
    if (surfW <= 0 || surfH <= 0 || stridePx < surfW ||
        surfW > 16384 || surfH > 16384 || stridePx > 32768) {
        if (outX) *outX = 0;
        if (outY) *outY = 0;
        if (outW) *outW = 0;
        if (outH) *outH = 0;
        return NO;
    }
    double scale = (backingScale >= 1.0) ? backingScale : 1.0;
    if (scale > 4.0)
        scale = 4.0;
    CGFloat top = 0, left = 0, bottom = 0, right = 0;
    CGNativeBorderFrameWidthsForStyle(styleMask, &top, &left, &bottom, &right);
    int dstX = (int)llround((double)left * scale);
    int dstY = (int)llround((double)top * scale);
    if (dstX < 0 || dstX >= surfW)
        dstX = 0;
    if (dstY < 0 || dstY >= surfH)
        dstY = 0;
    int dstW = surfW - dstX;
    int dstH = surfH - dstY;
    if (dstW <= 0 || dstH <= 0)
        return NO;
    if (outX) *outX = dstX;
    if (outY) *outY = dstY;
    if (outW) *outW = dstW;
    if (outH) *outH = dstH;
    return YES;
}

-(void)_edenBlitGLContext:(void *)glContext {
    if (glContext == NULL)
        return;
    [self createCGContextIfNeeded];
    if (_ioSurface == NULL)
        return;
    IOSurfaceRef surf = (IOSurfaceRef)_ioSurface;
    CFRetain(surf);
    if (IOSurfaceLock(surf, 0, NULL) == KERN_SUCCESS) {
        uint32_t *base = (uint32_t *)IOSurfaceGetBaseAddress(surf);
        int sw = (int)IOSurfaceGetWidth(surf);
        int sh = (int)IOSurfaceGetHeight(surf);
        size_t bpr = IOSurfaceGetBytesPerRow(surf);
        int stride_px = (int)(bpr / 4);
        int dstX = 0, dstY = 0, dstW = 0, dstH = 0;
        if (base != NULL && bpr >= (size_t)sw * 4 &&
            _appkit_gl_compute_blit_rect(sw, sh, stride_px, _styleMask,
                                         (double)[self backingScaleFactor],
                                         &dstX, &dstY, &dstW, &dstH) &&
            dstX >= 0 && dstY >= 0 && dstX + dstW <= sw && dstY + dstH <= sh) {
            uint32_t *dstPtr = base + (size_t)dstY * (size_t)stride_px + (size_t)dstX;
            int rc = CGLCopyContextFramebufferBGRA(glContext, dstPtr, dstW, dstH, stride_px);
            if (rc == 0 && dstX > 0) {
                for (int y = dstY; y < dstY + dstH; y++) {
                    uint32_t *row = base + (size_t)y * (size_t)stride_px;
                    uint32_t edgePx = row[dstX];
                    for (int x = 0; x < dstX; x++) {
                        row[x] = edgePx;
                    }
                }
            }
            if (rc == 0)
                [self _setHasGLContent:YES];
            if (rc == 0 && _context != nil && [_context respondsToSelector:@selector(surface)]) {
                O2Surface *staging = [_context surface];
                if (staging != nil) {
                    O2SurfaceLock(staging);
                    uint8_t *stgBase = (uint8_t *)O2SurfaceGetPixelBytes(staging);
                    size_t stgW = O2SurfaceGetWidth(staging);
                    size_t stgH = O2SurfaceGetHeight(staging);
                    size_t stgBpr = O2SurfaceGetBytesPerRow(staging);
                    size_t copyW = (size_t)sw < stgW ? (size_t)sw : stgW;
                    size_t rowBytes = copyW * 4;
                    if (stgBase != NULL && stgBpr >= rowBytes && bpr >= rowBytes) {
                        int yEnd = dstY + dstH;
                        if ((size_t)yEnd > stgH)
                            yEnd = (int)stgH;
                        for (int y = dstY; y < yEnd; y++) {
                            memcpy(stgBase + (size_t)y * stgBpr,
                                   (const uint8_t *)base + (size_t)y * bpr, rowBytes);
                        }
                    }
                    O2SurfaceUnlock(staging);
                }
            }
        }
        IOSurfaceUnlock(surf, 0, NULL);
    }
    CFRelease(surf);
    [self _attachIOSurfaceIfNeeded];
    if (_slsConnection != 0 && _slsWindowID != 0 && _isVisible) {
        SLSFlushWindow(_slsConnection, _slsWindowID, NULL,
                       _appkit_window_logical_to_skylight_local_rect(
                           _frame.size, (double)[self backingScaleFactor]));
    }
}

-(void)flushWindowIfNeeded {
   if(_flushNeeded)
    [self flushWindow];
}

-(void)updateConstraintsIfNeeded {
   if(_contentView != nil)
    [_contentView updateConstraintsForSubtreeIfNeeded];
   else if(_backgroundView != nil)
    [_backgroundView updateConstraintsForSubtreeIfNeeded];
}

-(void)layoutIfNeeded {
   [self updateConstraintsIfNeeded];
   if(_backgroundView != nil)
    [_backgroundView layoutSubtreeIfNeeded];
}

static void _clearSubtreeNeedsDisplay(NSView *view) {
    if (view == nil)
        return;
    [view setNeedsDisplay:NO];
    for (NSView *sub in [view subviews]) {
        _clearSubtreeNeedsDisplay(sub);
    }
}

-(void)displayIfNeeded {
   [self layoutIfNeeded];
   if([self isVisible] && ![self isMiniaturized] && [self viewsNeedDisplay]){
    NSAutoreleasePool *pool=[NSAutoreleasePool new];
    BOOL fullFrameRedraw = (_backgroundView != nil && [_backgroundView _needsFullDisplay]);

    if ([NSGraphicsContext quartzDebuggingIsEnabled] == YES) {

        // Show all the views getting redrawn
       [NSGraphicsContext setQuartzDebugMode: YES];
       [self disableFlushWindow];
       if (fullFrameRedraw)
        [_backgroundView display];
       else
        [_backgroundView displayIfNeeded];
       [self enableFlushWindow];
       [self flushWindowIfNeeded];
    }

    [NSGraphicsContext setQuartzDebugMode: NO];

    [self disableFlushWindow];
    if (fullFrameRedraw) {
     [_backgroundView display];
     _clearSubtreeNeedsDisplay(_backgroundView);
    } else {
     [_backgroundView displayIfNeeded];
    }
    [self enableFlushWindow];
    [self flushWindowIfNeeded];
    [self setViewsNeedDisplay:NO];
    [pool release];
   }
}

-(void)display {
   [self layoutIfNeeded];
/* FIXME: See Issue #405, display when the window is not visible causes layout problems (maybe the underlying Win32 window doesnt exist and we're not getting resize feedback messages?), so there is a problem. The fix is to not display when we aren't visible, displayIfNeeded does this already so it makes sense. The underlying problem should be fixed too though.
 */
   if([self isVisible]){
    NSAutoreleasePool *pool=[NSAutoreleasePool new];

    if ([NSGraphicsContext quartzDebuggingIsEnabled] == YES) {

        // Show all the views getting redrawn
       [NSGraphicsContext setQuartzDebugMode: YES];
       [self disableFlushWindow];
       [_backgroundView display];
       [self enableFlushWindow];
       [self flushWindowIfNeeded];
    }

    [NSGraphicsContext setQuartzDebugMode: NO];

    [self disableFlushWindow];
    [_backgroundView display];
    _clearSubtreeNeedsDisplay(_backgroundView);
    [self enableFlushWindow];
    [self flushWindowIfNeeded];
    [self setViewsNeedDisplay:NO];
    [pool release];
   }
   else {
    // If we were asked to display and weren't visible, mark it for display
    [_backgroundView setNeedsDisplay:YES];
}
}

-(void)invalidateShadow {
   [self _updatePlatformShadow];
}

-(void)cacheImageInRect:(NSRect)rect {
   NSView *view=_contentView != nil ? _contentView : (NSView *)_backgroundView;
   if(view==nil)
    return;
   NSBitmapImageRep *rep=[view bitmapImageRepForCachingDisplayInRect:rect];
   if(rep==nil)
    return;
   [view cacheDisplayInRect:rect toBitmapImageRep:rep];
   NSDictionary *state=[NSDictionary dictionaryWithObjectsAndKeys:
                         rep,@"image",
                         [NSValue valueWithRect:rect],@"rect",
                         nil];
   objc_setAssociatedObject(self,&kEdenWindowCachedImageKey,state,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

-(void)restoreCachedImage {
   NSDictionary *state=objc_getAssociatedObject(self,&kEdenWindowCachedImageKey);
   if(state==nil)
    return;
   NSBitmapImageRep *rep=[state objectForKey:@"image"];
   NSRect rect=[[state objectForKey:@"rect"] rectValue];
   NSView *view=_contentView != nil ? _contentView : (NSView *)_backgroundView;
   if(view==nil || rep==nil)
    return;
   if([view lockFocusIfCanDraw]){
    [rep drawInRect:rect];
    [view unlockFocus];
   }
}

-(void)discardCachedImage {
   objc_setAssociatedObject(self,&kEdenWindowCachedImageKey,nil,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

-(BOOL)areCursorRectsEnabled {
   return (_cursorRectsDisabled<=0)?YES:NO;
}

-(void)disableCursorRects {
   _cursorRectsDisabled++;
   if(_cursorRectsDisabled==1)
    [self _invalidateTrackingAreas];
}

-(void)enableCursorRects {
   _cursorRectsDisabled--;
   if(_cursorRectsDisabled==0)
    [self _invalidateTrackingAreas];
}

-(void)discardCursorRects {
   [[self _backgroundView] discardCursorRects];
   [self _invalidateTrackingAreas];
}

// and it means that. No [[self _backgroundView] resetCursorRects] and trusting in
// recursion through the view hierarchy.
-(void)_resetCursorRectsInView:(NSView *)view {
   NSArray *subviews=[view subviews];
   int      i,count=[subviews count];

   for(i=0;i<count;i++)
    [self _resetCursorRectsInView:[subviews objectAtIndex:i]];

   [view resetCursorRects];
}

-(void)resetCursorRects {
   [self discardCursorRects];
   [self _resetCursorRectsInView:_backgroundView];
   [self _invalidateTrackingAreas];
}

-(void)invalidateCursorRectsForView:(NSView *)view {
   [view discardCursorRects];
   [self _resetCursorRectsInView:view];
   [self _invalidateTrackingAreas];
}

// This shall be received in case of
// - -[NSWindows areCursorRectsEnabled] changes
// - -[NSApplication isActive] changes
// - the number or TrackingAreas has changed
// - a property of one of the TrackingAreas has changed
// - a frame of this window or one the relevant views has changed.
-(void)_invalidateTrackingAreas {
   // Rebuild it on demand.
   [_trackingAreas release];
   _trackingAreas=nil;
}

// Never send this directly, except you actually need _trackingAreas.
-(void)_resetTrackingAreas {
   if(_trackingAreas==nil){
    NSInteger count;
    BOOL toolTipsAllowed=[[NSApplication sharedApplication] isActive] ||
                         [self allowsToolTipsWhenApplicationIsInactive];

    NSMutableArray *collectedAreas=[[NSMutableArray alloc] init];
    [[self _backgroundView] _collectTrackingAreasForWindowInto:collectedAreas];
    _trackingAreas=collectedAreas;

    count=[_trackingAreas count];
    while(--count>=0){
     NSTrackingArea *area=[_trackingAreas objectAtIndex:count];

     if((_cursorRectsDisabled>0 && [area options]&NSTrackingCursorUpdate) ||
        ([area _isToolTip] && !toolTipsAllowed))
      [_trackingAreas removeObjectAtIndex:count];
    }

    if(!toolTipsAllowed){
     // We have to do this here as Area handling won't even recignize ToolTips now.
     NSToolTipWindow *toolTipWindow=[NSToolTipWindow sharedToolTipWindow];

     [NSObject cancelPreviousPerformRequestsWithTarget:toolTipWindow selector:@selector(orderFront:) object:nil];
     [toolTipWindow orderOut:nil];
    }
   }
}

static char kEdenWindowClosingKey;
static char kEdenMouseDownViewKey;

-(BOOL)_edenIsClosing {
   return objc_getAssociatedObject(self, &kEdenWindowClosingKey) != nil;
}

-(void)_edenClose:(id)sender {
    (void)sender;
    if ([self _edenIsClosing])
        return;
    objc_setAssociatedObject(self, &kEdenWindowClosingKey, @YES, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    [self retain];
    [self _edenFinishClosingWindow];
    if (_releaseWhenClosed)
        [self autorelease];
    objc_setAssociatedObject(self, &kEdenWindowClosingKey, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    [self release];
}

-(void)_edenFinishClosingWindow {
    NSArray *sheetList = objc_getAssociatedObject(self, &kEdenSheetListKey);
    for (NSWindow *sheet in [NSArray arrayWithArray:sheetList]) {
        if ([sheet isVisible])
            [sheet orderOut:nil];
    }

    [self postNotificationName:NSWindowWillCloseNotification];

    [self orderOut:nil];

    [_childWindows makeObjectsPerformSelector:@selector(_parentWindowDidClose:) withObject:self];
    [_drawers makeObjectsPerformSelector:@selector(parentWindowDidClose:) withObject:self];

    if(_slsConnection != 0 && _slsWindowID != 0) {
        SLSOrderWindow(_slsConnection, _slsWindowID, kCGSOrderOut, 0);
        SLSReleaseWindow(_slsConnection, _slsWindowID);
        _slsWindowID = 0;
    }

    [[NSNotificationCenter defaultCenter] postNotificationName:@"NSWindowDidCloseNotification" object:self];
    [NSApp _removeWindow:self];

    NSWindowController *controller=_windowController;
    if(controller != nil && [controller respondsToSelector:@selector(_windowDidClose)])
        [controller performSelector:@selector(_windowDidClose)];
}

-(void)close {
    [self _edenClose:nil];
}

-(void)center {
   NSRect    frame=[self frame];
   NSScreen *screen=[self screen];
   NSRect    screenFrame;

   if(screen==nil)
    screen=[[NSScreen screens] objectAtIndex:0];

   screenFrame=[screen frame];

   frame.origin.x=floor(screenFrame.origin.x+screenFrame.size.width/2-frame.size.width/2);
   frame.origin.y=floor(screenFrame.origin.y+screenFrame.size.height/2-frame.size.height/2);

   [self setFrame:frame display:YES];
}

-(void)orderWindow:(NSWindowOrderingMode)place relativeTo:(NSInteger)relativeTo {
   static unsigned g_orderSeq=0;

   switch(place){
    case NSWindowAbove:
     [self update];

     _isVisible=YES;
     _orderSeq=++g_orderSeq;
     [self _updateWSState];
     [self _updateVisualEffectBackdrop];
     [self displayIfNeeded];
     if (![self _isIOSurfaceAttached])
         [self display];
     [self _attachIOSurfaceIfNeeded];
     if(_slsConnection != 0 && _slsWindowID != 0) {
         SLSOrderWindow(_slsConnection, _slsWindowID, kCGSOrderAbove, (CGSWindowID)relativeTo);
         SLSFlushWindow(_slsConnection, _slsWindowID, NULL,
                        _appkit_window_logical_to_skylight_local_rect(
                            _frame.size, (double)[self backingScaleFactor]));
     }
     if(![self isKindOfClass:[NSPanel class]] && ![self isExcludedFromWindowsMenu] && (_styleMask & NSAppKitPrivateWindow) == 0) {
         [NSApp changeWindowsItem:self title:_title filename:NO];
     }

     break;

    case NSWindowBelow:
     [self update];

     _isVisible=YES;
     [self _updateWSState];
     [self _updateVisualEffectBackdrop];
     [self displayIfNeeded];
     if (![self _isIOSurfaceAttached])
         [self display];
     [self _attachIOSurfaceIfNeeded];
     if(_slsConnection != 0 && _slsWindowID != 0) {
         SLSOrderWindow(_slsConnection, _slsWindowID, kCGSOrderBelow, (CGSWindowID)relativeTo);
         SLSFlushWindow(_slsConnection, _slsWindowID, NULL,
                        _appkit_window_logical_to_skylight_local_rect(
                            _frame.size, (double)[self backingScaleFactor]));
     }
     if(![self isKindOfClass:[NSPanel class]] && ![self isExcludedFromWindowsMenu] && (_styleMask & NSAppKitPrivateWindow) == 0) {
       [NSApp changeWindowsItem:self title:_title filename:NO];
     }
     break;

    case NSWindowOut:
     _isVisible=NO;
     if ([NSApp keyWindow] == self) {
       [NSApp _setKeyWindow:nil];
       [self resignKeyWindow];
     }
     if ([NSApp mainWindow] == self) {
       [NSApp _setMainWindow:nil];
       [self resignMainWindow];
     }
     [self _releaseBackSurfaceForIdleOrHide];
     if(_slsConnection != 0 && _slsWindowID != 0)
         SLSOrderWindow(_slsConnection, _slsWindowID, kCGSOrderOut, 0);
     if (![self isKindOfClass:[NSPanel class]] && (_styleMask & NSAppKitPrivateWindow) == 0) {
       [NSApp removeWindowsItem:self];
     }
     break;
   }

   if (place != NSWindowOut && _sheetContext != nil) {
      NSWindow *sheet = [_sheetContext sheet];
      if (sheet != nil && sheet != self) {
         [self _setSheetOrigin];
         [sheet orderWindow:NSWindowAbove relativeTo:[self windowNumber]];
      }
   }

   [NSApp _edenPostOcclusionStateIfChanged];
}

-(void)orderFrontRegardless {
   [self orderWindow:NSWindowAbove relativeTo:0];
}

-(unsigned)_orderSeq {
   return _orderSeq;
}

-(NSPoint)mouseLocationOutsideOfEventStream {
   return [self convertScreenToBase:[NSEvent mouseLocation]];
}

-(NSEvent *)currentEvent {
    return [NSApp currentEvent];
}

-(NSEvent *)nextEventMatchingMask:(NSUInteger)mask {
   return [self nextEventMatchingMask:mask untilDate:[NSDate distantFuture]
      inMode:NSEventTrackingRunLoopMode dequeue:YES];
}

-(void) captureEvents {
}

-(NSEvent *)nextEventMatchingMask:(NSUInteger)mask untilDate:(NSDate *)untilDate inMode:(NSString *)mode dequeue:(BOOL)dequeue {
   NSEvent *event;

// this should get migrated down into event queue

   [self captureEvents]; // what does this do?

   do {
    event=[NSApp nextEventMatchingMask:mask untilDate:untilDate inMode:mode dequeue:dequeue];
    if(event==nil)
     return nil;

   }while(!(mask&NSEventMaskFromType([event type])));

   return event;
}

-(void)discardEventsMatchingMask:(NSUInteger)mask beforeEvent:(NSEvent *)event {
   if(mask==0)
    return;
   NSEvent *discarded;
   while((discarded=[self nextEventMatchingMask:mask untilDate:[NSDate distantPast] inMode:NSDefaultRunLoopMode dequeue:YES])!=nil){
    if(event!=nil && [discarded timestamp]>=[event timestamp]){
     [NSApp postEvent:discarded atStart:YES];
     break;
    }
    if([discarded window]!=self && [discarded window]!=nil){
     [NSApp postEvent:discarded atStart:YES];
     break;
    }
   }
}

static char kEdenActiveCursorRectKey;

-(void)_edenUpdateCursorForWindowPoint:(NSPoint)windowPoint {
    if (_cursorRectsDisabled > 0)
        return;
    NSView *hit = [_backgroundView hitTest:windowPoint];
    NSCursor *cursor = nil;
    for (NSView *v = hit; v != nil; v = [v superview]) {
        cursor = [v _edenCursorForWindowPoint:windowPoint];
        if (cursor != nil)
            break;
    }
    BOOL hadActive = [objc_getAssociatedObject(self, &kEdenActiveCursorRectKey) boolValue];
    NSCursor *cur = [NSCursor currentCursor];
    if (cursor != nil) {
        objc_setAssociatedObject(self, &kEdenActiveCursorRectKey, [NSNumber numberWithBool:YES], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        [cursor set];
    } else if (hadActive || (cur != nil && cur != [NSCursor arrowCursor])) {
        objc_setAssociatedObject(self, &kEdenActiveCursorRectKey, [NSNumber numberWithBool:NO], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        [[NSCursor arrowCursor] set];
    }
}

-(void)sendEvent:(NSEvent *)event {

    // Some events can cause our window to be destroyed
    // So make sure self lives at least through this current run loop...
    [[self retain] autorelease];

    if (_sheetContext != nil) {
        NSEventType et = [event type];
        if (et == NSLeftMouseDown || et == NSRightMouseDown ||
            et == NSKeyDown || et == NSOtherMouseDown) {
            NSBeep();
            return;
        }
    }

    if (_slsConnection != 0 && _slsWindowID != 0) {
        NSEventType et = [event type];
        if (et == NSLeftMouseDown || et == NSLeftMouseUp || et == NSLeftMouseDragged ||
            et == NSMouseMoved || et == NSRightMouseDown || et == NSOtherMouseDown) {
            [self _syncFrameFromSkyLight];
        }
    }

    if (_sheetContext != nil) {
        NSView *view = [_backgroundView hitTest:[event locationInWindow]];

        // Pretend that the event goes to the toolbar's view, no matter where it really is.
        // Could cause problems if custom views wanted to do something while the palette is running;
        // however they shouldn't be doing that!
        if ([[self toolbar] customizationPaletteIsRunning] &&
            (view == [[self toolbar] _view] || [[[[self toolbar] _view] subviews] containsObject:view])) {
            switch ([event type]) {
                case NSLeftMouseDown:
                    [[[self toolbar] _view] mouseDown:event];
                    break;

                case NSLeftMouseUp:
                    [[[self toolbar] _view] mouseUp:event];
                    break;

                case NSLeftMouseDragged:
                    [[[self toolbar] _view] mouseDragged:event];
                    break;

                default:
                    break;
            }
            return;
        }
        else if ([event type] == NSPlatformSpecific){
            //[self _setSheetOriginAndFront];
            return;
        }
    }

    BOOL shouldValidateToolbarItems = YES;
    // OK let's see if anyone else wants it
   switch([event type]){

    case NSLeftMouseDown:{
        NSView *view=[_backgroundView hitTest:[event locationInWindow]];

        if([view acceptsFirstResponder]){
            [self makeFirstResponder:view];
        }

        _mouseDownLocationInWindow=[event locationInWindow];
        objc_setAssociatedObject(self, &kEdenMouseDownViewKey, view, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        // Event goes to view, not first responder
        [view mouseDown:event];
     }
     break;

    case NSLeftMouseUp:{
        NSView *downView = [objc_getAssociatedObject(self, &kEdenMouseDownViewKey) retain];
        objc_setAssociatedObject(self, &kEdenMouseDownViewKey, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        if (downView != nil && [downView window] == self) {
            [downView mouseUp:event];
        } else {
            [[_backgroundView hitTest:_mouseDownLocationInWindow] mouseUp:event];
        }
        [downView release];
        _mouseDownLocationInWindow=NSMakePoint(NAN,NAN);
        [self _edenUpdateCursorForWindowPoint:[event locationInWindow]];
     }
     break;

    case NSRightMouseDown:
      _mouseDownLocationInWindow=[event locationInWindow];
     [[_backgroundView hitTest:[event locationInWindow]] rightMouseDown:event];
     break;

    case NSRightMouseUp:
     [[_backgroundView hitTest:_mouseDownLocationInWindow] rightMouseUp:event];
     _mouseDownLocationInWindow=NSMakePoint(NAN,NAN);
     break;

    case NSMouseMoved:{
      NSView *hit=[_backgroundView hitTest:[event locationInWindow]];

      if(hit==nil)
       [self mouseMoved:event];
      else
       [hit mouseMoved:event];
      [self _edenUpdateCursorForWindowPoint:[event locationInWindow]];
     }
     break;

    case NSLeftMouseDragged:{
        NSView *downView = objc_getAssociatedObject(self, &kEdenMouseDownViewKey);
        if (downView != nil && [downView window] == self) {
            [downView mouseDragged:event];
        } else {
            [[_backgroundView hitTest:_mouseDownLocationInWindow] mouseDragged:event];
        }
     }
     break;

    case NSRightMouseDragged:
     [[_backgroundView hitTest:_mouseDownLocationInWindow] rightMouseDragged:event];
     break;

    case NSOtherMouseDown:
     _mouseDownLocationInWindow=[event locationInWindow];
     [[_backgroundView hitTest:[event locationInWindow]] otherMouseDown:event];
     break;

    case NSOtherMouseUp:
     [[_backgroundView hitTest:_mouseDownLocationInWindow] otherMouseUp:event];
     _mouseDownLocationInWindow=NSMakePoint(NAN,NAN);
     break;

    case NSOtherMouseDragged:
     [[_backgroundView hitTest:_mouseDownLocationInWindow] otherMouseDragged:event];
     break;

    case NSMouseEntered:
     [[_backgroundView hitTest:[event locationInWindow]] mouseEntered:event];
     break;

    case NSMouseExited:
     [[_backgroundView hitTest:[event locationInWindow]] mouseExited:event];
     break;

    case NSKeyDown:
     [_firstResponder keyDown:event];
     break;

    case NSKeyUp:
     [_firstResponder keyUp:event];
     break;

    case NSFlagsChanged:
     [_firstResponder flagsChanged:event];
     break;

    case NSPlatformSpecific:
     break;

    case NSScrollWheel:
     [[_backgroundView hitTest:[event locationInWindow]] scrollWheel:event];
     break;

    case NSAppKitDefined:
     // Nothing special to do
     break;

    default:
     shouldValidateToolbarItems = NO;
     break;
   }
    if (shouldValidateToolbarItems && [self toolbar]) {
        [NSObject cancelPreviousPerformRequestsWithTarget:[self toolbar] selector:@selector(_autovalidateVisibleItems) object:nil];
        [[self toolbar] performSelector:@selector(_autovalidateVisibleItems) withObject:nil afterDelay:.5];

    }
}

-(void)postEvent:(NSEvent *)event atStart:(BOOL)atStart {
   [NSApp postEvent:event atStart:atStart];
}

-(BOOL)tryToPerform:(SEL)selector with:object {
   if([super tryToPerform:selector with:object])
    return YES;

   if([_delegate respondsToSelector:selector]){
    [_delegate performSelector:selector withObject:object];
    return YES;
   }

   return NO;
}

-(NSPoint)cascadeTopLeftFromPoint:(NSPoint)topLeftPoint {
   BOOL    reposition = NO;
   NSSize  screenSize = [[self screen] frame].size;
   NSRect  frame = [self frame];

   if (frame.origin.x < 0.0 || screenSize.width  <= frame.origin.x + frame.size.width)
   {
      frame.origin.x = 2.0;
      reposition = YES;
   }

   if (frame.origin.y < 0.0 || screenSize.height <= frame.origin.y + frame.size.height)
   {
      frame.origin.y = 2.0;
      reposition = YES;
   }

   if (topLeftPoint.x != 0.0 && topLeftPoint.x + frame.size.width + 20.0 < screenSize.width)
   {
      topLeftPoint.x += 18.0;
      frame.origin.x = topLeftPoint.x;
      reposition = YES;
   }
   else
      topLeftPoint.x = frame.origin.x;

   if (topLeftPoint.y != 0.0 && topLeftPoint.y - frame.size.height - 23.0 >= 0.0)
   {
      topLeftPoint.y -= 21.0;
      frame.origin.y = topLeftPoint.y - frame.size.height;
      reposition = YES;
   }
   else
      topLeftPoint.y = frame.origin.y + frame.size.height;

   if (reposition)
      [self setFrame:frame display:YES];

   return topLeftPoint;
}

-(NSData *)dataWithEPSInsideRect:(NSRect)rect {
   return [_backgroundView dataWithEPSInsideRect:rect];
}

-(NSData *)dataWithPDFInsideRect:(NSRect)rect {
   return [_backgroundView dataWithPDFInsideRect:rect];
}

-(void)registerForDraggedTypes:(NSArray *)types {
   _draggedTypes=[types copy];
}

-(void)unregisterDraggedTypes {
   [_draggedTypes release];
   _draggedTypes=nil;
}

-(void)dragImage:(NSImage *)image at:(NSPoint)location offset:(NSSize)offset event:(NSEvent *)event pasteboard:(NSPasteboard *)pasteboard source:source slideBack:(BOOL)slideBack {
   [[NSDraggingManager draggingManager] dragImage:image at:location offset:offset event:event pasteboard:pasteboard source:source slideBack:slideBack];
}

-(id)validRequestorForSendType:(NSString *)sendType returnType:(NSString *)returnType {
   return [super validRequestorForSendType:sendType returnType:returnType];
}

-(void)update {
    [[self toolbar] _autovalidateVisibleItems];
   [[NSNotificationCenter defaultCenter]
       postNotificationName:NSWindowDidUpdateNotification
                     object:self];
}

-(void)makeKeyAndOrderFront:sender {
    if ([self isMiniaturized]) {
        [self deminiaturize:self];
    }

// Order window before making it key, per doc.s and behavior

   [self orderWindow:NSWindowAbove relativeTo:0];

    if([self canBecomeKeyWindow])
        [self becomeKeyWindow];

   if([self canBecomeMainWindow]) {
    [self makeMainWindow];
   }

    if ([self isVisible] && [self viewsNeedDisplay])
        [self displayIfNeeded];
}

-(void)orderFront:sender {
   [self orderWindow:NSWindowAbove relativeTo:0];
}

-(void)orderBack:sender {
   [self orderWindow:NSWindowBelow relativeTo:0];
}

-(void)orderOut:sender {
   [self orderWindow:NSWindowOut relativeTo:0];
}

-(void)_edenCloseWindowIfAllowed
{
  if([_delegate respondsToSelector:@selector(windowShouldClose:)])
    {
      if(![_delegate windowShouldClose:self])
        return;
    }
  else if ([self respondsToSelector:@selector(windowShouldClose:)])
    {
      if (![self windowShouldClose:self])
        return;
    }

  // Clicking the close button on a Window generates a performClose:, in a non-modal case we just close the window. If the window is a modal window, we abort the session, but do not close the window. So far it looks like we should not close the window too.

  if([NSApp modalWindow]==self)
    [NSApp abortModal];
  else
    [self close];
}

-(void)performClose:sender
{
  // NSWindow asks the document first, then the window delegate.
  NSDocument * document = [_windowController document];
  if (document != nil)
    {
      [document shouldCloseWindowController:_windowController
                                   delegate:self
                        shouldCloseSelector:@selector(_document:shouldClose:contextInfo:)
                                contextInfo:NULL];
      return;
    }

  [self _edenCloseWindowIfAllowed];
}

-(void)_document:(NSDocument *)document shouldClose:(BOOL)shouldClose contextInfo:(void *)context
{
  // Callback used by performClose:
  if (shouldClose)
    {
      [self _edenCloseWindowIfAllowed];
    }
}

-(void)performMiniaturize:sender {
   [self miniaturize:sender];
}

-(void)performZoom:sender {
    [self zoom: sender];
}

- (NSRect) zoomedFrame
{
    NSScreen *screen = [self screen];
    if (screen == nil)
        screen = [NSScreen mainScreen];
    NSRect zoomedFrame = (screen != nil) ? [screen visibleFrame] : NSZeroRect;
    if (NSIsEmptyRect(zoomedFrame) && screen != nil)
        zoomedFrame = [screen frame];
    if (NSIsEmptyRect(zoomedFrame))
        zoomedFrame = _frame;

    if (_delegate && [_delegate respondsToSelector: @selector(windowWillUseStandardFrame:defaultFrame:)]) {
        zoomedFrame = [_delegate windowWillUseStandardFrame: self defaultFrame: zoomedFrame];
    } else if ([self respondsToSelector: @selector( windowWillUseStandardFrame:defaultFrame: )]) {
        zoomedFrame = [self windowWillUseStandardFrame: self defaultFrame: zoomedFrame];
    }
    zoomedFrame = [self constrainFrameRect: zoomedFrame toScreen: screen];

    return zoomedFrame;
}

-(void)zoom:sender {
    [self _syncFrameFromSkyLight];
    NSRect zoomedFrame = [self zoomedFrame];
    if (NSIsEmptyRect(zoomedFrame))
        return;

    BOOL hasSaved = !NSIsEmptyRect(_savedFrame);
    BOOL currentlyZoomed = hasSaved && (_isZoomed || NSEqualRects( _frame, zoomedFrame ));
    NSRect targetFrame = currentlyZoomed ? _savedFrame : zoomedFrame;
    if (NSIsEmptyRect(targetFrame))
        return;

    // Make sure we obey our minimums
    NSSize minSize = [self minSize];
    if (NSWidth(targetFrame) < minSize.width) {
        targetFrame.size.width = minSize.width;
    }
    if (NSHeight(targetFrame) < minSize.height) {
        targetFrame.size.height = minSize.height;
    }

    BOOL shouldZoom = YES;
    if (_delegate && [_delegate respondsToSelector: @selector( windowShouldZoom:toFrame: )]) {
        shouldZoom = [_delegate windowShouldZoom: self toFrame: targetFrame];
    } else if ([self respondsToSelector: @selector( windowShouldZoom:toFrame: )]) {
        shouldZoom = [self windowShouldZoom: self toFrame: targetFrame];
    }

    if (shouldZoom) {
        if (!currentlyZoomed) {
            _savedFrame = [self frame];
        }
        [self setFrame: targetFrame display: YES];
        _isZoomed = !currentlyZoomed;
    }
}

-(void)miniaturize:sender {
    _isMiniaturized = YES;
    _isZoomed = NO;
    [self _releaseBackSurfaceForIdleOrHide];
    [self _updateWSState];
}

-(void)deminiaturize:sender {
    _isMiniaturized = NO;
    [self _updateWSState];
}

-(void)print:sender {
   [_backgroundView print:sender];
}

-(void)toggleToolbarShown:sender {
    [_toolbar setVisible:![_toolbar isVisible]];
    [sender setTitle:[NSString stringWithFormat:@"%@ Toolbar", [_toolbar isVisible] ? @"Hide" : @"Show"]];
}

-(void)runToolbarCustomizationPalette:sender {
    [_toolbar runCustomizationPalette:sender];
}

- (void)keyDown:(NSEvent *)event {
    if ([self performKeyEquivalent:event] == NO)
        [self interpretKeyEvents:[NSArray arrayWithObject:event]];
}

- (void)doCommandBySelector:(SEL)selector {
    if ([_delegate respondsToSelector:selector])
        [_delegate performSelector:selector withObject:nil];
    else
        [super doCommandBySelector:selector];
}

- (void)insertTab:sender {
    [self selectNextKeyView:nil];
}

- (void)insertBacktab:sender {
    [self selectPreviousKeyView:nil];
}

- (void)insertNewline:sender {
    if (_defaultButtonCell != nil)
        [(NSControl *)[_defaultButtonCell controlView] performClick:nil];
}

-(void)_showForActivation {
   if(_hiddenForDeactivate){
    _hiddenForDeactivate=NO;
   }
}

-(void)showWindowWithoutActivation {
    _isVisible = YES;
    [self _updateWSState];
}

-(void)hideWindow {
    _isVisible = NO;
    [self _updateWSState];
}

-(void)_hideForDeactivation {
   if([self hidesOnDeactivate] && [self isVisible] && ![self isMiniaturized]){
    _hiddenForDeactivate=YES;
   }
}

-(void)_forcedHideForDeactivation {
    if([self isVisible]){
        _hiddenForDeactivate=YES;
        //_hiddenKeyWindow=[self isKeyWindow];
    }
}

-(BOOL)performKeyEquivalent:(NSEvent *)event {
   return [_backgroundView performKeyEquivalent:event];
}

-(void)setMenu:(NSMenu *)menu {
    [menu retain];
    [_menu release];
    _menu = menu;
}

-(NSMenu *)menu {
   return _menu;
}

-(BOOL)_isActive {
   return _isActive;
}

-(void)_setVisible:(BOOL)visible
{
    _isVisible = visible;
    if(visible) {
        [self showWindowWithoutActivation];
    } else {
        [self hideWindow];
    }
}

// default NSDraggingDestination
-(NSDragOperation)draggingEntered:(id <NSDraggingInfo>)sender {
   return NSDragOperationNone;
}

-(NSDragOperation)draggingUpdated:(id <NSDraggingInfo>)sender {
   return [sender draggingSourceOperationMask];
}

-(void)draggingExited:(id <NSDraggingInfo>)sender {
   // do nothing
}

-(BOOL)prepareForDragOperation:(id <NSDraggingInfo>)sender {
   return NO;
}

-(BOOL)performDragOperation:(id <NSDraggingInfo>)sender {
   return NO;
}

-(void)concludeDragOperation:(id <NSDraggingInfo>)sender {
   // do nothing
}


-(NSArray *)_draggedTypes {
   return _draggedTypes;
}

-(void)_setSheetOrigin {
   NSWindow *sheet=[_sheetContext sheet];
   NSRect    sheetFrame=[sheet frame];
   NSRect    frame=[self frame];
   NSPoint   origin;

   origin.y=frame.origin.y+floor((frame.size.height-sheetFrame.size.height)/2);
   origin.x=frame.origin.x+floor((frame.size.width-sheetFrame.size.width)/2);


   if ([self toolbar] != nil) {
       origin.y -= [[[self toolbar] _view] frame].size.height;

       // Depending on the final border types used on the toolbar and the sheets, the sheet placement
       // sometimes looks better with a little "adjustment"....
       origin.y++;
   }

   [sheet setFrameOrigin:origin];
}

-(void)_setSheetOriginAndFront {
   if(_sheetContext!=nil){
    [self _setSheetOrigin];

    [[_sheetContext sheet] orderFront:nil];
   }
}

-(void)_attachSheetContextOrderFrontAndAnimate:(NSSheetContext *)sheetContext {
   NSWindow *sheet = [sheetContext sheet];

   NSRect sheetFrame = [sheet frame];
   NSRect sheetContent = [sheet contentRectForFrameRect:sheetFrame];
   if (sheetContent.size.height != sheetFrame.size.height) {
      sheetFrame.size.height = sheetContent.size.height;
      [sheet setFrame:sheetFrame display:NO];
   }
   [sheet setStyleMask:([sheet styleMask] | NSDocModalWindowMask)];

   [_sheetContext autorelease];
   _sheetContext=[sheetContext retain];

   [(NSThemeFrame *)[sheet _backgroundView] setWindowBorderType:NSWindowSheetBorderType];

   [self _setSheetOrigin];

   sheet->_isVisible=YES;
   [sheet display];
   [sheet orderWindow:NSWindowAbove relativeTo:[self windowNumber]];
   [sheet becomeKeyWindow];
}

- (void)_setSheetContext:(NSSheetContext *)sheetContext
{
    [sheetContext retain];
    [_sheetContext release];
    _sheetContext = sheetContext;
}

-(NSSheetContext *)_sheetContext {
   return _sheetContext;
}

-(void)_detachSheetContextAnimateAndOrderOut {
    NSWindow *sheet = [_sheetContext sheet];

    sheet->_isVisible=NO;
    [sheet orderWindow:NSWindowOut relativeTo:0];

    if([sheet isKeyWindow])
        [self becomeKeyWindow];

    [_sheetContext release];
    _sheetContext=nil;
}

-(void)performWindowDragWithEvent:(NSEvent *)event {
    if (event == nil)
        return;
    [self orderFront:nil];
    NSPoint startScreen = [NSEvent mouseLocation];
    NSPoint startOrigin = _frame.origin;
    while (YES) {
        NSEvent *next = [self nextEventMatchingMask:(NSLeftMouseUpMask | NSLeftMouseDraggedMask)];
        if (next == nil || [next type] == NSLeftMouseUp)
            break;
        NSPoint curScreen = [NSEvent mouseLocation];
        NSPoint newOrigin = NSMakePoint(startOrigin.x + (curScreen.x - startScreen.x),
                                        startOrigin.y + (curScreen.y - startScreen.y));
        [self setFrameOrigin:newOrigin];
    }
}

-(void)_flashWindow {
    if([self _isApplicationWindow])
        [NSApp requestUserAttention:NSCriticalRequest];
}

#if 0 // This seems all backwards for WindowServer
-(void)platformWindowActivated:(CGWindow *)window displayIfNeeded:(BOOL)displayIfNeeded {
   [NSApp _windowWillBecomeActive:self];

   [self _setSheetOriginAndFront];
   [_childWindows makeObjectsPerformSelector:@selector(_parentWindowDidActivate:) withObject:self];
   [_drawers makeObjectsPerformSelector:@selector(parentWindowDidActivate:) withObject:self];

   _isActive=YES;
   if([self canBecomeKeyWindow])
    [self becomeKeyWindow];
   if([self canBecomeMainWindow] && ![self isMainWindow])
    [self becomeMainWindow];

   [_menuView setNeedsDisplay:YES];
   if(displayIfNeeded)
    [self displayIfNeeded];

   [NSApp _windowDidBecomeActive:self];

   [NSApp updateWindows];
}

-(void)platformWindowDeactivated:(CGWindow *)window checkForAppDeactivation:(BOOL)checkForAppDeactivation {
   [NSApp _windowWillBecomeDeactive:self];

   [_childWindows makeObjectsPerformSelector:@selector(_parentWindowDidDeactivate:) withObject:self];
   [_drawers makeObjectsPerformSelector:@selector(parentWindowDidDeactivate:) withObject:self];

   _isActive=NO;

   [_menuView setNeedsDisplay:YES];
   [self displayIfNeeded];

   if(checkForAppDeactivation)
    [NSApp performSelector:@selector(_checkForAppActivation)];

   [NSApp _windowDidBecomeDeactive:self];

   [NSApp updateWindows];
}

-(void)platformWindowDeminiaturized:(CGWindow *)window {
   [self _updatePlatformWindowTitle];
   if(_sheetContext!=nil){
    [[_sheetContext sheet] orderWindow:NSWindowAbove relativeTo:[self windowNumber]];
   }
   [self postNotificationName:NSWindowDidDeminiaturizeNotification];
   [NSApp updateWindows];
}

-(void)platformWindowMiniaturized:(CGWindow *)window {
    _isActive=NO;

   [self _updatePlatformWindowTitle];
   if(_sheetContext!=nil){
    [[_sheetContext sheet] orderWindow:NSWindowOut relativeTo:0];
   }

   [self postNotificationName:NSWindowDidMiniaturizeNotification];

   if([self isKeyWindow])
    [self resignKeyWindow];

   if([self isMainWindow])
    [self resignMainWindow];

   [_childWindows makeObjectsPerformSelector:@selector(_parentWindowDidMiniaturize:) withObject:self];
   [_drawers makeObjectsPerformSelector:@selector(parentWindowDidMiniaturize:) withObject:self];

   [NSApp updateWindows];
}

-(void)platformWindowExitMove:(CGWindow *)window {
   [self _setSheetOriginAndFront];
   [_childWindows makeObjectsPerformSelector:@selector(_parentWindowDidExitMove:) withObject:self];
   [_drawers makeObjectsPerformSelector:@selector(parentWindowDidExitMove:) withObject:self];
}

-(NSSize)platformWindow:(CGWindow *)window frameSizeWillChange:(NSSize)size {
   if(_resizeIncrements.width!=1 || _resizeIncrements.height!=1){
    NSSize vertical=size;
    NSSize horizontal=size;

    vertical.width=vertical.height*(_resizeIncrements.width/_resizeIncrements.height);
    horizontal.height=horizontal.width*(_resizeIncrements.height/_resizeIncrements.width);
    if(vertical.width*vertical.height>horizontal.width*horizontal.height)
     size=vertical;
    else
     size=horizontal;
   }


   if([_delegate respondsToSelector:@selector(windowWillResize:toSize:)])
    size=[_delegate windowWillResize:self toSize:size];

   return size;
}

-(void)platformWindowWillBeginSizing:(CGWindow *)window {
   [self postNotificationName:NSWindowWillStartLiveResizeNotification];
    _isInLiveResize=YES;
   [self _releaseBackSurfaceForIdleOrHide];
   [_backgroundView viewWillStartLiveResize];
}

-(void)platformWindowDidEndSizing:(CGWindow *)window {
   _isInLiveResize=NO;
   [_backgroundView viewDidEndLiveResize];
   [self postNotificationName:NSWindowDidEndLiveResizeNotification];
}

-(void)platformWindow:(CGWindow *)window needsDisplayInRect:(NSRect)rect {
    [self display];
}

-(void)platformWindowStyleChanged:(CGWindow *)window {
    [self display];
}

-(void)platformWindowWillClose:(CGWindow *)window {
   [self performClose:nil];
}

-(BOOL)platformWindowIgnoreModalMessages:(CGWindow *)window {
   if([NSApp modalWindow]==nil)
    return NO;

   if([self worksWhenModal])
    return NO;

   return ([NSApp modalWindow]==self)?NO:YES;
}

-(BOOL)platformWindowSetCursorEvent:(CGWindow *)window {
   NSMutableArray *exited=[NSMutableArray array];
   NSMutableArray *entered=[NSMutableArray array];
   NSMutableArray *moved=[NSMutableArray array];
   NSMutableArray *update=[NSMutableArray array];

   BOOL        cursorIsSet=NO;
   BOOL        raiseToolTipWindow=NO;
   NSUInteger  i,count;
   NSPoint     mousePoint=[self mouseLocationOutsideOfEventStream];


   // This collects only the active ones.
   [self _resetTrackingAreas];

   count=[_trackingAreas count];
   for(i=0;i<count;i++){
    NSTrackingArea *area=[_trackingAreas objectAtIndex:i];
    BOOL mouseWasInside=[area _mouseInside];
    BOOL mouseIsInside=NSPointInRect(mousePoint,[area _rectInWindow]);
    id owner=[area owner];

       if([area _isToolTip]==YES){
           NSToolTipWindow *toolTipWindow=[NSToolTipWindow sharedToolTipWindow];

           if([self isKeyWindow]==NO || [self _sheetContext]!=nil)
               mouseIsInside=NO;

           if(mouseWasInside==YES && mouseIsInside==NO && [toolTipWindow _trackingArea]==area){
               [NSObject cancelPreviousPerformRequestsWithTarget:toolTipWindow selector:@selector(orderFront:) object:nil];
               [toolTipWindow orderOut:nil];
           }
           if(mouseWasInside==NO && mouseIsInside==YES){ // AllowsToolTipsWhenApplicationIsInactive
               // is handled when rebuilding areas.
               [NSObject cancelPreviousPerformRequestsWithTarget:toolTipWindow selector:@selector(orderFront:) object:nil];
               [toolTipWindow orderOut:nil];
               NSString *tooltip = nil;

               if([owner respondsToSelector:@selector(view:stringForToolTip:point:userData:)]==YES) {
                   NSPoint pt =[[area _view] convertPoint:mousePoint fromView:nil];
                   tooltip = [owner view:[area _view] stringForToolTip:area point:pt userData:[area userInfo]];
               } else {
                   tooltip = [owner description];
               }

               if (tooltip) {
                   [toolTipWindow setToolTip:tooltip];

                   // This gives us some protection when ToolTip areas overlap:
                   [toolTipWindow _setTrackingArea:area];

                   raiseToolTipWindow=YES;
               }
           }
       }
       else{ // not ToolTip
     NSTrackingAreaOptions options=[area options];

     // Options by view activation.
     if(options&NSTrackingActiveAlways){
     }
     else if(options&NSTrackingActiveInActiveApp && [NSApp isActive]==NO){
      mouseIsInside=NO;
     }
     else if(options&NSTrackingActiveInKeyWindow && ([self isKeyWindow]==NO || [self _sheetContext]!=nil)){
      mouseIsInside=NO;
     }
     else if(options&NSTrackingActiveWhenFirstResponder && [area _view]!=[self firstResponder]){
      mouseIsInside=NO;
     }
     if(options&NSTrackingInVisibleRect){
      // This does not do hit testing, it just checks if it's inside the visible rect,
      // child views will cause the test to fail if they aren't tracking anything
      NSPoint check=[[area _view] convertPoint:mousePoint fromView:nil];

      if(!NSMouseInRect(check,[[area _view] visibleRect],[[area _view] isFlipped]))
       mouseIsInside=NO;
     }

//FIXME:
     if(options&NSTrackingEnabledDuringMouseDrag){
      // NSLog(@"NSTrackingEnabledDuringMouseDrag handling unimplemented.");
     }

     // Send appropriate events.
     if(options&NSTrackingMouseEnteredAndExited && mouseWasInside==NO && mouseIsInside==YES){
      [entered addObject:area];
     }
     if(options&(NSTrackingMouseEnteredAndExited|NSTrackingCursorUpdate) && mouseWasInside==YES && mouseIsInside==NO){
      [exited addObject:area];
     }
     if(options&NSTrackingMouseMoved && [self acceptsMouseMovedEvents]==YES){
      [moved addObject:area];
     }
     if(options&NSTrackingCursorUpdate && mouseWasInside==NO && mouseIsInside==YES && !(options&NSTrackingActiveAlways)){
      cursorIsSet=YES;
      [update addObject:area];
     }
#if 0
     if(options&NSTrackingCursorUpdate && mouseIsInside==YES)
      cursorIsSet=YES;
#endif
    } // (not) ToolTip

    [area _setMouseInside:mouseIsInside];
   }

// Exited events need to be sent before entered events
// The order of the other two is not specific at this time

   for(NSTrackingArea *check in exited){
    id owner=[check owner];

       if([check options]&NSTrackingCursorUpdate){
           [[NSCursor arrowCursor] set];
       }

    if([owner respondsToSelector:@selector(mouseExited:)]){
      NSEvent *event=[NSEvent enterExitEventWithType:NSMouseExited
                                            location:mousePoint
                                       modifierFlags:[NSEvent modifierFlags]
                                           timestamp:[NSDate timeIntervalSinceReferenceDate]
                                        windowNumber:[self windowNumber]
                                             context:[self graphicsContext]
                                         eventNumber:0 // NSEvent currently ignores this.
                                      trackingNumber:(NSInteger)check
                                            userData:[check userInfo]];
      [owner mouseExited:event];
     }
   }

   for(NSTrackingArea *check in entered){
    id owner=[check owner];

    if([owner respondsToSelector:@selector(mouseEntered:)]){
      NSEvent *event=[NSEvent enterExitEventWithType:NSMouseEntered
                                            location:mousePoint
                                       modifierFlags:[NSEvent modifierFlags]
                                           timestamp:[NSDate timeIntervalSinceReferenceDate]
                                        windowNumber:[self windowNumber]
                                             context:[self graphicsContext]
                                         eventNumber:0 // NSEvent currently ignores this.
                                      trackingNumber:(NSInteger)check
                                            userData:[check userInfo]];
      [owner mouseEntered:event];
     }
   }

   for(NSTrackingArea *check in moved){
    id owner=[check owner];

    if([owner respondsToSelector:@selector(mouseMoved:)]){
      NSEvent *event=[NSEvent mouseEventWithType:NSMouseMoved
                                        location:mousePoint
                                   modifierFlags:[NSEvent modifierFlags]
                                       timestamp:[NSDate timeIntervalSinceReferenceDate]
                                    windowNumber:[self windowNumber]
                                         context:[self graphicsContext]
                                     eventNumber:0 // NSEvent currently ignores this.
                                      clickCount:0
                                        pressure:0.];
      [owner mouseMoved:event];
     }
   }

   for(NSTrackingArea *check in update){
    id owner=[check owner];

    if([owner respondsToSelector:@selector(cursorUpdate:)]){
      NSEvent *event=[NSEvent enterExitEventWithType:NSCursorUpdate
                                            location:mousePoint
                                       modifierFlags:[NSEvent modifierFlags]
                                           timestamp:[NSDate timeIntervalSinceReferenceDate]
                                        windowNumber:[self windowNumber]
                                             context:[self graphicsContext]
                                         eventNumber:0 // NSEvent currently ignores this.
                                      trackingNumber:(NSInteger)check
                                            userData:[check userInfo]];
      [owner cursorUpdate:event];
     }
   }

   if(raiseToolTipWindow==YES){
    NSTimeInterval delay=((NSTimeInterval)[[NSUserDefaults standardUserDefaults] integerForKey:@"NSInitialToolTipDelay"])/1000.;

    if(delay<=0.)
     delay=2.;
    [[NSToolTipWindow sharedToolTipWindow] performSelector:@selector(orderFront:) withObject:nil afterDelay:delay];
   }

   if(!cursorIsSet){
    NSPoint check=[_contentView convertPoint:mousePoint fromView:nil];

    // we set the cursor to the current cursor if it is inside the content area, this will need to be changed
    // if we're drawing out own window frame
    if(NSMouseInRect(check,[_contentView bounds],[_contentView isFlipped])){
     if([NSCursor currentCursor]==nil)
         [[NSCursor arrowCursor] set];
    else
        [[NSCursor currentCursor] set];
     cursorIsSet=YES;
    }
   }

   return cursorIsSet;
}
#endif // 0

-(NSUndoManager *)undoManager {
    if ([_delegate respondsToSelector:@selector(windowWillReturnUndoManager:)])
        return [_delegate windowWillReturnUndoManager:self];

    // If this window is associated with a document, return the document's undo manager.
    // the documentation says this is the delegate's responsibility, but that's not how it works in real life.
    if (_undoManager == nil) {
        _undoManager = [[[[self windowController] document] undoManager] retain];
    }

    //  If the delegate does not implement this method, the NSWindow creates an NSUndoManager for the window and all its views. -- seems like some duplication vs. NSDocument, but oh well..
    if (_undoManager == nil){
        _undoManager = [[NSUndoManager alloc] init];
        [_undoManager setRunLoopModes:[NSArray arrayWithObjects:NSDefaultRunLoopMode, NSModalPanelRunLoopMode, NSEventTrackingRunLoopMode,nil]];
    }

    return _undoManager;
}

-(void)undo:sender {
    [[self undoManager] undo];
}

-(void)redo:sender {
    [[self undoManager] redo];
}

-(BOOL)validateMenuItem:(NSMenuItem *)item {
    if ([item action] == @selector(undo:))
        return [[self undoManager] canUndo];
    if ([item action] == @selector(redo:))
        return [[self undoManager] canRedo];

    return YES;
}

-(void)_attachDrawer:(NSDrawer *)drawer {
    if (_drawers == nil)
        _drawers = [[NSMutableArray alloc] init];

    [_drawers addObject:drawer];
}

-(void)_detachDrawer:(NSDrawer *)drawer {
    [_drawers removeObject:drawer];
}

-(NSView *)_backgroundView {
    return _backgroundView;
}

-(void)dirtyRect:(NSRect)rect
{
   if(NSIsEmptyRect(rect))
    return;
   [_backgroundView setNeedsDisplayInRect:rect];
   if(_contentView!=nil)
    [_contentView setNeedsDisplayInRect:[_contentView convertRect:rect fromView:nil]];
   [self setViewsNeedDisplay:YES];
}

-(void)requestMove:(NSEvent *)event {
    [self postNotificationName:NSWindowWillMoveNotification];
}

-(void)requestResize:(NSEvent *)event {
   if([event type]==NSLeftMouseUp){
    if(_isInLiveResize){
     _isInLiveResize=NO;
     [_backgroundView viewDidEndLiveResize];
     [self postNotificationName:NSWindowDidEndLiveResizeNotification];
    }
    return;
   }
   if(!_isInLiveResize){
    _isInLiveResize=YES;
    [_backgroundView viewWillStartLiveResize];
    [self postNotificationName:NSWindowWillStartLiveResizeNotification];
   }
}

-(void)addEntriesToDeviceDictionary:(NSDictionary *)entries {
    [_deviceDictionary addEntriesFromDictionary:entries];
}

-(BOOL)setProperty:(NSString *)property toValue:(NSString *)value {
    if(property==nil)
        return NO;
    NSMutableDictionary *properties=objc_getAssociatedObject(self,&kEdenWindowPropertiesKey);
    if(properties==nil){
        properties=[NSMutableDictionary dictionary];
        objc_setAssociatedObject(self,&kEdenWindowPropertiesKey,properties,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    }
    if(value!=nil)
        [properties setObject:[[value copy] autorelease] forKey:[[property copy] autorelease]];
    else
        [properties removeObjectForKey:property];
    return YES;
}

-(NSPoint)transformPoint:(NSPoint)pos {
    return pos;
}

-(NSRect)transformFrame:(NSRect)frame {
    return frame;
}

-(int)_slsConnection {
    return (int)_slsConnection;
}

-(void)_setShellBackdropMaterial:(int)material
                      appearance:(int)appearance
                     blurRadiusPt:(float)blurRadiusPt
                   cornerRadiusPt:(float)cornerRadiusPt
                      tintOpacity:(float)tintOpacity {
    _shellBackdropMaterial = material;
    _shellBackdropAppearance = appearance;
    _shellBackdropBlurRadiusPt = blurRadiusPt;
    _shellBackdropCornerRadiusPt = cornerRadiusPt;
    _shellBackdropTintOpacity = tintOpacity;
    [self _updateVisualEffectBackdrop];
}

-(unsigned int)_slsWindowID {
    return (unsigned int)_slsWindowID;
}

static NSVisualEffectView *_findActiveBehindWindowVEV(NSView *view) {
    if (view == nil || [view isHidden]) return nil;
    if ([view isKindOfClass:[NSVisualEffectView class]]) {
        NSVisualEffectView *vev = (NSVisualEffectView *)view;
        if ([vev blendingMode] == NSVisualEffectBlendingModeBehindWindow &&
            [vev _isEffectivelyActive]) {
            return vev;
        }
    }
    for (NSView *sub in [view subviews]) {
        NSVisualEffectView *found = _findActiveBehindWindowVEV(sub);
        if (found != nil) return found;
    }
    return nil;
}

static void _invalidateVEVSubtree(NSView *view) {
    if (view == nil) return;
    if ([view isKindOfClass:[NSVisualEffectView class]]) {
        [view setNeedsDisplay:YES];
    }
    for (NSView *sub in [view subviews]) {
        _invalidateVEVSubtree(sub);
    }
}

-(BOOL)_hasActiveBehindWindowVisualEffectView {
    if (![NSAppearance _harmonyBackdropBlurEnabled])
        return NO;
    return (_findActiveBehindWindowVEV(_backgroundView) != nil);
}

-(void)_invalidateVisualEffectViews {
    _invalidateVEVSubtree(_backgroundView);
}

-(void)_updateVisualEffectBackdrop {
    if (_slsConnection == 0 || _slsWindowID == 0)
        return;
    NSVisualEffectView *vev = [NSAppearance _harmonyBackdropBlurEnabled]
        ? _findActiveBehindWindowVEV(_backgroundView)
        : nil;
    double backingScale = (double)[self backingScaleFactor];
    if (!(backingScale >= 1.0))
        backingScale = 1.0;
    if (backingScale > 4.0)
        backingScale = 4.0;
    if (vev == nil && _shellBackdropMaterial > 0) {
        /* Explicit shell surface (e.g. NSMenuWindow): its backdrop material,
         * corner radius and shadow all share one rounded shell shape. */
        float blur = (float)((double)_shellBackdropBlurRadiusPt * backingScale);
        float corner = (float)((double)_shellBackdropCornerRadiusPt * backingScale);
        SLSSetWindowOpacity(_slsConnection, _slsWindowID, false);
        SLSWindowSetBackdropMaterial(_slsConnection, _slsWindowID, _shellBackdropMaterial,
                                     _shellBackdropAppearance, blur, corner,
                                     _shellBackdropTintOpacity);
        return;
    }
    if (vev != nil) {
        int32_t slMat = SLBackdropMaterialSidebar;
        int32_t slApp = SLBackdropAppearanceAuto;
        float blur = 24.0f;
        float corner = 12.0f;
        float tint = 0.56f;
        [vev _resolveSkyLightMaterial:&slMat
                           appearance:&slApp
                           blurRadius:&blur
                         cornerRadius:&corner
                          tintOpacity:&tint];
        /* SkyLight backdrop blur/corner overrides are in backing pixels. */
        blur = (float)((double)blur * backingScale);
        corner = (float)((double)corner * backingScale);
        SLSSetWindowOpacity(_slsConnection, _slsWindowID, false);
        SLSWindowSetBackdropMaterial(_slsConnection, _slsWindowID,
                                     slMat, slApp, blur, corner, tint);
    } else {
        float corner = 0.0f;
        NSScreen *scr = [self screen];
        if (scr == nil)
            scr = [NSScreen mainScreen];
        NSRect scrFrame = (scr != nil) ? [scr frame] : NSZeroRect;
        if (hm_window_should_round_corners((_styleMask & NSTitledWindowMask) != 0,
                                           (_styleMask & NSTitledWindowMask) == 0,
                                           (int32_t)_level,
                                           (double)_frame.size.width,
                                           (double)_frame.size.height,
                                           (double)scrFrame.size.width,
                                           (double)scrFrame.size.height)) {
            double winRadius = HM_CORNER_RADIUS_WINDOW_PT;
            CUIHarmonyThemeFamily family = (CUIHarmonyThemeFamily)[NSAppearance _harmonyThemeFamily];
            CUIHarmonyThemeGetMetric(family, "windowCornerRadius", &winRadius);
            corner = (float)(winRadius * backingScale);
        }
        SLSWindowSetBackdropMaterial(_slsConnection, _slsWindowID,
                                     SLBackdropMaterialNone,
                                     SLBackdropAppearanceAuto,
                                     0.0f, corner, 0.0f);
        SLSSetWindowOpacity(_slsConnection, _slsWindowID, _isOpaque ? true : false);
    }
}

-(BOOL)_syncOriginFromSkyLightX:(double)slX
                              y:(double)slY
                   screenHeight:(double)physScreenH
                   backingScale:(double)scale {
    NSPoint newOrigin = NSZeroPoint;
    _appkit_skylight_origin_to_logical_origin(slX, slY, _frame.size, physScreenH,
                                              scale, &newOrigin);
    if (fabs((double)newOrigin.x - (double)_frame.origin.x) < 0.5 &&
        fabs((double)newOrigin.y - (double)_frame.origin.y) < 0.5) {
        return NO;
    }
    _frame.origin = newOrigin;
    [self saveFrameUsingName:_autosaveFrameName];
    [self postNotificationName:NSWindowDidMoveNotification];
    [self _setSheetOriginAndFront];
    [_childWindows makeObjectsPerformSelector:@selector(_parentWindowDidChangeFrame:) withObject:self];
    [_drawers makeObjectsPerformSelector:@selector(parentWindowDidChangeFrame:) withObject:self];
    return YES;
}

-(BOOL)_syncFrameFromSkyLightBounds:(CGRect)slBounds
                       screenHeight:(double)physScreenH
                       backingScale:(double)scale {
    static __thread BOOL sInSyncFrameFromSkyLight = NO;
    if (sInSyncFrameFromSkyLight)
        return NO;
    if (slBounds.size.width <= 0.0 || slBounds.size.height <= 0.0)
        return NO;
    double s = (scale >= 1.0 && scale <= 4.0) ? scale : 1.0;
    /* Keep the logical size in step with the exact physical bounds. Rounding
     * to whole points at 2x would rebuild a fractional-width window surface
     * one pixel wider than the SkyLight window (e.g. menus), causing the
     * surface blit to scale horizontally by a pixel. */
    NSSize newSize = NSMakeSize((CGFloat)((double)slBounds.size.width / s),
                                (CGFloat)((double)slBounds.size.height / s));
    if (newSize.width < 1.0 || newSize.height < 1.0)
        return NO;
    NSPoint newOrigin = NSZeroPoint;
    _appkit_skylight_origin_to_logical_origin((double)slBounds.origin.x,
                                              (double)slBounds.origin.y,
                                              newSize, physScreenH, s, &newOrigin);
    BOOL sizeChanged = (fabs((double)newSize.width - (double)_frame.size.width) >= 0.5 ||
                        fabs((double)newSize.height - (double)_frame.size.height) >= 0.5);
    BOOL originChanged = (fabs((double)newOrigin.x - (double)_frame.origin.x) >= 0.5 ||
                          fabs((double)newOrigin.y - (double)_frame.origin.y) >= 0.5);
    if (!sizeChanged && !originChanged)
        return NO;
    if (sizeChanged) {
        sInSyncFrameFromSkyLight = YES;
        [self setFrame:NSMakeRect(newOrigin.x, newOrigin.y, newSize.width, newSize.height)
               display:YES
               animate:NO
                tellWS:NO];
        if (_isVisible)
            [self displayIfNeeded];
        sInSyncFrameFromSkyLight = NO;
        return YES;
    }
    return [self _syncOriginFromSkyLightX:(double)slBounds.origin.x
                                        y:(double)slBounds.origin.y
                             screenHeight:physScreenH
                             backingScale:s];
}

-(BOOL)_syncFrameFromSkyLight {
    if (_slsConnection == 0 || _slsWindowID == 0)
        return NO;
    CGRect slBounds = CGRectZero;
    int liveResizing = 0;
    if (SLSGetWindowBoundsAndLiveResize(_slsConnection, _slsWindowID, &slBounds, &liveResizing) != kSLSErrorSuccess)
        return NO;
    _EdenWindowDoubleBufferState *st =
        objc_getAssociatedObject(self, &kEdenWindowDoubleBufferKey);
    if (st != nil || liveResizing != 0) {
        if (st == nil)
            st = [self _doubleBufferState];
        st->serverLiveResizing = (liveResizing != 0);
        if (liveResizing != 0 && st->backSurface != NULL)
            [self _releaseBackSurfaceForIdleOrHide];
    }
    return [self _syncFrameFromSkyLightBounds:slBounds
                                 screenHeight:(double)[self _slsScreenHeight]
                                 backingScale:(double)[self backingScaleFactor]];
}

-(void)_updatePlatformShadow {
    if(_slsConnection == 0 || _slsWindowID == 0)
        return;
    if(!_hasShadow) {
        SLSSetWindowShadowAndRimParameters(_slsConnection, _slsWindowID, 0.0, 0.0, 0, 0, 0);
        return;
    }
    BOOL panel = [self isKindOfClass:[NSPanel class]];
    BOOL utilityPanel = panel && (_styleMask & NSUtilityWindowMask) != 0;
    BOOL titled = (_styleMask & NSTitledWindowMask) != 0 && !utilityPanel;
    BOOL active = sl_window_shadow_is_active([self isKeyWindow] ? 1 : 0,
                                             [self isMainWindow] ? 1 : 0) != 0;
    CGFloat stdDev, density, offsetY;
    if(!titled) {
        stdDev = HM_SHADOW_STDEV_BORDERLESS_PT;
        density = HM_SHADOW_DENSITY_BORDERLESS;
        offsetY = HM_SHADOW_OFFSET_BORDERLESS_PT;
    } else if(active) {
        stdDev = HM_SHADOW_STDEV_ACTIVE_PT;
        density = HM_SHADOW_DENSITY_ACTIVE;
        offsetY = HM_SHADOW_OFFSET_ACTIVE_PT;
    } else {
        stdDev = HM_SHADOW_STDEV_INACTIVE_PT;
        density = HM_SHADOW_DENSITY_INACTIVE;
        offsetY = HM_SHADOW_OFFSET_INACTIVE_PT;
    }
    SLSSetWindowShadowAndRimParameters(_slsConnection, _slsWindowID, stdDev, density, 0,
                                       (int)offsetY, 0);
}

-(BOOL)_updateWSStateMovingOrigin:(BOOL)moveOrigin {
    if(_slsConnection == 0 || _slsWindowID == 0)
        return NO;
    if (moveOrigin) {
        CGFloat screenH = [self _slsScreenHeight];
        float slX = 0.0f;
        float slY = 0.0f;
        _appkit_window_logical_to_skylight_origin(_frame, (double)screenH,
                                                  (double)[self backingScaleFactor],
                                                  &slX, &slY);
        CGPoint slOrigin = CGPointMake(slX, slY);
        SLSMoveWindow(_slsConnection, _slsWindowID, &slOrigin);
    } else {
        [self _syncFrameFromSkyLight];
    }
    SLSSetWindowLevel(_slsConnection, _slsWindowID, (int)_level);
    SLSSetWindowAlpha(_slsConnection, _slsWindowID, (float)_alphaValue);
    BOOL effectiveOpaque = _isOpaque && ![self _hasActiveBehindWindowVisualEffectView];
    SLSSetWindowOpacity(_slsConnection, _slsWindowID, effectiveOpaque ? true : false);
    SLSSetWindowIgnoresMouseEvents(_slsConnection, _slsWindowID,
                                   _ignoresMouseEvents ? true : false);
    /* NSThemeFrame renders AppKit's native titlebar chrome (traffic lights,
     * dynamic Light/Dark title text, and translucent backdrop integration),
     * so publish title metadata with titled=0 for Dock mini-window tiles
     * without triggering stacked server-side titlebars. */
    NSString *wsTitle = (_isMiniaturized && [_miniwindowTitle length] > 0) ? _miniwindowTitle : _title;
    SLSSetWindowTitleMetadata(_slsConnection, _slsWindowID, (const void *)(wsTitle ? wsTitle : @""));
    return YES;
}

-(BOOL)_updateWSState {
    return [self _updateWSStateMovingOrigin:NO];
}


- (NSPoint)convertPointToScreen:(NSPoint)point {
    NSRect f = [self frame];
    return NSMakePoint(f.origin.x + point.x, f.origin.y + point.y);
}
- (NSPoint)convertPointFromScreen:(NSPoint)point {
    NSRect f = [self frame];
    return NSMakePoint(point.x - f.origin.x, point.y - f.origin.y);
}
- (NSRect)convertRectToScreen:(NSRect)rect {
    NSRect f = [self frame];
    return NSMakeRect(f.origin.x + rect.origin.x, f.origin.y + rect.origin.y, rect.size.width, rect.size.height);
}
- (NSRect)convertRectFromScreen:(NSRect)rect {
    NSRect f = [self frame];
    return NSMakeRect(rect.origin.x - f.origin.x, rect.origin.y - f.origin.y, rect.size.width, rect.size.height);
}
- (NSAppearance *)appearance {
    return objc_getAssociatedObject(self, &kEdenWindowAppearanceKey);
}
- (void)setAppearance:(NSAppearance *)appearance {
    objc_setAssociatedObject(self, &kEdenWindowAppearanceKey, appearance, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    [self _edenInvalidateAppearanceFlush];
    [[self _backgroundView] _propagateEffectiveAppearanceChange];
    [self _updateVisualEffectBackdrop];
    [self _invalidateTitlebar];
    /* Defer presentation to the run loop so a synchronous theme handler that
     * flushes right after this does not produce a duplicate frame (#149). */
    [self setViewsNeedDisplay:YES];
}
- (NSAppearance *)effectiveAppearance {
    NSAppearance *own = [self appearance];
    if (own != nil) return own;
    return NSApp ? [NSApp effectiveAppearance] : [NSAppearance _systemAppearance];
}
- (void)toggleFullScreen:(id)sender {
    (void)sender;
    NSView *contentView=[self contentView];
    if(contentView==nil)
        return;
    if(([self styleMask]&NSWindowStyleMaskFullScreen)!=0 || [contentView isInFullScreenMode]){
        [contentView exitFullScreenModeWithOptions:nil];
    } else {
        NSScreen *screen=[self screen];
        if(screen==nil)
            screen=[NSScreen mainScreen];
        [contentView enterFullScreenMode:screen withOptions:nil];
    }
}
- (NSUInteger)occlusionState { return 2; /* NSWindowOcclusionStateVisible */ }

- (NSRect)contentLayoutRect {
    unsigned styleMask = [self styleMask];
    CGFloat top = 0.0, left = 0.0, bottom = 0.0, right = 0.0;
    CGNativeBorderFrameWidthsForStyle(styleMask, &top, &left, &bottom, &right);
    (void)left;
    (void)bottom;
    (void)right;

    CGFloat toolbarHeight = 0.0;
    if (_toolbar != nil && [_toolbar isVisible]) {
        NSView *toolbarView = [_toolbar _view];
        if (toolbarView != nil && ![toolbarView isHidden]) {
            toolbarHeight = [toolbarView frame].size.height;
        }
    }

    CGFloat inset;
    if (EdenContentLayoutUsesFullFrame(styleMask)) {
        inset = toolbarHeight > top ? toolbarHeight : top;
    } else {
        inset = top + toolbarHeight;
    }
    CGFloat height = _frame.size.height - inset;
    if (height < 0.0) {
        height = 0.0;
    }
    return NSMakeRect(0.0, 0.0, _frame.size.width, height);
}
@end

static char kEdenWindowRestorableKey;
static char kEdenWindowRestorationClassKey;
static char kEdenWindowSnapshotDisableCountKey;

@implementation NSWindow (NSUserInterfaceRestoration)

-(BOOL)isRestorable {
    NSNumber *override = objc_getAssociatedObject(self, &kEdenWindowRestorableKey);
    if (override != nil)
        return [override boolValue];
    return (_styleMask & NSTitledWindowMask) != 0;
}

-(void)setRestorable:(BOOL)flag {
    objc_setAssociatedObject(self, &kEdenWindowRestorableKey,
                             [NSNumber numberWithBool:flag],
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

-(Class)restorationClass {
    return (Class)objc_getAssociatedObject(self, &kEdenWindowRestorationClassKey);
}

-(void)setRestorationClass:(Class)restorationClass {
    objc_setAssociatedObject(self, &kEdenWindowRestorationClassKey,
                             (id)restorationClass, OBJC_ASSOCIATION_ASSIGN);
}

-(void)disableSnapshotRestoration {
    NSNumber *n = objc_getAssociatedObject(self, &kEdenWindowSnapshotDisableCountKey);
    NSInteger count = (n != nil) ? [n integerValue] : 0;
    objc_setAssociatedObject(self, &kEdenWindowSnapshotDisableCountKey,
                             [NSNumber numberWithInteger:count + 1],
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

-(void)enableSnapshotRestoration {
    NSNumber *n = objc_getAssociatedObject(self, &kEdenWindowSnapshotDisableCountKey);
    NSInteger count = (n != nil) ? [n integerValue] : 0;
    if (count > 0)
        count--;
    objc_setAssociatedObject(self, &kEdenWindowSnapshotDisableCountKey,
                             count > 0 ? [NSNumber numberWithInteger:count] : nil,
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

-(void)encodeRestorableStateWithCoder:(NSCoder *)coder {
    [super encodeRestorableStateWithCoder:coder];
    if (coder == nil || ![coder allowsKeyedCoding])
        return;
    [coder encodeObject:NSStringFromClass([self class]) forKey:@"NSClassName"];
    [coder encodeObject:[self stringWithSavedFrame] forKey:@"NSWindowFrame"];
    [coder encodeInteger:(NSInteger)_styleMask forKey:@"NSStyleMask"];
    [coder encodeObject:(_title != nil ? _title : @"") forKey:@"NSTitle"];
    [coder encodeInteger:(NSInteger)_number forKey:@"NSWindowNumber"];
    if ([_delegate respondsToSelector:@selector(window:willEncodeRestorableState:)]) {
        [_delegate window:self willEncodeRestorableState:coder];
    }
}

-(void)restoreStateWithCoder:(NSCoder *)coder {
    [super restoreStateWithCoder:coder];
    if (coder == nil || ![coder allowsKeyedCoding])
        return;
    if ([_delegate respondsToSelector:@selector(window:didDecodeRestorableState:)]) {
        [_delegate window:self didDecodeRestorableState:coder];
    }
}

@end

@implementation NSWindow (EdenTitlebarLayoutDirection)

-(NSUserInterfaceLayoutDirection)windowTitlebarLayoutDirection {
    if (NSApp != nil && [NSApp respondsToSelector:@selector(userInterfaceLayoutDirection)])
        return [NSApp userInterfaceLayoutDirection];
    return NSUserInterfaceLayoutDirectionLeftToRight;
}

@end

void CGNativeBorderFrameWidthsForStyle(unsigned styleMask,CGFloat *top,CGFloat *left,
                                       CGFloat *bottom,CGFloat *right);

CGRect CGInsetRectForNativeWindowBorder(CGRect frame,unsigned styleMask) {
    CGFloat top, left, bottom, right;
    CGNativeBorderFrameWidthsForStyle(styleMask, &top, &left, &bottom, &right);
    (void)left;
    (void)bottom;
    (void)right;
    frame.size.height -= top;
    return frame;
}

CGRect CGOutsetRectForNativeWindowBorder(CGRect frame,unsigned styleMask) {
    CGFloat top, left, bottom, right;
    CGNativeBorderFrameWidthsForStyle(styleMask, &top, &left, &bottom, &right);
    (void)left;
    (void)bottom;
    (void)right;
    frame.size.height += top;
    return frame;
}

void CGNativeBorderFrameWidthsForStyle(unsigned styleMask,CGFloat *top,CGFloat *left,
                                       CGFloat *bottom,CGFloat *right)
{
    if (styleMask & NSDocModalWindowMask) {
        *top=0;
        *left=0;
        *bottom=0;
        *right=0;
        return;
    }
    switch(styleMask & 0x0FFF) {
        case NSBorderlessWindowMask:
            *top=0;
            *left=0;
            *bottom=0;
            *right=0;
            break;
        // FIXME: tool window style?
        default:
            *top = HM_CSD_TITLEBAR_HEIGHT_PT;
            *left=0;
            *bottom=0;
            *right=0;
    }
}
