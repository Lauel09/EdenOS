/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * fsevents_flush_test.c
 *
 * Compares FSEventStreamFlushSync callback placement and blocking for
 * dispatch-queue and run-loop streams. Run one case per invocation so a
 * harness can distinguish a hang from an incorrect result.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <CoreServices/CoreServices.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static char g_queue_key;

typedef struct {
    pthread_mutex_t mu;
    pthread_cond_t cv;

    FSEventStreamRef stream;
    dispatch_queue_t queue;
    CFRunLoopRef loop;
    pthread_t runloop_tid;
    pthread_t flush_tid;
    int flush_tid_set;

    int runloop_ready;
    int runloop_go;
    int runloop_stop;

    int cb_started;
    int cb_done;
    int release_cb;
    int cb_count;
    int cb_depth;
    int cb_max_depth;
    int cb_on_target;
    int cb_is_flush_thread;
    int cb_finished_before_flush_return;

    int flush_started;
    int flush_done;
    int flush_returned_inside;
    int do_flush_inside;
    int flush_did_run;

    int block_callback;
    int on_runloop;
    int armed;
    int gate_entered;
    int gate_release;
    int order_mode;
    int inside_two;
    int delay_callback;
    char order[8];
    int order_len;
    int seen_at_return;
    char dir[PATH_MAX];
} test_ctx_t;

static int64_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static void put_file(const char *path) {
    int fd = open(path, O_CREAT | O_WRONLY | O_TRUNC, 0644);
    if (fd >= 0) {
        ssize_t n = write(fd, "x", 1);
        (void)n;
        close(fd);
    }
}

static void callback(ConstFSEventStreamRef streamRef, void *info, size_t numEvents,
                     void *eventPaths, const FSEventStreamEventFlags flags[],
                     const FSEventStreamEventId ids[]) {
    (void)flags;
    (void)ids;
    test_ctx_t *c = info;
    int do_flush = 0;
    int make_e1 = 0;
    int block;

    pthread_mutex_lock(&c->mu);
    if (!c->armed) {
        pthread_mutex_unlock(&c->mu);
        return;
    }
    if (c->order_mode) {
        char **paths = (char **)eventPaths;
        for (size_t i = 0; i < numEvents; i++) {
            const char *base = strrchr(paths[i], '/');
            base = base ? base + 1 : paths[i];
            if (base[0] == 'e' && base[1] >= '0' && base[1] <= '3' && base[2] == '\0' &&
                c->order_len < 7) {
                c->order[c->order_len++] = base[1];
                c->order[c->order_len] = '\0';
            }
        }
        pthread_cond_broadcast(&c->cv);
    }
    c->cb_count++;
    c->cb_depth++;
    if (c->cb_depth > c->cb_max_depth)
        c->cb_max_depth = c->cb_depth;
    if (c->on_runloop)
        c->cb_on_target = pthread_equal(pthread_self(), c->runloop_tid);
    else
        c->cb_on_target = dispatch_get_specific(&g_queue_key) != NULL;
    c->cb_is_flush_thread = c->flush_tid_set && pthread_equal(pthread_self(), c->flush_tid);
    c->cb_started = 1;
    pthread_cond_broadcast(&c->cv);
    if (c->do_flush_inside && !c->flush_did_run) {
        c->flush_did_run = 1;
        do_flush = 1;
    }
    if (c->inside_two && !c->flush_did_run) {
        c->flush_did_run = 1;
        make_e1 = 1;
    }
    block = c->block_callback;
    if (!do_flush && block) {
        while (!c->release_cb)
            pthread_cond_wait(&c->cv, &c->mu);
    }
    pthread_mutex_unlock(&c->mu);

    if (make_e1) {
        char e1[PATH_MAX];
        snprintf(e1, sizeof(e1), "%s/e1", c->dir);
        put_file(e1);
        FSEventStreamFlushSync((FSEventStreamRef)streamRef);
        pthread_mutex_lock(&c->mu);
        c->seen_at_return = c->order_len;
        c->flush_returned_inside = 1;
        pthread_cond_broadcast(&c->cv);
        pthread_mutex_unlock(&c->mu);
    }
    if (do_flush) {
        FSEventStreamFlushSync((FSEventStreamRef)streamRef);
        pthread_mutex_lock(&c->mu);
        c->flush_returned_inside = 1;
        pthread_mutex_unlock(&c->mu);
    }

    if (block || c->delay_callback) {
        /* A flush that only waits for callback entry returns too early. */
        usleep(block ? 100000 : 300000);
    }

    pthread_mutex_lock(&c->mu);
    c->cb_done = 1;
    c->cb_depth--;
    pthread_cond_broadcast(&c->cv);
    pthread_mutex_unlock(&c->mu);
}

static void *release_after_delay(void *arg) {
    test_ctx_t *c = arg;
    usleep(800000);
    pthread_mutex_lock(&c->mu);
    c->gate_release = 1;
    pthread_cond_broadcast(&c->cv);
    pthread_mutex_unlock(&c->mu);
    return NULL;
}

static void *start_loop_after_delay(void *arg) {
    test_ctx_t *c = arg;
    usleep(800000);
    pthread_mutex_lock(&c->mu);
    c->runloop_go = 1;
    pthread_cond_broadcast(&c->cv);
    pthread_mutex_unlock(&c->mu);
    return NULL;
}

static void *flush_thread(void *arg) {
    test_ctx_t *c = arg;
    pthread_mutex_lock(&c->mu);
    c->flush_tid = pthread_self();
    c->flush_tid_set = 1;
    c->flush_started = 1;
    pthread_cond_broadcast(&c->cv);
    pthread_mutex_unlock(&c->mu);

    FSEventStreamFlushSync(c->stream);

    pthread_mutex_lock(&c->mu);
    c->cb_finished_before_flush_return = c->cb_done;
    c->flush_done = 1;
    pthread_cond_broadcast(&c->cv);
    pthread_mutex_unlock(&c->mu);
    return NULL;
}

static void *runloop_thread(void *arg) {
    test_ctx_t *c = arg;
    CFRunLoopRef loop = CFRunLoopGetCurrent();
    pthread_mutex_lock(&c->mu);
    c->loop = (CFRunLoopRef)CFRetain(loop);
    c->runloop_tid = pthread_self();
    c->runloop_ready = 1;
    pthread_cond_broadcast(&c->cv);
    while (!c->runloop_go)
        pthread_cond_wait(&c->cv, &c->mu);
    int stop = c->runloop_stop;
    pthread_mutex_unlock(&c->mu);

    if (!stop) {
        while (1) {
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 10.0, false);
            pthread_mutex_lock(&c->mu);
            int done = c->runloop_stop;
            pthread_mutex_unlock(&c->mu);
            if (done)
                break;
        }
    }
    return NULL;
}

static FSEventStreamRef make_stream(test_ctx_t *c, CFStringRef path, int high_latency) {
    CFArrayRef paths = CFArrayCreate(NULL, (const void **)&path, 1, &kCFTypeArrayCallBacks);
    FSEventStreamContext sctx = {0, c, NULL, NULL, NULL};
    FSEventStreamRef s = FSEventStreamCreate(
        kCFAllocatorDefault, callback, &sctx, paths, kFSEventStreamEventIdSinceNow,
        high_latency ? 10.0 : 0.05,
        kFSEventStreamCreateFlagFileEvents | (high_latency ? 0 : kFSEventStreamCreateFlagNoDefer));
    CFRelease(paths);
    return s;
}

static void start_stream(test_ctx_t *c, CFStringRef path, int on_runloop, int high_latency) {
    c->on_runloop = on_runloop;
    if (!on_runloop) {
        c->queue = dispatch_queue_create("test.fsevents.flush", DISPATCH_QUEUE_SERIAL);
        dispatch_queue_set_specific(c->queue, &g_queue_key, &g_queue_key, NULL);
    }
    c->stream = make_stream(c, path, high_latency);
    if (!c->stream)
        exit(2);
    if (on_runloop) {
        FSEventStreamScheduleWithRunLoop(c->stream, c->loop, kCFRunLoopDefaultMode);
    } else {
        FSEventStreamSetDispatchQueue(c->stream, c->queue);
    }
    if (!FSEventStreamStart(c->stream))
        exit(2);
}

static void finish_stream(test_ctx_t *c) {
    FSEventStreamStop(c->stream);
    if (c->on_runloop) {
        FSEventStreamUnscheduleFromRunLoop(c->stream, c->loop, kCFRunLoopDefaultMode);
        pthread_mutex_lock(&c->mu);
        c->runloop_stop = 1;
        pthread_mutex_unlock(&c->mu);
        CFRunLoopWakeUp(c->loop);
    }
    FSEventStreamInvalidate(c->stream);
    FSEventStreamRelease(c->stream);
    if (c->queue)
        dispatch_release(c->queue);
}

static void wait_flag(test_ctx_t *c, int *flag) {
    pthread_mutex_lock(&c->mu);
    while (!*flag)
        pthread_cond_wait(&c->cv, &c->mu);
    pthread_mutex_unlock(&c->mu);
}

static int run_all(const char *self) {
    static const char *modes[] = {
        "queue-other",   "queue-inside",    "queue-pending",      "queue-order",
        "queue-inside2", "queue-wait",      "queue-flush-stop",   "queue-flush-stop-start",
        "runloop-other", "runloop-inside",  "runloop-pending",    "runloop-order",
        "runloop-wait",  "runloop-stopped", "runloop-flush-stop", "runloop-flush-stop-start",
    };
    int fails = 0;
    for (size_t i = 0; i < sizeof(modes) / sizeof(modes[0]); i++) {
        pid_t pid = fork();
        if (pid == 0) {
            alarm(5);
            execl(self, self, modes[i], (char *)NULL);
            _exit(127);
        }
        int status = 0;
        if (pid < 0 || waitpid(pid, &status, 0) < 0) {
            printf("%s RUN_ERROR\n", modes[i]);
            fails++;
        } else if (WIFSIGNALED(status)) {
            printf("%s TIMEOUT_OR_SIGNAL=%d\n", modes[i], WTERMSIG(status));
            fails++;
        } else if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
            printf("%s EXIT=%d\n", modes[i], WIFEXITED(status) ? WEXITSTATUS(status) : -1);
            fails++;
        }
        fflush(stdout);
    }
    return fails ? 1 : 0;
}

int main(int argc, char **argv) {
    if (argc == 2 && strcmp(argv[1], "run-all") == 0)
        return run_all(argv[0]);
    if (argc != 2) {
        fprintf(stderr,
                "usage: %s "
                "run-all|queue-other|queue-inside|queue-pending|queue-order|queue-inside2|queue-"
                "wait|queue-flush-stop|queue-flush-stop-start|runloop-other|runloop-inside|"
                "runloop-pending|runloop-order|runloop-wait|runloop-stopped|runloop-flush-stop|"
                "runloop-flush-stop-start\n",
                argv[0]);
        return 2;
    }
    const char *mode = argv[1];
    int on_runloop = strncmp(mode, "runloop-", 8) == 0;
    int inside = strcmp(mode, "queue-inside") == 0 || strcmp(mode, "runloop-inside") == 0;
    int stopped = strcmp(mode, "runloop-stopped") == 0;
    int pending = strcmp(mode, "queue-pending") == 0 || strcmp(mode, "runloop-pending") == 0;
    int inside_two = strcmp(mode, "queue-inside2") == 0;
    int wait_mode = strcmp(mode, "queue-wait") == 0 || strcmp(mode, "runloop-wait") == 0;
    int stop_case = strstr(mode, "-flush-stop") != NULL;
    int restart_after_stop = stop_case && strstr(mode, "-start") != NULL;
    int order_mode =
        strcmp(mode, "queue-order") == 0 || strcmp(mode, "runloop-order") == 0 || inside_two;

    test_ctx_t c;
    memset(&c, 0, sizeof(c));
    c.order_mode = order_mode;
    c.inside_two = inside_two;
    c.delay_callback = wait_mode || stopped;
    pthread_mutex_init(&c.mu, NULL);
    pthread_cond_init(&c.cv, NULL);

    char dir[] = "/tmp/fsevents-flush.XXXXXX";
    if (!mkdtemp(dir))
        return 2;
    strncpy(c.dir, dir, sizeof(c.dir) - 1);
    char path[PATH_MAX];
    snprintf(path, sizeof(path), "%s/event", dir);

    pthread_t loop_thread;
    if (on_runloop) {
        pthread_create(&loop_thread, NULL, runloop_thread, &c);
        wait_flag(&c, &c.runloop_ready);
    }

    CFStringRef dir_path = CFStringCreateWithCString(NULL, dir, kCFStringEncodingUTF8);
    start_stream(&c, dir_path, on_runloop,
                 pending || stopped || wait_mode || stop_case || (order_mode && !inside_two));
    CFRelease(dir_path);
    usleep(150000);

    pthread_mutex_lock(&c.mu);
    if (inside)
        c.do_flush_inside = 1;
    else if (!stopped && !pending && !order_mode && !wait_mode && !stop_case)
        c.block_callback = 1;
    if (on_runloop && !stopped) {
        c.runloop_go = 1;
        pthread_cond_broadcast(&c.cv);
    }
    if (!pending)
        c.armed = 1;
    pthread_mutex_unlock(&c.mu);

    if (wait_mode) {
        put_file(path);
        usleep(200000);
        pthread_t ft;
        pthread_create(&ft, NULL, flush_thread, &c);
        pthread_join(ft, NULL);
        wait_flag(&c, &c.cb_done);
        pthread_mutex_lock(&c.mu);
        printf("%s cb_on_target=%d cb_is_flush_thread=%d flush_waited_for_callback=%d\n", mode,
               c.cb_on_target, c.cb_is_flush_thread, c.cb_finished_before_flush_return);
        pthread_mutex_unlock(&c.mu);
        fflush(stdout);
    } else if (stop_case) {
        test_ctx_t *cc = &c;
        if (on_runloop) {
            CFRunLoopPerformBlock(c.loop, kCFRunLoopDefaultMode, ^{
                pthread_mutex_lock(&cc->mu);
                cc->gate_entered = 1;
                pthread_cond_broadcast(&cc->cv);
                while (!cc->gate_release)
                    pthread_cond_wait(&cc->cv, &cc->mu);
                pthread_mutex_unlock(&cc->mu);
            });
            CFRunLoopWakeUp(c.loop);
        } else {
            dispatch_async(c.queue, ^{
                pthread_mutex_lock(&cc->mu);
                cc->gate_entered = 1;
                pthread_cond_broadcast(&cc->cv);
                while (!cc->gate_release)
                    pthread_cond_wait(&cc->cv, &cc->mu);
                pthread_mutex_unlock(&cc->mu);
            });
        }
        wait_flag(&c, &c.gate_entered);
        pthread_mutex_lock(&c.mu);
        c.armed = 1;
        pthread_mutex_unlock(&c.mu);
        put_file(path);
        usleep(200000);
        FSEventStreamFlushSync(c.stream);
        FSEventStreamStop(c.stream);
        int restarted = 0;
        if (restart_after_stop)
            restarted = FSEventStreamStart(c.stream) ? 1 : 0;
        pthread_mutex_lock(&c.mu);
        c.gate_release = 1;
        pthread_cond_broadcast(&c.cv);
        pthread_mutex_unlock(&c.mu);
        usleep(500000);
        pthread_mutex_lock(&c.mu);
        printf("%s callbacks=%d restarted=%d\n", mode, c.cb_count, restarted);
        pthread_mutex_unlock(&c.mu);
        fflush(stdout);
    } else if (inside_two) {
        char e0[PATH_MAX];
        snprintf(e0, sizeof(e0), "%s/e0", dir);
        put_file(e0);
        pthread_mutex_lock(&c.mu);
        while (c.order_len < 2)
            pthread_cond_wait(&c.cv, &c.mu);
        printf("%s order=%s seen_at_return=%d max_depth=%d cb_on_target=%d\n", mode, c.order,
               c.seen_at_return, c.cb_max_depth, c.cb_on_target);
        pthread_mutex_unlock(&c.mu);
        fflush(stdout);
        unlink(e0);
    } else if (order_mode) {
        test_ctx_t *cc = &c;
        if (on_runloop) {
            CFRunLoopPerformBlock(c.loop, kCFRunLoopDefaultMode, ^{
                pthread_mutex_lock(&cc->mu);
                cc->gate_entered = 1;
                pthread_cond_broadcast(&cc->cv);
                while (!cc->gate_release)
                    pthread_cond_wait(&cc->cv, &cc->mu);
                pthread_mutex_unlock(&cc->mu);
            });
            CFRunLoopWakeUp(c.loop);
        } else {
            dispatch_async(c.queue, ^{
                pthread_mutex_lock(&cc->mu);
                cc->gate_entered = 1;
                pthread_cond_broadcast(&cc->cv);
                while (!cc->gate_release)
                    pthread_cond_wait(&cc->cv, &cc->mu);
                pthread_mutex_unlock(&cc->mu);
            });
        }
        wait_flag(&c, &c.gate_entered);
        pthread_mutex_lock(&c.mu);
        c.armed = 1;
        pthread_mutex_unlock(&c.mu);
        char e1[PATH_MAX], e2[PATH_MAX], e3[PATH_MAX];
        snprintf(e1, sizeof(e1), "%s/e1", dir);
        snprintf(e2, sizeof(e2), "%s/e2", dir);
        snprintf(e3, sizeof(e3), "%s/e3", dir);
        pthread_t rt;
        pthread_create(&rt, NULL, release_after_delay, &c);
        put_file(e1);
        put_file(e2);
        usleep(200000);
        FSEventStreamFlushSync(c.stream);
        pthread_join(rt, NULL);
        put_file(e3);
        usleep(200000);
        FSEventStreamFlushSync(c.stream);
        pthread_mutex_lock(&c.mu);
        while (c.order_len < 3)
            pthread_cond_wait(&c.cv, &c.mu);
        printf("%s order=%s cb_on_target=%d\n", mode, c.order, c.cb_on_target);
        pthread_mutex_unlock(&c.mu);
        fflush(stdout);
        unlink(e1);
        unlink(e2);
        unlink(e3);
    } else if (pending) {
        test_ctx_t *cc = &c;
        if (on_runloop) {
            CFRunLoopPerformBlock(c.loop, kCFRunLoopDefaultMode, ^{
                pthread_mutex_lock(&cc->mu);
                cc->gate_entered = 1;
                pthread_cond_broadcast(&cc->cv);
                while (!cc->gate_release)
                    pthread_cond_wait(&cc->cv, &cc->mu);
                pthread_mutex_unlock(&cc->mu);
            });
            CFRunLoopWakeUp(c.loop);
        } else {
            dispatch_async(c.queue, ^{
                pthread_mutex_lock(&cc->mu);
                cc->gate_entered = 1;
                pthread_cond_broadcast(&cc->cv);
                while (!cc->gate_release)
                    pthread_cond_wait(&cc->cv, &cc->mu);
                pthread_mutex_unlock(&cc->mu);
            });
        }
        wait_flag(&c, &c.gate_entered);
        pthread_mutex_lock(&c.mu);
        c.armed = 1;
        pthread_mutex_unlock(&c.mu);
        pthread_t rt;
        pthread_create(&rt, NULL, release_after_delay, &c);
        put_file(path);
        usleep(200000);
        int64_t t0 = now_ms();
        FSEventStreamFlushSync(c.stream);
        int64_t elapsed = now_ms() - t0;
        pthread_join(rt, NULL);
        wait_flag(&c, &c.cb_done);
        pthread_mutex_lock(&c.mu);
        printf("%s cb_on_target=%d flush_waited_for_callback_start=%d\n", mode, c.cb_on_target,
               elapsed >= 400 ? 1 : 0);
        pthread_mutex_unlock(&c.mu);
        fflush(stdout);
    } else if (!stopped) {
        put_file(path);
    }

    if (pending || wait_mode || stop_case || order_mode || inside_two) {
        /* Result already printed. */
    } else if (inside) {
        wait_flag(&c, &c.cb_done);
        pthread_mutex_lock(&c.mu);
        printf("%s flush_returned=%d cb_on_target=%d cb_count=%d max_depth=%d\n", mode,
               c.flush_returned_inside, c.cb_on_target, c.cb_count, c.cb_max_depth);
        pthread_mutex_unlock(&c.mu);
        fflush(stdout);
    } else if (!stopped) {
        wait_flag(&c, &c.cb_started);

        pthread_t ft;
        pthread_create(&ft, NULL, flush_thread, &c);
        wait_flag(&c, &c.flush_started);
        usleep(300000);
        pthread_mutex_lock(&c.mu);
        int returned_while_blocked = c.flush_done;
        c.release_cb = 1;
        pthread_cond_broadcast(&c.cv);
        pthread_mutex_unlock(&c.mu);
        pthread_join(ft, NULL);

        pthread_mutex_lock(&c.mu);
        printf("%s cb_on_target=%d cb_is_flush_thread=%d flush_waited=%d "
               "cb_finished_before_return=%d\n",
               mode, c.cb_on_target, c.cb_is_flush_thread, returned_while_blocked ? 0 : 1,
               c.cb_finished_before_flush_return);
        pthread_mutex_unlock(&c.mu);
        fflush(stdout);
    } else {
        pthread_t starter;
        pthread_create(&starter, NULL, start_loop_after_delay, &c);
        put_file(path);
        usleep(200000);
        int64_t t0 = now_ms();
        FSEventStreamFlushSync(c.stream);
        int64_t elapsed = now_ms() - t0;
        pthread_mutex_lock(&c.mu);
        int done_at_return = c.cb_done;
        pthread_mutex_unlock(&c.mu);
        pthread_join(starter, NULL);
        wait_flag(&c, &c.cb_done);
        pthread_mutex_lock(&c.mu);
        printf("%s flush_blocked_without_loop=%d cb_on_target=%d cb_finished_before_return=%d\n",
               mode, elapsed >= 400 ? 1 : 0, c.cb_on_target, done_at_return);
        pthread_mutex_unlock(&c.mu);
        fflush(stdout);
    }

    finish_stream(&c);
    if (on_runloop) {
        pthread_mutex_lock(&c.mu);
        c.runloop_stop = 1;
        pthread_mutex_unlock(&c.mu);
        CFRunLoopWakeUp(c.loop);
        pthread_join(loop_thread, NULL);
        if (c.loop) {
            CFRelease(c.loop);
            c.loop = NULL;
        }
    }
    unlink(path);
    rmdir(dir);
    pthread_cond_destroy(&c.cv);
    pthread_mutex_destroy(&c.mu);
    return 0;
}
