/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * CADisplayLink.h — Apple-compatible display refresh timer backed by
 * CoreVideo's CVDisplayLink (vblank-paced by SkyLightServer).
 */

#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#import <QuartzCore/CABase.h>

NS_ASSUME_NONNULL_BEGIN

typedef struct CAFrameRateRange {
    float minimum;
    float maximum;
    float preferred;
} CAFrameRateRange;

extern const CAFrameRateRange CAFrameRateRangeDefault;

static inline CAFrameRateRange CAFrameRateRangeMake(float minimum, float maximum, float preferred) {
    CAFrameRateRange range = { minimum, maximum, preferred };
    return range;
}

static inline BOOL CAFrameRateRangeIsEqualToRange(CAFrameRateRange range, CAFrameRateRange other) {
    return range.minimum == other.minimum &&
           range.maximum == other.maximum &&
           range.preferred == other.preferred;
}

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
