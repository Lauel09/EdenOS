/* SPDX-License-Identifier: MPL-2.0 */
/*
 * AudioUnit.c -- Clean-room AudioComponent registry and AudioUnit engine:
 *   - kAudioUnitSubType_HALOutput ('ahal') / DefaultOutput ('def ') / SystemOutput ('sys ')
 *     wired to CoreAudio.framework IOProc (+ EDEN_AUDIO_WAV_OUT).
 *   - kAudioUnitSubType_MultiChannelMixer ('mcmx') with per-bus callbacks,
 *     AudioUnitConnection pull graphs, volume, enable, and stereo pan.
 */

#include "AudioToolbox.h"

#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#define AU_MAX_BUSES    32U
#define AU_MAX_CHANNELS 8U
#define AU_DEFAULT_MAX_FRAMES 4096U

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
        { kAudioUnitType_Mixer, kAudioUnitSubType_MultiChannelMixer, kAudioUnitManufacturer_Apple, 0, 0 },
        "Apple: AUMultiChannelMixer",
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

/* ---- AudioUnit Instance State ---- */

typedef struct {
    AudioStreamBasicDescription format;
    AURenderCallbackStruct      callback;
    AudioUnitConnection         connection;
    Float32                     volume;
    Float32                     enable;
    Float32                     pan;
} au_bus_t;

struct ComponentInstanceRecord {
    AudioComponent              comp;
    pthread_mutex_t             lock;
    bool                        initialized;
    bool                        running;
    UInt32                      max_frames;

    /* Output unit CoreAudio HAL wiring */
    AudioDeviceID               device_id;
    AudioDeviceIOProcID         ioproc_id;
    UInt32                      enable_io_input;
    UInt32                      enable_io_output;

    /* Buses */
    UInt32                      input_bus_count;
    UInt32                      output_bus_count;
    au_bus_t                    in_bus[AU_MAX_BUSES];
    au_bus_t                    out_bus[2];

    /* Scratch buffer for HAL IOProc & mixer pulls */
    float                      *scratch;
    UInt32                      scratch_cap_floats;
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

static bool au_is_output_unit(const struct ComponentInstanceRecord *au) {
    return au->comp->desc.componentType == kAudioUnitType_Output;
}

static bool au_is_mixer_unit(const struct ComponentInstanceRecord *au) {
    return au->comp->desc.componentType == kAudioUnitType_Mixer &&
           au->comp->desc.componentSubType == kAudioUnitSubType_MultiChannelMixer;
}

static bool au_ensure_scratch(struct ComponentInstanceRecord *au, UInt32 nfloats) {
    if (nfloats <= au->scratch_cap_floats) return true;
    float *nb = (float *)realloc(au->scratch, (size_t)nfloats * sizeof(float));
    if (!nb) return false;
    au->scratch = nb;
    au->scratch_cap_floats = nfloats;
    return true;
}

/* Pull from a single bus (connection or render callback) into abl */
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

/* ---- CoreAudio HAL IOProc bridge for Output AudioUnits ---- */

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

    AudioBuffer *hal_buf = &outOutputData->mBuffers[0];
    if (!hal_buf->mData || hal_buf->mDataByteSize == 0 || hal_buf->mNumberChannels == 0) return noErr;

    UInt32 hal_ch = hal_buf->mNumberChannels;
    UInt32 nframes = hal_buf->mDataByteSize / (hal_ch * sizeof(Float32));
    if (nframes == 0) return noErr;

    const AudioStreamBasicDescription *in_fmt = &au->in_bus[0].format;
    UInt32 au_ch = in_fmt->mChannelsPerFrame ? in_fmt->mChannelsPerFrame : 2U;
    if (au_ch > AU_MAX_CHANNELS) au_ch = AU_MAX_CHANNELS;

    if (!au_ensure_scratch(au, nframes * au_ch)) return noErr;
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

    OSStatus st = au_pull_bus(&au->in_bus[0], &flags, &ts, 0, nframes, abl);
    Float32 *dst = (Float32 *)hal_buf->mData;
    if (st != noErr || (flags & kAudioUnitRenderAction_OutputIsSilence)) {
        memset(dst, 0, hal_buf->mDataByteSize);
        return noErr;
    }

    for (UInt32 f = 0; f < nframes; f++) {
        for (UInt32 c = 0; c < hal_ch; c++) {
            dst[f * hal_ch + c] = read_bus_sample(in_fmt, abl, c, f);
        }
    }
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
    au->max_frames = AU_DEFAULT_MAX_FRAMES;

    Float64 rate = 48000.0;
    if (au_is_output_unit(au)) {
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
        au->in_bus[i].volume = 1.0f;
        au->in_bus[i].enable = 1.0f;
        au->in_bus[i].pan    = 0.0f;
    }
    for (UInt32 i = 0; i < 2; i++) {
        au->out_bus[i].format = canon;
        au->out_bus[i].volume = 1.0f;
        au->out_bus[i].enable = 1.0f;
        au->out_bus[i].pan    = 0.0f;
    }

    *outInstance = au;
    return noErr;
}

OSStatus AudioComponentInstanceDispose(AudioComponentInstance inInstance) {
    if (!inInstance) return noErr;
    struct ComponentInstanceRecord *au = inInstance;
    if (au->running) AudioOutputUnitStop(au);
    AudioUnitUninitialize(au);
    free(au->scratch);
    pthread_mutex_destroy(&au->lock);
    free(au);
    return noErr;
}

AudioComponent AudioComponentInstanceGetComponent(AudioComponentInstance inInstance) {
    return inInstance ? inInstance->comp : NULL;
}

/* ---- AudioUnit Lifecycle & Properties ---- */

OSStatus AudioUnitInitialize(AudioUnit inUnit) {
    if (!inUnit) return kAudioUnitErr_InvalidParameter;
    pthread_mutex_lock(&inUnit->lock);
    inUnit->initialized = true;
    pthread_mutex_unlock(&inUnit->lock);
    return noErr;
}

OSStatus AudioUnitUninitialize(AudioUnit inUnit) {
    if (!inUnit) return kAudioUnitErr_InvalidParameter;
    pthread_mutex_lock(&inUnit->lock);
    inUnit->initialized = false;
    pthread_mutex_unlock(&inUnit->lock);
    return noErr;
}

OSStatus AudioUnitReset(AudioUnit inUnit, AudioUnitScope inScope, AudioUnitElement inElement) {
    (void)inScope;
    (void)inElement;
    if (!inUnit) return kAudioUnitErr_InvalidParameter;
    return noErr;
}

OSStatus AudioUnitGetPropertyInfo(AudioUnit inUnit,
                                  AudioUnitPropertyID inID,
                                  AudioUnitScope inScope,
                                  AudioUnitElement inElement,
                                  UInt32 *outDataSize,
                                  Boolean *outWritable) {
    (void)inScope;
    (void)inElement;
    if (!inUnit) return kAudioUnitErr_InvalidParameter;
    UInt32 sz = 0;
    Boolean wr = 0;

    switch (inID) {
        case kAudioUnitProperty_StreamFormat:
            sz = sizeof(AudioStreamBasicDescription); wr = 1; break;
        case kAudioUnitProperty_SampleRate:
            sz = sizeof(Float64); wr = 1; break;
        case kAudioUnitProperty_ElementCount:
            sz = sizeof(UInt32); wr = au_is_mixer_unit(inUnit) ? 1 : 0; break;
        case kAudioUnitProperty_MaximumFramesPerSlice:
            sz = sizeof(UInt32); wr = 1; break;
        case kAudioUnitProperty_SetRenderCallback:
            sz = sizeof(AURenderCallbackStruct); wr = 1; break;
        case kAudioUnitProperty_MakeConnection:
            sz = sizeof(AudioUnitConnection); wr = 1; break;
        case kAudioOutputUnitProperty_CurrentDevice:
            if (!au_is_output_unit(inUnit)) return kAudioUnitErr_InvalidProperty;
            sz = sizeof(AudioDeviceID); wr = 1; break;
        case kAudioOutputUnitProperty_EnableIO:
        case kAudioOutputUnitProperty_HasIO:
            if (!au_is_output_unit(inUnit)) return kAudioUnitErr_InvalidProperty;
            sz = sizeof(UInt32); wr = (inID == kAudioOutputUnitProperty_EnableIO) ? 1 : 0; break;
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
        case kAudioUnitProperty_MaximumFramesPerSlice:
            if (*ioDataSize < sizeof(UInt32)) { st = kAudioUnitErr_InvalidPropertyValue; break; }
            *(UInt32 *)outData = au->max_frames;
            *ioDataSize = sizeof(UInt32);
            break;
        case kAudioOutputUnitProperty_CurrentDevice:
            if (!au_is_output_unit(au)) { st = kAudioUnitErr_InvalidProperty; break; }
            if (*ioDataSize < sizeof(AudioDeviceID)) { st = kAudioUnitErr_InvalidPropertyValue; break; }
            *(AudioDeviceID *)outData = au->device_id;
            *ioDataSize = sizeof(AudioDeviceID);
            break;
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
                au->in_bus[inElement].format = *asbd;
            } else if (inScope == kAudioUnitScope_Output) {
                if (inElement >= au->output_bus_count) { st = kAudioUnitErr_InvalidElement; break; }
                au->out_bus[inElement].format = *asbd;
            } else {
                st = kAudioUnitErr_InvalidScope;
            }
            break;
        }
        case kAudioUnitProperty_SampleRate: {
            if (!inData || inDataSize < sizeof(Float64)) { st = kAudioUnitErr_InvalidPropertyValue; break; }
            Float64 sr = *(const Float64 *)inData;
            if (inScope == kAudioUnitScope_Input && inElement < au->input_bus_count) {
                au->in_bus[inElement].format.mSampleRate = sr;
            } else {
                au->out_bus[0].format.mSampleRate = sr;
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
        case kAudioUnitProperty_MaximumFramesPerSlice:
            if (!inData || inDataSize < sizeof(UInt32)) { st = kAudioUnitErr_InvalidPropertyValue; break; }
            au->max_frames = *(const UInt32 *)inData;
            break;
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
        case kAudioOutputUnitProperty_EnableIO:
            if (!au_is_output_unit(au)) { st = kAudioUnitErr_InvalidProperty; break; }
            if (!inData || inDataSize < sizeof(UInt32)) { st = kAudioUnitErr_InvalidPropertyValue; break; }
            if (inScope == kAudioUnitScope_Input) au->enable_io_input = *(const UInt32 *)inData;
            else au->enable_io_output = *(const UInt32 *)inData;
            break;
        default:
            st = kAudioUnitErr_InvalidProperty;
            break;
    }

    pthread_mutex_unlock(&au->lock);
    return st;
}

/* ---- Parameters (MultiChannelMixer Volume / Enable / Pan) ---- */

OSStatus AudioUnitGetParameter(AudioUnit inUnit,
                               AudioUnitParameterID inID,
                               AudioUnitScope inScope,
                               AudioUnitElement inElement,
                               AudioUnitParameterValue *outValue) {
    if (!inUnit || !outValue) return kAudioUnitErr_InvalidParameter;
    struct ComponentInstanceRecord *au = inUnit;
    au_bus_t *bus = NULL;
    if (inScope == kAudioUnitScope_Input && inElement < au->input_bus_count) bus = &au->in_bus[inElement];
    else if (inScope == kAudioUnitScope_Output && inElement < au->output_bus_count) bus = &au->out_bus[inElement];
    else return kAudioUnitErr_InvalidScope;

    switch (inID) {
        case kMultiChannelMixerParam_Volume: *outValue = bus->volume; return noErr;
        case kMultiChannelMixerParam_Enable: *outValue = bus->enable; return noErr;
        case kMultiChannelMixerParam_Pan:    *outValue = bus->pan;    return noErr;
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
    au_bus_t *bus = NULL;
    if (inScope == kAudioUnitScope_Input && inElement < au->input_bus_count) bus = &au->in_bus[inElement];
    else if (inScope == kAudioUnitScope_Output && inElement < au->output_bus_count) bus = &au->out_bus[inElement];
    else return kAudioUnitErr_InvalidScope;

    switch (inID) {
        case kMultiChannelMixerParam_Volume: bus->volume = inValue; return noErr;
        case kMultiChannelMixerParam_Enable: bus->enable = inValue; return noErr;
        case kMultiChannelMixerParam_Pan:    bus->pan    = inValue; return noErr;
        default: return kAudioUnitErr_InvalidParameter;
    }
}

/* ---- AudioUnitRender ---- */

OSStatus AudioUnitRender(AudioUnit inUnit,
                         AudioUnitRenderActionFlags *ioActionFlags,
                         const AudioTimeStamp *inTimeStamp,
                         UInt32 inOutputBusNumber,
                         UInt32 inNumberFrames,
                         AudioBufferList *ioData) {
    if (!inUnit || !ioData) return kAudioUnitErr_InvalidParameter;
    struct ComponentInstanceRecord *au = inUnit;
    if (!au->initialized) return kAudioUnitErr_Uninitialized;
    if (inOutputBusNumber >= au->output_bus_count) return kAudioUnitErr_InvalidElement;
    if (inNumberFrames > au->max_frames) return kAudioUnitErr_TooManyFramesToProcess;

    AudioUnitRenderActionFlags local_flags = ioActionFlags ? *ioActionFlags : 0;

    if (au_is_output_unit(au)) {
        OSStatus st = au_pull_bus(&au->in_bus[0], &local_flags, inTimeStamp, 0, inNumberFrames, ioData);
        if (ioActionFlags) *ioActionFlags = local_flags;
        return st;
    }

    if (au_is_mixer_unit(au)) {
        const AudioStreamBasicDescription *out_fmt = &au->out_bus[0].format;
        UInt32 out_ch = out_fmt->mChannelsPerFrame ? out_fmt->mChannelsPerFrame : 2U;
        if (out_ch > AU_MAX_CHANNELS) out_ch = AU_MAX_CHANNELS;

        /* Zero output buffers */
        for (UInt32 b = 0; b < ioData->mNumberBuffers; b++) {
            if (ioData->mBuffers[b].mData && ioData->mBuffers[b].mDataByteSize > 0) {
                memset(ioData->mBuffers[b].mData, 0, ioData->mBuffers[b].mDataByteSize);
            }
        }

        if (!au_ensure_scratch(au, inNumberFrames * AU_MAX_CHANNELS)) {
            return kAudioUnitErr_FailedInitialization;
        }

        bool any_active = false;
        Float32 master_vol = au->out_bus[0].volume;

        for (UInt32 b = 0; b < au->input_bus_count; b++) {
            const au_bus_t *bus = &au->in_bus[b];
            if (bus->enable < 0.5f) continue;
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
            Float32 gain = bus->volume * master_vol;
            Float32 pan  = bus->pan;
            if (pan < -1.0f) pan = -1.0f;
            if (pan >  1.0f) pan =  1.0f;
            Float32 lg = gain * (pan <= 0.0f ? 1.0f : (1.0f - pan));
            Float32 rg = gain * (pan >= 0.0f ? 1.0f : (1.0f + pan));

            for (UInt32 f = 0; f < inNumberFrames; f++) {
                for (UInt32 c = 0; c < out_ch; c++) {
                    float cur = read_bus_sample(out_fmt, ioData, c, f);
                    float src = read_bus_sample(bfmt, bus_abl, c, f);
                    float g   = (out_ch == 2U) ? (c == 0 ? lg : rg) : gain;
                    write_bus_sample(out_fmt, ioData, c, f, cur + src * g);
                }
            }
        }

        if (!any_active && ioActionFlags) {
            *ioActionFlags |= kAudioUnitRenderAction_OutputIsSilence;
        }
        return noErr;
    }

    return kAudioUnitErr_InvalidParameter;
}

/* ---- AudioOutputUnitStart / Stop ---- */

OSStatus AudioOutputUnitStart(AudioUnit ci) {
    if (!ci || !au_is_output_unit(ci)) return kAudioUnitErr_InvalidParameter;
    struct ComponentInstanceRecord *au = ci;
    if (!au->initialized) return kAudioUnitErr_Uninitialized;

    pthread_mutex_lock(&au->lock);
    if (au->running) {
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
    au->running   = true;
    pthread_mutex_unlock(&au->lock);
    return noErr;
}

OSStatus AudioOutputUnitStop(AudioUnit ci) {
    if (!ci || !au_is_output_unit(ci)) return kAudioUnitErr_InvalidParameter;
    struct ComponentInstanceRecord *au = ci;

    pthread_mutex_lock(&au->lock);
    if (!au->running) {
        pthread_mutex_unlock(&au->lock);
        return noErr;
    }
    AudioDeviceID dev = au->device_id;
    AudioDeviceIOProcID proc_id = au->ioproc_id;
    au->ioproc_id = NULL;
    au->running   = false;
    pthread_mutex_unlock(&au->lock);

    if (proc_id) {
        AudioDeviceStop(dev, proc_id);
        AudioDeviceDestroyIOProcID(dev, proc_id);
    }
    return noErr;
}
