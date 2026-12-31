/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockRenderService.h -- per-display Core Animation bar.
 *
 * Owns exactly one fixed-bounds transparent SkyLight window (level 20) and
 * one remote CAContext whose root layer is the pure CALayer tree:
 * shelf layer, one layer set per tile (icon, indicator, badge, progress),
 * one shared hover-label layer, separators and the expanded-stack overlay.
 * No AppKit view is ever created; no backing surface is reallocated after
 * -start.
 */

#ifndef DOCK_RENDER_SERVICE_H
#define DOCK_RENDER_SERVICE_H

#import <Foundation/Foundation.h>
#import "DockTypes.h"

NS_ASSUME_NONNULL_BEGIN

@interface DockRenderService : NSObject

/* Called on the main queue whenever an asynchronously rasterized icon
 * texture becomes available (the owner re-applies the current frame). */
@property (nonatomic, copy, nullable) void (^onIconReady)(void);

/* Called on the main queue whenever a background-prepared hover label
 * measurement and surface become available. */
@property (nonatomic, copy, nullable) void (^onLabelReady)(void);

/* Invoked on the main queue when the compositor's monitor geometry changes
 * (scale / pixel size); the owner rebuilds its layout for the new geometry. */
@property (nonatomic, copy, nullable) void (^onGeometryChanged)(void);

/* Prepare hover label sizes and surfaces in the background for the given
 * titles at the renderer's current backing scale and theme. */
- (void)prepareLabelsForTitles:(NSArray<NSString *> *)titles;

/* Non-blocking lookup of a cached hover label cartouche size in logical
 * points.  Returns YES when ready; returns NO and schedules background
 * preparation when missing. */
- (BOOL)cachedLabelSizePt:(DockSize *)outSize forTitle:(NSString *)title;

/* Drop all cached label sizes and surfaces. */
- (void)clearLabelCache;

- (instancetype)initWithDisplayID:(uint32_t)displayID
                           sizePx:(DockSize)sizePx
                     backingScale:(double)backingScale;

- (uint32_t)displayID;
- (uint32_t)windowID;

/* Create the fixed window + CAContext + layer tree and order it in. */
- (BOOL)start;
- (void)stop;

/* Replace the theme snapshot and rebuild material textures (shelf caps/fill,
 * dots, separators, placeholders).  Commits when the bar is running. */
- (void)setThemeSnapshot:(const DockTheme *)theme;

/* Apply one vblank worth of layout.  Only layer position / bounds /
 * transform / opacity / hidden / contents are touched, inside one
 * CATransaction with actions disabled, then the tree is flushed once.
 * Safe to call only on the main thread. */
- (void)commitRenderFrame:(const DockRenderFrame *)frame;

/* Show/hide the whole layer tree (visibility policy, screen lock).  The
 * window and context stay alive so showing again is allocation-free. */
- (void)setTreeVisible:(BOOL)visible;
- (BOOL)isTreeVisible;

/* Reserve screen space through SkyLight only when the rect actually changed.
 * `rectPx` is in display-local backing pixels; `orientation` is a
 * DOCK_ORIENTATION_* value. */
- (void)setReservedRectPx:(DockRect)rectPx orientation:(int32_t)orientation;

/* Logical display geometry the renderer was built for. */
- (DockSize)pixelSize;
- (double)backingScale;

@end

NS_ASSUME_NONNULL_END

#endif /* DOCK_RENDER_SERVICE_H */
