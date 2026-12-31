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
    NSMutableArray<DockDisplayDescriptor *> *out = [NSMutableArray arrayWithCapacity:infos.count];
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
