/* SPDX-License-Identifier: MPL-2.0
   C57 libsystem_configuration differential probe: notify keys and the
   structural contract of dns_configuration_copy/free. Values that depend on
   the machine's network setup are reduced to invariants so the macOS host and
   the guest print the same lines. An optional argv[1] dylib is used instead of
   the process image (local host differential). */
#include <dlfcn.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>

#include "dnsinfo.h"
#include "network_information.h"

static void *H;

static void *sym(const char *n) {
    void *p = dlsym(H, n);
    if (!p) printf("MISSING %s\n", n);
    return p;
}

int main(int argc, char **argv) {
    if (argc > 1) {
        H = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
        if (!H) { printf("DLOPEN-FAIL %s\n", dlerror()); return 2; }
    } else {
        /* The dylib is re-exported by libSystem but dyld only loads it once a
           symbol binds, so dlsym(RTLD_DEFAULT) alone misses it. */
        H = dlopen("/usr/lib/system/libsystem_configuration.dylib", RTLD_NOW | RTLD_LOCAL);
        if (!H) H = RTLD_DEFAULT;
    }
    const char *(*dns_key)(void) = (const char *(*)(void))sym("dns_configuration_notify_key");
    const char *(*nwi_key)(void) = (const char *(*)(void))sym("nwi_state_get_notify_key");
    dns_config_t *(*dns_copy)(void) = (dns_config_t *(*)(void))sym("dns_configuration_copy");
    void (*dns_free)(dns_config_t *) = (void (*)(dns_config_t *))sym("dns_configuration_free");
    if (!dns_key || !nwi_key || !dns_copy || !dns_free) return 1;

    printf("C57-CONFIG mode=%s\n", H == RTLD_DEFAULT ? "process" : "lib");
    printf("dns.notify_key=%s\n", dns_key());
    printf("nwi.notify_key=%s\n", nwi_key());

    dns_config_t *c = dns_copy();
    int sane = 1, null_ok = c == NULL;
    if (c) {
        if (c->n_resolver < 0) sane = 0;
        if (c->n_resolver > 0 && c->resolver == NULL) sane = 0;
        for (int i = 0; i < c->n_resolver; i++) {
            dns_resolver_t *r = c->resolver[i];
            if (!r) { sane = 0; continue; }
            if (r->n_nameserver < 0 || r->n_search < 0 || r->n_sortaddr < 0) sane = 0;
            if (r->n_nameserver > 0 && r->nameserver == NULL) sane = 0;
            for (int j = 0; j < r->n_nameserver; j++) {
                struct sockaddr *sa = r->nameserver[j];
                if (!sa) { sane = 0; continue; }
                if (sa->sa_family != AF_INET && sa->sa_family != AF_INET6) sane = 0;
            }
            for (int j = 0; j < r->n_search; j++)
                if (!r->search[j]) sane = 0;
            if (!r->options) sane = 0;
        }
        dns_free(c);
    }
    printf("dns.copy.contract_ok=%d\n", sane && (null_ok || c != NULL));
    printf("C57-CONFIG done\n");
    return 0;
}
