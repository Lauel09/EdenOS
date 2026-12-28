/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

/* Issue #192: waiting QUIC receives must not observe data until peer verification accepts. */
#include "nw_internal.h"
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <Block.h>
#include <dispatch/dispatch.h>

#include "../../../../Libraries/Libsystem/libsystem_network/nw_connection.c"

/* Public Network prototypes implemented by nw_core.c (not declared in nw_internal.h). */
nw_parameters_t nw_parameters_create(void);
nw_protocol_options_t nw_udp_create_options(void);
void nw_protocol_stack_set_transport_protocol(nw_protocol_stack_t stack,
                                              nw_protocol_options_t options);
void nw_protocol_stack_prepend_application_protocol(nw_protocol_stack_t stack,
                                                    nw_protocol_options_t options);
nw_error_domain_t nw_error_get_error_domain(nw_error_t error);
int32_t nw_error_get_error_code(nw_error_t error);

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

typedef void (^test_complete_t)(bool);
typedef void (^test_verify_t)(sec_protocol_metadata_t, void *, test_complete_t);

/* Unused network subsystems linked by nw_connection.c. */
nw_he_race_t *_nw_he_start(const char *hostname, uint16_t port, bool is_udp,
                           nw_protocol_options_t tcp_opts, bool reuse_local, dispatch_queue_t queue,
                           nw_he_completion_t completion) {
    (void)hostname;
    (void)port;
    (void)is_udp;
    (void)tcp_opts;
    (void)reuse_local;
    (void)queue;
    (void)completion;
    return NULL;
}
void _nw_he_cancel(nw_he_race_t *race) {
    (void)race;
}
nw_bonjour_reg_t *_nw_bonjour_register(nw_advertise_descriptor_t desc, uint16_t port,
                                       dispatch_queue_t queue) {
    (void)desc;
    (void)port;
    (void)queue;
    return NULL;
}
void _nw_bonjour_unregister(nw_bonjour_reg_t *reg) {
    (void)reg;
}
nw_bonjour_resolve_t *_nw_bonjour_resolve(const char *name, const char *type, const char *domain,
                                          dispatch_queue_t queue, nw_bonjour_resolve_cb_t cb) {
    (void)name;
    (void)type;
    (void)domain;
    (void)queue;
    (void)cb;
    return NULL;
}
void _nw_bonjour_resolve_cancel(nw_bonjour_resolve_t *res) {
    (void)res;
}
nw_path_t _nw_path_snapshot_create(bool filter_type, nw_interface_type_t type_filter) {
    (void)filter_type;
    (void)type_filter;
    return NULL;
}

static int g_fails;
static void check(const char *name, bool ok) {
    printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
    if (!ok)
        g_fails++;
}

typedef enum {
    GATE_ACCEPT,
    GATE_REJECT,
} gate_mode_t;

static const char *const kPayload = "immediate-server-data-after-handshake";
static gate_mode_t g_mode;
static atomic_int g_block_calls;
static atomic_int g_queued_before_verify;
static atomic_int g_verify_finishing;
static atomic_int g_server_ready;
static atomic_int g_server_send_started;
static atomic_int g_server_send_ok;
static atomic_int g_client_ready;
static atomic_int g_client_failed;
static atomic_int g_client_failed_tls;
static atomic_int g_app_recv_success;
static atomic_int g_app_recv_error;
static atomic_int g_app_recv_early;
static char g_recv_buf[128];
static struct nw_connection_s *g_client_conn;

static void test_qopts_dispose(void *p) {
    (void)p;
}

static nw_parameters_t make_quic_params(struct test_sec_opts *so) {
    nw_parameters_t par = nw_parameters_create();
    if (!par)
        return NULL;
    nw_protocol_options_t udp = nw_udp_create_options();
    if (!udp) {
        nw_release(par);
        return NULL;
    }
    nw_protocol_stack_set_transport_protocol(par->stack, udp);
    nw_release(udp);

    struct nw_protocol_options_s *qopts =
        _nw_alloc(sizeof(*qopts), NW_KIND_PROTO_OPTS, test_qopts_dispose);
    if (!qopts) {
        nw_release(par);
        return NULL;
    }
    qopts->proto_id = NW_PROTO_QUIC;
    qopts->tls_min_ver = 0x0304;
    qopts->tls_max_ver = 0x0304;
    qopts->sec_opts = (sec_protocol_options_t)so;
    qopts->quic_initial_max_data = 1024 * 1024;
    qopts->quic_initial_max_stream_data_bidi_local = 256 * 1024;
    qopts->quic_initial_max_stream_data_bidi_remote = 256 * 1024;
    qopts->quic_initial_max_streams_bidi = 100;
    qopts->quic_idle_timeout_ms = 30000;
    nw_protocol_stack_prepend_application_protocol(par->stack, qopts);
    nw_release(qopts);
    return par;
}

static void fill_sec_opts(struct test_sec_opts *so, char *alpn, char *sni, const char *cert,
                          const char *key) {
    memset(so, 0, sizeof(*so));
    so->magic = 0x4237334Fu;
    so->min_version = 0x0304;
    so->max_version = 0x0304;
    so->server_name = sni;
    so->alpn = alpn;
    so->cert_pem_path = (char *)cert;
    so->key_pem_path = (char *)key;
    so->peer_auth_required = false;
}

static int run_gate_scenario(const char *cert, const char *key, gate_mode_t mode) {
    g_mode = mode;
    atomic_store(&g_block_calls, 0);
    atomic_store(&g_queued_before_verify, 0);
    atomic_store(&g_verify_finishing, 0);
    atomic_store(&g_server_ready, 0);
    atomic_store(&g_server_send_started, 0);
    atomic_store(&g_server_send_ok, 0);
    atomic_store(&g_client_ready, 0);
    atomic_store(&g_client_failed, 0);
    atomic_store(&g_client_failed_tls, 0);
    atomic_store(&g_app_recv_success, 0);
    atomic_store(&g_app_recv_error, 0);
    atomic_store(&g_app_recv_early, 0);
    memset(g_recv_buf, 0, sizeof(g_recv_buf));
    g_client_conn = NULL;

    dispatch_queue_t q = dispatch_queue_create("quic.receive.gate", DISPATCH_QUEUE_SERIAL);

    char alpn_srv[] = "eden-quic";
    char alpn_cli[] = "eden-quic";
    char sni_srv[] = "localhost", sni_cli[] = "localhost";
    struct test_sec_opts *so_srv = calloc(1, sizeof(*so_srv));
    struct test_sec_opts *so_cli = calloc(1, sizeof(*so_cli));
    if (!so_srv || !so_cli)
        return 1;
    fill_sec_opts(so_srv, alpn_srv, sni_srv, cert, key);
    fill_sec_opts(so_cli, alpn_cli, sni_cli, NULL, NULL);
    so_cli->verify_queue = dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0);

    test_verify_t vb = ^(sec_protocol_metadata_t meta, void *trust, test_complete_t complete) {
        (void)meta;
        (void)trust;
        atomic_fetch_add(&g_block_calls, 1);
        bool queued = false;
        for (int i = 0; i < 1500; i++) {
            if (g_client_conn) {
                pthread_mutex_lock(&g_client_conn->lock);
                queued = (g_client_conn->quic_rx_head != NULL);
                pthread_mutex_unlock(&g_client_conn->lock);
            }
            if (queued || atomic_load(&g_app_recv_success) || atomic_load(&g_app_recv_error))
                break;
            usleep(1000);
        }
        atomic_store(&g_queued_before_verify, queued ? 1 : 0);
        atomic_store(&g_verify_finishing, 1);
        complete(mode == GATE_ACCEPT);
    };
    so_cli->verify_block = (void *)Block_copy(vb);

    nw_parameters_t srv_par = make_quic_params(so_srv);
    nw_listener_t listener = nw_listener_create(srv_par);
    nw_release(srv_par);
    dispatch_semaphore_t lready = dispatch_semaphore_create(0);
    __block atomic_int lfailed = 0;
    if (!listener) {
        Block_release(so_cli->verify_block);
        free(so_srv);
        free(so_cli);
        dispatch_release(q);
        return 1;
    }
    nw_listener_set_queue(listener, q);
    nw_listener_set_state_changed_handler(listener, ^(nw_listener_state_t st, nw_error_t err) {
        (void)err;
        if (st == nw_listener_state_ready)
            dispatch_semaphore_signal(lready);
        else if (st == nw_listener_state_failed) {
            atomic_store(&lfailed, 1);
            dispatch_semaphore_signal(lready);
        }
    });
    nw_listener_set_new_connection_handler(listener, ^(nw_connection_t nc) {
        nw_connection_set_queue(nc, q);
        nw_connection_set_state_changed_handler(nc, ^(nw_connection_state_t st, nw_error_t err) {
            (void)err;
            if (st != nw_connection_state_ready)
                return;
            atomic_store(&g_server_ready, 1);
            atomic_store(&g_server_send_started, 1);
            dispatch_data_t dd = dispatch_data_create(kPayload, strlen(kPayload), NULL,
                                                      DISPATCH_DATA_DESTRUCTOR_DEFAULT);
            nw_connection_send(nc, dd, _nw_content_context_default_stream, false,
                               ^(nw_error_t serr) {
                                   if (!serr)
                                       atomic_store(&g_server_send_ok, 1);
                               });
            dispatch_release(dd);
        });
        nw_connection_start(nc);
    });
    nw_listener_start(listener);
    long wait_res =
        dispatch_semaphore_wait(lready, dispatch_time(DISPATCH_TIME_NOW, 5LL * NSEC_PER_SEC));
    if (wait_res != 0 || atomic_load(&lfailed) || nw_listener_get_port(listener) == 0) {
        printf("SCENARIO setup failed mode=%d lready=%ld port=%u\n", (int)mode, wait_res,
               (unsigned)nw_listener_get_port(listener));
        nw_listener_cancel(listener);
        dispatch_sync(q, ^{
                      });
        nw_release(listener);
        Block_release(so_cli->verify_block);
        free(so_srv);
        free(so_cli);
        dispatch_release(lready);
        dispatch_release(q);
        return 1;
    }
    uint16_t port = nw_listener_get_port(listener);

    nw_parameters_t cli_par = make_quic_params(so_cli);
    struct sockaddr_in sin;
    memset(&sin, 0, sizeof(sin));
    sin.sin_len = sizeof(sin);
    sin.sin_family = AF_INET;
    sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    sin.sin_port = htons(port);
    nw_endpoint_t ep = nw_endpoint_create_address((struct sockaddr *)&sin);
    nw_connection_t client = nw_connection_create(ep, cli_par);
    nw_release(ep);
    nw_release(cli_par);
    g_client_conn = (struct nw_connection_s *)client;

    dispatch_semaphore_t state_sem = dispatch_semaphore_create(0);
    dispatch_semaphore_t recv_sem = dispatch_semaphore_create(0);
    if (!client || !g_client_conn) {
        printf("SCENARIO client create failed mode=%d\n", (int)mode);
        nw_listener_cancel(listener);
        dispatch_sync(q, ^{
                      });
        nw_release(listener);
        Block_release(so_cli->verify_block);
        free(so_srv);
        free(so_cli);
        dispatch_release(lready);
        dispatch_release(state_sem);
        dispatch_release(recv_sem);
        dispatch_release(q);
        return 1;
    }
    nw_connection_set_queue(client, q);
    nw_connection_set_state_changed_handler(client, ^(nw_connection_state_t st, nw_error_t err) {
        if (st == nw_connection_state_ready) {
            atomic_store(&g_client_ready, 1);
        } else if (st == nw_connection_state_failed) {
            atomic_store(&g_client_failed, 1);
            if (err && nw_error_get_error_domain(err) == nw_error_domain_tls)
                atomic_store(&g_client_failed_tls, 1);
        }
        if (st == nw_connection_state_ready || st == nw_connection_state_failed ||
            st == nw_connection_state_cancelled)
            dispatch_semaphore_signal(state_sem);
    });
    /* Register the app receive before starting so it is already waiting for data. */
    nw_connection_receive(
        client, 1, 4096,
        ^(dispatch_data_t data, nw_content_context_t ctx, bool fin, nw_error_t err) {
            (void)ctx;
            (void)fin;
            if (data && dispatch_data_get_size(data) > 0) {
                __block size_t pos = 0;
                dispatch_data_apply(data, ^bool(dispatch_data_t region, size_t offset,
                                                const void *buffer, size_t size) {
                    (void)region;
                    (void)offset;
                    if (pos < sizeof(g_recv_buf) - 1) {
                        size_t cp = size;
                        if (cp > sizeof(g_recv_buf) - 1 - pos)
                            cp = sizeof(g_recv_buf) - 1 - pos;
                        memcpy(g_recv_buf + pos, buffer, cp);
                        pos += cp;
                    }
                    return true;
                });
                g_recv_buf[pos] = '\0';
                atomic_store(&g_app_recv_success, 1);
                if (!atomic_load(&g_verify_finishing))
                    atomic_store(&g_app_recv_early, 1);
                dispatch_semaphore_signal(recv_sem);
            } else if (err) {
                atomic_store(&g_app_recv_error, 1);
                if (!atomic_load(&g_verify_finishing))
                    atomic_store(&g_app_recv_early, 1);
                dispatch_semaphore_signal(recv_sem);
            }
        });
    nw_connection_start(client);

    long state_wait =
        dispatch_semaphore_wait(state_sem, dispatch_time(DISPATCH_TIME_NOW, 5LL * NSEC_PER_SEC));
    long recv_wait =
        dispatch_semaphore_wait(recv_sem, dispatch_time(DISPATCH_TIME_NOW, 5LL * NSEC_PER_SEC));
    usleep(50000);

    char tag[64];
    snprintf(tag, sizeof(tag), "mode=%d state_wait=%ld recv_wait=%ld", (int)mode, state_wait,
             recv_wait);
    printf("SCENARIO %s verify=%d queued=%d early=%d ready=%d failed=%d tls=%d success=%d error=%d "
           "server_ready=%d send=%d buf='%s'\n",
           tag, atomic_load(&g_block_calls), atomic_load(&g_queued_before_verify),
           atomic_load(&g_app_recv_early), atomic_load(&g_client_ready),
           atomic_load(&g_client_failed), atomic_load(&g_client_failed_tls),
           atomic_load(&g_app_recv_success), atomic_load(&g_app_recv_error),
           atomic_load(&g_server_ready), atomic_load(&g_server_send_ok), g_recv_buf);

    if (mode == GATE_ACCEPT) {
        check("late_accept_verify_called_once", atomic_load(&g_block_calls) == 1);
        check("late_accept_data_queued_before_verify", atomic_load(&g_queued_before_verify) == 1);
        check("late_accept_no_recv_before_verify", atomic_load(&g_app_recv_early) == 0);
        check("late_accept_connection_ready",
              atomic_load(&g_client_ready) == 1 && atomic_load(&g_client_failed) == 0);
        check("late_accept_recv_delivers_payload", atomic_load(&g_app_recv_success) == 1 &&
                                                       atomic_load(&g_app_recv_error) == 0 &&
                                                       strcmp(g_recv_buf, kPayload) == 0);
    } else {
        check("late_reject_verify_called_once", atomic_load(&g_block_calls) == 1);
        check("late_reject_data_queued_before_verify", atomic_load(&g_queued_before_verify) == 1);
        check("late_reject_no_recv_before_verify", atomic_load(&g_app_recv_early) == 0);
        check("late_reject_connection_failed", atomic_load(&g_client_failed) == 1 &&
                                                   atomic_load(&g_client_ready) == 0 &&
                                                   atomic_load(&g_client_failed_tls) == 1);
        check("late_reject_recv_fails_without_data", atomic_load(&g_app_recv_error) == 1 &&
                                                         atomic_load(&g_app_recv_success) == 0 &&
                                                         g_recv_buf[0] == '\0');
    }

    nw_connection_cancel(client);
    nw_listener_cancel(listener);
    dispatch_sync(q, ^{
                  });
    nw_release(client);
    nw_release(listener);
    dispatch_release(lready);
    dispatch_release(state_sem);
    dispatch_release(recv_sem);
    Block_release(so_cli->verify_block);
    free(so_srv);
    free(so_cli);
    dispatch_sync(q, ^{
                  });
    dispatch_release(q);
    return 0;
}

int main(void) {
    const char *cert = getenv("QUIC_GATE_CERT");
    const char *key = getenv("QUIC_GATE_KEY");
    if (!cert || !key)
        return 2;
    if (run_gate_scenario(cert, key, GATE_ACCEPT) != 0)
        return 2;
    if (run_gate_scenario(cert, key, GATE_REJECT) != 0)
        return 2;
    printf("quic_receive_gate_test fails=%d\n", g_fails);
    return g_fails ? 1 : 0;
}
