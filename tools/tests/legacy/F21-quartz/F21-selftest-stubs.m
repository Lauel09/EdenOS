/* SPDX-License-Identifier: MPL-2.0 */
/* Host self-test scaffolding: stand-ins for the guest-only pieces CALayer
 * references, so the QuartzCore sources can be exercised against the host's
 * CoreGraphics without a boot. */
#import <Foundation/Foundation.h>
#import <QuartzCore/CALayerContext.h>
#import <QuartzCore/CARenderServer.h>
#include <stdlib.h>

@interface NSThread (F21SelfTest)
- (NSMutableDictionary *)sharedDictionary;
@end
@implementation NSThread (F21SelfTest)
- (NSMutableDictionary *)sharedDictionary {
    static NSMutableDictionary *dict;
    if (dict == nil) dict = [[NSMutableDictionary alloc] init];
    return dict;
}
@end

NSThread *NSCurrentThread(void) {
    return [NSThread currentThread];
}

void NSUnimplementedMethod(void) {
    abort();
}

@implementation CALayerContext
- (void)deleteTextureId:(id)textureId {
}
- (void)startTimerIfNeeded {
}
@end

void _CACommitAllClients(void) {
}
