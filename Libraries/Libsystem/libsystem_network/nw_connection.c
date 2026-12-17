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

static nw_protocol_options_t _params_find_tls(nw_parameters_t par) {
    if (!par || !par->stack) return NULL;
    for (size_t i = 0; i < par->stack->app_count; i++) {
        if (par->stack->app_protos[i] && par->stack->app_protos[i]->proto_id == NW_PROTO_TLS) {
            return par->stack->app_protos[i];
        }
    }
    return NULL;
}

static nw_protocol_options_t _params_find_tcp(nw_parameters_t par) {
    if (!par || !par->stack) return NULL;
    if (par->stack->transport && par->stack->transport->proto_id == NW_PROTO_TCP) {
        return par->stack->transport;
    }
    return NULL;
}

/* ---- Pending receive / send queues ---- */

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
    nw_connection_send_completion_t completion;
    struct nw_send_req *next;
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
    bool is_server_accepted;
    bool udp_peer_valid;
    struct sockaddr_storage udp_peer;
    socklen_t udp_peer_len;
    uint8_t *udp_initial_pkt;
    size_t udp_initial_len;
    nw_tls_session_t *tls;
    bool tls_handshake_done;
    bool connecting;
    struct sockaddr_storage addrs[8];
    socklen_t addr_lens[8];
    int addr_count;
    int addr_idx;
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
    if (c->tls) {
        _nw_tls_destroy(c->tls);
        c->tls = NULL;
    }
    if (c->fd >= 0 && !c->is_udp) {
        close(c->fd);
        c->fd = -1;
    } else if (c->fd >= 0 && c->is_udp && !c->is_server_accepted) {
        close(c->fd);
        c->fd = -1;
    }
    free(c->udp_initial_pkt);
    nw_release(c->endpoint);
    nw_release(c->parameters);
    if (c->state_handler) Block_release(c->state_handler);
    if (c->queue) dispatch_release(c->queue);
    pthread_mutex_destroy(&c->lock);
}

static void _conn_pump_io(struct nw_connection_s *c);

static void _conn_attach_sources_locked(struct nw_connection_s *c) {
    if (c->fd < 0 || !c->queue) return;
    dispatch_queue_t q = c->queue;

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

static void _conn_pump_io(struct nw_connection_s *c) {
    pthread_mutex_lock(&c->lock);
    if (c->state == nw_connection_state_cancelled || c->state == nw_connection_state_failed) {
        _conn_enable_read_locked(c, false);
        _conn_enable_write_locked(c, false);
        pthread_mutex_unlock(&c->lock);
        return;
    }

    /* Step 1: Finish non-blocking TCP connect() if in progress */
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
            if (c->addr_idx + 1 < c->addr_count) {
                _conn_stop_sources_locked(c);
                if (c->fd >= 0) { close(c->fd); c->fd = -1; }
                c->addr_idx++;
                int last_err = soerr;
                while (c->addr_idx < c->addr_count) {
                    int fam = c->addrs[c->addr_idx].ss_family;
                    int socktype = c->is_udp ? SOCK_DGRAM : SOCK_STREAM;
                    int nfd = socket(fam, socktype, 0);
                    if (nfd < 0) { last_err = errno; c->addr_idx++; continue; }
                    int fl = fcntl(nfd, F_GETFL, 0);
                    fcntl(nfd, F_SETFL, fl | O_NONBLOCK);
                    int one = 1;
                    setsockopt(nfd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
                    if (!c->is_udp) {
                        nw_protocol_options_t tcp = _params_find_tcp(c->parameters);
                        if (tcp && tcp->no_delay) setsockopt(nfd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
                        if (tcp && tcp->keepalive) setsockopt(nfd, SOL_SOCKET, SO_KEEPALIVE, &one, sizeof(one));
                    }
                    int rc = connect(nfd, (struct sockaddr *)&c->addrs[c->addr_idx], c->addr_lens[c->addr_idx]);
                    if (rc < 0 && errno != EINPROGRESS) {
                        last_err = errno;
                        close(nfd);
                        c->addr_idx++;
                        continue;
                    }
                    c->fd = nfd;
                    _conn_attach_sources_locked(c);
                    if (rc < 0 && errno == EINPROGRESS) {
                        c->connecting = true;
                        _conn_enable_write_locked(c, true);
                        pthread_mutex_unlock(&c->lock);
                        return;
                    }
                    last_err = 0;
                    break;
                }
                if (last_err != 0) {
                    nw_error_t e = _nw_error_create(nw_error_domain_posix, last_err);
                    _conn_stop_sources_locked(c);
                    _conn_set_state_locked(c, nw_connection_state_failed, e);
                    _conn_fail_all_queues_locked(c, e);
                    nw_release(e);
                    pthread_mutex_unlock(&c->lock);
                    return;
                }
            } else {
                nw_error_t e = _nw_error_create(nw_error_domain_posix, soerr);
                _conn_stop_sources_locked(c);
                _conn_set_state_locked(c, nw_connection_state_failed, e);
                _conn_fail_all_queues_locked(c, e);
                nw_release(e);
                pthread_mutex_unlock(&c->lock);
                return;
            }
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
            _conn_set_state_locked(c, nw_connection_state_ready, NULL);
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
        _conn_set_state_locked(c, nw_connection_state_ready, NULL);
    }

    /* Step 3: Drain pending sends */
    bool need_write = false;
    while (c->send_head) {
        struct nw_send_req *sr = c->send_head;
        if (sr->len == 0) {
            c->send_head = sr->next;
            if (!c->send_head) c->send_tail = NULL;
            if (sr->is_complete && !c->is_udp && !c->tls) shutdown(c->fd, SHUT_WR);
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
            if (sr->is_complete && !c->is_udp && !c->tls) shutdown(c->fd, SHUT_WR);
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

nw_connection_t nw_connection_create(nw_endpoint_t endpoint, nw_parameters_t parameters) {
    if (!endpoint || !parameters) return NULL;
    struct nw_connection_s *c = _nw_alloc(sizeof(*c), NW_KIND_CONNECTION, _conn_dispose);
    if (!c) return NULL;
    pthread_mutex_init(&c->lock, NULL);
    c->endpoint = (nw_endpoint_t)nw_retain(endpoint);
    c->parameters = (nw_parameters_t)nw_retain(parameters);
    c->state = nw_connection_state_invalid;
    c->fd = -1;
    c->is_udp = _params_is_udp(parameters);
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
            if (connection->is_udp) {
                _conn_set_state_locked(connection, nw_connection_state_ready, NULL);
                pthread_mutex_unlock(&connection->lock);
                _conn_pump_io(connection);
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
                _conn_pump_io(connection);
                nw_release(connection);
                return;
            }
            _conn_set_state_locked(connection, nw_connection_state_ready, NULL);
            pthread_mutex_unlock(&connection->lock);
            _conn_pump_io(connection);
            nw_release(connection);
            return;
        }

        /* Outbound connection: resolve endpoint into candidate list */
        connection->addr_count = 0;
        connection->addr_idx = 0;
        if (connection->endpoint->type == nw_endpoint_type_address && connection->endpoint->addr_len > 0) {
            memcpy(&connection->addrs[0], &connection->endpoint->addr, connection->endpoint->addr_len);
            connection->addr_lens[0] = connection->endpoint->addr_len;
            connection->addr_count = 1;
        } else {
            const char *host = connection->endpoint->hostname;
            const char *port = connection->endpoint->port_str;
            struct addrinfo hints = {0}, *res = NULL;
            hints.ai_socktype = connection->is_udp ? SOCK_DGRAM : SOCK_STREAM;
            hints.ai_family = AF_UNSPEC;
            int gai = getaddrinfo(host, port, &hints, &res);
            if (gai != 0 || !res) {
                nw_error_t e = _nw_error_create(nw_error_domain_dns, gai);
                _conn_set_state_locked(connection, nw_connection_state_failed, e);
                _conn_fail_all_queues_locked(connection, e);
                nw_release(e);
                pthread_mutex_unlock(&connection->lock);
                nw_release(connection);
                return;
            }
            for (struct addrinfo *rp = res; rp && connection->addr_count < 8; rp = rp->ai_next) {
                if (rp->ai_addrlen <= sizeof(connection->addrs[0])) {
                    memcpy(&connection->addrs[connection->addr_count], rp->ai_addr, rp->ai_addrlen);
                    connection->addr_lens[connection->addr_count] = rp->ai_addrlen;
                    connection->addr_count++;
                }
            }
            freeaddrinfo(res);
        }

        int socktype = connection->is_udp ? SOCK_DGRAM : SOCK_STREAM;
        int fd = -1;
        int rc = -1;
        int last_err = ECONNREFUSED;
        while (connection->addr_idx < connection->addr_count) {
            int fam = connection->addrs[connection->addr_idx].ss_family;
            fd = socket(fam, socktype, 0);
            if (fd < 0) { last_err = errno; connection->addr_idx++; continue; }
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
            rc = connect(fd, (struct sockaddr *)&connection->addrs[connection->addr_idx], connection->addr_lens[connection->addr_idx]);
            if (rc < 0 && errno != EINPROGRESS) {
                last_err = errno;
                close(fd);
                fd = -1;
                connection->addr_idx++;
                continue;
            }
            break;
        }
        if (fd < 0) {
            nw_error_t e = _nw_error_create(nw_error_domain_posix, last_err);
            _conn_set_state_locked(connection, nw_connection_state_failed, e);
            _conn_fail_all_queues_locked(connection, e);
            nw_release(e);
            pthread_mutex_unlock(&connection->lock);
            nw_release(connection);
            return;
        }
        connection->fd = fd;
        _conn_attach_sources_locked(connection);

        if (connection->is_udp) {
            _conn_set_state_locked(connection, nw_connection_state_ready, NULL);
            pthread_mutex_unlock(&connection->lock);
            _conn_pump_io(connection);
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

        /* Connected synchronously */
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
                nw_release(connection);
                return;
            }
            pthread_mutex_unlock(&connection->lock);
            _conn_pump_io(connection);
            nw_release(connection);
            return;
        }

        _conn_set_state_locked(connection, nw_connection_state_ready, NULL);
        pthread_mutex_unlock(&connection->lock);
        _conn_pump_io(connection);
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
    (void)context;
    if (!connection) return;
    struct nw_send_req *sr = calloc(1, sizeof(*sr));
    if (!sr) return;
    sr->is_complete = is_complete || (context && context->is_final);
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
    dispatch_queue_t q = connection->queue;
    bool ready = (connection->state == nw_connection_state_ready);
    if (ready && q) nw_retain(connection);
    pthread_mutex_unlock(&connection->lock);

    if (ready && q) {
        dispatch_async(q, ^{
            _conn_pump_io(connection);
            nw_release(connection);
        });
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
    dispatch_queue_t q = connection->queue;
    bool ready = (connection->state == nw_connection_state_ready);
    if (ready && q) nw_retain(connection);
    pthread_mutex_unlock(&connection->lock);

    if (ready && q) {
        dispatch_async(q, ^{
            _conn_pump_io(connection);
            nw_release(connection);
        });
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
    } else if (definition->proto_id == NW_PROTO_TCP) {
        meta = _nw_protocol_metadata_create(NW_PROTO_TCP, NULL, 0, 0);
    }
    pthread_mutex_unlock(&connection->lock);
    return meta;
}

/* ---- nw_listener ---- */

struct nw_listener_s {
    struct nw_object_base base;
    pthread_mutex_t lock;
    nw_parameters_t parameters;
    dispatch_queue_t queue;
    nw_listener_state_changed_handler_t state_handler;
    nw_listener_new_connection_handler_t new_conn_handler;
    nw_listener_state_t state;
    uint16_t port;
    int listen_fd;
    bool is_udp;
    dispatch_source_t accept_src;
};

static void _listener_dispose(void *p) {
    struct nw_listener_s *l = (struct nw_listener_s *)p;
    if (l->accept_src) {
        dispatch_source_cancel(l->accept_src);
        dispatch_release(l->accept_src);
        l->accept_src = NULL;
    } else if (l->listen_fd >= 0) {
        close(l->listen_fd);
        l->listen_fd = -1;
    }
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
    l->is_udp = _params_is_udp(parameters);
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

uint16_t nw_listener_get_port(nw_listener_t listener) {
    if (!listener) return 0;
    pthread_mutex_lock(&listener->lock);
    uint16_t p = listener->port;
    pthread_mutex_unlock(&listener->lock);
    return p;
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
    int fd = socket(AF_INET, socktype, 0);
    if (fd < 0) {
        nw_error_t e = _nw_error_create(nw_error_domain_posix, errno);
        _listener_set_state_locked(listener, nw_listener_state_failed, e);
        nw_release(e);
        pthread_mutex_unlock(&listener->lock);
        return;
    }
    int fl = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, fl | O_NONBLOCK);
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));

    struct sockaddr_in sin = {0};
    sin.sin_len = sizeof(sin);
    sin.sin_family = AF_INET;
    sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    sin.sin_port = htons(listener->port);
    if (listener->parameters->local_endpoint &&
        listener->parameters->local_endpoint->type == nw_endpoint_type_address &&
        listener->parameters->local_endpoint->addr.ss_family == AF_INET) {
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
            if (listener->is_udp) {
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
    dispatch_source_t src = listener->accept_src;
    listener->accept_src = NULL;
    listener->listen_fd = -1;
    _listener_set_state_locked(listener, nw_listener_state_cancelled, NULL);
    pthread_mutex_unlock(&listener->lock);

    if (src) {
        dispatch_source_cancel(src);
        dispatch_release(src);
    }
}
