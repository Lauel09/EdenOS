/* SPDX-License-Identifier: MPL-2.0 */
/*
 * AudioQueue.c -- Lock-free, RT-safe AudioQueue playback & capture engine.
 *
 * - CoreAudio HAL IOProc uses strictly lock-free SPSC rings (ZERO mutexes,
 *   ZERO heap allocations on the RT thread).
 * - Automatic AudioConverter decode + SRC on enqueue when stream format is
 *   compressed (Opus/AAC/FLAC/ALAC/MP3) or sample rate != hardware rate.
 * - Supports AudioQueueNewOutput and AudioQueueNewInput.
 */

#include "AudioToolbox.h"

#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define AQ_RING_CAP 128U /* Power of two */
#define AQ_RING_MASK (AQ_RING_CAP - 1U)

/* ---- Atomic Float Helpers ---- */

static inline void aq_store_f32(_Atomic uint32_t *dst, float val) {
    uint32_t bits = 0;
    memcpy(&bits, &val, sizeof(bits));
    atomic_store_explicit(dst, bits, memory_order_release);
}

static inline float aq_load_f32(const _Atomic uint32_t *src) {
    uint32_t bits = atomic_load_explicit(src, memory_order_acquire);
    float val = 0.0f;
    memcpy(&val, &bits, sizeof(val));
    return val;
}

/* ---- Buffer Node ---- */

typedef struct aq_buf_node {
    /* Public AudioQueueBuffer MUST be first so AudioQueueBufferRef == aq_buf_node* */
    UInt32                        cap;
    void                         *data;
    UInt32                        byte_size;
    void                         *user_data;
    UInt32                        pkt_desc_cap;
    AudioStreamPacketDescription *pkt_descs;
    UInt32                        pkt_desc_count;

    /* Pre-converted HW-rate Float32 interleaved PCM for lock-free RT playback */
    float                        *pcm_data;
    UInt32                        pcm_cap_frames;
    UInt32                        pcm_frames;
    UInt32                        pcm_read_frame;

    /* Input capture timestamp */
    AudioTimeStamp                capture_ts;
    _Atomic bool                  in_flight;
} aq_buf_node_t;

/* ---- Lock-Free SPSC Ring ---- */

typedef struct {
    aq_buf_node_t *slots[AQ_RING_CAP];
    _Atomic uint32_t head; /* consumer read index */
    _Atomic uint32_t tail; /* producer write index */
} aq_spsc_t;

static inline bool aq_spsc_push(aq_spsc_t *r, aq_buf_node_t *item) {
    uint32_t t = atomic_load_explicit(&r->tail, memory_order_relaxed);
    uint32_t next = (t + 1U) & AQ_RING_MASK;
    if (next == atomic_load_explicit(&r->head, memory_order_acquire)) {
        return false; /* full */
    }
    r->slots[t] = item;
    atomic_store_explicit(&r->tail, next, memory_order_release);
    return true;
}

static inline aq_buf_node_t *aq_spsc_peek(aq_spsc_t *r) {
    uint32_t h = atomic_load_explicit(&r->head, memory_order_relaxed);
    if (h == atomic_load_explicit(&r->tail, memory_order_acquire)) {
        return NULL;
    }
    return r->slots[h];
}

static inline aq_buf_node_t *aq_spsc_pop(aq_spsc_t *r) {
    uint32_t h = atomic_load_explicit(&r->head, memory_order_relaxed);
    if (h == atomic_load_explicit(&r->tail, memory_order_acquire)) {
        return NULL;
    }
    aq_buf_node_t *item = r->slots[h];
    atomic_store_explicit(&r->head, (h + 1U) & AQ_RING_MASK, memory_order_release);
    return item;
}

/* ---- AudioQueue Instance ---- */

struct OpaqueAudioQueue {
    bool                        is_input;
    AudioStreamBasicDescription format;
    AudioStreamBasicDescription hw_format;

    AudioQueueOutputCallback    out_cb;
    AudioQueueInputCallback     in_cb;
    void                       *user_data;

    AudioDeviceID               device_id;
    AudioDeviceIOProcID         ioproc_id;

    /* Control-plane converter (ONLY accessed on non-RT threads!) */
    pthread_mutex_t             conv_lock;
    AudioConverterRef           converter;
    uint8_t                    *magic_cookie;
    UInt32                      magic_cookie_size;

    /* Lock-free SPSC queues shared with RT IOProc */
    aq_spsc_t                   ready_ring; /* app -> IOProc (output: full; input: empty) */
    aq_spsc_t                   done_ring;  /* IOProc -> cb_thread (output: spent; input: filled) */

    /* Atomic RT state (ZERO locks on IOProc) */
    _Atomic bool                running;
    _Atomic bool                paused;
    _Atomic bool                flushing;
    _Atomic bool                disposing;
    _Atomic bool                cb_thread_stop;
    _Atomic uint32_t            volume_bits;
    _Atomic uint32_t            pan_bits;
    _Atomic uint64_t            sample_cursor;

    pthread_t                   cb_thread;
    bool                        cb_thread_started;
};

static AudioStreamBasicDescription aq_make_hw_asbd(Float64 rate, UInt32 ch) {
    AudioStreamBasicDescription d;
    memset(&d, 0, sizeof(d));
    d.mSampleRate       = rate;
    d.mFormatID         = kAudioFormatLinearPCM;
    d.mFormatFlags      = kAudioFormatFlagsNativeFloatPacked;
    d.mFramesPerPacket  = 1;
    d.mChannelsPerFrame = ch;
    d.mBitsPerChannel   = 32;
    d.mBytesPerFrame    = ch * 4U;
    d.mBytesPerPacket   = d.mBytesPerFrame;
    return d;
}

static OSStatus aq_ensure_converter_locked(struct OpaqueAudioQueue *aq) {
    if (aq->converter) return noErr;
    OSStatus st = AudioConverterNew(&aq->format, &aq->hw_format, &aq->converter);
    if (st != noErr) return st;
    if (aq->magic_cookie && aq->magic_cookie_size > 0) {
        st = AudioConverterSetProperty(aq->converter,
                                       kAudioConverterDecompressionMagicCookie,
                                       aq->magic_cookie_size,
                                       aq->magic_cookie);
    }
    return st;
}

/* ---- Non-RT AudioConverter input callback for compressed/SRC enqueue ---- */

typedef struct {
    const uint8_t                      *data;
    UInt32                              byte_size;
    UInt32                              num_pkts;
    const AudioStreamPacketDescription *descs;
    UInt32                              pkt_idx;
    bool                                is_lpcm;
    UInt32                              lpcm_bpf;
    bool                                done;
} aq_conv_src_t;

static OSStatus aq_conv_input_proc(AudioConverterRef ac,
                                   UInt32 *ioPackets,
                                   AudioBufferList *ioData,
                                   AudioStreamPacketDescription **outDesc,
                                   void *userData) {
    (void)ac;
    aq_conv_src_t *src = (aq_conv_src_t *)userData;
    if (src->done) {
        *ioPackets = 0;
        ioData->mBuffers[0].mData = NULL;
        ioData->mBuffers[0].mDataByteSize = 0;
        return noErr;
    }

    if (src->is_lpcm) {
        UInt32 frames = src->lpcm_bpf ? (src->byte_size / src->lpcm_bpf) : 0;
        *ioPackets = frames;
        ioData->mBuffers[0].mData = (void *)src->data;
        ioData->mBuffers[0].mDataByteSize = frames * src->lpcm_bpf;
        src->done = true;
        return noErr;
    }

    if (src->descs && src->num_pkts > 0) {
        if (src->pkt_idx >= src->num_pkts) {
            *ioPackets = 0;
            src->done = true;
            return noErr;
        }
        UInt32 rem = src->num_pkts - src->pkt_idx;
        UInt32 give = (*ioPackets < rem) ? *ioPackets : rem;
        ioData->mBuffers[0].mData = (void *)src->data;
        ioData->mBuffers[0].mDataByteSize = src->byte_size;
        if (outDesc) *outDesc = (AudioStreamPacketDescription *)&src->descs[src->pkt_idx];
        src->pkt_idx += give;
        *ioPackets = give;
        return noErr;
    }

    /* Single compressed packet without packet descriptions */
    *ioPackets = 1;
    ioData->mBuffers[0].mData = (void *)src->data;
    ioData->mBuffers[0].mDataByteSize = src->byte_size;
    src->done = true;
    return noErr;
}

/* ---- Strictly Lock-Free, Alloc-Free Output IOProc ---- */

static OSStatus aq_output_ioproc(AudioObjectID inDevice,
                                 const AudioTimeStamp *inNow,
                                 const AudioBufferList *inInputData,
                                 const AudioTimeStamp *inInputTime,
                                 AudioBufferList *outOutputData,
                                 const AudioTimeStamp *inOutputTime,
                                 void *inClientData) {
    (void)inDevice; (void)inNow; (void)inInputData; (void)inInputTime; (void)inOutputTime;

    struct OpaqueAudioQueue *aq = (struct OpaqueAudioQueue *)inClientData;
    if (!aq || !outOutputData || outOutputData->mNumberBuffers < 1) return noErr;

    AudioBuffer *buf = &outOutputData->mBuffers[0];
    if (!buf->mData || buf->mDataByteSize == 0 || buf->mNumberChannels == 0) return noErr;

    Float32 *dst = (Float32 *)buf->mData;
    UInt32 hw_ch = buf->mNumberChannels;
    UInt32 nframes = buf->mDataByteSize / (hw_ch * sizeof(Float32));
    memset(dst, 0, buf->mDataByteSize);

    if (!atomic_load_explicit(&aq->running, memory_order_acquire) ||
        atomic_load_explicit(&aq->paused, memory_order_acquire)) {
        return noErr;
    }

    float vol = aq_load_f32(&aq->volume_bits);
    float pan = aq_load_f32(&aq->pan_bits);
    if (pan < -1.0f) pan = -1.0f;
    if (pan >  1.0f) pan =  1.0f;
    float lg = vol * (pan <= 0.0f ? 1.0f : (1.0f - pan));
    float rg = vol * (pan >= 0.0f ? 1.0f : (1.0f + pan));

    UInt32 src_ch = aq->hw_format.mChannelsPerFrame ? aq->hw_format.mChannelsPerFrame : 2U;
    UInt32 written = 0;

    while (written < nframes) {
        aq_buf_node_t *node = aq_spsc_peek(&aq->ready_ring);
        if (!node) break;

        UInt32 avail = (node->pcm_frames > node->pcm_read_frame)
                       ? (node->pcm_frames - node->pcm_read_frame) : 0;
        UInt32 take = nframes - written;
        if (take > avail) take = avail;

        const float *sp = node->pcm_data + (size_t)node->pcm_read_frame * src_ch;
        for (UInt32 f = 0; f < take; f++) {
            for (UInt32 c = 0; c < hw_ch; c++) {
                UInt32 sc = (c < src_ch) ? c : (src_ch - 1U);
                float g = (hw_ch == 2U) ? (c == 0 ? lg : rg) : vol;
                dst[(size_t)(written + f) * hw_ch + c] = sp[(size_t)f * src_ch + sc] * g;
            }
        }
        node->pcm_read_frame += take;
        written += take;

        if (node->pcm_read_frame >= node->pcm_frames) {
            aq_spsc_pop(&aq->ready_ring);
            aq_spsc_push(&aq->done_ring, node);
        }
    }

    atomic_fetch_add_explicit(&aq->sample_cursor, written, memory_order_relaxed);
    return noErr;
}

/* ---- Strictly Lock-Free, Alloc-Free Input IOProc ---- */

static OSStatus aq_input_ioproc(AudioObjectID inDevice,
                                const AudioTimeStamp *inNow,
                                const AudioBufferList *inInputData,
                                const AudioTimeStamp *inInputTime,
                                AudioBufferList *outOutputData,
                                const AudioTimeStamp *inOutputTime,
                                void *inClientData) {
    (void)inDevice; (void)inNow; (void)inOutputTime;

    struct OpaqueAudioQueue *aq = (struct OpaqueAudioQueue *)inClientData;
    if (!aq) return noErr;

    /* Zero output buffer if sharing a full-duplex IOProc */
    if (outOutputData && outOutputData->mNumberBuffers >= 1 && outOutputData->mBuffers[0].mData) {
        memset(outOutputData->mBuffers[0].mData, 0, outOutputData->mBuffers[0].mDataByteSize);
    }

    if (!atomic_load_explicit(&aq->running, memory_order_acquire) ||
        atomic_load_explicit(&aq->paused, memory_order_acquire)) {
        return noErr;
    }

    UInt32 in_ch = aq->format.mChannelsPerFrame ? aq->format.mChannelsPerFrame : 2U;
    UInt32 bps   = (aq->format.mBitsPerChannel == 16) ? 2U : 4U;
    bool is_float = (aq->format.mFormatFlags & kAudioFormatFlagIsFloat) != 0;
    UInt32 bpf   = in_ch * bps;

    const Float32 *src_f32 = NULL;
    UInt32 src_ch = in_ch;
    UInt32 src_frames = 256U;

    if (inInputData && inInputData->mNumberBuffers >= 1 &&
        inInputData->mBuffers[0].mData && inInputData->mBuffers[0].mDataByteSize > 0) {
        src_f32 = (const Float32 *)inInputData->mBuffers[0].mData;
        src_ch  = inInputData->mBuffers[0].mNumberChannels ? inInputData->mBuffers[0].mNumberChannels : 2U;
        src_frames = inInputData->mBuffers[0].mDataByteSize / (src_ch * sizeof(Float32));
    } else if (outOutputData && outOutputData->mNumberBuffers >= 1 &&
               outOutputData->mBuffers[0].mDataByteSize > 0 &&
               outOutputData->mBuffers[0].mNumberChannels > 0) {
        src_frames = outOutputData->mBuffers[0].mDataByteSize /
                     (outOutputData->mBuffers[0].mNumberChannels * sizeof(Float32));
    }
    if (src_frames == 0) return noErr;

    UInt32 consumed = 0;
    while (consumed < src_frames) {
        aq_buf_node_t *node = aq_spsc_peek(&aq->ready_ring);
        if (!node) break;

        UInt32 cap_frames = bpf ? (node->cap / bpf) : 0;
        UInt32 cur_frames = bpf ? (node->byte_size / bpf) : 0;
        if (cur_frames == 0) {
            if (inInputTime) {
                node->capture_ts = *inInputTime;
            } else {
                memset(&node->capture_ts, 0, sizeof(node->capture_ts));
                node->capture_ts.mSampleTime = (Float64)atomic_load_explicit(&aq->sample_cursor, memory_order_relaxed);
                node->capture_ts.mFlags = kAudioTimeStampSampleTimeValid;
            }
        }
        UInt32 space = (cap_frames > cur_frames) ? (cap_frames - cur_frames) : 0;
        UInt32 take  = src_frames - consumed;
        if (take > space) take = space;

        for (UInt32 f = 0; f < take; f++) {
            for (UInt32 c = 0; c < in_ch; c++) {
                float s = 0.0f;
                if (src_f32) {
                    UInt32 sc = (c < src_ch) ? c : (src_ch - 1U);
                    s = src_f32[(size_t)(consumed + f) * src_ch + sc];
                }
                if (is_float && bps == 4U) {
                    ((float *)node->data)[(size_t)(cur_frames + f) * in_ch + c] = s;
                } else if (!is_float && bps == 2U) {
                    long v = lroundf(s * 32768.0f);
                    if (v < -32768) v = -32768;
                    if (v > 32767)  v = 32767;
                    ((int16_t *)node->data)[(size_t)(cur_frames + f) * in_ch + c] = (int16_t)v;
                }
            }
        }
        node->byte_size += take * bpf;
        consumed += take;

        if (node->byte_size >= cap_frames * bpf) {
            aq_spsc_pop(&aq->ready_ring);
            aq_spsc_push(&aq->done_ring, node);
        }
    }

    atomic_fetch_add_explicit(&aq->sample_cursor, consumed, memory_order_relaxed);
    return noErr;
}

/* ---- Non-RT Callback Dispatch Thread ---- */

static void *aq_cb_thread_main(void *arg) {
    struct OpaqueAudioQueue *aq = (struct OpaqueAudioQueue *)arg;
    while (!atomic_load_explicit(&aq->cb_thread_stop, memory_order_acquire)) {
        bool did_work = false;
        aq_buf_node_t *node = NULL;
        while ((node = aq_spsc_pop(&aq->done_ring)) != NULL) {
            did_work = true;
            atomic_store_explicit(&node->in_flight, false, memory_order_release);
            if (!atomic_load_explicit(&aq->disposing, memory_order_acquire)) {
                if (!aq->is_input && aq->out_cb) {
                    aq->out_cb(aq->user_data, aq, (AudioQueueBufferRef)node);
                } else if (aq->is_input && aq->in_cb) {
                    UInt32 bpf = aq->format.mBytesPerFrame ? aq->format.mBytesPerFrame : 4U;
                    UInt32 npkts = bpf ? (node->byte_size / bpf) : 0;
                    aq->in_cb(aq->user_data, aq, (AudioQueueBufferRef)node,
                              &node->capture_ts, npkts, NULL);
                }
            }
        }
        if (!did_work) {
            usleep(2000); /* 2 ms poll; keeps IOProc 100% syscall-free & lock-free */
        }
    }
    return NULL;
}

/* ---- Common Creation Helper ---- */

static OSStatus aq_create_common(bool is_input,
                                 const AudioStreamBasicDescription *inFormat,
                                 AudioQueueOutputCallback outCb,
                                 AudioQueueInputCallback inCb,
                                 void *inUserData,
                                 AudioQueueRef *outAQ) {
    if (!inFormat || !outAQ) return kAudioQueueErr_InvalidParameter;
    if (inFormat->mSampleRate <= 0.0 || inFormat->mChannelsPerFrame == 0) {
        return kAudioQueueErr_InvalidParameter;
    }

    struct OpaqueAudioQueue *aq = (struct OpaqueAudioQueue *)calloc(1, sizeof(*aq));
    if (!aq) return kAudioQueueErr_CannotStart;

    aq->is_input  = is_input;
    aq->format    = *inFormat;
    aq->out_cb    = outCb;
    aq->in_cb     = inCb;
    aq->user_data = inUserData;
    pthread_mutex_init(&aq->conv_lock, NULL);

    atomic_init(&aq->ready_ring.head, 0);
    atomic_init(&aq->ready_ring.tail, 0);
    atomic_init(&aq->done_ring.head, 0);
    atomic_init(&aq->done_ring.tail, 0);
    atomic_init(&aq->running, false);
    atomic_init(&aq->paused, false);
    atomic_init(&aq->flushing, false);
    atomic_init(&aq->disposing, false);
    atomic_init(&aq->cb_thread_stop, false);
    atomic_init(&aq->sample_cursor, 0);
    aq_store_f32(&aq->volume_bits, 1.0f);
    aq_store_f32(&aq->pan_bits, 0.0f);

    /* Query default CoreAudio device & its nominal sample rate */
    AudioObjectPropertyAddress addr = {
        is_input ? kAudioHardwarePropertyDefaultInputDevice
                 : kAudioHardwarePropertyDefaultOutputDevice,
        kAudioObjectPropertyScopeGlobal,
        kAudioObjectPropertyElementMain
    };
    UInt32 sz = sizeof(aq->device_id);
    AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, &sz, &aq->device_id);
    if (aq->device_id == kAudioObjectUnknown && is_input) {
        /* Fallback to default output device's HAL loop when no dedicated input device exists */
        addr.mSelector = kAudioHardwarePropertyDefaultOutputDevice;
        sz = sizeof(aq->device_id);
        AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, &sz, &aq->device_id);
    }

    Float64 hw_rate = 48000.0;
    if (aq->device_id != kAudioObjectUnknown) {
        AudioObjectPropertyAddress raddr = {
            kAudioDevicePropertyNominalSampleRate,
            kAudioObjectPropertyScopeGlobal,
            kAudioObjectPropertyElementMain
        };
        sz = sizeof(hw_rate);
        AudioObjectGetPropertyData(aq->device_id, &raddr, 0, NULL, &sz, &hw_rate);
        if (hw_rate <= 0.0) hw_rate = 48000.0;
    }

    UInt32 hw_ch = inFormat->mChannelsPerFrame > 2U ? 2U : inFormat->mChannelsPerFrame;
    if (hw_ch == 0) hw_ch = 2U;
    aq->hw_format = aq_make_hw_asbd(hw_rate, hw_ch);

    if (pthread_create(&aq->cb_thread, NULL, aq_cb_thread_main, aq) == 0) {
        aq->cb_thread_started = true;
    }

    *outAQ = aq;
    return noErr;
}

/* ---- Public AudioQueue API ---- */

OSStatus AudioQueueNewOutput(const AudioStreamBasicDescription *inFormat,
                             AudioQueueOutputCallback inCallbackProc,
                             void *inUserData,
                             CFRunLoopRef inCallbackRunLoop,
                             CFStringRef inCallbackRunLoopMode,
                             UInt32 inFlags,
                             AudioQueueRef *outAQ) {
    (void)inCallbackRunLoop; (void)inCallbackRunLoopMode; (void)inFlags;
    return aq_create_common(false, inFormat, inCallbackProc, NULL, inUserData, outAQ);
}

OSStatus AudioQueueNewInput(const AudioStreamBasicDescription *inFormat,
                            AudioQueueInputCallback inCallbackProc,
                            void *inUserData,
                            CFRunLoopRef inCallbackRunLoop,
                            CFStringRef inCallbackRunLoopMode,
                            UInt32 inFlags,
                            AudioQueueRef *outAQ) {
    (void)inCallbackRunLoop; (void)inCallbackRunLoopMode; (void)inFlags;
    return aq_create_common(true, inFormat, NULL, inCallbackProc, inUserData, outAQ);
}

OSStatus AudioQueueAllocateBufferWithPacketDescriptions(AudioQueueRef inAQ,
                                                        UInt32 inBufferByteSize,
                                                        UInt32 inNumberPacketDescriptions,
                                                        AudioQueueBufferRef *outBuffer) {
    if (!inAQ || !outBuffer || inBufferByteSize == 0) return kAudioQueueErr_InvalidParameter;

    aq_buf_node_t *node = (aq_buf_node_t *)calloc(1, sizeof(*node));
    if (!node) return kAudioQueueErr_InvalidBuffer;

    node->data = calloc(1, inBufferByteSize);
    if (!node->data) { free(node); return kAudioQueueErr_InvalidBuffer; }
    node->cap = inBufferByteSize;

    if (inNumberPacketDescriptions > 0) {
        node->pkt_descs = (AudioStreamPacketDescription *)calloc(
            inNumberPacketDescriptions, sizeof(AudioStreamPacketDescription));
        if (!node->pkt_descs) {
            free(node->data);
            free(node);
            return kAudioQueueErr_InvalidBuffer;
        }
        node->pkt_desc_cap = inNumberPacketDescriptions;
    }

    /* Pre-allocate converted PCM buffer for output queues */
    if (!inAQ->is_input) {
        UInt32 est_frames = 8192U;
        if (inAQ->format.mFormatID == kAudioFormatLinearPCM && inAQ->format.mBytesPerFrame > 0) {
            double ratio = inAQ->hw_format.mSampleRate / inAQ->format.mSampleRate;
            UInt32 in_fr = inBufferByteSize / inAQ->format.mBytesPerFrame;
            UInt32 need  = (UInt32)ceil((double)in_fr * ratio) + 256U;
            if (need > est_frames) est_frames = need;
        } else {
            UInt32 fpp = inAQ->format.mFramesPerPacket ? inAQ->format.mFramesPerPacket : 1024U;
            UInt32 pkts = inNumberPacketDescriptions ? inNumberPacketDescriptions : 16U;
            double ratio = inAQ->hw_format.mSampleRate / inAQ->format.mSampleRate;
            UInt32 need = (UInt32)ceil((double)(pkts * fpp) * ratio) + 1024U;
            if (need > est_frames) est_frames = need;
        }
        node->pcm_data = (float *)calloc((size_t)est_frames * inAQ->hw_format.mChannelsPerFrame, sizeof(float));
        if (!node->pcm_data) {
            free(node->pkt_descs);
            free(node->data);
            free(node);
            return kAudioQueueErr_InvalidBuffer;
        }
        node->pcm_cap_frames = est_frames;
    }

    atomic_init(&node->in_flight, false);
    *outBuffer = (AudioQueueBufferRef)node;
    return noErr;
}

OSStatus AudioQueueAllocateBuffer(AudioQueueRef inAQ,
                                  UInt32 inBufferByteSize,
                                  AudioQueueBufferRef *outBuffer) {
    return AudioQueueAllocateBufferWithPacketDescriptions(inAQ, inBufferByteSize, 0, outBuffer);
}

OSStatus AudioQueueFreeBuffer(AudioQueueRef inAQ, AudioQueueBufferRef inBuffer) {
    (void)inAQ;
    if (!inBuffer) return kAudioQueueErr_InvalidBuffer;
    aq_buf_node_t *node = (aq_buf_node_t *)inBuffer;
    free(node->pcm_data);
    free(node->pkt_descs);
    free(node->data);
    free(node);
    return noErr;
}

OSStatus AudioQueueEnqueueBuffer(AudioQueueRef inAQ,
                                 AudioQueueBufferRef inBuffer,
                                 UInt32 inNumPacketDescs,
                                 const AudioStreamPacketDescription *inPacketDescs) {
    if (!inAQ || !inBuffer) return kAudioQueueErr_InvalidBuffer;
    aq_buf_node_t *node = (aq_buf_node_t *)inBuffer;
    if (atomic_load_explicit(&node->in_flight, memory_order_acquire)) {
        return kAudioQueueErr_BufferInQueue;
    }

    if (inAQ->is_input) {
        node->byte_size = 0;
        node->pkt_desc_count = 0;
        atomic_store_explicit(&node->in_flight, true, memory_order_release);
        if (!aq_spsc_push(&inAQ->ready_ring, node)) {
            atomic_store_explicit(&node->in_flight, false, memory_order_release);
            return kAudioQueueErr_BufferInQueue;
        }
        return noErr;
    }

    /* Output queue: decode/SRC on non-RT caller thread into node->pcm_data */
    if (node->byte_size == 0) return kAudioQueueErr_BufferEmpty;

    UInt32 hw_ch = inAQ->hw_format.mChannelsPerFrame;
    bool exact_hw = (inAQ->format.mFormatID == kAudioFormatLinearPCM) &&
                    ((inAQ->format.mFormatFlags & kAudioFormatFlagIsFloat) != 0) &&
                    ((inAQ->format.mFormatFlags & kAudioFormatFlagIsNonInterleaved) == 0) &&
                    ((inAQ->format.mFormatFlags & kAudioFormatFlagIsBigEndian) == 0) &&
                    (inAQ->format.mBitsPerChannel == 32) &&
                    (inAQ->format.mChannelsPerFrame == hw_ch) &&
                    (fabs(inAQ->format.mSampleRate - inAQ->hw_format.mSampleRate) < 1e-6);

    if (exact_hw) {
        UInt32 frames = node->byte_size / (hw_ch * sizeof(float));
        if (frames > node->pcm_cap_frames) {
            float *np = (float *)realloc(node->pcm_data, (size_t)frames * hw_ch * sizeof(float));
            if (!np) return kAudioQueueErr_InvalidBuffer;
            node->pcm_data = np;
            node->pcm_cap_frames = frames;
        }
        memcpy(node->pcm_data, node->data, (size_t)frames * hw_ch * sizeof(float));
        node->pcm_frames     = frames;
        node->pcm_read_frame = 0;
    } else {
        pthread_mutex_lock(&inAQ->conv_lock);
        OSStatus st = aq_ensure_converter_locked(inAQ);
        if (st != noErr) {
            pthread_mutex_unlock(&inAQ->conv_lock);
            return st;
        }

        const AudioStreamPacketDescription *descs = inPacketDescs ? inPacketDescs : node->pkt_descs;
        UInt32 npkts = inNumPacketDescs ? inNumPacketDescs : node->pkt_desc_count;
        bool is_lpcm = (inAQ->format.mFormatID == kAudioFormatLinearPCM);
        UInt32 lpcm_bpf = inAQ->format.mBytesPerFrame
                          ? inAQ->format.mBytesPerFrame
                          : (inAQ->format.mChannelsPerFrame * ((inAQ->format.mBitsPerChannel + 7U) / 8U));

        aq_conv_src_t src = {
            (const uint8_t *)node->data,
            node->byte_size,
            npkts,
            descs,
            0,
            is_lpcm,
            lpcm_bpf,
            false
        };

        /* Estimate max output frames needed */
        double ratio = inAQ->hw_format.mSampleRate / inAQ->format.mSampleRate;
        UInt32 est_out = 0;
        if (is_lpcm && lpcm_bpf > 0) {
            est_out = (UInt32)ceil((double)(node->byte_size / lpcm_bpf) * ratio) + 512U;
        } else {
            UInt32 fpp = inAQ->format.mFramesPerPacket ? inAQ->format.mFramesPerPacket : 1024U;
            UInt32 pcnt = npkts ? npkts : 1U;
            est_out = (UInt32)ceil((double)(pcnt * fpp) * ratio) + 2048U;
        }
        if (est_out > node->pcm_cap_frames) {
            float *np = (float *)realloc(node->pcm_data, (size_t)est_out * hw_ch * sizeof(float));
            if (!np) {
                pthread_mutex_unlock(&inAQ->conv_lock);
                return kAudioQueueErr_InvalidBuffer;
            }
            node->pcm_data = np;
            node->pcm_cap_frames = est_out;
        }

        AudioBufferList abl;
        abl.mNumberBuffers = 1;
        abl.mBuffers[0].mNumberChannels = hw_ch;
        abl.mBuffers[0].mDataByteSize   = node->pcm_cap_frames * hw_ch * sizeof(float);
        abl.mBuffers[0].mData           = node->pcm_data;

        UInt32 out_frames = node->pcm_cap_frames;
        st = AudioConverterFillComplexBuffer(inAQ->converter, aq_conv_input_proc, &src,
                                             &out_frames, &abl, NULL);
        pthread_mutex_unlock(&inAQ->conv_lock);
        if (st != noErr) return st;

        node->pcm_frames     = out_frames;
        node->pcm_read_frame = 0;
    }

    atomic_store_explicit(&node->in_flight, true, memory_order_release);
    if (!aq_spsc_push(&inAQ->ready_ring, node)) {
        atomic_store_explicit(&node->in_flight, false, memory_order_release);
        return kAudioQueueErr_BufferInQueue;
    }
    return noErr;
}

OSStatus AudioQueueStart(AudioQueueRef inAQ, const AudioTimeStamp *inStartTime) {
    (void)inStartTime;
    if (!inAQ) return kAudioQueueErr_InvalidParameter;

    atomic_store_explicit(&inAQ->paused, false, memory_order_release);
    if (atomic_load_explicit(&inAQ->running, memory_order_acquire)) {
        return noErr;
    }

    AudioDeviceIOProc proc = inAQ->is_input ? aq_input_ioproc : aq_output_ioproc;
    AudioDeviceIOProcID proc_id = NULL;
    OSStatus st = AudioDeviceCreateIOProcID(inAQ->device_id, proc, inAQ, &proc_id);
    if (st != noErr) return kAudioQueueErr_CannotStart;

    atomic_store_explicit(&inAQ->running, true, memory_order_release);
    inAQ->ioproc_id = proc_id;

    st = AudioDeviceStart(inAQ->device_id, proc_id);
    if (st != noErr) {
        atomic_store_explicit(&inAQ->running, false, memory_order_release);
        AudioDeviceDestroyIOProcID(inAQ->device_id, proc_id);
        inAQ->ioproc_id = NULL;
        return kAudioQueueErr_CannotStart;
    }
    return noErr;
}

OSStatus AudioQueuePause(AudioQueueRef inAQ) {
    if (!inAQ) return kAudioQueueErr_InvalidParameter;
    atomic_store_explicit(&inAQ->paused, true, memory_order_release);
    return noErr;
}

OSStatus AudioQueueFlush(AudioQueueRef inAQ) {
    if (!inAQ) return kAudioQueueErr_InvalidParameter;
    atomic_store_explicit(&inAQ->flushing, true, memory_order_release);
    /* Wait briefly for ready ring to drain (capped at 500 ms) */
    for (int i = 0; i < 250; i++) {
        if (!aq_spsc_peek(&inAQ->ready_ring)) break;
        usleep(2000);
    }
    atomic_store_explicit(&inAQ->flushing, false, memory_order_release);
    return noErr;
}

OSStatus AudioQueueReset(AudioQueueRef inAQ) {
    if (!inAQ) return kAudioQueueErr_InvalidParameter;
    aq_buf_node_t *node = NULL;
    while ((node = aq_spsc_pop(&inAQ->ready_ring)) != NULL) {
        aq_spsc_push(&inAQ->done_ring, node);
    }
    pthread_mutex_lock(&inAQ->conv_lock);
    if (inAQ->converter) AudioConverterReset(inAQ->converter);
    pthread_mutex_unlock(&inAQ->conv_lock);
    return noErr;
}

OSStatus AudioQueueStop(AudioQueueRef inAQ, Boolean inImmediate) {
    if (!inAQ) return kAudioQueueErr_InvalidParameter;
    if (!inImmediate) {
        AudioQueueFlush(inAQ);
    }
    atomic_store_explicit(&inAQ->running, false, memory_order_release);
    atomic_store_explicit(&inAQ->paused, false, memory_order_release);

    if (inAQ->ioproc_id) {
        AudioDeviceStop(inAQ->device_id, inAQ->ioproc_id);
        AudioDeviceDestroyIOProcID(inAQ->device_id, inAQ->ioproc_id);
        inAQ->ioproc_id = NULL;
    }
    AudioQueueReset(inAQ);
    return noErr;
}

OSStatus AudioQueueDispose(AudioQueueRef inAQ, Boolean inImmediate) {
    if (!inAQ) return noErr;
    atomic_store_explicit(&inAQ->disposing, true, memory_order_release);
    AudioQueueStop(inAQ, inImmediate);

    atomic_store_explicit(&inAQ->cb_thread_stop, true, memory_order_release);
    if (inAQ->cb_thread_started) {
        pthread_join(inAQ->cb_thread, NULL);
        inAQ->cb_thread_started = false;
    }

    pthread_mutex_lock(&inAQ->conv_lock);
    if (inAQ->converter) {
        AudioConverterDispose(inAQ->converter);
        inAQ->converter = NULL;
    }
    free(inAQ->magic_cookie);
    inAQ->magic_cookie = NULL;
    pthread_mutex_unlock(&inAQ->conv_lock);
    pthread_mutex_destroy(&inAQ->conv_lock);
    free(inAQ);
    return noErr;
}

OSStatus AudioQueueGetProperty(AudioQueueRef inAQ,
                               AudioQueuePropertyID inID,
                               void *outData,
                               UInt32 *ioDataSize) {
    if (!inAQ || !outData || !ioDataSize) return kAudioQueueErr_InvalidParameter;
    switch (inID) {
        case kAudioQueueProperty_IsRunning:
            if (*ioDataSize < sizeof(UInt32)) return kAudioQueueErr_InvalidPropertySize;
            *(UInt32 *)outData = atomic_load_explicit(&inAQ->running, memory_order_acquire) ? 1U : 0U;
            *ioDataSize = sizeof(UInt32);
            return noErr;
        case kAudioQueueProperty_StreamDescription:
            if (*ioDataSize < sizeof(AudioStreamBasicDescription)) return kAudioQueueErr_InvalidPropertySize;
            *(AudioStreamBasicDescription *)outData = inAQ->format;
            *ioDataSize = sizeof(AudioStreamBasicDescription);
            return noErr;
        case kAudioQueueProperty_CurrentDevice:
            if (*ioDataSize < sizeof(AudioDeviceID)) return kAudioQueueErr_InvalidPropertySize;
            *(AudioDeviceID *)outData = inAQ->device_id;
            *ioDataSize = sizeof(AudioDeviceID);
            return noErr;
        default:
            return kAudioQueueErr_InvalidProperty;
    }
}

OSStatus AudioQueueSetProperty(AudioQueueRef inAQ,
                               AudioQueuePropertyID inID,
                               const void *inData,
                               UInt32 inDataSize) {
    if (!inAQ || !inData) return kAudioQueueErr_InvalidParameter;
    if (inID == kAudioQueueProperty_CurrentDevice) {
        if (inDataSize < sizeof(AudioDeviceID)) return kAudioQueueErr_InvalidPropertySize;
        inAQ->device_id = *(const AudioDeviceID *)inData;
        return noErr;
    }
    if (inID == kAudioQueueProperty_MagicCookie) {
        pthread_mutex_lock(&inAQ->conv_lock);
        free(inAQ->magic_cookie);
        inAQ->magic_cookie = (uint8_t *)malloc(inDataSize);
        if (!inAQ->magic_cookie && inDataSize > 0) {
            pthread_mutex_unlock(&inAQ->conv_lock);
            return kAudioQueueErr_InvalidProperty;
        }
        if (inDataSize > 0) memcpy(inAQ->magic_cookie, inData, inDataSize);
        inAQ->magic_cookie_size = inDataSize;
        if (inAQ->converter) {
            AudioConverterSetProperty(inAQ->converter,
                                      kAudioConverterDecompressionMagicCookie,
                                      inAQ->magic_cookie_size,
                                      inAQ->magic_cookie);
        }
        pthread_mutex_unlock(&inAQ->conv_lock);
        return noErr;
    }
    return kAudioQueueErr_InvalidProperty;
}

OSStatus AudioQueueGetParameter(AudioQueueRef inAQ,
                                AudioQueueParameterID inParamID,
                                AudioQueueParameterValue *outValue) {
    if (!inAQ || !outValue) return kAudioQueueErr_InvalidParameter;
    if (inParamID == kAudioQueueParam_Volume) { *outValue = aq_load_f32(&inAQ->volume_bits); return noErr; }
    if (inParamID == kAudioQueueParam_Pan)    { *outValue = aq_load_f32(&inAQ->pan_bits);    return noErr; }
    return kAudioQueueErr_InvalidParameter;
}

OSStatus AudioQueueSetParameter(AudioQueueRef inAQ,
                                AudioQueueParameterID inParamID,
                                AudioQueueParameterValue inValue) {
    if (!inAQ) return kAudioQueueErr_InvalidParameter;
    if (inParamID == kAudioQueueParam_Volume) { aq_store_f32(&inAQ->volume_bits, inValue); return noErr; }
    if (inParamID == kAudioQueueParam_Pan)    { aq_store_f32(&inAQ->pan_bits, inValue);    return noErr; }
    return kAudioQueueErr_InvalidParameter;
}
