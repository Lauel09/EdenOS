/*
 * edenresolv: ravynOS search module answering host lookups from DNS.
 *
 * Apple answers gethostbyname through mDNSResponder (libdns_service IPC);
 * this guest has no mDNSResponder daemon and libdns_service is a stub, so
 * the mdns module always fails and only /etc/hosts remains. This module
 * sits between mdns and file in the default search order and queries the
 * nameservers listed in /etc/resolv.conf over UDP itself. (The in-tree
 * res_query() cannot be used here: it forwards to the same mdns module.)
 * It is an Eden bridge until a real mDNSResponder exists; .local and
 * single-label names are left to mdns.
 *
 * Eden-original code; the si_module interface is Apple's Libinfo SPI
 * (si_module.h, in-tree lookup.subproj headers).
 */

#include <si_module.h>
#include <ils.h>
#include <nameser.h>
#include <arpa/nameser_compat.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <errno.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <stdio.h>
#include <dispatch/dispatch.h>
#include <unistd.h>
#include <poll.h>
#include <time.h>

#define EDEN_MAX_ADDRS  16
#define EDEN_NS_MAX     3
#define EDEN_TIMEOUT_MS 3000

static int
edenresolv_debug(void)
{
    static int dbg = -1;

    if (dbg < 0)
        dbg = getenv("EDENRESOLV_DEBUG") != NULL;
    return dbg;
}

#define EDEN_DBG(...) do { \
    if (edenresolv_debug()) { fprintf(stderr, "edenresolv: " __VA_ARGS__); } \
} while (0)

static int
edenresolv_is_valid(si_mod_t *si, si_item_t *item)
{
    si_mod_t *src;

    if (si == NULL || item == NULL || si->name == NULL || item->src == NULL)
        return 0;
    src = (si_mod_t *)item->src;
    if (src->name == NULL)
        return 0;
    return string_equal(si->name, src->name);
}

static int
edenresolv_skip_name(const char *name)
{
    size_t len;

    if (name == NULL || strchr(name, '.') == NULL)
        return 1;
    len = strlen(name);
    if (len > 6 && strcasecmp(name + len - 6, ".local") == 0)
        return 1;
    return 0;
}

static int
edenresolv_read_nameservers(struct in_addr *ns, int max)
{
    FILE *f = fopen("/etc/resolv.conf", "r");
    char line[256];
    int count = 0;

    if (f == NULL)
        return 0;
    while (count < max && fgets(line, sizeof(line), f) != NULL) {
        char *p = line;
        while (*p == ' ' || *p == '\t')
            p++;
        if (strncmp(p, "nameserver", 10) != 0)
            continue;
        p += 10;
        while (*p == ' ' || *p == '\t')
            p++;
        {
            char *e = p + strlen(p);

            while (e > p && (e[-1] == '\n' || e[-1] == '\r' ||
                             e[-1] == ' ' || e[-1] == '\t'))
                *--e = '\0';
        }
        if (inet_pton(AF_INET, p, &ns[count]) == 1) {
            EDEN_DBG("ns[%d]=%s\n", count, inet_ntoa(ns[count]));
            count++;
        }
    }
    fclose(f);
    EDEN_DBG("nameservers=%d\n", count);
    return count;
}

static size_t
edenresolv_encode_qname(unsigned char *q, const char *name, size_t cap)
{
    const char *p = name;
    size_t used = 0;

    while (*p) {
        const char *dot = strchr(p, '.');
        size_t l = dot ? (size_t)(dot - p) : strlen(p);
        if (l == 0 || l > 63 || used + l + 2 > cap)
            return 0;
        *q++ = (unsigned char)l;
        memcpy(q, p, l);
        q += l;
        used += l + 1;
        if (!dot)
            break;
        p = dot + 1;
    }
    *q++ = 0;
    used++;
    return used;
}

static int
edenresolv_dns_query(const char *name, int type, unsigned char *answer,
    int anslen)
{
    struct in_addr ns[EDEN_NS_MAX];
    int nservers = edenresolv_read_nameservers(ns, EDEN_NS_MAX);
    unsigned char pkt[512];
    unsigned short id;
    size_t plen;
    int i;

    if (nservers == 0 || name == NULL)
        return -1;
    id = (unsigned short)((time(NULL) ^ (unsigned)getpid()) & 0xffff);
    pkt[0] = (unsigned char)(id >> 8);
    pkt[1] = (unsigned char)id;
    pkt[2] = 0x01;
    pkt[3] = 0x00;
    pkt[4] = 0;
    pkt[5] = 1;
    pkt[6] = pkt[7] = pkt[8] = pkt[9] = 0;
    plen = 12 + edenresolv_encode_qname(pkt + 12, name, sizeof(pkt) - 16);
    if (plen == 12)
        return -1;
    pkt[plen++] = (unsigned char)(type >> 8);
    pkt[plen++] = (unsigned char)type;
    pkt[plen++] = 0;
    pkt[plen++] = 1;

    for (i = 0; i < nservers; i++) {
        struct sockaddr_in dst;
        int s = socket(AF_INET, SOCK_DGRAM, 0);
        struct pollfd pfd;
        time_t end;

        if (s < 0)
            continue;
        memset(&dst, 0, sizeof(dst));
        dst.sin_family = AF_INET;
        dst.sin_port = htons(53);
        dst.sin_addr = ns[i];
        EDEN_DBG("query %s type=%d via %s\n", name, type, inet_ntoa(ns[i]));
        if (connect(s, (struct sockaddr *)&dst, sizeof(dst)) != 0 ||
            send(s, pkt, plen, 0) < 0) {
            EDEN_DBG("send failed errno=%d\n", errno);
            close(s);
            continue;
        }
        pfd.fd = s;
        pfd.events = POLLIN;
        end = time(NULL) + EDEN_TIMEOUT_MS / 1000;
        for (;;) {
            ssize_t n;
            int wait_ms;

            if (time(NULL) > end)
                break;
            wait_ms = (int)((end - time(NULL)) * 1000);
            if (wait_ms <= 0)
                wait_ms = 100;
            if (poll(&pfd, 1, wait_ms) <= 0)
                break;
            n = recv(s, answer, (size_t)anslen, 0);
            EDEN_DBG("reply n=%d rcode=%d an=%d idok=%d\n", (int)n,
                     n >= 4 ? (answer[3] & 0xf) : -1,
                     n >= 8 ? ((answer[6] << 8) | answer[7]) : -1,
                     n >= 2 ? (answer[0] == pkt[0] && answer[1] == pkt[1]) : -1);
            if (n < 12)
                continue;
            if (answer[0] != pkt[0] || answer[1] != pkt[1])
                continue;
            close(s);
            return (int)n;
        }
        close(s);
    }
    return -1;
}

static const unsigned char *
edenresolv_skip_question(const unsigned char *msg, size_t len, unsigned qd)
{
    const unsigned char *p = msg + 12;
    unsigned i;

    for (i = 0; i < qd; i++) {
        while (p < msg + len && *p) {
            if ((*p & 0xc0) == 0xc0) {
                p += 2;
                goto skip;
            }
            p += 1 + *p;
        }
        p++;
    skip:
        p += 4;
        if (p > msg + len)
            return NULL;
    }
    return p;
}

static si_item_t *
edenresolv_host_entry(si_mod_t *si, const char *name, int af)
{
    unsigned char answer[2048];
    char *storage = NULL;
    char *addr_list[EDEN_MAX_ADDRS + 1];
    char *null_alias = NULL;
    char **aliases = &null_alias;
    const unsigned char *p;
    int want_type = (af == AF_INET6) ? ns_t_aaaa : ns_t_a;
    int naddrs = 0, n, ancount, i;
    si_item_t *item = NULL;

    if (edenresolv_skip_name(name))
        return NULL;
    n = edenresolv_dns_query(name, want_type, answer, sizeof(answer));
    EDEN_DBG("host_entry %s type=%d n=%d\n", name, want_type, n);
    if (n < 12)
        return NULL;
    storage = (char *)calloc(EDEN_MAX_ADDRS, (af == AF_INET6) ? 16 : 4);
    if (storage == NULL)
        return NULL;
    ancount = (answer[6] << 8) | answer[7];
    p = edenresolv_skip_question(answer, (size_t)n, (answer[4] << 8) | answer[5]);
    if (p != NULL) {
        for (i = 0; i < ancount && p < answer + n; i++) {
            unsigned type, rdlen;

            if ((*p & 0xc0) == 0xc0)
                p += 2;
            else {
                while (p < answer + n && *p)
                    p += 1 + *p;
                p++;
            }
            if (p + 10 > answer + n)
                break;
            type = (p[0] << 8) | p[1];
            rdlen = (p[8] << 8) | p[9];
            p += 10;
            if (type == (unsigned)want_type && naddrs < EDEN_MAX_ADDRS &&
                ((af == AF_INET6 && rdlen == 16) ||
                 (af != AF_INET6 && rdlen == 4)) &&
                p + rdlen <= answer + n) {
                addr_list[naddrs] = storage +
                    naddrs * ((af == AF_INET6) ? 16 : 4);
                memcpy(addr_list[naddrs], p, rdlen);
                naddrs++;
            }
            p += rdlen;
        }
    }
    if (naddrs > 0) {
        addr_list[naddrs] = NULL;
        if (af == AF_INET6) {
            item = (si_item_t *)LI_ils_create((char *)"L4488s*44c",
                (unsigned long)si, CATEGORY_HOST_IPV6, 1, 0, 0,
                name, aliases, AF_INET6, 16, addr_list);
        } else {
            item = (si_item_t *)LI_ils_create((char *)"L4488s*44a",
                (unsigned long)si, CATEGORY_HOST_IPV4, 1, 0, 0,
                name, aliases, AF_INET, 4, addr_list);
        }
    }
    free(storage);
    return item;
}

static si_item_t *
edenresolv_host_byname(si_mod_t *si, const char *name, int af,
    const char *ignored, uint32_t *err)
{
    si_item_t *item;

    (void)ignored;
    if (err != NULL)
        *err = SI_STATUS_NO_ERROR;
    if (name == NULL) {
        if (err != NULL)
            *err = SI_STATUS_H_ERRNO_NO_RECOVERY;
        return NULL;
    }
    item = edenresolv_host_entry(si, name, af);
    if (item == NULL && err != NULL)
        *err = SI_STATUS_H_ERRNO_HOST_NOT_FOUND;
    return item;
}

static si_item_t *
edenresolv_host_byaddr(si_mod_t *si, const void *addr, int af,
    const char *ignored, uint32_t *err)
{
    unsigned char answer[2048];
    const unsigned char *p;
    char qname[64];
    char pname[256];
    char addrbytes[4];
    char *addr_list[2];
    char *null_alias = NULL;
    si_item_t *item = NULL;
    int n, ancount, i;

    (void)ignored;
    if (err != NULL)
        *err = SI_STATUS_NO_ERROR;
    if (addr == NULL || af != AF_INET) {
        if (err != NULL)
            *err = SI_STATUS_H_ERRNO_NO_RECOVERY;
        return NULL;
    }
    {
        const unsigned char *a = (const unsigned char *)addr;
        snprintf(qname, sizeof(qname), "%u.%u.%u.%u.in-addr.arpa",
            a[3], a[2], a[1], a[0]);
    }
    n = edenresolv_dns_query(qname, ns_t_ptr, answer, sizeof(answer));
    if (n >= 12) {
        ancount = (answer[6] << 8) | answer[7];
        p = edenresolv_skip_question(answer, (size_t)n,
            (answer[4] << 8) | answer[5]);
        if (p != NULL) {
            for (i = 0; i < ancount && p < answer + n; i++) {
                unsigned type, rdlen;

                if ((*p & 0xc0) == 0xc0)
                    p += 2;
                else {
                    while (p < answer + n && *p)
                        p += 1 + *p;
                    p++;
                }
                if (p + 10 > answer + n)
                    break;
                type = (p[0] << 8) | p[1];
                rdlen = (p[8] << 8) | p[9];
                p += 10;
                if (type == ns_t_ptr && p + rdlen <= answer + n) {
                    const unsigned char *r = p;
                    size_t o = 0;

                    while (r < p + rdlen && *r && (*r & 0xc0) != 0xc0) {
                        if (o + 1 + *r >= sizeof(pname))
                            break;
                        if (o)
                            pname[o++] = '.';
                        memcpy(pname + o, r + 1, *r);
                        o += *r;
                        r += 1 + *r;
                    }
                    pname[o] = '\0';
                    if (o > 0) {
                        memcpy(addrbytes, addr, 4);
                        addr_list[0] = addrbytes;
                        addr_list[1] = NULL;
                        item = (si_item_t *)LI_ils_create((char *)"L4488s*44a",
                            (unsigned long)si, CATEGORY_HOST_IPV4, 1, 0, 0,
                            pname, &null_alias, AF_INET, 4, addr_list);
                    }
                    break;
                }
                p += rdlen;
            }
        }
    }
    if (item == NULL && err != NULL)
        *err = SI_STATUS_H_ERRNO_HOST_NOT_FOUND;
    return item;
}

static si_list_t *
edenresolv_addrinfo(si_mod_t *si, const void *node, const void *serv,
    uint32_t family, uint32_t socktype, uint32_t proto, uint32_t flags,
    const char *interface, uint32_t *err)
{
    if (err != NULL)
        *err = SI_STATUS_NO_ERROR;
    return _gai_simple(si, node, serv, family, socktype, proto, flags,
        interface, err);
}

si_mod_t *si_module_static_edenresolv(void);

si_mod_t *
si_module_static_edenresolv(void)
{
    static const struct si_mod_vtable_s vtable =
    {
        .sim_is_valid = &edenresolv_is_valid,
        .sim_host_byname = &edenresolv_host_byname,
        .sim_host_byaddr = &edenresolv_host_byaddr,
        .sim_addrinfo = &edenresolv_addrinfo,
    };

    static si_mod_t si =
    {
        .vers = 1,
        .refcount = 1,
        .flags = SI_MOD_FLAG_STATIC,
        .private = NULL,
        .vtable = &vtable,
    };

    static dispatch_once_t once;

    dispatch_once(&once, ^{
        si.name = strdup("edenresolv");
    });

    return (si_mod_t *)&si;
}
