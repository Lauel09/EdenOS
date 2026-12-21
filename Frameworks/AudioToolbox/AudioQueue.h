/* SPDX-License-Identifier: MPL-2.0 */
/*
 * AudioQueue.h -- Clean-room AudioToolbox AudioQueue public interface.
 *
 * Copyright (C) 2026 Siddharth Upadhyay.
 */

#ifndef EDEN_AUDIOQUEUE_H
#define EDEN_AUDIOQUEUE_H

#include <CoreAudio/CoreAudio.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdbool.h>
#include <stdint.h>

#if defined(__cplusplus)
extern "C" {
#endif

#ifndef AT_EXTERN
#define AT_EXTERN extern __attribute__((visibility("default")))
#endif

typedef struct OpaqueAudioQueue *AudioQueueRef;
typedef UInt32 AudioQueuePropertyID;
typedef UInt32 AudioQueueParameterID;
typedef Float32 AudioQueueParameterValue;

enum {
    kAudioQueueErr_InvalidBuffer        = -66687,
    kAudioQueueErr_BufferEmpty          = -66686,
    kAudioQueueErr_DisposalPending      = -66685,
    kAudioQueueErr_InvalidProperty      = -66684,
    kAudioQueueErr_InvalidPropertySize  = -66683,
    kAudioQueueErr_InvalidParameter     = -66682,
    kAudioQueueErr_CannotStart          = -66681,
    kAudioQueueErr_InvalidDevice        = -66680,
    kAudioQueueErr_BufferInQueue        = -66679,
    kAudioQueueErr_InvalidRunState      = -66678,
    kAudioQueueErr_InvalidQueueType     = -66677,
    kAudioQueueErr_EnqueueDuringReset   = -66632,
    kAudioQueueErr_InvalidOfflineMode   = -66626
};

enum {
    kAudioQueueProperty_IsRunning         = 'aqrn',
    kAudioQueueProperty_StreamDescription = 'aqft',
    kAudioQueueProperty_CurrentDevice     = 'aqcd',
    kAudioQueueProperty_MagicCookie       = 'aqmc'
};

enum {
    kAudioQueueParam_Volume             = 1,
    kAudioQueueParam_PlayRate           = 2,
    kAudioQueueParam_Pitch              = 3,
    kAudioQueueParam_Pan                = 13
};

typedef struct AudioQueueBuffer {
    const UInt32                  mAudioDataBytesCapacity;
    void * const                  mAudioData;
    UInt32                        mAudioDataByteSize;
    void                         *mUserData;
    const UInt32                  mPacketDescriptionCapacity;
    AudioStreamPacketDescription * const mPacketDescriptions;
    UInt32                        mPacketDescriptionCount;
} AudioQueueBuffer;

typedef AudioQueueBuffer *AudioQueueBufferRef;

typedef void (*AudioQueueOutputCallback)(
    void               *inUserData,
    AudioQueueRef       inAQ,
    AudioQueueBufferRef inBuffer);

typedef void (*AudioQueueInputCallback)(
    void                               *inUserData,
    AudioQueueRef                       inAQ,
    AudioQueueBufferRef                 inBuffer,
    const AudioTimeStamp               *inStartTime,
    UInt32                              inNumberPacketDescriptions,
    const AudioStreamPacketDescription *inPacketDescs);

AT_EXTERN OSStatus AudioQueueNewOutput(
    const AudioStreamBasicDescription *inFormat,
    AudioQueueOutputCallback           inCallbackProc,
    void                              *inUserData,
    CFRunLoopRef                       inCallbackRunLoop,
    CFStringRef                        inCallbackRunLoopMode,
    UInt32                             inFlags,
    AudioQueueRef                     *outAQ);

AT_EXTERN OSStatus AudioQueueNewInput(
    const AudioStreamBasicDescription *inFormat,
    AudioQueueInputCallback            inCallbackProc,
    void                              *inUserData,
    CFRunLoopRef                       inCallbackRunLoop,
    CFStringRef                        inCallbackRunLoopMode,
    UInt32                             inFlags,
    AudioQueueRef                     *outAQ);

AT_EXTERN OSStatus AudioQueueAllocateBuffer(
    AudioQueueRef        inAQ,
    UInt32               inBufferByteSize,
    AudioQueueBufferRef *outBuffer);

AT_EXTERN OSStatus AudioQueueAllocateBufferWithPacketDescriptions(
    AudioQueueRef        inAQ,
    UInt32               inBufferByteSize,
    UInt32               inNumberPacketDescriptions,
    AudioQueueBufferRef *outBuffer);

AT_EXTERN OSStatus AudioQueueFreeBuffer(
    AudioQueueRef       inAQ,
    AudioQueueBufferRef inBuffer);

AT_EXTERN OSStatus AudioQueueEnqueueBuffer(
    AudioQueueRef                       inAQ,
    AudioQueueBufferRef                 inBuffer,
    UInt32                              inNumPacketDescs,
    const AudioStreamPacketDescription *inPacketDescs);

AT_EXTERN OSStatus AudioQueueStart(
    AudioQueueRef         inAQ,
    const AudioTimeStamp *inStartTime);

AT_EXTERN OSStatus AudioQueueStop(
    AudioQueueRef inAQ,
    Boolean       inImmediate);

AT_EXTERN OSStatus AudioQueuePause(AudioQueueRef inAQ);
AT_EXTERN OSStatus AudioQueueFlush(AudioQueueRef inAQ);
AT_EXTERN OSStatus AudioQueueReset(AudioQueueRef inAQ);

AT_EXTERN OSStatus AudioQueueDispose(
    AudioQueueRef inAQ,
    Boolean       inImmediate);

AT_EXTERN OSStatus AudioQueueGetProperty(
    AudioQueueRef        inAQ,
    AudioQueuePropertyID inID,
    void                *outData,
    UInt32              *ioDataSize);

AT_EXTERN OSStatus AudioQueueSetProperty(
    AudioQueueRef        inAQ,
    AudioQueuePropertyID inID,
    const void          *inData,
    UInt32               inDataSize);

AT_EXTERN OSStatus AudioQueueGetParameter(
    AudioQueueRef             inAQ,
    AudioQueueParameterID     inParamID,
    AudioQueueParameterValue *outValue);

AT_EXTERN OSStatus AudioQueueSetParameter(
    AudioQueueRef            inAQ,
    AudioQueueParameterID    inParamID,
    AudioQueueParameterValue inValue);

#if defined(__cplusplus)
}
#endif

#endif /* EDEN_AUDIOQUEUE_H */
