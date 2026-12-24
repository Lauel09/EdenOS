/* SPDX-License-Identifier: MPL-2.0 */
/*
 * AudioHardware.c -- Mach IPC CoreAudio HAL client talking exclusively to
 * coreaudiod ("com.apple.audio.audiohald").
 *
 * Replaces all direct /dev/edenaudio0 access and legacy 20 ms polling
 * /var/run/eden_audio_mixer.bin hacks with Mach IPC RPCs, asynchronous
 * Mach property listener notifications, Aggregate Device synthesis, and
 * read-only CoreAudioClockSnapshot mapping.
 */

#include "CoreAudio.h"
#include "coreaudiod_proto.h"

#include <fcntl.h>
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <math.h>
#include <pthread.h>
#include <servers/bootstrap.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#if defined(__BLOCKS__)
#include <Block.h>
#include <dispatch/dispatch.h>
#endif

/* ---- os_workgroup declarations (libdispatch, arch-neutral) ---- */

typedef struct os_workgroup_s *ca_workgroup_t;
typedef struct os_workgroup_attr_opaque_s *ca_workgroup_attr_t;

extern ca_workgroup_t os_workgroup_interval_create(const char *name, ca_workgroup_attr_t attr)
    __attribute__((weak_import));
extern void *os_retain(void *object) __attribute__((weak_import));

/* ---- Constants & Internal State ---- */

#define CA_MIN_BUFFER_FRAMES 16U
#define CA_MAX_BUFFER_FRAMES 4096U
#define CA_DEFAULT_FRAMES    CA_DEFAULT_PERIOD_FRAMES
#define CA_MAX_LISTENERS     64
#define CA_VOLUME_MIN_DB     (-96.0f)
#define CA_VOLUME_MAX_DB     (0.0f)

typedef struct {
    AudioObjectID                   obj_id;
    AudioObjectPropertyAddress      addr;
    AudioObjectPropertyListenerProc proc;
    void                           *client_data;
    bool                            in_use;
} ca_listener_t;

#if defined(__BLOCKS__)
typedef struct {
    AudioObjectID                    obj_id;
    AudioObjectPropertyAddress       addr;
    dispatch_queue_t                 queue;
    AudioObjectPropertyListenerBlock block;
    const void                      *orig_block;
    bool                             in_use;
} ca_block_listener_t;
#endif

typedef struct {
    AudioDeviceID device_id;
    Float32       duck_level;
    Float32       ramp_duration;
    bool          active;
} ca_duck_state_t;

typedef struct {
    AudioDeviceID device_id;
    pid_t         hog_pid;
    bool          active;
} ca_hog_state_t;

typedef struct {
    pthread_mutex_t          lock;
    mach_port_t              daemon_port;
    bool                     daemon_connected;

    /* Per-process desired client stream config (mirrored in atomics for RT thread) */
    _Atomic uint32_t         client_sample_rate;
    _Atomic uint32_t         client_buffer_frames;
    _Atomic uint32_t         local_running;

    /* Cached device list from coreaudiod */
    ca_device_desc_t         devices[CA_MAX_DEVICES];
    uint32_t                 device_count;
    uint32_t                 default_output_id;
    uint32_t                 default_system_output_id;
    uint32_t                 default_input_id;

    /* System object HAL properties */
    CFRunLoopRef             run_loop;
    UInt32                   process_is_audible;
    UInt32                   sleeping_is_allowed;

    /* Read-only mapped CoreAudioClockSnapshot */
    const CoreAudioClockSnapshot *clock_snap;
    int                      clock_fd;

    /* Asynchronous Mach property listener thread */
    mach_port_t              notify_port;
    bool                     notify_thread_started;

    ca_workgroup_t           workgroup;
    ca_listener_t            listeners[CA_MAX_LISTENERS];
#if defined(__BLOCKS__)
    ca_block_listener_t      block_listeners[CA_MAX_LISTENERS];
#endif
    ca_duck_state_t          duck_states[CA_MAX_DEVICES];
    ca_hog_state_t           hog_states[CA_MAX_DEVICES];
} ca_hal_client_t;

static ca_hal_client_t g_hal = {
    .lock                 = PTHREAD_MUTEX_INITIALIZER,
    .daemon_port          = MACH_PORT_NULL,
    .daemon_connected     = false,
    .client_sample_rate   = CA_DEFAULT_HW_RATE,
    .client_buffer_frames = CA_DEFAULT_FRAMES,
    .local_running        = 0,
    .default_output_id    = 2U,
    .default_system_output_id = 2U,
    .default_input_id     = 2U,
    .run_loop             = NULL,
    .process_is_audible   = 1U,
    .sleeping_is_allowed  = 1U,
    .clock_snap           = NULL,
    .clock_fd             = -1,
    .notify_port          = MACH_PORT_NULL,
};

/* ---- Volume Math ---- */

static float ca_clamp_scalar(float s) {
    if (isnan(s) || s < 0.0f) return 0.0f;
    if (s > 1.0f) return 1.0f;
    return s;
}

static float ca_scalar_to_db(float s) {
    s = ca_clamp_scalar(s);
    if (s <= 1.5848932e-5f) return CA_VOLUME_MIN_DB;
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

/* ---- Mach IPC Transport to coreaudiod ---- */

static mach_port_t ca_ipc_get_daemon_port(void) {
    pthread_mutex_lock(&g_hal.lock);
    if (g_hal.daemon_port != MACH_PORT_NULL) {
        mach_port_t p = g_hal.daemon_port;
        pthread_mutex_unlock(&g_hal.lock);
        return p;
    }
    mach_port_t svc = MACH_PORT_NULL;
    kern_return_t kr = bootstrap_look_up(bootstrap_port, COREAUDIOD_MACH_SERVICE_HAL, &svc);
    if (kr != KERN_SUCCESS || svc == MACH_PORT_NULL) {
        kr = bootstrap_look_up(bootstrap_port, COREAUDIOD_MACH_SERVICE_ALT, &svc);
    }
    if (kr == KERN_SUCCESS && svc != MACH_PORT_NULL) {
        g_hal.daemon_port      = svc;
        g_hal.daemon_connected = true;
    }
    pthread_mutex_unlock(&g_hal.lock);
    return svc;
}

bool ca_ipc_rpc(const ca_mach_req_t *in_req, ca_mach_rep_t *out_rep) {
    mach_port_t svc = ca_ipc_get_daemon_port();
    if (svc == MACH_PORT_NULL) return false;

    mach_port_t reply_port = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply_port) != KERN_SUCCESS) {
        return false;
    }

    ca_mach_req_t req = *in_req;
    req.hdr.msgh_bits        = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.hdr.msgh_size        = sizeof(req);
    req.hdr.msgh_remote_port = svc;
    req.hdr.msgh_local_port  = reply_port;
    req.hdr.msgh_id          = CA_MSG_ID_REQ;

    kern_return_t kr = mach_msg(&req.hdr, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                                sizeof(req), 0, MACH_PORT_NULL, 1500, MACH_PORT_NULL);
    if (kr != KERN_SUCCESS) {
        mach_port_mod_refs(mach_task_self(), reply_port, MACH_PORT_RIGHT_RECEIVE, -1);
        return false;
    }

    typedef struct {
        ca_mach_rep_t     msg;
        mach_msg_trailer_t trailer;
    } ca_rep_rcv_t;

    ca_rep_rcv_t rcv;
    memset(&rcv, 0, sizeof(rcv));
    kr = mach_msg(&rcv.msg.hdr, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                  0, sizeof(rcv), reply_port, 2000, MACH_PORT_NULL);
    mach_port_mod_refs(mach_task_self(), reply_port, MACH_PORT_RIGHT_RECEIVE, -1);
    if (kr != KERN_SUCCESS) return false;

    if (out_rep) *out_rep = rcv.msg;
    return true;
}

bool ca_ipc_port_rpc(uint32_t msg_id, uint32_t op, uint32_t dev_id,
                     uint32_t a0, uint32_t a1, uint32_t a2,
                     mach_port_t send_port, ca_mach_rep_t *out_rep) {
    mach_port_t svc = ca_ipc_get_daemon_port();
    if (svc == MACH_PORT_NULL) return false;

    mach_port_t reply_port = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply_port) != KERN_SUCCESS) {
        return false;
    }

    ca_mach_port_req_t req;
    memset(&req, 0, sizeof(req));
    req.hdr.msgh_bits        = MACH_MSGH_BITS_COMPLEX |
                               MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.hdr.msgh_size        = sizeof(req);
    req.hdr.msgh_remote_port = svc;
    req.hdr.msgh_local_port  = reply_port;
    req.hdr.msgh_id          = msg_id;
    req.body.msgh_descriptor_count = 1;
    req.port_desc.name        = send_port;
    req.port_desc.disposition = (send_port != MACH_PORT_NULL) ? MACH_MSG_TYPE_MAKE_SEND : 0;
    req.port_desc.type        = MACH_MSG_PORT_DESCRIPTOR;
    req.op                    = op;
    req.device_id             = dev_id;
    req.arg0                  = a0;
    req.arg1                  = a1;
    req.arg2                  = a2;

    kern_return_t kr = mach_msg(&req.hdr, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                                sizeof(req), 0, MACH_PORT_NULL, 1500, MACH_PORT_NULL);
    if (kr != KERN_SUCCESS) {
        mach_port_mod_refs(mach_task_self(), reply_port, MACH_PORT_RIGHT_RECEIVE, -1);
        return false;
    }

    typedef struct {
        ca_mach_rep_t      msg;
        mach_msg_trailer_t trailer;
    } ca_rep_rcv_t;

    ca_rep_rcv_t rcv;
    memset(&rcv, 0, sizeof(rcv));
    kr = mach_msg(&rcv.msg.hdr, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                  0, sizeof(rcv), reply_port, 2000, MACH_PORT_NULL);
    mach_port_mod_refs(mach_task_self(), reply_port, MACH_PORT_RIGHT_RECEIVE, -1);
    if (kr != KERN_SUCCESS) return false;

    if (out_rep) *out_rep = rcv.msg;
    return true;
}

/* ---- Read-Only Clock Snapshot Mapping ---- */

static void ca_ensure_clock_mapped_path(const char *path) {
    if (!path || !path[0]) return;
    pthread_mutex_lock(&g_hal.lock);
    if (g_hal.clock_snap != NULL) {
        pthread_mutex_unlock(&g_hal.lock);
        return;
    }
    int fd = open(path, O_RDONLY);
    if (fd >= 0) {
        void *p = mmap(NULL, 4096U, PROT_READ, MAP_SHARED, fd, 0);
        if (p != MAP_FAILED) {
            g_hal.clock_fd   = fd;
            g_hal.clock_snap = (const CoreAudioClockSnapshot *)p;
        } else {
            close(fd);
        }
    }
    pthread_mutex_unlock(&g_hal.lock);
}

const CoreAudioClockSnapshot *ca_hal_get_clock_snapshot(void) {
    if (g_hal.clock_snap) return g_hal.clock_snap;
    ca_mach_req_t req;
    ca_mach_rep_t rep;
    memset(&req, 0, sizeof(req));
    req.op = CA_OP_GET_CLOCK_INFO;
    if (ca_ipc_rpc(&req, &rep) && rep.status == 0) {
        ca_ensure_clock_mapped_path(rep.clock_path);
    }
    return g_hal.clock_snap;
}

/* ---- Device Table Refresh from coreaudiod ---- */

static void ca_populate_fallback_device_locked(void) {
    if (g_hal.device_count > 0) return;
    ca_device_desc_t *d = &g_hal.devices[0];
    memset(d, 0, sizeof(*d));
    d->device_id            = 2U;
    d->out_stream_id        = 3U;
    d->in_stream_id         = 4U;
    d->transport_type       = kAudioDeviceTransportTypeVirtual;
    d->capabilities         = CA_DEV_CAP_OUTPUT | CA_DEV_CAP_INPUT;
    d->nominal_sample_rate  = CA_DEFAULT_HW_RATE;
    d->buffer_frames        = CA_DEFAULT_FRAMES;
    d->latency_frames       = CA_DEFAULT_FRAMES;
    d->safety_offset_frames = CA_DEFAULT_SAFETY_OFFSET;
    d->clock_domain         = 1U;
    d->is_alive             = 1U;
    d->volume_scalar        = 1.0f;
    snprintf(d->name, sizeof(d->name), "EdenOS Virtual Audio");
    snprintf(d->manufacturer, sizeof(d->manufacturer), "EdenOS");
    snprintf(d->uid, sizeof(d->uid), "EdenAudioVirtual:0");
    g_hal.device_count             = 1U;
    g_hal.default_output_id        = 2U;
    g_hal.default_system_output_id = 2U;
    g_hal.default_input_id         = 2U;
}

static void ca_refresh_devices(void) {
    ca_mach_req_t req;
    ca_mach_rep_t rep;
    memset(&req, 0, sizeof(req));
    req.op = CA_OP_GET_DEVICES;

    if (ca_ipc_rpc(&req, &rep) && rep.status == 0 && rep.device_count > 0) {
        ca_mach_req_t dreq;
        ca_mach_rep_t drep;
        memset(&dreq, 0, sizeof(dreq));
        dreq.op = CA_OP_GET_DEFAULTS;
        bool got_def = ca_ipc_rpc(&dreq, &drep) && drep.status == 0;

        pthread_mutex_lock(&g_hal.lock);
        uint32_t cnt = rep.device_count;
        if (cnt > CA_MAX_DEVICES) cnt = CA_MAX_DEVICES;
        g_hal.device_count = cnt;
        for (uint32_t i = 0; i < cnt; i++) {
            g_hal.devices[i] = rep.devices[i];
        }
        if (got_def) {
            g_hal.default_output_id        = drep.u0;
            g_hal.default_system_output_id = drep.u1;
            g_hal.default_input_id         = drep.u2;
        } else if (cnt > 0) {
            g_hal.default_output_id        = g_hal.devices[0].device_id;
            g_hal.default_system_output_id = g_hal.devices[0].device_id;
            g_hal.default_input_id         = g_hal.devices[0].device_id;
        }
        pthread_mutex_unlock(&g_hal.lock);
        return;
    }

    pthread_mutex_lock(&g_hal.lock);
    ca_populate_fallback_device_locked();
    pthread_mutex_unlock(&g_hal.lock);
}

/* ---- Asynchronous Mach Property Listener Thread (Zero Polling) ---- */

void ca_hal_notify_property(AudioObjectID obj_id,
                            AudioObjectPropertySelector sel,
                            AudioObjectPropertyScope scope,
                            AudioObjectPropertyElement elem) {
    ca_listener_t snapshot[CA_MAX_LISTENERS];
    size_t count = 0;
#if defined(__BLOCKS__)
    ca_block_listener_t bsnap[CA_MAX_LISTENERS];
    size_t bcount = 0;
#endif

    pthread_mutex_lock(&g_hal.lock);
    for (size_t i = 0; i < CA_MAX_LISTENERS; i++) {
        ca_listener_t *l = &g_hal.listeners[i];
        if (!l->in_use) continue;
        if (l->obj_id != obj_id) continue;
        bool sel_ok   = (l->addr.mSelector == sel || l->addr.mSelector == kAudioObjectPropertyScopeWildcard);
        bool scope_ok = (l->addr.mScope == scope || l->addr.mScope == kAudioObjectPropertyScopeWildcard);
        bool elem_ok  = (l->addr.mElement == elem || l->addr.mElement == kAudioObjectPropertyElementWildcard);
        if (sel_ok && scope_ok && elem_ok) {
            snapshot[count++] = *l;
        }
    }
#if defined(__BLOCKS__)
    for (size_t i = 0; i < CA_MAX_LISTENERS; i++) {
        ca_block_listener_t *bl = &g_hal.block_listeners[i];
        if (!bl->in_use || !bl->block) continue;
        if (bl->obj_id != obj_id) continue;
        bool sel_ok   = (bl->addr.mSelector == sel || bl->addr.mSelector == kAudioObjectPropertyScopeWildcard);
        bool scope_ok = (bl->addr.mScope == scope || bl->addr.mScope == kAudioObjectPropertyScopeWildcard);
        bool elem_ok  = (bl->addr.mElement == elem || bl->addr.mElement == kAudioObjectPropertyElementWildcard);
        if (sel_ok && scope_ok && elem_ok) {
            bsnap[bcount] = *bl;
            bsnap[bcount].block = Block_copy(bl->block);
            if (bsnap[bcount].queue) {
                dispatch_retain(bsnap[bcount].queue);
            }
            bcount++;
        }
    }
#endif
    pthread_mutex_unlock(&g_hal.lock);

    AudioObjectPropertyAddress fired = { sel, scope, elem };
    for (size_t i = 0; i < count; i++) {
        snapshot[i].proc(obj_id, 1, &fired, snapshot[i].client_data);
    }
#if defined(__BLOCKS__)
    for (size_t i = 0; i < bcount; i++) {
        AudioObjectPropertyListenerBlock blk = bsnap[i].block;
        dispatch_queue_t q = bsnap[i].queue;
        if (!blk) {
            if (q) dispatch_release(q);
            continue;
        }
        if (q) {
            AudioObjectPropertyAddress fired_copy = fired;
            dispatch_async(q, ^{
                blk(1, &fired_copy);
                Block_release(blk);
            });
            dispatch_release(q);
        } else {
            blk(1, &fired);
            Block_release(blk);
        }
    }
#endif
}

static void *ca_notify_thread_main(void *arg) {
    (void)arg;
    mach_port_t port = g_hal.notify_port;
    typedef struct {
        ca_mach_notify_t   msg;
        mach_msg_trailer_t trailer;
    } ca_notify_rcv_t;

    for (;;) {
        ca_notify_rcv_t rcv;
        memset(&rcv, 0, sizeof(rcv));
        kern_return_t kr = mach_msg(&rcv.msg.hdr, MACH_RCV_MSG,
                                    0, sizeof(rcv), port,
                                    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        if (kr != KERN_SUCCESS) break;
        if (rcv.msg.hdr.msgh_id == CA_MSG_ID_NOTIFY) {
            ca_hal_notify_property(rcv.msg.object_id,
                                   rcv.msg.selector,
                                   rcv.msg.scope,
                                   rcv.msg.element);
        }
    }
    return NULL;
}

static void ca_ensure_notify_thread_locked(void) {
    if (g_hal.notify_thread_started) return;
    mach_port_t port = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &port) != KERN_SUCCESS) {
        return;
    }
    g_hal.notify_port = port;
    g_hal.notify_thread_started = true;
    pthread_t th;
    if (pthread_create(&th, NULL, ca_notify_thread_main, NULL) == 0) {
        pthread_detach(th);
    }
    pthread_mutex_unlock(&g_hal.lock);

    ca_mach_rep_t rep;
    (void)ca_ipc_port_rpc(CA_MSG_ID_REG_LISTENER, 0, 0, 0, 0, 0, port, &rep);

    pthread_mutex_lock(&g_hal.lock);
}

/* ---- Lock-Free Internal Helpers Exported to HALEngine.c ---- */

void ca_hal_get_config_atomic(uint32_t *out_rate, uint32_t *out_frames) {
    if (out_rate)   *out_rate   = atomic_load_explicit(&g_hal.client_sample_rate, memory_order_acquire);
    if (out_frames) *out_frames = atomic_load_explicit(&g_hal.client_buffer_frames, memory_order_acquire);
}

void ca_hal_get_config(Float64 *out_rate, UInt32 *out_frames) {
    if (out_rate)   *out_rate   = (Float64)atomic_load_explicit(&g_hal.client_sample_rate, memory_order_acquire);
    if (out_frames) *out_frames = (UInt32)atomic_load_explicit(&g_hal.client_buffer_frames, memory_order_acquire);
}

void ca_hal_set_running(UInt32 running) {
    uint32_t prev = atomic_exchange_explicit(&g_hal.local_running, running ? 1U : 0U, memory_order_acq_rel);
    if (prev != (running ? 1U : 0U)) {
        ca_hal_notify_property(g_hal.default_output_id,
                               kAudioDevicePropertyDeviceIsRunning,
                               kAudioObjectPropertyScopeGlobal,
                               kAudioObjectPropertyElementMain);
    }
}

bool ca_hal_is_valid_device(AudioObjectID dev_id) {
    ca_refresh_devices();
    pthread_mutex_lock(&g_hal.lock);
    bool ok = false;
    for (uint32_t i = 0; i < g_hal.device_count; i++) {
        if (g_hal.devices[i].device_id == dev_id) {
            ok = true;
            break;
        }
    }
    pthread_mutex_unlock(&g_hal.lock);
    return ok;
}

ca_workgroup_t ca_hal_get_workgroup(void) {
    pthread_mutex_lock(&g_hal.lock);
    if (!g_hal.workgroup && os_workgroup_interval_create) {
        g_hal.workgroup = os_workgroup_interval_create("com.eden.audio.io", NULL);
    }
    ca_workgroup_t wg = g_hal.workgroup;
    pthread_mutex_unlock(&g_hal.lock);
    return wg;
}

ca_workgroup_t ca_hal_peek_workgroup(void) {
    return g_hal.workgroup;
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

/* ---- Format Builders ---- */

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

static OSStatus write_prop_cfstring(const char *cstr, UInt32 *ioDataSize, void *outData) {
    if (!ioDataSize) return kAudioHardwareIllegalOperationError;
    if (!outData) {
        *ioDataSize = (UInt32)sizeof(CFStringRef);
        return kAudioHardwareNoError;
    }
    if (*ioDataSize < sizeof(CFStringRef)) {
        return kAudioHardwareBadPropertySizeError;
    }
    CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, cstr ? cstr : "",
                                              kCFStringEncodingUTF8);
    if (!s) return kAudioHardwareUnspecifiedError;
    memcpy(outData, &s, sizeof(s));
    *ioDataSize = (UInt32)sizeof(CFStringRef);
    return kAudioHardwareNoError;
}

static bool lookup_object_locked(AudioObjectID oid, ca_device_desc_t *out_dev,
                                 bool *is_stream, bool *is_in_stream) {
    *is_stream = false;
    *is_in_stream = false;
    for (uint32_t i = 0; i < g_hal.device_count; i++) {
        const ca_device_desc_t *d = &g_hal.devices[i];
        if (d->device_id == oid) {
            if (out_dev) *out_dev = *d;
            return true;
        }
        if (d->out_stream_id && d->out_stream_id == oid) {
            if (out_dev) *out_dev = *d;
            *is_stream = true;
            *is_in_stream = false;
            return true;
        }
        if (d->in_stream_id && d->in_stream_id == oid) {
            if (out_dev) *out_dev = *d;
            *is_stream = true;
            *is_in_stream = true;
            return true;
        }
    }
    return false;
}

/* ---- Property Dispatch ---- */

static OSStatus hal_get_property(AudioObjectID oid,
                                 const AudioObjectPropertyAddress *addr,
                                 UInt32 qualSize,
                                 const void *qualData,
                                 UInt32 *ioSize,
                                 void *outData) {
    if (!addr || !ioSize) return kAudioHardwareIllegalOperationError;

    ca_refresh_devices();

    AudioObjectPropertySelector sel = addr->mSelector;
    AudioObjectPropertyScope    scp = addr->mScope;

    Float64 client_rate = (Float64)atomic_load_explicit(&g_hal.client_sample_rate, memory_order_acquire);
    UInt32  client_frames = (UInt32)atomic_load_explicit(&g_hal.client_buffer_frames, memory_order_acquire);

    if (oid == kAudioObjectSystemObject) {
        if (sel == kAudioObjectPropertyBaseClass) {
            AudioClassID bc = kAudioObjectClassID;
            return write_prop_bytes(&bc, sizeof(bc), ioSize, outData);
        }
        if (sel == kAudioObjectPropertyClass) {
            AudioClassID cls = kAudioSystemObjectClassID;
            return write_prop_bytes(&cls, sizeof(cls), ioSize, outData);
        }
        if (sel == kAudioObjectPropertyOwner) {
            AudioObjectID owner = kAudioObjectUnknown;
            return write_prop_bytes(&owner, sizeof(owner), ioSize, outData);
        }
        if (sel == kAudioObjectPropertyManufacturer) {
            CFStringRef s = CFSTR("EdenOS");
            if (outData && *ioSize >= sizeof(CFStringRef)) CFRetain(s);
            return write_prop_bytes(&s, sizeof(s), ioSize, outData);
        }
        if (sel == kAudioObjectPropertyName) {
            CFStringRef s = CFSTR("EdenOS Audio System");
            if (outData && *ioSize >= sizeof(CFStringRef)) CFRetain(s);
            return write_prop_bytes(&s, sizeof(s), ioSize, outData);
        }
        if (sel == kAudioHardwarePropertyDevices || sel == kAudioObjectPropertyOwnedObjects) {
            AudioDeviceID ids[CA_MAX_DEVICES] = { 0 };
            pthread_mutex_lock(&g_hal.lock);
            uint32_t n = g_hal.device_count;
            for (uint32_t i = 0; i < n; i++) ids[i] = g_hal.devices[i].device_id;
            pthread_mutex_unlock(&g_hal.lock);
            return write_prop_bytes(ids, n * (UInt32)sizeof(AudioDeviceID), ioSize, outData);
        }
        if (sel == kAudioHardwarePropertyDefaultOutputDevice) {
            AudioDeviceID d = g_hal.default_output_id;
            return write_prop_bytes(&d, sizeof(d), ioSize, outData);
        }
        if (sel == kAudioHardwarePropertyDefaultSystemOutputDevice) {
            AudioDeviceID d = g_hal.default_system_output_id;
            return write_prop_bytes(&d, sizeof(d), ioSize, outData);
        }
        if (sel == kAudioHardwarePropertyDefaultInputDevice) {
            AudioDeviceID d = g_hal.default_input_id;
            return write_prop_bytes(&d, sizeof(d), ioSize, outData);
        }
        if (sel == kAudioHardwarePropertyIsInitingOrExiting) {
            UInt32 v = 0;
            return write_prop_bytes(&v, sizeof(v), ioSize, outData);
        }
        if (sel == kAudioHardwarePropertyRunLoop) {
            pthread_mutex_lock(&g_hal.lock);
            CFRunLoopRef rl = g_hal.run_loop;
            if (outData && *ioSize >= sizeof(CFRunLoopRef) && rl) {
                CFRetain(rl);
            }
            pthread_mutex_unlock(&g_hal.lock);
            return write_prop_bytes(&rl, sizeof(rl), ioSize, outData);
        }
        if (sel == kAudioHardwarePropertyProcessIsAudible) {
            pthread_mutex_lock(&g_hal.lock);
            UInt32 v = g_hal.process_is_audible;
            pthread_mutex_unlock(&g_hal.lock);
            return write_prop_bytes(&v, sizeof(v), ioSize, outData);
        }
        if (sel == kAudioHardwarePropertySleepingIsAllowed) {
            pthread_mutex_lock(&g_hal.lock);
            UInt32 v = g_hal.sleeping_is_allowed;
            pthread_mutex_unlock(&g_hal.lock);
            return write_prop_bytes(&v, sizeof(v), ioSize, outData);
        }
        if (sel == kAudioHardwarePropertyTranslateUIDToDevice) {
            if (!outData) {
                *ioSize = (UInt32)sizeof(AudioDeviceID);
                return kAudioHardwareNoError;
            }
            if (qualSize != sizeof(CFStringRef) || !qualData) {
                return kAudioHardwareBadPropertySizeError;
            }
            AudioDeviceID found = kAudioObjectUnknown;
            CFStringRef uid = *(const CFStringRef *)qualData;
            char ubuf[128];
            if (uid && CFStringGetCString(uid, ubuf, sizeof(ubuf), kCFStringEncodingUTF8)) {
                pthread_mutex_lock(&g_hal.lock);
                for (uint32_t i = 0; i < g_hal.device_count; i++) {
                    if (strcmp(g_hal.devices[i].uid, ubuf) == 0) {
                        found = g_hal.devices[i].device_id;
                        break;
                    }
                }
                pthread_mutex_unlock(&g_hal.lock);
            }
            return write_prop_bytes(&found, sizeof(found), ioSize, outData);
        }
        return kAudioHardwareUnknownPropertyError;
    }

    ca_device_desc_t dev;
    bool is_stream = false;
    bool is_in_stream = false;
    pthread_mutex_lock(&g_hal.lock);
    bool found = lookup_object_locked(oid, &dev, &is_stream, &is_in_stream);
    pthread_mutex_unlock(&g_hal.lock);
    if (!found) return kAudioHardwareBadObjectError;

    /* Common properties */
    if (sel == kAudioObjectPropertyBaseClass) {
        AudioClassID bc = kAudioObjectClassID;
        return write_prop_bytes(&bc, sizeof(bc), ioSize, outData);
    }
    if (sel == kAudioObjectPropertyClass) {
        AudioClassID cls = is_stream ? kAudioStreamClassID
                         : (dev.capabilities & CA_DEV_CAP_AGGREGATE) ? kAudioAggregateDeviceClassID
                         : kAudioDeviceClassID;
        return write_prop_bytes(&cls, sizeof(cls), ioSize, outData);
    }
    if (sel == kAudioObjectPropertyOwner) {
        AudioObjectID owner = is_stream ? dev.device_id : kAudioObjectSystemObject;
        return write_prop_bytes(&owner, sizeof(owner), ioSize, outData);
    }
    if (sel == kAudioObjectPropertyManufacturer) {
        return write_prop_cfstring(dev.manufacturer, ioSize, outData);
    }

    /* AudioStream */
    if (is_stream) {
        switch (sel) {
            case kAudioObjectPropertyName: {
                CFStringRef s = is_in_stream ? CFSTR("EdenOS Input Stream") : CFSTR("EdenOS Output Stream");
                if (outData && *ioSize >= sizeof(CFStringRef)) CFRetain(s);
                return write_prop_bytes(&s, sizeof(s), ioSize, outData);
            }
            case kAudioStreamPropertyDirection: {
                UInt32 dir = is_in_stream ? 1U : 0U;
                return write_prop_bytes(&dir, sizeof(dir), ioSize, outData);
            }
            case kAudioStreamPropertyStartingChannel: {
                UInt32 ch = 1U;
                return write_prop_bytes(&ch, sizeof(ch), ioSize, outData);
            }
            case kAudioStreamPropertyVirtualFormat:
            case kAudioStreamPropertyPhysicalFormat: {
                AudioStreamBasicDescription asbd = make_float32_stereo_asbd(client_rate);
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

    /* AudioDevice */
    switch (sel) {
        case kAudioObjectPropertyName:
            return write_prop_cfstring(dev.name, ioSize, outData);
        case kAudioDevicePropertyDeviceUID:
            return write_prop_cfstring(dev.uid, ioSize, outData);
        case kAudioDevicePropertyTransportType:
            return write_prop_bytes(&dev.transport_type, sizeof(UInt32), ioSize, outData);
        case kAudioDevicePropertyDeviceIsAlive:
            return write_prop_bytes(&dev.is_alive, sizeof(UInt32), ioSize, outData);
        case kAudioDevicePropertyDeviceIsRunning:
        case kAudioDevicePropertyDeviceIsRunningSomewhere: {
            UInt32 v = dev.is_running || atomic_load_explicit(&g_hal.local_running, memory_order_acquire);
            return write_prop_bytes(&v, sizeof(v), ioSize, outData);
        }
        case kAudioDevicePropertyHogMode: {
            pid_t hog_pid = (pid_t)-1;
            pthread_mutex_lock(&g_hal.lock);
            for (size_t i = 0; i < CA_MAX_DEVICES; i++) {
                if (g_hal.hog_states[i].active && g_hal.hog_states[i].device_id == oid) {
                    hog_pid = g_hal.hog_states[i].hog_pid;
                    break;
                }
            }
            pthread_mutex_unlock(&g_hal.lock);
            return write_prop_bytes(&hog_pid, sizeof(hog_pid), ioSize, outData);
        }
        case kAudioDevicePropertyNominalSampleRate:
            return write_prop_bytes(&client_rate, sizeof(client_rate), ioSize, outData);
        case kAudioDevicePropertyAvailableNominalSampleRates: {
            AudioValueRange ranges[3] = {
                { 44100.0, 44100.0 }, { 48000.0, 48000.0 }, { 96000.0, 96000.0 }
            };
            return write_prop_bytes(ranges, sizeof(ranges), ioSize, outData);
        }
        case kAudioDevicePropertyBufferFrameSize:
            return write_prop_bytes(&client_frames, sizeof(client_frames), ioSize, outData);
        case kAudioDevicePropertyBufferFrameSizeRange: {
            AudioValueRange rng = { (Float64)CA_MIN_BUFFER_FRAMES, (Float64)CA_MAX_BUFFER_FRAMES };
            return write_prop_bytes(&rng, sizeof(rng), ioSize, outData);
        }
        case kAudioDevicePropertyBufferSize: {
            UInt32 bytes = client_frames * 8U;
            return write_prop_bytes(&bytes, sizeof(bytes), ioSize, outData);
        }
        case kAudioDevicePropertyLatency:
            return write_prop_bytes(&dev.latency_frames, sizeof(UInt32), ioSize, outData);
        case kAudioDevicePropertySafetyOffset:
            return write_prop_bytes(&dev.safety_offset_frames, sizeof(UInt32), ioSize, outData);
        case kAudioDevicePropertyClockDomain:
            return write_prop_bytes(&dev.clock_domain, sizeof(UInt32), ioSize, outData);
        case kAudioDevicePropertyStreams:
        case kAudioObjectPropertyOwnedObjects: {
            AudioStreamID sids[2];
            uint32_t ns = 0;
            if ((scp == kAudioObjectPropertyScopeOutput || scp == kAudioObjectPropertyScopeGlobal) &&
                dev.out_stream_id) {
                sids[ns++] = dev.out_stream_id;
            }
            if ((scp == kAudioObjectPropertyScopeInput || scp == kAudioObjectPropertyScopeGlobal) &&
                dev.in_stream_id) {
                sids[ns++] = dev.in_stream_id;
            }
            return write_prop_bytes(sids, ns * (UInt32)sizeof(AudioStreamID), ioSize, outData);
        }
        case kAudioDevicePropertyStreamConfiguration: {
            bool has_dir = ((scp == kAudioObjectPropertyScopeOutput || scp == kAudioObjectPropertyScopeGlobal) &&
                            (dev.capabilities & CA_DEV_CAP_OUTPUT)) ||
                           (scp == kAudioObjectPropertyScopeInput && (dev.capabilities & CA_DEV_CAP_INPUT));
            if (!has_dir) {
                AudioBufferList empty;
                memset(&empty, 0, sizeof(empty));
                return write_prop_bytes(&empty, (UInt32)offsetof(AudioBufferList, mBuffers), ioSize, outData);
            }
            AudioBufferList abl;
            memset(&abl, 0, sizeof(abl));
            abl.mNumberBuffers = 1;
            abl.mBuffers[0].mNumberChannels = 2;
            abl.mBuffers[0].mDataByteSize   = client_frames * 8U;
            return write_prop_bytes(&abl, sizeof(abl), ioSize, outData);
        }
        case kAudioDevicePropertyStreamFormat: {
            AudioStreamBasicDescription asbd = make_float32_stereo_asbd(client_rate);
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
            Float32 v = ca_clamp_scalar(dev.volume_scalar);
            return write_prop_bytes(&v, sizeof(v), ioSize, outData);
        }
        case kAudioDevicePropertyVolumeDecibels: {
            Float32 db = ca_scalar_to_db(dev.volume_scalar);
            return write_prop_bytes(&db, sizeof(db), ioSize, outData);
        }
        case kAudioDevicePropertyVolumeRangeDecibels: {
            AudioValueRange rng = { (Float64)CA_VOLUME_MIN_DB, (Float64)CA_VOLUME_MAX_DB };
            return write_prop_bytes(&rng, sizeof(rng), ioSize, outData);
        }
        case kAudioDevicePropertyVolumeScalarToDecibels: {
            if (!outData) { *ioSize = (UInt32)sizeof(Float32); return kAudioHardwareNoError; }
            if (*ioSize < sizeof(Float32)) return kAudioHardwareBadPropertySizeError;
            Float32 s = 0.0f; memcpy(&s, outData, sizeof(s));
            Float32 db = ca_scalar_to_db(s);
            memcpy(outData, &db, sizeof(db));
            *ioSize = (UInt32)sizeof(Float32);
            return kAudioHardwareNoError;
        }
        case kAudioDevicePropertyVolumeDecibelsToScalar: {
            if (!outData) { *ioSize = (UInt32)sizeof(Float32); return kAudioHardwareNoError; }
            if (*ioSize < sizeof(Float32)) return kAudioHardwareBadPropertySizeError;
            Float32 db = 0.0f; memcpy(&db, outData, sizeof(db));
            Float32 s = ca_db_to_scalar(db);
            memcpy(outData, &s, sizeof(s));
            *ioSize = (UInt32)sizeof(Float32);
            return kAudioHardwareNoError;
        }
        case kAudioDevicePropertyMute:
            return write_prop_bytes(&dev.mute, sizeof(UInt32), ioSize, outData);
        default:
            return kAudioHardwareUnknownPropertyError;
    }
}

/* ---- Modern AudioObject Public API ---- */

static bool ca_is_valid_object(AudioObjectID inObjectID) {
    if (inObjectID == kAudioObjectSystemObject) return true;
    if (inObjectID == kAudioObjectUnknown) return false;
    ca_refresh_devices();
    bool is_stream = false;
    bool is_in_stream = false;
    pthread_mutex_lock(&g_hal.lock);
    bool found = lookup_object_locked(inObjectID, NULL, &is_stream, &is_in_stream);
    pthread_mutex_unlock(&g_hal.lock);
    return found;
}

Boolean AudioObjectHasProperty(AudioObjectID inObjectID,
                               const AudioObjectPropertyAddress *inAddress) {
    UInt32 sz = 0;
    return hal_get_property(inObjectID, inAddress, 0, NULL, &sz, NULL) == kAudioHardwareNoError;
}

OSStatus AudioObjectIsPropertySettable(AudioObjectID inObjectID,
                                       const AudioObjectPropertyAddress *inAddress,
                                       Boolean *outIsSettable) {
    if (!inAddress || !outIsSettable) return kAudioHardwareIllegalOperationError;
    if (!ca_is_valid_object(inObjectID)) return kAudioHardwareBadObjectError;
    if (!AudioObjectHasProperty(inObjectID, inAddress)) return kAudioHardwareUnknownPropertyError;

    Boolean settable = 0;
    if (inObjectID == kAudioObjectSystemObject) {
        if (inAddress->mSelector == kAudioHardwarePropertyDefaultOutputDevice ||
            inAddress->mSelector == kAudioHardwarePropertyDefaultSystemOutputDevice ||
            inAddress->mSelector == kAudioHardwarePropertyDefaultInputDevice ||
            inAddress->mSelector == kAudioHardwarePropertyRunLoop ||
            inAddress->mSelector == kAudioHardwarePropertyProcessIsAudible ||
            inAddress->mSelector == kAudioHardwarePropertySleepingIsAllowed) {
            settable = 1;
        }
    } else {
        if (inAddress->mSelector == kAudioDevicePropertyNominalSampleRate ||
            inAddress->mSelector == kAudioDevicePropertyBufferFrameSize ||
            inAddress->mSelector == kAudioDevicePropertyVolumeScalar ||
            inAddress->mSelector == kAudioDevicePropertyVolumeDecibels ||
            inAddress->mSelector == kAudioHardwareServiceDeviceProperty_VirtualMainVolume ||
            inAddress->mSelector == kAudioDevicePropertyMute ||
            inAddress->mSelector == kAudioDevicePropertyHogMode) {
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
    if (!inAddress || !ioDataSize || !outData) return kAudioHardwareIllegalOperationError;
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

    ca_refresh_devices();

    if (inObjectID == kAudioObjectSystemObject) {
        if (inAddress->mSelector == kAudioHardwarePropertyRunLoop) {
            if (inDataSize != sizeof(CFRunLoopRef)) return kAudioHardwareBadPropertySizeError;
            CFRunLoopRef new_rl = NULL;
            memcpy(&new_rl, inData, sizeof(new_rl));
            if (new_rl) {
                CFRetain(new_rl);
            }
            pthread_mutex_lock(&g_hal.lock);
            CFRunLoopRef old_rl = g_hal.run_loop;
            g_hal.run_loop = new_rl;
            pthread_mutex_unlock(&g_hal.lock);
            if (old_rl) {
                CFRelease(old_rl);
            }
            return kAudioHardwareNoError;
        }
        if (inAddress->mSelector == kAudioHardwarePropertyProcessIsAudible) {
            if (inDataSize != sizeof(UInt32)) return kAudioHardwareBadPropertySizeError;
            UInt32 v = 0;
            memcpy(&v, inData, sizeof(v));
            v = v ? 1U : 0U;
            pthread_mutex_lock(&g_hal.lock);
            UInt32 prev = g_hal.process_is_audible;
            g_hal.process_is_audible = v;
            pthread_mutex_unlock(&g_hal.lock);
            if (prev != v) {
                ca_hal_notify_property(kAudioObjectSystemObject,
                                       kAudioHardwarePropertyProcessIsAudible,
                                       inAddress->mScope, inAddress->mElement);
            }
            return kAudioHardwareNoError;
        }
        if (inAddress->mSelector == kAudioHardwarePropertySleepingIsAllowed) {
            if (inDataSize != sizeof(UInt32)) return kAudioHardwareBadPropertySizeError;
            UInt32 v = 0;
            memcpy(&v, inData, sizeof(v));
            v = v ? 1U : 0U;
            pthread_mutex_lock(&g_hal.lock);
            UInt32 prev = g_hal.sleeping_is_allowed;
            g_hal.sleeping_is_allowed = v;
            pthread_mutex_unlock(&g_hal.lock);
            if (prev != v) {
                ca_hal_notify_property(kAudioObjectSystemObject,
                                       kAudioHardwarePropertySleepingIsAllowed,
                                       inAddress->mScope, inAddress->mElement);
            }
            return kAudioHardwareNoError;
        }

        uint32_t kind = 0;
        if (inAddress->mSelector == kAudioHardwarePropertyDefaultOutputDevice) kind = CA_DEF_OUTPUT;
        else if (inAddress->mSelector == kAudioHardwarePropertyDefaultSystemOutputDevice) kind = CA_DEF_SYSTEM_OUTPUT;
        else if (inAddress->mSelector == kAudioHardwarePropertyDefaultInputDevice) kind = CA_DEF_INPUT;
        else {
            return AudioObjectHasProperty(inObjectID, inAddress)
                       ? kAudioHardwareIllegalOperationError
                       : kAudioHardwareUnknownPropertyError;
        }

        if (inDataSize < sizeof(AudioDeviceID)) return kAudioHardwareBadPropertySizeError;
        AudioDeviceID target = *(const AudioDeviceID *)inData;
        ca_mach_req_t req;
        ca_mach_rep_t rep;
        memset(&req, 0, sizeof(req));
        req.op        = CA_OP_SET_DEFAULT;
        req.device_id = target;
        req.arg0      = kind;
        if (ca_ipc_rpc(&req, &rep)) {
            if (rep.status != 0) return kAudioHardwareBadDeviceError;
            return kAudioHardwareNoError;
        }
        return kAudioHardwareNoError;
    }

    if (!ca_hal_is_valid_device(inObjectID)) return kAudioHardwareBadObjectError;

    if (inAddress->mSelector == kAudioDevicePropertyHogMode) {
        if (inDataSize != sizeof(pid_t)) return kAudioHardwareBadPropertySizeError;
        pid_t self_pid = getpid();
        bool changed = false;
        pthread_mutex_lock(&g_hal.lock);
        size_t slot = CA_MAX_DEVICES;
        pid_t cur = (pid_t)-1;
        for (size_t i = 0; i < CA_MAX_DEVICES; i++) {
            if (g_hal.hog_states[i].active && g_hal.hog_states[i].device_id == inObjectID) {
                slot = i;
                cur = g_hal.hog_states[i].hog_pid;
                break;
            }
            if (slot == CA_MAX_DEVICES && !g_hal.hog_states[i].active) {
                slot = i;
            }
        }
        pid_t next = cur;
        if (cur == (pid_t)-1) {
            next = self_pid;
        } else if (cur == self_pid) {
            next = (pid_t)-1;
        }
        if (next != cur && slot < CA_MAX_DEVICES) {
            g_hal.hog_states[slot].device_id = inObjectID;
            g_hal.hog_states[slot].hog_pid   = next;
            g_hal.hog_states[slot].active    = (next != (pid_t)-1);
            changed = true;
        }
        pthread_mutex_unlock(&g_hal.lock);
        if (changed) {
            ca_hal_notify_property(inObjectID, kAudioDevicePropertyHogMode,
                                   inAddress->mScope, inAddress->mElement);
        }
        return kAudioHardwareNoError;
    }

    if (inAddress->mSelector == kAudioDevicePropertyNominalSampleRate) {
        if (inDataSize < sizeof(Float64)) return kAudioHardwareBadPropertySizeError;
        Float64 nr = *(const Float64 *)inData;
        if (!is_supported_rate(nr)) return kAudioHardwareUnsupportedOperationError;
        atomic_store_explicit(&g_hal.client_sample_rate, (uint32_t)(nr + 0.5), memory_order_release);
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
        atomic_store_explicit(&g_hal.client_buffer_frames, nf, memory_order_release);
        ca_hal_notify_property(inObjectID, kAudioDevicePropertyBufferFrameSize,
                               inAddress->mScope, inAddress->mElement);
        return kAudioHardwareNoError;
    }

    if (inAddress->mSelector == kAudioDevicePropertyVolumeScalar ||
        inAddress->mSelector == kAudioHardwareServiceDeviceProperty_VirtualMainVolume ||
        inAddress->mSelector == kAudioDevicePropertyVolumeDecibels) {
        if (inDataSize < sizeof(Float32)) return kAudioHardwareBadPropertySizeError;
        Float32 raw = 0.0f;
        memcpy(&raw, inData, sizeof(raw));
        Float32 scalar = (inAddress->mSelector == kAudioDevicePropertyVolumeDecibels)
                             ? ca_db_to_scalar(raw)
                             : ca_clamp_scalar(raw);
        ca_mach_req_t req;
        ca_mach_rep_t rep;
        memset(&req, 0, sizeof(req));
        req.op        = CA_OP_SET_DEVICE_PROP;
        req.device_id = inObjectID;
        req.arg0      = CA_PROP_VOLUME_SCALAR;
        req.farg0     = (double)scalar;
        if (!ca_ipc_rpc(&req, &rep)) {
            ca_hal_notify_property(inObjectID, kAudioDevicePropertyVolumeScalar,
                                   kAudioObjectPropertyScopeOutput, kAudioObjectPropertyElementMain);
        }
        return kAudioHardwareNoError;
    }

    if (inAddress->mSelector == kAudioDevicePropertyMute) {
        if (inDataSize < sizeof(UInt32)) return kAudioHardwareBadPropertySizeError;
        UInt32 m = (*(const UInt32 *)inData) ? 1U : 0U;
        ca_mach_req_t req;
        ca_mach_rep_t rep;
        memset(&req, 0, sizeof(req));
        req.op        = CA_OP_SET_DEVICE_PROP;
        req.device_id = inObjectID;
        req.arg0      = CA_PROP_MUTE;
        req.arg1      = m;
        if (!ca_ipc_rpc(&req, &rep)) {
            ca_hal_notify_property(inObjectID, kAudioDevicePropertyMute,
                                   kAudioObjectPropertyScopeOutput, kAudioObjectPropertyElementMain);
        }
        return kAudioHardwareNoError;
    }

    return AudioObjectHasProperty(inObjectID, inAddress)
               ? kAudioHardwareIllegalOperationError
               : kAudioHardwareUnknownPropertyError;
}

OSStatus AudioObjectAddPropertyListener(AudioObjectID inObjectID,
                                        const AudioObjectPropertyAddress *inAddress,
                                        AudioObjectPropertyListenerProc inListener,
                                        void *inClientData) {
    if (!inAddress || !inListener) return kAudioHardwareIllegalOperationError;
    if (!ca_is_valid_object(inObjectID)) return kAudioHardwareBadObjectError;

    pthread_mutex_lock(&g_hal.lock);
    for (size_t i = 0; i < CA_MAX_LISTENERS; i++) {
        ca_listener_t *l = &g_hal.listeners[i];
        if (l->in_use && l->obj_id == inObjectID &&
            l->addr.mSelector == inAddress->mSelector &&
            l->addr.mScope == inAddress->mScope &&
            l->addr.mElement == inAddress->mElement &&
            l->proc == inListener && l->client_data == inClientData) {
            pthread_mutex_unlock(&g_hal.lock);
            return kAudioHardwareIllegalOperationError;
        }
    }
    for (size_t i = 0; i < CA_MAX_LISTENERS; i++) {
        if (!g_hal.listeners[i].in_use) {
            g_hal.listeners[i].obj_id      = inObjectID;
            g_hal.listeners[i].addr        = *inAddress;
            g_hal.listeners[i].proc        = inListener;
            g_hal.listeners[i].client_data = inClientData;
            g_hal.listeners[i].in_use      = true;
            ca_ensure_notify_thread_locked();
            pthread_mutex_unlock(&g_hal.lock);
            return kAudioHardwareNoError;
        }
    }
    pthread_mutex_unlock(&g_hal.lock);
    return kAudioHardwareUnspecifiedError;
}

OSStatus AudioObjectRemovePropertyListener(AudioObjectID inObjectID,
                                           const AudioObjectPropertyAddress *inAddress,
                                           AudioObjectPropertyListenerProc inListener,
                                           void *inClientData) {
    if (!inAddress || !inListener) return kAudioHardwareIllegalOperationError;
    if (!ca_is_valid_object(inObjectID)) return kAudioHardwareBadObjectError;

    pthread_mutex_lock(&g_hal.lock);
    for (size_t i = 0; i < CA_MAX_LISTENERS; i++) {
        ca_listener_t *l = &g_hal.listeners[i];
        if (l->in_use && l->obj_id == inObjectID &&
            l->addr.mSelector == inAddress->mSelector &&
            l->addr.mScope == inAddress->mScope &&
            l->addr.mElement == inAddress->mElement &&
            l->proc == inListener && l->client_data == inClientData) {
            l->in_use = false;
            pthread_mutex_unlock(&g_hal.lock);
            return kAudioHardwareNoError;
        }
    }
    pthread_mutex_unlock(&g_hal.lock);
    return kAudioHardwareNoError;
}

#if defined(__BLOCKS__)
OSStatus AudioObjectAddPropertyListenerBlock(AudioObjectID inObjectID,
                                             const AudioObjectPropertyAddress *inAddress,
                                             dispatch_queue_t inDispatchQueue,
                                             AudioObjectPropertyListenerBlock inListener) {
    if (!inAddress || !inListener) return kAudioHardwareIllegalOperationError;
    if (!ca_is_valid_object(inObjectID)) return kAudioHardwareBadObjectError;

    pthread_mutex_lock(&g_hal.lock);
    for (size_t i = 0; i < CA_MAX_LISTENERS; i++) {
        ca_block_listener_t *bl = &g_hal.block_listeners[i];
        if (bl->in_use && bl->obj_id == inObjectID &&
            bl->addr.mSelector == inAddress->mSelector &&
            bl->addr.mScope == inAddress->mScope &&
            bl->addr.mElement == inAddress->mElement &&
            bl->queue == inDispatchQueue &&
            (bl->block == inListener || bl->orig_block == (const void *)inListener)) {
            pthread_mutex_unlock(&g_hal.lock);
            return kAudioHardwareIllegalOperationError;
        }
    }
    for (size_t i = 0; i < CA_MAX_LISTENERS; i++) {
        ca_block_listener_t *bl = &g_hal.block_listeners[i];
        if (!bl->in_use) {
            AudioObjectPropertyListenerBlock copied = Block_copy(inListener);
            if (!copied) {
                pthread_mutex_unlock(&g_hal.lock);
                return kAudioHardwareUnspecifiedError;
            }
            if (inDispatchQueue) {
                dispatch_retain(inDispatchQueue);
            }
            bl->obj_id     = inObjectID;
            bl->addr       = *inAddress;
            bl->queue      = inDispatchQueue;
            bl->block      = copied;
            bl->orig_block = (const void *)inListener;
            bl->in_use     = true;
            ca_ensure_notify_thread_locked();
            pthread_mutex_unlock(&g_hal.lock);
            return kAudioHardwareNoError;
        }
    }
    pthread_mutex_unlock(&g_hal.lock);
    return kAudioHardwareUnspecifiedError;
}

OSStatus AudioObjectRemovePropertyListenerBlock(AudioObjectID inObjectID,
                                                const AudioObjectPropertyAddress *inAddress,
                                                dispatch_queue_t inDispatchQueue,
                                                AudioObjectPropertyListenerBlock inListener) {
    if (!inAddress || !inListener) return kAudioHardwareIllegalOperationError;
    if (!ca_is_valid_object(inObjectID)) return kAudioHardwareBadObjectError;

    AudioObjectPropertyListenerBlock to_release = NULL;
    dispatch_queue_t q_to_release = NULL;

    pthread_mutex_lock(&g_hal.lock);
    for (size_t i = 0; i < CA_MAX_LISTENERS; i++) {
        ca_block_listener_t *bl = &g_hal.block_listeners[i];
        if (bl->in_use && bl->obj_id == inObjectID &&
            bl->addr.mSelector == inAddress->mSelector &&
            bl->addr.mScope == inAddress->mScope &&
            bl->addr.mElement == inAddress->mElement &&
            bl->queue == inDispatchQueue &&
            (bl->block == inListener || bl->orig_block == (const void *)inListener)) {
            to_release     = bl->block;
            q_to_release   = bl->queue;
            bl->block      = NULL;
            bl->orig_block = NULL;
            bl->queue      = NULL;
            bl->in_use     = false;
            break;
        }
    }
    pthread_mutex_unlock(&g_hal.lock);

    if (to_release) Block_release(to_release);
    if (q_to_release) dispatch_release(q_to_release);
    return kAudioHardwareNoError;
}
#endif

/* ---- Device Ducking API ---- */

OSStatus AudioDeviceDuck(AudioDeviceID inDevice,
                         Float32 inDuckedLevel,
                         const AudioTimeStamp *inStartTime,
                         Float32 inRampDuration) {
    (void)inStartTime;
    if (inDevice == kAudioObjectUnknown || inDevice == kAudioObjectSystemObject ||
        !ca_hal_is_valid_device(inDevice)) {
        return kAudioHardwareBadDeviceError;
    }

    Float32 clamped_level = ca_clamp_scalar(inDuckedLevel);
    Float32 clamped_ramp = (isnan(inRampDuration) || inRampDuration < 0.0f) ? 0.0f : inRampDuration;

    pthread_mutex_lock(&g_hal.lock);
    size_t slot = CA_MAX_DEVICES;
    for (size_t i = 0; i < CA_MAX_DEVICES; i++) {
        if (g_hal.duck_states[i].active && g_hal.duck_states[i].device_id == inDevice) {
            slot = i;
            break;
        }
        if (slot == CA_MAX_DEVICES && !g_hal.duck_states[i].active) {
            slot = i;
        }
    }
    if (slot < CA_MAX_DEVICES) {
        g_hal.duck_states[slot].device_id     = inDevice;
        g_hal.duck_states[slot].duck_level    = clamped_level;
        g_hal.duck_states[slot].ramp_duration = clamped_ramp;
        g_hal.duck_states[slot].active        = true;
    }
    pthread_mutex_unlock(&g_hal.lock);

    return kAudioHardwareNoError;
}

/* ---- Aggregate Device API ---- */

OSStatus AudioHardwareCreateAggregateDevice(CFDictionaryRef inDescription,
                                            AudioObjectID *outDeviceID) {
    if (!outDeviceID) return kAudioHardwareIllegalOperationError;
    ca_mach_req_t req;
    ca_mach_rep_t rep;
    memset(&req, 0, sizeof(req));
    req.op = CA_OP_CREATE_AGGREGATE;
    snprintf(req.str0, sizeof(req.str0), "EdenOS Aggregate Device");
    if (inDescription) {
        CFStringRef name = (CFStringRef)CFDictionaryGetValue(inDescription, CFSTR("name"));
        if (name && CFGetTypeID(name) == CFStringGetTypeID()) {
            (void)CFStringGetCString(name, req.str0, sizeof(req.str0), kCFStringEncodingUTF8);
        }
    }
    if (!ca_ipc_rpc(&req, &rep) || rep.status != 0) {
        return kAudioHardwareUnspecifiedError;
    }
    *outDeviceID = rep.u0;
    return kAudioHardwareNoError;
}

OSStatus AudioHardwareDestroyAggregateDevice(AudioObjectID inDeviceID) {
    ca_mach_req_t req;
    ca_mach_rep_t rep;
    memset(&req, 0, sizeof(req));
    req.op        = CA_OP_DESTROY_AGGREGATE;
    req.device_id = inDeviceID;
    if (!ca_ipc_rpc(&req, &rep) || rep.status != 0) {
        return kAudioHardwareBadDeviceError;
    }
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
