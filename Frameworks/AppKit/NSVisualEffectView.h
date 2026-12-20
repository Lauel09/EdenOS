/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * NSVisualEffectView.h — Public AppKit vibrancy & backdrop material view
 * Copyright (C) 2026 EdenOS Contributors
 */

#import <AppKit/NSView.h>
#import <AppKit/NSCell.h>
#import <AppKit/NSAppearance.h>
#import <AppKit/AppKitExport.h>

@class NSImage;

typedef NS_ENUM(NSInteger, NSVisualEffectMaterial) {
    NSVisualEffectMaterialAppearanceBased = 0,
    NSVisualEffectMaterialLight = 1,
    NSVisualEffectMaterialDark = 2,
    NSVisualEffectMaterialTitlebar = 3,
    NSVisualEffectMaterialSelection = 4,
    NSVisualEffectMaterialMenu = 5,
    NSVisualEffectMaterialPopover = 6,
    NSVisualEffectMaterialSidebar = 7,
    NSVisualEffectMaterialMediumLight = 8,
    NSVisualEffectMaterialUltraDark = 9,
    NSVisualEffectMaterialHeaderView = 10,
    NSVisualEffectMaterialSheet = 11,
    NSVisualEffectMaterialWindowBackground = 12,
    NSVisualEffectMaterialHUDWindow = 13,
    NSVisualEffectMaterialFullScreenUI = 15,
    NSVisualEffectMaterialToolTip = 17,
    NSVisualEffectMaterialContentBackground = 18,
    NSVisualEffectMaterialUnderWindowBackground = 21,
    NSVisualEffectMaterialUnderPageBackground = 22
};

typedef NS_ENUM(NSInteger, NSVisualEffectBlendingMode) {
    NSVisualEffectBlendingModeBehindWindow = 0,
    NSVisualEffectBlendingModeWithinWindow = 1
};

typedef NS_ENUM(NSInteger, NSVisualEffectState) {
    NSVisualEffectStateFollowsWindowActiveState = 0,
    NSVisualEffectStateActive = 1,
    NSVisualEffectStateInactive = 2
};

@interface NSVisualEffectView : NSView {
    NSVisualEffectMaterial _material;
    NSVisualEffectBlendingMode _blendingMode;
    NSVisualEffectState _state;
    NSImage *_maskImage;
    BOOL _emphasized;
}

@property (assign) NSVisualEffectMaterial material;
@property (readonly) NSBackgroundStyle interiorBackgroundStyle;
@property (assign) NSVisualEffectBlendingMode blendingMode;
@property (assign) NSVisualEffectState state;
@property (retain) NSImage *maskImage;
@property (getter=isEmphasized) BOOL emphasized;

- (NSVisualEffectMaterial)material;
- (void)setMaterial:(NSVisualEffectMaterial)material;

- (NSBackgroundStyle)interiorBackgroundStyle;

- (NSVisualEffectBlendingMode)blendingMode;
- (void)setBlendingMode:(NSVisualEffectBlendingMode)blendingMode;

- (NSVisualEffectState)state;
- (void)setState:(NSVisualEffectState)state;

- (NSImage *)maskImage;
- (void)setMaskImage:(NSImage *)maskImage;

- (BOOL)isEmphasized;
- (void)setEmphasized:(BOOL)emphasized;

- (BOOL)allowsVibrancy;

@end
