/* SPDX-License-Identifier: MPL-2.0 */
/*
 * NSWindow+ToolbarStyle.m -- Modern macOS NSWindow toolbar style and titlebar
 * appearance properties with toolbar height/layout integration.
 */

#import <AppKit/NSApplication.h>
#import <AppKit/NSWindow+ToolbarStyle.h>
#import <AppKit/NSToolbar.h>
#import <AppKit/NSToolbarView.h>
#import <Foundation/NSUserDefaults.h>
#import <objc/runtime.h>

@interface NSWindow (NSToolbarStylePrivate)
- (void)_toolbarSizeDidChangeFromOldHeight:(CGFloat)oldHeight;
@end

@interface NSToolbar (NSToolbarStylePrivate)
- (NSToolbarView *)_view;
- (CGFloat)visibleHeight;
@end

@interface _EdenWindowToolbarStyleState : NSObject {
  @public
    NSWindowToolbarStyle toolbarStyle;
    BOOL titlebarAppearsTransparent;
    NSWindowTitleVisibility titleVisibility;
    NSTitlebarSeparatorStyle titlebarSeparatorStyle;
}
@end

@implementation _EdenWindowToolbarStyleState

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        toolbarStyle = NSWindowToolbarStyleAutomatic;
        titlebarAppearsTransparent = NO;
        titleVisibility = NSWindowTitleVisible;
        titlebarSeparatorStyle = NSTitlebarSeparatorStyleAutomatic;
    }
    return self;
}

@end

static const char kEdenWindowToolbarStyleStateKey = 0;

@implementation NSWindow (ToolbarStyle)

- (_EdenWindowToolbarStyleState *)_edenToolbarStyleState {
    _EdenWindowToolbarStyleState *state =
        objc_getAssociatedObject(self, &kEdenWindowToolbarStyleStateKey);
    if (state == nil) {
        state = [[[_EdenWindowToolbarStyleState alloc] init] autorelease];
        objc_setAssociatedObject(self, &kEdenWindowToolbarStyleStateKey, state,
                                 OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    }
    return state;
}

- (void)_edenNotifyToolbarStyleChanged {
    NSToolbar *tb = [self toolbar];
    if (tb != nil) {
        CGFloat oldHeight = [tb visibleHeight];
        if ([self respondsToSelector:@selector(_toolbarSizeDidChangeFromOldHeight:)]) {
            [self _toolbarSizeDidChangeFromOldHeight:oldHeight];
        }
        [[tb _view] setNeedsDisplay:YES];
    }
}

- (NSWindowToolbarStyle)toolbarStyle {
    return [self _edenToolbarStyleState]->toolbarStyle;
}

- (void)setToolbarStyle:(NSWindowToolbarStyle)style {
    _EdenWindowToolbarStyleState *state = [self _edenToolbarStyleState];
    if (state->toolbarStyle != style) {
        state->toolbarStyle = style;
        [self _edenNotifyToolbarStyleChanged];
    }
}

- (BOOL)titlebarAppearsTransparent {
    return [self _edenToolbarStyleState]->titlebarAppearsTransparent;
}

- (void)setTitlebarAppearsTransparent:(BOOL)transparent {
    _EdenWindowToolbarStyleState *state = [self _edenToolbarStyleState];
    if (state->titlebarAppearsTransparent != transparent) {
        state->titlebarAppearsTransparent = transparent;
        [self _edenNotifyToolbarStyleChanged];
    }
}

- (NSWindowTitleVisibility)titleVisibility {
    return [self _edenToolbarStyleState]->titleVisibility;
}

- (void)setTitleVisibility:(NSWindowTitleVisibility)visibility {
    _EdenWindowToolbarStyleState *state = [self _edenToolbarStyleState];
    if (state->titleVisibility != visibility) {
        state->titleVisibility = visibility;
        [self _edenNotifyToolbarStyleChanged];
    }
}

- (NSTitlebarSeparatorStyle)titlebarSeparatorStyle {
    return [self _edenToolbarStyleState]->titlebarSeparatorStyle;
}

- (void)setTitlebarSeparatorStyle:(NSTitlebarSeparatorStyle)style {
    _EdenWindowToolbarStyleState *state = [self _edenToolbarStyleState];
    if (state->titlebarSeparatorStyle != style) {
        state->titlebarSeparatorStyle = style;
        [self _edenNotifyToolbarStyleChanged];
    }
}

- (NSRect)contentLayoutRect {
    NSRect f = [self frame];
    NSRect localFrame = NSMakeRect(0.0, 0.0, f.size.width, f.size.height);
    NSUInteger styleMask = [self styleMask];
    NSUInteger nonFullMask = styleMask & ~NSWindowStyleMaskFullSizeContentView;
    NSRect r = [[self class] contentRectForFrameRect:localFrame styleMask:nonFullMask];
    if ((styleMask & NSWindowStyleMaskFullSizeContentView) != 0) {
        CGFloat titlebarH = localFrame.size.height - r.size.height;
        NSView *cv = [self contentView];
        if (cv != nil) {
            NSRect cb = [cv bounds];
            r = NSMakeRect(0.0, 0.0, cb.size.width, cb.size.height);
            if (titlebarH > 0.0 && r.size.height > titlebarH) {
                r.size.height -= titlebarH;
            }
        }
    }
    NSToolbar *tb = [self toolbar];
    if (tb != nil && [tb isVisible]) {
        CGFloat tbH = [tb visibleHeight];
        if (tbH > 0.0 && r.size.height > tbH) {
            r.size.height -= tbH;
        }
    }
    if (r.size.width < 0.0) {
        r.size.width = 0.0;
    }
    if (r.size.height < 0.0) {
        r.size.height = 0.0;
    }
    return r;
}

@end

static BOOL gEdenAllowsAutomaticWindowTabbing = YES;

@implementation NSWindow (AutomaticWindowTabbing)

+ (BOOL)allowsAutomaticWindowTabbing {
    return gEdenAllowsAutomaticWindowTabbing;
}

+ (void)setAllowsAutomaticWindowTabbing:(BOOL)flag {
    gEdenAllowsAutomaticWindowTabbing = flag ? YES : NO;
}

+ (NSWindowUserTabbingPreference)userTabbingPreference {
    NSString *mode = [[NSUserDefaults standardUserDefaults] stringForKey:@"AppleWindowTabbingMode"];
    if ([mode isEqualToString:@"always"]) {
        return NSWindowUserTabbingPreferenceAlways;
    }
    if ([mode isEqualToString:@"manual"]) {
        return NSWindowUserTabbingPreferenceManual;
    }
    return NSWindowUserTabbingPreferenceInFullScreen;
}

@end

@implementation NSApplication (EdenModalStatus)

- (BOOL)_isRunningAppModal {
    return [self modalWindow] != nil;
}

@end
