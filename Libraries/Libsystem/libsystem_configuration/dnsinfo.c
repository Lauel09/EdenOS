/* SPDX-License-Identifier: MPL-2.0
   libsystem_configuration: DNS configuration and network information APIs.
   The dns_config_t layout is the one libresolv and configd share
   (BSD/usr.sbin/configd/dnsinfo/dnsinfo.h); the nwi API is the client side of
   configd's network_information.h. This implementation reads the local
   resolver configuration and has no configd connection yet, so nwi
   accessors report no state; NULL handling matches Apple's dereferences
   (faulting accessors fault, checked ones return NULL/0). */
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "dnsinfo.h"
#include "network_information.h"
#include "../eden_unimpl.h"

#define C57_MAXNS 3
#define C57_MAXSEARCH 6

static char *c57_strdup(const char *s) { return s ? strdup(s) : NULL; }

static dns_config_t *c57_config_alloc(int n_resolver) {
    dns_config_t *c = calloc(1, sizeof(*c));
    if (!c) return NULL;
    c->version = DNSINFO_VERSION;
    c->generation = 0;
    if (n_resolver > 0) {
        c->resolver = calloc((size_t)n_resolver, sizeof(dns_resolver_t *));
        if (!c->resolver) { free(c); return NULL; }
    }
    c->n_resolver = n_resolver;
    return c;
}

static dns_resolver_t *c57_resolver_alloc(void) {
    return calloc(1, sizeof(dns_resolver_t));
}

static void c57_resolver_free(dns_resolver_t *r) {
    int i;
    if (!r) return;
    free(r->domain);
    for (i = 0; i < r->n_nameserver; i++) free(r->nameserver[i]);
    free(r->nameserver);
    for (i = 0; i < r->n_search; i++) free(r->search[i]);
    free(r->search);
    for (i = 0; i < r->n_sortaddr; i++) free(r->sortaddr[i]);
    free(r->sortaddr);
    free(r->options);
    free(r->cid);
    free(r->if_name);
    free(r);
}

static int c57_add_nameserver(dns_resolver_t *r, const char *addr) {
    char tmp[64];
    struct sockaddr_storage *ss;
    struct sockaddr_in *sin;
    struct sockaddr_in6 *sin6;
    const char *pct;
    size_t n;
    if (r->n_nameserver >= C57_MAXNS) return 0;
    n = strcspn(addr, "%");
    if (n >= sizeof(tmp)) return 0;
    memcpy(tmp, addr, n);
    tmp[n] = 0;
    ss = calloc(1, sizeof(*ss));
    if (!ss) return -1;
    sin = (struct sockaddr_in *)ss;
    sin6 = (struct sockaddr_in6 *)ss;
    if (inet_pton(AF_INET, tmp, &sin->sin_addr) == 1) {
        sin->sin_family = AF_INET;
        sin->sin_len = sizeof(*sin);
        sin->sin_port = htons(r->port);
    } else if (inet_pton(AF_INET6, tmp, &sin6->sin6_addr) == 1) {
        sin6->sin6_family = AF_INET6;
        sin6->sin6_len = sizeof(*sin6);
        sin6->sin6_port = htons(r->port);
    } else {
        free(ss);
        return 0;
    }
    struct sockaddr **ns = realloc(r->nameserver, (size_t)(r->n_nameserver + 1) * sizeof(*ns));
    if (!ns) { free(ss); return -1; }
    r->nameserver = ns;
    r->nameserver[r->n_nameserver++] = (struct sockaddr *)ss;
    return 0;
}

static int c57_add_search(dns_resolver_t *r, const char *dom) {
    char **s;
    if (r->n_search >= C57_MAXSEARCH || !dom || !dom[0]) return 0;
    s = realloc(r->search, (size_t)(r->n_search + 1) * sizeof(*s));
    if (!s) return -1;
    r->search = s;
    r->search[r->n_search] = strdup(dom);
    if (!r->search[r->n_search]) return -1;
    r->n_search++;
    return 0;
}

dns_config_t *dns_configuration_copy(void) {
    FILE *f = fopen("/etc/resolv.conf", "r");
    dns_config_t *c;
    dns_resolver_t *r;
    char *line = NULL;
    size_t cap = 0;
    if (!f) return c57_config_alloc(0);
    r = c57_resolver_alloc();
    if (!r) { fclose(f); return NULL; }
    while (getline(&line, &cap, f) > 0) {
        char *p = line;
        char *key, *val;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '#' || *p == ';' || *p == '\n') continue;
        key = p;
        while (*p && *p != ' ' && *p != '\t' && *p != '\n') p++;
        if (*p) *p++ = 0;
        while (*p == ' ' || *p == '\t') p++;
        val = p;
        p = val + strlen(val);
        while (p > val && (p[-1] == '\n' || p[-1] == ' ' || p[-1] == '\t')) *--p = 0;
        if (!strcmp(key, "nameserver")) {
            if (c57_add_nameserver(r, val) < 0) goto fail;
        } else if (!strcmp(key, "domain")) {
            free(r->domain);
            r->domain = c57_strdup(val);
        } else if (!strcmp(key, "search")) {
            char *q = val, *tok;
            while ((tok = strsep(&q, " \t")) != NULL)
                if (c57_add_search(r, tok) < 0) goto fail;
        } else if (!strcmp(key, "options")) {
            char *opts = NULL;
            size_t cur = r->options ? strlen(r->options) : 0;
            size_t n = cur + strlen(val) + 2;
            opts = malloc(n);
            if (!opts) goto fail;
            snprintf(opts, n, "%s%s%s", r->options ? r->options : "", cur ? " " : "", val);
            free(r->options);
            r->options = opts;
        } else if (!strcmp(key, "timeout")) {
            r->timeout = (uint32_t)strtoul(val, NULL, 0);
        } else if (!strcmp(key, "search_order")) {
            r->search_order = (uint32_t)strtoul(val, NULL, 0);
        } else if (!strcmp(key, "port")) {
            r->port = (uint16_t)strtoul(val, NULL, 0);
        }
    }
    free(line);
    fclose(f);
    if (!r->domain && r->n_search > 0) r->domain = c57_strdup(r->search[0]);
    if (r->n_nameserver == 0) {
        c57_resolver_free(r);
        return c57_config_alloc(0);
    }
    /* Mark configured /etc/resolv.conf resolvers reachable so clients such as
     * c-ares (ares_sysconfig_mac.c) do not discard them as unreachable. */
    r->flags |= DNS_RESOLVER_FLAGS_REQUEST_A_RECORDS;
    r->reach_flags = 0x00020002u; /* kSCNetworkReachabilityFlagsReachable | IsDirect */
    c = c57_config_alloc(1);
    if (!c) { c57_resolver_free(r); return NULL; }
    c->resolver[0] = r;
    return c;
fail:
    free(line);
    fclose(f);
    c57_resolver_free(r);
    return NULL;
}

void dns_configuration_free(dns_config_t *config) {
    int i;
    if (!config) return;
    for (i = 0; i < config->n_resolver; i++) c57_resolver_free(config->resolver[i]);
    free(config->resolver);
    for (i = 0; i < config->n_scoped_resolver; i++) c57_resolver_free(config->scoped_resolver[i]);
    free(config->scoped_resolver);
    for (i = 0; i < config->n_service_specific_resolver; i++)
        c57_resolver_free(config->service_specific_resolver[i]);
    free(config->service_specific_resolver);
    free(config);
}

const char *dns_configuration_notify_key(void) {
    return "com.apple.system.SystemConfiguration.dns_configuration";
}

void _dns_configuration_ack(dns_config_t *config, const char *bundle_id) {
    (void)config;
    (void)bundle_id;
}

/* ---- network information (nwi) ----
   Without a configd connection there is no state to hand out; every accessor
   accepts NULL so callers degrade instead of crashing. */
const char *nwi_state_get_notify_key(void) {
    return "com.apple.system.SystemConfiguration.nwi";
}

nwi_state_t nwi_state_copy(void) {
    EDEN_UNIMPL_LOG("libsystem_configuration", nwi_state_copy);
    return NULL;
}

/* Apple dereferences its state structs (network_information.c): a NULL
 * state faults there, so the accessors below fault the same way. */
#define C83_DEREF(p) (*(volatile char *)(p) + 0)

void nwi_state_release(nwi_state_t state) { (void)C83_DEREF(state); }

void _nwi_state_ack(nwi_state_t state, const char *bundle_id) {
    (void)state;
    (void)bundle_id;
}

void _nwi_state_force_refresh(void) { }

uint64_t nwi_state_get_generation(nwi_state_t state) { (void)C83_DEREF(state); return 0; }

uint64_t nwi_ifstate_get_generation(nwi_ifstate_t ifstate) { (void)C83_DEREF(ifstate); return 0; }

nwi_ifstate_t nwi_state_get_first_ifstate(nwi_state_t state, int af) {
    (void)state;
    (void)af;
    return NULL;
}

nwi_ifstate_t nwi_state_get_ifstate(nwi_state_t state, const char *ifname) {
    (void)state;
    (void)ifname;
    return NULL;
}

nwi_ifstate_t nwi_ifstate_get_next(nwi_ifstate_t ifstate, int af) {
    (void)af;
    (void)C83_DEREF(ifstate);
    return NULL;
}

const char *nwi_ifstate_get_ifname(nwi_ifstate_t ifstate) { (void)ifstate; return NULL; }

nwi_ifstate_flags nwi_ifstate_get_flags(nwi_ifstate_t ifstate) { (void)C83_DEREF(ifstate); return 0; }

int nwi_ifstate_compare_rank(nwi_ifstate_t ifstate1, nwi_ifstate_t ifstate2) {
    (void)C83_DEREF(ifstate1);
    (void)ifstate2;
    return 0;
}

uint32_t nwi_state_get_reachability_flags(nwi_state_t state, int af) {
    (void)state;
    (void)af;
    return 0;
}

unsigned int nwi_state_get_interface_names(nwi_state_t state, const char *names[],
                                           unsigned int names_count) {
    (void)names;
    (void)names_count;
    (void)C83_DEREF(state);
    return 0;
}

const struct sockaddr *nwi_ifstate_get_vpn_server(nwi_ifstate_t ifstate) {
    (void)C83_DEREF(ifstate);
    return NULL;
}

uint32_t nwi_ifstate_get_reachability_flags(nwi_ifstate_t ifstate) {
    (void)C83_DEREF(ifstate);
    return 0;
}

const uint8_t *nwi_ifstate_get_signature(nwi_ifstate_t ifstate, int af, int *length) {
    (void)ifstate;
    (void)af;
    *length = 0;
    return NULL;
}

const uint8_t *nwi_ifstate_get_dns_signature(nwi_ifstate_t ifstate, int *length) {
    *length = 0;
    (void)nwi_ifstate_get_flags(ifstate);
    return NULL;
}

const void *_nwi_config_agent_copy_data(const void *agent, uint64_t *length) {
    if (agent == NULL || length == NULL) return NULL;
    EDEN_UNIMPL_LOG("libsystem_configuration", _nwi_config_agent_copy_data);
    return NULL;
}
