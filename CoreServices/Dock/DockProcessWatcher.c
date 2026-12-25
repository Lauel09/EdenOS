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
#include <unistd.h>

#define DOCK_PROC_WATCH_MAX 64

struct dock_proc_watcher {
    int kq;
    int wake_pipe[2];
    pthread_t thread;
    int thread_started;
    pthread_mutex_t lock;
    int stop;
    dock_proc_exit_cb cb;
    void *ctx;
    pid_t pids[DOCK_PROC_WATCH_MAX];
    int count;
};

static int watcher_find_locked(const dock_proc_watcher_t *w, pid_t pid) {
    for (int i = 0; i < w->count; i++) {
        if (w->pids[i] == pid)
            return i;
    }
    return -1;
}

static void watcher_remove_locked(dock_proc_watcher_t *w, pid_t pid) {
    int idx = watcher_find_locked(w, pid);
    if (idx < 0)
        return;
    w->pids[idx] = w->pids[w->count - 1];
    w->pids[w->count - 1] = 0;
    w->count--;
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
                watcher_remove_locked(w, p);
                if (exited_n < 16)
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

int dock_proc_watcher_watch(dock_proc_watcher_t *w, pid_t pid) {
    if (!w || pid <= 1 || pid == getpid())
        return 0;

    pthread_mutex_lock(&w->lock);
    if (w->stop) {
        pthread_mutex_unlock(&w->lock);
        return 0;
    }
    if (watcher_find_locked(w, pid) >= 0) {
        pthread_mutex_unlock(&w->lock);
        return 0;
    }
    if (w->count >= DOCK_PROC_WATCH_MAX) {
        pthread_mutex_unlock(&w->lock);
        return -1;
    }
    w->pids[w->count++] = pid;

    struct kevent ev;
    EV_SET(&ev, (uintptr_t)pid, EVFILT_PROC, EV_ADD | EV_ENABLE | EV_ONESHOT, NOTE_EXIT, 0, NULL);
    int rc = kevent(w->kq, &ev, 1, NULL, 0, NULL);
    int err = errno;
    if (rc != 0) {
        watcher_remove_locked(w, pid);
        dock_proc_exit_cb cb = w->cb;
        void *ctx = w->ctx;
        pthread_mutex_unlock(&w->lock);
        if (err == ESRCH) {
            if (cb)
                cb(pid, ctx);
            return 1;
        }
        return -1;
    }
    pthread_mutex_unlock(&w->lock);
    return 0;
}

int dock_proc_watcher_is_watching(dock_proc_watcher_t *w, pid_t pid) {
    if (!w || pid <= 1)
        return 0;
    pthread_mutex_lock(&w->lock);
    int found = (watcher_find_locked(w, pid) >= 0) ? 1 : 0;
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
