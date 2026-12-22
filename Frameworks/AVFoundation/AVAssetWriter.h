/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_AVFOUNDATION_AVASSETWRITER_H
#define EDEN_AVFOUNDATION_AVASSETWRITER_H

#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>
#import <AVFoundation/AVMediaFormat.h>
#import <AVFoundation/AVMetadataItem.h>

typedef NS_ENUM(NSInteger, AVAssetWriterStatus) {
    AVAssetWriterStatusUnknown = 0,
    AVAssetWriterStatusWriting = 1,
    AVAssetWriterStatusCompleted = 2,
    AVAssetWriterStatusFailed = 3,
    AVAssetWriterStatusCancelled = 4,
};

@class AVAssetWriterInput;

@interface AVAssetWriter : NSObject

+ (instancetype)assetWriterWithURL:(NSURL *)outputURL
                          fileType:(AVFileType)outputFileType
                             error:(NSError **)outError;
- (instancetype)initWithURL:(NSURL *)outputURL
                   fileType:(AVFileType)outputFileType
                      error:(NSError **)outError;

@property (nonatomic, readonly, copy) NSURL *outputURL;
@property (nonatomic, readonly, copy) AVFileType outputFileType;
@property (nonatomic, readonly) NSArray *availableMediaTypes;
@property (nonatomic, readonly) AVAssetWriterStatus status;
@property (nonatomic, readonly) NSError *error;
@property (nonatomic, copy) NSArray *metadata;
@property (nonatomic) BOOL shouldOptimizeForNetworkUse;
@property (nonatomic) CMTime movieFragmentInterval;
@property (nonatomic) CMTimeScale movieTimeScale;
@property (nonatomic, readonly) NSArray *inputs;

- (BOOL)canApplyOutputSettings:(NSDictionary *)outputSettings
                  forMediaType:(AVMediaType)mediaType;
- (BOOL)canAddInput:(AVAssetWriterInput *)input;
- (void)addInput:(AVAssetWriterInput *)input;

- (BOOL)startWriting;
- (void)startSessionAtSourceTime:(CMTime)startTime;
- (void)endSessionAtSourceTime:(CMTime)endTime;
- (void)cancelWriting;
- (BOOL)finishWriting;
- (void)finishWritingWithCompletionHandler:(void (^)(void))handler;

@end

@interface AVAssetWriterInput : NSObject

+ (instancetype)assetWriterInputWithMediaType:(AVMediaType)mediaType
                               outputSettings:(NSDictionary *)outputSettings;
+ (instancetype)assetWriterInputWithMediaType:(AVMediaType)mediaType
                               outputSettings:(NSDictionary *)outputSettings
                             sourceFormatHint:(CMFormatDescriptionRef)sourceFormatHint;

- (instancetype)initWithMediaType:(AVMediaType)mediaType
                   outputSettings:(NSDictionary *)outputSettings;
- (instancetype)initWithMediaType:(AVMediaType)mediaType
                   outputSettings:(NSDictionary *)outputSettings
                 sourceFormatHint:(CMFormatDescriptionRef)sourceFormatHint;

@property (nonatomic, readonly) AVMediaType mediaType;
@property (nonatomic, readonly) NSDictionary *outputSettings;
@property (nonatomic, readonly) CMFormatDescriptionRef sourceFormatHint;
@property (nonatomic, readonly, getter=isReadyForMoreMediaData) BOOL readyForMoreMediaData;
@property (nonatomic) BOOL expectsMediaDataInRealTime;
@property (nonatomic) CGAffineTransform transform;
@property (nonatomic) CMTimeScale mediaTimeScale;
@property (nonatomic, copy) NSArray *metadata;
@property (nonatomic) BOOL marksOutputTrackAsEnabled;

- (void)requestMediaDataWhenReadyOnQueue:(dispatch_queue_t)queue usingBlock:(void (^)(void))block;
- (BOOL)appendSampleBuffer:(CMSampleBufferRef)sampleBuffer;
- (void)markAsFinished;

@end

@interface AVAssetWriterInputPixelBufferAdaptor : NSObject

+ (instancetype)assetWriterInputPixelBufferAdaptorWithAssetWriterInput:(AVAssetWriterInput *)input
                                           sourcePixelBufferAttributes:
                                               (NSDictionary *)
                                                   sourcePixelBufferAttributes;

- (instancetype)initWithAssetWriterInput:(AVAssetWriterInput *)input
             sourcePixelBufferAttributes:
                 (NSDictionary *)sourcePixelBufferAttributes;

@property (nonatomic, readonly) AVAssetWriterInput *assetWriterInput;
@property (nonatomic, readonly) NSDictionary *sourcePixelBufferAttributes;
@property (nonatomic, readonly) CVPixelBufferPoolRef pixelBufferPool;

- (BOOL)appendPixelBuffer:(CVPixelBufferRef)pixelBuffer
     withPresentationTime:(CMTime)presentationTime;

@end

#endif /* EDEN_AVFOUNDATION_AVASSETWRITER_H */
