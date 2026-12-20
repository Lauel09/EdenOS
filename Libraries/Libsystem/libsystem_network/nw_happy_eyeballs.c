/* SPDX-License-Identifier: MPL-2.0 */
#include "nw_internal.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <Block.h>
#include <ares.h>

#define NW_HE_MAX_ADDRS 16
#define NW_HE_MAX_SOCKS 16
#define NW_HE_DELAY_NS  (250LL * NSEC_PER_MSEC)

struct nw_he_attempt {
    int fd;
    struct sockaddr_storage addr;
    socklen_t addr_len;
    dispatch_source_t write_src;
    bool finished;
};

struct nw_he_ares_sock {
    ares_socket_t fd;
    dispatch_source_t rsrc;
    dispatch_source_t wsrc;
};

struct nw_he_race {
    pthread_mutex_t lock;
    _Atomic int refcount;
    bool done;
    bool cancelled;

    char *hostname;
    uint16_t port;
    bool is_udp;
    bool no_delay;
    bool keepalive;
    bool reuse_local;

    dispatch_queue_t queue;
    nw_he_completion_t completion;

    /* c-ares state */
    ares_channel channel;
    struct nw_he_ares_sock ares_socks[NW_HE_MAX_SOCKS];
    dispatch_source_t ares_timer;

    /* RFC 8305 interleaved address list & racing attempts */
    struct sockaddr_storage addrs[NW_HE_MAX_ADDRS];
    socklen_t addr_lens[NW_HE_MAX_ADDRS];
    int addr_count;
    int next_addr_idx;
    int active_attempts;
    int last_errno;
    struct nw_he_attempt attempts[NW_HE_MAX_ADDRS];
    dispatch_source_t stagger_timer;
};

static void _he_retain(nw_he_race_t *r) {
    atomic_fetch_add_explicit(&r->refcount, 1, memory_order_relaxed);
}

static void _he_release(nw_he_race_t *r) {
    if (!r) return;
    if (atomic_fetch_sub_explicit(&r->refcount, 1, memory_order_acq_rel) == 1) {
        free(r->hostname);
        if (r->completion) Block_release(r->completion);
        if (r->queue) dispatch_release(r->queue);
        pthread_mutex_destroy(&r->lock);
        free(r);
    }
}

static void _he_cleanup_ares_locked(nw_he_race_t *r) {
    if (r->ares_timer) {
        dispatch_source_cancel(r->ares_timer);
        dispatch_release(r->ares_timer);
        r->ares_timer = NULL;
    }
    for (int i = 0; i < NW_HE_MAX_SOCKS; i++) {
        if (r->ares_socks[i].rsrc) {
            dispatch_source_cancel(r->ares_socks[i].rsrc);
            dispatch_release(r->ares_socks[i].rsrc);
            r->ares_socks[i].rsrc = NULL;
        }
        if (r->ares_socks[i].wsrc) {
            dispatch_source_cancel(r->ares_socks[i].wsrc);
            dispatch_release(r->ares_socks[i].wsrc);
            r->ares_socks[i].wsrc = NULL;
        }
        r->ares_socks[i].fd = ARES_SOCKET_BAD;
    }
    if (r->channel) {
        ares_channel ch = r->channel;
        r->channel = NULL;
        ares_destroy(ch);
    }
}

static void _he_cleanup_attempts_locked(nw_he_race_t *r, int winner_idx) {
    if (r->stagger_timer) {
        dispatch_source_cancel(r->stagger_timer);
        dispatch_release(r->stagger_timer);
        r->stagger_timer = NULL;
    }
    for (int i = 0; i < r->addr_count; i++) {
        if (r->attempts[i].write_src) {
            dispatch_source_cancel(r->attempts[i].write_src);
            dispatch_release(r->attempts[i].write_src);
            r->attempts[i].write_src = NULL;
        }
        if (i != winner_idx && r->attempts[i].fd >= 0) {
            close(r->attempts[i].fd);
            r->attempts[i].fd = -1;
        }
        r->attempts[i].finished = true;
    }
}

static void _he_finish_locked(nw_he_race_t *r, int win_idx, int win_fd,
    const struct sockaddr_storage *peer, socklen_t peer_len,
    nw_error_domain_t err_dom, int32_t err_code) {
    if (r->done) {
        if (win_fd >= 0 && win_idx < 0) close(win_fd);
        return;
    }
    r->done = true;
    _he_cleanup_ares_locked(r);
    _he_cleanup_attempts_locked(r, win_idx);

    nw_he_completion_t cb = r->completion;
    r->completion = NULL;
    dispatch_queue_t q = r->queue;

    struct sockaddr_storage pcopy;
    memset(&pcopy, 0, sizeof(pcopy));
    if (peer && peer_len > 0 && peer_len <= sizeof(pcopy)) {
        memcpy(&pcopy, peer, peer_len);
    }

    if (cb && !r->cancelled) {
        _he_retain(r);
        dispatch_async(q, ^{
            cb(win_fd, &pcopy, peer_len, err_dom, err_code);
            Block_release(cb);
            _he_release(r);
        });
    } else {
        if (win_fd >= 0) close(win_fd);
        if (cb) Block_release(cb);
    }
}

static void _he_launch_next_locked(nw_he_race_t *r);

static void _he_schedule_stagger_locked(nw_he_race_t *r) {
    if (r->done || r->cancelled || r->next_addr_idx >= r->addr_count) return;
    if (r->stagger_timer) {
        dispatch_source_cancel(r->stagger_timer);
        dispatch_release(r->stagger_timer);
        r->stagger_timer = NULL;
    }
    dispatch_source_t t = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, r->queue);
    if (!t) return;
    r->stagger_timer = t;
    _he_retain(r);
    dispatch_source_set_timer(t, dispatch_time(DISPATCH_TIME_NOW, NW_HE_DELAY_NS), DISPATCH_TIME_FOREVER, 5 * NSEC_PER_MSEC);
    dispatch_source_set_event_handler(t, ^{
        pthread_mutex_lock(&r->lock);
        if (!r->done && !r->cancelled) {
            _he_launch_next_locked(r);
        }
        pthread_mutex_unlock(&r->lock);
    });
    dispatch_source_set_cancel_handler(t, ^{
        _he_release(r);
    });
    dispatch_resume(t);
}

static void _he_check_all_failed_locked(nw_he_race_t *r) {
    if (r->done) return;
    if (r->next_addr_idx < r->addr_count) {
        /* Fast failure: immediately launch next candidate without waiting 250ms */
        _he_launch_next_locked(r);
        return;
    }
    if (r->active_attempts == 0) {
        _he_finish_locked(r, -1, -1, NULL, 0, nw_error_domain_posix,
                          r->last_errno ? r->last_errno : ECONNREFUSED);
    }
}

static void _he_launch_next_locked(nw_he_race_t *r) {
    while (!r->done && !r->cancelled && r->next_addr_idx < r->addr_count) {
        int idx = r->next_addr_idx++;
        struct nw_he_attempt *att = &r->attempts[idx];
        att->fd = -1;
        att->addr = r->addrs[idx];
        att->addr_len = r->addr_lens[idx];
        att->finished = false;

        int socktype = r->is_udp ? SOCK_DGRAM : SOCK_STREAM;
        int fd = socket(att->addr.ss_family, socktype, 0);
        if (fd < 0) {
            r->last_errno = errno;
            att->finished = true;
            continue;
        }
        int fl = fcntl(fd, F_GETFL, 0);
        fcntl(fd, F_SETFL, fl | O_NONBLOCK);
        int one = 1;
        setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
        if (r->reuse_local) setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
        if (!r->is_udp) {
            if (r->no_delay) setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
            if (r->keepalive) setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &one, sizeof(one));
        }

        int rc = connect(fd, (struct sockaddr *)&att->addr, att->addr_len);
        if (rc == 0) {
            att->fd = fd;
            _he_finish_locked(r, idx, fd, &att->addr, att->addr_len, nw_error_domain_invalid, 0);
            return;
        }
        if (errno != EINPROGRESS) {
            r->last_errno = errno;
            close(fd);
            att->finished = true;
            continue;
        }

        /* In progress — watch for writability */
        att->fd = fd;
        r->active_attempts++;
        dispatch_source_t wsrc = dispatch_source_create(DISPATCH_SOURCE_TYPE_WRITE, (uintptr_t)fd, 0, r->queue);
        if (!wsrc) {
            r->last_errno = ENOMEM;
            close(fd);
            att->fd = -1;
            att->finished = true;
            r->active_attempts--;
            continue;
        }
        att->write_src = wsrc;
        _he_retain(r);
        dispatch_source_set_event_handler(wsrc, ^{
            pthread_mutex_lock(&r->lock);
            if (r->done || r->cancelled || att->finished) {
                pthread_mutex_unlock(&r->lock);
                return;
            }
            int soerr = 0;
            socklen_t slen = sizeof(soerr);
            if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &soerr, &slen) < 0) soerr = errno;
            if (soerr == EINPROGRESS) {
                pthread_mutex_unlock(&r->lock);
                return;
            }
            att->finished = true;
            r->active_attempts--;
            if (soerr == 0) {
                _he_finish_locked(r, idx, fd, &att->addr, att->addr_len, nw_error_domain_invalid, 0);
            } else {
                r->last_errno = soerr;
                if (att->write_src) {
                    dispatch_source_cancel(att->write_src);
                    dispatch_release(att->write_src);
                    att->write_src = NULL;
                }
                close(fd);
                att->fd = -1;
                _he_check_all_failed_locked(r);
            }
            pthread_mutex_unlock(&r->lock);
        });
        dispatch_source_set_cancel_handler(wsrc, ^{
            _he_release(r);
        });
        dispatch_resume(wsrc);

        /* Schedule RFC 8305 250ms stagger timer for next candidate */
        _he_schedule_stagger_locked(r);
        return;
    }

    if (!r->done && r->active_attempts == 0) {
        _he_finish_locked(r, -1, -1, NULL, 0, nw_error_domain_posix,
                          r->last_errno ? r->last_errno : ECONNREFUSED);
    }
}

/* Interleave IPv6 and IPv4 candidates per RFC 8305 §4 (v6[0], v4[0], v6[1], v4[1], ...) */
static void _he_interleave_and_start_locked(nw_he_race_t *r,
    struct sockaddr_storage *v6, socklen_t *v6_len, int n6,
    struct sockaddr_storage *v4, socklen_t *v4_len, int n4) {
    r->addr_count = 0;
    int i6 = 0, i4 = 0;
    while ((i6 < n6 || i4 < n4) && r->addr_count < NW_HE_MAX_ADDRS) {
        if (i6 < n6 && r->addr_count < NW_HE_MAX_ADDRS) {
            r->addrs[r->addr_count] = v6[i6];
            r->addr_lens[r->addr_count] = v6_len[i6];
            r->addr_count++;
            i6++;
        }
        if (i4 < n4 && r->addr_count < NW_HE_MAX_ADDRS) {
            r->addrs[r->addr_count] = v4[i4];
            r->addr_lens[r->addr_count] = v4_len[i4];
            r->addr_count++;
            i4++;
        }
    }
    if (r->addr_count == 0) {
        _he_finish_locked(r, -1, -1, NULL, 0, nw_error_domain_dns, EAI_NONAME);
        return;
    }
    r->next_addr_idx = 0;
    _he_launch_next_locked(r);
}

/* Fallback to system getaddrinfo (e.g. for .local mDNS hosts) */
static void _he_fallback_gai(nw_he_race_t *r) {
    _he_retain(r);
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        struct addrinfo hints = {0}, *res = NULL;
        hints.ai_family = AF_UNSPEC;
        hints.ai_socktype = r->is_udp ? SOCK_DGRAM : SOCK_STREAM;
        char pbuf[16];
        snprintf(pbuf, sizeof(pbuf), "%u", (unsigned)r->port);
        int gai = getaddrinfo(r->hostname, pbuf, &hints, &res);

        pthread_mutex_lock(&r->lock);
        if (r->done || r->cancelled) {
            if (res) freeaddrinfo(res);
            pthread_mutex_unlock(&r->lock);
            _he_release(r);
            return;
        }
        if (gai != 0 || !res) {
            _he_finish_locked(r, -1, -1, NULL, 0, nw_error_domain_dns, gai ? gai : EAI_NONAME);
            pthread_mutex_unlock(&r->lock);
            _he_release(r);
            return;
        }

        struct sockaddr_storage v6[NW_HE_MAX_ADDRS], v4[NW_HE_MAX_ADDRS];
        socklen_t v6_len[NW_HE_MAX_ADDRS], v4_len[NW_HE_MAX_ADDRS];
        int n6 = 0, n4 = 0;
        for (struct addrinfo *ai = res; ai; ai = ai->ai_next) {
            if (ai->ai_family == AF_INET6 && n6 < NW_HE_MAX_ADDRS && ai->ai_addrlen <= sizeof(v6[0])) {
                memcpy(&v6[n6], ai->ai_addr, ai->ai_addrlen);
                v6_len[n6] = ai->ai_addrlen;
                n6++;
            } else if (ai->ai_family == AF_INET && n4 < NW_HE_MAX_ADDRS && ai->ai_addrlen <= sizeof(v4[0])) {
                memcpy(&v4[n4], ai->ai_addr, ai->ai_addrlen);
                v4_len[n4] = ai->ai_addrlen;
                n4++;
            }
        }
        freeaddrinfo(res);
        _he_interleave_and_start_locked(r, v6, v6_len, n6, v4, v4_len, n4);
        pthread_mutex_unlock(&r->lock);
        _he_release(r);
    });
}

/* ---- c-ares dispatch integration ---- */

static void _he_ares_sync_sources_locked(nw_he_race_t *r);

static void _he_ares_getaddrinfo_cb(void *arg, int status, int timeouts, struct ares_addrinfo *result) {
    (void)timeouts;
    nw_he_race_t *r = (nw_he_race_t *)arg;
    if (r->done || r->cancelled) {
        if (result) ares_freeaddrinfo(result);
        return;
    }
    struct sockaddr_storage v6[NW_HE_MAX_ADDRS], v4[NW_HE_MAX_ADDRS];
    socklen_t v6_len[NW_HE_MAX_ADDRS], v4_len[NW_HE_MAX_ADDRS];
    int n6 = 0, n4 = 0;

    if (status == ARES_SUCCESS && result) {
        for (struct ares_addrinfo_node *n = result->nodes; n; n = n->ai_next) {
            if (!n->ai_addr) continue;
            if (n->ai_family == AF_INET6 && n6 < NW_HE_MAX_ADDRS && (size_t)n->ai_addrlen <= sizeof(v6[0])) {
                memcpy(&v6[n6], n->ai_addr, (size_t)n->ai_addrlen);
                v6_len[n6] = (socklen_t)n->ai_addrlen;
                n6++;
            } else if (n->ai_family == AF_INET && n4 < NW_HE_MAX_ADDRS && (size_t)n->ai_addrlen <= sizeof(v4[0])) {
                memcpy(&v4[n4], n->ai_addr, (size_t)n->ai_addrlen);
                v4_len[n4] = (socklen_t)n->ai_addrlen;
                n4++;
            }
        }
    }
    if (result) ares_freeaddrinfo(result);

    if (n6 > 0 || n4 > 0) {
        _he_interleave_and_start_locked(r, v6, v6_len, n6, v4, v4_len, n4);
    } else {
        /* Fallback to system getaddrinfo (handles mDNS .local and NSS) */
        _he_fallback_gai(r);
    }
}

static void _he_ares_sync_sources_locked(nw_he_race_t *r) {
    if (!r->channel || r->done || r->cancelled) return;

    /* Clear old sources */
    for (int i = 0; i < NW_HE_MAX_SOCKS; i++) {
        if (r->ares_socks[i].rsrc) {
            dispatch_source_cancel(r->ares_socks[i].rsrc);
            dispatch_release(r->ares_socks[i].rsrc);
            r->ares_socks[i].rsrc = NULL;
        }
        if (r->ares_socks[i].wsrc) {
            dispatch_source_cancel(r->ares_socks[i].wsrc);
            dispatch_release(r->ares_socks[i].wsrc);
            r->ares_socks[i].wsrc = NULL;
        }
        r->ares_socks[i].fd = ARES_SOCKET_BAD;
    }

    ares_socket_t socks[ARES_GETSOCK_MAXNUM];
    int bitmask = ares_getsock(r->channel, socks, ARES_GETSOCK_MAXNUM);
    int slot = 0;
    for (int i = 0; i < ARES_GETSOCK_MAXNUM && slot < NW_HE_MAX_SOCKS; i++) {
        bool want_r = ARES_GETSOCK_READABLE(bitmask, i);
        bool want_w = ARES_GETSOCK_WRITABLE(bitmask, i);
        if (!want_r && !want_w) continue;
        ares_socket_t sfd = socks[i];
        r->ares_socks[slot].fd = sfd;
        if (want_r) {
            dispatch_source_t rs = dispatch_source_create(DISPATCH_SOURCE_TYPE_READ, (uintptr_t)sfd, 0, r->queue);
            if (rs) {
                r->ares_socks[slot].rsrc = rs;
                _he_retain(r);
                dispatch_source_set_event_handler(rs, ^{
                    pthread_mutex_lock(&r->lock);
                    if (r->channel && !r->done && !r->cancelled) {
                        ares_process_fd(r->channel, sfd, ARES_SOCKET_BAD);
                        _he_ares_sync_sources_locked(r);
                    }
                    pthread_mutex_unlock(&r->lock);
                });
                dispatch_source_set_cancel_handler(rs, ^{ _he_release(r); });
                dispatch_resume(rs);
            }
        }
        if (want_w) {
            dispatch_source_t ws = dispatch_source_create(DISPATCH_SOURCE_TYPE_WRITE, (uintptr_t)sfd, 0, r->queue);
            if (ws) {
                r->ares_socks[slot].wsrc = ws;
                _he_retain(r);
                dispatch_source_set_event_handler(ws, ^{
                    pthread_mutex_lock(&r->lock);
                    if (r->channel && !r->done && !r->cancelled) {
                        ares_process_fd(r->channel, ARES_SOCKET_BAD, sfd);
                        _he_ares_sync_sources_locked(r);
                    }
                    pthread_mutex_unlock(&r->lock);
                });
                dispatch_source_set_cancel_handler(ws, ^{ _he_release(r); });
                dispatch_resume(ws);
            }
        }
        slot++;
    }

    if (r->ares_timer) {
        dispatch_source_cancel(r->ares_timer);
        dispatch_release(r->ares_timer);
        r->ares_timer = NULL;
    }
    struct timeval tv, *tvp;
    tvp = ares_timeout(r->channel, NULL, &tv);
    if (tvp) {
        int64_t ns = (int64_t)tvp->tv_sec * NSEC_PER_SEC + (int64_t)tvp->tv_usec * NSEC_PER_USEC;
        if (ns < (int64_t)(10 * NSEC_PER_MSEC)) ns = (int64_t)(10 * NSEC_PER_MSEC);
        dispatch_source_t tm = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, r->queue);
        if (tm) {
            r->ares_timer = tm;
            _he_retain(r);
            dispatch_source_set_timer(tm, dispatch_time(DISPATCH_TIME_NOW, ns), DISPATCH_TIME_FOREVER, 5 * NSEC_PER_MSEC);
            dispatch_source_set_event_handler(tm, ^{
                pthread_mutex_lock(&r->lock);
                if (r->channel && !r->done && !r->cancelled) {
                    ares_process_fd(r->channel, ARES_SOCKET_BAD, ARES_SOCKET_BAD);
                    _he_ares_sync_sources_locked(r);
                }
                pthread_mutex_unlock(&r->lock);
            });
            dispatch_source_set_cancel_handler(tm, ^{ _he_release(r); });
            dispatch_resume(tm);
        }
    }
}

nw_he_race_t *_nw_he_start(const char *hostname, uint16_t port, bool is_udp,
    nw_protocol_options_t tcp_opts, bool reuse_local,
    dispatch_queue_t queue, nw_he_completion_t completion) {
    if (!hostname || !queue || !completion) return NULL;
    nw_he_race_t *r = calloc(1, sizeof(*r));
    if (!r) return NULL;
    pthread_mutex_init(&r->lock, NULL);
    atomic_init(&r->refcount, 1);
    r->hostname = strdup(hostname);
    r->port = port;
    r->is_udp = is_udp;
    r->reuse_local = reuse_local;
    if (tcp_opts) {
        r->no_delay = tcp_opts->no_delay;
        r->keepalive = tcp_opts->keepalive;
    }
    dispatch_retain(queue);
    r->queue = queue;
    r->completion = Block_copy(completion);
    for (int i = 0; i < NW_HE_MAX_ADDRS; i++) r->attempts[i].fd = -1;
    for (int i = 0; i < NW_HE_MAX_SOCKS; i++) r->ares_socks[i].fd = ARES_SOCKET_BAD;

    _he_retain(r);
    dispatch_async(queue, ^{
        pthread_mutex_lock(&r->lock);
        if (r->cancelled || r->done) {
            pthread_mutex_unlock(&r->lock);
            _he_release(r);
            return;
        }

        /* Fast-path: numeric IPv4 or IPv6 literal */
        struct in_addr in4;
        struct in6_addr in6;
        if (inet_pton(AF_INET, r->hostname, &in4) == 1) {
            struct sockaddr_in sin = {0};
            sin.sin_len = sizeof(sin);
            sin.sin_family = AF_INET;
            sin.sin_port = htons(r->port);
            sin.sin_addr = in4;
            struct sockaddr_storage ss = {0};
            memcpy(&ss, &sin, sizeof(sin));
            socklen_t sl = sizeof(sin);
            _he_interleave_and_start_locked(r, NULL, NULL, 0, &ss, &sl, 1);
            pthread_mutex_unlock(&r->lock);
            _he_release(r);
            return;
        }
        if (inet_pton(AF_INET6, r->hostname, &in6) == 1) {
            struct sockaddr_in6 sin6 = {0};
            sin6.sin6_len = sizeof(sin6);
            sin6.sin6_family = AF_INET6;
            sin6.sin6_port = htons(r->port);
            sin6.sin6_addr = in6;
            struct sockaddr_storage ss = {0};
            memcpy(&ss, &sin6, sizeof(sin6));
            socklen_t sl = sizeof(sin6);
            _he_interleave_and_start_locked(r, &ss, &sl, 1, NULL, NULL, 0);
            pthread_mutex_unlock(&r->lock);
            _he_release(r);
            return;
        }

        /* Async c-ares DNS resolution (reads /etc/hosts + /etc/resolv.conf) */
        struct ares_options aopts;
        memset(&aopts, 0, sizeof(aopts));
        aopts.timeout = 2000;
        aopts.tries = 2;
        int optmask = ARES_OPT_TIMEOUTMS | ARES_OPT_TRIES;
        if (ares_init_options(&r->channel, &aopts, optmask) != ARES_SUCCESS) {
            _he_fallback_gai(r);
            pthread_mutex_unlock(&r->lock);
            _he_release(r);
            return;
        }

        struct ares_addrinfo_hints hints;
        memset(&hints, 0, sizeof(hints));
        hints.ai_family = AF_UNSPEC;
        hints.ai_socktype = r->is_udp ? SOCK_DGRAM : SOCK_STREAM;
        char pbuf[16];
        snprintf(pbuf, sizeof(pbuf), "%u", (unsigned)r->port);

        ares_getaddrinfo(r->channel, r->hostname, pbuf, &hints, _he_ares_getaddrinfo_cb, r);
        _he_ares_sync_sources_locked(r);

        pthread_mutex_unlock(&r->lock);
        _he_release(r);
    });
    return r;
}

void _nw_he_cancel(nw_he_race_t *race) {
    if (!race) return;
    pthread_mutex_lock(&race->lock);
    race->cancelled = true;
    race->done = true;
    _he_cleanup_ares_locked(race);
    _he_cleanup_attempts_locked(race, -1);
    if (race->completion) {
        Block_release(race->completion);
        race->completion = NULL;
    }
    pthread_mutex_unlock(&race->lock);
    _he_release(race);
}
