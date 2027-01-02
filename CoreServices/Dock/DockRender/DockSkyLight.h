/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockSkyLight.h -- internal SkyLightBridge.
 *
 * The only file in the Dock that talks to SkyLight, CoreGraphics window
 * services and the CARenderServer maintenance port.  Every call here maps to
 * an EdenOS SkyLight API (display properties, window list, activate, dock
 * rect).
 */

#ifndef DOCK_SKYLIGHT_H
#define DOCK_SKYLIGHT_H

#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import "DockTypes.h"
#include "SkyLight/SkyLight.h"
#include "CARenderProto.h"

@interface DockDisplayInfo : NSObject
@property (nonatomic) uint32_t displayID;
@property (nonatomic) double originXPx;
@property (nonatomic) double originYPx;
@property (nonatomic) double pixelWidth;
@property (nonatomic) double pixelHeight;
@property (nonatomic) double scale;          /* 1.0 or 2.0 */
@property (nonatomic) double menuBarHeightPx;
@property (nonatomic) BOOL isMain;
- (double)widthPt;
- (double)heightPt;
@end

@interface DockSkyLight : NSObject

/* ---- Display / session facts ------------------------------------------ */

+ (NSArray<DockDisplayInfo *> *)displays;
+ (DockDisplayInfo *)mainDisplayInfo;
+ (CGSConnectionID)connection;

/* ---- Fixed full-display transparent window at the Dock level ---------- */

/* Creates ONE window with a fixed full-display pixel frame.  The window is
 * never moved, resized, re-shaped or re-ordered during hover/magnification/
 * auto-hide; its layer content is provided by the remote CAContext. */
+ (CGSWindowID)createFixedWindowWithFramePx:(CGRect)framePx
                                      level:(int)level
                                      title:(NSString *)title;

+ (void)orderWindow:(CGSWindowID)wid front:(BOOL)front;
+ (void)setWindowResolution:(CGSWindowID)wid scale:(double)scale;
+ (void)setWindowFramePx:(CGRect)framePx forWindow:(CGSWindowID)wid;
+ (void)setWindowBackdrop:(CGSWindowID)wid
                 material:(int32_t)material
               appearance:(int32_t)appearance
               blurRadius:(float)blurRadius
             cornerRadius:(float)cornerRadius
              tintOpacity:(float)tintOpacity;
+ (void)releaseWindow:(CGSWindowID)wid;

/* SLSSetDockRectWithOrientation.  `rectPx` is in display-local backing pixels
 * (the units used by EdenOS SkyLightServer's g_dock_* window avoidance). */
+ (int)setDockRect:(CGRect)rectPx orientation:(int32_t)orientation reason:(int32_t)reason;

/* ---- CARenderServer maintenance-channel helpers ----------------------- */

+ (mach_port_t)renderServerPort;
+ (int)copyWindowList:(ca_msg_win_list_rep_t *)outRep flags:(uint32_t)flags;
+ (int)desktopQuery:(ca_msg_desktop_ctrl_rep_t *)outRep;
+ (int)activateWindow:(uint32_t)wid unminimize:(BOOL)unminimize title:(const char *)title;
+ (int)setCursorShape:(uint32_t)shape;
+ (uint32_t)postReopenNotificationForPid:(int32_t)pid;

/* Notify(3) topic names published by SkyLightServer (CARenderProto.h). */
+ (NSString *)windowListChangedTopic;
+ (NSString *)displayGeometryChangedTopic;
+ (NSString *)shieldStateChangedTopic;

@end

#endif /* DOCK_SKYLIGHT_H */
