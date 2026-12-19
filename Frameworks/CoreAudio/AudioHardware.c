/* SPDX-License-Identifier: MPL-2.0 */
/*
 * AudioHardware.c -- Clean-room CoreAudio HAL object graph, property
 * dispatch, listener registry, legacy shims, and Mach HostTime conversion.
 *
 * HAL object hierarchy:
 *   1 = kAudioObjectSystemObject (class 'asys')
 *   2 = Default Output Device    (class 'adev', stereo 48kHz Float32)
 *   3 = Output Stream            (class 'astr', direction=0)
 *   4 = Default Input Device     (class 'adev', silent stereo 48kHz Float32)
 *   5 = Input Stream             (class 'astr', direction=1)
 */

#include "CoreAudio.h"
#include "IOAudioTypes.h"

#include <fcntl.h>
#include <mach/mach_time.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

static bool ca_hal_probe_hw(eden_audio_info_t *out) {
    int fd = open(EDEN_AUDIO_DEV_PATH, O_RDONLY);
    if (fd < 0) return false;
    memset(out, 0, sizeof(*out));
    int rc = ioctl(fd, EDEN_AUDIO_IOC_GET_INFO, out);
    close(fd);
    return (rc == 0 && out->name[0] != '\0');
}

/* ---- os_workgroup declarations (libdispatch, arch-neutral) ---- */

typedef struct os_workgroup_s *ca_workgroup_t;
typedef struct os_workgroup_attr_opaque_s *ca_workgroup_attr_t;

extern ca_workgroup_t os_workgroup_interval_create(const char *name, ca_workgroup_attr_t attr)
    __attribute__((weak_import));
extern void *os_retain(void *object) __attribute__((weak_import));

/* ---- Shared internal state (also used by HALEngine.c) ---- */

#define CA_DEV_OUTPUT_ID     ((AudioDeviceID)2)
#define CA_STREAM_OUTPUT_ID  ((AudioStreamID)3)
#define CA_DEV_INPUT_ID      ((AudioDeviceID)4)
#define CA_STREAM_INPUT_ID   ((AudioStreamID)5)

#define CA_MIN_BUFFER_FRAMES 16U
#define CA_MAX_BUFFER_FRAMES 4096U
#define CA_DEFAULT_FRAMES    512U
#define CA_SAFETY_OFFSET     64U
#define CA_MAX_LISTENERS     64

typedef struct {
    AudioObjectID                   obj_id;
    AudioObjectPropertyAddress      addr;
    AudioObjectPropertyListenerProc proc;
    void                           *client_data;
    bool                            in_use;
} ca_listener_t;

#define CA_MIXER_MAGIC       0x45444D58U /* 'EDMX' */
#define CA_MIXER_VERSION     1U
#define CA_MIXER_SHM_PATH    "/var/run/eden_audio_mixer.bin"
#define CA_MIXER_SHM_FALLBACK "/tmp/eden_audio_mixer.bin"
#define CA_VOLUME_MIN_DB     (-96.0f)
#define CA_VOLUME_MAX_DB     (0.0f)

typedef struct {
    uint32_t         magic;
    uint32_t         version;
    _Atomic uint32_t generation;
    _Atomic uint32_t mute;        /* 0 or 1 */
    _Atomic uint32_t volume_bits; /* Float32 bit pattern in [0.0f..1.0f] */
    uint32_t         reserved[3];
} ca_mixer_shm_t;

typedef struct {
    pthread_mutex_t lock;
    Float64         sample_rate;
    UInt32          buffer_frames;
    UInt32          is_running;
    ca_workgroup_t  workgroup;
    ca_listener_t   listeners[CA_MAX_LISTENERS];
    bool            watcher_started;
    uint32_t        last_seen_gen;
    uint32_t        last_seen_vol_bits;
    uint32_t        last_seen_mute;
} ca_hal_state_t;

ca_hal_state_t g_ca_hal = {
    .lock          = PTHREAD_MUTEX_INITIALIZER,
    .sample_rate   = 48000.0,
    .buffer_frames = CA_DEFAULT_FRAMES,
    .is_running    = 0,
    .workgroup     = NULL,
};

static ca_mixer_shm_t  g_local_mixer_fallback;
static ca_mixer_shm_t *g_mixer_shm = NULL;
static pthread_once_t  g_mixer_once = PTHREAD_ONCE_INIT;

static uint32_t ca_float_to_bits(float f) {
    uint32_t b = 0;
    memcpy(&b, &f, sizeof(b));
    return b;
}

static float ca_bits_to_float(uint32_t b) {
    float f = 1.0f;
    memcpy(&f, &b, sizeof(f));
    return f;
}

static float ca_clamp_scalar(float s) {
    if (isnan(s) || s < 0.0f) return 0.0f;
    if (s > 1.0f) return 1.0f;
    return s;
}

static float ca_scalar_to_db(float s) {
    s = ca_clamp_scalar(s);
    if (s <= 1.5848932e-5f) return CA_VOLUME_MIN_DB; /* 10^(-96/20) */
    float db = 20.0f * log10f(s);
    if (db < CA_VOLUME_MIN_DB) db = CA_VOLUME_MIN_DB;
    if (db > CA_VOLUME_MAX_DB) db = CA_VOLUME_MAX_DB;
    return db;
}

static float ca_db_to_scalar(float db) {
    if (isnan(db) || db <= CA_VOLUME_MIN_DB) return 0.0f;
    if (db >= CA_VOLUME_MAX_DB) return 1.0f;
    return ca_clamp_scalar(powf(10.0f, db / 20.0f));
}

static void ca_mixer_init(void) {
    const char *env_path = getenv("EDEN_AUDIO_MIXER_PATH");
    const char *candidates[3] = {
        (env_path && env_path[0]) ? env_path : NULL,
        CA_MIXER_SHM_PATH,
        CA_MIXER_SHM_FALLBACK
    };
    int fd = -1;
    for (int i = 0; i < 3; i++) {
        if (!candidates[i]) continue;
        fd = open(candidates[i], O_RDWR | O_CREAT, 0666);
        if (fd >= 0) {
            (void)fchmod(fd, 0666);
            break;
        }
    }
    ca_mixer_shm_t *shm = NULL;
    if (fd >= 0) {
        struct stat st;
        if (fstat(fd, &st) == 0 && st.st_size < 4096) {
            (void)ftruncate(fd, 4096);
        }
        void *p = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        close(fd);
        if (p != MAP_FAILED) {
            shm = (ca_mixer_shm_t *)p;
        }
    }
    if (!shm) {
        shm = &g_local_mixer_fallback;
    }
    if (shm->magic != CA_MIXER_MAGIC || shm->version != CA_MIXER_VERSION) {
        atomic_store_explicit(&shm->mute, 0U, memory_order_relaxed);
        atomic_store_explicit(&shm->volume_bits, ca_float_to_bits(1.0f), memory_order_relaxed);
        shm->version = CA_MIXER_VERSION;
        shm->magic = CA_MIXER_MAGIC;
        atomic_store_explicit(&shm->generation, 1U, memory_order_release);
    }
    g_mixer_shm = shm;
}

static ca_mixer_shm_t *ca_mixer_get(void) {
    pthread_once(&g_mixer_once, ca_mixer_init);
    return g_mixer_shm;
}

static float ca_mixer_read_volume(void) {
    ca_mixer_shm_t *shm = ca_mixer_get();
    return ca_clamp_scalar(ca_bits_to_float(atomic_load_explicit(&shm->volume_bits, memory_order_acquire)));
}

static UInt32 ca_mixer_read_mute(void) {
    ca_mixer_shm_t *shm = ca_mixer_get();
    return atomic_load_explicit(&shm->mute, memory_order_acquire) ? 1U : 0U;
}

float ca_hal_get_effective_gain(void) {
    ca_mixer_shm_t *shm = ca_mixer_get();
    if (atomic_load_explicit(&shm->mute, memory_order_acquire) != 0U) {
        return 0.0f;
    }
    return ca_clamp_scalar(ca_bits_to_float(atomic_load_explicit(&shm->volume_bits, memory_order_acquire)));
}

void ca_hal_notify_property(AudioObjectID obj_id,
                            AudioObjectPropertySelector sel,
                            AudioObjectPropertyScope scope,
                            AudioObjectPropertyElement elem);

static void *ca_mixer_watcher_main(void *arg) {
    (void)arg;
    ca_mixer_shm_t *shm = ca_mixer_get();
    for (;;) {
        usleep(20000);
        uint32_t gen = atomic_load_explicit(&shm->generation, memory_order_acquire);
        bool vol_changed = false;
        bool mute_changed = false;
        pthread_mutex_lock(&g_ca_hal.lock);
        if (gen != g_ca_hal.last_seen_gen) {
            uint32_t vb = atomic_load_explicit(&shm->volume_bits, memory_order_acquire);
            uint32_t mt = atomic_load_explicit(&shm->mute, memory_order_acquire) ? 1U : 0U;
            vol_changed  = (vb != g_ca_hal.last_seen_vol_bits);
            mute_changed = (mt != g_ca_hal.last_seen_mute);
            g_ca_hal.last_seen_gen      = gen;
            g_ca_hal.last_seen_vol_bits = vb;
            g_ca_hal.last_seen_mute     = mt;
        }
        pthread_mutex_unlock(&g_ca_hal.lock);
        if (vol_changed) {
            ca_hal_notify_property(CA_DEV_OUTPUT_ID, kAudioDevicePropertyVolumeScalar,
                                   kAudioObjectPropertyScopeOutput, kAudioObjectPropertyElementMain);
            ca_hal_notify_property(CA_DEV_OUTPUT_ID, kAudioHardwareServiceDeviceProperty_VirtualMainVolume,
                                   kAudioObjectPropertyScopeOutput, kAudioObjectPropertyElementMain);
            ca_hal_notify_property(CA_DEV_OUTPUT_ID, kAudioDevicePropertyVolumeDecibels,
                                   kAudioObjectPropertyScopeOutput, kAudioObjectPropertyElementMain);
        }
        if (mute_changed) {
            ca_hal_notify_property(CA_DEV_OUTPUT_ID, kAudioDevicePropertyMute,
                                   kAudioObjectPropertyScopeOutput, kAudioObjectPropertyElementMain);
        }
    }
    return NULL;
}

static void ca_mixer_ensure_watcher_locked(void) {
    if (g_ca_hal.watcher_started) return;
    ca_mixer_shm_t *shm = ca_mixer_get();
    g_ca_hal.last_seen_gen      = atomic_load_explicit(&shm->generation, memory_order_acquire);
    g_ca_hal.last_seen_vol_bits = atomic_load_explicit(&shm->volume_bits, memory_order_acquire);
    g_ca_hal.last_seen_mute     = atomic_load_explicit(&shm->mute, memory_order_acquire) ? 1U : 0U;
    pthread_t th;
    if (pthread_create(&th, NULL, ca_mixer_watcher_main, NULL) == 0) {
        pthread_detach(th);
        g_ca_hal.watcher_started = true;
    }
}

/* Internal helpers exported to HALEngine.c */
void ca_hal_get_config(Float64 *out_rate, UInt32 *out_frames) {
    pthread_mutex_lock(&g_ca_hal.lock);
    if (out_rate) *out_rate = g_ca_hal.sample_rate;
    if (out_frames) *out_frames = g_ca_hal.buffer_frames;
    pthread_mutex_unlock(&g_ca_hal.lock);
}

void ca_hal_notify_property(AudioObjectID obj_id,
                            AudioObjectPropertySelector sel,
                            AudioObjectPropertyScope scope,
                            AudioObjectPropertyElement elem) {
    ca_listener_t snapshot[CA_MAX_LISTENERS];
    size_t count = 0;

    pthread_mutex_lock(&g_ca_hal.lock);
    for (size_t i = 0; i < CA_MAX_LISTENERS; i++) {
        ca_listener_t *l = &g_ca_hal.listeners[i];
        if (!l->in_use) continue;
        if (l->obj_id != obj_id) continue;
        bool sel_ok   = (l->addr.mSelector == sel || l->addr.mSelector == kAudioObjectPropertyScopeWildcard);
        bool scope_ok = (l->addr.mScope == scope || l->addr.mScope == kAudioObjectPropertyScopeWildcard);
        bool elem_ok  = (l->addr.mElement == elem || l->addr.mElement == kAudioObjectPropertyElementWildcard);
        if (sel_ok && scope_ok && elem_ok) {
            snapshot[count++] = *l;
        }
    }
    pthread_mutex_unlock(&g_ca_hal.lock);

    AudioObjectPropertyAddress fired = { sel, scope, elem };
    for (size_t i = 0; i < count; i++) {
        snapshot[i].proc(obj_id, 1, &fired, snapshot[i].client_data);
    }
}

void ca_hal_set_running(UInt32 running) {
    pthread_mutex_lock(&g_ca_hal.lock);
    bool changed = (g_ca_hal.is_running != running);
    g_ca_hal.is_running = running;
    pthread_mutex_unlock(&g_ca_hal.lock);
    if (changed) {
        ca_hal_notify_property(CA_DEV_OUTPUT_ID,
                               kAudioDevicePropertyDeviceIsRunning,
                               kAudioObjectPropertyScopeGlobal,
                               kAudioObjectPropertyElementMain);
    }
}

ca_workgroup_t ca_hal_get_workgroup(void) {
    pthread_mutex_lock(&g_ca_hal.lock);
    if (!g_ca_hal.workgroup && os_workgroup_interval_create) {
        g_ca_hal.workgroup = os_workgroup_interval_create("com.eden.audio.io", NULL);
    }
    ca_workgroup_t wg = g_ca_hal.workgroup;
    pthread_mutex_unlock(&g_ca_hal.lock);
    return wg;
}

/* Non-creating lookup for the real-time IO thread: creating an interval
   workgroup from an RT-constrained thread faults in host libdispatch. */
ca_workgroup_t ca_hal_peek_workgroup(void) {
    pthread_mutex_lock(&g_ca_hal.lock);
    ca_workgroup_t wg = g_ca_hal.workgroup;
    pthread_mutex_unlock(&g_ca_hal.lock);
    return wg;
}

/* ---- HostTime API ---- */

static mach_timebase_info_data_t g_tb = { 0, 0 };
static pthread_once_t g_tb_once = PTHREAD_ONCE_INIT;

static void init_timebase(void) {
    mach_timebase_info(&g_tb);
    if (g_tb.numer == 0 || g_tb.denom == 0) {
        g_tb.numer = 1;
        g_tb.denom = 1;
    }
}

UInt64 AudioGetCurrentHostTime(void) {
    return mach_absolute_time();
}

Float64 AudioGetHostClockFrequency(void) {
    pthread_once(&g_tb_once, init_timebase);
    return 1e9 * (Float64)g_tb.denom / (Float64)g_tb.numer;
}

UInt32 AudioGetHostClockMinimumTimeDelta(void) {
    return 1U;
}

UInt64 AudioConvertHostTimeToNanos(UInt64 inHostTime) {
    pthread_once(&g_tb_once, init_timebase);
    __uint128_t prod = ((__uint128_t)inHostTime * (__uint128_t)g_tb.numer) / (__uint128_t)g_tb.denom;
    return (UInt64)prod;
}

UInt64 AudioConvertNanosToHostTime(UInt64 inNanos) {
    pthread_once(&g_tb_once, init_timebase);
    __uint128_t prod = ((__uint128_t)inNanos * (__uint128_t)g_tb.denom) / (__uint128_t)g_tb.numer;
    return (UInt64)prod;
}

/* ---- Format builders ---- */

static AudioStreamBasicDescription make_float32_stereo_asbd(Float64 rate) {
    AudioStreamBasicDescription asbd;
    memset(&asbd, 0, sizeof(asbd));
    asbd.mSampleRate       = rate;
    asbd.mFormatID         = kAudioFormatLinearPCM;
    asbd.mFormatFlags      = kAudioFormatFlagsNativeFloatPacked;
    asbd.mBytesPerPacket   = 8;
    asbd.mFramesPerPacket  = 1;
    asbd.mBytesPerFrame    = 8;
    asbd.mChannelsPerFrame = 2;
    asbd.mBitsPerChannel   = 32;
    return asbd;
}

static AudioStreamBasicDescription make_int16_stereo_asbd(Float64 rate) {
    AudioStreamBasicDescription asbd;
    memset(&asbd, 0, sizeof(asbd));
    asbd.mSampleRate       = rate;
    asbd.mFormatID         = kAudioFormatLinearPCM;
    asbd.mFormatFlags      = kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked;
    asbd.mBytesPerPacket   = 4;
    asbd.mFramesPerPacket  = 1;
    asbd.mBytesPerFrame    = 4;
    asbd.mChannelsPerFrame = 2;
    asbd.mBitsPerChannel   = 16;
    return asbd;
}

static const Float64 kSupportedRates[3] = { 44100.0, 48000.0, 96000.0 };

static bool is_supported_rate(Float64 r) {
    return (r == 44100.0 || r == 48000.0 || r == 96000.0);
}

static bool valid_object_id(AudioObjectID oid) {
    return (oid == kAudioObjectSystemObject ||
            oid == CA_DEV_OUTPUT_ID || oid == CA_STREAM_OUTPUT_ID ||
            oid == CA_DEV_INPUT_ID  || oid == CA_STREAM_INPUT_ID);
}

static OSStatus write_prop_bytes(const void *src, UInt32 src_size,
                                 UInt32 *ioDataSize, void *outData) {
    if (!ioDataSize) return kAudioHardwareIllegalOperationError;
    if (!outData) {
        *ioDataSize = src_size;
        return kAudioHardwareNoError;
    }
    if (*ioDataSize < src_size) {
        return kAudioHardwareBadPropertySizeError;
    }
    if (src_size > 0 && src) {
        memcpy(outData, src, src_size);
    }
    *ioDataSize = src_size;
    return kAudioHardwareNoError;
}

/* ---- Property dispatch (size + get) ---- */

static OSStatus hal_get_property(AudioObjectID oid,
                                 const AudioObjectPropertyAddress *addr,
                                 UInt32 qualSize,
                                 const void *qualData,
                                 UInt32 *ioSize,
                                 void *outData) {
    if (!addr || !ioSize) return kAudioHardwareIllegalOperationError;
    if (!valid_object_id(oid)) return kAudioHardwareBadObjectError;

    AudioObjectPropertySelector sel = addr->mSelector;
    AudioObjectPropertyScope    scp = addr->mScope;

    Float64 rate = 48000.0;
    UInt32  frames = CA_DEFAULT_FRAMES;
    UInt32  running = 0;
    pthread_mutex_lock(&g_ca_hal.lock);
    rate    = g_ca_hal.sample_rate;
    frames  = g_ca_hal.buffer_frames;
    running = g_ca_hal.is_running;
    pthread_mutex_unlock(&g_ca_hal.lock);

    /* Common AudioObject properties */
    if (sel == kAudioObjectPropertyBaseClass) {
        AudioClassID bc = kAudioObjectClassID;
        return write_prop_bytes(&bc, sizeof(bc), ioSize, outData);
    }
    if (sel == kAudioObjectPropertyClass) {
        AudioClassID cls = (oid == kAudioObjectSystemObject) ? kAudioSystemObjectClassID
                         : (oid == CA_DEV_OUTPUT_ID || oid == CA_DEV_INPUT_ID) ? kAudioDeviceClassID
                         : kAudioStreamClassID;
        return write_prop_bytes(&cls, sizeof(cls), ioSize, outData);
    }
    if (sel == kAudioObjectPropertyOwner) {
        AudioObjectID owner = (oid == kAudioObjectSystemObject) ? kAudioObjectUnknown
                            : (oid == CA_STREAM_OUTPUT_ID) ? CA_DEV_OUTPUT_ID
                            : (oid == CA_STREAM_INPUT_ID)  ? CA_DEV_INPUT_ID
                            : kAudioObjectSystemObject;
        return write_prop_bytes(&owner, sizeof(owner), ioSize, outData);
    }
    if (sel == kAudioObjectPropertyManufacturer) {
        CFStringRef s = CFSTR("EdenOS");
        if (outData && *ioSize >= sizeof(CFStringRef)) CFRetain(s);
        return write_prop_bytes(&s, sizeof(s), ioSize, outData);
    }

    /* System Object (ID 1) */
    if (oid == kAudioObjectSystemObject) {
        switch (sel) {
            case kAudioObjectPropertyName: {
                CFStringRef s = CFSTR("EdenOS Audio System");
                if (outData && *ioSize >= sizeof(CFStringRef)) CFRetain(s);
                return write_prop_bytes(&s, sizeof(s), ioSize, outData);
            }
            case kAudioHardwarePropertyDevices:
            case kAudioObjectPropertyOwnedObjects: {
                AudioDeviceID devs[2] = { CA_DEV_OUTPUT_ID, CA_DEV_INPUT_ID };
                return write_prop_bytes(devs, sizeof(devs), ioSize, outData);
            }
            case kAudioHardwarePropertyDefaultOutputDevice:
            case kAudioHardwarePropertyDefaultSystemOutputDevice: {
                AudioDeviceID d = CA_DEV_OUTPUT_ID;
                return write_prop_bytes(&d, sizeof(d), ioSize, outData);
            }
            case kAudioHardwarePropertyDefaultInputDevice: {
                AudioDeviceID d = CA_DEV_INPUT_ID;
                return write_prop_bytes(&d, sizeof(d), ioSize, outData);
            }
            case kAudioHardwarePropertyIsInitingOrExiting: {
                UInt32 v = 0;
                return write_prop_bytes(&v, sizeof(v), ioSize, outData);
            }
            case kAudioHardwarePropertyTranslateUIDToDevice: {
                AudioDeviceID d = kAudioObjectUnknown;
                if (qualSize >= sizeof(CFStringRef) && qualData) {
                    CFStringRef uid = *(const CFStringRef *)qualData;
                    if (uid && CFStringCompare(uid, CFSTR("EdenAudioOutput:0"), 0) == kCFCompareEqualTo) {
                        d = CA_DEV_OUTPUT_ID;
                    } else if (uid && CFStringCompare(uid, CFSTR("EdenAudioInput:0"), 0) == kCFCompareEqualTo) {
                        d = CA_DEV_INPUT_ID;
                    }
                }
                return write_prop_bytes(&d, sizeof(d), ioSize, outData);
            }
            default:
                return kAudioHardwareUnknownPropertyError;
        }
    }

    /* AudioDevice (ID 2 = Output, ID 4 = Silent Input) */
    if (oid == CA_DEV_OUTPUT_ID || oid == CA_DEV_INPUT_ID) {
        bool is_out_dev = (oid == CA_DEV_OUTPUT_ID);
        bool scope_matches_dir =
            (is_out_dev  && (scp == kAudioObjectPropertyScopeOutput || scp == kAudioObjectPropertyScopeGlobal)) ||
            (!is_out_dev && (scp == kAudioObjectPropertyScopeInput  || scp == kAudioObjectPropertyScopeGlobal));

        switch (sel) {
            case kAudioObjectPropertyName: {
                eden_audio_info_t hw;
                CFStringRef s = NULL;
                if (ca_hal_probe_hw(&hw)) {
                    char buf[96];
                    if (is_out_dev) {
                        snprintf(buf, sizeof(buf), "%s", hw.name);
                    } else {
                        snprintf(buf, sizeof(buf), "%s Input", hw.name);
                    }
                    s = CFStringCreateWithCString(kCFAllocatorDefault, buf, kCFStringEncodingUTF8);
                }
                if (!s) {
                    s = is_out_dev ? CFSTR("EdenOS Audio Output") : CFSTR("EdenOS Audio Input");
                    if (outData && *ioSize >= sizeof(CFStringRef)) CFRetain(s);
                }
                OSStatus st = write_prop_bytes(&s, sizeof(s), ioSize, outData);
                if (!outData && s) CFRelease(s);
                return st;
            }
            case kAudioDevicePropertyDeviceUID: {
                CFStringRef s = is_out_dev ? CFSTR("EdenAudioOutput:0") : CFSTR("EdenAudioInput:0");
                if (outData && *ioSize >= sizeof(CFStringRef)) CFRetain(s);
                return write_prop_bytes(&s, sizeof(s), ioSize, outData);
            }
            case kAudioDevicePropertyTransportType: {
                UInt32 t = kAudioDeviceTransportTypeBuiltIn;
                return write_prop_bytes(&t, sizeof(t), ioSize, outData);
            }
            case kAudioDevicePropertyDeviceIsAlive: {
                UInt32 v = 1;
                return write_prop_bytes(&v, sizeof(v), ioSize, outData);
            }
            case kAudioDevicePropertyDeviceIsRunning:
            case kAudioDevicePropertyDeviceIsRunningSomewhere: {
                UInt32 v = is_out_dev ? running : 0;
                return write_prop_bytes(&v, sizeof(v), ioSize, outData);
            }
            case kAudioDevicePropertyNominalSampleRate: {
                return write_prop_bytes(&rate, sizeof(rate), ioSize, outData);
            }
            case kAudioDevicePropertyAvailableNominalSampleRates: {
                AudioValueRange ranges[3] = {
                    { 44100.0, 44100.0 },
                    { 48000.0, 48000.0 },
                    { 96000.0, 96000.0 }
                };
                return write_prop_bytes(ranges, sizeof(ranges), ioSize, outData);
            }
            case kAudioDevicePropertyBufferFrameSize: {
                return write_prop_bytes(&frames, sizeof(frames), ioSize, outData);
            }
            case kAudioDevicePropertyBufferFrameSizeRange: {
                AudioValueRange rng = { (Float64)CA_MIN_BUFFER_FRAMES, (Float64)CA_MAX_BUFFER_FRAMES };
                return write_prop_bytes(&rng, sizeof(rng), ioSize, outData);
            }
            case kAudioDevicePropertyBufferSize: {
                UInt32 bytes = frames * 8U;
                return write_prop_bytes(&bytes, sizeof(bytes), ioSize, outData);
            }
            case kAudioDevicePropertyLatency: {
                UInt32 lat = 0;
                return write_prop_bytes(&lat, sizeof(lat), ioSize, outData);
            }
            case kAudioDevicePropertySafetyOffset: {
                UInt32 saft = CA_SAFETY_OFFSET;
                return write_prop_bytes(&saft, sizeof(saft), ioSize, outData);
            }
            case kAudioDevicePropertyClockDomain: {
                UInt32 dom = 0;
                return write_prop_bytes(&dom, sizeof(dom), ioSize, outData);
            }
            case kAudioDevicePropertyStreams:
            case kAudioObjectPropertyOwnedObjects: {
                if (!scope_matches_dir) {
                    return write_prop_bytes(NULL, 0, ioSize, outData);
                }
                AudioStreamID st = is_out_dev ? CA_STREAM_OUTPUT_ID : CA_STREAM_INPUT_ID;
                return write_prop_bytes(&st, sizeof(st), ioSize, outData);
            }
            case kAudioDevicePropertyStreamConfiguration: {
                if (!scope_matches_dir) {
                    AudioBufferList empty;
                    memset(&empty, 0, sizeof(empty));
                    empty.mNumberBuffers = 0;
                    return write_prop_bytes(&empty, (UInt32)offsetof(AudioBufferList, mBuffers), ioSize, outData);
                }
                AudioBufferList abl;
                memset(&abl, 0, sizeof(abl));
                abl.mNumberBuffers = 1;
                abl.mBuffers[0].mNumberChannels = 2;
                abl.mBuffers[0].mDataByteSize   = frames * 8U;
                abl.mBuffers[0].mData           = NULL;
                return write_prop_bytes(&abl, sizeof(abl), ioSize, outData);
            }
            case kAudioDevicePropertyStreamFormat: {
                AudioStreamBasicDescription asbd = make_float32_stereo_asbd(rate);
                return write_prop_bytes(&asbd, sizeof(asbd), ioSize, outData);
            }
            case kAudioDevicePropertyStreamFormats: {
                AudioStreamBasicDescription fmts[6];
                for (size_t i = 0; i < 3; i++) {
                    fmts[i * 2]     = make_float32_stereo_asbd(kSupportedRates[i]);
                    fmts[i * 2 + 1] = make_int16_stereo_asbd(kSupportedRates[i]);
                }
                return write_prop_bytes(fmts, sizeof(fmts), ioSize, outData);
            }
            case kAudioDevicePropertyPreferredChannelsForStereo: {
                UInt32 ch[2] = { 1, 2 };
                return write_prop_bytes(ch, sizeof(ch), ioSize, outData);
            }
            case kAudioDevicePropertyPreferredChannelLayout: {
                AudioChannelLayout layout;
                memset(&layout, 0, sizeof(layout));
                layout.mChannelLayoutTag = kAudioChannelLayoutTag_Stereo;
                layout.mChannelBitmap = 0;
                layout.mNumberChannelDescriptions = 0;
                return write_prop_bytes(&layout, sizeof(layout), ioSize, outData);
            }
            case kAudioDevicePropertyIOThreadOSWorkgroup: {
                ca_workgroup_t wg = ca_hal_get_workgroup();
                if (outData && *ioSize >= sizeof(ca_workgroup_t) && wg && os_retain) {
                    os_retain(wg);
                }
                return write_prop_bytes(&wg, sizeof(wg), ioSize, outData);
            }
            case kAudioDevicePropertyVolumeScalar:
            case kAudioHardwareServiceDeviceProperty_VirtualMainVolume: {
                AudioObjectPropertyElement elem = addr->mElement;
                if (!is_out_dev || !scope_matches_dir || (elem != 0U && elem != 1U && elem != 2U)) {
                    return kAudioHardwareUnknownPropertyError;
                }
                Float32 v = ca_mixer_read_volume();
                return write_prop_bytes(&v, sizeof(v), ioSize, outData);
            }
            case kAudioDevicePropertyVolumeDecibels: {
                AudioObjectPropertyElement elem = addr->mElement;
                if (!is_out_dev || !scope_matches_dir || (elem != 0U && elem != 1U && elem != 2U)) {
                    return kAudioHardwareUnknownPropertyError;
                }
                Float32 db = ca_scalar_to_db(ca_mixer_read_volume());
                return write_prop_bytes(&db, sizeof(db), ioSize, outData);
            }
            case kAudioDevicePropertyVolumeRangeDecibels: {
                AudioObjectPropertyElement elem = addr->mElement;
                if (!is_out_dev || !scope_matches_dir || (elem != 0U && elem != 1U && elem != 2U)) {
                    return kAudioHardwareUnknownPropertyError;
                }
                AudioValueRange rng = { (Float64)CA_VOLUME_MIN_DB, (Float64)CA_VOLUME_MAX_DB };
                return write_prop_bytes(&rng, sizeof(rng), ioSize, outData);
            }
            case kAudioDevicePropertyVolumeScalarToDecibels: {
                AudioObjectPropertyElement elem = addr->mElement;
                if (!is_out_dev || !scope_matches_dir || (elem != 0U && elem != 1U && elem != 2U)) {
                    return kAudioHardwareUnknownPropertyError;
                }
                if (!outData) {
                    *ioSize = (UInt32)sizeof(Float32);
                    return kAudioHardwareNoError;
                }
                if (*ioSize < sizeof(Float32)) return kAudioHardwareBadPropertySizeError;
                Float32 s = 0.0f;
                memcpy(&s, outData, sizeof(s));
                Float32 db = ca_scalar_to_db(s);
                memcpy(outData, &db, sizeof(db));
                *ioSize = (UInt32)sizeof(Float32);
                return kAudioHardwareNoError;
            }
            case kAudioDevicePropertyVolumeDecibelsToScalar: {
                AudioObjectPropertyElement elem = addr->mElement;
                if (!is_out_dev || !scope_matches_dir || (elem != 0U && elem != 1U && elem != 2U)) {
                    return kAudioHardwareUnknownPropertyError;
                }
                if (!outData) {
                    *ioSize = (UInt32)sizeof(Float32);
                    return kAudioHardwareNoError;
                }
                if (*ioSize < sizeof(Float32)) return kAudioHardwareBadPropertySizeError;
                Float32 db = 0.0f;
                memcpy(&db, outData, sizeof(db));
                Float32 s = ca_db_to_scalar(db);
                memcpy(outData, &s, sizeof(s));
                *ioSize = (UInt32)sizeof(Float32);
                return kAudioHardwareNoError;
            }
            case kAudioDevicePropertyMute: {
                AudioObjectPropertyElement elem = addr->mElement;
                if (!is_out_dev || !scope_matches_dir || (elem != 0U && elem != 1U && elem != 2U)) {
                    return kAudioHardwareUnknownPropertyError;
                }
                UInt32 m = ca_mixer_read_mute();
                return write_prop_bytes(&m, sizeof(m), ioSize, outData);
            }
            default:
                return kAudioHardwareUnknownPropertyError;
        }
    }

    /* AudioStream (ID 3 = Output Stream, ID 5 = Input Stream) */
    if (oid == CA_STREAM_OUTPUT_ID || oid == CA_STREAM_INPUT_ID) {
        bool is_out_stream = (oid == CA_STREAM_OUTPUT_ID);
        switch (sel) {
            case kAudioObjectPropertyName: {
                CFStringRef s = is_out_stream ? CFSTR("EdenOS Output Stream 0") : CFSTR("EdenOS Input Stream 0");
                if (outData && *ioSize >= sizeof(CFStringRef)) CFRetain(s);
                return write_prop_bytes(&s, sizeof(s), ioSize, outData);
            }
            case kAudioStreamPropertyDirection: {
                UInt32 dir = is_out_stream ? 0U : 1U;
                return write_prop_bytes(&dir, sizeof(dir), ioSize, outData);
            }
            case kAudioStreamPropertyStartingChannel: {
                UInt32 ch = 1U;
                return write_prop_bytes(&ch, sizeof(ch), ioSize, outData);
            }
            case kAudioStreamPropertyVirtualFormat:
            case kAudioStreamPropertyPhysicalFormat: {
                AudioStreamBasicDescription asbd = make_float32_stereo_asbd(rate);
                return write_prop_bytes(&asbd, sizeof(asbd), ioSize, outData);
            }
            case kAudioStreamPropertyAvailableVirtualFormats:
            case kAudioStreamPropertyAvailablePhysicalFormats: {
                AudioStreamRangedDescription fmts[6];
                for (size_t i = 0; i < 3; i++) {
                    fmts[i * 2].mFormat = make_float32_stereo_asbd(kSupportedRates[i]);
                    fmts[i * 2].mSampleRateRange.mMinimum = kSupportedRates[i];
                    fmts[i * 2].mSampleRateRange.mMaximum = kSupportedRates[i];
                    fmts[i * 2 + 1].mFormat = make_int16_stereo_asbd(kSupportedRates[i]);
                    fmts[i * 2 + 1].mSampleRateRange.mMinimum = kSupportedRates[i];
                    fmts[i * 2 + 1].mSampleRateRange.mMaximum = kSupportedRates[i];
                }
                return write_prop_bytes(fmts, sizeof(fmts), ioSize, outData);
            }
            default:
                return kAudioHardwareUnknownPropertyError;
        }
    }

    return kAudioHardwareBadObjectError;
}

/* ---- Modern AudioObject Public API ---- */

Boolean AudioObjectHasProperty(AudioObjectID inObjectID,
                               const AudioObjectPropertyAddress *inAddress) {
    UInt32 sz = 0;
    return hal_get_property(inObjectID, inAddress, 0, NULL, &sz, NULL) == kAudioHardwareNoError;
}

OSStatus AudioObjectIsPropertySettable(AudioObjectID inObjectID,
                                       const AudioObjectPropertyAddress *inAddress,
                                       Boolean *outIsSettable) {
    if (!inAddress || !outIsSettable) return kAudioHardwareIllegalOperationError;
    if (!valid_object_id(inObjectID)) return kAudioHardwareBadObjectError;
    if (!AudioObjectHasProperty(inObjectID, inAddress)) return kAudioHardwareUnknownPropertyError;

    Boolean settable = 0;
    if (inObjectID == CA_DEV_OUTPUT_ID || inObjectID == CA_DEV_INPUT_ID) {
        if (inAddress->mSelector == kAudioDevicePropertyNominalSampleRate ||
            inAddress->mSelector == kAudioDevicePropertyBufferFrameSize) {
            settable = 1;
        }
        if (inObjectID == CA_DEV_OUTPUT_ID &&
            (inAddress->mSelector == kAudioDevicePropertyVolumeScalar ||
             inAddress->mSelector == kAudioDevicePropertyVolumeDecibels ||
             inAddress->mSelector == kAudioHardwareServiceDeviceProperty_VirtualMainVolume ||
             inAddress->mSelector == kAudioDevicePropertyMute)) {
            settable = 1;
        }
    }
    *outIsSettable = settable;
    return kAudioHardwareNoError;
}

OSStatus AudioObjectGetPropertyDataSize(AudioObjectID inObjectID,
                                        const AudioObjectPropertyAddress *inAddress,
                                        UInt32 inQualifierDataSize,
                                        const void *inQualifierData,
                                        UInt32 *outDataSize) {
    return hal_get_property(inObjectID, inAddress, inQualifierDataSize, inQualifierData, outDataSize, NULL);
}

OSStatus AudioObjectGetPropertyData(AudioObjectID inObjectID,
                                    const AudioObjectPropertyAddress *inAddress,
                                    UInt32 inQualifierDataSize,
                                    const void *inQualifierData,
                                    UInt32 *ioDataSize,
                                    void *outData) {
    return hal_get_property(inObjectID, inAddress, inQualifierDataSize, inQualifierData, ioDataSize, outData);
}

OSStatus AudioObjectSetPropertyData(AudioObjectID inObjectID,
                                    const AudioObjectPropertyAddress *inAddress,
                                    UInt32 inQualifierDataSize,
                                    const void *inQualifierData,
                                    UInt32 inDataSize,
                                    const void *inData) {
    (void)inQualifierDataSize;
    (void)inQualifierData;
    if (!inAddress || !inData) return kAudioHardwareIllegalOperationError;
    if (!valid_object_id(inObjectID)) return kAudioHardwareBadObjectError;

    if (inObjectID == CA_DEV_OUTPUT_ID || inObjectID == CA_DEV_INPUT_ID) {
        if (inAddress->mSelector == kAudioDevicePropertyNominalSampleRate) {
            if (inDataSize < sizeof(Float64)) return kAudioHardwareBadPropertySizeError;
            Float64 nr = *(const Float64 *)inData;
            if (!is_supported_rate(nr)) return kAudioHardwareUnsupportedOperationError;
            pthread_mutex_lock(&g_ca_hal.lock);
            g_ca_hal.sample_rate = nr;
            pthread_mutex_unlock(&g_ca_hal.lock);
            ca_hal_notify_property(inObjectID, kAudioDevicePropertyNominalSampleRate,
                                   inAddress->mScope, inAddress->mElement);
            return kAudioHardwareNoError;
        }
        if (inAddress->mSelector == kAudioDevicePropertyBufferFrameSize) {
            if (inDataSize < sizeof(UInt32)) return kAudioHardwareBadPropertySizeError;
            UInt32 nf = *(const UInt32 *)inData;
            if (nf < CA_MIN_BUFFER_FRAMES || nf > CA_MAX_BUFFER_FRAMES) {
                return kAudioHardwareUnsupportedOperationError;
            }
            pthread_mutex_lock(&g_ca_hal.lock);
            g_ca_hal.buffer_frames = nf;
            pthread_mutex_unlock(&g_ca_hal.lock);
            ca_hal_notify_property(inObjectID, kAudioDevicePropertyBufferFrameSize,
                                   inAddress->mScope, inAddress->mElement);
            return kAudioHardwareNoError;
        }
        if (inObjectID == CA_DEV_OUTPUT_ID &&
            (inAddress->mSelector == kAudioDevicePropertyVolumeScalar ||
             inAddress->mSelector == kAudioHardwareServiceDeviceProperty_VirtualMainVolume ||
             inAddress->mSelector == kAudioDevicePropertyVolumeDecibels)) {
            if (inDataSize < sizeof(Float32)) return kAudioHardwareBadPropertySizeError;
            Float32 raw = 0.0f;
            memcpy(&raw, inData, sizeof(raw));
            Float32 scalar = (inAddress->mSelector == kAudioDevicePropertyVolumeDecibels)
                                 ? ca_db_to_scalar(raw)
                                 : ca_clamp_scalar(raw);
            uint32_t vb = ca_float_to_bits(scalar);
            ca_mixer_shm_t *shm = ca_mixer_get();
            pthread_mutex_lock(&g_ca_hal.lock);
            atomic_store_explicit(&shm->volume_bits, vb, memory_order_release);
            uint32_t gen = atomic_fetch_add_explicit(&shm->generation, 1U, memory_order_acq_rel) + 1U;
            g_ca_hal.last_seen_gen      = gen;
            g_ca_hal.last_seen_vol_bits = vb;
            pthread_mutex_unlock(&g_ca_hal.lock);
            if (shm != &g_local_mixer_fallback) (void)msync(shm, 4096, MS_ASYNC);
            ca_hal_notify_property(CA_DEV_OUTPUT_ID, kAudioDevicePropertyVolumeScalar,
                                   kAudioObjectPropertyScopeOutput, kAudioObjectPropertyElementMain);
            ca_hal_notify_property(CA_DEV_OUTPUT_ID, kAudioHardwareServiceDeviceProperty_VirtualMainVolume,
                                   kAudioObjectPropertyScopeOutput, kAudioObjectPropertyElementMain);
            ca_hal_notify_property(CA_DEV_OUTPUT_ID, kAudioDevicePropertyVolumeDecibels,
                                   kAudioObjectPropertyScopeOutput, kAudioObjectPropertyElementMain);
            return kAudioHardwareNoError;
        }
        if (inObjectID == CA_DEV_OUTPUT_ID && inAddress->mSelector == kAudioDevicePropertyMute) {
            if (inDataSize < sizeof(UInt32)) return kAudioHardwareBadPropertySizeError;
            UInt32 m = (*(const UInt32 *)inData) ? 1U : 0U;
            ca_mixer_shm_t *shm = ca_mixer_get();
            pthread_mutex_lock(&g_ca_hal.lock);
            atomic_store_explicit(&shm->mute, m, memory_order_release);
            uint32_t gen = atomic_fetch_add_explicit(&shm->generation, 1U, memory_order_acq_rel) + 1U;
            g_ca_hal.last_seen_gen  = gen;
            g_ca_hal.last_seen_mute = m;
            pthread_mutex_unlock(&g_ca_hal.lock);
            if (shm != &g_local_mixer_fallback) (void)msync(shm, 4096, MS_ASYNC);
            ca_hal_notify_property(CA_DEV_OUTPUT_ID, kAudioDevicePropertyMute,
                                   kAudioObjectPropertyScopeOutput, kAudioObjectPropertyElementMain);
            return kAudioHardwareNoError;
        }
    }
    return kAudioHardwareUnsupportedOperationError;
}

OSStatus AudioObjectAddPropertyListener(AudioObjectID inObjectID,
                                        const AudioObjectPropertyAddress *inAddress,
                                        AudioObjectPropertyListenerProc inListener,
                                        void *inClientData) {
    if (!inAddress || !inListener) return kAudioHardwareIllegalOperationError;
    if (!valid_object_id(inObjectID)) return kAudioHardwareBadObjectError;

    pthread_mutex_lock(&g_ca_hal.lock);
    for (size_t i = 0; i < CA_MAX_LISTENERS; i++) {
        if (!g_ca_hal.listeners[i].in_use) {
            g_ca_hal.listeners[i].obj_id      = inObjectID;
            g_ca_hal.listeners[i].addr        = *inAddress;
            g_ca_hal.listeners[i].proc        = inListener;
            g_ca_hal.listeners[i].client_data = inClientData;
            g_ca_hal.listeners[i].in_use      = true;
            ca_mixer_ensure_watcher_locked();
            pthread_mutex_unlock(&g_ca_hal.lock);
            return kAudioHardwareNoError;
        }
    }
    pthread_mutex_unlock(&g_ca_hal.lock);
    return kAudioHardwareUnspecifiedError;
}

OSStatus AudioObjectRemovePropertyListener(AudioObjectID inObjectID,
                                           const AudioObjectPropertyAddress *inAddress,
                                           AudioObjectPropertyListenerProc inListener,
                                           void *inClientData) {
    if (!inAddress || !inListener) return kAudioHardwareIllegalOperationError;
    pthread_mutex_lock(&g_ca_hal.lock);
    for (size_t i = 0; i < CA_MAX_LISTENERS; i++) {
        ca_listener_t *l = &g_ca_hal.listeners[i];
        if (l->in_use && l->obj_id == inObjectID &&
            l->addr.mSelector == inAddress->mSelector &&
            l->proc == inListener && l->client_data == inClientData) {
            l->in_use = false;
            pthread_mutex_unlock(&g_ca_hal.lock);
            return kAudioHardwareNoError;
        }
    }
    pthread_mutex_unlock(&g_ca_hal.lock);
    return kAudioHardwareNoError;
}

/* ---- Legacy AudioHardware / AudioDevice Property API ---- */

OSStatus AudioHardwareGetPropertyInfo(AudioHardwarePropertyID inPropertyID,
                                      UInt32 *outSize,
                                      Boolean *outWritable) {
    AudioObjectPropertyAddress addr = {
        inPropertyID, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain
    };
    OSStatus st = kAudioHardwareNoError;
    if (outSize) {
        st = AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &addr, 0, NULL, outSize);
        if (st != kAudioHardwareNoError) return st;
    }
    if (outWritable) {
        st = AudioObjectIsPropertySettable(kAudioObjectSystemObject, &addr, outWritable);
    }
    return st;
}

OSStatus AudioHardwareGetProperty(AudioHardwarePropertyID inPropertyID,
                                  UInt32 *ioPropertyDataSize,
                                  void *outPropertyData) {
    AudioObjectPropertyAddress addr = {
        inPropertyID, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain
    };
    return AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL,
                                      ioPropertyDataSize, outPropertyData);
}

OSStatus AudioDeviceGetPropertyInfo(AudioDeviceID inDevice,
                                    UInt32 inChannel,
                                    Boolean isInput,
                                    AudioDevicePropertyID inPropertyID,
                                    UInt32 *outSize,
                                    Boolean *outWritable) {
    AudioObjectPropertyAddress addr = {
        inPropertyID,
        isInput ? kAudioObjectPropertyScopeInput : kAudioObjectPropertyScopeOutput,
        inChannel
    };
    OSStatus st = kAudioHardwareNoError;
    if (outSize) {
        st = AudioObjectGetPropertyDataSize(inDevice, &addr, 0, NULL, outSize);
        if (st != kAudioHardwareNoError) return st;
    }
    if (outWritable) {
        st = AudioObjectIsPropertySettable(inDevice, &addr, outWritable);
    }
    return st;
}

OSStatus AudioDeviceGetProperty(AudioDeviceID inDevice,
                                UInt32 inChannel,
                                Boolean isInput,
                                AudioDevicePropertyID inPropertyID,
                                UInt32 *ioPropertyDataSize,
                                void *outPropertyData) {
    AudioObjectPropertyAddress addr = {
        inPropertyID,
        isInput ? kAudioObjectPropertyScopeInput : kAudioObjectPropertyScopeOutput,
        inChannel
    };
    return AudioObjectGetPropertyData(inDevice, &addr, 0, NULL,
                                      ioPropertyDataSize, outPropertyData);
}
