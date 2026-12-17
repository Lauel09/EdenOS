/* SPDX-License-Identifier: MPL-2.0 */
#include "nw_internal.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <dlfcn.h>
#include <Block.h>

/* ---- Base refcounted object ---- */

void *_nw_alloc(size_t size, uint32_t kind, void (*dispose)(void *)) {
    struct nw_object_base *obj = (struct nw_object_base *)calloc(1, size);
    if (!obj) return NULL;
    obj->magic = NW_OBJ_MAGIC;
    obj->kind = kind;
    atomic_init(&obj->refcount, 1);
    obj->immortal = false;
    obj->dispose = dispose;
    return obj;
}

void *nw_retain(void *ptr) {
    if (!ptr) return NULL;
    struct nw_object_base *obj = (struct nw_object_base *)ptr;
    if (obj->magic == NW_OBJ_MAGIC && !obj->immortal) {
        atomic_fetch_add_explicit(&obj->refcount, 1, memory_order_relaxed);
    }
    return ptr;
}

void nw_release(void *ptr) {
    if (!ptr) return;
    struct nw_object_base *obj = (struct nw_object_base *)ptr;
    if (obj->magic != NW_OBJ_MAGIC || obj->immortal) return;
    if (atomic_fetch_sub_explicit(&obj->refcount, 1, memory_order_acq_rel) == 1) {
        if (obj->dispose) obj->dispose(obj);
        obj->magic = 0;
        free(obj);
    }
}

/* ---- Sentinel globals matching macOS ABI ---- */

static void _default_cfg_block_fn(nw_protocol_options_t opts) { (void)opts; }
static void _disable_cfg_block_fn(nw_protocol_options_t opts) { (void)opts; }

const nw_parameters_configure_protocol_block_t _nw_parameters_configure_protocol_default_configuration = ^(nw_protocol_options_t opts) {
    _default_cfg_block_fn(opts);
};

const nw_parameters_configure_protocol_block_t _nw_parameters_configure_protocol_disable = ^(nw_protocol_options_t opts) {
    _disable_cfg_block_fn(opts);
};

static struct nw_content_context_s _default_msg_ctx = {
    .base = { .magic = NW_OBJ_MAGIC, .kind = NW_KIND_CONTENT_CTX, .refcount = 1, .immortal = true, .dispose = NULL },
    .identifier = "default_message",
    .is_final = false
};

static struct nw_content_context_s _final_msg_ctx = {
    .base = { .magic = NW_OBJ_MAGIC, .kind = NW_KIND_CONTENT_CTX, .refcount = 1, .immortal = true, .dispose = NULL },
    .identifier = "final_message",
    .is_final = true
};

static struct nw_content_context_s _default_stream_ctx = {
    .base = { .magic = NW_OBJ_MAGIC, .kind = NW_KIND_CONTENT_CTX, .refcount = 1, .immortal = true, .dispose = NULL },
    .identifier = "default_stream",
    .is_final = false
};

const nw_content_context_t _nw_content_context_default_message = &_default_msg_ctx;
const nw_content_context_t _nw_content_context_final_send = &_final_msg_ctx;
const nw_content_context_t _nw_content_context_default_stream = &_default_stream_ctx;

const nw_connection_send_completion_t _nw_connection_send_idempotent_content = ^(nw_error_t err) {
    (void)err;
};

/* ---- nw_content_context ---- */

static void _content_ctx_dispose(void *p) {
    struct nw_content_context_s *c = (struct nw_content_context_s *)p;
    free(c->identifier);
}

nw_content_context_t nw_content_context_create(const char *context_identifier) {
    struct nw_content_context_s *c = _nw_alloc(sizeof(*c), NW_KIND_CONTENT_CTX, _content_ctx_dispose);
    if (!c) return NULL;
    c->identifier = context_identifier ? strdup(context_identifier) : strdup("custom");
    c->is_final = false;
    return c;
}

void nw_content_context_set_is_final(nw_content_context_t ctx, bool is_final) {
    if (ctx && !ctx->base.immortal) ctx->is_final = is_final;
}

bool nw_content_context_get_is_final(nw_content_context_t ctx) {
    return ctx ? ctx->is_final : false;
}

const char *nw_content_context_get_identifier(nw_content_context_t ctx) {
    return ctx ? ctx->identifier : NULL;
}

/* ---- nw_error ---- */

nw_error_t _nw_error_create(nw_error_domain_t domain, int32_t code) {
    struct nw_error_s *e = _nw_alloc(sizeof(*e), NW_KIND_ERROR, NULL);
    if (!e) return NULL;
    e->domain = domain;
    e->code = code;
    return e;
}

nw_error_domain_t nw_error_get_error_domain(nw_error_t error) {
    return error ? error->domain : nw_error_domain_invalid;
}

int32_t nw_error_get_error_code(nw_error_t error) {
    return error ? error->code : 0;
}

void *nw_error_copy_cf_error(nw_error_t error) {
    if (!error) return NULL;
    typedef void *(*cf_err_create_fn)(void *, void *, long, void *);
    typedef void *(*cf_str_create_fn)(void *, const char *, uint32_t);
    static cf_err_create_fn p_create = NULL;
    static cf_str_create_fn p_str = NULL;
    static void *cf_h = NULL;
    if (!cf_h) {
        cf_h = dlopen("/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation", RTLD_LAZY | RTLD_LOCAL);
        if (cf_h) {
            p_create = (cf_err_create_fn)dlsym(cf_h, "CFErrorCreate");
            p_str = (cf_str_create_fn)dlsym(cf_h, "CFStringCreateWithCString");
        }
    }
    if (!p_create || !p_str) return NULL;
    const char *dom = "NSPOSIXErrorDomain";
    if (error->domain == nw_error_domain_tls) dom = "NSOSStatusErrorDomain";
    else if (error->domain == nw_error_domain_dns) dom = "kCFErrorDomainCFNetwork";
    void *cfdom = p_str(NULL, dom, 0x08000100u);
    void *cferr = p_create(NULL, cfdom, (long)error->code, NULL);
    typedef void (*cf_rel_fn)(void *);
    cf_rel_fn p_rel = (cf_rel_fn)dlsym(cf_h, "CFRelease");
    if (p_rel && cfdom) p_rel(cfdom);
    return cferr;
}

/* ---- nw_endpoint ---- */

static void _endpoint_dispose(void *p) {
    struct nw_endpoint_s *e = (struct nw_endpoint_s *)p;
    free(e->hostname);
    free(e->port_str);
    free(e->url_str);
}

nw_endpoint_t nw_endpoint_create_host(const char *hostname, const char *port) {
    if (!hostname || !port) return NULL;
    struct nw_endpoint_s *e = _nw_alloc(sizeof(*e), NW_KIND_ENDPOINT, _endpoint_dispose);
    if (!e) return NULL;
    e->type = nw_endpoint_type_host;
    e->hostname = strdup(hostname);
    e->port_str = strdup(port);
    e->port = (uint16_t)strtoul(port, NULL, 10);
    if (e->port == 0 && strcmp(port, "0") != 0) {
        struct servent *se = getservbyname(port, NULL);
        if (se) e->port = ntohs((uint16_t)se->s_port);
    }
    return e;
}

nw_endpoint_t nw_endpoint_create_address(const struct sockaddr *address) {
    if (!address) return NULL;
    struct nw_endpoint_s *e = _nw_alloc(sizeof(*e), NW_KIND_ENDPOINT, _endpoint_dispose);
    if (!e) return NULL;
    e->type = nw_endpoint_type_address;
    if (address->sa_family == AF_INET) {
        e->addr_len = sizeof(struct sockaddr_in);
        memcpy(&e->addr, address, sizeof(struct sockaddr_in));
        const struct sockaddr_in *sin = (const struct sockaddr_in *)address;
        e->port = ntohs(sin->sin_port);
        char ip[INET_ADDRSTRLEN] = {0};
        inet_ntop(AF_INET, &sin->sin_addr, ip, sizeof(ip));
        e->hostname = strdup(ip);
    } else if (address->sa_family == AF_INET6) {
        e->addr_len = sizeof(struct sockaddr_in6);
        memcpy(&e->addr, address, sizeof(struct sockaddr_in6));
        const struct sockaddr_in6 *sin6 = (const struct sockaddr_in6 *)address;
        e->port = ntohs(sin6->sin6_port);
        char ip[INET6_ADDRSTRLEN] = {0};
        inet_ntop(AF_INET6, &sin6->sin6_addr, ip, sizeof(ip));
        e->hostname = strdup(ip);
    } else {
        e->addr_len = address->sa_len ? address->sa_len : sizeof(struct sockaddr);
        if (e->addr_len > sizeof(e->addr)) e->addr_len = sizeof(e->addr);
        memcpy(&e->addr, address, e->addr_len);
    }
    char pbuf[16];
    snprintf(pbuf, sizeof(pbuf), "%u", (unsigned)e->port);
    e->port_str = strdup(pbuf);
    return e;
}

nw_endpoint_t nw_endpoint_create_url(const char *url) {
    if (!url) return NULL;
    struct nw_endpoint_s *e = _nw_alloc(sizeof(*e), NW_KIND_ENDPOINT, _endpoint_dispose);
    if (!e) return NULL;
    e->type = nw_endpoint_type_url;
    e->url_str = strdup(url);
    const char *p = strstr(url, "://");
    bool is_https = (strncmp(url, "https://", 8) == 0 || strncmp(url, "wss://", 6) == 0);
    const char *host_start = p ? p + 3 : url;
    const char *slash = strchr(host_start, '/');
    const char *host_end = slash ? slash : host_start + strlen(host_start);
    const char *colon = NULL;
    for (const char *q = host_start; q < host_end; q++) {
        if (*q == ':') { colon = q; break; }
    }
    if (colon) {
        size_t hlen = (size_t)(colon - host_start);
        e->hostname = strndup(host_start, hlen);
        e->port = (uint16_t)strtoul(colon + 1, NULL, 10);
    } else {
        e->hostname = strndup(host_start, (size_t)(host_end - host_start));
        e->port = is_https ? 443 : 80;
    }
    char pbuf[16];
    snprintf(pbuf, sizeof(pbuf), "%u", (unsigned)e->port);
    e->port_str = strdup(pbuf);
    return e;
}

nw_endpoint_type_t nw_endpoint_get_type(nw_endpoint_t endpoint) {
    return endpoint ? endpoint->type : nw_endpoint_type_invalid;
}

const char *nw_endpoint_get_hostname(nw_endpoint_t endpoint) {
    return endpoint ? endpoint->hostname : NULL;
}

uint16_t nw_endpoint_get_port(nw_endpoint_t endpoint) {
    return endpoint ? endpoint->port : 0;
}

char *nw_endpoint_copy_port_string(nw_endpoint_t endpoint) {
    if (!endpoint) return NULL;
    if (endpoint->port_str) return strdup(endpoint->port_str);
    char buf[16];
    snprintf(buf, sizeof(buf), "%u", (unsigned)endpoint->port);
    return strdup(buf);
}

const struct sockaddr *nw_endpoint_get_address(nw_endpoint_t endpoint) {
    if (!endpoint || endpoint->type != nw_endpoint_type_address || endpoint->addr_len == 0)
        return NULL;
    return (const struct sockaddr *)&endpoint->addr;
}

char *nw_endpoint_copy_address_string(nw_endpoint_t endpoint) {
    if (!endpoint || !endpoint->hostname) return NULL;
    return strdup(endpoint->hostname);
}

const char *nw_endpoint_get_url(nw_endpoint_t endpoint) {
    return endpoint ? endpoint->url_str : NULL;
}

/* ---- nw_protocol_definition & nw_protocol_options & nw_protocol_stack ---- */

static struct nw_protocol_definition_s _def_tcp = {
    .base = { .magic = NW_OBJ_MAGIC, .kind = NW_KIND_PROTO_DEF, .refcount = 1, .immortal = true },
    .proto_id = NW_PROTO_TCP, .name = "tcp"
};
static struct nw_protocol_definition_s _def_udp = {
    .base = { .magic = NW_OBJ_MAGIC, .kind = NW_KIND_PROTO_DEF, .refcount = 1, .immortal = true },
    .proto_id = NW_PROTO_UDP, .name = "udp"
};
static struct nw_protocol_definition_s _def_tls = {
    .base = { .magic = NW_OBJ_MAGIC, .kind = NW_KIND_PROTO_DEF, .refcount = 1, .immortal = true },
    .proto_id = NW_PROTO_TLS, .name = "tls"
};
static struct nw_protocol_definition_s _def_ip = {
    .base = { .magic = NW_OBJ_MAGIC, .kind = NW_KIND_PROTO_DEF, .refcount = 1, .immortal = true },
    .proto_id = NW_PROTO_IP, .name = "ip"
};

nw_protocol_definition_t nw_protocol_copy_tcp_definition(void) { return &_def_tcp; }
nw_protocol_definition_t nw_protocol_copy_udp_definition(void) { return &_def_udp; }
nw_protocol_definition_t nw_protocol_copy_tls_definition(void) { return &_def_tls; }
nw_protocol_definition_t nw_protocol_copy_ip_definition(void) { return &_def_ip; }

static void _proto_opts_dispose(void *p) {
    struct nw_protocol_options_s *o = (struct nw_protocol_options_s *)p;
    free(o->tls_server_name);
    free(o->tls_cert_pem);
    free(o->tls_key_pem);
    if (o->sec_opts) {
        typedef void (*sec_rel_fn)(void *);
        void *h = dlopen("/System/Library/Frameworks/Security.framework/Versions/A/Security", RTLD_LAZY | RTLD_LOCAL);
        if (h) {
            sec_rel_fn p_rel = (sec_rel_fn)dlsym(h, "sec_release");
            if (p_rel) p_rel(o->sec_opts);
        }
    }
}

nw_protocol_options_t nw_tcp_create_options(void) {
    struct nw_protocol_options_s *o = _nw_alloc(sizeof(*o), NW_KIND_PROTO_OPTS, _proto_opts_dispose);
    if (!o) return NULL;
    o->proto_id = NW_PROTO_TCP;
    return o;
}

void nw_tcp_options_set_no_delay(nw_protocol_options_t options, bool no_delay) {
    if (options) options->no_delay = no_delay;
}

void nw_tcp_options_set_enable_keepalive(nw_protocol_options_t options, bool enable_keepalive) {
    if (options) options->keepalive = enable_keepalive;
}

void nw_tcp_options_set_connection_timeout(nw_protocol_options_t options, uint32_t connection_timeout) {
    if (options) options->connection_timeout = connection_timeout;
}

nw_protocol_options_t nw_udp_create_options(void) {
    struct nw_protocol_options_s *o = _nw_alloc(sizeof(*o), NW_KIND_PROTO_OPTS, _proto_opts_dispose);
    if (!o) return NULL;
    o->proto_id = NW_PROTO_UDP;
    return o;
}

void nw_udp_options_set_prefer_no_checksum(nw_protocol_options_t options, bool prefer_no_checksum) {
    if (options) options->udp_no_checksum = prefer_no_checksum;
}

nw_protocol_options_t nw_tls_create_options(void) {
    struct nw_protocol_options_s *o = _nw_alloc(sizeof(*o), NW_KIND_PROTO_OPTS, _proto_opts_dispose);
    if (!o) return NULL;
    o->proto_id = NW_PROTO_TLS;
    o->tls_min_ver = 0x0303; /* TLS 1.2 */
    o->tls_max_ver = 0x0304; /* TLS 1.3 */
    void *h = dlopen("/System/Library/Frameworks/Security.framework/Versions/A/Security", RTLD_LAZY | RTLD_LOCAL);
    if (h) {
        typedef sec_protocol_options_t (*create_fn)(void);
        create_fn p_create = (create_fn)dlsym(h, "_eden_sec_protocol_options_create");
        if (p_create) o->sec_opts = p_create();
    }
    return o;
}

sec_protocol_options_t nw_tls_copy_sec_protocol_options(nw_protocol_options_t options) {
    if (!options || options->proto_id != NW_PROTO_TLS || !options->sec_opts) return NULL;
    void *h = dlopen("/System/Library/Frameworks/Security.framework/Versions/A/Security", RTLD_LAZY | RTLD_LOCAL);
    if (h) {
        typedef void *(*sec_ret_fn)(void *);
        sec_ret_fn p_ret = (sec_ret_fn)dlsym(h, "sec_retain");
        if (p_ret) return (sec_protocol_options_t)p_ret(options->sec_opts);
    }
    return options->sec_opts;
}

nw_protocol_definition_t nw_protocol_options_copy_definition(nw_protocol_options_t options) {
    if (!options) return NULL;
    switch (options->proto_id) {
    case NW_PROTO_TCP: return &_def_tcp;
    case NW_PROTO_UDP: return &_def_udp;
    case NW_PROTO_TLS: return &_def_tls;
    case NW_PROTO_IP:  return &_def_ip;
    default: return NULL;
    }
}

static void _proto_meta_dispose(void *p) {
    struct nw_protocol_metadata_s *m = (struct nw_protocol_metadata_s *)p;
    if (m->sec_meta) {
        void *h = dlopen("/System/Library/Frameworks/Security.framework/Versions/A/Security", RTLD_LAZY | RTLD_LOCAL);
        if (h) {
            typedef void (*sec_rel_fn)(void *);
            sec_rel_fn p_rel = (sec_rel_fn)dlsym(h, "sec_release");
            if (p_rel) p_rel(m->sec_meta);
        }
    }
}

nw_protocol_metadata_t _nw_protocol_metadata_create(int proto_id, sec_protocol_metadata_t sec_meta, uint16_t tls_ver, uint16_t cipher) {
    struct nw_protocol_metadata_s *m = _nw_alloc(sizeof(*m), NW_KIND_PROTO_META, _proto_meta_dispose);
    if (!m) return NULL;
    m->proto_id = proto_id;
    m->sec_meta = sec_meta;
    m->negotiated_tls_ver = tls_ver;
    m->negotiated_cipher = cipher;
    return m;
}

sec_protocol_metadata_t nw_tls_copy_sec_protocol_metadata(nw_protocol_metadata_t metadata) {
    if (!metadata || metadata->proto_id != NW_PROTO_TLS || !metadata->sec_meta) return NULL;
    void *h = dlopen("/System/Library/Frameworks/Security.framework/Versions/A/Security", RTLD_LAZY | RTLD_LOCAL);
    if (h) {
        typedef void *(*sec_ret_fn)(void *);
        sec_ret_fn p_ret = (sec_ret_fn)dlsym(h, "sec_retain");
        if (p_ret) return (sec_protocol_metadata_t)p_ret(metadata->sec_meta);
    }
    return metadata->sec_meta;
}

bool nw_protocol_metadata_is_tls(nw_protocol_metadata_t metadata) {
    return metadata && metadata->proto_id == NW_PROTO_TLS;
}

bool nw_protocol_metadata_is_tcp(nw_protocol_metadata_t metadata) {
    return metadata && metadata->proto_id == NW_PROTO_TCP;
}

static void _proto_stack_dispose(void *p) {
    struct nw_protocol_stack_s *s = (struct nw_protocol_stack_s *)p;
    nw_release(s->transport);
    nw_release(s->internet);
    for (size_t i = 0; i < s->app_count; i++) nw_release(s->app_protos[i]);
}

static nw_protocol_stack_t _proto_stack_create(void) {
    struct nw_protocol_stack_s *s = _nw_alloc(sizeof(*s), NW_KIND_PROTO_STACK, _proto_stack_dispose);
    if (!s) return NULL;
    struct nw_protocol_options_s *ip = _nw_alloc(sizeof(*ip), NW_KIND_PROTO_OPTS, _proto_opts_dispose);
    if (ip) ip->proto_id = NW_PROTO_IP;
    s->internet = ip;
    return s;
}

nw_protocol_options_t nw_protocol_stack_copy_transport_protocol(nw_protocol_stack_t stack) {
    return (stack && stack->transport) ? (nw_protocol_options_t)nw_retain(stack->transport) : NULL;
}

void nw_protocol_stack_set_transport_protocol(nw_protocol_stack_t stack, nw_protocol_options_t options) {
    if (!stack) return;
    nw_release(stack->transport);
    stack->transport = options ? (nw_protocol_options_t)nw_retain(options) : NULL;
}

nw_protocol_options_t nw_protocol_stack_copy_internet_protocol(nw_protocol_stack_t stack) {
    return (stack && stack->internet) ? (nw_protocol_options_t)nw_retain(stack->internet) : NULL;
}

void nw_protocol_stack_prepend_application_protocol(nw_protocol_stack_t stack, nw_protocol_options_t options) {
    if (!stack || !options || stack->app_count >= 8) return;
    for (size_t i = stack->app_count; i > 0; i--) stack->app_protos[i] = stack->app_protos[i - 1];
    stack->app_protos[0] = (nw_protocol_options_t)nw_retain(options);
    stack->app_count++;
}

void nw_protocol_stack_clear_application_protocols(nw_protocol_stack_t stack) {
    if (!stack) return;
    for (size_t i = 0; i < stack->app_count; i++) {
        nw_release(stack->app_protos[i]);
        stack->app_protos[i] = NULL;
    }
    stack->app_count = 0;
}

/* ---- nw_parameters ---- */

static void _params_dispose(void *p) {
    struct nw_parameters_s *par = (struct nw_parameters_s *)p;
    nw_release(par->stack);
    nw_release(par->local_endpoint);
}

nw_parameters_t nw_parameters_create(void) {
    struct nw_parameters_s *par = _nw_alloc(sizeof(*par), NW_KIND_PARAMETERS, _params_dispose);
    if (!par) return NULL;
    par->stack = _proto_stack_create();
    return par;
}

nw_parameters_t nw_parameters_create_secure_tcp(
    nw_parameters_configure_protocol_block_t configure_tls,
    nw_parameters_configure_protocol_block_t configure_tcp) {
    nw_parameters_t par = nw_parameters_create();
    if (!par) return NULL;
    if (configure_tcp != _nw_parameters_configure_protocol_disable) {
        nw_protocol_options_t tcp = nw_tcp_create_options();
        if (configure_tcp && configure_tcp != _nw_parameters_configure_protocol_default_configuration) {
            configure_tcp(tcp);
        }
        nw_protocol_stack_set_transport_protocol(par->stack, tcp);
        nw_release(tcp);
    }
    if (configure_tls != _nw_parameters_configure_protocol_disable) {
        nw_protocol_options_t tls = nw_tls_create_options();
        if (configure_tls && configure_tls != _nw_parameters_configure_protocol_default_configuration) {
            configure_tls(tls);
        }
        nw_protocol_stack_prepend_application_protocol(par->stack, tls);
        nw_release(tls);
    }
    return par;
}

nw_parameters_t nw_parameters_create_secure_udp(
    nw_parameters_configure_protocol_block_t configure_dtls,
    nw_parameters_configure_protocol_block_t configure_udp) {
    nw_parameters_t par = nw_parameters_create();
    if (!par) return NULL;
    if (configure_udp != _nw_parameters_configure_protocol_disable) {
        nw_protocol_options_t udp = nw_udp_create_options();
        if (configure_udp && configure_udp != _nw_parameters_configure_protocol_default_configuration) {
            configure_udp(udp);
        }
        nw_protocol_stack_set_transport_protocol(par->stack, udp);
        nw_release(udp);
    }
    if (configure_dtls && configure_dtls != _nw_parameters_configure_protocol_disable) {
        nw_protocol_options_t tls = nw_tls_create_options();
        if (configure_dtls != _nw_parameters_configure_protocol_default_configuration) {
            configure_dtls(tls);
        }
        nw_protocol_stack_prepend_application_protocol(par->stack, tls);
        nw_release(tls);
    }
    return par;
}

nw_parameters_t nw_parameters_copy(nw_parameters_t parameters) {
    if (!parameters) return NULL;
    nw_parameters_t c = nw_parameters_create();
    if (!c) return NULL;
    c->reuse_local_address = parameters->reuse_local_address;
    c->allow_local_reuse = parameters->allow_local_reuse;
    c->include_p2p = parameters->include_p2p;
    c->required_if_type = parameters->required_if_type;
    c->has_required_if_type = parameters->has_required_if_type;
    if (parameters->local_endpoint) c->local_endpoint = (nw_endpoint_t)nw_retain(parameters->local_endpoint);
    if (parameters->stack) {
        if (parameters->stack->transport) nw_protocol_stack_set_transport_protocol(c->stack, parameters->stack->transport);
        for (size_t i = parameters->stack->app_count; i > 0; i--) {
            nw_protocol_stack_prepend_application_protocol(c->stack, parameters->stack->app_protos[i - 1]);
        }
    }
    return c;
}

nw_protocol_stack_t nw_parameters_copy_default_protocol_stack(nw_parameters_t parameters) {
    return (parameters && parameters->stack) ? (nw_protocol_stack_t)nw_retain(parameters->stack) : NULL;
}

void nw_parameters_set_local_endpoint(nw_parameters_t parameters, nw_endpoint_t local_endpoint) {
    if (!parameters) return;
    nw_release(parameters->local_endpoint);
    parameters->local_endpoint = local_endpoint ? (nw_endpoint_t)nw_retain(local_endpoint) : NULL;
}

nw_endpoint_t nw_parameters_copy_local_endpoint(nw_parameters_t parameters) {
    return (parameters && parameters->local_endpoint) ? (nw_endpoint_t)nw_retain(parameters->local_endpoint) : NULL;
}

void nw_parameters_set_reuse_local_address(nw_parameters_t parameters, bool reuse_local_address) {
    if (parameters) parameters->reuse_local_address = reuse_local_address;
}

bool nw_parameters_get_reuse_local_address(nw_parameters_t parameters) {
    return parameters ? parameters->reuse_local_address : false;
}

void nw_parameters_set_allow_local_endpoint_reuse(nw_parameters_t parameters, bool allow) {
    if (parameters) parameters->allow_local_reuse = allow;
}

void nw_parameters_set_required_interface_type(nw_parameters_t parameters, nw_interface_type_t interface_type) {
    if (parameters) {
        parameters->required_if_type = interface_type;
        parameters->has_required_if_type = true;
    }
}

void nw_parameters_set_include_peer_to_peer(nw_parameters_t parameters, bool include_peer_to_peer) {
    if (parameters) parameters->include_p2p = include_peer_to_peer;
}
