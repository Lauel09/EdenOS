/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/*
 * analyze.c -- Failure classifier, report.json/meta.json/summary.txt writer,
 *              and crash-resilient `apptrace summary` reconstruction.
 */
#include "apptrace.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

const char *apptrace_fail_kind_str(apptrace_fail_kind_t kind) {
    switch (kind) {
    case FAIL_UNFINISHED_FUNCTION:  return "unfinished_function";
    case FAIL_MISSING_LIBRARY:      return "missing_library";
    case FAIL_MISSING_SYMBOL:       return "missing_symbol";
    case FAIL_UNRECOGNIZED_SELECTOR:return "unrecognized_selector";
    case FAIL_OBJC_EXCEPTION:       return "objc_exception";
    case FAIL_FATAL_LOG:            return "fatal_log";
    case FAIL_PRE_CRASH_ERROR:      return "pre_crash_error";
    case FAIL_CRASH_SIGNAL:         return "crash_signal";
    case FAIL_HANG_TIMEOUT:         return "hang_timeout";
    case FAIL_NONZERO_EXIT:         return "nonzero_exit";
    case FAIL_EXEC_ERROR:           return "exec_error";
    default:                        return "none";
    }
}

static const char *fail_kind_human(apptrace_fail_kind_t kind) {
    switch (kind) {
    case FAIL_UNFINISHED_FUNCTION:  return "unfinished function";
    case FAIL_MISSING_LIBRARY:      return "missing library";
    case FAIL_MISSING_SYMBOL:       return "missing symbol";
    case FAIL_UNRECOGNIZED_SELECTOR:return "unrecognized selector";
    case FAIL_OBJC_EXCEPTION:       return "Objective-C exception";
    case FAIL_FATAL_LOG:            return "fatal log";
    case FAIL_PRE_CRASH_ERROR:      return "pre-crash error";
    case FAIL_CRASH_SIGNAL:         return "crash signal";
    case FAIL_HANG_TIMEOUT:         return "hang / timeout";
    case FAIL_NONZERO_EXIT:         return "non-zero exit";
    case FAIL_EXEC_ERROR:           return "launch error";
    default:                        return "unknown";
    }
}

/* Tie-break priority when two events happen within the exact same millisecond:
 * primary causes precede downstream crash/exit effects. */
static int fail_kind_tiebreak(apptrace_fail_kind_t kind) {
    switch (kind) {
    case FAIL_EXEC_ERROR:            return 1;
    case FAIL_MISSING_LIBRARY:       return 2;
    case FAIL_MISSING_SYMBOL:        return 3;
    case FAIL_UNRECOGNIZED_SELECTOR: return 4;
    case FAIL_FATAL_LOG:             return 4;
    case FAIL_OBJC_EXCEPTION:        return 5;
    case FAIL_PRE_CRASH_ERROR:       return 6;
    case FAIL_UNFINISHED_FUNCTION:   return 6;
    case FAIL_CRASH_SIGNAL:          return 7;
    case FAIL_HANG_TIMEOUT:          return 8;
    case FAIL_NONZERO_EXIT:          return 9;
    default:                         return 99;
    }
}

typedef struct {
    apptrace_failure_t *items;
    size_t count;
    size_t cap;
    int64_t next_seq;
} fail_list_t;

static void fail_list_add(fail_list_t *fl, const apptrace_session_t *sess,
                          apptrace_fail_kind_t kind, int64_t wall_ms, const char *ts_str,
                          const char *source_file, uint64_t source_line, pid_t pid,
                          const char *key, const char *detail) {
    if (fl->count == fl->cap) {
        size_t ncap = fl->cap ? fl->cap * 2 : 32;
        apptrace_failure_t *ni = (apptrace_failure_t *)realloc(fl->items, ncap * sizeof(*ni));
        if (!ni) return;
        fl->items = ni;
        fl->cap = ncap;
    }
    apptrace_failure_t *f = &fl->items[fl->count++];
    memset(f, 0, sizeof(*f));
    f->kind = kind;
    f->order_seq = fl->next_seq++;
    f->wall_ms = wall_ms > 0 ? wall_ms : (sess ? sess->start_wall_ms : 0);
    if (ts_str && *ts_str) {
        snprintf(f->timestamp, sizeof(f->timestamp), "%s", ts_str);
    } else if (f->wall_ms > 0) {
        apptrace_format_iso_utc(f->wall_ms, f->timestamp, sizeof(f->timestamp));
    }
    if (sess && sess->start_wall_ms > 0 && f->wall_ms >= sess->start_wall_ms) {
        double rel = (double)(f->wall_ms - sess->start_wall_ms) / 1000.0;
        snprintf(f->rel_time, sizeof(f->rel_time), "+%.3fs", rel);
    } else {
        snprintf(f->rel_time, sizeof(f->rel_time), "+0.000s");
    }
    snprintf(f->source_file, sizeof(f->source_file), "%s", source_file ? source_file : "");
    f->source_line = source_line;
    f->pid = pid;
    snprintf(f->key, sizeof(f->key), "%s", key ? key : "");
    snprintf(f->detail, sizeof(f->detail), "%s", detail ? detail : "");
}

static void trim_copy(const char *start, size_t len, char *out, size_t cap) {
    while (len > 0 && isspace((unsigned char)*start)) {
        start++;
        len--;
    }
    while (len > 0 && isspace((unsigned char)start[len - 1])) {
        len--;
    }
    if (len >= cap) len = cap - 1;
    memcpy(out, start, len);
    out[len] = '\0';
}

/* Extract "+[Class sel]" or "-[Class sel]" from a line containing "unrecognized selector sent to" */
static void extract_selector_key(const char *msg, char *key, size_t cap) {
    const char *u = strstr(msg, "unrecognized selector sent to");
    if (!u) {
        snprintf(key, cap, "unrecognized selector");
        return;
    }
    /* Search backwards from u for "+[" or "-[" */
    const char *best = NULL;
    for (const char *p = msg; p + 2 < u; p++) {
        if ((p[0] == '+' || p[0] == '-') && p[1] == '[') {
            best = p;
        }
    }
    if (best) {
        const char *rb = strchr(best, ']');
        if (rb && rb < u) {
            trim_copy(best, (size_t)(rb - best + 1), key, cap);
            return;
        }
    }
    trim_copy(msg, (size_t)(u - msg), key, cap);
    if (!key[0]) snprintf(key, cap, "unrecognized selector");
}

static bool is_unsatisfiable_constraint_line(const char *msg);
static bool is_generic_error_line(const char *msg);

static bool is_missing_image_warning(const char *msg) {
    if (!msg) return false;
    return strstr(msg, "Could not find image named") != NULL ||
           strstr(msg, "Couldn't find image named") != NULL ||
           strstr(msg, "Unable to find image named") != NULL;
}

static bool classify_message(fail_list_t *fl, const apptrace_session_t *sess,
                             int64_t wall_ms, const char *ts_str,
                             const char *source_file, uint64_t line_no,
                             pid_t pid_hint, const char *msg) {
    if (!msg || !*msg) return false;
    /* Ignore apptrace's own internal marker lines */
    if (strncmp(msg, "[apptrace] ", 11) == 0) return false;

    /* 1. Unfinished function: [EDEN-UNIMPL] pid=N lib::symbol */
    const char *unimpl = strstr(msg, "[EDEN-UNIMPL]");
    if (unimpl) {
        const char *p = unimpl + 13;
        while (*p == ' ') p++;
        pid_t pid = pid_hint;
        if (strncmp(p, "pid=", 4) == 0) {
            pid = (pid_t)atoi(p + 4);
            while (*p && !isspace((unsigned char)*p)) p++;
            while (*p == ' ') p++;
        }
        char key[384];
        const char *end = p;
        while (*end && !isspace((unsigned char)*end)) end++;
        trim_copy(p, (size_t)(end - p), key, sizeof(key));
        if (!key[0]) snprintf(key, sizeof(key), "unknown");
        fail_list_add(fl, sess, FAIL_UNFINISHED_FUNCTION, wall_ms, ts_str,
                      source_file, line_no, pid, key, msg);
        return true;
    }

    /* 2. Unrecognized selector (check BEFORE uncaught exception so combined lines
     *    like "Terminating app due to uncaught exception ..., reason: '+[NSColor currentControlTint]: unrecognized selector sent to class ...'"
     *    classify specifically as unrecognized_selector!) */
    if (strstr(msg, "unrecognized selector sent to")) {
        char key[384];
        extract_selector_key(msg, key, sizeof(key));
        fail_list_add(fl, sess, FAIL_UNRECOGNIZED_SELECTOR, wall_ms, ts_str,
                      source_file, line_no, pid_hint, key, msg);
        return true;
    }

    /* 3. Missing library */
    const char *lib_nf = strstr(msg, "Library not loaded:");
    if (lib_nf) {
        const char *p = lib_nf + 19;
        char key[384];
        trim_copy(p, strlen(p), key, sizeof(key));
        fail_list_add(fl, sess, FAIL_MISSING_LIBRARY, wall_ms, ts_str,
                      source_file, line_no, pid_hint, key[0] ? key : msg, msg);
        return true;
    }
    if ((strstr(msg, "dlopen(") || strstr(msg, "dyld:")) &&
        (strstr(msg, "image not found") || strstr(msg, "file not found") ||
         strstr(msg, "no such file"))) {
        char key[384];
        const char *dl = strstr(msg, "dlopen(");
        if (dl) {
            dl += 7;
            const char *comma = strchr(dl, ',');
            const char *rp = strchr(dl, ')');
            const char *end = (comma && (!rp || comma < rp)) ? comma : rp;
            if (end) trim_copy(dl, (size_t)(end - dl), key, sizeof(key));
            else trim_copy(dl, strlen(dl), key, sizeof(key));
        } else {
            trim_copy(msg, strlen(msg), key, sizeof(key));
        }
        fail_list_add(fl, sess, FAIL_MISSING_LIBRARY, wall_ms, ts_str,
                      source_file, line_no, pid_hint, key, msg);
        return true;
    }

    /* 4. Missing symbol */
    const char *sym_nf = strstr(msg, "Symbol not found:");
    if (sym_nf) {
        const char *p = sym_nf + 17;
        char key[384];
        trim_copy(p, strlen(p), key, sizeof(key));
        fail_list_add(fl, sess, FAIL_MISSING_SYMBOL, wall_ms, ts_str,
                      source_file, line_no, pid_hint, key[0] ? key : msg, msg);
        return true;
    }
    if (strstr(msg, "missing symbol called") ||
        strstr(msg, "dyld: lazy symbol binding failed: Symbol not found:") ||
        (strstr(msg, "dlsym(") && strstr(msg, "symbol not found"))) {
        char key[384];
        trim_copy(msg, strlen(msg), key, sizeof(key));
        fail_list_add(fl, sess, FAIL_MISSING_SYMBOL, wall_ms, ts_str,
                      source_file, line_no, pid_hint, key, msg);
        return true;
    }

    /* 5. Chromium / Electron / V8 FATAL and "Check failed:" assertions */
    const char *cfatal = strstr(msg, ":FATAL:");
    const char *chkfail = strstr(msg, "Check failed:");
    const char *v8fatal = strstr(msg, "# Fatal ");
    if (cfatal || chkfail || v8fatal) {
        char key[384];
        if (cfatal) {
            const char *p = cfatal + 7;
            const char *rb = strchr(p, ']');
            if (rb && rb > p) {
                trim_copy(p, (size_t)(rb - p), key, sizeof(key));
            } else {
                trim_copy(p, strlen(p), key, sizeof(key));
            }
        } else if (chkfail) {
            trim_copy(chkfail, strlen(chkfail), key, sizeof(key));
        } else {
            trim_copy(v8fatal, strlen(v8fatal), key, sizeof(key));
        }
        fail_list_add(fl, sess, FAIL_FATAL_LOG, wall_ms, ts_str,
                      source_file, line_no, pid_hint, key[0] ? key : "Check failed", msg);
        return true;
    }

    /* 6. Objective-C / C++ uncaught exception */
    const char *exc = strstr(msg, "Terminating app due to uncaught exception");
    if (exc) {
        char key[384];
        const char *q1 = strchr(exc, '\'');
        const char *q2 = q1 ? strchr(q1 + 1, '\'') : NULL;
        if (q1 && q2 && q2 > q1 + 1) {
            trim_copy(q1 + 1, (size_t)(q2 - q1 - 1), key, sizeof(key));
        } else {
            snprintf(key, sizeof(key), "uncaught exception");
        }
        fail_list_add(fl, sess, FAIL_OBJC_EXCEPTION, wall_ms, ts_str,
                      source_file, line_no, pid_hint, key, msg);
        return true;
    }
    if (strstr(msg, "libc++abi: terminating") || strstr(msg, "An uncaught exception was raised")) {
        char key[384];
        trim_copy(msg, strlen(msg), key, sizeof(key));
        fail_list_add(fl, sess, FAIL_OBJC_EXCEPTION, wall_ms, ts_str,
                      source_file, line_no, pid_hint, key, msg);
        return true;
    }
    return false;
}

static void scan_timestamped_stream(fail_list_t *fl, const apptrace_session_t *sess,
                                    const char *rel_name, uint64_t *unsatisfiable_count) {
    char path[APPTRACE_PATH_MAX];
    snprintf(path, sizeof(path), "%s/%s", sess->report_dir, rel_name);
    FILE *fp = fopen(path, "r");
    if (!fp) return;

    char line[APPTRACE_LINE_CAP];
    uint64_t lineno = 0;

    bool have_prev_err = false;
    uint64_t prev_err_line = 0;
    int64_t prev_err_ms = 0;
    char prev_err_ts[40] = { 0 };
    char prev_err_msg[1024] = { 0 };
    bool emitted_pre_crash = false;

    while (fgets(line, sizeof(line), fp)) {
        lineno++;
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = '\0';
        if (len == 0) continue;

        /* Format: "<ISO-UTC> +<rel>s <payload>" */
        char ts[40] = { 0 };
        int64_t wall_ms = 0;
        const char *payload = line;

        const char *sp1 = strchr(line, ' ');
        if (sp1 && (size_t)(sp1 - line) >= 20 && (size_t)(sp1 - line) < sizeof(ts) &&
            line[4] == '-' && line[7] == '-' && line[10] == 'T') {
            memcpy(ts, line, (size_t)(sp1 - line));
            ts[sp1 - line] = '\0';
            wall_ms = apptrace_parse_iso_utc_ms(ts);
            const char *p = sp1 + 1;
            if (*p == '+') {
                const char *sp2 = strchr(p, ' ');
                if (sp2) payload = sp2 + 1;
            } else {
                payload = p;
            }
        }

        if (is_unsatisfiable_constraint_line(payload)) {
            if (unsatisfiable_count) (*unsatisfiable_count)++;
            continue;
        }

        if (strstr(payload, "[EDEN-FATAL]") != NULL) {
            if (have_prev_err && (lineno - prev_err_line <= 3) &&
                (wall_ms == 0 || prev_err_ms == 0 || llabs(wall_ms - prev_err_ms) <= 2000LL)) {
                char key[384];
                trim_copy(prev_err_msg, strlen(prev_err_msg), key, sizeof(key));
                fail_list_add(fl, sess, FAIL_PRE_CRASH_ERROR, prev_err_ms, prev_err_ts,
                              rel_name, prev_err_line, 0,
                              key[0] ? key : "pre-crash error", prev_err_msg);
                have_prev_err = false;
                emitted_pre_crash = true;
            }
            continue;
        }

        if (classify_message(fl, sess, wall_ms, ts, rel_name, lineno, 0, payload)) {
            have_prev_err = false;
        } else if (is_generic_error_line(payload) && !is_missing_image_warning(payload)) {
            have_prev_err = true;
            prev_err_line = lineno;
            prev_err_ms = wall_ms;
            snprintf(prev_err_ts, sizeof(prev_err_ts), "%s", ts);
            trim_copy(payload, strlen(payload), prev_err_msg, sizeof(prev_err_msg));
        }
    }
    fclose(fp);

    /* If a tracked process crashed with a signal right after a generic error line
     * (within 2s) and no [EDEN-FATAL] line or higher-priority failure was seen,
     * promote that pre-crash error. */
    bool have_primary = false;
    for (size_t i = 0; i < fl->count; i++) {
        if (fail_kind_tiebreak(fl->items[i].kind) <= 5) {
            have_primary = true;
            break;
        }
    }
    if (have_prev_err && !emitted_pre_crash && !have_primary && sess &&
        !(sess->timed_out || sess->interrupted)) {
        for (size_t i = 0; i < sess->proc_count; i++) {
            const apptrace_proc_t *p = &sess->procs[i];
            if (p->exited && p->has_exit_status && apptrace_signal_expects_ips(p->exit_signal)) {
                if (prev_err_ms > 0 && p->end_wall_ms > 0 &&
                    p->end_wall_ms >= prev_err_ms &&
                    (p->end_wall_ms - prev_err_ms) <= 2000LL) {
                    char key[384];
                    trim_copy(prev_err_msg, strlen(prev_err_msg), key, sizeof(key));
                    fail_list_add(fl, sess, FAIL_PRE_CRASH_ERROR, prev_err_ms, prev_err_ts,
                                  rel_name, prev_err_line, p->pid,
                                  key[0] ? key : "pre-crash error", prev_err_msg);
                    break;
                }
            }
        }
    }
}

static void scan_syslog_ndjson(fail_list_t *fl, const apptrace_session_t *sess) {
    char path[APPTRACE_PATH_MAX];
    snprintf(path, sizeof(path), "%s/syslog.ndjson", sess->report_dir);
    FILE *fp = fopen(path, "r");
    if (!fp) return;

    char line[APPTRACE_LINE_CAP];
    uint64_t lineno = 0;
    while (fgets(line, sizeof(line), fp)) {
        lineno++;
        if (line[0] != '{') continue;
        char msg[4096];
        if (!apptrace_json_get_string(line, "eventMessage", msg, sizeof(msg)) || !msg[0]) {
            continue;
        }
        int64_t pid_val = 0;
        apptrace_json_get_int64(line, "processID", &pid_val);
        int64_t wall_ms = 0;
        int64_t wall_ns = 0;
        char ts[40] = { 0 };
        if (apptrace_json_get_int64(line, "wallTimeNs", &wall_ns) && wall_ns > 0) {
            wall_ms = wall_ns / 1000000LL;
            apptrace_format_iso_utc(wall_ms, ts, sizeof(ts));
        } else if (apptrace_json_get_string(line, "timestamp", ts, sizeof(ts)) && ts[0]) {
            wall_ms = apptrace_parse_iso_utc_ms(ts);
        }
        classify_message(fl, sess, wall_ms, ts, "syslog.ndjson", lineno, (pid_t)pid_val, msg);
    }
    fclose(fp);
}

static uint64_t find_proc_exit_line(const char *report_dir, pid_t pid) {
    char path[APPTRACE_PATH_MAX];
    snprintf(path, sizeof(path), "%s/processes.jsonl", report_dir);
    FILE *fp = fopen(path, "r");
    if (!fp) return 0;
    char line[4096];
    uint64_t lineno = 0;
    uint64_t found = 0;
    while (fgets(line, sizeof(line), fp)) {
        lineno++;
        char ev[32];
        int64_t p = 0;
        if (apptrace_json_get_string(line, "event", ev, sizeof(ev)) && strcmp(ev, "exit") == 0 &&
            apptrace_json_get_int64(line, "pid", &p) && (pid_t)p == pid) {
            found = lineno;
        }
    }
    fclose(fp);
    return found ? found : 1;
}

static bool is_timeout_kill_sig(const apptrace_session_t *sess, int sig) {
    return (sess->timed_out || sess->interrupted) && (sig == SIGTERM || sig == SIGKILL);
}

static int signal_from_name(const char *name) {
    if (!name || !*name) return 0;
    if (strcmp(name, "SIGSEGV") == 0) return SIGSEGV;
    if (strcmp(name, "SIGABRT") == 0) return SIGABRT;
    if (strcmp(name, "SIGBUS") == 0)  return SIGBUS;
    if (strcmp(name, "SIGILL") == 0)  return SIGILL;
    if (strcmp(name, "SIGFPE") == 0)  return SIGFPE;
    if (strcmp(name, "SIGTRAP") == 0) return SIGTRAP;
    if (strcmp(name, "SIGSYS") == 0)  return SIGSYS;
    if (strcmp(name, "SIGKILL") == 0) return SIGKILL;
    if (strcmp(name, "SIGTERM") == 0) return SIGTERM;
    if (strcmp(name, "SIGPIPE") == 0) return SIGPIPE;
    if (strcmp(name, "SIGALRM") == 0) return SIGALRM;
    if (strcmp(name, "SIGQUIT") == 0) return SIGQUIT;
    if (strcmp(name, "SIGINT") == 0)  return SIGINT;
    if (strcmp(name, "SIGHUP") == 0)  return SIGHUP;
    return 0;
}

static void correlate_crashes_to_procs(apptrace_session_t *sess) {
    if (!sess) return;
    for (size_t i = 0; i < sess->crash_count; i++) {
        const apptrace_crash_t *cr = &sess->crashes[i];
        if (cr->pid <= 0) continue;
        int sig = signal_from_name(cr->exception_signal);
        if (sig <= 0) continue;
        apptrace_proc_t *p = apptrace_proc_find(sess, cr->pid);
        if (p && (!p->has_exit_status || p->exit_signal == 0)) {
            p->has_exit_status = true;
            p->exit_signal = sig;
            p->exit_code = -1;
            p->alive = false;
            p->exited = true;
        }
    }
}

static void scan_spindumps(fail_list_t *fl, const apptrace_session_t *sess) {
    for (size_t i = 0; i < sess->spindump_count; i++) {
        const apptrace_spindump_t *sp = &sess->spindumps[i];
        if (!sp->rel_path[0]) continue;
        char full[APPTRACE_PATH_MAX];
        snprintf(full, sizeof(full), "%s/%s", sess->report_dir, sp->rel_path);
        FILE *fp = fopen(full, "r");
        if (!fp) continue;

        int64_t ms = apptrace_parse_iso_utc_ms(sp->timestamp);
        if (ms <= 0 || (sess->start_wall_ms > 0 && ms < sess->start_wall_ms)) {
            ms = sess->end_wall_ms > 0 ? sess->end_wall_ms : sess->start_wall_ms;
        }
        char sp_ts[40];
        if (ms > 0) apptrace_format_iso_utc(ms, sp_ts, sizeof(sp_ts));
        else snprintf(sp_ts, sizeof(sp_ts), "%s", sp->timestamp);

        char line[1024];
        uint64_t lineno = 0;
        uint64_t dnr_line = 0, exc_line = 0;
        char dnr_frame[384] = { 0 };
        char exc_frame[384] = { 0 };
        char exc_key[128] = { 0 };

        while (fgets(line, sizeof(line), fp)) {
            lineno++;
            char *p = line;
            while (*p == ' ' || *p == '\t') p++;
            size_t len = strlen(p);
            while (len > 0 && (p[len - 1] == '\n' || p[len - 1] == '\r')) p[--len] = '\0';
            if (len == 0) continue;

            if (!dnr_line && strstr(p, "doesNotRecognizeSelector:")) {
                dnr_line = lineno;
                snprintf(dnr_frame, sizeof(dnr_frame), "%s", p);
            } else if (!exc_line &&
                       (strstr(p, "objc_exception_throw") ||
                        strstr(p, "std::__terminate") ||
                        strstr(p, "__cxxabiv1::failed_throw"))) {
                exc_line = lineno;
                snprintf(exc_frame, sizeof(exc_frame), "%s", p);
                if (strstr(p, "objc_exception_throw")) snprintf(exc_key, sizeof(exc_key), "objc_exception_throw");
                else if (strstr(p, "std::__terminate")) snprintf(exc_key, sizeof(exc_key), "std::__terminate");
                else snprintf(exc_key, sizeof(exc_key), "__cxxabiv1::failed_throw");
            }
        }
        fclose(fp);

        if (dnr_line > 0) {
            char detail[1024];
            snprintf(detail, sizeof(detail),
                     "spindump %s (pid=%d) shows thread inside %s%s%s",
                     sp->filename, (int)sp->pid, dnr_frame,
                     sp->top_frame[0] ? " -> leaf: " : "",
                     sp->top_frame);
            fail_list_add(fl, sess, FAIL_UNRECOGNIZED_SELECTOR, ms, sp_ts,
                          sp->rel_path, dnr_line, sp->pid,
                          "doesNotRecognizeSelector: (spindump)", detail);
        } else if (exc_line > 0) {
            char detail[1024];
            snprintf(detail, sizeof(detail),
                     "spindump %s (pid=%d) shows thread inside %s%s%s",
                     sp->filename, (int)sp->pid, exc_frame,
                     sp->top_frame[0] ? " -> leaf: " : "",
                     sp->top_frame);
            fail_list_add(fl, sess, FAIL_OBJC_EXCEPTION, ms, sp_ts,
                          sp->rel_path, exc_line, sp->pid,
                          exc_key[0] ? exc_key : "exception (spindump)", detail);
        }
    }
}

static bool session_timed_out_idle(const apptrace_session_t *sess) {
    if (!sess || !sess->timed_out || sess->spindump_count == 0) return false;
    pid_t root_pid = sess->proc_count > 0 ? sess->procs[0].pid : 0;
    for (size_t i = 0; i < sess->spindump_count; i++) {
        const apptrace_spindump_t *sp = &sess->spindumps[i];
        if (sp->main_thread_idle && (root_pid <= 0 || sp->pid == 0 || sp->pid == root_pid)) {
            return true;
        }
    }
    return false;
}

static void scan_processes_and_crashes(fail_list_t *fl, const apptrace_session_t *sess) {
    if (sess->exec_errno != 0) {
        char detail[512];
        snprintf(detail, sizeof(detail), "failed to execute %s: %s (errno=%d)",
                 sess->app.executable[0] ? sess->app.executable : sess->app.path,
                 strerror(sess->exec_errno), sess->exec_errno);
        fail_list_add(fl, sess, FAIL_EXEC_ERROR, sess->start_wall_ms, sess->start_iso,
                      "meta.json", 1, 0, strerror(sess->exec_errno), detail);
    }

    for (size_t i = 0; i < sess->crash_count; i++) {
        const apptrace_crash_t *cr = &sess->crashes[i];
        int64_t ms = apptrace_parse_iso_utc_ms(cr->capture_time);
        const apptrace_proc_t *p =
            cr->pid > 0 ? apptrace_proc_find((apptrace_session_t *)sess, cr->pid) : NULL;
        int64_t fallback_ms = (p && p->end_wall_ms > 0)
                                  ? p->end_wall_ms
                                  : (sess->end_wall_ms > 0 ? sess->end_wall_ms : sess->start_wall_ms);
        /* ReportCrash captureTime often has 1-second resolution (truncating sub-second ms),
         * which can sort earlier than sub-second stderr/dyld errors from the same second. */
        if (ms <= 0 || (sess->start_wall_ms > 0 && ms < sess->start_wall_ms) ||
            (fallback_ms > 0 && llabs(ms - fallback_ms) < 2000LL && ms < fallback_ms)) {
            ms = fallback_ms;
        }
        char cr_ts[40];
        if (ms > 0) {
            apptrace_format_iso_utc(ms, cr_ts, sizeof(cr_ts));
        } else {
            snprintf(cr_ts, sizeof(cr_ts), "%s", cr->capture_time);
        }

        if (cr->asi[0]) {
            classify_message(fl, sess, ms, cr_ts, cr->rel_path, 2, cr->pid, cr->asi);
        }

        char key[384];
        snprintf(key, sizeof(key), "%s:%s/%s",
                 cr->proc_name[0] ? cr->proc_name : "process",
                 cr->exception_type[0] ? cr->exception_type : "EXC_CRASH",
                 cr->exception_signal[0] ? cr->exception_signal : "UNKNOWN");

        char detail[1024];
        snprintf(detail, sizeof(detail), "crash report %s (pid=%d, %s %s%s%s%s%s)",
                 cr->filename, (int)cr->pid,
                 cr->exception_type[0] ? cr->exception_type : "EXC_CRASH",
                 cr->exception_signal[0] ? cr->exception_signal : "",
                 cr->exception_subtype[0] ? " " : "",
                 cr->exception_subtype,
                 cr->top_frame[0] ? ", top frame: " : "",
                 cr->top_frame);

        fail_list_add(fl, sess, FAIL_CRASH_SIGNAL, ms, cr_ts,
                      cr->rel_path, 2, cr->pid, key, detail);
    }

    for (size_t i = 0; i < sess->proc_count; i++) {
        const apptrace_proc_t *p = &sess->procs[i];
        if (!p->exited || !p->has_exit_status) continue;
        uint64_t eline = find_proc_exit_line(sess->report_dir, p->pid);

        if (p->exit_signal > 0 && !is_timeout_kill_sig(sess, p->exit_signal)) {
            const char *sname = apptrace_signal_name(p->exit_signal);
            const char *base = strrchr(p->path, '/');
            base = base ? base + 1 : (p->path[0] ? p->path : "process");
            char key[384];
            snprintf(key, sizeof(key), "%s:%s", base, sname);
            char detail[1024];
            snprintf(detail, sizeof(detail), "%s process pid=%d (%s) terminated by signal %d (%s)",
                     p->is_root ? "root" : "child", (int)p->pid, base, p->exit_signal, sname);
            fail_list_add(fl, sess, FAIL_CRASH_SIGNAL, p->end_wall_ms, p->end_iso,
                          "processes.jsonl", eline, p->pid, key, detail);
        } else if (p->exit_signal == 0 && p->exit_code != 0 &&
                   !sess->timed_out && !sess->interrupted) {
            const char *base = strrchr(p->path, '/');
            base = base ? base + 1 : (p->path[0] ? p->path : "process");
            char key[384];
            snprintf(key, sizeof(key), "%s:exit(%d)", base, p->exit_code);
            char detail[1024];
            snprintf(detail, sizeof(detail), "%s process pid=%d (%s) exited with code %d",
                     p->is_root ? "root" : "child", (int)p->pid, base, p->exit_code);
            fail_list_add(fl, sess, FAIL_NONZERO_EXIT, p->end_wall_ms, p->end_iso,
                          "processes.jsonl", eline, p->pid, key, detail);
        }
    }

    if (sess->timed_out && !session_timed_out_idle(sess)) {
        char detail[1024];
        if (sess->spindump_count > 0) {
            snprintf(detail, sizeof(detail),
                     "timed out after %ds while still running (spindump: %s%s%s)",
                     sess->timeout_sec, sess->spindumps[0].rel_path,
                     sess->spindumps[0].top_frame[0] ? ", top frame: " : "",
                     sess->spindumps[0].top_frame);
        } else {
            snprintf(detail, sizeof(detail), "timed out after %ds while still running",
                     sess->timeout_sec);
        }
        fail_list_add(fl, sess, FAIL_HANG_TIMEOUT,
                      sess->end_wall_ms > 0 ? sess->end_wall_ms : apptrace_now_wall_ms(),
                      sess->end_iso, "meta.json", 1,
                      sess->proc_count > 0 ? sess->procs[0].pid : 0,
                      "timeout", detail);
    }
}

static int compare_failures(const void *a, const void *b) {
    const apptrace_failure_t *fa = (const apptrace_failure_t *)a;
    const apptrace_failure_t *fb = (const apptrace_failure_t *)b;
    /* Primary failures (non-exit/non-crash) within 250ms of crash/exit precede the crash/exit */
    int64_t diff = fa->wall_ms - fb->wall_ms;
    if (diff < -250) return -1;
    if (diff > 250) return 1;
    int ta = fail_kind_tiebreak(fa->kind);
    int tb = fail_kind_tiebreak(fb->kind);
    if (ta != tb) {
        /* Only reorder by tiebreak when one is a downstream effect (crash/exit/timeout)
         * and the other is an earlier cause within 250ms, OR exact same ms. */
        if (diff == 0 || (ta <= 6 && tb >= 7) || (tb <= 6 && ta >= 7)) {
            return ta < tb ? -1 : 1;
        }
    }
    if (diff != 0) return diff < 0 ? -1 : 1;
    if (fa->order_seq < fb->order_seq) return -1;
    if (fa->order_seq > fb->order_seq) return 1;
    return 0;
}

typedef struct {
    apptrace_fail_kind_t kind;
    char key[384];
    char sample_detail[1024];
    char first_time[40];
    char first_rel[24];
    char first_source[320];
    uint64_t first_line;
    uint64_t count;
} fail_group_t;

static bool is_word_char(char c) {
    unsigned char uc = (unsigned char)c;
    return isalnum(uc) || uc == '_';
}

static bool has_ci_word_or_prefix(const char *haystack, const char *needle,
                                  bool require_word_start, bool require_word_end) {
    if (!haystack || !needle || !*needle) return false;
    size_t nlen = strlen(needle);
    for (const char *p = haystack; *p; p++) {
        if (strncasecmp(p, needle, nlen) != 0) continue;
        if (require_word_start && p > haystack && is_word_char(p[-1])) continue;
        if (require_word_end && is_word_char(p[nlen])) continue;
        /* Reject obvious negations like "0 errors", "no error", "0 failed", "no failure" */
        if (p > haystack) {
            const char *b = p;
            while (b > haystack && (b[-1] == ' ' || b[-1] == '\t')) b--;
            if (b > haystack && b[-1] == '0' &&
                (b - 1 == haystack || !is_word_char(b[-2]))) {
                continue;
            }
            if ((size_t)(b - haystack) >= 2 && strncasecmp(b - 2, "no", 2) == 0 &&
                (b - 2 == haystack || !is_word_char(b[-3]))) {
                continue;
            }
            if ((size_t)(b - haystack) >= 7 && strncasecmp(b - 7, "without", 7) == 0 &&
                (b - 7 == haystack || !is_word_char(b[-8]))) {
                continue;
            }
        }
        return true;
    }
    return false;
}

static bool is_unsatisfiable_constraint_line(const char *msg) {
    if (!msg || !*msg) return false;
    if (has_ci_word_or_prefix(msg, "unsatisfiable constraint", true, false)) return true;
    if (has_ci_word_or_prefix(msg, "unsatisfiable", true, true) &&
        has_ci_word_or_prefix(msg, "constraint", true, false)) {
        return true;
    }
    return false;
}

static bool is_generic_error_line(const char *msg) {
    if (!msg || !*msg) return false;
    if (strncmp(msg, "[apptrace]", 10) == 0) return false;
    /* Ignore benign duplicate Objective-C class load notices */
    if (strstr(msg, "is implemented in both") != NULL) return false;
    /* AutoLayout unsatisfiable constraint warnings are counted separately */
    if (is_unsatisfiable_constraint_line(msg)) return false;

    if (has_ci_word_or_prefix(msg, "error:", true, false)) return true;
    if (has_ci_word_or_prefix(msg, "[error]", false, false)) return true;
    if (has_ci_word_or_prefix(msg, "fatal:", true, false)) return true;
    if (has_ci_word_or_prefix(msg, "fatal ", true, false)) return true;
    if (has_ci_word_or_prefix(msg, "panic:", true, false)) return true;
    if (has_ci_word_or_prefix(msg, "critical:", true, false)) return true;
    if (has_ci_word_or_prefix(msg, "failed", true, true)) return true;
    if (has_ci_word_or_prefix(msg, "failure", true, true)) return true;
    if (has_ci_word_or_prefix(msg, "cannot ", true, false)) return true;
    if (has_ci_word_or_prefix(msg, "can't ", true, false)) return true;
    if (has_ci_word_or_prefix(msg, "could not ", true, false)) return true;
    if (has_ci_word_or_prefix(msg, "couldn't ", true, false)) return true;
    if (has_ci_word_or_prefix(msg, "unable to ", true, false)) return true;
    if (has_ci_word_or_prefix(msg, "permission denied", true, true)) return true;
    if (has_ci_word_or_prefix(msg, "operation not permitted", true, true)) return true;
    if (has_ci_word_or_prefix(msg, "no such file", true, true)) return true;
    if (has_ci_word_or_prefix(msg, "assertion", true, true)) return true;
    if (has_ci_word_or_prefix(msg, "exception", true, true)) return true;
    return false;
}

static void normalize_problem_template(const char *msg, char *out, size_t cap) {
    if (!cap) return;
    size_t j = 0;
    for (size_t i = 0; msg[i] && j + 6 < cap; ) {
        if (msg[i] == '\'' || msg[i] == '"') {
            char q = msg[i++];
            while (msg[i] && msg[i] != q) i++;
            if (msg[i] == q) i++;
            out[j++] = q;
            out[j++] = '*';
            out[j++] = q;
        } else if (msg[i] == '0' && (msg[i + 1] == 'x' || msg[i + 1] == 'X')) {
            i += 2;
            while (isxdigit((unsigned char)msg[i])) i++;
            out[j++] = '0';
            out[j++] = 'x';
            out[j++] = '*';
        } else if (msg[i] == '[') {
            /* Collapse bracketed hex pointers like [000000015c809c60] */
            size_t k = i + 1;
            while (isxdigit((unsigned char)msg[k])) k++;
            if (k >= i + 7 && msg[k] == ']') {
                out[j++] = '[';
                out[j++] = '*';
                out[j++] = ']';
                i = k + 1;
            } else {
                out[j++] = msg[i++];
            }
        } else if (isdigit((unsigned char)msg[i])) {
            while (isdigit((unsigned char)msg[i])) i++;
            out[j++] = '#';
        } else {
            out[j++] = (char)tolower((unsigned char)msg[i++]);
        }
    }
    out[j] = '\0';
}

#define APPTRACE_MAX_POSSIBLE_PROBLEMS 8

typedef struct {
    int64_t order_seq;
    int64_t wall_ms;
    char timestamp[40];
    char rel_time[24];
    char source_file[64];
    uint64_t source_line;
    uint64_t count;
    char norm_key[256];
    char line[1024];
} possible_problem_t;

typedef struct {
    possible_problem_t *items;
    size_t count;
    size_t cap;
    int64_t next_seq;
} problem_list_t;

static int compare_problems(const void *a, const void *b) {
    const possible_problem_t *pa = (const possible_problem_t *)a;
    const possible_problem_t *pb = (const possible_problem_t *)b;
    if (pa->wall_ms > 0 && pb->wall_ms > 0 && pa->wall_ms != pb->wall_ms) {
        return pa->wall_ms < pb->wall_ms ? -1 : 1;
    }
    if (pa->order_seq != pb->order_seq) {
        return pa->order_seq < pb->order_seq ? -1 : 1;
    }
    return 0;
}

static void scan_possible_problems_stream(problem_list_t *pl, const apptrace_session_t *sess,
                                          const char *rel_name) {
    char path[APPTRACE_PATH_MAX];
    snprintf(path, sizeof(path), "%s/%s", sess->report_dir, rel_name);
    FILE *fp = fopen(path, "r");
    if (!fp) return;

    char line[APPTRACE_LINE_CAP];
    uint64_t lineno = 0;
    while (fgets(line, sizeof(line), fp)) {
        lineno++;
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = '\0';
        if (len == 0) continue;

        char ts[40] = { 0 };
        int64_t wall_ms = 0;
        const char *payload = line;

        const char *sp1 = strchr(line, ' ');
        if (sp1 && (size_t)(sp1 - line) >= 20 && (size_t)(sp1 - line) < sizeof(ts) &&
            line[4] == '-' && line[7] == '-' && line[10] == 'T') {
            memcpy(ts, line, (size_t)(sp1 - line));
            ts[sp1 - line] = '\0';
            wall_ms = apptrace_parse_iso_utc_ms(ts);
            const char *p = sp1 + 1;
            if (*p == '+') {
                const char *sp2 = strchr(p, ' ');
                if (sp2) payload = sp2 + 1;
            } else {
                payload = p;
            }
        }

        if (!is_generic_error_line(payload)) continue;

        char norm[256];
        normalize_problem_template(payload, norm, sizeof(norm));
        bool merged = false;
        for (size_t i = 0; i < pl->count; i++) {
            if (strcmp(pl->items[i].norm_key, norm) == 0) {
                pl->items[i].count++;
                merged = true;
                break;
            }
        }
        if (merged) continue;

        if (pl->count == pl->cap) {
            size_t ncap = pl->cap ? pl->cap * 2 : 16;
            possible_problem_t *ni = (possible_problem_t *)realloc(pl->items, ncap * sizeof(*ni));
            if (!ni) break;
            pl->items = ni;
            pl->cap = ncap;
        }
        possible_problem_t *pp = &pl->items[pl->count++];
        memset(pp, 0, sizeof(*pp));
        pp->order_seq = pl->next_seq++;
        pp->wall_ms = wall_ms;
        if (ts[0]) {
            snprintf(pp->timestamp, sizeof(pp->timestamp), "%s", ts);
        } else if (wall_ms > 0) {
            apptrace_format_iso_utc(wall_ms, pp->timestamp, sizeof(pp->timestamp));
        }
        if (wall_ms > 0 && sess->start_wall_ms > 0) {
            double rel = (double)(wall_ms - sess->start_wall_ms) / 1000.0;
            if (rel < 0.0) rel = 0.0;
            snprintf(pp->rel_time, sizeof(pp->rel_time), "+%.3fs", rel);
        } else {
            snprintf(pp->rel_time, sizeof(pp->rel_time), "unknown");
        }
        snprintf(pp->source_file, sizeof(pp->source_file), "%s", rel_name);
        pp->source_line = lineno;
        pp->count = 1;
        snprintf(pp->norm_key, sizeof(pp->norm_key), "%s", norm);
        trim_copy(payload, strlen(payload), pp->line, sizeof(pp->line));
    }
    fclose(fp);
}

static bool exited_cleanly_on_its_own(const apptrace_session_t *sess, const char *result_str) {
    if (!sess || !result_str || strcmp(result_str, "exited") != 0) return false;
    if (!sess->finished || sess->mode != APPTRACE_MODE_RUN) return false;
    if (sess->timed_out || sess->interrupted || sess->exec_errno != 0) return false;
    if (sess->proc_count == 0) return false;
    const apptrace_proc_t *root = &sess->procs[0];
    return root->exited && root->has_exit_status &&
           root->exit_signal == 0 && root->exit_code == 0;
}

static const char *determine_result(const apptrace_session_t *sess) {
    if (!sess->finished) return "still running";
    if (sess->timed_out) {
        return session_timed_out_idle(sess) ? "still running" : "hung";
    }
    if (sess->exec_errno != 0) return "crashed";
    if (sess->crash_count > 0) return "crashed";
    for (size_t i = 0; i < sess->proc_count; i++) {
        const apptrace_proc_t *p = &sess->procs[i];
        if (p->exited && p->has_exit_status && p->exit_signal > 0 &&
            !is_timeout_kill_sig(sess, p->exit_signal)) {
            return "crashed";
        }
    }
    return "exited";
}

static bool has_likely_cause_evidence(const apptrace_failure_t *first,
                                      const apptrace_session_t *sess,
                                      char *out, size_t cap) {
    out[0] = '\0';
    if (!first) return false;
    switch (first->kind) {
    case FAIL_EXEC_ERROR:
        snprintf(out, cap, "Process failed to launch: %s", first->detail);
        return true;
    case FAIL_MISSING_LIBRARY:
        snprintf(out, cap, "Missing dynamic library: %s", first->key);
        return true;
    case FAIL_MISSING_SYMBOL:
        snprintf(out, cap, "Missing dynamic symbol: %s", first->key);
        return true;
    case FAIL_UNRECOGNIZED_SELECTOR:
        snprintf(out, cap, "Unrecognized Objective-C selector: %s", first->key);
        return true;
    case FAIL_OBJC_EXCEPTION:
        snprintf(out, cap, "Uncaught exception: %s", first->key);
        return true;
    case FAIL_FATAL_LOG:
        snprintf(out, cap, "Fatal error logged: %s", first->key);
        return true;
    case FAIL_PRE_CRASH_ERROR:
        return false;
    case FAIL_CRASH_SIGNAL:
        snprintf(out, cap, "Process terminated by crash signal (%s)", first->key);
        return true;
    case FAIL_HANG_TIMEOUT:
        if (sess->spindump_count > 0) {
            snprintf(out, cap, "Process did not exit before %ds timeout (captured %s)",
                     sess->timeout_sec, sess->spindumps[0].rel_path);
            return true;
        }
        return false;
    case FAIL_UNFINISHED_FUNCTION:
    case FAIL_NONZERO_EXIT:
    default:
        /* Do not guess when only unimplemented calls or a generic non-zero exit exist. */
        return false;
    }
}

/* ---- meta.json writer ---- */

int apptrace_write_meta(const apptrace_session_t *sess) {
    if (!sess || !sess->report_dir[0]) return -1;
    char *buf = NULL;
    size_t len = 0;
    FILE *fp = open_memstream(&buf, &len);
    if (!fp) return -1;

    fputs("{\n", fp);
    fprintf(fp, "  \"schema_version\": %d,\n", APPTRACE_SCHEMA_VERSION);
    fprintf(fp, "  \"mode\": \"%s\",\n", sess->mode == APPTRACE_MODE_ATTACH ? "attach" : "run");
    fprintf(fp, "  \"deep\": %s,\n", sess->deep ? "true" : "false");
    fprintf(fp, "  \"timeout_sec\": %d,\n", sess->timeout_sec);
    fprintf(fp, "  \"max_stream_bytes\": %llu,\n", (unsigned long long)sess->max_stream_bytes);
    fprintf(fp, "  \"finished\": %s,\n", sess->finished ? "true" : "false");
    fprintf(fp, "  \"interrupted\": %s,\n", sess->interrupted ? "true" : "false");
    fprintf(fp, "  \"timed_out\": %s,\n", sess->timed_out ? "true" : "false");
    fprintf(fp, "  \"exec_errno\": %d,\n", sess->exec_errno);

    fputs("  \"system\": {\n", fp);
    fputs("    \"product\": ", fp); apptrace_json_escape_fp(fp, sess->eden_product); fputs(",\n", fp);
    fputs("    \"version\": ", fp); apptrace_json_escape_fp(fp, sess->eden_version); fputs(",\n", fp);
    fputs("    \"build\": ", fp); apptrace_json_escape_fp(fp, sess->eden_build); fputs(",\n", fp);
    fputs("    \"commit\": ", fp); apptrace_json_escape_fp(fp, sess->eden_commit); fputs(",\n", fp);
    fputs("    \"arch\": ", fp); apptrace_json_escape_fp(fp, sess->arch); fputs(",\n", fp);
    fputs("    \"uname\": ", fp); apptrace_json_escape_fp(fp, sess->os_uname); fputs("\n", fp);
    fputs("  },\n", fp);

    fputs("  \"app\": {\n", fp);
    fputs("    \"name\": ", fp); apptrace_json_escape_fp(fp, sess->app.name); fputs(",\n", fp);
    fputs("    \"path\": ", fp); apptrace_json_escape_fp(fp, sess->app.path); fputs(",\n", fp);
    fputs("    \"bundle_path\": ", fp); apptrace_json_escape_fp(fp, sess->app.bundle_path); fputs(",\n", fp);
    fputs("    \"executable\": ", fp); apptrace_json_escape_fp(fp, sess->app.executable); fputs(",\n", fp);
    fputs("    \"bundle_id\": ", fp); apptrace_json_escape_fp(fp, sess->app.bundle_id); fputs(",\n", fp);
    fputs("    \"short_version\": ", fp); apptrace_json_escape_fp(fp, sess->app.short_version); fputs(",\n", fp);
    fputs("    \"bundle_version\": ", fp); apptrace_json_escape_fp(fp, sess->app.bundle_version); fputs(",\n", fp);
    fprintf(fp, "    \"is_bundle\": %s\n", sess->app.is_bundle ? "true" : "false");
    fputs("  },\n", fp);

    fputs("  \"cwd\": ", fp); apptrace_json_escape_fp(fp, sess->cwd); fputs(",\n", fp);

    fputs("  \"command\": [", fp);
    for (size_t i = 0; i < sess->command_count; i++) {
        if (i > 0) fputs(", ", fp);
        apptrace_json_escape_fp(fp, sess->command[i]);
    }
    fputs("],\n", fp);

    fputs("  \"env_changes\": [", fp);
    for (size_t i = 0; i < sess->env_change_count; i++) {
        if (i > 0) fputs(", ", fp);
        fputs("{\"key\": ", fp);
        apptrace_json_escape_fp(fp, sess->env_changes[i].key);
        if (sess->env_changes[i].redacted) {
            fputs(", \"redacted\": true}", fp);
        } else {
            fputs(", \"value\": ", fp);
            apptrace_json_escape_fp(fp, sess->env_changes[i].value);
            fputs(", \"redacted\": false}", fp);
        }
    }
    fputs("],\n", fp);

    fputs("  \"env_redacted_keys\": [", fp);
    for (size_t i = 0; i < sess->redacted_env_count; i++) {
        if (i > 0) fputs(", ", fp);
        apptrace_json_escape_fp(fp, sess->redacted_env_keys[i]);
    }
    fputs("],\n", fp);

    fputs("  \"start_time\": ", fp); apptrace_json_escape_fp(fp, sess->start_iso); fputs(",\n", fp);
    fprintf(fp, "  \"start_wall_ms\": %lld,\n", (long long)sess->start_wall_ms);
    fputs("  \"end_time\": ", fp); apptrace_json_escape_fp(fp, sess->end_iso); fputs(",\n", fp);
    fprintf(fp, "  \"end_wall_ms\": %lld,\n", (long long)sess->end_wall_ms);
    fprintf(fp, "  \"duration_sec\": %.3f,\n", sess->duration_sec);

    fputs("  \"streams\": {\n", fp);
    fprintf(fp, "    \"stdout_bytes_total\": %llu,\n", (unsigned long long)sess->stdout_bytes_total);
    fprintf(fp, "    \"stdout_bytes_written\": %llu,\n", (unsigned long long)sess->stdout_bytes_written);
    fprintf(fp, "    \"stdout_bytes_dropped\": %llu,\n", (unsigned long long)sess->stdout_bytes_dropped);
    fprintf(fp, "    \"stdout_lines\": %llu,\n", (unsigned long long)sess->stdout_lines);
    fprintf(fp, "    \"stdout_truncated\": %s,\n", sess->stdout_truncated ? "true" : "false");
    fprintf(fp, "    \"stderr_bytes_total\": %llu,\n", (unsigned long long)sess->stderr_bytes_total);
    fprintf(fp, "    \"stderr_bytes_written\": %llu,\n", (unsigned long long)sess->stderr_bytes_written);
    fprintf(fp, "    \"stderr_bytes_dropped\": %llu,\n", (unsigned long long)sess->stderr_bytes_dropped);
    fprintf(fp, "    \"stderr_lines\": %llu,\n", (unsigned long long)sess->stderr_lines);
    fprintf(fp, "    \"stderr_truncated\": %s,\n", sess->stderr_truncated ? "true" : "false");
    fprintf(fp, "    \"syslog_lines\": %llu,\n", (unsigned long long)sess->syslog_lines);
    fprintf(fp, "    \"syslog_bytes_written\": %llu,\n", (unsigned long long)sess->syslog_bytes_written);
    fprintf(fp, "    \"syslog_truncated\": %s,\n", sess->syslog_truncated ? "true" : "false");
    fprintf(fp, "    \"syslog_available\": %s,\n", sess->syslog_available ? "true" : "false");
    fputs("    \"syslog_status\": ", fp);
    apptrace_json_escape_fp(fp, sess->syslog_status);
    fputs(",\n", fp);
    fprintf(fp, "    \"ips_wait_ms\": %d\n", sess->ips_wait_ms);
    fputs("  }\n", fp);
    fputs("}\n", fp);
    fclose(fp);

    char meta_path[APPTRACE_PATH_MAX];
    snprintf(meta_path, sizeof(meta_path), "%s/meta.json", sess->report_dir);
    int rc = apptrace_write_file_atomic(meta_path, buf, len);
    free(buf);
    return rc;
}

/* ---- Full report generator (report.json + summary.txt) ---- */

int apptrace_generate_report(apptrace_session_t *sess, bool print_to_stdout) {
    if (!sess || !sess->report_dir[0]) return -1;

    correlate_crashes_to_procs(sess);

    fail_list_t fl;
    memset(&fl, 0, sizeof(fl));
    uint64_t unsatisfiable_constraints = 0;
    scan_timestamped_stream(&fl, sess, "stderr.log", &unsatisfiable_constraints);
    scan_timestamped_stream(&fl, sess, "stdout.log", &unsatisfiable_constraints);
    scan_syslog_ndjson(&fl, sess);
    scan_spindumps(&fl, sess);
    scan_processes_and_crashes(&fl, sess);

    /* Track crashed processes that expected a .ips report but never received one */
    const apptrace_proc_t *missing_ips[64];
    size_t missing_ips_count = 0;
    if (!(sess->timed_out || sess->interrupted)) {
        for (size_t i = 0; i < sess->proc_count && missing_ips_count < 64; i++) {
            const apptrace_proc_t *p = &sess->procs[i];
            if (!p->exited || !p->has_exit_status) continue;
            if (!apptrace_signal_expects_ips(p->exit_signal)) continue;
            bool found = false;
            for (size_t c = 0; c < sess->crash_count; c++) {
                if (sess->crashes[c].pid == p->pid) {
                    found = true;
                    break;
                }
            }
            if (!found) missing_ips[missing_ips_count++] = p;
        }
    }

    if (fl.count > 1) {
        qsort(fl.items, fl.count, sizeof(fl.items[0]), compare_failures);
    }

    const apptrace_failure_t *first = fl.count > 0 ? &fl.items[0] : NULL;

    /* Group remaining failures (index 1..count-1) by (kind, key) */
    fail_group_t *groups = NULL;
    size_t group_count = 0;
    size_t group_cap = 0;
    for (size_t i = 1; i < fl.count; i++) {
        const apptrace_failure_t *f = &fl.items[i];
        size_t gidx = group_count;
        for (size_t g = 0; g < group_count; g++) {
            if (groups[g].kind == f->kind && strcmp(groups[g].key, f->key) == 0) {
                gidx = g;
                break;
            }
        }
        if (gidx == group_count) {
            if (group_count == group_cap) {
                size_t ncap = group_cap ? group_cap * 2 : 16;
                fail_group_t *ng = (fail_group_t *)realloc(groups, ncap * sizeof(*ng));
                if (!ng) break;
                groups = ng;
                group_cap = ncap;
            }
            fail_group_t *g = &groups[group_count++];
            memset(g, 0, sizeof(*g));
            g->kind = f->kind;
            snprintf(g->key, sizeof(g->key), "%s", f->key);
            snprintf(g->sample_detail, sizeof(g->sample_detail), "%s", f->detail);
            snprintf(g->first_time, sizeof(g->first_time), "%s", f->timestamp);
            snprintf(g->first_rel, sizeof(g->first_rel), "%s", f->rel_time);
            snprintf(g->first_source, sizeof(g->first_source), "%s", f->source_file);
            g->first_line = f->source_line;
            g->count = 1;
        } else {
            groups[gidx].count++;
        }
    }

    const char *result_str = determine_result(sess);
    bool self_exit_zero = exited_cleanly_on_its_own(sess, result_str);
    bool self_exit_within_timeout = self_exit_zero && sess->timeout_sec > 0;
    char likely_cause[1024];
    bool have_likely = has_likely_cause_evidence(first, sess, likely_cause, sizeof(likely_cause));

    /* When no confirmed failure was found, collect unconfirmed generic error lines
     * from stderr.log and stdout.log (chronological, deduplicated, capped). */
    problem_list_t pl;
    memset(&pl, 0, sizeof(pl));
    if (!first) {
        scan_possible_problems_stream(&pl, sess, "stderr.log");
        scan_possible_problems_stream(&pl, sess, "stdout.log");
        if (pl.count > 1) {
            qsort(pl.items, pl.count, sizeof(pl.items[0]), compare_problems);
        }
        if (pl.count > APPTRACE_MAX_POSSIBLE_PROBLEMS) {
            pl.count = APPTRACE_MAX_POSSIBLE_PROBLEMS;
        }
    }

    /* ---- Build report.json ---- */
    char *jbuf = NULL;
    size_t jlen = 0;
    FILE *jfp = open_memstream(&jbuf, &jlen);
    if (jfp) {
        fputs("{\n", jfp);
        fprintf(jfp, "  \"schema_version\": %d,\n", APPTRACE_SCHEMA_VERSION);
        fputs("  \"result\": ", jfp); apptrace_json_escape_fp(jfp, result_str); fputs(",\n", jfp);
        fprintf(jfp, "  \"exited_on_its_own\": %s,\n", self_exit_zero ? "true" : "false");
        fprintf(jfp, "  \"exited_within_timeout\": %s,\n", self_exit_within_timeout ? "true" : "false");
        if (have_likely) {
            fputs("  \"likely_cause\": ", jfp); apptrace_json_escape_fp(jfp, likely_cause); fputs(",\n", jfp);
        } else {
            fputs("  \"likely_cause\": null,\n", jfp);
        }
        fprintf(jfp, "  \"mode\": \"%s\",\n", sess->mode == APPTRACE_MODE_ATTACH ? "attach" : "run");
        fprintf(jfp, "  \"deep\": %s,\n", sess->deep ? "true" : "false");
        fprintf(jfp, "  \"timeout_sec\": %d,\n", sess->timeout_sec);
        fputs("  \"start_time\": ", jfp); apptrace_json_escape_fp(jfp, sess->start_iso); fputs(",\n", jfp);
        fputs("  \"end_time\": ", jfp); apptrace_json_escape_fp(jfp, sess->end_iso); fputs(",\n", jfp);
        fprintf(jfp, "  \"duration_sec\": %.3f,\n", sess->duration_sec);

        fputs("  \"system\": {\n", jfp);
        fputs("    \"product\": ", jfp); apptrace_json_escape_fp(jfp, sess->eden_product); fputs(",\n", jfp);
        fputs("    \"version\": ", jfp); apptrace_json_escape_fp(jfp, sess->eden_version); fputs(",\n", jfp);
        fputs("    \"build\": ", jfp); apptrace_json_escape_fp(jfp, sess->eden_build); fputs(",\n", jfp);
        fputs("    \"commit\": ", jfp); apptrace_json_escape_fp(jfp, sess->eden_commit); fputs(",\n", jfp);
        fputs("    \"arch\": ", jfp); apptrace_json_escape_fp(jfp, sess->arch); fputs(",\n", jfp);
        fputs("    \"uname\": ", jfp); apptrace_json_escape_fp(jfp, sess->os_uname); fputs("\n", jfp);
        fputs("  },\n", jfp);

        fputs("  \"app\": {\n", jfp);
        fputs("    \"name\": ", jfp); apptrace_json_escape_fp(jfp, sess->app.name); fputs(",\n", jfp);
        fputs("    \"path\": ", jfp); apptrace_json_escape_fp(jfp, sess->app.path); fputs(",\n", jfp);
        fputs("    \"executable\": ", jfp); apptrace_json_escape_fp(jfp, sess->app.executable); fputs(",\n", jfp);
        fputs("    \"bundle_id\": ", jfp); apptrace_json_escape_fp(jfp, sess->app.bundle_id); fputs(",\n", jfp);
        fputs("    \"short_version\": ", jfp); apptrace_json_escape_fp(jfp, sess->app.short_version); fputs(",\n", jfp);
        fputs("    \"bundle_version\": ", jfp); apptrace_json_escape_fp(jfp, sess->app.bundle_version); fputs("\n", jfp);
        fputs("  },\n", jfp);

        fputs("  \"cwd\": ", jfp); apptrace_json_escape_fp(jfp, sess->cwd); fputs(",\n", jfp);
        fputs("  \"command\": [", jfp);
        for (size_t i = 0; i < sess->command_count; i++) {
            if (i > 0) fputs(", ", jfp);
            apptrace_json_escape_fp(jfp, sess->command[i]);
        }
        fputs("],\n", jfp);

        fputs("  \"env_changes\": [", jfp);
        for (size_t i = 0; i < sess->env_change_count; i++) {
            if (i > 0) fputs(", ", jfp);
            fputs("{\"key\": ", jfp);
            apptrace_json_escape_fp(jfp, sess->env_changes[i].key);
            if (sess->env_changes[i].redacted) {
                fputs(", \"redacted\": true}", jfp);
            } else {
                fputs(", \"value\": ", jfp);
                apptrace_json_escape_fp(jfp, sess->env_changes[i].value);
                fputs(", \"redacted\": false}", jfp);
            }
        }
        fputs("],\n", jfp);

        fputs("  \"env_redacted_keys\": [", jfp);
        for (size_t i = 0; i < sess->redacted_env_count; i++) {
            if (i > 0) fputs(", ", jfp);
            apptrace_json_escape_fp(jfp, sess->redacted_env_keys[i]);
        }
        fputs("],\n", jfp);

        if (first) {
            fputs("  \"first_failure\": {\n", jfp);
            fputs("    \"kind\": ", jfp); apptrace_json_escape_fp(jfp, apptrace_fail_kind_str(first->kind)); fputs(",\n", jfp);
            fputs("    \"timestamp\": ", jfp); apptrace_json_escape_fp(jfp, first->timestamp); fputs(",\n", jfp);
            fputs("    \"rel_time\": ", jfp); apptrace_json_escape_fp(jfp, first->rel_time); fputs(",\n", jfp);
            fputs("    \"source_file\": ", jfp); apptrace_json_escape_fp(jfp, first->source_file); fputs(",\n", jfp);
            fprintf(jfp, "    \"source_line\": %llu,\n", (unsigned long long)first->source_line);
            fprintf(jfp, "    \"pid\": %d,\n", (int)first->pid);
            fputs("    \"key\": ", jfp); apptrace_json_escape_fp(jfp, first->key); fputs(",\n", jfp);
            fputs("    \"detail\": ", jfp); apptrace_json_escape_fp(jfp, first->detail); fputs("\n", jfp);
            fputs("  },\n", jfp);
        } else {
            fputs("  \"first_failure\": null,\n", jfp);
        }

        fputs("  \"other_failures\": [\n", jfp);
        for (size_t g = 0; g < group_count; g++) {
            const fail_group_t *fg = &groups[g];
            fputs("    {\n", jfp);
            fputs("      \"kind\": ", jfp); apptrace_json_escape_fp(jfp, apptrace_fail_kind_str(fg->kind)); fputs(",\n", jfp);
            fputs("      \"key\": ", jfp); apptrace_json_escape_fp(jfp, fg->key); fputs(",\n", jfp);
            fprintf(jfp, "      \"count\": %llu,\n", (unsigned long long)fg->count);
            fputs("      \"first_time\": ", jfp); apptrace_json_escape_fp(jfp, fg->first_time); fputs(",\n", jfp);
            fputs("      \"first_rel_time\": ", jfp); apptrace_json_escape_fp(jfp, fg->first_rel); fputs(",\n", jfp);
            fputs("      \"first_source_file\": ", jfp); apptrace_json_escape_fp(jfp, fg->first_source); fputs(",\n", jfp);
            fprintf(jfp, "      \"first_source_line\": %llu,\n", (unsigned long long)fg->first_line);
            fputs("      \"sample_detail\": ", jfp); apptrace_json_escape_fp(jfp, fg->sample_detail); fputs("\n", jfp);
            fprintf(jfp, "    }%s\n", g + 1 < group_count ? "," : "");
        }
        fputs("  ],\n", jfp);

        fputs("  \"possible_problems\": [\n", jfp);
        for (size_t i = 0; i < pl.count; i++) {
            const possible_problem_t *pp = &pl.items[i];
            fputs("    {\n", jfp);
            fputs("      \"confirmed\": false,\n", jfp);
            fputs("      \"timestamp\": ", jfp); apptrace_json_escape_fp(jfp, pp->timestamp); fputs(",\n", jfp);
            fputs("      \"rel_time\": ", jfp); apptrace_json_escape_fp(jfp, pp->rel_time); fputs(",\n", jfp);
            fputs("      \"source_file\": ", jfp); apptrace_json_escape_fp(jfp, pp->source_file); fputs(",\n", jfp);
            fprintf(jfp, "      \"source_line\": %llu,\n", (unsigned long long)pp->source_line);
            fprintf(jfp, "      \"count\": %llu,\n", (unsigned long long)pp->count);
            fputs("      \"line\": ", jfp); apptrace_json_escape_fp(jfp, pp->line); fputs("\n", jfp);
            fprintf(jfp, "    }%s\n", i + 1 < pl.count ? "," : "");
        }
        fputs("  ],\n", jfp);

        fputs("  \"processes\": [\n", jfp);
        for (size_t i = 0; i < sess->proc_count; i++) {
            const apptrace_proc_t *p = &sess->procs[i];
            fputs("    {", jfp);
            fprintf(jfp, "\"pid\": %d, \"ppid\": %d, \"is_root\": %s, \"path\": ",
                    (int)p->pid, (int)p->ppid, p->is_root ? "true" : "false");
            apptrace_json_escape_fp(jfp, p->path);
            fputs(", \"start_time\": ", jfp); apptrace_json_escape_fp(jfp, p->start_iso);
            fputs(", \"end_time\": ", jfp); apptrace_json_escape_fp(jfp, p->end_iso);
            fprintf(jfp, ", \"alive\": %s, \"has_exit_status\": %s, \"exit_code\": %d, \"exit_signal\": %d",
                    p->alive ? "true" : "false", p->has_exit_status ? "true" : "false",
                    p->exit_code, p->exit_signal);
            if (p->exit_signal > 0) {
                fputs(", \"signal_name\": ", jfp);
                apptrace_json_escape_fp(jfp, apptrace_signal_name(p->exit_signal));
            }
            fprintf(jfp, "}%s\n", i + 1 < sess->proc_count ? "," : "");
        }
        fputs("  ],\n", jfp);

        fputs("  \"layout_warnings\": {\n", jfp);
        fprintf(jfp, "    \"unsatisfiable_constraints\": %llu\n",
                (unsigned long long)unsatisfiable_constraints);
        fputs("  },\n", jfp);

        fputs("  \"crashes\": [\n", jfp);
        for (size_t i = 0; i < sess->crash_count; i++) {
            const apptrace_crash_t *cr = &sess->crashes[i];
            fputs("    {\"file\": ", jfp); apptrace_json_escape_fp(jfp, cr->rel_path);
            fprintf(jfp, ", \"pid\": %d, \"crashing_thread\": %d, \"proc_name\": ",
                    (int)cr->pid, cr->crashing_thread);
            apptrace_json_escape_fp(jfp, cr->proc_name);
            fputs(", \"exception_type\": ", jfp); apptrace_json_escape_fp(jfp, cr->exception_type);
            fputs(", \"exception_signal\": ", jfp); apptrace_json_escape_fp(jfp, cr->exception_signal);
            fputs(", \"top_frame\": ", jfp); apptrace_json_escape_fp(jfp, cr->top_frame);
            fputs(", \"frames\": [", jfp);
            for (size_t f = 0; f < cr->frame_count; f++) {
                if (f > 0) fputs(", ", jfp);
                apptrace_json_escape_fp(jfp, cr->frames[f]);
            }
            fprintf(jfp, "]}%s\n", i + 1 < sess->crash_count ? "," : "");
        }
        fputs("  ],\n", jfp);

        fputs("  \"missing_crash_reports\": [\n", jfp);
        for (size_t i = 0; i < missing_ips_count; i++) {
            const apptrace_proc_t *mp = missing_ips[i];
            fprintf(jfp, "    {\"pid\": %d, \"path\": ", (int)mp->pid);
            apptrace_json_escape_fp(jfp, mp->path);
            fputs(", \"signal\": ", jfp);
            apptrace_json_escape_fp(jfp, apptrace_signal_name(mp->exit_signal));
            fprintf(jfp, "}%s\n", i + 1 < missing_ips_count ? "," : "");
        }
        fputs("  ],\n", jfp);

        fputs("  \"spindumps\": [\n", jfp);
        for (size_t i = 0; i < sess->spindump_count; i++) {
            const apptrace_spindump_t *sp = &sess->spindumps[i];
            fputs("    {\"file\": ", jfp); apptrace_json_escape_fp(jfp, sp->rel_path);
            fprintf(jfp, ", \"pid\": %d, \"reason\": ", (int)sp->pid);
            apptrace_json_escape_fp(jfp, sp->reason);
            fputs(", \"tool\": ", jfp); apptrace_json_escape_fp(jfp, sp->tool);
            fputs(", \"timestamp\": ", jfp); apptrace_json_escape_fp(jfp, sp->timestamp);
            fputs(", \"top_frame\": ", jfp); apptrace_json_escape_fp(jfp, sp->top_frame);
            fprintf(jfp, "}%s\n", i + 1 < sess->spindump_count ? "," : "");
        }
        fputs("  ],\n", jfp);

        fputs("  \"streams\": {\n", jfp);
        fprintf(jfp, "    \"stdout_bytes_total\": %llu,\n", (unsigned long long)sess->stdout_bytes_total);
        fprintf(jfp, "    \"stdout_bytes_written\": %llu,\n", (unsigned long long)sess->stdout_bytes_written);
        fprintf(jfp, "    \"stdout_bytes_dropped\": %llu,\n", (unsigned long long)sess->stdout_bytes_dropped);
        fprintf(jfp, "    \"stdout_lines\": %llu,\n", (unsigned long long)sess->stdout_lines);
        fprintf(jfp, "    \"stdout_truncated\": %s,\n", sess->stdout_truncated ? "true" : "false");
        fprintf(jfp, "    \"stderr_bytes_total\": %llu,\n", (unsigned long long)sess->stderr_bytes_total);
        fprintf(jfp, "    \"stderr_bytes_written\": %llu,\n", (unsigned long long)sess->stderr_bytes_written);
        fprintf(jfp, "    \"stderr_bytes_dropped\": %llu,\n", (unsigned long long)sess->stderr_bytes_dropped);
        fprintf(jfp, "    \"stderr_lines\": %llu,\n", (unsigned long long)sess->stderr_lines);
        fprintf(jfp, "    \"stderr_truncated\": %s,\n", sess->stderr_truncated ? "true" : "false");
        fprintf(jfp, "    \"syslog_lines\": %llu,\n", (unsigned long long)sess->syslog_lines);
        fprintf(jfp, "    \"syslog_truncated\": %s,\n", sess->syslog_truncated ? "true" : "false");
        fputs("    \"syslog_status\": ", jfp);
        apptrace_json_escape_fp(jfp, sess->syslog_status);
        fputs("\n", jfp);
        fputs("  },\n", jfp);

        fputs("  \"limits\": [\n", jfp);
        fputs("    ", jfp); apptrace_json_escape_fp(jfp, APPTRACE_UNIMPL_LIMIT_NOTE);
        if (sess->mode == APPTRACE_MODE_ATTACH) {
            fputs(",\n    ", jfp); apptrace_json_escape_fp(jfp, APPTRACE_ATTACH_LIMIT_NOTE);
        }
        if (sess->stdout_truncated) {
            fputs(",\n    \"stdout size limit reached; excess bytes were drained without saving\"", jfp);
        }
        if (sess->stderr_truncated) {
            fputs(",\n    \"stderr size limit reached; excess bytes were drained without saving\"", jfp);
        }
        if (sess->syslog_truncated) {
            fputs(",\n    \"syslog size limit reached; excess entries were omitted\"", jfp);
        }
        if (sess->syslog_lines == 0 && sess->syslog_status[0]) {
            char snote[320];
            snprintf(snote, sizeof(snote), "syslog.ndjson is empty: %s", sess->syslog_status);
            fputs(",\n    ", jfp);
            apptrace_json_escape_fp(jfp, snote);
        }
        if (missing_ips_count > 0) {
            char mnote[256];
            snprintf(mnote, sizeof(mnote),
                     "%zu crashed process(es) produced no .ips crash report within %.1fs",
                     missing_ips_count,
                     (double)(sess->ips_wait_ms > 0 ? sess->ips_wait_ms : APPTRACE_DEFAULT_IPS_WAIT_MS) / 1000.0);
            fputs(",\n    ", jfp);
            apptrace_json_escape_fp(jfp, mnote);
        }
        fputs("\n  ]\n", jfp);
        fputs("}\n", jfp);
        fclose(jfp);

        char rpath[APPTRACE_PATH_MAX];
        snprintf(rpath, sizeof(rpath), "%s/report.json", sess->report_dir);
        (void)apptrace_write_file_atomic(rpath, jbuf, jlen);
        free(jbuf);
    }

    /* ---- Build summary.txt ---- */
    char *sbuf = NULL;
    size_t slen = 0;
    FILE *sfp = open_memstream(&sbuf, &slen);
    if (sfp) {
        fprintf(sfp, "apptrace summary (schema v%d)\n", APPTRACE_SCHEMA_VERSION);
        fprintf(sfp, "Result: %s", result_str);
        if (sess->timed_out && session_timed_out_idle(sess)) {
            fprintf(sfp, " (stopped at %ds timeout; main thread idle in event loop)",
                    sess->timeout_sec);
        } else if (sess->proc_count > 0 && sess->procs[0].exited && sess->procs[0].has_exit_status) {
            if (sess->procs[0].exit_signal > 0) {
                fprintf(sfp, " (signal %d %s)", sess->procs[0].exit_signal,
                        apptrace_signal_name(sess->procs[0].exit_signal));
            } else if (self_exit_within_timeout) {
                fprintf(sfp, " (exit code 0; exited on its own within %ds timeout)",
                        sess->timeout_sec);
            } else if (self_exit_zero) {
                fprintf(sfp, " (exit code 0; exited on its own)");
            } else {
                fprintf(sfp, " (exit code %d)", sess->procs[0].exit_code);
            }
        }
        fputc('\n', sfp);

        if (have_likely) {
            fprintf(sfp, "Likely cause: %s\n", likely_cause);
        }
        fputc('\n', sfp);

        if (first) {
            fprintf(sfp, "First failure:\n");
            fprintf(sfp, "  Type:   %s\n", fail_kind_human(first->kind));
            fprintf(sfp, "  Time:   %s (%s)\n",
                    first->timestamp[0] ? first->timestamp : "unknown", first->rel_time);
            fprintf(sfp, "  Source: %s:%llu\n", first->source_file,
                    (unsigned long long)first->source_line);
            fprintf(sfp, "  Key:    %s\n", first->key);
            fprintf(sfp, "  Detail: %s\n", first->detail);
        } else {
            fprintf(sfp, "First failure:\n");
            fprintf(sfp, "  No failure found.\n");
        }
        fputc('\n', sfp);

        if (!first && pl.count > 0) {
            fprintf(sfp, "Possible problems (unconfirmed):\n");
            for (size_t i = 0; i < pl.count; i++) {
                const possible_problem_t *pp = &pl.items[i];
                if (pp->count > 1) {
                    fprintf(sfp, "  - [%s:%llu %s] (x%llu) %s\n",
                            pp->source_file, (unsigned long long)pp->source_line,
                            pp->rel_time, (unsigned long long)pp->count, pp->line);
                } else {
                    fprintf(sfp, "  - [%s:%llu %s] %s\n",
                            pp->source_file, (unsigned long long)pp->source_line,
                            pp->rel_time, pp->line);
                }
            }
            fputc('\n', sfp);
        }

        if (group_count > 0) {
            fprintf(sfp, "Other failures (grouped and counted):\n");
            for (size_t g = 0; g < group_count; g++) {
                const fail_group_t *fg = &groups[g];
                fprintf(sfp, "  - [%s] %s (x%llu) first at %s (%s:%llu)\n",
                        fail_kind_human(fg->kind), fg->key, (unsigned long long)fg->count,
                        fg->first_rel, fg->first_source, (unsigned long long)fg->first_line);
            }
            fputc('\n', sfp);
        }

        if (unsatisfiable_constraints > 0) {
            fprintf(sfp, "Layout warnings:\n");
            fprintf(sfp, "  - %llu unsatisfiable constraint warning(s)\n\n",
                    (unsigned long long)unsatisfiable_constraints);
        }

        fprintf(sfp, "Run metadata:\n");
        fprintf(sfp, "  App:      %s", sess->app.name[0] ? sess->app.name : "(unknown)");
        if (sess->app.short_version[0] || sess->app.bundle_version[0]) {
            fprintf(sfp, " (version %s%s%s)",
                    sess->app.short_version[0] ? sess->app.short_version : sess->app.bundle_version,
                    (sess->app.short_version[0] && sess->app.bundle_version[0] &&
                     strcmp(sess->app.short_version, sess->app.bundle_version) != 0) ? " / " : "",
                    (sess->app.short_version[0] && sess->app.bundle_version[0] &&
                     strcmp(sess->app.short_version, sess->app.bundle_version) != 0)
                        ? sess->app.bundle_version : "");
        }
        fputc('\n', sfp);
        if (sess->app.bundle_id[0]) {
            fprintf(sfp, "  BundleID: %s\n", sess->app.bundle_id);
        }
        fprintf(sfp, "  Target:   %s\n", sess->app.executable[0] ? sess->app.executable : sess->app.path);
        fprintf(sfp, "  OS:       %s %s (build %s, commit %s, arch %s)\n",
                sess->eden_product, sess->eden_version, sess->eden_build,
                sess->eden_commit, sess->arch);
        fprintf(sfp, "  Mode:     %s%s\n",
                sess->mode == APPTRACE_MODE_ATTACH ? "attach" : "run",
                sess->deep ? " (--deep)" : "");
        fprintf(sfp, "  Started:  %s\n", sess->start_iso[0] ? sess->start_iso : "unknown");
        fprintf(sfp, "  Ended:    %s (%.3fs)\n",
                sess->end_iso[0] ? sess->end_iso : "(still running)", sess->duration_sec);
        if (sess->cwd[0]) {
            fprintf(sfp, "  CWD:      %s\n", sess->cwd);
        }
        if (sess->command_count > 0) {
            fprintf(sfp, "  Command: ");
            for (size_t i = 0; i < sess->command_count; i++) {
                fprintf(sfp, " %s", sess->command[i]);
            }
            fputc('\n', sfp);
        }
        if (sess->env_change_count > 0) {
            fprintf(sfp, "  Env changes:");
            for (size_t i = 0; i < sess->env_change_count; i++) {
                if (sess->env_changes[i].redacted) {
                    fprintf(sfp, " %s=<redacted>", sess->env_changes[i].key);
                } else {
                    fprintf(sfp, " %s=%s", sess->env_changes[i].key, sess->env_changes[i].value);
                }
            }
            fputc('\n', sfp);
        }
        if (sess->redacted_env_count > 0) {
            fprintf(sfp, "  Redacted env keys (%zu): ", sess->redacted_env_count);
            for (size_t i = 0; i < sess->redacted_env_count; i++) {
                fprintf(sfp, "%s%s", i > 0 ? ", " : "", sess->redacted_env_keys[i]);
            }
            fputc('\n', sfp);
        }
        fputc('\n', sfp);

        fprintf(sfp, "Processes (%zu):\n", sess->proc_count);
        for (size_t i = 0; i < sess->proc_count; i++) {
            const apptrace_proc_t *p = &sess->procs[i];
            fprintf(sfp, "  - pid=%d ppid=%d%s path=%s status=",
                    (int)p->pid, (int)p->ppid, p->is_root ? " [root]" : "",
                    p->path[0] ? p->path : "(unknown)");
            if (p->alive) {
                fputs("running", sfp);
            } else if (!p->has_exit_status) {
                fputs("exited (status unavailable)", sfp);
            } else if (p->exit_signal > 0) {
                fprintf(sfp, "signal %d (%s)", p->exit_signal, apptrace_signal_name(p->exit_signal));
            } else {
                fprintf(sfp, "exit %d", p->exit_code);
            }
            fputc('\n', sfp);
        }
        fputc('\n', sfp);

        fprintf(sfp, "Captured artifacts:\n");
        fprintf(sfp, "  stdout.log:    %llu lines, %llu bytes%s\n",
                (unsigned long long)sess->stdout_lines,
                (unsigned long long)sess->stdout_bytes_written,
                sess->stdout_truncated ? " (TRUNCATED: size limit reached)" : "");
        fprintf(sfp, "  stderr.log:    %llu lines, %llu bytes%s\n",
                (unsigned long long)sess->stderr_lines,
                (unsigned long long)sess->stderr_bytes_written,
                sess->stderr_truncated ? " (TRUNCATED: size limit reached)" : "");
        fprintf(sfp, "  syslog.ndjson: %llu lines%s",
                (unsigned long long)sess->syslog_lines,
                sess->syslog_truncated ? " (TRUNCATED: size limit reached)" : "");
        if (sess->syslog_lines == 0 && sess->syslog_status[0]) {
            fprintf(sfp, " (%s)", sess->syslog_status);
        }
        fputc('\n', sfp);
        fprintf(sfp, "  crashes/:      %zu .ips file(s)\n", sess->crash_count);
        for (size_t i = 0; i < sess->crash_count; i++) {
            const apptrace_crash_t *cr = &sess->crashes[i];
            fprintf(sfp, "    - %s (pid=%d, %s/%s", cr->rel_path,
                    (int)cr->pid,
                    cr->exception_type[0] ? cr->exception_type : "?",
                    cr->exception_signal[0] ? cr->exception_signal : "?");
            if (cr->crashing_thread >= 0) {
                fprintf(sfp, ", thread %d", cr->crashing_thread);
            }
            if (cr->frame_count > 0) {
                fprintf(sfp, ", %zu frames", cr->frame_count);
            }
            fputs(")\n", sfp);
            for (size_t f = 0; f < cr->frame_count; f++) {
                fprintf(sfp, "      #%zu %s\n", f, cr->frames[f]);
            }
        }
        for (size_t i = 0; i < missing_ips_count; i++) {
            const apptrace_proc_t *mp = missing_ips[i];
            fprintf(sfp, "    - pid=%d (%s): no .ips crash report arrived within %.1fs\n",
                    (int)mp->pid, apptrace_signal_name(mp->exit_signal),
                    (double)(sess->ips_wait_ms > 0 ? sess->ips_wait_ms : APPTRACE_DEFAULT_IPS_WAIT_MS) / 1000.0);
        }
        fprintf(sfp, "  spindumps/:    %zu file(s)\n", sess->spindump_count);
        for (size_t i = 0; i < sess->spindump_count; i++) {
            fprintf(sfp, "    - %s (pid=%d, reason=%s, tool=%s)\n", sess->spindumps[i].rel_path,
                    (int)sess->spindumps[i].pid, sess->spindumps[i].reason,
                    sess->spindumps[i].tool);
        }
        fputc('\n', sfp);

        fprintf(sfp, "Limits & notes:\n");
        fprintf(sfp, "  - %s\n", APPTRACE_UNIMPL_LIMIT_NOTE);
        if (sess->mode == APPTRACE_MODE_ATTACH) {
            fprintf(sfp, "  - %s\n", APPTRACE_ATTACH_LIMIT_NOTE);
        }
        if (sess->stdout_truncated) {
            fprintf(sfp, "  - stdout size limit (%llu bytes) reached: %llu bytes drained without saving.\n",
                    (unsigned long long)sess->max_stream_bytes,
                    (unsigned long long)sess->stdout_bytes_dropped);
        }
        if (sess->stderr_truncated) {
            fprintf(sfp, "  - stderr size limit (%llu bytes) reached: %llu bytes drained without saving.\n",
                    (unsigned long long)sess->max_stream_bytes,
                    (unsigned long long)sess->stderr_bytes_dropped);
        }
        if (sess->syslog_truncated) {
            fprintf(sfp, "  - syslog size limit (%llu bytes) reached.\n",
                    (unsigned long long)APPTRACE_DEFAULT_MAX_SYSLOG_BYTES);
        }
        if (sess->syslog_lines == 0 && sess->syslog_status[0]) {
            fprintf(sfp, "  - syslog.ndjson is empty: %s.\n", sess->syslog_status);
        }
        if (missing_ips_count > 0) {
            fprintf(sfp, "  - %zu crashed process(es) produced no .ips crash report within %.1fs.\n",
                    missing_ips_count,
                    (double)(sess->ips_wait_ms > 0 ? sess->ips_wait_ms : APPTRACE_DEFAULT_IPS_WAIT_MS) / 1000.0);
        }
        fclose(sfp);

        char spath[APPTRACE_PATH_MAX];
        snprintf(spath, sizeof(spath), "%s/summary.txt", sess->report_dir);
        (void)apptrace_write_file_atomic(spath, sbuf, slen);
        if (print_to_stdout) {
            fwrite(sbuf, 1, slen, stdout);
            fflush(stdout);
        }
        free(sbuf);
    }

    free(pl.items);
    free(groups);
    free(fl.items);
    return 0;
}

/* ---- Crash-resilient `apptrace summary <report>` loader ---- */

static void count_file_lines_bytes(const char *path, uint64_t *lines, uint64_t *bytes) {
    FILE *fp = fopen(path, "r");
    if (!fp) return;
    uint64_t l = 0, b = 0;
    char buf[8192];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), fp)) > 0) {
        b += n;
        for (size_t i = 0; i < n; i++) {
            if (buf[i] == '\n') l++;
        }
    }
    fclose(fp);
    if (lines && *lines < l) *lines = l;
    if (bytes && *bytes < b) *bytes = b;
}

static void reload_processes_jsonl(apptrace_session_t *sess) {
    char path[APPTRACE_PATH_MAX];
    snprintf(path, sizeof(path), "%s/processes.jsonl", sess->report_dir);
    FILE *fp = fopen(path, "r");
    if (!fp) return;
    char line[4096];
    while (fgets(line, sizeof(line), fp)) {
        char ev[32];
        int64_t pid_v = 0, ppid_v = 0;
        if (!apptrace_json_get_string(line, "event", ev, sizeof(ev))) continue;
        if (!apptrace_json_get_int64(line, "pid", &pid_v) || pid_v <= 0) continue;
        apptrace_json_get_int64(line, "ppid", &ppid_v);

        apptrace_proc_t *p = apptrace_proc_find(sess, (pid_t)pid_v);
        if (!p) {
            if (sess->proc_count == sess->proc_cap) {
                size_t ncap = sess->proc_cap ? sess->proc_cap * 2 : 16;
                apptrace_proc_t *np = (apptrace_proc_t *)realloc(sess->procs, ncap * sizeof(*np));
                if (!np) break;
                sess->procs = np;
                sess->proc_cap = ncap;
            }
            p = &sess->procs[sess->proc_count++];
            memset(p, 0, sizeof(*p));
            p->pid = (pid_t)pid_v;
            p->ppid = (pid_t)ppid_v;
            p->alive = true;
            p->exit_code = -1;
        }
        bool is_root = false;
        if (apptrace_json_get_bool(line, "is_root", &is_root)) p->is_root = is_root;
        char ppath[APPTRACE_PATH_MAX];
        if (apptrace_json_get_string(line, "path", ppath, sizeof(ppath)) && ppath[0]) {
            snprintf(p->path, sizeof(p->path), "%s", ppath);
        }
        if (strcmp(ev, "start") == 0) {
            apptrace_json_get_string(line, "start_time", p->start_iso, sizeof(p->start_iso));
            apptrace_json_get_int64(line, "start_wall_ms", &p->start_wall_ms);
        } else if (strcmp(ev, "exit") == 0) {
            p->alive = false;
            p->exited = true;
            apptrace_json_get_string(line, "end_time", p->end_iso, sizeof(p->end_iso));
            apptrace_json_get_int64(line, "end_wall_ms", &p->end_wall_ms);
            bool hst = false;
            if (apptrace_json_get_bool(line, "has_exit_status", &hst)) p->has_exit_status = hst;
            int64_t ec = -1, es = 0;
            if (apptrace_json_get_int64(line, "exit_code", &ec)) p->exit_code = (int)ec;
            if (apptrace_json_get_int64(line, "exit_signal", &es)) p->exit_signal = (int)es;
        }
    }
    fclose(fp);
}

static void reload_crashes_and_spindumps(apptrace_session_t *sess) {
    char cdir[APPTRACE_PATH_MAX];
    snprintf(cdir, sizeof(cdir), "%s/crashes", sess->report_dir);
    DIR *d = opendir(cdir);
    if (d) {
        struct dirent *de;
        while ((de = readdir(d)) != NULL) {
            if (de->d_name[0] == '.') continue;
            char full[APPTRACE_PATH_MAX];
            snprintf(full, sizeof(full), "%s/%s", cdir, de->d_name);
            size_t len = 0;
            char *data = apptrace_read_file_all(full, 8 * 1024 * 1024, &len);
            if (!data) continue;
            if (sess->crash_count == sess->crash_cap) {
                size_t ncap = sess->crash_cap ? sess->crash_cap * 2 : 8;
                apptrace_crash_t *nc = (apptrace_crash_t *)realloc(sess->crashes, ncap * sizeof(*nc));
                if (!nc) { free(data); break; }
                sess->crashes = nc;
                sess->crash_cap = ncap;
            }
            apptrace_crash_t *cr = &sess->crashes[sess->crash_count++];
            memset(cr, 0, sizeof(*cr));
            snprintf(cr->filename, sizeof(cr->filename), "%s", de->d_name);
            snprintf(cr->rel_path, sizeof(cr->rel_path), "crashes/%s", de->d_name);
            apptrace_parse_ips_details(data, cr);
            free(data);
        }
        closedir(d);
    }

    char sdir[APPTRACE_PATH_MAX];
    snprintf(sdir, sizeof(sdir), "%s/spindumps", sess->report_dir);
    d = opendir(sdir);
    if (d) {
        struct dirent *de;
        while ((de = readdir(d)) != NULL) {
            if (de->d_name[0] == '.') continue;
            if (sess->spindump_count == sess->spindump_cap) {
                size_t ncap = sess->spindump_cap ? sess->spindump_cap * 2 : 8;
                apptrace_spindump_t *ns =
                    (apptrace_spindump_t *)realloc(sess->spindumps, ncap * sizeof(*ns));
                if (!ns) break;
                sess->spindumps = ns;
                sess->spindump_cap = ncap;
            }
            apptrace_spindump_t *sp = &sess->spindumps[sess->spindump_count++];
            memset(sp, 0, sizeof(*sp));
            snprintf(sp->filename, sizeof(sp->filename), "%s", de->d_name);
            snprintf(sp->rel_path, sizeof(sp->rel_path), "spindumps/%s", de->d_name);
            snprintf(sp->tool, sizeof(sp->tool), "spindump");
            char sfull[APPTRACE_PATH_MAX];
            snprintf(sfull, sizeof(sfull), "%s/%s", sdir, de->d_name);
            sp->main_thread_idle = apptrace_spindump_main_thread_idle(sfull);
        }
        closedir(d);
    }
}

int apptrace_cmd_summary(const char *report_dir, bool reanalyze) {
    if (!report_dir || !*report_dir) {
        fprintf(stderr, "apptrace summary: missing report directory\n");
        return 2;
    }
    struct stat st;
    if (stat(report_dir, &st) != 0 || !S_ISDIR(st.st_mode)) {
        fprintf(stderr, "apptrace summary: not a directory: %s\n", report_dir);
        return 1;
    }

    char spath[APPTRACE_PATH_MAX];
    char mpath[APPTRACE_PATH_MAX];
    snprintf(spath, sizeof(spath), "%s/summary.txt", report_dir);
    snprintf(mpath, sizeof(mpath), "%s/meta.json", report_dir);

    /* If meta.json shows finished == true and summary.txt exists, print it directly */
    size_t mlen = 0;
    char *meta = apptrace_read_file_all(mpath, 2 * 1024 * 1024, &mlen);
    bool meta_finished = false;
    if (meta) {
        (void)apptrace_json_get_bool(meta, "finished", &meta_finished);
    }
    if (!reanalyze && meta_finished && access(spath, R_OK) == 0) {
        size_t slen = 0;
        char *sum = apptrace_read_file_all(spath, 4 * 1024 * 1024, &slen);
        if (sum) {
            fwrite(sum, 1, slen, stdout);
            fflush(stdout);
            free(sum);
            free(meta);
            return 0;
        }
    }

    /* Otherwise reconstruct from meta.json + raw logs (e.g. after apptrace was killed mid-run) */
    apptrace_session_t sess;
    memset(&sess, 0, sizeof(sess));
    snprintf(sess.report_dir, sizeof(sess.report_dir), "%s", report_dir);
    sess.max_stream_bytes = APPTRACE_DEFAULT_MAX_STREAM_BYTES;

    if (meta) {
        char mode_s[32];
        if (apptrace_json_get_string(meta, "mode", mode_s, sizeof(mode_s)) &&
            strcmp(mode_s, "attach") == 0) {
            sess.mode = APPTRACE_MODE_ATTACH;
        }
        (void)apptrace_json_get_bool(meta, "deep", &sess.deep);
        int64_t v = 0;
        if (apptrace_json_get_int64(meta, "timeout_sec", &v)) sess.timeout_sec = (int)v;
        if (apptrace_json_get_int64(meta, "max_stream_bytes", &v) && v > 0)
            sess.max_stream_bytes = (uint64_t)v;
        (void)apptrace_json_get_bool(meta, "finished", &sess.finished);
        (void)apptrace_json_get_bool(meta, "interrupted", &sess.interrupted);
        (void)apptrace_json_get_bool(meta, "timed_out", &sess.timed_out);
        if (apptrace_json_get_int64(meta, "exec_errno", &v)) sess.exec_errno = (int)v;

        const char *sys_s = strstr(meta, "\"system\"");
        if (sys_s) {
            apptrace_json_get_string(sys_s, "product", sess.eden_product, sizeof(sess.eden_product));
            apptrace_json_get_string(sys_s, "version", sess.eden_version, sizeof(sess.eden_version));
            apptrace_json_get_string(sys_s, "build", sess.eden_build, sizeof(sess.eden_build));
            apptrace_json_get_string(sys_s, "commit", sess.eden_commit, sizeof(sess.eden_commit));
            apptrace_json_get_string(sys_s, "arch", sess.arch, sizeof(sess.arch));
            apptrace_json_get_string(sys_s, "uname", sess.os_uname, sizeof(sess.os_uname));
        }
        const char *app_s = strstr(meta, "\"app\"");
        if (app_s) {
            apptrace_json_get_string(app_s, "name", sess.app.name, sizeof(sess.app.name));
            apptrace_json_get_string(app_s, "path", sess.app.path, sizeof(sess.app.path));
            apptrace_json_get_string(app_s, "executable", sess.app.executable, sizeof(sess.app.executable));
            apptrace_json_get_string(app_s, "bundle_id", sess.app.bundle_id, sizeof(sess.app.bundle_id));
            apptrace_json_get_string(app_s, "short_version", sess.app.short_version, sizeof(sess.app.short_version));
            apptrace_json_get_string(app_s, "bundle_version", sess.app.bundle_version, sizeof(sess.app.bundle_version));
        }
        apptrace_json_get_string(meta, "cwd", sess.cwd, sizeof(sess.cwd));
        apptrace_json_get_string(meta, "start_time", sess.start_iso, sizeof(sess.start_iso));
        apptrace_json_get_int64(meta, "start_wall_ms", &sess.start_wall_ms);
        apptrace_json_get_string(meta, "end_time", sess.end_iso, sizeof(sess.end_iso));
        apptrace_json_get_int64(meta, "end_wall_ms", &sess.end_wall_ms);
        if (sess.end_wall_ms > sess.start_wall_ms && sess.start_wall_ms > 0) {
            sess.duration_sec = (double)(sess.end_wall_ms - sess.start_wall_ms) / 1000.0;
        }
        (void)apptrace_json_get_bool(meta, "stdout_truncated", &sess.stdout_truncated);
        (void)apptrace_json_get_bool(meta, "stderr_truncated", &sess.stderr_truncated);
        (void)apptrace_json_get_bool(meta, "syslog_truncated", &sess.syslog_truncated);
        (void)apptrace_json_get_bool(meta, "syslog_available", &sess.syslog_available);
        (void)apptrace_json_get_string(meta, "syslog_status", sess.syslog_status,
                                       sizeof(sess.syslog_status));
        if (apptrace_json_get_int64(meta, "ips_wait_ms", &v) && v >= 0) {
            sess.ips_wait_ms = (int)v;
        }
        free(meta);
    } else {
        apptrace_collect_system_info(&sess);
    }

    char p_out[APPTRACE_PATH_MAX], p_err[APPTRACE_PATH_MAX], p_sys[APPTRACE_PATH_MAX];
    snprintf(p_out, sizeof(p_out), "%s/stdout.log", report_dir);
    snprintf(p_err, sizeof(p_err), "%s/stderr.log", report_dir);
    snprintf(p_sys, sizeof(p_sys), "%s/syslog.ndjson", report_dir);
    count_file_lines_bytes(p_out, &sess.stdout_lines, &sess.stdout_bytes_written);
    count_file_lines_bytes(p_err, &sess.stderr_lines, &sess.stderr_bytes_written);
    count_file_lines_bytes(p_sys, &sess.syslog_lines, &sess.syslog_bytes_written);

    reload_processes_jsonl(&sess);
    reload_crashes_and_spindumps(&sess);

    int rc = apptrace_generate_report(&sess, true);
    apptrace_free_session(&sess);
    return rc;
}
