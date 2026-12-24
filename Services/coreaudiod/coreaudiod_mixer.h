/* SPDX-License-Identifier: MPL-2.0 */
/*
 * coreaudiod_mixer.h -- Real-time mixing engine, exclusive /dev/edenaudio*
 * ownership, lock-free SPSC client slots, speexdsp SRC, and monitor ring.
 */

#ifndef EDEN_COREAUDIOD_MIXER_H
#define EDEN_COREAUDIOD_MIXER_H

#include "coreaudiod_pll.h"
#include "coreaudiod_plugin.h"
#include "coreaudiod_proto.h"

#include <pthread.h>
#include <speex/speex_resampler.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <sys/types.h>

typedef struct {
    bool                  in_use;
    uint32_t              client_id;
    uint32_t              device_id;
    uint32_t              client_sample_rate;
    uint32_t              buffer_frames;
    uint32_t              channels;
    pid_t                 owner_pid;
    mach_port_t           liveness_port; /* client port monitored for DEAD_NAME */
    semaphore_t           wakeup_sem;    /* Mach semaphore signaled every RT quantum */
    char                  shm_path[128];
    int                   shm_fd;
    CoreAudioClientRing  *ring;
    SpeexResamplerState  *resampler;     /* pre-allocated on control thread (0 RT alloc) */
    bool                  need_src;
    bool                  is_running;    /* protected by ctrl_lock; mirrors ring->running */
    _Atomic uint32_t      rt_enabled;    /* 1 once ring & resampler are fully ready */
} ca_client_slot_t;

typedef struct {
    int                   unit;          /* /dev/edenaudio<unit>, or -1 for virtual/agg/plugin */
    int                   fd;
    ca_device_desc_t      desc;
    _Atomic uint32_t      volume_bits;   /* float32 bits */
    _Atomic uint32_t      mute;
    _Atomic uint32_t      running;
    /* Hardware mmap DMA ring (owned exclusively by coreaudiod) */
    uint8_t              *play_dma_ring;
    uint32_t              play_ring_bytes;
    uint32_t              play_period_bytes;
    uint32_t              play_write_off;
    bool                  play_mapped;
    bool                  hw_started;
    bool                  cap_started;
    /* Aggregate sub-devices */
    uint32_t              sub_device_ids[4];
    uint32_t              sub_device_count;
} ca_device_entry_t;

typedef struct {
    pthread_mutex_t         ctrl_lock;   /* control-plane ONLY — NEVER locked on RT thread */
    ca_device_entry_t       devices[CA_MAX_DEVICES];
    uint32_t                device_count;
    uint32_t                default_output_id;
    uint32_t                default_system_output_id;
    uint32_t                default_input_id;
    uint32_t                next_device_id;
    uint32_t                next_client_id;

    ca_client_slot_t        clients[CA_MAX_CLIENTS];

    /* Shared memory regions */
    char                    shm_dir[64];
    char                    clock_shm_path[128];
    int                     clock_shm_fd;
    CoreAudioClockSnapshot *clock_snap;

    char                    monitor_shm_path[128];
    int                     monitor_shm_fd;
    CoreAudioMonitorRing   *monitor_ring;

    /* Loaded AudioServerPlugIn bundles */
    ca_loaded_plugin_t      plugins[4];
    uint32_t                plugin_count;

    /* RT thread state */
    ca_pll_t                pll;
    pthread_t               rt_thread;
    semaphore_t             rt_wake_sem;       /* Mach semaphore to park RT thread when idle */
    _Atomic uint32_t        running_clients;   /* active running clients */
    _Atomic uint32_t        rt_parked;         /* 1 when RT thread is parked / about to park */
    _Atomic uint64_t        ctrl_keepalive_ns; /* brief clock-publish window after ctrl IPC */
    _Atomic uint64_t        rt_wakeup_count;   /* active RT mixing iterations */
    _Atomic uint32_t        rt_stop;
    bool                    rt_started;
    int                     active_hw_dev_idx; /* index into devices[] for primary HW */
} ca_daemon_state_t;

int  ca_mixer_init(ca_daemon_state_t *st, ca_plugin_notify_fn plugin_notify);
void ca_mixer_shutdown(ca_daemon_state_t *st);
void ca_mixer_note_ctrl_activity(ca_daemon_state_t *st, uint64_t duration_ns);

int  ca_mixer_create_client(ca_daemon_state_t *st,
                            uint32_t device_id,
                            uint32_t client_sample_rate,
                            uint32_t buffer_frames,
                            uint32_t channels,
                            pid_t owner_pid,
                            mach_port_t liveness_port,
                            uint32_t *out_client_id,
                            semaphore_t *out_sem,
                            char *out_shm_path,
                            size_t out_shm_cap);

int  ca_mixer_set_client_running(ca_daemon_state_t *st, uint32_t client_id, bool running);
int  ca_mixer_destroy_client(ca_daemon_state_t *st, uint32_t client_id);
void ca_mixer_reap_dead_port(ca_daemon_state_t *st, mach_port_t dead_port);

int  ca_mixer_create_aggregate(ca_daemon_state_t *st, const char *name,
                               uint32_t sub0, uint32_t sub1, uint32_t *out_dev_id);
int  ca_mixer_destroy_aggregate(ca_daemon_state_t *st, uint32_t dev_id);

ca_device_entry_t *ca_mixer_find_device_locked(ca_daemon_state_t *st, uint32_t dev_id);

#endif /* EDEN_COREAUDIOD_MIXER_H */
