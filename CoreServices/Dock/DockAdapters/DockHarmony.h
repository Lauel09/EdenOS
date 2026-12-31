/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockHarmony.h -- Harmony Shell integration for the Dock.
 *
 * Subscribes to HSUIThemeObserver (notify-driven, no polling) and publishes
 * an immutable DockTheme snapshot.  The observer callback is delivered on the
 * main queue, so DockCore can re-layout and re-texture from it directly.
 */

#ifndef DOCK_HARMONY_H
#define DOCK_HARMONY_H

#import <Foundation/Foundation.h>
#import "DockTypes.h"

NS_ASSUME_NONNULL_BEGIN

@interface DockHarmonyService : NSObject

+ (instancetype)sharedService;

/* Copy of the last valid theme snapshot.  Never returns an invalid theme
 * after +startObservingWithHandler: has succeeded once. */
- (DockTheme)currentTheme;

/* Monotonic counter bumped on every accepted theme refresh.  Lets callers
 * cheaply detect whether cached texture sets are stale. */
- (uint64_t)themeGeneration;

/* Starts (or replaces) the observer.  `handler` runs on the main queue after
 * the snapshot has been refreshed.  Returns NO if the initial live theme load
 * failed (currentTheme still holds the Modern fallback). */
- (BOOL)startObservingWithHandler:(void (^)(void))handler;

- (void)stopObserving;

/* Re-read the live theme synchronously and notify if the observer is active. */
- (void)refreshNow;

@end

NS_ASSUME_NONNULL_END

#endif /* DOCK_HARMONY_H */
