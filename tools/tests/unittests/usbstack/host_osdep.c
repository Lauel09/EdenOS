/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * eden_usb_osdep.h on POSIX threads, so the port runs under host sanitizers.
 */
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

#include "eden_usb_osdep.h"

/*
 * As in the kernel, a wakeup reaches only the sleepers of its event: the USB
 * sources take a woken cv_timedwait() to mean that their event happened.
 */
struct sleeper {
    struct sleeper *next;
    void *event;
    int woken;
    pthread_cond_t cond;
};
static pthread_mutex_t wake_lock = PTHREAD_MUTEX_INITIALIZER;
static struct sleeper *sleepers;

void *eden_os_alloc(size_t n) {
    return calloc(1, n);
}
void eden_os_free(void *p) {
    free(p);
}

void *eden_os_lock_alloc(void) {
    pthread_mutex_t *m = malloc(sizeof(*m));

    pthread_mutex_init(m, NULL);
    return m;
}

void eden_os_lock_free(void *l) {
    pthread_mutex_destroy(l);
    free(l);
}
void eden_os_lock(void *l) {
    pthread_mutex_lock(l);
}
void eden_os_unlock(void *l) {
    pthread_mutex_unlock(l);
}

int eden_os_sleep(void *lock, void *event, uint32_t ms) {
    struct sleeper self = {.event = event, .cond = PTHREAD_COND_INITIALIZER};
    struct sleeper **link;
    struct timespec ts;
    int error = 0;

    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_sec += ms / 1000;
    ts.tv_nsec += (long)(ms % 1000) * 1000000L;
    if (ts.tv_nsec >= 1000000000L) {
        ts.tv_sec++;
        ts.tv_nsec -= 1000000000L;
    }
    pthread_mutex_lock(&wake_lock);
    self.next = sleepers;
    sleepers = &self;
    pthread_mutex_unlock(lock);
    while (!self.woken && error != ETIMEDOUT)
        error = ms ? pthread_cond_timedwait(&self.cond, &wake_lock, &ts)
                   : pthread_cond_wait(&self.cond, &wake_lock);
    for (link = &sleepers; *link != &self; link = &(*link)->next)
        ;
    *link = self.next;
    pthread_mutex_unlock(&wake_lock);
    pthread_cond_destroy(&self.cond);
    pthread_mutex_lock(lock);
    return !self.woken;
}

void eden_os_wakeup(void *lock, void *event, int one) {
    struct sleeper *s;

    (void)lock;
    pthread_mutex_lock(&wake_lock);
    for (s = sleepers; s != NULL; s = s->next) {
        if (s->event != event || s->woken)
            continue;
        s->woken = 1;
        pthread_cond_signal(&s->cond);
        if (one)
            break;
    }
    pthread_mutex_unlock(&wake_lock);
}

void *eden_os_thread_self(void) {
    return (void *)pthread_self();
}

int eden_os_thread_start(void (*fn)(void *), void *arg) {
    pthread_t t;

    if (pthread_create(&t, NULL, (void *(*)(void *))(void (*)(void))fn, arg) != 0)
        return 1;
    pthread_detach(t);
    return 0;
}

void eden_os_thread_exit(void) {
    pthread_exit(NULL);
}

/* One thread per armed timer; a generation number cancels it. */
struct host_timer {
    pthread_mutex_t lock;
    pthread_cond_t idle;
    void (*fn)(void *);
    void *arg;
    unsigned long generation;
    int pending, running, threads;
};

struct host_shot {
    struct host_timer *t;
    unsigned long generation;
    uint32_t ms;
};

static void *host_timer_thread(void *arg) {
    struct host_shot shot = *(struct host_shot *)arg;
    struct host_timer *t = shot.t;

    free(arg);
    struct timespec end;

    clock_gettime(CLOCK_REALTIME, &end);
    end.tv_sec += shot.ms / 1000;
    end.tv_nsec += (long)(shot.ms % 1000) * 1000000;
    if (end.tv_nsec >= 1000000000) {
        end.tv_sec++;
        end.tv_nsec -= 1000000000;
    }
    pthread_mutex_lock(&t->lock);
    /* A cancelled or re-armed shot ends at once. */
    while (t->pending && t->generation == shot.generation &&
           pthread_cond_timedwait(&t->idle, &t->lock, &end) == 0)
        ;
    if (t->pending && t->generation == shot.generation) {
        t->pending = 0;
        t->running++;
        pthread_mutex_unlock(&t->lock);
        t->fn(t->arg);
        pthread_mutex_lock(&t->lock);
        t->running--;
    }
    t->threads--;
    pthread_cond_broadcast(&t->idle);
    pthread_mutex_unlock(&t->lock);
    return NULL;
}

void *eden_os_timer_alloc(void (*fn)(void *), void *arg) {
    struct host_timer *t = calloc(1, sizeof(*t));

    pthread_mutex_init(&t->lock, NULL);
    pthread_cond_init(&t->idle, NULL);
    t->fn = fn;
    t->arg = arg;
    return t;
}

void eden_os_timer_arm(void *timer, uint32_t ms) {
    struct host_timer *t = timer;
    struct host_shot *shot = malloc(sizeof(*shot));
    pthread_t thread;

    pthread_mutex_lock(&t->lock);
    t->pending = 1;
    shot->t = t;
    shot->generation = ++t->generation;
    shot->ms = ms;
    t->threads++;
    pthread_cond_broadcast(&t->idle);
    pthread_mutex_unlock(&t->lock);
    pthread_create(&thread, NULL, host_timer_thread, shot);
    pthread_detach(thread);
}

int eden_os_timer_cancel(void *timer) {
    struct host_timer *t = timer;
    int was;

    pthread_mutex_lock(&t->lock);
    was = t->pending;
    t->pending = 0;
    pthread_cond_broadcast(&t->idle);
    pthread_mutex_unlock(&t->lock);
    return was;
}

void eden_os_timer_free(void *timer) {
    struct host_timer *t = timer;

    eden_os_timer_cancel(t);
    pthread_mutex_lock(&t->lock);
    while (t->threads != 0)
        pthread_cond_wait(&t->idle, &t->lock);
    pthread_mutex_unlock(&t->lock);
    free(t);
}

void eden_os_delay_us(uint32_t us) {
    usleep(us);
}
void eden_os_sleep_ms(uint32_t ms) {
    usleep(ms * 1000);
}

uint64_t eden_os_uptime_ms(void) {
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

void eden_os_log(const char *f, va_list ap) {
    vfprintf(stderr, f, ap);
}

int eden_os_vsnprintf(char *b, size_t n, const char *f, va_list ap) {
    return vsnprintf(b, n, f, ap);
}

void *eden_os_dma_alloc(size_t size, size_t align, uint64_t high, void **handle) {
    void *p = NULL;

    (void)high;
    if (posix_memalign(&p, align < sizeof(void *) ? sizeof(void *) : align, size) != 0)
        return NULL;
    *handle = p;
    return p;
}

void eden_os_dma_free(void *h) {
    free(h);
}

/* Identity "physical" addresses with a discontiguity after every page. */
uint64_t eden_os_phys(const void *va, size_t len, size_t *run) {
    /* Allocations are contiguous, as the kernel's DMA memory is. */
    *run = len;
    return (uint64_t)(uintptr_t)va & 0xffffffffffffULL;
}

void eden_os_dma_sync(void) {
    __sync_synchronize();
}
