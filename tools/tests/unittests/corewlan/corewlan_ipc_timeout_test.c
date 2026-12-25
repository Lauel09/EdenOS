/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * corewlan_ipc_timeout_test.c -- Host unit test for CoreWLANIPC.h bounded
 * socket timeouts and non-optimizable passphrase memory wiping.
 */

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include "../../../../Frameworks/CoreWLAN/CoreWLANIPC.h"

static int g_fails = 0;

#define CHECK(cond, msg)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL: %s (line %d)\n", (msg), __LINE__);                              \
            g_fails++;                                                                             \
        }                                                                                          \
    } while (0)

static uint64_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000u + (uint64_t)(ts.tv_nsec / 1000000L);
}

static void test_timeout_table(void) {
    uint32_t send_ms = 0;
    uint32_t recv_ms = 0;

    cw_timeout_ms_for_op(1u, &send_ms, &recv_ms);
    CHECK(send_ms == CW_IPC_SEND_TIMEOUT_MS, "fast op send timeout");
    CHECK(recv_ms == CW_IPC_RECV_TIMEOUT_MS, "fast op recv timeout");

    cw_timeout_ms_for_op(CW_IPC_OP_SCAN_NUM, &send_ms, &recv_ms);
    CHECK(send_ms == CW_IPC_SEND_TIMEOUT_MS, "scan send timeout");
    CHECK(recv_ms == CW_IPC_LONG_RECV_TIMEOUT_MS, "scan long recv timeout");

    cw_timeout_ms_for_op(CW_IPC_OP_ASSOCIATE_NUM, &send_ms, &recv_ms);
    CHECK(recv_ms == CW_IPC_LONG_RECV_TIMEOUT_MS, "assoc long recv timeout");

    CHECK(cw_socket_set_timeouts(-1, 100u, 100u) == -1, "reject bad fd");
    CHECK(cw_socket_set_timeouts(0, 0u, 100u) == -1, "reject zero send_ms");
    CHECK(cw_socket_set_timeouts(0, 100u, 0u) == -1, "reject zero recv_ms");
}

static void test_stalled_peer_times_out(void) {
    int sv[2] = {-1, -1};
    CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0, "socketpair");
    if (sv[0] < 0 || sv[1] < 0)
        return;

    CHECK(cw_socket_set_timeouts(sv[0], 150u, 150u) == 0, "set socket timeouts");

    uint8_t probe[4] = {1, 2, 3, 4};
    int io_err = 0;
    CHECK(cw_write_exact_fd(sv[0], probe, sizeof(probe), &io_err) == 0, "write to peer");

    uint8_t reply[4] = {0};
    uint64_t t0 = now_ms();
    int rc = cw_read_exact_fd(sv[0], reply, sizeof(reply), &io_err);
    uint64_t elapsed = now_ms() - t0;

    CHECK(rc == -1, "read from silent peer fails");
    CHECK(io_err == ETIMEDOUT, "stalled peer maps to ETIMEDOUT");
    CHECK(elapsed >= 100u && elapsed < 1500u, "read returns promptly after configured timeout");

    /* Closing peer cleanly produces ECONNRESET rather than hang. */
    close(sv[1]);
    io_err = 0;
    rc = cw_read_exact_fd(sv[0], reply, sizeof(reply), &io_err);
    CHECK(rc == -1, "read after peer close fails");
    CHECK(io_err == ECONNRESET, "peer close maps to ECONNRESET");

    close(sv[0]);
}

static void test_secure_zero(void) {
    char secret[64];
    memset(secret, 'S', sizeof(secret));
    cw_secure_zero(secret, sizeof(secret));

    int non_zero = 0;
    volatile const unsigned char *vp = (volatile const unsigned char *)secret;
    for (size_t i = 0; i < sizeof(secret); i++) {
        if (vp[i] != 0)
            non_zero++;
    }
    CHECK(non_zero == 0, "cw_secure_zero clears entire buffer");
}

int main(void) {
    test_timeout_table();
    test_stalled_peer_times_out();
    test_secure_zero();
    printf("corewlan_ipc_timeout_test: FAILS=%d\n", g_fails);
    return g_fails ? 1 : 0;
}
