/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/*
 * main.c -- CLI entrypoint and live streaming event loop for EdenOS apptrace.
 */
#include "apptrace.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <pwd.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/event.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;

static volatile sig_atomic_t g_stop_requested = 0;
static volatile sig_atomic_t g_spindump_requested = 0;

static void handle_stop_signal(int sig) {
    (void)sig;
    g_stop_requested = 1;
}

static void handle_spindump_signal(int sig) {
    (void)sig;
    g_spindump_requested = 1;
}

static void print_usage(FILE *fp) {
    fprintf(fp,
            "Usage:\n"
            "  apptrace run [--timeout S] [--deep] [--out DIR] [--max-output-mb N] <App.app | executable> [-- args...]\n"
            "  apptrace attach [--timeout S] [--out DIR] <pid>\n"
            "  apptrace summary <report>\n"
            "  apptrace export <report> <file.zip>\n"
            "\n"
            "Signals while running:\n"
            "  SIGUSR1 / SIGINFO   Capture an on-demand spindump without stopping the app\n"
            "  SIGINT / SIGTERM    Flush logs and finalize the report cleanly\n");
}

static void sanitize_name(const char *in, char *out, size_t cap) {
    size_t j = 0;
    for (size_t i = 0; in && in[i] && j + 1 < cap; i++) {
        unsigned char c = (unsigned char)in[i];
        if (isalnum(c) || c == '-' || c == '_' || c == '.') {
            out[j++] = (char)c;
        } else {
            out[j++] = '_';
        }
    }
    if (j == 0 && cap > 4) {
        snprintf(out, cap, "app");
    } else {
        out[j] = '\0';
    }
}

static bool apptrace_dir_writable(const char *path) {
    return (path && path[0] && access(path, W_OK | X_OK) == 0);
}

static bool apptrace_dir_writable_or_creatable(const char *path) {
    if (!path || !path[0])
        return false;
    if (access(path, F_OK) == 0)
        return apptrace_dir_writable(path);
    /* Walk up to the nearest existing ancestor directory and test writability. */
    char cur[APPTRACE_PATH_MAX];
    snprintf(cur, sizeof(cur), "%s", path);
    for (;;) {
        char *slash = strrchr(cur, '/');
        if (!slash)
            return apptrace_dir_writable(".");
        if (slash == cur) {
            cur[1] = '\0';
            return apptrace_dir_writable(cur);
        }
        *slash = '\0';
        if (access(cur, F_OK) == 0)
            return apptrace_dir_writable(cur);
    }
}

static void apptrace_home_logs_dir(char *out, size_t cap) {
    const char *home = getenv("HOME");
    if (!home || !home[0]) {
        struct passwd *pw = getpwuid(getuid());
        if (pw && pw->pw_dir && pw->pw_dir[0])
            home = pw->pw_dir;
    }
    if (!home || !home[0])
        home = "/tmp";
    snprintf(out, cap, "%s/Library/Logs/apptrace", home);
}

static void make_default_report_dir(const char *app_name, char *out, size_t cap) {
    char safe[128];
    sanitize_name(app_name, safe, sizeof(safe));
    time_t now = time(NULL);
    struct tm tm_loc;
    localtime_r(&now, &tm_loc);
    char ts[32];
    strftime(ts, sizeof(ts), "%Y%m%d-%H%M%S", &tm_loc);
    char name[256];
    snprintf(name, sizeof(name), "apptrace-%s-%s-%d", safe, ts, (int)getpid());
    /* #133: fall back to ~/Library/Logs/apptrace when cwd is read-only
       (e.g. launching from /Applications); #512: fall back to /tmp if that
       directory is not writable either. */
    if (apptrace_dir_writable(".")) {
        snprintf(out, cap, "%s", name);
    } else {
        char base[APPTRACE_PATH_MAX];
        apptrace_home_logs_dir(base, sizeof(base));
        if (apptrace_dir_writable_or_creatable(base)) {
            snprintf(out, cap, "%s/%s", base, name);
        } else {
            snprintf(out, cap, "/tmp/%s", name);
        }
    }
}

static void session_add_env_change(apptrace_session_t *sess, const char *key, const char *val) {
    apptrace_env_entry_t *ne = (apptrace_env_entry_t *)realloc(
        sess->env_changes, (sess->env_change_count + 1) * sizeof(*ne));
    if (!ne) return;
    sess->env_changes = ne;
    apptrace_env_entry_t *e = &sess->env_changes[sess->env_change_count++];
    memset(e, 0, sizeof(*e));
    snprintf(e->key, sizeof(e->key), "%s", key);
    if (apptrace_env_is_sensitive(key, val)) {
        e->redacted = true;
    } else {
        snprintf(e->value, sizeof(e->value), "%s", val ? val : "");
        e->redacted = false;
    }
}

static void session_scan_sensitive_env(apptrace_session_t *sess) {
    if (!environ) return;
    for (char **ep = environ; *ep; ep++) {
        const char *eq = strchr(*ep, '=');
        if (!eq || eq == *ep) continue;
        char key[256];
        size_t klen = (size_t)(eq - *ep);
        if (klen >= sizeof(key)) klen = sizeof(key) - 1;
        memcpy(key, *ep, klen);
        key[klen] = '\0';
        const char *val = eq + 1;
        if (apptrace_env_is_sensitive(key, val)) {
            char **nk = (char **)realloc(sess->redacted_env_keys,
                                         (sess->redacted_env_count + 1) * sizeof(*nk));
            if (nk) {
                sess->redacted_env_keys = nk;
                sess->redacted_env_keys[sess->redacted_env_count++] = strdup(key);
            }
        }
    }
}

/* ---- Non-blocking timestamped stream reader with size limit + drain ---- */

typedef struct {
    int fd;
    FILE *fp;
    const char *name;
    char *linebuf;
    size_t line_len;
    size_t line_cap;
    uint64_t max_bytes;
    uint64_t *bytes_total;
    uint64_t *bytes_written;
    uint64_t *bytes_dropped;
    uint64_t *lines;
    bool *truncated;
    bool eof;
} stream_pipe_t;

static void stream_pipe_init(stream_pipe_t *sp, int fd, FILE *fp, const char *name,
                             uint64_t max_bytes, uint64_t *bt, uint64_t *bw, uint64_t *bd,
                             uint64_t *lines, bool *trunc) {
    memset(sp, 0, sizeof(*sp));
    sp->fd = fd;
    sp->fp = fp;
    sp->name = name;
    sp->line_cap = APPTRACE_LINE_CAP;
    sp->linebuf = (char *)malloc(sp->line_cap);
    sp->max_bytes = max_bytes;
    sp->bytes_total = bt;
    sp->bytes_written = bw;
    sp->bytes_dropped = bd;
    sp->lines = lines;
    sp->truncated = trunc;
    sp->eof = (fd < 0);
}

static void stream_pipe_free(stream_pipe_t *sp) {
    free(sp->linebuf);
    sp->linebuf = NULL;
    if (sp->fd >= 0) {
        close(sp->fd);
        sp->fd = -1;
    }
}

static void stream_write_line(stream_pipe_t *sp, const apptrace_session_t *sess,
                              const char *data, size_t len) {
    *sp->bytes_total += len + 1;
    if (*sp->truncated) {
        *sp->bytes_dropped += len + 1;
        return;
    }

    int64_t now_ms = apptrace_now_wall_ms();
    char iso[40];
    apptrace_format_iso_utc(now_ms, iso, sizeof(iso));
    double rel = sess->start_wall_ms > 0 ? (double)(now_ms - sess->start_wall_ms) / 1000.0 : 0.0;
    if (rel < 0.0) rel = 0.0;

    char prefix[80];
    int plen = snprintf(prefix, sizeof(prefix), "%s +%.3fs ", iso, rel);
    if (plen < 0) plen = 0;

    uint64_t needed = (uint64_t)plen + (uint64_t)len + 1ULL;
    if (*sp->bytes_written + needed > sp->max_bytes) {
        *sp->truncated = true;
        *sp->bytes_dropped += len + 1;
        if (sp->fp) {
            fprintf(sp->fp,
                    "%s[apptrace] %s size limit (%llu bytes) reached; draining remaining output\n",
                    prefix, sp->name, (unsigned long long)sp->max_bytes);
            fflush(sp->fp);
        }
        return;
    }

    if (sp->fp) {
        fwrite(prefix, 1, (size_t)plen, sp->fp);
        if (len > 0) fwrite(data, 1, len, sp->fp);
        fputc('\n', sp->fp);
    }
    *sp->bytes_written += needed;
    *sp->lines += 1;
}

static bool stream_pipe_drain(stream_pipe_t *sp, const apptrace_session_t *sess) {
    if (sp->eof || sp->fd < 0) return false;
    bool got_any = false;
    char buf[16384];
    for (;;) {
        ssize_t n = read(sp->fd, buf, sizeof(buf));
        if (n < 0) {
            if (errno == EINTR) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) break;
            sp->eof = true;
            close(sp->fd);
            sp->fd = -1;
            break;
        }
        if (n == 0) {
            if (sp->line_len > 0) {
                stream_write_line(sp, sess, sp->linebuf, sp->line_len);
                sp->line_len = 0;
            }
            sp->eof = true;
            close(sp->fd);
            sp->fd = -1;
            break;
        }
        got_any = true;

        /* Fast path when already truncated: drain without scanning lines */
        if (*sp->truncated) {
            *sp->bytes_total += (uint64_t)n;
            *sp->bytes_dropped += (uint64_t)n;
            continue;
        }

        for (ssize_t i = 0; i < n; i++) {
            char c = buf[i];
            if (c == '\n') {
                size_t l = sp->line_len;
                if (l > 0 && sp->linebuf[l - 1] == '\r') l--;
                stream_write_line(sp, sess, sp->linebuf, l);
                sp->line_len = 0;
            } else {
                if (sp->line_len + 1 >= sp->line_cap) {
                    stream_write_line(sp, sess, sp->linebuf, sp->line_len);
                    sp->line_len = 0;
                }
                if (sp->linebuf) sp->linebuf[sp->line_len++] = c;
            }
        }
    }
    if (got_any && sp->fp) fflush(sp->fp);
    return got_any;
}

/* ---- Syslog live pipe reader (filters strictly to tracked PIDs) ---- */

typedef struct {
    int fd;
    FILE *fp;
    char *linebuf;
    size_t line_len;
    size_t line_cap;
    bool eof;
} syslog_pipe_t;

static void syslog_pipe_init(syslog_pipe_t *sp, int fd, FILE *fp) {
    memset(sp, 0, sizeof(*sp));
    sp->fd = fd;
    sp->fp = fp;
    sp->line_cap = APPTRACE_LINE_CAP;
    sp->linebuf = (char *)malloc(sp->line_cap);
    sp->eof = (fd < 0);
}

static void syslog_pipe_free(syslog_pipe_t *sp) {
    free(sp->linebuf);
    sp->linebuf = NULL;
    if (sp->fd >= 0) {
        close(sp->fd);
        sp->fd = -1;
    }
}

static void syslog_pipe_drain(syslog_pipe_t *sp, apptrace_session_t *sess) {
    if (sp->eof || sp->fd < 0) return;
    char buf[16384];
    bool wrote = false;
    for (;;) {
        ssize_t n = read(sp->fd, buf, sizeof(buf));
        if (n < 0) {
            if (errno == EINTR) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) break;
            sp->eof = true;
            close(sp->fd);
            sp->fd = -1;
            break;
        }
        if (n == 0) {
            sp->eof = true;
            close(sp->fd);
            sp->fd = -1;
            break;
        }
        for (ssize_t i = 0; i < n; i++) {
            char c = buf[i];
            if (c == '\n') {
                size_t l = sp->line_len;
                while (l > 0 && (sp->linebuf[l - 1] == '\r')) l--;
                sp->linebuf[l] = '\0';
                if (l > 0 && sp->linebuf[0] == '{') {
                    pid_t lpid = 0;
                    if (apptrace_syslog_line_matches(sess, sp->linebuf, &lpid)) {
                        sess->syslog_available = true;
                        if (!sess->syslog_truncated) {
                            if (sess->syslog_bytes_written + l + 1 >
                                APPTRACE_DEFAULT_MAX_SYSLOG_BYTES) {
                                sess->syslog_truncated = true;
                            } else if (sp->fp) {
                                fwrite(sp->linebuf, 1, l, sp->fp);
                                fputc('\n', sp->fp);
                                sess->syslog_bytes_written += l + 1;
                                sess->syslog_lines++;
                                wrote = true;
                            }
                        }
                    }
                }
                sp->line_len = 0;
            } else if (sp->linebuf && sp->line_len + 1 < sp->line_cap) {
                sp->linebuf[sp->line_len++] = c;
            }
        }
    }
    if (wrote && sp->fp) fflush(sp->fp);
}

/* ---- Build child envp preserving parent env (matching BSD/bin/open) ---- */

static char **build_child_env(apptrace_session_t *sess) {
    size_t count = 0;
    if (environ) {
        while (environ[count]) count++;
    }
    char **envp = (char **)calloc(count + 16, sizeof(char *));
    if (!envp) return NULL;
    size_t out = 0;

    bool has_home = false;
    bool has_user = false;
    for (size_t i = 0; i < count; i++) {
        if (strncmp(environ[i], "HOME=", 5) == 0) has_home = true;
        if (strncmp(environ[i], "USER=", 5) == 0) has_user = true;
        /* Always replace EDEN_LOG_UNRECOGNIZED_SELECTOR so traced apps log caught selectors */
        if (strncmp(environ[i], "EDEN_LOG_UNRECOGNIZED_SELECTOR=", 31) == 0) {
            continue;
        }
        /* If --deep is enabled, replace any pre-existing DYLD_PRINT_* we override */
        if (sess->deep &&
            (strncmp(environ[i], "DYLD_PRINT_LIBRARIES=", 21) == 0 ||
             strncmp(environ[i], "DYLD_PRINT_APIS=", 16) == 0 ||
             strncmp(environ[i], "DYLD_PRINT_INITIALIZERS=", 24) == 0)) {
            continue;
        }
        envp[out++] = strdup(environ[i]);
    }

    envp[out++] = strdup("EDEN_LOG_UNRECOGNIZED_SELECTOR=1");
    session_add_env_change(sess, "EDEN_LOG_UNRECOGNIZED_SELECTOR", "1");

    if (!has_home || !has_user) {
        struct passwd *pw = getpwuid(getuid());
        if (pw) {
            if (!has_home && pw->pw_dir && *pw->pw_dir) {
                char kv[APPTRACE_PATH_MAX + 16];
                snprintf(kv, sizeof(kv), "HOME=%s", pw->pw_dir);
                envp[out++] = strdup(kv);
                session_add_env_change(sess, "HOME", pw->pw_dir);
            }
            if (!has_user && pw->pw_name && *pw->pw_name) {
                char kv[256];
                snprintf(kv, sizeof(kv), "USER=%s", pw->pw_name);
                envp[out++] = strdup(kv);
                session_add_env_change(sess, "USER", pw->pw_name);
            }
        }
    }

    if (sess->deep) {
        envp[out++] = strdup("DYLD_PRINT_LIBRARIES=1");
        envp[out++] = strdup("DYLD_PRINT_APIS=1");
        envp[out++] = strdup("DYLD_PRINT_INITIALIZERS=1");
        session_add_env_change(sess, "DYLD_PRINT_LIBRARIES", "1");
        session_add_env_change(sess, "DYLD_PRINT_APIS", "1");
        session_add_env_change(sess, "DYLD_PRINT_INITIALIZERS", "1");
    }

    envp[out] = NULL;
    return envp;
}

static void free_str_vec(char **vec) {
    if (!vec) return;
    for (size_t i = 0; vec[i]; i++) free(vec[i]);
    free(vec);
}

static void install_signal_handlers(void) {
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = handle_stop_signal;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    struct sigaction sa_spin;
    memset(&sa_spin, 0, sizeof(sa_spin));
    sa_spin.sa_handler = handle_spindump_signal;
    sigemptyset(&sa_spin.sa_mask);
    sigaction(SIGUSR1, &sa_spin, NULL);
#ifdef SIGINFO
    sigaction(SIGINFO, &sa_spin, NULL);
#endif
    signal(SIGPIPE, SIG_IGN);
}

static void drain_err_fd(int *fd, char *buf, size_t cap, size_t *len) {
    if (!fd || *fd < 0 || !buf || cap == 0 || !len) return;
    char tmp[256];
    for (;;) {
        ssize_t n = read(*fd, tmp, sizeof(tmp));
        if (n < 0) {
            if (errno == EINTR) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) break;
            close(*fd);
            *fd = -1;
            break;
        }
        if (n == 0) {
            close(*fd);
            *fd = -1;
            break;
        }
        for (ssize_t i = 0; i < n; i++) {
            if (tmp[i] == '\n' || tmp[i] == '\r') {
                if (*len > 0) break;
                continue;
            }
            if (*len + 1 < cap) buf[(*len)++] = tmp[i];
        }
        buf[*len] = '\0';
    }
}

static bool all_expected_ips_collected(const apptrace_session_t *sess) {
    for (size_t i = 0; i < sess->proc_count; i++) {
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
        if (!found) return false;
    }
    return true;
}

/* ---- Core session runner (handles both `run` and `attach`) ---- */

static int run_session(apptrace_session_t *sess, pid_t attach_pid) {
    if (apptrace_mkdir_p(sess->report_dir, 0755) != 0) {
        /* #133 / #512: default report location falls back to
           ~/Library/Logs/apptrace, and then to /tmp if not writable. */
        if (sess->report_dir_auto) {
            const char *leaf = strrchr(sess->report_dir, '/');
            leaf = leaf ? leaf + 1 : sess->report_dir;
            char base[APPTRACE_PATH_MAX];
            apptrace_home_logs_dir(base, sizeof(base));
            char fb[APPTRACE_PATH_MAX];
            bool placed = false;
            if (apptrace_dir_writable_or_creatable(base) &&
                apptrace_mkdir_p(base, 0755) == 0) {
                snprintf(fb, sizeof(fb), "%s/%s", base, leaf);
                if (apptrace_mkdir_p(fb, 0755) == 0) {
                    snprintf(sess->report_dir, sizeof(sess->report_dir), "%s", fb);
                    placed = true;
                }
            }
            if (!placed) {
                snprintf(fb, sizeof(fb), "/tmp/%s", leaf);
                if (apptrace_mkdir_p(fb, 0755) == 0) {
                    snprintf(sess->report_dir, sizeof(sess->report_dir), "%s", fb);
                }
            }
        }
    }
    if (apptrace_mkdir_p(sess->report_dir, 0755) != 0) {
        fprintf(stderr, "apptrace: cannot create report directory %s: %s\n",
                sess->report_dir, strerror(errno));
        return 1;
    }

    char out_path[APPTRACE_PATH_MAX], err_path[APPTRACE_PATH_MAX];
    char sys_path[APPTRACE_PATH_MAX], proc_path[APPTRACE_PATH_MAX];
    snprintf(out_path, sizeof(out_path), "%s/stdout.log", sess->report_dir);
    snprintf(err_path, sizeof(err_path), "%s/stderr.log", sess->report_dir);
    snprintf(sys_path, sizeof(sys_path), "%s/syslog.ndjson", sess->report_dir);
    snprintf(proc_path, sizeof(proc_path), "%s/processes.jsonl", sess->report_dir);

    FILE *out_fp = fopen(out_path, "w");
    FILE *err_fp = fopen(err_path, "w");
    FILE *sys_fp = fopen(sys_path, "w");
    FILE *proc_fp = fopen(proc_path, "w");
    if (!out_fp || !err_fp || !sys_fp || !proc_fp) {
        fprintf(stderr, "apptrace: cannot open log files in %s: %s\n",
                sess->report_dir, strerror(errno));
        if (out_fp) fclose(out_fp);
        if (err_fp) fclose(err_fp);
        if (sys_fp) fclose(sys_fp);
        if (proc_fp) fclose(proc_fp);
        return 1;
    }

    if (sess->mode == APPTRACE_MODE_ATTACH) {
        fprintf(out_fp, "[apptrace] %s\n", APPTRACE_ATTACH_LIMIT_NOTE);
        fprintf(err_fp, "[apptrace] %s\n", APPTRACE_ATTACH_LIMIT_NOTE);
        fflush(out_fp);
        fflush(err_fp);
    }

    apptrace_ips_snapshot_t ips_before;
    apptrace_ips_snapshot_init(&ips_before);
    apptrace_ips_snapshot_take(&ips_before);

    int kq_fd = kqueue();
    int syslog_fd = -1;
    int syslog_err_fd = -1;
    char syslog_err_buf[256] = { 0 };
    size_t syslog_err_len = 0;
    pid_t syslog_pid = apptrace_syslog_stream_start(&syslog_fd, &syslog_err_fd);

    sess->start_wall_ms = apptrace_now_wall_ms();
    sess->start_mono_ms = apptrace_now_mono_ms();
    apptrace_format_iso_utc(sess->start_wall_ms, sess->start_iso, sizeof(sess->start_iso));
    apptrace_format_local_log_time(sess->start_wall_ms, sess->start_local_log,
                                   sizeof(sess->start_local_log));

    int stdout_pipe[2] = { -1, -1 };
    int stderr_pipe[2] = { -1, -1 };
    int exec_err_pipe[2] = { -1, -1 };
    pid_t root_pid = -1;

    if (sess->mode == APPTRACE_MODE_RUN) {
        if (pipe(stdout_pipe) != 0 || pipe(stderr_pipe) != 0 || pipe(exec_err_pipe) != 0) {
            fprintf(stderr, "apptrace: pipe() failed: %s\n", strerror(errno));
            if (stdout_pipe[0] >= 0) close(stdout_pipe[0]);
            if (stdout_pipe[1] >= 0) close(stdout_pipe[1]);
            if (stderr_pipe[0] >= 0) close(stderr_pipe[0]);
            if (stderr_pipe[1] >= 0) close(stderr_pipe[1]);
            if (exec_err_pipe[0] >= 0) close(exec_err_pipe[0]);
            if (exec_err_pipe[1] >= 0) close(exec_err_pipe[1]);
            goto fail_early;
        }
        fcntl(exec_err_pipe[1], F_SETFD, FD_CLOEXEC);

        char **child_env = build_child_env(sess);
        char **child_argv = (char **)calloc(sess->command_count + 1, sizeof(char *));
        if (!child_env || !child_argv) {
            free_str_vec(child_env);
            free(child_argv);
            close(stdout_pipe[0]); close(stdout_pipe[1]);
            close(stderr_pipe[0]); close(stderr_pipe[1]);
            close(exec_err_pipe[0]); close(exec_err_pipe[1]);
            goto fail_early;
        }
        for (size_t i = 0; i < sess->command_count; i++) {
            child_argv[i] = sess->command[i];
        }

        root_pid = fork();
        if (root_pid < 0) {
            fprintf(stderr, "apptrace: fork() failed: %s\n", strerror(errno));
            free_str_vec(child_env);
            free(child_argv);
            close(stdout_pipe[0]); close(stdout_pipe[1]);
            close(stderr_pipe[0]); close(stderr_pipe[1]);
            close(exec_err_pipe[0]); close(exec_err_pipe[1]);
            goto fail_early;
        }
        if (root_pid == 0) {
            close(stdout_pipe[0]);
            close(stderr_pipe[0]);
            close(exec_err_pipe[0]);
            if (kq_fd >= 0) close(kq_fd);
            if (syslog_fd >= 0) close(syslog_fd);
            if (syslog_err_fd >= 0) close(syslog_err_fd);

            dup2(stdout_pipe[1], STDOUT_FILENO);
            dup2(stderr_pipe[1], STDERR_FILENO);
            close(stdout_pipe[1]);
            close(stderr_pipe[1]);

            signal(SIGPIPE, SIG_DFL);
            signal(SIGINT, SIG_DFL);
            signal(SIGTERM, SIG_DFL);
            signal(SIGUSR1, SIG_DFL);

            execve(sess->app.executable, child_argv, child_env);
            int err = errno;
            (void)write(exec_err_pipe[1], &err, sizeof(err));
            _exit(127);
        }

        close(stdout_pipe[1]);
        close(stderr_pipe[1]);
        close(exec_err_pipe[1]);
        free_str_vec(child_env);
        free(child_argv);

        int f1 = fcntl(stdout_pipe[0], F_GETFL, 0);
        if (f1 >= 0) fcntl(stdout_pipe[0], F_SETFL, f1 | O_NONBLOCK);
        int f2 = fcntl(stderr_pipe[0], F_GETFL, 0);
        if (f2 >= 0) fcntl(stderr_pipe[0], F_SETFL, f2 | O_NONBLOCK);

        int child_errno = 0;
        ssize_t er = read(exec_err_pipe[0], &child_errno, sizeof(child_errno));
        close(exec_err_pipe[0]);
        if (er == (ssize_t)sizeof(child_errno) && child_errno != 0) {
            sess->exec_errno = child_errno;
        }

        apptrace_proc_add(sess, root_pid, getpid(), sess->app.executable,
                          sess->start_wall_ms, true, kq_fd, proc_fp);
    } else {
        root_pid = attach_pid;
        pid_t ppid = 0;
        char ppath[APPTRACE_PATH_MAX];
        int64_t pstart = 0;
        if (!apptrace_proc_get_info(root_pid, &ppid, ppath, sizeof(ppath), &pstart)) {
            if (kill(root_pid, 0) != 0) {
                fprintf(stderr, "apptrace attach: pid %d not found or inaccessible: %s\n",
                        (int)root_pid, strerror(errno));
                goto fail_early;
            }
            snprintf(ppath, sizeof(ppath), "pid_%d", (int)root_pid);
        }
        snprintf(sess->app.path, sizeof(sess->app.path), "%s", ppath);
        snprintf(sess->app.executable, sizeof(sess->app.executable), "%s", ppath);
        const char *base = strrchr(ppath, '/');
        snprintf(sess->app.name, sizeof(sess->app.name), "%s", base ? base + 1 : ppath);
        apptrace_proc_add(sess, root_pid, ppid, ppath, pstart, true, kq_fd, proc_fp);
        apptrace_proc_scan_tree(sess, kq_fd, proc_fp);
    }

    /* Persist initial metadata & skeleton report immediately for crash safety */
    (void)apptrace_write_meta(sess);
    (void)apptrace_generate_report(sess, false);

    stream_pipe_t out_sp, err_sp;
    stream_pipe_init(&out_sp, stdout_pipe[0], out_fp, "stdout", sess->max_stream_bytes,
                     &sess->stdout_bytes_total, &sess->stdout_bytes_written,
                     &sess->stdout_bytes_dropped, &sess->stdout_lines, &sess->stdout_truncated);
    stream_pipe_init(&err_sp, stderr_pipe[0], err_fp, "stderr", sess->max_stream_bytes,
                     &sess->stderr_bytes_total, &sess->stderr_bytes_written,
                     &sess->stderr_bytes_dropped, &sess->stderr_lines, &sess->stderr_truncated);
    syslog_pipe_t sys_sp;
    syslog_pipe_init(&sys_sp, syslog_fd, sys_fp);

    int64_t last_scan_ms = apptrace_now_mono_ms();
    int64_t last_ckpt_ms = last_scan_ms;
    int64_t timeout_deadline = sess->timeout_sec > 0
                                   ? (sess->start_mono_ms + (int64_t)sess->timeout_sec * 1000LL)
                                   : 0;
    int64_t kill_deadline = 0;
    bool sent_term = false;
    bool sent_kill = false;
    bool root_exited = false;
    int64_t root_exit_mono = 0;

    for (;;) {
        int64_t now_mono = apptrace_now_mono_ms();

        /* Reap direct root child in run mode */
        if (sess->mode == APPTRACE_MODE_RUN && !root_exited) {
            int wst = 0;
            pid_t wr = waitpid(root_pid, &wst, WNOHANG);
            if (wr == root_pid) {
                apptrace_proc_mark_exit(sess, root_pid, wst, true, proc_fp);
                root_exited = true;
                root_exit_mono = now_mono;
            } else if (wr < 0 && errno == ECHILD) {
                apptrace_proc_t *rp = apptrace_proc_find(sess, root_pid);
                if (!rp || !rp->exited) {
                    apptrace_proc_mark_exit(sess, root_pid, 0, false, proc_fp);
                }
                root_exited = true;
                root_exit_mono = now_mono;
            }
        } else if (sess->mode == APPTRACE_MODE_ATTACH && !root_exited) {
            apptrace_proc_drain_kqueue(sess, kq_fd, proc_fp);
            apptrace_proc_t *rp = apptrace_proc_find(sess, root_pid);
            if ((rp && rp->exited) || (kill(root_pid, 0) != 0 && errno == ESRCH)) {
                apptrace_proc_mark_exit(sess, root_pid, 0, false, proc_fp);
                root_exited = true;
                root_exit_mono = now_mono;
            }
        }

        /* On-demand spindump via SIGUSR1 / SIGINFO */
        if (g_spindump_requested) {
            g_spindump_requested = 0;
            if (!root_exited) {
                (void)apptrace_run_spindump(sess, root_pid, "requested");
            }
        }

        /* Timeout handling: capture spindump, then terminate in run mode or detach in attach mode */
        if (!root_exited && timeout_deadline > 0 && now_mono >= timeout_deadline && !sess->timed_out) {
            sess->timed_out = true;
            apptrace_proc_scan_tree(sess, kq_fd, proc_fp);
            (void)apptrace_run_spindump(sess, root_pid, "timeout");
            /* Also sample up to 2 alive child processes if multi-process */
            int extra = 0;
            for (size_t i = 1; i < sess->proc_count && extra < 2; i++) {
                if (sess->procs[i].alive) {
                    if (apptrace_run_spindump(sess, sess->procs[i].pid, "timeout")) extra++;
                }
            }
            if (sess->mode == APPTRACE_MODE_RUN) {
                apptrace_proc_signal_all(sess, SIGTERM);
                sent_term = true;
                kill_deadline = apptrace_now_mono_ms() + 2000LL;
            } else {
                break;
            }
        }

        /* User interrupt (SIGINT/SIGTERM) */
        if (g_stop_requested && !sess->interrupted) {
            sess->interrupted = true;
            if (sess->mode == APPTRACE_MODE_RUN && !root_exited) {
                apptrace_proc_signal_all(sess, SIGTERM);
                sent_term = true;
                kill_deadline = apptrace_now_mono_ms() + 2000LL;
            } else {
                break;
            }
        }

        /* Escalate SIGTERM -> SIGKILL if app ignored SIGTERM */
        if (sent_term && !sent_kill && kill_deadline > 0 && now_mono >= kill_deadline) {
            apptrace_proc_signal_all(sess, SIGKILL);
            sent_kill = true;
        }

        /* Build poll set */
        struct pollfd pfds[4];
        nfds_t nfds = 0;
        int idx_out = -1, idx_err = -1, idx_sys = -1, idx_kq = -1;
        if (!out_sp.eof && out_sp.fd >= 0) {
            idx_out = (int)nfds;
            pfds[nfds].fd = out_sp.fd;
            pfds[nfds].events = POLLIN;
            nfds++;
        }
        if (!err_sp.eof && err_sp.fd >= 0) {
            idx_err = (int)nfds;
            pfds[nfds].fd = err_sp.fd;
            pfds[nfds].events = POLLIN;
            nfds++;
        }
        if (!sys_sp.eof && sys_sp.fd >= 0) {
            idx_sys = (int)nfds;
            pfds[nfds].fd = sys_sp.fd;
            pfds[nfds].events = POLLIN;
            nfds++;
        }
        if (kq_fd >= 0) {
            idx_kq = (int)nfds;
            pfds[nfds].fd = kq_fd;
            pfds[nfds].events = POLLIN;
            nfds++;
        }

        int pr = poll(pfds, nfds, 50);
        if (pr > 0) {
            if (idx_out >= 0 && (pfds[idx_out].revents & (POLLIN | POLLHUP | POLLERR))) {
                stream_pipe_drain(&out_sp, sess);
            }
            if (idx_err >= 0 && (pfds[idx_err].revents & (POLLIN | POLLHUP | POLLERR))) {
                stream_pipe_drain(&err_sp, sess);
            }
            if (idx_sys >= 0 && (pfds[idx_sys].revents & (POLLIN | POLLHUP | POLLERR))) {
                syslog_pipe_drain(&sys_sp, sess);
            }
            if (syslog_err_fd >= 0) {
                drain_err_fd(&syslog_err_fd, syslog_err_buf, sizeof(syslog_err_buf),
                             &syslog_err_len);
            }
            if (idx_kq >= 0 && (pfds[idx_kq].revents & POLLIN)) {
                apptrace_proc_drain_kqueue(sess, kq_fd, proc_fp);
            }
        }

        now_mono = apptrace_now_mono_ms();
        if (now_mono - last_scan_ms >= 80) {
            apptrace_proc_scan_tree(sess, kq_fd, proc_fp);
            last_scan_ms = now_mono;
        }
        if (now_mono - last_ckpt_ms >= 1000) {
            sess->duration_sec = (double)(now_mono - sess->start_mono_ms) / 1000.0;
            (void)apptrace_write_meta(sess);
            last_ckpt_ms = now_mono;
        }

        /* Exit loop once root exited AND pipes are closed (or grace period elapsed) */
        if (root_exited) {
            stream_pipe_drain(&out_sp, sess);
            stream_pipe_drain(&err_sp, sess);
            syslog_pipe_drain(&sys_sp, sess);
            if ((out_sp.eof && err_sp.eof) || (now_mono - root_exit_mono >= 1000)) {
                /* Wait briefly (up to 400ms) for any remaining children to finish/report exit */
                if (!apptrace_proc_any_alive(sess) || (now_mono - root_exit_mono >= 400)) {
                    break;
                }
            }
        }
    }

    /* Final drain of streams and kqueue */
    stream_pipe_drain(&out_sp, sess);
    stream_pipe_drain(&err_sp, sess);
    syslog_pipe_drain(&sys_sp, sess);
    drain_err_fd(&syslog_err_fd, syslog_err_buf, sizeof(syslog_err_buf), &syslog_err_len);
    apptrace_proc_scan_tree(sess, kq_fd, proc_fp);
    apptrace_proc_drain_kqueue(sess, kq_fd, proc_fp);

    /* Stop live log stream and capture any early exit failure */
    if (syslog_pid > 0) {
        int st = 0;
        pid_t wr = waitpid(syslog_pid, &st, WNOHANG);
        if (wr == syslog_pid) {
            drain_err_fd(&syslog_err_fd, syslog_err_buf, sizeof(syslog_err_buf), &syslog_err_len);
            if (WIFEXITED(st) && WEXITSTATUS(st) != 0 && !sess->syslog_available) {
                if (syslog_err_buf[0]) {
                    snprintf(sess->syslog_status, sizeof(sess->syslog_status),
                             "unavailable (%s)", syslog_err_buf);
                } else {
                    snprintf(sess->syslog_status, sizeof(sess->syslog_status),
                             "unavailable (log stream exited %d)", WEXITSTATUS(st));
                }
            }
        } else {
            (void)kill(syslog_pid, SIGTERM);
            for (int w = 0; w < 20; w++) {
                if (waitpid(syslog_pid, &st, WNOHANG) == syslog_pid) break;
                struct timespec ts = { 0, 25 * 1000 * 1000L };
                nanosleep(&ts, NULL);
            }
            if (waitpid(syslog_pid, &st, WNOHANG) == 0) {
                (void)kill(syslog_pid, SIGKILL);
                (void)waitpid(syslog_pid, &st, 0);
            }
            drain_err_fd(&syslog_err_fd, syslog_err_buf, sizeof(syslog_err_buf), &syslog_err_len);
            if (!sess->syslog_available && syslog_err_buf[0] && !sess->syslog_status[0]) {
                snprintf(sess->syslog_status, sizeof(sess->syslog_status),
                         "unavailable (%s)", syslog_err_buf);
            }
        }
    }
    if (syslog_err_fd >= 0) {
        close(syslog_err_fd);
        syslog_err_fd = -1;
    }

    sess->end_wall_ms = apptrace_now_wall_ms();
    apptrace_format_iso_utc(sess->end_wall_ms, sess->end_iso, sizeof(sess->end_iso));
    sess->duration_sec = (double)(apptrace_now_mono_ms() - sess->start_mono_ms) / 1000.0;
    sess->finished = true;

    /* Backfill system log entries for all tracked PIDs (catches short-lived processes & attach history) */
    apptrace_syslog_backfill(sess, sys_fp);

    if (!sess->syslog_status[0]) {
        if (sess->syslog_lines > 0) {
            snprintf(sess->syslog_status, sizeof(sess->syslog_status), "ok");
        } else if (sess->syslog_available) {
            snprintf(sess->syslog_status, sizeof(sess->syslog_status),
                     "ok (0 matching entries)");
        } else if (syslog_pid < 0) {
            snprintf(sess->syslog_status, sizeof(sess->syslog_status),
                     "unavailable (/usr/bin/log not executable)");
        } else {
            snprintf(sess->syslog_status, sizeof(sess->syslog_status),
                     "no entries captured (log stream produced no output)");
        }
    }

    /* Collect new .ips crash reports: wait for one report per crashed process, up to 15s
     * (overrideable via APPTRACE_IPS_WAIT_MS for deterministic tests). */
    int ips_wait_ms = APPTRACE_DEFAULT_IPS_WAIT_MS;
    const char *wait_env = getenv("APPTRACE_IPS_WAIT_MS");
    if (wait_env && *wait_env) {
        long v = strtol(wait_env, NULL, 10);
        if (v >= 0 && v <= 60000) ips_wait_ms = (int)v;
    }
    sess->ips_wait_ms = ips_wait_ms;

    bool any_sig_crash = false;
    if (!(sess->timed_out || sess->interrupted)) {
        for (size_t i = 0; i < sess->proc_count; i++) {
            const apptrace_proc_t *p = &sess->procs[i];
            if (p->exited && p->has_exit_status && apptrace_signal_expects_ips(p->exit_signal)) {
                any_sig_crash = true;
                break;
            }
        }
    }
    (void)apptrace_ips_collect_new(sess, &ips_before);
    if (any_sig_crash && !all_expected_ips_collected(sess) && ips_wait_ms > 0) {
        int64_t ips_deadline = apptrace_now_mono_ms() + (int64_t)ips_wait_ms;
        while (!all_expected_ips_collected(sess) && apptrace_now_mono_ms() < ips_deadline) {
            struct timespec ts = { 0, 150 * 1000 * 1000L };
            nanosleep(&ts, NULL);
            (void)apptrace_ips_collect_new(sess, &ips_before);
        }
    }

    stream_pipe_free(&out_sp);
    stream_pipe_free(&err_sp);
    syslog_pipe_free(&sys_sp);
    if (kq_fd >= 0) close(kq_fd);
    fclose(out_fp);
    fclose(err_fp);
    fclose(sys_fp);
    fclose(proc_fp);
    apptrace_ips_snapshot_free(&ips_before);

    (void)apptrace_write_meta(sess);
    (void)apptrace_generate_report(sess, true);
    fprintf(stderr, "apptrace: report saved to %s\n", sess->report_dir);
    return 0;

fail_early:
    if (syslog_pid > 0) {
        (void)kill(syslog_pid, SIGTERM);
        (void)waitpid(syslog_pid, NULL, 0);
    }
    if (syslog_fd >= 0) close(syslog_fd);
    if (syslog_err_fd >= 0) close(syslog_err_fd);
    if (kq_fd >= 0) close(kq_fd);
    fclose(out_fp);
    fclose(err_fp);
    fclose(sys_fp);
    fclose(proc_fp);
    apptrace_ips_snapshot_free(&ips_before);
    return 1;
}

/* ---- Subcommand dispatch ---- */

static int cmd_run(int argc, char **argv) {
    apptrace_session_t sess;
    memset(&sess, 0, sizeof(sess));
    sess.mode = APPTRACE_MODE_RUN;
    sess.max_stream_bytes = APPTRACE_DEFAULT_MAX_STREAM_BYTES;
    apptrace_collect_system_info(&sess);
    session_scan_sensitive_env(&sess);

    const char *out_dir = NULL;
    const char *target = NULL;
    int arg_idx = 0;

    int i = 0;
    while (i < argc) {
        if (strcmp(argv[i], "--") == 0) {
            i++;
            break;
        }
        if (strcmp(argv[i], "--timeout") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "apptrace run: --timeout requires seconds\n");
                return 2;
            }
            sess.timeout_sec = atoi(argv[i + 1]);
            if (sess.timeout_sec < 0) sess.timeout_sec = 0;
            i += 2;
        } else if (strcmp(argv[i], "--deep") == 0) {
            sess.deep = true;
            i++;
        } else if (strcmp(argv[i], "--out") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "apptrace run: --out requires directory\n");
                return 2;
            }
            out_dir = argv[i + 1];
            i += 2;
        } else if (strcmp(argv[i], "--max-output-mb") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "apptrace run: --max-output-mb requires megabytes\n");
                return 2;
            }
            long mb = strtol(argv[i + 1], NULL, 10);
            if (mb > 0 && mb <= 1024) {
                sess.max_stream_bytes = (uint64_t)mb * 1024ULL * 1024ULL;
            }
            i += 2;
        } else if (argv[i][0] == '-' && !target) {
            fprintf(stderr, "apptrace run: unknown option: %s\n", argv[i]);
            return 2;
        } else {
            target = argv[i];
            i++;
            if (i < argc && strcmp(argv[i], "--") == 0) i++;
            break;
        }
    }
    arg_idx = i;

    if (!target) {
        fprintf(stderr, "apptrace run: missing <App.app | executable>\n");
        print_usage(stderr);
        apptrace_free_session(&sess);
        return 2;
    }

    char **def_args = NULL;
    size_t def_argc = 0;
    if (!apptrace_resolve_target(target, &sess.app, &def_args, &def_argc)) {
        fprintf(stderr, "apptrace run: cannot resolve target '%s'\n", target);
        apptrace_free_session(&sess);
        return 1;
    }

    /* Assemble argv: executable + optional Info.plist ProgramArguments + user args */
    size_t extra_argc = (arg_idx < argc) ? (size_t)(argc - arg_idx) : 0;
    sess.command_count = 1 + def_argc + extra_argc;
    sess.command = (char **)calloc(sess.command_count, sizeof(char *));
    sess.command[0] = strdup(sess.app.executable);
    for (size_t k = 0; k < def_argc; k++) {
        sess.command[1 + k] = def_args[k];
    }
    free(def_args);
    for (size_t k = 0; k < extra_argc; k++) {
        sess.command[1 + def_argc + k] = strdup(argv[arg_idx + (int)k]);
    }

    if (out_dir && *out_dir) {
        snprintf(sess.report_dir, sizeof(sess.report_dir), "%s", out_dir);
    } else {
        sess.report_dir_auto = true;
        make_default_report_dir(sess.app.name, sess.report_dir, sizeof(sess.report_dir));
    }

    install_signal_handlers();
    int rc = run_session(&sess, -1);
    apptrace_free_session(&sess);
    return rc;
}

static int cmd_attach(int argc, char **argv) {
    apptrace_session_t sess;
    memset(&sess, 0, sizeof(sess));
    sess.mode = APPTRACE_MODE_ATTACH;
    sess.max_stream_bytes = APPTRACE_DEFAULT_MAX_STREAM_BYTES;
    apptrace_collect_system_info(&sess);
    session_scan_sensitive_env(&sess);

    const char *out_dir = NULL;
    pid_t pid = 0;

    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--timeout") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "apptrace attach: --timeout requires seconds\n");
                return 2;
            }
            sess.timeout_sec = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--out") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "apptrace attach: --out requires directory\n");
                return 2;
            }
            out_dir = argv[++i];
        } else if (argv[i][0] == '-') {
            fprintf(stderr, "apptrace attach: unknown option: %s\n", argv[i]);
            return 2;
        } else {
            pid = (pid_t)atoi(argv[i]);
        }
    }

    if (pid <= 0) {
        fprintf(stderr, "apptrace attach: missing valid <pid>\n");
        print_usage(stderr);
        apptrace_free_session(&sess);
        return 2;
    }

    fprintf(stderr, "apptrace attach: %s\n", APPTRACE_ATTACH_LIMIT_NOTE);

    char name_hint[64];
    snprintf(name_hint, sizeof(name_hint), "pid%d", (int)pid);
    if (out_dir && *out_dir) {
        snprintf(sess.report_dir, sizeof(sess.report_dir), "%s", out_dir);
    } else {
        sess.report_dir_auto = true;
        make_default_report_dir(name_hint, sess.report_dir, sizeof(sess.report_dir));
    }

    install_signal_handlers();
    int rc = run_session(&sess, pid);
    apptrace_free_session(&sess);
    return rc;
}

int main(int argc, char **argv) {
    if (argc < 2 || strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0) {
        print_usage(argc < 2 ? stderr : stdout);
        return argc < 2 ? 2 : 0;
    }

    if (strcmp(argv[1], "run") == 0) {
        return cmd_run(argc - 2, argv + 2);
    }
    if (strcmp(argv[1], "attach") == 0) {
        return cmd_attach(argc - 2, argv + 2);
    }
    if (strcmp(argv[1], "summary") == 0) {
        bool reanalyze = false;
        const char *rdir = NULL;
        for (int i = 2; i < argc; i++) {
            if (strcmp(argv[i], "--reanalyze") == 0) {
                reanalyze = true;
            } else if (argv[i][0] == '-') {
                fprintf(stderr, "apptrace summary: unknown option: %s\n", argv[i]);
                return 2;
            } else {
                rdir = argv[i];
            }
        }
        if (!rdir) {
            fprintf(stderr, "apptrace summary: missing <report>\n");
            return 2;
        }
        return apptrace_cmd_summary(rdir, reanalyze);
    }
    if (strcmp(argv[1], "export") == 0) {
        if (argc < 4) {
            fprintf(stderr, "apptrace export: usage: apptrace export <report> <file.zip>\n");
            return 2;
        }
        return apptrace_cmd_export(argv[2], argv[3]);
    }

    fprintf(stderr, "apptrace: unknown command '%s'\n", argv[1]);
    print_usage(stderr);
    return 2;
}
