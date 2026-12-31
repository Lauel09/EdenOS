/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockIcons.h -- asynchronous, zero-copy icon texture cache.
 *
 * Each tile icon is rasterized once on a background queue at its maximum
 * magnified size (largeSize points x backing scale) into an IOSurfaceRef.
 * Lookups on the render path are synchronous dictionary hits; a miss returns
 * nil, schedules the job once and calls the completion on the main queue.
 */

#ifndef DOCK_ICONS_H
#define DOCK_ICONS_H

#import <Foundation/Foundation.h>
#import <IOSurface/IOSurface.h>
#import "DockTypes.h"

typedef struct DockIconRequest {
    int32_t source;        /* DOCK_ICON_SOURCE_* */
    int32_t family;        /* CUIHarmonyThemeFamily for CUICopyHarmonyAppIcon */
    int32_t flags;         /* DOCK_ICON_FLAG_* */
    double pointSize;      /* logical raster size (e.g. largeSize) */
    double scale;          /* backing scale, 1.0 or 2.0 */
    char path[1024];
    char harmonyId[48];
    char bundleID[160];
} DockIconRequest;

/* Stable cache key for a request (also used to detect per-tile changes). */
NSString *DockIconRequestKey(const DockIconRequest *request);

@interface DockIconCache : NSObject

@property (nonatomic, copy) void (^onReady)(void); /* main queue */

+ (instancetype)sharedCache;

/* Main-thread synchronous lookup.  On a miss, returns nil and schedules the
 * rasterization on the background queue exactly once per key. */
- (IOSurfaceRef)copyTextureForKey:(NSString *)key
                          request:(const DockIconRequest *)request
                            theme:(const DockTheme *)theme;

/* Invalidate every entry (theme family change, scale change, ...). */
- (void)removeAllTextures;

/* Number of live texture entries (diagnostics). */
- (NSUInteger)count;

@end

/* Generic themed icon artwork (used by the cache and texture rebuilds). */
IOSurfaceRef DockIconCreateApplicationTexture(const DockIconRequest *request,
                                              const DockTheme *theme);
IOSurfaceRef DockIconCreateFileTexture(const DockIconRequest *request, const DockTheme *theme);
IOSurfaceRef DockIconCreateTrashTexture(const DockIconRequest *request, const DockTheme *theme);
IOSurfaceRef DockIconCreateWindowTexture(const DockIconRequest *request, const DockTheme *theme);
IOSurfaceRef DockIconCreateURLTexture(const DockIconRequest *request, const DockTheme *theme);
IOSurfaceRef DockIconCreatePlaceholderTexture(const DockTheme *theme, double pixelSize);
IOSurfaceRef DockIconCreateFolderArtTexture(int family, BOOL dark, double pixelSize);

#endif /* DOCK_ICONS_H */
