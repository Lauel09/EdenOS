/* SPDX-License-Identifier: MPL-2.0 */
/* /usr/bin/log — Unified Logging CLI for EdenOS
 * Supports: log stream, log show [<archive>], log collect, log config, log stats
 */

#include "../../Frameworks/OSLog/elog_reader.h"
#include <ctype.h>
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>

typedef enum {
    STYLE_DEFAULT = 0,
    STYLE_COMPACT = 1,
    STYLE_SYSLOG  = 2,
    STYLE_JSON    = 3,
    STYLE_NDJSON  = 4,
} output_style_t;

static volatile sig_atomic_t g_stop = 0;

static void on_signal(int sig) {
    (void)sig;
    g_stop = 1;
}

static const char *source_name(uint8_t s) {
    switch (s) {
    case ELOG_SOURCE_KERNEL:   return "Kernel";
    case ELOG_SOURCE_OS_LOG:   return "OSLog";
    case ELOG_SOURCE_SIGNPOST: return "Signpost";
    case ELOG_SOURCE_SYSLOG:   return "Syslog";
    case ELOG_SOURCE_ACTIVITY: return "Activity";
    default:                   return "Unknown";
    }
}

static const char *level_name(uint8_t l) {
    switch (l) {
    case ELOG_LEVEL_DEBUG:   return "Debug";
    case ELOG_LEVEL_INFO:    return "Info";
    case ELOG_LEVEL_DEFAULT: return "Default";
    case ELOG_LEVEL_ERROR:   return "Error";
    case ELOG_LEVEL_FAULT:   return "Fault";
    default:                 return "Default";
    }
}

static const char *signpost_type_name(uint8_t t) {
    switch (t) {
    case ELOG_SP_TYPE_EVENT: return "Event";
    case ELOG_SP_TYPE_BEGIN: return "Begin";
    case ELOG_SP_TYPE_END:   return "End";
    default:                 return "None";
    }
}

static const char *signpost_scope_name(uint8_t s) {
    switch (s) {
    case ELOG_SP_SCOPE_THREAD:  return "Thread";
    case ELOG_SP_SCOPE_PROCESS: return "Process";
    case ELOG_SP_SCOPE_SYSTEM:  return "System";
    default:                    return "None";
    }
}

static void format_timestamp(uint64_t wall_ns, char *buf, size_t cap) {
    time_t sec = (time_t)(wall_ns / 1000000000ULL);
    uint32_t usec = (uint32_t)((wall_ns % 1000000000ULL) / 1000ULL);
    struct tm tm;
    localtime_r(&sec, &tm);
    char base[32], tz[8];
    strftime(base, sizeof(base), "%Y-%m-%d %H:%M:%S", &tm);
    strftime(tz, sizeof(tz), "%z", &tm);
    snprintf(buf, cap, "%s.%06u%s", base, usec, tz);
}

static void print_json_escaped(FILE *fp, const char *s, size_t len) {
    fputc('"', fp);
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        switch (c) {
        case '"':  fputs("\\\"", fp); break;
        case '\\': fputs("\\\\", fp); break;
        case '\b': fputs("\\b", fp); break;
        case '\f': fputs("\\f", fp); break;
        case '\n': fputs("\\n", fp); break;
        case '\r': fputs("\\r", fp); break;
        case '\t': fputs("\\t", fp); break;
        default:
            if (c < 0x20)
                fprintf(fp, "\\u%04x", c);
            else
                fputc((int)c, fp);
            break;
        }
    }
    fputc('"', fp);
}

static void print_record(FILE *fp, output_style_t style, bool first_json,
                         uint8_t source, uint8_t level, uint64_t wall_ns,
                         uint64_t mono_ns, uint32_t pid, uint64_t tid,
                         uint32_t uid, uint64_t aid, uint64_t paid,
                         uint64_t spid, uint8_t sptype, uint8_t spscope,
                         uint16_t dropped_before,
                         const char *sub, size_t sub_len,
                         const char *cat, size_t cat_len,
                         const char *proc, size_t proc_len,
                         const char *msg, size_t msg_len,
                         const char *spname, size_t spname_len) {
    char ts[48];
    format_timestamp(wall_ns, ts, sizeof(ts));

    if (style == STYLE_JSON || style == STYLE_NDJSON) {
        if (style == STYLE_JSON && !first_json)
            fputs(",\n", fp);
        fputs("{\"timestamp\":", fp);
        print_json_escaped(fp, ts, strlen(ts));
        fprintf(fp,
            ",\"wallTimeNs\":%llu,\"machTimestamp\":%llu,"
            "\"processID\":%u,\"threadID\":%llu,\"uid\":%u,"
            "\"activityIdentifier\":%llu,\"parentActivityIdentifier\":%llu,"
            "\"signpostIdentifier\":%llu,\"signpostType\":\"%s\",\"signpostScope\":\"%s\","
            "\"droppedBefore\":%u,\"source\":\"%s\",\"messageType\":\"%s\","
            "\"subsystem\":",
            (unsigned long long)wall_ns, (unsigned long long)mono_ns,
            pid, (unsigned long long)tid, uid,
            (unsigned long long)aid, (unsigned long long)paid,
            (unsigned long long)spid, signpost_type_name(sptype), signpost_scope_name(spscope),
            (unsigned)dropped_before, source_name(source), level_name(level));
        print_json_escaped(fp, sub, sub_len);
        fputs(",\"category\":", fp);
        print_json_escaped(fp, cat, cat_len);
        fputs(",\"process\":", fp);
        print_json_escaped(fp, proc, proc_len);
        fputs(",\"processImagePath\":", fp);
        print_json_escaped(fp, proc, proc_len);
        fputs(",\"signpostName\":", fp);
        print_json_escaped(fp, spname, spname_len);
        fputs(",\"eventMessage\":", fp);
        print_json_escaped(fp, msg, msg_len);
        fputc('}', fp);
        if (style == STYLE_NDJSON)
            fputc('\n', fp);
        return;
    }

    if (style == STYLE_COMPACT) {
        fprintf(fp, "%s %c %.*s[%u:%llx] [%.*s:%.*s] ",
                ts, level_name(level)[0],
                (int)proc_len, proc, pid, (unsigned long long)tid,
                (int)sub_len, sub, (int)cat_len, cat);
        if (source == ELOG_SOURCE_SIGNPOST) {
            fprintf(fp, "[signpost:%s:%.*s id=%llu] ",
                    signpost_type_name(sptype), (int)spname_len, spname,
                    (unsigned long long)spid);
        }
        fprintf(fp, "%.*s\n", (int)msg_len, msg);
        return;
    }

    if (style == STYLE_SYSLOG) {
        fprintf(fp, "%s %.*s[%u]: (%.*s) %.*s\n",
                ts, (int)proc_len, proc, pid,
                (int)sub_len, sub, (int)msg_len, msg);
        return;
    }

    /* STYLE_DEFAULT */
    fprintf(fp, "%s  0x%-8llx %-8s 0x%-8llx %-6u 0    %.*s: [%.*s:%.*s] ",
            ts, (unsigned long long)tid, level_name(level),
            (unsigned long long)aid, pid,
            (int)proc_len, proc, (int)sub_len, sub, (int)cat_len, cat);
    if (source == ELOG_SOURCE_SIGNPOST) {
        fprintf(fp, "<signpost %s %.*s id=%llu> ",
                signpost_type_name(sptype), (int)spname_len, spname,
                (unsigned long long)spid);
    } else if (source == ELOG_SOURCE_ACTIVITY) {
        fprintf(fp, "<activity id=0x%llx parent=0x%llx> ",
                (unsigned long long)aid, (unsigned long long)paid);
    }
    fprintf(fp, "%.*s\n", (int)msg_len, msg);
}

static bool parse_duration_ns(const char *s, uint64_t *out_ns) {
    if (!s || !*s) return false;
    char *end = NULL;
    double val = strtod(s, &end);
    if (end == s || val < 0) return false;
    double mult = 1.0;
    if (*end == 's' || *end == 'S' || *end == '\0') mult = 1.0;
    else if (*end == 'm' || *end == 'M') mult = 60.0;
    else if (*end == 'h' || *end == 'H') mult = 3600.0;
    else if (*end == 'd' || *end == 'D') mult = 86400.0;
    else return false;
    *out_ns = (uint64_t)(val * mult * 1e9);
    return true;
}

static bool parse_datetime_ns(const char *s, uint64_t *out_ns) {
    struct tm tm;
    memset(&tm, 0, sizeof(tm));
    tm.tm_isdst = -1;
    if (sscanf(s, "%d-%d-%d %d:%d:%d",
               &tm.tm_year, &tm.tm_mon, &tm.tm_mday,
               &tm.tm_hour, &tm.tm_min, &tm.tm_sec) < 3) {
        return false;
    }
    tm.tm_year -= 1900;
    tm.tm_mon -= 1;
    time_t t = mktime(&tm);
    if (t < 0) return false;
    *out_ns = (uint64_t)t * 1000000000ULL;
    return true;
}

static output_style_t parse_style(const char *s) {
    if (!s) return STYLE_DEFAULT;
    if (strcasecmp(s, "compact") == 0) return STYLE_COMPACT;
    if (strcasecmp(s, "syslog") == 0)  return STYLE_SYSLOG;
    if (strcasecmp(s, "json") == 0)    return STYLE_JSON;
    if (strcasecmp(s, "ndjson") == 0)  return STYLE_NDJSON;
    return STYLE_DEFAULT;
}

static uint32_t parse_level_mask_min(const char *s) {
    if (!s) return 0;
    if (strcasecmp(s, "debug") == 0)   return 0x1Fu;
    if (strcasecmp(s, "info") == 0)    return 0x1Eu;
    if (strcasecmp(s, "default") == 0) return 0x1Cu;
    if (strcasecmp(s, "error") == 0)   return 0x18u;
    if (strcasecmp(s, "fault") == 0)   return 0x10u;
    return 0;
}

static uint32_t parse_source_bit(const char *s) {
    if (!s) return 0;
    if (strcasecmp(s, "kernel") == 0)   return (1u << ELOG_SOURCE_KERNEL);
    if (strcasecmp(s, "os_log") == 0 || strcasecmp(s, "oslog") == 0)
        return (1u << ELOG_SOURCE_OS_LOG);
    if (strcasecmp(s, "signpost") == 0) return (1u << ELOG_SOURCE_SIGNPOST);
    if (strcasecmp(s, "syslog") == 0)   return (1u << ELOG_SOURCE_SYSLOG);
    if (strcasecmp(s, "activity") == 0) return (1u << ELOG_SOURCE_ACTIVITY);
    return 0;
}

/* Lightweight NSPredicate subset parser for CLI --predicate:
 * Handles AND-joined clauses of: key == "val", key == 123, key CONTAINS "val",
 * key BEGINSWITH "val" (case-insensitive [c] optional). */
static void apply_predicate_to_filter(const char *pred, elog_query_filter_t *flt,
                                      char storage[8][256], int *stor_idx) {
    if (!pred || !*pred) return;
    const char *p = pred;
    while (*p && *stor_idx < 8) {
        while (*p && (isspace((unsigned char)*p) || *p == '(' || *p == ')')) p++;
        if (!*p) break;
        if (strncasecmp(p, "AND", 3) == 0 && (isspace((unsigned char)p[3]) || p[3] == '(')) {
            p += 3;
            continue;
        }
        /* Read key */
        char key[64];
        size_t ki = 0;
        while (*p && (isalnum((unsigned char)*p) || *p == '_') && ki < sizeof(key) - 1)
            key[ki++] = *p++;
        key[ki] = '\0';
        while (*p && isspace((unsigned char)*p)) p++;

        /* Read operator */
        char op[32];
        size_t oi = 0;
        while (*p && !isspace((unsigned char)*p) && *p != '"' && *p != '\'' && oi < sizeof(op) - 1)
            op[oi++] = *p++;
        op[oi] = '\0';
        while (*p && isspace((unsigned char)*p)) p++;

        /* Read value (quoted or bare) */
        char *val = storage[*stor_idx];
        size_t vi = 0;
        if (*p == '"' || *p == '\'') {
            char q = *p++;
            while (*p && *p != q && vi < 255) {
                if (*p == '\\' && p[1]) p++;
                val[vi++] = *p++;
            }
            if (*p == q) p++;
        } else {
            while (*p && !isspace((unsigned char)*p) && *p != ')' && vi < 255)
                val[vi++] = *p++;
        }
        val[vi] = '\0';
        (*stor_idx)++;

        if (strcasecmp(key, "subsystem") == 0) {
            flt->subsystem = val;
        } else if (strcasecmp(key, "category") == 0) {
            flt->category = val;
        } else if (strcasecmp(key, "process") == 0) {
            flt->process = val;
        } else if (strcasecmp(key, "processID") == 0 || strcasecmp(key, "processIdentifier") == 0) {
            flt->has_pid = true;
            flt->pid = (uint32_t)strtoul(val, NULL, 10);
        } else if (strcasecmp(key, "eventMessage") == 0 || strcasecmp(key, "composedMessage") == 0) {
            flt->message_contains = val;
        } else if (strcasecmp(key, "signpostName") == 0) {
            flt->signpost_name = val;
            flt->source_mask |= (1u << ELOG_SOURCE_SIGNPOST);
        } else if (strcasecmp(key, "source") == 0) {
            flt->source_mask |= parse_source_bit(val);
        } else if (strcasecmp(key, "messageType") == 0 || strcasecmp(key, "level") == 0) {
            uint32_t b = 0;
            if (strcasecmp(val, "debug") == 0) b = 1u << ELOG_LEVEL_DEBUG;
            else if (strcasecmp(val, "info") == 0) b = 1u << ELOG_LEVEL_INFO;
            else if (strcasecmp(val, "default") == 0 || strcasecmp(val, "notice") == 0) b = 1u << ELOG_LEVEL_DEFAULT;
            else if (strcasecmp(val, "error") == 0) b = 1u << ELOG_LEVEL_ERROR;
            else if (strcasecmp(val, "fault") == 0) b = 1u << ELOG_LEVEL_FAULT;
            if (b) flt->level_mask |= b;
        }
        (void)op;
    }
}

static bool parsed_matches_filter(const elog_parsed_t *r, const elog_query_filter_t *f) {
    if (f->level_mask != 0 && ((f->level_mask & (1u << r->level)) == 0)) return false;
    if (f->source_mask != 0 && ((f->source_mask & (1u << r->source)) == 0)) return false;
    if (f->has_pid && r->pid != f->pid) return false;
    if (f->subsystem && *f->subsystem) {
        size_t n = strlen(f->subsystem);
        if (n != r->sub_len || memcmp(f->subsystem, r->subsystem, n) != 0) return false;
    }
    if (f->category && *f->category) {
        size_t n = strlen(f->category);
        if (n != r->cat_len || memcmp(f->category, r->category, n) != 0) return false;
    }
    if (f->process && *f->process) {
        size_t n = strlen(f->process);
        if (n != r->proc_len || memcmp(f->process, r->process, n) != 0) return false;
    }
    if (f->signpost_name && *f->signpost_name) {
        size_t n = strlen(f->signpost_name);
        if (n != r->spname_len || memcmp(f->signpost_name, r->signpost_name, n) != 0) return false;
    }
    if (f->message_contains && *f->message_contains) {
        size_t n = strlen(f->message_contains);
        bool found = false;
        if (n <= r->msg_len) {
            for (size_t i = 0; i + n <= r->msg_len; i++) {
                if (memcmp(r->message + i, f->message_contains, n) == 0) {
                    found = true;
                    break;
                }
            }
        }
        if (!found) return false;
    }
    return true;
}

static int cmd_show(int argc, char **argv) {
    elog_query_filter_t flt;
    memset(&flt, 0, sizeof(flt));
    output_style_t style = STYLE_DEFAULT;
    const char *archive = NULL;
    const char *predicate = NULL;
    bool want_info = false, want_debug = false, want_signpost = false;
    char pred_buf[8][256];
    int pred_idx = 0;

    for (int i = 0; i < argc; i++) {
        const char *a = argv[i];
        if (strcmp(a, "--last") == 0 && i + 1 < argc) {
            uint64_t dur = 0;
            if (parse_duration_ns(argv[++i], &dur)) {
                struct timespec now;
                clock_gettime(CLOCK_REALTIME, &now);
                uint64_t now_ns = (uint64_t)now.tv_sec * 1000000000ULL + (uint64_t)now.tv_nsec;
                flt.start_wall_ns = now_ns > dur ? now_ns - dur : 1;
            }
        } else if (strcmp(a, "--start") == 0 && i + 1 < argc) {
            (void)parse_datetime_ns(argv[++i], &flt.start_wall_ns);
        } else if (strcmp(a, "--end") == 0 && i + 1 < argc) {
            (void)parse_datetime_ns(argv[++i], &flt.end_wall_ns);
        } else if (strcmp(a, "--predicate") == 0 && i + 1 < argc) {
            predicate = argv[++i];
        } else if (strcmp(a, "--style") == 0 && i + 1 < argc) {
            style = parse_style(argv[++i]);
        } else if (strcmp(a, "--json") == 0) {
            style = STYLE_JSON;
        } else if (strcmp(a, "--info") == 0) {
            want_info = true;
        } else if (strcmp(a, "--debug") == 0) {
            want_debug = true;
        } else if (strcmp(a, "--signpost") == 0) {
            want_signpost = true;
        } else if (strcmp(a, "--reverse") == 0) {
            flt.reverse = true;
        } else if (strcmp(a, "--subsystem") == 0 && i + 1 < argc) {
            flt.subsystem = argv[++i];
        } else if (strcmp(a, "--category") == 0 && i + 1 < argc) {
            flt.category = argv[++i];
        } else if (strcmp(a, "--process") == 0 && i + 1 < argc) {
            const char *pv = argv[++i];
            char *end = NULL;
            unsigned long pid = strtoul(pv, &end, 10);
            if (end && *end == '\0' && *pv) {
                flt.has_pid = true;
                flt.pid = (uint32_t)pid;
            } else {
                flt.process = pv;
            }
        } else if (strcmp(a, "--source") == 0 && i + 1 < argc) {
            flt.source_mask |= parse_source_bit(argv[++i]);
        } else if (strcmp(a, "--level") == 0 && i + 1 < argc) {
            flt.level_mask = parse_level_mask_min(argv[++i]);
        } else if (a[0] != '-' && !archive) {
            archive = a;
        }
    }

    if (predicate)
        apply_predicate_to_filter(predicate, &flt, pred_buf, &pred_idx);
    if (want_debug)
        flt.level_mask = 0; /* all levels including debug */
    else if (want_info && flt.level_mask == 0)
        flt.level_mask = 0x1Eu;
    if (want_signpost && flt.source_mask != 0)
        flt.source_mask |= (1u << ELOG_SOURCE_SIGNPOST);

    elog_record_list_t list;
    elog_record_list_init(&list);
    char errbuf[256];
    errbuf[0] = '\0';
    if (!elog_query_store(archive, archive == NULL, &flt, &list, errbuf, sizeof(errbuf))) {
        fprintf(stderr, "log show: %s\n", errbuf[0] ? errbuf : "query failed");
        elog_record_list_free(&list);
        return 1;
    }

    if (style == STYLE_JSON)
        fputs("[\n", stdout);
    for (size_t i = 0; i < list.count; i++) {
        const elog_owned_record_t *r = &list.items[i];
        print_record(stdout, style, i == 0,
                     r->source, r->level, r->wall_ns, r->mono_ns,
                     r->pid, r->tid, r->uid, r->activity_id, r->parent_activity_id,
                     r->signpost_id, r->signpost_type, r->signpost_scope,
                     r->dropped_before,
                     r->subsystem ? r->subsystem : "", r->subsystem ? strlen(r->subsystem) : 0,
                     r->category ? r->category : "", r->category ? strlen(r->category) : 0,
                     r->process ? r->process : "", r->process ? strlen(r->process) : 0,
                     r->message ? r->message : "", r->message ? strlen(r->message) : 0,
                     r->signpost_name ? r->signpost_name : "", r->signpost_name ? strlen(r->signpost_name) : 0);
    }
    if (style == STYLE_JSON)
        fputs("\n]\n", stdout);

    elog_record_list_free(&list);
    return 0;
}

static int cmd_stream(int argc, char **argv) {
    elog_query_filter_t flt;
    memset(&flt, 0, sizeof(flt));
    output_style_t style = STYLE_DEFAULT;
    const char *predicate = NULL;
    int timeout_sec = 0;
    size_t max_count = 0;
    char pred_buf[8][256];
    int pred_idx = 0;

    for (int i = 0; i < argc; i++) {
        const char *a = argv[i];
        if (strcmp(a, "--predicate") == 0 && i + 1 < argc) {
            predicate = argv[++i];
        } else if (strcmp(a, "--style") == 0 && i + 1 < argc) {
            style = parse_style(argv[++i]);
        } else if (strcmp(a, "--json") == 0) {
            style = STYLE_NDJSON;
        } else if (strcmp(a, "--level") == 0 && i + 1 < argc) {
            flt.level_mask = parse_level_mask_min(argv[++i]);
        } else if (strcmp(a, "--info") == 0) {
            flt.level_mask = 0x1Eu;
        } else if (strcmp(a, "--debug") == 0) {
            flt.level_mask = 0x1Fu;
        } else if (strcmp(a, "--subsystem") == 0 && i + 1 < argc) {
            flt.subsystem = argv[++i];
        } else if (strcmp(a, "--category") == 0 && i + 1 < argc) {
            flt.category = argv[++i];
        } else if (strcmp(a, "--process") == 0 && i + 1 < argc) {
            const char *pv = argv[++i];
            char *end = NULL;
            unsigned long pid = strtoul(pv, &end, 10);
            if (end && *end == '\0' && *pv) {
                flt.has_pid = true;
                flt.pid = (uint32_t)pid;
            } else {
                flt.process = pv;
            }
        } else if (strcmp(a, "--source") == 0 && i + 1 < argc) {
            flt.source_mask |= parse_source_bit(argv[++i]);
        } else if (strcmp(a, "--timeout") == 0 && i + 1 < argc) {
            timeout_sec = atoi(argv[++i]);
        } else if (strcmp(a, "--count") == 0 && i + 1 < argc) {
            max_count = (size_t)strtoull(argv[++i], NULL, 10);
        } else if (strcmp(a, "--color") == 0 && i + 1 < argc) {
            i++;
        }
    }

    if (predicate)
        apply_predicate_to_filter(predicate, &flt, pred_buf, &pred_idx);

    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);

    int fd = elog_ctl_open_stream();
    if (fd < 0) {
        fprintf(stderr, "log stream: cannot connect to logd\n");
        return 1;
    }

    uint8_t *buf = NULL;
    size_t cap = 0;
    size_t emitted = 0;
    time_t deadline = timeout_sec > 0 ? time(NULL) + timeout_sec : 0;

    if (style == STYLE_JSON)
        fputs("[\n", stdout);
    fflush(stdout);

    while (!g_stop) {
        if (deadline > 0) {
            time_t now = time(NULL);
            if (now >= deadline)
                break;
            struct pollfd pfd = { .fd = fd, .events = POLLIN, .revents = 0 };
            int pr = poll(&pfd, 1, (int)((deadline - now) * 1000));
            if (pr <= 0)
                continue;
        }
        uint32_t flen = 0;
        int rc = elog_read_stream_frame(fd, &buf, &cap, &flen);
        if (rc <= 0)
            break;
        elog_parsed_t r;
        if (!elog_parse_frame(buf, flen, &r, true))
            continue;
        if (!parsed_matches_filter(&r, &flt))
            continue;
        print_record(stdout, style, emitted == 0,
                     r.source, r.level, r.wall_ns, r.mono_ns,
                     r.pid, r.tid, r.uid, r.activity_id, r.parent_activity_id,
                     r.signpost_id, r.signpost_type, r.signpost_scope,
                     r.dropped_before,
                     r.subsystem, r.sub_len, r.category, r.cat_len,
                     r.process, r.proc_len, r.message, r.msg_len,
                     r.signpost_name, r.spname_len);
        fflush(stdout);
        emitted++;
        if (max_count > 0 && emitted >= max_count)
            break;
    }

    if (style == STYLE_JSON)
        fputs("\n]\n", stdout);
    fflush(stdout);
    free(buf);
    close(fd);
    return 0;
}

static int cmd_collect(int argc, char **argv) {
    const char *output = NULL;
    uint64_t since_ns = 0;
    for (int i = 0; i < argc; i++) {
        if ((strcmp(argv[i], "--output") == 0 || strcmp(argv[i], "-o") == 0) && i + 1 < argc) {
            output = argv[++i];
        } else if (strcmp(argv[i], "--last") == 0 && i + 1 < argc) {
            uint64_t dur = 0;
            if (parse_duration_ns(argv[++i], &dur)) {
                struct timespec now;
                clock_gettime(CLOCK_REALTIME, &now);
                uint64_t now_ns = (uint64_t)now.tv_sec * 1000000000ULL + (uint64_t)now.tv_nsec;
                since_ns = now_ns > dur ? now_ns - dur : 1;
            }
        } else if (strcmp(argv[i], "--size") == 0 && i + 1 < argc) {
            i++;
        }
    }
    if (!output) {
        fprintf(stderr, "usage: log collect --output <path.logarchive> [--last <dur>]\n");
        return 2;
    }
    char errbuf[256];
    errbuf[0] = '\0';
    if (!elog_collect_archive(NULL, output, since_ns, errbuf, sizeof(errbuf))) {
        fprintf(stderr, "log collect: %s\n", errbuf[0] ? errbuf : "failed");
        return 1;
    }
    printf("Collected log archive to %s\n", output);
    return 0;
}

static int cmd_config(int argc, char **argv) {
    bool want_status = false;
    bool want_reset = false;
    const char *subsystem = "*";
    const char *mode = NULL;

    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--status") == 0) {
            want_status = true;
        } else if (strcmp(argv[i], "--reset") == 0) {
            want_reset = true;
        } else if (strcmp(argv[i], "--subsystem") == 0 && i + 1 < argc) {
            subsystem = argv[++i];
        } else if (strcmp(argv[i], "--mode") == 0 && i + 1 < argc) {
            mode = argv[++i];
        }
    }

    char cmd[512];
    if (want_reset) {
        snprintf(cmd, sizeof(cmd), "reset");
    } else if (mode && *mode) {
        snprintf(cmd, sizeof(cmd), "set %s %s", subsystem, mode);
    } else {
        (void)want_status;
        snprintf(cmd, sizeof(cmd), "status");
    }

    char resp[4096];
    resp[0] = '\0';
    if (!elog_ctl_config(cmd, resp, sizeof(resp))) {
        fprintf(stderr, "log config: cannot communicate with logd\n");
        return 1;
    }
    fputs(resp, stdout);
    return (strncmp(resp, "ERR", 3) == 0) ? 1 : 0;
}

static int cmd_stats(int argc, char **argv) {
    bool want_json = false;
    const char *proc_filter = NULL;
    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--json") == 0) want_json = true;
        else if (strcmp(argv[i], "--overview") == 0) {}
        else if (strcmp(argv[i], "--process") == 0 && i + 1 < argc) proc_filter = argv[++i];
    }

    elog_stats_v2_t st;
    if (!elog_ctl_read_stats(&st)) {
        fprintf(stderr, "log stats: cannot read stats from logd\n");
        return 1;
    }

    if (proc_filter) {
        elog_query_filter_t flt;
        memset(&flt, 0, sizeof(flt));
        flt.process = proc_filter;
        elog_record_list_t list;
        elog_record_list_init(&list);
        (void)elog_query_store(NULL, true, &flt, &list, NULL, 0);
        uint64_t lvl_cnt[5] = {0};
        for (size_t i = 0; i < list.count; i++) {
            if (list.items[i].level < 5) lvl_cnt[list.items[i].level]++;
        }
        if (want_json) {
            printf("{\"process\":\"%s\",\"total\":%zu,\"debug\":%llu,\"info\":%llu,\"default\":%llu,\"error\":%llu,\"fault\":%llu}\n",
                   proc_filter, list.count,
                   (unsigned long long)lvl_cnt[0], (unsigned long long)lvl_cnt[1],
                   (unsigned long long)lvl_cnt[2], (unsigned long long)lvl_cnt[3],
                   (unsigned long long)lvl_cnt[4]);
        } else {
            printf("Process '%s' statistics:\n"
                   "  total records: %zu\n"
                   "  debug: %llu  info: %llu  default: %llu  error: %llu  fault: %llu\n",
                   proc_filter, list.count,
                   (unsigned long long)lvl_cnt[0], (unsigned long long)lvl_cnt[1],
                   (unsigned long long)lvl_cnt[2], (unsigned long long)lvl_cnt[3],
                   (unsigned long long)lvl_cnt[4]);
        }
        elog_record_list_free(&list);
        return 0;
    }

    if (want_json) {
        printf("{\"bootId\":%llu,\"totalIngested\":%llu,\"ringCount\":%llu,\"ringCapacity\":%u,"
               "\"ringDropped\":%llu,\"clientDropped\":%llu,\"badFrames\":%llu,"
               "\"sources\":{\"kernel\":%llu,\"osLog\":%llu,\"signpost\":%llu,\"syslog\":%llu,\"activity\":%llu},"
               "\"levels\":{\"debug\":%llu,\"info\":%llu,\"default\":%llu,\"error\":%llu,\"fault\":%llu},"
               "\"persistSegments\":%llu,\"persistBytes\":%llu}\n",
               (unsigned long long)st.boot_id, (unsigned long long)st.total_ingested,
               (unsigned long long)st.ring_count, st.ring_capacity,
               (unsigned long long)st.ring_dropped, (unsigned long long)st.client_dropped,
               (unsigned long long)st.bad_frames,
               (unsigned long long)st.src_kernel, (unsigned long long)st.src_os_log,
               (unsigned long long)st.src_signpost, (unsigned long long)st.src_syslog,
               (unsigned long long)st.src_activity,
               (unsigned long long)st.lvl_debug, (unsigned long long)st.lvl_info,
               (unsigned long long)st.lvl_default, (unsigned long long)st.lvl_error,
               (unsigned long long)st.lvl_fault,
               (unsigned long long)st.persist_written, (unsigned long long)st.persist_bytes);
        return 0;
    }

    printf("EdenOS Unified Log Statistics (boot_id=0x%llx)\n"
           "  total ingested : %llu\n"
           "  ring buffer    : %llu / %u (ring dropped: %llu, client dropped: %llu, bad frames: %llu)\n"
           "  sources        : kernel=%llu os_log=%llu signpost=%llu syslog=%llu activity=%llu\n"
           "  levels         : debug=%llu info=%llu default=%llu error=%llu fault=%llu\n"
           "  persist store  : %llu segments (%llu bytes)\n",
           (unsigned long long)st.boot_id, (unsigned long long)st.total_ingested,
           (unsigned long long)st.ring_count, st.ring_capacity,
           (unsigned long long)st.ring_dropped, (unsigned long long)st.client_dropped,
           (unsigned long long)st.bad_frames,
           (unsigned long long)st.src_kernel, (unsigned long long)st.src_os_log,
           (unsigned long long)st.src_signpost, (unsigned long long)st.src_syslog,
           (unsigned long long)st.src_activity,
           (unsigned long long)st.lvl_debug, (unsigned long long)st.lvl_info,
           (unsigned long long)st.lvl_default, (unsigned long long)st.lvl_error,
           (unsigned long long)st.lvl_fault,
           (unsigned long long)st.persist_written, (unsigned long long)st.persist_bytes);
    return 0;
}

static void usage(void) {
    fprintf(stderr,
        "usage: log <subcommand> [options]\n"
        "  log stream  [--predicate <p>] [--level <l>] [--process <p>] [--subsystem <s>] [--style <st>]\n"
        "  log show    [<archive>] [--last <d>] [--start <t>] [--end <t>] [--predicate <p>] [--info] [--debug] [--signpost] [--style <st>]\n"
        "  log collect --output <path.logarchive> [--last <d>]\n"
        "  log config  [--status] [--subsystem <s>] [--mode <m>] [--reset]\n"
        "  log stats   [--overview | --process <p>] [--json]\n");
}

int main(int argc, char **argv) {
    if (argc < 2) {
        usage();
        return 2;
    }
    const char *sub = argv[1];
    if (strcmp(sub, "show") == 0)    return cmd_show(argc - 2, argv + 2);
    if (strcmp(sub, "stream") == 0)  return cmd_stream(argc - 2, argv + 2);
    if (strcmp(sub, "collect") == 0) return cmd_collect(argc - 2, argv + 2);
    if (strcmp(sub, "config") == 0)  return cmd_config(argc - 2, argv + 2);
    if (strcmp(sub, "stats") == 0)   return cmd_stats(argc - 2, argv + 2);
    usage();
    return 2;
}
