/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/*
 * proc_track.c -- Child process tracking, .ips crash capture, spindump,
 *                 and /usr/bin/log integration for apptrace.
 */
#include "apptrace.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#if defined(__has_include)
#if __has_include(<libproc.h>)
#include <libproc.h>
#elif __has_include(<apple/libproc.h>)
#include <apple/libproc.h>
#endif
#else
#include <libproc.h>
#endif
#include <limits.h>
#include <poll.h>
#include <pwd.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/event.h>
#include <sys/proc_info.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static int64_t stat_mtime_ns(const struct stat *st) {
#if defined(__APPLE__) || defined(__FreeBSD__)
    return (int64_t)st->st_mtimespec.tv_sec * 1000000000LL + (int64_t)st->st_mtimespec.tv_nsec;
#else
    return (int64_t)st->st_mtim.tv_sec * 1000000000LL + (int64_t)st->st_mtim.tv_nsec;
#endif
}

apptrace_proc_t *apptrace_proc_find(apptrace_session_t *sess, pid_t pid) {
    if (!sess || pid <= 0) return NULL;
    for (size_t i = 0; i < sess->proc_count; i++) {
        if (sess->procs[i].pid == pid) return &sess->procs[i];
    }
    return NULL;
}

bool apptrace_proc_is_tracked(const apptrace_session_t *sess, pid_t pid) {
    if (!sess || pid <= 0) return false;
    for (size_t i = 0; i < sess->proc_count; i++) {
        if (sess->procs[i].pid == pid) return true;
    }
    return false;
}

bool apptrace_proc_get_info(pid_t pid, pid_t *out_ppid, char *out_path, size_t path_cap,
                            int64_t *out_start_ms) {
    if (out_ppid) *out_ppid = 0;
    if (out_path && path_cap > 0) out_path[0] = '\0';
    if (out_start_ms) *out_start_ms = 0;
    if (pid <= 0) return false;

    struct proc_bsdinfo bsd;
    memset(&bsd, 0, sizeof(bsd));
    int got = proc_pidinfo(pid, PROC_PIDTBSDINFO, 0, &bsd, (int)sizeof(bsd));
    if (got <= 0) return false;

    if (out_ppid) *out_ppid = (pid_t)bsd.pbi_ppid;
    if (out_start_ms && bsd.pbi_start_tvsec > 0) {
        *out_start_ms = (int64_t)bsd.pbi_start_tvsec * 1000LL +
                        (int64_t)(bsd.pbi_start_tvusec / 1000);
    }

    if (out_path && path_cap > 0) {
        char pbuf[PROC_PIDPATHINFO_MAXSIZE];
        memset(pbuf, 0, sizeof(pbuf));
        int plen = proc_pidpath(pid, pbuf, (uint32_t)sizeof(pbuf));
        if (plen > 0 && pbuf[0]) {
            snprintf(out_path, path_cap, "%s", pbuf);
        } else if (bsd.pbi_name[0]) {
            snprintf(out_path, path_cap, "%s", bsd.pbi_name);
        } else if (bsd.pbi_comm[0]) {
            snprintf(out_path, path_cap, "%s", bsd.pbi_comm);
        }
    }
    return true;
}

static void proc_log_write_start(FILE *fp, const apptrace_proc_t *p) {
    if (!fp || !p) return;
    fputs("{\"event\":\"start\",\"pid\":", fp);
    fprintf(fp, "%d,\"ppid\":%d,\"is_root\":%s,\"path\":", (int)p->pid, (int)p->ppid,
            p->is_root ? "true" : "false");
    apptrace_json_escape_fp(fp, p->path);
    fputs(",\"start_time\":", fp);
    apptrace_json_escape_fp(fp, p->start_iso);
    fprintf(fp, ",\"start_wall_ms\":%lld}\n", (long long)p->start_wall_ms);
    fflush(fp);
}

static void proc_log_write_exit(FILE *fp, const apptrace_proc_t *p) {
    if (!fp || !p) return;
    fputs("{\"event\":\"exit\",\"pid\":", fp);
    fprintf(fp, "%d,\"ppid\":%d,\"is_root\":%s,\"path\":", (int)p->pid, (int)p->ppid,
            p->is_root ? "true" : "false");
    apptrace_json_escape_fp(fp, p->path);
    fputs(",\"end_time\":", fp);
    apptrace_json_escape_fp(fp, p->end_iso);
    fprintf(fp, ",\"end_wall_ms\":%lld,\"has_exit_status\":%s,\"exit_code\":%d,\"exit_signal\":%d",
            (long long)p->end_wall_ms, p->has_exit_status ? "true" : "false", p->exit_code,
            p->exit_signal);
    if (p->exit_signal > 0) {
        fputs(",\"signal_name\":", fp);
        apptrace_json_escape_fp(fp, apptrace_signal_name(p->exit_signal));
    }
    fputs("}\n", fp);
    fflush(fp);
}

static void proc_register_kqueue(apptrace_proc_t *p, int kq_fd) {
    if (!p || kq_fd < 0 || p->kq_registered || !p->alive) return;
    struct kevent ev;
    EV_SET(&ev, (uintptr_t)p->pid, EVFILT_PROC, EV_ADD | EV_ENABLE,
           NOTE_EXIT | NOTE_EXITSTATUS | NOTE_FORK | NOTE_EXEC, 0, NULL);
    if (kevent(kq_fd, &ev, 1, NULL, 0, NULL) == 0) {
        p->kq_registered = true;
    } else {
        /* Fallback without NOTE_EXITSTATUS if kernel rejects that flag */
        EV_SET(&ev, (uintptr_t)p->pid, EVFILT_PROC, EV_ADD | EV_ENABLE,
               NOTE_EXIT | NOTE_FORK | NOTE_EXEC, 0, NULL);
        if (kevent(kq_fd, &ev, 1, NULL, 0, NULL) == 0) {
            p->kq_registered = true;
        }
    }
}

apptrace_proc_t *apptrace_proc_add(apptrace_session_t *sess, pid_t pid, pid_t ppid,
                                   const char *path_hint, int64_t start_wall_ms,
                                   bool is_root, int kq_fd, FILE *proc_log_fp) {
    if (!sess || pid <= 0) return NULL;
    apptrace_proc_t *existing = apptrace_proc_find(sess, pid);
    if (existing) {
        if (path_hint && *path_hint && (!existing->path[0] || !strchr(existing->path, '/'))) {
            snprintf(existing->path, sizeof(existing->path), "%s", path_hint);
        }
        proc_register_kqueue(existing, kq_fd);
        return existing;
    }

    if (sess->proc_count == sess->proc_cap) {
        size_t ncap = sess->proc_cap ? sess->proc_cap * 2 : 16;
        apptrace_proc_t *np = (apptrace_proc_t *)realloc(sess->procs, ncap * sizeof(*np));
        if (!np) return NULL;
        sess->procs = np;
        sess->proc_cap = ncap;
    }

    apptrace_proc_t *p = &sess->procs[sess->proc_count++];
    memset(p, 0, sizeof(*p));
    p->pid = pid;
    p->ppid = ppid;
    p->is_root = is_root;
    p->alive = true;
    p->exited = false;
    p->exit_code = -1;
    p->exit_signal = 0;

    pid_t q_ppid = 0;
    char q_path[APPTRACE_PATH_MAX];
    int64_t q_start = 0;
    if (apptrace_proc_get_info(pid, &q_ppid, q_path, sizeof(q_path), &q_start)) {
        if (p->ppid <= 0 && q_ppid > 0) p->ppid = q_ppid;
        if (q_path[0]) snprintf(p->path, sizeof(p->path), "%s", q_path);
        if (start_wall_ms <= 0 && q_start > 0) start_wall_ms = q_start;
    }
    if (!p->path[0] && path_hint && *path_hint) {
        snprintf(p->path, sizeof(p->path), "%s", path_hint);
    }
    if (start_wall_ms <= 0) start_wall_ms = apptrace_now_wall_ms();
    p->start_wall_ms = start_wall_ms;
    apptrace_format_iso_utc(p->start_wall_ms, p->start_iso, sizeof(p->start_iso));

    proc_register_kqueue(p, kq_fd);
    proc_log_write_start(proc_log_fp, p);
    return p;
}

void apptrace_proc_mark_exit(apptrace_session_t *sess, pid_t pid, int wait_status,
                             bool has_status, FILE *proc_log_fp) {
    apptrace_proc_t *p = apptrace_proc_find(sess, pid);
    if (!p) return;
    if (p->exited) {
        /* Upgrade unknown status if waitpid/kqueue later provides exact status */
        if (!p->has_exit_status && has_status) {
            p->has_exit_status = true;
            if (WIFEXITED(wait_status)) {
                p->exit_code = WEXITSTATUS(wait_status);
                p->exit_signal = 0;
            } else if (WIFSIGNALED(wait_status)) {
                p->exit_code = -1;
                p->exit_signal = WTERMSIG(wait_status);
            }
            proc_log_write_exit(proc_log_fp, p);
        }
        return;
    }

    p->alive = false;
    p->exited = true;
    p->end_wall_ms = apptrace_now_wall_ms();
    apptrace_format_iso_utc(p->end_wall_ms, p->end_iso, sizeof(p->end_iso));
    p->has_exit_status = has_status;
    if (has_status) {
        if (WIFEXITED(wait_status)) {
            p->exit_code = WEXITSTATUS(wait_status);
            p->exit_signal = 0;
        } else if (WIFSIGNALED(wait_status)) {
            p->exit_code = -1;
            p->exit_signal = WTERMSIG(wait_status);
        }
    }
    proc_log_write_exit(proc_log_fp, p);
}

void apptrace_proc_drain_kqueue(apptrace_session_t *sess, int kq_fd, FILE *proc_log_fp) {
    if (!sess || kq_fd < 0) return;
    struct kevent evs[32];
    struct timespec zero = { 0, 0 };
    for (;;) {
        int n = kevent(kq_fd, NULL, 0, evs, 32, &zero);
        if (n <= 0) break;
        bool need_scan = false;
        for (int i = 0; i < n; i++) {
            if (evs[i].filter != EVFILT_PROC) continue;
            pid_t pid = (pid_t)evs[i].ident;
            uint32_t ff = evs[i].fflags;
            if (ff & NOTE_FORK) {
                need_scan = true;
            }
            if (ff & NOTE_EXEC) {
                apptrace_proc_t *p = apptrace_proc_find(sess, pid);
                if (p) {
                    char new_path[APPTRACE_PATH_MAX];
                    if (apptrace_proc_get_info(pid, NULL, new_path, sizeof(new_path), NULL) &&
                        new_path[0]) {
                        snprintf(p->path, sizeof(p->path), "%s", new_path);
                    }
                }
            }
            if (ff & NOTE_EXIT) {
                apptrace_proc_t *p = apptrace_proc_find(sess, pid);
                if (p && !p->exited) {
                    bool has_st = (ff & NOTE_EXITSTATUS) != 0;
                    int st = has_st ? (int)evs[i].data : 0;
                    /* For direct root child in run mode, main loop waitpid() is the sole reaper. */
                    if (p->is_root && sess->mode == APPTRACE_MODE_RUN) {
                        continue;
                    } else {
                        apptrace_proc_mark_exit(sess, pid, st, has_st, proc_log_fp);
                    }
                }
            }
        }
        if (need_scan) {
            apptrace_proc_scan_tree(sess, kq_fd, proc_log_fp);
        }
    }
}

void apptrace_proc_scan_tree(apptrace_session_t *sess, int kq_fd, FILE *proc_log_fp) {
    if (!sess) return;
    pid_t children[512];
    /* Note: sess->proc_count may grow during iteration to pick up grandchildren. */
    for (size_t i = 0; i < sess->proc_count; i++) {
        pid_t parent_pid = sess->procs[i].pid;
        if (!sess->procs[i].alive) continue;

        /* Refresh path if process exec'd or started with short name */
        char cur_path[APPTRACE_PATH_MAX];
        if (apptrace_proc_get_info(parent_pid, NULL, cur_path, sizeof(cur_path), NULL) &&
            cur_path[0] && strcmp(cur_path, sess->procs[i].path) != 0) {
            snprintf(sess->procs[i].path, sizeof(sess->procs[i].path), "%s", cur_path);
        }

        int n = proc_listchildpids(parent_pid, children, (int)sizeof(children));
        if (n > 0) {
            if (n > (int)(sizeof(children) / sizeof(children[0]))) {
                n = (int)(sizeof(children) / sizeof(children[0]));
            }
            for (int c = 0; c < n; c++) {
                pid_t cpid = children[c];
                if (cpid <= 0 || cpid == getpid()) continue;
                if (!apptrace_proc_is_tracked(sess, cpid)) {
                    apptrace_proc_add(sess, cpid, parent_pid, NULL, 0, false, kq_fd, proc_log_fp);
                }
            }
        }
    }

    /* Drain kqueue before declaring any process dead so we capture NOTE_EXITSTATUS */
    apptrace_proc_drain_kqueue(sess, kq_fd, proc_log_fp);

    for (size_t i = 0; i < sess->proc_count; i++) {
        apptrace_proc_t *p = &sess->procs[i];
        if (!p->alive) continue;
        if (p->is_root && sess->mode == APPTRACE_MODE_RUN) continue;
        if (kill(p->pid, 0) != 0 && errno == ESRCH) {
            apptrace_proc_mark_exit(sess, p->pid, 0, false, proc_log_fp);
        }
    }
}

bool apptrace_proc_any_alive(const apptrace_session_t *sess) {
    if (!sess) return false;
    for (size_t i = 0; i < sess->proc_count; i++) {
        if (sess->procs[i].alive) return true;
    }
    return false;
}

void apptrace_proc_signal_all(const apptrace_session_t *sess, int sig) {
    if (!sess) return;
    /* Signal children first, then root */
    for (size_t i = sess->proc_count; i > 0; i--) {
        const apptrace_proc_t *p = &sess->procs[i - 1];
        if (p->alive && p->pid > 1) {
            (void)kill(p->pid, sig);
        }
    }
}

/* ---- DiagnosticReports (.ips) snapshot & delta collection ---- */

static size_t collect_diag_dirs(const apptrace_session_t *sess, char dirs[][APPTRACE_PATH_MAX],
                                size_t max_dirs) {
    size_t count = 0;
    const char *candidates[6];
    char user_home_dir[APPTRACE_PATH_MAX];
    char pw_home_dir[APPTRACE_PATH_MAX];
    char target_home_dir[APPTRACE_PATH_MAX];
    size_t nc = 0;

    const char *override_dir = getenv("APPTRACE_DIAG_DIR");
    if (override_dir && *override_dir) {
        char resolved[PATH_MAX];
        const char *use = override_dir;
        if (realpath(override_dir, resolved)) use = resolved;
        if (count < max_dirs) {
            snprintf(dirs[count++], APPTRACE_PATH_MAX, "%s", use);
        }
        return count;
    }
    candidates[nc++] = "/Library/Logs/DiagnosticReports";
    const char *home = getenv("HOME");
    if (home && *home) {
        snprintf(user_home_dir, sizeof(user_home_dir), "%s/Library/Logs/DiagnosticReports", home);
        candidates[nc++] = user_home_dir;
    }
    struct passwd *pw = getpwuid(getuid());
    if (pw && pw->pw_dir && *pw->pw_dir) {
        snprintf(pw_home_dir, sizeof(pw_home_dir), "%s/Library/Logs/DiagnosticReports", pw->pw_dir);
        candidates[nc++] = pw_home_dir;
    }
    if (sess && sess->proc_count > 0) {
        struct proc_bsdinfo bsd;
        memset(&bsd, 0, sizeof(bsd));
        if (proc_pidinfo(sess->procs[0].pid, PROC_PIDTBSDINFO, 0, &bsd, (int)sizeof(bsd)) > 0) {
            struct passwd *tpw = getpwuid(bsd.pbi_uid);
            if (tpw && tpw->pw_dir && *tpw->pw_dir) {
                snprintf(target_home_dir, sizeof(target_home_dir),
                         "%s/Library/Logs/DiagnosticReports", tpw->pw_dir);
                candidates[nc++] = target_home_dir;
            }
        }
    }

    for (size_t i = 0; i < nc && count < max_dirs; i++) {
        char resolved[PATH_MAX];
        const char *use = candidates[i];
        if (realpath(candidates[i], resolved)) use = resolved;
        bool dup = false;
        for (size_t j = 0; j < count; j++) {
            if (strcmp(dirs[j], use) == 0) {
                dup = true;
                break;
            }
        }
        if (!dup) {
            snprintf(dirs[count++], APPTRACE_PATH_MAX, "%s", use);
        }
    }
    return count;
}

static bool has_ips_suffix(const char *name) {
    size_t len = strlen(name);
    if (len >= 4 && strcmp(name + len - 4, ".ips") == 0) return true;
    if (len >= 6 && strcmp(name + len - 6, ".crash") == 0) return true;
    return false;
}

void apptrace_ips_snapshot_init(apptrace_ips_snapshot_t *snap) {
    memset(snap, 0, sizeof(*snap));
}

void apptrace_ips_snapshot_free(apptrace_ips_snapshot_t *snap) {
    if (!snap) return;
    for (size_t i = 0; i < snap->count; i++) free(snap->paths[i]);
    free(snap->paths);
    free(snap->mtimes_ns);
    memset(snap, 0, sizeof(*snap));
}

static void ips_snapshot_add(apptrace_ips_snapshot_t *snap, const char *path, int64_t mtime_ns) {
    if (snap->count == snap->cap) {
        size_t ncap = snap->cap ? snap->cap * 2 : 32;
        char **np = (char **)realloc(snap->paths, ncap * sizeof(*np));
        int64_t *nm = (int64_t *)realloc(snap->mtimes_ns, ncap * sizeof(*nm));
        if (!np || !nm) {
            if (np) snap->paths = np;
            if (nm) snap->mtimes_ns = nm;
            return;
        }
        snap->paths = np;
        snap->mtimes_ns = nm;
        snap->cap = ncap;
    }
    snap->paths[snap->count] = strdup(path);
    snap->mtimes_ns[snap->count] = mtime_ns;
    snap->count++;
}

static bool ips_snapshot_has(const apptrace_ips_snapshot_t *snap, const char *path,
                             int64_t mtime_ns) {
    if (!snap) return false;
    for (size_t i = 0; i < snap->count; i++) {
        if (strcmp(snap->paths[i], path) == 0 && snap->mtimes_ns[i] == mtime_ns) {
            return true;
        }
    }
    return false;
}

void apptrace_ips_snapshot_take(apptrace_ips_snapshot_t *snap) {
    if (!snap) return;
    char dirs[6][APPTRACE_PATH_MAX];
    size_t ndirs = collect_diag_dirs(NULL, dirs, 6);
    for (size_t d = 0; d < ndirs; d++) {
        DIR *dir = opendir(dirs[d]);
        if (!dir) continue;
        struct dirent *de;
        while ((de = readdir(dir)) != NULL) {
            if (de->d_name[0] == '.') continue;
            if (!has_ips_suffix(de->d_name)) continue;
            char full[APPTRACE_PATH_MAX];
            snprintf(full, sizeof(full), "%s/%s", dirs[d], de->d_name);
            struct stat st;
            if (stat(full, &st) == 0 && S_ISREG(st.st_mode)) {
                ips_snapshot_add(snap, full, stat_mtime_ns(&st));
            }
        }
        closedir(dir);
    }
}

static const char *find_matching_delim(const char *start, char open_ch, char close_ch) {
    if (!start || *start != open_ch) return NULL;
    int depth = 0;
    bool in_str = false;
    for (const char *p = start; *p; p++) {
        if (in_str) {
            if (*p == '\\' && p[1]) {
                p++;
            } else if (*p == '"') {
                in_str = false;
            }
            continue;
        }
        if (*p == '"') {
            in_str = true;
        } else if (*p == open_ch) {
            depth++;
        } else if (*p == close_ch) {
            depth--;
            if (depth == 0) return p;
        }
    }
    return NULL;
}

void apptrace_free_crash(apptrace_crash_t *cr) {
    if (!cr) return;
    if (cr->frames) {
        for (size_t i = 0; i < cr->frame_count; i++) {
            free(cr->frames[i]);
        }
        free(cr->frames);
        cr->frames = NULL;
        cr->frame_count = 0;
    }
}

static void crash_add_frame(apptrace_crash_t *cr, const char *text) {
    if (!cr || !text || !*text) return;
    char **nf = (char **)realloc(cr->frames, (cr->frame_count + 1) * sizeof(char *));
    if (!nf) return;
    cr->frames = nf;
    cr->frames[cr->frame_count] = strdup(text);
    if (cr->frames[cr->frame_count]) {
        cr->frame_count++;
    }
}

void apptrace_parse_ips_details(const char *data, apptrace_crash_t *cr) {
    if (!data || !cr) return;
    cr->crashing_thread = -1;
    const char *body = strchr(data, '\n');
    if (body && body[1] == '{') {
        body++;
    } else {
        body = data;
    }

    int64_t pid_val = 0;
    if (apptrace_json_get_int64(body, "pid", &pid_val)) cr->pid = (pid_t)pid_val;
    int64_t ft_val = -1;
    if (apptrace_json_get_int64(body, "faultingThread", &ft_val) && ft_val >= 0) {
        cr->crashing_thread = (int)ft_val;
    }
    apptrace_json_get_string(body, "procName", cr->proc_name, sizeof(cr->proc_name));
    if (!cr->proc_name[0]) {
        apptrace_json_get_string(data, "app_name", cr->proc_name, sizeof(cr->proc_name));
    }
    apptrace_json_get_string(body, "captureTime", cr->capture_time, sizeof(cr->capture_time));

    const char *exc = strstr(body, "\"exception\"");
    if (exc) {
        apptrace_json_get_string(exc, "type", cr->exception_type, sizeof(cr->exception_type));
        apptrace_json_get_string(exc, "signal", cr->exception_signal, sizeof(cr->exception_signal));
        apptrace_json_get_string(exc, "subtype", cr->exception_subtype,
                                 sizeof(cr->exception_subtype));
    }
    const char *term = strstr(body, "\"termination\"");
    if (term) {
        apptrace_json_get_string(term, "indicator", cr->termination_indicator,
                                 sizeof(cr->termination_indicator));
    }
    const char *asi = strstr(body, "\"asi\"");
    if (asi) {
        /* Grab first quoted message string inside asi object */
        const char *lb = strchr(asi, '[');
        const char *rb = lb ? strchr(lb, ']') : NULL;
        if (lb && rb && rb > lb) {
            const char *q1 = strchr(lb, '"');
            if (q1 && q1 < rb) {
                q1++;
                size_t k = 0;
                while (*q1 && *q1 != '"' && q1 < rb && k + 1 < sizeof(cr->asi)) {
                    if (*q1 == '\\' && q1[1]) q1++;
                    cr->asi[k++] = *q1++;
                }
                cr->asi[k] = '\0';
            }
        }
    }

    /* Parse usedImages names for resolving imageIndex in stack frames */
    char **img_names = NULL;
    size_t img_count = 0;
    size_t img_cap = 0;
    const char *uimg = strstr(body, "\"usedImages\"");
    if (uimg) {
        const char *lb = strchr(uimg, '[');
        const char *rb = lb ? find_matching_delim(lb, '[', ']') : NULL;
        if (lb && rb) {
            const char *p = lb + 1;
            while (p < rb) {
                const char *ob = strchr(p, '{');
                if (!ob || ob >= rb) break;
                const char *cb = find_matching_delim(ob, '{', '}');
                if (!cb || cb > rb) break;
                size_t olen = (size_t)(cb - ob + 1);
                char *obj = (char *)malloc(olen + 1);
                if (obj) {
                    memcpy(obj, ob, olen);
                    obj[olen] = '\0';
                    char iname[256] = { 0 };
                    if (!apptrace_json_get_string(obj, "name", iname, sizeof(iname)) || !iname[0]) {
                        char ipath[APPTRACE_PATH_MAX] = { 0 };
                        if (apptrace_json_get_string(obj, "path", ipath, sizeof(ipath)) && ipath[0]) {
                            const char *base = strrchr(ipath, '/');
                            snprintf(iname, sizeof(iname), "%s", base ? base + 1 : ipath);
                        }
                    }
                    free(obj);
                    if (img_count == img_cap) {
                        size_t ncap = img_cap ? img_cap * 2 : 32;
                        char **ni = (char **)realloc(img_names, ncap * sizeof(char *));
                        if (ni) {
                            img_names = ni;
                            img_cap = ncap;
                        }
                    }
                    if (img_count < img_cap) {
                        img_names[img_count++] = strdup(iname[0] ? iname : "???");
                    }
                }
                p = cb + 1;
            }
        }
    }

    /* Find the crashing thread object inside "threads" and extract ALL frames */
    const char *threads_key = strstr(body, "\"threads\"");
    const char *chosen_thread = NULL;
    size_t chosen_len = 0;
    int chosen_idx = -1;
    if (threads_key) {
        const char *lb = strchr(threads_key, '[');
        const char *rb = lb ? find_matching_delim(lb, '[', ']') : NULL;
        if (lb && rb) {
            const char *p = lb + 1;
            int tidx = 0;
            while (p < rb) {
                const char *ob = strchr(p, '{');
                if (!ob || ob >= rb) break;
                const char *cb = find_matching_delim(ob, '{', '}');
                if (!cb || cb > rb) break;
                size_t olen = (size_t)(cb - ob + 1);
                bool is_trig = false;
                char *tobj = (char *)malloc(olen + 1);
                if (tobj) {
                    memcpy(tobj, ob, olen);
                    tobj[olen] = '\0';
                    (void)apptrace_json_get_bool(tobj, "triggered", &is_trig);
                    free(tobj);
                }
                if (is_trig) {
                    chosen_thread = ob;
                    chosen_len = olen;
                    chosen_idx = tidx;
                    break;
                }
                if (chosen_thread == NULL &&
                    (cr->crashing_thread < 0 || tidx == cr->crashing_thread)) {
                    chosen_thread = ob;
                    chosen_len = olen;
                    chosen_idx = tidx;
                }
                tidx++;
                p = cb + 1;
            }
        }
    }
    if (cr->crashing_thread < 0 && chosen_idx >= 0) {
        cr->crashing_thread = chosen_idx;
    }

    if (chosen_thread && chosen_len > 0) {
        char *tobj = (char *)malloc(chosen_len + 1);
        if (tobj) {
            memcpy(tobj, chosen_thread, chosen_len);
            tobj[chosen_len] = '\0';
            const char *fk = strstr(tobj, "\"frames\"");
            const char *flb = fk ? strchr(fk, '[') : NULL;
            const char *frb = flb ? find_matching_delim(flb, '[', ']') : NULL;
            if (flb && frb) {
                const char *p = flb + 1;
                while (p < frb) {
                    const char *ob = strchr(p, '{');
                    if (!ob || ob >= frb) break;
                    const char *cb = find_matching_delim(ob, '{', '}');
                    if (!cb || cb > frb) break;
                    size_t flen = (size_t)(cb - ob + 1);
                    char *fobj = (char *)malloc(flen + 1);
                    if (fobj) {
                        memcpy(fobj, ob, flen);
                        fobj[flen] = '\0';
                        char sym[384] = { 0 };
                        int64_t sym_loc = 0;
                        bool has_sym_loc = apptrace_json_get_int64(fobj, "symbolLocation", &sym_loc);
                        bool has_sym = apptrace_json_get_string(fobj, "symbol", sym, sizeof(sym)) && sym[0];
                        int64_t img_idx = -1;
                        bool has_img_idx = apptrace_json_get_int64(fobj, "imageIndex", &img_idx);
                        int64_t img_off = 0;
                        bool has_img_off = apptrace_json_get_int64(fobj, "imageOffset", &img_off);
                        const char *iname = NULL;
                        if (has_img_idx && img_idx >= 0 && (size_t)img_idx < img_count) {
                            iname = img_names[img_idx];
                        }
                        char linebuf[512];
                        linebuf[0] = '\0';
                        if (has_sym) {
                            if (iname && has_sym_loc) {
                                snprintf(linebuf, sizeof(linebuf), "%s %s + %lld",
                                         iname, sym, (long long)sym_loc);
                            } else if (has_sym_loc) {
                                snprintf(linebuf, sizeof(linebuf), "%s + %lld",
                                         sym, (long long)sym_loc);
                            } else if (iname) {
                                snprintf(linebuf, sizeof(linebuf), "%s %s", iname, sym);
                            } else {
                                snprintf(linebuf, sizeof(linebuf), "%s", sym);
                            }
                        } else if (iname && has_img_off) {
                            snprintf(linebuf, sizeof(linebuf), "%s + %lld",
                                     iname, (long long)img_off);
                        } else if (has_img_off) {
                            snprintf(linebuf, sizeof(linebuf), "??? + %lld",
                                     (long long)img_off);
                        }
                        if (linebuf[0]) {
                            crash_add_frame(cr, linebuf);
                        }
                        free(fobj);
                    }
                    p = cb + 1;
                }
            }
            free(tobj);
        }
    }

    if (cr->frame_count > 0 && !cr->top_frame[0]) {
        snprintf(cr->top_frame, sizeof(cr->top_frame), "%s", cr->frames[0]);
    }

    for (size_t i = 0; i < img_count; i++) free(img_names[i]);
    free(img_names);
}

static bool ips_matches_session(const apptrace_session_t *sess, const char *data,
                                const apptrace_crash_t *cr) {
    if (!sess) return false;
    if (cr->pid > 0 && apptrace_proc_is_tracked(sess, cr->pid)) return true;

    const char *body = strchr(data, '\n');
    body = (body && body[1] == '{') ? (body + 1) : data;
    int64_t ppid_val = 0;
    if (apptrace_json_get_int64(body, "parentPid", &ppid_val) && ppid_val > 0 &&
        apptrace_proc_is_tracked(sess, (pid_t)ppid_val)) {
        return true;
    }

    /* If ReportCrash recorded pid=0 (rare), match exact tracked executable path */
    if (cr->pid == 0) {
        char proc_path[APPTRACE_PATH_MAX];
        if (apptrace_json_get_string(body, "procPath", proc_path, sizeof(proc_path)) &&
            proc_path[0]) {
            for (size_t i = 0; i < sess->proc_count; i++) {
                if (sess->procs[i].path[0] && strcmp(sess->procs[i].path, proc_path) == 0) {
                    return true;
                }
            }
        }
    }
    return false;
}

static bool session_has_crash_file(const apptrace_session_t *sess, const char *filename) {
    for (size_t i = 0; i < sess->crash_count; i++) {
        if (strcmp(sess->crashes[i].filename, filename) == 0) return true;
    }
    return false;
}

bool apptrace_signal_expects_ips(int sig) {
    switch (sig) {
    case SIGILL:
    case SIGTRAP:
    case SIGABRT:
#ifdef SIGEMT
    case SIGEMT:
#endif
    case SIGFPE:
    case SIGBUS:
    case SIGSEGV:
    case SIGSYS:
        return true;
    default:
        return false;
    }
}

size_t apptrace_ips_collect_new(apptrace_session_t *sess, const apptrace_ips_snapshot_t *before) {
    if (!sess) return 0;
    char dirs[6][APPTRACE_PATH_MAX];
    size_t ndirs = collect_diag_dirs(sess, dirs, 6);
    size_t added = 0;

    char crash_dir[APPTRACE_PATH_MAX];
    snprintf(crash_dir, sizeof(crash_dir), "%s/crashes", sess->report_dir);

    for (size_t d = 0; d < ndirs; d++) {
        DIR *dir = opendir(dirs[d]);
        if (!dir) continue;
        struct dirent *de;
        while ((de = readdir(dir)) != NULL) {
            if (de->d_name[0] == '.') continue;
            if (!has_ips_suffix(de->d_name)) continue;
            if (session_has_crash_file(sess, de->d_name)) continue;

            char full[APPTRACE_PATH_MAX];
            snprintf(full, sizeof(full), "%s/%s", dirs[d], de->d_name);
            struct stat st;
            if (stat(full, &st) != 0 || !S_ISREG(st.st_mode)) continue;
            int64_t mtime_ns = stat_mtime_ns(&st);
            if (ips_snapshot_has(before, full, mtime_ns)) continue;
            /* Also reject files clearly older than this run (allow 2s clock granularity) */
            if (sess->start_wall_ms > 0 &&
                (mtime_ns / 1000000LL) < (sess->start_wall_ms - 2000LL)) {
                continue;
            }

            size_t len = 0;
            char *data = apptrace_read_file_all(full, 8 * 1024 * 1024, &len);
            if (!data || len == 0) {
                free(data);
                continue;
            }

            apptrace_crash_t cr;
            memset(&cr, 0, sizeof(cr));
            snprintf(cr.filename, sizeof(cr.filename), "%s", de->d_name);
            snprintf(cr.rel_path, sizeof(cr.rel_path), "crashes/%s", de->d_name);
            apptrace_parse_ips_details(data, &cr);

            if (!ips_matches_session(sess, data, &cr)) {
                apptrace_free_crash(&cr);
                free(data);
                continue;
            }

            (void)apptrace_mkdir_p(crash_dir, 0755);
            char dest[APPTRACE_PATH_MAX];
            snprintf(dest, sizeof(dest), "%s/%s", crash_dir, de->d_name);
            if (apptrace_write_file_atomic(dest, data, len) == 0) {
                if (sess->crash_count == sess->crash_cap) {
                    size_t ncap = sess->crash_cap ? sess->crash_cap * 2 : 8;
                    apptrace_crash_t *nc =
                        (apptrace_crash_t *)realloc(sess->crashes, ncap * sizeof(*nc));
                    if (nc) {
                        sess->crashes = nc;
                        sess->crash_cap = ncap;
                    }
                }
                if (sess->crash_count < sess->crash_cap) {
                    sess->crashes[sess->crash_count++] = cr;
                    added++;
                } else {
                    apptrace_free_crash(&cr);
                }
            } else {
                apptrace_free_crash(&cr);
            }
            free(data);
        }
        closedir(dir);
    }
    return added;
}

/* ---- Spindump capture (/usr/bin/spindump, fallback /usr/bin/sample on macOS) ---- */

static int run_helper_with_timeout(const char *path, char *const argv[], int timeout_sec) {
    pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        int devnull = open("/dev/null", O_RDWR);
        if (devnull >= 0) {
            dup2(devnull, STDIN_FILENO);
            dup2(devnull, STDOUT_FILENO);
            dup2(devnull, STDERR_FILENO);
            if (devnull > 2) close(devnull);
        }
        execv(path, argv);
        _exit(127);
    }
    int64_t deadline = apptrace_now_mono_ms() + (int64_t)timeout_sec * 1000LL;
    int status = 0;
    for (;;) {
        pid_t r = waitpid(pid, &status, WNOHANG);
        if (r == pid) {
            return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
        }
        if (r < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (apptrace_now_mono_ms() >= deadline) {
            (void)kill(pid, SIGKILL);
            (void)waitpid(pid, &status, 0);
            return -1;
        }
        struct timespec ts = { 0, 50 * 1000 * 1000L };
        nanosleep(&ts, NULL);
    }
}

static void extract_spindump_top_frame(const char *path, char *out, size_t cap) {
    out[0] = '\0';
    FILE *fp = fopen(path, "r");
    if (!fp) return;
    char line[1024];
    bool seen_frame = false;
    size_t best_indent = 0;
    while (fgets(line, sizeof(line), fp)) {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        size_t len = strlen(p);
        while (len > 0 && (p[len - 1] == '\n' || p[len - 1] == '\r')) p[--len] = '\0';

        if (len == 0) {
            if (seen_frame) break;
            continue;
        }
        if (strncmp(p, "Binary Images:", 14) == 0) break;
        if (strncmp(p, "Thread ", 7) == 0 || strstr(p, "Thread_") != NULL) {
            if (seen_frame) break;
            continue;
        }
        if (p == line) continue;
        if (strncmp(p, "Process:", 8) == 0 || strncmp(p, "Call graph:", 11) == 0) {
            continue;
        }
        /* Match sample/spindump stack frame: has "(in " or " + " or "[0x" */
        if (strstr(p, " + ") || strstr(p, "(in ") || strstr(p, "[0x")) {
            size_t indent = (size_t)(p - line);
            /* Count tree prefix characters (+, !, :, |, spaces) for /usr/bin/sample too */
            const char *q = p;
            while (*q == '+' || *q == '!' || *q == ':' || *q == '|' || *q == ' ') {
                indent++;
                q++;
            }
            if (!seen_frame || indent >= best_indent) {
                best_indent = indent;
                snprintf(out, cap, "%s", p);
                seen_frame = true;
            }
        }
    }
    fclose(fp);
}

static void extract_spindump_func_name(const char *line, size_t *out_indent,
                                       uint64_t *out_samples,
                                       char *out_name, size_t out_sz) {
    size_t indent = 0;
    const char *q = line;
    while (*q == ' ' || *q == '\t' || *q == '+' || *q == '!' || *q == ':' || *q == '|') {
        indent += (*q == '\t') ? 4 : 1;
        q++;
    }
    *out_indent = indent;
    if (out_samples) *out_samples = 0;

    /* Parse optional leading sample count (digits followed by whitespace). */
    const char *s = q;
    if (*s >= '0' && *s <= '9') {
        uint64_t cnt = 0;
        while (*s >= '0' && *s <= '9') {
            cnt = cnt * 10 + (uint64_t)(*s - '0');
            s++;
        }
        if (*s == ' ' || *s == '\t') {
            if (out_samples) *out_samples = cnt;
            while (*s == ' ' || *s == '\t') s++;
        } else {
            s = q;
        }
    }

    const char *end = s + strlen(s);
    const char *p_in = strstr(s, " (in ");
    const char *p_plus = strstr(s, " + ");
    const char *p_addr = strstr(s, " [0x");
    if (p_in && p_in < end) end = p_in;
    if (p_plus && p_plus < end) end = p_plus;
    if (p_addr && p_addr < end) end = p_addr;
    while (end > s && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r' || end[-1] == '\n')) {
        end--;
    }

    size_t n = (size_t)(end - s);
    if (n >= out_sz) n = out_sz - 1;
    memcpy(out_name, s, n);
    out_name[n] = '\0';
}

static bool is_mach_msg_func(const char *fn) {
    return strcmp(fn, "mach_msg_trap") == 0 ||
           strcmp(fn, "mach_msg2_trap") == 0 ||
           strcmp(fn, "mach_msg") == 0 ||
           strcmp(fn, "mach_msg2") == 0 ||
           strcmp(fn, "mach_msg2_internal") == 0 ||
           strcmp(fn, "mach_msg_overwrite") == 0 ||
           strcmp(fn, "mach_msg_overwrite_trap") == 0;
}

static bool is_runloop_mach_wait_func(const char *fn) {
    return strcmp(fn, "__CFRunLoopServiceMachPort") == 0 ||
           strcmp(fn, "__CFRunLoopRun") == 0 ||
           strcmp(fn, "CFRunLoopRunSpecific") == 0 ||
           strcmp(fn, "ReceiveNextEventCommon") == 0;
}

static bool is_poll_select_kevent_func(const char *fn) {
    return strcmp(fn, "kevent") == 0 ||
           strcmp(fn, "kevent64") == 0 ||
           strcmp(fn, "kevent_qos") == 0 ||
           strcmp(fn, "poll") == 0 ||
           strcmp(fn, "poll$NOCANCEL") == 0 ||
           strcmp(fn, "poll$UNIX2003") == 0 ||
           strcmp(fn, "select") == 0 ||
           strcmp(fn, "select$NOCANCEL") == 0 ||
           strcmp(fn, "select$UNIX2003") == 0 ||
           strcmp(fn, "__select") == 0 ||
           strcmp(fn, "__select_nocancel") == 0 ||
           strcmp(fn, "pselect") == 0 ||
           strcmp(fn, "pselect$NOCANCEL") == 0 ||
           strcmp(fn, "__pselect") == 0 ||
           strcmp(fn, "__pselect_nocancel") == 0;
}

static bool is_event_loop_wait_func(const char *fn) {
    return is_runloop_mach_wait_func(fn) ||
           strcmp(fn, "CFRunLoopRun") == 0 ||
           strcmp(fn, "CFRunLoopRunInMode") == 0 ||
           strcmp(fn, "-[NSRunLoop runMode:beforeDate:]") == 0 ||
           strcmp(fn, "-[NSApplication nextEventMatchingMask:untilDate:inMode:dequeue:]") == 0 ||
           strcmp(fn, "RunCurrentEventLoopInMode") == 0 ||
           strcmp(fn, "uv__io_poll") == 0 ||
           strcmp(fn, "g_poll") == 0 ||
           strcmp(fn, "g_main_context_poll") == 0 ||
           strcmp(fn, "wl_display_dispatch") == 0;
}

typedef struct {
    size_t indent;
    uint64_t samples;
    bool has_children;
    char func[256];
} spin_frame_t;

static bool spin_stack_is_idle(const spin_frame_t *st, size_t depth) {
    if (!st || depth == 0) return false;
    const char *leaf = st[depth - 1].func;

    if (strcmp(leaf, "__CFRunLoopServiceMachPort") == 0) {
        return true;
    }
    if (is_mach_msg_func(leaf)) {
        size_t idx = depth - 1;
        while (idx > 0 && is_mach_msg_func(st[idx].func)) {
            idx--;
        }
        if (is_mach_msg_func(st[idx].func)) return false;
        return is_runloop_mach_wait_func(st[idx].func);
    }
    if (is_poll_select_kevent_func(leaf)) {
        size_t idx = depth - 1;
        while (idx > 0 && is_poll_select_kevent_func(st[idx].func)) {
            idx--;
        }
        if (is_poll_select_kevent_func(st[idx].func)) return false;
        return is_event_loop_wait_func(st[idx].func);
    }
    return false;
}

bool apptrace_spindump_main_thread_idle(const char *path) {
    if (!path || !*path) return false;
    FILE *fp = fopen(path, "r");
    if (!fp) return false;

    spin_frame_t stack[128];
    size_t depth = 0;
    bool seen_frame = false;
    uint64_t total_samples = 0;
    uint64_t idle_samples = 0;

    char line[1024];
    while (fgets(line, sizeof(line), fp)) {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        size_t len = strlen(p);
        while (len > 0 && (p[len - 1] == '\n' || p[len - 1] == '\r')) p[--len] = '\0';

        if (len == 0) {
            if (seen_frame) break;
            continue;
        }
        if (strncmp(p, "Binary Images:", 14) == 0) break;
        if (strncmp(p, "Thread ", 7) == 0 || strstr(p, "Thread_") != NULL) {
            if (seen_frame) break;
            continue;
        }
        if (p == line) continue;
        if (strncmp(p, "Process:", 8) == 0 || strncmp(p, "Call graph:", 11) == 0) {
            continue;
        }
        if (strstr(p, " + ") || strstr(p, "(in ") || strstr(p, "[0x")) {
            size_t indent = 0;
            uint64_t samples = 0;
            char func[256];
            extract_spindump_func_name(line, &indent, &samples, func, sizeof(func));
            if (!func[0]) continue;

            while (depth > 0 && stack[depth - 1].indent >= indent) {
                if (!stack[depth - 1].has_children) {
                    uint64_t w = stack[depth - 1].samples > 0 ? stack[depth - 1].samples : 1;
                    total_samples += w;
                    if (spin_stack_is_idle(stack, depth)) {
                        idle_samples += w;
                    }
                }
                depth--;
            }
            if (depth > 0) {
                stack[depth - 1].has_children = true;
            }
            if (depth < 128) {
                stack[depth].indent = indent;
                stack[depth].samples = samples;
                stack[depth].has_children = false;
                snprintf(stack[depth].func, sizeof(stack[depth].func), "%s", func);
                depth++;
                seen_frame = true;
            }
        }
    }
    fclose(fp);

    while (depth > 0) {
        if (!stack[depth - 1].has_children) {
            uint64_t w = stack[depth - 1].samples > 0 ? stack[depth - 1].samples : 1;
            total_samples += w;
            if (spin_stack_is_idle(stack, depth)) {
                idle_samples += w;
            }
        }
        depth--;
    }

    if (!seen_frame || total_samples == 0) return false;
    return idle_samples * 2 > total_samples;
}

bool apptrace_run_spindump(apptrace_session_t *sess, pid_t pid, const char *reason) {
    if (!sess || pid <= 0) return false;
    if (kill(pid, 0) != 0) return false;

    char spin_dir[APPTRACE_PATH_MAX];
    snprintf(spin_dir, sizeof(spin_dir), "%s/spindumps", sess->report_dir);
    if (apptrace_mkdir_p(spin_dir, 0755) != 0) return false;

    size_t idx = sess->spindump_count + 1;
    char fname[256];
    snprintf(fname, sizeof(fname), "spindump-%d-%s-%zu.txt", (int)pid,
             reason && *reason ? reason : "manual", idx);
    char full[APPTRACE_PATH_MAX];
    snprintf(full, sizeof(full), "%s/%s", spin_dir, fname);

    char pid_str[32];
    snprintf(pid_str, sizeof(pid_str), "%d", (int)pid);

    const char *used_tool = NULL;
    struct stat st;
    if (access("/usr/bin/spindump", X_OK) == 0) {
        char *argv[] = {
            (char *)"/usr/bin/spindump", pid_str, (char *)"2", (char *)"20",
            (char *)"-o", full, NULL
        };
        if (run_helper_with_timeout("/usr/bin/spindump", argv, 15) == 0 &&
            stat(full, &st) == 0 && st.st_size > 0) {
            used_tool = "spindump";
        } else {
            unlink(full);
        }
    }

    /* Fallback on non-root macOS hosts where spindump requires root privileges */
    if (!used_tool && access("/usr/bin/sample", X_OK) == 0) {
        char *argv[] = {
            (char *)"/usr/bin/sample", pid_str, (char *)"1", (char *)"-file", full, NULL
        };
        if (run_helper_with_timeout("/usr/bin/sample", argv, 15) == 0 &&
            stat(full, &st) == 0 && st.st_size > 0) {
            used_tool = "sample";
        } else {
            unlink(full);
        }
    }

    if (!used_tool) return false;

    if (sess->spindump_count == sess->spindump_cap) {
        size_t ncap = sess->spindump_cap ? sess->spindump_cap * 2 : 8;
        apptrace_spindump_t *ns =
            (apptrace_spindump_t *)realloc(sess->spindumps, ncap * sizeof(*ns));
        if (!ns) return false;
        sess->spindumps = ns;
        sess->spindump_cap = ncap;
    }

    apptrace_spindump_t *sp = &sess->spindumps[sess->spindump_count++];
    memset(sp, 0, sizeof(*sp));
    snprintf(sp->filename, sizeof(sp->filename), "%s", fname);
    snprintf(sp->rel_path, sizeof(sp->rel_path), "spindumps/%s", fname);
    sp->pid = pid;
    snprintf(sp->reason, sizeof(sp->reason), "%s", reason && *reason ? reason : "manual");
    snprintf(sp->tool, sizeof(sp->tool), "%s", used_tool);
    apptrace_format_iso_utc(apptrace_now_wall_ms(), sp->timestamp, sizeof(sp->timestamp));
    extract_spindump_top_frame(full, sp->top_frame, sizeof(sp->top_frame));
    sp->main_thread_idle = apptrace_spindump_main_thread_idle(full);
    return true;
}

/* ---- System log (/usr/bin/log stream + backfill) ---- */

static const char *syslog_bin_path(void) {
    const char *env = getenv("APPTRACE_LOG_BIN");
    return (env && *env) ? env : "/usr/bin/log";
}

pid_t apptrace_syslog_stream_start(int *out_fd, int *out_err_fd) {
    if (out_fd) *out_fd = -1;
    if (out_err_fd) *out_err_fd = -1;
    const char *log_bin = syslog_bin_path();
    if (access(log_bin, X_OK) != 0) return -1;

    int pipefd[2];
    int errfd[2];
    if (pipe(pipefd) != 0) return -1;
    if (pipe(errfd) != 0) {
        close(pipefd[0]);
        close(pipefd[1]);
        return -1;
    }

    pid_t pid = fork();
    if (pid < 0) {
        close(pipefd[0]);
        close(pipefd[1]);
        close(errfd[0]);
        close(errfd[1]);
        return -1;
    }
    if (pid == 0) {
        close(pipefd[0]);
        close(errfd[0]);
        dup2(pipefd[1], STDOUT_FILENO);
        dup2(errfd[1], STDERR_FILENO);
        close(pipefd[1]);
        close(errfd[1]);
        int devnull = open("/dev/null", O_RDWR);
        if (devnull >= 0) {
            dup2(devnull, STDIN_FILENO);
            if (devnull > 2) close(devnull);
        }
        char *argv[] = {
            (char *)log_bin, (char *)"stream", (char *)"--style", (char *)"ndjson",
            (char *)"--level", (char *)"debug", NULL
        };
        execv(log_bin, argv);
        _exit(127);
    }

    close(pipefd[1]);
    close(errfd[1]);
    int flags = fcntl(pipefd[0], F_GETFL, 0);
    if (flags >= 0) fcntl(pipefd[0], F_SETFL, flags | O_NONBLOCK);
    int eflags = fcntl(errfd[0], F_GETFL, 0);
    if (eflags >= 0) fcntl(errfd[0], F_SETFL, eflags | O_NONBLOCK);
    if (out_fd) *out_fd = pipefd[0];
    else close(pipefd[0]);
    if (out_err_fd) *out_err_fd = errfd[0];
    else close(errfd[0]);
    return pid;
}

bool apptrace_syslog_line_matches(const apptrace_session_t *sess, const char *line,
                                  pid_t *out_pid) {
    if (out_pid) *out_pid = 0;
    if (!sess || !line || line[0] != '{') return false;
    int64_t pid_val = 0;
    if (!apptrace_json_get_int64(line, "processID", &pid_val) || pid_val <= 0) return false;
    pid_t pid = (pid_t)pid_val;
    if (out_pid) *out_pid = pid;
    return apptrace_proc_is_tracked(sess, pid);
}

static uint64_t fnv1a_64(const char *s, size_t len) {
    uint64_t h = 14695981039346656037ULL;
    for (size_t i = 0; i < len; i++) {
        h ^= (unsigned char)s[i];
        h *= 1099511628211ULL;
    }
    return h;
}

typedef struct {
    uint64_t *hashes;
    size_t count;
    size_t cap;
} hash_set_t;

static bool hash_set_contains(const hash_set_t *hs, uint64_t h) {
    for (size_t i = 0; i < hs->count; i++) {
        if (hs->hashes[i] == h) return true;
    }
    return false;
}

static void hash_set_add(hash_set_t *hs, uint64_t h) {
    if (hs->count >= 65536) return;
    if (hs->count == hs->cap) {
        size_t ncap = hs->cap ? hs->cap * 2 : 256;
        uint64_t *nh = (uint64_t *)realloc(hs->hashes, ncap * sizeof(*nh));
        if (!nh) return;
        hs->hashes = nh;
        hs->cap = ncap;
    }
    hs->hashes[hs->count++] = h;
}

void apptrace_syslog_backfill(apptrace_session_t *sess, FILE *syslog_fp) {
    if (!sess || !syslog_fp || sess->syslog_truncated) return;
    const char *log_bin = syslog_bin_path();
    if (access(log_bin, X_OK) != 0) {
        if (!sess->syslog_status[0]) {
            snprintf(sess->syslog_status, sizeof(sess->syslog_status),
                     "unavailable (%s not found)", log_bin);
        }
        return;
    }
    if (sess->proc_count == 0) return;

    fflush(syslog_fp);

    /* Hash existing lines in syslog.ndjson for dedup */
    hash_set_t seen;
    memset(&seen, 0, sizeof(seen));
    char syslog_path[APPTRACE_PATH_MAX];
    snprintf(syslog_path, sizeof(syslog_path), "%s/syslog.ndjson", sess->report_dir);
    FILE *rfp = fopen(syslog_path, "r");
    if (rfp) {
        char buf[APPTRACE_LINE_CAP];
        while (fgets(buf, sizeof(buf), rfp)) {
            size_t l = strlen(buf);
            while (l > 0 && (buf[l - 1] == '\n' || buf[l - 1] == '\r')) l--;
            if (l > 0) hash_set_add(&seen, fnv1a_64(buf, l));
        }
        fclose(rfp);
    }

    size_t limit_procs = sess->proc_count < 32 ? sess->proc_count : 32;
    for (size_t i = 0; i < limit_procs && !sess->syslog_truncated; i++) {
        pid_t pid = sess->procs[i].pid;
        if (pid <= 0) continue;

        int pipefd[2];
        int errfd[2];
        if (pipe(pipefd) != 0) continue;
        if (pipe(errfd) != 0) {
            close(pipefd[0]);
            close(pipefd[1]);
            continue;
        }

        char pred[64];
        snprintf(pred, sizeof(pred), "processID == %d", (int)pid);

        pid_t child = fork();
        if (child < 0) {
            close(pipefd[0]);
            close(pipefd[1]);
            close(errfd[0]);
            close(errfd[1]);
            continue;
        }
        if (child == 0) {
            close(pipefd[0]);
            close(errfd[0]);
            dup2(pipefd[1], STDOUT_FILENO);
            dup2(errfd[1], STDERR_FILENO);
            close(pipefd[1]);
            close(errfd[1]);
            int devnull = open("/dev/null", O_RDWR);
            if (devnull >= 0) {
                dup2(devnull, STDIN_FILENO);
                if (devnull > 2) close(devnull);
            }
            char *argv[] = {
                (char *)log_bin, (char *)"show",
                (char *)"--predicate", pred,
                (char *)"--start", sess->start_local_log,
                (char *)"--style", (char *)"ndjson",
                (char *)"--info", (char *)"--debug",
                NULL
            };
            execv(log_bin, argv);
            _exit(127);
        }
        close(pipefd[1]);
        close(errfd[1]);
        int pflags = fcntl(pipefd[0], F_GETFL, 0);
        if (pflags >= 0) fcntl(pipefd[0], F_SETFL, pflags | O_NONBLOCK);
        int eflags = fcntl(errfd[0], F_GETFL, 0);
        if (eflags >= 0) fcntl(errfd[0], F_SETFL, eflags | O_NONBLOCK);

        char *linebuf = (char *)malloc(APPTRACE_LINE_CAP);
        size_t line_len = 0;
        char errbuf[256] = { 0 };
        size_t errlen = 0;
        int64_t deadline = apptrace_now_mono_ms() + 3000LL;
        bool timed_out = false;
        bool eof = false;

        while (!eof && linebuf && !sess->syslog_truncated) {
            int64_t now = apptrace_now_mono_ms();
            if (now >= deadline) {
                timed_out = true;
                break;
            }
            struct pollfd pfds[2] = {
                { pipefd[0], POLLIN, 0 },
                { errfd[0], POLLIN, 0 },
            };
            int wait_ms = (int)(deadline - now);
            if (wait_ms > 100) wait_ms = 100;
            int pr = poll(pfds, 2, wait_ms);
            if (pr < 0) {
                if (errno == EINTR) continue;
                break;
            }
            if (pr == 0) continue;

            if (pfds[1].revents & (POLLIN | POLLHUP | POLLERR)) {
                char eb[256];
                ssize_t ne = read(errfd[0], eb, sizeof(eb));
                for (ssize_t k = 0; k < ne; k++) {
                    if (eb[k] == '\n' || eb[k] == '\r') {
                        if (errlen > 0) break;
                        continue;
                    }
                    if (errlen + 1 < sizeof(errbuf)) errbuf[errlen++] = eb[k];
                }
                errbuf[errlen] = '\0';
            }

            if (!(pfds[0].revents & (POLLIN | POLLHUP | POLLERR))) continue;

            char rbuf[8192];
            for (;;) {
                ssize_t nr = read(pipefd[0], rbuf, sizeof(rbuf));
                if (nr < 0) {
                    if (errno == EINTR) continue;
                    if (errno == EAGAIN || errno == EWOULDBLOCK) break;
                    eof = true;
                    break;
                }
                if (nr == 0) {
                    eof = true;
                    break;
                }
                for (ssize_t b = 0; b < nr; b++) {
                    char c = rbuf[b];
                    if (c == '\n') {
                        while (line_len > 0 && linebuf[line_len - 1] == '\r') line_len--;
                        linebuf[line_len] = '\0';
                        if (line_len > 0 && linebuf[0] == '{') {
                            pid_t lpid = 0;
                            if (apptrace_syslog_line_matches(sess, linebuf, &lpid) &&
                                lpid == pid) {
                                uint64_t h = fnv1a_64(linebuf, line_len);
                                if (!hash_set_contains(&seen, h)) {
                                    hash_set_add(&seen, h);
                                    if (sess->syslog_bytes_written + line_len + 1 >
                                        APPTRACE_DEFAULT_MAX_SYSLOG_BYTES) {
                                        sess->syslog_truncated = true;
                                        break;
                                    }
                                    fwrite(linebuf, 1, line_len, syslog_fp);
                                    fputc('\n', syslog_fp);
                                    sess->syslog_bytes_written += line_len + 1;
                                    sess->syslog_lines++;
                                    sess->syslog_available = true;
                                }
                            }
                        }
                        line_len = 0;
                    } else if (line_len + 1 < APPTRACE_LINE_CAP) {
                        linebuf[line_len++] = c;
                    }
                }
            }
        }

        /* Drain any remaining stderr line */
        for (;;) {
            char eb[256];
            ssize_t ne = read(errfd[0], eb, sizeof(eb));
            if (ne <= 0) break;
            for (ssize_t k = 0; k < ne; k++) {
                if (eb[k] == '\n' || eb[k] == '\r') {
                    if (errlen > 0) break;
                    continue;
                }
                if (errlen + 1 < sizeof(errbuf)) errbuf[errlen++] = eb[k];
            }
            errbuf[errlen] = '\0';
        }

        free(linebuf);
        close(pipefd[0]);
        close(errfd[0]);
        if (timed_out) {
            (void)kill(child, SIGKILL);
        }
        int st = 0;
        (void)waitpid(child, &st, 0);
        if (!timed_out && WIFEXITED(st) && WEXITSTATUS(st) == 0) {
            sess->syslog_available = true;
        } else if (!sess->syslog_available && !sess->syslog_status[0]) {
            if (errbuf[0]) {
                snprintf(sess->syslog_status, sizeof(sess->syslog_status),
                         "unavailable (%s)", errbuf);
            } else if (timed_out) {
                snprintf(sess->syslog_status, sizeof(sess->syslog_status),
                         "unavailable (log show timed out)");
            } else if (WIFEXITED(st)) {
                snprintf(sess->syslog_status, sizeof(sess->syslog_status),
                         "unavailable (log show exited %d)", WEXITSTATUS(st));
            }
        }
    }

    fflush(syslog_fp);
    free(seen.hashes);
}
