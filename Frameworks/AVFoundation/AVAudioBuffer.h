/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_AVFOUNDATION_AVAUDIOBUFFER_H
#define EDEN_AVFOUNDATION_AVAUDIOBUFFER_H

#import <Foundation/Foundation.h>
#import <AVFoundation/AVAudioFormat.h>

@interface AVAudioBuffer : NSObject

@property (nonatomic, readonly) AVAudioFormat *format;
@property (nonatomic, readonly) const AudioBufferList *audioBufferList;
@property (nonatomic, readonly) AudioBufferList *mutableAudioBufferList;

@end

@interface AVAudioPCMBuffer : AVAudioBuffer

- (instancetype)initWithPCMFormat:(AVAudioFormat *)format frameCapacity:(AVAudioFrameCount)frameCapacity;

@property (nonatomic, readonly) AVAudioFrameCount frameCapacity;
@property (nonatomic) AVAudioFrameCount frameLength;
@property (nonatomic, readonly) NSUInteger stride;
@property (nonatomic, readonly) float * const *floatChannelData;
@property (nonatomic, readonly) int16_t * const *int16ChannelData;
@property (nonatomic, readonly) int32_t * const *int32ChannelData;

@end

#endif /* EDEN_AVFOUNDATION_AVAUDIOBUFFER_H */
