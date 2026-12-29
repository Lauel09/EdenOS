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

    int runloop_ready;
    int runloop_go;
    int runloop_stop;
    int cb_done;
    int cb_count;
    int cb_depth;
    int cb_max_depth;
    int cb_on_target;
    int flush_returned_inside;
    int do_flush_inside;

    int armed;
    int gate_entered;
    int gate_release;
    int order_mode;
    int delay_callback;
    int timer_fired;
    int source_fired;
    int block_ran;
    char order[8];
    int order_len;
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

static void isolated_timer(CFRunLoopTimerRef timer, void *info) {
    (void)timer;
    *(int *)info = 1;
}

static void isolated_source(void *info) {
    *(int *)info = 1;
}

static void callback(ConstFSEventStreamRef streamRef, void *info, size_t numEvents,
                     void *eventPaths, const FSEventStreamEventFlags flags[],
                     const FSEventStreamEventId ids[]) {
    (void)flags;
    (void)ids;
    test_ctx_t *c = info;
    int do_flush = 0;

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
    if (c->loop)
        c->cb_on_target = pthread_equal(pthread_self(), c->runloop_tid);
    else
        c->cb_on_target = dispatch_get_specific(&g_queue_key) != NULL;
    pthread_cond_broadcast(&c->cv);
    if (c->do_flush_inside && !c->flush_returned_inside)
        do_flush = 1;
    pthread_mutex_unlock(&c->mu);

    if (do_flush) {
        FSEventStreamFlushSync((FSEventStreamRef)streamRef);
        pthread_mutex_lock(&c->mu);
        c->flush_returned_inside = 1;
        pthread_mutex_unlock(&c->mu);
    }
    if (c->delay_callback) {
        /* Ensure a flush does not wait for the callback to finish. */
        usleep(300000);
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
    c->runloop_go = 1;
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
    pthread_mutex_unlock(&c->mu);

    while (1) {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 10.0, false);
        pthread_mutex_lock(&c->mu);
        int done = c->runloop_stop;
        pthread_mutex_unlock(&c->mu);
        if (done)
            break;
    }
    return NULL;
}

static void wait_flag(test_ctx_t *c, int *flag) {
    pthread_mutex_lock(&c->mu);
    while (!*flag)
        pthread_cond_wait(&c->cv, &c->mu);
    pthread_mutex_unlock(&c->mu);
}

static void arm(test_ctx_t *c) {
    pthread_mutex_lock(&c->mu);
    c->armed = 1;
    pthread_mutex_unlock(&c->mu);
}

static void run_on_target(test_ctx_t *c, void (^block)(void)) {
    if (c->loop) {
        CFRunLoopPerformBlock(c->loop, kCFRunLoopDefaultMode, block);
        CFRunLoopWakeUp(c->loop);
    } else {
        dispatch_async(c->queue, block);
    }
}

static void enter_gate(test_ctx_t *c) {
    run_on_target(c, ^{
        pthread_mutex_lock(&c->mu);
        c->gate_entered = 1;
        pthread_cond_broadcast(&c->cv);
        while (!c->gate_release)
            pthread_cond_wait(&c->cv, &c->mu);
        pthread_mutex_unlock(&c->mu);
    });
    wait_flag(c, &c->gate_entered);
}

static void release_gate(test_ctx_t *c) {
    pthread_mutex_lock(&c->mu);
    c->gate_release = 1;
    pthread_cond_broadcast(&c->cv);
    pthread_mutex_unlock(&c->mu);
}

static void start_stream(test_ctx_t *c, CFStringRef path, int high_latency) {
    if (!c->loop) {
        c->queue = dispatch_queue_create("test.fsevents.flush", DISPATCH_QUEUE_SERIAL);
        dispatch_queue_set_specific(c->queue, &g_queue_key, &g_queue_key, NULL);
    }
    CFArrayRef paths = CFArrayCreate(NULL, (const void **)&path, 1, &kCFTypeArrayCallBacks);
    FSEventStreamContext sctx = {0, c, NULL, NULL, NULL};
    c->stream = FSEventStreamCreate(kCFAllocatorDefault, callback, &sctx, paths,
                                    kFSEventStreamEventIdSinceNow, high_latency ? 10.0 : 0.05,
                                    kFSEventStreamCreateFlagFileEvents |
                                        (high_latency ? 0 : kFSEventStreamCreateFlagNoDefer));
    CFRelease(paths);
    if (!c->stream)
        exit(2);
    if (c->loop)
        FSEventStreamScheduleWithRunLoop(c->stream, c->loop, kCFRunLoopDefaultMode);
    else
        FSEventStreamSetDispatchQueue(c->stream, c->queue);
    if (!FSEventStreamStart(c->stream))
        exit(2);
}

static void finish_stream(test_ctx_t *c) {
    FSEventStreamStop(c->stream);
    if (c->loop) {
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

static const char *kModes[] = {
    "queue-inside",           "queue-pending",      "queue-flush-stop",
    "queue-flush-stop-start", "runloop-inside",     "runloop-pending",
    "runloop-stopped",        "runloop-flush-stop", "runloop-isolated",
};

static int run_all(const char *self) {
    int fails = 0;
    for (size_t i = 0; i < sizeof(kModes) / sizeof(kModes[0]); i++) {
        pid_t pid = fork();
        if (pid == 0) {
            alarm(5);
            execl(self, self, kModes[i], (char *)NULL);
            _exit(127);
        }
        int status = 0;
        if (pid < 0 || waitpid(pid, &status, 0) < 0) {
            printf("%s RUN_ERROR\n", kModes[i]);
            fails++;
        } else if (WIFSIGNALED(status)) {
            printf("%s TIMEOUT_OR_SIGNAL=%d\n", kModes[i], WTERMSIG(status));
            fails++;
        } else if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
            printf("%s EXIT=%d\n", kModes[i], WIFEXITED(status) ? WEXITSTATUS(status) : -1);
            fails++;
        }
        fflush(stdout);
    }
    return fails ? 1 : 0;
}

static void run_isolated(test_ctx_t *c, const char *path, const char *mode) {
    CFRunLoopRef loop = c->loop;
    CFRunLoopTimerContext timer_ctx = {0, &c->timer_fired, NULL, NULL, NULL};
    CFRunLoopTimerRef timer = CFRunLoopTimerCreate(NULL, CFAbsoluteTimeGetCurrent() - 1.0, 0, 0, 0,
                                                   isolated_timer, &timer_ctx);
    CFRunLoopSourceContext src_ctx = {0};
    src_ctx.info = &c->source_fired;
    src_ctx.perform = isolated_source;
    CFRunLoopSourceRef source = CFRunLoopSourceCreate(NULL, 0, &src_ctx);
    CFRunLoopAddTimer(loop, timer, kCFRunLoopDefaultMode);
    CFRunLoopAddSource(loop, source, kCFRunLoopDefaultMode);
    CFRunLoopSourceSignal(source);
    CFRunLoopPerformBlock(loop, kCFRunLoopDefaultMode, ^{
        c->block_ran = 1;
    });
    CFRunLoopWakeUp(loop);

    put_file(path);
    usleep(200000);
    for (int i = 0; i < 25; i++) {
        FSEventStreamFlushSync(c->stream);
        pthread_mutex_lock(&c->mu);
        int seen = c->cb_count > 0;
        pthread_mutex_unlock(&c->mu);
        if (seen)
            break;
        usleep(100000);
    }
    FSEventStreamFlushSync(c->stream);
    pthread_mutex_lock(&c->mu);
    printf("%s stream_cb=%d timer=%d source=%d block=%d\n", mode, c->cb_count, c->timer_fired,
           c->source_fired, c->block_ran);
    pthread_mutex_unlock(&c->mu);
    fflush(stdout);

    CFRunLoopRemoveTimer(loop, timer, kCFRunLoopDefaultMode);
    CFRunLoopRemoveSource(loop, source, kCFRunLoopDefaultMode);
    CFRunLoopSourceInvalidate(source);
    CFRelease(source);
    CFRelease(timer);
}

int main(int argc, char **argv) {
    if (argc == 2 && strcmp(argv[1], "run-all") == 0)
        return run_all(argv[0]);
    if (argc != 2) {
        fprintf(stderr, "usage: %s run-all|<mode>\n", argv[0]);
        return 2;
    }
    const char *mode = argv[1];
    int known = 0;
    for (size_t i = 0; i < sizeof(kModes) / sizeof(kModes[0]); i++)
        if (strcmp(mode, kModes[i]) == 0)
            known = 1;
    if (!known) {
        fprintf(stderr, "unknown mode: %s\n", mode);
        return 2;
    }

    int on_runloop = strncmp(mode, "runloop-", 8) == 0;
    int inside = strcmp(mode, "queue-inside") == 0 || strcmp(mode, "runloop-inside") == 0;
    int pending = strcmp(mode, "queue-pending") == 0 || strcmp(mode, "runloop-pending") == 0;
    int stop_case = strstr(mode, "-flush-stop") != NULL;
    int restart_after_stop = strcmp(mode, "queue-flush-stop-start") == 0;
    int stopped = strcmp(mode, "runloop-stopped") == 0;
    int isolated = strcmp(mode, "runloop-isolated") == 0;

    test_ctx_t c;
    memset(&c, 0, sizeof(c));
    c.order_mode = pending;
    c.delay_callback = stopped;
    pthread_mutex_init(&c.mu, NULL);
    pthread_cond_init(&c.cv, NULL);

    char dir[] = "/tmp/fsevents-flush.XXXXXX";
    if (!mkdtemp(dir))
        return 2;
    strncpy(c.dir, dir, sizeof(c.dir) - 1);
    char path[PATH_MAX];
    snprintf(path, sizeof(path), "%s/event", dir);

    pthread_t loop_thread;
    int have_loop_thread = 0;
    if (on_runloop) {
        if (isolated) {
            c.loop = (CFRunLoopRef)CFRetain(CFRunLoopGetCurrent());
            c.runloop_tid = pthread_self();
        } else {
            pthread_create(&loop_thread, NULL, runloop_thread, &c);
            wait_flag(&c, &c.runloop_ready);
            have_loop_thread = 1;
        }
    }

    CFStringRef dir_path = CFStringCreateWithCString(NULL, dir, kCFStringEncodingUTF8);
    start_stream(&c, dir_path, pending || stopped || stop_case || isolated);
    CFRelease(dir_path);
    usleep(150000);

    pthread_mutex_lock(&c.mu);
    if (inside)
        c.do_flush_inside = 1;
    if (on_runloop && !stopped && !isolated)
        c.runloop_go = 1;
    if (!pending)
        c.armed = 1;
    pthread_cond_broadcast(&c.cv);
    pthread_mutex_unlock(&c.mu);

    if (isolated) {
        run_isolated(&c, path, mode);
    } else if (stop_case) {
        enter_gate(&c);
        arm(&c);
        put_file(path);
        usleep(200000);
        FSEventStreamFlushSync(c.stream);
        FSEventStreamStop(c.stream);
        int restarted = 0;
        if (restart_after_stop)
            restarted = FSEventStreamStart(c.stream) ? 1 : 0;
        release_gate(&c);
        usleep(500000);
        pthread_mutex_lock(&c.mu);
        printf("%s callbacks=%d restarted=%d\n", mode, c.cb_count, restarted);
        pthread_mutex_unlock(&c.mu);
        fflush(stdout);
    } else if (pending) {
        enter_gate(&c);
        arm(&c);
        char e1[PATH_MAX], e2[PATH_MAX], e3[PATH_MAX];
        snprintf(e1, sizeof(e1), "%s/e1", dir);
        snprintf(e2, sizeof(e2), "%s/e2", dir);
        snprintf(e3, sizeof(e3), "%s/e3", dir);
        pthread_t rt;
        pthread_create(&rt, NULL, release_after_delay, &c);
        put_file(e1);
        put_file(e2);
        usleep(200000);
        int64_t t0 = now_ms();
        FSEventStreamFlushSync(c.stream);
        int64_t elapsed = now_ms() - t0;
        pthread_join(rt, NULL);
        put_file(e3);
        usleep(200000);
        FSEventStreamFlushSync(c.stream);
        pthread_mutex_lock(&c.mu);
        while (c.order_len < 3)
            pthread_cond_wait(&c.cv, &c.mu);
        printf("%s order=%s cb_on_target=%d flush_waited_for_callback_start=%d\n", mode, c.order,
               c.cb_on_target, elapsed >= 400 ? 1 : 0);
        pthread_mutex_unlock(&c.mu);
        fflush(stdout);
        unlink(e1);
        unlink(e2);
        unlink(e3);
    } else if (!stopped) {
        put_file(path);
    }

    if (isolated || stop_case || pending) {
        /* Result already printed. */
    } else if (inside) {
        wait_flag(&c, &c.cb_done);
        pthread_mutex_lock(&c.mu);
        printf("%s flush_returned=%d cb_on_target=%d cb_count=%d max_depth=%d\n", mode,
               c.flush_returned_inside, c.cb_on_target, c.cb_count, c.cb_max_depth);
        pthread_mutex_unlock(&c.mu);
        fflush(stdout);
    } else {
        pthread_t starter;
        pthread_create(&starter, NULL, release_after_delay, &c);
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
    if (have_loop_thread) {
        CFRunLoopWakeUp(c.loop);
        pthread_join(loop_thread, NULL);
    }
    if (c.loop) {
        CFRelease(c.loop);
        c.loop = NULL;
    }
    unlink(path);
    rmdir(dir);
    pthread_cond_destroy(&c.cv);
    pthread_mutex_destroy(&c.mu);
    return 0;
}
