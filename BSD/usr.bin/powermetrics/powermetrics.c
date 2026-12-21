// SPDX-License-Identifier: MPL-2.0
// BSD/usr.bin/powermetrics/powermetrics.c
// System CPU, VM, task, interrupt, disk, network, thermal & GPU metrics CLI
// powered by libedentelemetry.dylib (+ optional ktrace wakeup/interrupt sampling).

#include <edentelemetry/edentelemetry.h>
#include <ktrace/session.h>

#include <errno.h>
#include <getopt.h>
#include <inttypes.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define SAMP_CPU        (1U << 0)
#define SAMP_TASKS      (1U << 1)
#define SAMP_INTERRUPTS (1U << 2)
#define SAMP_DISK       (1U << 3)
#define SAMP_NETWORK    (1U << 4)
#define SAMP_THERMAL    (1U << 5)
#define SAMP_GPU        (1U << 6)

typedef enum {
    FMT_TEXT = 0,
    FMT_JSON = 1,
    FMT_PLIST = 2
} output_fmt_t;

static volatile sig_atomic_t g_stop = 0;

static void
on_signal(int sig)
{
    (void)sig;
    g_stop = 1;
}

static void
usage(void)
{
    fprintf(stderr,
        "usage: powermetrics [--samplers list] [-i ms] [-n count] [-f text|plist|json] [-o file]\n"
        "  samplers: cpu_power,tasks,interrupts,disk,network,thermal,gpu,all\n");
}

static uint32_t
parse_samplers(const char *arg)
{
    uint32_t mask = 0;
    char *copy = strdup(arg);
    if (!copy) return SAMP_CPU | SAMP_TASKS | SAMP_DISK | SAMP_NETWORK | SAMP_THERMAL | SAMP_GPU;
    char *save = NULL;
    for (char *tok = strtok_r(copy, ",", &save); tok; tok = strtok_r(NULL, ",", &save)) {
        if (strcmp(tok, "cpu_power") == 0 || strcmp(tok, "cpu") == 0) {
            mask |= SAMP_CPU;
        } else if (strcmp(tok, "tasks") == 0 || strcmp(tok, "procs") == 0) {
            mask |= SAMP_TASKS;
        } else if (strcmp(tok, "interrupts") == 0 || strcmp(tok, "int") == 0) {
            mask |= SAMP_INTERRUPTS;
        } else if (strcmp(tok, "disk") == 0) {
            mask |= SAMP_DISK;
        } else if (strcmp(tok, "network") == 0 || strcmp(tok, "net") == 0) {
            mask |= SAMP_NETWORK;
        } else if (strcmp(tok, "thermal") == 0) {
            mask |= SAMP_THERMAL;
        } else if (strcmp(tok, "gpu") == 0 || strcmp(tok, "gpu_power") == 0) {
            mask |= SAMP_GPU;
        } else if (strcmp(tok, "all") == 0) {
            mask = SAMP_CPU | SAMP_TASKS | SAMP_INTERRUPTS | SAMP_DISK |
                   SAMP_NETWORK | SAMP_THERMAL | SAMP_GPU;
        } else {
            fprintf(stderr, "powermetrics: ignoring unknown sampler '%s'\n", tok);
        }
    }
    free(copy);
    return mask ? mask : (SAMP_CPU | SAMP_TASKS);
}

static void
json_escape(FILE *fp, const char *s)
{
    fputc('"', fp);
    for (const unsigned char *p = (const unsigned char *)s; p && *p; p++) {
        switch (*p) {
        case '"':  fputs("\\\"", fp); break;
        case '\\': fputs("\\\\", fp); break;
        case '\n': fputs("\\n", fp); break;
        case '\r': fputs("\\r", fp); break;
        case '\t': fputs("\\t", fp); break;
        default:
            if (*p < 0x20) fprintf(fp, "\\u%04x", *p);
            else fputc(*p, fp);
            break;
        }
    }
    fputc('"', fp);
}

static void
xml_escape(FILE *fp, const char *s)
{
    for (const char *p = s; p && *p; p++) {
        switch (*p) {
        case '&': fputs("&amp;", fp); break;
        case '<': fputs("&lt;", fp); break;
        case '>': fputs("&gt;", fp); break;
        default:  fputc(*p, fp); break;
        }
    }
}

static int
cmp_proc_cpu_desc(const void *a, const void *b)
{
    const eden_telemetry_proc_t *pa = (const eden_telemetry_proc_t *)a;
    const eden_telemetry_proc_t *pb = (const eden_telemetry_proc_t *)b;
    uint64_t ta = pa->cpu_user_ns + pa->cpu_system_ns;
    uint64_t tb = pb->cpu_user_ns + pb->cpu_system_ns;
    if (ta < tb) return 1;
    if (ta > tb) return -1;
    return (pa->pid < pb->pid) ? -1 : (pa->pid > pb->pid ? 1 : 0);
}

static uint64_t
sample_ktrace_interrupts(int interval_ms)
{
    __block uint64_t intr_count = 0;
    ktrace_session_t s = ktrace_session_create();
    if (!s) return 0;

    ktrace_events_range(s,
        KDBG_EVENTID(DBG_MACH, DBG_MACH_EXCP_INTR, 0),
        KDBG_EVENTID(DBG_MACH, DBG_MACH_EXCP_INTR, 0x3FFF),
        ^(struct trace_point *tp) {
            (void)tp;
            intr_count++;
        });

    if (ktrace_start(s, NULL) != 0) {
        ktrace_session_destroy(s);
        return 0;
    }

    int sleep_ms = interval_ms > 0 ? interval_ms : 200;
    if (sleep_ms > 500) sleep_ms = 500;
    struct timespec ts;
    ts.tv_sec = sleep_ms / 1000;
    ts.tv_nsec = (sleep_ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);

    ktrace_end(s, 0);
    ktrace_session_destroy(s);
    return intr_count;
}

static void
emit_text(FILE *fp, int sample_idx, uint32_t samplers,
          const eden_telemetry_snapshot_t *prev,
          const eden_telemetry_snapshot_t *curr,
          uint64_t ktrace_intr)
{
    double elapsed_s = 0.0;
    if (prev && curr->timestamp_ns > prev->timestamp_ns) {
        elapsed_s = (double)(curr->timestamp_ns - prev->timestamp_ns) / 1e9;
    }

    fprintf(fp, "*** Sampled system activity #%d (elapsed %.2fs) ***\n\n",
            sample_idx + 1, elapsed_s);

    if (samplers & SAMP_CPU) {
        uint64_t du = 0, ds = 0, di = 0, dn = 0;
        uint64_t cu = 0, cs = 0, ci = 0, cn = 0;
        for (size_t i = 0; i < curr->cpu_count; i++) {
            cu += curr->cpu_cores[i].user_ticks;
            cs += curr->cpu_cores[i].system_ticks;
            ci += curr->cpu_cores[i].idle_ticks;
            cn += curr->cpu_cores[i].nice_ticks;
            if (prev && i < prev->cpu_count) {
                du += curr->cpu_cores[i].user_ticks - prev->cpu_cores[i].user_ticks;
                ds += curr->cpu_cores[i].system_ticks - prev->cpu_cores[i].system_ticks;
                di += curr->cpu_cores[i].idle_ticks - prev->cpu_cores[i].idle_ticks;
                dn += curr->cpu_cores[i].nice_ticks - prev->cpu_cores[i].nice_ticks;
            }
        }
        (void)cn;
        uint64_t dtot = du + ds + di + dn;
        double active_pct = dtot ? (100.0 * (double)(du + ds + dn) / (double)dtot) : 0.0;
        fprintf(fp, "**** Processor usage ****\n");
        fprintf(fp, "CPUs: %zu  Active: %.2f%%  Cumulative ticks (user=%" PRIu64 " sys=%" PRIu64 " idle=%" PRIu64 ")\n",
                curr->cpu_count, active_pct, cu, cs, ci);
        fprintf(fp, "Memory: total=%" PRIu64 " MiB  free=%" PRIu64 " MiB  active=%" PRIu64 " MiB  wired=%" PRIu64 " MiB\n\n",
                curr->vm.memsize_bytes / (1024ULL * 1024ULL),
                (curr->vm.free_pages * curr->vm.page_size) / (1024ULL * 1024ULL),
                (curr->vm.active_pages * curr->vm.page_size) / (1024ULL * 1024ULL),
                (curr->vm.wire_pages * curr->vm.page_size) / (1024ULL * 1024ULL));
    }

    if (samplers & SAMP_INTERRUPTS) {
        fprintf(fp, "**** Interrupts ****\n");
        fprintf(fp, "ktrace sampled interrupts: %" PRIu64 "\n\n", ktrace_intr);
    }

    if (samplers & SAMP_TASKS) {
        fprintf(fp, "**** Running tasks (%zu total, top 15 by CPU) ****\n", curr->proc_count);
        fprintf(fp, "%-20s %6s %10s %10s %10s %8s\n",
                "Name", "PID", "CPU(ms)", "RSS(KiB)", "Wakeups", "Threads");
        size_t n = curr->proc_count < 15 ? curr->proc_count : 15;
        for (size_t i = 0; i < n; i++) {
            const eden_telemetry_proc_t *p = &curr->procs[i];
            double cpu_ms = (double)(p->cpu_user_ns + p->cpu_system_ns) / 1e6;
            fprintf(fp, "%-20.20s %6d %10.1f %10" PRIu64 " %10" PRIu64 " %8u\n",
                    p->name[0] ? p->name : "?", p->pid, cpu_ms,
                    p->resident_bytes / 1024ULL,
                    p->idle_wakeups + p->interrupt_wakeups,
                    p->thread_count);
        }
        fputc('\n', fp);
    }

    if (samplers & SAMP_DISK) {
        fprintf(fp, "**** Disk activity (%zu devices) ****\n", curr->disk_count);
        for (size_t i = 0; i < curr->disk_count; i++) {
            const eden_telemetry_disk_t *d = &curr->disks[i];
            fprintf(fp, "  %-24s read=%" PRIu64 " B (%" PRIu64 " ops)  write=%" PRIu64 " B (%" PRIu64 " ops)\n",
                    d->name, d->bytes_read, d->ops_read, d->bytes_written, d->ops_written);
        }
        fputc('\n', fp);
    }

    if (samplers & SAMP_NETWORK) {
        fprintf(fp, "**** Network activity (%zu interfaces) ****\n", curr->net_count);
        for (size_t i = 0; i < curr->net_count; i++) {
            const eden_telemetry_net_t *n = &curr->nets[i];
            fprintf(fp, "  %-12s in=%" PRIu64 " B (%" PRIu64 " pkts)  out=%" PRIu64 " B (%" PRIu64 " pkts)\n",
                    n->name, n->ibytes, n->ipackets, n->obytes, n->opackets);
        }
        fputc('\n', fp);
    }

    if (samplers & SAMP_THERMAL) {
        fprintf(fp, "**** Thermal ****\n");
        if (curr->thermal.available) {
            fprintf(fp, "  temp=%.1f C  pressure=%d  source=%s\n\n",
                    curr->thermal.cpu_temp_c, curr->thermal.pressure_level, curr->thermal.source);
        } else {
            fprintf(fp, "  N/A (%s)\n\n", curr->thermal.source[0] ? curr->thermal.source : "unsupported");
        }
    }

    if (samplers & SAMP_GPU) {
        fprintf(fp, "**** GPU ****\n");
        if (curr->gpu.available) {
            fprintf(fp, "  %s  util=%.1f%%  mem=%" PRIu64 " B\n\n",
                    curr->gpu.name, curr->gpu.utilization_pct, curr->gpu.memory_used_bytes);
        } else {
            fprintf(fp, "  N/A (%s)\n\n", curr->gpu.name[0] ? curr->gpu.name : "unsupported");
        }
    }
}

static void
emit_json_sample(FILE *fp, uint32_t samplers,
                 const eden_telemetry_snapshot_t *prev,
                 const eden_telemetry_snapshot_t *curr,
                 uint64_t ktrace_intr)
{
    double elapsed_s = 0.0;
    if (prev && curr->timestamp_ns > prev->timestamp_ns) {
        elapsed_s = (double)(curr->timestamp_ns - prev->timestamp_ns) / 1e9;
    }

    fprintf(fp, "{\n");
    fprintf(fp, "  \"timestamp_ns\": %" PRIu64 ",\n", curr->timestamp_ns);
    fprintf(fp, "  \"walltime_sec\": %" PRId64 ",\n", curr->walltime_sec);
    fprintf(fp, "  \"elapsed_sec\": %.6f", elapsed_s);

    if (samplers & SAMP_CPU) {
        uint64_t cu = 0, cs = 0, ci = 0, cn = 0;
        uint64_t du = 0, ds = 0, di = 0, dn = 0;
        for (size_t i = 0; i < curr->cpu_count; i++) {
            cu += curr->cpu_cores[i].user_ticks;
            cs += curr->cpu_cores[i].system_ticks;
            ci += curr->cpu_cores[i].idle_ticks;
            cn += curr->cpu_cores[i].nice_ticks;
            if (prev && i < prev->cpu_count) {
                du += curr->cpu_cores[i].user_ticks - prev->cpu_cores[i].user_ticks;
                ds += curr->cpu_cores[i].system_ticks - prev->cpu_cores[i].system_ticks;
                di += curr->cpu_cores[i].idle_ticks - prev->cpu_cores[i].idle_ticks;
                dn += curr->cpu_cores[i].nice_ticks - prev->cpu_cores[i].nice_ticks;
            }
        }
        uint64_t dtot = du + ds + di + dn;
        double active_pct = dtot ? (100.0 * (double)(du + ds + dn) / (double)dtot) : 0.0;
        fprintf(fp, ",\n  \"cpu_power\": {\n");
        fprintf(fp, "    \"cpu_count\": %zu,\n", curr->cpu_count);
        fprintf(fp, "    \"active_pct\": %.2f,\n", active_pct);
        fprintf(fp, "    \"user_ticks\": %" PRIu64 ",\n", cu);
        fprintf(fp, "    \"system_ticks\": %" PRIu64 ",\n", cs);
        fprintf(fp, "    \"idle_ticks\": %" PRIu64 ",\n", ci);
        fprintf(fp, "    \"nice_ticks\": %" PRIu64 ",\n", cn);
        fprintf(fp, "    \"vm\": {\n");
        fprintf(fp, "      \"page_size\": %" PRIu64 ",\n", curr->vm.page_size);
        fprintf(fp, "      \"memsize_bytes\": %" PRIu64 ",\n", curr->vm.memsize_bytes);
        fprintf(fp, "      \"free_pages\": %" PRIu64 ",\n", curr->vm.free_pages);
        fprintf(fp, "      \"active_pages\": %" PRIu64 ",\n", curr->vm.active_pages);
        fprintf(fp, "      \"wire_pages\": %" PRIu64 ",\n", curr->vm.wire_pages);
        fprintf(fp, "      \"faults\": %" PRIu64 "\n", curr->vm.faults);
        fprintf(fp, "    }\n  }");
    }

    if (samplers & SAMP_INTERRUPTS) {
        fprintf(fp, ",\n  \"interrupts\": {\"ktrace_count\": %" PRIu64 "}", ktrace_intr);
    }

    if (samplers & SAMP_TASKS) {
        fprintf(fp, ",\n  \"tasks\": {\n    \"count\": %zu,\n    \"processes\": [\n", curr->proc_count);
        size_t n = curr->proc_count < 32 ? curr->proc_count : 32;
        for (size_t i = 0; i < n; i++) {
            const eden_telemetry_proc_t *p = &curr->procs[i];
            fprintf(fp, "      {\"pid\": %d, \"name\": ", p->pid);
            json_escape(fp, p->name);
            fprintf(fp, ", \"cpu_user_ns\": %" PRIu64 ", \"cpu_system_ns\": %" PRIu64
                        ", \"resident_bytes\": %" PRIu64 ", \"idle_wakeups\": %" PRIu64
                        ", \"threads\": %u}%s\n",
                    p->cpu_user_ns, p->cpu_system_ns, p->resident_bytes,
                    p->idle_wakeups, p->thread_count, (i + 1 < n) ? "," : "");
        }
        fprintf(fp, "    ]\n  }");
    }

    if (samplers & SAMP_DISK) {
        fprintf(fp, ",\n  \"disk\": [\n");
        for (size_t i = 0; i < curr->disk_count; i++) {
            const eden_telemetry_disk_t *d = &curr->disks[i];
            fprintf(fp, "    {\"name\": ");
            json_escape(fp, d->name);
            fprintf(fp, ", \"bytes_read\": %" PRIu64 ", \"bytes_written\": %" PRIu64
                        ", \"ops_read\": %" PRIu64 ", \"ops_written\": %" PRIu64 "}%s\n",
                    d->bytes_read, d->bytes_written, d->ops_read, d->ops_written,
                    (i + 1 < curr->disk_count) ? "," : "");
        }
        fprintf(fp, "  ]");
    }

    if (samplers & SAMP_NETWORK) {
        fprintf(fp, ",\n  \"network\": [\n");
        for (size_t i = 0; i < curr->net_count; i++) {
            const eden_telemetry_net_t *n = &curr->nets[i];
            fprintf(fp, "    {\"name\": ");
            json_escape(fp, n->name);
            fprintf(fp, ", \"ibytes\": %" PRIu64 ", \"obytes\": %" PRIu64
                        ", \"ipackets\": %" PRIu64 ", \"opackets\": %" PRIu64 "}%s\n",
                    n->ibytes, n->obytes, n->ipackets, n->opackets,
                    (i + 1 < curr->net_count) ? "," : "");
        }
        fprintf(fp, "  ]");
    }

    if (samplers & SAMP_THERMAL) {
        fprintf(fp, ",\n  \"thermal\": {\"available\": %s, \"cpu_temp_c\": %.2f, \"pressure_level\": %d, \"source\": ",
                curr->thermal.available ? "true" : "false",
                curr->thermal.cpu_temp_c, curr->thermal.pressure_level);
        json_escape(fp, curr->thermal.source);
        fputc('}', fp);
    }

    if (samplers & SAMP_GPU) {
        fprintf(fp, ",\n  \"gpu\": {\"available\": %s, \"utilization_pct\": %.2f, \"memory_used_bytes\": %" PRIu64 ", \"name\": ",
                curr->gpu.available ? "true" : "false",
                curr->gpu.utilization_pct, curr->gpu.memory_used_bytes);
        json_escape(fp, curr->gpu.name);
        fputc('}', fp);
    }

    fprintf(fp, "\n}\n");
}

static void
emit_plist_sample(FILE *fp, uint32_t samplers, const eden_telemetry_snapshot_t *curr)
{
    fprintf(fp, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
                "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
                "<plist version=\"1.0\">\n<dict>\n");
    fprintf(fp, "  <key>timestamp_ns</key><integer>%" PRIu64 "</integer>\n", curr->timestamp_ns);
    if (samplers & SAMP_CPU) {
        fprintf(fp, "  <key>cpu_count</key><integer>%zu</integer>\n", curr->cpu_count);
        fprintf(fp, "  <key>memsize_bytes</key><integer>%" PRIu64 "</integer>\n", curr->vm.memsize_bytes);
    }
    if (samplers & SAMP_TASKS) {
        fprintf(fp, "  <key>task_count</key><integer>%zu</integer>\n", curr->proc_count);
        fprintf(fp, "  <key>tasks</key><array>\n");
        size_t n = curr->proc_count < 16 ? curr->proc_count : 16;
        for (size_t i = 0; i < n; i++) {
            fprintf(fp, "    <dict><key>pid</key><integer>%d</integer><key>name</key><string>",
                    curr->procs[i].pid);
            xml_escape(fp, curr->procs[i].name);
            fprintf(fp, "</string></dict>\n");
        }
        fprintf(fp, "  </array>\n");
    }
    fprintf(fp, "</dict>\n</plist>\n");
}

int
main(int argc, char **argv)
{
    uint32_t samplers = SAMP_CPU | SAMP_TASKS | SAMP_DISK | SAMP_NETWORK | SAMP_THERMAL | SAMP_GPU;
    int interval_ms = 500;
    int count = 0;
    output_fmt_t fmt = FMT_TEXT;
    const char *out_path = NULL;

    static const struct option long_opts[] = {
        { "samplers", required_argument, NULL, 's' },
        { "sample-count", required_argument, NULL, 'n' },
        { "sample-rate", required_argument, NULL, 'i' },
        { "format", required_argument, NULL, 'f' },
        { "output-file", required_argument, NULL, 'o' },
        { "help", no_argument, NULL, 'h' },
        { NULL, 0, NULL, 0 }
    };

    int ch;
    while ((ch = getopt_long(argc, argv, "s:i:n:f:o:h", long_opts, NULL)) != -1) {
        switch (ch) {
        case 's': samplers = parse_samplers(optarg); break;
        case 'i': interval_ms = atoi(optarg); if (interval_ms < 0) interval_ms = 0; break;
        case 'n': count = atoi(optarg); break;
        case 'f':
            if (strcmp(optarg, "json") == 0) fmt = FMT_JSON;
            else if (strcmp(optarg, "plist") == 0) fmt = FMT_PLIST;
            else fmt = FMT_TEXT;
            break;
        case 'o': out_path = optarg; break;
        case 'h': usage(); return 0;
        default:  usage(); return 2;
        }
    }

    FILE *fp = stdout;
    if (out_path) {
        fp = fopen(out_path, "w");
        if (!fp) {
            fprintf(stderr, "powermetrics: fopen(%s): %s\n", out_path, strerror(errno));
            return 1;
        }
    }

    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);

    uint32_t lib_flags = 0;
    if (samplers & SAMP_CPU)     lib_flags |= EDEN_TELEMETRY_CPU | EDEN_TELEMETRY_VM;
    if (samplers & SAMP_TASKS)   lib_flags |= EDEN_TELEMETRY_PROCS;
    if (samplers & SAMP_DISK)    lib_flags |= EDEN_TELEMETRY_DISK;
    if (samplers & SAMP_NETWORK) lib_flags |= EDEN_TELEMETRY_NET;
    if (samplers & SAMP_THERMAL) lib_flags |= EDEN_TELEMETRY_THERMAL;
    if (samplers & SAMP_GPU)     lib_flags |= EDEN_TELEMETRY_GPU;
    if (lib_flags == 0) lib_flags = EDEN_TELEMETRY_CPU;

    eden_telemetry_snapshot_t prev;
    memset(&prev, 0, sizeof(prev));
    bool have_prev = false;

    if (interval_ms > 0) {
        if (eden_telemetry_sample(&prev, lib_flags) == 0) {
            have_prev = true;
        }
    }

    if (fmt == FMT_JSON && count != 1) {
        fputs("[\n", fp);
    }

    int emitted = 0;
    while (!g_stop && (count <= 0 || emitted < count)) {
        uint64_t ktrace_intr = 0;
        if (samplers & SAMP_INTERRUPTS) {
            ktrace_intr = sample_ktrace_interrupts(interval_ms);
        } else if (interval_ms > 0) {
            struct timespec ts;
            ts.tv_sec = interval_ms / 1000;
            ts.tv_nsec = (interval_ms % 1000) * 1000000L;
            nanosleep(&ts, NULL);
        }

        eden_telemetry_snapshot_t curr;
        if (eden_telemetry_sample(&curr, lib_flags) != 0) {
            fprintf(stderr, "powermetrics: eden_telemetry_sample failed\n");
            break;
        }
        if (curr.proc_count > 1 && curr.procs) {
            qsort(curr.procs, curr.proc_count, sizeof(curr.procs[0]), cmp_proc_cpu_desc);
        }

        if (fmt == FMT_JSON) {
            if (count != 1 && emitted > 0) fputs(",\n", fp);
            emit_json_sample(fp, samplers, have_prev ? &prev : NULL, &curr, ktrace_intr);
        } else if (fmt == FMT_PLIST) {
            emit_plist_sample(fp, samplers, &curr);
        } else {
            emit_text(fp, emitted, samplers, have_prev ? &prev : NULL, &curr, ktrace_intr);
        }
        fflush(fp);

        if (have_prev) eden_telemetry_free(&prev);
        prev = curr;
        have_prev = true;
        emitted++;
    }

    if (fmt == FMT_JSON && count != 1) {
        fputs("]\n", fp);
    }
    if (have_prev) eden_telemetry_free(&prev);
    if (out_path && fp) fclose(fp);
    return emitted > 0 ? 0 : 1;
}
