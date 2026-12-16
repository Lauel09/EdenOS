#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#include "sec_test_isolate.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <termios.h>
#include <poll.h>

static int g_stdio = 0;
static int g_rfd = -1, g_wfd = -1;
static struct termios g_saved_tio2;
static int g_have_tio2 = 0;
static struct termios g_saved_tio;
static int g_have_tio = 0;

/* reliable RX framing: probe requests "RR <off>\n", driver answers
 * "RX <off> <hex> <ck>\n" ("RE <off>" ends the stream); bad or missing
 * frames are simply re-requested. Offsets, not chunks: a reply may be
 * any length. */
static unsigned char g_rxb[512];
static size_t g_rxn = 0, g_rxi = 0;
static unsigned long g_off = 0;
static char g_line[1024];
static size_t g_llen = 0;

static unsigned ck8(const unsigned char *p, size_t n, unsigned long off) {
    unsigned s = off & 0xff;
    for (size_t i = 0; i < n; i++) s = (s + p[i]) & 0xff;
    return s;
}
static int hexval(int c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
static int stdio_getc(void) {
    unsigned char c;
    ssize_t r;
    do { r = read(g_rfd, &c, 1); } while (r < 0 && errno == EINTR);
    return r == 1 ? c : -1;
}
static int g_saved_fl = -1;
static int stdio_getc_to(int ms) {
    if (g_rfd >= 0 && g_saved_fl < 0) {
        int fl = fcntl(g_rfd, F_GETFL);
        if (fl >= 0) {
            g_saved_fl = fl;
            fcntl(g_rfd, F_SETFL, fl | O_NONBLOCK);
        }
    }
    int waited = 0;
    for (;;) {
        unsigned char c;
        ssize_t r = read(g_rfd, &c, 1);
        if (r == 1) return c;
        if (r == 0) return -1;
        if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) return -1;
        if (waited >= ms) return -2;
        usleep(5000);
        waited += 5;
    }
}
static int stdio_puts(const char *s) {
    size_t n = strlen(s), off = 0;
    while (off < n) {
        ssize_t w = write(g_wfd, s + off, n - off);
        if (w <= 0) return -1;
        off += (size_t)w;
    }
    return 0;
}
static OSStatus stdio_fill(void) {
    char req[32];
    int timeouts = 0;
    snprintf(req, sizeof req, "RR %lu\n", g_off);
    if (stdio_puts(req) != 0) return errSSLClosedAbort;
    for (;;) {
        int ch = stdio_getc_to(3000);
        if (ch == -2) {
            if (++timeouts > 90) return errSSLClosedAbort;
            if (stdio_puts(req) != 0) return errSSLClosedAbort;
            continue;
        }
        if (ch < 0) return errSSLClosedAbort;
        if (ch != '\n') {
            if (g_llen < sizeof g_line - 1) g_line[g_llen++] = (char)ch;
            continue;
        }
        g_line[g_llen] = 0;
        g_llen = 0;
        unsigned long off = 0;
        unsigned sum = 0;
        int nread = 0;
        if (sscanf(g_line, "RE %lu", &off) == 1) {
            if (off == g_off) return errSSLClosedNoNotify;
            continue;
        }
        if (strcmp(g_line, "AB") == 0) return errSSLClosedAbort;
        int want = 0;
        if (sscanf(g_line, "RX %lu %n", &off, &nread) == 1 && nread > 0 && off == g_off) {
            want = 1;
            const char *hp = g_line + nread;
            size_t hl = 0, cap = sizeof g_rxb;
            int ok = 1;
            while (hp[hl] && hp[hl] != ' ') hl++;
            if (hl % 2 == 0 && hl / 2 <= cap && hl && sscanf(hp + hl + 1, "%x", &sum) == 1) {
                size_t n = hl / 2;
                for (size_t i = 0; i < n; i++) {
                    int hi = hexval(hp[2 * i]), lo = hexval(hp[2 * i + 1]);
                    if (hi < 0 || lo < 0) { ok = 0; break; }
                    g_rxb[i] = (unsigned char)((hi << 4) | lo);
                }
                if (ok && ck8(g_rxb, n, off) == sum) {
                    g_rxn = n; g_rxi = 0; g_off += n;
                    return 0;
                }
            }
        }
        if (want && stdio_puts(req) != 0) return errSSLClosedAbort;
    }
}
static OSStatus rd(const void *conn, void *data, size_t *len) {
    if (g_stdio) {
        while (g_rxi >= g_rxn) {
            OSStatus st = stdio_fill();
            if (st) { *len = 0; return st; }
        }
        size_t n = g_rxn - g_rxi;
        if (n > *len) n = *len;
        memcpy(data, g_rxb + g_rxi, n);
        g_rxi += n;
        *len = n;
        return 0;
    }
    int fd = (int)(intptr_t)conn;
    ssize_t r = recv(fd, data, *len, 0);
    if (r < 0) { if (errno == EAGAIN || errno == EWOULDBLOCK) { *len = 0; return errSSLWouldBlock; } *len = 0; return errSSLClosedAbort; }
    if (r == 0) { *len = 0; return errSSLClosedNoNotify; }
    *len = (size_t)r;
    return 0;
}
static OSStatus wr(const void *conn, const void *data, size_t *len) {
    int fd = (int)(intptr_t)conn;
    if (g_stdio) {
        /* guest serial TX is 7-bit: frame client TLS bytes as hex text */
        const unsigned char *p = data;
        size_t n = *len, off = 0;
        static const char hx[] = "0123456789abcdef";
        while (off < n) {
            size_t take = n - off > 200 ? 200 : n - off;
            char line[8 + 400 + 2];
            size_t l = 0;
            memcpy(line, "TX ", 3); l = 3;
            for (size_t i = 0; i < take; i++) {
                line[l++] = hx[p[off + i] >> 4];
                line[l++] = hx[p[off + i] & 15];
            }
            line[l++] = '\n';
            size_t done = 0;
            while (done < l) {
                ssize_t w = write(g_wfd, line + done, l - done);
                if (w <= 0) { *len = off; return errSSLClosedAbort; }
                done += (size_t)w;
            }
            off += take;
        }
        *len = n;
        return 0;
    }
    ssize_t r = send(fd, data, *len, 0);
    if (r < 0) { if (errno == EAGAIN || errno == EWOULDBLOCK) { *len = 0; return errSSLWouldBlock; } *len = 0; return errSSLClosedAbort; }
    *len = (size_t)r;
    return 0;
}
static unsigned long fnv(const unsigned char *p, size_t n) {
    unsigned long h = 1469598103934665603UL;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211UL; }
    return h;
}
static int http_done(const unsigned char *p, size_t n) {
    const char *s = (const char *)p;
    const char *h = strstr(s, "\r\n\r\n");
    if (!h) return 0;
    size_t hlen = (size_t)(h - s) + 4;
    const char *cl = strstr(s, "Content-Length:");
    if (!cl || cl > h) return 1;
    long want = strtol(cl + 15, NULL, 10);
    return want < 0 || n >= hlen + (size_t)want;
}
static void stdio_end(void) {
    if (g_saved_fl >= 0) fcntl(g_rfd, F_SETFL, g_saved_fl);
    if (g_have_tio) tcsetattr(g_rfd, TCSANOW, &g_saved_tio);
    if (g_have_tio2) tcsetattr(1, TCSANOW, &g_saved_tio2);
    printf("B4-STDIO-END\n");
    fflush(stdout);
}
int main(int argc, char **argv) { sec_test_disable_ui();
    int stdio = argc > 1 && strcmp(argv[1], "--stdio") == 0;
    if (!stdio && argc < 3) { printf("usage: %s <ip> <port> | --stdio\n", argv[0]); return 2; }
    int fd;
    if (stdio) {
        fd = 0;
        if (!isatty(fd)) {
            int t = open("/dev/tty", O_RDWR);
            if (t >= 0) fd = t;
            printf("B4-STDIO-FD2 tty=%d fd=%d\n", isatty(fd), fd);
        }
        int rc0 = -1, rc1 = -1;
        int got0 = tcgetattr(fd, &g_saved_tio) == 0;
        int got1 = tcgetattr(1, &g_saved_tio2) == 0;
        if (got0) {
            struct termios t = g_saved_tio;
            cfmakeraw(&t);
            rc0 = tcsetattr(fd, TCSANOW, &t);
            g_have_tio = 1;
        }
        if (got1) {
            struct termios t2 = g_saved_tio2;
            cfmakeraw(&t2);
            rc1 = tcsetattr(1, TCSANOW, &t2);
            g_have_tio2 = 1;
        }
        printf("B4-STDIO-FDS tty0=%d tty1=%d raw0=%d raw1=%d\n",
               isatty(0), isatty(1), rc0, rc1);
        printf("B4-STDIO-BEGIN\n");
        fflush(stdout);
        g_rfd = fd;
        int fl = fcntl(fd, F_GETFL);
        g_wfd = (fl >= 0 && (fl & O_ACCMODE) != O_RDONLY) ? fd : 1;
        g_stdio = 1;
    } else {
    const char *ip = argv[1];
    int port = atoi(argv[2]);
    fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) { printf("socket=FAIL\n"); return 1; }
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof sa);
    sa.sin_family = AF_INET;
    sa.sin_port = htons((uint16_t)port);
    if (inet_pton(AF_INET, ip, &sa.sin_addr) != 1) {
        struct addrinfo hints, *res = NULL;
        memset(&hints, 0, sizeof hints);
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_STREAM;
        if (getaddrinfo(ip, NULL, &hints, &res) != 0 || !res) { printf("addr=FAIL\n"); return 1; }
        sa.sin_addr = ((struct sockaddr_in *)res->ai_addr)->sin_addr;
        freeaddrinfo(res);
    }
    if (connect(fd, (struct sockaddr *)&sa, sizeof sa) != 0) { printf("connect=FAIL errno=%d\n", errno); return 1; }
    printf("connect=OK\n");
    }
    SSLContextRef ctx = SSLCreateContext(kCFAllocatorDefault, kSSLClientSide, kSSLStreamType);
    if (!ctx) { if (stdio) stdio_end(); printf("ctx=NULL\n"); return 1; }
    if (argc > 3) {
        SSLCipherSuite forced = (SSLCipherSuite)strtoul(argv[3], NULL, 16);
        if (SSLSetEnabledCiphers(ctx, &forced, 1) != 0) { printf("forcecipher=FAIL\n"); return 1; }
        printf("forcecipher=%04x\n", forced);
    }
    SSLSetIOFuncs(ctx, rd, wr);
    SSLSetConnection(ctx, (SSLConnectionRef)(intptr_t)fd);
    SSLSetPeerDomainName(ctx, "localhost", 9);
    SSLSetEnableCertVerify(ctx, false);
    CFArrayRef alpnArr = CFArrayCreate(kCFAllocatorDefault, (const void *[]){CFSTR("http/1.1")}, 1, &kCFTypeArrayCallBacks);
    SSLSetALPNProtocols(ctx, alpnArr);
    OSStatus st = 0;
    int tries = 0;
    do {
        st = SSLHandshake(ctx);
        if (st == errSSLWouldBlock && ++tries < 100000) usleep(1000);
    } while (st == errSSLWouldBlock && tries < 100000);
    printf("hs.status=%ld\n", (long)st);
    if (st != 0) { if (stdio) stdio_end(); return 1; }
    SSLCipherSuite cipher = 0;
    SSLGetNegotiatedCipher(ctx, &cipher);
    printf("cipher=%04x\n", cipher);
    SSLProtocol pv = 0;
    SSLGetNegotiatedProtocolVersion(ctx, &pv);
    printf("proto=%ld\n", (long)pv);
    CFArrayRef sel = NULL;
    if (SSLCopyALPNProtocols(ctx, &sel) == 0 && sel && CFArrayGetCount(sel) > 0) {
        CFTypeRef item = CFArrayGetValueAtIndex(sel, 0);
        if (CFGetTypeID(item) == CFStringGetTypeID()) { char bb[256] = ""; CFStringGetCString((CFStringRef)item, bb, sizeof bb, kCFStringEncodingUTF8); printf("alpn=%s\n", bb); }
        else { CFDataRef d = (CFDataRef)item; printf("alpn=%.*s\n", (int)CFDataGetLength(d), CFDataGetBytePtr(d)); }
        CFRelease(sel);
    } else {
        printf("alpn=\n");
        if (sel) CFRelease(sel);
    }
    SecTrustRef trust = NULL;
    if (SSLCopyPeerTrust(ctx, &trust) == 0 && trust) {
        printf("peercerts=%ld\n", (long)SecTrustGetCertificateCount(trust));
        CFRelease(trust);
    } else {
        printf("peercerts=-1\n");
    }
    const char *req = "GET / HTTP/1.0\r\nHost: localhost\r\n\r\n";
    size_t processed = 0;
    st = SSLWrite(ctx, req, strlen(req), &processed);
    printf("write.status=%ld n=%zu\n", (long)st, processed);
    if (st != 0) { if (stdio) stdio_end(); return 1; }
    uint8_t buf[8192];
    size_t total = 0;
    unsigned char all[65536];
    size_t alllen = 0;
    for (int iter = 0; iter < 100; iter++) {
        size_t n = 0;
        st = SSLRead(ctx, buf, sizeof buf, &n);
        if (n && alllen + n <= sizeof all) { memcpy(all + alllen, buf, n); alllen += n; }
        total += n;
        if (alllen && http_done(all, alllen)) break;
        if (st == errSSLClosedGraceful || st == errSSLClosedNoNotify) break;
        if (st == errSSLWouldBlock) { usleep(1000); continue; }
        if (st != 0) break;
        if (n == 0) break;
    }
    printf("read.total=%zu\n", total);
    all[alllen] = 0;
    char *eol = strstr((char *)all, "\r\n");
    printf("statusline=%.*s\n", eol ? (int)(eol - (char *)all) : (int)alllen, all);
    printf("bodyhash=%lu\n", fnv(all, alllen));
    printf("done\n");
    if (stdio) stdio_end();
    return 0;
}
