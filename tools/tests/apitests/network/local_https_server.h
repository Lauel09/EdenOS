/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Loopback HTTPS/1.1 test server for macOS and EdenOS differential probes.
 * OpenSSL is loaded with dlopen so the probe needs no -lssl at link time. */
#ifndef EDEN_LOCAL_HTTPS_SERVER_H
#define EDEN_LOCAL_HTTPS_SERVER_H

#include <dlfcn.h>
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <arpa/inet.h>

#include "local_https_certs.h"

typedef struct {
    const void *(*TLS_server_method)(void);
    void *(*SSL_CTX_new)(const void *);
    void (*SSL_CTX_free)(void *);
    int (*SSL_CTX_use_certificate_chain_file)(void *, const char *);
    int (*SSL_CTX_use_PrivateKey_file)(void *, const char *, int);
    void *(*SSL_new)(void *);
    void (*SSL_free)(void *);
    int (*SSL_set_fd)(void *, int);
    int (*SSL_accept)(void *);
    int (*SSL_read)(void *, void *, int);
    int (*SSL_write)(void *, const void *, int);
    int (*SSL_shutdown)(void *);
} eden_ossl_t;

static int eden_ossl_load(eden_ossl_t *o) {
    static const char *crypto_paths[] = {
        "/usr/lib/libcrypto.3.dylib", "/opt/homebrew/opt/openssl@3/lib/libcrypto.3.dylib",
        "/usr/local/opt/openssl@3/lib/libcrypto.3.dylib", "/usr/local/lib/libcrypto.3.dylib", NULL};
    static const char *ssl_paths[] = {
        "/usr/lib/libssl.3.dylib", "/opt/homebrew/opt/openssl@3/lib/libssl.3.dylib",
        "/usr/local/opt/openssl@3/lib/libssl.3.dylib", "/usr/local/lib/libssl.3.dylib", NULL};
    void *hc = NULL, *hs = NULL;
    for (int i = 0; crypto_paths[i] && !hc; i++)
        hc = dlopen(crypto_paths[i], RTLD_LAZY | RTLD_GLOBAL);
    for (int i = 0; ssl_paths[i] && !hs; i++)
        hs = dlopen(ssl_paths[i], RTLD_LAZY | RTLD_LOCAL);
    if (!hs)
        return -1;
    memset(o, 0, sizeof(*o));
    int missing = 0;
#define EDEN_LOAD(field, name)                                                                     \
    do {                                                                                           \
        void *sym = dlsym(hs, #name);                                                              \
        if (!sym)                                                                                  \
            missing = 1;                                                                           \
        memcpy(&o->field, &sym, sizeof(sym));                                                      \
    } while (0)
    EDEN_LOAD(TLS_server_method, TLS_server_method);
    EDEN_LOAD(SSL_CTX_new, SSL_CTX_new);
    EDEN_LOAD(SSL_CTX_free, SSL_CTX_free);
    EDEN_LOAD(SSL_CTX_use_certificate_chain_file, SSL_CTX_use_certificate_chain_file);
    EDEN_LOAD(SSL_CTX_use_PrivateKey_file, SSL_CTX_use_PrivateKey_file);
    EDEN_LOAD(SSL_new, SSL_new);
    EDEN_LOAD(SSL_free, SSL_free);
    EDEN_LOAD(SSL_set_fd, SSL_set_fd);
    EDEN_LOAD(SSL_accept, SSL_accept);
    EDEN_LOAD(SSL_read, SSL_read);
    EDEN_LOAD(SSL_write, SSL_write);
    EDEN_LOAD(SSL_shutdown, SSL_shutdown);
#undef EDEN_LOAD
    (void)hc;
    return missing ? -1 : 0;
}

static int eden_write_temp_file(const char *suffix, const char *data, char *out, size_t outsz) {
    snprintf(out, outsz, "/tmp/eden-https-%d-%s.pem", (int)getpid(), suffix);
    FILE *f = fopen(out, "wb");
    if (!f)
        return -1;
    size_t n = strlen(data);
    int ok = fwrite(data, 1, n, f) == n && fclose(f) == 0;
    return ok ? 0 : -1;
}

static int eden_chunked_complete(const char *buf, size_t len, size_t off) {
    size_t pos = off;
    while (pos + 2 <= len) {
        size_t line_end = pos;
        while (line_end + 1 < len && !(buf[line_end] == '\r' && buf[line_end + 1] == '\n'))
            line_end++;
        if (line_end + 1 >= len)
            return 0;
        char szbuf[32];
        size_t sl = line_end - pos;
        if (sl >= sizeof(szbuf))
            return 0;
        memcpy(szbuf, buf + pos, sl);
        szbuf[sl] = '\0';
        char *endp = NULL;
        unsigned long chunk = strtoul(szbuf, &endp, 16);
        if (endp == szbuf)
            return 0;
        pos = line_end + 2;
        if (chunk == 0)
            return 1;
        if (chunk > len - pos)
            return 0;
        pos += chunk;
        if (pos + 2 > len || buf[pos] != '\r' || buf[pos + 1] != '\n')
            return 0;
        pos += 2;
    }
    return 0;
}

typedef struct {
    eden_ossl_t ossl;
    void *ctx;
    const char *cert_file;
    const char *key_file;
    int lfd;
    uint16_t port;
    int delay_ms;
    int fixed_ok;
    volatile int stop;
    volatile int connections;
    pthread_t thread;
} eden_https_server_t;

static void *eden_https_server_loop(void *arg) {
    eden_https_server_t *s = (eden_https_server_t *)arg;
    while (!s->stop) {
        struct pollfd pfd = {.fd = s->lfd, .events = POLLIN};
        if (poll(&pfd, 1, 50) <= 0)
            continue;
        int cfd = accept(s->lfd, NULL, NULL);
        if (cfd < 0)
            continue;
        s->connections++;
        void *ssl = s->ossl.SSL_new(s->ctx);
        s->ossl.SSL_set_fd(ssl, cfd);
        if (s->ossl.SSL_accept(ssl) == 1) {
            char *req = NULL;
            size_t len = 0, cap = 0;
            char buf[8192];
            size_t content_length = 0;
            size_t body_offset = 0;
            int have_headers = 0;
            int chunked = 0;
            while (!s->stop) {
                int n = s->ossl.SSL_read(ssl, buf, (int)sizeof(buf));
                if (n <= 0)
                    break;
                if (len + (size_t)n + 1 > cap) {
                    size_t ncap = cap ? cap * 2 : 16384;
                    while (ncap < len + (size_t)n + 1)
                        ncap *= 2;
                    char *nr = (char *)realloc(req, ncap);
                    if (!nr)
                        break;
                    req = nr;
                    cap = ncap;
                }
                memcpy(req + len, buf, (size_t)n);
                len += (size_t)n;
                req[len] = '\0';
                if (!have_headers) {
                    char *end = strstr(req, "\r\n\r\n");
                    if (end) {
                        have_headers = 1;
                        body_offset = (size_t)(end + 4 - req);
                        const char *cl = strcasestr(req, "\r\nContent-Length:");
                        if (cl && cl < end) {
                            const char *colon = strchr(cl, ':');
                            if (colon) {
                                cl = colon + 1;
                                while (*cl == ' ' || *cl == '\t')
                                    cl++;
                                content_length = (size_t)strtoull(cl, NULL, 10);
                            }
                        }
                        const char *te = strcasestr(req, "\r\nTransfer-Encoding:");
                        if (te && te < end && strcasestr(te, "chunked"))
                            chunked = 1;
                    }
                }
                if (have_headers) {
                    if (content_length > 0) {
                        if (len >= body_offset + content_length)
                            break;
                    } else if (chunked) {
                        if (eden_chunked_complete(req, len, body_offset))
                            break;
                    } else {
                        break;
                    }
                }
            }
            if (s->delay_ms > 0) {
                for (int waited = 0; waited < s->delay_ms && !s->stop; waited += 50) {
                    struct timespec ts = {0, 50 * 1000 * 1000};
                    nanosleep(&ts, NULL);
                }
            }
            if (!s->stop && req) {
                char hdr[256];
                const char *body = "OK";
                size_t elen = len;
                if (s->fixed_ok) {
                    elen = 2;
                    int hn = snprintf(hdr, sizeof(hdr),
                                      "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\n"
                                      "Content-Length: %zu\r\nConnection: close\r\n\r\n",
                                      elen);
                    size_t off = 0;
                    while (off < (size_t)hn) {
                        int w = s->ossl.SSL_write(ssl, hdr + off, hn - (int)off);
                        if (w <= 0)
                            break;
                        off += (size_t)w;
                    }
                } else {
                    int hn = snprintf(hdr, sizeof(hdr),
                                      "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\n"
                                      "Content-Length: %zu\r\nConnection: close\r\n\r\n",
                                      elen);
                    size_t off = 0;
                    while (off < (size_t)hn) {
                        int w = s->ossl.SSL_write(ssl, hdr + off, hn - (int)off);
                        if (w <= 0)
                            break;
                        off += (size_t)w;
                    }
                    body = req;
                }
                size_t off = 0;
                while (off < elen) {
                    int w = s->ossl.SSL_write(ssl, body + off, (int)(elen - off));
                    if (w <= 0)
                        break;
                    off += (size_t)w;
                }
                s->ossl.SSL_shutdown(ssl);
            }
            free(req);
        }
        s->ossl.SSL_free(ssl);
        close(cfd);
    }
    return NULL;
}

static int eden_https_server_start(eden_https_server_t *s, const char *cert_data,
                                   const char *key_data, int delay_ms, int fixed_ok) {
    memset(s, 0, sizeof(*s));
    signal(SIGPIPE, SIG_IGN);
    static int server_seq = 0;
    int seq = ++server_seq;
    char certf[256], keyf[256], ctag[32], ktag[32];
    snprintf(ctag, sizeof(ctag), "cert-%d", seq);
    snprintf(ktag, sizeof(ktag), "key-%d", seq);
    if (eden_write_temp_file(ctag, cert_data, certf, sizeof(certf)) != 0 ||
        eden_write_temp_file(ktag, key_data, keyf, sizeof(keyf)) != 0)
        return -1;
    s->cert_file = strdup(certf);
    s->key_file = strdup(keyf);
    s->delay_ms = delay_ms;
    s->fixed_ok = fixed_ok;
    if (eden_ossl_load(&s->ossl) != 0)
        return -1;
    s->ctx = s->ossl.SSL_CTX_new(s->ossl.TLS_server_method());
    if (!s->ctx)
        return -1;
    if (s->ossl.SSL_CTX_use_certificate_chain_file(s->ctx, certf) != 1 ||
        s->ossl.SSL_CTX_use_PrivateKey_file(s->ctx, keyf, 1) != 1)
        return -1;
    s->lfd = socket(AF_INET, SOCK_STREAM, 0);
    if (s->lfd < 0)
        return -1;
    int one = 1;
    setsockopt(s->lfd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_len = sizeof(sa);
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    sa.sin_port = 0;
    if (bind(s->lfd, (struct sockaddr *)&sa, sizeof(sa)) != 0 || listen(s->lfd, 16) != 0)
        return -1;
    socklen_t sl = sizeof(sa);
    if (getsockname(s->lfd, (struct sockaddr *)&sa, &sl) != 0)
        return -1;
    s->port = ntohs(sa.sin_port);
    if (pthread_create(&s->thread, NULL, eden_https_server_loop, s) != 0)
        return -1;
    return 0;
}

static void eden_https_server_stop(eden_https_server_t *s) {
    if (!s || !s->ctx)
        return;
    s->stop = 1;
    shutdown(s->lfd, SHUT_RDWR);
    close(s->lfd);
    pthread_join(s->thread, NULL);
    if (s->ctx)
        s->ossl.SSL_CTX_free(s->ctx);
    if (s->cert_file)
        unlink(s->cert_file);
    if (s->key_file)
        unlink(s->key_file);
    free((void *)s->cert_file);
    free((void *)s->key_file);
    s->ctx = NULL;
}

#endif
