/* SPDX-License-Identifier: MPL-2.0 */
/*
 * AudioUnit.c -- Lock-free, RT-safe AudioComponent registry, AudioUnit engine,
 * and AUGraph implementation:
 *   - Output units: DefaultOutput, SystemOutput, HALOutput (CoreAudio HAL IOProc),
 *     and GenericOutput (offline pull).
 *   - Mixer unit: MultiChannelMixer with atomic parameter ramping (volume/pan/enable).
 *   - FormatConverter units: AUConverter (AudioConverterRef) and AUVarispeed
 *     (libsamplerate continuous ratio).
 *   - AUGraph lifecycle & topology management.
 *
 * All scratch buffers and converter/resampler states are pre-allocated in
 * AudioUnitInitialize() so AudioUnitRender() and HAL IOProc perform ZERO
 * heap allocations and ZERO mutex locks.
 */

#include "AudioToolbox.h"

#include <samplerate.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#define AU_MAX_BUSES          32U
#define AU_MAX_CHANNELS       8U
#define AU_MAX_NOTIFIES       8U
#define AU_MAX_PROP_LISTENERS 64U
#define AU_DEFAULT_MAX_FRAMES 4096U
#define AU_RAMP_FRAMES        64U

/* ---- Built-in AudioComponent Registry ---- */

struct OpaqueAudioComponent {
    AudioComponentDescription desc;
    const char               *name;
    UInt32                    version;
};

static struct OpaqueAudioComponent g_builtin_components[] = {
    {
        { kAudioUnitType_Output, kAudioUnitSubType_DefaultOutput, kAudioUnitManufacturer_Apple, 0, 0 },
        "Apple: AUDefaultOutput",
        0x00010000U
    },
    {
        { kAudioUnitType_Output, kAudioUnitSubType_SystemOutput, kAudioUnitManufacturer_Apple, 0, 0 },
        "Apple: AUSystemOutput",
        0x00010000U
    },
    {
        { kAudioUnitType_Output, kAudioUnitSubType_HALOutput, kAudioUnitManufacturer_Apple, 0, 0 },
        "Apple: AUHAL",
        0x00010000U
    },
    {
        { kAudioUnitType_Output, kAudioUnitSubType_GenericOutput, kAudioUnitManufacturer_Apple, 0, 0 },
        "Apple: AUGenericOutput",
        0x00010000U
    },
    {
        { kAudioUnitType_Mixer, kAudioUnitSubType_MultiChannelMixer, kAudioUnitManufacturer_Apple, 0, 0 },
        "Apple: AUMultiChannelMixer",
        0x00010000U
    },
    {
        { kAudioUnitType_FormatConverter, kAudioUnitSubType_AUConverter, kAudioUnitManufacturer_Apple, 0, 0 },
        "Apple: AUConverter",
        0x00010000U
    },
    {
        { kAudioUnitType_FormatConverter, kAudioUnitSubType_Varispeed, kAudioUnitManufacturer_Apple, 0, 0 },
        "Apple: AUVarispeed",
        0x00010000U
    },
};

#define NUM_BUILTIN_COMPONENTS (sizeof(g_builtin_components) / sizeof(g_builtin_components[0]))

static bool comp_matches(const AudioComponentDescription *cand,
                         const AudioComponentDescription *query) {
    if (!query) return true;
    if (query->componentType != 0 && cand->componentType != query->componentType) return false;
    if (query->componentSubType != 0 && cand->componentSubType != query->componentSubType) return false;
    if (query->componentManufacturer != 0 && cand->componentManufacturer != query->componentManufacturer) return false;
    if (query->componentFlagsMask != 0 &&
        (cand->componentFlags & query->componentFlagsMask) != (query->componentFlags & query->componentFlagsMask)) {
        return false;
    }
    return true;
}

AudioComponent AudioComponentFindNext(AudioComponent inComponent,
                                      const AudioComponentDescription *inDesc) {
    size_t start = 0;
    if (inComponent != NULL) {
        ptrdiff_t idx = inComponent - g_builtin_components;
        if (idx < 0 || (size_t)idx >= NUM_BUILTIN_COMPONENTS) return NULL;
        start = (size_t)idx + 1;
    }
    for (size_t i = start; i < NUM_BUILTIN_COMPONENTS; i++) {
        if (comp_matches(&g_builtin_components[i].desc, inDesc)) {
            return &g_builtin_components[i];
        }
    }
    return NULL;
}

UInt32 AudioComponentCount(const AudioComponentDescription *inDesc) {
    UInt32 cnt = 0;
    for (size_t i = 0; i < NUM_BUILTIN_COMPONENTS; i++) {
        if (comp_matches(&g_builtin_components[i].desc, inDesc)) cnt++;
    }
    return cnt;
}

OSStatus AudioComponentCopyName(AudioComponent inComponent, CFStringRef *outName) {
    if (!inComponent || !outName) return kAudioUnitErr_InvalidParameter;
    *outName = CFStringCreateWithCString(kCFAllocatorDefault, inComponent->name, kCFStringEncodingUTF8);
    return *outName ? noErr : kAudioUnitErr_FailedInitialization;
}

OSStatus AudioComponentGetDescription(AudioComponent inComponent,
                                      AudioComponentDescription *outDesc) {
    if (!inComponent || !outDesc) return kAudioUnitErr_InvalidParameter;
    *outDesc = inComponent->desc;
    return noErr;
}

OSStatus AudioComponentGetVersion(AudioComponent inComponent, UInt32 *outVersion) {
    if (!inComponent || !outVersion) return kAudioUnitErr_InvalidParameter;
    *outVersion = inComponent->version;
    return noErr;
}

/* ---- Atomic Float Helpers ---- */

static inline void atomic_store_f32(_Atomic uint32_t *dst, float val) {
    uint32_t bits = 0;
    memcpy(&bits, &val, sizeof(bits));
    atomic_store_explicit(dst, bits, memory_order_release);
}

static inline float atomic_load_f32(const _Atomic uint32_t *src) {
    uint32_t bits = atomic_load_explicit(src, memory_order_acquire);
    float val = 0.0f;
    memcpy(&val, &bits, sizeof(val));
    return val;
}

/* ---- AudioUnit Instance State ---- */

typedef struct {
    AudioStreamBasicDescription format;
    AudioChannelLayout         *channel_layout;
    UInt32                      channel_layout_size;
    AURenderCallbackStruct      callback;
    AudioUnitConnection         connection;
    _Atomic uint32_t            volume_bits;
    _Atomic uint32_t            enable_bits;
    _Atomic uint32_t            pan_bits;
    /* RT-only smoothed parameter state for click-free ramping */
    float                       cur_lg;
    float                       cur_rg;
    bool                        ramp_inited;
} au_bus_t;

typedef struct {
    _Atomic bool     active;
    AURenderCallback proc;
    void            *refcon;
} au_notify_t;

typedef struct {
    bool                          active;
    AudioUnitPropertyID           prop_id;
    AudioUnitPropertyListenerProc proc;
    void                         *refcon;
} au_prop_listener_t;

struct ComponentInstanceRecord {
    AudioComponent              comp;
    pthread_mutex_t             lock;        /* Control-plane only; NEVER locked on RT thread */
    _Atomic bool                initialized;
    _Atomic bool                running;
    UInt32                      max_frames;

    /* Output unit CoreAudio HAL wiring */
    AudioDeviceID               device_id;
    AudioDeviceIOProcID         ioproc_id;
    UInt32                      enable_io_input;
    UInt32                      enable_io_output;
    AURenderCallbackStruct      input_callback;
    SInt32                      channel_map[AU_MAX_CHANNELS];
    UInt32                      channel_map_count;

    /* Buses */
    UInt32                      input_bus_count;
    UInt32                      output_bus_count;
    au_bus_t                    in_bus[AU_MAX_BUSES];
    au_bus_t                    out_bus[2];

    /* Render notifies */
    au_notify_t                 notifies[AU_MAX_NOTIFIES];

    /* Property listeners (protected by au->lock) */
    au_prop_listener_t          prop_listeners[AU_MAX_PROP_LISTENERS];

    /* Pre-allocated RT scratch buffers (allocated in AudioUnitInitialize) */
    float                      *scratch;
    UInt32                      scratch_cap_floats;

    /* AUConverter state (pre-allocated in AudioUnitInitialize) */
    AudioConverterRef           converter;
    float                      *conv_in_buf;
    UInt32                      conv_in_cap_floats;

    /* AUVarispeed state (pre-allocated in AudioUnitInitialize) */
    _Atomic uint32_t            varispeed_rate_bits;
    _Atomic uint32_t            varispeed_cents_bits;
    SRC_STATE                  *varispeed_src;
    float                      *varispeed_fifo;
    UInt32                      varispeed_fifo_cap;
    UInt32                      varispeed_fifo_frames;
    float                      *varispeed_pull;
    float                      *varispeed_out;
    UInt32                      varispeed_io_cap;
};

static AudioStreamBasicDescription make_canonical_au_asbd(Float64 rate, UInt32 ch) {
    AudioStreamBasicDescription asbd;
    memset(&asbd, 0, sizeof(asbd));
    asbd.mSampleRate       = rate;
    asbd.mFormatID         = kAudioFormatLinearPCM;
    asbd.mFormatFlags      = kAudioFormatFlagsNativeFloatPacked | kAudioFormatFlagIsNonInterleaved;
    asbd.mBytesPerPacket   = 4;
    asbd.mFramesPerPacket  = 1;
    asbd.mBytesPerFrame    = 4;
    asbd.mChannelsPerFrame = ch;
    asbd.mBitsPerChannel   = 32;
    return asbd;
}

static inline bool au_is_output_unit(const struct ComponentInstanceRecord *au) {
    return au->comp->desc.componentType == kAudioUnitType_Output;
}

static inline bool au_is_generic_output(const struct ComponentInstanceRecord *au) {
    return au->comp->desc.componentType == kAudioUnitType_Output &&
           au->comp->desc.componentSubType == kAudioUnitSubType_GenericOutput;
}

static inline bool au_is_mixer_unit(const struct ComponentInstanceRecord *au) {
    return au->comp->desc.componentType == kAudioUnitType_Mixer &&
           au->comp->desc.componentSubType == kAudioUnitSubType_MultiChannelMixer;
}

static inline bool au_is_converter_unit(const struct ComponentInstanceRecord *au) {
    return au->comp->desc.componentType == kAudioUnitType_FormatConverter &&
           au->comp->desc.componentSubType == kAudioUnitSubType_AUConverter;
}

static inline bool au_is_varispeed_unit(const struct ComponentInstanceRecord *au) {
    return au->comp->desc.componentType == kAudioUnitType_FormatConverter &&
           au->comp->desc.componentSubType == kAudioUnitSubType_Varispeed;
}

static void au_fire_notifies(struct ComponentInstanceRecord *au,
                             AudioUnitRenderActionFlags flags,
                             const AudioTimeStamp *ts,
                             UInt32 bus,
                             UInt32 nframes,
                             AudioBufferList *abl) {
    for (UInt32 i = 0; i < AU_MAX_NOTIFIES; i++) {
        if (atomic_load_explicit(&au->notifies[i].active, memory_order_acquire) &&
            au->notifies[i].proc) {
            AudioUnitRenderActionFlags f = flags;
            au->notifies[i].proc(au->notifies[i].refcon, &f, ts, bus, nframes, abl);
        }
    }
}

/* Pull from a single bus (connection or render callback) into abl (RT-safe) */
static OSStatus au_pull_bus(const au_bus_t *bus,
                            AudioUnitRenderActionFlags *ioActionFlags,
                            const AudioTimeStamp *inTimeStamp,
                            UInt32 bus_idx,
                            UInt32 nframes,
                            AudioBufferList *abl) {
    if (bus->connection.sourceAudioUnit) {
        return AudioUnitRender(bus->connection.sourceAudioUnit, ioActionFlags, inTimeStamp,
                               bus->connection.sourceOutputNumber, nframes, abl);
    }
    if (bus->callback.inputProc) {
        return bus->callback.inputProc(bus->callback.inputProcRefCon, ioActionFlags,
                                       inTimeStamp, bus_idx, nframes, abl);
    }
    return kAudioUnitErr_NoConnection;
}

static float read_bus_sample(const AudioStreamBasicDescription *fmt,
                             const AudioBufferList *abl,
                             UInt32 ch, UInt32 frame) {
    bool non_inter = (fmt->mFormatFlags & kAudioFormatFlagIsNonInterleaved) != 0;
    bool is_float  = (fmt->mFormatFlags & kAudioFormatFlagIsFloat) != 0;
    UInt32 nch     = fmt->mChannelsPerFrame ? fmt->mChannelsPerFrame : 1U;
    if (ch >= nch) ch = nch - 1U;

    if (non_inter) {
        if (ch >= abl->mNumberBuffers || !abl->mBuffers[ch].mData) return 0.0f;
        if (is_float && fmt->mBitsPerChannel == 32) {
            return ((const float *)abl->mBuffers[ch].mData)[frame];
        }
        if (!is_float && fmt->mBitsPerChannel == 16) {
            return (float)((const int16_t *)abl->mBuffers[ch].mData)[frame] / 32768.0f;
        }
        return 0.0f;
    }

    if (abl->mNumberBuffers < 1 || !abl->mBuffers[0].mData) return 0.0f;
    if (is_float && fmt->mBitsPerChannel == 32) {
        return ((const float *)abl->mBuffers[0].mData)[frame * nch + ch];
    }
    if (!is_float && fmt->mBitsPerChannel == 16) {
        return (float)((const int16_t *)abl->mBuffers[0].mData)[frame * nch + ch] / 32768.0f;
    }
    return 0.0f;
}

static void write_bus_sample(const AudioStreamBasicDescription *fmt,
                             AudioBufferList *abl,
                             UInt32 ch, UInt32 frame, float val) {
    bool non_inter = (fmt->mFormatFlags & kAudioFormatFlagIsNonInterleaved) != 0;
    bool is_float  = (fmt->mFormatFlags & kAudioFormatFlagIsFloat) != 0;
    UInt32 nch     = fmt->mChannelsPerFrame ? fmt->mChannelsPerFrame : 1U;

    if (non_inter) {
        if (ch >= abl->mNumberBuffers || !abl->mBuffers[ch].mData) return;
        if (is_float && fmt->mBitsPerChannel == 32) {
            ((float *)abl->mBuffers[ch].mData)[frame] = val;
        } else if (!is_float && fmt->mBitsPerChannel == 16) {
            long s = lroundf(val * 32768.0f);
            if (s < -32768) s = -32768;
            if (s > 32767)  s = 32767;
            ((int16_t *)abl->mBuffers[ch].mData)[frame] = (int16_t)s;
        }
        return;
    }

    if (abl->mNumberBuffers < 1 || !abl->mBuffers[0].mData) return;
    if (is_float && fmt->mBitsPerChannel == 32) {
        ((float *)abl->mBuffers[0].mData)[frame * nch + ch] = val;
    } else if (!is_float && fmt->mBitsPerChannel == 16) {
        long s = lroundf(val * 32768.0f);
        if (s < -32768) s = -32768;
        if (s > 32767)  s = 32767;
        ((int16_t *)abl->mBuffers[0].mData)[frame * nch + ch] = (int16_t)s;
    }
}

/* ---- CoreAudio HAL IOProc bridge for Output AudioUnits (STRICTLY LOCK-FREE & ALLOC-FREE) ---- */

static OSStatus au_hal_ioproc(AudioObjectID inDevice,
                              const AudioTimeStamp *inNow,
                              const AudioBufferList *inInputData,
                              const AudioTimeStamp *inInputTime,
                              AudioBufferList *outOutputData,
                              const AudioTimeStamp *inOutputTime,
                              void *inClientData) {
    (void)inDevice;
    (void)inNow;
    (void)inInputData;
    (void)inInputTime;

    struct ComponentInstanceRecord *au = (struct ComponentInstanceRecord *)inClientData;
    if (!au || !outOutputData || outOutputData->mNumberBuffers < 1) return noErr;
    if (!atomic_load_explicit(&au->initialized, memory_order_acquire)) return noErr;

    AudioBuffer *hal_buf = &outOutputData->mBuffers[0];
    if (!hal_buf->mData || hal_buf->mDataByteSize == 0 || hal_buf->mNumberChannels == 0) return noErr;

    UInt32 hal_ch = hal_buf->mNumberChannels;
    UInt32 nframes = hal_buf->mDataByteSize / (hal_ch * sizeof(Float32));
    if (nframes == 0) return noErr;

    const AudioStreamBasicDescription *in_fmt = &au->in_bus[0].format;
    UInt32 au_ch = in_fmt->mChannelsPerFrame ? in_fmt->mChannelsPerFrame : 2U;
    if (au_ch > AU_MAX_CHANNELS) au_ch = AU_MAX_CHANNELS;

    if (!au->scratch || (size_t)nframes * au_ch > au->scratch_cap_floats) {
        memset(hal_buf->mData, 0, hal_buf->mDataByteSize);
        return noErr;
    }
    memset(au->scratch, 0, (size_t)nframes * au_ch * sizeof(float));

    uint8_t abl_mem[sizeof(AudioBufferList) + AU_MAX_CHANNELS * sizeof(AudioBuffer)];
    AudioBufferList *abl = (AudioBufferList *)abl_mem;
    bool non_inter = (in_fmt->mFormatFlags & kAudioFormatFlagIsNonInterleaved) != 0;
    UInt32 bps = (in_fmt->mBitsPerChannel == 16) ? 2U : 4U;

    if (non_inter) {
        abl->mNumberBuffers = au_ch;
        for (UInt32 c = 0; c < au_ch; c++) {
            abl->mBuffers[c].mNumberChannels = 1;
            abl->mBuffers[c].mDataByteSize   = nframes * bps;
            abl->mBuffers[c].mData           = au->scratch + (size_t)c * nframes;
        }
    } else {
        abl->mNumberBuffers = 1;
        abl->mBuffers[0].mNumberChannels = au_ch;
        abl->mBuffers[0].mDataByteSize   = nframes * au_ch * bps;
        abl->mBuffers[0].mData           = au->scratch;
    }

    AudioUnitRenderActionFlags flags = 0;
    AudioTimeStamp ts;
    if (inOutputTime) {
        ts = *inOutputTime;
    } else {
        memset(&ts, 0, sizeof(ts));
    }

    au_fire_notifies(au, kAudioUnitRenderAction_PreRender, &ts, 0, nframes, abl);
    OSStatus st = au_pull_bus(&au->in_bus[0], &flags, &ts, 0, nframes, abl);
    Float32 *dst = (Float32 *)hal_buf->mData;
    if (st != noErr || (flags & kAudioUnitRenderAction_OutputIsSilence)) {
        memset(dst, 0, hal_buf->mDataByteSize);
        au_fire_notifies(au, kAudioUnitRenderAction_PostRender | kAudioUnitRenderAction_OutputIsSilence,
                         &ts, 0, nframes, abl);
        return noErr;
    }

    au_fire_notifies(au, kAudioUnitRenderAction_PostRender, &ts, 0, nframes, abl);
    Float32 vol = atomic_load_f32(&au->out_bus[0].volume_bits);
    if (vol < 0.0f) vol = 0.0f;
    UInt32 cmap_cnt = au->channel_map_count;
    for (UInt32 f = 0; f < nframes; f++) {
        for (UInt32 c = 0; c < hal_ch; c++) {
            float s = 0.0f;
            if (cmap_cnt > 0) {
                SInt32 mapped = (c < cmap_cnt) ? au->channel_map[c] : -1;
                if (mapped >= 0) {
                    s = read_bus_sample(in_fmt, abl, (UInt32)mapped, f);
                }
            } else {
                s = read_bus_sample(in_fmt, abl, c, f);
            }
            dst[f * hal_ch + c] = s * vol;
        }
    }
    return noErr;
}

/* ---- AUConverter input callback (RT-safe) ---- */

typedef struct {
    struct ComponentInstanceRecord *au;
    const AudioTimeStamp           *ts;
} au_conv_ctx_t;

static OSStatus au_conv_input_proc(AudioConverterRef ac,
                                   UInt32 *ioPackets,
                                   AudioBufferList *ioData,
                                   AudioStreamPacketDescription **outDesc,
                                   void *userData) {
    (void)ac;
    (void)outDesc;
    au_conv_ctx_t *ctx = (au_conv_ctx_t *)userData;
    struct ComponentInstanceRecord *au = ctx->au;
    const AudioStreamBasicDescription *in_fmt = &au->in_bus[0].format;
    UInt32 in_ch = in_fmt->mChannelsPerFrame ? in_fmt->mChannelsPerFrame : 2U;
    bool non_inter = (in_fmt->mFormatFlags & kAudioFormatFlagIsNonInterleaved) != 0;
    UInt32 bps = (in_fmt->mBitsPerChannel == 16) ? 2U : 4U;

    UInt32 req = *ioPackets;
    UInt32 max_fr = au->conv_in_cap_floats / (in_ch ? in_ch : 1U);
    if (req > max_fr) req = max_fr;
    if (req == 0 || !au->conv_in_buf) {
        *ioPackets = 0;
        return noErr;
    }

    if (non_inter) {
        ioData->mNumberBuffers = in_ch;
        for (UInt32 c = 0; c < in_ch; c++) {
            ioData->mBuffers[c].mNumberChannels = 1;
            ioData->mBuffers[c].mDataByteSize   = req * bps;
            ioData->mBuffers[c].mData           = au->conv_in_buf + (size_t)c * req;
        }
    } else {
        ioData->mNumberBuffers = 1;
        ioData->mBuffers[0].mNumberChannels = in_ch;
        ioData->mBuffers[0].mDataByteSize   = req * in_ch * bps;
        ioData->mBuffers[0].mData           = au->conv_in_buf;
    }

    AudioUnitRenderActionFlags flags = 0;
    OSStatus st = au_pull_bus(&au->in_bus[0], &flags, ctx->ts, 0, req, ioData);
    if (st != noErr) {
        *ioPackets = 0;
        return st;
    }
    *ioPackets = req;
    return noErr;
}

/* ---- AudioComponentInstance Lifecycle ---- */

OSStatus AudioComponentInstanceNew(AudioComponent inComponent,
                                   AudioComponentInstance *outInstance) {
    if (!inComponent || !outInstance) return kAudioUnitErr_InvalidParameter;
    *outInstance = NULL;

    struct ComponentInstanceRecord *au = (struct ComponentInstanceRecord *)calloc(1, sizeof(*au));
    if (!au) return kAudioUnitErr_FailedInitialization;

    au->comp = inComponent;
    pthread_mutex_init(&au->lock, NULL);
    atomic_init(&au->initialized, false);
    atomic_init(&au->running, false);
    au->max_frames = AU_DEFAULT_MAX_FRAMES;
    atomic_store_f32(&au->varispeed_rate_bits, 1.0f);
    atomic_store_f32(&au->varispeed_cents_bits, 0.0f);

    Float64 rate = 48000.0;
    if (au_is_output_unit(au) && !au_is_generic_output(au)) {
        AudioObjectPropertyAddress addr = {
            kAudioHardwarePropertyDefaultOutputDevice,
            kAudioObjectPropertyScopeGlobal,
            kAudioObjectPropertyElementMain
        };
        UInt32 sz = sizeof(au->device_id);
        AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, &sz, &au->device_id);

        if (au->device_id != kAudioObjectUnknown) {
            AudioObjectPropertyAddress raddr = {
                kAudioDevicePropertyNominalSampleRate,
                kAudioObjectPropertyScopeGlobal,
                kAudioObjectPropertyElementMain
            };
            sz = sizeof(rate);
            AudioObjectGetPropertyData(au->device_id, &raddr, 0, NULL, &sz, &rate);
            if (rate <= 0.0) rate = 48000.0;
        }
        au->enable_io_output = 1;
        au->enable_io_input  = 0;
        au->input_bus_count  = 1;
        au->output_bus_count = 1;
    } else if (au_is_mixer_unit(au)) {
        au->input_bus_count  = 8;
        au->output_bus_count = 1;
    } else {
        au->input_bus_count  = 1;
        au->output_bus_count = 1;
    }

    AudioStreamBasicDescription canon = make_canonical_au_asbd(rate, 2);
    for (UInt32 i = 0; i < AU_MAX_BUSES; i++) {
        au->in_bus[i].format = canon;
        atomic_store_f32(&au->in_bus[i].volume_bits, 1.0f);
        atomic_store_f32(&au->in_bus[i].enable_bits, 1.0f);
        atomic_store_f32(&au->in_bus[i].pan_bits, 0.0f);
    }
    for (UInt32 i = 0; i < 2; i++) {
        au->out_bus[i].format = canon;
        atomic_store_f32(&au->out_bus[i].volume_bits, 1.0f);
        atomic_store_f32(&au->out_bus[i].enable_bits, 1.0f);
        atomic_store_f32(&au->out_bus[i].pan_bits, 0.0f);
    }

    *outInstance = au;
    return noErr;
}

OSStatus AudioComponentInstanceDispose(AudioComponentInstance inInstance) {
    if (!inInstance) return noErr;
    struct ComponentInstanceRecord *au = inInstance;
    if (atomic_load_explicit(&au->running, memory_order_acquire)) {
        AudioOutputUnitStop(au);
    }
    AudioUnitUninitialize(au);
    for (UInt32 i = 0; i < AU_MAX_BUSES; i++) {
        free(au->in_bus[i].channel_layout);
        au->in_bus[i].channel_layout = NULL;
        au->in_bus[i].channel_layout_size = 0;
    }
    for (UInt32 i = 0; i < 2; i++) {
        free(au->out_bus[i].channel_layout);
        au->out_bus[i].channel_layout = NULL;
        au->out_bus[i].channel_layout_size = 0;
    }
    pthread_mutex_destroy(&au->lock);
    free(au);
    return noErr;
}

AudioComponent AudioComponentInstanceGetComponent(AudioComponentInstance inInstance) {
    return inInstance ? inInstance->comp : NULL;
}

/* ---- AudioUnit Lifecycle & Pre-Allocation ---- */

static void au_free_rt_resources(struct ComponentInstanceRecord *au) {
    free(au->scratch);
    au->scratch = NULL;
    au->scratch_cap_floats = 0;

    if (au->converter) {
        AudioConverterDispose(au->converter);
        au->converter = NULL;
    }
    free(au->conv_in_buf);
    au->conv_in_buf = NULL;
    au->conv_in_cap_floats = 0;

    if (au->varispeed_src) {
        src_delete(au->varispeed_src);
        au->varispeed_src = NULL;
    }
    free(au->varispeed_fifo);
    au->varispeed_fifo = NULL;
    au->varispeed_fifo_cap = 0;
    au->varispeed_fifo_frames = 0;
    free(au->varispeed_pull);
    au->varispeed_pull = NULL;
    free(au->varispeed_out);
    au->varispeed_out = NULL;
    au->varispeed_io_cap = 0;
}

OSStatus AudioUnitInitialize(AudioUnit inUnit) {
    if (!inUnit) return kAudioUnitErr_InvalidParameter;
    struct ComponentInstanceRecord *au = inUnit;
    pthread_mutex_lock(&au->lock);

    au_free_rt_resources(au);

    UInt32 max_fr = au->max_frames ? au->max_frames : AU_DEFAULT_MAX_FRAMES;
    size_t scratch_floats = (size_t)max_fr * AU_MAX_CHANNELS;
    au->scratch = (float *)calloc(scratch_floats, sizeof(float));
    if (!au->scratch) {
        pthread_mutex_unlock(&au->lock);
        return kAudioUnitErr_FailedInitialization;
    }
    au->scratch_cap_floats = (UInt32)scratch_floats;

    if (au_is_converter_unit(au)) {
        OSStatus st = AudioConverterNew(&au->in_bus[0].format, &au->out_bus[0].format, &au->converter);
        if (st != noErr) {
            au_free_rt_resources(au);
            pthread_mutex_unlock(&au->lock);
            return st;
        }
        au->conv_in_cap_floats = (UInt32)(scratch_floats * 2);
        au->conv_in_buf = (float *)calloc(au->conv_in_cap_floats, sizeof(float));
        if (!au->conv_in_buf) {
            au_free_rt_resources(au);
            pthread_mutex_unlock(&au->lock);
            return kAudioUnitErr_FailedInitialization;
        }
    } else if (au_is_varispeed_unit(au)) {
        UInt32 ch = au->out_bus[0].format.mChannelsPerFrame ? au->out_bus[0].format.mChannelsPerFrame : 2U;
        if (ch > AU_MAX_CHANNELS) ch = AU_MAX_CHANNELS;
        int err = 0;
        au->varispeed_src = src_new(SRC_SINC_MEDIUM_QUALITY, (int)ch, &err);
        if (!au->varispeed_src || err != 0) {
            au_free_rt_resources(au);
            pthread_mutex_unlock(&au->lock);
            return kAudioUnitErr_FailedInitialization;
        }
        au->varispeed_fifo_cap = max_fr * 4U;
        au->varispeed_io_cap   = max_fr;
        au->varispeed_fifo = (float *)calloc((size_t)au->varispeed_fifo_cap * ch, sizeof(float));
        au->varispeed_pull = (float *)calloc((size_t)au->varispeed_io_cap * ch, sizeof(float));
        au->varispeed_out  = (float *)calloc((size_t)au->varispeed_io_cap * ch, sizeof(float));
        if (!au->varispeed_fifo || !au->varispeed_pull || !au->varispeed_out) {
            au_free_rt_resources(au);
            pthread_mutex_unlock(&au->lock);
            return kAudioUnitErr_FailedInitialization;
        }
        au->varispeed_fifo_frames = 0;
    }

    for (UInt32 i = 0; i < AU_MAX_BUSES; i++) {
        au->in_bus[i].ramp_inited = false;
    }

    atomic_store_explicit(&au->initialized, true, memory_order_release);
    pthread_mutex_unlock(&au->lock);
    return noErr;
}

OSStatus AudioUnitUninitialize(AudioUnit inUnit) {
    if (!inUnit) return kAudioUnitErr_InvalidParameter;
    struct ComponentInstanceRecord *au = inUnit;
    pthread_mutex_lock(&au->lock);
    atomic_store_explicit(&au->initialized, false, memory_order_release);
    au_free_rt_resources(au);
    pthread_mutex_unlock(&au->lock);
    return noErr;
}

OSStatus AudioUnitReset(AudioUnit inUnit, AudioUnitScope inScope, AudioUnitElement inElement) {
    (void)inScope;
    (void)inElement;
    if (!inUnit) return kAudioUnitErr_InvalidParameter;
    struct ComponentInstanceRecord *au = inUnit;
    if (au->converter) AudioConverterReset(au->converter);
    if (au->varispeed_src) {
        src_reset(au->varispeed_src);
        au->varispeed_fifo_frames = 0;
    }
    return noErr;
}

OSStatus AudioUnitAddRenderNotify(AudioUnit inUnit, AURenderCallback inProc, void *inProcUserData) {
    if (!inUnit || !inProc) return kAudioUnitErr_InvalidParameter;
    struct ComponentInstanceRecord *au = inUnit;
    pthread_mutex_lock(&au->lock);
    for (UInt32 i = 0; i < AU_MAX_NOTIFIES; i++) {
        if (!atomic_load_explicit(&au->notifies[i].active, memory_order_relaxed)) {
            au->notifies[i].proc   = inProc;
            au->notifies[i].refcon = inProcUserData;
            atomic_store_explicit(&au->notifies[i].active, true, memory_order_release);
            pthread_mutex_unlock(&au->lock);
            return noErr;
        }
    }
    pthread_mutex_unlock(&au->lock);
    return kAudioUnitErr_FailedInitialization;
}

OSStatus AudioUnitRemoveRenderNotify(AudioUnit inUnit, AURenderCallback inProc, void *inProcUserData) {
    if (!inUnit || !inProc) return kAudioUnitErr_InvalidParameter;
    struct ComponentInstanceRecord *au = inUnit;
    pthread_mutex_lock(&au->lock);
    for (UInt32 i = 0; i < AU_MAX_NOTIFIES; i++) {
        if (atomic_load_explicit(&au->notifies[i].active, memory_order_relaxed) &&
            au->notifies[i].proc == inProc &&
            au->notifies[i].refcon == inProcUserData) {
            atomic_store_explicit(&au->notifies[i].active, false, memory_order_release);
            pthread_mutex_unlock(&au->lock);
            return noErr;
        }
    }
    pthread_mutex_unlock(&au->lock);
    return noErr;
}

OSStatus AudioUnitAddPropertyListener(AudioUnit inUnit,
                                      AudioUnitPropertyID inID,
                                      AudioUnitPropertyListenerProc inProc,
                                      void *inProcUserData) {
    if (!inUnit || !inProc) return kAudio_ParamError;
    struct ComponentInstanceRecord *au = inUnit;
    pthread_mutex_lock(&au->lock);
    for (UInt32 i = 0; i < AU_MAX_PROP_LISTENERS; i++) {
        if (!au->prop_listeners[i].active) {
            au->prop_listeners[i].active  = true;
            au->prop_listeners[i].prop_id = inID;
            au->prop_listeners[i].proc    = inProc;
            au->prop_listeners[i].refcon  = inProcUserData;
            pthread_mutex_unlock(&au->lock);
            return noErr;
        }
    }
    pthread_mutex_unlock(&au->lock);
    return kAudioUnitErr_FailedInitialization;
}

OSStatus AudioUnitRemovePropertyListenerWithUserData(AudioUnit inUnit,
                                                     AudioUnitPropertyID inID,
                                                     AudioUnitPropertyListenerProc inProc,
                                                     void *inProcUserData) {
    if (!inUnit || !inProc) return kAudio_ParamError;
    struct ComponentInstanceRecord *au = inUnit;
    pthread_mutex_lock(&au->lock);
    for (UInt32 i = 0; i < AU_MAX_PROP_LISTENERS; i++) {
        if (au->prop_listeners[i].active &&
            au->prop_listeners[i].prop_id == inID &&
            au->prop_listeners[i].proc == inProc &&
            au->prop_listeners[i].refcon == inProcUserData) {
            au->prop_listeners[i].active = false;
        }
    }
    pthread_mutex_unlock(&au->lock);
    return noErr;
}

/* ---- Properties ---- */

static AudioChannelLayoutTag au_default_channel_layout_tag(UInt32 ch) {
    switch (ch) {
        case 1:  return kAudioChannelLayoutTag_Mono;
        case 2:  return kAudioChannelLayoutTag_Stereo;
        case 4:  return kAudioChannelLayoutTag_Quadraphonic;
        case 6:  return kAudioChannelLayoutTag_MPEG_5_1_A;
        case 8:  return kAudioChannelLayoutTag_MPEG_7_1_A;
        default: return kAudioChannelLayoutTag_Unknown | (ch & 0xFFFFU);
    }
}

static au_bus_t *au_get_bus(struct ComponentInstanceRecord *au,
                            AudioUnitScope inScope,
                            AudioUnitElement inElement,
                            OSStatus *outErr) {
    if (inScope == kAudioUnitScope_Input) {
        if (inElement >= au->input_bus_count) {
            *outErr = kAudioUnitErr_InvalidElement;
            return NULL;
        }
        *outErr = noErr;
        return &au->in_bus[inElement];
    }
    if (inScope == kAudioUnitScope_Output) {
        if (inElement >= au->output_bus_count) {
            *outErr = kAudioUnitErr_InvalidElement;
            return NULL;
        }
        *outErr = noErr;
        return &au->out_bus[inElement];
    }
    *outErr = kAudioUnitErr_InvalidScope;
    return NULL;
}

OSStatus AudioUnitGetPropertyInfo(AudioUnit inUnit,
                                  AudioUnitPropertyID inID,
                                  AudioUnitScope inScope,
                                  AudioUnitElement inElement,
                                  UInt32 *outDataSize,
                                  Boolean *outWritable) {
    if (!inUnit) return kAudioUnitErr_InvalidParameter;
    struct ComponentInstanceRecord *au = inUnit;
    UInt32 sz = 0;
    Boolean wr = 0;

    switch (inID) {
        case kAudioUnitProperty_StreamFormat:
            sz = sizeof(AudioStreamBasicDescription); wr = 1; break;
        case kAudioUnitProperty_SampleRate:
            sz = sizeof(Float64); wr = 1; break;
        case kAudioUnitProperty_ElementCount:
            sz = sizeof(UInt32); wr = au_is_mixer_unit(au) ? 1 : 0; break;
        case kAudioUnitProperty_Latency:
            if (inScope != kAudioUnitScope_Global) return kAudioUnitErr_InvalidScope;
            if (inElement != 0) return kAudioUnitErr_InvalidElement;
            sz = sizeof(Float64); wr = 0; break;
        case kAudioUnitProperty_MaximumFramesPerSlice:
            sz = sizeof(UInt32); wr = 1; break;
        case kAudioUnitProperty_AudioChannelLayout: {
            pthread_mutex_lock(&au->lock);
            OSStatus berr = noErr;
            au_bus_t *bus = au_get_bus(au, inScope, inElement, &berr);
            if (!bus) {
                pthread_mutex_unlock(&au->lock);
                return berr;
            }
            sz = bus->channel_layout ? bus->channel_layout_size : (UInt32)sizeof(AudioChannelLayout);
            wr = 1;
            pthread_mutex_unlock(&au->lock);
            break;
        }
        case kAudioUnitProperty_SetRenderCallback:
            sz = sizeof(AURenderCallbackStruct); wr = 1; break;
        case kAudioUnitProperty_MakeConnection:
            sz = sizeof(AudioUnitConnection); wr = 1; break;
        case kAudioOutputUnitProperty_CurrentDevice:
            if (!au_is_output_unit(au)) return kAudioUnitErr_InvalidProperty;
            sz = sizeof(AudioDeviceID); wr = 1; break;
        case kAudioOutputUnitProperty_ChannelMap: {
            if (!au_is_output_unit(au) && !au_is_converter_unit(au)) {
                return kAudioUnitErr_InvalidProperty;
            }
            if (inScope != kAudioUnitScope_Output && inScope != kAudioUnitScope_Input) {
                return kAudioUnitErr_InvalidScope;
            }
            if (inElement != 0) return kAudioUnitErr_InvalidElement;
            pthread_mutex_lock(&au->lock);
            UInt32 ch = au->channel_map_count ? au->channel_map_count
                      : (au->out_bus[0].format.mChannelsPerFrame ? au->out_bus[0].format.mChannelsPerFrame : 2U);
            sz = ch * (UInt32)sizeof(SInt32);
            wr = 1;
            pthread_mutex_unlock(&au->lock);
            break;
        }
        case kAudioOutputUnitProperty_EnableIO:
        case kAudioOutputUnitProperty_HasIO:
            if (!au_is_output_unit(au)) return kAudioUnitErr_InvalidProperty;
            sz = sizeof(UInt32); wr = (inID == kAudioOutputUnitProperty_EnableIO) ? 1 : 0; break;
        case kAudioOutputUnitProperty_SetInputCallback:
            if (!au_is_output_unit(au)) return kAudioUnitErr_InvalidProperty;
            sz = sizeof(AURenderCallbackStruct); wr = 1; break;
        default:
            return kAudioUnitErr_InvalidProperty;
    }
    if (outDataSize) *outDataSize = sz;
    if (outWritable) *outWritable = wr;
    return noErr;
}

OSStatus AudioUnitGetProperty(AudioUnit inUnit,
                              AudioUnitPropertyID inID,
                              AudioUnitScope inScope,
                              AudioUnitElement inElement,
                              void *outData,
                              UInt32 *ioDataSize) {
    if (!inUnit || !outData || !ioDataSize) return kAudioUnitErr_InvalidParameter;
    struct ComponentInstanceRecord *au = inUnit;

    pthread_mutex_lock(&au->lock);
    OSStatus st = noErr;

    switch (inID) {
        case kAudioUnitProperty_StreamFormat: {
            if (*ioDataSize < sizeof(AudioStreamBasicDescription)) { st = kAudioUnitErr_InvalidPropertyValue; break; }
            if (inScope == kAudioUnitScope_Input) {
                if (inElement >= au->input_bus_count) { st = kAudioUnitErr_InvalidElement; break; }
                *(AudioStreamBasicDescription *)outData = au->in_bus[inElement].format;
            } else if (inScope == kAudioUnitScope_Output) {
                if (inElement >= au->output_bus_count) { st = kAudioUnitErr_InvalidElement; break; }
                *(AudioStreamBasicDescription *)outData = au->out_bus[inElement].format;
            } else {
                st = kAudioUnitErr_InvalidScope; break;
            }
            *ioDataSize = sizeof(AudioStreamBasicDescription);
            break;
        }
        case kAudioUnitProperty_SampleRate: {
            if (*ioDataSize < sizeof(Float64)) { st = kAudioUnitErr_InvalidPropertyValue; break; }
            Float64 sr = (inScope == kAudioUnitScope_Input && inElement < au->input_bus_count)
                         ? au->in_bus[inElement].format.mSampleRate
                         : au->out_bus[0].format.mSampleRate;
            *(Float64 *)outData = sr;
            *ioDataSize = sizeof(Float64);
            break;
        }
        case kAudioUnitProperty_ElementCount: {
            if (*ioDataSize < sizeof(UInt32)) { st = kAudioUnitErr_InvalidPropertyValue; break; }
            if (inScope == kAudioUnitScope_Input) *(UInt32 *)outData = au->input_bus_count;
            else if (inScope == kAudioUnitScope_Output) *(UInt32 *)outData = au->output_bus_count;
            else *(UInt32 *)outData = 1U;
            *ioDataSize = sizeof(UInt32);
            break;
        }
        case kAudioUnitProperty_Latency:
            if (inScope != kAudioUnitScope_Global) { st = kAudioUnitErr_InvalidScope; break; }
            if (inElement != 0) { st = kAudioUnitErr_InvalidElement; break; }
            if (*ioDataSize < sizeof(Float64)) { st = kAudioUnitErr_InvalidPropertyValue; break; }
            *(Float64 *)outData = 0.0;
            *ioDataSize = sizeof(Float64);
            break;
        case kAudioUnitProperty_MaximumFramesPerSlice:
            if (*ioDataSize < sizeof(UInt32)) { st = kAudioUnitErr_InvalidPropertyValue; break; }
            *(UInt32 *)outData = au->max_frames;
            *ioDataSize = sizeof(UInt32);
            break;
        case kAudioUnitProperty_AudioChannelLayout: {
            OSStatus berr = noErr;
            au_bus_t *bus = au_get_bus(au, inScope, inElement, &berr);
            if (!bus) { st = berr; break; }
            const UInt32 hdr_sz = (UInt32)offsetof(AudioChannelLayout, mChannelDescriptions);
            if (bus->channel_layout) {
                UInt32 min_sz = (bus->channel_layout->mChannelLayoutTag ==
                                 kAudioChannelLayoutTag_UseChannelDescriptions)
                                    ? bus->channel_layout_size
                                    : hdr_sz;
                if (*ioDataSize < min_sz) {
                    st = kAudioUnitErr_InvalidPropertyValue;
                    break;
                }
                UInt32 copy_sz = (*ioDataSize < bus->channel_layout_size)
                                     ? *ioDataSize
                                     : bus->channel_layout_size;
                memcpy(outData, bus->channel_layout, copy_sz);
                *ioDataSize = copy_sz;
            } else {
                if (*ioDataSize < hdr_sz) {
                    st = kAudioUnitErr_InvalidPropertyValue;
                    break;
                }
                UInt32 out_sz = (*ioDataSize >= sizeof(AudioChannelLayout))
                                    ? (UInt32)sizeof(AudioChannelLayout)
                                    : hdr_sz;
                memset(outData, 0, out_sz);
                AudioChannelLayout *acl = (AudioChannelLayout *)outData;
                UInt32 ch = bus->format.mChannelsPerFrame ? bus->format.mChannelsPerFrame : 2U;
                acl->mChannelLayoutTag = au_default_channel_layout_tag(ch);
                *ioDataSize = out_sz;
            }
            break;
        }
        case kAudioOutputUnitProperty_CurrentDevice:
            if (!au_is_output_unit(au)) { st = kAudioUnitErr_InvalidProperty; break; }
            if (*ioDataSize < sizeof(AudioDeviceID)) { st = kAudioUnitErr_InvalidPropertyValue; break; }
            *(AudioDeviceID *)outData = au->device_id;
            *ioDataSize = sizeof(AudioDeviceID);
            break;
        case kAudioOutputUnitProperty_ChannelMap: {
            if (!au_is_output_unit(au) && !au_is_converter_unit(au)) {
                st = kAudioUnitErr_InvalidProperty; break;
            }
            if (inScope != kAudioUnitScope_Output && inScope != kAudioUnitScope_Input) {
                st = kAudioUnitErr_InvalidScope; break;
            }
            if (inElement != 0) { st = kAudioUnitErr_InvalidElement; break; }
            UInt32 ch = au->channel_map_count ? au->channel_map_count
                      : (au->out_bus[0].format.mChannelsPerFrame ? au->out_bus[0].format.mChannelsPerFrame : 2U);
            UInt32 need = ch * (UInt32)sizeof(SInt32);
            if (*ioDataSize < need) { st = kAudioUnitErr_InvalidPropertyValue; break; }
            SInt32 *dst = (SInt32 *)outData;
            if (au->channel_map_count > 0) {
                memcpy(dst, au->channel_map, need);
            } else {
                for (UInt32 i = 0; i < ch; i++) dst[i] = (SInt32)i;
            }
            *ioDataSize = need;
            break;
        }
        case kAudioOutputUnitProperty_EnableIO:
            if (!au_is_output_unit(au)) { st = kAudioUnitErr_InvalidProperty; break; }
            if (*ioDataSize < sizeof(UInt32)) { st = kAudioUnitErr_InvalidPropertyValue; break; }
            *(UInt32 *)outData = (inScope == kAudioUnitScope_Input) ? au->enable_io_input : au->enable_io_output;
            *ioDataSize = sizeof(UInt32);
            break;
        case kAudioOutputUnitProperty_HasIO:
            if (!au_is_output_unit(au)) { st = kAudioUnitErr_InvalidProperty; break; }
            if (*ioDataSize < sizeof(UInt32)) { st = kAudioUnitErr_InvalidPropertyValue; break; }
            *(UInt32 *)outData = 1U;
            *ioDataSize = sizeof(UInt32);
            break;
        default:
            st = kAudioUnitErr_InvalidProperty;
            break;
    }

    pthread_mutex_unlock(&au->lock);
    return st;
}

OSStatus AudioUnitSetProperty(AudioUnit inUnit,
                              AudioUnitPropertyID inID,
                              AudioUnitScope inScope,
                              AudioUnitElement inElement,
                              const void *inData,
                              UInt32 inDataSize) {
    if (!inUnit) return kAudioUnitErr_InvalidParameter;
    struct ComponentInstanceRecord *au = inUnit;

    pthread_mutex_lock(&au->lock);
    OSStatus st = noErr;
    bool notify_listeners = true;

    switch (inID) {
        case kAudioUnitProperty_StreamFormat: {
            if (!inData || inDataSize < sizeof(AudioStreamBasicDescription)) {
                st = kAudioUnitErr_InvalidPropertyValue; break;
            }
            const AudioStreamBasicDescription *asbd = (const AudioStreamBasicDescription *)inData;
            if (asbd->mFormatID != kAudioFormatLinearPCM || asbd->mChannelsPerFrame == 0 ||
                asbd->mChannelsPerFrame > AU_MAX_CHANNELS) {
                st = kAudioUnitErr_FormatNotSupported; break;
            }
            if (inScope == kAudioUnitScope_Input) {
                if (inElement >= au->input_bus_count) { st = kAudioUnitErr_InvalidElement; break; }
                if (memcmp(&au->in_bus[inElement].format, asbd, sizeof(*asbd)) == 0) {
                    notify_listeners = false;
                } else {
                    au->in_bus[inElement].format = *asbd;
                }
            } else if (inScope == kAudioUnitScope_Output) {
                if (inElement >= au->output_bus_count) { st = kAudioUnitErr_InvalidElement; break; }
                if (memcmp(&au->out_bus[inElement].format, asbd, sizeof(*asbd)) == 0) {
                    notify_listeners = false;
                } else {
                    au->out_bus[inElement].format = *asbd;
                }
            } else {
                st = kAudioUnitErr_InvalidScope;
            }
            break;
        }
        case kAudioUnitProperty_SampleRate: {
            if (!inData || inDataSize < sizeof(Float64)) { st = kAudioUnitErr_InvalidPropertyValue; break; }
            Float64 sr = *(const Float64 *)inData;
            if (inScope == kAudioUnitScope_Input && inElement < au->input_bus_count) {
                if (au->in_bus[inElement].format.mSampleRate == sr) {
                    notify_listeners = false;
                } else {
                    au->in_bus[inElement].format.mSampleRate = sr;
                }
            } else {
                if (au->out_bus[0].format.mSampleRate == sr) {
                    notify_listeners = false;
                } else {
                    au->out_bus[0].format.mSampleRate = sr;
                }
            }
            break;
        }
        case kAudioUnitProperty_ElementCount: {
            if (!inData || inDataSize < sizeof(UInt32)) { st = kAudioUnitErr_InvalidPropertyValue; break; }
            UInt32 cnt = *(const UInt32 *)inData;
            if (inScope == kAudioUnitScope_Input && au_is_mixer_unit(au)) {
                if (cnt == 0 || cnt > AU_MAX_BUSES) { st = kAudioUnitErr_InvalidPropertyValue; break; }
                au->input_bus_count = cnt;
            } else {
                st = kAudioUnitErr_PropertyNotWritable;
            }
            break;
        }
        case kAudioUnitProperty_Latency:
            st = kAudioUnitErr_PropertyNotWritable;
            break;
        case kAudioUnitProperty_MaximumFramesPerSlice:
            if (inScope != kAudioUnitScope_Global) { st = kAudioUnitErr_InvalidScope; break; }
            if (inElement != 0) { st = kAudioUnitErr_InvalidElement; break; }
            if (!inData || inDataSize < sizeof(UInt32)) { st = kAudioUnitErr_InvalidPropertyValue; break; }
            au->max_frames = *(const UInt32 *)inData;
            break;
        case kAudioUnitProperty_AudioChannelLayout: {
            OSStatus berr = noErr;
            au_bus_t *bus = au_get_bus(au, inScope, inElement, &berr);
            if (!bus) { st = berr; break; }
            if (!inData || inDataSize == 0) {
                free(bus->channel_layout);
                bus->channel_layout = NULL;
                bus->channel_layout_size = 0;
                break;
            }
            const UInt32 hdr_sz = (UInt32)offsetof(AudioChannelLayout, mChannelDescriptions);
            if (inDataSize < hdr_sz) {
                st = kAudioUnitErr_InvalidPropertyValue; break;
            }
            const AudioChannelLayout *acl = (const AudioChannelLayout *)inData;
            if (acl->mChannelLayoutTag == kAudioChannelLayoutTag_UseChannelDescriptions) {
                if (acl->mNumberChannelDescriptions > 64U) {
                    st = kAudioUnitErr_InvalidPropertyValue; break;
                }
                UInt32 req_sz = hdr_sz + acl->mNumberChannelDescriptions * (UInt32)sizeof(AudioChannelDescription);
                if (inDataSize < req_sz) {
                    st = kAudioUnitErr_InvalidPropertyValue; break;
                }
            }
            AudioChannelLayout *copy = (AudioChannelLayout *)malloc(inDataSize);
            if (!copy) { st = kAudioUnitErr_FailedInitialization; break; }
            memcpy(copy, inData, inDataSize);
            free(bus->channel_layout);
            bus->channel_layout = copy;
            bus->channel_layout_size = inDataSize;
            break;
        }
        case kAudioUnitProperty_SetRenderCallback: {
            if (inElement >= au->input_bus_count) { st = kAudioUnitErr_InvalidElement; break; }
            if (!inData) {
                memset(&au->in_bus[inElement].callback, 0, sizeof(AURenderCallbackStruct));
            } else if (inDataSize >= sizeof(AURenderCallbackStruct)) {
                au->in_bus[inElement].callback = *(const AURenderCallbackStruct *)inData;
            } else {
                st = kAudioUnitErr_InvalidPropertyValue;
            }
            break;
        }
        case kAudioUnitProperty_MakeConnection: {
            if (!inData || inDataSize < sizeof(AudioUnitConnection)) {
                st = kAudioUnitErr_InvalidPropertyValue; break;
            }
            const AudioUnitConnection *conn = (const AudioUnitConnection *)inData;
            UInt32 dest = (inScope == kAudioUnitScope_Input) ? inElement : conn->destInputNumber;
            if (dest >= au->input_bus_count) { st = kAudioUnitErr_InvalidElement; break; }
            au->in_bus[dest].connection = *conn;
            break;
        }
        case kAudioOutputUnitProperty_CurrentDevice:
            if (!au_is_output_unit(au)) { st = kAudioUnitErr_InvalidProperty; break; }
            if (!inData || inDataSize < sizeof(AudioDeviceID)) { st = kAudioUnitErr_InvalidPropertyValue; break; }
            au->device_id = *(const AudioDeviceID *)inData;
            break;
        case kAudioOutputUnitProperty_ChannelMap: {
            if (!au_is_output_unit(au) && !au_is_converter_unit(au)) {
                st = kAudioUnitErr_InvalidProperty; break;
            }
            if (inScope != kAudioUnitScope_Output && inScope != kAudioUnitScope_Input) {
                st = kAudioUnitErr_InvalidScope; break;
            }
            if (inElement != 0) { st = kAudioUnitErr_InvalidElement; break; }
            if (!inData || inDataSize == 0) {
                au->channel_map_count = 0;
                break;
            }
            if ((inDataSize % sizeof(SInt32)) != 0) {
                st = kAudioUnitErr_InvalidPropertyValue; break;
            }
            UInt32 cnt = inDataSize / (UInt32)sizeof(SInt32);
            if (cnt > AU_MAX_CHANNELS) {
                st = kAudioUnitErr_InvalidPropertyValue; break;
            }
            memcpy(au->channel_map, inData, inDataSize);
            au->channel_map_count = cnt;
            break;
        }
        case kAudioOutputUnitProperty_EnableIO:
            if (!au_is_output_unit(au)) { st = kAudioUnitErr_InvalidProperty; break; }
            if (!inData || inDataSize < sizeof(UInt32)) { st = kAudioUnitErr_InvalidPropertyValue; break; }
            if (inScope == kAudioUnitScope_Input) au->enable_io_input = *(const UInt32 *)inData;
            else au->enable_io_output = *(const UInt32 *)inData;
            break;
        case kAudioOutputUnitProperty_SetInputCallback:
            if (!au_is_output_unit(au)) { st = kAudioUnitErr_InvalidProperty; break; }
            if (!inData) {
                memset(&au->input_callback, 0, sizeof(AURenderCallbackStruct));
            } else if (inDataSize >= sizeof(AURenderCallbackStruct)) {
                au->input_callback = *(const AURenderCallbackStruct *)inData;
            } else {
                st = kAudioUnitErr_InvalidPropertyValue;
            }
            break;
        default:
            st = kAudioUnitErr_InvalidProperty;
            break;
    }

    au_prop_listener_t snap[AU_MAX_PROP_LISTENERS];
    UInt32 snap_count = 0;
    if (st == noErr && notify_listeners) {
        for (UInt32 i = 0; i < AU_MAX_PROP_LISTENERS; i++) {
            if (au->prop_listeners[i].active && au->prop_listeners[i].prop_id == inID) {
                snap[snap_count++] = au->prop_listeners[i];
            }
        }
    }

    pthread_mutex_unlock(&au->lock);

    for (UInt32 i = 0; i < snap_count; i++) {
        if (snap[i].proc) {
            snap[i].proc(snap[i].refcon, inUnit, inID, inScope, inElement);
        }
    }
    return st;
}

/* ---- Atomic Parameters (HALOutput Volume, Mixer Volume/Enable/Pan & Varispeed Rate/Cents) ---- */

OSStatus AudioUnitGetParameter(AudioUnit inUnit,
                               AudioUnitParameterID inID,
                               AudioUnitScope inScope,
                               AudioUnitElement inElement,
                               AudioUnitParameterValue *outValue) {
    if (!inUnit || !outValue) return kAudioUnitErr_InvalidParameter;
    struct ComponentInstanceRecord *au = inUnit;

    if (au_is_varispeed_unit(au)) {
        if (inID == kVarispeedParam_PlaybackRate) {
            *outValue = atomic_load_f32(&au->varispeed_rate_bits);
            return noErr;
        }
        if (inID == kVarispeedParam_PlaybackCents) {
            *outValue = atomic_load_f32(&au->varispeed_cents_bits);
            return noErr;
        }
        return kAudioUnitErr_InvalidParameter;
    }

    if (au_is_output_unit(au) && inID == kHALOutputParam_Volume) {
        if (inScope != kAudioUnitScope_Global && inScope != kAudioUnitScope_Output) {
            return kAudioUnitErr_InvalidScope;
        }
        if (inElement != 0) return kAudioUnitErr_InvalidElement;
        *outValue = atomic_load_f32(&au->out_bus[0].volume_bits);
        return noErr;
    }

    au_bus_t *bus = NULL;
    if (inScope == kAudioUnitScope_Input && inElement < au->input_bus_count) bus = &au->in_bus[inElement];
    else if (inScope == kAudioUnitScope_Output && inElement < au->output_bus_count) bus = &au->out_bus[inElement];
    else return kAudioUnitErr_InvalidScope;

    switch (inID) {
        case kMultiChannelMixerParam_Volume: *outValue = atomic_load_f32(&bus->volume_bits); return noErr;
        case kMultiChannelMixerParam_Enable: *outValue = atomic_load_f32(&bus->enable_bits); return noErr;
        case kMultiChannelMixerParam_Pan:    *outValue = atomic_load_f32(&bus->pan_bits);    return noErr;
        default: return kAudioUnitErr_InvalidParameter;
    }
}

OSStatus AudioUnitSetParameter(AudioUnit inUnit,
                               AudioUnitParameterID inID,
                               AudioUnitScope inScope,
                               AudioUnitElement inElement,
                               AudioUnitParameterValue inValue,
                               UInt32 inBufferOffsetInFrames) {
    (void)inBufferOffsetInFrames;
    if (!inUnit) return kAudioUnitErr_InvalidParameter;
    struct ComponentInstanceRecord *au = inUnit;

    if (au_is_varispeed_unit(au)) {
        if (inID == kVarispeedParam_PlaybackRate) {
            float r = inValue;
            if (r < 0.25f) r = 0.25f;
            if (r > 4.0f)  r = 4.0f;
            atomic_store_f32(&au->varispeed_rate_bits, r);
            return noErr;
        }
        if (inID == kVarispeedParam_PlaybackCents) {
            float c = inValue;
            if (c < -2400.0f) c = -2400.0f;
            if (c >  2400.0f) c =  2400.0f;
            atomic_store_f32(&au->varispeed_cents_bits, c);
            return noErr;
        }
        return kAudioUnitErr_InvalidParameter;
    }

    if (au_is_output_unit(au) && inID == kHALOutputParam_Volume) {
        if (inScope != kAudioUnitScope_Global && inScope != kAudioUnitScope_Output) {
            return kAudioUnitErr_InvalidScope;
        }
        if (inElement != 0) return kAudioUnitErr_InvalidElement;
        atomic_store_f32(&au->out_bus[0].volume_bits, inValue);
        return noErr;
    }

    au_bus_t *bus = NULL;
    if (inScope == kAudioUnitScope_Input && inElement < au->input_bus_count) bus = &au->in_bus[inElement];
    else if (inScope == kAudioUnitScope_Output && inElement < au->output_bus_count) bus = &au->out_bus[inElement];
    else return kAudioUnitErr_InvalidScope;

    switch (inID) {
        case kMultiChannelMixerParam_Volume: atomic_store_f32(&bus->volume_bits, inValue); return noErr;
        case kMultiChannelMixerParam_Enable: atomic_store_f32(&bus->enable_bits, inValue); return noErr;
        case kMultiChannelMixerParam_Pan:    atomic_store_f32(&bus->pan_bits, inValue);    return noErr;
        default: return kAudioUnitErr_InvalidParameter;
    }
}

/* ---- AudioUnitRender (STRICTLY LOCK-FREE & ALLOC-FREE) ---- */

OSStatus AudioUnitRender(AudioUnit inUnit,
                         AudioUnitRenderActionFlags *ioActionFlags,
                         const AudioTimeStamp *inTimeStamp,
                         UInt32 inOutputBusNumber,
                         UInt32 inNumberFrames,
                         AudioBufferList *ioData) {
    if (!inUnit || !ioData) return kAudioUnitErr_InvalidParameter;
    struct ComponentInstanceRecord *au = inUnit;
    if (!atomic_load_explicit(&au->initialized, memory_order_acquire)) return kAudioUnitErr_Uninitialized;
    if (inOutputBusNumber >= au->output_bus_count) return kAudioUnitErr_InvalidElement;
    if (inNumberFrames > au->max_frames) return kAudioUnitErr_TooManyFramesToProcess;

    AudioUnitRenderActionFlags local_flags = ioActionFlags ? *ioActionFlags : 0;
    au_fire_notifies(au, kAudioUnitRenderAction_PreRender, inTimeStamp, inOutputBusNumber, inNumberFrames, ioData);

    OSStatus result = noErr;

    if (au_is_output_unit(au)) {
        result = au_pull_bus(&au->in_bus[0], &local_flags, inTimeStamp, 0, inNumberFrames, ioData);
    } else if (au_is_converter_unit(au)) {
        if (!au->converter) {
            result = kAudioUnitErr_Uninitialized;
        } else {
            au_conv_ctx_t ctx = { au, inTimeStamp };
            UInt32 io_pkts = inNumberFrames;
            result = AudioConverterFillComplexBuffer(au->converter, au_conv_input_proc, &ctx,
                                                     &io_pkts, ioData, NULL);
        }
    } else if (au_is_varispeed_unit(au)) {
        const AudioStreamBasicDescription *in_fmt  = &au->in_bus[0].format;
        const AudioStreamBasicDescription *out_fmt = &au->out_bus[0].format;
        UInt32 ch = out_fmt->mChannelsPerFrame ? out_fmt->mChannelsPerFrame : 2U;
        if (ch > AU_MAX_CHANNELS) ch = AU_MAX_CHANNELS;

        float rate  = atomic_load_f32(&au->varispeed_rate_bits);
        float cents = atomic_load_f32(&au->varispeed_cents_bits);
        double eff_rate = (double)rate * pow(2.0, (double)cents / 1200.0);
        if (eff_rate < 0.25) eff_rate = 0.25;
        if (eff_rate > 4.0)  eff_rate = 4.0;
        /* src_ratio = out_frames / in_frames = (1.0 / eff_rate) * (out_sr / in_sr) */
        double src_ratio = (1.0 / eff_rate) * (out_fmt->mSampleRate / in_fmt->mSampleRate);

        if (!au->varispeed_src || !au->varispeed_fifo || !au->varispeed_pull || !au->varispeed_out) {
            result = kAudioUnitErr_Uninitialized;
        } else {
            UInt32 produced = 0;
            bool in_non_inter = (in_fmt->mFormatFlags & kAudioFormatFlagIsNonInterleaved) != 0;
            UInt32 in_ch = in_fmt->mChannelsPerFrame ? in_fmt->mChannelsPerFrame : 2U;
            UInt32 bps   = (in_fmt->mBitsPerChannel == 16) ? 2U : 4U;

            for (int iter = 0; iter < 8 && produced < inNumberFrames; iter++) {
                UInt32 want_in = (UInt32)ceil((double)(inNumberFrames - produced) / src_ratio) + 16U;
                if (au->varispeed_fifo_frames < want_in && au->varispeed_fifo_frames < au->varispeed_fifo_cap) {
                    UInt32 space = au->varispeed_fifo_cap - au->varispeed_fifo_frames;
                    UInt32 pull_n = want_in - au->varispeed_fifo_frames;
                    if (pull_n > au->varispeed_io_cap) pull_n = au->varispeed_io_cap;
                    if (pull_n > space) pull_n = space;

                    uint8_t abl_mem[sizeof(AudioBufferList) + AU_MAX_CHANNELS * sizeof(AudioBuffer)];
                    AudioBufferList *pabl = (AudioBufferList *)abl_mem;
                    if (in_non_inter) {
                        pabl->mNumberBuffers = in_ch;
                        for (UInt32 c = 0; c < in_ch; c++) {
                            pabl->mBuffers[c].mNumberChannels = 1;
                            pabl->mBuffers[c].mDataByteSize   = pull_n * bps;
                            pabl->mBuffers[c].mData           = au->varispeed_pull + (size_t)c * pull_n;
                        }
                    } else {
                        pabl->mNumberBuffers = 1;
                        pabl->mBuffers[0].mNumberChannels = in_ch;
                        pabl->mBuffers[0].mDataByteSize   = pull_n * in_ch * bps;
                        pabl->mBuffers[0].mData           = au->varispeed_pull;
                    }
                    AudioUnitRenderActionFlags pflags = 0;
                    OSStatus pst = au_pull_bus(&au->in_bus[0], &pflags, inTimeStamp, 0, pull_n, pabl);
                    if (pst != noErr) {
                        result = pst;
                        break;
                    }
                    for (UInt32 f = 0; f < pull_n; f++) {
                        for (UInt32 c = 0; c < ch; c++) {
                            au->varispeed_fifo[(size_t)(au->varispeed_fifo_frames + f) * ch + c] =
                                read_bus_sample(in_fmt, pabl, c, f);
                        }
                    }
                    au->varispeed_fifo_frames += pull_n;
                }

                if (au->varispeed_fifo_frames == 0) break;

                SRC_DATA sd;
                memset(&sd, 0, sizeof(sd));
                sd.data_in       = au->varispeed_fifo;
                sd.input_frames  = (long)au->varispeed_fifo_frames;
                sd.data_out      = au->varispeed_out;
                sd.output_frames = (long)(inNumberFrames - produced);
                sd.src_ratio     = src_ratio;
                sd.end_of_input  = 0;

                if (src_process(au->varispeed_src, &sd) != 0) break;

                UInt32 used = (UInt32)sd.input_frames_used;
                UInt32 gen  = (UInt32)sd.output_frames_gen;
                if (used > 0) {
                    if (used < au->varispeed_fifo_frames) {
                        memmove(au->varispeed_fifo,
                                au->varispeed_fifo + (size_t)used * ch,
                                (size_t)(au->varispeed_fifo_frames - used) * ch * sizeof(float));
                    }
                    au->varispeed_fifo_frames -= used;
                }
                for (UInt32 f = 0; f < gen; f++) {
                    for (UInt32 c = 0; c < ch; c++) {
                        write_bus_sample(out_fmt, ioData, c, produced + f,
                                         au->varispeed_out[(size_t)f * ch + c]);
                    }
                }
                produced += gen;
                if (gen == 0 && used == 0) break;
            }
            /* Zero any tail frames if underrun */
            for (UInt32 f = produced; f < inNumberFrames; f++) {
                for (UInt32 c = 0; c < ch; c++) {
                    write_bus_sample(out_fmt, ioData, c, f, 0.0f);
                }
            }
        }
    } else if (au_is_mixer_unit(au)) {
        const AudioStreamBasicDescription *out_fmt = &au->out_bus[0].format;
        UInt32 out_ch = out_fmt->mChannelsPerFrame ? out_fmt->mChannelsPerFrame : 2U;
        if (out_ch > AU_MAX_CHANNELS) out_ch = AU_MAX_CHANNELS;

        /* Zero output buffers */
        for (UInt32 b = 0; b < ioData->mNumberBuffers; b++) {
            if (ioData->mBuffers[b].mData && ioData->mBuffers[b].mDataByteSize > 0) {
                memset(ioData->mBuffers[b].mData, 0, ioData->mBuffers[b].mDataByteSize);
            }
        }

        if (!au->scratch || (size_t)inNumberFrames * AU_MAX_CHANNELS > au->scratch_cap_floats) {
            result = kAudioUnitErr_TooManyFramesToProcess;
        } else {
            bool any_active = false;
            Float32 master_vol = atomic_load_f32(&au->out_bus[0].volume_bits);

            for (UInt32 b = 0; b < au->input_bus_count; b++) {
                au_bus_t *bus = &au->in_bus[b];
                if (atomic_load_f32(&bus->enable_bits) < 0.5f) continue;
                if (!bus->connection.sourceAudioUnit && !bus->callback.inputProc) continue;

                const AudioStreamBasicDescription *bfmt = &bus->format;
                UInt32 bch = bfmt->mChannelsPerFrame ? bfmt->mChannelsPerFrame : 2U;
                if (bch > AU_MAX_CHANNELS) bch = AU_MAX_CHANNELS;
                bool b_non_inter = (bfmt->mFormatFlags & kAudioFormatFlagIsNonInterleaved) != 0;
                UInt32 bps = (bfmt->mBitsPerChannel == 16) ? 2U : 4U;

                memset(au->scratch, 0, (size_t)inNumberFrames * bch * sizeof(float));

                uint8_t abl_mem[sizeof(AudioBufferList) + AU_MAX_CHANNELS * sizeof(AudioBuffer)];
                AudioBufferList *bus_abl = (AudioBufferList *)abl_mem;
                if (b_non_inter) {
                    bus_abl->mNumberBuffers = bch;
                    for (UInt32 c = 0; c < bch; c++) {
                        bus_abl->mBuffers[c].mNumberChannels = 1;
                        bus_abl->mBuffers[c].mDataByteSize   = inNumberFrames * bps;
                        bus_abl->mBuffers[c].mData           = au->scratch + (size_t)c * inNumberFrames;
                    }
                } else {
                    bus_abl->mNumberBuffers = 1;
                    bus_abl->mBuffers[0].mNumberChannels = bch;
                    bus_abl->mBuffers[0].mDataByteSize   = inNumberFrames * bch * bps;
                    bus_abl->mBuffers[0].mData           = au->scratch;
                }

                AudioUnitRenderActionFlags bflags = 0;
                OSStatus st = au_pull_bus(bus, &bflags, inTimeStamp, b, inNumberFrames, bus_abl);
                if (st != noErr || (bflags & kAudioUnitRenderAction_OutputIsSilence)) continue;

                any_active = true;
                Float32 target_gain = atomic_load_f32(&bus->volume_bits) * master_vol;
                Float32 pan = atomic_load_f32(&bus->pan_bits);
                if (pan < -1.0f) pan = -1.0f;
                if (pan >  1.0f) pan =  1.0f;
                Float32 target_lg = target_gain * (pan <= 0.0f ? 1.0f : (1.0f - pan));
                Float32 target_rg = target_gain * (pan >= 0.0f ? 1.0f : (1.0f + pan));

                if (!bus->ramp_inited) {
                    bus->cur_lg = target_lg;
                    bus->cur_rg = target_rg;
                    bus->ramp_inited = true;
                }

                UInt32 ramp_len = (inNumberFrames < AU_RAMP_FRAMES) ? inNumberFrames : AU_RAMP_FRAMES;
                float dlg = (ramp_len > 0) ? ((target_lg - bus->cur_lg) / (float)ramp_len) : 0.0f;
                float drg = (ramp_len > 0) ? ((target_rg - bus->cur_rg) / (float)ramp_len) : 0.0f;
                float lg = bus->cur_lg;
                float rg = bus->cur_rg;

                for (UInt32 f = 0; f < inNumberFrames; f++) {
                    if (f < ramp_len) {
                        lg += dlg;
                        rg += drg;
                    } else {
                        lg = target_lg;
                        rg = target_rg;
                    }
                    for (UInt32 c = 0; c < out_ch; c++) {
                        float cur = read_bus_sample(out_fmt, ioData, c, f);
                        float src = read_bus_sample(bfmt, bus_abl, c, f);
                        float g   = (out_ch == 2U) ? (c == 0 ? lg : rg) : lg;
                        write_bus_sample(out_fmt, ioData, c, f, cur + src * g);
                    }
                }
                bus->cur_lg = target_lg;
                bus->cur_rg = target_rg;
            }

            if (!any_active) {
                local_flags |= kAudioUnitRenderAction_OutputIsSilence;
            }
        }
    } else {
        result = kAudioUnitErr_InvalidParameter;
    }

    if (ioActionFlags) *ioActionFlags = local_flags;
    au_fire_notifies(au, kAudioUnitRenderAction_PostRender | local_flags,
                     inTimeStamp, inOutputBusNumber, inNumberFrames, ioData);
    return result;
}

/* ---- AudioOutputUnitStart / Stop ---- */

OSStatus AudioOutputUnitStart(AudioUnit ci) {
    if (!ci || !au_is_output_unit(ci)) return kAudioUnitErr_InvalidParameter;
    struct ComponentInstanceRecord *au = ci;
    if (!atomic_load_explicit(&au->initialized, memory_order_acquire)) {
        return kAudioUnitErr_Uninitialized;
    }
    if (au_is_generic_output(au)) {
        atomic_store_explicit(&au->running, true, memory_order_release);
        return noErr;
    }

    pthread_mutex_lock(&au->lock);
    if (atomic_load_explicit(&au->running, memory_order_acquire)) {
        pthread_mutex_unlock(&au->lock);
        return noErr;
    }
    AudioDeviceID dev = au->device_id;
    pthread_mutex_unlock(&au->lock);

    AudioDeviceIOProcID proc_id = NULL;
    OSStatus st = AudioDeviceCreateIOProcID(dev, au_hal_ioproc, au, &proc_id);
    if (st != noErr) return st;

    st = AudioDeviceStart(dev, proc_id);
    if (st != noErr) {
        AudioDeviceDestroyIOProcID(dev, proc_id);
        return st;
    }

    pthread_mutex_lock(&au->lock);
    au->ioproc_id = proc_id;
    atomic_store_explicit(&au->running, true, memory_order_release);
    pthread_mutex_unlock(&au->lock);
    return noErr;
}

OSStatus AudioOutputUnitStop(AudioUnit ci) {
    if (!ci || !au_is_output_unit(ci)) return kAudioUnitErr_InvalidParameter;
    struct ComponentInstanceRecord *au = ci;
    if (au_is_generic_output(au)) {
        atomic_store_explicit(&au->running, false, memory_order_release);
        return noErr;
    }

    pthread_mutex_lock(&au->lock);
    if (!atomic_load_explicit(&au->running, memory_order_acquire)) {
        pthread_mutex_unlock(&au->lock);
        return noErr;
    }
    AudioDeviceID dev = au->device_id;
    AudioDeviceIOProcID proc_id = au->ioproc_id;
    au->ioproc_id = NULL;
    atomic_store_explicit(&au->running, false, memory_order_release);
    pthread_mutex_unlock(&au->lock);

    if (proc_id) {
        AudioDeviceStop(dev, proc_id);
        AudioDeviceDestroyIOProcID(dev, proc_id);
    }
    return noErr;
}

/* ========================================================================
 * AUGraph Implementation
 * ======================================================================== */

#define AUGRAPH_MAX_NODES 64U
#define AUGRAPH_MAX_CONNS 128U

typedef struct {
    bool                      used;
    AUNode                    id;
    AudioComponentDescription desc;
    AudioUnit                 unit;
} aug_node_t;

typedef struct {
    bool   used;
    AUNode src_node;
    UInt32 src_bus;
    AUNode dst_node;
    UInt32 dst_bus;
} aug_conn_t;

struct OpaqueAUGraph {
    pthread_mutex_t lock;
    bool            is_open;
    bool            is_initialized;
    bool            is_running;
    AUNode          next_node_id;
    aug_node_t      nodes[AUGRAPH_MAX_NODES];
    aug_conn_t      conns[AUGRAPH_MAX_CONNS];
};

static aug_node_t *aug_find_node(struct OpaqueAUGraph *g, AUNode nid) {
    for (UInt32 i = 0; i < AUGRAPH_MAX_NODES; i++) {
        if (g->nodes[i].used && g->nodes[i].id == nid) return &g->nodes[i];
    }
    return NULL;
}

OSStatus NewAUGraph(AUGraph *outGraph) {
    if (!outGraph) return kAudioUnitErr_InvalidParameter;
    struct OpaqueAUGraph *g = (struct OpaqueAUGraph *)calloc(1, sizeof(*g));
    if (!g) return kAudioUnitErr_FailedInitialization;
    pthread_mutex_init(&g->lock, NULL);
    g->next_node_id = 1;
    *outGraph = g;
    return noErr;
}

OSStatus DisposeAUGraph(AUGraph inGraph) {
    if (!inGraph) return noErr;
    AUGraphStop(inGraph);
    AUGraphUninitialize(inGraph);
    AUGraphClose(inGraph);
    pthread_mutex_destroy(&inGraph->lock);
    free(inGraph);
    return noErr;
}

OSStatus AUGraphAddNode(AUGraph inGraph,
                        const AudioComponentDescription *inDescription,
                        AUNode *outNode) {
    if (!inGraph || !inDescription || !outNode) return kAudioUnitErr_InvalidParameter;
    pthread_mutex_lock(&inGraph->lock);
    for (UInt32 i = 0; i < AUGRAPH_MAX_NODES; i++) {
        if (!inGraph->nodes[i].used) {
            inGraph->nodes[i].used = true;
            inGraph->nodes[i].id   = inGraph->next_node_id++;
            inGraph->nodes[i].desc = *inDescription;
            inGraph->nodes[i].unit = NULL;
            if (inGraph->is_open) {
                AudioComponent comp = AudioComponentFindNext(NULL, inDescription);
                if (!comp || AudioComponentInstanceNew(comp, &inGraph->nodes[i].unit) != noErr) {
                    inGraph->nodes[i].used = false;
                    pthread_mutex_unlock(&inGraph->lock);
                    return kAUGraphErr_InvalidAudioUnit;
                }
            }
            *outNode = inGraph->nodes[i].id;
            pthread_mutex_unlock(&inGraph->lock);
            return noErr;
        }
    }
    pthread_mutex_unlock(&inGraph->lock);
    return kAudioUnitErr_FailedInitialization;
}

OSStatus AUGraphRemoveNode(AUGraph inGraph, AUNode inNode) {
    if (!inGraph) return kAudioUnitErr_InvalidParameter;
    pthread_mutex_lock(&inGraph->lock);
    aug_node_t *n = aug_find_node(inGraph, inNode);
    if (!n) {
        pthread_mutex_unlock(&inGraph->lock);
        return kAUGraphErr_NodeNotFound;
    }
    for (UInt32 i = 0; i < AUGRAPH_MAX_CONNS; i++) {
        if (inGraph->conns[i].used &&
            (inGraph->conns[i].src_node == inNode || inGraph->conns[i].dst_node == inNode)) {
            inGraph->conns[i].used = false;
        }
    }
    if (n->unit) {
        AudioComponentInstanceDispose(n->unit);
        n->unit = NULL;
    }
    n->used = false;
    pthread_mutex_unlock(&inGraph->lock);
    return noErr;
}

OSStatus AUGraphGetNodeCount(AUGraph inGraph, UInt32 *outNumberOfNodes) {
    if (!inGraph || !outNumberOfNodes) return kAudioUnitErr_InvalidParameter;
    pthread_mutex_lock(&inGraph->lock);
    UInt32 cnt = 0;
    for (UInt32 i = 0; i < AUGRAPH_MAX_NODES; i++) {
        if (inGraph->nodes[i].used) cnt++;
    }
    *outNumberOfNodes = cnt;
    pthread_mutex_unlock(&inGraph->lock);
    return noErr;
}

OSStatus AUGraphGetIndNode(AUGraph inGraph, UInt32 inIndex, AUNode *outNode) {
    if (!inGraph || !outNode) return kAudioUnitErr_InvalidParameter;
    pthread_mutex_lock(&inGraph->lock);
    UInt32 seen = 0;
    for (UInt32 i = 0; i < AUGRAPH_MAX_NODES; i++) {
        if (inGraph->nodes[i].used) {
            if (seen == inIndex) {
                *outNode = inGraph->nodes[i].id;
                pthread_mutex_unlock(&inGraph->lock);
                return noErr;
            }
            seen++;
        }
    }
    pthread_mutex_unlock(&inGraph->lock);
    return kAUGraphErr_NodeNotFound;
}

OSStatus AUGraphNodeInfo(AUGraph inGraph,
                         AUNode inNode,
                         AudioComponentDescription *outDescription,
                         AudioUnit *outAudioUnit) {
    if (!inGraph) return kAudioUnitErr_InvalidParameter;
    pthread_mutex_lock(&inGraph->lock);
    aug_node_t *n = aug_find_node(inGraph, inNode);
    if (!n) {
        pthread_mutex_unlock(&inGraph->lock);
        return kAUGraphErr_NodeNotFound;
    }
    if (outDescription) *outDescription = n->desc;
    if (outAudioUnit)   *outAudioUnit   = n->unit;
    pthread_mutex_unlock(&inGraph->lock);
    return noErr;
}

OSStatus AUGraphConnectNodeInput(AUGraph inGraph,
                                 AUNode inSourceNode,
                                 UInt32 inSourceOutputNumber,
                                 AUNode inDestNode,
                                 UInt32 inDestInputNumber) {
    if (!inGraph) return kAudioUnitErr_InvalidParameter;
    pthread_mutex_lock(&inGraph->lock);
    aug_node_t *sn = aug_find_node(inGraph, inSourceNode);
    aug_node_t *dn = aug_find_node(inGraph, inDestNode);
    if (!sn || !dn) {
        pthread_mutex_unlock(&inGraph->lock);
        return kAUGraphErr_NodeNotFound;
    }
    /* Replace existing connection to same dest+bus if present */
    for (UInt32 i = 0; i < AUGRAPH_MAX_CONNS; i++) {
        if (inGraph->conns[i].used &&
            inGraph->conns[i].dst_node == inDestNode &&
            inGraph->conns[i].dst_bus == inDestInputNumber) {
            inGraph->conns[i].src_node = inSourceNode;
            inGraph->conns[i].src_bus  = inSourceOutputNumber;
            if (inGraph->is_open && sn->unit && dn->unit) {
                AudioUnitConnection c = { sn->unit, inSourceOutputNumber, inDestInputNumber };
                AudioUnitSetProperty(dn->unit, kAudioUnitProperty_MakeConnection,
                                     kAudioUnitScope_Input, inDestInputNumber, &c, sizeof(c));
            }
            pthread_mutex_unlock(&inGraph->lock);
            return noErr;
        }
    }
    for (UInt32 i = 0; i < AUGRAPH_MAX_CONNS; i++) {
        if (!inGraph->conns[i].used) {
            inGraph->conns[i].used     = true;
            inGraph->conns[i].src_node = inSourceNode;
            inGraph->conns[i].src_bus  = inSourceOutputNumber;
            inGraph->conns[i].dst_node = inDestNode;
            inGraph->conns[i].dst_bus  = inDestInputNumber;
            if (inGraph->is_open && sn->unit && dn->unit) {
                AudioUnitConnection c = { sn->unit, inSourceOutputNumber, inDestInputNumber };
                AudioUnitSetProperty(dn->unit, kAudioUnitProperty_MakeConnection,
                                     kAudioUnitScope_Input, inDestInputNumber, &c, sizeof(c));
            }
            pthread_mutex_unlock(&inGraph->lock);
            return noErr;
        }
    }
    pthread_mutex_unlock(&inGraph->lock);
    return kAUGraphErr_InvalidConnection;
}

OSStatus AUGraphDisconnectNodeInput(AUGraph inGraph, AUNode inDestNode, UInt32 inDestInputNumber) {
    if (!inGraph) return kAudioUnitErr_InvalidParameter;
    pthread_mutex_lock(&inGraph->lock);
    aug_node_t *dn = aug_find_node(inGraph, inDestNode);
    for (UInt32 i = 0; i < AUGRAPH_MAX_CONNS; i++) {
        if (inGraph->conns[i].used &&
            inGraph->conns[i].dst_node == inDestNode &&
            inGraph->conns[i].dst_bus == inDestInputNumber) {
            inGraph->conns[i].used = false;
            if (dn && dn->unit) {
                AudioUnitConnection c = { NULL, 0, inDestInputNumber };
                AudioUnitSetProperty(dn->unit, kAudioUnitProperty_MakeConnection,
                                     kAudioUnitScope_Input, inDestInputNumber, &c, sizeof(c));
            }
        }
    }
    pthread_mutex_unlock(&inGraph->lock);
    return noErr;
}

OSStatus AUGraphClearConnections(AUGraph inGraph) {
    if (!inGraph) return kAudioUnitErr_InvalidParameter;
    pthread_mutex_lock(&inGraph->lock);
    for (UInt32 i = 0; i < AUGRAPH_MAX_CONNS; i++) {
        if (inGraph->conns[i].used) {
            aug_node_t *dn = aug_find_node(inGraph, inGraph->conns[i].dst_node);
            if (dn && dn->unit) {
                AudioUnitConnection c = { NULL, 0, inGraph->conns[i].dst_bus };
                AudioUnitSetProperty(dn->unit, kAudioUnitProperty_MakeConnection,
                                     kAudioUnitScope_Input, inGraph->conns[i].dst_bus, &c, sizeof(c));
            }
            inGraph->conns[i].used = false;
        }
    }
    pthread_mutex_unlock(&inGraph->lock);
    return noErr;
}

OSStatus AUGraphSetNodeInputCallback(AUGraph inGraph,
                                     AUNode inDestNode,
                                     UInt32 inDestInputNumber,
                                     const AURenderCallbackStruct *inInputCallback) {
    if (!inGraph) return kAudioUnitErr_InvalidParameter;
    pthread_mutex_lock(&inGraph->lock);
    aug_node_t *dn = aug_find_node(inGraph, inDestNode);
    if (!dn) {
        pthread_mutex_unlock(&inGraph->lock);
        return kAUGraphErr_NodeNotFound;
    }
    AudioUnit unit = dn->unit;
    pthread_mutex_unlock(&inGraph->lock);
    if (!unit) return kAUGraphErr_InvalidAudioUnit;
    return AudioUnitSetProperty(unit, kAudioUnitProperty_SetRenderCallback,
                                kAudioUnitScope_Input, inDestInputNumber,
                                inInputCallback, inInputCallback ? sizeof(*inInputCallback) : 0);
}

OSStatus AUGraphOpen(AUGraph inGraph) {
    if (!inGraph) return kAudioUnitErr_InvalidParameter;
    pthread_mutex_lock(&inGraph->lock);
    if (inGraph->is_open) {
        pthread_mutex_unlock(&inGraph->lock);
        return noErr;
    }
    for (UInt32 i = 0; i < AUGRAPH_MAX_NODES; i++) {
        if (!inGraph->nodes[i].used) continue;
        if (!inGraph->nodes[i].unit) {
            AudioComponent comp = AudioComponentFindNext(NULL, &inGraph->nodes[i].desc);
            if (!comp || AudioComponentInstanceNew(comp, &inGraph->nodes[i].unit) != noErr) {
                pthread_mutex_unlock(&inGraph->lock);
                return kAUGraphErr_InvalidAudioUnit;
            }
        }
    }
    inGraph->is_open = true;
    pthread_mutex_unlock(&inGraph->lock);
    return noErr;
}

OSStatus AUGraphClose(AUGraph inGraph) {
    if (!inGraph) return kAudioUnitErr_InvalidParameter;
    pthread_mutex_lock(&inGraph->lock);
    for (UInt32 i = 0; i < AUGRAPH_MAX_NODES; i++) {
        if (inGraph->nodes[i].used && inGraph->nodes[i].unit) {
            AudioComponentInstanceDispose(inGraph->nodes[i].unit);
            inGraph->nodes[i].unit = NULL;
        }
    }
    inGraph->is_open        = false;
    inGraph->is_initialized = false;
    inGraph->is_running     = false;
    pthread_mutex_unlock(&inGraph->lock);
    return noErr;
}

OSStatus AUGraphInitialize(AUGraph inGraph) {
    if (!inGraph) return kAudioUnitErr_InvalidParameter;
    if (!inGraph->is_open) {
        OSStatus ost = AUGraphOpen(inGraph);
        if (ost != noErr) return ost;
    }
    pthread_mutex_lock(&inGraph->lock);

    /* Apply all connections */
    for (UInt32 i = 0; i < AUGRAPH_MAX_CONNS; i++) {
        if (!inGraph->conns[i].used) continue;
        aug_node_t *sn = aug_find_node(inGraph, inGraph->conns[i].src_node);
        aug_node_t *dn = aug_find_node(inGraph, inGraph->conns[i].dst_node);
        if (sn && dn && sn->unit && dn->unit) {
            AudioUnitConnection c = { sn->unit, inGraph->conns[i].src_bus, inGraph->conns[i].dst_bus };
            AudioUnitSetProperty(dn->unit, kAudioUnitProperty_MakeConnection,
                                 kAudioUnitScope_Input, inGraph->conns[i].dst_bus, &c, sizeof(c));
        }
    }

    /* Initialize all units */
    for (UInt32 i = 0; i < AUGRAPH_MAX_NODES; i++) {
        if (!inGraph->nodes[i].used || !inGraph->nodes[i].unit) continue;
        OSStatus st = AudioUnitInitialize(inGraph->nodes[i].unit);
        if (st != noErr) {
            pthread_mutex_unlock(&inGraph->lock);
            return st;
        }
    }
    inGraph->is_initialized = true;
    pthread_mutex_unlock(&inGraph->lock);
    return noErr;
}

OSStatus AUGraphUninitialize(AUGraph inGraph) {
    if (!inGraph) return kAudioUnitErr_InvalidParameter;
    pthread_mutex_lock(&inGraph->lock);
    for (UInt32 i = 0; i < AUGRAPH_MAX_NODES; i++) {
        if (inGraph->nodes[i].used && inGraph->nodes[i].unit) {
            AudioUnitUninitialize(inGraph->nodes[i].unit);
        }
    }
    inGraph->is_initialized = false;
    pthread_mutex_unlock(&inGraph->lock);
    return noErr;
}

OSStatus AUGraphStart(AUGraph inGraph) {
    if (!inGraph) return kAudioUnitErr_InvalidParameter;
    pthread_mutex_lock(&inGraph->lock);
    if (!inGraph->is_initialized) {
        pthread_mutex_unlock(&inGraph->lock);
        return kAudioUnitErr_Uninitialized;
    }
    if (inGraph->is_running) {
        pthread_mutex_unlock(&inGraph->lock);
        return noErr;
    }
    OSStatus st = noErr;
    for (UInt32 i = 0; i < AUGRAPH_MAX_NODES; i++) {
        if (!inGraph->nodes[i].used || !inGraph->nodes[i].unit) continue;
        if (inGraph->nodes[i].desc.componentType == kAudioUnitType_Output) {
            st = AudioOutputUnitStart(inGraph->nodes[i].unit);
            if (st != noErr) break;
        }
    }
    if (st == noErr) inGraph->is_running = true;
    pthread_mutex_unlock(&inGraph->lock);
    return st;
}

OSStatus AUGraphStop(AUGraph inGraph) {
    if (!inGraph) return kAudioUnitErr_InvalidParameter;
    pthread_mutex_lock(&inGraph->lock);
    if (!inGraph->is_running) {
        pthread_mutex_unlock(&inGraph->lock);
        return noErr;
    }
    for (UInt32 i = 0; i < AUGRAPH_MAX_NODES; i++) {
        if (!inGraph->nodes[i].used || !inGraph->nodes[i].unit) continue;
        if (inGraph->nodes[i].desc.componentType == kAudioUnitType_Output) {
            AudioOutputUnitStop(inGraph->nodes[i].unit);
        }
    }
    inGraph->is_running = false;
    pthread_mutex_unlock(&inGraph->lock);
    return noErr;
}

OSStatus AUGraphIsOpen(AUGraph inGraph, Boolean *outIsOpen) {
    if (!inGraph || !outIsOpen) return kAudioUnitErr_InvalidParameter;
    *outIsOpen = inGraph->is_open ? 1 : 0;
    return noErr;
}

OSStatus AUGraphIsInitialized(AUGraph inGraph, Boolean *outIsInitialized) {
    if (!inGraph || !outIsInitialized) return kAudioUnitErr_InvalidParameter;
    *outIsInitialized = inGraph->is_initialized ? 1 : 0;
    return noErr;
}

OSStatus AUGraphIsRunning(AUGraph inGraph, Boolean *outIsRunning) {
    if (!inGraph || !outIsRunning) return kAudioUnitErr_InvalidParameter;
    *outIsRunning = inGraph->is_running ? 1 : 0;
    return noErr;
}

OSStatus AUGraphUpdate(AUGraph inGraph, Boolean *outIsUpdated) {
    if (!inGraph) return kAudioUnitErr_InvalidParameter;
    if (outIsUpdated) *outIsUpdated = 1;
    return noErr;
}

/* ========================================================================
 * MusicDevice API (SDK: AudioToolbox/MusicDevice.h)
 * ======================================================================== */

OSStatus MusicDeviceMIDIEvent(MusicDeviceComponent inUnit,
                              UInt32 inStatus,
                              UInt32 inData1,
                              UInt32 inData2,
                              UInt32 inOffsetSampleFrame) {
    (void)inStatus;
    (void)inData1;
    (void)inData2;
    (void)inOffsetSampleFrame;
    if (!inUnit) return kAudio_ParamError;
    return noErr;
}
