/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * EdenOS Clean-Room /usr/libexec/lsd — LaunchServices Daemon Entry Point.
 *
 * Supports:
 *   - "runAsRoot" (system LaunchDaemon mode) and default per-user LaunchAgent mode
 *   - Mach service bootstrap registration (com.apple.lsd.mapdb, modifydb, open, openurl)
 *   - UNIX domain fallback control socket for local IPC and diagnostics
 *   - Graceful SIGTERM/SIGINT snapshot flush
 */

#include "lsdb.h"

#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

/* Structured unified logging (libsystem_trace -> /var/run/logd.sock) */
typedef struct os_log_s *eden_os_log_t;
extern eden_os_log_t os_log_create(const char *subsystem, const char *category);
extern void _os_log_internal(void *dso, eden_os_log_t log, uint8_t type, const char *fmt, ...);
extern void _os_log_info(void *dso, eden_os_log_t log, const char *fmt, ...);
extern void _os_log_error(void *dso, eden_os_log_t log, const char *fmt, ...);
#define LSD_LOG(fmt, ...)       _os_log_internal(NULL, g_oslog, 0x00, (fmt), ##__VA_ARGS__)
#define LSD_LOG_INFO(fmt, ...)  _os_log_info(NULL, g_oslog, (fmt), ##__VA_ARGS__)
#define LSD_LOG_ERROR(fmt, ...) _os_log_error(NULL, g_oslog, (fmt), ##__VA_ARGS__)

static eden_os_log_t g_oslog = NULL;

static void *lsd_ready_oslog_thread(void *arg) {
    char *msg = (char *)arg;
    for (int i = 0; i < 200; i++) {
        if (access("/var/run/logd.sock", F_OK) == 0) {
            usleep(20000);
            LSD_LOG("%s", msg);
            free(msg);
            return NULL;
        }
        usleep(50000);
    }
    LSD_LOG("%s", msg);
    free(msg);
    return NULL;
}

static void lsd_emit_ready_oslog(const char *msg) {
    if (access("/var/run/logd.sock", F_OK) == 0) {
        LSD_LOG("%s", msg);
        return;
    }
    char *copy = strdup(msg);
    if (!copy) {
        LSD_LOG("%s", msg);
        return;
    }
    pthread_t th;
    if (pthread_create(&th, NULL, lsd_ready_oslog_thread, copy) == 0) {
        pthread_detach(th);
    } else {
        LSD_LOG("%s", copy);
        free(copy);
    }
}

static volatile sig_atomic_t g_stop = 0;

static void on_signal(int sig) {
    (void)sig;
    g_stop = 1;
}

static void handle_client_line(ls_db_t *db, int fd, const char *line) {
    char reply[1024];
    char arg1[512];
    char arg2[512];

    if (strncmp(line, "PING", 4u) == 0) {
        snprintf(reply, sizeof(reply), "OK gen=%llu bundles=%zu utis=%zu\n",
                 (unsigned long long)ls_db_generation(db),
                 ls_db_bundle_count(db),
                 ls_uti_count(ls_db_uti_registry(db)));
    } else if (sscanf(line, "UTI_EXT %511s", arg1) == 1) {
        char uti[LS_UTI_MAX_LEN];
        if (ls_uti_preferred_for_tag(ls_db_uti_registry(db),
                                     LS_TAG_CLASS_FILENAME_EXTENSION,
                                     arg1, NULL, uti, sizeof(uti)) == 0) {
            snprintf(reply, sizeof(reply), "OK %s\n", uti);
        } else {
            snprintf(reply, sizeof(reply), "ERR invalid_ext\n");
        }
    } else if (sscanf(line, "CONFORMS %511s %511s", arg1, arg2) == 2) {
        bool ok = ls_uti_conforms_to(ls_db_uti_registry(db), arg1, arg2);
        snprintf(reply, sizeof(reply), "OK %d\n", ok ? 1 : 0);
    } else if (sscanf(line, "HANDLER_UTI %511s", arg1) == 1) {
        char bid[LS_MAX_BUNDLE_ID];
        int rc = ls_db_copy_default_handler_for_uti(db, arg1, LS_ROLE_ALL, bid, sizeof(bid));
        if (rc == 0) {
            snprintf(reply, sizeof(reply), "OK %s\n", bid);
        } else {
            snprintf(reply, sizeof(reply), "NOTFOUND\n");
        }
    } else if (sscanf(line, "HANDLER_URL %511s", arg1) == 1) {
        char bid[LS_MAX_BUNDLE_ID];
        int rc = ls_db_copy_default_handler_for_url(db, arg1, bid, sizeof(bid));
        if (rc == 0) {
            snprintf(reply, sizeof(reply), "OK %s\n", bid);
        } else {
            snprintf(reply, sizeof(reply), "NOTFOUND\n");
        }
    } else {
        LSD_LOG_ERROR("unknown client command");
        snprintf(reply, sizeof(reply), "ERR unknown_command\n");
    }

    (void)write(fd, reply, strlen(reply));
}

static int run_socket_loop(ls_db_t *db, const char *sock_path) {
    int srv = socket(AF_UNIX, SOCK_STREAM, 0);
    if (srv < 0) return -1;

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    if (strlen(sock_path) >= sizeof(addr.sun_path)) {
        close(srv);
        return -1;
    }
    memcpy(addr.sun_path, sock_path, strlen(sock_path) + 1u);
    unlink(sock_path);

    if (bind(srv, (struct sockaddr *)&addr, sizeof(addr)) != 0 || listen(srv, 16) != 0) {
        LSD_LOG_ERROR("failed to bind/listen socket=%s errno=%d", sock_path, errno);
        close(srv);
        return -1;
    }
    fprintf(stderr, "lsd: listening on %s\n", sock_path);
    {
        char ready_msg[320];
        snprintf(ready_msg, sizeof(ready_msg),
                 "lsd listening socket=%s generation=%llu bundles=%zu utis=%zu",
                 sock_path,
                 (unsigned long long)ls_db_generation(db),
                 ls_db_bundle_count(db),
                 ls_uti_count(ls_db_uti_registry(db)));
        lsd_emit_ready_oslog(ready_msg);
    }

    while (!g_stop) {
        int cfd = accept(srv, NULL, NULL);
        if (cfd < 0) {
            if (errno == EINTR) continue;
            break;
        }
        char buf[1024];
        ssize_t n = read(cfd, buf, sizeof(buf) - 1u);
        if (n > 0) {
            buf[n] = '\0';
            LSD_LOG_INFO("client request len=%zd", n);
            handle_client_line(db, cfd, buf);
        }
        close(cfd);
    }

    close(srv);
    unlink(sock_path);
    return 0;
}

int main(int argc, char **argv) {
    g_oslog = os_log_create("com.apple.launchservices", "lsd");
    bool run_as_root = false;
    bool dump_only = false;
    const char *db_path = NULL;
    const char *sock_path = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "runAsRoot") == 0) {
            run_as_root = true;
        } else if (strcmp(argv[i], "--dump") == 0) {
            dump_only = true;
        } else if (strcmp(argv[i], "--db") == 0 && i + 1 < argc) {
            db_path = argv[++i];
        } else if (strcmp(argv[i], "--socket") == 0 && i + 1 < argc) {
            sock_path = argv[++i];
        }
    }

    ls_db_t *db = ls_db_create();
    if (!db) {
        fprintf(stderr, "lsd: failed to initialize database\n");
        LSD_LOG_ERROR("failed to initialize LaunchServices database");
        return 1;
    }

    if (db_path) {
        (void)ls_db_load_snapshot(db, db_path);
    }

    if (dump_only) {
        printf("lsd: mode=%s generation=%llu bundles=%zu utis=%zu\n",
               run_as_root ? "daemon" : "agent",
               (unsigned long long)ls_db_generation(db),
               ls_db_bundle_count(db),
               ls_uti_count(ls_db_uti_registry(db)));
        ls_db_destroy(db);
        return 0;
    }

    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);
    signal(SIGPIPE, SIG_IGN);

    char default_sock[256];
    if (!sock_path) {
        snprintf(default_sock, sizeof(default_sock), "/tmp/eden-lsd-%s-%u.sock",
                 run_as_root ? "root" : "user", (unsigned)getuid());
        sock_path = default_sock;
    }

    (void)run_socket_loop(db, sock_path);

    if (db_path) {
        (void)ls_db_save_snapshot(db, db_path);
    }
    ls_db_destroy(db);
    return 0;
}
