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
    int (*SSL_get_error)(const void *, int);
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
    EDEN_LOAD(SSL_get_error, SSL_get_error);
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

static int eden_write_ca_file(const char *suffix, const char *cert_data, char *out, size_t outsz) {
    snprintf(out, outsz, "/tmp/eden-https-%d-%s.pem", (int)getpid(), suffix);
    const char *begin = cert_data;
    const char *last = NULL;
    while ((begin = strstr(begin, "-----BEGIN CERTIFICATE-----")) != NULL) {
        last = begin;
        begin++;
    }
    if (!last)
        last = cert_data;
    FILE *f = fopen(out, "wb");
    if (!f)
        return -1;
    size_t n = strlen(last);
    int ok = fwrite(last, 1, n, f) == n && fclose(f) == 0;
    return ok ? 0 : -1;
}

static void eden_sink_hash_update(uint64_t *h, const uint8_t *p, size_t n) {
    uint64_t v = *h;
    for (size_t i = 0; i < n; i++) {
        v ^= p[i];
        v *= 1099511628211ULL;
    }
    *h = v;
}

typedef struct {
    uint64_t chunk_rem;
    char line[64];
    size_t line_len;
    int expect_crlf;
    int zero_seen;
    int done;
    int bad;
} eden_sink_chunk_t;

static void eden_sink_chunk_feed(eden_sink_chunk_t *cs, const uint8_t *p, size_t n, uint64_t *hash,
                                 uint64_t *bytes) {
    size_t i = 0;
    while (i < n && !cs->done && !cs->bad) {
        if (cs->chunk_rem > 0) {
            size_t take = n - i;
            if (take > cs->chunk_rem)
                take = (size_t)cs->chunk_rem;
            eden_sink_hash_update(hash, p + i, take);
            *bytes += take;
            cs->chunk_rem -= take;
            i += take;
            if (cs->chunk_rem == 0)
                cs->expect_crlf = 2;
        } else if (cs->expect_crlf > 0) {
            uint8_t expect = cs->expect_crlf == 2 ? '\r' : '\n';
            if (p[i] != expect) {
                cs->bad = 1;
                break;
            }
            i++;
            cs->expect_crlf--;
            if (cs->expect_crlf == 0 && cs->zero_seen)
                cs->done = 1;
        } else {
            uint8_t c = p[i++];
            if (c == '\n') {
                cs->line[cs->line_len] = '\0';
                char *endp = NULL;
                unsigned long long sz = strtoull(cs->line, &endp, 16);
                if (endp == cs->line || (endp && *endp != '\0')) {
                    cs->bad = 1;
                    break;
                }
                cs->line_len = 0;
                if (sz == 0) {
                    cs->zero_seen = 1;
                    cs->expect_crlf = 2;
                } else {
                    cs->chunk_rem = (uint64_t)sz;
                }
            } else if (c != '\r') {
                if (cs->line_len + 1 >= sizeof(cs->line)) {
                    cs->bad = 1;
                    break;
                }
                cs->line[cs->line_len++] = (char)c;
            }
        }
    }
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
    const char *ca_file;
    int lfd;
    uint16_t port;
    int delay_ms;
    int fixed_ok;
    int sink_upload;
    volatile uint64_t sink_bytes;
    volatile uint64_t sink_hash;
    volatile int sink_chunked;
    volatile int sink_had_content_length;
    volatile uint64_t sink_content_length;
    int raw_mode;
    const uint8_t *raw_response;
    size_t raw_response_len;
    size_t raw_prefix_len;
    int raw_pause_ms;
    int raw_truncate;
    char req_headers[4096];
    volatile size_t req_headers_len;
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
            if (s->raw_mode) {
                char req[8192] = {0};
                size_t reqlen = 0;
                int hdr_done = 0;
                while (!s->stop && !hdr_done) {
                    char buf[4096];
                    int n = s->ossl.SSL_read(ssl, buf, (int)sizeof(buf));
                    if (n <= 0) {
                        int se = s->ossl.SSL_get_error(ssl, n);
                        if (se == 2 || se == 3) {
                            struct pollfd pfd = {.fd = cfd, .events = se == 2 ? POLLIN : POLLOUT};
                            poll(&pfd, 1, 100);
                            continue;
                        }
                        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
                            continue;
                        if (n < 0 && errno == EINTR)
                            continue;
                        break;
                    }
                    size_t copy = (size_t)n;
                    if (copy > sizeof(req) - 1 - reqlen)
                        copy = sizeof(req) - 1 - reqlen;
                    memcpy(req + reqlen, buf, copy);
                    reqlen += copy;
                    req[reqlen] = '\0';
                    if (strstr(req, "\r\n\r\n"))
                        hdr_done = 1;
                }
                size_t keep =
                    reqlen < sizeof(s->req_headers) - 1 ? reqlen : sizeof(s->req_headers) - 1;
                memcpy(s->req_headers, req, keep);
                s->req_headers[keep] = '\0';
                s->req_headers_len = keep;
                size_t prefix = s->raw_response_len;
                if (s->raw_prefix_len > 0 && s->raw_prefix_len < prefix)
                    prefix = s->raw_prefix_len;
                size_t off = 0;
                while (off < prefix && !s->stop) {
                    int w = s->ossl.SSL_write(ssl, s->raw_response + off, (int)(prefix - off));
                    if (w <= 0)
                        break;
                    off += (size_t)w;
                }
                if (s->raw_pause_ms > 0) {
                    for (int waited = 0; waited < s->raw_pause_ms && !s->stop; waited += 20) {
                        struct timespec ts = {0, 20 * 1000 * 1000};
                        nanosleep(&ts, NULL);
                    }
                }
                if (!s->raw_truncate && !s->stop) {
                    while (off < s->raw_response_len) {
                        int w = s->ossl.SSL_write(ssl, s->raw_response + off,
                                                  (int)(s->raw_response_len - off));
                        if (w <= 0)
                            break;
                        off += (size_t)w;
                    }
                    s->ossl.SSL_shutdown(ssl);
                }
            } else if (s->sink_upload) {
                char *hdr = NULL;
                size_t hlen = 0, hcap = 0;
                int have_headers = 0, has_cl = 0, chunked = 0, body_done = 0;
                size_t content_length = 0;
                uint64_t hash = 1469598103934665603ULL, bytes = 0;
                eden_sink_chunk_t cs;
                memset(&cs, 0, sizeof(cs));
                while (!s->stop && !body_done) {
                    char buf[8192];
                    int n = s->ossl.SSL_read(ssl, buf, (int)sizeof(buf));
                    if (n <= 0) {
                        int se = s->ossl.SSL_get_error(ssl, n);
                        if (se == 2 || se == 3) {
                            struct pollfd pfd = {.fd = cfd, .events = se == 2 ? POLLIN : POLLOUT};
                            poll(&pfd, 1, 100);
                            continue;
                        }
                        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
                            continue;
                        if (n < 0 && errno == EINTR)
                            continue;
                        break;
                    }
                    if (!have_headers) {
                        if (hlen + (size_t)n + 1 > hcap) {
                            size_t ncap = hcap ? hcap * 2 : 16384;
                            while (ncap < hlen + (size_t)n + 1)
                                ncap *= 2;
                            char *nh = (char *)realloc(hdr, ncap);
                            if (!nh)
                                break;
                            hdr = nh;
                            hcap = ncap;
                        }
                        memcpy(hdr + hlen, buf, (size_t)n);
                        hlen += (size_t)n;
                        hdr[hlen] = '\0';
                        char *end = strstr(hdr, "\r\n\r\n");
                        if (!end)
                            continue;
                        have_headers = 1;
                        size_t body_off = (size_t)(end + 4 - hdr);
                        const char *cl = strcasestr(hdr, "\r\nContent-Length:");
                        if (cl && cl < end) {
                            const char *colon = strchr(cl, ':');
                            if (colon) {
                                colon++;
                                while (*colon == ' ' || *colon == '\t')
                                    colon++;
                                content_length = (size_t)strtoull(colon, NULL, 10);
                                has_cl = 1;
                            }
                        }
                        const char *te = strcasestr(hdr, "\r\nTransfer-Encoding:");
                        if (te && te < end && strcasestr(te, "chunked"))
                            chunked = 1;
                        size_t extra = hlen - body_off;
                        if (has_cl) {
                            size_t take = extra;
                            if ((uint64_t)bytes + take > (uint64_t)content_length)
                                take = (size_t)((uint64_t)content_length - bytes);
                            eden_sink_hash_update(&hash, (const uint8_t *)hdr + body_off, take);
                            bytes += take;
                            if (bytes >= content_length)
                                body_done = 1;
                        } else if (chunked) {
                            eden_sink_chunk_feed(&cs, (const uint8_t *)hdr + body_off, extra, &hash,
                                                 &bytes);
                            if (cs.done)
                                body_done = 1;
                        } else {
                            body_done = 1;
                        }
                    } else if (has_cl) {
                        size_t take = (size_t)n;
                        if ((uint64_t)bytes + take > (uint64_t)content_length)
                            take = (size_t)((uint64_t)content_length - bytes);
                        eden_sink_hash_update(&hash, (const uint8_t *)buf, take);
                        bytes += take;
                        if (bytes >= content_length)
                            body_done = 1;
                    } else if (chunked) {
                        eden_sink_chunk_feed(&cs, (const uint8_t *)buf, (size_t)n, &hash, &bytes);
                        if (cs.done)
                            body_done = 1;
                    } else {
                        body_done = 1;
                    }
                }
                s->sink_bytes = bytes;
                s->sink_hash = hash;
                s->sink_chunked = chunked;
                s->sink_had_content_length = has_cl;
                s->sink_content_length = (uint64_t)content_length;
                if (!s->stop && hdr) {
                    static const char ok_resp[] =
                        "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\n"
                        "Content-Length: 2\r\nConnection: close\r\n\r\nOK";
                    size_t off = 0, rlen = sizeof(ok_resp) - 1;
                    while (off < rlen) {
                        int w = s->ossl.SSL_write(ssl, ok_resp + off, (int)(rlen - off));
                        if (w <= 0)
                            break;
                        off += (size_t)w;
                    }
                    s->ossl.SSL_shutdown(ssl);
                }
                free(hdr);
            } else {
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
        }
        if (s->raw_mode && s->raw_truncate) {
            struct linger lg = {1, 0};
            setsockopt(cfd, SOL_SOCKET, SO_LINGER, &lg, sizeof(lg));
        }
        s->ossl.SSL_free(ssl);
        close(cfd);
    }
    return NULL;
}

static int eden_https_server_start_full(eden_https_server_t *s, const char *cert_data,
                                        const char *key_data, int delay_ms, int fixed_ok,
                                        int sink_upload, const uint8_t *raw_response,
                                        size_t raw_response_len, size_t raw_prefix_len,
                                        int raw_pause_ms, int raw_truncate) {
    memset(s, 0, sizeof(*s));
    signal(SIGPIPE, SIG_IGN);
    static int server_seq = 0;
    int seq = ++server_seq;
    char certf[256], keyf[256], caf[256], ctag[32], ktag[32], catag[32];
    snprintf(ctag, sizeof(ctag), "cert-%d", seq);
    snprintf(ktag, sizeof(ktag), "key-%d", seq);
    snprintf(catag, sizeof(catag), "ca-%d", seq);
    if (eden_write_temp_file(ctag, cert_data, certf, sizeof(certf)) != 0 ||
        eden_write_temp_file(ktag, key_data, keyf, sizeof(keyf)) != 0 ||
        eden_write_ca_file(catag, cert_data, caf, sizeof(caf)) != 0)
        return -1;
    s->cert_file = strdup(certf);
    s->key_file = strdup(keyf);
    s->ca_file = strdup(caf);
    s->delay_ms = delay_ms;
    s->fixed_ok = fixed_ok;
    s->sink_upload = sink_upload;
    s->raw_mode = raw_response != NULL;
    s->raw_response = raw_response;
    s->raw_response_len = raw_response_len;
    s->raw_prefix_len = raw_prefix_len;
    s->raw_pause_ms = raw_pause_ms;
    s->raw_truncate = raw_truncate;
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

static int eden_https_server_start_ex(eden_https_server_t *s, const char *cert_data,
                                      const char *key_data, int delay_ms, int fixed_ok,
                                      int sink_upload) {
    return eden_https_server_start_full(s, cert_data, key_data, delay_ms, fixed_ok, sink_upload,
                                        NULL, 0, 0, 0, 0);
}

static inline int eden_https_server_start_raw(eden_https_server_t *s, const char *cert_data,
                                              const char *key_data, const uint8_t *raw_response,
                                              size_t raw_response_len, size_t raw_prefix_len,
                                              int raw_pause_ms, int raw_truncate) {
    return eden_https_server_start_full(s, cert_data, key_data, 0, 1, 0, raw_response,
                                        raw_response_len, raw_prefix_len, raw_pause_ms,
                                        raw_truncate);
}

static inline int eden_https_server_start(eden_https_server_t *s, const char *cert_data,
                                          const char *key_data, int delay_ms, int fixed_ok) {
    return eden_https_server_start_ex(s, cert_data, key_data, delay_ms, fixed_ok, 0);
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
    if (s->ca_file)
        unlink(s->ca_file);
    free((void *)s->cert_file);
    free((void *)s->key_file);
    free((void *)s->ca_file);
    s->ctx = NULL;
}

#endif
