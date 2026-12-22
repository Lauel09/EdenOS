/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * CADisplayLink.h — Apple-compatible display refresh timer backed by
 * CoreVideo's CVDisplayLink (vblank-paced by SkyLightServer).
 */

#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#import <QuartzCore/CABase.h>
#import <QuartzCore/CAFrameRateRange.h>

NS_ASSUME_NONNULL_BEGIN

@interface CADisplayLink : NSObject

+ (CADisplayLink *)displayLinkWithTarget:(id)target selector:(SEL)sel;

- (void)addToRunLoop:(NSRunLoop *)runloop forMode:(NSString *)mode;
- (void)removeFromRunLoop:(NSRunLoop *)runloop forMode:(NSString *)mode;
- (void)invalidate;

@property (readonly, nonatomic) CFTimeInterval timestamp;
@property (readonly, nonatomic) CFTimeInterval duration;
@property (readonly, nonatomic) CFTimeInterval targetTimestamp;

@property (getter=isPaused, nonatomic) BOOL paused;
@property (nonatomic) NSInteger frameInterval;
@property (nonatomic) NSInteger preferredFramesPerSecond;
@property (nonatomic) CAFrameRateRange preferredFrameRateRange;

@end

NS_ASSUME_NONNULL_END
