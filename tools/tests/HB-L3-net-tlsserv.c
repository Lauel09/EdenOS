/* SPDX-License-Identifier: MPL-2.0 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <dlfcn.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define SSL_FILETYPE_PEM 1
#define SSL_CTRL_SET_MIN_PROTO_VERSION 123
#define SSL_CTRL_SET_MAX_PROTO_VERSION 124
#define TLS1_3_VERSION 0x0304

int main(int argc, char **argv) {
    if (argc < 4) return 2;
    int port = atoi(argv[1]);
    const char *cert_path = argv[2];
    const char *key_path = argv[3];
    signal(SIGPIPE, SIG_IGN);

    void *hc = dlopen("/usr/local/lib/libcrypto.3.dylib", RTLD_LAZY | RTLD_GLOBAL);
    if (!hc) hc = dlopen("/opt/homebrew/opt/openssl@3/lib/libcrypto.3.dylib", RTLD_LAZY | RTLD_GLOBAL);
    void *hs = dlopen("/usr/local/lib/libssl.3.dylib", RTLD_LAZY | RTLD_LOCAL);
    if (!hs) hs = dlopen("/opt/homebrew/opt/openssl@3/lib/libssl.3.dylib", RTLD_LAZY | RTLD_LOCAL);
    if (!hs) { fprintf(stderr, "tlsserv: dlopen libssl failed: %s\n", dlerror()); return 3; }

    const void *(*TLS_server_method)(void) = dlsym(hs, "TLS_server_method");
    void *(*SSL_CTX_new)(const void *) = dlsym(hs, "SSL_CTX_new");
    long (*SSL_CTX_ctrl)(void *, int, long, void *) = dlsym(hs, "SSL_CTX_ctrl");
    int (*SSL_CTX_use_certificate_chain_file)(void *, const char *) = dlsym(hs, "SSL_CTX_use_certificate_chain_file");
    int (*SSL_CTX_use_PrivateKey_file)(void *, const char *, int) = dlsym(hs, "SSL_CTX_use_PrivateKey_file");
    void *(*SSL_new)(void *) = dlsym(hs, "SSL_new");
    void (*SSL_free)(void *) = dlsym(hs, "SSL_free");
    int (*SSL_set_fd)(void *, int) = dlsym(hs, "SSL_set_fd");
    int (*SSL_accept)(void *) = dlsym(hs, "SSL_accept");
    int (*SSL_read)(void *, void *, int) = dlsym(hs, "SSL_read");
    int (*SSL_write)(void *, const void *, int) = dlsym(hs, "SSL_write");
    int (*SSL_shutdown)(void *) = dlsym(hs, "SSL_shutdown");

    void *ctx = SSL_CTX_new(TLS_server_method());
    if (!ctx) return 4;
    SSL_CTX_ctrl(ctx, SSL_CTRL_SET_MIN_PROTO_VERSION, TLS1_3_VERSION, NULL);
    SSL_CTX_ctrl(ctx, SSL_CTRL_SET_MAX_PROTO_VERSION, TLS1_3_VERSION, NULL);
    if (SSL_CTX_use_certificate_chain_file(ctx, cert_path) != 1) { fprintf(stderr, "tlsserv: cert load fail %s\n", cert_path); return 5; }
    if (SSL_CTX_use_PrivateKey_file(ctx, key_path, SSL_FILETYPE_PEM) != 1) { fprintf(stderr, "tlsserv: key load fail %s\n", key_path); return 6; }

    int lfd = socket(AF_INET, SOCK_STREAM, 0);
    if (lfd < 0) return 7;
    int one = 1;
    setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    struct sockaddr_in sin = {0};
    sin.sin_len = sizeof(sin);
    sin.sin_family = AF_INET;
    sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    sin.sin_port = htons((uint16_t)port);
    if (bind(lfd, (struct sockaddr *)&sin, sizeof(sin)) < 0) { perror("bind"); return 8; }
    if (listen(lfd, 16) < 0) { perror("listen"); return 9; }

    printf("LISTENING %d\n", port);
    fflush(stdout);

    const char *resp = "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: 14\r\nConnection: close\r\n\r\nEDEN-TLS13-OK\n";
    for (;;) {
        int cfd = accept(lfd, NULL, NULL);
        if (cfd < 0) continue;
        void *ssl = SSL_new(ctx);
        SSL_set_fd(ssl, cfd);
        if (SSL_accept(ssl) == 1) {
            char req[1024];
            int n = SSL_read(ssl, req, (int)sizeof(req) - 1);
            if (n > 0) {
                SSL_write(ssl, resp, (int)strlen(resp));
            }
            SSL_shutdown(ssl);
        }
        SSL_free(ssl);
        close(cfd);
    }
    return 0;
}
