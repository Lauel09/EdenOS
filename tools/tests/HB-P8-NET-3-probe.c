/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-P8-NET-3-probe.c -- Comprehensive offline/loopback verification probe
 * for P8-NET-3 (Network.framework & libsystem_network):
 *   1. Direct OpenSSL 3.5 TLS 1.3 + ALPN + SecTrust rejection + mTLS + Session Resumption
 *   2. Happy Eyeballs v2 (RFC 8305) dual-stack racing (::1 refused -> 127.0.0.1 fast win)
 *   3. WebSocket (nw_protocol_ws) RFC 6455 handshake + text/binary framing echo
 *   4. QUIC (nw_protocol_quic over ngtcp2 + libngtcp2_crypto_ossl) handshake + stream echo
 *   5. Bonjour nw_listener advertise + nw_browser discovery (with TXT) + nw_connection resolve
 *   6. Live nw_path_monitor (excludes lo0, requires valid route, live en0 down/up transitions)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <unistd.h>
#include <time.h>
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <dispatch/dispatch.h>
#include <Network/Network.h>

extern void _eden_sec_protocol_options_set_pem_files(
    sec_protocol_options_t options, const char *cert_pem_path, const char *key_pem_path);

#include <openssl/evp.h>
#include <openssl/x509.h>
#include <openssl/pem.h>
#include <openssl/ec.h>
#include <openssl/asn1.h>

static int g_fails = 0;

#define WAIT_NS        (20LL * NSEC_PER_SEC)
#define BONJOUR_WAIT_NS (25LL * NSEC_PER_SEC)

static void drain_queue(dispatch_queue_t q) {
    if (q) dispatch_sync(q, ^{});
}

static void check(bool ok, const char *name, const char *detail) {
    if (ok) {
        printf("PASS: %s%s%s\n", name, detail ? " " : "", detail ? detail : "");
    } else {
        printf("FAIL: %s%s%s\n", name, detail ? " " : "", detail ? detail : "");
        g_fails++;
    }
    fflush(stdout);
}

static uint64_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)(ts.tv_nsec / 1000000ULL);
}

/* Generate an ECDSA P-256 self-signed certificate and private key in PEM files */
static bool generate_self_signed_cert(const char *cn, const char *cert_path, const char *key_path) {
    bool ok = false;
    EVP_PKEY *pkey = EVP_EC_gen("P-256");
    X509 *x = X509_new();
    FILE *fk = NULL, *fc = NULL;
    if (!pkey || !x) goto done;

    X509_set_version(x, 2);
    ASN1_INTEGER_set(X509_get_serialNumber(x), 1);
    X509_gmtime_adj(X509_getm_notBefore(x), -3600);
    X509_gmtime_adj(X509_getm_notAfter(x), 86400 * 30);
    X509_set_pubkey(x, pkey);

    X509_NAME *name = X509_get_subject_name(x);
    X509_NAME_add_entry_by_txt(name, "CN", MBSTRING_ASC, (const unsigned char *)cn, -1, -1, 0);
    X509_set_issuer_name(x, name);

    if (X509_sign(x, pkey, EVP_sha256()) == 0) goto done;

    fk = fopen(key_path, "wb");
    fc = fopen(cert_path, "wb");
    if (!fk || !fc) goto done;
    if (!PEM_write_PrivateKey(fk, pkey, NULL, NULL, 0, NULL, NULL)) goto done;
    if (!PEM_write_X509(fc, x)) goto done;
    ok = true;
done:
    if (fk) fclose(fk);
    if (fc) fclose(fc);
    X509_free(x);
    EVP_PKEY_free(pkey);
    return ok;
}

static void copy_dispatch_data(dispatch_data_t data, char *out, size_t max_len, size_t *out_len) {
    __block size_t pos = 0;
    if (data) {
        dispatch_data_apply(data, ^bool(dispatch_data_t r, size_t off, const void *buf, size_t sz) {
            (void)r; (void)off;
            size_t avail = (pos < max_len) ? (max_len - pos) : 0;
            size_t cp = sz < avail ? sz : avail;
            if (cp > 0) memcpy(out + pos, buf, cp);
            pos += cp;
            return true;
        });
    }
    if (pos < max_len) out[pos] = '\0';
    if (out_len) *out_len = pos;
}

/* =========================================================================
 * TEST 1: TLS 1.3 + ALPN + SecTrust Rejection + mTLS + Session Resumption
 * ========================================================================= */
static void test_tls13_alpn_mtls_resumption(const char *srv_crt, const char *srv_key,
    const char *cli_crt, const char *cli_key) {
    dispatch_queue_t q = dispatch_queue_create("p8.tls", DISPATCH_QUEUE_SERIAL);

    /* --- 1a. TLS 1.3 + ALPN + Session Resumption --- */
    nw_parameters_t srv_par = nw_parameters_create_secure_tcp(
        ^(nw_protocol_options_t tls_opts) {
            sec_protocol_options_t sec = nw_tls_copy_sec_protocol_options(tls_opts);
            _eden_sec_protocol_options_set_pem_files(sec, srv_crt, srv_key);
            sec_protocol_options_set_min_tls_protocol_version(sec, 0x0304);
            sec_protocol_options_add_tls_application_protocol(sec, "h2");
        },
        NW_PARAMETERS_DEFAULT_CONFIGURATION);

    nw_listener_t listener = nw_listener_create(srv_par);
    nw_release(srv_par);
    nw_listener_set_queue(listener, q);

    dispatch_semaphore_t lready = dispatch_semaphore_create(0);
    nw_listener_set_state_changed_handler(listener, ^(nw_listener_state_t st, nw_error_t err) {
        (void)err;
        if (st == nw_listener_state_ready) dispatch_semaphore_signal(lready);
    });
    nw_listener_set_new_connection_handler(listener, ^(nw_connection_t nc) {
        nw_connection_set_queue(nc, q);
        nw_connection_set_state_changed_handler(nc, ^(nw_connection_state_t st, nw_error_t err) {
            (void)err;
            if (st == nw_connection_state_ready) {
                nw_connection_receive(nc, 1, 4096, ^(dispatch_data_t data, nw_content_context_t ctx, bool fin, nw_error_t rerr) {
                    (void)ctx; (void)fin;
                    if (!rerr && data) {
                        nw_connection_send(nc, data, NW_CONNECTION_DEFAULT_MESSAGE_CONTEXT, false, ^(nw_error_t serr) {
                            (void)serr;
                        });
                    }
                });
            }
        });
        nw_connection_start(nc);
    });
    nw_listener_start(listener);
    bool l_ok = (dispatch_semaphore_wait(lready, dispatch_time(DISPATCH_TIME_NOW, WAIT_NS)) == 0);
    uint16_t port = nw_listener_get_port(listener);
    check(l_ok && port > 0, "tls13.listener_ready", NULL);

    char port_str[16];
    snprintf(port_str, sizeof(port_str), "%u", port);

    /* Helper lambda-like loop: connect twice to test initial handshake + TLS 1.3 resumption */
    bool first_ok = false, first_alpn_ok = false, first_ver_ok = false, first_echo_ok = false;
    bool second_ok = false, second_resumed = false, second_echo_ok = false;

    for (int iter = 0; iter < 2; iter++) {
        nw_parameters_t cli_par = nw_parameters_create_secure_tcp(
            ^(nw_protocol_options_t tls_opts) {
                sec_protocol_options_t sec = nw_tls_copy_sec_protocol_options(tls_opts);
                sec_protocol_options_set_min_tls_protocol_version(sec, 0x0304);
                sec_protocol_options_add_tls_application_protocol(sec, "h2");
                sec_protocol_options_set_verify_block(sec, ^(sec_protocol_metadata_t meta, sec_trust_t trust, sec_protocol_verify_complete_t complete) {
                    (void)meta; (void)trust;
                    complete(true);
                }, q);
            },
            NW_PARAMETERS_DEFAULT_CONFIGURATION);

        nw_endpoint_t ep = nw_endpoint_create_host("localhost", port_str);
        nw_connection_t conn = nw_connection_create(ep, cli_par);
        nw_release(ep);
        nw_release(cli_par);
        nw_connection_set_queue(conn, q);

        dispatch_semaphore_t cready = dispatch_semaphore_create(0);
        dispatch_semaphore_t crecv = dispatch_semaphore_create(0);
        __block bool got_ready = false;
        char rbuf_s[128] = {0};
        char *rbuf = rbuf_s;

        nw_connection_set_state_changed_handler(conn, ^(nw_connection_state_t st, nw_error_t err) {
            (void)err;
            if (st == nw_connection_state_ready) {
                got_ready = true;
                dispatch_semaphore_signal(cready);
            } else if (st == nw_connection_state_failed) {
                dispatch_semaphore_signal(cready);
            }
        });
        nw_connection_start(conn);
        dispatch_semaphore_wait(cready, dispatch_time(DISPATCH_TIME_NOW, WAIT_NS));

        if (got_ready) {
            nw_protocol_definition_t tls_def = nw_protocol_copy_tls_definition();
            nw_protocol_metadata_t meta = nw_connection_copy_protocol_metadata(conn, tls_def);
            nw_release(tls_def);
            if (meta) {
                sec_protocol_metadata_t sm = nw_tls_copy_sec_protocol_metadata(meta);
                uint16_t ver = sm ? sec_protocol_metadata_get_negotiated_tls_protocol_version(sm) : 0;
                const char *alpn = sm ? sec_protocol_metadata_get_negotiated_protocol(sm) : NULL;
                bool resumed = nw_tls_metadata_is_session_resumed(meta);
                if (iter == 0) {
                    first_ok = true;
                    first_ver_ok = (ver == 0x0304);
                    first_alpn_ok = (alpn && strcmp(alpn, "h2") == 0);
                } else {
                    second_ok = true;
                    second_resumed = resumed;
                }
                nw_release(meta);
            }

            const char *msg = (iter == 0) ? "hello-tls13" : "hello-resumed";
            dispatch_data_t dd = dispatch_data_create(msg, strlen(msg), NULL, DISPATCH_DATA_DESTRUCTOR_DEFAULT);
            nw_connection_send(conn, dd, NW_CONNECTION_DEFAULT_MESSAGE_CONTEXT, false, ^(nw_error_t err) {
                (void)err;
            });
            dispatch_release(dd);

            nw_connection_receive(conn, 1, sizeof(rbuf_s) - 1, ^(dispatch_data_t data, nw_content_context_t ctx, bool fin, nw_error_t err) {
                (void)ctx; (void)fin; (void)err;
                copy_dispatch_data(data, rbuf, sizeof(rbuf_s) - 1, NULL);
                dispatch_semaphore_signal(crecv);
            });
            dispatch_semaphore_wait(crecv, dispatch_time(DISPATCH_TIME_NOW, WAIT_NS));
            if (iter == 0) first_echo_ok = (strcmp(rbuf, "hello-tls13") == 0);
            else second_echo_ok = (strcmp(rbuf, "hello-resumed") == 0);
            /* Brief pause on iter 0 so TLS 1.3 NewSessionTicket is read & cached */
            if (iter == 0) usleep(250000);
        }
        nw_connection_cancel(conn);
        drain_queue(q);
        nw_release(conn);
        dispatch_release(cready);
        dispatch_release(crecv);
    }

    check(first_ok && first_ver_ok, "tls13.version_0x0304", NULL);
    check(first_alpn_ok, "tls13.alpn_h2", NULL);
    check(first_echo_ok, "tls13.echo_ok", NULL);
    char rdet[96];
    snprintf(rdet, sizeof(rdet), "(ok=%d resumed=%d echo=%d)", second_ok, second_resumed, second_echo_ok);
    check(second_ok && second_resumed && second_echo_ok, "tls13.session_resumption",
          (second_ok && second_resumed && second_echo_ok) ? NULL : rdet);

    /* --- 1b. Untrusted self-signed cert rejected by default SecTrust --- */
    {
        nw_parameters_t cli_par = nw_parameters_create_secure_tcp(
            NW_PARAMETERS_DEFAULT_CONFIGURATION,
            NW_PARAMETERS_DEFAULT_CONFIGURATION);
        nw_endpoint_t ep = nw_endpoint_create_host("localhost", port_str);
        nw_connection_t conn = nw_connection_create(ep, cli_par);
        nw_release(ep);
        nw_release(cli_par);
        nw_connection_set_queue(conn, q);

        dispatch_semaphore_t done = dispatch_semaphore_create(0);
        __block bool rejected_tls = false;
        __block int saw_state = 0;
        __block int saw_dom = 0;
        nw_connection_set_state_changed_handler(conn, ^(nw_connection_state_t st, nw_error_t err) {
            if (st == nw_connection_state_failed) {
                saw_state = (int)st;
                if (err) saw_dom = (int)nw_error_get_error_domain(err);
                if (err && nw_error_get_error_domain(err) == nw_error_domain_tls) rejected_tls = true;
                dispatch_semaphore_signal(done);
            } else if (st == nw_connection_state_ready) {
                saw_state = (int)st;
                dispatch_semaphore_signal(done);
            }
        });
        nw_connection_start(conn);
        dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, WAIT_NS));
        nw_connection_cancel(conn);
        drain_queue(q);
        nw_release(conn);
        dispatch_release(done);
        char udet[64];
        snprintf(udet, sizeof(udet), "(st=%d dom=%d)", saw_state, saw_dom);
        check(rejected_tls, "tls13.untrusted_self_signed_rejected", rejected_tls ? NULL : udet);
    }

    nw_listener_cancel(listener);
    drain_queue(q);
    nw_release(listener);
    dispatch_release(lready);

    /* --- 1c. mTLS (Mutual TLS) --- */
    {
        __block bool srv_saw_peer = false;
        nw_parameters_t mtls_srv_par = nw_parameters_create_secure_tcp(
            ^(nw_protocol_options_t tls_opts) {
                sec_protocol_options_t sec = nw_tls_copy_sec_protocol_options(tls_opts);
                _eden_sec_protocol_options_set_pem_files(sec, srv_crt, srv_key);
                sec_protocol_options_set_peer_authentication_required(sec, true);
                sec_protocol_options_set_verify_block(sec, ^(sec_protocol_metadata_t meta, sec_trust_t trust, sec_protocol_verify_complete_t complete) {
                    (void)meta; (void)trust;
                    srv_saw_peer = true;
                    complete(true);
                }, q);
            },
            NW_PARAMETERS_DEFAULT_CONFIGURATION);

        nw_listener_t mlist = nw_listener_create(mtls_srv_par);
        nw_release(mtls_srv_par);
        nw_listener_set_queue(mlist, q);
        dispatch_semaphore_t mlready = dispatch_semaphore_create(0);
        nw_listener_set_state_changed_handler(mlist, ^(nw_listener_state_t st, nw_error_t err) {
            (void)err;
            if (st == nw_listener_state_ready) dispatch_semaphore_signal(mlready);
        });
        nw_listener_set_new_connection_handler(mlist, ^(nw_connection_t nc) {
            nw_connection_set_queue(nc, q);
            nw_connection_set_state_changed_handler(nc, ^(nw_connection_state_t st, nw_error_t err) {
                (void)err;
                if (st == nw_connection_state_ready) {
                    nw_connection_receive(nc, 1, 1024, ^(dispatch_data_t data, nw_content_context_t ctx, bool fin, nw_error_t rerr) {
                        (void)ctx; (void)fin;
                        if (!rerr && data) {
                            nw_connection_send(nc, data, NW_CONNECTION_DEFAULT_MESSAGE_CONTEXT, false, ^(nw_error_t serr) { (void)serr; });
                        }
                    });
                }
            });
            nw_connection_start(nc);
        });
        nw_listener_start(mlist);
        dispatch_semaphore_wait(mlready, dispatch_time(DISPATCH_TIME_NOW, WAIT_NS));
        char mport_str[16];
        snprintf(mport_str, sizeof(mport_str), "%u", nw_listener_get_port(mlist));

        /* Client with client cert -> must succeed */
        nw_parameters_t mtls_cli_par = nw_parameters_create_secure_tcp(
            ^(nw_protocol_options_t tls_opts) {
                sec_protocol_options_t sec = nw_tls_copy_sec_protocol_options(tls_opts);
                _eden_sec_protocol_options_set_pem_files(sec, cli_crt, cli_key);
                sec_protocol_options_set_verify_block(sec, ^(sec_protocol_metadata_t meta, sec_trust_t trust, sec_protocol_verify_complete_t complete) {
                    (void)meta; (void)trust;
                    complete(true);
                }, q);
            },
            NW_PARAMETERS_DEFAULT_CONFIGURATION);
        nw_endpoint_t ep = nw_endpoint_create_host("localhost", mport_str);
        nw_connection_t conn = nw_connection_create(ep, mtls_cli_par);
        nw_release(ep);
        nw_release(mtls_cli_par);
        nw_connection_set_queue(conn, q);

        dispatch_semaphore_t cready = dispatch_semaphore_create(0);
        dispatch_semaphore_t crecv = dispatch_semaphore_create(0);
        __block bool mready = false;
        char mbuf_s[64] = {0};
        char *mbuf = mbuf_s;
        nw_connection_set_state_changed_handler(conn, ^(nw_connection_state_t st, nw_error_t err) {
            (void)err;
            if (st == nw_connection_state_ready) { mready = true; dispatch_semaphore_signal(cready); }
            else if (st == nw_connection_state_failed) dispatch_semaphore_signal(cready);
        });
        nw_connection_start(conn);
        dispatch_semaphore_wait(cready, dispatch_time(DISPATCH_TIME_NOW, WAIT_NS));
        if (mready) {
            dispatch_data_t dd = dispatch_data_create("hello-mtls", 10, NULL, DISPATCH_DATA_DESTRUCTOR_DEFAULT);
            nw_connection_send(conn, dd, NW_CONNECTION_DEFAULT_MESSAGE_CONTEXT, false, ^(nw_error_t err) { (void)err; });
            dispatch_release(dd);
            nw_connection_receive(conn, 1, sizeof(mbuf_s) - 1, ^(dispatch_data_t data, nw_content_context_t ctx, bool fin, nw_error_t err) {
                (void)ctx; (void)fin; (void)err;
                copy_dispatch_data(data, mbuf, sizeof(mbuf_s) - 1, NULL);
                dispatch_semaphore_signal(crecv);
            });
            dispatch_semaphore_wait(crecv, dispatch_time(DISPATCH_TIME_NOW, WAIT_NS));
        }
        bool mtls_ok = (mready && srv_saw_peer && strcmp(mbuf, "hello-mtls") == 0);
        char mdet[64];
        snprintf(mdet, sizeof(mdet), "(ready=%d peer=%d buf=%.16s)", mready, srv_saw_peer, mbuf);
        check(mtls_ok, "tls13.mtls_verified_echo", mtls_ok ? NULL : mdet);

        nw_connection_cancel(conn);
        nw_listener_cancel(mlist);
        drain_queue(q);
        nw_release(conn);
        nw_release(mlist);
        dispatch_release(cready);
        dispatch_release(crecv);
        dispatch_release(mlready);
    }

    dispatch_release(q);
}

/* =========================================================================
 * TEST 2: Happy Eyeballs v2 (RFC 8305) Dual-Stack Connection Racing
 * ========================================================================= */
static void test_happy_eyeballs_v2(void) {
    dispatch_queue_t q = dispatch_queue_create("p8.he", DISPATCH_QUEUE_SERIAL);

    /* Bind IPv4-only listener on 127.0.0.1:0 so ::1:<port> refuses immediately */
    nw_parameters_t srv_par = nw_parameters_create_secure_tcp(
        NW_PARAMETERS_DISABLE_PROTOCOL, NW_PARAMETERS_DEFAULT_CONFIGURATION);
    struct sockaddr_in sin;
    memset(&sin, 0, sizeof(sin));
    sin.sin_len = sizeof(sin);
    sin.sin_family = AF_INET;
    sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    sin.sin_port = 0;
    nw_endpoint_t local_ep = nw_endpoint_create_address((struct sockaddr *)&sin);
    nw_parameters_set_local_endpoint(srv_par, local_ep);
    nw_release(local_ep);

    nw_listener_t listener = nw_listener_create(srv_par);
    nw_release(srv_par);
    nw_listener_set_queue(listener, q);
    dispatch_semaphore_t lready = dispatch_semaphore_create(0);
    nw_listener_set_state_changed_handler(listener, ^(nw_listener_state_t st, nw_error_t err) {
        (void)err;
        if (st == nw_listener_state_ready) dispatch_semaphore_signal(lready);
    });
    nw_listener_set_new_connection_handler(listener, ^(nw_connection_t nc) {
        nw_connection_set_queue(nc, q);
        nw_connection_set_state_changed_handler(nc, ^(nw_connection_state_t st, nw_error_t err) {
            (void)err;
            if (st == nw_connection_state_ready) {
                nw_connection_receive(nc, 1, 1024, ^(dispatch_data_t data, nw_content_context_t ctx, bool fin, nw_error_t rerr) {
                    (void)ctx; (void)fin;
                    if (!rerr && data) {
                        nw_connection_send(nc, data, NW_CONNECTION_DEFAULT_MESSAGE_CONTEXT, false, ^(nw_error_t serr) { (void)serr; });
                    }
                });
            }
        });
        nw_connection_start(nc);
    });
    nw_listener_start(listener);
    dispatch_semaphore_wait(lready, dispatch_time(DISPATCH_TIME_NOW, WAIT_NS));
    uint16_t port = nw_listener_get_port(listener);
    char port_str[16];
    snprintf(port_str, sizeof(port_str), "%u", port);

    /* Connect to "localhost" (resolves to ::1 + 127.0.0.1) */
    uint64_t t0 = now_ms();
    nw_parameters_t cli_par = nw_parameters_create_secure_tcp(
        NW_PARAMETERS_DISABLE_PROTOCOL, NW_PARAMETERS_DEFAULT_CONFIGURATION);
    nw_endpoint_t ep = nw_endpoint_create_host("localhost", port_str);
    nw_connection_t conn = nw_connection_create(ep, cli_par);
    nw_release(ep);
    nw_release(cli_par);
    nw_connection_set_queue(conn, q);

    dispatch_semaphore_t cready = dispatch_semaphore_create(0);
    dispatch_semaphore_t crecv = dispatch_semaphore_create(0);
    __block bool ready = false;
    char rbuf_s[64] = {0};
    char *rbuf = rbuf_s;
    nw_connection_set_state_changed_handler(conn, ^(nw_connection_state_t st, nw_error_t err) {
        (void)err;
        if (st == nw_connection_state_ready) { ready = true; dispatch_semaphore_signal(cready); }
        else if (st == nw_connection_state_failed) dispatch_semaphore_signal(cready);
    });
    nw_connection_start(conn);
    dispatch_semaphore_wait(cready, dispatch_time(DISPATCH_TIME_NOW, WAIT_NS));
    uint64_t elapsed = now_ms() - t0;

    if (ready) {
        dispatch_data_t dd = dispatch_data_create("he-v2-ok", 8, NULL, DISPATCH_DATA_DESTRUCTOR_DEFAULT);
        nw_connection_send(conn, dd, NW_CONNECTION_DEFAULT_MESSAGE_CONTEXT, false, ^(nw_error_t err) { (void)err; });
        dispatch_release(dd);
        nw_connection_receive(conn, 1, sizeof(rbuf_s) - 1, ^(dispatch_data_t data, nw_content_context_t ctx, bool fin, nw_error_t err) {
            (void)ctx; (void)fin; (void)err;
            copy_dispatch_data(data, rbuf, sizeof(rbuf_s) - 1, NULL);
            dispatch_semaphore_signal(crecv);
        });
        dispatch_semaphore_wait(crecv, dispatch_time(DISPATCH_TIME_NOW, WAIT_NS));
    }

    char det[64];
    snprintf(det, sizeof(det), "(elapsed=%llums)", (unsigned long long)elapsed);
    check(ready && elapsed < 5000 && strcmp(rbuf, "he-v2-ok") == 0, "happy_eyeballs_v2.dualstack_race", det);

    nw_connection_cancel(conn);
    nw_listener_cancel(listener);
    drain_queue(q);
    nw_release(conn);
    nw_release(listener);
    dispatch_release(lready);
    dispatch_release(cready);
    dispatch_release(crecv);
    dispatch_release(q);
}

/* =========================================================================
 * TEST 3: WebSocket (nw_protocol_ws) Handshake + Text/Binary Framing Echo
 * ========================================================================= */
static void ws_echo_recv_loop(nw_connection_t nc) {
    nw_connection_receive_message(nc, ^(dispatch_data_t data, nw_content_context_t ctx, bool fin, nw_error_t rerr) {
        (void)fin;
        if (!rerr && data) {
            nw_connection_send(nc, data, ctx ? ctx : NW_CONNECTION_DEFAULT_MESSAGE_CONTEXT, true, ^(nw_error_t serr) {
                (void)serr;
            });
            ws_echo_recv_loop(nc);
        }
    });
}

static void test_websocket(void) {
    dispatch_queue_t q = dispatch_queue_create("p8.ws", DISPATCH_QUEUE_SERIAL);

    nw_parameters_t srv_par = nw_parameters_create_secure_tcp(
        NW_PARAMETERS_DISABLE_PROTOCOL, NW_PARAMETERS_DEFAULT_CONFIGURATION);
    nw_protocol_stack_t srv_stack = nw_parameters_copy_default_protocol_stack(srv_par);
    nw_protocol_options_t ws_srv_opts = nw_ws_create_options(nw_ws_version_13);
    nw_protocol_stack_prepend_application_protocol(srv_stack, ws_srv_opts);
    nw_release(ws_srv_opts);
    nw_release(srv_stack);

    nw_listener_t listener = nw_listener_create(srv_par);
    nw_release(srv_par);
    nw_listener_set_queue(listener, q);
    dispatch_semaphore_t lready = dispatch_semaphore_create(0);
    nw_listener_set_state_changed_handler(listener, ^(nw_listener_state_t st, nw_error_t err) {
        (void)err;
        if (st == nw_listener_state_ready) dispatch_semaphore_signal(lready);
    });
    nw_listener_set_new_connection_handler(listener, ^(nw_connection_t nc) {
        nw_connection_set_queue(nc, q);
        nw_connection_set_state_changed_handler(nc, ^(nw_connection_state_t st, nw_error_t err) {
            (void)err;
            if (st == nw_connection_state_ready) ws_echo_recv_loop(nc);
        });
        nw_connection_start(nc);
    });
    nw_listener_start(listener);
    dispatch_semaphore_wait(lready, dispatch_time(DISPATCH_TIME_NOW, WAIT_NS));
    char port_str[16];
    snprintf(port_str, sizeof(port_str), "%u", nw_listener_get_port(listener));

    nw_parameters_t cli_par = nw_parameters_create_secure_tcp(
        NW_PARAMETERS_DISABLE_PROTOCOL, NW_PARAMETERS_DEFAULT_CONFIGURATION);
    nw_protocol_stack_t cli_stack = nw_parameters_copy_default_protocol_stack(cli_par);
    nw_protocol_options_t ws_cli_opts = nw_ws_create_options(nw_ws_version_13);
    nw_protocol_stack_prepend_application_protocol(cli_stack, ws_cli_opts);
    nw_release(ws_cli_opts);
    nw_release(cli_stack);

    nw_endpoint_t ep = nw_endpoint_create_host("127.0.0.1", port_str);
    nw_connection_t conn = nw_connection_create(ep, cli_par);
    nw_release(ep);
    nw_release(cli_par);
    nw_connection_set_queue(conn, q);

    dispatch_semaphore_t cready = dispatch_semaphore_create(0);
    __block bool ready = false;
    nw_connection_set_state_changed_handler(conn, ^(nw_connection_state_t st, nw_error_t err) {
        (void)err;
        if (st == nw_connection_state_ready) { ready = true; dispatch_semaphore_signal(cready); }
        else if (st == nw_connection_state_failed) dispatch_semaphore_signal(cready);
    });
    nw_connection_start(conn);
    dispatch_semaphore_wait(cready, dispatch_time(DISPATCH_TIME_NOW, WAIT_NS));

    bool text_ok = false, bin_ok = false;
    dispatch_semaphore_t s1 = dispatch_semaphore_create(0);
    dispatch_semaphore_t s2 = dispatch_semaphore_create(0);
    char tbuf_s[64] = {0};
    char *tbuf = tbuf_s;
    uint8_t bbuf_s[16] = {0};
    uint8_t *bbuf = bbuf_s;
    if (ready) {
        /* Text frame */
        __block nw_ws_opcode_t top = nw_ws_opcode_invalid;
        nw_content_context_t tctx = nw_content_context_create("ws_text");
        nw_protocol_metadata_t tmeta = nw_ws_create_metadata(nw_ws_opcode_text);
        nw_content_context_set_metadata_for_protocol(tctx, tmeta);
        nw_release(tmeta);

        dispatch_data_t tdd = dispatch_data_create("ws-text-hello", 13, NULL, DISPATCH_DATA_DESTRUCTOR_DEFAULT);
        nw_connection_send(conn, tdd, tctx, true, ^(nw_error_t err) { (void)err; });
        dispatch_release(tdd);
        nw_release(tctx);

        nw_connection_receive_message(conn, ^(dispatch_data_t data, nw_content_context_t ctx, bool fin, nw_error_t err) {
            (void)fin; (void)err;
            copy_dispatch_data(data, tbuf, sizeof(tbuf_s) - 1, NULL);
            if (ctx) {
                nw_protocol_definition_t def = nw_protocol_copy_ws_definition();
                nw_protocol_metadata_t m = nw_content_context_copy_protocol_metadata(ctx, def);
                nw_release(def);
                if (m) { top = nw_ws_metadata_get_opcode(m); nw_release(m); }
            }
            dispatch_semaphore_signal(s1);
        });
        dispatch_semaphore_wait(s1, dispatch_time(DISPATCH_TIME_NOW, WAIT_NS));
        text_ok = (strcmp(tbuf, "ws-text-hello") == 0 && top == nw_ws_opcode_text);

        /* Binary frame */
        const uint8_t bpat[4] = { 0xDE, 0xAD, 0xBE, 0xEF };
        __block size_t blen = 0;
        __block nw_ws_opcode_t bop = nw_ws_opcode_invalid;
        nw_content_context_t bctx = nw_content_context_create("ws_bin");
        nw_protocol_metadata_t bmeta = nw_ws_create_metadata(nw_ws_opcode_binary);
        nw_content_context_set_metadata_for_protocol(bctx, bmeta);
        nw_release(bmeta);

        dispatch_data_t bdd = dispatch_data_create(bpat, sizeof(bpat), NULL, DISPATCH_DATA_DESTRUCTOR_DEFAULT);
        nw_connection_send(conn, bdd, bctx, true, ^(nw_error_t err) { (void)err; });
        dispatch_release(bdd);
        nw_release(bctx);

        nw_connection_receive_message(conn, ^(dispatch_data_t data, nw_content_context_t ctx, bool fin, nw_error_t err) {
            (void)fin; (void)err;
            copy_dispatch_data(data, (char *)bbuf, sizeof(bbuf_s), &blen);
            if (ctx) {
                nw_protocol_definition_t def = nw_protocol_copy_ws_definition();
                nw_protocol_metadata_t m = nw_content_context_copy_protocol_metadata(ctx, def);
                nw_release(def);
                if (m) { bop = nw_ws_metadata_get_opcode(m); nw_release(m); }
            }
            dispatch_semaphore_signal(s2);
        });
        dispatch_semaphore_wait(s2, dispatch_time(DISPATCH_TIME_NOW, WAIT_NS));
        bin_ok = (blen == 4 && memcmp(bbuf, bpat, 4) == 0 && bop == nw_ws_opcode_binary);
    }

    check(ready && text_ok, "websocket.rfc6455_text_echo", NULL);
    check(ready && bin_ok, "websocket.rfc6455_binary_echo", NULL);

    nw_connection_cancel(conn);
    nw_listener_cancel(listener);
    drain_queue(q);
    nw_release(conn);
    nw_release(listener);
    dispatch_release(s1);
    dispatch_release(s2);
    dispatch_release(lready);
    dispatch_release(cready);
    dispatch_release(q);
}

/* =========================================================================
 * TEST 4: QUIC (nw_protocol_quic over ngtcp2 + libngtcp2_crypto_ossl)
 * ========================================================================= */
static void test_quic(const char *srv_crt, const char *srv_key) {
    dispatch_queue_t q = dispatch_queue_create("p8.quic", DISPATCH_QUEUE_SERIAL);

    nw_parameters_t srv_par = nw_parameters_create_quic(^(nw_protocol_options_t qopts) {
        sec_protocol_options_t sec = nw_quic_copy_sec_protocol_options(qopts);
        _eden_sec_protocol_options_set_pem_files(sec, srv_crt, srv_key);
        sec_protocol_options_add_tls_application_protocol(sec, "eden-quic");
    });

    nw_listener_t listener = nw_listener_create(srv_par);
    nw_release(srv_par);
    nw_listener_set_queue(listener, q);
    dispatch_semaphore_t lready = dispatch_semaphore_create(0);
    nw_listener_set_state_changed_handler(listener, ^(nw_listener_state_t st, nw_error_t err) {
        (void)err;
        if (st == nw_listener_state_ready) dispatch_semaphore_signal(lready);
    });
    nw_listener_set_new_connection_handler(listener, ^(nw_connection_t nc) {
        nw_connection_set_queue(nc, q);
        nw_connection_set_state_changed_handler(nc, ^(nw_connection_state_t st, nw_error_t err) {
            (void)err;
            if (st == nw_connection_state_ready) {
                nw_connection_receive(nc, 1, 4096, ^(dispatch_data_t data, nw_content_context_t ctx, bool fin, nw_error_t rerr) {
                    (void)fin;
                    if (!rerr && data) {
                        nw_connection_send(nc, data, ctx ? ctx : NW_CONNECTION_DEFAULT_STREAM_CONTEXT, true, ^(nw_error_t serr) {
                            (void)serr;
                        });
                    }
                });
            }
        });
        nw_connection_start(nc);
    });
    nw_listener_start(listener);
    dispatch_semaphore_wait(lready, dispatch_time(DISPATCH_TIME_NOW, WAIT_NS));
    char port_str[16];
    snprintf(port_str, sizeof(port_str), "%u", nw_listener_get_port(listener));

    nw_parameters_t cli_par = nw_parameters_create_quic(^(nw_protocol_options_t qopts) {
        sec_protocol_options_t sec = nw_quic_copy_sec_protocol_options(qopts);
        sec_protocol_options_add_tls_application_protocol(sec, "eden-quic");
    });
    nw_endpoint_t ep = nw_endpoint_create_host("127.0.0.1", port_str);
    nw_connection_t conn = nw_connection_create(ep, cli_par);
    nw_release(ep);
    nw_release(cli_par);
    nw_connection_set_queue(conn, q);

    dispatch_semaphore_t cready = dispatch_semaphore_create(0);
    dispatch_semaphore_t crecv = dispatch_semaphore_create(0);
    __block bool ready = false;
    char rbuf_s[128] = {0};
    char *rbuf = rbuf_s;

    nw_connection_set_state_changed_handler(conn, ^(nw_connection_state_t st, nw_error_t err) {
        (void)err;
        if (st == nw_connection_state_ready) { ready = true; dispatch_semaphore_signal(cready); }
        else if (st == nw_connection_state_failed) dispatch_semaphore_signal(cready);
    });
    nw_connection_start(conn);
    dispatch_semaphore_wait(cready, dispatch_time(DISPATCH_TIME_NOW, WAIT_NS));

    if (ready) {
        const char *msg = "quic-ngtcp2-echo";
        dispatch_data_t dd = dispatch_data_create(msg, strlen(msg), NULL, DISPATCH_DATA_DESTRUCTOR_DEFAULT);
        nw_connection_send(conn, dd, NW_CONNECTION_DEFAULT_STREAM_CONTEXT, false, ^(nw_error_t err) { (void)err; });
        dispatch_release(dd);

        nw_connection_receive(conn, 1, sizeof(rbuf_s) - 1, ^(dispatch_data_t data, nw_content_context_t ctx, bool fin, nw_error_t err) {
            (void)ctx; (void)fin; (void)err;
            copy_dispatch_data(data, rbuf, sizeof(rbuf_s) - 1, NULL);
            dispatch_semaphore_signal(crecv);
        });
        dispatch_semaphore_wait(crecv, dispatch_time(DISPATCH_TIME_NOW, WAIT_NS));
    }

    check(ready, "quic.ngtcp2_handshake_ready", NULL);
    check(ready && strcmp(rbuf, "quic-ngtcp2-echo") == 0, "quic.ngtcp2_stream_echo", NULL);

    nw_connection_cancel(conn);
    nw_listener_cancel(listener);
    drain_queue(q);
    nw_release(conn);
    nw_release(listener);
    dispatch_release(lready);
    dispatch_release(cready);
    dispatch_release(crecv);
    dispatch_release(q);
}

/* =========================================================================
 * TEST 5: Bonjour nw_listener Advertise + nw_browser Discovery + Connect
 * ========================================================================= */
static void test_bonjour_listener_browser(void) {
    dispatch_queue_t q = dispatch_queue_create("p8.bonjour", DISPATCH_QUEUE_SERIAL);

    nw_parameters_t srv_par = nw_parameters_create_secure_tcp(
        NW_PARAMETERS_DISABLE_PROTOCOL, NW_PARAMETERS_DEFAULT_CONFIGURATION);
    nw_listener_t listener = nw_listener_create(srv_par);
    nw_release(srv_par);
    nw_listener_set_queue(listener, q);

    nw_advertise_descriptor_t adv = nw_advertise_descriptor_create_bonjour_service(
        "EdenNet3Svc", "_edennw3._tcp", "local.");
    nw_txt_record_t txt = nw_txt_record_create_dictionary();
    nw_txt_record_set_key(txt, "ver", (const uint8_t *)"3", 1);
    nw_advertise_descriptor_set_txt_record_object(adv, txt);
    nw_release(txt);
    nw_listener_set_advertise_descriptor(listener, adv);
    nw_release(adv);

    dispatch_semaphore_t lready = dispatch_semaphore_create(0);
    nw_listener_set_state_changed_handler(listener, ^(nw_listener_state_t st, nw_error_t err) {
        (void)err;
        if (st == nw_listener_state_ready) dispatch_semaphore_signal(lready);
    });
    nw_listener_set_new_connection_handler(listener, ^(nw_connection_t nc) {
        nw_connection_set_queue(nc, q);
        nw_connection_set_state_changed_handler(nc, ^(nw_connection_state_t st, nw_error_t err) {
            (void)err;
            if (st == nw_connection_state_ready) {
                nw_connection_receive(nc, 1, 1024, ^(dispatch_data_t data, nw_content_context_t ctx, bool fin, nw_error_t rerr) {
                    (void)ctx; (void)fin;
                    if (!rerr && data) {
                        nw_connection_send(nc, data, NW_CONNECTION_DEFAULT_MESSAGE_CONTEXT, false, ^(nw_error_t serr) { (void)serr; });
                    }
                });
            }
        });
        nw_connection_start(nc);
    });
    nw_listener_start(listener);
    dispatch_semaphore_wait(lready, dispatch_time(DISPATCH_TIME_NOW, WAIT_NS));

    nw_browse_descriptor_t bdesc = nw_browse_descriptor_create_bonjour_service("_edennw3._tcp", "local.");
    nw_browse_descriptor_set_include_txt_record(bdesc, true);
    nw_browser_t browser = nw_browser_create(bdesc, NULL);
    nw_release(bdesc);
    nw_browser_set_queue(browser, q);

    dispatch_semaphore_t found_sem = dispatch_semaphore_create(0);
    __block nw_endpoint_t discovered_ep = NULL;
    __block bool txt_ok = false;

    nw_browser_set_state_changed_handler(browser, ^(nw_browser_state_t st, nw_error_t err) {
        (void)st; (void)err;
    });
    nw_browser_set_browse_results_changed_handler(browser, ^(nw_browse_result_t old_r, nw_browse_result_t new_r, bool batch_complete) {
        (void)batch_complete;
        nw_browse_result_change_t ch = nw_browse_result_get_changes(old_r, new_r);
        if ((ch & nw_browse_result_change_result_added) && new_r && !discovered_ep) {
            nw_endpoint_t ep = nw_browse_result_copy_endpoint(new_r);
            const char *nm = ep ? nw_endpoint_get_bonjour_service_name(ep) : NULL;
            if (nm && strcmp(nm, "EdenNet3Svc") == 0) {
                nw_txt_record_t rtxt = nw_browse_result_copy_txt_record_object(new_r);
                if (rtxt) {
                    nw_txt_record_access_bytes(rtxt, ^bool(const uint8_t *bytes, size_t len) {
                        if (len >= 6 && memmem(bytes, len, "ver=3", 5) != NULL) txt_ok = true;
                        return true;
                    });
                    nw_release(rtxt);
                }
                discovered_ep = ep; /* keep retained */
                dispatch_semaphore_signal(found_sem);
            } else {
                nw_release(ep);
            }
        }
    });
    nw_browser_start(browser);
    bool discovered = (dispatch_semaphore_wait(found_sem, dispatch_time(DISPATCH_TIME_NOW, BONJOUR_WAIT_NS)) == 0);
    check(discovered && discovered_ep != NULL, "bonjour.nw_browser_discovered", NULL);
    check(txt_ok, "bonjour.nw_browser_txt_record", NULL);

    /* Connect directly to the discovered Bonjour endpoint */
    bool bconn_ok = false;
    if (discovered_ep) {
        nw_parameters_t cpar = nw_parameters_create_secure_tcp(
            NW_PARAMETERS_DISABLE_PROTOCOL, NW_PARAMETERS_DEFAULT_CONFIGURATION);
        nw_connection_t conn = nw_connection_create(discovered_ep, cpar);
        nw_release(cpar);
        nw_connection_set_queue(conn, q);

        dispatch_semaphore_t cready = dispatch_semaphore_create(0);
        dispatch_semaphore_t crecv = dispatch_semaphore_create(0);
        __block bool ready = false;
        char rbuf_s[64] = {0};
        char *rbuf = rbuf_s;
        nw_connection_set_state_changed_handler(conn, ^(nw_connection_state_t st, nw_error_t err) {
            (void)err;
            if (st == nw_connection_state_ready) { ready = true; dispatch_semaphore_signal(cready); }
            else if (st == nw_connection_state_failed) dispatch_semaphore_signal(cready);
        });
        nw_connection_start(conn);
        dispatch_semaphore_wait(cready, dispatch_time(DISPATCH_TIME_NOW, WAIT_NS));
        if (ready) {
            dispatch_data_t dd = dispatch_data_create("bonjour-ok", 10, NULL, DISPATCH_DATA_DESTRUCTOR_DEFAULT);
            nw_connection_send(conn, dd, NW_CONNECTION_DEFAULT_MESSAGE_CONTEXT, false, ^(nw_error_t err) { (void)err; });
            dispatch_release(dd);
            nw_connection_receive(conn, 1, sizeof(rbuf_s) - 1, ^(dispatch_data_t data, nw_content_context_t ctx, bool fin, nw_error_t err) {
                (void)ctx; (void)fin; (void)err;
                copy_dispatch_data(data, rbuf, sizeof(rbuf_s) - 1, NULL);
                dispatch_semaphore_signal(crecv);
            });
            dispatch_semaphore_wait(crecv, dispatch_time(DISPATCH_TIME_NOW, WAIT_NS));
            bconn_ok = (strcmp(rbuf, "bonjour-ok") == 0);
        }
        nw_connection_cancel(conn);
        drain_queue(q);
        nw_release(conn);
        dispatch_release(cready);
        dispatch_release(crecv);
        nw_release(discovered_ep);
    }
    check(bconn_ok, "bonjour.nw_connection_resolve_echo", NULL);

    nw_browser_cancel(browser);
    nw_listener_cancel(listener);
    drain_queue(q);
    nw_release(browser);
    nw_release(listener);
    dispatch_release(lready);
    dispatch_release(found_sem);
    dispatch_release(q);
}

/* =========================================================================
 * TEST 6: Live nw_path_monitor (excludes IFF_LOOPBACK, en0 down/up)
 * ========================================================================= */
/* Find all active non-loopback IPv4 interfaces (e.g. en0, en1) */
static int find_active_ifaces(char out[][32], int max_ifaces) {
    struct ifaddrs *ifap = NULL;
    if (getifaddrs(&ifap) != 0 || !ifap) return 0;
    int count = 0;
    for (struct ifaddrs *ifa = ifap; ifa && count < max_ifaces; ifa = ifa->ifa_next) {
        if (!ifa->ifa_name || !ifa->ifa_addr) continue;
        if (ifa->ifa_flags & IFF_LOOPBACK) continue;
        if (!(ifa->ifa_flags & IFF_UP)) continue;
        if (ifa->ifa_addr->sa_family != AF_INET && ifa->ifa_addr->sa_family != AF_INET6) continue;
        bool dup = false;
        for (int i = 0; i < count; i++) {
            if (strcmp(out[i], ifa->ifa_name) == 0) { dup = true; break; }
        }
        if (!dup) {
            snprintf(out[count], 32, "%s", ifa->ifa_name);
            count++;
        }
    }
    freeifaddrs(ifap);
    return count;
}

static int set_iface_up(const char *ifname, int up) {
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return -1;
    struct ifreq ifr;
    memset(&ifr, 0, sizeof(ifr));
    strlcpy(ifr.ifr_name, ifname, sizeof(ifr.ifr_name));
    if (ioctl(fd, SIOCGIFFLAGS, &ifr) < 0) { close(fd); return -1; }
    if (up) ifr.ifr_flags |= IFF_UP;
    else ifr.ifr_flags &= ~IFF_UP;
    int rc = ioctl(fd, SIOCSIFFLAGS, &ifr);
    close(fd);
    return rc;
}

static void test_path_monitor(void) {
    char ifaces[8][32];
    int nif = find_active_ifaces(ifaces, 8);
    if (nif == 0) {
        snprintf(ifaces[0], 32, "en0");
        nif = 1;
    }
    char if_list[128] = {0};
    for (int i = 0; i < nif; i++) {
        if (i > 0) strlcat(if_list, ",", sizeof(if_list));
        strlcat(if_list, ifaces[i], sizeof(if_list));
    }
    printf("  (path_monitor active ifaces=%s)\n", if_list);
    fflush(stdout);

    dispatch_queue_t q = dispatch_queue_create("p8.path", DISPATCH_QUEUE_SERIAL);
    nw_path_monitor_t mon = nw_path_monitor_create();
    nw_path_monitor_set_queue(mon, q);

    dispatch_semaphore_t sem_init = dispatch_semaphore_create(0);
    dispatch_semaphore_t sem_down = dispatch_semaphore_create(0);
    dispatch_semaphore_t sem_up   = dispatch_semaphore_create(0);

    __block int phase = 0; /* 0=init, 1=expect_down, 2=expect_up */
    __block bool init_satisfied = false;
    __block bool init_excludes_lo = false;
    __block bool saw_unsatisfied = false;
    __block bool saw_resatisfied = false;

    nw_path_monitor_set_update_handler(mon, ^(nw_path_t path) {
        nw_path_status_t st = nw_path_get_status(path);
        bool uses_lo = nw_path_uses_interface_type(path, nw_interface_type_loopback);
        if (phase == 0) {
            init_satisfied = (st == nw_path_status_satisfied);
            init_excludes_lo = !uses_lo;
            phase = 1;
            dispatch_semaphore_signal(sem_init);
        } else if (phase == 1 && st == nw_path_status_unsatisfied) {
            saw_unsatisfied = true;
            phase = 2;
            dispatch_semaphore_signal(sem_down);
        } else if (phase == 2 && st == nw_path_status_satisfied) {
            saw_resatisfied = true;
            phase = 3;
            dispatch_semaphore_signal(sem_up);
        }
    });

    nw_path_monitor_start(mon);
    dispatch_semaphore_wait(sem_init, dispatch_time(DISPATCH_TIME_NOW, WAIT_NS));
    check(init_satisfied, "path_monitor.initial_satisfied", NULL);
    check(init_excludes_lo, "path_monitor.excludes_loopback", NULL);

    /* Bring all non-loopback interfaces down -> must become unsatisfied (lo0 alone must NOT satisfy!) */
    for (int i = 0; i < nif; i++) set_iface_up(ifaces[i], 0);
    dispatch_semaphore_wait(sem_down, dispatch_time(DISPATCH_TIME_NOW, WAIT_NS));
    check(saw_unsatisfied, "path_monitor.iface_down_unsatisfied", if_list);

    /* Bring interfaces back up -> must become satisfied again */
    for (int i = 0; i < nif; i++) set_iface_up(ifaces[i], 1);
    dispatch_semaphore_wait(sem_up, dispatch_time(DISPATCH_TIME_NOW, WAIT_NS));
    check(saw_resatisfied, "path_monitor.iface_up_satisfied", if_list);

    nw_path_monitor_cancel(mon);
    drain_queue(q);
    nw_release(mon);
    dispatch_release(sem_init);
    dispatch_release(sem_down);
    dispatch_release(sem_up);
    dispatch_release(q);
}

int main(void) {
    printf("=== HB-P8-NET-3-probe starting ===\n");
    fflush(stdout);

    const char *srv_crt = "/tmp/p8_net3_srv.crt";
    const char *srv_key = "/tmp/p8_net3_srv.key";
    const char *cli_crt = "/tmp/p8_net3_cli.crt";
    const char *cli_key = "/tmp/p8_net3_cli.key";

    bool certs_ok = generate_self_signed_cert("localhost", srv_crt, srv_key) &&
                    generate_self_signed_cert("eden-client", cli_crt, cli_key);
    check(certs_ok, "setup.openssl35_ecdsa_certs", NULL);

    if (certs_ok) {
        test_tls13_alpn_mtls_resumption(srv_crt, srv_key, cli_crt, cli_key);
        test_happy_eyeballs_v2();
        test_websocket();
        test_quic(srv_crt, srv_key);
        test_bonjour_listener_browser();
        test_path_monitor();
    }

    unlink(srv_crt);
    unlink(srv_key);
    unlink(cli_crt);
    unlink(cli_key);

    printf("=== HB-P8-NET-3-probe done FAILS=%d ===\n", g_fails);
    fflush(stdout);
    return g_fails == 0 ? 0 : 1;
}
