/*
 * B8 TLS probe: drive our Security framework's SecureTransport client the way
 * libcurl does and print every step's OSStatus. Runs twice: non-blocking
 * socket with errSSLWouldBlock retries, then a blocking socket, then a
 * chunked round whose callbacks report every short transfer as
 * errSSLWouldBlock with the byte count set (libcurl's contract).
 * Usage: B8-tlsprobe [host [port]].
 */
#include <arpa/inet.h>
#include "sec_test_isolate.h"
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include <pthread.h>
#include "Security.h"

static int g_fd = -1;
static size_t g_chunk = 0;

/* libcurl's SecureTransport callbacks report a short transfer as
 * errSSLWouldBlock with the byte count set. g_chunk additionally caps each
 * request so short transfers are deterministic. */
static OSStatus rd(const void *conn, void *data, size_t *len) {
    (void)conn;
    size_t orig = *len;
    size_t req = (g_chunk && orig > g_chunk) ? g_chunk : orig;
    ssize_t r = read(g_fd, data, req);
    if (r < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) { *len = 0; return errSSLWouldBlock; }
        printf("B8-TLS read errno=%d\n", errno);
        *len = 0;
        return errSSLClosedAbort;
    }
    if (r == 0) { *len = 0; return errSSLClosedGraceful; }
    *len = (size_t)r;
    return (size_t)r < orig ? errSSLWouldBlock : 0;
}

static OSStatus wr(const void *conn, const void *data, size_t *len) {
    (void)conn;
    size_t orig = *len;
    size_t req = (g_chunk && orig > g_chunk) ? g_chunk : orig;
    ssize_t r = write(g_fd, data, req);
    if (r < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) { *len = 0; return errSSLWouldBlock; }
        printf("B8-TLS write errno=%d\n", errno);
        *len = 0;
        return errSSLClosedAbort;
    }
    *len = (size_t)r;
    return (size_t)r < orig ? errSSLWouldBlock : 0;
}

static int one(const char *host, int port, int nonblock, size_t chunk) {
    g_chunk = chunk;
    printf("B8-TLS start nonblock=%d chunk=%zu\n", nonblock, chunk);
    struct addrinfo hints, *ai = NULL;
    char ps[8];
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    snprintf(ps, sizeof ps, "%d", port);
    {
        int tries = 0;
        while (getaddrinfo(host, ps, &hints, &ai) != 0 || !ai) {
            if (++tries >= 6) {
                printf("B8-TLS resolve failed host=%s\n", host);
                return 2;
            }
            printf("B8-TLS resolve-retry=%d host=%s\n", tries, host);
            sleep(1);
        }
    }
    g_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (g_fd < 0) { printf("B8-TLS socket errno=%d\n", errno); return 2; }
    if (connect(g_fd, ai->ai_addr, ai->ai_addrlen) != 0) {
        printf("B8-TLS connect errno=%d nonblock=%d\n", errno, nonblock);
        close(g_fd);
        return 2;
    }
    if (nonblock) {
        int fl = fcntl(g_fd, F_GETFL, 0);
        fcntl(g_fd, F_SETFL, fl | O_NONBLOCK);
    }
    SSLContextRef c = SSLCreateContext(NULL, kSSLClientSide, kSSLStreamType);
    if (!c) { printf("B8-TLS no-context\n"); close(g_fd); return 2; }
    SSLSetIOFuncs(c, rd, wr);
    SSLSetConnection(c, NULL);
    SSLSetProtocolVersionMin(c, kTLSProtocol1);
    SSLSetProtocolVersionMax(c, kTLSProtocol13);
    SSLSetPeerDomainName(c, host, strlen(host));
    SSLSetSessionOption(c, kSSLSessionOptionBreakOnServerAuth, true);
    {
        size_t nc = 0;
        SSLGetNumberSupportedCiphers(c, &nc);
        SSLCipherSuite *list = malloc(nc * sizeof(SSLCipherSuite));
        if (list) {
            SSLGetSupportedCiphers(c, list, &nc);
            SSLSetEnabledCiphers(c, list, nc);
            free(list);
        }
    }
    {
        CFStringRef ps1 = CFStringCreateWithCString(NULL, "http/1.1", kCFStringEncodingUTF8);
        CFArrayRef arr = CFArrayCreate(NULL, (const void **)&ps1, 1, &kCFTypeArrayCallBacks);
        SSLSetALPNProtocols(c, arr);
        CFRelease(arr);
        CFRelease(ps1);
    }
    OSStatus st = 0;
    int rounds = 0;
    for (int i = 0; i < 20000; i++) {
        st = SSLHandshake(c);
        rounds++;
        if (st == 0) break;
        if (st == errSSLWouldBlock) {
            if (rounds <= 3) printf("B8-TLS round=%d wouldblock\n", rounds);
            usleep(1000);
            continue;
        }
        printf("B8-TLS round=%d st=%d\n", rounds, (int)st);
        break;
    }
    printf("B8-TLS nonblock=%d chunk=%zu handshake st=%d rounds=%d\n", nonblock, chunk, (int)st, rounds);
    if (st == 0) {
        SSLCipherSuite cs = 0;
        SSLProtocol pv = 0;
        SSLGetNegotiatedCipher(c, &cs);
        SSLGetNegotiatedProtocolVersion(c, &pv);
        printf("B8-TLS nonblock=%d cipher=0x%x proto=%d\n", nonblock, (unsigned)cs, (int)pv);
        {
            SecTrustRef trust = NULL;
            OSStatus ts = SSLCopyPeerTrust(c, &trust);
            printf("B8-TLS trust=%d\n", (int)ts);
            if (ts == 0 && trust) {
                SecTrustResultType res = kSecTrustResultInvalid;
                OSStatus es = SecTrustEvaluate(trust, &res);
                printf("B8-TLS eval=%d result=%d\n", (int)es, (int)res);
                CFRelease(trust);
            }
        }
        const char *req = "GET / HTTP/1.0\r\nHost: b8.example\r\n\r\n";
        size_t w = 0;
        OSStatus ws = SSLWrite(c, req, strlen(req), &w);
        int got = 0;
        for (int i = 0; i < 2000 && !got; i++) {
            char buf[2048];
            size_t n = 0;
            OSStatus rs = SSLRead(c, buf, sizeof buf, &n);
            if (n > 0) {
                buf[n < sizeof buf ? n : sizeof buf - 1] = 0;
                printf("B8-TLS nonblock=%d first=%.24s\n", nonblock, buf);
                got = 1;
                break;
            }
            if (rs == errSSLWouldBlock) { usleep(1000); continue; }
            printf("B8-TLS nonblock=%d read st=%d\n", nonblock, (int)rs);
            break;
        }
        if (!got) printf("B8-TLS nonblock=%d no-response write=%d\n", nonblock, (int)ws);
    }
    SSLClose(c);
    CFRelease(c);
    close(g_fd);
    return st == 0 ? 0 : 1;
}

struct rt_arg { const char *host; int rc; int n; int fam; };

static void *rt_thread(void *p) {
    struct rt_arg *a = (struct rt_arg *)p;
    struct addrinfo hints, *ai = NULL;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    a->rc = getaddrinfo(a->host, "443", &hints, &ai);
    a->n = 0;
    a->fam = -1;
    for (struct addrinfo *cur = ai; cur; cur = cur->ai_next) {
        if (a->n == 0) a->fam = cur->ai_family;
        a->n++;
    }
    if (ai) freeaddrinfo(ai);
    return NULL;
}

static int resolve_thread_probe(int argc, char **argv) {
    int ok = 1;
    for (int i = 2; i < argc; i++) {
        struct rt_arg a;
        pthread_t th;
        memset(&a, 0, sizeof a);
        a.host = argv[i];
        a.rc = -1;
        if (pthread_create(&th, NULL, rt_thread, &a) != 0) {
            printf("B8-RESOLVE-THREAD %s create=fail\n", a.host);
            ok = 0;
            continue;
        }
        pthread_join(th, NULL);
        printf("B8-RESOLVE-THREAD %s rc=%d n=%d fam=%d\n", a.host, a.rc, a.n, a.fam);
        if (a.rc != 0 || a.n == 0) ok = 0;
    }
    if (ok) printf("B8-RESOLVE-THREAD-OK\n");
    return ok ? 0 : 1;
}

static int resolve_probe(int argc, char **argv) {
    int ok = 1;
    for (int i = 2; i < argc; i++) {
        struct addrinfo hints, *ai = NULL;
        memset(&hints, 0, sizeof hints);
        hints.ai_family = AF_UNSPEC;
        hints.ai_socktype = SOCK_STREAM;
        int rc = getaddrinfo(argv[i], "443", &hints, &ai);
        int n = 0, fam = -1;
        for (struct addrinfo *a = ai; a; a = a->ai_next) {
            if (n == 0) fam = a->ai_family;
            n++;
        }
        printf("B8-RESOLVE %s rc=%d n=%d fam=%d\n", argv[i], rc, n, fam);
        if (rc != 0 || n == 0) ok = 0;
        if (ai) freeaddrinfo(ai);
    }
    if (ok) printf("B8-RESOLVE-OK\n");
    return ok ? 0 : 1;
}

int main(int argc, char **argv) { sec_test_disable_ui();
    if (argc > 2 && strcmp(argv[1], "--resolve") == 0) return resolve_probe(argc, argv);
    if (argc > 2 && strcmp(argv[1], "--resolve-thread") == 0) return resolve_thread_probe(argc, argv);
    const char *host = argc > 1 ? argv[1] : "example.com";
    int port = argc > 2 ? atoi(argv[2]) : 443;
    int rc1 = one(host, port, 1, 0);
    int rc2 = one(host, port, 0, 0);
    int rc3 = one(host, port, 1, 777);
    printf("B8-TLS done rc-nonblock=%d rc-block=%d rc-chunked=%d\n", rc1, rc2, rc3);
    if (rc1 == 0 && rc2 == 0 && rc3 == 0) {
        printf("B8-TLS-CURL-LIKE-OK\n");
        return 0;
    }
    return 1;
}
