/* SPDX-License-Identifier: MPL-2.0 */
/*
 * AudioQueue.c -- Clean-room AudioToolbox AudioQueue implementation
 * wired directly to CoreAudio.framework (default output device IOProc).
 *
 * Copyright (C) 2026 Siddharth Upadhyay.
 */

#include "AudioToolbox.h"
#include "AudioQueue.h"

#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#define AQ_MAX_BUFFERS 64U

typedef struct aq_buf_node {
    AudioQueueBuffer    pub;
    UInt32              read_offset;
    bool                in_queue;
    bool                in_done;
    struct aq_buf_node *next;
} aq_buf_node_t;

struct OpaqueAudioQueue {
    pthread_mutex_t             lock;
    pthread_cond_t              cb_cond;
    pthread_t                   cb_thread;
    bool                        cb_thread_running;
    bool                        cb_thread_stop;

    AudioStreamBasicDescription format;
    AudioQueueOutputCallback    callback;
    void                       *user_data;
    Float32                     volume;

    AudioDeviceID               device_id;
    AudioDeviceIOProcID         io_proc_id;
    bool                        running;
    bool                        paused;
    bool                        disposing;

    aq_buf_node_t              *all_bufs[AQ_MAX_BUFFERS];
    UInt32                      all_count;

    /* Pending FIFO (consumed by CoreAudio IOProc) */
    aq_buf_node_t              *pend_head;
    aq_buf_node_t              *pend_tail;

    /* Completed FIFO (dispatched by cb_thread) */
    aq_buf_node_t              *done_head;
    aq_buf_node_t              *done_tail;
};

static void aq_push_done_locked(struct OpaqueAudioQueue *aq, aq_buf_node_t *node) {
    node->in_queue = false;
    node->in_done  = true;
    node->next     = NULL;
    if (aq->done_tail) {
        aq->done_tail->next = node;
        aq->done_tail = node;
    } else {
        aq->done_head = aq->done_tail = node;
    }
    pthread_cond_signal(&aq->cb_cond);
}

static void *aq_cb_thread_main(void *arg) {
    struct OpaqueAudioQueue *aq = (struct OpaqueAudioQueue *)arg;
    while (1) {
        pthread_mutex_lock(&aq->lock);
        while (!aq->done_head && !aq->cb_thread_stop) {
            pthread_cond_wait(&aq->cb_cond, &aq->lock);
        }
        aq_buf_node_t *node = aq->done_head;
        if (node) {
            aq->done_head = node->next;
            if (!aq->done_head) aq->done_tail = NULL;
            node->next    = NULL;
            node->in_done = false;
            AudioQueueOutputCallback cb = aq->callback;
            void *ud = aq->user_data;
            bool disposing = aq->disposing;
            pthread_mutex_unlock(&aq->lock);

            if (cb && !disposing) {
                cb(ud, aq, &node->pub);
            }
            continue;
        }
        bool stop = aq->cb_thread_stop;
        pthread_mutex_unlock(&aq->lock);
        if (stop) break;
    }
    return NULL;
}

static OSStatus aq_coreaudio_ioproc(AudioObjectID          inDevice,
                                    const AudioTimeStamp  *inNow,
                                    const AudioBufferList *inInputData,
                                    const AudioTimeStamp  *inInputTime,
                                    AudioBufferList       *outOutputData,
                                    const AudioTimeStamp  *inOutputTime,
                                    void                  *inClientData) {
    (void)inDevice; (void)inNow; (void)inInputData; (void)inInputTime; (void)inOutputTime;
    struct OpaqueAudioQueue *aq = (struct OpaqueAudioQueue *)inClientData;
    if (!aq || !outOutputData || outOutputData->mNumberBuffers == 0)
        return kAudioHardwareNoError;

    float *out = (float *)outOutputData->mBuffers[0].mData;
    UInt32 out_ch = outOutputData->mBuffers[0].mNumberChannels;
    if (!out || out_ch == 0) return kAudioHardwareNoError;

    UInt32 out_frames = outOutputData->mBuffers[0].mDataByteSize / (out_ch * (UInt32)sizeof(float));
    memset(out, 0, outOutputData->mBuffers[0].mDataByteSize);

    pthread_mutex_lock(&aq->lock);
    if (!aq->running || aq->paused) {
        pthread_mutex_unlock(&aq->lock);
        return kAudioHardwareNoError;
    }

    UInt32 src_ch   = aq->format.mChannelsPerFrame ? aq->format.mChannelsPerFrame : 2U;
    UInt32 src_bits = aq->format.mBitsPerChannel ? aq->format.mBitsPerChannel : 16U;
    bool   is_float = (aq->format.mFormatFlags & kAudioFormatFlagIsFloat) != 0;
    UInt32 bpf      = aq->format.mBytesPerFrame ? aq->format.mBytesPerFrame : (src_ch * (src_bits / 8U));
    if (bpf == 0) bpf = 4U;
    float vol = aq->volume;

    UInt32 written_frames = 0;
    while (written_frames < out_frames && aq->pend_head) {
        aq_buf_node_t *cur = aq->pend_head;
        UInt32 avail_bytes = (cur->pub.mAudioDataByteSize > cur->read_offset)
                           ? (cur->pub.mAudioDataByteSize - cur->read_offset) : 0U;
        UInt32 avail_frames = avail_bytes / bpf;
        UInt32 take_frames  = out_frames - written_frames;
        if (take_frames > avail_frames) take_frames = avail_frames;

        const uint8_t *src = (const uint8_t *)cur->pub.mAudioData + cur->read_offset;
        for (UInt32 f = 0; f < take_frames; f++) {
            float l = 0.0f, r = 0.0f;
            if (is_float && src_bits == 32U) {
                const float *fp = (const float *)(src + (size_t)f * bpf);
                l = fp[0];
                r = (src_ch >= 2U) ? fp[1] : l;
            } else if (src_bits == 16U) {
                const int16_t *sp = (const int16_t *)(src + (size_t)f * bpf);
                l = (float)sp[0] / 32768.0f;
                r = (src_ch >= 2U) ? ((float)sp[1] / 32768.0f) : l;
            }
            out[(written_frames + f) * out_ch + 0] = l * vol;
            if (out_ch >= 2U) {
                out[(written_frames + f) * out_ch + 1] = r * vol;
            }
        }

        cur->read_offset += take_frames * bpf;
        written_frames   += take_frames;

        if (cur->read_offset >= cur->pub.mAudioDataByteSize || avail_frames == 0) {
            aq->pend_head = cur->next;
            if (!aq->pend_head) aq->pend_tail = NULL;
            cur->read_offset = 0;
            aq_push_done_locked(aq, cur);
        }
    }

    pthread_mutex_unlock(&aq->lock);
    return kAudioHardwareNoError;
}

OSStatus AudioQueueNewOutput(const AudioStreamBasicDescription *inFormat,
                             AudioQueueOutputCallback           inCallbackProc,
                             void                              *inUserData,
                             CFRunLoopRef                       inCallbackRunLoop,
                             CFStringRef                        inCallbackRunLoopMode,
                             UInt32                             inFlags,
                             AudioQueueRef                     *outAQ) {
    (void)inCallbackRunLoop; (void)inCallbackRunLoopMode; (void)inFlags;
    if (!inFormat || !outAQ) return kAudioQueueErr_InvalidParameter;
    if (inFormat->mFormatID != kAudioFormatLinearPCM) return kAudioQueueErr_InvalidParameter;

    /* Discover default output device from CoreAudio HAL */
    AudioObjectPropertyAddress prop = {
        kAudioHardwarePropertyDefaultOutputDevice,
        kAudioObjectPropertyScopeGlobal,
        kAudioObjectPropertyElementMain
    };
    AudioDeviceID dev = kAudioObjectUnknown;
    UInt32 sz = sizeof(dev);
    OSStatus st = AudioObjectGetPropertyData(kAudioObjectSystemObject, &prop, 0, NULL, &sz, &dev);
    if (st != noErr || dev == kAudioObjectUnknown) {
        return kAudioQueueErr_InvalidDevice;
    }

    struct OpaqueAudioQueue *aq = (struct OpaqueAudioQueue *)calloc(1, sizeof(*aq));
    if (!aq) return -108; /* memFullErr */

    pthread_mutex_init(&aq->lock, NULL);
    pthread_cond_init(&aq->cb_cond, NULL);
    aq->format    = *inFormat;
    aq->callback  = inCallbackProc;
    aq->user_data = inUserData;
    aq->volume    = 1.0f;
    aq->device_id = dev;

    st = AudioDeviceCreateIOProcID(dev, aq_coreaudio_ioproc, aq, &aq->io_proc_id);
    if (st != noErr) {
        pthread_cond_destroy(&aq->cb_cond);
        pthread_mutex_destroy(&aq->lock);
        free(aq);
        return kAudioQueueErr_CannotStart;
    }

    if (pthread_create(&aq->cb_thread, NULL, aq_cb_thread_main, aq) == 0) {
        aq->cb_thread_running = true;
    }

    *outAQ = aq;
    return noErr;
}

OSStatus AudioQueueAllocateBuffer(AudioQueueRef        inAQ,
                                  UInt32               inBufferByteSize,
                                  AudioQueueBufferRef *outBuffer) {
    if (!inAQ || !outBuffer || inBufferByteSize == 0)
        return kAudioQueueErr_InvalidParameter;

    void *mem = calloc(1, inBufferByteSize);
    if (!mem) return -108;

    aq_buf_node_t *node = (aq_buf_node_t *)calloc(1, sizeof(*node));
    if (!node) {
        free(mem);
        return -108;
    }

    /* Initialize const fields via non-const memcpy */
    AudioQueueBuffer init_pub = {
        .mAudioDataBytesCapacity    = inBufferByteSize,
        .mAudioData                 = mem,
        .mAudioDataByteSize         = 0,
        .mUserData                  = NULL,
        .mPacketDescriptionCapacity = 0,
        .mPacketDescriptions        = NULL,
        .mPacketDescriptionCount    = 0
    };
    memcpy(&node->pub, &init_pub, sizeof(init_pub));

    pthread_mutex_lock(&inAQ->lock);
    if (inAQ->all_count >= AQ_MAX_BUFFERS) {
        pthread_mutex_unlock(&inAQ->lock);
        free(mem);
        free(node);
        return kAudioQueueErr_InvalidBuffer;
    }
    inAQ->all_bufs[inAQ->all_count++] = node;
    pthread_mutex_unlock(&inAQ->lock);

    *outBuffer = &node->pub;
    return noErr;
}

OSStatus AudioQueueFreeBuffer(AudioQueueRef       inAQ,
                              AudioQueueBufferRef inBuffer) {
    if (!inAQ || !inBuffer) return kAudioQueueErr_InvalidBuffer;

    pthread_mutex_lock(&inAQ->lock);
    aq_buf_node_t *found = NULL;
    for (UInt32 i = 0; i < inAQ->all_count; i++) {
        if (&inAQ->all_bufs[i]->pub == inBuffer) {
            if (inAQ->all_bufs[i]->in_queue) {
                pthread_mutex_unlock(&inAQ->lock);
                return kAudioQueueErr_BufferInQueue;
            }
            found = inAQ->all_bufs[i];
            inAQ->all_bufs[i] = inAQ->all_bufs[inAQ->all_count - 1];
            inAQ->all_count--;
            break;
        }
    }
    pthread_mutex_unlock(&inAQ->lock);

    if (!found) return kAudioQueueErr_InvalidBuffer;
    free(found->pub.mAudioData);
    free(found);
    return noErr;
}

OSStatus AudioQueueEnqueueBuffer(AudioQueueRef                       inAQ,
                                 AudioQueueBufferRef                 inBuffer,
                                 UInt32                              inNumPacketDescs,
                                 const AudioStreamPacketDescription *inPacketDescs) {
    (void)inNumPacketDescs; (void)inPacketDescs;
    if (!inAQ || !inBuffer) return kAudioQueueErr_InvalidBuffer;

    pthread_mutex_lock(&inAQ->lock);
    if (inAQ->disposing) {
        pthread_mutex_unlock(&inAQ->lock);
        return kAudioQueueErr_DisposalPending;
    }

    aq_buf_node_t *node = NULL;
    for (UInt32 i = 0; i < inAQ->all_count; i++) {
        if (&inAQ->all_bufs[i]->pub == inBuffer) {
            node = inAQ->all_bufs[i];
            break;
        }
    }
    if (!node) {
        pthread_mutex_unlock(&inAQ->lock);
        return kAudioQueueErr_InvalidBuffer;
    }
    if (node->in_queue) {
        pthread_mutex_unlock(&inAQ->lock);
        return kAudioQueueErr_BufferInQueue;
    }

    node->read_offset = 0;
    node->in_queue    = true;
    node->next        = NULL;
    if (inAQ->pend_tail) {
        inAQ->pend_tail->next = node;
        inAQ->pend_tail = node;
    } else {
        inAQ->pend_head = inAQ->pend_tail = node;
    }
    pthread_mutex_unlock(&inAQ->lock);
    return noErr;
}

OSStatus AudioQueueStart(AudioQueueRef         inAQ,
                         const AudioTimeStamp *inStartTime) {
    (void)inStartTime;
    if (!inAQ) return kAudioQueueErr_InvalidParameter;

    pthread_mutex_lock(&inAQ->lock);
    inAQ->paused = false;
    bool already = inAQ->running;
    inAQ->running = true;
    pthread_mutex_unlock(&inAQ->lock);

    if (!already) {
        OSStatus st = AudioDeviceStart(inAQ->device_id, inAQ->io_proc_id);
        if (st != noErr) {
            pthread_mutex_lock(&inAQ->lock);
            inAQ->running = false;
            pthread_mutex_unlock(&inAQ->lock);
            return kAudioQueueErr_CannotStart;
        }
    }
    return noErr;
}

OSStatus AudioQueuePause(AudioQueueRef inAQ) {
    if (!inAQ) return kAudioQueueErr_InvalidParameter;
    pthread_mutex_lock(&inAQ->lock);
    inAQ->paused = true;
    pthread_mutex_unlock(&inAQ->lock);
    return noErr;
}

OSStatus AudioQueueFlush(AudioQueueRef inAQ) {
    if (!inAQ) return kAudioQueueErr_InvalidParameter;
    return noErr;
}

OSStatus AudioQueueReset(AudioQueueRef inAQ) {
    if (!inAQ) return kAudioQueueErr_InvalidParameter;
    pthread_mutex_lock(&inAQ->lock);
    while (inAQ->pend_head) {
        aq_buf_node_t *cur = inAQ->pend_head;
        inAQ->pend_head = cur->next;
        cur->read_offset = 0;
        aq_push_done_locked(inAQ, cur);
    }
    inAQ->pend_tail = NULL;
    pthread_mutex_unlock(&inAQ->lock);
    return noErr;
}

OSStatus AudioQueueStop(AudioQueueRef inAQ, Boolean inImmediate) {
    (void)inImmediate;
    if (!inAQ) return kAudioQueueErr_InvalidParameter;

    pthread_mutex_lock(&inAQ->lock);
    bool was_running = inAQ->running;
    inAQ->running = false;
    inAQ->paused  = false;
    while (inAQ->pend_head) {
        aq_buf_node_t *cur = inAQ->pend_head;
        inAQ->pend_head = cur->next;
        cur->in_queue   = false;
        cur->next       = NULL;
    }
    inAQ->pend_tail = NULL;
    pthread_mutex_unlock(&inAQ->lock);

    if (was_running) {
        (void)AudioDeviceStop(inAQ->device_id, inAQ->io_proc_id);
    }
    return noErr;
}

OSStatus AudioQueueDispose(AudioQueueRef inAQ, Boolean inImmediate) {
    if (!inAQ) return kAudioQueueErr_InvalidParameter;

    pthread_mutex_lock(&inAQ->lock);
    inAQ->disposing = true;
    pthread_mutex_unlock(&inAQ->lock);

    (void)AudioQueueStop(inAQ, inImmediate);

    if (inAQ->io_proc_id) {
        (void)AudioDeviceDestroyIOProcID(inAQ->device_id, inAQ->io_proc_id);
        inAQ->io_proc_id = NULL;
    }

    if (inAQ->cb_thread_running) {
        pthread_mutex_lock(&inAQ->lock);
        inAQ->cb_thread_stop = true;
        pthread_cond_broadcast(&inAQ->cb_cond);
        pthread_mutex_unlock(&inAQ->lock);
        pthread_join(inAQ->cb_thread, NULL);
        inAQ->cb_thread_running = false;
    }

    for (UInt32 i = 0; i < inAQ->all_count; i++) {
        free(inAQ->all_bufs[i]->pub.mAudioData);
        free(inAQ->all_bufs[i]);
    }
    pthread_cond_destroy(&inAQ->cb_cond);
    pthread_mutex_destroy(&inAQ->lock);
    free(inAQ);
    return noErr;
}

OSStatus AudioQueueGetProperty(AudioQueueRef        inAQ,
                               AudioQueuePropertyID inID,
                               void                *outData,
                               UInt32              *ioDataSize) {
    if (!inAQ || !outData || !ioDataSize) return kAudioQueueErr_InvalidParameter;
    if (inID == kAudioQueueProperty_IsRunning) {
        if (*ioDataSize < sizeof(UInt32)) return kAudioQueueErr_InvalidPropertySize;
        pthread_mutex_lock(&inAQ->lock);
        UInt32 v = inAQ->running ? 1U : 0U;
        pthread_mutex_unlock(&inAQ->lock);
        *(UInt32 *)outData = v;
        *ioDataSize = sizeof(UInt32);
        return noErr;
    }
    if (inID == kAudioQueueProperty_StreamDescription) {
        if (*ioDataSize < sizeof(AudioStreamBasicDescription)) return kAudioQueueErr_InvalidPropertySize;
        *(AudioStreamBasicDescription *)outData = inAQ->format;
        *ioDataSize = sizeof(AudioStreamBasicDescription);
        return noErr;
    }
    return kAudioQueueErr_InvalidProperty;
}

OSStatus AudioQueueSetProperty(AudioQueueRef        inAQ,
                               AudioQueuePropertyID inID,
                               const void          *inData,
                               UInt32               inDataSize) {
    (void)inID; (void)inData; (void)inDataSize;
    if (!inAQ) return kAudioQueueErr_InvalidParameter;
    return kAudioQueueErr_InvalidProperty;
}

OSStatus AudioQueueGetParameter(AudioQueueRef             inAQ,
                                AudioQueueParameterID     inParamID,
                                AudioQueueParameterValue *outValue) {
    if (!inAQ || !outValue) return kAudioQueueErr_InvalidParameter;
    if (inParamID == kAudioQueueParam_Volume) {
        pthread_mutex_lock(&inAQ->lock);
        *outValue = inAQ->volume;
        pthread_mutex_unlock(&inAQ->lock);
        return noErr;
    }
    return kAudioQueueErr_InvalidParameter;
}

OSStatus AudioQueueSetParameter(AudioQueueRef            inAQ,
                                AudioQueueParameterID    inParamID,
                                AudioQueueParameterValue inValue) {
    if (!inAQ) return kAudioQueueErr_InvalidParameter;
    if (inParamID == kAudioQueueParam_Volume) {
        if (inValue < 0.0f) inValue = 0.0f;
        if (inValue > 2.0f) inValue = 2.0f;
        pthread_mutex_lock(&inAQ->lock);
        inAQ->volume = inValue;
        pthread_mutex_unlock(&inAQ->lock);
        return noErr;
    }
    return kAudioQueueErr_InvalidParameter;
}
