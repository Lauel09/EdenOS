/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_AVFOUNDATION_AVAUDIOFORMAT_H
#define EDEN_AVFOUNDATION_AVAUDIOFORMAT_H

#import <Foundation/Foundation.h>
#import <CoreAudio/CoreAudio.h>
#import <CoreMedia/CMFormatDescription.h>

typedef uint32_t AVAudioFrameCount;
typedef int64_t  AVAudioFramePosition;
typedef uint32_t AVAudioChannelCount;
typedef NSUInteger AVAudioNodeBus;

typedef NS_ENUM(NSUInteger, AVAudioCommonFormat) {
    AVAudioOtherFormat      = 0,
    AVAudioPCMFormatFloat32 = 1,
    AVAudioPCMFormatFloat64 = 2,
    AVAudioPCMFormatInt16   = 3,
    AVAudioPCMFormatInt32   = 4
};

@interface AVAudioFormat : NSObject

- (instancetype)initWithStreamDescription:(const AudioStreamBasicDescription *)asbd;
- (instancetype)initStandardFormatWithSampleRate:(double)sampleRate channels:(AVAudioChannelCount)channels;
- (instancetype)initWithCommonFormat:(AVAudioCommonFormat)format
                          sampleRate:(double)sampleRate
                            channels:(AVAudioChannelCount)channels
                         interleaved:(BOOL)interleaved;

@property (nonatomic, readonly, getter=isStandard) BOOL standard;
@property (nonatomic, readonly) AVAudioCommonFormat commonFormat;
@property (nonatomic, readonly) AVAudioChannelCount channelCount;
@property (nonatomic, readonly) double sampleRate;
@property (nonatomic, readonly, getter=isInterleaved) BOOL interleaved;
@property (nonatomic, readonly) const AudioStreamBasicDescription *streamDescription;
@property (nonatomic, readonly) NSDictionary *settings;

@end

#endif /* EDEN_AVFOUNDATION_AVAUDIOFORMAT_H */
