/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_AVFOUNDATION_AVASSETREADER_H
#define EDEN_AVFOUNDATION_AVASSETREADER_H

#import <Foundation/Foundation.h>
#import <CoreMedia/CoreMedia.h>
#import <AVFoundation/AVAsset.h>
#import <AVFoundation/AVMediaFormat.h>

typedef NS_ENUM(NSInteger, AVAssetReaderStatus) {
    AVAssetReaderStatusUnknown   = 0,
    AVAssetReaderStatusReading   = 1,
    AVAssetReaderStatusCompleted = 2,
    AVAssetReaderStatusFailed    = 3,
    AVAssetReaderStatusCancelled = 4
};

extern NSString *const AVFormatIDKey;

@interface AVAssetReaderOutput : NSObject

@property (nonatomic, readonly) AVMediaType mediaType;
@property (nonatomic) BOOL alwaysCopiesSampleData;

- (CMSampleBufferRef)copyNextSampleBuffer CF_RETURNS_RETAINED;

@end

@interface AVAssetReaderTrackOutput : AVAssetReaderOutput

+ (instancetype)assetReaderTrackOutputWithTrack:(AVAssetTrack *)track
                                 outputSettings:(NSDictionary *)outputSettings;
- (instancetype)initWithTrack:(AVAssetTrack *)track
               outputSettings:(NSDictionary *)outputSettings;

@property (nonatomic, readonly) AVAssetTrack *track;
@property (nonatomic, readonly, copy) NSDictionary *outputSettings;

@end

@interface AVAssetReader : NSObject

+ (instancetype)assetReaderWithAsset:(AVAsset *)asset error:(NSError **)outError;
- (instancetype)initWithAsset:(AVAsset *)asset error:(NSError **)outError;

@property (nonatomic, readonly, retain) AVAsset *asset;
@property (nonatomic, readonly) AVAssetReaderStatus status;
@property (nonatomic, readonly) NSError *error;
@property (nonatomic) CMTimeRange timeRange;
@property (nonatomic, readonly) NSArray *outputs;

- (BOOL)canAddOutput:(AVAssetReaderOutput *)output;
- (void)addOutput:(AVAssetReaderOutput *)output;
- (BOOL)startReading;
- (void)cancelReading;

@end

#endif /* EDEN_AVFOUNDATION_AVASSETREADER_H */
