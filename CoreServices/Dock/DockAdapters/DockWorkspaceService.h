/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockWorkspaceService.h -- running applications, windows and app actions.
 *
 * EdenOS publishes window-list changes as a notify(3) topic; NSWorkspace
 * launch/terminate/activate/hide notifications are consumed as well.  No
 * timers or polling loops are used: a snapshot is rebuilt only when one of
 * those event sources fires.
 */

#ifndef DOCK_WORKSPACE_SERVICE_H
#define DOCK_WORKSPACE_SERVICE_H

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

@interface DockWindowInfo : NSObject
@property (nonatomic) uint32_t wid;
@property (nonatomic) int32_t pid;
@property (nonatomic, copy) NSString *title;
@property (nonatomic, copy) NSString *appName;
@property (nonatomic) double x, y, width, height; /* backing pixels */
@property (nonatomic) int32_t level;
@property (nonatomic) BOOL onscreen;
@property (nonatomic) BOOL minimized;
@property (nonatomic) BOOL focused;
@property (nonatomic) BOOL titled;
- (instancetype)initWithWid:(uint32_t)wid;
@end

@interface DockAppInfo : NSObject
@property (nonatomic) int32_t pid;
@property (nonatomic, copy) NSString *bundleIdentifier;
@property (nonatomic, copy) NSString *name;
@property (nonatomic, copy) NSString *bundlePath;
@property (nonatomic, copy) NSString *executablePath;
@property (nonatomic, copy) NSArray<DockWindowInfo *> *windows;
@property (nonatomic) BOOL focused;
@end

@interface DockWorkspaceService : NSObject

@property (nonatomic, copy, nullable) void (^onChange)(void); /* main queue */
/* Screen-lock shield transitions (notify topic org.edenos.skylight.shieldStateChanged). */
@property (nonatomic, copy, nullable) void (^onShieldStateChanged)(BOOL locked); /* main queue */

+ (instancetype)sharedService;

- (void)start;
- (void)stop;

/* Last shield state delivered by SkyLightServer (1 = locked). */
- (BOOL)isScreenLocked;

/* Latest snapshot rebuilt from the event-driven window list + process table. */
- (NSArray<DockAppInfo *> *)runningApps;
- (NSArray<DockWindowInfo *> *)allWindows;

/* Bring a window (and its owner) forward; optionally unminimize it. */
- (BOOL)activateWindow:(uint32_t)wid title:(nullable NSString *)title;
- (BOOL)activateApp:(DockAppInfo *)app;

/* Launch through LaunchServices on a background queue; completion on main. */
- (void)launchApplicationAtPath:(NSString *)path completion:(nullable void (^)(BOOL ok))completion;

/* SIGTERM (force = SIGKILL) on a background queue. */
- (void)terminateApp:(DockAppInfo *)app force:(BOOL)force;

- (BOOL)isApplicationAtPathRunning:(NSString *)path;

/* Open a file/folder/URL with the default handler (LaunchServices). */
- (void)openPath:(NSString *)path completion:(nullable void (^)(BOOL ok))completion;
- (void)openURLString:(NSString *)urlString completion:(nullable void (^)(BOOL ok))completion;

/* Reveal a file/folder in Atlas (EdenOS's Finder) or open its parent. */
- (BOOL)revealPathInFileManager:(NSString *)path;

/* Process-wide hide/show state (SkyLight process manager). */
- (BOOL)setHidden:(BOOL)hidden forApp:(DockAppInfo *)app;

/* Post the AppKit reopen notification to an application (dock icon click with
 * no windows). */
- (void)reopenApp:(DockAppInfo *)app;

@end

NS_ASSUME_NONNULL_END

#endif /* DOCK_WORKSPACE_SERVICE_H */
