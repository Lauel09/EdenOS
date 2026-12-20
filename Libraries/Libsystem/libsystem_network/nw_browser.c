/* SPDX-License-Identifier: MPL-2.0 */
#include "nw_internal.h"
#include "dns_sd.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>
#include <arpa/inet.h>
#include <Block.h>

/* ---- nw_advertise_descriptor ---- */

static void _adv_desc_dispose(void *p) {
    struct nw_advertise_descriptor_s *d = (struct nw_advertise_descriptor_s *)p;
    free(d->name);
    free(d->type);
    free(d->domain);
    nw_release(d->txt_record);
}

nw_advertise_descriptor_t nw_advertise_descriptor_create_bonjour_service(
    const char *name, const char *type, const char *domain) {
    if (!type) return NULL;
    struct nw_advertise_descriptor_s *d = _nw_alloc(sizeof(*d), NW_KIND_ADVERTISE_DESC, _adv_desc_dispose);
    if (!d) return NULL;
    d->name = name ? strdup(name) : NULL;
    d->type = strdup(type);
    d->domain = domain ? strdup(domain) : NULL;
    return d;
}

void nw_advertise_descriptor_set_txt_record_object(nw_advertise_descriptor_t descriptor,
    nw_txt_record_t txt_record) {
    if (!descriptor) return;
    nw_release(descriptor->txt_record);
    descriptor->txt_record = txt_record ? (nw_txt_record_t)nw_retain(txt_record) : NULL;
}

/* ---- nw_browse_descriptor ---- */

static void _browse_desc_dispose(void *p) {
    struct nw_browse_descriptor_s *d = (struct nw_browse_descriptor_s *)p;
    free(d->type);
    free(d->domain);
}

nw_browse_descriptor_t nw_browse_descriptor_create_bonjour_service(const char *type, const char *domain) {
    if (!type) return NULL;
    struct nw_browse_descriptor_s *d = _nw_alloc(sizeof(*d), NW_KIND_BROWSE_DESC, _browse_desc_dispose);
    if (!d) return NULL;
    d->type = strdup(type);
    d->domain = domain ? strdup(domain) : NULL;
    return d;
}

void nw_browse_descriptor_set_include_txt_record(nw_browse_descriptor_t descriptor, bool include_txt_record) {
    if (descriptor) descriptor->include_txt_record = include_txt_record;
}

/* ---- nw_browse_result ---- */

static void _browse_result_dispose(void *p) {
    struct nw_browse_result_s *r = (struct nw_browse_result_s *)p;
    nw_release(r->endpoint);
    nw_release(r->txt_record);
}

static nw_browse_result_t _browse_result_create(nw_endpoint_t ep, nw_txt_record_t txt, uint32_t iface_idx) {
    struct nw_browse_result_s *r = _nw_alloc(sizeof(*r), NW_KIND_BROWSE_RESULT, _browse_result_dispose);
    if (!r) return NULL;
    r->endpoint = ep ? (nw_endpoint_t)nw_retain(ep) : NULL;
    r->txt_record = txt ? (nw_txt_record_t)nw_retain(txt) : NULL;
    r->iface_index = iface_idx;
    return r;
}

nw_endpoint_t nw_browse_result_copy_endpoint(nw_browse_result_t result) {
    return (result && result->endpoint) ? (nw_endpoint_t)nw_retain(result->endpoint) : NULL;
}

nw_txt_record_t nw_browse_result_copy_txt_record_object(nw_browse_result_t result) {
    return (result && result->txt_record) ? (nw_txt_record_t)nw_retain(result->txt_record) : NULL;
}

nw_browse_result_change_t nw_browse_result_get_changes(nw_browse_result_t old_result,
    nw_browse_result_t new_result) {
    if (!old_result && !new_result) return nw_browse_result_change_invalid;
    if (!old_result && new_result) return nw_browse_result_change_result_added;
    if (old_result && !new_result) return nw_browse_result_change_result_removed;

    unsigned int changes = 0;
    if (old_result->iface_index != new_result->iface_index) {
        changes |= nw_browse_result_change_interface_added;
    }
    bool txt_changed = false;
    if ((old_result->txt_record == NULL) != (new_result->txt_record == NULL)) {
        txt_changed = true;
    } else if (old_result->txt_record && new_result->txt_record) {
        if (old_result->txt_record->raw_len != new_result->txt_record->raw_len ||
            (old_result->txt_record->raw_len > 0 &&
             memcmp(old_result->txt_record->raw, new_result->txt_record->raw,
                    old_result->txt_record->raw_len) != 0)) {
            txt_changed = true;
        }
    }
    if (txt_changed) changes |= nw_browse_result_change_txt_record_changed;
    return changes ? (nw_browse_result_change_t)changes : nw_browse_result_change_identical;
}

/* ---- Bonjour registration helper for nw_listener ---- */

struct nw_bonjour_reg {
    DNSServiceRef sdref;
    dispatch_source_t src;
    bool cancelled;
};

static void DNSSD_API _reg_reply_cb(DNSServiceRef sdRef, DNSServiceFlags flags,
    DNSServiceErrorType errorCode, const char *name, const char *regtype,
    const char *domain, void *context) {
    (void)sdRef; (void)flags; (void)errorCode; (void)name; (void)regtype; (void)domain; (void)context;
}

nw_bonjour_reg_t *_nw_bonjour_register(nw_advertise_descriptor_t desc, uint16_t port,
    dispatch_queue_t queue) {
    if (!desc || !desc->type || port == 0) return NULL;
    nw_bonjour_reg_t *reg = calloc(1, sizeof(*reg));
    if (!reg) return NULL;

    uint16_t txt_len = 0;
    const void *txt_ptr = NULL;
    if (desc->txt_record && desc->txt_record->raw && desc->txt_record->raw_len > 0 &&
        desc->txt_record->raw_len <= 65535) {
        txt_len = (uint16_t)desc->txt_record->raw_len;
        txt_ptr = desc->txt_record->raw;
    }

    DNSServiceFlags flags = desc->no_auto_rename ? kDNSServiceFlagsNoAutoRename : 0;
    DNSServiceErrorType err = DNSServiceRegister(&reg->sdref, flags, 0,
        desc->name, desc->type, desc->domain, NULL, htons(port),
        txt_len, txt_ptr, _reg_reply_cb, reg);
    if (err != kDNSServiceErr_NoError || !reg->sdref) {
        free(reg);
        return NULL;
    }

    int fd = DNSServiceRefSockFD(reg->sdref);
    dispatch_queue_t q = queue ? queue : dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0);
    if (fd >= 0) {
        reg->src = dispatch_source_create(DISPATCH_SOURCE_TYPE_READ, (uintptr_t)fd, 0, q);
        if (reg->src) {
            DNSServiceRef sdref = reg->sdref;
            dispatch_source_set_event_handler(reg->src, ^{
                if (!reg->cancelled) {
                    if (DNSServiceProcessResult(sdref) != kDNSServiceErr_NoError) {
                        dispatch_source_cancel(reg->src);
                    }
                }
            });
            dispatch_source_set_cancel_handler(reg->src, ^{
                DNSServiceRefDeallocate(sdref);
                free(reg);
            });
            dispatch_resume(reg->src);
            return reg;
        }
    }

    DNSServiceRefDeallocate(reg->sdref);
    free(reg);
    return NULL;
}

void _nw_bonjour_unregister(nw_bonjour_reg_t *reg) {
    if (!reg) return;
    reg->cancelled = true;
    if (reg->src) {
        dispatch_source_t src = reg->src;
        reg->src = NULL;
        dispatch_source_cancel(src);
        dispatch_release(src);
    } else {
        if (reg->sdref) DNSServiceRefDeallocate(reg->sdref);
        free(reg);
    }
}

/* ---- Bonjour resolution helper for nw_connection ---- */

struct nw_bonjour_resolve {
    DNSServiceRef sdref;
    dispatch_source_t src;
    nw_bonjour_resolve_cb_t cb;
    bool done;
};

static void DNSSD_API _resolve_reply_cb(DNSServiceRef sdRef, DNSServiceFlags flags,
    uint32_t interfaceIndex, DNSServiceErrorType errorCode, const char *fullname,
    const char *hosttarget, uint16_t port, uint16_t txtLen, const unsigned char *txtRecord,
    void *context) {
    (void)sdRef; (void)flags; (void)interfaceIndex; (void)fullname; (void)txtLen; (void)txtRecord;
    struct nw_bonjour_resolve *r = (struct nw_bonjour_resolve *)context;
    if (!r || r->done) return;
    r->done = true;

    nw_bonjour_resolve_cb_t cb = r->cb;
    r->cb = NULL;

    if (r->src) {
        dispatch_source_cancel(r->src);
    }

    if (cb) {
        if (errorCode != kDNSServiceErr_NoError || !hosttarget) {
            cb(NULL, 0, (int32_t)errorCode);
        } else {
            /* Strip trailing dot if present */
            char hbuf[256];
            size_t hlen = strlen(hosttarget);
            if (hlen >= sizeof(hbuf)) hlen = sizeof(hbuf) - 1;
            memcpy(hbuf, hosttarget, hlen);
            hbuf[hlen] = '\0';
            if (hlen > 0 && hbuf[hlen - 1] == '.') hbuf[hlen - 1] = '\0';
            cb(hbuf, ntohs(port), 0);
        }
        Block_release(cb);
    }
}

nw_bonjour_resolve_t *_nw_bonjour_resolve(const char *name, const char *type, const char *domain,
    dispatch_queue_t queue, nw_bonjour_resolve_cb_t cb) {
    if (!name || !type || !cb) return NULL;
    struct nw_bonjour_resolve *r = calloc(1, sizeof(*r));
    if (!r) return NULL;
    r->cb = Block_copy(cb);

    DNSServiceErrorType err = DNSServiceResolve(&r->sdref, 0, 0,
        name, type, (domain && domain[0]) ? domain : "local.",
        _resolve_reply_cb, r);
    if (err != kDNSServiceErr_NoError || !r->sdref) {
        nw_bonjour_resolve_cb_t c = r->cb;
        free(r);
        c(NULL, 0, (int32_t)err);
        Block_release(c);
        return NULL;
    }

    int fd = DNSServiceRefSockFD(r->sdref);
    dispatch_queue_t q = queue ? queue : dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0);
    if (fd >= 0) {
        r->src = dispatch_source_create(DISPATCH_SOURCE_TYPE_READ, (uintptr_t)fd, 0, q);
        if (r->src) {
            DNSServiceRef sdref = r->sdref;
            dispatch_source_set_event_handler(r->src, ^{
                if (!r->done) {
                    if (DNSServiceProcessResult(sdref) != kDNSServiceErr_NoError) {
                        if (!r->done) {
                            r->done = true;
                            nw_bonjour_resolve_cb_t c = r->cb;
                            r->cb = NULL;
                            if (c) { c(NULL, 0, kDNSServiceErr_Unknown); Block_release(c); }
                        }
                        dispatch_source_cancel(r->src);
                    }
                }
            });
            dispatch_source_set_cancel_handler(r->src, ^{
                DNSServiceRefDeallocate(sdref);
                if (r->cb) Block_release(r->cb);
                free(r);
            });
            dispatch_resume(r->src);
            return r;
        }
    }

    DNSServiceRefDeallocate(r->sdref);
    Block_release(r->cb);
    free(r);
    return NULL;
}

void _nw_bonjour_resolve_cancel(nw_bonjour_resolve_t *res) {
    if (!res) return;
    res->done = true;
    if (res->cb) {
        Block_release(res->cb);
        res->cb = NULL;
    }
    if (res->src) {
        dispatch_source_t src = res->src;
        res->src = NULL;
        dispatch_source_cancel(src);
        dispatch_release(src);
    }
}

/* ---- nw_browser ---- */

struct nw_browser_s {
    struct nw_object_base base;
    pthread_mutex_t lock;
    nw_browse_descriptor_t descriptor;
    nw_parameters_t parameters;
    dispatch_queue_t queue;
    nw_browser_state_changed_handler_t state_handler;
    nw_browser_browse_results_changed_handler_t results_handler;
    nw_browser_state_t state;
    DNSServiceRef sdref;
    dispatch_source_t src;
};

static void _browser_dispose(void *p) {
    struct nw_browser_s *b = (struct nw_browser_s *)p;
    if (b->src) {
        dispatch_source_cancel(b->src);
        dispatch_release(b->src);
        b->src = NULL;
    } else if (b->sdref) {
        DNSServiceRefDeallocate(b->sdref);
        b->sdref = NULL;
    }
    nw_release(b->descriptor);
    nw_release(b->parameters);
    if (b->state_handler) Block_release(b->state_handler);
    if (b->results_handler) Block_release(b->results_handler);
    if (b->queue) dispatch_release(b->queue);
    pthread_mutex_destroy(&b->lock);
}

static void _browser_set_state_locked(struct nw_browser_s *b, nw_browser_state_t st, nw_error_t err) {
    if (b->state == nw_browser_state_cancelled) return;
    b->state = st;
    nw_browser_state_changed_handler_t h = b->state_handler ? Block_copy(b->state_handler) : NULL;
    dispatch_queue_t q = b->queue;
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

/* Optional TXT record resolution when include_txt_record is enabled */
struct nw_browser_txt_ctx {
    struct nw_browser_s *browser;
    nw_endpoint_t ep;
    uint32_t iface_idx;
    bool batch_complete;
    DNSServiceRef sdref;
    dispatch_source_t src;
    bool done;
};

static void DNSSD_API _browser_txt_resolve_cb(DNSServiceRef sdRef, DNSServiceFlags flags,
    uint32_t interfaceIndex, DNSServiceErrorType errorCode, const char *fullname,
    const char *hosttarget, uint16_t port, uint16_t txtLen, const unsigned char *txtRecord,
    void *context) {
    (void)sdRef; (void)flags; (void)interfaceIndex; (void)fullname; (void)hosttarget; (void)port;
    struct nw_browser_txt_ctx *tc = (struct nw_browser_txt_ctx *)context;
    if (!tc || tc->done) return;
    tc->done = true;

    nw_txt_record_t txt = NULL;
    if (errorCode == kDNSServiceErr_NoError && txtRecord && txtLen > 0) {
        txt = nw_txt_record_create_with_bytes(txtRecord, txtLen);
    }
    nw_browse_result_t res = _browse_result_create(tc->ep, txt, tc->iface_idx);
    nw_release(txt);

    pthread_mutex_lock(&tc->browser->lock);
    bool cancelled = (tc->browser->state == nw_browser_state_cancelled);
    nw_browser_browse_results_changed_handler_t rh =
        (!cancelled && tc->browser->results_handler) ? Block_copy(tc->browser->results_handler) : NULL;
    pthread_mutex_unlock(&tc->browser->lock);

    if (rh && res) {
        rh(NULL, res, tc->batch_complete);
    }
    if (rh) Block_release(rh);
    nw_release(res);

    if (tc->src) dispatch_source_cancel(tc->src);
}

static void DNSSD_API _browse_reply_cb(DNSServiceRef sdRef, DNSServiceFlags flags,
    uint32_t interfaceIndex, DNSServiceErrorType errorCode, const char *serviceName,
    const char *regtype, const char *replyDomain, void *context) {
    (void)sdRef;
    struct nw_browser_s *b = (struct nw_browser_s *)context;
    if (!b) return;

    pthread_mutex_lock(&b->lock);
    if (b->state == nw_browser_state_cancelled) {
        pthread_mutex_unlock(&b->lock);
        return;
    }
    if (errorCode != kDNSServiceErr_NoError) {
        nw_error_t e = _nw_error_create(nw_error_domain_dns, (int32_t)errorCode);
        _browser_set_state_locked(b, nw_browser_state_failed, e);
        nw_release(e);
        pthread_mutex_unlock(&b->lock);
        return;
    }
    nw_browser_browse_results_changed_handler_t rh = b->results_handler ? Block_copy(b->results_handler) : NULL;
    bool inc_txt = b->descriptor && b->descriptor->include_txt_record;
    dispatch_queue_t q = b->queue;
    pthread_mutex_unlock(&b->lock);

    if (!rh) return;

    bool added = (flags & kDNSServiceFlagsAdd) != 0;
    bool batch_complete = (flags & kDNSServiceFlagsMoreComing) == 0;
    nw_endpoint_t ep = nw_endpoint_create_bonjour_service(serviceName, regtype, replyDomain);
    if (!ep) {
        Block_release(rh);
        return;
    }

    if (added && inc_txt) {
        Block_release(rh);
        struct nw_browser_txt_ctx *tc = calloc(1, sizeof(*tc));
        if (tc) {
            tc->browser = (struct nw_browser_s *)nw_retain(b);
            tc->ep = ep;
            tc->iface_idx = interfaceIndex;
            tc->batch_complete = batch_complete;
            DNSServiceErrorType rerr = DNSServiceResolve(&tc->sdref, 0, interfaceIndex,
                serviceName, regtype, replyDomain, _browser_txt_resolve_cb, tc);
            if (rerr == kDNSServiceErr_NoError && tc->sdref) {
                int rfd = DNSServiceRefSockFD(tc->sdref);
                if (rfd >= 0) {
                    tc->src = dispatch_source_create(DISPATCH_SOURCE_TYPE_READ, (uintptr_t)rfd, 0, q);
                    if (tc->src) {
                        DNSServiceRef rsd = tc->sdref;
                        dispatch_source_set_event_handler(tc->src, ^{
                            if (!tc->done) {
                                if (DNSServiceProcessResult(rsd) != kDNSServiceErr_NoError) {
                                    tc->done = true;
                                    dispatch_source_cancel(tc->src);
                                }
                            }
                        });
                        dispatch_source_set_cancel_handler(tc->src, ^{
                            DNSServiceRefDeallocate(rsd);
                            nw_release(tc->ep);
                            nw_release(tc->browser);
                            free(tc);
                        });
                        dispatch_resume(tc->src);
                        return;
                    }
                }
                DNSServiceRefDeallocate(tc->sdref);
            }
            nw_release(tc->browser);
            free(tc);
        }
        /* Fallback: deliver without TXT */
        nw_browse_result_t res = _browse_result_create(ep, NULL, interfaceIndex);
        nw_release(ep);
        pthread_mutex_lock(&b->lock);
        rh = (b->state != nw_browser_state_cancelled && b->results_handler) ? Block_copy(b->results_handler) : NULL;
        pthread_mutex_unlock(&b->lock);
        if (rh && res) rh(NULL, res, batch_complete);
        if (rh) Block_release(rh);
        nw_release(res);
        return;
    }

    nw_browse_result_t res = _browse_result_create(ep, NULL, interfaceIndex);
    nw_release(ep);
    if (res) {
        if (added) rh(NULL, res, batch_complete);
        else rh(res, NULL, batch_complete);
        nw_release(res);
    }
    Block_release(rh);
}

nw_browser_t nw_browser_create(nw_browse_descriptor_t descriptor, nw_parameters_t parameters) {
    if (!descriptor) return NULL;
    struct nw_browser_s *b = _nw_alloc(sizeof(*b), NW_KIND_BROWSER, _browser_dispose);
    if (!b) return NULL;
    pthread_mutex_init(&b->lock, NULL);
    b->descriptor = (nw_browse_descriptor_t)nw_retain(descriptor);
    b->parameters = parameters ? (nw_parameters_t)nw_retain(parameters) : NULL;
    b->state = nw_browser_state_invalid;
    return b;
}

void nw_browser_set_queue(nw_browser_t browser, dispatch_queue_t queue) {
    if (!browser) return;
    pthread_mutex_lock(&browser->lock);
    if (browser->queue) dispatch_release(browser->queue);
    if (queue) dispatch_retain(queue);
    browser->queue = queue;
    pthread_mutex_unlock(&browser->lock);
}

void nw_browser_set_state_changed_handler(nw_browser_t browser, nw_browser_state_changed_handler_t handler) {
    if (!browser) return;
    pthread_mutex_lock(&browser->lock);
    if (browser->state_handler) Block_release(browser->state_handler);
    browser->state_handler = handler ? Block_copy(handler) : NULL;
    pthread_mutex_unlock(&browser->lock);
}

void nw_browser_set_browse_results_changed_handler(nw_browser_t browser,
    nw_browser_browse_results_changed_handler_t handler) {
    if (!browser) return;
    pthread_mutex_lock(&browser->lock);
    if (browser->results_handler) Block_release(browser->results_handler);
    browser->results_handler = handler ? Block_copy(handler) : NULL;
    pthread_mutex_unlock(&browser->lock);
}

void nw_browser_start(nw_browser_t browser) {
    if (!browser) return;
    pthread_mutex_lock(&browser->lock);
    if (browser->state != nw_browser_state_invalid) {
        pthread_mutex_unlock(&browser->lock);
        return;
    }
    if (!browser->queue) {
        browser->queue = dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0);
        dispatch_retain(browser->queue);
    }
    dispatch_queue_t q = browser->queue;

    DNSServiceErrorType err = DNSServiceBrowse(&browser->sdref, 0, 0,
        browser->descriptor->type, browser->descriptor->domain,
        _browse_reply_cb, browser);
    if (err != kDNSServiceErr_NoError || !browser->sdref) {
        nw_error_t e = _nw_error_create(nw_error_domain_dns, (int32_t)err);
        _browser_set_state_locked(browser, nw_browser_state_failed, e);
        nw_release(e);
        pthread_mutex_unlock(&browser->lock);
        return;
    }

    int fd = DNSServiceRefSockFD(browser->sdref);
    if (fd < 0) {
        DNSServiceRefDeallocate(browser->sdref);
        browser->sdref = NULL;
        nw_error_t e = _nw_error_create(nw_error_domain_dns, kDNSServiceErr_Unknown);
        _browser_set_state_locked(browser, nw_browser_state_failed, e);
        nw_release(e);
        pthread_mutex_unlock(&browser->lock);
        return;
    }

    DNSServiceRef sdref = browser->sdref;
    dispatch_source_t src = dispatch_source_create(DISPATCH_SOURCE_TYPE_READ, (uintptr_t)fd, 0, q);
    if (!src) {
        DNSServiceRefDeallocate(browser->sdref);
        browser->sdref = NULL;
        nw_error_t e = _nw_error_create(nw_error_domain_posix, ENOMEM);
        _browser_set_state_locked(browser, nw_browser_state_failed, e);
        nw_release(e);
        pthread_mutex_unlock(&browser->lock);
        return;
    }

    browser->src = src;
    nw_retain(browser);
    dispatch_source_set_event_handler(src, ^{
        if (DNSServiceProcessResult(sdref) != kDNSServiceErr_NoError) {
            dispatch_source_cancel(src);
        }
    });
    dispatch_source_set_cancel_handler(src, ^{
        DNSServiceRefDeallocate(sdref);
        nw_release(browser);
    });
    dispatch_resume(src);
    _browser_set_state_locked(browser, nw_browser_state_ready, NULL);
    pthread_mutex_unlock(&browser->lock);
}

void nw_browser_cancel(nw_browser_t browser) {
    if (!browser) return;
    pthread_mutex_lock(&browser->lock);
    if (browser->state == nw_browser_state_cancelled) {
        pthread_mutex_unlock(&browser->lock);
        return;
    }
    dispatch_source_t src = browser->src;
    browser->src = NULL;
    browser->sdref = NULL;
    _browser_set_state_locked(browser, nw_browser_state_cancelled, NULL);
    pthread_mutex_unlock(&browser->lock);

    if (src) {
        dispatch_source_cancel(src);
        dispatch_release(src);
    }
}
