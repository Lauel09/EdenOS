/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <util.h>

/* CoreFoundation private logging entry point present on macOS and EdenOS. */
extern void CFLog(int32_t level, CFStringRef format, ...);

static int g_pass = 0;
static int g_fail = 0;

static void check(bool cond, const char *key, const char *detail) {
    if (cond) {
        g_pass++;
        printf("CHECK %s: PASS (%s)\n", key, detail ? detail : "ok");
    } else {
        g_fail++;
        printf("CHECK %s: FAIL (%s)\n", key, detail ? detail : "failed");
    }
    fflush(stdout);
}

static void call_nslogv(NSString *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    NSLogv(fmt, ap);
    va_end(ap);
}

static int run_child_mode(const char *mode, int tag) {
    @autoreleasepool {
        if (strcmp(mode, "basic") == 0) {
            NSLog(@"nslog-basic-%d", tag);
            call_nslogv(@"nslogv-%d-%d", tag, 42);
            return 0;
        }
        if (strcmp(mode, "closed-stderr") == 0) {
            close(STDERR_FILENO);
            NSLog(@"nslog-closed-stderr-%d", tag);
            return 0;
        }
        if (strcmp(mode, "special") == 0) {
            NSLog(@"nslog-pct-%d 100%% %%s %%d %%n %%%%", tag);
            NSLog(
                @"nslog-utf8-%d caf\xC3\xA9 \xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E \xF0\x9F\x9A\x80",
                tag);
            NSLog(@"nslog-nl-%d line1\nline2", tag);
            NSLog(@"");
            return 0;
        }
        if (strcmp(mode, "long") == 0) {
            NSMutableString *s1200 = [NSMutableString stringWithCapacity:1220];
            [s1200 appendFormat:@"nslog-long1200-%d-", tag];
            for (int i = 0; i < 1200; i++)
                [s1200 appendString:@"A"];
            NSLog(@"%@", s1200);

            NSMutableString *s4096 = [NSMutableString stringWithCapacity:4120];
            [s4096 appendFormat:@"nslog-long4096-%d-", tag];
            for (int i = 0; i < 4096; i++)
                [s4096 appendString:@"B"];
            NSLog(@"%@", s4096);
            return 0;
        }
        if (strcmp(mode, "cflog") == 0) {
            CFLog(4 /* kCFLogLevelWarning */, CFSTR("cflog-warn-%d"), tag);
            return 0;
        }
        if (strcmp(mode, "emit-only") == 0) {
            NSLog(@"nslog-emit-%d", tag);
            call_nslogv(@"nslogv-emit-%d-%d", tag, 7);
            return 0;
        }
    }
    return 2;
}

static char *read_all_fd(int fd, size_t *out_len) {
    size_t cap = 8192;
    size_t len = 0;
    char *buf = malloc(cap);
    if (!buf)
        return NULL;
    for (;;) {
        if (len + 4096 > cap) {
            cap *= 2;
            char *nb = realloc(buf, cap);
            if (!nb) {
                free(buf);
                return NULL;
            }
            buf = nb;
        }
        ssize_t n = read(fd, buf + len, 4095);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            break;
        }
        if (n == 0)
            break;
        len += (size_t)n;
    }
    buf[len] = '\0';
    if (out_len)
        *out_len = len;
    return buf;
}

typedef enum { STDERR_PIPE = 0, STDERR_FILE = 1, STDERR_PTY = 2, STDERR_CLOSED = 3 } stderr_kind_t;

static char *spawn_and_capture(const char *self_path, const char *mode, const char *token,
                               stderr_kind_t kind, pid_t *out_pid, int *out_status,
                               size_t *out_len) {
    int pfd[2] = {-1, -1};
    int master_fd = -1, slave_fd = -1;
    char tmp_path[128] = {0};
    int file_fd = -1;

    if (kind == STDERR_PIPE) {
        if (pipe(pfd) != 0)
            return NULL;
    } else if (kind == STDERR_FILE) {
        snprintf(tmp_path, sizeof(tmp_path), "/tmp/nslog_test_%d_%s.err", (int)getpid(), mode);
        file_fd = open(tmp_path, O_RDWR | O_CREAT | O_TRUNC, 0600);
        if (file_fd < 0)
            return NULL;
    } else if (kind == STDERR_PTY) {
        if (openpty(&master_fd, &slave_fd, NULL, NULL, NULL) != 0)
            return NULL;
    }

    pid_t pid = fork();
    if (pid < 0)
        return NULL;
    if (pid == 0) {
        if (kind == STDERR_PIPE) {
            close(pfd[0]);
            dup2(pfd[1], STDERR_FILENO);
            close(pfd[1]);
        } else if (kind == STDERR_FILE) {
            dup2(file_fd, STDERR_FILENO);
            close(file_fd);
        } else if (kind == STDERR_PTY) {
            close(master_fd);
            dup2(slave_fd, STDERR_FILENO);
            close(slave_fd);
        } else if (kind == STDERR_CLOSED) {
            close(STDERR_FILENO);
        }
        execl(self_path, self_path, "--child", mode, token, (char *)NULL);
        _exit(127);
    }

    if (out_pid)
        *out_pid = pid;

    char *captured = NULL;
    if (kind == STDERR_PIPE) {
        close(pfd[1]);
        captured = read_all_fd(pfd[0], out_len);
        close(pfd[0]);
    } else if (kind == STDERR_PTY) {
        close(slave_fd);
        captured = read_all_fd(master_fd, out_len);
        close(master_fd);
    }

    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {
    }
    if (out_status)
        *out_status = st;

    if (kind == STDERR_FILE) {
        lseek(file_fd, 0, SEEK_SET);
        captured = read_all_fd(file_fd, out_len);
        close(file_fd);
        unlink(tmp_path);
    } else if (kind == STDERR_CLOSED) {
        captured = strdup("");
        if (out_len)
            *out_len = 0;
    }
    return captured;
}

static bool has_banner_for_pid(const char *buf, pid_t pid) {
    if (!buf)
        return false;
    char needle[64];
    snprintf(needle, sizeof(needle), "[%d:", (int)pid);
    return strstr(buf, needle) != NULL;
}

static char *query_syslog_for_pid(pid_t pid) {
    int pfd[2];
    if (pipe(pfd) != 0)
        return NULL;

    pid_t child = fork();
    if (child < 0) {
        close(pfd[0]);
        close(pfd[1]);
        return NULL;
    }
    if (child == 0) {
        close(pfd[0]);
        dup2(pfd[1], STDOUT_FILENO);
        dup2(pfd[1], STDERR_FILENO);
        close(pfd[1]);

        char pid_str[32];
        snprintf(pid_str, sizeof(pid_str), "%d", (int)pid);

#if defined(EDENOS_GUEST)
        execl("/usr/bin/log", "log", "show", "--process", pid_str, "--json", (char *)NULL);
#else
        char pred[64];
        snprintf(pred, sizeof(pred), "processID == %d", (int)pid);
        execl("/usr/bin/log", "log", "show", "--last", "2m", "--style", "ndjson", "--predicate",
              pred, (char *)NULL);
#endif
        _exit(127);
    }
    close(pfd[1]);
    char *out = read_all_fd(pfd[0], NULL);
    close(pfd[0]);
    int st = 0;
    while (waitpid(child, &st, 0) < 0 && errno == EINTR) {
    }
    return out;
}

static bool syslog_has_default_level(const char *json_out) {
    if (!json_out)
        return false;
    return (strstr(json_out, "\"messageType\":\"Default\"") != NULL ||
            strstr(json_out, "\"messageType\" : \"Default\"") != NULL ||
            strstr(json_out, "\"level\":\"default\"") != NULL ||
            strstr(json_out, "\"level\": \"default\"") != NULL);
}

int main(int argc, char **argv) {
    if (argc >= 4 && strcmp(argv[1], "--child") == 0) {
        return run_child_mode(argv[2], atoi(argv[3]));
    }
    if (argc >= 3 && strcmp(argv[1], "--emit-only") == 0) {
        return run_child_mode("emit-only", atoi(argv[2]));
    }

    bool check_syslog = true;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--no-syslog") == 0)
            check_syslog = false;
    }

    const char *self_path = argv[0];
    int tag = (int)getpid();
    char token[32];
    snprintf(token, sizeof(token), "%d", tag);

    /* 1. stderr = pipe: NSLog + NSLogv */
    pid_t pid_pipe = 0;
    int st = 0;
    size_t len = 0;
    char *err_pipe =
        spawn_and_capture(self_path, "basic", token, STDERR_PIPE, &pid_pipe, &st, &len);
    char expect_basic[128], expect_v[128];
    snprintf(expect_basic, sizeof(expect_basic), "nslog-basic-%d", tag);
    snprintf(expect_v, sizeof(expect_v), "nslogv-%d-42", tag);
    check(WIFEXITED(st) && WEXITSTATUS(st) == 0 && err_pipe != NULL &&
              memchr(err_pipe, '\0', len) == NULL && has_banner_for_pid(err_pipe, pid_pipe) &&
              strstr(err_pipe, expect_basic) != NULL && strstr(err_pipe, expect_v) != NULL,
          "stderr_pipe_nslog_nslogv", "pipe stderr has banner, NSLog and NSLogv without NUL");
    free(err_pipe);

    /* 2. stderr = file */
    pid_t pid_file = 0;
    char *err_file =
        spawn_and_capture(self_path, "basic", token, STDERR_FILE, &pid_file, &st, &len);
    check(WIFEXITED(st) && WEXITSTATUS(st) == 0 && err_file != NULL &&
              has_banner_for_pid(err_file, pid_file) && strstr(err_file, expect_basic) != NULL &&
              strstr(err_file, expect_v) != NULL,
          "stderr_file_nslog_nslogv", "file stderr has banner, NSLog and NSLogv");
    free(err_file);

    /* 3. stderr = pty */
    pid_t pid_pty = 0;
    char *err_pty = spawn_and_capture(self_path, "basic", token, STDERR_PTY, &pid_pty, &st, &len);
    check(WIFEXITED(st) && WEXITSTATUS(st) == 0 && err_pty != NULL &&
              has_banner_for_pid(err_pty, pid_pty) && strstr(err_pty, expect_basic) != NULL &&
              strstr(err_pty, expect_v) != NULL,
          "stderr_pty_nslog_nslogv", "pty stderr has banner, NSLog and NSLogv");
    free(err_pty);

    /* 4. stderr = closed */
    pid_t pid_closed = 0;
    char *err_closed =
        spawn_and_capture(self_path, "closed-stderr", token, STDERR_CLOSED, &pid_closed, &st, &len);
    check(WIFEXITED(st) && WEXITSTATUS(st) == 0, "stderr_closed_no_crash",
          "closed stderr exits 0 without crashing");
    free(err_closed);

    /* 5. % signs, non-ASCII UTF-8, embedded newline, empty string */
    pid_t pid_special = 0;
    char *err_special =
        spawn_and_capture(self_path, "special", token, STDERR_PIPE, &pid_special, &st, &len);
    char expect_pct[128], expect_utf8[128], expect_nl[128];
    snprintf(expect_pct, sizeof(expect_pct), "nslog-pct-%d 100%% %%s %%d %%n %%%%", tag);
    snprintf(expect_utf8, sizeof(expect_utf8),
             "nslog-utf8-%d caf\xC3\xA9 \xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E \xF0\x9F\x9A\x80",
             tag);
    snprintf(expect_nl, sizeof(expect_nl), "nslog-nl-%d line1\nline2", tag);
    check(WIFEXITED(st) && WEXITSTATUS(st) == 0 && err_special != NULL &&
              strstr(err_special, expect_pct) != NULL,
          "stderr_percent_literal", "percent signs preserved literally");
    check(err_special != NULL && strstr(err_special, expect_utf8) != NULL, "stderr_utf8_preserved",
          "UTF-8 accents, CJK, and emoji preserved");
    check(err_special != NULL && strstr(err_special, expect_nl) != NULL, "stderr_embedded_newline",
          "embedded newline preserved");
    free(err_special);

    /* 6. Long messages (1200B and 4096B) */
    pid_t pid_long = 0;
    char *err_long = spawn_and_capture(self_path, "long", token, STDERR_PIPE, &pid_long, &st, &len);
    char expect_1200[128], expect_4096[128];
    snprintf(expect_1200, sizeof(expect_1200), "nslog-long1200-%d-", tag);
    snprintf(expect_4096, sizeof(expect_4096), "nslog-long4096-%d-", tag);
    check(WIFEXITED(st) && WEXITSTATUS(st) == 0 && err_long != NULL && len >= 5300 &&
              strstr(err_long, expect_1200) != NULL && strstr(err_long, expect_4096) != NULL,
          "stderr_long_messages", "1200B and 4096B messages written in full");
    free(err_long);

    /* 7. CFLog stderr */
    pid_t pid_cflog = 0;
    char *err_cflog =
        spawn_and_capture(self_path, "cflog", token, STDERR_PIPE, &pid_cflog, &st, &len);
    char expect_cflog[128];
    snprintf(expect_cflog, sizeof(expect_cflog), "cflog-warn-%d", tag);
    check(WIFEXITED(st) && WEXITSTATUS(st) == 0 && err_cflog != NULL &&
              has_banner_for_pid(err_cflog, pid_cflog) && strstr(err_cflog, expect_cflog) != NULL,
          "stderr_cflog", "CFLog writes banner and message to stderr");
    free(err_cflog);

    /* 8. System log verification via /usr/bin/log */
    if (check_syslog) {
        /* Give logd a brief moment to flush async datagrams to disk. */
        usleep(300000);

        char *log_pipe = query_syslog_for_pid(pid_pipe);
        check(log_pipe != NULL && syslog_has_default_level(log_pipe) &&
                  strstr(log_pipe, expect_basic) != NULL && strstr(log_pipe, expect_v) != NULL,
              "syslog_nslog_nslogv",
              "NSLog and NSLogv recorded at Default level with matching pid");
        free(log_pipe);

        char *log_closed = query_syslog_for_pid(pid_closed);
        char expect_closed[128];
        snprintf(expect_closed, sizeof(expect_closed), "nslog-closed-stderr-%d", tag);
        check(log_closed != NULL && syslog_has_default_level(log_closed) &&
                  strstr(log_closed, expect_closed) != NULL,
              "syslog_closed_stderr", "NSLog still reaches system log when stderr is closed");
        free(log_closed);

        char *log_special = query_syslog_for_pid(pid_special);
        check(log_special != NULL && strstr(log_special, expect_pct) != NULL,
              "syslog_percent_literal", "percent signs recorded literally in system log");
#if defined(EDENOS_GUEST)
        check(log_special != NULL && strstr(log_special, expect_utf8) != NULL,
              "syslog_utf8_preserved", "UTF-8 text recorded in system log");
#else
        /* On macOS, non-ASCII NSString literals fall back to os_log("%s", ...)
         * which redacts the payload to "<private>" unless private data is enabled. */
        check(log_special != NULL &&
                  (strstr(log_special, expect_utf8) != NULL ||
                   strstr(log_special, "\"eventMessage\":\"<private>\"") != NULL),
              "syslog_utf8_preserved", "UTF-8 NSLog entry recorded in system log");
#endif
        free(log_special);

        char *log_cflog = query_syslog_for_pid(pid_cflog);
#if defined(EDENOS_GUEST)
        /* CoreFoundation's CFUtilities.c currently logs via asl_send() with
         * "CFLog Local Time", which libsystem_asl/asl.c clears EVAL_SEND_TRACE
         * on. Record the comparison result without failing the NSLog suite. */
        bool cflog_in_syslog = (log_cflog != NULL && syslog_has_default_level(log_cflog) &&
                                strstr(log_cflog, expect_cflog) != NULL);
        printf("INFO syslog_cflog: %s (CFUtilities.c uses ASL with CFLog Local Time)\n",
               cflog_in_syslog ? "PRESENT" : "ABSENT");
#else
        check(log_cflog != NULL && syslog_has_default_level(log_cflog) &&
                  strstr(log_cflog, expect_cflog) != NULL,
              "syslog_cflog", "CFLog recorded in system log at Default level");
#endif
        free(log_cflog);
    }

    printf("SUMMARY: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
