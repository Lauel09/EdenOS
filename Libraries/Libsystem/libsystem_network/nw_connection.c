/* SPDX-License-Identifier: MPL-2.0 */
#include "nw_internal.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <Block.h>

/* ---- Helper: inspect protocol stack ---- */

static bool _params_is_udp(nw_parameters_t par) {
    return par && par->stack && par->stack->transport && par->stack->transport->proto_id == NW_PROTO_UDP;
}

static nw_protocol_options_t _params_find_proto(nw_parameters_t par, int proto_id) {
    if (!par || !par->stack) return NULL;
    for (size_t i = 0; i < par->stack->app_count; i++) {
        if (par->stack->app_protos[i] && par->stack->app_protos[i]->proto_id == proto_id) {
            return par->stack->app_protos[i];
        }
    }
    if (par->stack->transport && par->stack->transport->proto_id == proto_id) {
        return par->stack->transport;
    }
    return NULL;
}

static nw_protocol_options_t _params_find_tls(nw_parameters_t par) {
    return _params_find_proto(par, NW_PROTO_TLS);
}

static nw_protocol_options_t _params_find_tcp(nw_parameters_t par) {
    return _params_find_proto(par, NW_PROTO_TCP);
}

static nw_protocol_options_t _params_find_ws(nw_parameters_t par) {
    return _params_find_proto(par, NW_PROTO_WS);
}

static nw_protocol_options_t _params_find_quic(nw_parameters_t par) {
    return _params_find_proto(par, NW_PROTO_QUIC);
}

/* ---- Pending receive / send / QUIC rx queues ---- */

struct nw_recv_req {
    uint32_t min_len;
    uint32_t max_len;
    bool message_mode;
    nw_connection_receive_completion_t completion;
    struct nw_recv_req *next;
};

struct nw_send_req {
    uint8_t *buf;
    size_t len;
    size_t offset;
    bool is_complete;
    bool raw_encoded;
    nw_ws_opcode_t ws_opcode;
    int64_t quic_stream_id;
    nw_connection_send_completion_t completion;
    struct nw_send_req *next;
};

struct nw_quic_rx_chunk {
    uint64_t stream_id;
    uint8_t *data;
    size_t len;
    bool fin;
    struct nw_quic_rx_chunk *next;
};

struct nw_connection_s {
    struct nw_object_base base;
    pthread_mutex_t lock;
    nw_endpoint_t endpoint;
    nw_parameters_t parameters;
    dispatch_queue_t queue;
    nw_connection_state_changed_handler_t state_handler;
    nw_connection_state_t state;
    int fd;
    bool is_udp;
    bool is_quic;
    bool is_server_accepted;
    bool udp_peer_valid;
    struct sockaddr_storage udp_peer;
    socklen_t udp_peer_len;
    uint8_t *udp_initial_pkt;
    size_t udp_initial_len;
    nw_tls_session_t *tls;
    bool tls_handshake_done;
    nw_ws_session_t *ws;
    bool ws_handshake_done;
    nw_quic_session_t *quic;
    bool quic_ready;
    struct nw_quic_rx_chunk *quic_rx_head, *quic_rx_tail;
    nw_he_race_t *he_race;
    nw_bonjour_resolve_t *bonjour_resolve;
    bool connecting;
    dispatch_source_t read_src;
    dispatch_source_t write_src;
    bool read_resumed;
    bool write_resumed;
    struct nw_recv_req *recv_head, *recv_tail;
    struct nw_send_req *send_head, *send_tail;
};

static void _conn_fail_all_queues_locked(struct nw_connection_s *c, nw_error_t err) {
    struct nw_recv_req *rr = c->recv_head;
    c->recv_head = c->recv_tail = NULL;
    while (rr) {
        struct nw_recv_req *nx = rr->next;
        if (rr->completion) {
            nw_connection_receive_completion_t cb = rr->completion;
            nw_error_t e = err ? (nw_error_t)nw_retain(err) : NULL;
            dispatch_queue_t q = c->queue;
            if (q) {
                dispatch_async(q, ^{ cb(NULL, NULL, true, e); nw_release(e); Block_release(cb); });
            } else {
                cb(NULL, NULL, true, e);
                nw_release(e);
                Block_release(cb);
            }
        }
        free(rr);
        rr = nx;
    }
    struct nw_send_req *sr = c->send_head;
    c->send_head = c->send_tail = NULL;
    while (sr) {
        struct nw_send_req *nx = sr->next;
        if (sr->completion) {
            nw_connection_send_completion_t cb = sr->completion;
            nw_error_t e = err ? (nw_error_t)nw_retain(err) : NULL;
            dispatch_queue_t q = c->queue;
            if (q) {
                dispatch_async(q, ^{ cb(e); nw_release(e); Block_release(cb); });
            } else {
                cb(e);
                nw_release(e);
                Block_release(cb);
            }
        }
        free(sr->buf);
        free(sr);
        sr = nx;
    }
    struct nw_quic_rx_chunk *qc = c->quic_rx_head;
    c->quic_rx_head = c->quic_rx_tail = NULL;
    while (qc) {
        struct nw_quic_rx_chunk *nx = qc->next;
        free(qc->data);
        free(qc);
        qc = nx;
    }
}

static void _conn_stop_sources_locked(struct nw_connection_s *c) {
    if (c->read_src) {
        if (!c->read_resumed) dispatch_resume(c->read_src);
        dispatch_source_cancel(c->read_src);
        dispatch_release(c->read_src);
        c->read_src = NULL;
        c->read_resumed = false;
    }
    if (c->write_src) {
        if (!c->write_resumed) dispatch_resume(c->write_src);
        dispatch_source_cancel(c->write_src);
        dispatch_release(c->write_src);
        c->write_src = NULL;
        c->write_resumed = false;
    }
}

static void _conn_set_state_locked(struct nw_connection_s *c, nw_connection_state_t st, nw_error_t err) {
    if (c->state == nw_connection_state_cancelled) return;
    if (c->state == st && !err) return;
    c->state = st;
    nw_connection_state_changed_handler_t h = c->state_handler ? Block_copy(c->state_handler) : NULL;
    dispatch_queue_t q = c->queue;
    nw_error_t e = err ? (nw_error_t)nw_retain(err) : NULL;
    if (h) {
        if (q) {
            nw_retain(c);
            dispatch_async(q, ^{
                h(st, e);
                nw_release(e);
                Block_release(h);
                nw_release(c);
            });
        } else {
            h(st, e);
            nw_release(e);
            Block_release(h);
        }
    } else {
        nw_release(e);
    }
}

static void _conn_enable_read_locked(struct nw_connection_s *c, bool enable) {
    if (!c->read_src) return;
    if (enable && !c->read_resumed) {
        dispatch_resume(c->read_src);
        c->read_resumed = true;
    } else if (!enable && c->read_resumed) {
        dispatch_suspend(c->read_src);
        c->read_resumed = false;
    }
}

static void _conn_enable_write_locked(struct nw_connection_s *c, bool enable) {
    if (!c->write_src) return;
    if (enable && !c->write_resumed) {
        dispatch_resume(c->write_src);
        c->write_resumed = true;
    } else if (!enable && c->write_resumed) {
        dispatch_suspend(c->write_src);
        c->write_resumed = false;
    }
}

static void _conn_dispose(void *p) {
    struct nw_connection_s *c = (struct nw_connection_s *)p;
    _conn_stop_sources_locked(c);
    if (c->he_race) {
        _nw_he_cancel(c->he_race);
        c->he_race = NULL;
    }
    if (c->bonjour_resolve) {
        _nw_bonjour_resolve_cancel(c->bonjour_resolve);
        c->bonjour_resolve = NULL;
    }
    if (c->quic) {
        _nw_quic_destroy(c->quic);
        c->quic = NULL;
    }
    if (c->ws) {
        _nw_ws_destroy(c->ws);
        c->ws = NULL;
    }
    if (c->tls) {
        _nw_tls_destroy(c->tls);
        c->tls = NULL;
    }
    if (c->fd >= 0 && !(c->is_udp && c->is_server_accepted)) {
        close(c->fd);
        c->fd = -1;
    }
    free(c->udp_initial_pkt);
    struct nw_quic_rx_chunk *qc = c->quic_rx_head;
    while (qc) {
        struct nw_quic_rx_chunk *nx = qc->next;
        free(qc->data);
        free(qc);
        qc = nx;
    }
    nw_release(c->endpoint);
    nw_release(c->parameters);
    if (c->state_handler) Block_release(c->state_handler);
    if (c->queue) dispatch_release(c->queue);
    pthread_mutex_destroy(&c->lock);
}

/* Raw transport read/write adapters for WebSocket layer (TLS or plain TCP) */
static ssize_t _conn_raw_read(void *ctx, void *buf, size_t len) {
    struct nw_connection_s *c = (struct nw_connection_s *)ctx;
    if (c->tls) {
        return _nw_tls_read(c->tls, buf, len);
    }
    ssize_t n = recv(c->fd, buf, len, 0);
    if (n < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) return -2;
        return -1;
    }
    return n;
}

static ssize_t _conn_raw_write(void *ctx, const void *buf, size_t len) {
    struct nw_connection_s *c = (struct nw_connection_s *)ctx;
    if (c->tls) {
        return _nw_tls_write(c->tls, buf, len);
    }
    ssize_t n = send(c->fd, buf, len, 0);
    if (n < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) return -3;
        return -1;
    }
    return n;
}

static void _conn_pump_io(struct nw_connection_s *c);

static void _conn_schedule_pump_io(struct nw_connection_s *c) {
    if (!c) return;
    nw_retain(c);
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0), ^{
        _conn_pump_io(c);
        nw_release(c);
    });
}

static void _conn_attach_sources_locked(struct nw_connection_s *c) {
    if (c->fd < 0 || !c->queue) return;
    dispatch_queue_t q = dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0);

    c->read_src = dispatch_source_create(DISPATCH_SOURCE_TYPE_READ, (uintptr_t)c->fd, 0, q);
    c->write_src = dispatch_source_create(DISPATCH_SOURCE_TYPE_WRITE, (uintptr_t)c->fd, 0, q);
    c->read_resumed = false;
    c->write_resumed = false;

    if (c->read_src) {
        nw_retain(c);
        dispatch_source_set_event_handler(c->read_src, ^{ _conn_pump_io(c); });
        dispatch_source_set_cancel_handler(c->read_src, ^{ nw_release(c); });
    }
    if (c->write_src) {
        nw_retain(c);
        dispatch_source_set_event_handler(c->write_src, ^{ _conn_pump_io(c); });
        dispatch_source_set_cancel_handler(c->write_src, ^{ nw_release(c); });
    }
}

/* ---- QUIC helpers ---- */

static void _conn_quic_drain_rx_locked(struct nw_connection_s *c) {
    if (!c->quic_ready) return;
    while (c->recv_head && c->quic_rx_head) {
        struct nw_recv_req *rr = c->recv_head;
        struct nw_quic_rx_chunk *qc = c->quic_rx_head;
        c->recv_head = rr->next;
        if (!c->recv_head) c->recv_tail = NULL;
        c->quic_rx_head = qc->next;
        if (!c->quic_rx_head) c->quic_rx_tail = NULL;

        dispatch_data_t dd = (qc->data && qc->len > 0)
            ? dispatch_data_create(qc->data, qc->len, NULL, DISPATCH_DATA_DESTRUCTOR_DEFAULT)
            : NULL;
        nw_content_context_t ctx = nw_content_context_create("quic_stream");
        if (ctx) {
            nw_protocol_metadata_t qm = _nw_protocol_metadata_create(NW_PROTO_QUIC, NULL, 0, 0);
            if (qm) {
                qm->quic_stream_id = qc->stream_id;
                nw_content_context_set_metadata_for_protocol(ctx, qm);
                nw_release(qm);
            }
        }
        bool fin = qc->fin;
        nw_connection_receive_completion_t cb = rr->completion;
        free(qc->data);
        free(qc);
        free(rr);

        if (cb) {
            pthread_mutex_unlock(&c->lock);
            cb(dd, ctx ? ctx : _nw_content_context_default_stream, fin, NULL);
            Block_release(cb);
            pthread_mutex_lock(&c->lock);
        }
        if (dd) dispatch_release(dd);
        nw_release(ctx);
    }
}

static void _conn_quic_drain_tx_locked(struct nw_connection_s *c) {
    if (!c->quic || !c->quic_ready) return;
    while (c->send_head) {
        struct nw_send_req *sr = c->send_head;
        c->send_head = sr->next;
        if (!c->send_head) c->send_tail = NULL;

        uint64_t out_sid = 0;
        int rc = _nw_quic_send_stream(c->quic, sr->quic_stream_id, sr->buf, sr->len,
                                      sr->is_complete, &out_sid);
        nw_connection_send_completion_t cb = sr->completion;
        free(sr->buf);
        free(sr);
        if (cb) {
            nw_error_t e = (rc < 0) ? _nw_error_create(nw_error_domain_posix, EIO) : NULL;
            pthread_mutex_unlock(&c->lock);
            cb(e);
            nw_release(e);
            Block_release(cb);
            pthread_mutex_lock(&c->lock);
        }
    }
}

static void _conn_quic_start_client_locked(struct nw_connection_s *c) {
    struct sockaddr_storage local;
    socklen_t local_len = sizeof(local);
    memset(&local, 0, sizeof(local));
    if (getsockname(c->fd, (struct sockaddr *)&local, &local_len) < 0) {
        nw_error_t e = _nw_error_create(nw_error_domain_posix, errno);
        _conn_set_state_locked(c, nw_connection_state_failed, e);
        _conn_fail_all_queues_locked(c, e);
        nw_release(e);
        return;
    }

    nw_protocol_options_t qopts = _params_find_quic(c->parameters);
    const char *host = (c->endpoint && c->endpoint->hostname) ? c->endpoint->hostname : "localhost";

    nw_retain(c);
    nw_quic_ready_cb_t ready_cb = ^(int32_t err_code, nw_error_domain_t err_dom) {
        pthread_mutex_lock(&c->lock);
        if (c->state == nw_connection_state_cancelled) {
            pthread_mutex_unlock(&c->lock);
            return;
        }
        if (err_code != 0) {
            nw_error_t e = _nw_error_create(err_dom, err_code);
            _conn_stop_sources_locked(c);
            _conn_set_state_locked(c, nw_connection_state_failed, e);
            _conn_fail_all_queues_locked(c, e);
            nw_release(e);
        } else {
            c->quic_ready = true;
            _conn_set_state_locked(c, nw_connection_state_ready, NULL);
            _conn_quic_drain_tx_locked(c);
            _conn_quic_drain_rx_locked(c);
        }
        pthread_mutex_unlock(&c->lock);
    };

    nw_quic_data_cb_t data_cb = ^(uint64_t stream_id, const uint8_t *data, size_t len, bool fin) {
        pthread_mutex_lock(&c->lock);
        if (c->state == nw_connection_state_cancelled ||
            c->state == nw_connection_state_failed) {
            pthread_mutex_unlock(&c->lock);
            return;
        }
        struct nw_quic_rx_chunk *qc = calloc(1, sizeof(*qc));
        if (qc) {
            qc->stream_id = stream_id;
            qc->fin = fin;
            if (data && len > 0) {
                qc->data = malloc(len);
                if (qc->data) {
                    memcpy(qc->data, data, len);
                    qc->len = len;
                }
            }
            if (c->quic_rx_tail) c->quic_rx_tail->next = qc;
            else c->quic_rx_head = qc;
            c->quic_rx_tail = qc;
            _conn_quic_drain_rx_locked(c);
        }
        pthread_mutex_unlock(&c->lock);
    };

    c->quic = _nw_quic_client_create(c->fd, (struct sockaddr *)&local, local_len,
        (struct sockaddr *)&c->udp_peer, c->udp_peer_len, host, qopts, c->queue,
        ready_cb, data_cb);
    nw_release(c);

    if (!c->quic) {
        nw_error_t e = _nw_error_create(nw_error_domain_tls, -9800);
        _conn_set_state_locked(c, nw_connection_state_failed, e);
        _conn_fail_all_queues_locked(c, e);
        nw_release(e);
        return;
    }

    /* Attach UDP read source to feed packets into ngtcp2 */
    c->read_src = dispatch_source_create(DISPATCH_SOURCE_TYPE_READ, (uintptr_t)c->fd, 0,
        dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0));
    if (c->read_src) {
        nw_retain(c);
        int fd = c->fd;
        dispatch_source_set_event_handler(c->read_src, ^{
            uint8_t pkt[2048];
            for (;;) {
                struct sockaddr_storage from;
                socklen_t flen = sizeof(from);
                ssize_t n = recvfrom(fd, pkt, sizeof(pkt), 0, (struct sockaddr *)&from, &flen);
                if (n <= 0) break;
                pthread_mutex_lock(&c->lock);
                nw_quic_session_t *qs = c->quic;
                if (qs && c->state != nw_connection_state_cancelled) {
                    pthread_mutex_unlock(&c->lock);
                    _nw_quic_feed_packet(qs, pkt, (size_t)n, (struct sockaddr *)&from, flen);
                } else {
                    pthread_mutex_unlock(&c->lock);
                    break;
                }
            }
        });
        dispatch_source_set_cancel_handler(c->read_src, ^{ nw_release(c); });
        dispatch_resume(c->read_src);
        c->read_resumed = true;
    }

    if (_nw_quic_start(c->quic) < 0) {
        nw_error_t e = _nw_error_create(nw_error_domain_tls, -9800);
        _conn_stop_sources_locked(c);
        _conn_set_state_locked(c, nw_connection_state_failed, e);
        _conn_fail_all_queues_locked(c, e);
        nw_release(e);
    }
}

/* ---- Main TCP / TLS / WS / UDP I/O pump ---- */

static void _conn_enter_ws_or_ready_locked(struct nw_connection_s *c) {
    nw_protocol_options_t ws_opts = _params_find_ws(c->parameters);
    if (ws_opts && !c->ws) {
        const char *host = (c->endpoint && c->endpoint->hostname) ? c->endpoint->hostname : "localhost";
        c->ws = _nw_ws_create(c->is_server_accepted, ws_opts, host, "/");
        if (!c->ws) {
            nw_error_t e = _nw_error_create(nw_error_domain_posix, ENOMEM);
            _conn_stop_sources_locked(c);
            _conn_set_state_locked(c, nw_connection_state_failed, e);
            _conn_fail_all_queues_locked(c, e);
            nw_release(e);
            return;
        }
        return;
    }
    if (!ws_opts) {
        _conn_set_state_locked(c, nw_connection_state_ready, NULL);
    }
}

static void _conn_pump_io(struct nw_connection_s *c) {
    pthread_mutex_lock(&c->lock);
    if (c->state == nw_connection_state_cancelled || c->state == nw_connection_state_failed) {
        _conn_enable_read_locked(c, false);
        _conn_enable_write_locked(c, false);
        pthread_mutex_unlock(&c->lock);
        return;
    }

    if (c->is_quic) {
        _conn_quic_drain_tx_locked(c);
        _conn_quic_drain_rx_locked(c);
        pthread_mutex_unlock(&c->lock);
        return;
    }

    /* Step 1: Finish non-blocking TCP connect() if in progress (address endpoint) */
    if (c->connecting) {
        int soerr = 0;
        socklen_t slen = sizeof(soerr);
        if (getsockopt(c->fd, SOL_SOCKET, SO_ERROR, &soerr, &slen) < 0) soerr = errno;
        if (soerr == EINPROGRESS) {
            _conn_enable_write_locked(c, true);
            pthread_mutex_unlock(&c->lock);
            return;
        }
        c->connecting = false;
        if (soerr != 0) {
            nw_error_t e = _nw_error_create(nw_error_domain_posix, soerr);
            _conn_stop_sources_locked(c);
            _conn_set_state_locked(c, nw_connection_state_failed, e);
            _conn_fail_all_queues_locked(c, e);
            nw_release(e);
            pthread_mutex_unlock(&c->lock);
            return;
        }
        nw_protocol_options_t tls_opts = _params_find_tls(c->parameters);
        if (tls_opts && !c->tls) {
            int32_t serr = 0;
            const char *host = c->endpoint ? c->endpoint->hostname : NULL;
            c->tls = _nw_tls_client_create(c->fd, host, tls_opts, &serr);
            if (!c->tls) {
                nw_error_t e = _nw_error_create(nw_error_domain_tls, serr ? serr : -9800);
                _conn_stop_sources_locked(c);
                _conn_set_state_locked(c, nw_connection_state_failed, e);
                _conn_fail_all_queues_locked(c, e);
                nw_release(e);
                pthread_mutex_unlock(&c->lock);
                return;
            }
        }
        if (!c->tls) {
            _conn_enter_ws_or_ready_locked(c);
        }
    }

    /* Step 2: Progress TLS handshake if active */
    if (c->tls && !c->tls_handshake_done) {
        int32_t err_code = 0;
        nw_error_domain_t err_dom = nw_error_domain_tls;
        int step = _nw_tls_handshake_step(c->tls, &err_code, &err_dom);
        if (step == 1) {
            _conn_enable_read_locked(c, true);
            _conn_enable_write_locked(c, false);
            pthread_mutex_unlock(&c->lock);
            return;
        } else if (step == 2) {
            _conn_enable_read_locked(c, false);
            _conn_enable_write_locked(c, true);
            pthread_mutex_unlock(&c->lock);
            return;
        } else if (step < 0) {
            nw_error_t e = _nw_error_create(err_dom, err_code ? err_code : -9800);
            _conn_stop_sources_locked(c);
            _conn_set_state_locked(c, nw_connection_state_failed, e);
            _conn_fail_all_queues_locked(c, e);
            nw_release(e);
            pthread_mutex_unlock(&c->lock);
            return;
        }
        c->tls_handshake_done = true;
        _conn_enter_ws_or_ready_locked(c);
    }

    /* Step 2b: Progress WebSocket HTTP Upgrade handshake if active */
    if (c->ws && !c->ws_handshake_done) {
        int step = _nw_ws_handshake_step(c->ws, _conn_raw_read, _conn_raw_write, c);
        if (step == 1) {
            _conn_enable_read_locked(c, true);
            _conn_enable_write_locked(c, false);
            pthread_mutex_unlock(&c->lock);
            return;
        } else if (step == 2) {
            _conn_enable_read_locked(c, false);
            _conn_enable_write_locked(c, true);
            pthread_mutex_unlock(&c->lock);
            return;
        } else if (step < 0) {
            nw_error_t e = _nw_error_create(nw_error_domain_posix, EPROTO);
            _conn_stop_sources_locked(c);
            _conn_set_state_locked(c, nw_connection_state_failed, e);
            _conn_fail_all_queues_locked(c, e);
            nw_release(e);
            pthread_mutex_unlock(&c->lock);
            return;
        }
        c->ws_handshake_done = true;
        _conn_set_state_locked(c, nw_connection_state_ready, NULL);
    }

    /* Step 3: Drain pending sends */
    bool need_write = false;
    while (c->send_head) {
        struct nw_send_req *sr = c->send_head;
        /* If WebSocket is active and frame not yet wire-encoded, encode now */
        if (c->ws && c->ws_handshake_done && !sr->raw_encoded) {
            size_t wire_len = 0;
            uint8_t *wire = _nw_ws_encode_frame(c->ws, sr->ws_opcode, sr->buf, sr->len, &wire_len);
            if (!wire) {
                nw_error_t e = _nw_error_create(nw_error_domain_posix, ENOMEM);
                c->send_head = sr->next;
                if (!c->send_head) c->send_tail = NULL;
                nw_connection_send_completion_t cb = sr->completion;
                free(sr->buf);
                free(sr);
                if (cb) {
                    pthread_mutex_unlock(&c->lock);
                    cb(e);
                    Block_release(cb);
                    pthread_mutex_lock(&c->lock);
                }
                nw_release(e);
                continue;
            }
            free(sr->buf);
            sr->buf = wire;
            sr->len = wire_len;
            sr->offset = 0;
            sr->raw_encoded = true;
        }

        if (sr->len == 0) {
            c->send_head = sr->next;
            if (!c->send_head) c->send_tail = NULL;
            if (sr->is_complete && !c->is_udp && !c->tls && !c->ws) shutdown(c->fd, SHUT_WR);
            nw_connection_send_completion_t cb = sr->completion;
            free(sr->buf);
            free(sr);
            if (cb) {
                pthread_mutex_unlock(&c->lock);
                cb(NULL);
                Block_release(cb);
                pthread_mutex_lock(&c->lock);
            }
            continue;
        }
        ssize_t n = 0;
        if (c->tls) {
            n = _nw_tls_write(c->tls, sr->buf + sr->offset, sr->len - sr->offset);
            if (n == -2 || n == -3) {
                need_write = (n == -3);
                if (n == -2) _conn_enable_read_locked(c, true);
                break;
            }
        } else if (c->is_udp && c->udp_peer_valid) {
            n = sendto(c->fd, sr->buf + sr->offset, sr->len - sr->offset, 0,
                       (struct sockaddr *)&c->udp_peer, c->udp_peer_len);
            if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) { need_write = true; break; }
        } else {
            n = send(c->fd, sr->buf + sr->offset, sr->len - sr->offset, 0);
            if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) { need_write = true; break; }
        }
        if (n <= 0) {
            nw_error_t e = _nw_error_create(nw_error_domain_posix, errno ? errno : EIO);
            c->send_head = sr->next;
            if (!c->send_head) c->send_tail = NULL;
            nw_connection_send_completion_t cb = sr->completion;
            free(sr->buf);
            free(sr);
            if (cb) {
                pthread_mutex_unlock(&c->lock);
                cb(e);
                Block_release(cb);
                pthread_mutex_lock(&c->lock);
            }
            nw_release(e);
            break;
        }
        sr->offset += (size_t)n;
        if (sr->offset >= sr->len) {
            c->send_head = sr->next;
            if (!c->send_head) c->send_tail = NULL;
            if (sr->is_complete && !c->is_udp && !c->tls && !c->ws) shutdown(c->fd, SHUT_WR);
            nw_connection_send_completion_t cb = sr->completion;
            free(sr->buf);
            free(sr);
            if (cb) {
                pthread_mutex_unlock(&c->lock);
                cb(NULL);
                Block_release(cb);
                pthread_mutex_lock(&c->lock);
            }
        }
    }

    /* Step 4: Drain pending receives */
    bool need_read = false;
    while (c->recv_head) {
        struct nw_recv_req *rr = c->recv_head;

        /* WebSocket framed receive */
        if (c->ws && c->ws_handshake_done) {
            uint8_t *payload = NULL;
            size_t plen = 0;
            nw_ws_opcode_t op = nw_ws_opcode_invalid;
            nw_ws_close_code_t close_code = nw_ws_close_code_no_status_received;
            uint8_t *pong = NULL;
            size_t pong_len = 0;
            int wrc = 0;

            if (_nw_ws_has_buffered_frame(c->ws)) {
                wrc = _nw_ws_feed(c->ws, NULL, 0, &payload, &plen, &op, &close_code, &pong, &pong_len);
            }
            if (wrc == 0) {
                uint8_t tmp[16384];
                ssize_t n = _conn_raw_read(c, tmp, sizeof(tmp));
                if (n == -2) { need_read = true; break; }
                if (n == -3) { need_write = true; break; }
                if (n == 0) {
                    c->recv_head = rr->next;
                    if (!c->recv_head) c->recv_tail = NULL;
                    nw_connection_receive_completion_t cb = rr->completion;
                    free(rr);
                    if (cb) {
                        pthread_mutex_unlock(&c->lock);
                        cb(NULL, _nw_content_context_final_send, true, NULL);
                        Block_release(cb);
                        pthread_mutex_lock(&c->lock);
                    }
                    break;
                }
                if (n < 0) {
                    nw_error_t e = _nw_error_create(nw_error_domain_posix, errno ? errno : EIO);
                    c->recv_head = rr->next;
                    if (!c->recv_head) c->recv_tail = NULL;
                    nw_connection_receive_completion_t cb = rr->completion;
                    free(rr);
                    if (cb) {
                        pthread_mutex_unlock(&c->lock);
                        cb(NULL, NULL, true, e);
                        Block_release(cb);
                        pthread_mutex_lock(&c->lock);
                    }
                    nw_release(e);
                    break;
                }
                wrc = _nw_ws_feed(c->ws, tmp, (size_t)n, &payload, &plen, &op, &close_code, &pong, &pong_len);
            }

            if (pong && pong_len > 0) {
                struct nw_send_req *psr = calloc(1, sizeof(*psr));
                if (psr) {
                    psr->buf = pong;
                    psr->len = pong_len;
                    psr->raw_encoded = true;
                    if (c->send_tail) c->send_tail->next = psr;
                    else c->send_head = psr;
                    c->send_tail = psr;
                    need_write = true;
                } else {
                    free(pong);
                }
            }

            if (wrc == 0) {
                need_read = true;
                break;
            }
            if (wrc < 0) {
                nw_error_t e = _nw_error_create(nw_error_domain_posix, EPROTO);
                c->recv_head = rr->next;
                if (!c->recv_head) c->recv_tail = NULL;
                nw_connection_receive_completion_t cb = rr->completion;
                free(rr);
                if (cb) {
                    pthread_mutex_unlock(&c->lock);
                    cb(NULL, NULL, true, e);
                    Block_release(cb);
                    pthread_mutex_lock(&c->lock);
                }
                nw_release(e);
                break;
            }

            c->recv_head = rr->next;
            if (!c->recv_head) c->recv_tail = NULL;
            nw_connection_receive_completion_t cb = rr->completion;
            free(rr);

            dispatch_data_t dd = (payload && plen > 0)
                ? dispatch_data_create(payload, plen, NULL, DISPATCH_DATA_DESTRUCTOR_DEFAULT)
                : NULL;
            free(payload);

            nw_content_context_t ctx = nw_content_context_create("ws_msg");
            if (ctx) {
                nw_protocol_metadata_t wsm = nw_ws_create_metadata(op);
                if (wsm) {
                    wsm->ws_close_code = close_code;
                    nw_content_context_set_metadata_for_protocol(ctx, wsm);
                    nw_release(wsm);
                }
            }
            if (cb) {
                pthread_mutex_unlock(&c->lock);
                cb(dd, ctx ? ctx : _nw_content_context_default_message, true, NULL);
                Block_release(cb);
                pthread_mutex_lock(&c->lock);
            }
            if (dd) dispatch_release(dd);
            nw_release(ctx);
            continue;
        }

        /* Deliver buffered initial UDP datagram for server-accepted UDP connection */
        if (c->udp_initial_pkt) {
            uint8_t *pkt = c->udp_initial_pkt;
            size_t plen = c->udp_initial_len;
            c->udp_initial_pkt = NULL;
            c->udp_initial_len = 0;
            c->recv_head = rr->next;
            if (!c->recv_head) c->recv_tail = NULL;
            nw_connection_receive_completion_t cb = rr->completion;
            free(rr);
            dispatch_data_t dd = dispatch_data_create(pkt, plen, NULL, DISPATCH_DATA_DESTRUCTOR_DEFAULT);
            free(pkt);
            if (cb) {
                pthread_mutex_unlock(&c->lock);
                cb(dd, _nw_content_context_default_message, true, NULL);
                Block_release(cb);
                pthread_mutex_lock(&c->lock);
            }
            if (dd) dispatch_release(dd);
            continue;
        }

        uint32_t want = rr->max_len ? rr->max_len : 65536;
        if (want > 65536) want = 65536;
        uint8_t *tmp = malloc(want);
        if (!tmp) break;
        ssize_t n = 0;
        if (c->tls) {
            n = _nw_tls_read(c->tls, tmp, want);
            if (n == -2 || n == -3) {
                free(tmp);
                if (n == -2) need_read = true;
                else need_write = true;
                break;
            }
        } else if (c->is_udp) {
            struct sockaddr_storage from;
            socklen_t fromlen = sizeof(from);
            n = recvfrom(c->fd, tmp, want, 0, (struct sockaddr *)&from, &fromlen);
            if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
                free(tmp);
                need_read = true;
                break;
            }
        } else {
            n = recv(c->fd, tmp, want, 0);
            if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
                free(tmp);
                need_read = true;
                break;
            }
        }

        c->recv_head = rr->next;
        if (!c->recv_head) c->recv_tail = NULL;
        nw_connection_receive_completion_t cb = rr->completion;
        bool is_msg = rr->message_mode;
        free(rr);

        if (n > 0) {
            dispatch_data_t dd = dispatch_data_create(tmp, (size_t)n, NULL, DISPATCH_DATA_DESTRUCTOR_DEFAULT);
            free(tmp);
            if (cb) {
                pthread_mutex_unlock(&c->lock);
                cb(dd, _nw_content_context_default_message, c->is_udp || is_msg, NULL);
                Block_release(cb);
                pthread_mutex_lock(&c->lock);
            }
            if (dd) dispatch_release(dd);
        } else if (n == 0) {
            free(tmp);
            if (cb) {
                pthread_mutex_unlock(&c->lock);
                cb(NULL, _nw_content_context_final_send, true, NULL);
                Block_release(cb);
                pthread_mutex_lock(&c->lock);
            }
            break;
        } else {
            int errv = errno ? errno : EIO;
            free(tmp);
            nw_error_t e = _nw_error_create(nw_error_domain_posix, errv);
            if (cb) {
                pthread_mutex_unlock(&c->lock);
                cb(NULL, NULL, true, e);
                Block_release(cb);
                pthread_mutex_lock(&c->lock);
            }
            nw_release(e);
            break;
        }
    }

    _conn_enable_read_locked(c, need_read || (c->recv_head != NULL && !c->udp_initial_pkt));
    _conn_enable_write_locked(c, need_write || (c->send_head != NULL));
    pthread_mutex_unlock(&c->lock);
}

/* ---- Connection lifecycle ---- */

nw_connection_t nw_connection_create(nw_endpoint_t endpoint, nw_parameters_t parameters) {
    if (!endpoint || !parameters) return NULL;
    struct nw_connection_s *c = _nw_alloc(sizeof(*c), NW_KIND_CONNECTION, _conn_dispose);
    if (!c) return NULL;
    pthread_mutex_init(&c->lock, NULL);
    c->endpoint = (nw_endpoint_t)nw_retain(endpoint);
    c->parameters = (nw_parameters_t)nw_retain(parameters);
    c->state = nw_connection_state_invalid;
    c->fd = -1;
    c->is_quic = (_params_find_quic(parameters) != NULL);
    c->is_udp = _params_is_udp(parameters) || c->is_quic;
    return c;
}

void nw_connection_set_queue(nw_connection_t connection, dispatch_queue_t queue) {
    if (!connection) return;
    pthread_mutex_lock(&connection->lock);
    if (connection->queue) dispatch_release(connection->queue);
    if (queue) dispatch_retain(queue);
    connection->queue = queue;
    pthread_mutex_unlock(&connection->lock);
}

void nw_connection_set_state_changed_handler(nw_connection_t connection, nw_connection_state_changed_handler_t handler) {
    if (!connection) return;
    pthread_mutex_lock(&connection->lock);
    if (connection->state_handler) Block_release(connection->state_handler);
    connection->state_handler = handler ? Block_copy(handler) : NULL;
    pthread_mutex_unlock(&connection->lock);
}

static void _conn_on_he_complete(struct nw_connection_s *connection, int fd,
    const struct sockaddr_storage *peer, socklen_t plen,
    nw_error_domain_t err_dom, int32_t err_code) {
    pthread_mutex_lock(&connection->lock);
    connection->he_race = NULL;
    if (connection->state == nw_connection_state_cancelled) {
        if (fd >= 0) close(fd);
        pthread_mutex_unlock(&connection->lock);
        return;
    }
    if (fd < 0) {
        nw_error_t e = _nw_error_create(err_dom, err_code ? err_code : ECONNREFUSED);
        _conn_set_state_locked(connection, nw_connection_state_failed, e);
        _conn_fail_all_queues_locked(connection, e);
        nw_release(e);
        pthread_mutex_unlock(&connection->lock);
        return;
    }

    connection->fd = fd;
    if (peer && plen > 0) {
        memcpy(&connection->udp_peer, peer, plen);
        connection->udp_peer_len = plen;
        connection->udp_peer_valid = true;
    }

    if (connection->is_quic) {
        _conn_quic_start_client_locked(connection);
        pthread_mutex_unlock(&connection->lock);
        return;
    }

    _conn_attach_sources_locked(connection);

    if (connection->is_udp) {
        _conn_set_state_locked(connection, nw_connection_state_ready, NULL);
        pthread_mutex_unlock(&connection->lock);
        _conn_schedule_pump_io(connection);
        return;
    }

    nw_protocol_options_t tls_opts = _params_find_tls(connection->parameters);
    if (tls_opts) {
        int32_t serr = 0;
        const char *host = connection->endpoint ? connection->endpoint->hostname : NULL;
        connection->tls = _nw_tls_client_create(fd, host, tls_opts, &serr);
        if (!connection->tls) {
            nw_error_t e = _nw_error_create(nw_error_domain_tls, serr ? serr : -9800);
            _conn_stop_sources_locked(connection);
            _conn_set_state_locked(connection, nw_connection_state_failed, e);
            _conn_fail_all_queues_locked(connection, e);
            nw_release(e);
            pthread_mutex_unlock(&connection->lock);
            return;
        }
        pthread_mutex_unlock(&connection->lock);
        _conn_schedule_pump_io(connection);
        return;
    }

    _conn_enter_ws_or_ready_locked(connection);
    pthread_mutex_unlock(&connection->lock);
    _conn_schedule_pump_io(connection);
}

static void _conn_start_happy_eyeballs_locked(struct nw_connection_s *connection,
    const char *host, uint16_t port) {
    nw_protocol_options_t tcp_opts = _params_find_tcp(connection->parameters);
    bool reuse = connection->parameters->reuse_local_address;
    nw_retain(connection);
    connection->he_race = _nw_he_start(host, port, connection->is_udp, tcp_opts, reuse,
        connection->queue,
        ^(int fd, const struct sockaddr_storage *peer, socklen_t plen,
          nw_error_domain_t err_dom, int32_t err_code) {
            _conn_on_he_complete(connection, fd, peer, plen, err_dom, err_code);
            nw_release(connection);
        });
    if (!connection->he_race) {
        nw_release(connection);
        nw_error_t e = _nw_error_create(nw_error_domain_posix, ENOMEM);
        _conn_set_state_locked(connection, nw_connection_state_failed, e);
        _conn_fail_all_queues_locked(connection, e);
        nw_release(e);
    }
}

void nw_connection_start(nw_connection_t connection) {
    if (!connection) return;
    pthread_mutex_lock(&connection->lock);
    if (connection->state != nw_connection_state_invalid) {
        pthread_mutex_unlock(&connection->lock);
        return;
    }
    if (!connection->queue) {
        connection->queue = dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0);
        dispatch_retain(connection->queue);
    }
    dispatch_queue_t q = connection->queue;
    _conn_set_state_locked(connection, nw_connection_state_preparing, NULL);
    nw_retain(connection);
    pthread_mutex_unlock(&connection->lock);

    dispatch_async(q, ^{
        pthread_mutex_lock(&connection->lock);
        if (connection->state == nw_connection_state_cancelled) {
            pthread_mutex_unlock(&connection->lock);
            nw_release(connection);
            return;
        }

        /* Server-accepted connection already has an open fd */
        if (connection->is_server_accepted && connection->fd >= 0) {
            if (connection->is_quic) {
                struct sockaddr_storage local;
                socklen_t local_len = sizeof(local);
                memset(&local, 0, sizeof(local));
                getsockname(connection->fd, (struct sockaddr *)&local, &local_len);
                nw_protocol_options_t qopts = _params_find_quic(connection->parameters);
                nw_retain(connection);
                nw_quic_ready_cb_t ready_cb = ^(int32_t err_code, nw_error_domain_t err_dom) {
                    pthread_mutex_lock(&connection->lock);
                    if (connection->state != nw_connection_state_cancelled) {
                        if (err_code != 0) {
                            nw_error_t e = _nw_error_create(err_dom, err_code);
                            _conn_set_state_locked(connection, nw_connection_state_failed, e);
                            _conn_fail_all_queues_locked(connection, e);
                            nw_release(e);
                        } else {
                            connection->quic_ready = true;
                            _conn_set_state_locked(connection, nw_connection_state_ready, NULL);
                            _conn_quic_drain_tx_locked(connection);
                            _conn_quic_drain_rx_locked(connection);
                        }
                    }
                    pthread_mutex_unlock(&connection->lock);
                };
                nw_quic_data_cb_t data_cb = ^(uint64_t stream_id, const uint8_t *data, size_t len, bool fin) {
                    pthread_mutex_lock(&connection->lock);
                    if (connection->state != nw_connection_state_cancelled &&
                        connection->state != nw_connection_state_failed) {
                        struct nw_quic_rx_chunk *qc = calloc(1, sizeof(*qc));
                        if (qc) {
                            qc->stream_id = stream_id;
                            qc->fin = fin;
                            if (data && len > 0) {
                                qc->data = malloc(len);
                                if (qc->data) {
                                    memcpy(qc->data, data, len);
                                    qc->len = len;
                                }
                            }
                            if (connection->quic_rx_tail) connection->quic_rx_tail->next = qc;
                            else connection->quic_rx_head = qc;
                            connection->quic_rx_tail = qc;
                            _conn_quic_drain_rx_locked(connection);
                        }
                    }
                    pthread_mutex_unlock(&connection->lock);
                };
                connection->quic = _nw_quic_server_accept(connection->fd,
                    (struct sockaddr *)&local, local_len,
                    (struct sockaddr *)&connection->udp_peer, connection->udp_peer_len,
                    connection->udp_initial_pkt, connection->udp_initial_len,
                    qopts, connection->queue, ready_cb, data_cb);
                free(connection->udp_initial_pkt);
                connection->udp_initial_pkt = NULL;
                connection->udp_initial_len = 0;
                nw_release(connection);
                if (!connection->quic) {
                    nw_error_t e = _nw_error_create(nw_error_domain_tls, -9800);
                    _conn_set_state_locked(connection, nw_connection_state_failed, e);
                    _conn_fail_all_queues_locked(connection, e);
                    nw_release(e);
                }
                pthread_mutex_unlock(&connection->lock);
                nw_release(connection);
                return;
            }
            if (connection->is_udp) {
                _conn_set_state_locked(connection, nw_connection_state_ready, NULL);
                pthread_mutex_unlock(&connection->lock);
                _conn_schedule_pump_io(connection);
                nw_release(connection);
                return;
            }
            _conn_attach_sources_locked(connection);
            nw_protocol_options_t tls_opts = _params_find_tls(connection->parameters);
            if (tls_opts && !connection->tls) {
                int32_t serr = 0;
                connection->tls = _nw_tls_server_create(connection->fd, tls_opts, NULL, NULL, &serr);
                if (!connection->tls) {
                    nw_error_t e = _nw_error_create(nw_error_domain_tls, serr ? serr : -9800);
                    _conn_stop_sources_locked(connection);
                    _conn_set_state_locked(connection, nw_connection_state_failed, e);
                    _conn_fail_all_queues_locked(connection, e);
                    nw_release(e);
                    pthread_mutex_unlock(&connection->lock);
                    nw_release(connection);
                    return;
                }
                _conn_enable_read_locked(connection, true);
                pthread_mutex_unlock(&connection->lock);
                _conn_schedule_pump_io(connection);
                nw_release(connection);
                return;
            }
            _conn_enter_ws_or_ready_locked(connection);
            pthread_mutex_unlock(&connection->lock);
            _conn_schedule_pump_io(connection);
            nw_release(connection);
            return;
        }

        /* Outbound Bonjour service endpoint: resolve first, then Happy Eyeballs */
        if (connection->endpoint->type == nw_endpoint_type_bonjour_service) {
            nw_retain(connection);
            connection->bonjour_resolve = _nw_bonjour_resolve(
                connection->endpoint->bonjour_name,
                connection->endpoint->bonjour_type,
                connection->endpoint->bonjour_domain,
                connection->queue,
                ^(const char *hosttarget, uint16_t port, int32_t err) {
                    pthread_mutex_lock(&connection->lock);
                    connection->bonjour_resolve = NULL;
                    if (connection->state == nw_connection_state_cancelled) {
                        pthread_mutex_unlock(&connection->lock);
                        nw_release(connection);
                        return;
                    }
                    if (err != 0 || !hosttarget || port == 0) {
                        nw_error_t e = _nw_error_create(nw_error_domain_dns, err ? err : -65537);
                        _conn_set_state_locked(connection, nw_connection_state_failed, e);
                        _conn_fail_all_queues_locked(connection, e);
                        nw_release(e);
                        pthread_mutex_unlock(&connection->lock);
                        nw_release(connection);
                        return;
                    }
                    _conn_start_happy_eyeballs_locked(connection, hosttarget, port);
                    pthread_mutex_unlock(&connection->lock);
                    nw_release(connection);
                });
            pthread_mutex_unlock(&connection->lock);
            nw_release(connection);
            return;
        }

        /* Outbound direct address endpoint */
        if (connection->endpoint->type == nw_endpoint_type_address && connection->endpoint->addr_len > 0) {
            int fam = connection->endpoint->addr.ss_family;
            int socktype = connection->is_udp ? SOCK_DGRAM : SOCK_STREAM;
            int fd = socket(fam, socktype, 0);
            if (fd < 0) {
                nw_error_t e = _nw_error_create(nw_error_domain_posix, errno);
                _conn_set_state_locked(connection, nw_connection_state_failed, e);
                _conn_fail_all_queues_locked(connection, e);
                nw_release(e);
                pthread_mutex_unlock(&connection->lock);
                nw_release(connection);
                return;
            }
            int fl = fcntl(fd, F_GETFL, 0);
            fcntl(fd, F_SETFL, fl | O_NONBLOCK);
            int one = 1;
            setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
            if (!connection->is_udp) {
                nw_protocol_options_t tcp = _params_find_tcp(connection->parameters);
                if (tcp && tcp->no_delay) setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
                if (tcp && tcp->keepalive) setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &one, sizeof(one));
            }
            if (connection->parameters->reuse_local_address) {
                setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
            }
            int rc = connect(fd, (struct sockaddr *)&connection->endpoint->addr, connection->endpoint->addr_len);
            if (rc < 0 && errno != EINPROGRESS) {
                int errv = errno;
                close(fd);
                nw_error_t e = _nw_error_create(nw_error_domain_posix, errv);
                _conn_set_state_locked(connection, nw_connection_state_failed, e);
                _conn_fail_all_queues_locked(connection, e);
                nw_release(e);
                pthread_mutex_unlock(&connection->lock);
                nw_release(connection);
                return;
            }
            connection->fd = fd;
            memcpy(&connection->udp_peer, &connection->endpoint->addr, connection->endpoint->addr_len);
            connection->udp_peer_len = connection->endpoint->addr_len;
            connection->udp_peer_valid = true;

            if (connection->is_quic) {
                _conn_quic_start_client_locked(connection);
                pthread_mutex_unlock(&connection->lock);
                nw_release(connection);
                return;
            }
            _conn_attach_sources_locked(connection);
            if (connection->is_udp) {
                _conn_set_state_locked(connection, nw_connection_state_ready, NULL);
                pthread_mutex_unlock(&connection->lock);
                _conn_schedule_pump_io(connection);
                nw_release(connection);
                return;
            }
            if (rc < 0 && errno == EINPROGRESS) {
                connection->connecting = true;
                _conn_enable_write_locked(connection, true);
                pthread_mutex_unlock(&connection->lock);
                nw_release(connection);
                return;
            }
            nw_protocol_options_t tls_opts = _params_find_tls(connection->parameters);
            if (tls_opts) {
                int32_t serr = 0;
                connection->tls = _nw_tls_client_create(fd, connection->endpoint->hostname, tls_opts, &serr);
                if (!connection->tls) {
                    nw_error_t e = _nw_error_create(nw_error_domain_tls, serr ? serr : -9800);
                    _conn_stop_sources_locked(connection);
                    _conn_set_state_locked(connection, nw_connection_state_failed, e);
                    _conn_fail_all_queues_locked(connection, e);
                    nw_release(e);
                    pthread_mutex_unlock(&connection->lock);
                    nw_release(connection);
                    return;
                }
                pthread_mutex_unlock(&connection->lock);
                _conn_schedule_pump_io(connection);
                nw_release(connection);
                return;
            }
            _conn_enter_ws_or_ready_locked(connection);
            pthread_mutex_unlock(&connection->lock);
            _conn_schedule_pump_io(connection);
            nw_release(connection);
            return;
        }

        /* Outbound host/URL endpoint: RFC 8305 Happy Eyeballs v2 via c-ares */
        const char *host = connection->endpoint->hostname;
        uint16_t port = connection->endpoint->port;
        if (!host || port == 0) {
            nw_error_t e = _nw_error_create(nw_error_domain_dns, EAI_NONAME);
            _conn_set_state_locked(connection, nw_connection_state_failed, e);
            _conn_fail_all_queues_locked(connection, e);
            nw_release(e);
            pthread_mutex_unlock(&connection->lock);
            nw_release(connection);
            return;
        }
        _conn_start_happy_eyeballs_locked(connection, host, port);
        pthread_mutex_unlock(&connection->lock);
        nw_release(connection);
    });
}

void nw_connection_cancel(nw_connection_t connection) {
    if (!connection) return;
    pthread_mutex_lock(&connection->lock);
    if (connection->state == nw_connection_state_cancelled) {
        pthread_mutex_unlock(&connection->lock);
        return;
    }
    _conn_stop_sources_locked(connection);
    if (connection->he_race) {
        _nw_he_cancel(connection->he_race);
        connection->he_race = NULL;
    }
    if (connection->bonjour_resolve) {
        _nw_bonjour_resolve_cancel(connection->bonjour_resolve);
        connection->bonjour_resolve = NULL;
    }
    if (connection->quic) {
        _nw_quic_destroy(connection->quic);
        connection->quic = NULL;
    }
    if (connection->ws) {
        _nw_ws_destroy(connection->ws);
        connection->ws = NULL;
    }
    if (connection->tls) {
        _nw_tls_destroy(connection->tls);
        connection->tls = NULL;
    }
    if (connection->fd >= 0 && !(connection->is_udp && connection->is_server_accepted)) {
        close(connection->fd);
        connection->fd = -1;
    }
    nw_error_t ce = _nw_error_create(nw_error_domain_posix, ECANCELED);
    _conn_fail_all_queues_locked(connection, ce);
    nw_release(ce);
    _conn_set_state_locked(connection, nw_connection_state_cancelled, NULL);
    pthread_mutex_unlock(&connection->lock);
}

void nw_connection_force_cancel(nw_connection_t connection) {
    nw_connection_cancel(connection);
}

void nw_connection_send(nw_connection_t connection, dispatch_data_t content,
    nw_content_context_t context, bool is_complete, nw_connection_send_completion_t completion) {
    if (!connection) return;
    struct nw_send_req *sr = calloc(1, sizeof(*sr));
    if (!sr) return;
    sr->is_complete = is_complete || (context && context->is_final);
    sr->ws_opcode = nw_ws_opcode_binary;
    sr->quic_stream_id = -1;

    if (context) {
        nw_protocol_definition_t ws_def = nw_protocol_copy_ws_definition();
        nw_protocol_metadata_t wsm = nw_content_context_copy_protocol_metadata(context, ws_def);
        nw_release(ws_def);
        if (wsm) {
            if (wsm->ws_opcode != nw_ws_opcode_invalid) sr->ws_opcode = wsm->ws_opcode;
            nw_release(wsm);
        }
        nw_protocol_definition_t q_def = nw_protocol_copy_quic_definition();
        nw_protocol_metadata_t qm = nw_content_context_copy_protocol_metadata(context, q_def);
        nw_release(q_def);
        if (qm) {
            sr->quic_stream_id = (int64_t)qm->quic_stream_id;
            nw_release(qm);
        }
    }

    if (completion && completion != _nw_connection_send_idempotent_content) {
        sr->completion = Block_copy(completion);
    }
    if (content) {
        size_t total = dispatch_data_get_size(content);
        if (total > 0) {
            sr->buf = malloc(total);
            if (sr->buf) {
                __block size_t pos = 0;
                dispatch_data_apply(content, ^bool(dispatch_data_t region, size_t offset, const void *buffer, size_t size) {
                    (void)region; (void)offset;
                    memcpy(sr->buf + pos, buffer, size);
                    pos += size;
                    return true;
                });
                sr->len = total;
            }
        }
    }

    pthread_mutex_lock(&connection->lock);
    if (connection->state == nw_connection_state_cancelled || connection->state == nw_connection_state_failed) {
        nw_connection_send_completion_t cb = sr->completion;
        free(sr->buf);
        free(sr);
        pthread_mutex_unlock(&connection->lock);
        if (cb) {
            nw_error_t e = _nw_error_create(nw_error_domain_posix, ECANCELED);
            cb(e);
            nw_release(e);
            Block_release(cb);
        }
        return;
    }
    if (connection->send_tail) connection->send_tail->next = sr;
    else connection->send_head = sr;
    connection->send_tail = sr;
    bool ready = (connection->state == nw_connection_state_ready);
    pthread_mutex_unlock(&connection->lock);

    if (ready) {
        _conn_schedule_pump_io(connection);
    }
}

static void _conn_enqueue_recv(nw_connection_t connection, uint32_t min_len, uint32_t max_len,
    bool msg_mode, nw_connection_receive_completion_t completion) {
    if (!connection || !completion) return;
    struct nw_recv_req *rr = calloc(1, sizeof(*rr));
    if (!rr) return;
    rr->min_len = min_len;
    rr->max_len = max_len;
    rr->message_mode = msg_mode;
    rr->completion = Block_copy(completion);

    pthread_mutex_lock(&connection->lock);
    if (connection->state == nw_connection_state_cancelled || connection->state == nw_connection_state_failed) {
        nw_connection_receive_completion_t cb = rr->completion;
        free(rr);
        pthread_mutex_unlock(&connection->lock);
        nw_error_t e = _nw_error_create(nw_error_domain_posix, ECANCELED);
        cb(NULL, NULL, true, e);
        nw_release(e);
        Block_release(cb);
        return;
    }
    if (connection->recv_tail) connection->recv_tail->next = rr;
    else connection->recv_head = rr;
    connection->recv_tail = rr;
    bool ready = (connection->state == nw_connection_state_ready);
    pthread_mutex_unlock(&connection->lock);

    if (ready) {
        _conn_schedule_pump_io(connection);
    }
}

void nw_connection_receive(nw_connection_t connection, uint32_t minimum_incomplete_length,
    uint32_t maximum_length, nw_connection_receive_completion_t completion) {
    _conn_enqueue_recv(connection, minimum_incomplete_length, maximum_length, false, completion);
}

void nw_connection_receive_message(nw_connection_t connection, nw_connection_receive_completion_t completion) {
    _conn_enqueue_recv(connection, 1, 65536, true, completion);
}

nw_endpoint_t nw_connection_copy_endpoint(nw_connection_t connection) {
    return (connection && connection->endpoint) ? (nw_endpoint_t)nw_retain(connection->endpoint) : NULL;
}

nw_parameters_t nw_connection_copy_parameters(nw_connection_t connection) {
    return (connection && connection->parameters) ? (nw_parameters_t)nw_retain(connection->parameters) : NULL;
}

nw_path_t nw_connection_copy_current_path(nw_connection_t connection) {
    (void)connection;
    return _nw_path_snapshot_create(false, nw_interface_type_other);
}

nw_protocol_metadata_t nw_connection_copy_protocol_metadata(nw_connection_t connection, nw_protocol_definition_t definition) {
    if (!connection || !definition) return NULL;
    pthread_mutex_lock(&connection->lock);
    nw_protocol_metadata_t meta = NULL;
    if (definition->proto_id == NW_PROTO_TLS && connection->tls) {
        sec_protocol_metadata_t sm = _nw_tls_copy_sec_metadata(connection->tls);
        meta = _nw_protocol_metadata_create(NW_PROTO_TLS, sm,
            _nw_tls_get_version(connection->tls), _nw_tls_get_cipher(connection->tls));
        if (meta) {
            meta->tls_session_resumed = _nw_tls_is_session_resumed(connection->tls);
        }
    } else if (definition->proto_id == NW_PROTO_QUIC && connection->quic) {
        sec_protocol_metadata_t sm = _nw_quic_copy_sec_metadata(connection->quic);
        meta = _nw_protocol_metadata_create(NW_PROTO_QUIC, sm, 0x0304, 0);
    } else if (definition->proto_id == NW_PROTO_WS && connection->ws) {
        meta = nw_ws_create_metadata(nw_ws_opcode_binary);
    } else if (definition->proto_id == NW_PROTO_TCP) {
        meta = _nw_protocol_metadata_create(NW_PROTO_TCP, NULL, 0, 0);
    }
    pthread_mutex_unlock(&connection->lock);
    return meta;
}

/* ---- nw_listener ---- */

#define NW_LISTENER_MAX_QUIC_CONNS 64

struct nw_listener_s {
    struct nw_object_base base;
    pthread_mutex_t lock;
    nw_parameters_t parameters;
    dispatch_queue_t queue;
    nw_listener_state_changed_handler_t state_handler;
    nw_listener_new_connection_handler_t new_conn_handler;
    nw_advertise_descriptor_t advertise_desc;
    nw_bonjour_reg_t *bonjour_reg;
    nw_listener_state_t state;
    uint16_t port;
    int listen_fd;
    bool is_udp;
    bool is_quic;
    dispatch_source_t accept_src;
    struct nw_connection_s *quic_conns[NW_LISTENER_MAX_QUIC_CONNS];
    size_t quic_conn_count;
};

static void _listener_dispose(void *p) {
    struct nw_listener_s *l = (struct nw_listener_s *)p;
    if (l->bonjour_reg) {
        _nw_bonjour_unregister(l->bonjour_reg);
        l->bonjour_reg = NULL;
    }
    if (l->accept_src) {
        dispatch_source_cancel(l->accept_src);
        dispatch_release(l->accept_src);
        l->accept_src = NULL;
    } else if (l->listen_fd >= 0) {
        close(l->listen_fd);
        l->listen_fd = -1;
    }
    for (size_t i = 0; i < l->quic_conn_count; i++) {
        nw_release(l->quic_conns[i]);
    }
    l->quic_conn_count = 0;
    nw_release(l->advertise_desc);
    nw_release(l->parameters);
    if (l->state_handler) Block_release(l->state_handler);
    if (l->new_conn_handler) Block_release(l->new_conn_handler);
    if (l->queue) dispatch_release(l->queue);
    pthread_mutex_destroy(&l->lock);
}

static void _listener_set_state_locked(struct nw_listener_s *l, nw_listener_state_t st, nw_error_t err) {
    if (l->state == nw_listener_state_cancelled) return;
    l->state = st;
    nw_listener_state_changed_handler_t h = l->state_handler ? Block_copy(l->state_handler) : NULL;
    dispatch_queue_t q = l->queue;
    nw_error_t e = err ? (nw_error_t)nw_retain(err) : NULL;
    if (h) {
        if (q) {
            dispatch_async(q, ^{ h(st, e); nw_release(e); Block_release(h); });
        } else {
            h(st, e);
            nw_release(e);
            Block_release(h);
        }
    } else {
        nw_release(e);
    }
}

nw_listener_t nw_listener_create(nw_parameters_t parameters) {
    if (!parameters) return NULL;
    struct nw_listener_s *l = _nw_alloc(sizeof(*l), NW_KIND_LISTENER, _listener_dispose);
    if (!l) return NULL;
    pthread_mutex_init(&l->lock, NULL);
    l->parameters = (nw_parameters_t)nw_retain(parameters);
    l->state = nw_listener_state_invalid;
    l->listen_fd = -1;
    l->is_quic = (_params_find_quic(parameters) != NULL);
    l->is_udp = _params_is_udp(parameters) || l->is_quic;
    if (parameters->local_endpoint) {
        l->port = parameters->local_endpoint->port;
    }
    return l;
}

nw_listener_t nw_listener_create_with_port(const char *port, nw_parameters_t parameters) {
    if (!port || !parameters) return NULL;
    nw_listener_t l = nw_listener_create(parameters);
    if (!l) return NULL;
    l->port = (uint16_t)strtoul(port, NULL, 10);
    return l;
}

void nw_listener_set_queue(nw_listener_t listener, dispatch_queue_t queue) {
    if (!listener) return;
    pthread_mutex_lock(&listener->lock);
    if (listener->queue) dispatch_release(listener->queue);
    if (queue) dispatch_retain(queue);
    listener->queue = queue;
    pthread_mutex_unlock(&listener->lock);
}

void nw_listener_set_state_changed_handler(nw_listener_t listener, nw_listener_state_changed_handler_t handler) {
    if (!listener) return;
    pthread_mutex_lock(&listener->lock);
    if (listener->state_handler) Block_release(listener->state_handler);
    listener->state_handler = handler ? Block_copy(handler) : NULL;
    pthread_mutex_unlock(&listener->lock);
}

void nw_listener_set_new_connection_handler(nw_listener_t listener, nw_listener_new_connection_handler_t handler) {
    if (!listener) return;
    pthread_mutex_lock(&listener->lock);
    if (listener->new_conn_handler) Block_release(listener->new_conn_handler);
    listener->new_conn_handler = handler ? Block_copy(handler) : NULL;
    pthread_mutex_unlock(&listener->lock);
}

void nw_listener_set_advertise_descriptor(nw_listener_t listener, nw_advertise_descriptor_t advertise_descriptor) {
    if (!listener) return;
    pthread_mutex_lock(&listener->lock);
    nw_release(listener->advertise_desc);
    listener->advertise_desc = advertise_descriptor ? (nw_advertise_descriptor_t)nw_retain(advertise_descriptor) : NULL;
    pthread_mutex_unlock(&listener->lock);
}

uint16_t nw_listener_get_port(nw_listener_t listener) {
    if (!listener) return 0;
    pthread_mutex_lock(&listener->lock);
    uint16_t p = listener->port;
    pthread_mutex_unlock(&listener->lock);
    return p;
}

static bool _sockaddr_equal(const struct sockaddr_storage *a, const struct sockaddr_storage *b) {
    if (a->ss_family != b->ss_family) return false;
    if (a->ss_family == AF_INET) {
        const struct sockaddr_in *a4 = (const struct sockaddr_in *)a;
        const struct sockaddr_in *b4 = (const struct sockaddr_in *)b;
        return a4->sin_port == b4->sin_port && a4->sin_addr.s_addr == b4->sin_addr.s_addr;
    }
    if (a->ss_family == AF_INET6) {
        const struct sockaddr_in6 *a6 = (const struct sockaddr_in6 *)a;
        const struct sockaddr_in6 *b6 = (const struct sockaddr_in6 *)b;
        return a6->sin6_port == b6->sin6_port &&
               memcmp(&a6->sin6_addr, &b6->sin6_addr, sizeof(a6->sin6_addr)) == 0;
    }
    return false;
}

void nw_listener_start(nw_listener_t listener) {
    if (!listener) return;
    pthread_mutex_lock(&listener->lock);
    if (listener->state != nw_listener_state_invalid) {
        pthread_mutex_unlock(&listener->lock);
        return;
    }
    if (!listener->queue) {
        listener->queue = dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0);
        dispatch_retain(listener->queue);
    }
    dispatch_queue_t q = listener->queue;

    int socktype = listener->is_udp ? SOCK_DGRAM : SOCK_STREAM;
    int fd = -1;
    int one = 1;
    int zero = 0;

    bool explicit_v4 = (listener->parameters->local_endpoint &&
        listener->parameters->local_endpoint->type == nw_endpoint_type_address &&
        listener->parameters->local_endpoint->addr.ss_family == AF_INET);
    bool explicit_v6 = (listener->parameters->local_endpoint &&
        listener->parameters->local_endpoint->type == nw_endpoint_type_address &&
        listener->parameters->local_endpoint->addr.ss_family == AF_INET6);

    /* Prefer dual-stack AF_INET6 (IPV6_V6ONLY = 0) unless explicit IPv4 local endpoint */
    if (!explicit_v4) {
        fd = socket(AF_INET6, socktype, 0);
        if (fd >= 0) {
            setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
            setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
            if (!explicit_v6) {
                setsockopt(fd, IPPROTO_IPV6, IPV6_V6ONLY, &zero, sizeof(zero));
            }
            struct sockaddr_in6 sin6;
            memset(&sin6, 0, sizeof(sin6));
            sin6.sin6_len = sizeof(sin6);
            sin6.sin6_family = AF_INET6;
            sin6.sin6_addr = in6addr_any;
            sin6.sin6_port = htons(listener->port);
            if (explicit_v6) {
                memcpy(&sin6, &listener->parameters->local_endpoint->addr, sizeof(sin6));
            }
            if (bind(fd, (struct sockaddr *)&sin6, sizeof(sin6)) == 0) {
                socklen_t slen = sizeof(sin6);
                if (getsockname(fd, (struct sockaddr *)&sin6, &slen) == 0) {
                    listener->port = ntohs(sin6.sin6_port);
                }
            } else {
                close(fd);
                fd = -1;
            }
        }
    }

    /* Fallback to AF_INET */
    if (fd < 0) {
        fd = socket(AF_INET, socktype, 0);
        if (fd < 0) {
            nw_error_t e = _nw_error_create(nw_error_domain_posix, errno);
            _listener_set_state_locked(listener, nw_listener_state_failed, e);
            nw_release(e);
            pthread_mutex_unlock(&listener->lock);
            return;
        }
        setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
        setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));

        struct sockaddr_in sin;
        memset(&sin, 0, sizeof(sin));
        sin.sin_len = sizeof(sin);
        sin.sin_family = AF_INET;
        sin.sin_addr.s_addr = htonl(INADDR_ANY);
        sin.sin_port = htons(listener->port);
        if (explicit_v4) {
            memcpy(&sin, &listener->parameters->local_endpoint->addr, sizeof(sin));
        }
        if (bind(fd, (struct sockaddr *)&sin, sizeof(sin)) < 0) {
            int errv = errno;
            close(fd);
            nw_error_t e = _nw_error_create(nw_error_domain_posix, errv);
            _listener_set_state_locked(listener, nw_listener_state_failed, e);
            nw_release(e);
            pthread_mutex_unlock(&listener->lock);
            return;
        }
        socklen_t slen = sizeof(sin);
        if (getsockname(fd, (struct sockaddr *)&sin, &slen) == 0) {
            listener->port = ntohs(sin.sin_port);
        }
    }

    int fl = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, fl | O_NONBLOCK);

    if (!listener->is_udp && listen(fd, 64) < 0) {
        int errv = errno;
        close(fd);
        nw_error_t e = _nw_error_create(nw_error_domain_posix, errv);
        _listener_set_state_locked(listener, nw_listener_state_failed, e);
        nw_release(e);
        pthread_mutex_unlock(&listener->lock);
        return;
    }

    listener->listen_fd = fd;
    dispatch_source_t src = dispatch_source_create(DISPATCH_SOURCE_TYPE_READ, (uintptr_t)fd, 0, q);
    listener->accept_src = src;
    nw_retain(listener);

    dispatch_source_set_event_handler(src, ^{
        for (;;) {
            if (listener->is_quic) {
                uint8_t buf[2048];
                struct sockaddr_storage peer;
                socklen_t plen = sizeof(peer);
                ssize_t n = recvfrom(fd, buf, sizeof(buf), 0, (struct sockaddr *)&peer, &plen);
                if (n <= 0) break;

                /* Demux to existing QUIC connection by DCID or peer */
                struct nw_connection_s *matched = NULL;
                pthread_mutex_lock(&listener->lock);
                for (size_t i = 0; i < listener->quic_conn_count; i++) {
                    struct nw_connection_s *qc = listener->quic_conns[i];
                    if (qc->quic && _nw_quic_match_dcid(qc->quic, buf, (size_t)n)) {
                        matched = (struct nw_connection_s *)nw_retain(qc);
                        break;
                    }
                    if (!qc->quic && qc->udp_peer_valid && _sockaddr_equal(&qc->udp_peer, &peer)) {
                        /* Already pending start for this peer */
                        matched = (struct nw_connection_s *)nw_retain(qc);
                        break;
                    }
                }
                if (matched) {
                    pthread_mutex_unlock(&listener->lock);
                    if (matched->quic) {
                        _nw_quic_feed_packet(matched->quic, buf, (size_t)n, (struct sockaddr *)&peer, plen);
                    }
                    nw_release(matched);
                    continue;
                }

                nw_listener_new_connection_handler_t nh = listener->new_conn_handler ? Block_copy(listener->new_conn_handler) : NULL;
                nw_parameters_t par = (nw_parameters_t)nw_retain(listener->parameters);
                pthread_mutex_unlock(&listener->lock);

                if (nh) {
                    nw_endpoint_t ep = nw_endpoint_create_address((struct sockaddr *)&peer);
                    struct nw_connection_s *nc = (struct nw_connection_s *)nw_connection_create(ep, par);
                    nw_release(ep);
                    if (nc) {
                        nc->fd = fd;
                        nc->is_server_accepted = true;
                        nc->is_udp = true;
                        nc->is_quic = true;
                        nc->udp_peer_valid = true;
                        memcpy(&nc->udp_peer, &peer, plen);
                        nc->udp_peer_len = plen;
                        nc->udp_initial_pkt = malloc((size_t)n);
                        if (nc->udp_initial_pkt) {
                            memcpy(nc->udp_initial_pkt, buf, (size_t)n);
                            nc->udp_initial_len = (size_t)n;
                        }
                        pthread_mutex_lock(&listener->lock);
                        if (listener->quic_conn_count < NW_LISTENER_MAX_QUIC_CONNS) {
                            listener->quic_conns[listener->quic_conn_count++] = (struct nw_connection_s *)nw_retain(nc);
                        }
                        pthread_mutex_unlock(&listener->lock);
                        nh(nc);
                        nw_release(nc);
                    }
                    Block_release(nh);
                }
                nw_release(par);
            } else if (listener->is_udp) {
                uint8_t buf[65536];
                struct sockaddr_storage peer;
                socklen_t plen = sizeof(peer);
                ssize_t n = recvfrom(fd, buf, sizeof(buf), 0, (struct sockaddr *)&peer, &plen);
                if (n <= 0) break;

                pthread_mutex_lock(&listener->lock);
                nw_listener_new_connection_handler_t nh = listener->new_conn_handler ? Block_copy(listener->new_conn_handler) : NULL;
                nw_parameters_t par = (nw_parameters_t)nw_retain(listener->parameters);
                pthread_mutex_unlock(&listener->lock);

                if (nh) {
                    nw_endpoint_t ep = nw_endpoint_create_address((struct sockaddr *)&peer);
                    struct nw_connection_s *nc = (struct nw_connection_s *)nw_connection_create(ep, par);
                    nw_release(ep);
                    if (nc) {
                        nc->fd = fd;
                        nc->is_server_accepted = true;
                        nc->is_udp = true;
                        nc->udp_peer_valid = true;
                        memcpy(&nc->udp_peer, &peer, plen);
                        nc->udp_peer_len = plen;
                        nc->udp_initial_pkt = malloc((size_t)n);
                        if (nc->udp_initial_pkt) {
                            memcpy(nc->udp_initial_pkt, buf, (size_t)n);
                            nc->udp_initial_len = (size_t)n;
                        }
                        nh(nc);
                        nw_release(nc);
                    }
                    Block_release(nh);
                }
                nw_release(par);
            } else {
                struct sockaddr_storage peer;
                socklen_t plen = sizeof(peer);
                int cfd = accept(fd, (struct sockaddr *)&peer, &plen);
                if (cfd < 0) break;
                int cfl = fcntl(cfd, F_GETFL, 0);
                fcntl(cfd, F_SETFL, cfl | O_NONBLOCK);
                int c_one = 1;
                setsockopt(cfd, SOL_SOCKET, SO_NOSIGPIPE, &c_one, sizeof(c_one));

                pthread_mutex_lock(&listener->lock);
                nw_listener_new_connection_handler_t nh = listener->new_conn_handler ? Block_copy(listener->new_conn_handler) : NULL;
                nw_parameters_t par = (nw_parameters_t)nw_retain(listener->parameters);
                pthread_mutex_unlock(&listener->lock);

                if (nh) {
                    nw_endpoint_t ep = nw_endpoint_create_address((struct sockaddr *)&peer);
                    struct nw_connection_s *nc = (struct nw_connection_s *)nw_connection_create(ep, par);
                    nw_release(ep);
                    if (nc) {
                        nc->fd = cfd;
                        nc->is_server_accepted = true;
                        nh(nc);
                        nw_release(nc);
                    } else {
                        close(cfd);
                    }
                    Block_release(nh);
                } else {
                    close(cfd);
                }
                nw_release(par);
            }
        }
    });

    dispatch_source_set_cancel_handler(src, ^{
        close(fd);
        nw_release(listener);
    });
    dispatch_resume(src);

    /* Advertise via Bonjour if advertise_descriptor was configured */
    if (listener->advertise_desc && listener->port > 0) {
        listener->bonjour_reg = _nw_bonjour_register(listener->advertise_desc, listener->port, q);
    }

    _listener_set_state_locked(listener, nw_listener_state_ready, NULL);
    pthread_mutex_unlock(&listener->lock);
}

void nw_listener_cancel(nw_listener_t listener) {
    if (!listener) return;
    pthread_mutex_lock(&listener->lock);
    if (listener->state == nw_listener_state_cancelled) {
        pthread_mutex_unlock(&listener->lock);
        return;
    }
    nw_bonjour_reg_t *reg = listener->bonjour_reg;
    listener->bonjour_reg = NULL;
    dispatch_source_t src = listener->accept_src;
    listener->accept_src = NULL;
    listener->listen_fd = -1;
    _listener_set_state_locked(listener, nw_listener_state_cancelled, NULL);
    pthread_mutex_unlock(&listener->lock);

    if (reg) _nw_bonjour_unregister(reg);
    if (src) {
        dispatch_source_cancel(src);
        dispatch_release(src);
    }
}
