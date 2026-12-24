/* SPDX-License-Identifier: MPL-2.0 */
/*
 * coreaudiod.c -- EdenOS multi-client real-time audio LaunchDaemon.
 *
 * Checks in Mach services "com.apple.audio.audiohald" and
 * "com.apple.audio.coreaudiod", owns /dev/edenaudio* exclusively via
 * coreaudiod_mixer, serves AudioObject control-plane Mach IPC, broadcasts
 * asynchronous property listener notifications, and reaps exited clients
 * via MACH_NOTIFY_DEAD_NAME.
 */

#include "coreaudiod_mixer.h"
#include "coreaudiod_plugin.h"
#include "coreaudiod_proto.h"

#include <mach/mach.h>
#include <mach/notify.h>
#include <pthread.h>
#include <servers/bootstrap.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static volatile sig_atomic_t g_stop = 0;
static ca_daemon_state_t     g_state;
static mach_port_t           g_dead_notify_port = MACH_PORT_NULL;

static pthread_mutex_t       g_listener_mu = PTHREAD_MUTEX_INITIALIZER;
static mach_port_t           g_listeners[CA_MAX_LISTENERS_DAEMON];
static uint32_t              g_listener_count = 0;

static void on_signal(int sig) {
    (void)sig;
    g_stop = 1;
}

static inline uint32_t float_to_u32(float f) {
    uint32_t u = 0;
    memcpy(&u, &f, sizeof(u));
    return u;
}

static void request_dead_name(mach_port_t port) {
    if (port == MACH_PORT_NULL || g_dead_notify_port == MACH_PORT_NULL) return;
    mach_port_t prev = MACH_PORT_NULL;
    kern_return_t kr = mach_port_request_notification(
        mach_task_self(), port, MACH_NOTIFY_DEAD_NAME, 0,
        g_dead_notify_port, MACH_MSG_TYPE_MAKE_SEND_ONCE, &prev);
    if (kr == KERN_SUCCESS && prev != MACH_PORT_NULL) {
        mach_port_deallocate(mach_task_self(), prev);
    }
}

static void register_listener_port(mach_port_t port) {
    if (port == MACH_PORT_NULL) return;
    pthread_mutex_lock(&g_listener_mu);
    for (uint32_t i = 0; i < g_listener_count; i++) {
        if (g_listeners[i] == port) {
            pthread_mutex_unlock(&g_listener_mu);
            return;
        }
    }
    if (g_listener_count < CA_MAX_LISTENERS_DAEMON) {
        g_listeners[g_listener_count++] = port;
        request_dead_name(port);
    } else {
        mach_port_deallocate(mach_task_self(), port);
    }
    pthread_mutex_unlock(&g_listener_mu);
}

static void remove_listener_port(mach_port_t port) {
    if (port == MACH_PORT_NULL) return;
    pthread_mutex_lock(&g_listener_mu);
    uint32_t i = 0;
    while (i < g_listener_count) {
        if (g_listeners[i] == port) {
            mach_port_deallocate(mach_task_self(), g_listeners[i]);
            if (i + 1U < g_listener_count) {
                g_listeners[i] = g_listeners[g_listener_count - 1U];
            }
            g_listener_count--;
            continue;
        }
        i++;
    }
    pthread_mutex_unlock(&g_listener_mu);
}

static void broadcast_property_notify(uint32_t obj_id, uint32_t selector,
                                      uint32_t scope, uint32_t element) {
    mach_port_t ports[CA_MAX_LISTENERS_DAEMON];
    uint32_t n = 0;
    pthread_mutex_lock(&g_listener_mu);
    for (uint32_t i = 0; i < g_listener_count; i++) {
        if (mach_port_mod_refs(mach_task_self(), g_listeners[i],
                               MACH_PORT_RIGHT_SEND, +1) == KERN_SUCCESS) {
            ports[n++] = g_listeners[i];
        }
    }
    pthread_mutex_unlock(&g_listener_mu);

    for (uint32_t i = 0; i < n; i++) {
        ca_mach_notify_t msg;
        memset(&msg, 0, sizeof(msg));
        msg.hdr.msgh_bits        = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
        msg.hdr.msgh_size        = sizeof(msg);
        msg.hdr.msgh_remote_port = ports[i];
        msg.hdr.msgh_local_port  = MACH_PORT_NULL;
        msg.hdr.msgh_id          = CA_MSG_ID_NOTIFY;
        msg.object_id            = obj_id;
        msg.selector             = selector;
        msg.scope                = scope;
        msg.element              = element;
        kern_return_t kr = mach_msg(&msg.hdr, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                                    sizeof(msg), 0, MACH_PORT_NULL, 100, MACH_PORT_NULL);
        if (kr == MACH_SEND_INVALID_DEST) {
            remove_listener_port(ports[i]);
        }
        mach_port_deallocate(mach_task_self(), ports[i]);
    }
}

typedef struct {
    ca_mach_req_t            msg;
    mach_msg_audit_trailer_t trailer;
} ca_req_rcv_t;

typedef struct {
    ca_mach_port_req_t       msg;
    mach_msg_audit_trailer_t trailer;
} ca_port_req_rcv_t;

typedef union {
    mach_msg_header_t              hdr;
    ca_req_rcv_t                   req;
    ca_port_req_rcv_t              preq;
    mach_dead_name_notification_t  dead;
} ca_any_rcv_t;

static void send_reply(mach_port_t reply_port, ca_mach_rep_t *rep, mach_port_t sem_port) {
    if (reply_port == MACH_PORT_NULL) return;
    rep->hdr.msgh_bits        = MACH_MSGH_BITS_COMPLEX |
                                MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
    rep->hdr.msgh_size        = sizeof(*rep);
    rep->hdr.msgh_remote_port = reply_port;
    rep->hdr.msgh_local_port  = MACH_PORT_NULL;
    rep->hdr.msgh_id          = CA_MSG_ID_REP;
    rep->body.msgh_descriptor_count = 1;
    rep->sem_port.name        = sem_port;
    rep->sem_port.disposition = (sem_port != MACH_PORT_NULL) ? MACH_MSG_TYPE_COPY_SEND : 0;
    rep->sem_port.type        = MACH_MSG_PORT_DESCRIPTOR;
    (void)mach_msg(&rep->hdr, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                   sizeof(*rep), 0, MACH_PORT_NULL, 1000, MACH_PORT_NULL);
}

static void handle_reg_listener(const ca_port_req_rcv_t *rcv) {
    const ca_mach_port_req_t *req = &rcv->msg;
    ca_mach_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    rep.status = -1;

    if ((req->hdr.msgh_bits & MACH_MSGH_BITS_COMPLEX) != 0 &&
        req->body.msgh_descriptor_count == 1 &&
        req->port_desc.type == MACH_MSG_PORT_DESCRIPTOR &&
        req->port_desc.name != MACH_PORT_NULL) {
        register_listener_port(req->port_desc.name);
        rep.status = 0;
    }
    send_reply(req->hdr.msgh_remote_port, &rep, MACH_PORT_NULL);
}

static void handle_create_client(const ca_port_req_rcv_t *rcv) {
    const ca_mach_port_req_t *req = &rcv->msg;
    ca_mach_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    rep.status = -1;

    mach_port_t live_port = MACH_PORT_NULL;
    if ((req->hdr.msgh_bits & MACH_MSGH_BITS_COMPLEX) != 0 &&
        req->body.msgh_descriptor_count == 1 &&
        req->port_desc.type == MACH_MSG_PORT_DESCRIPTOR &&
        req->port_desc.name != MACH_PORT_NULL) {
        live_port = req->port_desc.name;
        request_dead_name(live_port);
    }

    pid_t pid = 0;
    if (rcv->trailer.msgh_trailer_size >= sizeof(mach_msg_audit_trailer_t)) {
        pid = (pid_t)rcv->trailer.msgh_audit.val[5];
    }

    uint32_t cid = 0;
    semaphore_t sem = MACH_PORT_NULL;
    if (ca_mixer_create_client(&g_state, req->device_id, req->arg0, req->arg1, req->arg2,
                               pid, live_port, &cid, &sem,
                               rep.shm_path, sizeof(rep.shm_path)) == 0) {
        rep.status = 0;
        rep.u0     = cid;
        snprintf(rep.clock_path, sizeof(rep.clock_path), "%s", g_state.clock_shm_path);
        send_reply(req->hdr.msgh_remote_port, &rep, sem);
        return;
    }

    if (live_port != MACH_PORT_NULL) {
        mach_port_deallocate(mach_task_self(), live_port);
    }
    send_reply(req->hdr.msgh_remote_port, &rep, MACH_PORT_NULL);
}

static void handle_simple_req(const ca_req_rcv_t *rcv) {
    const ca_mach_req_t *req = &rcv->msg;
    ca_mach_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    rep.status = 0;

    switch ((ca_ipc_op_t)req->op) {
    case CA_OP_PING:
        rep.u0 = CA_PROTO_VERSION;
        snprintf(rep.clock_path, sizeof(rep.clock_path), "%s", g_state.clock_shm_path);
        break;

    case CA_OP_GET_DEVICES:
        ca_mixer_note_ctrl_activity(&g_state, 500000000ULL);
        pthread_mutex_lock(&g_state.ctrl_lock);
        rep.device_count = g_state.device_count;
        for (uint32_t i = 0; i < g_state.device_count && i < CA_MAX_DEVICES; i++) {
            rep.devices[i] = g_state.devices[i].desc;
            rep.devices[i].is_running = atomic_load_explicit(&g_state.devices[i].running, memory_order_relaxed);
            rep.devices[i].mute       = atomic_load_explicit(&g_state.devices[i].mute, memory_order_relaxed);
        }
        pthread_mutex_unlock(&g_state.ctrl_lock);
        break;

    case CA_OP_GET_DEFAULTS:
        pthread_mutex_lock(&g_state.ctrl_lock);
        rep.u0 = g_state.default_output_id;
        rep.u1 = g_state.default_system_output_id;
        rep.u2 = g_state.default_input_id;
        pthread_mutex_unlock(&g_state.ctrl_lock);
        break;

    case CA_OP_SET_DEFAULT: {
        uint32_t sel = 0;
        pthread_mutex_lock(&g_state.ctrl_lock);
        ca_device_entry_t *dev = ca_mixer_find_device_locked(&g_state, req->device_id);
        if (!dev) {
            rep.status = -1;
        } else if (req->arg0 == CA_DEF_OUTPUT) {
            g_state.default_output_id = req->device_id;
            sel = 'dOut';
        } else if (req->arg0 == CA_DEF_SYSTEM_OUTPUT) {
            g_state.default_system_output_id = req->device_id;
            sel = 'sOut';
        } else if (req->arg0 == CA_DEF_INPUT) {
            g_state.default_input_id = req->device_id;
            sel = 'dIn ';
        } else {
            rep.status = -1;
        }
        pthread_mutex_unlock(&g_state.ctrl_lock);
        if (rep.status == 0 && sel != 0) {
            broadcast_property_notify(1U /* kAudioObjectSystemObject */, sel, 'glob', 0U);
        }
        break;
    }

    case CA_OP_SET_DEVICE_PROP: {
        ca_mixer_note_ctrl_activity(&g_state, 500000000ULL);
        uint32_t notify_sel = 0;
        uint32_t notify_scp = 'outp';
        pthread_mutex_lock(&g_state.ctrl_lock);
        ca_device_entry_t *dev = ca_mixer_find_device_locked(&g_state, req->device_id);
        if (!dev) {
            rep.status = -1;
        } else if (req->arg0 == CA_PROP_VOLUME_SCALAR) {
            float v = (float)req->farg0;
            if (v < 0.0f) v = 0.0f;
            if (v > 1.0f) v = 1.0f;
            dev->desc.volume_scalar = v;
            atomic_store_explicit(&dev->volume_bits, float_to_u32(v), memory_order_release);
            notify_sel = 'volm';
        } else if (req->arg0 == CA_PROP_MUTE) {
            uint32_t m = req->arg1 ? 1U : 0U;
            dev->desc.mute = m;
            atomic_store_explicit(&dev->mute, m, memory_order_release);
            notify_sel = 'mute';
        } else if (req->arg0 == CA_PROP_SAMPLE_RATE) {
            uint32_t sr = (uint32_t)req->farg0;
            if (sr == 44100U || sr == 48000U || sr == 96000U) {
                notify_sel = 'nsrt';
                notify_scp = 'glob';
            } else {
                rep.status = -1;
            }
        } else if (req->arg0 == CA_PROP_BUFFER_FRAMES) {
            if (req->arg1 >= 16U && req->arg1 <= 4096U) {
                dev->desc.buffer_frames = req->arg1;
                notify_sel = 'fsiz';
                notify_scp = 'glob';
            } else {
                rep.status = -1;
            }
        } else {
            rep.status = -1;
        }
        pthread_mutex_unlock(&g_state.ctrl_lock);
        if (rep.status == 0 && notify_sel != 0) {
            broadcast_property_notify(req->device_id, notify_sel, notify_scp, 0U);
            if (notify_sel == 'volm') {
                broadcast_property_notify(req->device_id, 'vmvc', notify_scp, 0U);
                broadcast_property_notify(req->device_id, 'vold', notify_scp, 0U);
            }
        }
        break;
    }

    case CA_OP_START_CLIENT:
        rep.status = ca_mixer_set_client_running(&g_state, req->arg0, true);
        if (rep.status == 0) {
            broadcast_property_notify(req->device_id ? req->device_id : g_state.default_output_id,
                                      'goin', 'glob', 0U);
        }
        break;

    case CA_OP_STOP_CLIENT:
        rep.status = ca_mixer_set_client_running(&g_state, req->arg0, false);
        break;

    case CA_OP_DESTROY_CLIENT:
        rep.status = ca_mixer_destroy_client(&g_state, req->arg0);
        break;

    case CA_OP_CREATE_AGGREGATE: {
        uint32_t agg_id = 0;
        rep.status = ca_mixer_create_aggregate(&g_state, req->str0, req->arg0, req->arg1, &agg_id);
        if (rep.status == 0) {
            rep.u0 = agg_id;
            broadcast_property_notify(1U, 'dev#', 'glob', 0U);
        }
        break;
    }

    case CA_OP_DESTROY_AGGREGATE:
        rep.status = ca_mixer_destroy_aggregate(&g_state, req->device_id);
        if (rep.status == 0) {
            broadcast_property_notify(1U, 'dev#', 'glob', 0U);
        }
        break;

    case CA_OP_GET_CLOCK_INFO:
        ca_mixer_note_ctrl_activity(&g_state, 500000000ULL);
        snprintf(rep.clock_path, sizeof(rep.clock_path), "%s", g_state.clock_shm_path);
        snprintf(rep.shm_path, sizeof(rep.shm_path), "%s", g_state.monitor_shm_path);
        rep.u0 = CA_DEFAULT_HW_RATE;
        rep.u1 = CA_DEFAULT_PERIOD_FRAMES;
        break;

    default:
        rep.status = -1;
        break;
    }

    send_reply(req->hdr.msgh_remote_port, &rep, MACH_PORT_NULL);
}

int main(void) {
    signal(SIGPIPE, SIG_IGN);
    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);

    if (ca_mixer_init(&g_state, broadcast_property_notify) != 0) {
        fprintf(stderr, "coreaudiod: ca_mixer_init failed\n");
        return 1;
    }

    mach_port_t hal_port = MACH_PORT_NULL;
    kern_return_t kr = bootstrap_check_in(bootstrap_port, COREAUDIOD_MACH_SERVICE_HAL, &hal_port);
    if (kr != KERN_SUCCESS || hal_port == MACH_PORT_NULL) {
        fprintf(stderr, "coreaudiod: bootstrap_check_in(%s) failed kr=%d\n",
                COREAUDIOD_MACH_SERVICE_HAL, (int)kr);
        ca_mixer_shutdown(&g_state);
        return 1;
    }

    mach_port_t alt_port = MACH_PORT_NULL;
    (void)bootstrap_check_in(bootstrap_port, COREAUDIOD_MACH_SERVICE_ALT, &alt_port);

    kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &g_dead_notify_port);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "coreaudiod: dead_notify_port alloc failed kr=%d\n", (int)kr);
        ca_mixer_shutdown(&g_state);
        return 1;
    }

    mach_port_t pset = MACH_PORT_NULL;
    kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_PORT_SET, &pset);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "coreaudiod: port set alloc failed kr=%d\n", (int)kr);
        ca_mixer_shutdown(&g_state);
        return 1;
    }

    (void)mach_port_move_member(mach_task_self(), hal_port, pset);
    if (alt_port != MACH_PORT_NULL) {
        (void)mach_port_move_member(mach_task_self(), alt_port, pset);
    }
    (void)mach_port_move_member(mach_task_self(), g_dead_notify_port, pset);

    fprintf(stderr, "coreaudiod: ready service=%s port=%u devices=%u clock=%s monitor=%s\n",
            COREAUDIOD_MACH_SERVICE_HAL, (unsigned)hal_port, g_state.device_count,
            g_state.clock_shm_path, g_state.monitor_shm_path);
    fflush(stderr);

    while (!g_stop) {
        ca_any_rcv_t rcv;
        memset(&rcv, 0, sizeof(rcv));
        kr = mach_msg(&rcv.hdr,
                      MACH_RCV_MSG |
                      MACH_RCV_TRAILER_TYPE(MACH_MSG_TRAILER_FORMAT_0) |
                      MACH_RCV_TRAILER_ELEMENTS(MACH_RCV_TRAILER_AUDIT),
                      0, sizeof(rcv), pset,
                      MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        if (kr != KERN_SUCCESS) {
            if (g_stop) break;
            continue;
        }

        if (rcv.hdr.msgh_id == MACH_NOTIFY_DEAD_NAME) {
            mach_port_t dead = rcv.dead.not_port;
            ca_mixer_reap_dead_port(&g_state, dead);
            remove_listener_port(dead);
            if (dead != MACH_PORT_NULL) {
                mach_port_deallocate(mach_task_self(), dead);
            }
            continue;
        }

        if (rcv.hdr.msgh_id == CA_MSG_ID_REG_LISTENER) {
            handle_reg_listener(&rcv.preq);
        } else if (rcv.hdr.msgh_id == CA_MSG_ID_CREATE_CLIENT) {
            handle_create_client(&rcv.preq);
        } else if (rcv.hdr.msgh_id == CA_MSG_ID_REQ) {
            handle_simple_req(&rcv.req);
        }
    }

    ca_mixer_shutdown(&g_state);
    return 0;
}
