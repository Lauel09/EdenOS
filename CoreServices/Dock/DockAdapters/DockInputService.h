/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockInputService.h -- pointer/keyboard event source for the Dock.
 *
 * The Dock window is a non-activating overlay, so events are read from the
 * IOHID event system monitor stream (the same source SkyLightServer uses to
 * move the cursor).  Events are delivered on the main queue; state changes
 * are cheap and only wake the display link.
 */

#ifndef DOCK_INPUT_SERVICE_H
#define DOCK_INPUT_SERVICE_H

#import <Foundation/Foundation.h>
#include <stdint.h>
#import "DockTypes.h"

NS_ASSUME_NONNULL_BEGIN

enum {
    DOCK_INPUT_POINTER_MOVE = 0,
    DOCK_INPUT_LEFT_DOWN = 1,
    DOCK_INPUT_LEFT_UP = 2,
    DOCK_INPUT_RIGHT_DOWN = 3,
    DOCK_INPUT_RIGHT_UP = 4,
    DOCK_INPUT_OTHER_DOWN = 5,
    DOCK_INPUT_OTHER_UP = 6,
    DOCK_INPUT_KEY_DOWN = 7
};

/* macOS virtual key code for Escape (kVK_Escape). */
#define DOCK_KEY_ESCAPE 53

@interface DockInputEvent : NSObject
@property (nonatomic) int32_t kind;
@property (nonatomic) double xPx, yPx; /* display-local backing pixels */
@property (nonatomic) uint32_t buttons; /* combined HID button mask */
@property (nonatomic) uint32_t keyCode;
@property (nonatomic) BOOL controlDown;
@end

@interface DockInputService : NSObject

@property (nonatomic, copy, nullable) void (^handler)(DockInputEvent *event); /* main queue */

- (void)start;
- (void)stop;

/* Last pointer position in backing pixels. */
- (DockPoint)cursorPositionPx;

/* Sets the dock resize cursor override (0 = arrow, 1 = horizontal resize,
 * 2 = vertical resize).  Uses the SkyLight cursor shape action. */
- (void)setResizeCursorMode:(int32_t)mode;

@end

NS_ASSUME_NONNULL_END

#endif /* DOCK_INPUT_SERVICE_H */
