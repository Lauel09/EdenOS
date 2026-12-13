/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Clean-room distributed notification broker (subscription matching, suspension
 * queuing: Drop / Coalesce / Hold / DeliverImmediately) for EdenOS distnoted.
 */

#include "broker.h"

#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#define DN_DEFAULT_MAX_QUEUE_PER_PEER 1024u
#define DN_DEFAULT_MAX_USERINFO_BYTES (1024u * 1024u)

typedef struct {
    uint64_t token;
    uint64_t peer_id;
    char *name;   /* NULL = wildcard */
    char *object; /* NULL = wildcard */
    dn_suspension_t behavior;
} dn_observer_t;

typedef struct {
    uint64_t peer_id;
    uint64_t token;
    char *name;
    char *object;
    uint8_t *userinfo;
    size_t userinfo_len;
    uint32_t post_options;
    bool is_coalesced;
} dn_queued_msg_t;

typedef struct {
    uint64_t peer_id;
    bool suspended;
    dn_queued_msg_t *queue;
    size_t queue_len;
    size_t queue_cap;
} dn_peer_state_t;

struct dn_broker {
    pthread_mutex_t mu;
    uint64_t next_token;

    dn_observer_t *observers;
    size_t obs_count;
    size_t obs_cap;

    dn_peer_state_t *peers;
    size_t peer_count;
    size_t peer_cap;

    size_t max_queue_per_peer;
    size_t max_userinfo_bytes;
    dn_deliver_fn deliver_cb;
    void *deliver_ctx;
};

static char *dup_opt_str(const char *s) {
    if (!s) return NULL;
    size_t n = strlen(s);
    char *d = (char *)malloc(n + 1u);
    if (d) memcpy(d, s, n + 1u);
    return d;
}

static bool opt_str_eq(const char *a, const char *b) {
    if (!a && !b) return true;
    if (!a || !b) return false;
    return strcmp(a, b) == 0;
}

static void free_queued_msg(dn_queued_msg_t *m) {
    free(m->name);
    free(m->object);
    free(m->userinfo);
    memset(m, 0, sizeof(*m));
}

static void free_observer(dn_observer_t *o) {
    free(o->name);
    free(o->object);
    memset(o, 0, sizeof(*o));
}

static void free_peer_state(dn_peer_state_t *p) {
    for (size_t i = 0; i < p->queue_len; i++) {
        free_queued_msg(&p->queue[i]);
    }
    free(p->queue);
    memset(p, 0, sizeof(*p));
}

static dn_peer_state_t *find_peer_locked(dn_broker_t *b, uint64_t peer_id) {
    for (size_t i = 0; i < b->peer_count; i++) {
        if (b->peers[i].peer_id == peer_id) {
            return &b->peers[i];
        }
    }
    return NULL;
}

static dn_peer_state_t *get_or_create_peer_locked(dn_broker_t *b,
                                                  uint64_t peer_id) {
    dn_peer_state_t *p = find_peer_locked(b, peer_id);
    if (p) return p;
    if (b->peer_count == b->peer_cap) {
        size_t ncap = b->peer_cap ? b->peer_cap * 2u : 16u;
        dn_peer_state_t *np = (dn_peer_state_t *)realloc(b->peers, ncap * sizeof(*np));
        if (!np) return NULL;
        b->peers = np;
        b->peer_cap = ncap;
    }
    p = &b->peers[b->peer_count++];
    memset(p, 0, sizeof(*p));
    p->peer_id = peer_id;
    return p;
}

static bool init_queued_msg(dn_queued_msg_t *m, uint64_t peer_id,
                            uint64_t token, const char *name,
                            const char *object, const uint8_t *userinfo,
                            size_t userinfo_len, uint32_t post_options,
                            bool is_coalesced) {
    memset(m, 0, sizeof(*m));
    m->peer_id = peer_id;
    m->token = token;
    m->post_options = post_options;
    m->is_coalesced = is_coalesced;
    m->name = dup_opt_str(name);
    if (!m->name) return false;
    if (object) {
        m->object = dup_opt_str(object);
        if (!m->object) {
            free_queued_msg(m);
            return false;
        }
    }
    if (userinfo_len > 0u && userinfo) {
        m->userinfo = (uint8_t *)malloc(userinfo_len);
        if (!m->userinfo) {
            free_queued_msg(m);
            return false;
        }
        memcpy(m->userinfo, userinfo, userinfo_len);
        m->userinfo_len = userinfo_len;
    }
    return true;
}

static void dispatch_delivery_batch(dn_broker_t *b, dn_queued_msg_t *batch,
                                    size_t count) {
    if (!batch || count == 0u) {
        free(batch);
        return;
    }
    if (b->deliver_cb) {
        for (size_t i = 0; i < count; i++) {
            dn_delivery_t d;
            d.peer_id = batch[i].peer_id;
            d.token = batch[i].token;
            d.name = batch[i].name;
            d.object = batch[i].object;
            d.userinfo = batch[i].userinfo;
            d.userinfo_len = batch[i].userinfo_len;
            d.post_options = batch[i].post_options;
            b->deliver_cb(&d, b->deliver_ctx);
        }
    }
    for (size_t i = 0; i < count; i++) {
        free_queued_msg(&batch[i]);
    }
    free(batch);
}

dn_broker_t *dn_broker_create(const dn_broker_config_t *cfg) {
    dn_broker_t *b = (dn_broker_t *)calloc(1, sizeof(*b));
    if (!b) return NULL;
    if (pthread_mutex_init(&b->mu, NULL) != 0) {
        free(b);
        return NULL;
    }
    b->next_token = 1u;
    b->max_queue_per_peer =
        (cfg && cfg->max_queue_per_peer > 0u) ? cfg->max_queue_per_peer
                                              : DN_DEFAULT_MAX_QUEUE_PER_PEER;
    b->max_userinfo_bytes =
        (cfg && cfg->max_userinfo_bytes > 0u) ? cfg->max_userinfo_bytes
                                              : DN_DEFAULT_MAX_USERINFO_BYTES;
    if (cfg) {
        b->deliver_cb = cfg->deliver_cb;
        b->deliver_ctx = cfg->deliver_ctx;
    }
    return b;
}

void dn_broker_destroy(dn_broker_t *broker) {
    if (!broker) return;
    pthread_mutex_lock(&broker->mu);
    for (size_t i = 0; i < broker->obs_count; i++) {
        free_observer(&broker->observers[i]);
    }
    free(broker->observers);
    for (size_t i = 0; i < broker->peer_count; i++) {
        free_peer_state(&broker->peers[i]);
    }
    free(broker->peers);
    pthread_mutex_unlock(&broker->mu);
    pthread_mutex_destroy(&broker->mu);
    free(broker);
}

dn_status_t dn_broker_add_observer(dn_broker_t *broker, uint64_t peer_id,
                                   const char *name, const char *object,
                                   dn_suspension_t behavior,
                                   uint64_t *out_token) {
    if (!broker || peer_id == 0u || !out_token) return DN_ERR_INVALID_ARG;
    if (behavior < DN_SUSPEND_DROP || behavior > DN_SUSPEND_DELIVER_IMMEDIATELY) {
        return DN_ERR_INVALID_ARG;
    }

    pthread_mutex_lock(&broker->mu);
    if (!get_or_create_peer_locked(broker, peer_id)) {
        pthread_mutex_unlock(&broker->mu);
        return DN_ERR_NO_MEM;
    }
    if (broker->obs_count == broker->obs_cap) {
        size_t ncap = broker->obs_cap ? broker->obs_cap * 2u : 32u;
        dn_observer_t *no = (dn_observer_t *)realloc(broker->observers, ncap * sizeof(*no));
        if (!no) {
            pthread_mutex_unlock(&broker->mu);
            return DN_ERR_NO_MEM;
        }
        broker->observers = no;
        broker->obs_cap = ncap;
    }

    char *ncopy = name ? dup_opt_str(name) : NULL;
    char *ocopy = object ? dup_opt_str(object) : NULL;
    if ((name && !ncopy) || (object && !ocopy)) {
        free(ncopy);
        free(ocopy);
        pthread_mutex_unlock(&broker->mu);
        return DN_ERR_NO_MEM;
    }

    uint64_t tok = broker->next_token++;
    dn_observer_t *o = &broker->observers[broker->obs_count++];
    o->token = tok;
    o->peer_id = peer_id;
    o->name = ncopy;
    o->object = ocopy;
    o->behavior = behavior;

    *out_token = tok;
    pthread_mutex_unlock(&broker->mu);
    return DN_OK;
}

dn_status_t dn_broker_remove_observer(dn_broker_t *broker, uint64_t peer_id,
                                      uint64_t token) {
    if (!broker || peer_id == 0u || token == 0u) return DN_ERR_INVALID_ARG;
    pthread_mutex_lock(&broker->mu);
    for (size_t i = 0; i < broker->obs_count; i++) {
        if (broker->observers[i].token == token &&
            broker->observers[i].peer_id == peer_id) {
            free_observer(&broker->observers[i]);
            if (i + 1u < broker->obs_count) {
                broker->observers[i] = broker->observers[broker->obs_count - 1u];
            }
            broker->obs_count--;
            pthread_mutex_unlock(&broker->mu);
            return DN_OK;
        }
    }
    pthread_mutex_unlock(&broker->mu);
    return DN_ERR_NOT_FOUND;
}

uint32_t dn_broker_remove_matching(dn_broker_t *broker, uint64_t peer_id,
                                   const char *name, const char *object) {
    if (!broker || peer_id == 0u) return 0u;
    uint32_t removed = 0u;
    pthread_mutex_lock(&broker->mu);
    size_t i = 0u;
    while (i < broker->obs_count) {
        dn_observer_t *o = &broker->observers[i];
        bool match = (o->peer_id == peer_id) &&
                     (!name || (o->name && strcmp(o->name, name) == 0)) &&
                     (!object || (o->object && strcmp(o->object, object) == 0));
        if (match) {
            free_observer(o);
            if (i + 1u < broker->obs_count) {
                broker->observers[i] = broker->observers[broker->obs_count - 1u];
            }
            broker->obs_count--;
            removed++;
        } else {
            i++;
        }
    }
    pthread_mutex_unlock(&broker->mu);
    return removed;
}

dn_status_t dn_broker_set_suspended(dn_broker_t *broker, uint64_t peer_id,
                                    bool suspended) {
    if (!broker || peer_id == 0u) return DN_ERR_INVALID_ARG;

    dn_queued_msg_t *flush_batch = NULL;
    size_t flush_count = 0u;

    pthread_mutex_lock(&broker->mu);
    dn_peer_state_t *p = get_or_create_peer_locked(broker, peer_id);
    if (!p) {
        pthread_mutex_unlock(&broker->mu);
        return DN_ERR_NO_MEM;
    }
    p->suspended = suspended;
    if (!suspended && p->queue_len > 0u) {
        flush_batch = p->queue;
        flush_count = p->queue_len;
        p->queue = NULL;
        p->queue_len = 0u;
        p->queue_cap = 0u;
    }
    pthread_mutex_unlock(&broker->mu);

    if (flush_batch) {
        dispatch_delivery_batch(broker, flush_batch, flush_count);
    }
    return DN_OK;
}

static bool enqueue_for_peer_locked(dn_broker_t *b, dn_peer_state_t *p,
                                    uint64_t token, const char *name,
                                    const char *object, const uint8_t *userinfo,
                                    size_t userinfo_len, uint32_t options,
                                    bool coalesce) {
    if (coalesce) {
        for (size_t i = 0; i < p->queue_len; i++) {
            dn_queued_msg_t *q = &p->queue[i];
            if (q->is_coalesced && q->token == token &&
                strcmp(q->name, name) == 0 && opt_str_eq(q->object, object)) {
                /* Replace existing coalesced payload in place */
                dn_queued_msg_t replacement;
                if (!init_queued_msg(&replacement, p->peer_id, token, name,
                                     object, userinfo, userinfo_len, options,
                                     true)) {
                    return false;
                }
                free_queued_msg(q);
                *q = replacement;
                return true;
            }
        }
    }

    if (p->queue_len >= b->max_queue_per_peer) {
        return false;
    }
    if (p->queue_len == p->queue_cap) {
        size_t ncap = p->queue_cap ? p->queue_cap * 2u : 16u;
        if (ncap > b->max_queue_per_peer) ncap = b->max_queue_per_peer;
        dn_queued_msg_t *nq = (dn_queued_msg_t *)realloc(p->queue, ncap * sizeof(*nq));
        if (!nq) return false;
        p->queue = nq;
        p->queue_cap = ncap;
    }
    if (!init_queued_msg(&p->queue[p->queue_len], p->peer_id, token, name,
                         object, userinfo, userinfo_len, options, coalesce)) {
        return false;
    }
    p->queue_len++;
    return true;
}

dn_status_t dn_broker_post(dn_broker_t *broker, const char *name,
                           const char *object, const uint8_t *userinfo,
                           size_t userinfo_len, uint32_t options,
                           uint32_t *out_delivered, uint32_t *out_queued) {
    if (!broker || !name || name[0] == '\0') return DN_ERR_INVALID_ARG;
    if (userinfo_len > 0u && !userinfo) return DN_ERR_INVALID_ARG;

    pthread_mutex_lock(&broker->mu);
    if (userinfo_len > broker->max_userinfo_bytes) {
        pthread_mutex_unlock(&broker->mu);
        return DN_ERR_LIMIT_EXCEEDED;
    }

    dn_queued_msg_t *immediate = NULL;
    size_t imm_len = 0u, imm_cap = 0u;
    uint32_t queued = 0u;
    bool force_imm = (options & DN_POST_DELIVER_IMMEDIATELY) != 0u;

    for (size_t i = 0; i < broker->obs_count; i++) {
        dn_observer_t *o = &broker->observers[i];
        if (o->name && strcmp(o->name, name) != 0) continue;
        if (o->object && (!object || strcmp(o->object, object) != 0)) continue;

        dn_peer_state_t *p = find_peer_locked(broker, o->peer_id);
        bool is_susp = p ? p->suspended : false;

        if (!is_susp || force_imm ||
            o->behavior == DN_SUSPEND_DELIVER_IMMEDIATELY) {
            if (imm_len == imm_cap) {
                size_t ncap = imm_cap ? imm_cap * 2u : 16u;
                dn_queued_msg_t *ni =
                    (dn_queued_msg_t *)realloc(immediate, ncap * sizeof(*ni));
                if (!ni) {
                    pthread_mutex_unlock(&broker->mu);
                    dispatch_delivery_batch(broker, immediate, imm_len);
                    return DN_ERR_NO_MEM;
                }
                immediate = ni;
                imm_cap = ncap;
            }
            if (init_queued_msg(&immediate[imm_len], o->peer_id, o->token, name,
                                object, userinfo, userinfo_len, options,
                                false)) {
                imm_len++;
            }
        } else if (o->behavior == DN_SUSPEND_DROP) {
            /* Drop while suspended */
        } else if (o->behavior == DN_SUSPEND_COALESCE) {
            if (p && enqueue_for_peer_locked(broker, p, o->token, name, object,
                                             userinfo, userinfo_len, options,
                                             true)) {
                queued++;
            }
        } else if (o->behavior == DN_SUSPEND_HOLD) {
            if (p && enqueue_for_peer_locked(broker, p, o->token, name, object,
                                             userinfo, userinfo_len, options,
                                             false)) {
                queued++;
            }
        }
    }

    pthread_mutex_unlock(&broker->mu);

    dispatch_delivery_batch(broker, immediate, imm_len);
    if (out_delivered) *out_delivered = (uint32_t)imm_len;
    if (out_queued) *out_queued = queued;
    return DN_OK;
}

void dn_broker_peer_disconnected(dn_broker_t *broker, uint64_t peer_id) {
    if (!broker || peer_id == 0u) return;
    pthread_mutex_lock(&broker->mu);

    size_t i = 0u;
    while (i < broker->obs_count) {
        if (broker->observers[i].peer_id == peer_id) {
            free_observer(&broker->observers[i]);
            if (i + 1u < broker->obs_count) {
                broker->observers[i] = broker->observers[broker->obs_count - 1u];
            }
            broker->obs_count--;
        } else {
            i++;
        }
    }

    for (size_t p = 0; p < broker->peer_count; p++) {
        if (broker->peers[p].peer_id == peer_id) {
            free_peer_state(&broker->peers[p]);
            if (p + 1u < broker->peer_count) {
                broker->peers[p] = broker->peers[broker->peer_count - 1u];
            }
            broker->peer_count--;
            break;
        }
    }

    pthread_mutex_unlock(&broker->mu);
}

uint32_t dn_broker_observer_count(dn_broker_t *broker) {
    if (!broker) return 0u;
    pthread_mutex_lock(&broker->mu);
    uint32_t n = (uint32_t)broker->obs_count;
    pthread_mutex_unlock(&broker->mu);
    return n;
}

uint32_t dn_broker_queued_count(dn_broker_t *broker, uint64_t peer_id) {
    if (!broker) return 0u;
    pthread_mutex_lock(&broker->mu);
    dn_peer_state_t *p = find_peer_locked(broker, peer_id);
    uint32_t n = p ? (uint32_t)p->queue_len : 0u;
    pthread_mutex_unlock(&broker->mu);
    return n;
}
