/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

/* Issue #192: QUIC client must verify the server certificate before ready. */
#include "Libraries/Libsystem/libsystem_network/nw_internal.h"
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <Block.h>

void *nw_retain(void *o) {
    return o;
}
void nw_release(void *o) {
    (void)o;
}

/* Must match private sec_protocol_options layout in SecEdenB73Protocol.c */
struct test_sec_opts {
    struct {
        uintptr_t _cfisa;
        uint8_t _cfinfo[4];
    } base;
    uint32_t magic;
    uint16_t min_version;
    uint16_t max_version;
    char *server_name;
    char *alpn;
    char *cert_pem_path;
    char *key_pem_path;
    void *local_identity;
    bool peer_auth_required;
    void *verify_block;
    dispatch_queue_t verify_queue;
};

static int g_fail;
static void check(const char *name, bool ok) {
    printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
    if (!ok)
        g_fail++;
}

static void set_nonblock(int fd) {
    int fl = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, fl | O_NONBLOCK);
}

typedef enum {
    MODE_DEFAULT,
    MODE_REJECT,
    MODE_ACCEPT,
    MODE_ACCEPT_DOUBLE,
    MODE_REJECT_DOUBLE,
    MODE_LATE_ACCEPT,
    MODE_LATE_ACCEPT_DOUBLE,
    MODE_LATE_REJECT,
    MODE_LATE_REJECT_DOUBLE,
    MODE_TIMEOUT_ANSWER,
    MODE_TIMEOUT_DOUBLE_ANSWER,
} verify_mode_t;
static atomic_int g_block_calls;
static atomic_int g_late_calls;
static atomic_int g_cready, g_cfailed, g_sready;
typedef void (^test_complete_t)(bool);
typedef void (^test_verify_t)(sec_protocol_metadata_t, void *, test_complete_t);

static int run_handshake(const char *crt, const char *key, verify_mode_t mode, bool *out_ready,
                         bool *out_failed) {
    int sfd = socket(AF_INET, SOCK_DGRAM, 0);
    int cfd = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in saddr = {0}, caddr = {0};
    saddr.sin_family = AF_INET;
    saddr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    saddr.sin_port = 0;
    bind(sfd, (struct sockaddr *)&saddr, sizeof(saddr));
    socklen_t sl = sizeof(saddr), cl = sizeof(caddr);
    getsockname(sfd, (struct sockaddr *)&saddr, &sl);
    connect(cfd, (struct sockaddr *)&saddr, sizeof(saddr));
    getsockname(cfd, (struct sockaddr *)&caddr, &cl);
    set_nonblock(sfd);
    set_nonblock(cfd);

    dispatch_queue_t q = dispatch_queue_create("quit.test", DISPATCH_QUEUE_SERIAL);
    char alpn_srv[] = "eden-quic";
    char alpn_cli[] = "eden-quic";
    char sni_srv[] = "localhost", sni_cli[] = "localhost";
    struct test_sec_opts *so_srv = calloc(1, sizeof(*so_srv));
    struct test_sec_opts *so_cli = calloc(1, sizeof(*so_cli));
    so_srv->magic = 0x4237334Fu;
    so_srv->min_version = 0x0304;
    so_srv->max_version = 0x0304;
    so_srv->server_name = sni_srv;
    so_srv->alpn = alpn_srv;
    so_srv->cert_pem_path = (char *)crt;
    so_srv->key_pem_path = (char *)key;
    so_srv->peer_auth_required = false;
    so_cli->magic = 0x4237334Fu;
    so_cli->min_version = 0x0304;
    so_cli->max_version = 0x0304;
    so_cli->server_name = sni_cli;
    so_cli->alpn = alpn_cli;
    so_cli->peer_auth_required = false;
    if (mode != MODE_DEFAULT) {
        bool accept = (mode == MODE_ACCEPT || mode == MODE_ACCEPT_DOUBLE ||
                       mode == MODE_LATE_ACCEPT || mode == MODE_LATE_ACCEPT_DOUBLE ||
                       mode == MODE_TIMEOUT_ANSWER || mode == MODE_TIMEOUT_DOUBLE_ANSWER);
        bool late = (mode == MODE_LATE_ACCEPT || mode == MODE_LATE_ACCEPT_DOUBLE ||
                     mode == MODE_LATE_REJECT || mode == MODE_LATE_REJECT_DOUBLE ||
                     mode == MODE_TIMEOUT_ANSWER || mode == MODE_TIMEOUT_DOUBLE_ANSWER);
        bool duplicate = (mode == MODE_ACCEPT_DOUBLE || mode == MODE_REJECT_DOUBLE ||
                          mode == MODE_LATE_ACCEPT_DOUBLE || mode == MODE_LATE_REJECT_DOUBLE ||
                          mode == MODE_TIMEOUT_DOUBLE_ANSWER);
        uint64_t delay_ns = (mode == MODE_TIMEOUT_ANSWER || mode == MODE_TIMEOUT_DOUBLE_ANSWER)
                                ? 700000000ULL
                                : 50000000ULL;
        test_verify_t vb = ^(sec_protocol_metadata_t meta, void *trust, test_complete_t complete) {
            (void)meta;
            (void)trust;
            atomic_fetch_add(&g_block_calls, 1);
            if (!late) {
                complete(accept);
                if (duplicate)
                    complete(!accept);
                return;
            }
            test_complete_t copied = (test_complete_t)Block_copy(complete);
            dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)delay_ns),
                           dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0), ^{
                               copied(accept);
                               if (duplicate)
                                   copied(!accept);
                               atomic_fetch_add(&g_late_calls, 1);
                               Block_release(copied);
                           });
        };
        so_cli->verify_block = (void *)Block_copy(vb);
    }
    struct nw_protocol_options_s opts_srv = {0}, opts_cli = {0};
    opts_srv.proto_id = 6;
    opts_srv.sec_opts = (sec_protocol_options_t)so_srv;
    opts_cli.proto_id = 6;
    opts_cli.sec_opts = (sec_protocol_options_t)so_cli;

    atomic_store(&g_cready, 0);
    atomic_store(&g_cfailed, 0);
    atomic_store(&g_sready, 0);
    nw_quic_ready_cb_t rcb_s = (nw_quic_ready_cb_t) ^ (int32_t err, nw_error_domain_t dom) {
        (void)err;
        (void)dom;
        atomic_store(&g_sready, 1);
    };
    nw_quic_data_cb_t dcb =
        (nw_quic_data_cb_t) ^ (uint64_t sid, const uint8_t *data, size_t len, bool fin) {
            (void)sid;
            (void)data;
            (void)len;
            (void)fin;
        };
    nw_quic_ready_cb_t rcb_c = (nw_quic_ready_cb_t) ^ (int32_t err, nw_error_domain_t dom) {
        (void)dom;
        if (err == 0)
            atomic_store(&g_cready, 1);
        else
            atomic_store(&g_cfailed, 1);
    };

    nw_quic_session_t *cq =
        _nw_quic_client_create(cfd, (struct sockaddr *)&caddr, cl, (struct sockaddr *)&saddr, sl,
                               "localhost", &opts_cli, q, rcb_c, dcb);
    nw_quic_session_t *sq = NULL;
    if (!cq) {
        fprintf(stderr, "client create failed\n");
        return 1;
    }
    _nw_quic_start(cq);

    unsigned char buf[4096];
    for (int i = 0; i < 400 && !atomic_load(&g_cready) && !atomic_load(&g_cfailed); i++) {
        for (;;) {
            struct sockaddr_in from = {0};
            socklen_t fl = sizeof(from);
            ssize_t n = recvfrom(sfd, buf, sizeof(buf), 0, (struct sockaddr *)&from, &fl);
            if (n <= 0)
                break;
            if (!sq) {
                sq = _nw_quic_server_accept(sfd, (struct sockaddr *)&saddr, sl,
                                            (struct sockaddr *)&from, fl, buf, (size_t)n, &opts_srv,
                                            q, rcb_s, dcb);
            } else {
                _nw_quic_feed_packet(sq, buf, (size_t)n, (struct sockaddr *)&from, fl);
            }
        }
        for (;;) {
            ssize_t n = recv(cfd, buf, sizeof(buf), 0);
            if (n <= 0)
                break;
            _nw_quic_feed_packet(cq, buf, (size_t)n, (struct sockaddr *)&saddr, sl);
        }
        usleep(5000);
    }
    *out_ready = atomic_load(&g_cready) != 0;
    *out_failed = atomic_load(&g_cfailed) != 0;
    if (sq)
        _nw_quic_destroy(sq);
    _nw_quic_destroy(cq);
    dispatch_sync(q, ^{
                  });
    dispatch_release(q);
    close(sfd);
    close(cfd);
    if (so_cli->verify_block)
        Block_release((void *)so_cli->verify_block);
    free(so_srv);
    free(so_cli);
    return 0;
}

static int run_mode(const char *crt, const char *key, verify_mode_t mode, bool expect_ready,
                    bool expect_failed, const char *name) {
    bool ready = false, failed = false;
    atomic_store(&g_block_calls, 0);
    if (run_handshake(crt, key, mode, &ready, &failed) != 0)
        return 1;
    check(name, ready == expect_ready && failed == expect_failed);
    return 0;
}

int main(int argc, char **argv) {
    const char *crt = argc >= 3 ? argv[1] : getenv("QUIC_TEST_CERT");
    const char *key = argc >= 4 ? argv[2] : getenv("QUIC_TEST_KEY");
    if (!crt || !key)
        return 2;
    if (run_mode(crt, key, MODE_DEFAULT, false, true, "default_self_signed_rejected") != 0)
        return 2;
    if (run_mode(crt, key, MODE_REJECT, false, true, "verify_block_reject") != 0)
        return 2;
    check("verify_block_reject_called", atomic_load(&g_block_calls) == 1);
    if (run_mode(crt, key, MODE_ACCEPT, true, false, "verify_block_accept") != 0)
        return 2;
    check("verify_block_accept_called", atomic_load(&g_block_calls) == 1);
    if (run_mode(crt, key, MODE_ACCEPT_DOUBLE, true, false, "verify_block_accept_double") != 0)
        return 2;
    check("verify_block_accept_double_called", atomic_load(&g_block_calls) == 1);
    if (run_mode(crt, key, MODE_REJECT_DOUBLE, false, true, "verify_block_reject_double") != 0)
        return 2;
    check("verify_block_reject_double_called", atomic_load(&g_block_calls) == 1);
    if (run_mode(crt, key, MODE_LATE_ACCEPT, true, false, "verify_block_late_accept") != 0)
        return 2;
    check("verify_block_late_accept_called", atomic_load(&g_block_calls) == 1);
    if (run_mode(crt, key, MODE_LATE_ACCEPT_DOUBLE, true, false,
                 "verify_block_late_accept_double") != 0)
        return 2;
    check("verify_block_late_accept_double_called", atomic_load(&g_block_calls) == 1);
    if (run_mode(crt, key, MODE_LATE_REJECT, false, true, "verify_block_late_reject") != 0)
        return 2;
    check("verify_block_late_reject_called", atomic_load(&g_block_calls) == 1);
    if (run_mode(crt, key, MODE_LATE_REJECT_DOUBLE, false, true,
                 "verify_block_late_reject_double") != 0)
        return 2;
    check("verify_block_late_reject_double_called", atomic_load(&g_block_calls) == 1);
    atomic_store(&g_late_calls, 0);
    if (run_mode(crt, key, MODE_TIMEOUT_ANSWER, false, true, "verify_block_timeout_fails") != 0)
        return 2;
    for (int i = 0; i < 200 && atomic_load(&g_late_calls) < 1; i++)
        usleep(10000);
    check("verify_block_late_answer_after_timeout_safe",
          atomic_load(&g_block_calls) == 1 && atomic_load(&g_late_calls) == 1);
    atomic_store(&g_late_calls, 0);
    if (run_mode(crt, key, MODE_TIMEOUT_DOUBLE_ANSWER, false, true,
                 "verify_block_timeout_double_answer_fails") != 0)
        return 2;
    for (int i = 0; i < 200 && atomic_load(&g_late_calls) < 1; i++)
        usleep(10000);
    check("verify_block_double_answer_after_timeout_safe",
          atomic_load(&g_block_calls) == 1 && atomic_load(&g_late_calls) == 1);
    printf("quic_peer_trust_test fails=%d\n", g_fail);
    return g_fail ? 1 : 0;
}
