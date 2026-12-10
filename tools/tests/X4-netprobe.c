/* X4-netprobe.c - host-vs-guest loopback networking parity probe.
 *
 * Bring lo0 up with 127.0.0.1 if needed (single-user guest is root), then
 * exercise TCP echo, a UDP datagram round-trip, getaddrinfo("localhost") and
 * gethostname().  All dynamic values (ports, hostname) are normalized so the
 * host and guest runs print identical lines.
 *
 * Apple: <sys/socket.h>, <net/if.h>, <netinet/in.h>; xnu bsd/net/if_loop.c.
 */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <net/if.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>

static int lo_setup(void) {
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    struct ifreq ifr;
    struct sockaddr_in sin;
    if (s < 0) return -1;
    memset(&ifr, 0, sizeof ifr);
    strncpy(ifr.ifr_name, "lo0", IFNAMSIZ - 1);
    if (ioctl(s, SIOCGIFFLAGS, &ifr) == 0) {
        if (!(ifr.ifr_flags & IFF_UP)) {
            ifr.ifr_flags |= IFF_UP | IFF_RUNNING;
            ioctl(s, SIOCSIFFLAGS, &ifr);
        }
        memset(&sin, 0, sizeof sin);
        sin.sin_family = AF_INET;
        sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        memcpy(&ifr.ifr_addr, &sin, sizeof sin);
        ioctl(s, SIOCSIFADDR, &ifr);
    }
    close(s);
    return 0;
}

static int tcp_echo(void) {
    int ls = socket(AF_INET, SOCK_STREAM, 0), cs, as;
    struct sockaddr_in sin;
    socklen_t sl = sizeof sin;
    char buf[16];
    if (ls < 0) return -1;
    memset(&sin, 0, sizeof sin);
    sin.sin_family = AF_INET;
    sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    sin.sin_port = 0;
    if (bind(ls, (struct sockaddr *)&sin, sizeof sin) < 0) { close(ls); return -1; }
    if (listen(ls, 1) < 0) { close(ls); return -1; }
    if (getsockname(ls, (struct sockaddr *)&sin, &sl) < 0) { close(ls); return -1; }
    cs = socket(AF_INET, SOCK_STREAM, 0);
    if (cs < 0) { close(ls); return -1; }
    if (connect(cs, (struct sockaddr *)&sin, sizeof sin) < 0) { close(cs); close(ls); return -1; }
    as = accept(ls, NULL, NULL);
    if (as < 0) { close(cs); close(ls); return -1; }
    if (write(cs, "PING", 4) != 4) { close(as); close(cs); close(ls); return -1; }
    if (read(as, buf, 4) != 4) { close(as); close(cs); close(ls); return -1; }
    if (write(as, buf, 4) != 4) { close(as); close(cs); close(ls); return -1; }
    if (read(cs, buf, 4) != 4 || memcmp(buf, "PING", 4)) { close(as); close(cs); close(ls); return -1; }
    close(as); close(cs); close(ls);
    return 0;
}

static int udp_roundtrip(void) {
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in sin;
    socklen_t sl = sizeof sin;
    char buf[16];
    if (s < 0) return -1;
    memset(&sin, 0, sizeof sin);
    sin.sin_family = AF_INET;
    sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    sin.sin_port = htons(0);
    if (bind(s, (struct sockaddr *)&sin, sizeof sin) < 0) { close(s); return -1; }
    if (getsockname(s, (struct sockaddr *)&sin, &sl) < 0) { close(s); return -1; }
    if (sendto(s, "UDP!", 4, 0, (struct sockaddr *)&sin, sizeof sin) != 4) { close(s); return -1; }
    if (recvfrom(s, buf, 4, 0, NULL, NULL) != 4 || memcmp(buf, "UDP!", 4)) { close(s); return -1; }
    close(s);
    return 0;
}

static void addrinfo_localhost(void) {
    struct addrinfo hints, *res = NULL;
    char abuf[INET_ADDRSTRLEN];
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo("localhost", NULL, &hints, &res) == 0 && res) {
        inet_ntop(AF_INET, &((struct sockaddr_in *)res->ai_addr)->sin_addr,
                  abuf, sizeof abuf);
        printf("GETADDRINFO=OK:%s\n", abuf);
        freeaddrinfo(res);
    } else {
        printf("GETADDRINFO=FAIL:%d\n", errno);
    }
}

int main(void) {
    char host[256];
    if (gethostname(host, sizeof host) == 0)
        printf("HOSTNAME=OK\n");
    else
        printf("HOSTNAME=FAIL:%d\n", errno);
    printf("LO0=%s\n", lo_setup() == 0 ? "OK" : "FAIL");
    addrinfo_localhost();
    printf("TCPECHO=%s\n", tcp_echo() == 0 ? "OK" : "FAIL");
    printf("UDPROUNDTRIP=%s\n", udp_roundtrip() == 0 ? "OK" : "FAIL");
    return 0;
}
