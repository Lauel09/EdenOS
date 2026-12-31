/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockIPCServer.h -- com.apple.dock.server Mach service.
 *
 * Wire-compatible with DockIPC.h, which AppKit's NSDockTile compiles against:
 *   DOCK_MSG_SET_BADGE  NSDockTile -setBadgeLabel:/ -display
 *   DOCK_MSG_QUERY      geometry + tile snapshot for diagnostic clients
 */

#ifndef DOCK_IPC_SERVER_H
#define DOCK_IPC_SERVER_H

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

@interface DockIPCTileSnapshot : NSObject
@property (nonatomic, copy) NSString *name;
@property (nonatomic, copy) NSString *badge;
@property (nonatomic) int32_t centerXPx;
@property (nonatomic) int32_t centerYPx;
@property (nonatomic) int32_t running;
@property (nonatomic) int32_t minimized;
@end

@interface DockIPCSnapshot : NSObject
@property (nonatomic) int32_t dockX, dockY, dockW, dockH; /* backing pixels */
@property (nonatomic, copy) NSArray<DockIPCTileSnapshot *> *tiles;
@end

#ifdef DOCK_SWIFT_IMPORT
#define DOCK_STRING_DICT NSDictionary<NSString *, NSString *>
#else
#define DOCK_STRING_DICT NSDictionary
#endif

@interface DockIPCServer : NSObject

/* Called on the main queue with the full badge table after any change.
 * Keys are lowercased bundle identifiers or application names. */
@property (nonatomic, copy, nullable) void (^onBadgesChanged)(DOCK_STRING_DICT *badges);

/* Called synchronously from the IPC thread; must be safe to call from a
 * background thread and return promptly. */
@property (nonatomic, copy, nullable) DockIPCSnapshot * (^snapshotProvider)(void);

- (BOOL)start;
- (void)stop;

/* Thread-safe lookup used by DockCore when (re)building tiles. */
- (nullable NSString *)badgeForBundleIdentifier:(nullable NSString *)bundleIdentifier
                                  name:(nullable NSString *)name;
- (DOCK_STRING_DICT *)allBadges;

@end

NS_ASSUME_NONNULL_END

#endif /* DOCK_IPC_SERVER_H */
