/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_AVFOUNDATION_AVASSET_H
#define EDEN_AVFOUNDATION_AVASSET_H

#import <Foundation/Foundation.h>
#import <CoreMedia/CoreMedia.h>
#import <AVFoundation/AVMediaFormat.h>

typedef int32_t CMPersistentTrackID;

@class AVAssetTrack;

@interface AVAsset : NSObject

+ (instancetype)assetWithURL:(NSURL *)URL;

@property (nonatomic, readonly) CMTime duration;
@property (nonatomic, readonly) NSArray *tracks;
@property (nonatomic, readonly, getter=isPlayable) BOOL playable;
@property (nonatomic, readonly, getter=isReadable) BOOL readable;
@property (nonatomic, readonly) BOOL hasProtectedContent;

- (NSArray *)tracksWithMediaType:(AVMediaType)mediaType;
- (AVAssetTrack *)trackWithTrackID:(CMPersistentTrackID)trackID;

@end

@interface AVURLAsset : AVAsset

+ (instancetype)URLAssetWithURL:(NSURL *)URL options:(NSDictionary *)options;
- (instancetype)initWithURL:(NSURL *)URL options:(NSDictionary *)options;

@property (nonatomic, readonly, copy) NSURL *URL;

@end

@interface AVAssetTrack : NSObject

@property (nonatomic, readonly, weak) AVAsset *asset;
@property (nonatomic, readonly) CMPersistentTrackID trackID;
@property (nonatomic, readonly) AVMediaType mediaType;
@property (nonatomic, readonly) CMTimeRange timeRange;
@property (nonatomic, readonly) CMTimeScale naturalTimeScale;
@property (nonatomic, readonly) NSArray *formatDescriptions;
@property (nonatomic, readonly, getter=isPlayable) BOOL playable;
@property (nonatomic, readonly, getter=isEnabled) BOOL enabled;
@property (nonatomic, readonly) float estimatedDataRate;

@end

#endif /* EDEN_AVFOUNDATION_AVASSET_H */
