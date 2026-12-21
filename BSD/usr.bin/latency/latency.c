// SPDX-License-Identifier: MPL-2.0
// BSD/usr.bin/latency/latency.c
// Scheduling, interrupt, and VM fault latency histograms over ktrace.framework.

#include <ktrace/session.h>
#include <errno.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/kdebug.h>
#include <unistd.h>

static _Atomic bool g_stop = false;

static void on_sig(int sig) {
    (void)sig;
    atomic_store(&g_stop, true);
}

static void usage(void) {
    fprintf(stderr, "usage: latency [-m] [-t seconds] [-l logfile]\n");
}

#define MAX_SAMPLES 65536
#define HIST_BUCKETS 10

typedef struct {
    const char *label;
    uint64_t *samples_us;
    size_t count;
    size_t cap;
    uint64_t total_events;
    uint64_t buckets[HIST_BUCKETS]; /* <10, <25, <50, <100, <250, <500, <1000, <5000, <10000, >=10000 us */
} lat_tracker_t;

static const uint64_t kBucketUpper[HIST_BUCKETS - 1] = {
    10, 25, 50, 100, 250, 500, 1000, 5000, 10000
};

static void tracker_init(lat_tracker_t *t, const char *label) {
    memset(t, 0, sizeof(*t));
    t->label = label;
    t->cap = MAX_SAMPLES;
    t->samples_us = calloc(t->cap, sizeof(uint64_t));
}

static void tracker_record(lat_tracker_t *t, uint64_t us) {
    t->total_events++;
    if (t->samples_us && t->count < t->cap) {
        t->samples_us[t->count++] = us;
    }
    size_t b = HIST_BUCKETS - 1;
    for (size_t i = 0; i < HIST_BUCKETS - 1; i++) {
        if (us < kBucketUpper[i]) {
            b = i;
            break;
        }
    }
    t->buckets[b]++;
}

static int cmp_u64(const void *a, const void *b) {
    uint64_t va = *(const uint64_t *)a;
    uint64_t vb = *(const uint64_t *)b;
    return (va > vb) - (va < vb);
}

static void tracker_report(FILE *out, lat_tracker_t *t) {
    if (t->count == 0) {
        fprintf(out, "%-16s samples=0 total_events=%llu min=0us avg=0.0us p99=0us max=0us\n",
                t->label, (unsigned long long)t->total_events);
        return;
    }
    qsort(t->samples_us, t->count, sizeof(uint64_t), cmp_u64);
    uint64_t sum = 0;
    for (size_t i = 0; i < t->count; i++) sum += t->samples_us[i];
    uint64_t min_v = t->samples_us[0];
    uint64_t max_v = t->samples_us[t->count - 1];
    uint64_t p99_v = t->samples_us[(t->count * 99) / 100];
    double avg_v = (double)sum / (double)t->count;

    fprintf(out, "%-16s samples=%zu total_events=%llu min=%lluus avg=%.1fus p99=%lluus max=%lluus\n",
            t->label, t->count, (unsigned long long)t->total_events,
            (unsigned long long)min_v, avg_v,
            (unsigned long long)p99_v, (unsigned long long)max_v);
    fprintf(out, "  histogram(us): <10:%llu <25:%llu <50:%llu <100:%llu <250:%llu <500:%llu <1ms:%llu <5ms:%llu <10ms:%llu >=10ms:%llu\n",
            (unsigned long long)t->buckets[0], (unsigned long long)t->buckets[1],
            (unsigned long long)t->buckets[2], (unsigned long long)t->buckets[3],
            (unsigned long long)t->buckets[4], (unsigned long long)t->buckets[5],
            (unsigned long long)t->buckets[6], (unsigned long long)t->buckets[7],
            (unsigned long long)t->buckets[8], (unsigned long long)t->buckets[9]);
}

#define MAX_CPU_SLOTS 64

int main(int argc, char **argv) {
    int duration_sec = 1;
    const char *log_path = NULL;
    bool machine_mode = false;

    int ch;
    while ((ch = getopt(argc, argv, "t:l:mh")) != -1) {
        switch (ch) {
        case 't':
            duration_sec = atoi(optarg);
            if (duration_sec <= 0) duration_sec = 1;
            break;
        case 'l':
            log_path = optarg;
            break;
        case 'm':
            machine_mode = true;
            break;
        case 'h':
        default:
            usage();
            return (ch == 'h') ? 0 : 2;
        }
    }
    (void)machine_mode;

    ktrace_session_t s = ktrace_session_create();
    if (!s) {
        fprintf(stderr, "latency: failed to create ktrace session\n");
        return 1;
    }

    lat_tracker_t sched_lat, intr_lat, vm_lat;
    tracker_init(&sched_lat, "SCHEDULER");
    tracker_init(&intr_lat, "INTERRUPT");
    tracker_init(&vm_lat, "VM_FAULT");

    lat_tracker_t *p_sched = &sched_lat;
    lat_tracker_t *p_intr = &intr_lat;
    lat_tracker_t *p_vm = &vm_lat;

    uint64_t *last_sched_ns = calloc(MAX_CPU_SLOTS, sizeof(uint64_t));
    uint64_t *intr_start_ns = calloc(MAX_CPU_SLOTS, sizeof(uint64_t));
    uint64_t *vm_start_ns = calloc(MAX_CPU_SLOTS, sizeof(uint64_t));

    void (^cb)(ktrace_event_t) = ^(ktrace_event_t ev) {
        uint32_t sub = KDBG_EXTRACT_SUBCLASS(ev->debugid);
        uint32_t func = ev->debugid & (DBG_FUNC_START | DBG_FUNC_END);
        uint32_t cpu = ev->cpuid % MAX_CPU_SLOTS;
        uint64_t ns = 0;
        ktrace_convert_timestamp_to_nanoseconds(s, ev->timestamp, &ns);

        if (sub == DBG_MACH_SCHED) {
            if (last_sched_ns[cpu] > 0 && ns >= last_sched_ns[cpu]) {
                uint64_t us = (ns - last_sched_ns[cpu]) / 1000ULL;
                if (us < 1000000ULL) tracker_record(p_sched, us);
            }
            last_sched_ns[cpu] = ns;
        } else if (sub == DBG_MACH_EXCP_INTR) {
            if (func == DBG_FUNC_START) {
                intr_start_ns[cpu] = ns;
            } else if (func == DBG_FUNC_END && intr_start_ns[cpu] > 0 && ns >= intr_start_ns[cpu]) {
                tracker_record(p_intr, (ns - intr_start_ns[cpu]) / 1000ULL);
                intr_start_ns[cpu] = 0;
            } else {
                tracker_record(p_intr, 0);
            }
        } else if (sub == DBG_MACH_VM) {
            if (func == DBG_FUNC_START) {
                vm_start_ns[cpu] = ns;
            } else if (func == DBG_FUNC_END && vm_start_ns[cpu] > 0 && ns >= vm_start_ns[cpu]) {
                tracker_record(p_vm, (ns - vm_start_ns[cpu]) / 1000ULL);
                vm_start_ns[cpu] = 0;
            } else {
                tracker_record(p_vm, 0);
            }
        }
    };

    ktrace_events_range(s, KDBG_CLASS_ENCODE(DBG_MACH, DBG_MACH_SCHED),
                        KDBG_CLASS_ENCODE(DBG_MACH, DBG_MACH_SCHED + 1), cb);
    ktrace_events_range(s, KDBG_CLASS_ENCODE(DBG_MACH, DBG_MACH_EXCP_INTR),
                        KDBG_CLASS_ENCODE(DBG_MACH, DBG_MACH_EXCP_INTR + 1), cb);
    ktrace_events_range(s, KDBG_CLASS_ENCODE(DBG_MACH, DBG_MACH_VM),
                        KDBG_CLASS_ENCODE(DBG_MACH, DBG_MACH_VM + 1), cb);

    int rc = ktrace_start(s, NULL);
    if (rc != 0) {
        fprintf(stderr, "latency: ktrace_start failed: %s (%d)\n", strerror(rc), rc);
        ktrace_session_destroy(s);
        return 1;
    }

    signal(SIGINT, on_sig);
    signal(SIGTERM, on_sig);

    for (int i = 0; i < duration_sec * 10 && !atomic_load(&g_stop); i++) {
        usleep(100000);
    }

    ktrace_end(s, 1);

    FILE *out = stdout;
    if (log_path) {
        FILE *fp = fopen(log_path, "w");
        if (fp) out = fp;
    }

    fprintf(out, "EdenOS Kernel Latency Report (window=%ds)\n", duration_sec);
    tracker_report(out, &sched_lat);
    tracker_report(out, &intr_lat);
    tracker_report(out, &vm_lat);
    fflush(out);
    if (out != stdout) fclose(out);

    free(sched_lat.samples_us);
    free(intr_lat.samples_us);
    free(vm_lat.samples_us);
    free(last_sched_ns);
    free(intr_start_ns);
    free(vm_start_ns);
    ktrace_session_destroy(s);
    return 0;
}
