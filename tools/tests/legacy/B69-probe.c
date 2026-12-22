/* SPDX-License-Identifier: MPL-2.0
 *
 * B69-probe: differential name-resolution probe (CANON Phase 2, guest DNS).
 *
 * Guest: B69-probe guest [--check <host golden>]
 * Host:  B69-probe hostcheck
 *
 * Shared checks (host and guest must agree): localhost via getaddrinfo,
 * numeric addresses, /etc/hosts-before-DNS ordering (broadcasthost timing),
 * /etc/resolv.conf line syntax, dns_configuration_copy structure, and
 * res_init state identity.
 *
 * Guest-only checks (printed as B69-ONLY, host prints SKIP): the en* NIC
 * has an IPv4 address from DHCP, /etc/resolv.conf names a resolver that
 * answers a real query, getaddrinfo/gethostbyname of a real name finish
 * under 2 seconds, dns_configuration_copy reports the same resolver, and
 * mDNSResponder answers both a unicast query and an mDNS query for a
 * record registered on the active interface.
 *
 * Every risky network call runs in a forked child bounded by a deadline, so
 * a wedged resolver can never wedge the probe. One line per check:
 * "B69-CHECK <name> PASS|FAIL|SKIP <detail>" or "B69-ONLY <name> ...";
 * "B69-INFO" lines are environment and excluded from the diff.
 */
#include <arpa/inet.h>
#include <dns_sd.h>
#include <dnsinfo.h>
#include <errno.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <resolv.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define MAXCHK 64
#define NAMELEN 40

static int g_pass, g_fail, g_skip;
static char g_names[MAXCHK][NAMELEN];
static int g_stats[MAXCHK];
static int g_nchk;

static long
now_ms(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}

static void
record(const char *name, int st)
{
    if (g_nchk < MAXCHK) {
        snprintf(g_names[g_nchk], NAMELEN, "%s", name);
        g_stats[g_nchk] = st;
        g_nchk++;
    }
}

static void
check(const char *name, int ok, const char *fmt, ...)
{
    va_list ap;
    char detail[400];

    va_start(ap, fmt);
    vsnprintf(detail, sizeof(detail), fmt, ap);
    va_end(ap);
    printf("B69-CHECK %s %s %s\n", name, ok ? "PASS" : "FAIL", detail);
    fflush(stdout);
    if (ok)
        g_pass++;
    else
        g_fail++;
    record(name, ok ? 1 : 0);
}

static void
skip(const char *name, const char *why)
{
    printf("B69-CHECK %s SKIP %s\n", name, why);
    fflush(stdout);
    g_skip++;
    record(name, 2);
}

static void
only(const char *name, int ok, const char *fmt, ...)
{
    va_list ap;
    char detail[400];

    va_start(ap, fmt);
    vsnprintf(detail, sizeof(detail), fmt, ap);
    va_end(ap);
    printf("B69-ONLY %s %s %s\n", name, ok ? "PASS" : "FAIL", detail);
    fflush(stdout);
    if (ok)
        g_pass++;
    else
        g_fail++;
    record(name, ok ? 1 : 0);
}

static void
info(const char *fmt, ...)
{
    va_list ap;

    printf("B69-INFO ");
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
    fflush(stdout);
}

static int
status_of(const char *name)
{
    int i;

    for (i = 0; i < g_nchk; i++)
        if (strcmp(g_names[i], name) == 0)
            return g_stats[i];
    return -1;
}

/* ---------- bounded execution ---------- */

static int
run_bounded(const char *name, int timeout_ms, void (*fn)(void))
{
    int base = g_fail;
    pid_t p = fork();
    long deadline;

    if (p < 0) {
        only(name, 0, "fork failed errno=%d", errno);
        return -1;
    }
    if (p == 0) {
        fn();
        fflush(stdout);
        _exit(g_fail > base ? 1 : 0);
    }
    deadline = now_ms() + timeout_ms;
    while (now_ms() < deadline) {
        int st;
        pid_t w = waitpid(p, &st, WNOHANG);

        if (w == p) {
            if (WIFEXITED(st) && WEXITSTATUS(st) == 0)
                return 0;
            g_fail++;
            record(name, 0);
            return -1;
        }
        usleep(50000);
    }
    kill(p, SIGKILL);
    waitpid(p, NULL, 0);
    only(name, 0, "timed out after %dms", timeout_ms);
    return -1;
}

/* ---------- getaddrinfo ---------- */

static int
gai_collect(const struct addrinfo *ai, char addrs[][64], int max)
{
    int n = 0;

    for (; ai != NULL && n < max; ai = ai->ai_next) {
        char buf[64];

        if (ai->ai_family == AF_INET &&
            ai->ai_addrlen >= sizeof(struct sockaddr_in)) {
            const struct sockaddr_in *sin = (const void *)ai->ai_addr;
            char a[INET_ADDRSTRLEN];

            inet_ntop(AF_INET, &sin->sin_addr, a, sizeof(a));
            snprintf(buf, sizeof(buf), "4:%s", a);
        } else if (ai->ai_family == AF_INET6 &&
                   ai->ai_addrlen >= sizeof(struct sockaddr_in6)) {
            const struct sockaddr_in6 *sin6 = (const void *)ai->ai_addr;
            char a[INET6_ADDRSTRLEN];

            inet_ntop(AF_INET6, &sin6->sin6_addr, a, sizeof(a));
            snprintf(buf, sizeof(buf), "6:%s", a);
        } else {
            continue;
        }
        snprintf(addrs[n++], 64, "%s", buf);
    }
    return n;
}

static int
gai_timed(const char *host, int family, char addrs[][64], int max, long *ms,
          int *errout)
{
    struct addrinfo hints, *res = NULL;
    long t0 = now_ms();
    int err, n = 0;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = family;
    hints.ai_socktype = SOCK_STREAM;
    err = getaddrinfo(host, NULL, &hints, &res);
    *ms = now_ms() - t0;
    *errout = err;
    if (err == 0)
        n = gai_collect(res, addrs, max);
    if (res != NULL)
        freeaddrinfo(res);
    return n;
}

static void
do_localhost(const char *name, int family, const char *want)
{
    char addrs[8][64];
    long ms = 0;
    int err = 0, n, i, found = 0;

    n = gai_timed("localhost", family, addrs, 8, &ms, &err);
    for (i = 0; i < n; i++)
        if (strcmp(addrs[i] + 2, want) == 0)
            found = 1;
    check(name, err == 0 && found && ms < 1000,
          "err=%d n=%d found=%d fast=%d", err, n, found, ms < 1000);
}

static void
do_numeric(const char *name, const char *addr, int family)
{
    char addrs[8][64];
    long ms = 0;
    int err = 0, n;

    n = gai_timed(addr, family, addrs, 8, &ms, &err);
    check(name, err == 0 && n > 0, "err=%d n=%d fast=%d", err, n,
          ms < 1000);
}

/* /etc/hosts must answer before DNS: broadcasthost is a hosts-only name,
 * so a fast answer proves the file module runs ahead of the mDNS/resolver
 * modules (Apple's documented order). */
static void
do_hosts_order(void)
{
    struct hostent *h;
    long t0 = now_ms();
    long ms;
    int ok = 0;

    h = gethostbyname("broadcasthost");
    ms = now_ms() - t0;
    if (h != NULL && h->h_addr_list[0] != NULL) {
        struct in_addr a;

        memcpy(&a, h->h_addr_list[0], sizeof(a));
        ok = a.s_addr == inet_addr("255.255.255.255");
    }
    check("hosts.order", ok && ms < 1000, "found=%d fast=%d", ok,
          ms < 1000);
}

/* ---------- /etc/resolv.conf ---------- */

static int
resolv_nameservers(char ns[][64], int max)
{
    FILE *f = fopen("/etc/resolv.conf", "r");
    char line[256];
    int n = 0;

    if (f == NULL)
        return 0;
    while (fgets(line, sizeof(line), f) != NULL && n < max) {
        char *p = line, *v;

        while (*p == ' ' || *p == '\t')
            p++;
        if (*p == '#' || *p == ';' || *p == '\n' || *p == '\0')
            continue;
        v = strpbrk(p, " \t");
        if (v == NULL)
            continue;
        *v++ = '\0';
        while (*v == ' ' || *v == '\t')
            v++;
        v[strcspn(v, " \t\r\n")] = '\0';
        if (strcmp(p, "nameserver") == 0 && v[0] != '\0')
            snprintf(ns[n++], 64, "%s", v);
    }
    fclose(f);
    return n;
}

static const char *const resolv_keywords[] = {
    "nameserver", "domain", "search", "options", "sortlist", "timeout",
    "port", "search_order", "if_index",
};

static int
resolv_keyword_known(const char *k)
{
    size_t i;

    for (i = 0; i < sizeof(resolv_keywords) / sizeof(resolv_keywords[0]); i++)
        if (strcmp(k, resolv_keywords[i]) == 0)
            return 1;
    return 0;
}

static void
do_resolv_parse(void)
{
    FILE *f = fopen("/etc/resolv.conf", "r");
    char line[256];
    int bad = 0, nlines = 0, nns = 0;

    if (f != NULL) {
        while (fgets(line, sizeof(line), f) != NULL) {
            char *p = line, *v, key[32];
            size_t kl;

            while (*p == ' ' || *p == '\t')
                p++;
            if (*p == '#' || *p == ';' || *p == '\n' || *p == '\0')
                continue;
            nlines++;
            kl = strcspn(p, " \t\r\n");
            if (kl >= sizeof(key)) {
                bad++;
                continue;
            }
            memcpy(key, p, kl);
            key[kl] = '\0';
            if (!resolv_keyword_known(key)) {
                bad++;
                continue;
            }
            v = p + kl;
            while (*v == ' ' || *v == '\t')
                v++;
            v[strcspn(v, " \t\r\n")] = '\0';
            if (strcmp(key, "nameserver") == 0) {
                struct in_addr a4;
                struct in6_addr a6;

                nns++;
                if (inet_pton(AF_INET, v, &a4) != 1 &&
                    inet_pton(AF_INET6, v, &a6) != 1)
                    bad++;
            }
        }
        fclose(f);
    }
    check("resolv.parse", bad == 0, "lines=%d nameservers=%d bad=%d",
          nlines, nns, bad);
}

/* ---------- dns_configuration_copy ---------- */

static int
dnsinfo_struct_ok(dns_config_t *c)
{
    int i, j;

    if (c == NULL)
        return 0;
    if (c->version != DNSINFO_VERSION)
        return 0;
    if (c->n_resolver < 0 || (c->n_resolver > 0 && c->resolver == NULL))
        return 0;
    for (i = 0; i < c->n_resolver; i++) {
        dns_resolver_t *r = c->resolver[i];

        if (r == NULL || r->n_nameserver < 0)
            return 0;
        for (j = 0; j < r->n_nameserver; j++) {
            const struct sockaddr *sa = r->nameserver[j];

            if (sa == NULL)
                return 0;
            if (sa->sa_family == AF_INET) {
                const struct sockaddr_in *sin = (const void *)sa;

                if (sin->sin_len != sizeof(*sin) ||
                    (sin->sin_port != 0 && sin->sin_port != htons(53)))
                    return 0;
            } else if (sa->sa_family == AF_INET6) {
                const struct sockaddr_in6 *sin6 = (const void *)sa;

                if (sin6->sin6_len != sizeof(*sin6) ||
                    (sin6->sin6_port != 0 && sin6->sin6_port != htons(53)))
                    return 0;
            } else {
                return 0;
            }
        }
        for (j = 0; j < r->n_search; j++)
            if (r->search[j] == NULL)
                return 0;
    }
    if (c->n_scoped_resolver > 0 && c->scoped_resolver == NULL)
        return 0;
    if (c->n_service_specific_resolver > 0 &&
        c->service_specific_resolver == NULL)
        return 0;
    return 1;
}

static void
do_dnsinfo(void)
{
    dns_config_t *c = dns_configuration_copy();
    const char *key = dns_configuration_notify_key();

    check("dnsinfo.struct", dnsinfo_struct_ok(c), "copy=%s",
          c != NULL ? "non-NULL" : "NULL");
    check("dnsinfo.notify", key != NULL && key[0] != '\0',
          "key=%s", key != NULL ? key : "-");
    if (c != NULL)
        dns_configuration_free(c);
    check("dnsinfo.free", 1, "freed");
}

static void
do_res_init(void)
{
    int rc = res_init();

    check("res.init", rc == 0 && __res_state() == &_res,
          "rc=%d identity=%d options=0x%lx retrans=%d retry=%d ndots=%d",
          rc, __res_state() == &_res, (unsigned long)_res.options,
          _res.retrans, _res.retry, _res.ndots);
}

/* ---------- guest-only: interface and live resolvers ---------- */

static int
iface_ipv4(char *name, size_t n)
{
    struct ifaddrs *ifa, *p;
    int found = 0;

    name[0] = '\0';
    if (getifaddrs(&ifa) != 0)
        return 0;
    for (p = ifa; p != NULL; p = p->ifa_next) {
        struct sockaddr_in *sin;

        if (p->ifa_addr == NULL || p->ifa_addr->sa_family != AF_INET)
            continue;
        if (p->ifa_name == NULL || strncmp(p->ifa_name, "en", 2) != 0)
            continue;
        sin = (struct sockaddr_in *)p->ifa_addr;
        if (sin->sin_addr.s_addr == htonl(INADDR_LOOPBACK))
            continue;
        snprintf(name, n, "%s", p->ifa_name);
        found = 1;
        break;
    }
    freeifaddrs(ifa);
    return found;
}

static void
do_iface(void)
{
    char name[IFNAMSIZ] = "-";
    long deadline = now_ms() + 30000;
    int ok = iface_ipv4(name, sizeof(name));

    while (!ok && now_ms() < deadline) {
        usleep(500000);
        ok = iface_ipv4(name, sizeof(name));
    }
    only("iface.en0", ok, "iface=%s waited_ms=%ld", name,
         now_ms() - (deadline - 30000));
}

static size_t
build_query(unsigned char *pkt, const char *name, unsigned short type)
{
    unsigned char *p = pkt;
    size_t len;

    memset(pkt, 0, 12);
    pkt[0] = (unsigned char)(getpid() >> 8);
    pkt[1] = (unsigned char)getpid();
    pkt[5] = 1;
    p += 12;
    for (;;) {
        const char *dot = strchr(name, '.');
        len = dot != NULL ? (size_t)(dot - name) : strlen(name);
        if (len == 0)
            break;
        *p++ = (unsigned char)len;
        memcpy(p, name, len);
        p += len;
        if (dot == NULL)
            break;
        name = dot + 1;
    }
    *p++ = 0;
    *p++ = (unsigned char)(type >> 8);
    *p++ = (unsigned char)(type & 0xff);
    *p++ = 0;
    *p++ = 1;
    return (size_t)(p - pkt);
}

/* Returns 1 when the server answered the A query with at least one record,
 * 0 on a negative answer, -1 when nothing came back in time. */
static int
udp_dns_query(const char *server, const char *name, long timeout_ms,
              long *ms_out, int *rcode_out)
{
    unsigned char pkt[128], answer[512];
    struct sockaddr_in dst;
    struct pollfd pfd;
    size_t plen;
    long t0 = now_ms();
    int s, ret = -1;

    *ms_out = 0;
    if (rcode_out != NULL)
        *rcode_out = -1;
    s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0)
        return -1;
    memset(&dst, 0, sizeof(dst));
    dst.sin_family = AF_INET;
    dst.sin_port = htons(53);
    if (inet_pton(AF_INET, server, &dst.sin_addr) != 1) {
        close(s);
        return -1;
    }
    if (connect(s, (struct sockaddr *)&dst, sizeof(dst)) != 0) {
        close(s);
        return -1;
    }
    plen = build_query(pkt, name, 1);
    if (send(s, pkt, plen, 0) < 0) {
        close(s);
        return -1;
    }
    pfd.fd = s;
    pfd.events = POLLIN;
    for (;;) {
        long left = timeout_ms - (now_ms() - t0);
        ssize_t n;

        if (left <= 0)
            break;
        pfd.revents = 0;
        if (poll(&pfd, 1, (int)left) <= 0)
            continue;
        n = recv(s, answer, sizeof(answer), 0);
        if (n >= 12 && answer[0] == pkt[0] && answer[1] == pkt[1] &&
            (answer[2] & 0x80) != 0) {
            int an = (answer[6] << 8) | answer[7];
            int rcode = answer[3] & 0x0f;

            ret = an > 0 ? 1 : 0;
            if (rcode_out != NULL)
                *rcode_out = rcode;
            break;
        }
    }
    *ms_out = now_ms() - t0;
    close(s);
    return ret;
}

static void
do_resolv_answer(void)
{
    char ns[8][64];
    int n = resolv_nameservers(ns, 8), i, ok = 0;
    long best_ms = 0;
    int best_rc = -1;
    char best[64] = "-";

    for (i = 0; i < n; i++) {
        long ms = 0;
        int rc = -1;
        int r = udp_dns_query(ns[i], "example.com", 2000, &ms, &rc);

        info("resolv.query server=%s rc=%d ms=%ld rcode=%d", ns[i], r, ms, rc);
        if (r > 0) {
            ok = 1;
            best_ms = ms;
            best_rc = rc;
            snprintf(best, sizeof(best), "%s", ns[i]);
            break;
        }
    }
    only("resolv.answers", ok && best_ms < 2000,
         "server=%s ms=%ld rcode=%d nameservers=%d", best, best_ms, best_rc, n);
}

static void
do_gai_dns(void)
{
    char addrs[8][64];
    long ms = 0;
    int err = 0, n = gai_timed("example.com", AF_INET, addrs, 8, &ms, &err);

    info("gai.dns.ms=%ld", ms);
    only("gai.dns", err == 0 && n > 0 && ms < 2000,
         "err=%d n=%d ms=%ld", err, n, ms);
}

static void
do_ghbn_dns(void)
{
    struct hostent *h;
    long t0 = now_ms();
    long ms;
    int n = 0;

    h = gethostbyname("example.com");
    ms = now_ms() - t0;
    if (h != NULL)
        while (h->h_addr_list[n] != NULL)
            n++;
    only("ghbn.dns", h != NULL && n > 0 && ms < 2000,
         "found=%d n=%d ms=%ld herr=%d", h != NULL, n, ms, h_errno);
}

static void
do_dnsinfo_dhcp(void)
{
    char ns[8][64];
    int n = resolv_nameservers(ns, 8);
    dns_config_t *c = dns_configuration_copy();
    int match = 0, i, j;

    if (c != NULL && n > 0) {
        for (i = 0; i < c->n_resolver && !match; i++) {
            dns_resolver_t *r = c->resolver[i];

            if (r == NULL)
                continue;
            for (j = 0; j < r->n_nameserver && !match; j++) {
                char buf[64];
                const struct sockaddr_in *sin = (const void *)r->nameserver[j];

                if (sin->sin_family != AF_INET)
                    continue;
                inet_ntop(AF_INET, &sin->sin_addr, buf, sizeof(buf));
                if (strcmp(buf, ns[0]) == 0)
                    match = 1;
            }
        }
    }
    if (c != NULL)
        dns_configuration_free(c);
    only("dnsinfo.dhcp", match, "resolv=%s match=%d", n > 0 ? ns[0] : "-",
         match);
}

/* ---------- guest-only: mDNSResponder ---------- */

static DNSServiceRef g_ref;
static int g_done, g_err, g_an;

static void
regrec_cb(DNSServiceRef ref, DNSRecordRef rec, DNSServiceFlags flags,
          DNSServiceErrorType err, void *ctx)
{
    (void)ref; (void)rec; (void)flags; (void)ctx;
    g_err = err;
    g_done = 1;
}

static void
q_cb(DNSServiceRef ref, DNSServiceFlags flags, uint32_t ifindex,
     DNSServiceErrorType err, const char *name, uint16_t rrtype,
     uint16_t rrclass, uint16_t rdlen, const void *rdata, uint32_t ttl,
     void *ctx)
{
    (void)ref; (void)flags; (void)ifindex; (void)name; (void)rrtype;
    (void)rrclass; (void)rdlen; (void)rdata; (void)ttl; (void)ctx;
    g_err = err;
    if (err == kDNSServiceErr_NoError)
        g_an++;
    g_done = 1;
}

static int
process(DNSServiceRef ref, long deadline)
{
    while (!g_done && now_ms() < deadline) {
        fd_set set;
        struct timeval tv;
        long left = deadline - now_ms();
        int fd = DNSServiceRefSockFD(ref);
        int n;

        if (fd < 0 || left <= 0)
            break;
        tv.tv_sec = left / 1000;
        tv.tv_usec = (left % 1000) * 1000;
        FD_ZERO(&set);
        FD_SET(fd, &set);
        n = select(fd + 1, &set, NULL, NULL, &tv);
        if (n <= 0)
            return 0;
        if (DNSServiceProcessResult(ref) != kDNSServiceErr_NoError)
            return -1;
    }
    return g_done;
}

static void
do_daemon_socket(void)
{
    only("daemon.socket", access("/var/run/mDNSResponder", F_OK) == 0,
         "/var/run/mDNSResponder");
}

static void
do_daemon_unicast(void)
{
    long t0 = now_ms();
    int ok = 0, an = 0;

    g_done = g_err = g_an = 0;
    if (DNSServiceQueryRecord(&g_ref, 0, 0, "example.com.",
                              kDNSServiceType_A, kDNSServiceClass_IN,
                              q_cb, NULL) == kDNSServiceErr_NoError) {
        process(g_ref, now_ms() + 2500);
        DNSServiceRefDeallocate(g_ref);
        g_ref = NULL;
        an = g_an;
        ok = an > 0 && g_err == kDNSServiceErr_NoError;
    }
    only("daemon.unicast", ok, "answers=%d err=%d ms=%ld", an, g_err,
         now_ms() - t0);
}

static void
do_daemon_local(void)
{
    DNSServiceRef conn = NULL;
    DNSRecordRef rec = NULL;
    char host[80];
    unsigned char rdata[4] = { 203, 0, 113, 9 };
    int reg_err = -1, ok = 0, an = 0;
    long t0 = now_ms();

    snprintf(host, sizeof(host), "B69host-%ld.local.", (long)getpid());
    g_done = 0;
    if (DNSServiceCreateConnection(&conn) == kDNSServiceErr_NoError &&
        DNSServiceRegisterRecord(conn, &rec, kDNSServiceFlagsUnique, 0,
                                 host, kDNSServiceType_A,
                                 kDNSServiceClass_IN, 4, rdata, 120,
                                 regrec_cb, NULL) == kDNSServiceErr_NoError) {
        process(conn, now_ms() + 2500);
        reg_err = g_err;
    }
    if (reg_err == kDNSServiceErr_NoError) {
        g_done = g_err = g_an = 0;
        if (DNSServiceQueryRecord(&g_ref, 0, 0, host, kDNSServiceType_A,
                                  kDNSServiceClass_IN, q_cb,
                                  NULL) == kDNSServiceErr_NoError) {
            process(g_ref, now_ms() + 2500);
            DNSServiceRefDeallocate(g_ref);
            g_ref = NULL;
            an = g_an;
            ok = an > 0;
        }
    }
    if (conn != NULL) {
        DNSServiceRefDeallocate(conn);
        conn = NULL;
    }
    only("daemon.local", ok, "host=%s reg_err=%d answers=%d ms=%ld", host,
         reg_err, an, now_ms() - t0);
}

static void
do_diag(void)
{
    struct ifaddrs *ifa, *p;
    char ns[8][64];
    int n, i;
    FILE *f;

    if (getifaddrs(&ifa) == 0) {
        for (p = ifa; p != NULL; p = p->ifa_next) {
            char addr[64] = "-";

            if (p->ifa_addr == NULL)
                continue;
            if (p->ifa_addr->sa_family == AF_INET)
                inet_ntop(AF_INET,
                          &((struct sockaddr_in *)p->ifa_addr)->sin_addr,
                          addr, sizeof(addr));
            else if (p->ifa_addr->sa_family == AF_INET6)
                inet_ntop(AF_INET6,
                          &((struct sockaddr_in6 *)p->ifa_addr)->sin6_addr,
                          addr, sizeof(addr));
            info("iface name=%s family=%d flags=0x%x addr=%s",
                 p->ifa_name != NULL ? p->ifa_name : "-",
                 p->ifa_addr->sa_family, p->ifa_flags, addr);
        }
        freeifaddrs(ifa);
    }
    n = resolv_nameservers(ns, 8);
    for (i = 0; i < n; i++)
        info("resolv.ns[%d]=%s", i, ns[i]);
    f = fopen("/etc/resolv.conf", "r");
    if (f != NULL) {
        char line[256];

        while (fgets(line, sizeof(line), f) != NULL) {
            line[strcspn(line, "\r\n")] = '\0';
            info("resolv.line=%s", line);
        }
        fclose(f);
    }
    f = fopen("/var/log/mDNSResponder.log", "r");
    if (f != NULL) {
        static char ring[8][200];
        char line[200];
        int cnt = 0, j;

        while (fgets(line, sizeof(line), f) != NULL) {
            snprintf(ring[cnt % 8], sizeof(ring[0]), "%s", line);
            cnt++;
        }
        fclose(f);
        for (j = 0; j < 8 && j < cnt; j++) {
            const char *l = ring[(cnt + j) % 8];

            info("mdns.log %s", l);
        }
    }
}

/* ---------- main ---------- */

int
main(int argc, char **argv)
{
    int host = argc > 1 && strcmp(argv[1], "hostcheck") == 0;
    const char *golden = NULL;
    int i;

    for (i = 1; i + 1 < argc; i++)
        if (strcmp(argv[i], "--check") == 0)
            golden = argv[i + 1];

    do_localhost("localhost.v4", AF_INET, "127.0.0.1");
    do_localhost("localhost.v6", AF_INET6, "::1");
    do_numeric("numeric.v4", "127.0.0.1", AF_INET);
    do_numeric("numeric.v6", "::1", AF_INET6);
    do_hosts_order();
    do_resolv_parse();
    do_dnsinfo();
    do_res_init();

    if (host) {
        skip("iface.en0", "hostcheck has no guest NIC");
        skip("resolv.answers", "hostcheck follows configd, not /etc/resolv.conf");
        skip("gai.dns", "hostcheck does not use the guest resolver");
        skip("ghbn.dns", "hostcheck does not use the guest resolver");
        skip("dnsinfo.dhcp", "hostcheck follows configd, not /etc/resolv.conf");
        skip("daemon.socket", "hostcheck does not inspect the host daemon");
        skip("daemon.unicast", "hostcheck does not query the host daemon");
        skip("daemon.local", "hostcheck does not register mDNS records");
    } else {
        run_bounded("iface.en0", 40000, do_iface);
        run_bounded("resolv.answers", 8000, do_resolv_answer);
        run_bounded("gai.dns", 5000, do_gai_dns);
        run_bounded("ghbn.dns", 5000, do_ghbn_dns);
        run_bounded("dnsinfo.dhcp", 3000, do_dnsinfo_dhcp);
        run_bounded("daemon.socket", 3000, do_daemon_socket);
        run_bounded("daemon.unicast", 6000, do_daemon_unicast);
        run_bounded("daemon.local", 10000, do_daemon_local);
    }

    if (!host)
        do_diag();

    printf("B69-SUMMARY pass=%d fail=%d skip=%d\n", g_pass, g_fail, g_skip);

    if (golden != NULL) {
        FILE *f = fopen(golden, "r");
        char line[512];
        int diffs = 0, compared = 0;

        if (f == NULL) {
            printf("B69-DIFF golden unreadable %s\n", golden);
            diffs++;
        } else {
            while (fgets(line, sizeof(line), f) != NULL) {
                char name[NAMELEN], status[16];
                int st;

                if (sscanf(line, "B69-CHECK %39s %15s", name, status) != 2)
                    continue;
                if (strcmp(status, "PASS") != 0)
                    continue;
                st = status_of(name);
                compared++;
                if (st != 1) {
                    printf("B69-DIFF %s host=PASS guest=%s\n", name,
                           st == 1 ? "PASS" : st == 0 ? "FAIL" :
                           st == 2 ? "SKIP" : "MISSING");
                    diffs++;
                }
            }
            fclose(f);
        }
        printf("B69-GOLDEN %s compared=%d diffs=%d\n",
               diffs == 0 ? "PASS" : "FAIL", compared, diffs);
        if (diffs != 0)
            g_fail++;
    }

    printf("B69-DIAG done\n");
    printf("B69-GATE %s\n", g_fail == 0 ? "PASS" : "FAIL");
    return g_fail ? 1 : 0;
}
