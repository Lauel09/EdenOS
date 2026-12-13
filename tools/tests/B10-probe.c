/*
 * B10-probe: differential DNS-SD / getaddrinfo probe for the mDNSResponder
 * gate (CANON Phase 2). Read-only and bounded.
 *
 * Guest: B10-probe guest
 * Host:  B10-probe hostcheck
 *
 * Each step prints "B10-CHECK <name> PASS|FAIL|SKIP <detail>"; the process
 * exits nonzero if any check failed. Diagnostics (resolv.conf nameservers,
 * daemon log tail on failure) are printed as B10-RESOLV / B10-LOG lines.
 */
#include <arpa/inet.h>
#include <dns_sd.h>
#include <errno.h>
#include <net/if_dl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

static int g_fail;
static int g_done;
static int g_ok;
static int g_err;
static int g_family;
static int g_rdlen;
static long g_deadline_ms;
static long g_t0;
static const char *g_qname = "";

static long now_ms(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}

static void check(const char *name, int ok, const char *detail)
{
    printf("B10-CHECK %s %s %s\n", name, ok ? "PASS" : "FAIL", detail);
    fflush(stdout);
    if (!ok)
        g_fail++;
}

static void skip(const char *name, const char *why)
{
    printf("B10-CHECK %s SKIP %s\n", name, why);
    fflush(stdout);
}

static void addr_cb(DNSServiceRef ref, DNSServiceFlags flags, uint32_t ifindex,
                    DNSServiceErrorType err, const char *hostname,
                    const struct sockaddr *address, uint32_t ttl, void *ctx)
{
    (void)ref; (void)ifindex; (void)hostname; (void)ttl; (void)ctx;
    g_err = err;
    printf("B10-CB %s flags=0x%x err=%d af=%d\n", g_qname, flags, err,
           address != NULL ? address->sa_family : 0);
    fflush(stdout);
    if (err == kDNSServiceErr_NoError && address != NULL) {
        g_family = address->sa_family;
        if (address->sa_family == AF_INET)
            g_ok = 1;
    }
    g_done = 1;
}

static void query_cb(DNSServiceRef ref, DNSServiceFlags flags, uint32_t ifindex,
                     DNSServiceErrorType err, const char *fullname,
                     uint16_t rrtype, uint16_t rrclass, uint16_t rdlen,
                     const void *rdata, uint32_t ttl, void *ctx)
{
    (void)ref; (void)flags; (void)ifindex; (void)fullname; (void)rrtype;
    (void)rrclass; (void)ttl; (void)ctx;
    g_err = err;
    if (err == kDNSServiceErr_NoError && rdata != NULL) {
        g_rdlen = rdlen;
        if (rdlen == 4)
            g_ok = 1;
    }
    g_done = 1;
}

static void print_log_matches(void);
static long g_log_off;

static void dump_daemon_state(void)
{
    FILE *f = fopen("/var/run/mDNSResponder.pid", "r");
    long pid = 0;
    struct stat st;

    if (f == NULL)
        return;
    if (fscanf(f, "%ld", &pid) != 1)
        pid = 0;
    fclose(f);
    if (pid <= 1)
        return;
    g_log_off = stat("/var/log/mDNSResponder.log", &st) == 0 ? st.st_size : 0;
    if (kill((pid_t)pid, SIGUSR1) != 0)
        return;
    usleep(400000);
    print_log_matches();
}

static int process(DNSServiceRef ref)
{
    while (!g_done) {
        fd_set set;
        struct timeval tv;
        long left = g_deadline_ms - now_ms();
        int fd = DNSServiceRefSockFD(ref);
        int n;

        if (left <= 0 || fd < 0)
            break;
        tv.tv_sec = left / 1000;
        tv.tv_usec = (left % 1000) * 1000;
        FD_ZERO(&set);
        FD_SET(fd, &set);
        n = select(fd + 1, &set, NULL, NULL, &tv);
        if (n <= 0)
            break;
        if (DNSServiceProcessResult(ref) != kDNSServiceErr_NoError)
            break;
    }
    if (!g_ok)
        dump_daemon_state();
    return g_ok;
}

static void do_addr(const char *checkname, const char *name)
{
    DNSServiceRef ref = NULL;
    DNSServiceErrorType err;
    char detail[160];
    long t1, t2;
    int ok = 0;

    g_done = g_ok = g_err = g_family = 0;
    g_qname = name;
    g_t0 = now_ms();
    err = DNSServiceGetAddrInfo(&ref, kDNSServiceFlagsTimeout, 0,
                                kDNSServiceProtocol_IPv4, name, addr_cb, NULL);
    t1 = now_ms();
    if (err == kDNSServiceErr_NoError) {
        dump_daemon_state();
        g_deadline_ms = now_ms() + 700;
        ok = process(ref);
        t2 = now_ms();
        DNSServiceRefDeallocate(ref);
    } else {
        g_err = err;
        t2 = now_ms();
    }
    snprintf(detail, sizeof(detail),
             "%s af=%d err=%d setup_ms=%ld wait_ms=%ld", name, g_family,
             g_err, t1 - g_t0, t2 - t1);
    check(checkname, ok, detail);
}

static void do_query(const char *name)
{
    DNSServiceRef ref = NULL;
    DNSServiceErrorType err;
    char detail[160];
    long t1, t2;
    int ok = 0;

    g_done = g_ok = g_err = g_rdlen = 0;
    g_deadline_ms = now_ms() + 700;
    g_t0 = now_ms();
    err = DNSServiceQueryRecord(&ref, kDNSServiceFlagsTimeout, 0, name,
                                kDNSServiceType_A, kDNSServiceClass_IN,
                                query_cb, NULL);
    t1 = now_ms();
    if (err == kDNSServiceErr_NoError) {
        ok = process(ref);
        t2 = now_ms();
        DNSServiceRefDeallocate(ref);
    } else {
        g_err = err;
        t2 = now_ms();
    }
    snprintf(detail, sizeof(detail),
             "%s rdlen=%d err=%d setup_ms=%ld wait_ms=%ld", name, g_rdlen,
             g_err, t1 - g_t0, t2 - t1);
    check("dnssd-query", ok, detail);
}

static void do_gai(const char *name)
{
    struct addrinfo hints, *res = NULL;
    int err;
    char detail[128];
    long t0 = now_ms();

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    err = getaddrinfo(name, "80", &hints, &res);
    if (res != NULL)
        freeaddrinfo(res);
    snprintf(detail, sizeof(detail), "%s af=AF_INET err=%d ms=%ld", name, err,
             now_ms() - t0);
    check("gai", err == 0, detail);
}

static int udp_probe(struct sockaddr_in *ns, const unsigned char *pkt,
                     size_t qlen, int ttl)
{
    unsigned char answer[512];
    struct pollfd pfd;
    int s, n = -1;

    s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0)
        return -1;
    if (ttl > 0)
        setsockopt(s, IPPROTO_IP, IP_TTL, &ttl, sizeof(ttl));
    if (sendto(s, pkt, qlen, 0, (struct sockaddr *)ns, sizeof(*ns)) ==
        (ssize_t)qlen) {
        pfd.fd = s;
        pfd.events = POLLIN;
        if (poll(&pfd, 1, 500) > 0)
            n = (int)recv(s, answer, sizeof(answer), 0);
    }
    close(s);
    return n;
}

static void do_udp_dns(const char *name, struct sockaddr_in *nsOut,
                       unsigned char *pktOut, size_t *qlenOut)
{
    struct sockaddr_in ns;
    unsigned char pkt[512];
    unsigned char *p;
    unsigned short id = (unsigned short)(now_ms() & 0xffff);
    size_t qlen;
    int n, n255;
    char nsip[32] = "-";
    FILE *f = fopen("/etc/resolv.conf", "r");
    char line[200];

    memset(&ns, 0, sizeof(ns));
    ns.sin_family = AF_INET;
    ns.sin_port = htons(53);
    if (f != NULL) {
        while (fgets(line, sizeof(line), f) != NULL) {
            char ip[64];

            if (sscanf(line, "nameserver %63s", ip) == 1) {
                inet_aton(ip, &ns.sin_addr);
                snprintf(nsip, sizeof(nsip), "%s", ip);
                break;
            }
        }
        fclose(f);
    }
    if (ns.sin_addr.s_addr == 0) {
        printf("B10-UDP no nameserver\n");
        return;
    }
    memset(pkt, 0, sizeof(pkt));
    pkt[0] = id >> 8; pkt[1] = id & 0xff; pkt[2] = 1; pkt[5] = 1;
    p = pkt + 12;
    for (;;) {
        const char *dot = strchr(name, '.');
        size_t len = dot ? (size_t)(dot - name) : strlen(name);

        *p++ = (unsigned char)len;
        memcpy(p, name, len);
        p += len;
        if (!dot)
            break;
        name = dot + 1;
    }
    *p++ = 0; *p++ = 0; *p++ = 1; *p++ = 0; *p++ = 1;
    qlen = (size_t)(p - pkt);
    n = udp_probe(&ns, pkt, qlen, 0);
    n255 = udp_probe(&ns, pkt, qlen, 255);
    printf("B10-UDP ns=%s answer=%s ttl255_answer=%s\n", nsip,
           n >= 12 ? "yes" : "none", n255 >= 12 ? "yes" : "none");
    {
        struct sockaddr_in pub;

        memset(&pub, 0, sizeof(pub));
        pub.sin_family = AF_INET;
        pub.sin_port = htons(53);
        inet_aton("8.8.8.8", &pub.sin_addr);
        n = udp_probe(&pub, pkt, qlen, 0);
        printf("B10-UDP8 ns=8.8.8.8 answer=%s\n", n >= 12 ? "yes" : "none");
    }
    if (nsOut != NULL) {
        *nsOut = ns;
        memcpy(pktOut, pkt, qlen);
        *qlenOut = qlen;
    }
}

struct opt_mode {
    const char *name;
    int ttl, dstaddr, recvif, recvttl;
};

static void do_sockopts(const struct sockaddr_in *ns, const unsigned char *pkt,
                        size_t qlen)
{
    static const struct opt_mode modes[] = {
        { "plain",   0,   0, 0, 0 },
        { "ttl255",  255, 0, 0, 0 },
        { "dstaddr", 0,   1, 0, 0 },
        { "recvif",  0,   0, 1, 0 },
        { "daemon",  255, 1, 1, 1 },
    };
    size_t i;

    for (i = 0; i < sizeof(modes) / sizeof(modes[0]); i++) {
        const struct opt_mode *om = &modes[i];
        struct sockaddr_in from;
        struct msghdr msg;
        struct iovec iov;
        union {
            struct cmsghdr cm;
            char buf[512];
        } ctl;
        unsigned char answer[512];
        struct pollfd pfd;
        char dest[32] = "-", cmsgs[96] = "";
        int ifindex = -1, ttl = -1, s, n = -1, seterr = 0, one = 1;

        s = socket(AF_INET, SOCK_DGRAM, 0);
        if (s < 0)
            continue;
        if (om->ttl)
            setsockopt(s, IPPROTO_IP, IP_TTL, &om->ttl, sizeof(om->ttl));
        if (om->dstaddr &&
            setsockopt(s, IPPROTO_IP, IP_RECVDSTADDR, &one, sizeof(one)) != 0)
            seterr = errno;
        if (om->recvif &&
            setsockopt(s, IPPROTO_IP, IP_RECVIF, &one, sizeof(one)) != 0)
            seterr = errno;
        if (om->recvttl &&
            setsockopt(s, IPPROTO_IP, IP_RECVTTL, &one, sizeof(one)) != 0)
            seterr = errno;
        if (sendto(s, pkt, qlen, 0, (const struct sockaddr *)ns, sizeof(*ns)) ==
            (ssize_t)qlen) {
            pfd.fd = s;
            pfd.events = POLLIN;
            if (poll(&pfd, 1, 700) > 0) {
                memset(&msg, 0, sizeof(msg));
                memset(&from, 0, sizeof(from));
                iov.iov_base = answer;
                iov.iov_len = sizeof(answer);
                msg.msg_name = &from;
                msg.msg_namelen = sizeof(from);
                msg.msg_iov = &iov;
                msg.msg_iovlen = 1;
                msg.msg_control = ctl.buf;
                msg.msg_controllen = sizeof(ctl.buf);
                n = (int)recvmsg(s, &msg, 0);
                if (n >= 0) {
                    struct cmsghdr *cm;
                    size_t off = 0;

                    for (cm = CMSG_FIRSTHDR(&msg); cm != NULL;
                         cm = CMSG_NXTHDR(&msg, cm)) {
                        if (cm->cmsg_level == IPPROTO_IP &&
                            cm->cmsg_type == IP_RECVDSTADDR)
                            snprintf(dest, sizeof(dest), "%s",
                                     inet_ntoa(*(struct in_addr *)CMSG_DATA(cm)));
                        else if (cm->cmsg_level == IPPROTO_IP &&
                                 cm->cmsg_type == IP_RECVIF) {
                            struct sockaddr_dl *sdl =
                                (struct sockaddr_dl *)CMSG_DATA(cm);

                            ifindex = sdl->sdl_index;
                        } else if (cm->cmsg_level == IPPROTO_IP &&
                                   cm->cmsg_type == IP_RECVTTL)
                            ttl = *(unsigned char *)CMSG_DATA(cm);
                        off += (size_t)snprintf(cmsgs + off, sizeof(cmsgs) - off,
                                                "%d/%d ", cm->cmsg_level,
                                                cm->cmsg_type);
                        if (off >= sizeof(cmsgs))
                            break;
                    }
                }
            }
        }
        printf("B10-OPTS %s seterr=%d answer=%s from=%s:%d dest=%s ifindex=%d ttl=%d cmsg=%s\n",
               om->name, seterr, n >= 12 ? "yes" : "no",
               n >= 0 ? inet_ntoa(from.sin_addr) : "-",
               n >= 0 ? ntohs(from.sin_port) : 0, dest, ifindex, ttl, cmsgs);
        fflush(stdout);
        close(s);
    }
}

static void udp_stats(const char *tag)
{
    static const char *names[] = {
        "in", "hdrop", "badsum", "badlen", "noport", "noportbcast", "fullsock",
        "pcbcachemiss", "pcbhashmiss", "out", "fastout", "nosum",
        "noportmcast", "filtermcast"
    };
    unsigned int v[24];
    size_t len = sizeof(v), i;

    memset(v, 0, sizeof(v));
    if (sysctlbyname("net.inet.udp.stats", v, &len, NULL, 0) != 0) {
        printf("B10-UDPS %s unavailable errno=%d\n", tag, errno);
        fflush(stdout);
        return;
    }
    printf("B10-UDPS %s", tag);
    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
        printf(" %s=%u", names[i], v[i]);
    printf("\n");
    fflush(stdout);
}

static void print_resolv(void)
{
    FILE *f = fopen("/etc/resolv.conf", "r");
    char line[200];
    int n = 0;

    if (f == NULL) {
        printf("B10-RESOLV missing /etc/resolv.conf\n");
        return;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        if (strncmp(line, "nameserver", 10) == 0) {
            line[strcspn(line, "\n")] = 0;
            printf("B10-RESOLV %s\n", line);
            n++;
        }
    }
    fclose(f);
    if (n == 0)
        printf("B10-RESOLV no nameserver lines\n");
}

static void print_log_tail(void)
{
    FILE *f = fopen("/var/log/mDNSResponder.log", "r");
    char ring[10][200];
    char line[200];
    int n = 0, i;

    if (f == NULL)
        return;
    while (fgets(line, sizeof(line), f) != NULL) {
        snprintf(ring[n % 10], sizeof(ring[0]), "%s", line);
        n++;
    }
    fclose(f);
    if (n > 0) {
        int start = n > 10 ? n % 10 : 0;
        int cnt = n > 10 ? 10 : n;

        for (i = 0; i < cnt; i++) {
            const char *l = ring[(start + i) % 10];

            printf("B10-LOG %s", l);
            if (l[0] != '\0' && l[strlen(l) - 1] != '\n')
                printf("\n");
        }
    }
}

static void print_sendrecv(void)
{
    FILE *f = fopen("/var/log/mDNSResponder.log", "r");
    char line[300];
    int shown = 0;

    if (f == NULL)
        return;
    while (shown < 40 && fgets(line, sizeof(line), f) != NULL) {
        if (strstr(line, "B10-") != NULL) {
            printf("B10-LOGMATCH %s", line);
            shown++;
        }
    }
    fclose(f);
}

static void print_log_matches(void)
{
    FILE *f = fopen("/var/log/mDNSResponder.log", "r");
    char line[300];
    int shown = 0, qlines = 0;

    if (f == NULL)
        return;
    if (g_log_off > 0)
        fseek(f, g_log_off, SEEK_SET);
    while (shown < 20 && fgets(line, sizeof(line), f) != NULL) {
        if (strstr(line, "RegisterInterface") != NULL ||
            strstr(line, "DNSServer") != NULL ||
            strstr(line, "DNS Message") != NULL ||
            strstr(line, "resolv") != NULL) {
            printf("B10-LOGMATCH %s", line);
            shown++;
        } else if (strstr(line, "---------- Questions -----------") != NULL) {
            qlines = 8;
            printf("B10-LOGMATCH %s", line);
            shown++;
        } else if (qlines > 0) {
            printf("B10-LOGMATCH %s", line);
            qlines--;
            shown++;
        }
    }
    fclose(f);
}

int main(int argc, char **argv)
{
    int host = (argc > 1 && strcmp(argv[1], "hostcheck") == 0);
    long t0 = now_ms();

    udp_stats("start");
    if (!host)
        print_resolv();
    if (!host) {
        struct sockaddr_in ns;
        unsigned char pkt[512];
        size_t qlen = 0;

        do_udp_dns("example.com", &ns, pkt, &qlen);
        if (qlen > 0)
            do_sockopts(&ns, pkt, qlen);
    }
    do_addr("dnssd-local", "localhost");
    do_addr("dnssd-addr", "example.com");
    do_query("example.com");
    do_gai("example.com");

    if (host) {
        skip("daemon", "hostcheck does not inspect the host daemon");
    } else {
        FILE *f = fopen("/var/run/mDNSResponder.pid", "r");
        long pid = 0;

        if (f != NULL) {
            if (fscanf(f, "%ld", &pid) == 1)
                printf("B10-PID %ld\n", pid);
            fclose(f);
        }
        check("daemon", pid > 0, pid > 0 ? "/var/run/mDNSResponder.pid" :
              "no /var/run/mDNSResponder.pid");
        check("socket", access("/var/run/mDNSResponder", F_OK) == 0,
              "/var/run/mDNSResponder");
        if (g_fail) {
            print_sendrecv();
            print_log_matches();
            print_log_tail();
        }
    }
    udp_stats("end");
    printf("B10-TIME total_ms=%ld under_2s=%s\n", now_ms() - t0,
           (now_ms() - t0) < 2000 ? "PASS" : "FAIL");
    return g_fail ? 1 : 0;
}
