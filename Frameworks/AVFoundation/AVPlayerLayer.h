/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_AVFOUNDATION_AVPLAYERLAYER_H
#define EDEN_AVFOUNDATION_AVPLAYERLAYER_H

#import <Foundation/Foundation.h>
#import <QuartzCore/CALayer.h>
#import <AVFoundation/AVPlayer.h>

typedef NSString *AVLayerVideoGravity;

FOUNDATION_EXPORT AVLayerVideoGravity const AVLayerVideoGravityResizeAspect;
FOUNDATION_EXPORT AVLayerVideoGravity const AVLayerVideoGravityResizeAspectFill;
FOUNDATION_EXPORT AVLayerVideoGravity const AVLayerVideoGravityResize;

@interface AVPlayerLayer : CALayer

+ (AVPlayerLayer *)playerLayerWithPlayer:(AVPlayer *)player;

@property (nonatomic, retain) AVPlayer *player;
@property (copy) AVLayerVideoGravity videoGravity;
@property (nonatomic, readonly, getter=isReadyForDisplay) BOOL readyForDisplay;
@property (nonatomic, readonly) CGRect videoRect;

@end

#endif /* EDEN_AVFOUNDATION_AVPLAYERLAYER_H */
