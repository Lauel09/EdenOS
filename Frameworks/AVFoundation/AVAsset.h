/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_AVFOUNDATION_AVASSET_H
#define EDEN_AVFOUNDATION_AVASSET_H

#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreMedia/CoreMedia.h>
#import <AVFoundation/AVMediaFormat.h>

typedef int32_t CMPersistentTrackID;

typedef NS_ENUM(NSInteger, AVKeyValueStatus) {
    AVKeyValueStatusUnknown = 0,
    AVKeyValueStatusLoading = 1,
    AVKeyValueStatusLoaded = 2,
    AVKeyValueStatusFailed = 3,
    AVKeyValueStatusCancelled = 4
};

@protocol AVAsynchronousKeyValueLoading
@required
- (AVKeyValueStatus)statusOfValueForKey:(NSString *)key error:(NSError **)outError;
- (void)loadValuesAsynchronouslyForKeys:(NSArray *)keys completionHandler:(void (^)(void))handler;
@end

@class AVAssetTrack;

@interface AVAsset : NSObject <AVAsynchronousKeyValueLoading>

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

@interface AVAssetTrack : NSObject <AVAsynchronousKeyValueLoading>

@property (nonatomic, readonly, weak) AVAsset *asset;
@property (nonatomic, readonly) CMPersistentTrackID trackID;
@property (nonatomic, readonly) AVMediaType mediaType;
@property (nonatomic, readonly) CMTimeRange timeRange;
@property (nonatomic, readonly) CMTimeScale naturalTimeScale;
@property (nonatomic, readonly) NSArray *formatDescriptions;
@property (nonatomic, readonly, getter=isPlayable) BOOL playable;
@property (nonatomic, readonly, getter=isEnabled) BOOL enabled;
@property (nonatomic, readonly) float estimatedDataRate;
@property (nonatomic, readonly) CGSize naturalSize;
@property (nonatomic, readonly) CGAffineTransform preferredTransform;

@end

@interface NSValue (AVFoundationExtensions)

+ (NSValue *)valueWithCMTime:(CMTime)time;
@property (nonatomic, readonly) CMTime CMTimeValue;

+ (NSValue *)valueWithCMTimeRange:(CMTimeRange)timeRange;
@property (nonatomic, readonly) CMTimeRange CMTimeRangeValue;

+ (NSValue *)valueWithCMTimeMapping:(CMTimeMapping)timeMapping;
@property (nonatomic, readonly) CMTimeMapping CMTimeMappingValue;

@end

#endif /* EDEN_AVFOUNDATION_AVASSET_H */
