/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockHost.h -- small Swift-facing facade over the internal SkyLight bridge.
 *
 * DockCore/DockApp never import SkyLight headers directly; this facade is the
 * only Swift-visible surface for display enumeration and cache invalidation.
 * The implementation (DockHost.m) owns the SkyLight / Icons includes.
 */

#ifndef DOCK_HOST_H
#define DOCK_HOST_H

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

@interface DockDisplayDescriptor : NSObject
@property (nonatomic) uint32_t displayID;
@property (nonatomic) double originXPx;
@property (nonatomic) double originYPx;
@property (nonatomic) double pixelWidth;
@property (nonatomic) double pixelHeight;
@property (nonatomic) double scale;
@property (nonatomic) double menuBarHeightPx;
@property (nonatomic) BOOL isMain;
- (double)widthPt;
- (double)heightPt;
@end

@interface DockHost : NSObject

/* Displays the Dock should place a bar on (currently the single active
 * SkyLight display, main first).  Never empty. */
+ (NSArray<DockDisplayDescriptor *> *)displays;
+ (uint32_t)mainDisplayID;

/* Drop every cached icon texture (theme family or backing scale changed). */
+ (void)invalidateIconTextures;

/* True when the Dock must not draw at all (lock shield active). */
+ (BOOL)isShieldActive;

/* Creates an EdenOS QuartzCore CADisplayLink targeting `selector` on
 * `target` (returned as id so Swift does not depend on host-SDK
 * availability of +displayLinkWithTarget:selector:). */
+ (id)createDisplayLinkWithTarget:(id)target selector:(SEL)selector;

@end

NS_ASSUME_NONNULL_END

#endif /* DOCK_HOST_H */
