/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import <Cocoa/Cocoa.h>

NS_ASSUME_NONNULL_BEGIN

@class VesperConduit;
@class VesperLoom;

// Owns the one window, its PTY shell, and the composed title
// ("Documents — -zsh — 80×24"). Counterpart of Terminal.app's TTWindowController
// + TTWindow, stripped of tabs, profiles, toolbars and restoration.
@interface VesperStagehand : NSWindowController

@property (nonatomic, strong, readonly) VesperConduit *conduit;
@property (nonatomic, strong, readonly) VesperLoom *loom;

- (instancetype)init;

@end

NS_ASSUME_NONNULL_END
