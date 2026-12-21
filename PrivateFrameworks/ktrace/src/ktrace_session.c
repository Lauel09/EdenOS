// SPDX-License-Identifier: MPL-2.0
// PrivateFrameworks/ktrace/src/ktrace_session.c
// Real ktrace.framework implementation over XNU KERN_KDEBUG sysctls.

#include "../ktrace/session.h"

#include <Block.h>
#include <errno.h>
#include <libproc.h>
#include <mach/mach_time.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/sysctl.h>
#include <unistd.h>

/* XNU kdebug private ABI structs & constants (matching Kernel/xnu/bsd/sys_private/kdebug_private.h) */
#ifndef KDEBUG_ENABLE_TRACE
#define KDEBUG_ENABLE_TRACE   (1U << 0)
#endif
#ifndef KDBG_TYPEFILTER_BITMAP_SIZE
#define KDBG_TYPEFILTER_BITMAP_SIZE ((256 * 256) / 8)
#endif
#ifndef KDBG_CSC_MASK
#define KDBG_CSC_MASK         (0xffff0000U)
#endif
#ifndef KDBG_EVENTID_MASK
#define KDBG_EVENTID_MASK     (0xfffffffcU)
#endif
#ifndef DBG_TRACE_DATA
#define DBG_TRACE_DATA        0
#endif
#ifndef DBG_TRACE_STRING
#define DBG_TRACE_STRING      1
#endif
#ifndef DBG_TRACE_INFO
#define DBG_TRACE_INFO        2
#endif
#ifndef TRACEDBG_CODE
#define TRACEDBG_CODE(SubClass, code) KDBG_CODE(DBG_TRACE, SubClass, code)
#endif
#ifndef TRACE_DATA_NEWTHREAD
#define TRACE_DATA_NEWTHREAD  (TRACEDBG_CODE(DBG_TRACE_DATA, 1))
#endif
#ifndef TRACE_DATA_EXEC
#define TRACE_DATA_EXEC       (TRACEDBG_CODE(DBG_TRACE_DATA, 2))
#endif
#ifndef TRACE_STRING_NEWTHREAD
#define TRACE_STRING_NEWTHREAD (TRACEDBG_CODE(DBG_TRACE_STRING, 1))
#endif
#ifndef TRACE_STRING_EXEC
#define TRACE_STRING_EXEC     (TRACEDBG_CODE(DBG_TRACE_STRING, 2))
#endif
#ifndef TRACE_LOST_EVENTS
#define TRACE_LOST_EVENTS     (TRACEDBG_CODE(DBG_TRACE_INFO, 2))
#endif

typedef struct {
    uint64_t timestamp;
    uint64_t arg1;
    uint64_t arg2;
    uint64_t arg3;
    uint64_t arg4;
    uint64_t arg5;
    uint32_t debugid;
    uint32_t cpuid;
    uint64_t unused;
} eden_kd_buf_t;

typedef struct {
    unsigned int type;
    unsigned int value1;
    unsigned int value2;
    unsigned int value3;
    unsigned int value4;
} eden_kd_regtype_t;

typedef struct {
    int nkdbufs;
    int nolog;
    unsigned int flags;
    int nkdthreads;
    int bufid;
} eden_kbufinfo_t;

typedef struct {
    uint64_t thread;
    int valid;
    char command[20];
} eden_kd_threadmap_t;

/* Callback registration */
typedef enum {
    CB_SINGLE = 0,
    CB_RANGE  = 1,
    CB_ALL    = 2,
} cb_kind_t;

typedef struct {
    cb_kind_t kind;
    uint32_t start_id;
    uint32_t end_id;
    void (^block)(ktrace_event_t);
} ktrace_cb_t;

/* Thread map hash table */
#define THRMAP_BUCKETS 1024
typedef struct thrmap_entry {
    uint64_t tid;
    pid_t pid;
    char command[32];
    struct thrmap_entry *next;
} thrmap_entry_t;

/* Trace codes table */
typedef struct {
    uint32_t eventid;
    char *name;
} trace_code_entry_t;

struct ktrace_session {
    pthread_mutex_t lock;
    uint8_t typefilter[KDBG_TYPEFILTER_BITMAP_SIZE];
    bool use_typefilter;
    bool all_events;

    ktrace_cb_t *cbs;
    size_t cb_count;
    size_t cb_cap;

    pid_t *filter_pids;
    size_t filter_pid_count;
    pid_t *exclude_pids;
    size_t exclude_pid_count;

    thrmap_entry_t *thrmap[THRMAP_BUCKETS];

    trace_code_entry_t *codes;
    size_t code_count;
    bool codes_loaded;
    int default_names_mode;
    int execnames_mode;

    mach_timebase_info_data_t timebase;
    uint64_t start_mach_time;
    struct timeval start_walltime;

    void (^completion_handler)(void);
    void (^dropped_handler)(void);
    dispatch_queue_t dispatch_queue;

    pthread_t reader_thread;
    bool reader_running;
    _Atomic bool stopping;
    _Atomic bool active;
    bool kdebug_claimed;
};

/* Global active session pointer for SIGINT/SIGTERM cleanup */
static _Atomic(struct ktrace_session *) g_signal_session = NULL;

static void ktrace_kdremove_raw(void) {
    int mib_dis[4] = { CTL_KERN, KERN_KDEBUG, KERN_KDENABLE, 0 };
    size_t sz = 0;
    (void)sysctl(mib_dis, 4, NULL, &sz, NULL, 0);

    int mib_rem[3] = { CTL_KERN, KERN_KDEBUG, KERN_KDREMOVE };
    sz = 0;
    (void)sysctl(mib_rem, 3, NULL, &sz, NULL, 0);
}

static void ktrace_sig_handler(int sig) {
    (void)sig;
    struct ktrace_session *s = atomic_load(&g_signal_session);
    if (s) {
        atomic_store(&s->stopping, true);
    }
    ktrace_kdremove_raw();
}

static inline void tf_set_csc(uint8_t *tf, uint16_t csc) {
    tf[csc >> 3] |= (uint8_t)(1U << (csc & 7));
}

static void tf_allow_range(uint8_t *tf, uint32_t start_id, uint32_t end_id) {
    uint32_t csc_start = (start_id >> 16) & 0xFFFFU;
    uint32_t csc_end = (end_id >> 16) & 0xFFFFU;
    if ((end_id & 0xFFFFU) == 0 && csc_end > csc_start) {
        csc_end--;
    }
    if (csc_end > 0xFFFFU) csc_end = 0xFFFFU;
    for (uint32_t c = csc_start; c <= csc_end; c++) {
        tf_set_csc(tf, (uint16_t)c);
    }
}

/* Trace codes loader */
static int cmp_trace_code(const void *a, const void *b) {
    const trace_code_entry_t *ea = (const trace_code_entry_t *)a;
    const trace_code_entry_t *eb = (const trace_code_entry_t *)b;
    if (ea->eventid < eb->eventid) return -1;
    if (ea->eventid > eb->eventid) return 1;
    return 0;
}

static void ktrace_load_trace_codes(struct ktrace_session *s) {
    if (s->codes_loaded) return;
    s->codes_loaded = true;
    FILE *fp = fopen("/usr/share/misc/trace.codes", "r");
    if (!fp) return;

    size_t cap = 512;
    s->codes = calloc(cap, sizeof(trace_code_entry_t));
    if (!s->codes) {
        fclose(fp);
        return;
    }

    char line[256];
    while (fgets(line, sizeof(line), fp)) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;
        char *endp = NULL;
        unsigned long eid = strtoul(line, &endp, 16);
        if (endp == line) continue;
        while (*endp == ' ' || *endp == '\t') endp++;
        size_t len = strlen(endp);
        while (len > 0 && (endp[len - 1] == '\n' || endp[len - 1] == '\r' ||
                           endp[len - 1] == ' ' || endp[len - 1] == '\t')) {
            endp[--len] = '\0';
        }
        if (len == 0) continue;

        if (s->code_count == cap) {
            cap *= 2;
            trace_code_entry_t *n = realloc(s->codes, cap * sizeof(trace_code_entry_t));
            if (!n) break;
            s->codes = n;
        }
        s->codes[s->code_count].eventid = (uint32_t)(eid & KDBG_EVENTID_MASK);
        s->codes[s->code_count].name = strdup(endp);
        s->code_count++;
    }
    fclose(fp);
    if (s->code_count > 1) {
        qsort(s->codes, s->code_count, sizeof(trace_code_entry_t), cmp_trace_code);
    }
}

const char *ktrace_lookup_event_name(ktrace_session_t s, uint32_t debugid) {
    if (!s) return NULL;
    if (!s->codes_loaded) ktrace_load_trace_codes(s);
    if (!s->codes || s->code_count == 0) return NULL;

    uint32_t key = debugid & KDBG_EVENTID_MASK;
    size_t lo = 0, hi = s->code_count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (s->codes[mid].eventid == key) return s->codes[mid].name;
        if (s->codes[mid].eventid < key) lo = mid + 1;
        else hi = mid;
    }
    /* Fallback: match subclass header (code == 0) */
    uint32_t csc_key = debugid & KDBG_CSC_MASK;
    lo = 0; hi = s->code_count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (s->codes[mid].eventid == csc_key) return s->codes[mid].name;
        if (s->codes[mid].eventid < csc_key) lo = mid + 1;
        else hi = mid;
    }
    return NULL;
}

/* Thread map helpers */
static void thrmap_put(struct ktrace_session *s, uint64_t tid, pid_t pid, const char *cmd) {
    if (tid == 0) return;
    size_t b = (size_t)(tid % THRMAP_BUCKETS);
    thrmap_entry_t *e = s->thrmap[b];
    while (e) {
        if (e->tid == tid) {
            if (pid > 0) e->pid = pid;
            if (cmd && cmd[0]) {
                strlcpy(e->command, cmd, sizeof(e->command));
            }
            return;
        }
        e = e->next;
    }
    e = calloc(1, sizeof(*e));
    if (!e) return;
    e->tid = tid;
    e->pid = pid;
    if (cmd && cmd[0]) {
        strlcpy(e->command, cmd, sizeof(e->command));
    }
    e->next = s->thrmap[b];
    s->thrmap[b] = e;
}

static thrmap_entry_t *thrmap_get(struct ktrace_session *s, uint64_t tid) {
    if (!s || tid == 0) return NULL;
    size_t b = (size_t)(tid % THRMAP_BUCKETS);
    thrmap_entry_t *e = s->thrmap[b];
    while (e) {
        if (e->tid == tid) return e;
        e = e->next;
    }
    return NULL;
}

static void thrmap_clear(struct ktrace_session *s) {
    for (size_t i = 0; i < THRMAP_BUCKETS; i++) {
        thrmap_entry_t *e = s->thrmap[i];
        while (e) {
            thrmap_entry_t *nx = e->next;
            free(e);
            e = nx;
        }
        s->thrmap[i] = NULL;
    }
}

static void ktrace_load_kernel_thrmap(struct ktrace_session *s) {
    eden_kbufinfo_t info;
    memset(&info, 0, sizeof(info));
    size_t isz = sizeof(info);
    int mib_get[3] = { CTL_KERN, KERN_KDEBUG, KERN_KDGETBUF };
    if (sysctl(mib_get, 3, &info, &isz, NULL, 0) != 0 || info.nkdthreads <= 0) {
        return;
    }

    size_t mapsz = (size_t)info.nkdthreads * sizeof(eden_kd_threadmap_t);
    eden_kd_threadmap_t *map = malloc(mapsz);
    if (!map) return;

    int mib_tm[3] = { CTL_KERN, KERN_KDEBUG, KERN_KDTHRMAP };
    if (sysctl(mib_tm, 3, map, &mapsz, NULL, 0) == 0) {
        size_t count = mapsz / sizeof(eden_kd_threadmap_t);
        pthread_mutex_lock(&s->lock);
        for (size_t i = 0; i < count; i++) {
            char name[21];
            memcpy(name, map[i].command, 20);
            name[20] = '\0';
            thrmap_put(s, map[i].thread, (pid_t)map[i].valid, name);
        }
        pthread_mutex_unlock(&s->lock);
    }
    free(map);
}

ktrace_session_t ktrace_session_create(void) {
    struct ktrace_session *s = calloc(1, sizeof(*s));
    if (!s) return NULL;
    pthread_mutex_init(&s->lock, NULL);
    mach_timebase_info(&s->timebase);
    if (s->timebase.denom == 0) {
        s->timebase.numer = 1;
        s->timebase.denom = 1;
    }
    s->default_names_mode = KTRACE_FEATURE_ENABLED;
    s->execnames_mode = KTRACE_FEATURE_ENABLED;
    return s;
}

void ktrace_session_destroy(ktrace_session_t s) {
    if (!s) return;
    if (atomic_load(&s->active) || s->reader_running) {
        ktrace_end(s, 1);
    } else if (s->kdebug_claimed) {
        ktrace_kdremove_raw();
        s->kdebug_claimed = false;
    }

    struct ktrace_session *expected = s;
    atomic_compare_exchange_strong(&g_signal_session, &expected, NULL);

    for (size_t i = 0; i < s->cb_count; i++) {
        if (s->cbs[i].block) Block_release(s->cbs[i].block);
    }
    free(s->cbs);
    free(s->filter_pids);
    free(s->exclude_pids);
    thrmap_clear(s);
    for (size_t i = 0; i < s->code_count; i++) {
        free(s->codes[i].name);
    }
    free(s->codes);
    if (s->completion_handler) Block_release(s->completion_handler);
    if (s->dropped_handler) Block_release(s->dropped_handler);
    pthread_mutex_destroy(&s->lock);
    free(s);
}

static int add_cb(struct ktrace_session *s, cb_kind_t kind, uint32_t start_id,
                  uint32_t end_id, void (^callback)(ktrace_event_t)) {
    if (!s || !callback) return EINVAL;
    pthread_mutex_lock(&s->lock);
    if (s->cb_count == s->cb_cap) {
        size_t ncap = s->cb_cap ? s->cb_cap * 2 : 16;
        ktrace_cb_t *ncbs = realloc(s->cbs, ncap * sizeof(ktrace_cb_t));
        if (!ncbs) {
            pthread_mutex_unlock(&s->lock);
            return ENOMEM;
        }
        s->cbs = ncbs;
        s->cb_cap = ncap;
    }
    s->cbs[s->cb_count].kind = kind;
    s->cbs[s->cb_count].start_id = start_id;
    s->cbs[s->cb_count].end_id = end_id;
    s->cbs[s->cb_count].block = Block_copy(callback);
    s->cb_count++;

    if (kind == CB_ALL) {
        s->all_events = true;
        memset(s->typefilter, 0xFF, sizeof(s->typefilter));
    } else if (kind == CB_SINGLE) {
        s->use_typefilter = true;
        tf_set_csc(s->typefilter, (uint16_t)((start_id >> 16) & 0xFFFFU));
    } else if (kind == CB_RANGE) {
        s->use_typefilter = true;
        tf_allow_range(s->typefilter, start_id, end_id);
    }
    pthread_mutex_unlock(&s->lock);
    return 0;
}

int ktrace_events_single(ktrace_session_t s, uint32_t eventid,
                         void (^callback)(ktrace_event_t)) {
    return add_cb(s, CB_SINGLE, eventid & KDBG_EVENTID_MASK,
                  eventid & KDBG_EVENTID_MASK, callback);
}

int ktrace_events_range(ktrace_session_t s, uint32_t start_id, uint32_t end_id,
                        void (^callback)(ktrace_event_t)) {
    return add_cb(s, CB_RANGE, start_id, end_id, callback);
}

int ktrace_events_all(ktrace_session_t s, void (^callback)(ktrace_event_t)) {
    return add_cb(s, CB_ALL, 0, 0xFFFFFFFFU, callback);
}

int ktrace_filter_pid(ktrace_session_t s, pid_t pid) {
    if (!s || pid < 0) return EINVAL;
    pthread_mutex_lock(&s->lock);
    pid_t *np = realloc(s->filter_pids, (s->filter_pid_count + 1) * sizeof(pid_t));
    if (!np) {
        pthread_mutex_unlock(&s->lock);
        return ENOMEM;
    }
    s->filter_pids = np;
    s->filter_pids[s->filter_pid_count++] = pid;
    pthread_mutex_unlock(&s->lock);
    return 0;
}

int ktrace_exclude_pid(ktrace_session_t s, pid_t pid) {
    if (!s || pid < 0) return EINVAL;
    pthread_mutex_lock(&s->lock);
    pid_t *np = realloc(s->exclude_pids, (s->exclude_pid_count + 1) * sizeof(pid_t));
    if (!np) {
        pthread_mutex_unlock(&s->lock);
        return ENOMEM;
    }
    s->exclude_pids = np;
    s->exclude_pids[s->exclude_pid_count++] = pid;
    pthread_mutex_unlock(&s->lock);
    return 0;
}

static int find_pids_by_name(const char *name, pid_t **out_pids, size_t *out_count) {
    *out_pids = NULL;
    *out_count = 0;
    if (!name || !name[0]) return EINVAL;
    int bytes = proc_listallpids(NULL, 0);
    if (bytes <= 0) return ESRCH;
    int cap = bytes + 64;
    pid_t *all = calloc((size_t)cap, sizeof(pid_t));
    if (!all) return ENOMEM;
    int n = proc_listallpids(all, (int)((size_t)cap * sizeof(pid_t)));
    if (n <= 0) {
        free(all);
        return ESRCH;
    }
    pid_t *matched = calloc((size_t)n, sizeof(pid_t));
    size_t mc = 0;
    for (int i = 0; i < n; i++) {
        if (all[i] <= 0) continue;
        char pname[64] = {0};
        proc_name(all[i], pname, sizeof(pname));
        if (strcmp(pname, name) == 0) {
            matched[mc++] = all[i];
        }
    }
    free(all);
    if (mc == 0) {
        free(matched);
        return ESRCH;
    }
    *out_pids = matched;
    *out_count = mc;
    return 0;
}

int ktrace_filter_process(ktrace_session_t s, const char *name) {
    pid_t *pids = NULL;
    size_t count = 0;
    int rc = find_pids_by_name(name, &pids, &count);
    if (rc != 0) return rc;
    for (size_t i = 0; i < count; i++) {
        ktrace_filter_pid(s, pids[i]);
    }
    free(pids);
    return 0;
}

int ktrace_exclude_process(ktrace_session_t s, const char *name) {
    pid_t *pids = NULL;
    size_t count = 0;
    int rc = find_pids_by_name(name, &pids, &count);
    if (rc != 0) return rc;
    for (size_t i = 0; i < count; i++) {
        ktrace_exclude_pid(s, pids[i]);
    }
    free(pids);
    return 0;
}

int ktrace_set_file(ktrace_session_t s, const char *name) {
    (void)s; (void)name;
    return 0;
}

int ktrace_set_completion_handler(ktrace_session_t s, void (^handler)(void)) {
    if (!s) return EINVAL;
    if (s->completion_handler) Block_release(s->completion_handler);
    s->completion_handler = handler ? Block_copy(handler) : NULL;
    return 0;
}

int ktrace_set_dropped_events_handler(ktrace_session_t s, void (^handler)(void)) {
    if (!s) return EINVAL;
    if (s->dropped_handler) Block_release(s->dropped_handler);
    s->dropped_handler = handler ? Block_copy(handler) : NULL;
    return 0;
}

int ktrace_convert_timestamp_to_nanoseconds(ktrace_session_t s, uint64_t mach_time,
                                            uint64_t *nanoseconds) {
    if (!s || !nanoseconds) return EINVAL;
    __uint128_t ns = ((__uint128_t)mach_time * s->timebase.numer) / s->timebase.denom;
    *nanoseconds = (uint64_t)ns;
    return 0;
}

int ktrace_ignore_process_filter_for_event(ktrace_session_t s, uint32_t eventid) {
    (void)s; (void)eventid;
    return 0;
}

void ktrace_set_signal_handler(ktrace_session_t s) {
    atomic_store(&g_signal_session, s);
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = ktrace_sig_handler;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
}

void ktrace_set_default_event_names_enabled(ktrace_session_t s, int mode) {
    if (s) s->default_names_mode = mode;
}

void ktrace_set_execnames_enabled(ktrace_session_t s, int mode) {
    if (s) s->execnames_mode = mode;
}

void ktrace_set_uuid_map_enabled(ktrace_session_t s, int mode) {
    (void)s; (void)mode;
}

void ktrace_set_vnode_paths_enabled(ktrace_session_t s, int mode) {
    (void)s; (void)mode;
}

const char *ktrace_get_execname_for_thread(ktrace_session_t s, uint64_t threadid) {
    if (!s) return NULL;
    pthread_mutex_lock(&s->lock);
    thrmap_entry_t *e = thrmap_get(s, threadid);
    const char *res = (e && e->command[0]) ? e->command : NULL;
    pthread_mutex_unlock(&s->lock);
    return res;
}

pid_t ktrace_get_pid_for_thread(ktrace_session_t s, uint64_t threadid) {
    if (!s) return -1;
    pthread_mutex_lock(&s->lock);
    thrmap_entry_t *e = thrmap_get(s, threadid);
    pid_t res = e ? e->pid : -1;
    pthread_mutex_unlock(&s->lock);
    return res;
}

const char *ktrace_get_path_for_vp(ktrace_session_t s, uint64_t vp) {
    (void)s; (void)vp;
    return NULL;
}

static void ktrace_dispatch_event(struct ktrace_session *s, const eden_kd_buf_t *raw) {
    uint32_t eventid = raw->debugid & KDBG_EVENTID_MASK;

    /* Maintain dynamic thread/execname map from DBG_TRACE records */
    if (eventid == TRACE_DATA_NEWTHREAD) {
        pthread_mutex_lock(&s->lock);
        thrmap_put(s, raw->arg1, (pid_t)raw->arg2, NULL);
        pthread_mutex_unlock(&s->lock);
    } else if (eventid == TRACE_DATA_EXEC) {
        pthread_mutex_lock(&s->lock);
        thrmap_put(s, raw->arg5, (pid_t)raw->arg1, NULL);
        pthread_mutex_unlock(&s->lock);
    } else if (eventid == TRACE_STRING_NEWTHREAD || eventid == TRACE_STRING_EXEC) {
        char cmd[33];
        memset(cmd, 0, sizeof(cmd));
        memcpy(cmd + 0, &raw->arg1, 8);
        memcpy(cmd + 8, &raw->arg2, 8);
        memcpy(cmd + 16, &raw->arg3, 8);
        memcpy(cmd + 24, &raw->arg4, 8);
        cmd[32] = '\0';
        pthread_mutex_lock(&s->lock);
        thrmap_put(s, raw->arg5, 0, cmd);
        pthread_mutex_unlock(&s->lock);
    } else if (eventid == TRACE_LOST_EVENTS) {
        if (s->dropped_handler) s->dropped_handler();
    }

    struct trace_point tp;
    memset(&tp, 0, sizeof(tp));
    tp.timestamp = raw->timestamp;
    tp.arg1 = raw->arg1;
    tp.arg2 = raw->arg2;
    tp.arg3 = raw->arg3;
    tp.arg4 = raw->arg4;
    tp.arg5 = raw->arg5;
    tp.threadid = raw->arg5;
    tp.debugid = raw->debugid;
    tp.cpuid = raw->cpuid;

    /* Approximate walltime from start_walltime + mach delta */
    uint64_t delta_ns = 0;
    if (raw->timestamp >= s->start_mach_time) {
        ktrace_convert_timestamp_to_nanoseconds(s, raw->timestamp - s->start_mach_time, &delta_ns);
    }
    uint64_t usec_total = (uint64_t)s->start_walltime.tv_usec + (delta_ns / 1000ULL);
    tp.walltime.tv_sec = s->start_walltime.tv_sec + (time_t)(usec_total / 1000000ULL);
    tp.walltime.tv_usec = (suseconds_t)(usec_total % 1000000ULL);

    if (s->execnames_mode != KTRACE_FEATURE_DISABLED) {
        tp.command = ktrace_get_execname_for_thread(s, tp.threadid);
    }
    if (s->default_names_mode != KTRACE_FEATURE_DISABLED) {
        tp.debugname = ktrace_lookup_event_name(s, tp.debugid);
    }

    for (size_t i = 0; i < s->cb_count; i++) {
        ktrace_cb_t *cb = &s->cbs[i];
        bool match = false;
        if (cb->kind == CB_ALL) {
            match = true;
        } else if (cb->kind == CB_SINGLE) {
            match = (eventid == cb->start_id);
        } else if (cb->kind == CB_RANGE) {
            match = (eventid >= cb->start_id && eventid < cb->end_id);
        }
        if (match && cb->block) {
            cb->block(&tp);
        }
    }
}

static void ktrace_drain_once(struct ktrace_session *s, eden_kd_buf_t *buf, size_t cap) {
    int mib_read[3] = { CTL_KERN, KERN_KDEBUG, KERN_KDREADTR };
    for (;;) {
        size_t sz = cap * sizeof(eden_kd_buf_t);
        if (sysctl(mib_read, 3, buf, &sz, NULL, 0) != 0) {
            break;
        }
        /* XNU KERN_KDREADTR returns EVENT COUNT in sz, NOT byte count! */
        size_t count = sz;
        if (count == 0) break;
        if (count > cap) count = cap;
        for (size_t i = 0; i < count; i++) {
            ktrace_dispatch_event(s, &buf[i]);
        }
        if (count < cap) break;
    }
}

static void *ktrace_reader_main(void *arg) {
    struct ktrace_session *s = (struct ktrace_session *)arg;
    const size_t cap = 4096;
    eden_kd_buf_t *buf = malloc(cap * sizeof(eden_kd_buf_t));
    if (!buf) return NULL;

    int mib_wait[3] = { CTL_KERN, KERN_KDEBUG, KERN_KDBUFWAIT };
    while (!atomic_load(&s->stopping)) {
        size_t wait_ms = 50;
        (void)sysctl(mib_wait, 3, NULL, &wait_ms, NULL, 0);
        ktrace_drain_once(s, buf, cap);
    }

    /* Final drain after stopping */
    ktrace_drain_once(s, buf, cap);
    free(buf);
    return NULL;
}

int ktrace_start(ktrace_session_t s, dispatch_queue_t queue) {
    if (!s) return EINVAL;
    if (atomic_load(&s->active)) return EBUSY;

    s->dispatch_queue = queue;
    if (s->default_names_mode != KTRACE_FEATURE_DISABLED) {
        ktrace_load_trace_codes(s);
    }

    /* Install automatic cleanup on SIGINT/SIGTERM so interrupted tools never leave EBUSY */
    ktrace_set_signal_handler(s);

    /* 1. KERN_KDSETBUF (claims ktrace ownership via ktrace_configure) */
    int nkdbufs = 65536;
    int mib_setbuf[4] = { CTL_KERN, KERN_KDEBUG, KERN_KDSETBUF, nkdbufs };
    size_t sz = 0;
    if (sysctl(mib_setbuf, 4, NULL, &sz, NULL, 0) != 0) {
        return errno ? errno : EPERM;
    }
    s->kdebug_claimed = true;

    /* 2. KERN_KDSETUP (allocates per-CPU storage buffers) */
    int mib_setup[3] = { CTL_KERN, KERN_KDEBUG, KERN_KDSETUP };
    sz = 0;
    if (sysctl(mib_setup, 3, NULL, &sz, NULL, 0) != 0) {
        int err = errno ? errno : EINVAL;
        ktrace_kdremove_raw();
        s->kdebug_claimed = false;
        return err;
    }

    /* 3. KERN_KDSET_TYPEFILTER (if selective callbacks registered and not all_events) */
    if (s->use_typefilter && !s->all_events) {
        /* Always keep DBG_TRACE enabled for thread/exec map updates */
        for (uint32_t sub = 0; sub < 256; sub++) {
            tf_set_csc(s->typefilter, (uint16_t)(((uint32_t)DBG_TRACE << 8) | sub));
        }
        int mib_tf[3] = { CTL_KERN, KERN_KDEBUG, KERN_KDSET_TYPEFILTER };
        size_t tfsz = KDBG_TYPEFILTER_BITMAP_SIZE;
        if (sysctl(mib_tf, 3, s->typefilter, &tfsz, NULL, 0) != 0) {
            int err = errno ? errno : EINVAL;
            ktrace_kdremove_raw();
            s->kdebug_claimed = false;
            return err;
        }
    }

    /* 4. Apply PID include/exclude filters */
    for (size_t i = 0; i < s->filter_pid_count; i++) {
        eden_kd_regtype_t reg;
        memset(&reg, 0, sizeof(reg));
        reg.value1 = (unsigned int)s->filter_pids[i];
        reg.value2 = 1;
        size_t rsz = sizeof(reg);
        int mib_pid[3] = { CTL_KERN, KERN_KDEBUG, KERN_KDPIDTR };
        (void)sysctl(mib_pid, 3, &reg, &rsz, NULL, 0);
    }
    for (size_t i = 0; i < s->exclude_pid_count; i++) {
        eden_kd_regtype_t reg;
        memset(&reg, 0, sizeof(reg));
        reg.value1 = (unsigned int)s->exclude_pids[i];
        reg.value2 = 1;
        size_t rsz = sizeof(reg);
        int mib_pid[3] = { CTL_KERN, KERN_KDEBUG, KERN_KDPIDEX };
        (void)sysctl(mib_pid, 3, &reg, &rsz, NULL, 0);
    }

    /* Record walltime/mach_time anchor */
    gettimeofday(&s->start_walltime, NULL);
    s->start_mach_time = mach_absolute_time();

    /* 5. KERN_KDENABLE (initializes kernel threadmap & enables tracing) */
    int mib_en[4] = { CTL_KERN, KERN_KDEBUG, KERN_KDENABLE, KDEBUG_ENABLE_TRACE };
    sz = 0;
    if (sysctl(mib_en, 4, NULL, &sz, NULL, 0) != 0) {
        int err = errno ? errno : EINVAL;
        ktrace_kdremove_raw();
        s->kdebug_claimed = false;
        return err;
    }

    /* 6. KERN_KDTHRMAP (populate initial thread -> pid/execname map) */
    ktrace_load_kernel_thrmap(s);

    atomic_store(&s->stopping, false);
    atomic_store(&s->active, true);
    if (pthread_create(&s->reader_thread, NULL, ktrace_reader_main, s) != 0) {
        int err = errno ? errno : EAGAIN;
        atomic_store(&s->active, false);
        ktrace_kdremove_raw();
        s->kdebug_claimed = false;
        return err;
    }
    s->reader_running = true;
    return 0;
}

int ktrace_end(ktrace_session_t s, int mode) {
    (void)mode;
    if (!s) return EINVAL;

    /* Disable further kernel recording first so reader drains cleanly */
    if (s->kdebug_claimed) {
        int mib_dis[4] = { CTL_KERN, KERN_KDEBUG, KERN_KDENABLE, 0 };
        size_t sz = 0;
        (void)sysctl(mib_dis, 4, NULL, &sz, NULL, 0);
    }

    atomic_store(&s->stopping, true);
    if (s->reader_running) {
        pthread_join(s->reader_thread, NULL);
        s->reader_running = false;
    }

    if (s->kdebug_claimed) {
        ktrace_kdremove_raw();
        s->kdebug_claimed = false;
    }

    atomic_store(&s->active, false);

    if (s->completion_handler) {
        void (^done)(void) = s->completion_handler;
        if (s->dispatch_queue) {
            dispatch_async(s->dispatch_queue, done);
        } else {
            done();
        }
    }
    return 0;
}
