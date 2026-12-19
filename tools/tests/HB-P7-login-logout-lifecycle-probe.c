/* SPDX-License-Identifier: MPL-2.0
 * HB-P7-login-logout-lifecycle-probe.c -- Native guest helper for
 * HB-P7-login-logout-lifecycle-gate.sh.
 *
 * Modes:
 *   --cmd <COMMAND>             Send one command to /var/run/eden-loginwindow.sock,
 *                               print reply to stdout, exit 0 if reply starts with "OK ".
 *   --now-ms                    Print monotonic clock in milliseconds.
 *   --user-agent <ready_file>   Run as a persistent gui/<uid> test user process,
 *                               writing pid/uid to <ready_file> and exiting cleanly on SIGTERM.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <errno.h>
#include <time.h>
#include <sys/socket.h>
#include <sys/un.h>

#define LW_SOCK_PATH "/var/run/eden-loginwindow.sock"

static volatile sig_atomic_t g_term = 0;

static void on_term(int sig)
{
    (void)sig;
    g_term = 1;
}

static int do_cmd(const char *cmd)
{
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) {
        fprintf(stderr, "socket failed: %s\n", strerror(errno));
        return 2;
    }
    struct timeval tv = { .tv_sec = 8, .tv_usec = 0 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, LW_SOCK_PATH, sizeof(addr.sun_path) - 1);
    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        fprintf(stderr, "connect(%s) failed: %s\n", LW_SOCK_PATH, strerror(errno));
        close(fd);
        return 2;
    }

    char line[256];
    int n = snprintf(line, sizeof(line), "%s\n", cmd);
    if (n <= 0 || write(fd, line, (size_t)n) != n) {
        fprintf(stderr, "write failed: %s\n", strerror(errno));
        close(fd);
        return 2;
    }

    char reply[512];
    ssize_t r = read(fd, reply, sizeof(reply) - 1);
    close(fd);
    if (r <= 0) {
        fprintf(stderr, "read failed: %s\n", strerror(errno));
        return 2;
    }
    reply[r] = '\0';
    fputs(reply, stdout);
    fflush(stdout);
    return (strncmp(reply, "OK ", 3) == 0 || strcmp(reply, "OK\n") == 0) ? 0 : 1;
}

static int do_now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    long long ms = (long long)ts.tv_sec * 1000LL + (long long)(ts.tv_nsec / 1000000LL);
    printf("%lld\n", ms);
    return 0;
}

static int do_user_agent(const char *ready_path)
{
    signal(SIGTERM, on_term);
    signal(SIGINT, on_term);
    FILE *f = fopen(ready_path, "w");
    if (f) {
        fprintf(f, "pid=%d uid=%u\n", (int)getpid(), (unsigned)getuid());
        fclose(f);
    }
    while (!g_term)
        usleep(50000);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc >= 3 && strcmp(argv[1], "--cmd") == 0)
        return do_cmd(argv[2]);
    if (argc >= 2 && strcmp(argv[1], "--now-ms") == 0)
        return do_now_ms();
    if (argc >= 3 && strcmp(argv[1], "--user-agent") == 0)
        return do_user_agent(argv[2]);

    fprintf(stderr, "Usage: %s --cmd <CMD> | --now-ms | --user-agent <ready_file>\n", argv[0]);
    return 2;
}
