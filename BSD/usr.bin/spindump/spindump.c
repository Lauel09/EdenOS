/* SPDX-License-Identifier: MPL-2.0
 *
 * spindump: Sampling stack profiler for EdenOS (/usr/bin/spindump).
 *
 * Usage:
 *   spindump [pid | proc_name] [duration_sec [interval_ms]]
 *            [-o <file>] [-file <file>] [-notarget] [-heavy] [-flamegraph]
 *
 * Samples target process threads via Mach task_for_pid / task_suspend /
 * task_threads / thread_get_state / bounded FP unwind (arm64 PAC strip +
 * amd64 RBP) / task_resume, aggregates call stacks into a weighted tree,
 * symbolicates via CoreSymbolication.framework, and emits either Apple-style
 * indented call-tree text (.spin/.diag) or folded stacks (-flamegraph).
 */

#include <CoreSymbolication.h>

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <mach/kern_return.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <mach/thread_info.h>
#include <mach/thread_status.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/proc_info.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

extern int proc_listallpids(void *buffer, int buffersize);
extern int proc_name(int pid, void *buffer, uint32_t buffersize);
extern int proc_pidpath(int pid, void *buffer, uint32_t buffersize);

#define MAX_FRAMES 128u
#define MAX_THREADS 256u
#define SYM_CACHE_BUCKETS 4096u

static volatile sig_atomic_t g_stop = 0;

static void
on_signal(int sig)
{
    (void)sig;
    g_stop = 1;
}

#if defined(__aarch64__) || defined(__arm64__)
static inline uint64_t
arm64_strip_pac(uint64_t ptr)
{
    if (ptr == 0) return 0;
    return (ptr & (1ULL << 55)) ? (ptr | 0xFFFF000000000000ULL)
                                : (ptr & 0x0000FFFFFFFFFFFFULL);
}
#endif

static uint64_t
monotonic_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

/* -------------------------------------------------------------------------
 * PC -> Symbol cache (backed by CoreSymbolication.framework)
 * ------------------------------------------------------------------------- */
struct sym_info {
    uint64_t pc;
    bool is_ret;
    char label[384];    /* display key: symbol or 0xaddr */
    char detail[512];   /* full line: sym + off (img + off) [0xpc] (file:line) */
    struct sym_info *next;
};

struct sym_cache {
    struct sym_info *buckets[SYM_CACHE_BUCKETS];
    CSSymbolicatorRef sym;
};

static uint32_t
hash_pc(uint64_t pc, bool is_ret)
{
    uint64_t h = pc ^ (is_ret ? 0x9e3779b97f4a7c15ULL : 0ULL);
    h ^= h >> 33;
    h *= 0xff51afd7ed558ccdULL;
    h ^= h >> 33;
    return (uint32_t)(h & (SYM_CACHE_BUCKETS - 1));
}

static const struct sym_info *
sym_cache_lookup(struct sym_cache *sc, uint64_t pc, bool is_ret)
{
    uint32_t b = hash_pc(pc, is_ret);
    for (struct sym_info *e = sc->buckets[b]; e; e = e->next) {
        if (e->pc == pc && e->is_ret == is_ret) return e;
    }

    struct sym_info *e = calloc(1, sizeof(*e));
    if (!e) return NULL;
    e->pc = pc;
    e->is_ret = is_ret;

    uint64_t lookup = (is_ret && pc > 0) ? (pc - 1) : pc;
    const char *sname = NULL;
    uint64_t sym_off = 0;
    const char *img_name = NULL;
    uint64_t img_off = 0;
    const char *src_file = NULL;
    uint32_t src_line = 0;

    if (!CSIsNull(sc->sym)) {
        CSSymbolOwnerRef owner =
            CSSymbolicatorGetSymbolOwnerWithAddressAtTime(sc->sym, lookup, kCSNow);
        if (!CSIsNull(owner)) {
            img_name = CSSymbolOwnerGetName(owner);
            uint64_t base = CSSymbolOwnerGetBaseAddress(owner);
            if (pc >= base) img_off = pc - base;
        }
        CSSymbolRef sref =
            CSSymbolicatorGetSymbolWithAddressAtTime(sc->sym, lookup, kCSNow);
        if (!CSIsNull(sref)) {
            sname = CSSymbolGetName(sref);
            CSRange rng = CSSymbolGetRange(sref);
            if (pc >= rng.location) sym_off = pc - rng.location;
        }
        CSSourceInfoRef si =
            CSSymbolicatorGetSourceInfoWithAddressAtTime(sc->sym, lookup, kCSNow);
        if (!CSIsNull(si)) {
            src_file = CSSourceInfoGetFilename(si);
            src_line = CSSourceInfoGetLineNumber(si);
        }
    }

    if (sname && sname[0]) {
        snprintf(e->label, sizeof(e->label), "%s", sname);
    } else if (img_name && img_name[0]) {
        snprintf(e->label, sizeof(e->label), "%s+0x%llx",
                 img_name, (unsigned long long)img_off);
    } else {
        snprintf(e->label, sizeof(e->label), "0x%llx", (unsigned long long)pc);
    }

    if (sname && sname[0] && img_name && img_name[0] && src_file && src_file[0] && src_line > 0) {
        snprintf(e->detail, sizeof(e->detail), "%s + %llu (%s + %llu) [0x%llx] (%s:%u)",
                 sname, (unsigned long long)sym_off,
                 img_name, (unsigned long long)img_off,
                 (unsigned long long)pc, src_file, src_line);
    } else if (sname && sname[0] && img_name && img_name[0]) {
        snprintf(e->detail, sizeof(e->detail), "%s + %llu (%s + %llu) [0x%llx]",
                 sname, (unsigned long long)sym_off,
                 img_name, (unsigned long long)img_off,
                 (unsigned long long)pc);
    } else if (sname && sname[0]) {
        snprintf(e->detail, sizeof(e->detail), "%s + %llu [0x%llx]",
                 sname, (unsigned long long)sym_off, (unsigned long long)pc);
    } else if (img_name && img_name[0]) {
        snprintf(e->detail, sizeof(e->detail), "??? (%s + %llu) [0x%llx]",
                 img_name, (unsigned long long)img_off, (unsigned long long)pc);
    } else {
        snprintf(e->detail, sizeof(e->detail), "??? [0x%llx]", (unsigned long long)pc);
    }

    e->next = sc->buckets[b];
    sc->buckets[b] = e;
    return e;
}

static void
sym_cache_free(struct sym_cache *sc)
{
    for (uint32_t i = 0; i < SYM_CACHE_BUCKETS; i++) {
        struct sym_info *e = sc->buckets[i];
        while (e) {
            struct sym_info *n = e->next;
            free(e);
            e = n;
        }
        sc->buckets[i] = NULL;
    }
    if (!CSIsNull(sc->sym)) {
        CSRelease(sc->sym);
        sc->sym = kCSNull;
    }
}

/* -------------------------------------------------------------------------
 * Weighted call-tree trie (merged by symbol label)
 * ------------------------------------------------------------------------- */
struct tree_node {
    char *label;
    char *detail;
    uint32_t total_count;
    uint32_t leaf_count;
    struct tree_node **children;
    size_t nchildren;
    size_t cap;
};

static struct tree_node *
node_create(const char *label, const char *detail)
{
    struct tree_node *n = calloc(1, sizeof(*n));
    if (!n) return NULL;
    n->label = strdup(label ? label : "???");
    n->detail = strdup(detail ? detail : "???");
    return n;
}

static void
node_free(struct tree_node *n)
{
    if (!n) return;
    for (size_t i = 0; i < n->nchildren; i++) node_free(n->children[i]);
    free(n->children);
    free(n->label);
    free(n->detail);
    free(n);
}

static struct tree_node *
node_get_or_add_child(struct tree_node *parent, const char *label, const char *detail)
{
    for (size_t i = 0; i < parent->nchildren; i++) {
        if (strcmp(parent->children[i]->label, label) == 0) {
            return parent->children[i];
        }
    }
    if (parent->nchildren >= parent->cap) {
        size_t ncap = parent->cap ? parent->cap * 2 : 8;
        struct tree_node **nc = realloc(parent->children, ncap * sizeof(*nc));
        if (!nc) return NULL;
        parent->children = nc;
        parent->cap = ncap;
    }
    struct tree_node *child = node_create(label, detail);
    if (!child) return NULL;
    parent->children[parent->nchildren++] = child;
    return child;
}

static int
cmp_node_desc(const void *a, const void *b)
{
    const struct tree_node *na = *(const struct tree_node *const *)a;
    const struct tree_node *nb = *(const struct tree_node *const *)b;
    if (nb->total_count > na->total_count) return 1;
    if (nb->total_count < na->total_count) return -1;
    return strcmp(na->label, nb->label);
}

static void
sort_tree(struct tree_node *n)
{
    if (!n) return;
    if (n->nchildren > 1) {
        qsort(n->children, n->nchildren, sizeof(*n->children), cmp_node_desc);
    }
    for (size_t i = 0; i < n->nchildren; i++) {
        sort_tree(n->children[i]);
    }
}

static void
print_call_tree(FILE *fp, const struct tree_node *n, int depth)
{
    for (size_t i = 0; i < n->nchildren; i++) {
        const struct tree_node *c = n->children[i];
        for (int d = 0; d < depth; d++) fputs("  ", fp);
        fprintf(fp, "%u  %s\n", c->total_count, c->detail);
        print_call_tree(fp, c, depth + 1);
    }
}

static void
print_flamegraph_rec(FILE *fp, const struct tree_node *n, const char *prefix)
{
    for (size_t i = 0; i < n->nchildren; i++) {
        const struct tree_node *c = n->children[i];
        size_t plen = prefix ? strlen(prefix) : 0;
        size_t llen = strlen(c->label);
        char *next_pref = malloc(plen + llen + 2);
        if (!next_pref) continue;
        if (plen > 0) {
            memcpy(next_pref, prefix, plen);
            next_pref[plen] = ';';
            memcpy(next_pref + plen + 1, c->label, llen + 1);
        } else {
            memcpy(next_pref, c->label, llen + 1);
        }
        if (c->leaf_count > 0) {
            fprintf(fp, "%s %u\n", next_pref, c->leaf_count);
        }
        print_flamegraph_rec(fp, c, next_pref);
        free(next_pref);
    }
}

/* -------------------------------------------------------------------------
 * Per-thread sample accumulator
 * ------------------------------------------------------------------------- */
struct thread_bucket {
    uint64_t tid;
    uint32_t samples;
    struct tree_node *root;
};

struct proc_profile {
    pid_t pid;
    char name[128];
    char path[1024];
    uint32_t total_steps;
    struct thread_bucket *threads;
    size_t nthreads;
    size_t tcap;
    struct tree_node *merged_root;
    struct sym_cache sym_cache;
};

static struct thread_bucket *
get_thread_bucket(struct proc_profile *pp, uint64_t tid)
{
    for (size_t i = 0; i < pp->nthreads; i++) {
        if (pp->threads[i].tid == tid) return &pp->threads[i];
    }
    if (pp->nthreads >= pp->tcap) {
        size_t ncap = pp->tcap ? pp->tcap * 2 : 16;
        struct thread_bucket *nt = realloc(pp->threads, ncap * sizeof(*nt));
        if (!nt) return NULL;
        pp->threads = nt;
        pp->tcap = ncap;
    }
    struct thread_bucket *tb = &pp->threads[pp->nthreads++];
    memset(tb, 0, sizeof(*tb));
    tb->tid = tid;
    tb->root = node_create("root", "root");
    return tb;
}

static void
insert_stack_into_tree(struct tree_node *root, struct sym_cache *sc,
                       const uint64_t *pcs, uint32_t npcs, bool heavy_leaf_first)
{
    if (!root || npcs == 0) return;
    struct tree_node *cur = root;
    cur->total_count++;

    if (heavy_leaf_first) {
        /* Leaf-first (-heavy) */
        for (uint32_t i = 0; i < npcs; i++) {
            const struct sym_info *si = sym_cache_lookup(sc, pcs[i], i > 0);
            if (!si) break;
            cur = node_get_or_add_child(cur, si->label, si->detail);
            if (!cur) return;
            cur->total_count++;
        }
        cur->leaf_count++;
    } else {
        /* Root-first (standard Apple call tree & flamegraph) */
        for (int32_t i = (int32_t)npcs - 1; i >= 0; i--) {
            const struct sym_info *si = sym_cache_lookup(sc, pcs[i], i > 0);
            if (!si) break;
            cur = node_get_or_add_child(cur, si->label, si->detail);
            if (!cur) return;
            cur->total_count++;
        }
        cur->leaf_count++;
    }
}

/* -------------------------------------------------------------------------
 * Raw thread unwinding (arm64 PAC strip + amd64 RBP)
 * ------------------------------------------------------------------------- */
struct raw_sample {
    uint64_t tid;
    uint32_t npcs;
    uint64_t pcs[MAX_FRAMES];
};

static uint32_t
unwind_remote_thread(task_t task, thread_t th, uint64_t *pcs, uint32_t max_pcs)
{
    uint32_t npcs = 0;

#if defined(__aarch64__) || defined(__arm64__)
    arm_thread_state64_t ts;
    memset(&ts, 0, sizeof(ts));
    mach_msg_type_number_t cnt = ARM_THREAD_STATE64_COUNT;
    if (thread_get_state(th, ARM_THREAD_STATE64, (thread_state_t)&ts, &cnt) != KERN_SUCCESS) {
        return 0;
    }
    uint64_t pc = arm64_strip_pac(ts.__pc);
    uint64_t lr = arm64_strip_pac(ts.__lr);
    uint64_t fp_addr = arm64_strip_pac(ts.__fp);

    if (pc != 0 && npcs < max_pcs) pcs[npcs++] = pc;

    if (lr != 0 && lr != pc && npcs < max_pcs) {
        uint64_t first_pair[2] = {0, 0};
        mach_vm_size_t got = 0;
        bool fp_ok = (fp_addr != 0 && (fp_addr & 7ULL) == 0 &&
                      mach_vm_read_overwrite(task, fp_addr, sizeof(first_pair),
                          (mach_vm_address_t)(uintptr_t)first_pair, &got) == KERN_SUCCESS &&
                      got == sizeof(first_pair));
        if (!fp_ok || arm64_strip_pac(first_pair[1]) != lr) {
            pcs[npcs++] = lr;
        }
    }

    for (uint32_t i = 0; i < max_pcs && npcs < max_pcs &&
         fp_addr != 0 && (fp_addr & 7ULL) == 0; i++) {
        uint64_t pair[2] = {0, 0};
        mach_vm_size_t got = 0;
        if (mach_vm_read_overwrite(task, fp_addr, sizeof(pair),
                (mach_vm_address_t)(uintptr_t)pair, &got) != KERN_SUCCESS ||
            got != sizeof(pair)) {
            break;
        }
        uint64_t saved_lr = arm64_strip_pac(pair[1]);
        uint64_t next_fp = arm64_strip_pac(pair[0]);
        if (saved_lr != 0) pcs[npcs++] = saved_lr;
        if (next_fp <= fp_addr || (next_fp - fp_addr) > (16ULL << 20)) break;
        fp_addr = next_fp;
    }
#elif defined(__x86_64__)
    x86_thread_state64_t ts;
    memset(&ts, 0, sizeof(ts));
    mach_msg_type_number_t cnt = x86_THREAD_STATE64_COUNT;
    if (thread_get_state(th, x86_THREAD_STATE64, (thread_state_t)&ts, &cnt) != KERN_SUCCESS) {
        return 0;
    }
    uint64_t pc = ts.__rip;
    uint64_t fp_addr = ts.__rbp;

    if (pc != 0 && npcs < max_pcs) pcs[npcs++] = pc;

    for (uint32_t i = 0; i < max_pcs && npcs < max_pcs &&
         fp_addr != 0 && (fp_addr & 7ULL) == 0; i++) {
        uint64_t pair[2] = {0, 0};
        mach_vm_size_t got = 0;
        if (mach_vm_read_overwrite(task, fp_addr, sizeof(pair),
                (mach_vm_address_t)(uintptr_t)pair, &got) != KERN_SUCCESS ||
            got != sizeof(pair)) {
            break;
        }
        uint64_t saved_rip = pair[1];
        uint64_t next_fp = pair[0];
        if (saved_rip != 0) pcs[npcs++] = saved_rip;
        if (next_fp <= fp_addr || (next_fp - fp_addr) > (16ULL << 20)) break;
        fp_addr = next_fp;
    }
#else
    (void)task; (void)th; (void)pcs; (void)max_pcs;
#endif
    return npcs;
}

static bool
sample_process(pid_t pid, double duration_sec, uint32_t interval_ms,
               bool heavy, struct proc_profile *pp)
{
    memset(pp, 0, sizeof(*pp));
    pp->pid = pid;
    pp->merged_root = node_create("root", "root");
    pp->sym_cache.sym = kCSNull;

    (void)proc_name(pid, pp->name, sizeof(pp->name));
    (void)proc_pidpath(pid, pp->path, sizeof(pp->path));
    if (pp->name[0] == '\0' && pp->path[0] != '\0') {
        const char *b = strrchr(pp->path, '/');
        snprintf(pp->name, sizeof(pp->name), "%s", (b && b[1]) ? (b + 1) : pp->path);
    }
    if (pp->name[0] == '\0') {
        snprintf(pp->name, sizeof(pp->name), "pid_%d", (int)pid);
    }

    task_t task = MACH_PORT_NULL;
    kern_return_t kr = task_for_pid(mach_task_self(), pid, &task);
    if (kr != KERN_SUCCESS || !MACH_PORT_VALID(task)) {
        fprintf(stderr, "spindump: task_for_pid(%d) failed: %d\n", (int)pid, (int)kr);
        return false;
    }

    /* Build CoreSymbolication symbolicator up front while task is live */
    pp->sym_cache.sym = CSSymbolicatorCreateWithTask(task);

    struct raw_sample *batch = calloc(MAX_THREADS, sizeof(*batch));
    if (!batch) {
        mach_port_deallocate(mach_task_self(), task);
        return false;
    }

    uint64_t start_ns = monotonic_ns();
    uint64_t dur_ns = (uint64_t)(duration_sec * 1e9);
    if (dur_ns < 50000000ULL) dur_ns = 50000000ULL;
    uint64_t step_ns = (uint64_t)interval_ms * 1000000ULL;
    if (step_ns < 1000000ULL) step_ns = 1000000ULL;

    while (!g_stop) {
        uint64_t tick_start = monotonic_ns();
        if (pp->total_steps > 0 && (tick_start - start_ns) >= dur_ns) break;

        /* Brief suspend -> capture threads -> immediate resume */
        kr = task_suspend(task);
        if (kr != KERN_SUCCESS) break;

        thread_act_array_t threads = NULL;
        mach_msg_type_number_t tcnt = 0;
        uint32_t captured = 0;

        if (task_threads(task, &threads, &tcnt) == KERN_SUCCESS && threads) {
            uint32_t n = tcnt > MAX_THREADS ? MAX_THREADS : tcnt;
            for (uint32_t i = 0; i < n; i++) {
                thread_identifier_info_data_t idinfo;
                mach_msg_type_number_t idcnt = THREAD_IDENTIFIER_INFO_COUNT;
                uint64_t tid = i;
                if (thread_info(threads[i], THREAD_IDENTIFIER_INFO,
                        (thread_info_t)&idinfo, &idcnt) == KERN_SUCCESS) {
                    tid = idinfo.thread_id;
                }
                batch[captured].tid = tid;
                batch[captured].npcs = unwind_remote_thread(
                    task, threads[i], batch[captured].pcs, MAX_FRAMES);
                if (batch[captured].npcs > 0) captured++;
            }
            for (mach_msg_type_number_t i = 0; i < tcnt; i++) {
                (void)mach_port_deallocate(mach_task_self(), threads[i]);
            }
            (void)vm_deallocate(mach_task_self(), (vm_address_t)threads,
                                tcnt * sizeof(thread_t));
        }

        (void)task_resume(task);
        pp->total_steps++;

        /* Symbolicate and aggregate offline (after task_resume) */
        for (uint32_t i = 0; i < captured; i++) {
            struct thread_bucket *tb = get_thread_bucket(pp, batch[i].tid);
            if (tb) {
                tb->samples++;
                insert_stack_into_tree(tb->root, &pp->sym_cache,
                                       batch[i].pcs, batch[i].npcs, heavy);
            }
            insert_stack_into_tree(pp->merged_root, &pp->sym_cache,
                                   batch[i].pcs, batch[i].npcs, heavy);
        }

        uint64_t now = monotonic_ns();
        if ((now - start_ns) >= dur_ns) break;
        uint64_t elapsed = now - tick_start;
        if (elapsed < step_ns) {
            uint64_t sleep_us = (step_ns - elapsed) / 1000ULL;
            if (sleep_us > 0) usleep((useconds_t)sleep_us);
        }
    }

    free(batch);
    (void)mach_port_deallocate(mach_task_self(), task);

    for (size_t i = 0; i < pp->nthreads; i++) {
        sort_tree(pp->threads[i].root);
    }
    sort_tree(pp->merged_root);
    return (pp->total_steps > 0);
}

static void
free_proc_profile(struct proc_profile *pp)
{
    for (size_t i = 0; i < pp->nthreads; i++) {
        node_free(pp->threads[i].root);
    }
    free(pp->threads);
    node_free(pp->merged_root);
    sym_cache_free(&pp->sym_cache);
}

static pid_t
find_pid_by_name(const char *target)
{
    int bytes = proc_listallpids(NULL, 0);
    if (bytes <= 0) return -1;
    int max_pids = (bytes / (int)sizeof(int)) + 64;
    int *pids = calloc((size_t)max_pids, sizeof(int));
    if (!pids) return -1;

    int got_bytes = proc_listallpids(pids, max_pids * (int)sizeof(int));
    int count = got_bytes > 0 ? got_bytes / (int)sizeof(int) : 0;
    pid_t found = -1;
    pid_t self = getpid();

    for (int i = 0; i < count; i++) {
        if (pids[i] <= 0 || pids[i] == self) continue;
        char name[256] = {0};
        if (proc_name(pids[i], name, sizeof(name)) > 0 && strcmp(name, target) == 0) {
            found = pids[i];
            break;
        }
        char path[1024] = {0};
        if (proc_pidpath(pids[i], path, sizeof(path)) > 0) {
            const char *b = strrchr(path, '/');
            b = (b && b[1]) ? (b + 1) : path;
            if (strcmp(b, target) == 0) {
                found = pids[i];
                break;
            }
        }
    }
    free(pids);
    return found;
}

static bool
is_number(const char *s)
{
    if (!s || !s[0]) return false;
    for (const char *p = s; *p; p++) {
        if (!isdigit((unsigned char)*p)) return false;
    }
    return true;
}

static void
usage(void)
{
    fprintf(stderr,
            "Usage: spindump [pid | proc_name] [duration_sec [interval_ms]]\n"
            "                [-o <file>] [-file <file>] [-notarget] [-heavy] [-flamegraph]\n");
}

int
main(int argc, char **argv)
{
    const char *target_arg = NULL;
    double duration_sec = 10.0;
    uint32_t interval_ms = 10;
    const char *out_path = NULL;
    bool notarget = false;
    bool heavy = false;
    bool flamegraph = false;

    int pos_idx = 0;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (strcmp(a, "-h") == 0 || strcmp(a, "--help") == 0) {
            usage();
            return 0;
        } else if ((strcmp(a, "-o") == 0 || strcmp(a, "-file") == 0) && i + 1 < argc) {
            out_path = argv[++i];
        } else if (strcmp(a, "-notarget") == 0) {
            notarget = true;
        } else if (strcmp(a, "-heavy") == 0) {
            heavy = true;
        } else if (strcmp(a, "-flamegraph") == 0) {
            flamegraph = true;
        } else if (a[0] == '-') {
            fprintf(stderr, "spindump: unknown option '%s'\n", a);
            usage();
            return 2;
        } else {
            if (!notarget && pos_idx == 0) {
                target_arg = a;
                pos_idx = 1;
            } else if ((notarget && pos_idx == 0) || (!notarget && pos_idx == 1)) {
                duration_sec = atof(a);
                if (duration_sec <= 0.0) duration_sec = 1.0;
                pos_idx++;
            } else if ((notarget && pos_idx == 1) || (!notarget && pos_idx == 2)) {
                int iv = atoi(a);
                if (iv > 0) interval_ms = (uint32_t)iv;
                pos_idx++;
            }
        }
    }

    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);

    pid_t pid = -1;
    if (!notarget) {
        if (!target_arg) {
            notarget = true;
        } else if (is_number(target_arg)) {
            pid = (pid_t)atoi(target_arg);
        } else {
            pid = find_pid_by_name(target_arg);
            if (pid <= 0) {
                fprintf(stderr, "spindump: process '%s' not found\n", target_arg);
                return 1;
            }
        }
    }

    if (notarget) {
        /* Default to sampling pid 1 (launchd) or self's parent if -notarget */
        pid = getppid();
        if (pid <= 0) pid = 1;
    }

    struct proc_profile pp;
    if (!sample_process(pid, duration_sec, interval_ms, heavy && !flamegraph, &pp)) {
        free_proc_profile(&pp);
        return 1;
    }

    FILE *fp = stdout;
    char tmp_path[1040] = {0};
    if (out_path) {
        snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", out_path);
        fp = fopen(tmp_path, "w");
        if (!fp) {
            fprintf(stderr, "spindump: failed to open '%s': %s\n", out_path, strerror(errno));
            free_proc_profile(&pp);
            return 1;
        }
    }

    if (flamegraph) {
        print_flamegraph_rec(fp, pp.merged_root, NULL);
    } else {
        time_t now = time(NULL);
        struct tm tm_now;
        gmtime_r(&now, &tm_now);
        char dt[64];
        strftime(dt, sizeof(dt), "%Y-%m-%d %H:%M:%S +0000", &tm_now);
#if defined(__aarch64__) || defined(__arm64__)
        const char *arch_str = "arm64";
#elif defined(__x86_64__)
        const char *arch_str = "x86_64";
#else
        const char *arch_str = "unknown";
#endif
        fprintf(fp, "Date/Time:        %s\n", dt);
        fprintf(fp, "OS Version:       EdenOS 1.0 (Darwin 19.6.0)\n");
        fprintf(fp, "Architecture:     %s\n", arch_str);
        fprintf(fp, "Report Version:   32\n");
        fprintf(fp, "Duration:         %.2fs\n", duration_sec);
        fprintf(fp, "Steps:            %u (%ums sampling interval)\n\n",
                pp.total_steps, interval_ms);

        fprintf(fp, "Process:          %s [%d]\n", pp.name, (int)pp.pid);
        fprintf(fp, "Path:             %s\n", pp.path[0] ? pp.path : "(unknown)");
        fprintf(fp, "Architecture:     %s\n", arch_str);
        fprintf(fp, "Footprint:        N/A\n\n");

        for (size_t i = 0; i < pp.nthreads; i++) {
            const struct thread_bucket *tb = &pp.threads[i];
            fprintf(fp, "  Thread 0x%llx    %u samples (1-%u)%s\n",
                    (unsigned long long)tb->tid, tb->samples, tb->samples,
                    heavy ? "  [heaviest stack first]" : "");
            print_call_tree(fp, tb->root, 2);
            fputc('\n', fp);
        }
    }

    if (out_path) {
        fflush(fp);
        fsync(fileno(fp));
        fclose(fp);
        if (rename(tmp_path, out_path) != 0) {
            unlink(tmp_path);
            fprintf(stderr, "spindump: failed to rename output to '%s'\n", out_path);
            free_proc_profile(&pp);
            return 1;
        }
    }

    free_proc_profile(&pp);
    return 0;
}
