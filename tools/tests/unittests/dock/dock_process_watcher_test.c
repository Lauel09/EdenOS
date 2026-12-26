/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockProcessWatcher.h"

#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

typedef struct exit_recorder {
    pthread_mutex_t mu;
    pthread_cond_t cv;
    pid_t pids[32];
    int count;
} exit_recorder_t;

static void recorder_init(exit_recorder_t *r) {
    memset(r, 0, sizeof(*r));
    pthread_mutex_init(&r->mu, NULL);
    pthread_cond_init(&r->cv, NULL);
}

static void recorder_destroy(exit_recorder_t *r) {
    pthread_cond_destroy(&r->cv);
    pthread_mutex_destroy(&r->mu);
}

static void on_proc_exit(pid_t pid, void *ctx) {
    exit_recorder_t *r = (exit_recorder_t *)ctx;
    pthread_mutex_lock(&r->mu);
    if (r->count < (int)(sizeof(r->pids) / sizeof(r->pids[0])))
        r->pids[r->count++] = pid;
    pthread_cond_broadcast(&r->cv);
    pthread_mutex_unlock(&r->mu);
}

static int recorder_wait_for_pid(exit_recorder_t *r, pid_t target, int timeout_ms) {
    struct timespec deadline;
    clock_gettime(CLOCK_REALTIME, &deadline);
    deadline.tv_sec += timeout_ms / 1000;
    deadline.tv_nsec += (long)(timeout_ms % 1000) * 1000000L;
    if (deadline.tv_nsec >= 1000000000L) {
        deadline.tv_sec += 1;
        deadline.tv_nsec -= 1000000000L;
    }

    pthread_mutex_lock(&r->mu);
    for (;;) {
        for (int i = 0; i < r->count; i++) {
            if (r->pids[i] == target) {
                pthread_mutex_unlock(&r->mu);
                return 1;
            }
        }
        int rc = pthread_cond_timedwait(&r->cv, &r->mu, &deadline);
        if (rc == ETIMEDOUT) {
            pthread_mutex_unlock(&r->mu);
            return 0;
        }
    }
}

static int recorder_count_pid(exit_recorder_t *r, pid_t target) {
    int n = 0;
    pthread_mutex_lock(&r->mu);
    for (int i = 0; i < r->count; i++) {
        if (r->pids[i] == target)
            n++;
    }
    pthread_mutex_unlock(&r->mu);
    return n;
}

/* Spawn a detached grandchild (non-child of this process, reparented to PID 1)
 * that stays alive until we close go_pipe_wr. Returns grandchild PID. */
static pid_t spawn_non_child_process(int *go_pipe_wr_out) {
    int pid_pipe[2];
    int go_pipe[2];
    assert(pipe(pid_pipe) == 0);
    assert(pipe(go_pipe) == 0);

    pid_t mid = fork();
    assert(mid >= 0);
    if (mid == 0) {
        close(pid_pipe[0]);
        close(go_pipe[1]);
        pid_t grand = fork();
        if (grand < 0)
            _exit(2);
        if (grand == 0) {
            close(pid_pipe[1]);
            char b = 0;
            ssize_t n = read(go_pipe[0], &b, 1);
            (void)n;
            close(go_pipe[0]);
            _exit(0);
        }
        ssize_t w = write(pid_pipe[1], &grand, sizeof(grand));
        (void)w;
        close(pid_pipe[1]);
        close(go_pipe[0]);
        _exit(0);
    }

    close(pid_pipe[1]);
    close(go_pipe[0]);
    pid_t grand = -1;
    ssize_t r = read(pid_pipe[0], &grand, sizeof(grand));
    assert(r == (ssize_t)sizeof(grand));
    close(pid_pipe[0]);

    int st = 0;
    assert(waitpid(mid, &st, 0) == mid);
    assert(grand > 1);
    /* Confirm grand is NOT a direct child (waitpid returns ECHILD). */
    assert(waitpid(grand, &st, WNOHANG) == -1 && errno == ECHILD);

    *go_pipe_wr_out = go_pipe[1];
    return grand;
}

static void test_non_child_note_exit(void) {
    exit_recorder_t rec;
    recorder_init(&rec);
    dock_proc_watcher_t *w = dock_proc_watcher_create(on_proc_exit, &rec);
    assert(w != NULL);

    int go_fd = -1;
    pid_t grand = spawn_non_child_process(&go_fd);

    /* Watch twice to verify deduplication. */
    assert(dock_proc_watcher_watch(w, grand) == 0);
    assert(dock_proc_watcher_is_watching(w, grand) == 1);
    assert(dock_proc_watcher_watch(w, grand) == 0);

    /* Release grandchild so it exits without ever sending us SIGCHLD. */
    close(go_fd);

    assert(recorder_wait_for_pid(&rec, grand, 3000) == 1);
    assert(recorder_count_pid(&rec, grand) == 1);
    assert(dock_proc_watcher_is_watching(w, grand) == 0);

    dock_proc_watcher_destroy(w);
    recorder_destroy(&rec);
    printf("PASS test_non_child_note_exit (grandchild pid=%d)\n", (int)grand);
}

static void test_already_dead_esrch(void) {
    exit_recorder_t rec;
    recorder_init(&rec);
    dock_proc_watcher_t *w = dock_proc_watcher_create(on_proc_exit, &rec);
    assert(w != NULL);

    pid_t dead = fork();
    assert(dead >= 0);
    if (dead == 0)
        _exit(0);
    int st = 0;
    assert(waitpid(dead, &st, 0) == dead);

    /* Watching an already-reaped PID must report ESRCH immediately (return 1)
     * and invoke the exit callback synchronously without leaving it tracked. */
    int rc = dock_proc_watcher_watch(w, dead);
    assert(rc == 1);
    assert(recorder_count_pid(&rec, dead) == 1);
    assert(dock_proc_watcher_is_watching(w, dead) == 0);

    dock_proc_watcher_destroy(w);
    recorder_destroy(&rec);
    printf("PASS test_already_dead_esrch\n");
}

static void test_multiple_non_children_and_invalid_pids(void) {
    exit_recorder_t rec;
    recorder_init(&rec);
    dock_proc_watcher_t *w = dock_proc_watcher_create(on_proc_exit, &rec);
    assert(w != NULL);

    assert(dock_proc_watcher_watch(w, 0) == 0);
    assert(dock_proc_watcher_watch(w, -5) == 0);
    assert(dock_proc_watcher_watch(w, getpid()) == 0);
    assert(dock_proc_watcher_is_watching(w, getpid()) == 0);

    int fds[3];
    pid_t pids[3];
    for (int i = 0; i < 3; i++) {
        pids[i] = spawn_non_child_process(&fds[i]);
        assert(dock_proc_watcher_watch(w, pids[i]) == 0);
        assert(dock_proc_watcher_is_watching(w, pids[i]) == 1);
    }

    for (int i = 2; i >= 0; i--)
        close(fds[i]);

    for (int i = 0; i < 3; i++) {
        assert(recorder_wait_for_pid(&rec, pids[i], 3000) == 1);
        assert(recorder_count_pid(&rec, pids[i]) == 1);
        assert(dock_proc_watcher_is_watching(w, pids[i]) == 0);
    }

    dock_proc_watcher_destroy(w);
    recorder_destroy(&rec);
    printf("PASS test_multiple_non_children_and_invalid_pids\n");
}

int main(void) {
    test_non_child_note_exit();
    test_already_dead_esrch();
    test_multiple_non_children_and_invalid_pids();
    printf("ALL dock_process_watcher_test PASSED\n");
    return 0;
}
