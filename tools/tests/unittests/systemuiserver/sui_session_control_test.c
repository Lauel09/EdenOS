/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Host unit test for SystemUIServer's loginwindow control-socket client.
 */

#include "SUISessionControl.h"

#include <assert.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

static void make_server(int *out_fd, char *path, size_t path_sz) {
    char dir[] = "/tmp/eden-sui-session.XXXXXX";
    assert(mkdtemp(dir) != NULL);
    snprintf(path, path_sz, "%s/control.sock", dir);
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    assert(fd >= 0);
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, path, sizeof(addr.sun_path) - 1);
    assert(bind(fd, (struct sockaddr *)&addr, sizeof(addr)) == 0);
    assert(listen(fd, 1) == 0);
    *out_fd = fd;
}

static void server_once(int listen_fd, const char *reply, char *got_cmd, size_t got_sz) {
    int cfd = accept(listen_fd, NULL, NULL);
    assert(cfd >= 0);
    char buf[256];
    memset(buf, 0, sizeof(buf));
    ssize_t n = read(cfd, buf, sizeof(buf) - 1);
    assert(n > 0);
    if (got_cmd && got_sz > 0)
        snprintf(got_cmd, got_sz, "%s", buf);
    if (reply != NULL)
        assert(write(cfd, reply, strlen(reply)) == (ssize_t)strlen(reply));
    close(cfd);
}

static void run_command_case(const char *cmd, const char *server_reply, int expect_rc,
                             const char *expect_cmd_line, const char *expect_reply_prefix) {
    int lfd;
    char path[256];
    make_server(&lfd, path, sizeof(path));

    pid_t pid = fork();
    assert(pid >= 0);
    if (pid == 0) {
        char reply[160];
        int rc = SUISessionSendCommand(path, cmd, reply, sizeof(reply));
        if (rc != expect_rc) {
            fprintf(stderr, "case '%s': rc=%d expected=%d reply='%s'\n", cmd, rc, expect_rc,
                    reply);
            _exit(2);
        }
        if (expect_reply_prefix && strncmp(reply, expect_reply_prefix,
                                           strlen(expect_reply_prefix)) != 0) {
            fprintf(stderr, "case '%s': reply='%s' expected prefix '%s'\n", cmd, reply,
                    expect_reply_prefix);
            _exit(3);
        }
        _exit(0);
    }

    char got[256] = "";
    server_once(lfd, server_reply, got, sizeof(got));
    int status = 0;
    assert(waitpid(pid, &status, 0) == pid);
    assert(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    if (expect_cmd_line != NULL) {
        char want[256];
        snprintf(want, sizeof(want), "%s\n", expect_cmd_line);
        assert(strcmp(got, want) == 0);
    }
    close(lfd);
    unlink(path);
}

static void test_command_success_and_errors(void) {
    run_command_case("RESTART", "OK restarting\n", 0, "RESTART", "OK restarting");
    run_command_case("SHUTDOWN", "OK shutting_down\n", 0, "SHUTDOWN", "OK shutting_down");
    run_command_case("LOGOUT", "OK logging_out\n", 0, "LOGOUT", "OK logging_out");

    /* Daemon refusal: ERR is reported as failure and reply is still returned. */
    run_command_case("RESTART", "ERR busy\n", -1, "RESTART", "ERR busy");

    /* Only an exact "OK" token is accepted, not any word starting with OK. */
    run_command_case("RESTART", "OKAY\n", -1, "RESTART", "OKAY");

    /* Empty reply / dropped connection fails. */
    run_command_case("SHUTDOWN", NULL, -1, "SHUTDOWN", "");

    /* Invalid arguments never touch the socket. */
    char reply[64];
    assert(SUISessionSendCommand(NULL, "RESTART", reply, sizeof(reply)) == -1);
    assert(SUISessionSendCommand("", "RESTART", reply, sizeof(reply)) == -1);
    assert(SUISessionSendCommand("/tmp/eden-no-such-sock", NULL, reply, sizeof(reply)) == -1);
    assert(SUISessionSendCommand("/tmp/eden-no-such-sock", "", reply, sizeof(reply)) == -1);

    /* Missing socket gives a clean failure with an empty reply. */
    snprintf(reply, sizeof(reply), "stale");
    assert(SUISessionSendCommand("/tmp/eden-no-such-sock-166", "LOGOUT", reply, sizeof(reply)) ==
           -1);
    assert(reply[0] == '\0');
    printf("[PASS] test_command_success_and_errors\n");
}

int main(void) {
    test_command_success_and_errors();
    printf("PASS: sui_session_control_test\n");
    return 0;
}
