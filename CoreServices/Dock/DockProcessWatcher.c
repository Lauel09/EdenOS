/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockProcessWatcher.h"

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/event.h>
#include <sys/sysctl.h>
#include <unistd.h>

#define DOCK_PROC_WATCH_MAX 64

typedef struct dock_proc_entry {
    pid_t pid;
    int has_start_time;
    int64_t start_sec;
    int32_t start_usec;
} dock_proc_entry_t;

struct dock_proc_watcher {
    int kq;
    int wake_pipe[2];
    pthread_t thread;
    int thread_started;
    pthread_mutex_t lock;
    int stop;
    dock_proc_exit_cb cb;
    void *ctx;
    dock_proc_probe_fn probe_fn;
    void *probe_ctx;
    dock_proc_entry_t active[DOCK_PROC_WATCH_MAX];
    int active_count;
    dock_proc_entry_t dead[DOCK_PROC_WATCH_MAX];
    int dead_count;
};

static int default_proc_probe(pid_t pid, dock_proc_identity_t *out, void *ctx) {
    (void)ctx;
    if (!out)
        return -1;
    memset(out, 0, sizeof(*out));
    if (pid <= 1)
        return 0;

    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PID, (int)pid};
    struct kinfo_proc kp;
    memset(&kp, 0, sizeof(kp));
    size_t sz = sizeof(kp);
    if (sysctl(mib, 4, &kp, &sz, NULL, 0) != 0 || sz < sizeof(kp) || kp.kp_proc.p_pid != pid) {
        out->alive = 0;
        return 0;
    }

    out->has_start_time = 1;
    out->start_sec = (int64_t)kp.kp_proc.p_starttime.tv_sec;
    out->start_usec = (int32_t)kp.kp_proc.p_starttime.tv_usec;
    out->alive = (kp.kp_proc.p_stat != SZOMB) ? 1 : 0;
    return 0;
}

static int find_entry(const dock_proc_entry_t *arr, int count, pid_t pid) {
    for (int i = 0; i < count; i++) {
        if (arr[i].pid == pid)
            return i;
    }
    return -1;
}

static void remove_entry_at(dock_proc_entry_t *arr, int *count, int idx) {
    if (idx < 0 || idx >= *count)
        return;
    arr[idx] = arr[*count - 1];
    memset(&arr[*count - 1], 0, sizeof(arr[*count - 1]));
    (*count)--;
}

static void record_dead_locked(dock_proc_watcher_t *w, const dock_proc_entry_t *ent) {
    int idx = find_entry(w->dead, w->dead_count, ent->pid);
    if (idx >= 0) {
        w->dead[idx] = *ent;
        return;
    }
    if (w->dead_count >= DOCK_PROC_WATCH_MAX) {
        memmove(&w->dead[0], &w->dead[1], (size_t)(DOCK_PROC_WATCH_MAX - 1) * sizeof(w->dead[0]));
        w->dead_count = DOCK_PROC_WATCH_MAX - 1;
    }
    w->dead[w->dead_count++] = *ent;
}

static int probe_process(dock_proc_probe_fn fn, void *ctx, pid_t pid, dock_proc_identity_t *out) {
    if (fn)
        return fn(pid, out, ctx);
    return default_proc_probe(pid, out, NULL);
}

static int is_same_process_instance(const dock_proc_entry_t *dead_ent,
                                    const dock_proc_identity_t *live_id) {
    if (!dead_ent->has_start_time || !live_id->has_start_time)
        return 0;
    return (dead_ent->start_sec == live_id->start_sec &&
            dead_ent->start_usec == live_id->start_usec);
}

static void *watcher_thread_main(void *arg) {
    dock_proc_watcher_t *w = (dock_proc_watcher_t *)arg;
    struct kevent events[16];

    for (;;) {
        int n = kevent(w->kq, NULL, 0, events, 16, NULL);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            break;
        }
        int should_stop = 0;
        pid_t exited[16];
        int exited_n = 0;

        pthread_mutex_lock(&w->lock);
        for (int i = 0; i < n; i++) {
            if (events[i].filter == EVFILT_READ && (int)events[i].ident == w->wake_pipe[0]) {
                char drain[32];
                while (read(w->wake_pipe[0], drain, sizeof(drain)) > 0) {
                }
                if (w->stop)
                    should_stop = 1;
            } else if (events[i].filter == EVFILT_PROC && (events[i].fflags & NOTE_EXIT) != 0) {
                pid_t p = (pid_t)events[i].ident;
                dock_proc_entry_t dead_ent;
                memset(&dead_ent, 0, sizeof(dead_ent));
                dead_ent.pid = p;
                int aidx = find_entry(w->active, w->active_count, p);
                if (aidx >= 0) {
                    dead_ent = w->active[aidx];
                    remove_entry_at(w->active, &w->active_count, aidx);
                }
                int already_dead = (find_entry(w->dead, w->dead_count, p) >= 0);
                record_dead_locked(w, &dead_ent);
                if (!already_dead && exited_n < 16)
                    exited[exited_n++] = p;
            }
        }
        if (w->stop)
            should_stop = 1;
        dock_proc_exit_cb cb = w->cb;
        void *ctx = w->ctx;
        pthread_mutex_unlock(&w->lock);

        for (int i = 0; i < exited_n; i++) {
            if (cb)
                cb(exited[i], ctx);
        }
        if (should_stop)
            break;
    }
    return NULL;
}

dock_proc_watcher_t *dock_proc_watcher_create(dock_proc_exit_cb cb, void *ctx) {
    dock_proc_watcher_t *w = (dock_proc_watcher_t *)calloc(1, sizeof(*w));
    if (!w)
        return NULL;
    w->kq = -1;
    w->wake_pipe[0] = -1;
    w->wake_pipe[1] = -1;
    w->cb = cb;
    w->ctx = ctx;
    pthread_mutex_init(&w->lock, NULL);

    w->kq = kqueue();
    if (w->kq < 0)
        goto fail;
    (void)fcntl(w->kq, F_SETFD, FD_CLOEXEC);

    if (pipe(w->wake_pipe) != 0)
        goto fail;
    for (int i = 0; i < 2; i++) {
        (void)fcntl(w->wake_pipe[i], F_SETFD, FD_CLOEXEC);
        int fl = fcntl(w->wake_pipe[i], F_GETFL, 0);
        if (fl >= 0)
            (void)fcntl(w->wake_pipe[i], F_SETFL, fl | O_NONBLOCK);
    }

    struct kevent ev;
    EV_SET(&ev, (uintptr_t)w->wake_pipe[0], EVFILT_READ, EV_ADD | EV_ENABLE, 0, 0, NULL);
    if (kevent(w->kq, &ev, 1, NULL, 0, NULL) != 0)
        goto fail;

    if (pthread_create(&w->thread, NULL, watcher_thread_main, w) != 0)
        goto fail;
    w->thread_started = 1;
    return w;

fail:
    dock_proc_watcher_destroy(w);
    return NULL;
}

void dock_proc_watcher_set_probe(dock_proc_watcher_t *w, dock_proc_probe_fn probe, void *ctx) {
    if (!w)
        return;
    pthread_mutex_lock(&w->lock);
    w->probe_fn = probe;
    w->probe_ctx = ctx;
    pthread_mutex_unlock(&w->lock);
}

int dock_proc_watcher_watch(dock_proc_watcher_t *w, pid_t pid) {
    if (!w || pid <= 1 || pid == getpid())
        return 0;

    pthread_mutex_lock(&w->lock);
    if (w->stop) {
        pthread_mutex_unlock(&w->lock);
        return 0;
    }
    if (find_entry(w->active, w->active_count, pid) >= 0) {
        pthread_mutex_unlock(&w->lock);
        return 0;
    }

    dock_proc_probe_fn pfn = w->probe_fn;
    void *pctx = w->probe_ctx;
    int didx = find_entry(w->dead, w->dead_count, pid);
    dock_proc_entry_t dead_snap;
    memset(&dead_snap, 0, sizeof(dead_snap));
    if (didx >= 0)
        dead_snap = w->dead[didx];
    pthread_mutex_unlock(&w->lock);

    /* Probe outside the lock so sysctl never stalls the kqueue thread. */
    dock_proc_identity_t id;
    memset(&id, 0, sizeof(id));
    int probe_ok = (probe_process(pfn, pctx, pid, &id) == 0);

    pthread_mutex_lock(&w->lock);
    if (w->stop || find_entry(w->active, w->active_count, pid) >= 0) {
        pthread_mutex_unlock(&w->lock);
        return 0;
    }

    didx = find_entry(w->dead, w->dead_count, pid);
    if (didx >= 0) {
        /* Still suppressed unless PID was reused by a live process with a new start time. */
        if (!probe_ok || !id.alive || is_same_process_instance(&w->dead[didx], &id)) {
            pthread_mutex_unlock(&w->lock);
            return 0;
        }
        /* PID reuse detected: drop dead suppression and watch the new live process. */
        remove_entry_at(w->dead, &w->dead_count, didx);
    } else if (probe_ok && !id.alive) {
        /* Process is already dead/zombie on first observation: record and signal ONCE. */
        dock_proc_entry_t dead_ent;
        memset(&dead_ent, 0, sizeof(dead_ent));
        dead_ent.pid = pid;
        dead_ent.has_start_time = id.has_start_time;
        dead_ent.start_sec = id.start_sec;
        dead_ent.start_usec = id.start_usec;
        record_dead_locked(w, &dead_ent);
        dock_proc_exit_cb cb = w->cb;
        void *cb_ctx = w->ctx;
        pthread_mutex_unlock(&w->lock);
        if (cb)
            cb(pid, cb_ctx);
        return 1;
    }

    if (w->active_count >= DOCK_PROC_WATCH_MAX) {
        pthread_mutex_unlock(&w->lock);
        return -1;
    }

    dock_proc_entry_t ent;
    memset(&ent, 0, sizeof(ent));
    ent.pid = pid;
    if (probe_ok) {
        ent.has_start_time = id.has_start_time;
        ent.start_sec = id.start_sec;
        ent.start_usec = id.start_usec;
    }
    w->active[w->active_count++] = ent;

    struct kevent ev;
    EV_SET(&ev, (uintptr_t)pid, EVFILT_PROC, EV_ADD | EV_ENABLE | EV_ONESHOT, NOTE_EXIT, 0, NULL);
    int rc = kevent(w->kq, &ev, 1, NULL, 0, NULL);
    int err = errno;
    if (rc != 0) {
        int aidx = find_entry(w->active, w->active_count, pid);
        if (aidx >= 0)
            remove_entry_at(w->active, &w->active_count, aidx);
        if (err == ESRCH) {
            int already_dead = (find_entry(w->dead, w->dead_count, pid) >= 0);
            record_dead_locked(w, &ent);
            dock_proc_exit_cb cb = w->cb;
            void *cb_ctx = w->ctx;
            pthread_mutex_unlock(&w->lock);
            if (!already_dead) {
                if (cb)
                    cb(pid, cb_ctx);
                return 1;
            }
            return 0;
        }
        pthread_mutex_unlock(&w->lock);
        return -1;
    }
    pthread_mutex_unlock(&w->lock);
    return 0;
}

void dock_proc_watcher_sync_pids(dock_proc_watcher_t *w, const pid_t *pids, int count) {
    if (!w)
        return;

    /* Prune dead entries no longer present in the live window list so future
     * PID reuse never sees stale suppression state. */
    pthread_mutex_lock(&w->lock);
    for (int i = 0; i < w->dead_count;) {
        int still_listed = 0;
        for (int j = 0; j < count; j++) {
            if (pids && pids[j] == w->dead[i].pid) {
                still_listed = 1;
                break;
            }
        }
        if (!still_listed) {
            remove_entry_at(w->dead, &w->dead_count, i);
        } else {
            i++;
        }
    }
    pthread_mutex_unlock(&w->lock);

    for (int i = 0; i < count; i++) {
        if (pids && pids[i] > 1)
            (void)dock_proc_watcher_watch(w, pids[i]);
    }
}

int dock_proc_watcher_is_watching(dock_proc_watcher_t *w, pid_t pid) {
    if (!w || pid <= 1)
        return 0;
    pthread_mutex_lock(&w->lock);
    int found = (find_entry(w->active, w->active_count, pid) >= 0) ? 1 : 0;
    pthread_mutex_unlock(&w->lock);
    return found;
}

int dock_proc_watcher_is_dead_suppressed(dock_proc_watcher_t *w, pid_t pid) {
    if (!w || pid <= 1)
        return 0;
    pthread_mutex_lock(&w->lock);
    int found = (find_entry(w->dead, w->dead_count, pid) >= 0) ? 1 : 0;
    pthread_mutex_unlock(&w->lock);
    return found;
}

void dock_proc_watcher_destroy(dock_proc_watcher_t *w) {
    if (!w)
        return;
    pthread_mutex_lock(&w->lock);
    w->stop = 1;
    pthread_mutex_unlock(&w->lock);

    if (w->wake_pipe[1] >= 0) {
        char b = 1;
        (void)write(w->wake_pipe[1], &b, 1);
    }
    if (w->thread_started) {
        pthread_join(w->thread, NULL);
        w->thread_started = 0;
    }
    if (w->wake_pipe[0] >= 0)
        close(w->wake_pipe[0]);
    if (w->wake_pipe[1] >= 0)
        close(w->wake_pipe[1]);
    if (w->kq >= 0)
        close(w->kq);
    pthread_mutex_destroy(&w->lock);
    free(w);
}
