/*
 * B9-probe: differential getaddrinfo / TCP / resolver probe for the
 * plain-boot DHCP gate (CANON Phase 2). Read-only: it never configures
 * an interface, it only waits (bounded) for the ipconfigd lease.
 *
 * Guest: B9-probe [iface|resolv|gai|tcp|all]
 * Host:  B9-probe hostcheck   (iface/resolv print SKIP: host-only setup)
 *
 * Each step prints "B9-CHECK <name> PASS|FAIL|SKIP <detail>"; the process
 * exits nonzero if any check failed. Host and guest gai/tcp lines are the
 * committed differential reference.
 */
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

static int g_fail;

static void check(const char *name, int ok, const char *detail)
{
    printf("B9-CHECK %s %s %s\n", name, ok ? "PASS" : "FAIL", detail);
    fflush(stdout);
    if (!ok)
        g_fail++;
}

static void skip(const char *name, const char *why)
{
    printf("B9-CHECK %s SKIP %s\n", name, why);
    fflush(stdout);
}

static int en_iface(char *name, size_t cap, struct in_addr *addr)
{
    struct ifaddrs *list = NULL, *cur;
    int found = 0;

    if (getifaddrs(&list) != 0)
        return 0;
    for (cur = list; cur; cur = cur->ifa_next) {
        if (!cur->ifa_addr || cur->ifa_addr->sa_family != AF_INET)
            continue;
        if (strncmp(cur->ifa_name, "en", 2) != 0)
            continue;
        strlcpy(name, cur->ifa_name, cap);
        *addr = ((struct sockaddr_in *)cur->ifa_addr)->sin_addr;
        found = 1;
        break;
    }
    freeifaddrs(list);
    return found;
}

static void do_iface(void)
{
    char name[16] = "en0";
    struct in_addr addr;
    time_t end = time(NULL) + 30;
    char detail[64];

    memset(&addr, 0, sizeof(addr));
    while (!en_iface(name, sizeof(name), &addr) && time(NULL) < end)
        sleep(1);
    if (addr.s_addr != 0)
        snprintf(detail, sizeof(detail), "%s=%s", name, inet_ntoa(addr));
    else
        snprintf(detail, sizeof(detail), "%s has no inet address after 30s",
                 name);
    check("iface", addr.s_addr != 0, detail);
}

static void do_resolv(void)
{
    char line[256];
    int n = 0, tries = 0;
    char detail[64];

    while (n == 0 && tries++ < 20) {
        FILE *f = fopen("/etc/resolv.conf", "r");

        if (f) {
            while (fgets(line, sizeof(line), f)) {
                char *p = line;

                while (*p == ' ' || *p == '\t')
                    p++;
                if (strncmp(p, "nameserver", 10) == 0)
                    n++;
            }
            fclose(f);
        }
        if (n == 0)
            usleep(500000);
    }
    snprintf(detail, sizeof(detail), "nameservers=%d", n);
    check("resolv", n >= 1, detail);
}

static void do_gai(void)
{
    struct addrinfo hints, *ai = NULL;
    int rc;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    rc = getaddrinfo("example.com", "80", &hints, &ai);
    if (ai)
        freeaddrinfo(ai);
    check("gai", rc == 0 && ai != NULL,
          rc == 0 ? "example.com=AF_INET" : gai_strerror(rc));
}

static void do_tcp(void)
{
    struct addrinfo hints, *ai = NULL, *cur;
    int rc, ok = 0;
    char detail[128] = "example.com:80 no address";

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    rc = getaddrinfo("example.com", "80", &hints, &ai);
    if (rc == 0) {
        for (cur = ai; cur && !ok; cur = cur->ai_next) {
            int s = socket(cur->ai_family, cur->ai_socktype, cur->ai_protocol);
            int fl;

            if (s < 0)
                continue;
            fl = fcntl(s, F_GETFL, 0);
            (void)fcntl(s, F_SETFL, fl | O_NONBLOCK);
            rc = connect(s, cur->ai_addr, cur->ai_addrlen);
            if (rc != 0 && errno == EINPROGRESS) {
                struct pollfd pfd;
                int err = 0;
                socklen_t elen = sizeof(err);

                pfd.fd = s;
                pfd.events = POLLOUT;
                pfd.revents = 0;
                if (poll(&pfd, 1, 5000) > 0 &&
                    getsockopt(s, SOL_SOCKET, SO_ERROR, &err, &elen) == 0 &&
                    err == 0)
                    rc = 0;
            }
            if (rc == 0) {
                snprintf(detail, sizeof(detail), "example.com:80");
                ok = 1;
            }
            close(s);
        }
        freeaddrinfo(ai);
    } else {
        snprintf(detail, sizeof(detail), "example.com:80 %s",
                 gai_strerror(rc));
    }
    check("tcp", ok, detail);
}

int main(int argc, char **argv)
{
    const char *what = argc > 1 ? argv[1] : "all";
    int host = strcmp(what, "hostcheck") == 0;

    if (host) {
        skip("iface", "hostcheck does not configure the host");
        skip("resolv", "hostcheck: host resolver is not /etc/resolv.conf");
    }
    if (!host && (strcmp(what, "all") == 0 || strcmp(what, "iface") == 0))
        do_iface();
    if (!host && (strcmp(what, "all") == 0 || strcmp(what, "resolv") == 0))
        do_resolv();
    if (strcmp(what, "all") == 0 || strcmp(what, "gai") == 0 || host)
        do_gai();
    if (strcmp(what, "all") == 0 || strcmp(what, "tcp") == 0 || host)
        do_tcp();
    return g_fail ? 1 : 0;
}
