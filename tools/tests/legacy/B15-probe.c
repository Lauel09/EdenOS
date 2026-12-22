// SPDX-License-Identifier: MPL-2.0
/*
 * B15-probe: host-vs-guest differential probe for the BSD sockets and
 * resolver surface unmodified macOS CLI tools use (CANON Phase 2).
 *
 * Self-contained: loopback servers are created inside the process, so the
 * same binary runs on the macOS host and in the ravynOS guest.
 *
 * Output lines:
 *   B15 <case> key=value ...   strict; host and guest must match exactly
 *   B15i <case> ...           informational; environment-dependent, ignored
 *                             by --check
 *
 * --check <golden>: run everything, compare the strict lines, in order,
 * against the golden file; print "B15-CHECK PASS n=<lines>" on success or
 * one "B15-DIFF" line per mismatch and "B15-CHECK FAIL".
 */
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/event.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define STRICT_MAX 512
#define INFO_MAX 1024

static char g_strict[STRICT_MAX][256];
static int g_nstrict;
static char g_info[INFO_MAX][512];
static int g_ninfo;
static char g_buf[512];

static void out_strict(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(g_buf, sizeof(g_buf), fmt, ap);
    va_end(ap);
    printf("B15 %s\n", g_buf);
    if (g_nstrict < STRICT_MAX) {
        snprintf(g_strict[g_nstrict], sizeof(g_strict[0]), "%s", g_buf);
        g_nstrict++;
    }
}

static void out_info(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(g_buf, sizeof(g_buf), fmt, ap);
    va_end(ap);
    printf("B15i %s\n", g_buf);
    if (g_ninfo < INFO_MAX) {
        snprintf(g_info[g_ninfo], sizeof(g_info[0]), "%s", g_buf);
        g_ninfo++;
    }
}

static const char *errname(int e)
{
    static char unk[32];
    switch (e) {
    case 0: return "NONE";
    case EINPROGRESS: return "EINPROGRESS";
    case EALREADY: return "EALREADY";
    case ECONNREFUSED: return "ECONNREFUSED";
    case ECONNRESET: return "ECONNRESET";
    case EHOSTUNREACH: return "EHOSTUNREACH";
    case ENETUNREACH: return "ENETUNREACH";
    case ETIMEDOUT: return "ETIMEDOUT";
    case EADDRINUSE: return "EADDRINUSE";
    case EADDRNOTAVAIL: return "EADDRNOTAVAIL";
    case EPIPE: return "EPIPE";
    case EBADF: return "EBADF";
    case EINVAL: return "EINVAL";
    case ENOPROTOOPT: return "ENOPROTOOPT";
    case EAGAIN: return "EAGAIN";
    case EISCONN: return "EISCONN";
    case EAFNOSUPPORT: return "EAFNOSUPPORT";
    case ENOTSOCK: return "ENOTSOCK";
    case EMSGSIZE: return "EMSGSIZE";
    case ENOBUFS: return "ENOBUFS";
    case EACCES: return "EACCES";
    case ENOTCONN: return "ENOTCONN";
    case ENOMEM: return "ENOMEM";
    default:
        snprintf(unk, sizeof(unk), "errno%d", e);
        return unk;
    }
}

static const char *gainame(int e)
{
    static char unk[32];
    switch (e) {
    case 0: return "0";
    case EAI_ADDRFAMILY: return "EAI_ADDRFAMILY";
    case EAI_AGAIN: return "EAI_AGAIN";
    case EAI_BADFLAGS: return "EAI_BADFLAGS";
    case EAI_FAIL: return "EAI_FAIL";
    case EAI_FAMILY: return "EAI_FAMILY";
    case EAI_MEMORY: return "EAI_MEMORY";
    case EAI_NODATA: return "EAI_NODATA";
    case EAI_NONAME: return "EAI_NONAME";
    case EAI_SERVICE: return "EAI_SERVICE";
    case EAI_SOCKTYPE: return "EAI_SOCKTYPE";
    case EAI_SYSTEM: return "EAI_SYSTEM";
    case EAI_BADHINTS: return "EAI_BADHINTS";
    case EAI_PROTOCOL: return "EAI_PROTOCOL";
    case EAI_OVERFLOW: return "EAI_OVERFLOW";
    default:
        snprintf(unk, sizeof(unk), "eai%d", e);
        return unk;
    }
}

static void pollnames(short re, char *dst, size_t n)
{
    dst[0] = 0;
    if (re & POLLERR) strlcat(dst, "ERR|", n);
    if (re & POLLHUP) strlcat(dst, "HUP|", n);
    if (re & POLLIN) strlcat(dst, "IN|", n);
    if (re & POLLNVAL) strlcat(dst, "NVAL|", n);
    if (re & POLLOUT) strlcat(dst, "OUT|", n);
    size_t l = strlen(dst);
    if (l) dst[l - 1] = 0;
    if (!dst[0]) snprintf(dst, n, "0");
}

static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

static int set_nonblock(int fd)
{
    int fl = fcntl(fd, F_GETFL, 0);
    if (fl < 0) return -1;
    return fcntl(fd, F_SETFL, fl | O_NONBLOCK);
}

static int tcp_listener(int *port)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in sa;
    socklen_t sl = sizeof(sa);
    if (fd < 0) return -1;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    sa.sin_port = 0;
    if (bind(fd, (struct sockaddr *)&sa, sizeof(sa)) < 0 || listen(fd, 5) < 0 ||
        getsockname(fd, (struct sockaddr *)&sa, &sl) < 0) {
        close(fd);
        return -1;
    }
    *port = ntohs(sa.sin_port);
    return fd;
}

/* bind a loopback port, note it, close it: connects there are refused.
 * (A bound-but-not-listening socket does not refuse on macOS: the connect
 * just times out, so the port must be fully closed. Small reuse race.) */
static int tcp_closed_port(int *port)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in sa;
    socklen_t sl = sizeof(sa);
    if (fd < 0) return -1;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(fd, (struct sockaddr *)&sa, sizeof(sa)) < 0 ||
        getsockname(fd, (struct sockaddr *)&sa, &sl) < 0) {
        close(fd);
        return -1;
    }
    *port = ntohs(sa.sin_port);
    close(fd);
    return 0;
}

static void fill_addr(struct sockaddr_in *sa, int port)
{
    memset(sa, 0, sizeof(*sa));
    sa->sin_family = AF_INET;
    sa->sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    sa->sin_port = htons((unsigned short)port);
}

static int wait_fd(int fd, short events, int timeout_ms, short *revents)
{
    struct pollfd p = { fd, events, 0 };
    int rc = poll(&p, 1, timeout_ms);
    if (revents) *revents = p.revents;
    return rc;
}

static void test_sockopts(void)
{
    int s = socket(AF_INET, SOCK_STREAM, 0);
    int v = 0;
    socklen_t vl = sizeof(v);
    int one = 1;

    if (s < 0) {
        out_strict("sock.create ok=0 errno=%s", errname(errno));
        return;
    }
    out_strict("sock.create ok=1");
    getsockopt(s, SOL_SOCKET, SO_TYPE, &v, &vl);
    out_strict("sock.type.stream get=%s", v == SOCK_STREAM ? "SOCK_STREAM" : "other");
    v = 0; vl = sizeof(v);
    getsockopt(s, SOL_SOCKET, SO_ERROR, &v, &vl);
    out_strict("sock.error.fresh get=%s", errname(v));

    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    v = 0; vl = sizeof(v);
    getsockopt(s, SOL_SOCKET, SO_REUSEADDR, &v, &vl);
    out_strict("sock.reuseaddr set=1 get=%d", v);

    setsockopt(s, SOL_SOCKET, SO_REUSEPORT, &one, sizeof(one));
    v = 0; vl = sizeof(v);
    getsockopt(s, SOL_SOCKET, SO_REUSEPORT, &v, &vl);
    out_strict("sock.reuseport set=1 get=%d", v);

    setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
    v = 0; vl = sizeof(v);
    getsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &v, &vl);
    out_strict("sock.nosigpipe set=1 get=%d", v);

    {
        int sp[2];
        char c = 'x';
        socketpair(AF_UNIX, SOCK_STREAM, 0, sp);
        setsockopt(sp[0], SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
        close(sp[1]);
        ssize_t w = write(sp[0], &c, 1);
        int e = errno;
        out_strict("sock.nosigpipe.write rc=%d errno=%s survived=1",
                   w < 0 ? -1 : 0, w < 0 ? errname(e) : "NONE");
        close(sp[0]);
    }

    v = 262144;
    setsockopt(s, SOL_SOCKET, SO_RCVBUF, &v, sizeof(v));
    v = 0; vl = sizeof(v);
    getsockopt(s, SOL_SOCKET, SO_RCVBUF, &v, &vl);
    out_strict("sock.rcvbuf set=262144 got_ge_set=%d got_aligned_1024=%d",
               v >= 262144, (v % 1024) == 0);
    out_info("sock.rcvbuf got=%d", v);

    v = 262144;
    setsockopt(s, SOL_SOCKET, SO_SNDBUF, &v, sizeof(v));
    v = 0; vl = sizeof(v);
    getsockopt(s, SOL_SOCKET, SO_SNDBUF, &v, &vl);
    out_strict("sock.sndbuf set=262144 got_ge_set=%d got_aligned_1024=%d",
               v >= 262144, (v % 1024) == 0);
    out_info("sock.sndbuf got=%d", v);

    v = 0; vl = sizeof(v);
    getsockopt(s, SOL_SOCKET, SO_RCVBUF, &v, &vl);
    out_strict("sock.rcvbuf.default positive=%d", v > 0);

    setsockopt(s, SOL_SOCKET, SO_KEEPALIVE, &one, sizeof(one));
    v = 0; vl = sizeof(v);
    getsockopt(s, SOL_SOCKET, SO_KEEPALIVE, &v, &vl);
    out_strict("sock.keepalive set=1 get=%d", v);

    {
        struct linger lg = { 1, 1 }, lg2 = { 0, 0 };
        setsockopt(s, SOL_SOCKET, SO_LINGER, &lg, sizeof(lg));
        vl = sizeof(lg2);
        getsockopt(s, SOL_SOCKET, SO_LINGER, &lg2, &vl);
        out_strict("sock.linger set=1 get_l_onoff=%d get_l_linger=%d len=%d",
                   lg2.l_onoff, lg2.l_linger, (int)vl == (int)sizeof(lg2));
    }

    v = 0;
    int rc = setsockopt(s, SOL_SOCKET, SO_TYPE, &one, sizeof(one));
    out_strict("sock.readonly_setsockopt rc=%d errno=%s",
               rc == 0 ? 0 : -1, rc == 0 ? "NONE" : errname(errno));
    v = 0; vl = sizeof(v);
    rc = getsockopt(s, 0x7fff, 3, &v, &vl);
    out_strict("sock.badopt getsockopt rc=%d errno=%s",
               rc == 0 ? 0 : -1, rc == 0 ? "NONE" : errname(errno));
    close(s);

    s = socket(AF_INET, SOCK_DGRAM, 0);
    v = 0; vl = sizeof(v);
    getsockopt(s, SOL_SOCKET, SO_TYPE, &v, &vl);
    out_strict("sock.type.dgram get=%s", v == SOCK_DGRAM ? "SOCK_DGRAM" : "other");
    one = 1;
    rc = setsockopt(s, IPPROTO_IP, IP_DONTFRAG, &one, sizeof(one));
    v = 0; vl = sizeof(v);
    int g = getsockopt(s, IPPROTO_IP, IP_DONTFRAG, &v, &vl);
    /* kernel-owned: IP_DONTFRAG is absent from this XNU import (K5) */
    out_info("sock.dontfrag kernel_gap=1 set_rc=%d get_rc=%d get=%d",
               rc == 0 ? 0 : -1, g == 0 ? 0 : -1, v);
    close(s);

    s = socket(AF_INET, SOCK_STREAM, 0);
    one = 1;
    rc = setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
    v = 0; vl = sizeof(v);
    getsockopt(s, IPPROTO_TCP, TCP_NODELAY, &v, &vl);
    out_strict("sock.tcp_nodelay set_rc=%d get=%d", rc == 0 ? 0 : -1, v);
    close(s);
}

static void test_connect(void)
{
    int port = 0;
    int l = tcp_listener(&port);
    if (l < 0) {
        out_strict("conn.listener ok=0 errno=%s", errname(errno));
        return;
    }
    out_strict("conn.listener ok=1");

    int c = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in sa;
    fill_addr(&sa, port);
    set_nonblock(c);
    int rc = connect(c, (struct sockaddr *)&sa, sizeof(sa));
    out_strict("conn.nb.inprogress rc=%d errno=%s",
               rc == 0 ? 0 : -1, rc == 0 ? "NONE" : errname(errno));

    short re = 0;
    int pr = wait_fd(c, POLLOUT, 2000, &re);
    char pn[64];
    pollnames(re, pn, sizeof(pn));
    out_strict("conn.nb.poll ready=%d revents=%s", pr == 1, pn);

    int soerr = -1;
    socklen_t sl = sizeof(soerr);
    getsockopt(c, SOL_SOCKET, SO_ERROR, &soerr, &sl);
    out_strict("conn.nb.poll.so_error=%s", errname(soerr));

    {
        fd_set w, x, r;
        struct timeval tv = { 1, 0 };
        FD_ZERO(&w); FD_ZERO(&x); FD_ZERO(&r);
        FD_SET(c, &w); FD_SET(c, &x); FD_SET(c, &r);
        int sr = select(c + 1, &r, &w, &x, &tv);
        out_strict("conn.nb.select rc=%d read=%d write=%d except=%d", sr,
                   FD_ISSET(c, &r) ? 1 : 0, FD_ISSET(c, &w) ? 1 : 0,
                   FD_ISSET(c, &x) ? 1 : 0);
    }

    {
        int kq = kqueue();
        struct kevent ev, got;
        struct timespec ts = { 1, 0 };
        EV_SET(&ev, c, EVFILT_WRITE, EV_ADD, 0, 0, NULL);
        kevent(kq, &ev, 1, NULL, 0, NULL);
        int n = kevent(kq, NULL, 0, &got, 1, &ts);
        out_strict("conn.nb.kqueue n=%d filter=%s eof=%d",
                   n == 1, n == 1 && got.filter == EVFILT_WRITE ? "WRITE" : "other",
                   n == 1 && (got.flags & EV_EOF) ? 1 : 0);
        close(kq);
    }

    int a = accept(l, NULL, NULL);
    out_strict("conn.nb.accept ok=%d", a >= 0);

    if (a >= 0) {
        char w = 'z', rb = 0;
        ssize_t ww = write(c, &w, 1);
        int got = 0;
        if (ww == 1 && wait_fd(a, POLLIN, 2000, NULL) == 1)
            got = (read(a, &rb, 1) == 1 && rb == 'z');
        out_strict("conn.data roundtrip=%d", got);
        close(a);
    }
    close(c);
    close(l);

    /* refused: port bound then closed */
    int port2 = 0;
    tcp_closed_port(&port2);
    fill_addr(&sa, port2);
    c = socket(AF_INET, SOCK_STREAM, 0);
    set_nonblock(c);
    double t0 = now_ms();
    rc = connect(c, (struct sockaddr *)&sa, sizeof(sa));
    int e1 = errno;
    out_strict("conn.refused.nb rc=%d errno=%s",
               rc == 0 ? 0 : -1, rc == 0 ? "NONE" : errname(e1));
    pr = wait_fd(c, POLLOUT, 2000, &re);
    pollnames(re, pn, sizeof(pn));
    out_strict("conn.refused.poll ready=%d revents=%s", pr == 1, pn);
    {
        fd_set w, x, r;
        struct timeval tv = { 1, 0 };
        FD_ZERO(&w); FD_ZERO(&x); FD_ZERO(&r);
        FD_SET(c, &w); FD_SET(c, &x); FD_SET(c, &r);
        int sr = select(c + 1, &r, &w, &x, &tv);
        out_strict("conn.refused.select rc=%d read=%d write=%d except=%d", sr,
                   FD_ISSET(c, &r) ? 1 : 0, FD_ISSET(c, &w) ? 1 : 0,
                   FD_ISSET(c, &x) ? 1 : 0);
    }
    {
        int kq = kqueue();
        struct kevent ev, got;
        struct timespec ts = { 1, 0 };
        EV_SET(&ev, c, EVFILT_WRITE, EV_ADD, 0, 0, NULL);
        kevent(kq, &ev, 1, NULL, 0, NULL);
        int n = kevent(kq, NULL, 0, &got, 1, &ts);
        out_strict("conn.refused.kqueue n=%d filter=%s eof=%d fflags=%s",
                   n == 1, n == 1 && got.filter == EVFILT_WRITE ? "WRITE" : "other",
                   n == 1 && (got.flags & EV_EOF) ? 1 : 0,
                   n == 1 ? errname((int)got.fflags) : "NONE");
        close(kq);
    }
    soerr = -1; sl = sizeof(soerr);
    getsockopt(c, SOL_SOCKET, SO_ERROR, &soerr, &sl);
    out_strict("conn.refused.poll.so_error=%s", errname(soerr));
    double dt = now_ms() - t0;
    out_strict("conn.refused.timing lt_1s=%d", dt < 1000.0);
    out_info("conn.refused.timing ms=%.1f", dt);
    close(c);

    c = socket(AF_INET, SOCK_STREAM, 0);
    rc = connect(c, (struct sockaddr *)&sa, sizeof(sa));
    out_strict("conn.refused.block rc=%d errno=%s",
               rc == 0 ? 0 : -1, rc == 0 ? "NONE" : errname(errno));
    close(c);

    /* UDP to a port nobody listens on: ICMP unreachable -> ECONNREFUSED */
    {
        int u = socket(AF_INET, SOCK_DGRAM, 0);
        connect(u, (struct sockaddr *)&sa, sizeof(sa));
        t0 = now_ms();
        ssize_t sw = send(u, "x", 1, 0);
        int rrc = -1, re2 = 0;
        if (wait_fd(u, POLLIN, 2000, NULL) == 1) {
            char rb;
            rrc = read(u, &rb, 1);
            re2 = errno;
        }
        dt = now_ms() - t0;
        out_strict("conn.udp.refused send=%d recv_rc=%d recv_errno=%s",
                   sw == 1, rrc, rrc < 0 ? errname(re2) : "NONE");
        out_strict("conn.udp.refused.timing lt_1s=%d", dt < 1000.0);
        out_info("conn.udp.refused.timing ms=%.1f", dt);
        close(u);
    }

    /* environment-dependent: routing to TEST-NET-2 and IPv6 no-route */
    {
        struct sockaddr_in unr;
        memset(&unr, 0, sizeof(unr));
        unr.sin_family = AF_INET;
        unr.sin_port = htons(9);
        inet_pton(AF_INET, "192.0.2.1", &unr.sin_addr);
        c = socket(AF_INET, SOCK_STREAM, 0);
        set_nonblock(c);
        rc = connect(c, (struct sockaddr *)&unr, sizeof(unr));
        int e = errno;
        pr = wait_fd(c, POLLOUT, 250, &re);
        soerr = -1; sl = sizeof(soerr);
        getsockopt(c, SOL_SOCKET, SO_ERROR, &soerr, &sl);
        out_info("conn.unroutable.v4 rc_errno=%s poll_ready=%d so_error=%s",
                 rc == 0 ? "NONE" : errname(e), pr == 1, errname(soerr));
        close(c);

        struct sockaddr_in6 un6;
        memset(&un6, 0, sizeof(un6));
        un6.sin6_family = AF_INET6;
        un6.sin6_port = htons(9);
        inet_pton(AF_INET6, "2001:db8::1", &un6.sin6_addr);
        c = socket(AF_INET6, SOCK_STREAM, 0);
        if (c >= 0) {
            set_nonblock(c);
            rc = connect(c, (struct sockaddr *)&un6, sizeof(un6));
            int e6 = errno;
            out_info("conn.unroutable.v6 rc_errno=%s",
                     rc == 0 ? "NONE" : errname(e6));
            close(c);
        }
    }
}

static void test_io_events(void)
{
    int p[2];
    pipe(p);
    struct pollfd pf = { p[0], POLLIN, 0 };
    int pr = poll(&pf, 1, 0);
    out_strict("io.pipe.nodata poll_rc=%d", pr);

    {
        fd_set r;
        struct timeval tv = { 0, 0 };
        FD_ZERO(&r);
        FD_SET(p[0], &r);
        out_strict("io.pipe.nodata select_rc=%d", select(p[0] + 1, &r, NULL, NULL, &tv));
    }

    write(p[1], "hello", 5);
    pf.revents = 0;
    pr = poll(&pf, 1, 1000);
    char pn[64];
    pollnames(pf.revents, pn, sizeof(pn));
    out_strict("io.pipe.data poll_rc=%d revents=%s", pr, pn);

    {
        int kq = kqueue();
        struct kevent ev, got;
        struct timespec ts = { 1, 0 };
        EV_SET(&ev, p[0], EVFILT_READ, EV_ADD, 0, 0, NULL);
        kevent(kq, &ev, 1, NULL, 0, NULL);
        int n = kevent(kq, NULL, 0, &got, 1, &ts);
        out_strict("io.kq.pipe.read n=%d filter=%s data=%d eof=%d",
                   n == 1, n == 1 && got.filter == EVFILT_READ ? "READ" : "other",
                   n == 1 ? (int)got.data : -1,
                   n == 1 && (got.flags & EV_EOF) ? 1 : 0);
        close(kq);
    }

    {
        char rb[8];
        read(p[0], rb, 5);
    }
    close(p[1]);
    pf.revents = 0;
    pr = poll(&pf, 1, 1000);
    pollnames(pf.revents, pn, sizeof(pn));
    out_strict("io.pipe.eof poll_rc=%d revents=%s", pr, pn);

    {
        int kq = kqueue();
        struct kevent ev, got;
        struct timespec ts = { 1, 0 };
        EV_SET(&ev, p[0], EVFILT_READ, EV_ADD, 0, 0, NULL);
        kevent(kq, &ev, 1, NULL, 0, NULL);
        int n = kevent(kq, NULL, 0, &got, 1, &ts);
        out_strict("io.kq.pipe.eof n=%d filter=%s data=%d eof=%d",
                   n == 1, n == 1 && got.filter == EVFILT_READ ? "READ" : "other",
                   n == 1 ? (int)got.data : -1,
                   n == 1 && (got.flags & EV_EOF) ? 1 : 0);
        close(kq);
    }

    {
        int sp[2];
        socketpair(AF_UNIX, SOCK_STREAM, 0, sp);
        int kq = kqueue();
        struct kevent ev, got;
        struct timespec ts = { 1, 0 };
        EV_SET(&ev, sp[0], EVFILT_WRITE, EV_ADD, 0, 0, NULL);
        kevent(kq, &ev, 1, NULL, 0, NULL);
        int n = kevent(kq, NULL, 0, &got, 1, &ts);
        out_strict("io.kq.sock.write n=%d filter=%s data_positive=%d",
                   n == 1, n == 1 && got.filter == EVFILT_WRITE ? "WRITE" : "other",
                   n == 1 && got.data > 0);
        close(kq);
        close(sp[0]);
        close(sp[1]);
    }

    {
        int kq = kqueue();
        struct kevent ev, got;
        struct timespec ts = { 1, 0 };
        EV_SET(&ev, 1, EVFILT_TIMER, EV_ADD, 0, 20, NULL);
        kevent(kq, &ev, 1, NULL, 0, NULL);
        int n = kevent(kq, NULL, 0, &got, 1, &ts);
        out_strict("io.kq.timer n=%d filter=%s", n == 1,
                   n == 1 && got.filter == EVFILT_TIMER ? "TIMER" : "other");
        close(kq);
    }

    {
        int p2[2];
        pipe(p2);
        int kq = kqueue();
        struct kevent ev, got;
        struct timespec ts = { 1, 0 }, zero = { 0, 0 };
        EV_SET(&ev, p2[0], EVFILT_READ, EV_ADD | EV_ONESHOT, 0, 0, NULL);
        kevent(kq, &ev, 1, NULL, 0, NULL);
        write(p2[1], "q", 1);
        int n1 = kevent(kq, NULL, 0, &got, 1, &ts);
        int n2 = kevent(kq, NULL, 0, &got, 1, &zero);
        out_strict("io.kq.oneshot first=%d second=%d", n1 == 1, n2);
        close(kq);
        close(p2[0]);
        close(p2[1]);
    }

    {
        int fd = dup(0);
        close(fd);
        int kq = kqueue();
        struct kevent ev, got;
        struct timespec ts = { 1, 0 };
        EV_SET(&ev, fd, EVFILT_READ, EV_ADD, 0, 0, NULL);
        int n = kevent(kq, &ev, 1, &got, 1, &ts);
        out_strict("io.kq.badfd n=%d error=%d errno=%s",
                   n, n == 1 && (got.flags & EV_ERROR) ? 1 : 0,
                   n == 1 ? errname((int)got.data) : "NONE");
        close(kq);
    }

    {
        int p3[2];
        pipe(p3);
        close(p3[0]);
        struct pollfd bad = { p3[0], POLLIN, 0 };
        int n = poll(&bad, 1, 0);
        char pn2[64];
        pollnames(bad.revents, pn2, sizeof(pn2));
        out_strict("io.poll.nval rc=%d revents=%s", n, pn2);
        close(p3[1]);
    }

    {
        int fd = dup(0);
        close(fd);
        fd_set r;
        struct timeval tv = { 0, 0 };
        FD_ZERO(&r);
        FD_SET(fd, &r);
        int rc = select(fd + 1, &r, NULL, NULL, &tv);
        out_strict("io.select.ebadf rc=%d errno=%s",
                   rc, rc < 0 ? errname(errno) : "NONE");
    }

    {
        double t0 = now_ms();
        int rc = poll(NULL, 0, 100);
        double dt = now_ms() - t0;
        out_strict("io.poll.timeout rc=%d ge_90=%d le_500=%d", rc, dt >= 90.0, dt <= 500.0);
        out_info("io.poll.timeout ms=%.1f", dt);
    }

    {
        struct timeval tv = { 0, 50000 };
        double t0 = now_ms();
        int rc = select(0, NULL, NULL, NULL, &tv);
        double dt = now_ms() - t0;
        out_strict("io.select.timeout rc=%d ge_40=%d le_500=%d", rc, dt >= 40.0, dt <= 500.0);
        out_info("io.select.timeout ms=%.1f", dt);
    }

    {
        int port = 0;
        int l = tcp_listener(&port);
        int kq = kqueue();
        struct kevent ev, got;
        struct timespec ts = { 1, 0 };
        EV_SET(&ev, l, EVFILT_READ, EV_ADD, 0, 0, NULL);
        kevent(kq, &ev, 1, NULL, 0, NULL);
        int c = socket(AF_INET, SOCK_STREAM, 0);
        struct sockaddr_in sa;
        fill_addr(&sa, port);
        connect(c, (struct sockaddr *)&sa, sizeof(sa));
        int n = kevent(kq, NULL, 0, &got, 1, &ts);
        out_strict("io.kq.listen n=%d filter=%s data_ge1=%d",
                   n == 1, n == 1 && got.filter == EVFILT_READ ? "READ" : "other",
                   n == 1 && got.data >= 1);
        close(kq);
        close(c);
        close(l);
    }
}

static void gai_case(const char *label, const char *node, const char *serv,
                     int family, int socktype, int proto, int flags)
{
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = family;
    hints.ai_socktype = socktype;
    hints.ai_protocol = proto;
    hints.ai_flags = flags;
    int rc = getaddrinfo(node, serv, &hints, &res);
    if (rc != 0) {
        out_strict("gai.%s rc=%s", label, gainame(rc));
        if (rc == EAI_SYSTEM)
            out_info("gai.%s system_errno=%s", label, errname(errno));
        return;
    }
    int has4 = 0, has6 = 0, any4 = 0, any6 = 0, n = 0;
    unsigned port = 0;
    char canon[256] = "";
    for (struct addrinfo *ai = res; ai; ai = ai->ai_next) {
        n++;
        if (ai->ai_family == AF_INET) {
            has4 = 1;
            struct sockaddr_in *s4 = (struct sockaddr_in *)ai->ai_addr;
            if (s4->sin_addr.s_addr == htonl(INADDR_ANY)) any4 = 1;
            port = ntohs(s4->sin_port);
        } else if (ai->ai_family == AF_INET6) {
            has6 = 1;
            struct sockaddr_in6 *s6 = (struct sockaddr_in6 *)ai->ai_addr;
            if (IN6_IS_ADDR_UNSPECIFIED(&s6->sin6_addr)) any6 = 1;
            port = ntohs(s6->sin6_port);
        }
        if (ai->ai_canonname && !canon[0])
            snprintf(canon, sizeof(canon), "%s", ai->ai_canonname);
    }
    out_strict("gai.%s rc=0 has4=%d has6=%d port=%u any4=%d any6=%d",
               label, has4, has6, port, any4, any6);
    if (flags & AI_CANONNAME)
        out_strict("gai.%s canon=%s", label, canon);
    out_info("gai.%s n=%d", label, n);
    freeaddrinfo(res);
}

static void gni_case(const char *label, const struct sockaddr *sa,
                     socklen_t salen, int flags)
{
    char host[NI_MAXHOST] = "", serv[NI_MAXSERV] = "";
    int rc = getnameinfo(sa, salen, host, sizeof(host), serv, sizeof(serv), flags);
    if (rc != 0) {
        out_strict("gni.%s rc=%s", label, gainame(rc));
        return;
    }
    out_strict("gni.%s rc=0 host=%s serv=%s", label, host, serv);
}

static void test_getaddrinfo(void)
{
    gai_case("localhost.unspec", "localhost", NULL, AF_UNSPEC, 0, 0, 0);
    gai_case("localhost.v4", "localhost", NULL, AF_INET, SOCK_STREAM, 0, 0);
    gai_case("localhost.v6", "localhost", NULL, AF_INET6, SOCK_STREAM, 0, 0);
    gai_case("localhost.canon", "localhost", NULL, AF_INET, SOCK_STREAM, 0, AI_CANONNAME);
    gai_case("numeric.v4", "127.0.0.1", "80", AF_UNSPEC, SOCK_STREAM, 0, AI_NUMERICHOST);
    gai_case("numeric.v6", "::1", "80", AF_UNSPEC, SOCK_STREAM, 0, AI_NUMERICHOST);
    gai_case("numerichost.name", "localhost", NULL, AF_UNSPEC, 0, 0, AI_NUMERICHOST);
    gai_case("passive.null", NULL, "80", AF_UNSPEC, SOCK_STREAM, 0, AI_PASSIVE);
    gai_case("passive.v4", NULL, "80", AF_INET, SOCK_STREAM, 0, AI_PASSIVE);
    gai_case("null.no_passive", NULL, "80", AF_INET, SOCK_STREAM, 0, 0);
    gai_case("service.http", "localhost", "http", AF_INET, SOCK_STREAM, 0, 0);
    gai_case("service.http.dgram", "localhost", "http", AF_INET, SOCK_DGRAM, 0, 0);
    gai_case("numericserv.bad", "localhost", "http", AF_INET, SOCK_STREAM, 0, AI_NUMERICSERV);
    gai_case("service.bad", "localhost", "bogus-svc-zz", AF_INET, SOCK_STREAM, 0, 0);
    gai_case("service.65536", "localhost", "65536", AF_INET, SOCK_STREAM, 0, 0);
    gai_case("family.bad", "localhost", NULL, 12345, 0, 0, 0);
    gai_case("socktype.bad", "localhost", "80", AF_INET, 12345, 0, 0);
    gai_case("flags.bad", "localhost", "80", AF_INET, SOCK_STREAM, 0, 0x40000000);

    /* environment-dependent family filtering */
    {
        struct addrinfo hints, *res = NULL;
        memset(&hints, 0, sizeof(hints));
        hints.ai_family = AF_UNSPEC;
        hints.ai_flags = AI_ADDRCONFIG;
        int rc = getaddrinfo("localhost", NULL, &hints, &res);
        int has4 = 0, has6 = 0;
        for (struct addrinfo *ai = res; ai; ai = ai->ai_next) {
            if (ai->ai_family == AF_INET) has4 = 1;
            if (ai->ai_family == AF_INET6) has6 = 1;
        }
        out_info("gai.addrconfig rc=%s has4=%d has6=%d", gainame(rc), has4, has6);
        if (res) freeaddrinfo(res);
    }
    /* DNS-dependent: reserved invalid TLD, never a real answer */
    {
        struct addrinfo hints, *res = NULL;
        memset(&hints, 0, sizeof(hints));
        hints.ai_family = AF_INET;
        int rc = getaddrinfo("b15-nonexistent.invalid", NULL, &hints, &res);
        out_info("gai.dns.invalid rc=%s", gainame(rc));
        if (res) freeaddrinfo(res);
    }
}

static void test_getnameinfo(void)
{
    struct sockaddr_in sin;
    struct sockaddr_in6 sin6;
    memset(&sin, 0, sizeof(sin));
    sin.sin_family = AF_INET;
    sin.sin_port = htons(80);
    inet_pton(AF_INET, "127.0.0.1", &sin.sin_addr);
    memset(&sin6, 0, sizeof(sin6));
    sin6.sin6_family = AF_INET6;
    sin6.sin6_port = htons(80);
    inet_pton(AF_INET6, "::1", &sin6.sin6_addr);

    gni_case("v4.numeric", (struct sockaddr *)&sin, sizeof(sin),
             NI_NUMERICHOST | NI_NUMERICSERV);
    gni_case("v4.name", (struct sockaddr *)&sin, sizeof(sin),
             NI_NAMEREQD | NI_NUMERICSERV);
    gni_case("v4.service", (struct sockaddr *)&sin, sizeof(sin), 0);
    gni_case("v6.numeric", (struct sockaddr *)&sin6, sizeof(sin6),
             NI_NUMERICHOST | NI_NUMERICSERV);
    gni_case("v6.name", (struct sockaddr *)&sin6, sizeof(sin6),
             NI_NAMEREQD | NI_NUMERICSERV);
    gni_case("dgram.port53.numeric", (struct sockaddr *)&sin, sizeof(sin),
             NI_NUMERICHOST | NI_NUMERICSERV);

    {
        struct sockaddr sa;
        memset(&sa, 0, sizeof(sa));
        sa.sa_family = AF_UNSPEC;
        gni_case("family.bad", &sa, sizeof(sa), NI_NUMERICHOST);
    }
    {
        /* reverse lookup with no PTR record: DNS-dependent */
        struct sockaddr_in s2;
        memset(&s2, 0, sizeof(s2));
        s2.sin_family = AF_INET;
        inet_pton(AF_INET, "192.0.2.1", &s2.sin_addr);
        char host[NI_MAXHOST];
        int rc = getnameinfo((struct sockaddr *)&s2, sizeof(s2), host, sizeof(host),
                             NULL, 0, NI_NAMEREQD);
        out_info("gni.v4.noptr rc=%s", gainame(rc));
    }
}

static void test_throughput(void)
{
    const size_t total = 16 * 1024 * 1024;
    const size_t chunk = 256 * 1024;
    int port = 0;
    int l = tcp_listener(&port);
    int c = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in sa;
    fill_addr(&sa, port);
    connect(c, (struct sockaddr *)&sa, sizeof(sa));
    int a = accept(l, NULL, NULL);
    if (a < 0) {
        out_strict("perf.tcp setup=0");
        close(c);
        close(l);
        return;
    }
    unsigned char *wbuf = malloc(chunk), *rbuf = malloc(chunk);
    for (size_t i = 0; i < chunk; i++) wbuf[i] = (unsigned char)(i & 0xff);
    double t0 = now_ms();
    pid_t pid = fork();
    if (pid == 0) {
        size_t off = 0;
        while (off < total) {
            size_t n = total - off < chunk ? total - off : chunk;
            ssize_t w = write(c, wbuf, n);
            if (w <= 0) break;
            off += (size_t)w;
        }
        close(c);
        _exit(0);
    }
    size_t got = 0;
    int ok = 1;
    while (got < total) {
        ssize_t r = read(a, rbuf, chunk);
        if (r <= 0) break;
        for (ssize_t i = 0; i < r; i++) {
            if (rbuf[i] != (unsigned char)((got + i) & 0xff)) { ok = 0; break; }
        }
        got += (size_t)r;
    }
    double dt = now_ms() - t0;
    int st = 0;
    waitpid(pid, &st, 0);
    out_strict("perf.tcp bytes=%zu total=%zu content_ok=%d", got, total, ok);
    out_info("perf.tcp ms=%.1f MBps=%.1f", dt,
             dt > 0 ? (got / (1024.0 * 1024.0)) / (dt / 1000.0) : 0.0);
    free(wbuf);
    free(rbuf);
    close(a);
    close(l);

    /* UDP round-trip: send/recv alternating, no queue overflow */
    {
        int u1 = socket(AF_INET, SOCK_DGRAM, 0), u2 = socket(AF_INET, SOCK_DGRAM, 0);
        struct sockaddr_in a1, a2;
        socklen_t sl = sizeof(a1);
        memset(&a1, 0, sizeof(a1));
        a1.sin_family = AF_INET;
        a1.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        bind(u1, (struct sockaddr *)&a1, sizeof(a1));
        getsockname(u1, (struct sockaddr *)&a1, &sl);
        memset(&a2, 0, sizeof(a2));
        a2.sin_family = AF_INET;
        a2.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        bind(u2, (struct sockaddr *)&a2, sizeof(a2));
        sl = sizeof(a2);
        getsockname(u2, (struct sockaddr *)&a2, &sl);
        connect(u1, (struct sockaddr *)&a2, sizeof(a2));
        connect(u2, (struct sockaddr *)&a1, sizeof(a1));
        unsigned char pkt[1024], rpkt[1024];
        for (size_t i = 0; i < sizeof(pkt); i++) pkt[i] = (unsigned char)(i & 0xff);
        int rt = 2000, ok2 = 1;
        double t1 = now_ms();
        for (int i = 0; i < rt; i++) {
            if (send(u1, pkt, sizeof(pkt), 0) != (ssize_t)sizeof(pkt)) { ok2 = 0; break; }
            ssize_t r = recv(u2, rpkt, sizeof(rpkt), 0);
            if (r != (ssize_t)sizeof(rpkt) || memcmp(pkt, rpkt, sizeof(pkt)) != 0) { ok2 = 0; break; }
        }
        double dt2 = now_ms() - t1;
        out_strict("perf.udp rt=%d ok=%d", rt, ok2);
        out_info("perf.udp ms=%.1f pps=%.0f", dt2, dt2 > 0 ? rt / (dt2 / 1000.0) : 0.0);
        close(u1);
        close(u2);
    }
}

static int check_golden(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) {
        printf("B15-CHECK FAIL cannot open %s\n", path);
        return 1;
    }
    char exp[STRICT_MAX][256];
    int nexp = 0;
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        size_t l = strlen(line);
        while (l && (line[l - 1] == '\n' || line[l - 1] == '\r')) line[--l] = 0;
        if (strncmp(line, "B15 ", 4) != 0) continue;
        if (nexp < STRICT_MAX) snprintf(exp[nexp++], sizeof(exp[0]), "%s", line + 4);
    }
    fclose(f);
    int bad = 0;
    int n = nexp > g_nstrict ? nexp : g_nstrict;
    for (int i = 0; i < n; i++) {
        const char *e = i < nexp ? exp[i] : "<missing>";
        const char *g = i < g_nstrict ? g_strict[i] : "<missing>";
        if (strcmp(e, g) != 0) {
            printf("B15-DIFF %d expected=[%s] got=[%s]\n", i, e, g);
            bad++;
        }
    }
    if (bad) {
        printf("B15-CHECK FAIL diffs=%d golden=%d got=%d\n", bad, nexp, g_nstrict);
        return 1;
    }
    printf("B15-CHECK PASS n=%d\n", nexp);
    return 0;
}

int main(int argc, char **argv)
{
    const char *golden = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--check") == 0 && i + 1 < argc)
            golden = argv[++i];
    }
    test_sockopts();
    test_connect();
    test_io_events();
    test_getaddrinfo();
    test_getnameinfo();
    test_throughput();
    if (golden) return check_golden(golden);
    return 0;
}
