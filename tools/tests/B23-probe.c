/*
 * B23-probe: differential DNS-SD probe (mDNSResponder + libsystem_dnssd).
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Host:  B23-probe [--check B23-probe.host.txt]
 * Guest: B23-probe guest [--check B23-probe.host.txt]
 *
 * Strict lines start with "B23-CHK " and are compared in order against the
 * host golden. "B23i " lines are evidence only (timings, names, addresses).
 * All daemon interactions are local; each live operation waits up to
 * 2500 ms for its callback (per-operation, not global).
 */
#include <arpa/inet.h>
#include <dlfcn.h>
#include <dns_sd.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <errno.h>
#include <mach/mach.h>
#include <netinet/in.h>
#include <poll.h>
#include <servers/bootstrap.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

static FILE *g_out;
static int g_fail;
static long g_t0;
static int g_tee;

static long now_ms(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}

static void chk(const char *name, long value)
{
    fprintf(g_out, "B23-CHK %s %ld\n", name, value);
}

static void chks(const char *name, const char *value)
{
    fprintf(g_out, "B23-CHK %s %s\n", name, value ? value : "(null)");
}

static void info(const char *fmt, ...)
{
    va_list ap, ap2;

    va_start(ap, fmt);
    va_copy(ap2, ap);
    fputs("B23i ", g_out);
    vfprintf(g_out, fmt, ap);
    fputc('\n', g_out);
    va_end(ap);
    if (g_tee) {
        fputs("B23i ", stdout);
        vfprintf(stdout, fmt, ap2);
        fputc('\n', stdout);
        fflush(stdout);
    }
    va_end(ap2);
}

/* ---------- registered-service state ---------- */

static char g_reg_name[64];
static int g_reg_done;
static int g_reg_err;
static uint32_t g_browse_index;
static int g_browse_done;
static int g_browse_found;
static int g_browse_err;
static char g_res_regtype[64], g_res_domain[64];
static char g_res_host[256];
static uint16_t g_res_port;
static unsigned char g_res_txt[1024];
static uint16_t g_res_txtlen;
static int g_res_done, g_res_err;
static uint16_t g_q_rdlen;
static int g_q_done, g_q_err, g_q_txt_ok;
static int g_gai_done, g_gai_err, g_gai_af;

static void reg_cb(DNSServiceRef ref, DNSServiceFlags flags, DNSServiceErrorType err,
                   const char *name, const char *regtype, const char *domain, void *ctx)
{
    (void)ref; (void)flags; (void)regtype; (void)domain; (void)ctx;
    g_reg_err = err;
    snprintf(g_reg_name, sizeof(g_reg_name), "%s", name ? name : "");
    g_reg_done = 1;
}

static void browse_cb(DNSServiceRef ref, DNSServiceFlags flags, uint32_t ifindex,
                      DNSServiceErrorType err, const char *name, const char *regtype,
                      const char *domain, void *ctx)
{
    (void)ref; (void)ctx;
    g_browse_err = err;
    if (err == kDNSServiceErr_NoError && (flags & kDNSServiceFlagsAdd) == 0)
        return;
    if (err == kDNSServiceErr_NoError && name && strcmp(name, g_reg_name) != 0)
        return;
    g_browse_found = (err == kDNSServiceErr_NoError);
    g_browse_index = ifindex;
    snprintf(g_res_regtype, sizeof(g_res_regtype), "%s", regtype ? regtype : "");
    snprintf(g_res_domain, sizeof(g_res_domain), "%s", domain ? domain : "");
    g_browse_done = 1;
}

static void resolve_cb(DNSServiceRef ref, DNSServiceFlags flags, uint32_t ifindex,
                       DNSServiceErrorType err, const char *fullname, const char *hosttarget,
                       uint16_t port, uint16_t txtLen, const unsigned char *txtRecord, void *ctx)
{
    (void)ref; (void)flags; (void)ifindex; (void)ctx; (void)fullname;
    g_res_err = err;
    if (err == kDNSServiceErr_NoError) {
        snprintf(g_res_host, sizeof(g_res_host), "%s", hosttarget ? hosttarget : "");
        g_res_port = port;
        g_res_txtlen = txtLen > sizeof(g_res_txt) ? (uint16_t)sizeof(g_res_txt) : txtLen;
        if (txtRecord && g_res_txtlen)
            memcpy(g_res_txt, txtRecord, g_res_txtlen);
    }
    g_res_done = 1;
}

static void query_cb(DNSServiceRef ref, DNSServiceFlags flags, uint32_t ifindex,
                     DNSServiceErrorType err, const char *fullname, uint16_t rrtype,
                     uint16_t rrclass, uint16_t rdlen, const void *rdata, uint32_t ttl, void *ctx)
{
    (void)ref; (void)flags; (void)ifindex; (void)fullname; (void)rrtype;
    (void)rrclass; (void)ttl; (void)ctx;
    g_q_err = err;
    if (err == kDNSServiceErr_NoError && rdata && rdlen) {
        uint8_t len = 0;
        const void *v = TXTRecordGetValuePtr(rdlen, rdata, "k", &len);

        g_q_rdlen = rdlen;
        g_q_txt_ok = v && len == 3 && memcmp(v, "v23", 3) == 0;
    }
    g_q_done = 1;
}

static void gai_cb(DNSServiceRef ref, DNSServiceFlags flags, uint32_t ifindex,
                   DNSServiceErrorType err, const char *hostname, const struct sockaddr *address,
                   uint32_t ttl, void *ctx)
{
    (void)ref; (void)flags; (void)ifindex; (void)hostname; (void)ttl; (void)ctx;
    g_gai_err = err;
    if (err == kDNSServiceErr_NoError && address)
        g_gai_af = address->sa_family;
    g_gai_done = 1;
}

static int pump(DNSServiceRef ref, int *done)
{
    long end = now_ms() + 2500;

    while (!*done && now_ms() < end) {
        struct pollfd p;
        int n;

        p.fd = DNSServiceRefSockFD(ref);
        p.events = POLLIN;
        p.revents = 0;
        n = poll(&p, 1, 50);
        if (n > 0 && (p.revents & POLLIN)) {
            if (DNSServiceProcessResult(ref) != kDNSServiceErr_NoError) {
                info("pump process-result error");
                return -1;
            }
        }
    }
    if (!*done)
        info("pump timeout");
    return *done ? 0 : -1;
}

/* ---------- export surface (host libsystem_dnssd.tbd, 61 symbols) ---------- */

static const char *const kExports[] = {
    "_DNSServiceAddRecord", "_DNSServiceAttrCreate", "_DNSServiceAttrFree",
    "_DNSServiceAttrSetFailoverPolicy", "_DNSServiceAttrSetValidationData",
    "_DNSServiceAttrSetValidationPolicy", "_DNSServiceAttributeCreate",
    "_DNSServiceAttributeDeallocate", "_DNSServiceAttributeSetAAAAPolicy",
    "_DNSServiceAttributeSetHostKeyHash", "_DNSServiceAttributeSetResolverOverride",
    "_DNSServiceAttributeSetTimestamp", "_DNSServiceBrowse", "_DNSServiceBrowseEx",
    "_DNSServiceConstructFullName", "_DNSServiceCreateConnection",
    "_DNSServiceCreateDelegateConnection", "_DNSServiceEnumerateDomains",
    "_DNSServiceErrorCodeToString", "_DNSServiceGetAddrInfo", "_DNSServiceGetAddrInfoEx",
    "_DNSServiceGetPID", "_DNSServiceGetProperty", "_DNSServiceGetValidationData",
    "_DNSServiceNATPortMappingCreate", "_DNSServiceProcessResult",
    "_DNSServiceQueryRecord", "_DNSServiceQueryRecordEx", "_DNSServiceQueryRecordWithAttribute",
    "_DNSServiceReconfirmRecord", "_DNSServiceRefDeallocate", "_DNSServiceRefSockFD",
    "_DNSServiceRegister", "_DNSServiceRegisterRecord", "_DNSServiceRegisterRecordWithAttribute",
    "_DNSServiceRegisterWithAttribute", "_DNSServiceRemoveRecord",
    "_DNSServiceResolve", "_DNSServiceResolveEx", "_DNSServiceSendQueuedRequests",
    "_DNSServiceSetDefaultDomainForUser", "_DNSServiceSetDispatchQueue",
    "_DNSServiceSetResolverDefaults", "_DNSServiceSleepKeepalive",
    "_DNSServiceSleepKeepalive_sockaddr", "_DNSServiceUpdateRecord",
    "_DNSServiceUpdateRecordWithAttribute", "_PeerConnectionRelease",
    "_TXTRecordContainsKey", "_TXTRecordCreate", "_TXTRecordDeallocate",
    "_TXTRecordGetBytesPtr", "_TXTRecordGetCount", "_TXTRecordGetItemAtIndex",
    "_TXTRecordGetLength", "_TXTRecordGetValuePtr", "_TXTRecordRemoveValue",
    "_TXTRecordSetValue", "_kDNSServiceAttrAllowFailover", "_kDNSServiceAttrValidationRequired",
    "_kDNSServiceAttributeAAAAFallback"
};

static void check_exports(void)
{
    void *self = dlopen(NULL, RTLD_NOW);
    size_t i, missing = 0;

    for (i = 0; i < sizeof(kExports) / sizeof(kExports[0]); i++) {
        if (dlsym(self, kExports[i] + 1) == NULL && dlsym(self, kExports[i]) == NULL) {
            missing++;
            info("export-missing %s", kExports[i]);
        }
    }
    chk("export.total", (long)(sizeof(kExports) / sizeof(kExports[0])));
    chk("export.missing", (long)missing);
}

/* ---------- TXT record, in process ---------- */

static void check_txt(void)
{
    TXTRecordRef t;
    char buf[256];
    uint8_t len = 0;
    const void *v;
    int r1, r2, r3;

    TXTRecordCreate(&t, sizeof(buf), buf);
    r1 = TXTRecordSetValue(&t, "k", 3, "v23");
    r2 = TXTRecordSetValue(&t, "n", 1, "2");
    chk("txt.set", (r1 == 0 && r2 == 0) ? 1 : 0);
    chk("txt.count", (long)TXTRecordGetCount(TXTRecordGetLength(&t), TXTRecordGetBytesPtr(&t)));
    chk("txt.contains", (long)TXTRecordContainsKey(TXTRecordGetLength(&t), TXTRecordGetBytesPtr(&t), "k"));
    v = TXTRecordGetValuePtr(TXTRecordGetLength(&t), TXTRecordGetBytesPtr(&t), "k", &len);
    chk("txt.value", (v && len == 3 && memcmp(v, "v23", 3) == 0) ? 1 : 0);
    v = TXTRecordGetValuePtr(TXTRecordGetLength(&t), TXTRecordGetBytesPtr(&t), "zz", &len);
    chk("txt.missing", v == NULL ? 1 : 0);
    chk("txt.length", (long)TXTRecordGetLength(&t));
    r3 = TXTRecordRemoveValue(&t, "n");
    chk("txt.remove", (r3 == 0 && TXTRecordGetCount(TXTRecordGetLength(&t), TXTRecordGetBytesPtr(&t)) == 1) ? 1 : 0);
    TXTRecordDeallocate(&t);
}

/* ---------- error edges ---------- */

static void check_errors(DNSServiceRef live)
{
    DNSServiceRef r = NULL;
    DNSServiceFlags badflag = kDNSServiceFlagsAdd;

    chk("err.register-null-ref", DNSServiceRegister(NULL, 0, 0, "X", "_b23e._tcp", NULL, NULL, 0, 0, NULL, NULL, NULL));
    chk("err.register-null-type", DNSServiceRegister(&r, 0, 0, "X", NULL, NULL, NULL, 0, 0, NULL, NULL, NULL));
    if (r) { DNSServiceRefDeallocate(r); r = NULL; }
    chk("err.register-bad-flags", DNSServiceRegister(&r, badflag, 0, "X", "_b23e._tcp", NULL, NULL, 0, 0, NULL, NULL, NULL));
    if (r) { DNSServiceRefDeallocate(r); r = NULL; }
    chk("err.browse-null-type", DNSServiceBrowse(&r, 0, 0, NULL, NULL, browse_cb, NULL));
    if (r) { DNSServiceRefDeallocate(r); r = NULL; }
    chk("err.resolve-null-name", DNSServiceResolve(&r, 0, 0, NULL, "_b23e._tcp", NULL, resolve_cb, NULL));
    if (r) { DNSServiceRefDeallocate(r); r = NULL; }
    chk("err.query-null-name", DNSServiceQueryRecord(&r, 0, 0, NULL, kDNSServiceType_TXT, kDNSServiceClass_IN, query_cb, NULL));
    if (r) { DNSServiceRefDeallocate(r); r = NULL; }
    chk("err.gai-null-host", DNSServiceGetAddrInfo(&r, 0, 0, 0, NULL, gai_cb, NULL));
    if (r) { DNSServiceRefDeallocate(r); r = NULL; }
    chk("err.sockfd-null", (long)DNSServiceRefSockFD(NULL));
    chk("err.process-null", DNSServiceProcessResult(NULL));
    DNSServiceRefDeallocate(NULL);
    chk("err.dealloc-null-survived", 1);
    chk("err.sockfd-live", DNSServiceRefSockFD(live) >= 0 ? 1 : 0);
}

/* ---------- newer attribute API (dlsym: absent from the guest SDK header) ---------- */

typedef void *attr_t;
typedef attr_t (*attr_create_t)(void);
typedef void (*attr_dealloc_t)(attr_t);
typedef DNSServiceErrorType (*attr_setaaaa_t)(attr_t, int);
typedef DNSServiceErrorType (*attr_setts_t)(attr_t, uint32_t);
typedef DNSServiceErrorType (*attr_sethk_t)(attr_t, uint32_t);
typedef const char *(*ec2s_t)(DNSServiceErrorType);

static void check_attr(void)
{
    void *self = dlopen(NULL, RTLD_NOW);
    attr_create_t create = (attr_create_t)dlsym(self, "DNSServiceAttributeCreate");
    attr_dealloc_t dealloc = (attr_dealloc_t)dlsym(self, "DNSServiceAttributeDeallocate");
    attr_setaaaa_t setaaaa = (attr_setaaaa_t)dlsym(self, "DNSServiceAttributeSetAAAAPolicy");
    attr_setts_t setts = (attr_setts_t)dlsym(self, "DNSServiceAttributeSetTimestamp");
    attr_sethk_t sethk = (attr_sethk_t)dlsym(self, "DNSServiceAttributeSetHostKeyHash");
    ec2s_t ec2s = (ec2s_t)dlsym(self, "DNSServiceErrorCodeToString");
    attr_t a;

    if (!create || !dealloc || !setaaaa || !setts || !sethk) {
        chk("attr.available", 0);
        return;
    }
    chk("attr.available", 1);
    a = create();
    chk("attr.create", a != NULL ? 1 : 0);
    if (a) {
        chk("attr.set-aaaa", setaaaa(a, 0));
        chk("attr.set-timestamp", setts(a, 30));
        chk("attr.set-hostkey", sethk(a, 0x12345678));
        dealloc(a);
        chk("attr.dealloc-survived", 1);
    }
    if (ec2s) {
        static const int codes[] = { 0, -65537, -65538, -65540, -65543, -65546, -65548, -65563, -65569, 1234 };
        char name[32];
        size_t i;

        for (i = 0; i < sizeof(codes) / sizeof(codes[0]); i++) {
            snprintf(name, sizeof(name), "ec2s.%d", codes[i]);
            chks(name, ec2s((DNSServiceErrorType)codes[i]));
        }
    }
}

/* ---------- live service discovery against the local responder ---------- */

static void check_live(void)
{
    DNSServiceRef reg = NULL, browse = NULL, resolve = NULL, query = NULL, gai = NULL;
    TXTRecordRef txt;
    char txtbuf[256];
    DNSServiceErrorType e;
    long t_reg, t_browse, t_resolve, t_query, t_gai;

    TXTRecordCreate(&txt, sizeof(txtbuf), txtbuf);
    TXTRecordSetValue(&txt, "k", 3, "v23");
    TXTRecordSetValue(&txt, "n", 1, "2");

    t_reg = now_ms();
    e = DNSServiceRegister(&reg, 0, 0, "B23Svc", "_b23test._tcp", NULL, NULL,
                           htons(12345), TXTRecordGetLength(&txt), TXTRecordGetBytesPtr(&txt),
                           reg_cb, NULL);
    chk("reg.err", e);
    if (e == kDNSServiceErr_NoError && pump(reg, &g_reg_done) == 0) {
        chk("reg.cb-err", g_reg_err);
        chk("reg.name-ok", g_reg_name[0] && strncmp(g_reg_name, "B23Svc", 6) == 0 ? 1 : 0);
        info("reg.name %s", g_reg_name);
    } else {
        chk("reg.cb-err", -1);
        chk("reg.name-ok", 0);
    }
    t_reg = now_ms() - t_reg;

    t_browse = now_ms();
    e = DNSServiceBrowse(&browse, 0, 0, "_b23test._tcp", NULL, browse_cb, NULL);
    chk("browse.err", e);
    if (e == kDNSServiceErr_NoError && pump(browse, &g_browse_done) == 0) {
        chk("browse.cb-err", g_browse_err);
        chk("browse.found", g_browse_found);
    } else {
        chk("browse.cb-err", -1);
        chk("browse.found", 0);
    }
    t_browse = now_ms() - t_browse;

    t_resolve = now_ms();
    e = DNSServiceResolve(&resolve, 0, g_browse_index, g_reg_name, g_res_regtype,
                          g_res_domain[0] ? g_res_domain : NULL, resolve_cb, NULL);
    chk("resolve.err", e);
    if (e == kDNSServiceErr_NoError && pump(resolve, &g_res_done) == 0) {
        chk("resolve.cb-err", g_res_err);
        chk("resolve.port", g_res_port == htons(12345) ? 1 : 0);
        {
            uint8_t len = 0;
            const void *v = TXTRecordGetValuePtr(g_res_txtlen, g_res_txt, "k", &len);

            chk("resolve.txt", v && len == 3 && memcmp(v, "v23", 3) == 0 ? 1 : 0);
        }
        info("resolve.host %s port %u txtlen %u", g_res_host, ntohs(g_res_port), g_res_txtlen);
    } else {
        chk("resolve.cb-err", -1);
        chk("resolve.port", 0);
        chk("resolve.txt", 0);
    }
    t_resolve = now_ms() - t_resolve;

    t_query = now_ms();
    {
        char full[256];

        snprintf(full, sizeof(full), "%s._b23test._tcp.local.", g_reg_name);
        e = DNSServiceQueryRecord(&query, 0, 0, full, kDNSServiceType_TXT, kDNSServiceClass_IN,
                                  query_cb, NULL);
        chk("query.err", e);
        if (e == kDNSServiceErr_NoError && pump(query, &g_q_done) == 0) {
            chk("query.cb-err", g_q_err);
            chk("query.txt", g_q_txt_ok);
            info("query.rdlen %u", g_q_rdlen);
        } else {
            chk("query.cb-err", -1);
            chk("query.txt", 0);
        }
    }
    t_query = now_ms() - t_query;

    t_gai = now_ms();
    e = DNSServiceGetAddrInfo(&gai, 0, 0, 0, g_res_host, gai_cb, NULL);
    chk("gai.err", e);
    if (e == kDNSServiceErr_NoError && pump(gai, &g_gai_done) == 0) {
        chk("gai.cb-err", g_gai_err);
        chk("gai.af-inet", g_gai_af == AF_INET ? 1 : 0);
    } else {
        chk("gai.cb-err", -1);
        chk("gai.af-inet", 0);
    }
    t_gai = now_ms() - t_gai;

    info("timing reg=%ldms browse=%ldms resolve=%ldms query=%ldms gai=%ldms total=%ldms under_2s=%s",
         t_reg, t_browse, t_resolve, t_query, t_gai, now_ms() - g_t0,
         now_ms() - g_t0 < 2000 ? "PASS" : "FAIL");

    if (gai) DNSServiceRefDeallocate(gai);
    if (query) DNSServiceRefDeallocate(query);
    if (resolve) DNSServiceRefDeallocate(resolve);
    if (browse) DNSServiceRefDeallocate(browse);
    if (reg) DNSServiceRefDeallocate(reg);
    TXTRecordDeallocate(&txt);
}

/* ---------- guest interface setup (no DHCP client in the image) ---------- */

static struct in_addr iface_ipv4(void)
{
    struct ifaddrs *ifa, *p;
    struct in_addr best, lo;

    best.s_addr = 0;
    lo.s_addr = 0;
    if (getifaddrs(&ifa) == 0) {
        for (p = ifa; p != NULL; p = p->ifa_next) {
            struct in_addr a;

            if (p->ifa_addr == NULL || p->ifa_addr->sa_family != AF_INET)
                continue;
            a = ((struct sockaddr_in *)p->ifa_addr)->sin_addr;
            if (a.s_addr == htonl(INADDR_LOOPBACK)) {
                lo = a;
                continue;
            }
            if (best.s_addr == 0)
                best = a;
        }
        freeifaddrs(ifa);
    }
    return best.s_addr ? best : lo;
}

static void prepare_iface(void)
{
    struct ifaddrs *ifa, *p;
    char name[IFNAMSIZ] = "";
    struct ifreq ifr;
    struct ifaliasreq ifra;
    struct sockaddr_in *sin;
    struct in_addr lo, cur;
    long pid = 0;
    FILE *f;
    int s;

    lo.s_addr = htonl(INADDR_LOOPBACK);
    cur = iface_ipv4();
    if (cur.s_addr != 0 && cur.s_addr != lo.s_addr)
        return;
    if (getifaddrs(&ifa) != 0)
        return;
    for (p = ifa; p != NULL; p = p->ifa_next) {
        if (p->ifa_addr == NULL || p->ifa_addr->sa_family != AF_LINK)
            continue;
        if (p->ifa_flags & IFF_LOOPBACK)
            continue;
        snprintf(name, sizeof(name), "%s", p->ifa_name);
        break;
    }
    freeifaddrs(ifa);
    if (!name[0]) {
        info("iface none (loopback only)");
        return;
    }
    s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0)
        return;
    memset(&ifr, 0, sizeof(ifr));
    snprintf(ifr.ifr_name, sizeof(ifr.ifr_name), "%s", name);
    if (ioctl(s, SIOCGIFFLAGS, &ifr) == 0 && !(ifr.ifr_flags & IFF_UP)) {
        ifr.ifr_flags |= IFF_UP;
        ioctl(s, SIOCSIFFLAGS, &ifr);
    }
    memset(&ifra, 0, sizeof(ifra));
    snprintf(ifra.ifra_name, sizeof(ifra.ifra_name), "%s", name);
    sin = (struct sockaddr_in *)&ifra.ifra_addr;
    sin->sin_len = sizeof(*sin);
    sin->sin_family = AF_INET;
    inet_aton("169.254.17.17", &sin->sin_addr);
    sin = (struct sockaddr_in *)&ifra.ifra_mask;
    sin->sin_len = sizeof(*sin);
    sin->sin_family = AF_INET;
    inet_aton("255.255.0.0", &sin->sin_addr);
    sin = (struct sockaddr_in *)&ifra.ifra_broadaddr;
    sin->sin_len = sizeof(*sin);
    sin->sin_family = AF_INET;
    inet_aton("169.254.255.255", &sin->sin_addr);
    info("iface %s configure rc=%d", name, ioctl(s, SIOCAIFADDR, &ifra));
    close(s);
    f = fopen("/var/run/mDNSResponder.pid", "r");
    if (f) {
        if (fscanf(f, "%ld", &pid) != 1)
            pid = 0;
        fclose(f);
    }
    if (pid > 1) {
        kill((pid_t)pid, SIGHUP);
        usleep(300000);
    }
}

/* ---------- daemon presence ---------- */

static void check_daemon(void)
{
    struct stat st;
    FILE *f;
    long pid = 0;

    chk("daemon.socket", stat("/var/run/mDNSResponder", &st) == 0 ? 1 : 0);
    {
        mach_port_t mp = MACH_PORT_NULL;
        kern_return_t kr = bootstrap_look_up(bootstrap_port, "com.apple.dnssd.service", &mp);

        chk("daemon.mach-service", kr == KERN_SUCCESS ? 1 : 0);
        info("daemon.mach-service kr=%d", kr);
        if (kr == KERN_SUCCESS)
            mach_port_deallocate(mach_task_self(), mp);
    }
    f = fopen("/var/run/mDNSResponder.pid", "r");
    if (f) {
        if (fscanf(f, "%ld", &pid) != 1)
            pid = 0;
        fclose(f);
    }
    info("daemon.pid %ld", pid);
}

/* ---------- golden comparison ---------- */

static int compare_golden(FILE *mine, const char *path)
{
    FILE *f = fopen(path, "r");
    char line[1024], got[1024];
    int n = 0, diffs = 0, have_got = 0;

    if (!f) {
        fprintf(g_out, "B23-CHECK-FILE-MISSING %s\n", path);
        return 1;
    }
    rewind(mine);
    while (fgets(line, sizeof(line), f)) {
        char *golden;

        if (strncmp(line, "B23-CHK ", 8) != 0)
            continue;
        golden = strtok(line, "\n");
        got[0] = 0;
        while (fgets(got, sizeof(got), mine)) {
            if (strncmp(got, "B23-CHK ", 8) == 0) {
                have_got = 1;
                break;
            }
        }
        n++;
        if (!have_got || strcmp(strtok(got, "\n"), golden) != 0) {
            diffs++;
            if (diffs <= 20)
                fprintf(g_out, "B23-DIFF n=%d golden=[%s] got=[%s]\n", n, golden,
                        have_got ? got : "(none)");
        }
        have_got = 0;
    }
    fclose(f);
    fprintf(g_out, "B23-SUMMARY checks=%d diffs=%d %s\n", n, diffs, diffs == 0 ? "PASS" : "FAIL");
    return diffs == 0 ? 0 : 1;
}

static void run_checks(void)
{
    check_exports();
    check_txt();
    prepare_iface();
    check_daemon();
    check_attr();
    {
        DNSServiceRef live = NULL;

        if (DNSServiceCreateConnection(&live) == kDNSServiceErr_NoError) {
            check_errors(live);
            DNSServiceRefDeallocate(live);
        }
    }
    check_live();
    fprintf(g_out, "B23-SUMMARY fail=%d\n", g_fail);
}

int main(int argc, char **argv)
{
    const char *golden = NULL;
    int i;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--check") == 0 && i + 1 < argc)
            golden = argv[++i];
    }
    g_t0 = now_ms();
    if (golden) {
        FILE *tmp = tmpfile();
        int rc;

        if (!tmp) {
            printf("B23-TMPFILE-FAIL\n");
            return 1;
        }
        g_out = tmp;
        g_tee = 1;
        run_checks();
        g_out = stdout;
        rc = compare_golden(tmp, golden);
        fclose(tmp);
        return rc;
    }
    g_out = stdout;
    run_checks();
    return 0;
}
