/* SPDX-License-Identifier: MPL-2.0 */
/* HB-P8-NET-4-urlsession-probe.m — Host macOS + Dual-Arch EdenOS verification probe for P8-NET-4:
 *   - libcurl 8.x feature flags (HTTP2, HTTP3, LIBZ, ZSTD, ASYNCHDNS)
 *   - NSURLSessionDataTask custom headers (Authorization + X-Custom-Eden), HTTP/1.1, TLS 1.3 + HTTP/2 (h2) multiplexing, HTTP/3 (h3 QUIC)
 *   - CFReadStreamCreateForHTTPRequest custom headers + auto-redirect
 *   - NSHTTPCookieStorage SQLite persistence across process restart
 *   - NSURLCredentialStorage SecItem Keychain persistence across process restart
 *   - NSURLCache Cache-Control: max-age=60, ETag/If-None-Match 304 Not Modified, removeAllCachedResponses
 *   - NSURLSessionWebSocketTask custom upgrade headers + text & binary echo (TLS WSS on EdenOS, WS on host)
 *   - CFNetworkCopySystemProxySettings / CFNetworkCopyProxiesForURL / PAC + NSURLSession HTTP proxy routing
 *   - CFNetServices (CFNetServiceCreate / register / browser / monitor) smoke
 */

#import <Foundation/Foundation.h>
#import <Foundation/NSURLProtectionSpace.h>
#import <Foundation/NSURLCredential.h>
#import <Foundation/NSURLCredentialStorage.h>
#import <Foundation/NSURLAuthenticationChallenge.h>
#import <Foundation/NSURLCache.h>
#import <CFNetwork/CFNetwork.h>
#import <Security/Security.h>
#import <SystemConfiguration/SystemConfiguration.h>
#import <CommonCrypto/CommonDigest.h>

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

#if defined(__EDENOS__) || defined(__RAVYNOS__)
#include <curl/curl.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rand.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>
#include <nghttp2/nghttp2.h>
#include <ngtcp2/ngtcp2.h>
#include <ngtcp2/ngtcp2_crypto.h>
#include <ngtcp2/ngtcp2_crypto_ossl.h>
#include <nghttp3/nghttp3.h>

#ifndef NSURLCredentialPersistenceNone
enum {
    NSURLCredentialPersistenceNone = 0,
    NSURLCredentialPersistenceForSession = 1,
    NSURLCredentialPersistencePermanent = 2,
    NSURLCredentialPersistenceSynchronizable = 3
};
#endif
#ifndef NSURLAuthenticationMethodHTTPBasic
#define NSURLAuthenticationMethodHTTPBasic @"NSURLAuthenticationMethodHTTPBasic"
#endif
#endif

static int g_fails = 0;

static NSString *loopback_url(NSString *scheme, uint16_t port, NSString *path) {
    return [NSString stringWithFormat:@"%@:/" "/127.0.0.1:%u%@", scheme, port, path];
}

static void check(const char *name, BOOL ok, const char *detail) {
    if (ok) {
        printf("PASS: %s%s%s\n", name, detail ? " — " : "", detail ? detail : "");
    } else {
        printf("FAIL: %s%s%s\n", name, detail ? " — " : "", detail ? detail : "");
        g_fails++;
    }
    fflush(stdout);
}

/* ============================================================================
 * Permissive ServerTrust Delegate for Ephemeral Localhost Self-Signed Certs
 * ============================================================================ */

@interface P8TrustDelegate : NSObject <NSURLSessionDelegate, NSURLSessionTaskDelegate>
@end

@implementation P8TrustDelegate
- (void)URLSession:(NSURLSession *)session
              task:(NSURLSessionTask *)task
didReceiveChallenge:(NSURLAuthenticationChallenge *)challenge
 completionHandler:(void (^)(NSURLSessionAuthChallengeDisposition, NSURLCredential *))completionHandler {
    (void)session; (void)task;
    if ([[[challenge protectionSpace] authenticationMethod] isEqualToString:NSURLAuthenticationMethodServerTrust]) {
        SecTrustRef tr = [[challenge protectionSpace] serverTrust];
        NSURLCredential *cred = tr ? [NSURLCredential credentialForTrust:tr] : nil;
        completionHandler(NSURLSessionAuthChallengeUseCredential, cred);
    } else {
        completionHandler(NSURLSessionAuthChallengePerformDefaultHandling, nil);
    }
}
- (void)URLSession:(NSURLSession *)session
didReceiveChallenge:(NSURLAuthenticationChallenge *)challenge
 completionHandler:(void (^)(NSURLSessionAuthChallengeDisposition, NSURLCredential *))completionHandler {
    NSURLSessionTask *noTask = nil;
    [self URLSession:session task:noTask didReceiveChallenge:challenge completionHandler:completionHandler];
}
@end

/* ============================================================================
 * Helpers: Ephemeral TCP Loopback Bind & Header Parsing
 * ============================================================================ */

static int bind_loopback_tcp(uint16_t *out_port) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    sa.sin_port = 0;
    if (bind(fd, (struct sockaddr *)&sa, sizeof(sa)) != 0 || listen(fd, 32) != 0) {
        close(fd);
        return -1;
    }
    socklen_t sl = sizeof(sa);
    getsockname(fd, (struct sockaddr *)&sa, &sl);
    *out_port = ntohs(sa.sin_port);
    return fd;
}

static const char *find_header_val(const char *req, const char *name, char *buf, size_t bufsz) {
    buf[0] = '\0';
    size_t nlen = strlen(name);
    const char *p = strstr(req, "\r\n");
    while (p) {
        p += 2;
        if (p[0] == '\r' && p[1] == '\n') break;
        const char *eol = strstr(p, "\r\n");
        if (!eol) break;
        if ((size_t)(eol - p) > nlen + 1 && strncasecmp(p, name, nlen) == 0 && p[nlen] == ':') {
            const char *v = p + nlen + 1;
            while (v < eol && (*v == ' ' || *v == '\t')) v++;
            size_t vl = (size_t)(eol - v);
            if (vl >= bufsz) vl = bufsz - 1;
            memcpy(buf, v, vl);
            buf[vl] = '\0';
            return buf;
        }
        p = eol;
    }
    return buf;
}

/* ============================================================================
 * Server 1: Plain HTTP/1.1 Loopback Test Server (works on macOS + EdenOS)
 * ============================================================================ */

static volatile int g_http_stop = 0;
static int g_http_listen_fd = -1;
static uint16_t g_http_port = 0;
static int g_cache_hits = 0;
static int g_etag_304_hits = 0;

static void handle_http1_client(int cfd) {
    char req[8192];
    ssize_t n = recv(cfd, req, sizeof(req) - 1, 0);
    if (n <= 0) { close(cfd); return; }
    req[n] = '\0';

    char method[16] = {0}, path[256] = {0};
    sscanf(req, "%15s %255s", method, path);

    char auth[256], custom[256], cookie[512], inm[256];
    find_header_val(req, "Authorization", auth, sizeof(auth));
    find_header_val(req, "X-Custom-Eden", custom, sizeof(custom));
    find_header_val(req, "Cookie", cookie, sizeof(cookie));
    find_header_val(req, "If-None-Match", inm, sizeof(inm));

    char resp[4096];
    int rlen = 0;

    if (strcmp(path, "/echo") == 0) {
        char body[1024];
        int blen = snprintf(body, sizeof(body), "AUTH=%s;CUSTOM=%s;COOKIE=%s", auth, custom, cookie);
        rlen = snprintf(resp, sizeof(resp),
            "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nX-Server-Echo: yes\r\nContent-Length: %d\r\nConnection: close\r\n\r\n%s",
            blen, body);
    } else if (strcmp(path, "/redir") == 0) {
        rlen = snprintf(resp, sizeof(resp),
            "HTTP/1.1 302 Found\r\nLocation: http:/" "/127.0.0.1:%u/redir-target\r\nContent-Length: 0\r\nConnection: close\r\n\r\n",
            g_http_port);
    } else if (strcmp(path, "/redir-target") == 0) {
        char body[1024];
        int blen = snprintf(body, sizeof(body), "REDIR_OK;AUTH=%s;CUSTOM=%s", auth, custom);
        rlen = snprintf(resp, sizeof(resp),
            "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: %d\r\nConnection: close\r\n\r\n%s",
            blen, body);
    } else if (strcmp(path, "/set-cookie") == 0) {
        const char *body = "COOKIE_SET";
        rlen = snprintf(resp, sizeof(resp),
            "HTTP/1.1 200 OK\r\nSet-Cookie: eden_sess=p8net4_val; Path=/; Max-Age=3600\r\nContent-Type: text/plain\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n%s",
            strlen(body), body);
    } else if (strcmp(path, "/check-cookie") == 0) {
        char body[512];
        int blen = snprintf(body, sizeof(body), "COOKIE=%s", cookie);
        rlen = snprintf(resp, sizeof(resp),
            "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: %d\r\nConnection: close\r\n\r\n%s",
            blen, body);
    } else if (strcmp(path, "/basic-auth") == 0) {
        if (strstr(auth, "YWxpY2U6czNjcjN0") != NULL) {
            const char *body = "AUTH_OK";
            rlen = snprintf(resp, sizeof(resp),
                "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n%s",
                strlen(body), body);
        } else {
            const char *body = "UNAUTHORIZED";
            rlen = snprintf(resp, sizeof(resp),
                "HTTP/1.1 401 Unauthorized\r\nWWW-Authenticate: Basic realm=\"EdenTest\"\r\nContent-Type: text/plain\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n%s",
                strlen(body), body);
        }
    } else if (strcmp(path, "/cache-maxage") == 0) {
        int c = __sync_add_and_fetch(&g_cache_hits, 1);
        char body[64];
        int blen = snprintf(body, sizeof(body), "COUNT=%d", c);
        rlen = snprintf(resp, sizeof(resp),
            "HTTP/1.1 200 OK\r\nCache-Control: max-age=60\r\nContent-Type: text/plain\r\nContent-Length: %d\r\nConnection: close\r\n\r\n%s",
            blen, body);
    } else if (strcmp(path, "/cache-etag") == 0) {
        if (strstr(inm, "v1-eden") != NULL) {
            __sync_add_and_fetch(&g_etag_304_hits, 1);
            rlen = snprintf(resp, sizeof(resp),
                "HTTP/1.1 304 Not Modified\r\nETag: \"v1-eden\"\r\nCache-Control: no-cache\r\nConnection: close\r\n\r\n");
        } else {
            const char *body = "ETAG_BODY_V1";
            rlen = snprintf(resp, sizeof(resp),
                "HTTP/1.1 200 OK\r\nETag: \"v1-eden\"\r\nCache-Control: no-cache\r\nContent-Type: text/plain\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n%s",
                strlen(body), body);
        }
    } else {
        const char *body = "DIRECT_OK";
        rlen = snprintf(resp, sizeof(resp),
            "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n%s",
            strlen(body), body);
    }

    if (rlen > 0) send(cfd, resp, (size_t)rlen, 0);
    close(cfd);
}

static void *http1_server_thread(void *arg) {
    (void)arg;
    while (!g_http_stop) {
        struct pollfd pfd = { .fd = g_http_listen_fd, .events = POLLIN };
        if (poll(&pfd, 1, 100) <= 0) continue;
        int cfd = accept(g_http_listen_fd, NULL, NULL);
        if (cfd >= 0) handle_http1_client(cfd);
    }
    return NULL;
}

/* ============================================================================
 * Server 2: Local HTTP Proxy Server (works on macOS + EdenOS)
 * ============================================================================ */

static volatile int g_proxy_stop = 0;
static int g_proxy_listen_fd = -1;
static uint16_t g_proxy_port = 0;
static volatile int g_proxy_hits = 0;

static void *proxy_server_thread(void *arg) {
    (void)arg;
    while (!g_proxy_stop) {
        struct pollfd pfd = { .fd = g_proxy_listen_fd, .events = POLLIN };
        if (poll(&pfd, 1, 100) <= 0) continue;
        int cfd = accept(g_proxy_listen_fd, NULL, NULL);
        if (cfd < 0) continue;
        char req[4096];
        ssize_t n = recv(cfd, req, sizeof(req) - 1, 0);
        if (n > 0) {
            __sync_add_and_fetch(&g_proxy_hits, 1);
            const char *body = "PROXIED_OK";
            char resp[512];
            int rlen = snprintf(resp, sizeof(resp),
                "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nX-Via-Eden-Proxy: 1\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n%s",
                strlen(body), body);
            send(cfd, resp, (size_t)rlen, 0);
        }
        close(cfd);
    }
    return NULL;
}

/* ============================================================================
 * Server 3: WebSocket Echo Server (WSS w/ OpenSSL on EdenOS, WS on macOS host)
 * ============================================================================ */

static volatile int g_ws_stop = 0;
static int g_ws_listen_fd = -1;
static uint16_t g_ws_port = 0;
static volatile int g_ws_saw_token = 0;

static void ws_accept_key(const char *client_key, char *out_b64, size_t out_sz) {
    char concat[256];
    snprintf(concat, sizeof(concat), "%s258EAFA5-E914-47DA-95CA-C5AB0DC85B11", client_key);
    unsigned char sha[CC_SHA1_DIGEST_LENGTH];
    CC_SHA1(concat, (CC_LONG)strlen(concat), sha);
    NSData *d = [NSData dataWithBytes:sha length:sizeof(sha)];
    NSString *b64 = [d base64EncodedStringWithOptions:0];
    strlcpy(out_b64, [b64 UTF8String], out_sz);
}

#if defined(__EDENOS__) || defined(__RAVYNOS__)
static SSL_CTX *g_tls_ctx = NULL;
static EVP_PKEY *g_tls_pkey = NULL;
static X509 *g_tls_cert = NULL;

static BOOL init_ephemeral_tls_cert(void) {
    g_tls_pkey = EVP_RSA_gen(2048);
    if (!g_tls_pkey) return NO;
    g_tls_cert = X509_new();
    if (!g_tls_cert) return NO;
    X509_set_version(g_tls_cert, 2);
    ASN1_INTEGER_set(X509_get_serialNumber(g_tls_cert), 42);
    X509_gmtime_adj(X509_get_notBefore(g_tls_cert), -3600);
    X509_gmtime_adj(X509_get_notAfter(g_tls_cert), 86400);
    X509_set_pubkey(g_tls_cert, g_tls_pkey);
    X509_NAME *name = X509_get_subject_name(g_tls_cert);
    X509_NAME_add_entry_by_txt(name, "CN", MBSTRING_ASC, (const unsigned char *)"127.0.0.1", -1, -1, 0);
    X509_set_issuer_name(g_tls_cert, name);
    if (!X509_sign(g_tls_cert, g_tls_pkey, EVP_sha256())) return NO;

    g_tls_ctx = SSL_CTX_new(TLS_server_method());
    if (!g_tls_ctx) return NO;
    SSL_CTX_set_min_proto_version(g_tls_ctx, TLS1_3_VERSION);
    if (SSL_CTX_use_certificate(g_tls_ctx, g_tls_cert) != 1) return NO;
    if (SSL_CTX_use_PrivateKey(g_tls_ctx, g_tls_pkey) != 1) return NO;
    return YES;
}
#endif

static ssize_t ws_io_read(int fd, void *ssl_ptr, void *buf, size_t len) {
#if defined(__EDENOS__) || defined(__RAVYNOS__)
    if (ssl_ptr) return SSL_read((SSL *)ssl_ptr, buf, (int)len);
#else
    (void)ssl_ptr;
#endif
    return recv(fd, buf, len, 0);
}

static ssize_t ws_io_write(int fd, void *ssl_ptr, const void *buf, size_t len) {
#if defined(__EDENOS__) || defined(__RAVYNOS__)
    if (ssl_ptr) return SSL_write((SSL *)ssl_ptr, buf, (int)len);
#else
    (void)ssl_ptr;
#endif
    return send(fd, buf, len, 0);
}

static BOOL ws_read_exact(int fd, void *ssl_ptr, uint8_t *buf, size_t len) {
    size_t got = 0;
    while (got < len) {
        ssize_t r = ws_io_read(fd, ssl_ptr, buf + got, len - got);
        if (r <= 0) return NO;
        got += (size_t)r;
    }
    return YES;
}

static void *ws_server_thread(void *arg) {
    (void)arg;
    while (!g_ws_stop) {
        struct pollfd pfd = { .fd = g_ws_listen_fd, .events = POLLIN };
        if (poll(&pfd, 1, 100) <= 0) continue;
        int cfd = accept(g_ws_listen_fd, NULL, NULL);
        if (cfd < 0) continue;
        void *ssl_ptr = NULL;
#if defined(__EDENOS__) || defined(__RAVYNOS__)
        SSL *ssl = SSL_new(g_tls_ctx);
        SSL_set_fd(ssl, cfd);
        if (SSL_accept(ssl) != 1) {
            SSL_free(ssl);
            close(cfd);
            continue;
        }
        ssl_ptr = ssl;
#endif
        char req[4096];
        size_t total = 0;
        while (total + 1 < sizeof(req)) {
            ssize_t r = ws_io_read(cfd, ssl_ptr, req + total, sizeof(req) - 1 - total);
            if (r <= 0) break;
            total += (size_t)r;
            req[total] = '\0';
            if (strstr(req, "\r\n\r\n")) break;
        }
        char key[128], tok[128];
        find_header_val(req, "Sec-WebSocket-Key", key, sizeof(key));
        find_header_val(req, "X-WS-Token", tok, sizeof(tok));
        if (strcmp(tok, "eden-ws-42") == 0) g_ws_saw_token = 1;

        if (key[0]) {
            char acc[128];
            ws_accept_key(key, acc, sizeof(acc));
            char resp[512];
            int rlen = snprintf(resp, sizeof(resp),
                "HTTP/1.1 101 Switching Protocols\r\n"
                "Upgrade: websocket\r\n"
                "Connection: Upgrade\r\n"
                "Sec-WebSocket-Accept: %s\r\n\r\n", acc);
            ws_io_write(cfd, ssl_ptr, resp, (size_t)rlen);

            for (int f = 0; f < 8; f++) {
                uint8_t hdr[2];
                if (!ws_read_exact(cfd, ssl_ptr, hdr, 2)) break;
                uint8_t opcode = hdr[0] & 0x0F;
                BOOL masked = (hdr[1] & 0x80) != 0;
                uint64_t plen = hdr[1] & 0x7F;
                if (plen == 126) {
                    uint8_t ext[2];
                    if (!ws_read_exact(cfd, ssl_ptr, ext, 2)) break;
                    plen = ((uint64_t)ext[0] << 8) | ext[1];
                } else if (plen == 127) {
                    uint8_t ext[8];
                    if (!ws_read_exact(cfd, ssl_ptr, ext, 8)) break;
                    plen = 0;
                    for (int i = 0; i < 8; i++) plen = (plen << 8) | ext[i];
                }
                uint8_t mask[4] = {0};
                if (masked && !ws_read_exact(cfd, ssl_ptr, mask, 4)) break;
                if (plen > 65536) break;
                uint8_t *payload = plen > 0 ? malloc((size_t)plen) : NULL;
                if (plen > 0 && !ws_read_exact(cfd, ssl_ptr, payload, (size_t)plen)) {
                    free(payload);
                    break;
                }
                if (masked && payload) {
                    for (size_t i = 0; i < plen; i++) payload[i] ^= mask[i & 3];
                }
                if (opcode == 0x8) { free(payload); break; }
                uint8_t out_op = (opcode == 0x9) ? 0xA : opcode;
                uint8_t out_hdr[4];
                size_t hlen = 2;
                out_hdr[0] = (uint8_t)(0x80 | out_op);
                if (plen < 126) {
                    out_hdr[1] = (uint8_t)plen;
                } else {
                    out_hdr[1] = 126;
                    out_hdr[2] = (uint8_t)((plen >> 8) & 0xFF);
                    out_hdr[3] = (uint8_t)(plen & 0xFF);
                    hlen = 4;
                }
                ws_io_write(cfd, ssl_ptr, out_hdr, hlen);
                if (plen > 0 && payload) ws_io_write(cfd, ssl_ptr, payload, (size_t)plen);
                free(payload);
            }
        }
#if defined(__EDENOS__) || defined(__RAVYNOS__)
        SSL_shutdown(ssl);
        SSL_free(ssl);
#endif
        close(cfd);
    }
    return NULL;
}

/* ============================================================================
 * Server 4 & 5 (EdenOS): In-Process TLS 1.3 + HTTP/2 (nghttp2) & HTTP/3 (ngtcp2+nghttp3)
 * ============================================================================ */

#if defined(__EDENOS__) || defined(__RAVYNOS__)

static volatile int g_h2_stop = 0;
static int g_h2_listen_fd = -1;
static uint16_t g_h2_port = 0;

typedef struct h2_stream {
    int32_t stream_id;
    char auth[256];
    char custom[256];
    char path[128];
    char body[512];
    size_t body_len;
    size_t body_off;
    struct h2_stream *next;
} h2_stream_t;

typedef struct h2_conn {
    SSL *ssl;
    h2_stream_t *streams;
} h2_conn_t;

static int h2_alpn_select_cb(SSL *ssl, const unsigned char **out, unsigned char *outlen,
                             const unsigned char *in, unsigned int inlen, void *arg) {
    (void)ssl; (void)arg;
    static const unsigned char proto[] = { 2, 'h', '2' };
    if (SSL_select_next_proto((unsigned char **)out, outlen, proto, sizeof(proto), in, inlen) == OPENSSL_NPN_NEGOTIATED) {
        return SSL_TLSEXT_ERR_OK;
    }
    return SSL_TLSEXT_ERR_NOACK;
}

static h2_stream_t *h2_find_stream(h2_conn_t *c, int32_t sid) {
    for (h2_stream_t *s = c->streams; s; s = s->next) {
        if (s->stream_id == sid) return s;
    }
    h2_stream_t *s = calloc(1, sizeof(*s));
    s->stream_id = sid;
    s->next = c->streams;
    c->streams = s;
    return s;
}

static ssize_t h2_send_cb(nghttp2_session *session, const uint8_t *data, size_t length, int flags, void *user_data) {
    (void)session; (void)flags;
    h2_conn_t *c = (h2_conn_t *)user_data;
    int w = SSL_write(c->ssl, data, (int)length);
    return w > 0 ? w : NGHTTP2_ERR_CALLBACK_FAILURE;
}

static int h2_on_header_cb(nghttp2_session *session, const nghttp2_frame *frame,
                           const uint8_t *name, size_t namelen,
                           const uint8_t *value, size_t valuelen,
                           uint8_t flags, void *user_data) {
    (void)session; (void)flags;
    if (frame->hd.type != NGHTTP2_HEADERS || frame->headers.cat != NGHTTP2_HCAT_REQUEST) return 0;
    h2_conn_t *c = (h2_conn_t *)user_data;
    h2_stream_t *s = h2_find_stream(c, frame->hd.stream_id);
    if (namelen == 13 && strncasecmp((const char *)name, "authorization", 13) == 0) {
        size_t l = valuelen < sizeof(s->auth) - 1 ? valuelen : sizeof(s->auth) - 1;
        memcpy(s->auth, value, l); s->auth[l] = '\0';
    } else if (namelen == 13 && strncasecmp((const char *)name, "x-custom-eden", 13) == 0) {
        size_t l = valuelen < sizeof(s->custom) - 1 ? valuelen : sizeof(s->custom) - 1;
        memcpy(s->custom, value, l); s->custom[l] = '\0';
    } else if (namelen == 5 && memcmp(name, ":path", 5) == 0) {
        size_t l = valuelen < sizeof(s->path) - 1 ? valuelen : sizeof(s->path) - 1;
        memcpy(s->path, value, l); s->path[l] = '\0';
    }
    return 0;
}

static ssize_t h2_data_read_cb(nghttp2_session *session, int32_t stream_id,
                               uint8_t *buf, size_t length, uint32_t *data_flags,
                               nghttp2_data_source *source, void *user_data) {
    (void)session; (void)stream_id; (void)user_data;
    h2_stream_t *s = (h2_stream_t *)source->ptr;
    size_t rem = s->body_len - s->body_off;
    size_t n = rem < length ? rem : length;
    if (n > 0) {
        memcpy(buf, s->body + s->body_off, n);
        s->body_off += n;
    }
    if (s->body_off >= s->body_len) *data_flags |= NGHTTP2_DATA_FLAG_EOF;
    return (ssize_t)n;
}

static int h2_on_frame_recv_cb(nghttp2_session *session, const nghttp2_frame *frame, void *user_data) {
    h2_conn_t *c = (h2_conn_t *)user_data;
    if ((frame->hd.type == NGHTTP2_HEADERS || frame->hd.type == NGHTTP2_DATA) &&
        (frame->hd.flags & NGHTTP2_FLAG_END_STREAM)) {
        h2_stream_t *s = h2_find_stream(c, frame->hd.stream_id);
        s->body_len = (size_t)snprintf(s->body, sizeof(s->body),
            "H2_OK;SID=%d;PATH=%s;AUTH=%s;CUSTOM=%s", s->stream_id, s->path, s->auth, s->custom);
        s->body_off = 0;
        char clen[32];
        snprintf(clen, sizeof(clen), "%zu", s->body_len);
        nghttp2_nv nva[] = {
            { (uint8_t *)":status", (uint8_t *)"200", 7, 3, NGHTTP2_NV_FLAG_NONE },
            { (uint8_t *)"content-type", (uint8_t *)"text/plain", 12, 10, NGHTTP2_NV_FLAG_NONE },
            { (uint8_t *)"content-length", (uint8_t *)clen, 14, strlen(clen), NGHTTP2_NV_FLAG_NONE },
        };
        nghttp2_data_provider dp;
        dp.source.ptr = s;
        dp.read_callback = h2_data_read_cb;
        nghttp2_submit_response(session, frame->hd.stream_id, nva, 3, &dp);
    }
    return 0;
}

static void *h2_server_thread(void *arg) {
    (void)arg;
    SSL_CTX *h2ctx = SSL_CTX_new(TLS_server_method());
    SSL_CTX_set_min_proto_version(h2ctx, TLS1_3_VERSION);
    SSL_CTX_use_certificate(h2ctx, g_tls_cert);
    SSL_CTX_use_PrivateKey(h2ctx, g_tls_pkey);
    SSL_CTX_set_alpn_select_cb(h2ctx, h2_alpn_select_cb, NULL);

    while (!g_h2_stop) {
        struct pollfd pfd = { .fd = g_h2_listen_fd, .events = POLLIN };
        if (poll(&pfd, 1, 100) <= 0) continue;
        int cfd = accept(g_h2_listen_fd, NULL, NULL);
        if (cfd < 0) continue;
        SSL *ssl = SSL_new(h2ctx);
        SSL_set_fd(ssl, cfd);
        if (SSL_accept(ssl) != 1) {
            SSL_free(ssl);
            close(cfd);
            continue;
        }
        h2_conn_t conn = { .ssl = ssl, .streams = NULL };
        nghttp2_session_callbacks *cbs = NULL;
        nghttp2_session_callbacks_new(&cbs);
        nghttp2_session_callbacks_set_send_callback(cbs, h2_send_cb);
        nghttp2_session_callbacks_set_on_header_callback(cbs, h2_on_header_cb);
        nghttp2_session_callbacks_set_on_frame_recv_callback(cbs, h2_on_frame_recv_cb);
        nghttp2_session *sess = NULL;
        nghttp2_session_server_new(&sess, cbs, &conn);
        nghttp2_session_callbacks_del(cbs);

        nghttp2_settings_entry iv[1] = { { NGHTTP2_SETTINGS_MAX_CONCURRENT_STREAMS, 100 } };
        nghttp2_submit_settings(sess, NGHTTP2_FLAG_NONE, iv, 1);
        nghttp2_session_send(sess);

        uint8_t buf[16384];
        while (!g_h2_stop) {
            struct pollfd cp = { .fd = cfd, .events = POLLIN };
            int pr = poll(&cp, 1, 200);
            if (pr < 0) break;
            if (pr == 0) {
                if (!nghttp2_session_want_read(sess) && !nghttp2_session_want_write(sess)) break;
                continue;
            }
            int r = SSL_read(ssl, buf, sizeof(buf));
            if (r <= 0) break;
            if (nghttp2_session_mem_recv(sess, buf, (size_t)r) < 0) break;
            if (nghttp2_session_send(sess) != 0) break;
        }
        nghttp2_session_del(sess);
        while (conn.streams) {
            h2_stream_t *nx = conn.streams->next;
            free(conn.streams);
            conn.streams = nx;
        }
        SSL_shutdown(ssl);
        SSL_free(ssl);
        close(cfd);
    }
    SSL_CTX_free(h2ctx);
    return NULL;
}

/* --- HTTP/3 QUIC Server (OpenSSL 3.5 + ngtcp2 + ngtcp2_crypto_ossl + nghttp3) --- */
static volatile int g_h3_stop = 0;
static int g_h3_udp_fd = -1;
static uint16_t g_h3_port = 0;

static ngtcp2_tstamp h3_now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (ngtcp2_tstamp)ts.tv_sec * NGTCP2_SECONDS + (ngtcp2_tstamp)ts.tv_nsec;
}

typedef struct h3_stream {
    int64_t sid;
    char auth[256];
    char custom[256];
    char body[512];
    size_t body_len;
    size_t body_off;
    struct h3_stream *next;
} h3_stream_t;

typedef struct h3_server_conn {
    ngtcp2_crypto_conn_ref conn_ref;
    ngtcp2_conn *qconn;
    nghttp3_conn *h3conn;
    ngtcp2_crypto_ossl_ctx *ossl_ctx;
    SSL *ssl;
    struct sockaddr_in local_addr;
    struct sockaddr_in remote_addr;
    h3_stream_t *streams;
    BOOL h3_bound;
} h3_server_conn_t;

static ngtcp2_conn *h3_get_conn(ngtcp2_crypto_conn_ref *ref) {
    return ((h3_server_conn_t *)ref->user_data)->qconn;
}

static void h3_rand_cb(uint8_t *dest, size_t destlen, const ngtcp2_rand_ctx *rand_ctx) {
    (void)rand_ctx;
    RAND_bytes(dest, (int)destlen);
}

static int h3_get_new_cid_cb(ngtcp2_conn *conn, ngtcp2_cid *cid, uint8_t *token, size_t cidlen, void *user_data) {
    (void)conn; (void)user_data;
    RAND_bytes(cid->data, (int)cidlen);
    cid->datalen = cidlen;
    RAND_bytes(token, NGTCP2_STATELESS_RESET_TOKENLEN);
    return 0;
}

static int h3_alpn_select_cb(SSL *ssl, const unsigned char **out, unsigned char *outlen,
                             const unsigned char *in, unsigned int inlen, void *arg) {
    (void)ssl; (void)arg;
    static const unsigned char proto[] = { 2, 'h', '3' };
    if (SSL_select_next_proto((unsigned char **)out, outlen, proto, sizeof(proto), in, inlen) == OPENSSL_NPN_NEGOTIATED) {
        return SSL_TLSEXT_ERR_OK;
    }
    return SSL_TLSEXT_ERR_NOACK;
}

static h3_stream_t *h3_find_stream(h3_server_conn_t *sc, int64_t sid) {
    for (h3_stream_t *s = sc->streams; s; s = s->next) {
        if (s->sid == sid) return s;
    }
    h3_stream_t *s = calloc(1, sizeof(*s));
    s->sid = sid;
    s->next = sc->streams;
    sc->streams = s;
    return s;
}

static int h3_recv_header_cb(nghttp3_conn *conn, int64_t stream_id, int32_t token,
                             nghttp3_rcbuf *name, nghttp3_rcbuf *value, uint8_t flags,
                             void *user_data, void *stream_user_data) {
    (void)conn; (void)token; (void)flags; (void)stream_user_data;
    h3_server_conn_t *sc = (h3_server_conn_t *)user_data;
    h3_stream_t *s = h3_find_stream(sc, stream_id);
    nghttp3_vec nv = nghttp3_rcbuf_get_buf(name);
    nghttp3_vec vv = nghttp3_rcbuf_get_buf(value);
    if (nv.len == 13 && strncasecmp((const char *)nv.base, "authorization", 13) == 0) {
        size_t l = vv.len < sizeof(s->auth) - 1 ? vv.len : sizeof(s->auth) - 1;
        memcpy(s->auth, vv.base, l); s->auth[l] = '\0';
    } else if (nv.len == 13 && strncasecmp((const char *)nv.base, "x-custom-eden", 13) == 0) {
        size_t l = vv.len < sizeof(s->custom) - 1 ? vv.len : sizeof(s->custom) - 1;
        memcpy(s->custom, vv.base, l); s->custom[l] = '\0';
    }
    return 0;
}

static nghttp3_ssize h3_read_data_cb(nghttp3_conn *conn, int64_t stream_id, nghttp3_vec *vec,
                                     size_t veccnt, uint32_t *pflags, void *user_data, void *stream_user_data) {
    (void)conn; (void)stream_id; (void)veccnt; (void)user_data;
    h3_stream_t *s = (h3_stream_t *)stream_user_data;
    if (!s || s->body_off >= s->body_len) {
        *pflags |= NGHTTP3_DATA_FLAG_EOF;
        return 0;
    }
    vec[0].base = (uint8_t *)(s->body + s->body_off);
    vec[0].len = s->body_len - s->body_off;
    s->body_off = s->body_len;
    *pflags |= NGHTTP3_DATA_FLAG_EOF;
    return 1;
}

static int h3_end_stream_cb(nghttp3_conn *conn, int64_t stream_id, void *user_data, void *stream_user_data) {
    (void)stream_user_data;
    h3_server_conn_t *sc = (h3_server_conn_t *)user_data;
    h3_stream_t *s = h3_find_stream(sc, stream_id);
    s->body_len = (size_t)snprintf(s->body, sizeof(s->body),
        "H3_OK;AUTH=%s;CUSTOM=%s", s->auth, s->custom);
    s->body_off = 0;
    nghttp3_conn_set_stream_user_data(conn, stream_id, s);
    char clen[32];
    snprintf(clen, sizeof(clen), "%zu", s->body_len);
    nghttp3_nv nva[] = {
        { (uint8_t *)":status", (uint8_t *)"200", 7, 3, NGHTTP3_NV_FLAG_NONE },
        { (uint8_t *)"content-type", (uint8_t *)"text/plain", 12, 10, NGHTTP3_NV_FLAG_NONE },
        { (uint8_t *)"content-length", (uint8_t *)clen, 14, strlen(clen), NGHTTP3_NV_FLAG_NONE },
    };
    nghttp3_data_reader dr = { .read_data = h3_read_data_cb };
    nghttp3_conn_submit_response(conn, stream_id, nva, 3, &dr);
    return 0;
}

static int h3_setup_http3(h3_server_conn_t *sc) {
    if (sc->h3_bound) return 0;
    nghttp3_callbacks cbs;
    memset(&cbs, 0, sizeof(cbs));
    cbs.recv_header = h3_recv_header_cb;
    cbs.end_stream = h3_end_stream_cb;
    nghttp3_settings settings;
    nghttp3_settings_default(&settings);
    if (nghttp3_conn_server_new(&sc->h3conn, &cbs, &settings, NULL, sc) != 0) return -1;
    int64_t ctrl_sid = -1, qenc_sid = -1, qdec_sid = -1;
    if (ngtcp2_conn_open_uni_stream(sc->qconn, &ctrl_sid, NULL) != 0 ||
        ngtcp2_conn_open_uni_stream(sc->qconn, &qenc_sid, NULL) != 0 ||
        ngtcp2_conn_open_uni_stream(sc->qconn, &qdec_sid, NULL) != 0) return -1;
    if (nghttp3_conn_bind_control_stream(sc->h3conn, ctrl_sid) != 0 ||
        nghttp3_conn_bind_qpack_streams(sc->h3conn, qenc_sid, qdec_sid) != 0) return -1;
    sc->h3_bound = YES;
    return 0;
}

static int h3_recv_stream_data_cb(ngtcp2_conn *conn, uint32_t flags, int64_t stream_id,
                                  uint64_t offset, const uint8_t *data, size_t datalen,
                                  void *user_data, void *stream_user_data) {
    (void)offset; (void)stream_user_data;
    h3_server_conn_t *sc = (h3_server_conn_t *)user_data;
    if (!sc->h3_bound && h3_setup_http3(sc) != 0) return NGTCP2_ERR_CALLBACK_FAILURE;
    int fin = (flags & NGTCP2_STREAM_DATA_FLAG_FIN) ? 1 : 0;
    nghttp3_ssize n = nghttp3_conn_read_stream(sc->h3conn, stream_id, data, datalen, fin);
    if (n < 0) return NGTCP2_ERR_CALLBACK_FAILURE;
    ngtcp2_conn_extend_max_stream_offset(conn, stream_id, (uint64_t)n);
    ngtcp2_conn_extend_max_offset(conn, (uint64_t)n);
    return 0;
}

static int h3_acked_stream_data_cb(ngtcp2_conn *conn, int64_t stream_id, uint64_t offset,
                                   uint64_t datalen, void *user_data, void *stream_user_data) {
    (void)conn; (void)offset; (void)stream_user_data;
    h3_server_conn_t *sc = (h3_server_conn_t *)user_data;
    if (sc->h3conn) nghttp3_conn_add_ack_offset(sc->h3conn, stream_id, datalen);
    return 0;
}

static int h3_handshake_completed_cb(ngtcp2_conn *conn, void *user_data) {
    (void)conn;
    h3_server_conn_t *sc = (h3_server_conn_t *)user_data;
    return h3_setup_http3(sc) == 0 ? 0 : NGTCP2_ERR_CALLBACK_FAILURE;
}

static void h3_flush_write(h3_server_conn_t *sc) {
    uint8_t outbuf[1452];
    ngtcp2_path_storage ps;
    ngtcp2_path_storage_zero(&ps);
    ngtcp2_pkt_info pi;
    ngtcp2_tstamp ts = h3_now_ns();

    for (int iter = 0; iter < 64; iter++) {
        int64_t sid = -1;
        int fin = 0;
        nghttp3_vec vec[8];
        nghttp3_ssize sveccnt = 0;
        if (sc->h3conn && ngtcp2_conn_get_handshake_completed(sc->qconn)) {
            sveccnt = nghttp3_conn_writev_stream(sc->h3conn, &sid, &fin, vec, 8);
            if (sveccnt < 0) break;
        }
        uint32_t wflags = NGTCP2_WRITE_STREAM_FLAG_MORE;
        if (fin) wflags |= NGTCP2_WRITE_STREAM_FLAG_FIN;
        ngtcp2_ssize ndatalen = 0;
        ngtcp2_ssize nwrite = ngtcp2_conn_writev_stream(
            sc->qconn, &ps.path, &pi, outbuf, sizeof(outbuf), &ndatalen, wflags,
            sid, (const ngtcp2_vec *)vec, (size_t)sveccnt, ts);
        if (nwrite < 0) {
            if (nwrite == NGTCP2_ERR_STREAM_DATA_BLOCKED || nwrite == NGTCP2_ERR_WRITE_MORE) {
                if (ndatalen > 0 && sc->h3conn && sid >= 0) {
                    nghttp3_conn_add_write_offset(sc->h3conn, sid, (size_t)ndatalen);
                }
                if (nwrite == NGTCP2_ERR_WRITE_MORE) continue;
                break;
            }
            break;
        }
        if (ndatalen > 0 && sc->h3conn && sid >= 0) {
            nghttp3_conn_add_write_offset(sc->h3conn, sid, (size_t)ndatalen);
        }
        if (nwrite == 0) break;
        sendto(g_h3_udp_fd, outbuf, (size_t)nwrite, 0,
               (struct sockaddr *)&sc->remote_addr, sizeof(sc->remote_addr));
    }
}

static void *h3_server_thread(void *arg) {
    (void)arg;
    ngtcp2_crypto_ossl_init();
    SSL_CTX *h3ctx = SSL_CTX_new(TLS_server_method());
    SSL_CTX_set_min_proto_version(h3ctx, TLS1_3_VERSION);
    SSL_CTX_use_certificate(h3ctx, g_tls_cert);
    SSL_CTX_use_PrivateKey(h3ctx, g_tls_pkey);
    SSL_CTX_set_alpn_select_cb(h3ctx, h3_alpn_select_cb, NULL);

    h3_server_conn_t *sc = NULL;
    uint8_t buf[2048];
    struct sockaddr_in local_sa;
    socklen_t lsl = sizeof(local_sa);
    getsockname(g_h3_udp_fd, (struct sockaddr *)&local_sa, &lsl);

    while (!g_h3_stop) {
        struct pollfd pfd = { .fd = g_h3_udp_fd, .events = POLLIN };
        int pr = poll(&pfd, 1, 20);
        if (pr > 0) {
            struct sockaddr_in raddr;
            socklen_t rlen = sizeof(raddr);
            ssize_t n = recvfrom(g_h3_udp_fd, buf, sizeof(buf), 0, (struct sockaddr *)&raddr, &rlen);
            if (n <= 0) continue;

            if (!sc) {
                ngtcp2_version_cid vc;
                if (ngtcp2_pkt_decode_version_cid(&vc, buf, (size_t)n, 8) != 0) continue;
                sc = calloc(1, sizeof(*sc));
                sc->local_addr = local_sa;
                sc->remote_addr = raddr;
                sc->ssl = SSL_new(h3ctx);
                SSL_set_accept_state(sc->ssl);
                ngtcp2_crypto_ossl_configure_server_session(sc->ssl);
                ngtcp2_crypto_ossl_ctx_new(&sc->ossl_ctx, sc->ssl);
                sc->conn_ref.get_conn = h3_get_conn;
                sc->conn_ref.user_data = sc;
                SSL_set_app_data(sc->ssl, &sc->conn_ref);

                ngtcp2_callbacks cbs;
                memset(&cbs, 0, sizeof(cbs));
                cbs.recv_client_initial = ngtcp2_crypto_recv_client_initial_cb;
                cbs.recv_crypto_data = ngtcp2_crypto_recv_crypto_data_cb;
                cbs.encrypt = ngtcp2_crypto_encrypt_cb;
                cbs.decrypt = ngtcp2_crypto_decrypt_cb;
                cbs.hp_mask = ngtcp2_crypto_hp_mask_cb;
                cbs.recv_stream_data = h3_recv_stream_data_cb;
                cbs.acked_stream_data_offset = h3_acked_stream_data_cb;
                cbs.rand = h3_rand_cb;
                cbs.get_new_connection_id = h3_get_new_cid_cb;
                cbs.update_key = ngtcp2_crypto_update_key_cb;
                cbs.delete_crypto_aead_ctx = ngtcp2_crypto_delete_crypto_aead_ctx_cb;
                cbs.delete_crypto_cipher_ctx = ngtcp2_crypto_delete_crypto_cipher_ctx_cb;
                cbs.get_path_challenge_data = ngtcp2_crypto_get_path_challenge_data_cb;
                cbs.version_negotiation = ngtcp2_crypto_version_negotiation_cb;
                cbs.handshake_completed = h3_handshake_completed_cb;

                ngtcp2_settings settings;
                ngtcp2_settings_default(&settings);
                settings.initial_ts = h3_now_ns();

                ngtcp2_transport_params params;
                ngtcp2_transport_params_default(&params);
                params.initial_max_stream_data_bidi_local = 256 * 1024;
                params.initial_max_stream_data_bidi_remote = 256 * 1024;
                params.initial_max_stream_data_uni = 256 * 1024;
                params.initial_max_data = 1024 * 1024;
                params.initial_max_streams_bidi = 100;
                params.initial_max_streams_uni = 100;
                params.max_idle_timeout = 10 * NGTCP2_SECONDS;
                params.original_dcid_present = 1;
                ngtcp2_cid_init(&params.original_dcid, vc.dcid, vc.dcidlen);

                ngtcp2_cid scid, dcid;
                uint8_t scid_bytes[8];
                RAND_bytes(scid_bytes, sizeof(scid_bytes));
                ngtcp2_cid_init(&scid, scid_bytes, sizeof(scid_bytes));
                ngtcp2_cid_init(&dcid, vc.scid, vc.scidlen);

                ngtcp2_path path = {
                    .local = { .addr = (struct sockaddr *)&sc->local_addr, .addrlen = sizeof(sc->local_addr) },
                    .remote = { .addr = (struct sockaddr *)&sc->remote_addr, .addrlen = sizeof(sc->remote_addr) },
                };
                if (ngtcp2_conn_server_new(&sc->qconn, &dcid, &scid, &path, vc.version, &cbs, &settings, &params, NULL, sc) != 0) {
                    ngtcp2_crypto_ossl_ctx_del(sc->ossl_ctx);
                    SSL_free(sc->ssl);
                    free(sc);
                    sc = NULL;
                    continue;
                }
                ngtcp2_conn_set_tls_native_handle(sc->qconn, sc->ossl_ctx);
            }

            ngtcp2_path path = {
                .local = { .addr = (struct sockaddr *)&sc->local_addr, .addrlen = sizeof(sc->local_addr) },
                .remote = { .addr = (struct sockaddr *)&sc->remote_addr, .addrlen = sizeof(sc->remote_addr) },
            };
            ngtcp2_pkt_info pi = {0};
            ngtcp2_conn_read_pkt(sc->qconn, &path, &pi, buf, (size_t)n, h3_now_ns());
            h3_flush_write(sc);
        } else if (sc) {
            ngtcp2_tstamp ts = h3_now_ns();
            if (ngtcp2_conn_get_expiry(sc->qconn) <= ts) {
                ngtcp2_conn_handle_expiry(sc->qconn, ts);
                h3_flush_write(sc);
            }
        }
    }

    if (sc) {
        while (sc->streams) { h3_stream_t *nx = sc->streams->next; free(sc->streams); sc->streams = nx; }
        if (sc->h3conn) nghttp3_conn_del(sc->h3conn);
        if (sc->qconn) ngtcp2_conn_del(sc->qconn);
        if (sc->ossl_ctx) ngtcp2_crypto_ossl_ctx_del(sc->ossl_ctx);
        if (sc->ssl) SSL_free(sc->ssl);
        free(sc);
    }
    SSL_CTX_free(h3ctx);
    return NULL;
}
#endif

/* ============================================================================
 * Sync Request Helper
 * ============================================================================ */

static NSData *sync_request(NSURLSession *sess, NSURLRequest *req, NSHTTPURLResponse **outResp, NSError **outErr) {
    __block NSData *resData = nil;
    __block NSHTTPURLResponse *resResp = nil;
    __block NSError *resErr = nil;
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    NSURLSessionDataTask *t = [sess dataTaskWithRequest:req completionHandler:^(NSData *d, NSURLResponse *r, NSError *e) {
        resData = [d retain];
        if ([r isKindOfClass:[NSHTTPURLResponse class]]) resResp = [(NSHTTPURLResponse *)r retain];
        resErr = [e retain];
        dispatch_semaphore_signal(sem);
    }];
    [t resume];
    dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 15 * NSEC_PER_SEC));
    dispatch_release(sem);
    if (outResp) *outResp = [resResp autorelease]; else [resResp release];
    if (outErr) *outErr = [resErr autorelease]; else [resErr release];
    return [resData autorelease];
}

/* ============================================================================
 * Child Process Entrypoints (Persistence Across Restart)
 * ============================================================================ */

static int run_child_cookie(const char *url_str) {
    NSURLSession *sess = [NSURLSession sessionWithConfiguration:[NSURLSessionConfiguration defaultSessionConfiguration]];
    NSURLRequest *req = [NSURLRequest requestWithURL:[NSURL URLWithString:[NSString stringWithUTF8String:url_str]]];
    NSHTTPURLResponse *resp = nil;
    NSError *err = nil;
    NSData *d = sync_request(sess, req, &resp, &err);
    NSString *body = d ? [[[NSString alloc] initWithData:d encoding:NSUTF8StringEncoding] autorelease] : @"";
    BOOL ok = (err == nil && [resp statusCode] == 200 && [body rangeOfString:@"eden_sess=p8net4_val"].location != NSNotFound);
    if (!ok) {
        fprintf(stderr, "child-cookie failed: status=%ld err=%s body=%s\n",
                (long)[resp statusCode], [[err description] UTF8String], [body UTF8String]);
    }
    return ok ? 0 : 1;
}

static int run_child_cred(const char *host, int port, const char *url_str) {
    NSURLProtectionSpace *space = [[[NSURLProtectionSpace alloc] initWithHost:[NSString stringWithUTF8String:host]
                                                                        port:port
                                                                    protocol:@"http"
                                                                       realm:@"EdenTest"
                                                        authenticationMethod:NSURLAuthenticationMethodHTTPBasic] autorelease];
    NSURLCredential *cred = [[NSURLCredentialStorage sharedCredentialStorage] defaultCredentialForProtectionSpace:space];
    BOOL kcOK = (cred != nil && [[cred user] isEqualToString:@"alice"] && [[cred password] isEqualToString:@"s3cr3t"]);

    NSURLSession *sess = [NSURLSession sessionWithConfiguration:[NSURLSessionConfiguration defaultSessionConfiguration]];
    NSURLRequest *req = [NSURLRequest requestWithURL:[NSURL URLWithString:[NSString stringWithUTF8String:url_str]]];
    NSHTTPURLResponse *resp = nil;
    NSError *err = nil;
    NSData *d = sync_request(sess, req, &resp, &err);
    NSString *body = d ? [[[NSString alloc] initWithData:d encoding:NSUTF8StringEncoding] autorelease] : @"";
    BOOL httpOK = (err == nil && [resp statusCode] == 200 && [body isEqualToString:@"AUTH_OK"]);
    if (!kcOK || !httpOK) {
        fprintf(stderr, "child-cred failed: kcOK=%d httpOK=%d status=%ld body=%s\n",
                kcOK, httpOK, (long)[resp statusCode], [body UTF8String]);
    }
    return (kcOK && httpOK) ? 0 : 1;
}

#if defined(__EDENOS__) || defined(__RAVYNOS__)
static int spawn_self(const char *argv0, const char *flag, const char *a1, const char *a2, const char *a3) {
    pid_t pid = fork();
    if (pid == 0) {
        const char *args[6] = { argv0, flag, a1, a2, a3, NULL };
        execv(argv0, (char *const *)args);
        _exit(127);
    }
    if (pid < 0) return -1;
    int status = 0;
    waitpid(pid, &status, 0);
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}
#endif

/* ============================================================================
 * Main
 * ============================================================================ */

int main(int argc, char **argv) {
    signal(SIGPIPE, SIG_IGN);
    @autoreleasepool {
        if (argc >= 3 && strcmp(argv[1], "--child-cookie") == 0) {
            return run_child_cookie(argv[2]);
        }
        if (argc >= 5 && strcmp(argv[1], "--child-cred") == 0) {
            return run_child_cred(argv[2], atoi(argv[3]), argv[4]);
        }

        printf("=== HB-P8-NET-4-urlsession-probe ===\n");
        fflush(stdout);

#if defined(__EDENOS__) || defined(__RAVYNOS__)
        /* 1. libcurl feature flags */
        curl_version_info_data *cvi = curl_version_info(CURLVERSION_NOW);
        BOOL curlOK = (cvi != NULL &&
                       (cvi->features & CURL_VERSION_HTTP2) != 0 &&
                       (cvi->features & CURL_VERSION_HTTP3) != 0 &&
                       (cvi->features & CURL_VERSION_LIBZ) != 0 &&
                       (cvi->features & CURL_VERSION_ZSTD) != 0 &&
                       (cvi->features & CURL_VERSION_ASYNCHDNS) != 0);
        char cbuf[256];
        snprintf(cbuf, sizeof(cbuf), "version=%s ssl=%s features=0x%x",
                 cvi ? cvi->version : "?", cvi && cvi->ssl_version ? cvi->ssl_version : "?",
                 cvi ? (unsigned)cvi->features : 0U);
        check("curl.features_h2_h3_zstd_zlib_ares", curlOK, cbuf);

        /* Ephemeral self-signed TLS 1.3 cert for H2, H3, WSS servers */
        BOOL certOK = init_ephemeral_tls_cert();
        check("tls.ephemeral_cert", certOK, NULL);
#endif

        /* Start loopback HTTP/1.1, Proxy, and WS/WSS servers */
        g_http_listen_fd = bind_loopback_tcp(&g_http_port);
        g_proxy_listen_fd = bind_loopback_tcp(&g_proxy_port);
        g_ws_listen_fd = bind_loopback_tcp(&g_ws_port);
        pthread_t th_http, th_proxy, th_ws;
        pthread_create(&th_http, NULL, http1_server_thread, NULL);
        pthread_create(&th_proxy, NULL, proxy_server_thread, NULL);
        pthread_create(&th_ws, NULL, ws_server_thread, NULL);

#if defined(__EDENOS__) || defined(__RAVYNOS__)
        g_h2_listen_fd = bind_loopback_tcp(&g_h2_port);
        pthread_t th_h2, th_h3;
        pthread_create(&th_h2, NULL, h2_server_thread, NULL);

        g_h3_udp_fd = socket(AF_INET, SOCK_DGRAM, 0);
        struct sockaddr_in usa = {0};
        usa.sin_family = AF_INET;
        usa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        usa.sin_port = 0;
        bind(g_h3_udp_fd, (struct sockaddr *)&usa, sizeof(usa));
        socklen_t usl = sizeof(usa);
        getsockname(g_h3_udp_fd, (struct sockaddr *)&usa, &usl);
        g_h3_port = ntohs(usa.sin_port);
        pthread_create(&th_h3, NULL, h3_server_thread, NULL);
#endif

        /* 2. HTTP/1.1 custom headers & NSURLResponse metadata */
        {
            NSURLSession *sess = [NSURLSession sessionWithConfiguration:[NSURLSessionConfiguration ephemeralSessionConfiguration]];
            NSString *u = loopback_url(@"http", g_http_port, @"/echo");
            NSMutableURLRequest *req = [NSMutableURLRequest requestWithURL:[NSURL URLWithString:u]];
            [req setValue:@"Bearer eden-tok-99" forHTTPHeaderField:@"Authorization"];
            [req setValue:@"p8-net-4-ok" forHTTPHeaderField:@"X-Custom-Eden"];
            NSHTTPURLResponse *resp = nil;
            NSError *err = nil;
            NSData *d = sync_request(sess, req, &resp, &err);
            NSString *body = d ? [[[NSString alloc] initWithData:d encoding:NSUTF8StringEncoding] autorelease] : @"";
            BOOL ok = (err == nil && [resp statusCode] == 200 &&
                       [body rangeOfString:@"AUTH=Bearer eden-tok-99"].location != NSNotFound &&
                       [body rangeOfString:@"CUSTOM=p8-net-4-ok"].location != NSNotFound);
            check("urlsession.http1_custom_headers", ok, [body UTF8String]);
            [sess finishTasksAndInvalidate];
        }

        /* 3. CFReadStreamCreateForHTTPRequest custom headers + redirect */
        {
            NSString *u = loopback_url(@"http", g_http_port, @"/redir");
            CFStringRef ucf = CFStringCreateWithCString(kCFAllocatorDefault, [u UTF8String], kCFStringEncodingUTF8);
            CFURLRef cfurl = CFURLCreateWithString(kCFAllocatorDefault, ucf, NULL);
            if (ucf) CFRelease(ucf);
            CFHTTPMessageRef msg = CFHTTPMessageCreateRequest(kCFAllocatorDefault, CFSTR("GET"), cfurl, kCFHTTPVersion1_1);
            CFHTTPMessageSetHeaderFieldValue(msg, CFSTR("Authorization"), CFSTR("Bearer cf-tok-77"));
            CFHTTPMessageSetHeaderFieldValue(msg, CFSTR("X-Custom-Eden"), CFSTR("cf-hdr-ok"));
            CFReadStreamRef rs = CFReadStreamCreateForHTTPRequest(kCFAllocatorDefault, msg);
            CFReadStreamSetProperty(rs, kCFStreamPropertyHTTPShouldAutoredirect, kCFBooleanTrue);
            BOOL opened = CFReadStreamOpen(rs);
            NSMutableData *buf = [NSMutableData data];
            if (opened) {
                UInt8 tmp[1024];
                CFIndex n;
                while ((n = CFReadStreamRead(rs, tmp, sizeof(tmp))) > 0) {
                    [buf appendBytes:tmp length:(NSUInteger)n];
                }
            }
            CFReadStreamClose(rs);
            CFRelease(rs);
            CFRelease(msg);
            if (cfurl) CFRelease(cfurl);
            NSString *body = [[[NSString alloc] initWithData:buf encoding:NSUTF8StringEncoding] autorelease];
            BOOL ok = (opened &&
                       [body rangeOfString:@"REDIR_OK"].location != NSNotFound &&
                       [body rangeOfString:@"AUTH=Bearer cf-tok-77"].location != NSNotFound &&
                       [body rangeOfString:@"CUSTOM=cf-hdr-ok"].location != NSNotFound);
            check("cfnetwork.http_stream_headers_redirect", ok, [body UTF8String]);
        }

#if defined(__EDENOS__) || defined(__RAVYNOS__)
        /* 4. TLS 1.3 + HTTP/2 (h2) concurrent multiplexed requests */
        {
            P8TrustDelegate *del = [[[P8TrustDelegate alloc] init] autorelease];
            NSURLSession *sess = [NSURLSession sessionWithConfiguration:[NSURLSessionConfiguration ephemeralSessionConfiguration]
                                                               delegate:del
                                                          delegateQueue:nil];
            dispatch_group_t grp = dispatch_group_create();
            __block int okCount = 0;
            char lastErrBuf[192] = {0};
            char *lastErr = lastErrBuf;
            for (int i = 0; i < 3; i++) {
                dispatch_group_enter(grp);
                NSString *u = loopback_url(@"https", g_h2_port, [NSString stringWithFormat:@"/mux/%d", i]);
                NSMutableURLRequest *req = [NSMutableURLRequest requestWithURL:[NSURL URLWithString:u]];
                [req setValue:@"Bearer h2-tok" forHTTPHeaderField:@"Authorization"];
                [req setValue:[NSString stringWithFormat:@"mux-%d", i] forHTTPHeaderField:@"X-Custom-Eden"];
                NSURLSessionDataTask *t = [sess dataTaskWithRequest:req completionHandler:^(NSData *d, NSURLResponse *r, NSError *e) {
                    NSHTTPURLResponse *hr = (NSHTTPURLResponse *)r;
                    NSString *b = d ? [[[NSString alloc] initWithData:d encoding:NSUTF8StringEncoding] autorelease] : @"";
                    if (!e && [hr statusCode] == 200 &&
                        [b rangeOfString:@"H2_OK"].location != NSNotFound &&
                        [b rangeOfString:@"AUTH=Bearer h2-tok"].location != NSNotFound &&
                        [b rangeOfString:[NSString stringWithFormat:@"CUSTOM=mux-%d", i]].location != NSNotFound) {
                        __sync_add_and_fetch(&okCount, 1);
                    } else if (!lastErr[0]) {
                        snprintf(lastErr, 192, "st=%ld err=%ld:%s body=%s",
                                 (long)[hr statusCode], (long)[e code],
                                 e ? [[e localizedDescription] UTF8String] : "none",
                                 [b UTF8String]);
                    }
                    dispatch_group_leave(grp);
                }];
                [t resume];
            }
            dispatch_group_wait(grp, dispatch_time(DISPATCH_TIME_NOW, 15 * NSEC_PER_SEC));
            dispatch_release(grp);
            char mbuf[256];
            if (okCount == 3) {
                snprintf(mbuf, sizeof(mbuf), "multiplex_ok=%d/3", okCount);
            } else {
                snprintf(mbuf, sizeof(mbuf), "multiplex_ok=%d/3 (%s)", okCount, lastErr[0] ? lastErr : "timeout");
            }
            check("urlsession.tls13_http2_multiplex", okCount == 3, mbuf);
            [sess finishTasksAndInvalidate];
        }

        /* 5. TLS 1.3 + HTTP/3 (h3 QUIC) custom headers */
        {
            P8TrustDelegate *del = [[[P8TrustDelegate alloc] init] autorelease];
            NSURLSession *sess = [NSURLSession sessionWithConfiguration:[NSURLSessionConfiguration ephemeralSessionConfiguration]
                                                               delegate:del
                                                          delegateQueue:nil];
            NSString *u = loopback_url(@"https", g_h3_port, @"/h3");
            NSMutableURLRequest *req = [NSMutableURLRequest requestWithURL:[NSURL URLWithString:u]];
            [req setValue:@"only" forHTTPHeaderField:@"X-Eden-HTTP3"];
            [req setValue:@"Bearer h3-tok" forHTTPHeaderField:@"Authorization"];
            [req setValue:@"quic-ok" forHTTPHeaderField:@"X-Custom-Eden"];
            NSHTTPURLResponse *resp = nil;
            NSError *err = nil;
            NSData *d = sync_request(sess, req, &resp, &err);
            NSString *body = d ? [[[NSString alloc] initWithData:d encoding:NSUTF8StringEncoding] autorelease] : @"";
            BOOL ok = (err == nil && [resp statusCode] == 200 &&
                       [body rangeOfString:@"H3_OK"].location != NSNotFound &&
                       [body rangeOfString:@"AUTH=Bearer h3-tok"].location != NSNotFound &&
                       [body rangeOfString:@"CUSTOM=quic-ok"].location != NSNotFound);
            char h3buf[256];
            if (ok) {
                snprintf(h3buf, sizeof(h3buf), "%s", [body UTF8String]);
            } else {
                snprintf(h3buf, sizeof(h3buf), "st=%ld err=%ld:%s body=%s",
                         (long)[resp statusCode], (long)[err code],
                         err ? [[err localizedDescription] UTF8String] : "none",
                         [body UTF8String]);
            }
            check("urlsession.http3_quic_headers", ok, h3buf);
            [sess finishTasksAndInvalidate];
        }
#endif

        /* 6. NSHTTPCookieStorage persistence across child process restart */
        {
            setenv("EDEN_COOKIE_DB", "/tmp/p8net4-cookies.sqlite", 1);
            unlink("/tmp/p8net4-cookies.sqlite");
            NSURLSession *sess = [NSURLSession sessionWithConfiguration:[NSURLSessionConfiguration defaultSessionConfiguration]];
            NSString *setURL = loopback_url(@"http", g_http_port, @"/set-cookie");
            NSHTTPURLResponse *resp = nil;
            NSError *err = nil;
            sync_request(sess, [NSURLRequest requestWithURL:[NSURL URLWithString:setURL]], &resp, &err);
            NSString *chkURL = loopback_url(@"http", g_http_port, @"/check-cookie");
#if defined(__EDENOS__) || defined(__RAVYNOS__)
            int crc = spawn_self(argv[0], "--child-cookie", [chkURL UTF8String], NULL, NULL);
            check("cookies.sqlite_persist_restart", crc == 0, crc == 0 ? "child sent persisted cookie" : "child missed cookie");
#else
            NSData *d2 = sync_request(sess, [NSURLRequest requestWithURL:[NSURL URLWithString:chkURL]], &resp, &err);
            NSString *b2 = d2 ? [[[NSString alloc] initWithData:d2 encoding:NSUTF8StringEncoding] autorelease] : @"";
            check("cookies.persist_and_send", err == nil && [b2 rangeOfString:@"eden_sess=p8net4_val"].location != NSNotFound, [b2 UTF8String]);
#endif
            [sess finishTasksAndInvalidate];
        }

        /* 7. NSURLCredentialStorage Keychain persistence across child process restart */
        {
            NSURLProtectionSpace *space = [[[NSURLProtectionSpace alloc] initWithHost:@"127.0.0.1"
                                                                                port:(NSInteger)g_http_port
                                                                            protocol:@"http"
                                                                               realm:@"EdenTest"
                                                                authenticationMethod:NSURLAuthenticationMethodHTTPBasic] autorelease];
#if defined(__EDENOS__) || defined(__RAVYNOS__)
            NSURLCredential *cred = [NSURLCredential credentialWithUser:@"alice"
                                                               password:@"s3cr3t"
                                                            persistence:NSURLCredentialPersistencePermanent];
            [[NSURLCredentialStorage sharedCredentialStorage] setDefaultCredential:cred forProtectionSpace:space];
            NSString *authURL = loopback_url(@"http", g_http_port, @"/basic-auth");
            char pbuf[16];
            snprintf(pbuf, sizeof(pbuf), "%u", g_http_port);
            int krc = spawn_self(argv[0], "--child-cred", "127.0.0.1", pbuf, [authURL UTF8String]);
            check("credentials.keychain_persist_restart", krc == 0, krc == 0 ? "child authenticated via Keychain" : "child auth failed");
#else
            NSURLCredential *cred = [NSURLCredential credentialWithUser:@"alice"
                                                               password:@"s3cr3t"
                                                            persistence:NSURLCredentialPersistenceForSession];
            [[NSURLCredentialStorage sharedCredentialStorage] setDefaultCredential:cred forProtectionSpace:space];
            NSURLCredential *got = [[NSURLCredentialStorage sharedCredentialStorage] defaultCredentialForProtectionSpace:space];
            BOOL ok = (got != nil && [[got user] isEqualToString:@"alice"] && [[got password] isEqualToString:@"s3cr3t"]);
            check("credentials.storage_lookup", ok, ok ? "alice:s3cr3t retrieved" : "missing cred");
#endif
            [[NSURLCredentialStorage sharedCredentialStorage] removeCredential:cred forProtectionSpace:space];
        }

        /* 8. NSURLCache max-age=60, ETag 304 Not Modified, removeAllCachedResponses */
        {
            NSURLCache *cache = [[[NSURLCache alloc] initWithMemoryCapacity:1024*1024
                                                               diskCapacity:2*1024*1024
                                                                   diskPath:@"/tmp/p8net4-cache"] autorelease];
            [cache removeAllCachedResponses];
            NSURLSessionConfiguration *cfg = [NSURLSessionConfiguration defaultSessionConfiguration];
            cfg.URLCache = cache;
            NSURLSession *sess = [NSURLSession sessionWithConfiguration:cfg];

            NSString *u1 = loopback_url(@"http", g_http_port, @"/cache-maxage");
            NSURLRequest *r1 = [NSURLRequest requestWithURL:[NSURL URLWithString:u1]];
            NSHTTPURLResponse *hr = nil; NSError *err = nil;
            NSData *d1 = sync_request(sess, r1, &hr, &err);
            NSData *d2 = sync_request(sess, r1, &hr, &err);
            NSString *s1 = d1 ? [[[NSString alloc] initWithData:d1 encoding:NSUTF8StringEncoding] autorelease] : @"";
            NSString *s2 = d2 ? [[[NSString alloc] initWithData:d2 encoding:NSUTF8StringEncoding] autorelease] : @"";
            [cache removeAllCachedResponses];
            NSData *d3 = sync_request(sess, r1, &hr, &err);
            NSString *s3 = d3 ? [[[NSString alloc] initWithData:d3 encoding:NSUTF8StringEncoding] autorelease] : @"";
            BOOL maxAgeOK = ([s1 isEqualToString:@"COUNT=1"] && [s2 isEqualToString:@"COUNT=1"] && [s3 isEqualToString:@"COUNT=2"]);
            char cdetail[128];
            snprintf(cdetail, sizeof(cdetail), "r1=%s r2=%s after_clear=%s", [s1 UTF8String], [s2 UTF8String], [s3 UTF8String]);
            check("cache.maxage_and_clear", maxAgeOK, cdetail);

            NSString *u2 = loopback_url(@"http", g_http_port, @"/cache-etag");
            NSURLRequest *r2 = [NSURLRequest requestWithURL:[NSURL URLWithString:u2]];
            NSData *e1 = sync_request(sess, r2, &hr, &err);
            NSData *e2 = sync_request(sess, r2, &hr, &err);
            NSString *es1 = e1 ? [[[NSString alloc] initWithData:e1 encoding:NSUTF8StringEncoding] autorelease] : @"";
            NSString *es2 = e2 ? [[[NSString alloc] initWithData:e2 encoding:NSUTF8StringEncoding] autorelease] : @"";
            BOOL etagOK = ([es1 isEqualToString:@"ETAG_BODY_V1"] && [es2 isEqualToString:@"ETAG_BODY_V1"] && g_etag_304_hits >= 1);
            snprintf(cdetail, sizeof(cdetail), "e1=%s e2=%s 304_hits=%d", [es1 UTF8String], [es2 UTF8String], g_etag_304_hits);
            check("cache.etag_304_revalidation", etagOK, cdetail);
            [sess finishTasksAndInvalidate];
        }

        /* 9. NSURLSessionWebSocketTask custom upgrade headers + text & binary echo */
        {
            P8TrustDelegate *del = [[[P8TrustDelegate alloc] init] autorelease];
            NSURLSession *sess = [NSURLSession sessionWithConfiguration:[NSURLSessionConfiguration ephemeralSessionConfiguration]
                                                               delegate:del
                                                          delegateQueue:nil];
#if defined(__EDENOS__) || defined(__RAVYNOS__)
            NSString *wsURL = loopback_url(@"wss", g_ws_port, @"/ws");
#else
            NSString *wsURL = loopback_url(@"ws", g_ws_port, @"/ws");
#endif
            NSMutableURLRequest *wreq = [NSMutableURLRequest requestWithURL:[NSURL URLWithString:wsURL]];
            [wreq setValue:@"eden-ws-42" forHTTPHeaderField:@"X-WS-Token"];
            NSURLSessionWebSocketTask *wt = [sess webSocketTaskWithRequest:wreq];
            [wt resume];

            __block BOOL txtOK = NO, binOK = NO;
            dispatch_semaphore_t sem = dispatch_semaphore_create(0);
            NSURLSessionWebSocketMessage *tmsg = [[[NSURLSessionWebSocketMessage alloc] initWithString:@"hello-eden-ws"] autorelease];
            [wt sendMessage:tmsg completionHandler:^(NSError *se) {
                if (!se) {
                    [wt receiveMessageWithCompletionHandler:^(NSURLSessionWebSocketMessage *rm, NSError *re) {
                        if (!re && rm.type == NSURLSessionWebSocketMessageTypeString && [rm.string isEqualToString:@"hello-eden-ws"]) {
                            txtOK = YES;
                        }
                        const uint8_t raw[4] = { 0xDE, 0xAD, 0xBE, 0xEF };
                        NSData *bd = [NSData dataWithBytes:raw length:4];
                        NSURLSessionWebSocketMessage *bmsg = [[[NSURLSessionWebSocketMessage alloc] initWithData:bd] autorelease];
                        [wt sendMessage:bmsg completionHandler:^(NSError *se2) {
                            if (!se2) {
                                [wt receiveMessageWithCompletionHandler:^(NSURLSessionWebSocketMessage *rm2, NSError *re2) {
                                    if (!re2 && rm2.type == NSURLSessionWebSocketMessageTypeData && [rm2.data isEqualToData:bd]) {
                                        binOK = YES;
                                    }
                                    dispatch_semaphore_signal(sem);
                                }];
                            } else {
                                dispatch_semaphore_signal(sem);
                            }
                        }];
                    }];
                } else {
                    dispatch_semaphore_signal(sem);
                }
            }];
            dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 15 * NSEC_PER_SEC));
            dispatch_release(sem);
            [wt cancelWithCloseCode:NSURLSessionWebSocketCloseCodeNormalClosure reason:nil];
            char wbuf[96];
            snprintf(wbuf, sizeof(wbuf), "hdr=%d text=%d bin=%d", g_ws_saw_token, txtOK, binOK);
            check("websocket.headers_text_binary_echo", g_ws_saw_token && txtOK && binOK, wbuf);
            [sess finishTasksAndInvalidate];
        }

        /* 10. Proxy / PAC & NSURLSession HTTP Proxy Routing */
        {
#if !defined(__EDENOS__) && !defined(__RAVYNOS__)
            NSDictionary *proxyDict = [NSDictionary dictionaryWithObjectsAndKeys:
                [NSNumber numberWithInt:1], @"HTTPEnable",
                @"127.0.0.1", @"HTTPProxy",
                [NSNumber numberWithInt:(int)g_proxy_port], @"HTTPPort",
                nil];
#endif
            CFMutableDictionaryRef cfProxyDict = CFDictionaryCreateMutable(kCFAllocatorDefault, 4,
                &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            int oneVal = 1, pportVal = (int)g_proxy_port;
            CFNumberRef cfOne = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &oneVal);
            CFNumberRef cfPPort = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &pportVal);
            CFDictionarySetValue(cfProxyDict, CFSTR("HTTPEnable"), cfOne);
            CFDictionarySetValue(cfProxyDict, CFSTR("HTTPProxy"), CFSTR("127.0.0.1"));
            CFDictionarySetValue(cfProxyDict, CFSTR("HTTPPort"), cfPPort);
            CFRelease(cfOne);
            CFRelease(cfPPort);

            NSString *pacTarget = loopback_url(@"http", g_http_port, @"/test");
            CFStringRef pacTargetCF = CFStringCreateWithCString(kCFAllocatorDefault, [pacTarget UTF8String], kCFStringEncodingUTF8);
            CFURLRef targetURL = CFURLCreateWithString(kCFAllocatorDefault, pacTargetCF, NULL);
            if (pacTargetCF) CFRelease(pacTargetCF);

            CFArrayRef urlProxies = CFNetworkCopyProxiesForURL(targetURL, cfProxyDict);
            BOOL urlProxyOK = NO;
            if (urlProxies && CFArrayGetCount(urlProxies) > 0) {
                CFDictionaryRef p0 = (CFDictionaryRef)CFArrayGetValueAtIndex(urlProxies, 0);
                CFStringRef ph = (CFStringRef)CFDictionaryGetValue(p0, kCFProxyHostNameKey);
                CFNumberRef pp = (CFNumberRef)CFDictionaryGetValue(p0, kCFProxyPortNumberKey);
                int pval = 0;
                if (pp) CFNumberGetValue(pp, kCFNumberIntType, &pval);
                if (ph && CFEqual(ph, CFSTR("127.0.0.1")) && pval == (int)g_proxy_port) urlProxyOK = YES;
            }
            if (urlProxies) CFRelease(urlProxies);
            check("proxy.copy_proxies_for_url", urlProxyOK, urlProxyOK ? "127.0.0.1 proxy matched" : "mismatch");

#if defined(__EDENOS__) || defined(__RAVYNOS__)
            NSString *pac = [NSString stringWithFormat:@"function FindProxyForURL(url, host) { return \"PROXY 127.0.0.1:%u; DIRECT\"; }", g_proxy_port];
            CFStringRef pacCF = CFStringCreateWithCString(kCFAllocatorDefault, [pac UTF8String], kCFStringEncodingUTF8);
            CFErrorRef pacErr = NULL;
            CFArrayRef pacProxies = CFNetworkCopyProxiesForAutoConfigurationScript(pacCF, targetURL, &pacErr);
            if (pacCF) CFRelease(pacCF);
            BOOL pacOK = NO;
            if (pacProxies && CFArrayGetCount(pacProxies) > 0) {
                CFDictionaryRef p0 = (CFDictionaryRef)CFArrayGetValueAtIndex(pacProxies, 0);
                CFStringRef ph = (CFStringRef)CFDictionaryGetValue(p0, kCFProxyHostNameKey);
                CFNumberRef pp = (CFNumberRef)CFDictionaryGetValue(p0, kCFProxyPortNumberKey);
                int pval = 0;
                if (pp) CFNumberGetValue(pp, kCFNumberIntType, &pval);
                if (ph && CFEqual(ph, CFSTR("127.0.0.1")) && pval == (int)g_proxy_port) pacOK = YES;
            }
            NSString *pacDesc = pacOK ? @"PAC matched proxy" : @"PAC mismatch";
            if (pacProxies) CFRelease(pacProxies);
            if (pacErr) CFRelease(pacErr);
            check("proxy.pac_evaluation", pacOK, [pacDesc UTF8String]);
#endif
            if (targetURL) CFRelease(targetURL);
#if defined(__EDENOS__) || defined(__RAVYNOS__)
            SCDynamicStoreRef store = SCDynamicStoreCreate(kCFAllocatorDefault, CFSTR("p8net4"), NULL, NULL);
            if (store) {
                SCDynamicStoreSetValue(store, CFSTR("State:/Network/Global/Proxies"), cfProxyDict);
            }
            CFDictionaryRef sysProx = CFNetworkCopySystemProxySettings();
            BOOL sysOK = (sysProx != NULL && CFDictionaryGetValue(sysProx, CFSTR("HTTPProxy")) != NULL);
            if (sysProx) CFRelease(sysProx);
            check("proxy.scdynamicstore_system_settings", sysOK, sysOK ? "SCDynamicStore proxy active" : "missing system proxy");

            NSURLSessionConfiguration *pcfg = [NSURLSessionConfiguration ephemeralSessionConfiguration];
            NSURLSession *psess = [NSURLSession sessionWithConfiguration:pcfg];
#else
            NSURLSessionConfiguration *pcfg = [NSURLSessionConfiguration ephemeralSessionConfiguration];
            pcfg.connectionProxyDictionary = proxyDict;
            NSURLSession *psess = [NSURLSession sessionWithConfiguration:pcfg];
#endif
            CFRelease(cfProxyDict);
            NSString *pu = loopback_url(@"http", g_http_port, @"/proxy-test");
            NSHTTPURLResponse *phr = nil; NSError *perr = nil;
            NSData *pd = sync_request(psess, [NSURLRequest requestWithURL:[NSURL URLWithString:pu]], &phr, &perr);
            NSString *pbody = pd ? [[[NSString alloc] initWithData:pd encoding:NSUTF8StringEncoding] autorelease] : @"";
            check("proxy.urlsession_http_routing", perr == nil && [phr statusCode] == 200 && [pbody isEqualToString:@"PROXIED_OK"] && g_proxy_hits >= 1, [pbody UTF8String]);
            [psess finishTasksAndInvalidate];
#if defined(__EDENOS__) || defined(__RAVYNOS__)
            if (store) {
                SCDynamicStoreRemoveValue(store, CFSTR("State:/Network/Global/Proxies"));
                CFRelease(store);
            }
#endif
        }

        /* 11. CFNetServices smoke */
        {
            CFNetServiceRef svc = CFNetServiceCreate(kCFAllocatorDefault, CFSTR("local."), CFSTR("_http._tcp."), CFSTR("EdenP8Net4Smoke"), (SInt32)g_http_port);
            BOOL ok = (svc != NULL);
            if (svc) {
                CFStringRef nm = CFNetServiceGetName(svc);
                if (!nm || !CFEqual(nm, CFSTR("EdenP8Net4Smoke"))) ok = NO;
                CFNetServiceClientContext ctx = {0};
                CFNetServiceSetClient(svc, NULL, &ctx);
                CFNetServiceCancel(svc);
                CFRelease(svc);
            }
            check("cfnetservices.create_and_lifecycle", ok, ok ? "CFNetServiceCreate + Cancel OK" : "failed");
        }

        /* Shutdown loopback servers cleanly */
        g_http_stop = 1; g_proxy_stop = 1; g_ws_stop = 1;
        pthread_join(th_http, NULL); close(g_http_listen_fd);
        pthread_join(th_proxy, NULL); close(g_proxy_listen_fd);
        pthread_join(th_ws, NULL); close(g_ws_listen_fd);
#if defined(__EDENOS__) || defined(__RAVYNOS__)
        g_h2_stop = 1; g_h3_stop = 1;
        pthread_join(th_h2, NULL); close(g_h2_listen_fd);
        pthread_join(th_h3, NULL); close(g_h3_udp_fd);
        if (g_tls_ctx) SSL_CTX_free(g_tls_ctx);
        if (g_tls_cert) X509_free(g_tls_cert);
        if (g_tls_pkey) EVP_PKEY_free(g_tls_pkey);
#endif
        unlink("/tmp/p8net4-cookies.sqlite");

        printf("HB-P8-NET-4-probe FAILS=%d\n", g_fails);
        fflush(stdout);
        return g_fails == 0 ? 0 : 1;
    }
}
