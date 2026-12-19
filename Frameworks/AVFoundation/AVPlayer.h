/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_AVFOUNDATION_AVPLAYER_H
#define EDEN_AVFOUNDATION_AVPLAYER_H

#import <Foundation/Foundation.h>
#import <CoreMedia/CoreMedia.h>
#import <AVFoundation/AVAsset.h>

typedef NS_ENUM(NSInteger, AVPlayerItemStatus) {
    AVPlayerItemStatusUnknown     = 0,
    AVPlayerItemStatusReadyToPlay = 1,
    AVPlayerItemStatusFailed      = 2
};

typedef NS_ENUM(NSInteger, AVPlayerStatus) {
    AVPlayerStatusUnknown     = 0,
    AVPlayerStatusReadyToPlay = 1,
    AVPlayerStatusFailed      = 2
};

@interface AVPlayerItem : NSObject

+ (instancetype)playerItemWithURL:(NSURL *)URL;
+ (instancetype)playerItemWithAsset:(AVAsset *)asset;
- (instancetype)initWithURL:(NSURL *)URL;
- (instancetype)initWithAsset:(AVAsset *)asset;

@property (nonatomic, readonly) AVAsset *asset;
@property (nonatomic, readonly) AVPlayerItemStatus status;
@property (nonatomic, readonly) NSError *error;
@property (nonatomic, readonly) CMTime duration;

- (CMTime)currentTime;
- (void)seekToTime:(CMTime)time completionHandler:(void (^)(BOOL finished))completionHandler;
- (void)seekToTime:(CMTime)time
   toleranceBefore:(CMTime)toleranceBefore
    toleranceAfter:(CMTime)toleranceAfter
 completionHandler:(void (^)(BOOL finished))completionHandler;

@end

@interface AVPlayer : NSObject

+ (instancetype)playerWithURL:(NSURL *)URL;
+ (instancetype)playerWithPlayerItem:(AVPlayerItem *)item;
- (instancetype)initWithURL:(NSURL *)URL;
- (instancetype)initWithPlayerItem:(AVPlayerItem *)item;

@property (nonatomic, readonly) AVPlayerStatus status;
@property (nonatomic, readonly) NSError *error;
@property (nonatomic, readonly) AVPlayerItem *currentItem;
@property (nonatomic) float rate;
@property (nonatomic) float volume;
@property (nonatomic, getter=isMuted) BOOL muted;

- (CMTime)currentTime;
- (void)play;
- (void)pause;
- (void)replaceCurrentItemWithPlayerItem:(AVPlayerItem *)item;
- (void)seekToTime:(CMTime)time;
- (void)seekToTime:(CMTime)time completionHandler:(void (^)(BOOL finished))completionHandler;
- (void)seekToTime:(CMTime)time
   toleranceBefore:(CMTime)toleranceBefore
    toleranceAfter:(CMTime)toleranceAfter
 completionHandler:(void (^)(BOOL finished))completionHandler;

@end

#endif /* EDEN_AVFOUNDATION_AVPLAYER_H */
