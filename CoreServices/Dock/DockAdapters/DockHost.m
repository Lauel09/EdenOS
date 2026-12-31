/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockHost.m -- Swift-facing facade over the internal SkyLight bridge.
 */

#import "DockHost.h"
#import "DockSkyLight.h"
#import "DockIcons.h"
#import <QuartzCore/CADisplayLink.h>
#import <notify.h>

@implementation DockDisplayDescriptor

- (double)widthPt {
    return self.scale > 0 ? self.pixelWidth / self.scale : self.pixelWidth;
}

- (double)heightPt {
    return self.scale > 0 ? self.pixelHeight / self.scale : self.pixelHeight;
}

@end

@implementation DockHost

+ (NSArray<DockDisplayDescriptor *> *)displays {
    NSArray<DockDisplayInfo *> *infos = [DockSkyLight displays];
    NSMutableArray *out = [NSMutableArray arrayWithCapacity:infos.count];
    for (DockDisplayInfo *d in infos) {
        DockDisplayDescriptor *desc = [[DockDisplayDescriptor alloc] init];
        desc.displayID = d.displayID;
        desc.originXPx = d.originXPx;
        desc.originYPx = d.originYPx;
        desc.pixelWidth = d.pixelWidth;
        desc.pixelHeight = d.pixelHeight;
        desc.scale = d.scale;
        desc.menuBarHeightPx = d.menuBarHeightPx;
        desc.isMain = d.isMain;
        [out addObject:desc];
    }
    return out;
}

+ (uint32_t)mainDisplayID {
    return (uint32_t)SLMainDisplayID();
}

+ (void)invalidateIconTextures {
    [[DockIconCache sharedCache] removeAllTextures];
}

+ (BOOL)isShieldActive {
    int token = 0;
    if (notify_register_check(CA_SHIELD_STATE_NOTIFY_NAME, &token) != NOTIFY_STATUS_OK) {
        return NO;
    }
    uint64_t state = 0;
    BOOL locked = NO;
    if (notify_get_state(token, &state) == NOTIFY_STATUS_OK) {
        locked = (state != 0);
    }
    notify_cancel(token);
    return locked;
}

+ (id)createDisplayLinkWithTarget:(id)target selector:(SEL)selector {
    return [CADisplayLink displayLinkWithTarget:target selector:selector];
}

@end

/* Swift SDK Foundation.swiftinterface emits __swift_objectForKeyedSubscript:
 * and __swift_setObject:forKeyedSubscript: for NSDictionary/NSMutableDictionary
 * subscripting; provide them until EdenOS Foundation exports them directly. */
@implementation NSDictionary (DockSwiftSubscriptCompat)
- (id)__swift_objectForKeyedSubscript:(id)key {
    return key != nil ? [self objectForKey:key] : nil;
}
@end

@implementation NSMutableDictionary (DockSwiftSubscriptCompat)
- (void)__swift_setObject:(id)obj forKeyedSubscript:(id<NSCopying>)key {
    if (key == nil) {
        return;
    }
    if (obj != nil) {
        [self setObject:obj forKey:key];
    } else {
        [self removeObjectForKey:key];
    }
}
@end
