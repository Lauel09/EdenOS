/* SPDX-License-Identifier: MPL-2.0 */
/*
 * NSWindow+ToolbarStyle.m -- Modern macOS NSWindow toolbar style and titlebar
 * appearance properties with toolbar height/layout integration.
 */

#import <AppKit/NSWindow+ToolbarStyle.h>
#import <AppKit/NSApplication.h>
#import <AppKit/NSToolbar.h>
#import <AppKit/NSToolbarView.h>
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
static const char kEdenWindowIdentifierKey = 0;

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
    if ([self respondsToSelector:@selector(_backgroundView)]) {
        NSView *bg = [self performSelector:@selector(_backgroundView)];
        if ([bg respondsToSelector:@selector(_edenSyncJoinedTitlebarOverlay)]) {
            [bg performSelector:@selector(_edenSyncJoinedTitlebarOverlay)];
        }
        [bg setNeedsDisplay:YES];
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

@end

@implementation NSWindow (EdenUserInterfaceItemIdentification)

- (NSString *)identifier {
    return objc_getAssociatedObject(self, &kEdenWindowIdentifierKey);
}

- (void)setIdentifier:(NSString *)identifier {
    objc_setAssociatedObject(self, &kEdenWindowIdentifierKey, identifier,
                             OBJC_ASSOCIATION_COPY_NONATOMIC);
}

@end

@interface NSApplication (EdenAppModalState)
- (BOOL)_isRunningAppModal;
@end

@implementation NSApplication (EdenAppModalState)

- (BOOL)_isRunningAppModal {
    return ([self modalWindow] != nil);
}

@end
