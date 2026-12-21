/* SPDX-License-Identifier: MPL-2.0 */
/*
 * coreaudiod_proto.h -- Shared Mach IPC protocol, lock-free SPSC client ring,
 * seqlock CoreAudioClockSnapshot, and monitor tap ring shared between
 * Services/coreaudiod and Frameworks/CoreAudio.
 */

#ifndef EDEN_COREAUDIOD_PROTO_H
#define EDEN_COREAUDIOD_PROTO_H

#include <mach/mach.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>

#define COREAUDIOD_MACH_SERVICE_HAL  "com.apple.audio.audiohald"
#define COREAUDIOD_MACH_SERVICE_ALT  "com.apple.audio.coreaudiod"

#define COREAUDIOD_SHM_DIR           "/var/run/coreaudiod"
#define COREAUDIOD_SHM_DIR_FALLBACK  "/tmp/coreaudiod"
#define COREAUDIOD_CLOCK_SHM_NAME    "/ca_clk_0"
#define COREAUDIOD_MONITOR_SHM_NAME  "/ca_mon_0"

#define CA_PROTO_VERSION             1U
#define CA_CLOCK_MAGIC               0x4341434CU /* 'CACL' */
#define CA_RING_MAGIC                0x43415249U /* 'CARI' */
#define CA_MONITOR_MAGIC             0x43414D4EU /* 'CAMN' */

#define CA_MAX_DEVICES               16U
#define CA_MAX_CLIENTS               16U
#define CA_MAX_LISTENERS_DAEMON      64U
#define CA_MAX_CHANNELS              2U
#define CA_DEFAULT_HW_RATE           48000U
#define CA_DEFAULT_PERIOD_FRAMES     256U
#define CA_DEFAULT_SAFETY_OFFSET     64U
#define CA_CLIENT_RING_FRAMES        4096U /* power of 2 */
#define CA_CLIENT_RING_MASK          (CA_CLIENT_RING_FRAMES - 1U)
#define CA_MONITOR_RING_FRAMES       65536U /* ~1.36s @ 48kHz, power of 2 */
#define CA_MONITOR_RING_MASK         (CA_MONITOR_RING_FRAMES - 1U)

/* Mach message IDs */
#define CA_MSG_ID_REQ                0x43410001
#define CA_MSG_ID_REP                0x43410002
#define CA_MSG_ID_REG_LISTENER       0x43410003
#define CA_MSG_ID_NOTIFY             0x43410004
#define CA_MSG_ID_CREATE_CLIENT      0x43410005

/* Control-plane opcodes */
typedef enum {
    CA_OP_PING              = 1,
    CA_OP_GET_DEVICES       = 2,
    CA_OP_GET_DEFAULTS      = 3,
    CA_OP_SET_DEFAULT       = 4,
    CA_OP_SET_DEVICE_PROP   = 5,
    CA_OP_CREATE_CLIENT     = 6,
    CA_OP_START_CLIENT      = 7,
    CA_OP_STOP_CLIENT       = 8,
    CA_OP_DESTROY_CLIENT    = 9,
    CA_OP_CREATE_AGGREGATE  = 10,
    CA_OP_DESTROY_AGGREGATE = 11,
    CA_OP_GET_CLOCK_INFO    = 12,
} ca_ipc_op_t;

/* Device property sub-opcodes for CA_OP_SET_DEVICE_PROP */
typedef enum {
    CA_PROP_VOLUME_SCALAR = 1,
    CA_PROP_MUTE          = 2,
    CA_PROP_SAMPLE_RATE   = 3,
    CA_PROP_BUFFER_FRAMES = 4,
} ca_prop_op_t;

/* Default-device selector for CA_OP_SET_DEFAULT */
typedef enum {
    CA_DEF_OUTPUT        = 1,
    CA_DEF_SYSTEM_OUTPUT = 2,
    CA_DEF_INPUT         = 3,
} ca_default_kind_t;

/* Device descriptor returned by CA_OP_GET_DEVICES */
typedef struct {
    uint32_t device_id;
    uint32_t out_stream_id;
    uint32_t in_stream_id;
    uint32_t transport_type;
    uint32_t capabilities;        /* bit0=out, bit1=in, bit2=aggregate, bit3=plugin */
    uint32_t nominal_sample_rate;
    uint32_t buffer_frames;
    uint32_t latency_frames;
    uint32_t safety_offset_frames;
    uint32_t clock_domain;
    uint32_t is_alive;
    uint32_t is_running;
    uint32_t mute;
    float    volume_scalar;
    char     name[64];
    char     manufacturer[64];
    char     uid[64];
} ca_device_desc_t;

#define CA_DEV_CAP_OUTPUT    (1U << 0)
#define CA_DEV_CAP_INPUT     (1U << 1)
#define CA_DEV_CAP_AGGREGATE (1U << 2)
#define CA_DEV_CAP_PLUGIN    (1U << 3)

/* ---- Shared read-only CoreAudioClockSnapshot (4096-byte page, seqlock) ---- */
typedef struct {
    uint32_t         magic;
    uint32_t         version;
    _Atomic uint64_t seq;                 /* odd = writer active, even = consistent */
    uint64_t         host_time_ticks;     /* mach_absolute_time() ticks */
    uint64_t         host_time_ns;
    uint64_t         sample_time;         /* monotonic hardware frame count */
    double           nominal_sample_rate; /* e.g. 48000.0 */
    double           rate_scalar;         /* 2nd-order PLL smoothed rate scalar */
    uint64_t         zero_timestamp_host;
    uint64_t         zero_timestamp_sample;
    uint32_t         period_frames;
    uint32_t         device_latency_frames;
    uint32_t         safety_offset_frames;
    uint32_t         hw_running;
    uint64_t         xrun_count;
    uint64_t         mix_cycles;
    uint32_t         hw_device_count;
    uint32_t         reserved;
} CoreAudioClockSnapshot;

/* ---- Lock-free SPSC shared memory ring per active client ---- */
typedef struct {
    /* Cache line 0: immutable / control-plane metadata */
    uint32_t         magic;
    uint32_t         version;
    uint32_t         client_id;
    uint32_t         device_id;
    uint32_t         channels;
    uint32_t         ring_frames;
    uint32_t         period_frames;
    uint32_t         client_sample_rate;
    _Atomic uint32_t active;
    _Atomic uint32_t running;
    _Atomic uint32_t mute;
    _Atomic uint32_t volume_bits; /* float32 bits */
    _Atomic uint64_t client_xruns;
    _Atomic uint64_t daemon_xruns;
    uint8_t          _pad0[8];

    /* Cache line 1 (64B aligned): Output SPSC (client -> daemon) + target timestamp */
    _Alignas(64) _Atomic uint32_t out_write_idx;
    _Atomic uint32_t              out_read_idx;
    _Atomic uint64_t              target_sample_time;
    _Atomic uint64_t              target_host_time;
    _Atomic uint64_t              target_rate_bits; /* double bit pattern */
    _Atomic uint64_t              wakeup_seq;
    uint8_t                       _pad1[24];

    /* Cache line 2 (64B aligned): Input SPSC (daemon -> client) */
    _Alignas(64) _Atomic uint32_t in_write_idx;
    _Atomic uint32_t              in_read_idx;
    uint8_t                       _pad2[56];

    /* Interleaved Float32 PCM payload */
    _Alignas(64) float out_pcm[CA_CLIENT_RING_FRAMES * CA_MAX_CHANNELS];
    _Alignas(64) float in_pcm[CA_CLIENT_RING_FRAMES * CA_MAX_CHANNELS];
} CoreAudioClientRing;

/* ---- Lock-free monitor tap ring (post-mix output for verification/loopback) ---- */
typedef struct {
    uint32_t         magic;
    uint32_t         version;
    uint32_t         sample_rate;
    uint32_t         channels;
    uint32_t         ring_frames;
    _Atomic uint32_t active_clients;
    _Atomic uint64_t write_frames;
    _Atomic uint64_t xruns;
    _Alignas(64) float pcm[CA_MONITOR_RING_FRAMES * CA_MAX_CHANNELS];
} CoreAudioMonitorRing;

/* ---- Mach IPC wire messages ---- */

/* Simple control request (no port descriptors) */
typedef struct {
    mach_msg_header_t hdr;
    uint32_t          op;
    uint32_t          device_id;
    uint32_t          arg0;
    uint32_t          arg1;
    uint32_t          arg2;
    uint32_t          arg3;
    double            farg0;
    char              str0[64];
} ca_mach_req_t;

/* Complex request carrying a Mach port (for CA_MSG_ID_REG_LISTENER or CA_MSG_ID_CREATE_CLIENT) */
typedef struct {
    mach_msg_header_t          hdr;
    mach_msg_body_t            body;
    mach_msg_port_descriptor_t port_desc;
    uint32_t                   op;
    uint32_t                   device_id;
    uint32_t                   arg0; /* sample_rate or pid */
    uint32_t                   arg1; /* buffer_frames */
    uint32_t                   arg2; /* channels */
    uint32_t                   arg3;
} ca_mach_port_req_t;

/* Reply message (complex, carries optional semaphore port + inline payload) */
typedef struct {
    mach_msg_header_t          hdr;
    mach_msg_body_t            body;
    mach_msg_port_descriptor_t sem_port;
    int32_t                    status;
    uint32_t                   u0;
    uint32_t                   u1;
    uint32_t                   u2;
    uint32_t                   u3;
    char                       shm_path[128];
    char                       clock_path[128];
    uint32_t                   device_count;
    ca_device_desc_t           devices[CA_MAX_DEVICES];
} ca_mach_rep_t;

/* Asynchronous property change notification (daemon -> client listener port) */
typedef struct {
    mach_msg_header_t hdr;
    uint32_t          object_id;
    uint32_t          selector;
    uint32_t          scope;
    uint32_t          element;
} ca_mach_notify_t;

/* Inline helper: lock-free seqlock read of CoreAudioClockSnapshot */
static inline bool ca_clock_snapshot_read(const CoreAudioClockSnapshot *snap,
                                          CoreAudioClockSnapshot *out) {
    if (!snap || !out || snap->magic != CA_CLOCK_MAGIC) return false;
    for (int tries = 0; tries < 8; tries++) {
        uint64_t s1 = atomic_load_explicit(&snap->seq, memory_order_acquire);
        if (s1 & 1ULL) continue;
        *out = *snap;
        atomic_thread_fence(memory_order_acquire);
        uint64_t s2 = atomic_load_explicit(&snap->seq, memory_order_acquire);
        if (s1 == s2) return true;
    }
    return false;
}

#endif /* EDEN_COREAUDIOD_PROTO_H */
