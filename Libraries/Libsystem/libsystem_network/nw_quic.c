/* SPDX-License-Identifier: MPL-2.0 */
#include "nw_internal.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <errno.h>
#include <time.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <Block.h>

#include <openssl/ssl.h>
#include <ngtcp2/ngtcp2.h>
#include <ngtcp2/ngtcp2_crypto.h>
#include <ngtcp2/ngtcp2_crypto_ossl.h>

static pthread_once_t g_quic_ossl_once = PTHREAD_ONCE_INIT;
static void _quic_ossl_init_once(void) {
    ngtcp2_crypto_ossl_init();
}

static ngtcp2_tstamp _quic_now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (ngtcp2_tstamp)ts.tv_sec * NGTCP2_SECONDS + (ngtcp2_tstamp)ts.tv_nsec;
}

struct nw_quic_tx_chunk {
    int64_t stream_id;
    uint8_t *data;
    size_t len;
    size_t offset;
    bool fin;
    struct nw_quic_tx_chunk *next;
};

struct nw_quic_session {
    atomic_int refs;
    pthread_mutex_t lock;
    bool is_server;
    bool handshake_done;
    bool closed;
    bool destroyed;
    bool verify_pending;
    bool ready_notified;
    int udp_fd;
    struct sockaddr_storage local_addr;
    socklen_t local_len;
    struct sockaddr_storage remote_addr;
    socklen_t remote_len;

    SSL_CTX *ssl_ctx;
    SSL *ssl;
    ngtcp2_crypto_ossl_ctx *ossl_ctx;
    ngtcp2_crypto_conn_ref conn_ref;
    ngtcp2_conn *conn;
    ngtcp2_cid scid;

    unsigned char alpn_wire[128];
    size_t alpn_wire_len;

    int64_t default_stream_id;
    int64_t last_recv_stream_id;

    dispatch_queue_t queue;
    dispatch_source_t timer_src;
    nw_quic_ready_cb_t ready_cb;
    nw_quic_data_cb_t data_cb;

    char *verify_hostname;
    nw_protocol_options_t verify_opts;
    sec_protocol_metadata_t sec_meta;

    struct nw_quic_tx_chunk *tx_head;
    struct nw_quic_tx_chunk *tx_tail;
};

static ngtcp2_conn *_quic_get_conn(ngtcp2_crypto_conn_ref *ref) {
    nw_quic_session_t *qs = (nw_quic_session_t *)ref->user_data;
    return qs ? qs->conn : NULL;
}

static void _nw_quic_free(nw_quic_session_t *qs);
static int _quic_write_packets_locked(nw_quic_session_t *qs);

static void _nw_quic_retain(nw_quic_session_t *qs) {
    if (qs) atomic_fetch_add_explicit(&qs->refs, 1, memory_order_relaxed);
}

static void _nw_quic_release(nw_quic_session_t *qs) {
    if (!qs) return;
    if (atomic_fetch_sub_explicit(&qs->refs, 1, memory_order_acq_rel) == 1)
        _nw_quic_free(qs);
}

static void _nw_quic_notify_ready_locked(nw_quic_session_t *qs, int32_t err_code,
    nw_error_domain_t err_domain) {
    if (!qs || qs->ready_notified || !qs->ready_cb || !qs->queue) return;
    qs->ready_notified = true;
    nw_quic_ready_cb_t cb = Block_copy(qs->ready_cb);
    dispatch_queue_t q = qs->queue;
    dispatch_retain(q);
    dispatch_async(q, ^{
        cb(err_code, err_domain);
        Block_release(cb);
        dispatch_release(q);
    });
}

static void _quic_verify_finished(nw_quic_session_t *qs, bool accepted, int32_t osstatus) {
    if (!qs) return;
    pthread_mutex_lock(&qs->lock);
    if (qs->destroyed || qs->closed || !qs->verify_pending) {
        pthread_mutex_unlock(&qs->lock);
        return;
    }
    qs->verify_pending = false;
    if (accepted && !qs->handshake_done) {
        qs->handshake_done = true;
        (void)_quic_write_packets_locked(qs);
        _nw_quic_notify_ready_locked(qs, 0, nw_error_domain_invalid);
    } else if (!accepted) {
        qs->closed = true;
        _nw_quic_notify_ready_locked(qs, osstatus ? osstatus : -9800, nw_error_domain_tls);
    }
    pthread_mutex_unlock(&qs->lock);
}

static void _quic_rand_cb(uint8_t *dest, size_t destlen, const ngtcp2_rand_ctx *rand_ctx) {
    (void)rand_ctx;
    arc4random_buf(dest, destlen);
}

static int _quic_get_new_cid_cb(ngtcp2_conn *conn, ngtcp2_cid *cid, uint8_t *token,
    size_t cidlen, void *user_data) {
    (void)conn; (void)user_data;
    arc4random_buf(cid->data, cidlen);
    cid->datalen = cidlen;
    arc4random_buf(token, NGTCP2_STATELESS_RESET_TOKENLEN);
    return 0;
}

static int _quic_handshake_completed_cb(ngtcp2_conn *conn, void *user_data) {
    (void)conn;
    nw_quic_session_t *qs = (nw_quic_session_t *)user_data;
    if (!qs || qs->handshake_done || qs->verify_pending || qs->closed) return 0;
    if (!qs->is_server) {
        bool accepted = false;
        int32_t sec_err = 0;
        _nw_quic_retain(qs);
        nw_tls_verify_result_t done = ^(bool ok, int32_t osstatus) {
            _quic_verify_finished(qs, ok, osstatus);
            _nw_quic_release(qs);
        };
        int vr = _nw_tls_verify_peer_begin(qs->ssl, false, qs->verify_hostname,
            qs->verify_opts ? qs->verify_opts->sec_opts : NULL, qs->queue,
            &qs->sec_meta, &sec_err, &accepted, done);
        if (vr == 1) {
            qs->verify_pending = true;
            return 0;
        }
        _nw_quic_release(qs);
        if (vr < 0 || !accepted) {
            return NGTCP2_ERR_CALLBACK_FAILURE;
        }
    }
    qs->handshake_done = true;
    _nw_quic_notify_ready_locked(qs, 0, nw_error_domain_invalid);
    return 0;
}

static int _quic_recv_stream_data_cb(ngtcp2_conn *conn, uint32_t flags, int64_t stream_id,
    uint64_t offset, const uint8_t *data, size_t datalen, void *user_data, void *stream_user_data) {
    (void)offset; (void)stream_user_data;
    nw_quic_session_t *qs = (nw_quic_session_t *)user_data;
    if (!qs) return 0;
    qs->last_recv_stream_id = stream_id;
    ngtcp2_conn_extend_max_stream_offset(conn, stream_id, datalen);
    ngtcp2_conn_extend_max_offset(conn, datalen);

    bool fin = (flags & NGTCP2_STREAM_DATA_FLAG_FIN) != 0;
    if ((datalen > 0 || fin) && qs->data_cb) {
        nw_quic_data_cb_t cb = Block_copy(qs->data_cb);
        uint8_t *copy = datalen > 0 ? malloc(datalen) : NULL;
        if (copy && datalen > 0) memcpy(copy, data, datalen);
        dispatch_async(qs->queue, ^{
            cb((uint64_t)stream_id, copy, datalen, fin);
            free(copy);
            Block_release(cb);
        });
    }
    return 0;
}

static int _quic_extend_max_streams_cb(ngtcp2_conn *conn, uint64_t max_streams, void *user_data) {
    (void)conn; (void)max_streams; (void)user_data;
    return 0;
}

static size_t _quic_encode_alpn(const char *alpn_csv, unsigned char *out, size_t cap) {
    const char *src = (alpn_csv && alpn_csv[0]) ? alpn_csv : "h3";
    size_t pos = 0;
    const char *p = src;
    while (*p) {
        while (*p == ' ' || *p == ',') p++;
        if (!*p) break;
        const char *end = p;
        while (*end && *end != ',') end++;
        size_t len = (size_t)(end - p);
        while (len > 0 && p[len - 1] == ' ') len--;
        if (len > 0 && len <= 255 && pos + 1 + len <= cap) {
            out[pos++] = (unsigned char)len;
            memcpy(out + pos, p, len);
            pos += len;
        }
        p = end;
    }
    return pos;
}

static int _quic_server_alpn_cb(SSL *ssl, const unsigned char **out, unsigned char *outlen,
    const unsigned char *in, unsigned int inlen, void *arg) {
    (void)ssl;
    nw_quic_session_t *qs = (nw_quic_session_t *)arg;
    if (!qs || qs->alpn_wire_len == 0) return SSL_TLSEXT_ERR_NOACK;
    unsigned char *sel = NULL;
    unsigned char sellen = 0;
    if (SSL_select_next_proto(&sel, &sellen, qs->alpn_wire, (unsigned int)qs->alpn_wire_len,
                              in, inlen) == OPENSSL_NPN_NEGOTIATED) {
        *out = sel;
        *outlen = sellen;
        return SSL_TLSEXT_ERR_OK;
    }
    return SSL_TLSEXT_ERR_NOACK;
}

static void _quic_reschedule_timer_locked(nw_quic_session_t *qs);

static int _quic_send_udp_pkt_locked(nw_quic_session_t *qs, const uint8_t *buf, size_t len) {
    ssize_t n;
    if (qs->is_server) {
        n = sendto(qs->udp_fd, buf, len, 0,
                   (struct sockaddr *)&qs->remote_addr, qs->remote_len);
    } else {
        n = send(qs->udp_fd, buf, len, 0);
        if (n < 0 && errno == EDESTADDRREQ) {
            n = sendto(qs->udp_fd, buf, len, 0,
                       (struct sockaddr *)&qs->remote_addr, qs->remote_len);
        }
    }
    return (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK) ? -1 : 0;
}

static int _quic_write_packets_locked(nw_quic_session_t *qs) {
    if (!qs || !qs->conn || qs->closed) return 0;
    uint8_t pkt[1452];
    ngtcp2_path_storage ps;
    ngtcp2_path_storage_zero(&ps);
    ngtcp2_pkt_info pi;
    ngtcp2_tstamp now = _quic_now();

    for (int iter = 0; iter < 64; iter++) {
        int64_t sid = -1;
        uint32_t wflags = NGTCP2_WRITE_STREAM_FLAG_NONE;
        ngtcp2_vec datav = { .base = NULL, .len = 0 };
        size_t datavcnt = 0;
        struct nw_quic_tx_chunk *ch = qs->handshake_done ? qs->tx_head : NULL;

        if (ch) {
            sid = ch->stream_id;
            datav.base = ch->data + ch->offset;
            datav.len = ch->len - ch->offset;
            datavcnt = (datav.len > 0) ? 1 : 0;
            if (ch->fin) wflags |= NGTCP2_WRITE_STREAM_FLAG_FIN;
        }

        ngtcp2_ssize pdatalen = 0;
        ngtcp2_ssize nwrite = ngtcp2_conn_writev_stream(
            qs->conn, &ps.path, &pi, pkt, sizeof(pkt),
            &pdatalen, wflags, sid,
            datavcnt ? &datav : NULL, datavcnt, now);

        if (nwrite < 0) {
            if (nwrite == NGTCP2_ERR_WRITE_MORE) {
                if (ch && pdatalen >= 0) {
                    ch->offset += (size_t)pdatalen;
                    if (ch->offset >= ch->len) {
                        qs->tx_head = ch->next;
                        if (!qs->tx_head) qs->tx_tail = NULL;
                        free(ch->data);
                        free(ch);
                    }
                }
                continue;
            }
            if (nwrite == NGTCP2_ERR_STREAM_DATA_BLOCKED || nwrite == NGTCP2_ERR_STREAM_SHUT_WR) {
                /* Flush control/handshake packets without stream data */
                nwrite = ngtcp2_conn_write_pkt(qs->conn, &ps.path, &pi, pkt, sizeof(pkt), now);
                if (nwrite <= 0) break;
                _quic_send_udp_pkt_locked(qs, pkt, (size_t)nwrite);
                break;
            }
            return -1;
        }
        if (nwrite == 0) break;

        if (ch && pdatalen >= 0) {
            ch->offset += (size_t)pdatalen;
            if (ch->offset >= ch->len) {
                qs->tx_head = ch->next;
                if (!qs->tx_head) qs->tx_tail = NULL;
                free(ch->data);
                free(ch);
            }
        }

        _quic_send_udp_pkt_locked(qs, pkt, (size_t)nwrite);
    }

    _quic_reschedule_timer_locked(qs);
    return 0;
}

static void _quic_reschedule_timer_locked(nw_quic_session_t *qs) {
    if (!qs || !qs->conn || qs->closed || !qs->timer_src) return;
    ngtcp2_tstamp exp = ngtcp2_conn_get_expiry(qs->conn);
    ngtcp2_tstamp now = _quic_now();
    if (exp == UINT64_MAX) {
        dispatch_source_set_timer(qs->timer_src, DISPATCH_TIME_FOREVER, DISPATCH_TIME_FOREVER, 0);
        return;
    }
    int64_t delta = (exp > now) ? (int64_t)(exp - now) : (int64_t)(1 * NSEC_PER_MSEC);
    if (delta > (int64_t)(30ULL * NSEC_PER_SEC)) delta = (int64_t)(30ULL * NSEC_PER_SEC);
    dispatch_source_set_timer(qs->timer_src, dispatch_time(DISPATCH_TIME_NOW, delta), DISPATCH_TIME_FOREVER, 2 * NSEC_PER_MSEC);
}

static void _quic_init_timer(nw_quic_session_t *qs) {
    qs->timer_src = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, qs->queue);
    if (!qs->timer_src) return;
    dispatch_source_set_timer(qs->timer_src, DISPATCH_TIME_FOREVER, DISPATCH_TIME_FOREVER, 0);
    dispatch_source_set_event_handler(qs->timer_src, ^{
        pthread_mutex_lock(&qs->lock);
        if (!qs->closed && qs->conn) {
            int rv = ngtcp2_conn_handle_expiry(qs->conn, _quic_now());
            if (rv == 0) {
                _quic_write_packets_locked(qs);
            } else {
                qs->closed = true;
                if (!qs->handshake_done)
                    _nw_quic_notify_ready_locked(qs, ETIMEDOUT, nw_error_domain_posix);
            }
        }
        pthread_mutex_unlock(&qs->lock);
    });
    dispatch_resume(qs->timer_src);
}

static void _quic_fill_transport_params(ngtcp2_transport_params *tp, nw_protocol_options_t opts) {
    ngtcp2_transport_params_default(tp);
    tp->initial_max_data = (opts && opts->quic_initial_max_data) ? opts->quic_initial_max_data : (1024 * 1024);
    tp->initial_max_stream_data_bidi_local = (opts && opts->quic_initial_max_stream_data_bidi_local) ? opts->quic_initial_max_stream_data_bidi_local : (256 * 1024);
    tp->initial_max_stream_data_bidi_remote = (opts && opts->quic_initial_max_stream_data_bidi_remote) ? opts->quic_initial_max_stream_data_bidi_remote : (256 * 1024);
    tp->initial_max_stream_data_uni = 65536;
    tp->initial_max_streams_bidi = (opts && opts->quic_initial_max_streams_bidi) ? opts->quic_initial_max_streams_bidi : 100;
    tp->initial_max_streams_uni = 16;
    tp->max_idle_timeout = ((opts && opts->quic_idle_timeout_ms) ? opts->quic_idle_timeout_ms : 30000) * NGTCP2_MILLISECONDS;
    tp->active_connection_id_limit = 4;
}

nw_quic_session_t *_nw_quic_client_create(int udp_fd,
    const struct sockaddr *local_addr, socklen_t local_len,
    const struct sockaddr *remote_addr, socklen_t remote_len,
    const char *hostname, nw_protocol_options_t quic_opts,
    dispatch_queue_t queue, nw_quic_ready_cb_t ready_cb, nw_quic_data_cb_t data_cb) {
    pthread_once(&g_quic_ossl_once, _quic_ossl_init_once);

    nw_quic_session_t *qs = calloc(1, sizeof(*qs));
    if (!qs) return NULL;
    atomic_init(&qs->refs, 1);
    pthread_mutex_init(&qs->lock, NULL);
    qs->is_server = false;
    qs->udp_fd = udp_fd;
    qs->default_stream_id = -1;
    qs->last_recv_stream_id = -1;
    memcpy(&qs->local_addr, local_addr, local_len);
    qs->local_len = local_len;
    memcpy(&qs->remote_addr, remote_addr, remote_len);
    qs->remote_len = remote_len;
    dispatch_retain(queue);
    qs->queue = queue;
    if (ready_cb) qs->ready_cb = Block_copy(ready_cb);
    if (data_cb) qs->data_cb = Block_copy(data_cb);

    nw_sec_opts_info_t info;
    _nw_tls_extract_sec_opts(quic_opts ? quic_opts->sec_opts : NULL, &info);

    qs->ssl_ctx = SSL_CTX_new(TLS_client_method());
    if (!qs->ssl_ctx) { _nw_quic_destroy(qs); return NULL; }
    SSL_CTX_set_min_proto_version(qs->ssl_ctx, TLS1_3_VERSION);
    SSL_CTX_set_max_proto_version(qs->ssl_ctx, TLS1_3_VERSION);
    SSL_CTX_set_verify(qs->ssl_ctx, SSL_VERIFY_NONE, NULL);
    qs->alpn_wire_len = _quic_encode_alpn(info.alpn, qs->alpn_wire, sizeof(qs->alpn_wire));
    if (qs->alpn_wire_len > 0) {
        SSL_CTX_set_alpn_protos(qs->ssl_ctx, qs->alpn_wire, (unsigned int)qs->alpn_wire_len);
    }

    qs->ssl = SSL_new(qs->ssl_ctx);
    if (!qs->ssl) { _nw_quic_destroy(qs); return NULL; }
    SSL_set_connect_state(qs->ssl);
    const char *sni = (info.server_name && info.server_name[0]) ? info.server_name : hostname;
    if (sni && sni[0]) {
        SSL_set_tlsext_host_name(qs->ssl, sni);
        qs->verify_hostname = strdup(sni);
    }
    qs->verify_opts = quic_opts ? (nw_protocol_options_t)nw_retain(quic_opts) : NULL;

    if (ngtcp2_crypto_ossl_configure_client_session(qs->ssl) != 0) {
        _nw_quic_destroy(qs);
        return NULL;
    }
    qs->conn_ref.get_conn = _quic_get_conn;
    qs->conn_ref.user_data = qs;
    SSL_set_app_data(qs->ssl, &qs->conn_ref);

    if (ngtcp2_crypto_ossl_ctx_new(&qs->ossl_ctx, qs->ssl) != 0) {
        _nw_quic_destroy(qs);
        return NULL;
    }

    ngtcp2_cid dcid, scid;
    dcid.datalen = 16;
    scid.datalen = 16;
    arc4random_buf(dcid.data, 16);
    arc4random_buf(scid.data, 16);
    qs->scid = scid;

    ngtcp2_callbacks cbs = {0};
    cbs.client_initial = ngtcp2_crypto_client_initial_cb;
    cbs.recv_crypto_data = ngtcp2_crypto_recv_crypto_data_cb;
    cbs.encrypt = ngtcp2_crypto_encrypt_cb;
    cbs.decrypt = ngtcp2_crypto_decrypt_cb;
    cbs.hp_mask = ngtcp2_crypto_hp_mask_cb;
    cbs.recv_retry = ngtcp2_crypto_recv_retry_cb;
    cbs.update_key = ngtcp2_crypto_update_key_cb;
    cbs.delete_crypto_aead_ctx = ngtcp2_crypto_delete_crypto_aead_ctx_cb;
    cbs.delete_crypto_cipher_ctx = ngtcp2_crypto_delete_crypto_cipher_ctx_cb;
    cbs.get_path_challenge_data = ngtcp2_crypto_get_path_challenge_data_cb;
    cbs.version_negotiation = ngtcp2_crypto_version_negotiation_cb;
    cbs.rand = _quic_rand_cb;
    cbs.get_new_connection_id = _quic_get_new_cid_cb;
    cbs.handshake_completed = _quic_handshake_completed_cb;
    cbs.recv_stream_data = _quic_recv_stream_data_cb;
    cbs.extend_max_local_streams_bidi = _quic_extend_max_streams_cb;

    ngtcp2_settings settings;
    ngtcp2_settings_default(&settings);
    settings.initial_ts = _quic_now();

    ngtcp2_transport_params tp;
    _quic_fill_transport_params(&tp, quic_opts);

    ngtcp2_path path = {
        .local = { .addr = (struct sockaddr *)&qs->local_addr, .addrlen = qs->local_len },
        .remote = { .addr = (struct sockaddr *)&qs->remote_addr, .addrlen = qs->remote_len },
    };

    if (ngtcp2_conn_client_new(&qs->conn, &dcid, &scid, &path, NGTCP2_PROTO_VER_V1,
                               &cbs, &settings, &tp, NULL, qs) != 0) {
        _nw_quic_destroy(qs);
        return NULL;
    }
    ngtcp2_conn_set_tls_native_handle(qs->conn, qs->ossl_ctx);
    _quic_init_timer(qs);
    return qs;
}

nw_quic_session_t *_nw_quic_server_accept(int udp_fd,
    const struct sockaddr *local_addr, socklen_t local_len,
    const struct sockaddr *remote_addr, socklen_t remote_len,
    const uint8_t *initial_pkt, size_t initial_len,
    nw_protocol_options_t quic_opts, dispatch_queue_t queue,
    nw_quic_ready_cb_t ready_cb, nw_quic_data_cb_t data_cb) {
    pthread_once(&g_quic_ossl_once, _quic_ossl_init_once);

    ngtcp2_pkt_hd hd;
    if (ngtcp2_accept(&hd, initial_pkt, initial_len) != 0) return NULL;

    nw_quic_session_t *qs = calloc(1, sizeof(*qs));
    if (!qs) return NULL;
    atomic_init(&qs->refs, 1);
    pthread_mutex_init(&qs->lock, NULL);
    qs->is_server = true;
    qs->udp_fd = udp_fd;
    qs->default_stream_id = -1;
    qs->last_recv_stream_id = -1;
    memcpy(&qs->local_addr, local_addr, local_len);
    qs->local_len = local_len;
    memcpy(&qs->remote_addr, remote_addr, remote_len);
    qs->remote_len = remote_len;
    dispatch_retain(queue);
    qs->queue = queue;
    if (ready_cb) qs->ready_cb = Block_copy(ready_cb);
    if (data_cb) qs->data_cb = Block_copy(data_cb);

    nw_sec_opts_info_t info;
    _nw_tls_extract_sec_opts(quic_opts ? quic_opts->sec_opts : NULL, &info);

    qs->ssl_ctx = SSL_CTX_new(TLS_server_method());
    if (!qs->ssl_ctx) { _nw_quic_destroy(qs); return NULL; }
    SSL_CTX_set_min_proto_version(qs->ssl_ctx, TLS1_3_VERSION);
    SSL_CTX_set_max_proto_version(qs->ssl_ctx, TLS1_3_VERSION);
    if (_nw_tls_configure_ssl_ctx_identity(qs->ssl_ctx, &info, NULL, NULL) != 0) {
        _nw_quic_destroy(qs);
        return NULL;
    }
    qs->alpn_wire_len = _quic_encode_alpn(info.alpn, qs->alpn_wire, sizeof(qs->alpn_wire));
    if (qs->alpn_wire_len > 0) {
        SSL_CTX_set_alpn_select_cb(qs->ssl_ctx, _quic_server_alpn_cb, qs);
    }

    qs->ssl = SSL_new(qs->ssl_ctx);
    if (!qs->ssl) { _nw_quic_destroy(qs); return NULL; }
    SSL_set_accept_state(qs->ssl);

    if (ngtcp2_crypto_ossl_configure_server_session(qs->ssl) != 0) {
        _nw_quic_destroy(qs);
        return NULL;
    }
    qs->conn_ref.get_conn = _quic_get_conn;
    qs->conn_ref.user_data = qs;
    SSL_set_app_data(qs->ssl, &qs->conn_ref);

    if (ngtcp2_crypto_ossl_ctx_new(&qs->ossl_ctx, qs->ssl) != 0) {
        _nw_quic_destroy(qs);
        return NULL;
    }

    ngtcp2_cid scid;
    scid.datalen = 16;
    arc4random_buf(scid.data, 16);
    qs->scid = scid;

    ngtcp2_callbacks cbs = {0};
    cbs.recv_client_initial = ngtcp2_crypto_recv_client_initial_cb;
    cbs.recv_crypto_data = ngtcp2_crypto_recv_crypto_data_cb;
    cbs.encrypt = ngtcp2_crypto_encrypt_cb;
    cbs.decrypt = ngtcp2_crypto_decrypt_cb;
    cbs.hp_mask = ngtcp2_crypto_hp_mask_cb;
    cbs.update_key = ngtcp2_crypto_update_key_cb;
    cbs.delete_crypto_aead_ctx = ngtcp2_crypto_delete_crypto_aead_ctx_cb;
    cbs.delete_crypto_cipher_ctx = ngtcp2_crypto_delete_crypto_cipher_ctx_cb;
    cbs.get_path_challenge_data = ngtcp2_crypto_get_path_challenge_data_cb;
    cbs.rand = _quic_rand_cb;
    cbs.get_new_connection_id = _quic_get_new_cid_cb;
    cbs.handshake_completed = _quic_handshake_completed_cb;
    cbs.recv_stream_data = _quic_recv_stream_data_cb;
    cbs.extend_max_local_streams_bidi = _quic_extend_max_streams_cb;

    ngtcp2_settings settings;
    ngtcp2_settings_default(&settings);
    settings.initial_ts = _quic_now();

    ngtcp2_transport_params tp;
    _quic_fill_transport_params(&tp, quic_opts);
    tp.original_dcid = hd.dcid;
    tp.original_dcid_present = 1;
    arc4random_buf(tp.stateless_reset_token, sizeof(tp.stateless_reset_token));
    tp.stateless_reset_token_present = 1;

    ngtcp2_path path = {
        .local = { .addr = (struct sockaddr *)&qs->local_addr, .addrlen = qs->local_len },
        .remote = { .addr = (struct sockaddr *)&qs->remote_addr, .addrlen = qs->remote_len },
    };

    if (ngtcp2_conn_server_new(&qs->conn, &hd.scid, &scid, &path, hd.version,
                               &cbs, &settings, &tp, NULL, qs) != 0) {
        _nw_quic_destroy(qs);
        return NULL;
    }
    ngtcp2_conn_set_tls_native_handle(qs->conn, qs->ossl_ctx);
    _quic_init_timer(qs);

    if (_nw_quic_feed_packet(qs, initial_pkt, initial_len, remote_addr, remote_len) != 0) {
        _nw_quic_destroy(qs);
        return NULL;
    }
    return qs;
}

int _nw_quic_start(nw_quic_session_t *qs) {
    if (!qs) return -1;
    pthread_mutex_lock(&qs->lock);
    int rv = _quic_write_packets_locked(qs);
    pthread_mutex_unlock(&qs->lock);
    return rv;
}

int _nw_quic_feed_packet(nw_quic_session_t *qs, const uint8_t *pkt, size_t len,
    const struct sockaddr *from, socklen_t from_len) {
    if (!qs || !pkt || len == 0) return -1;
    pthread_mutex_lock(&qs->lock);
    if (qs->closed || !qs->conn) {
        pthread_mutex_unlock(&qs->lock);
        return -1;
    }
    if (from && from_len > 0 && from_len <= sizeof(qs->remote_addr)) {
        memcpy(&qs->remote_addr, from, from_len);
        qs->remote_len = from_len;
    }
    ngtcp2_path path = {
        .local = { .addr = (struct sockaddr *)&qs->local_addr, .addrlen = qs->local_len },
        .remote = { .addr = (struct sockaddr *)&qs->remote_addr, .addrlen = qs->remote_len },
    };
    ngtcp2_pkt_info pi = {0};
    int rv = ngtcp2_conn_read_pkt(qs->conn, &path, &pi, pkt, len, _quic_now());
    if (rv != 0 && rv != NGTCP2_ERR_DRAINING && rv != NGTCP2_ERR_CLOSING) {
        qs->closed = true;
        if (!qs->handshake_done)
            _nw_quic_notify_ready_locked(qs, -9800, nw_error_domain_tls);
        pthread_mutex_unlock(&qs->lock);
        return -1;
    }
    _quic_write_packets_locked(qs);
    pthread_mutex_unlock(&qs->lock);
    return 0;
}

int _nw_quic_send_stream(nw_quic_session_t *qs, int64_t stream_id,
    const uint8_t *data, size_t len, bool fin, uint64_t *out_stream_id) {
    if (!qs) return -1;
    pthread_mutex_lock(&qs->lock);
    if (qs->closed || !qs->conn) {
        pthread_mutex_unlock(&qs->lock);
        return -1;
    }
    if (stream_id < 0) {
        if (!qs->is_server) {
            if (qs->default_stream_id < 0) {
                int64_t sid = -1;
                if (ngtcp2_conn_open_bidi_stream(qs->conn, &sid, NULL) != 0) {
                    pthread_mutex_unlock(&qs->lock);
                    return -1;
                }
                qs->default_stream_id = sid;
            }
            stream_id = qs->default_stream_id;
        } else {
            if (qs->last_recv_stream_id >= 0) {
                stream_id = qs->last_recv_stream_id;
            } else {
                if (qs->default_stream_id < 0) {
                    int64_t sid = -1;
                    if (ngtcp2_conn_open_bidi_stream(qs->conn, &sid, NULL) != 0) {
                        pthread_mutex_unlock(&qs->lock);
                        return -1;
                    }
                    qs->default_stream_id = sid;
                }
                stream_id = qs->default_stream_id;
            }
        }
    }
    if (out_stream_id) *out_stream_id = (uint64_t)stream_id;

    struct nw_quic_tx_chunk *ch = calloc(1, sizeof(*ch));
    if (!ch) { pthread_mutex_unlock(&qs->lock); return -1; }
    ch->stream_id = stream_id;
    ch->fin = fin;
    if (data && len > 0) {
        ch->data = malloc(len);
        if (!ch->data) { free(ch); pthread_mutex_unlock(&qs->lock); return -1; }
        memcpy(ch->data, data, len);
        ch->len = len;
    }
    if (qs->tx_tail) qs->tx_tail->next = ch;
    else qs->tx_head = ch;
    qs->tx_tail = ch;

    int rv = _quic_write_packets_locked(qs);
    pthread_mutex_unlock(&qs->lock);
    return rv;
}

bool _nw_quic_match_dcid(nw_quic_session_t *qs, const uint8_t *pkt, size_t len) {
    if (!qs || !qs->conn || !pkt || len == 0) return false;
    ngtcp2_version_cid vc;
    if (ngtcp2_pkt_decode_version_cid(&vc, pkt, len, qs->scid.datalen) != 0) return false;
    if (vc.dcidlen == qs->scid.datalen && memcmp(vc.dcid, qs->scid.data, vc.dcidlen) == 0) {
        return true;
    }
    return false;
}

sec_protocol_metadata_t _nw_quic_copy_sec_metadata(nw_quic_session_t *qs) {
    return qs ? _nw_tls_retain_sec_metadata(qs->sec_meta) : NULL;
}

static void _nw_quic_free(nw_quic_session_t *qs) {
    if (!qs) return;
    struct nw_quic_tx_chunk *ch = qs->tx_head;
    while (ch) {
        struct nw_quic_tx_chunk *nx = ch->next;
        free(ch->data);
        free(ch);
        ch = nx;
    }
    if (qs->sec_meta) _nw_tls_release_sec_metadata(qs->sec_meta);
    if (qs->verify_opts) nw_release(qs->verify_opts);
    free(qs->verify_hostname);
    if (qs->ready_cb) Block_release(qs->ready_cb);
    if (qs->data_cb) Block_release(qs->data_cb);
    if (qs->queue) dispatch_release(qs->queue);
    pthread_mutex_destroy(&qs->lock);
    free(qs);
}

void _nw_quic_destroy(nw_quic_session_t *qs) {
    if (!qs) return;
    pthread_mutex_lock(&qs->lock);
    if (qs->destroyed) {
        pthread_mutex_unlock(&qs->lock);
        return;
    }
    qs->destroyed = true;
    qs->closed = true;
    dispatch_source_t ts = qs->timer_src;
    qs->timer_src = NULL;
    SSL *ssl = qs->ssl;
    qs->ssl = NULL;
    ngtcp2_conn *conn = qs->conn;
    qs->conn = NULL;
    ngtcp2_crypto_ossl_ctx *ossl = qs->ossl_ctx;
    qs->ossl_ctx = NULL;
    SSL_CTX *ctx = qs->ssl_ctx;
    qs->ssl_ctx = NULL;
    pthread_mutex_unlock(&qs->lock);

    if (ts) {
        dispatch_source_cancel(ts);
        dispatch_release(ts);
    }
    if (ssl) SSL_set_app_data(ssl, NULL);
    if (conn) ngtcp2_conn_del(conn);
    if (ossl) ngtcp2_crypto_ossl_ctx_del(ossl);
    if (ssl) SSL_free(ssl);
    if (ctx) SSL_CTX_free(ctx);
    _nw_quic_release(qs);
}
