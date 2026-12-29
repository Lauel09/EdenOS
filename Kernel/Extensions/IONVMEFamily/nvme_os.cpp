/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * FreeBSD kernel service layer implemented on IOKit for IONVMEFamily.
 */
#include <sys/time.h>
#undef getnanotime
#include <IOKit/IOLib.h>
#include <IOKit/IOLocks.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <kern/clock.h>
#include <kern/thread.h>
#include <mach/mach_time.h>
#include <pexpert/pexpert.h>
#include <stdarg.h>
#ifdef NVME_EDEN_TEST_HOOK
#include <sys/sysctl.h>
#endif

#include "nvme_os_api.h"


#ifdef NVME_EDEN_TEST_HOOK
extern "C" {
int nvme_test_mode = 0;
int nvme_test_epoch = 0;
int nvme_test_opcode = 0;
int nvme_test_abort_complete = 0;
int nvme_test_timeout_s = 0;
int nvme_test_admin_timeout_s = 0;
int nvme_test_enable_aborts = -1;
int nvme_test_retry_count = -1;
int nvme_test_dropped = 0;
int nvme_test_abort_synth = 0;

SYSCTL_NODE(_kern, OID_AUTO, nvme_test, CTLFLAG_RW, 0,
    "IONVMEFamily recovery test hook");
SYSCTL_INT(_kern_nvme_test, OID_AUTO, mode, CTLFLAG_RW,
    &nvme_test_mode, 0, "0 off, 1 drop one opcode CQE, 2 drop all CQEs");
SYSCTL_INT(_kern_nvme_test, OID_AUTO, epoch, CTLFLAG_RW,
    &nvme_test_epoch, 0, "bump to re-arm the hook");
SYSCTL_INT(_kern_nvme_test, OID_AUTO, opcode, CTLFLAG_RW,
    &nvme_test_opcode, 0, "NVMe opcode to stall in mode 1");
SYSCTL_INT(_kern_nvme_test, OID_AUTO, abort_complete, CTLFLAG_RW,
    &nvme_test_abort_complete, 0, "synthesize target completion on abort");
SYSCTL_INT(_kern_nvme_test, OID_AUTO, timeout_s, CTLFLAG_RW,
    &nvme_test_timeout_s, 0, "I/O timeout period to apply");
SYSCTL_INT(_kern_nvme_test, OID_AUTO, admin_timeout_s, CTLFLAG_RW,
    &nvme_test_admin_timeout_s, 0, "admin timeout period to apply");
SYSCTL_INT(_kern_nvme_test, OID_AUTO, enable_aborts, CTLFLAG_RW,
    &nvme_test_enable_aborts, -1, "enable hardware aborts: -1 unchanged");
SYSCTL_INT(_kern_nvme_test, OID_AUTO, retry_count, CTLFLAG_RW,
    &nvme_test_retry_count, -1, "retry count: -1 unchanged");
SYSCTL_INT(_kern_nvme_test, OID_AUTO, dropped, CTLFLAG_RD,
    &nvme_test_dropped, 0, "dropped completions");
SYSCTL_INT(_kern_nvme_test, OID_AUTO, abort_synth, CTLFLAG_RD,
    &nvme_test_abort_synth, 0, "synthesized abort completions");

void
nvme_test_hook_register(void)
{
    static bool registered;
    if (registered)
        return;
    registered = true;
    sysctl_register_oid(&sysctl__kern_nvme_test);
    sysctl_register_oid(&sysctl__kern_nvme_test_mode);
    sysctl_register_oid(&sysctl__kern_nvme_test_epoch);
    sysctl_register_oid(&sysctl__kern_nvme_test_opcode);
    sysctl_register_oid(&sysctl__kern_nvme_test_abort_complete);
    sysctl_register_oid(&sysctl__kern_nvme_test_timeout_s);
    sysctl_register_oid(&sysctl__kern_nvme_test_admin_timeout_s);
    sysctl_register_oid(&sysctl__kern_nvme_test_enable_aborts);
    sysctl_register_oid(&sysctl__kern_nvme_test_retry_count);
    sysctl_register_oid(&sysctl__kern_nvme_test_dropped);
    sysctl_register_oid(&sysctl__kern_nvme_test_abort_synth);
}
}
#endif

extern "C" {
unsigned long long kvtophys(unsigned long va);
}

extern "C" {

/* ------------------------------------------------------------------ */
/* basic memory, logging, time                                         */
/* ------------------------------------------------------------------ */

#define EDEN_ALLOC_MAGIC 0x4544454e4e564d45ULL

struct eden_alloc_hdr {
    unsigned long long size;
    unsigned long long magic;
};

static void *g_poll_device;

extern "C" void
nvme_os_set_poll_device(void *dev)
{
    g_poll_device = dev;
}

extern "C" void *
nvme_os_malloc(size_t size, int flags)
{
    void *p;
    struct eden_alloc_hdr *h;

    if (size == 0)
        size = 1;
    if (flags & 0x0004)
        p = IOMallocZero(size + sizeof(*h));
    else
        p = IOMalloc(size + sizeof(*h));
    if (p == NULL)
        return NULL;
    h = (struct eden_alloc_hdr *)p;
    h->size = size;
    h->magic = EDEN_ALLOC_MAGIC;
    return (char *)p + sizeof(*h);
}

extern "C" void
nvme_os_free(void *ptr)
{
    struct eden_alloc_hdr *h;

    if (ptr == NULL)
        return;
    h = (struct eden_alloc_hdr *)((char *)ptr - sizeof(*h));
    if (h->magic != EDEN_ALLOC_MAGIC) {
        IOLog("IONVMEFamily: bad free pointer %p\n", ptr);
        return;
    }
    h->magic = 0;
    IOFree(h, (vm_size_t)(h->size + sizeof(*h)));
}

extern "C" void
nvme_os_printf(const char *fmt, ...)
{
    char buf[512];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    IOLog("IONVMEFamily: %s\n", buf);
}

extern "C" void
nvme_os_device_printf(void *dev, const char *fmt, ...)
{
    char buf[512];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    IOLog("IONVMEFamily: %d: %s\n", (int)(long)dev, buf);
}

extern "C" void
nvme_os_panic(const char *fmt, ...)
{
    char buf[512];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    IOLog("IONVMEFamily: PANIC: %s\n", buf);
    panic("%s", buf);
}

extern "C" void
nvme_os_kassert(const char *fmt, ...)
{
    char buf[512];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    IOLog("IONVMEFamily: KASSERT: %s\n", buf);
    panic("nvme KASSERT: %s", buf);
}

extern "C" int bootverbose = 0;

extern "C" unsigned long long
nvme_os_uptime_ns(void)
{
    uint64_t ns;

    absolutetime_to_nanoseconds(mach_absolute_time(), &ns);
    return ns;
}

extern "C" int
nvme_os_ticks(void)
{
    return (int)(nvme_os_uptime_ns() / 1000000ULL);
}

extern "C" void
nvme_os_delay(unsigned int us)
{
    IODelay(us);
}

extern "C" void
nvme_os_sleep_ms(unsigned int ms)
{
    IOSleep(ms);
}

extern "C" void
pause(const char *wmesg, int timo)
{
    (void)wmesg;
    IOSleep(timo > 0 ? (unsigned)timo : 1);
}

extern "C" void
pause_sbt(const char *wmesg, int64_t sbt, int64_t pr, int flags)
{
    unsigned long long us;

    (void)wmesg;
    (void)pr;
    (void)flags;
    if (g_poll_device != NULL)
        nvme_eden_device_poll(g_poll_device);
    if (sbt <= 0)
        sbt = 1000;
    us = (unsigned long long)sbt / 1000ULL;
    if (us < 1000ULL)
        IODelay((unsigned)us);
    else
        IOSleep((unsigned)((us + 999ULL) / 1000ULL));
}

extern "C" void
getnanotime(struct timespec *ts)
{
    clock_sec_t secs;
    clock_nsec_t nsecs;

    clock_get_calendar_nanotime(&secs, &nsecs);
    ts->tv_sec = (time_t)secs;
    ts->tv_nsec = (long)nsecs;
}

extern "C" long
root_mounted(void)
{
    return 1;
}

extern "C" int
nvme_os_tunable_int(const char *name, int *val)
{
    int tmp;

    if (val == NULL)
        return 0;
    tmp = *val;
    if (PE_parse_boot_argn(name, &tmp, sizeof(tmp))) {
        *val = tmp;
        return 1;
    }
    return 0;
}

extern "C" int
nvme_os_tunable_bool(const char *name, bool *val)
{
    int tmp;

    if (val == NULL)
        return 0;
    tmp = *val ? 1 : 0;
    if (PE_parse_boot_argn(name, &tmp, sizeof(tmp))) {
        *val = tmp != 0;
        return 1;
    }
    return 0;
}

extern "C" int
nvme_os_tunable_u64(const char *name, uint64_t *val)
{
    uint64_t tmp;

    if (val == NULL)
        return 0;
    tmp = *val;
    if (PE_parse_boot_argn(name, &tmp, sizeof(tmp))) {
        *val = tmp;
        return 1;
    }
    return 0;
}

extern "C" int
nvme_os_getenv_array(const char *name, void *data, int size, int *read_size,
    int elem_size, int unsig)
{
    (void)name;
    (void)data;
    (void)size;
    (void)read_size;
    (void)elem_size;
    (void)unsig;
    return -1;
}

/* ------------------------------------------------------------------ */
/* mutex, sleep and wakeup                                             */
/* ------------------------------------------------------------------ */

struct eden_mtx_impl {
    IOLock *lock;
    char name[32];
};

static IOLock *g_wait_lock;
static IOLock *g_init_lock;

static IOLock *
eden_global_lock(IOLock **lockp)
{
    IOLock *l = __atomic_load_n(lockp, __ATOMIC_ACQUIRE);

    if (l != NULL)
        return l;
    IOLock *newl = IOLockAlloc();
    if (newl == NULL)
        return NULL;
    IOLock *old = __sync_val_compare_and_swap(lockp, (IOLock *)NULL, newl);
    if (old != NULL) {
        IOLockFree(newl);
        return old;
    }
    return newl;
}

extern "C" void
mtx_init(void *mp, const char *name, void *type, int opts)
{
    struct nvme_os_mtx *m = (struct nvme_os_mtx *)mp;
    struct eden_mtx_impl *impl;

    (void)type;
    (void)opts;
    impl = (struct eden_mtx_impl *)nvme_os_malloc(sizeof(*impl), 0);
    if (impl == NULL)
        return;
    impl->lock = IOLockAlloc();
    if (impl->lock == NULL) {
        nvme_os_free(impl);
        return;
    }
    if (name != NULL) {
        strlcpy(impl->name, name, sizeof(impl->name));
    } else {
        impl->name[0] = '\0';
    }
    m->impl = impl;
}

extern "C" void
mtx_destroy(void *mp)
{
    struct nvme_os_mtx *m = (struct nvme_os_mtx *)mp;
    struct eden_mtx_impl *impl = (struct eden_mtx_impl *)m->impl;

    if (impl == NULL)
        return;
    if (impl->lock != NULL)
        IOLockFree(impl->lock);
    nvme_os_free(impl);
    m->impl = NULL;
}

extern "C" int
mtx_initialized(void *mp)
{
    struct nvme_os_mtx *m = (struct nvme_os_mtx *)mp;

    return m->impl != NULL;
}

extern "C" void
mtx_lock(void *mp)
{
    struct nvme_os_mtx *m = (struct nvme_os_mtx *)mp;
    struct eden_mtx_impl *impl = (struct eden_mtx_impl *)m->impl;

    if (impl != NULL && impl->lock != NULL)
        IOLockLock(impl->lock);
}

extern "C" void
mtx_unlock(void *mp)
{
    struct nvme_os_mtx *m = (struct nvme_os_mtx *)mp;
    struct eden_mtx_impl *impl = (struct eden_mtx_impl *)m->impl;

    if (impl != NULL && impl->lock != NULL)
        IOLockUnlock(impl->lock);
}

extern "C" void
mtx_assert(void *mp, int what)
{
    (void)mp;
    (void)what;
}

extern "C" int
mtx_sleep(void *chan, void *mp, int pri, const char *wmesg, int timo)
{
    struct nvme_os_mtx *m = (struct nvme_os_mtx *)mp;
    struct eden_mtx_impl *impl = (struct eden_mtx_impl *)m->impl;
    IOLock *wait_lock;
    int ret = 0;

    (void)pri;
    (void)wmesg;
    wait_lock = eden_global_lock(&g_wait_lock);
    if (wait_lock == NULL || impl == NULL || impl->lock == NULL)
        return 0;
    IOLockLock(wait_lock);
    IOLockUnlock(impl->lock);
    if (timo == 0) {
        IOLockSleep(wait_lock, chan, 0);
    } else {
        uint64_t deadline;
        clock_interval_to_deadline((UInt32)(timo > 0 ? timo : 1),
            kMillisecondScale, &deadline);
        if (IOLockSleepDeadline(wait_lock, chan, deadline, 0) == 1)
            ret = 1;
    }
    IOLockUnlock(wait_lock);
    IOLockLock(impl->lock);
    return ret;
}

extern "C" void
nvme_os_wakeup(void *chan)
{
    IOLock *wait_lock = eden_global_lock(&g_wait_lock);

    if (wait_lock == NULL)
        return;
    IOLockLock(wait_lock);
    IOLockWakeup(wait_lock, chan, false);
    IOLockUnlock(wait_lock);
}

static struct eden_mtx_impl g_pool_impl;
static struct nvme_os_mtx g_pool_mtx;
static struct { void *unused; } g_mtx_pool_dummy;
extern "C" void *mtxpool_sleep = &g_mtx_pool_dummy;

extern "C" void *
mtx_pool_find(void *pool, void *ptr)
{
    (void)pool;
    (void)ptr;
    if (g_pool_mtx.impl == NULL) {
        g_pool_impl.lock = IOLockAlloc();
        strlcpy(g_pool_impl.name, "nvme pool", sizeof(g_pool_impl.name));
        g_pool_mtx.impl = &g_pool_impl;
    }
    return &g_pool_mtx;
}

/* ------------------------------------------------------------------ */
/* callouts                                                            */
/* ------------------------------------------------------------------ */

struct eden_callout_impl {
    struct nvme_os_mtx *mtx;
    void (*fn)(void *);
    void *arg;
    unsigned long long deadline_ns;
    int armed;
    int running;
    struct eden_callout_impl *next;
};

static IOLock *g_callout_lock;
static struct eden_callout_impl *g_callouts;
static thread_t g_callout_thread;
static bool g_callout_started;
static int g_callout_wake;

static void
callout_thread_entry(void *arg, wait_result_t wr)
{
    (void)arg;
    (void)wr;
    IOLock *lock = eden_global_lock(&g_callout_lock);

    for (;;) {
        struct eden_callout_impl *c, *due = NULL;
        struct eden_callout_impl *prev = NULL, *due_prev = NULL;
        unsigned long long now = nvme_os_uptime_ns();
        unsigned long long earliest = 0;

        IOLockLock(lock);
        for (c = g_callouts; c != NULL; prev = c, c = c->next) {
            if (!c->armed)
                continue;
            if (earliest == 0 || c->deadline_ns < earliest) {
                earliest = c->deadline_ns;
                due = c;
                due_prev = prev;
            }
        }
        if (due == NULL) {
            IOLockSleep(lock, &g_callout_wake, 0);
            IOLockUnlock(lock);
            continue;
        }
        if (earliest > now) {
            unsigned long long delta = earliest - now;
            unsigned long long us = (delta + 999ULL) / 1000ULL;
            uint64_t deadline;
            if (us < 1)
                us = 1;
            if (us > 1000000ULL)
                us = 1000000ULL;
            clock_interval_to_deadline((UInt32)us, kMicrosecondScale, &deadline);
            IOLockSleepDeadline(lock, &g_callout_wake, deadline, 0);
            IOLockUnlock(lock);
            continue;
        }
        due->armed = 0;
        due->running = 1;
        IOLockUnlock(lock);

        /* Run callback with its mutex held. */
        if (due->mtx != NULL)
            mtx_lock((void *)due->mtx);
        if (due->fn != NULL)
            due->fn(due->arg);
        if (due->mtx != NULL)
            mtx_unlock((void *)due->mtx);

        IOLockLock(lock);
        due->running = 0;
        IOLockWakeup(lock, due, false);
        IOLockUnlock(lock);
    }
    thread_terminate(current_thread());
}

static void
callout_start_thread(void)
{
    IOLock *lock = eden_global_lock(&g_callout_lock);

    if (g_callout_started)
        return;
    g_callout_started = true;
    if (kernel_thread_start(callout_thread_entry, NULL, &g_callout_thread) !=
        KERN_SUCCESS) {
        IOLog("IONVMEFamily: failed to start callout thread\n");
        g_callout_thread = NULL;
    } else {
        thread_deallocate(g_callout_thread);
    }
    (void)lock;
}

extern "C" void
callout_init_mtx(void *cp, void *mp, int flags)
{
    struct nvme_os_callout *pub = (struct nvme_os_callout *)cp;
    struct eden_callout_impl *c;
    IOLock *lock;

    (void)flags;
    c = (struct eden_callout_impl *)nvme_os_malloc(sizeof(*c), 0x4);
    if (c == NULL)
        return;
    c->mtx = (struct nvme_os_mtx *)mp;
    pub->impl = c;
    lock = eden_global_lock(&g_callout_lock);
    IOLockLock(lock);
    c->next = g_callouts;
    g_callouts = c;
    IOLockUnlock(lock);
    callout_start_thread();
}

extern "C" void
callout_reset_sbt_on(void *cp, int64_t sbt, int64_t prec, void (*fn)(void *),
    void *arg, int cpu, int flags)
{
    struct nvme_os_callout *pub = (struct nvme_os_callout *)cp;
    struct eden_callout_impl *c = (struct eden_callout_impl *)pub->impl;
    IOLock *lock;

    (void)prec;
    (void)cpu;
    (void)flags;
    if (c == NULL)
        return;
    lock = eden_global_lock(&g_callout_lock);
    IOLockLock(lock);
    c->fn = fn;
    c->arg = arg;
    c->deadline_ns = nvme_os_uptime_ns() + (unsigned long long)sbt;
    c->armed = 1;
    IOLockWakeup(lock, &g_callout_wake, false);
    IOLockUnlock(lock);
}

extern "C" void
callout_schedule_sbt(void *cp, int64_t sbt, int64_t prec, int flags)
{
    struct nvme_os_callout *pub = (struct nvme_os_callout *)cp;
    struct eden_callout_impl *c = (struct eden_callout_impl *)pub->impl;
    IOLock *lock;

    (void)prec;
    (void)flags;
    if (c == NULL)
        return;
    lock = eden_global_lock(&g_callout_lock);
    IOLockLock(lock);
    c->deadline_ns = nvme_os_uptime_ns() + (unsigned long long)sbt;
    c->armed = 1;
    IOLockWakeup(lock, &g_callout_wake, false);
    IOLockUnlock(lock);
}

extern "C" void
callout_drain(void *cp)
{
    struct nvme_os_callout *pub = (struct nvme_os_callout *)cp;
    struct eden_callout_impl *c = (struct eden_callout_impl *)pub->impl;
    IOLock *lock;

    if (c == NULL)
        return;
    lock = eden_global_lock(&g_callout_lock);
    IOLockLock(lock);
    c->armed = 0;
    while (c->running)
        IOLockSleep(lock, c, 0);
    IOLockUnlock(lock);
    pub->impl = NULL;
    /* Keep the node so a racing callback cannot touch freed memory; the
     * number of qpairs is bounded and the node is tiny. */
}

/* ------------------------------------------------------------------ */
/* taskqueue                                                           */
/* ------------------------------------------------------------------ */

struct taskqueue_impl {
    IOLock *lock;
    struct nvme_os_task *head;
    struct nvme_os_task *tail;
    int running;
    int nthreads;
    int stop;
    int exited;
    thread_t threads[4];
};

struct taskqueue {
    struct taskqueue_impl *impl;
};

struct taskq_thread_arg {
    struct taskqueue *tq;
};

static void
taskq_worker(void *arg, wait_result_t wr)
{
    struct taskqueue *tq = (struct taskqueue *)arg;
    struct taskqueue_impl *impl = tq->impl;
    (void)wr;

    for (;;) {
        struct nvme_os_task *task;
        int pending;
        IOLockLock(impl->lock);
        while (impl->head == NULL && !impl->stop)
            IOLockSleep(impl->lock, impl, 0);
        if (impl->stop && impl->head == NULL) {
            impl->exited++;
            IOLockWakeup(impl->lock, &impl->exited, false);
            IOLockUnlock(impl->lock);
            break;
        }
        task = impl->head;
        impl->head = (struct nvme_os_task *)task->next;
        if (impl->head == NULL)
            impl->tail = NULL;
        task->next = NULL;
        task->queued = 0;
        task->running = 1;
        impl->running++;
        pending = task->pending;
        IOLockUnlock(impl->lock);

        if (task->fn != NULL)
            task->fn(task->arg, pending);

        IOLockLock(impl->lock);
        impl->running--;
        task->running = 0;
        task->pending -= pending;
        if (task->pending < 0)
            task->pending = 0;
        if (task->pending > 0 && !task->queued && !impl->stop) {
            task->queued = 1;
            task->next = NULL;
            if (impl->tail != NULL)
                impl->tail->next = task;
            else
                impl->head = task;
            impl->tail = task;
        }
        IOLockWakeup(impl->lock, impl, false);
        IOLockUnlock(impl->lock);
    }
    thread_terminate(current_thread());
}

extern "C" int
taskqueue_thread_enqueue(void *context, struct nvme_os_task *task)
{
    struct taskqueue **tqp = (struct taskqueue **)context;
    (void)task;
    return tqp != NULL ? 0 : 0;
}

extern "C" struct taskqueue *
taskqueue_create(const char *name, int mflags, void *enqueue, void *context)
{
    struct taskqueue *tq;
    struct taskqueue_impl *impl;

    (void)enqueue;
    (void)context;
    tq = (struct taskqueue *)nvme_os_malloc(sizeof(*tq), 0x4);
    if (tq == NULL)
        return NULL;
    impl = (struct taskqueue_impl *)nvme_os_malloc(sizeof(*impl), 0x4);
    if (impl == NULL) {
        nvme_os_free(tq);
        return NULL;
    }
    impl->lock = IOLockAlloc();
    if (impl->lock == NULL) {
        nvme_os_free(impl);
        nvme_os_free(tq);
        return NULL;
    }
    (void)name;
    (void)mflags;
    tq->impl = impl;
    return tq;
}

extern "C" void
taskqueue_start_threads(struct taskqueue **tqp, int count, int pri,
    const char *fmt, ...)
{
    struct taskqueue *tq;
    int i;

    (void)pri;
    (void)fmt;
    if (tqp == NULL || *tqp == NULL)
        return;
    tq = *tqp;
    if (count > 4)
        count = 4;
    for (i = 0; i < count; i++) {
        thread_t th;
        if (kernel_thread_start(taskq_worker, tq, &th) == KERN_SUCCESS) {
            tq->impl->threads[tq->impl->nthreads++] = th;
        }
    }
}

extern "C" int
taskqueue_enqueue(struct taskqueue *tq, struct nvme_os_task *task)
{
    struct taskqueue_impl *impl;

    if (tq == NULL || task == NULL)
        return 0;
    impl = tq->impl;
    IOLockLock(impl->lock);
    task->pending++;
    if (!task->queued && !task->running) {
        task->queued = 1;
        task->next = NULL;
        if (impl->tail != NULL)
            impl->tail->next = task;
        else
            impl->head = task;
        impl->tail = task;
        IOLockWakeup(impl->lock, impl, false);
    }
    IOLockUnlock(impl->lock);
    return 0;
}

extern "C" void
taskqueue_drain_all(struct taskqueue *tq)
{
    struct taskqueue_impl *impl;

    if (tq == NULL)
        return;
    impl = tq->impl;
    IOLockLock(impl->lock);
    while (impl->head != NULL || impl->running != 0)
        IOLockSleep(impl->lock, impl, 0);
    IOLockUnlock(impl->lock);
}

extern "C" void
taskqueue_free(struct taskqueue *tq)
{
    struct taskqueue_impl *impl;
    int i;

    if (tq == NULL)
        return;
    impl = tq->impl;
    taskqueue_drain_all(tq);
    IOLockLock(impl->lock);
    impl->stop = 1;
    IOLockWakeup(impl->lock, impl, false);
    while (impl->exited < impl->nthreads)
        IOLockSleep(impl->lock, &impl->exited, 0);
    IOLockUnlock(impl->lock);
    for (i = 0; i < impl->nthreads; i++) {
        if (impl->threads[i] != NULL)
            thread_deallocate(impl->threads[i]);
    }
    IOLockFree(impl->lock);
    nvme_os_free(impl);
    nvme_os_free(tq);
}

/* ------------------------------------------------------------------ */
/* counters, smp                                                       */
/* ------------------------------------------------------------------ */

extern "C" void *
counter_u64_alloc(int flags)
{
    (void)flags;
    return nvme_os_malloc(sizeof(uint64_t), 0x4);
}

extern "C" void
counter_u64_free(void *c)
{
    nvme_os_free(c);
}

extern "C" void
counter_u64_add(void *c, uint64_t v)
{
    if (c != NULL)
        __sync_fetch_and_add((volatile uint64_t *)c, v);
}

extern "C" uint64_t
counter_u64_fetch(void *c)
{
    return c != NULL ? __atomic_load_n((volatile uint64_t *)c, __ATOMIC_RELAXED) : 0;
}

struct eden_cpuset { unsigned long __bits; };
extern "C" struct eden_cpuset nvme_os_cpuset_domain[1] = { { 1 } };
struct eden_pcpu { int pc_domain; };
extern "C" struct eden_pcpu nvme_os_pcpu = { 0 };
extern "C" int nvme_os_mp_ncpus = 1;

/* ------------------------------------------------------------------ */
/* sbuf                                                                */
/* ------------------------------------------------------------------ */

#define SBUF_OWNED 0x8000

struct sbuf *
nvme_os_sbuf_new(struct sbuf *sb, char *buf, int length, int flags)
{
    if (sb == NULL)
        return NULL;
    sb->s_buf = buf;
    sb->s_size = length > 0 ? (size_t)length : 0;
    sb->s_len = 0;
    sb->s_flags = flags;
    sb->s_error = 0;
    if (sb->s_buf == NULL) {
        size_t sz = length > 0 ? (size_t)length : 512;
        sb->s_buf = (char *)nvme_os_malloc(sz, (flags & 0x04) ? 0x1 : 0);
        if (sb->s_buf == NULL)
            return NULL;
        sb->s_size = sz;
        sb->s_flags |= SBUF_OWNED;
    }
    if (sb->s_size > 0)
        sb->s_buf[0] = '\0';
    return sb;
}

static int
sbuf_ensure(struct sbuf *sb, size_t extra)
{
    char *nb;
    size_t want;

    if (sb->s_len + extra < sb->s_size)
        return 0;
    if (!(sb->s_flags & 0x02) || !(sb->s_flags & SBUF_OWNED)) {
        sb->s_error = 1;
        return -1;
    }
    want = sb->s_size ? sb->s_size : 512;
    while (want <= sb->s_len + extra)
        want *= 2;
    nb = (char *)nvme_os_malloc(want, 0);
    if (nb == NULL) {
        sb->s_error = 1;
        return -1;
    }
    if (sb->s_buf != NULL) {
        memcpy(nb, sb->s_buf, sb->s_len);
        nvme_os_free(sb->s_buf);
    }
    nb[sb->s_len] = '\0';
    sb->s_buf = nb;
    sb->s_size = want;
    return 0;
}

int
nvme_os_sbuf_vprintf(struct sbuf *sb, const char *fmt, va_list ap)
{
    char tmp[512];
    va_list ap2;
    int n;

    va_copy(ap2, ap);
    n = vsnprintf(tmp, sizeof(tmp), fmt, ap2);
    va_end(ap2);
    if (n < 0) {
        sb->s_error = 1;
        return -1;
    }
    if ((size_t)n >= sizeof(tmp))
        n = (int)sizeof(tmp) - 1;
    if (sbuf_ensure(sb, (size_t)n + 1) != 0)
        return -1;
    memcpy(sb->s_buf + sb->s_len, tmp, (size_t)n);
    sb->s_len += (size_t)n;
    sb->s_buf[sb->s_len] = '\0';
    return n;
}

int
nvme_os_sbuf_printf(struct sbuf *sb, const char *fmt, ...)
{
    va_list ap;
    int r;

    va_start(ap, fmt);
    r = nvme_os_sbuf_vprintf(sb, fmt, ap);
    va_end(ap);
    return r;
}

int
nvme_os_sbuf_cat(struct sbuf *sb, const char *str)
{
    size_t n = strlen(str);

    if (sbuf_ensure(sb, n + 1) != 0)
        return -1;
    memcpy(sb->s_buf + sb->s_len, str, n);
    sb->s_len += n;
    sb->s_buf[sb->s_len] = '\0';
    return 0;
}

int
nvme_os_sbuf_finish(struct sbuf *sb)
{
    if (sb->s_buf != NULL && sb->s_size > 0)
        sb->s_buf[sb->s_len < sb->s_size ? sb->s_len : sb->s_size - 1] = '\0';
    return sb->s_error ? -1 : 0;
}

char *
nvme_os_sbuf_data(struct sbuf *sb)
{
    return sb->s_buf;
}

void
nvme_os_sbuf_delete(struct sbuf *sb)
{
    if ((sb->s_flags & SBUF_OWNED) && sb->s_buf != NULL)
        nvme_os_free(sb->s_buf);
    sb->s_buf = NULL;
}

/* ------------------------------------------------------------------ */
/* bus_dma                                                             */
/* ------------------------------------------------------------------ */

struct bus_dma_tag {
    bus_size_t alignment;
    bus_size_t boundary;
    bus_size_t maxsize;
    bus_size_t maxsegsz;
    int nsegments;
    int flags;
};

struct bus_dmamap {
    struct bus_dma_tag *tag;
    IOBufferMemoryDescriptor *mem;
    void *vaddr;
    uint64_t phys;
    int prepared;
    int loaded;
};

#define EDEN_MAX_DMA_SEGS 300

extern "C" int
bus_dma_tag_create(bus_dma_tag_t parent, bus_size_t alignment,
    bus_size_t boundary, bus_addr_t lowaddr, bus_addr_t highaddr,
    void *filter, void *filterarg, bus_size_t maxsize, int nsegments,
    bus_size_t maxsegsz, int flags, void *lockfunc, void *lockarg,
    bus_dma_tag_t *dmat)
{
    struct bus_dma_tag *tag;

    (void)parent;
    (void)lowaddr;
    (void)highaddr;
    (void)filter;
    (void)filterarg;
    (void)lockfunc;
    (void)lockarg;
    if (dmat == NULL)
        return 22;
    tag = (struct bus_dma_tag *)nvme_os_malloc(sizeof(*tag), 0x4);
    if (tag == NULL)
        return 12;
    tag->alignment = alignment;
    tag->boundary = boundary;
    tag->maxsize = maxsize;
    tag->maxsegsz = maxsegsz;
    tag->nsegments = nsegments;
    tag->flags = flags;
    *dmat = tag;
    return 0;
}

extern "C" int
bus_dma_tag_destroy(bus_dma_tag_t tag)
{
    if (tag != NULL)
        nvme_os_free(tag);
    return 0;
}

extern "C" void
bus_dma_tag_set_domain(bus_dma_tag_t tag, int domain)
{
    (void)tag;
    (void)domain;
}

extern "C" int
bus_dmamem_alloc(bus_dma_tag_t tag, void **vaddr, int flags,
    bus_dmamap_t *mapp)
{
    struct bus_dmamap *map;
    IOBufferMemoryDescriptor *mem;
    IOByteCount seglen = 0;
    addr64_t phys;

    if (tag == NULL || vaddr == NULL || mapp == NULL)
        return 22;
    map = (struct bus_dmamap *)nvme_os_malloc(sizeof(*map), 0x4);
    if (map == NULL)
        return 12;
    mem = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(kernel_task,
        kIODirectionInOut | kIOMemoryPhysicallyContiguous |
        kIOMemoryMapperNone,
        (vm_size_t)tag->maxsize, 0xFFFFFFFFFFFFF000ULL);
    if (mem == NULL) {
        mem = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(kernel_task,
            kIODirectionInOut | kIOMemoryPhysicallyContiguous |
            kIOMemoryMapperNone,
            (vm_size_t)tag->maxsize, 0x00000000FFFFF000ULL);
    }
    if (mem == NULL) {
        nvme_os_free(map);
        return 12;
    }
    if (mem->prepare(kIODirectionInOut) != kIOReturnSuccess) {
        mem->release();
        nvme_os_free(map);
        return 12;
    }
    map->tag = tag;
    map->mem = mem;
    map->vaddr = mem->getBytesNoCopy();
    map->prepared = 1;
    phys = mem->getPhysicalSegment(0, &seglen, kIOMemoryMapperNone);
    map->phys = (uint64_t)phys;
    map->loaded = 0;
    if (map->vaddr == NULL || map->phys == 0) {
        mem->complete(kIODirectionInOut);
        mem->release();
        nvme_os_free(map);
        return 12;
    }
    *vaddr = map->vaddr;
    *mapp = map;
    return 0;
}

extern "C" void
bus_dmamem_free(bus_dma_tag_t tag, void *vaddr, bus_dmamap_t mapv)
{
    struct bus_dmamap *map = (struct bus_dmamap *)mapv;

    (void)tag;
    (void)vaddr;
    if (map == NULL)
        return;
    if (map->mem != NULL) {
        if (map->prepared)
            map->mem->complete(kIODirectionInOut);
        map->mem->release();
    }
    nvme_os_free(map);
}

extern "C" int
bus_dmamap_create(bus_dma_tag_t tag, int flags, bus_dmamap_t *mapp)
{
    struct bus_dmamap *map;

    (void)flags;
    if (mapp == NULL)
        return 22;
    map = (struct bus_dmamap *)nvme_os_malloc(sizeof(*map), 0x4);
    if (map == NULL)
        return 12;
    map->tag = tag;
    *mapp = map;
    return 0;
}

extern "C" void
bus_dmamap_destroy(bus_dma_tag_t tag, bus_dmamap_t mapv)
{
    struct bus_dmamap *map = (struct bus_dmamap *)mapv;

    (void)tag;
    if (map == NULL)
        return;
    nvme_os_free(map);
}

extern "C" int
bus_dmamap_load(bus_dma_tag_t tag, bus_dmamap_t mapv, void *buf,
    bus_size_t buflen, void (*callback)(void *, bus_dma_segment_t *, int, int),
    void *callback_arg, int flags)
{
    struct bus_dmamap *map = (struct bus_dmamap *)mapv;
    bus_dma_segment_t seg;

    (void)flags;
    if (map == NULL || callback == NULL)
        return 22;
    if (map->vaddr == buf && map->phys != 0) {
        seg.ds_addr = map->phys;
        seg.ds_len = buflen;
        map->loaded = 1;
        callback(callback_arg, &seg, 1, 0);
        return 0;
    }
    IOMemoryDescriptor *desc = IOMemoryDescriptor::withAddress(buf,
        (IOByteCount)buflen, kIODirectionInOut);
    if (desc == NULL)
        return 12;
    IOReturn pr = desc->prepare();
    if (pr != kIOReturnSuccess) {
        desc->release();
        return 12;
    }
    IOByteCount seglen = 0;
    addr64_t phys = desc->getPhysicalSegment(0, &seglen,
        kIOMemoryMapperNone);
    if (phys == 0 || seglen == 0) {
        desc->complete();
        desc->release();
        return 14;
    }
    seg.ds_addr = (uint64_t)phys;
    seg.ds_len = buflen;
    map->loaded = 1;
    callback(callback_arg, &seg, 1, 0);
    desc->complete();
    desc->release();
    (void)tag;
    return 0;
}

extern "C" int
bus_dmamap_load_mem(bus_dma_tag_t tag, bus_dmamap_t mapv,
    struct memdesc *mem, void (*callback)(void *, bus_dma_segment_t *, int, int),
    void *callback_arg, int flags)
{
    struct bus_dmamap *map = (struct bus_dmamap *)mapv;
    bus_dma_segment_t segs[EDEN_MAX_DMA_SEGS];
    int nseg = 0;
    uint64_t done = 0;
    uint64_t len;
    uint64_t align = (tag != NULL && tag->alignment > 0) ? tag->alignment : 1;
    uint64_t maxsegsz = (tag != NULL && tag->maxsegsz > 0) ? tag->maxsegsz : 4096ULL;
    uint64_t maxsize = (tag != NULL && tag->maxsize > 0) ? tag->maxsize : (1ULL << 30);
    int maxsegs = (tag != NULL && tag->nsegments > 0) ? tag->nsegments : 1;
    int err = 0;

    (void)flags;
    if (map == NULL || mem == NULL || callback == NULL)
        return 22;
    if (maxsegs > EDEN_MAX_DMA_SEGS)
        maxsegs = EDEN_MAX_DMA_SEGS;
    if (mem->type == 1) {
        /* Kernel virtual buffer. */
        uint64_t va = (uint64_t)(uintptr_t)mem->ptr;
        IOMemoryDescriptor *vdesc;
        len = mem->len;
        if (len > maxsize) {
            err = 27;
        } else {
            vdesc = IOMemoryDescriptor::withAddress((void *)va,
                (IOByteCount)len, kIODirectionInOut);
            if (vdesc == NULL)
                err = 12;
            else if (vdesc->prepare() != kIOReturnSuccess) {
                vdesc->release();
                err = 12;
            } else {
                while (err == 0 && done < len) {
                    IOByteCount seglen = 0;
                    addr64_t phys = vdesc->getPhysicalSegment(
                        (IOByteCount)done, &seglen, kIOMemoryMapperNone);
                    uint64_t off, take;
                    if (phys == 0 || seglen == 0) {
                        err = 14;
                        break;
                    }
                    if (((uint64_t)phys & (align - 1)) != 0) {
                        err = 27;
                        break;
                    }
                    off = (uint64_t)phys & (4095ULL);
                    if (done > 0 && off != 0) {
                        err = 27;
                        break;
                    }
                    take = seglen;
                    if (take > 4096ULL - off)
                        take = 4096ULL - off;
                    if (take > maxsegsz)
                        take = maxsegsz;
                    if (take > len - done)
                        take = len - done;
                    if (nseg >= maxsegs) {
                        IOLog("IONVMEFamily: map too many segs max=%d len=%llu\n", maxsegs, (unsigned long long)len);
                        err = 27;
                        break;
                    }
                    segs[nseg].ds_addr = (uint64_t)phys;
                    segs[nseg].ds_len = take;
                    nseg++;
                    done += take;
                    (void)off;
                }
                vdesc->complete();
                vdesc->release();
            }
        }
    } else if (mem->type == 4) {
        /* IOMemoryDescriptor payload (prepared by the IOKit layer). */
        IOMemoryDescriptor *md = (IOMemoryDescriptor *)mem->iomd;
        uint64_t base = mem->iomd_off;
        len = mem->len;
        if (md == NULL) {
            err = 22;
        } else if (len > maxsize) {
            IOLog("IONVMEFamily: map err len=%llu max=%llu\n", len, maxsize);
            err = 27;
        }
        while (err == 0 && done < len) {
            IOByteCount seglen = 0;
            addr64_t phys = md->getPhysicalSegment((IOByteCount)(base + done),
                &seglen, kIOMemoryMapperNone);
            uint64_t segrem, off, take;
            if (phys == 0 || seglen == 0) {
                err = 14;
                break;
            }
            if ((uint64_t)phys & (align - 1)) {
                IOLog("IONVMEFamily: map align phys=%llx align=%llu done=%llu\n", (unsigned long long)phys, (unsigned long long)align, (unsigned long long)done);
                err = 27;
                break;
            }
            segrem = (uint64_t)seglen;
            if (segrem > len - done)
                segrem = len - done;
            off = (uint64_t)phys & 4095ULL;
            if (done > 0 && off != 0) {
                IOLog("IONVMEFamily: map nonpage phys=%llx done=%llu seglen=%llu len=%llu\n", (unsigned long long)phys, (unsigned long long)done, (unsigned long long)seglen, (unsigned long long)len);
                err = 27;
                break;
            }
            while (err == 0 && segrem > 0) {
                off = (uint64_t)phys & 4095ULL;
                take = segrem;
                if (take > 4096ULL - off)
                    take = 4096ULL - off;
                if (take > maxsegsz)
                    take = maxsegsz;
                if (nseg >= maxsegs) {
                    err = 27;
                    break;
                }
                segs[nseg].ds_addr = (uint64_t)phys;
                segs[nseg].ds_len = take;
                nseg++;
                done += take;
                phys += take;
                segrem -= take;
            }
        }
    } else {
        err = 22;
    }

    if (err != 0) {
        callback(callback_arg, segs, 0, err);
        return err;
    }
    map->loaded = 1;
    callback(callback_arg, segs, nseg, 0);
    (void)tag;
    return 0;
}

extern "C" void
bus_dmamap_unload(bus_dma_tag_t tag, bus_dmamap_t mapv)
{
    struct bus_dmamap *map = (struct bus_dmamap *)mapv;

    (void)tag;
    if (map != NULL)
        map->loaded = 0;
}

extern "C" void
bus_dmamap_sync(bus_dma_tag_t tag, bus_dmamap_t map, int op)
{
    (void)tag;
    (void)map;
    (void)op;
#if defined(__aarch64__)
    __asm__ volatile("dsb sy" ::: "memory");
#else
    __sync_synchronize();
#endif
}

extern "C" bus_dma_tag_t
bus_get_dma_tag(device_t dev)
{
    (void)dev;
    return NULL;
}

extern "C" int
bus_get_domain(device_t dev, int *domain)
{
    (void)dev;
    if (domain != NULL)
        *domain = 0;
    return 0;
}

/* ------------------------------------------------------------------ */
/* resources, mmio and interrupts                                      */
/* ------------------------------------------------------------------ */

extern "C" struct resource *
bus_alloc_resource_any(device_t dev, int type, int *rid, int flags)
{
    struct resource *res;
    struct eden_platform *plat;

    (void)flags;
    res = (struct resource *)nvme_os_malloc(sizeof(*res), 0x4);
    if (res == NULL)
        return NULL;
    res->rid = rid != NULL ? *rid : 0;
    res->type = type;
    res->dev = dev;
    if (type == 2) {
        plat = nvme_eden_device_platform(dev);
        res->base = plat != NULL ? plat->regs : NULL;
        res->size = plat != NULL ? plat->regs_size : 0;
    }
    return res;
}

extern "C" int
bus_activate_resource(device_t dev, struct resource *res)
{
    (void)dev;
    (void)res;
    return 0;
}

extern "C" int
bus_release_resource(device_t dev, int type, int rid, struct resource *res)
{
    (void)dev;
    (void)type;
    (void)rid;
    if (res != NULL)
        nvme_os_free(res);
    return 0;
}

extern "C" int
bus_setup_intr(device_t dev, struct resource *res, int flags, void *filter,
    void (*handler)(void *), void *arg, void **cookiep)
{
    struct eden_platform *plat = nvme_eden_device_platform(dev);
    void *cookie = NULL;
    int err;

    (void)res;
    (void)flags;
    (void)filter;
    if (handler == NULL || plat == NULL || plat->irq_register == NULL) {
        if (cookiep != NULL)
            *cookiep = (void *)handler;
        return 0;
    }
    err = plat->irq_register(plat->owner, handler, arg, &cookie);
    if (err != 0)
        return err;
    if (cookiep != NULL)
        *cookiep = cookie != NULL ? cookie : (void *)handler;
    return 0;
}

extern "C" void
bus_teardown_intr(device_t dev, struct resource *res, void *cookie)
{
    struct eden_platform *plat = nvme_eden_device_platform(dev);

    (void)res;
    if (plat != NULL && plat->irq_unregister != NULL && cookie != NULL)
        plat->irq_unregister(plat->owner, cookie);
}

extern "C" void
bus_describe_intr(device_t dev, struct resource *res, void *cookie,
    const char *fmt, ...)
{
    (void)dev;
    (void)res;
    (void)cookie;
    (void)fmt;
}

extern "C" void
bus_bind_intr(device_t dev, struct resource *res, int cpu)
{
    (void)dev;
    (void)res;
    (void)cpu;
}

extern "C" int
rman_get_rid(struct resource *res)
{
    return res != NULL ? res->rid : -1;
}

extern "C" unsigned long long
rman_get_size(struct resource *res)
{
    return res != NULL ? res->size : 0;
}

extern "C" void
bus_barrier(struct resource *res, bus_size_t offset, bus_size_t len, int flags)
{
    (void)res;
    (void)offset;
    (void)len;
    (void)flags;
#if defined(__aarch64__)
    __asm__ volatile("dsb sy" ::: "memory");
#else
    __sync_synchronize();
#endif
}

extern "C" uint32_t
bus_read_4(struct resource *res, bus_size_t off)
{
    return *(volatile uint32_t *)(res->base + off);
}

extern "C" void
bus_write_4(struct resource *res, bus_size_t off, uint32_t val)
{
    *(volatile uint32_t *)(res->base + off) = val;
#if defined(__aarch64__)
    __asm__ volatile("dsb sy" ::: "memory");
#endif
}

extern "C" uint8_t
bus_read_1(struct resource *res, bus_size_t off)
{
    return *(volatile uint8_t *)(res->base + off);
}

extern "C" void
bus_write_1(struct resource *res, bus_size_t off, uint8_t val)
{
    *(volatile uint8_t *)(res->base + off) = val;
}

/* ------------------------------------------------------------------ */
/* cdev/bio compatibility for the unused FreeBSD disk front end        */
/* ------------------------------------------------------------------ */

extern "C" void
make_dev_args_init(struct make_dev_args *args)
{
    memset(args, 0, sizeof(*args));
}

extern "C" int
make_dev_s(struct make_dev_args *args, struct cdev **devp, const char *fmt, ...)
{
    struct cdev *dev;
    char name[64];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(name, sizeof(name), fmt, ap);
    va_end(ap);
    (void)name;
    dev = (struct cdev *)nvme_os_malloc(sizeof(*dev), 0x4);
    if (dev == NULL)
        return 12;
    if (args != NULL)
        dev->si_drv1 = args->mda_si_drv1;
    if (devp != NULL)
        *devp = dev;
    return 0;
}

extern "C" struct cdev *
make_dev_alias(struct cdev *dev, const char *fmt, ...)
{
    struct cdev *alias;

    (void)dev;
    (void)fmt;
    alias = (struct cdev *)nvme_os_malloc(sizeof(*alias), 0x4);
    return alias;
}

extern "C" void
destroy_dev(struct cdev *dev)
{
    if (dev != NULL)
        nvme_os_free(dev);
}

extern "C" struct bio *
g_new_bio(void)
{
    return (struct bio *)nvme_os_malloc(128, 0x4);
}

extern "C" void
g_destroy_bio(struct bio *bp)
{
    nvme_os_free(bp);
}

extern "C" void
biodone(struct bio *bp)
{
    (void)bp;
}

extern "C" int
physread(void *dev, void *uio, int ioflag)
{
    (void)dev;
    (void)uio;
    (void)ioflag;
    return 45;
}

extern "C" int
physwrite(void *dev, void *uio, int ioflag)
{
    (void)dev;
    (void)uio;
    (void)ioflag;
    return 45;
}

extern "C" int
vm_fault_hold_pages(void *map, unsigned long addr, unsigned long len,
    int prot, void **ma, int ma_count, int *npages)
{
    (void)map;
    (void)addr;
    (void)len;
    (void)prot;
    (void)ma;
    (void)ma_count;
    if (npages != NULL)
        *npages = 0;
    return 14;
}

extern "C" void
vm_page_unhold_pages(void **pages, int npages)
{
    (void)pages;
    (void)npages;
}

struct eden_vmspace { void *vm_map; };
struct eden_proc { struct eden_vmspace *p_vmspace; int td_retval[2]; };
static struct eden_vmspace g_vmspace;
static struct eden_proc g_proc = { &g_vmspace, { 0, 0 } };
extern "C" struct eden_proc *nvme_os_curproc = &g_proc;

} /* extern "C" */
