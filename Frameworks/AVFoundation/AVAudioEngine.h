/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_AVFOUNDATION_AVAUDIOENGINE_H
#define EDEN_AVFOUNDATION_AVAUDIOENGINE_H

#import <Foundation/Foundation.h>
#import <AVFoundation/AVAudioFormat.h>
#import <AVFoundation/AVAudioBuffer.h>
#import <AVFoundation/AVAudioFile.h>

@class AVAudioEngine;
@class AVAudioTime;

typedef void (^AVAudioNodeTapBlock)(AVAudioPCMBuffer *buffer, AVAudioTime *when);

typedef NS_OPTIONS(NSUInteger, AVAudioPlayerNodeBufferOptions) {
    AVAudioPlayerNodeBufferLoops          = 1UL << 0,
    AVAudioPlayerNodeBufferInterrupts     = 1UL << 1,
    AVAudioPlayerNodeBufferInterruptsAtLoop = 1UL << 2
};

@interface AVAudioTime : NSObject
@property (nonatomic, readonly) uint64_t hostTime;
@property (nonatomic, readonly) int64_t sampleTime;
@property (nonatomic, readonly) double sampleRate;
@property (nonatomic, readonly, getter=isHostTimeValid) BOOL hostTimeValid;
@property (nonatomic, readonly, getter=isSampleTimeValid) BOOL sampleTimeValid;
+ (instancetype)timeWithSampleTime:(int64_t)sampleTime atRate:(double)sampleRate;
+ (instancetype)timeWithHostTime:(uint64_t)hostTime;
- (instancetype)initWithSampleTime:(int64_t)sampleTime atRate:(double)sampleRate;
- (instancetype)initWithHostTime:(uint64_t)hostTime;
@end

@interface AVAudioNode : NSObject

@property (nonatomic, readonly, weak) AVAudioEngine *engine;
@property (nonatomic, readonly) NSUInteger numberOfInputs;
@property (nonatomic, readonly) NSUInteger numberOfOutputs;

- (AVAudioFormat *)outputFormatForBus:(AVAudioNodeBus)bus;
- (AVAudioFormat *)inputFormatForBus:(AVAudioNodeBus)bus;
- (void)installTapOnBus:(AVAudioNodeBus)bus
             bufferSize:(AVAudioFrameCount)bufferSize
                 format:(AVAudioFormat *)format
                  block:(AVAudioNodeTapBlock)tapBlock;
- (void)removeTapOnBus:(AVAudioNodeBus)bus;
- (void)reset;

@end

@interface AVAudioIONode : AVAudioNode
@property (nonatomic, readonly) NSTimeInterval presentationLatency;
@end

@interface AVAudioOutputNode : AVAudioIONode
@end

@interface AVAudioInputNode : AVAudioIONode
@end

@interface AVAudioMixerNode : AVAudioNode
@property (nonatomic) float outputVolume;
@property (nonatomic, readonly) AVAudioNodeBus nextAvailableInputBus;
@end

@interface AVAudioPlayerNode : AVAudioNode

- (void)scheduleBuffer:(AVAudioPCMBuffer *)buffer completionHandler:(void (^)(void))completionHandler;
- (void)scheduleBuffer:(AVAudioPCMBuffer *)buffer
                atTime:(AVAudioTime *)when
               options:(AVAudioPlayerNodeBufferOptions)options
     completionHandler:(void (^)(void))completionHandler;
- (void)scheduleFile:(AVAudioFile *)file
              atTime:(AVAudioTime *)when
   completionHandler:(void (^)(void))completionHandler;

- (void)play;
- (void)pause;
- (void)stop;

@property (nonatomic, readonly, getter=isPlaying) BOOL playing;
@property (nonatomic) float volume;

@end

@interface AVAudioEngine : NSObject

- (void)attachNode:(AVAudioNode *)node;
- (void)detachNode:(AVAudioNode *)node;

- (void)connect:(AVAudioNode *)node1
             to:(AVAudioNode *)node2
        fromBus:(AVAudioNodeBus)bus1
          toBus:(AVAudioNodeBus)bus2
         format:(AVAudioFormat *)format;

- (void)connect:(AVAudioNode *)node1
             to:(AVAudioNode *)node2
         format:(AVAudioFormat *)format;

- (void)disconnectNodeInput:(AVAudioNode *)node bus:(AVAudioNodeBus)bus;
- (void)disconnectNodeInput:(AVAudioNode *)node;
- (void)disconnectNodeOutput:(AVAudioNode *)node bus:(AVAudioNodeBus)bus;
- (void)disconnectNodeOutput:(AVAudioNode *)node;

- (void)prepare;
- (BOOL)startAndReturnError:(NSError **)outError;
- (void)pause;
- (void)stop;
- (void)reset;

@property (nonatomic, readonly) AVAudioOutputNode *outputNode;
@property (nonatomic, readonly) AVAudioInputNode *inputNode;
@property (nonatomic, readonly) AVAudioMixerNode *mainMixerNode;
@property (nonatomic, readonly, getter=isRunning) BOOL running;
@property (nonatomic, readonly, copy) NSSet *attachedNodes;

@end

#endif /* EDEN_AVFOUNDATION_AVAUDIOENGINE_H */
