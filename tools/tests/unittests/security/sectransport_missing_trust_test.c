/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

/* Issue #194: SecureTransport client must fail when peerTrust is missing. */

#include "SecEden.h"
#include "Security.h"

#include <CoreFoundation/CoreFoundation.h>
#include <errno.h>
#include <openssl/err.h>
#include <openssl/ssl.h>
#include <pthread.h>
#include <stdbool.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static int g_fails = 0;
static bool g_cert_create_fails = false;
static bool g_trust_eval_ok = true;

static void check(const char *name, int cond) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

/* Minimal Security.framework stubs used by SecEdenTLS.c under test. */
SecCertificateRef SecCertificateCreateWithData(CFAllocatorRef alloc, CFDataRef data) {
    (void)alloc;
    (void)data;
    if (g_cert_create_fails)
        return NULL;
    return (SecCertificateRef)CFRetain(CFSTR("eden-test-cert"));
}
CFDataRef SecCertificateCopyData(SecCertificateRef cert) {
    (void)cert;
    return NULL;
}
CFTypeID SecCertificateGetTypeID(void) {
    return 0x5101;
}
CFTypeID SecIdentityGetTypeID(void) {
    return 0x5102;
}
CFTypeID SecKeyGetTypeID(void) {
    return 0x5103;
}
OSStatus SecIdentityCopyCertificate(SecIdentityRef identity, SecCertificateRef *cert) {
    (void)identity;
    (void)cert;
    return -1;
}
OSStatus SecIdentityCopyPrivateKey(SecIdentityRef identity, SecKeyRef *key) {
    (void)identity;
    (void)key;
    return -1;
}
CFDataRef SecKeyCopyExternalRepresentation(SecKeyRef key, CFErrorRef *error) {
    (void)key;
    if (error)
        *error = NULL;
    return NULL;
}
SecPolicyRef SecPolicyCreateSSL(Boolean server, CFStringRef hostname) {
    (void)server;
    (void)hostname;
    return (SecPolicyRef)CFRetain(CFSTR("eden-test-policy"));
}
OSStatus SecTrustCreateWithCertificates(CFTypeRef certs, CFTypeRef policies, SecTrustRef *trust) {
    (void)certs;
    (void)policies;
    if (!trust)
        return -50;
    *trust = (SecTrustRef)CFRetain(CFSTR("eden-test-trust"));
    return 0;
}
OSStatus SecTrustSetAnchorCertificates(SecTrustRef trust, CFArrayRef anchors) {
    (void)trust;
    (void)anchors;
    return 0;
}
OSStatus SecTrustSetAnchorCertificatesOnly(SecTrustRef trust, Boolean only) {
    (void)trust;
    (void)only;
    return 0;
}
bool SecTrustEvaluateWithError(SecTrustRef trust, CFErrorRef *error) {
    (void)trust;
    if (error)
        *error = NULL;
    return g_trust_eval_ok;
}

static OSStatus fd_read(SSLConnectionRef connection, void *data, size_t *dataLength) {
    int fd = (int)(intptr_t)connection;
    size_t want = *dataLength;
    ssize_t n = read(fd, data, want);
    if (n < 0)
        return errno == EAGAIN ? errSSLWouldBlock : errSSLClosedAbort;
    if (n == 0)
        return errSSLClosedGraceful;
    *dataLength = (size_t)n;
    return 0;
}
static OSStatus fd_write(SSLConnectionRef connection, const void *data, size_t *dataLength) {
    int fd = (int)(intptr_t)connection;
    ssize_t n = write(fd, data, *dataLength);
    if (n < 0)
        return errno == EAGAIN ? errSSLWouldBlock : errSSLClosedAbort;
    *dataLength = (size_t)n;
    return 0;
}

struct server_arg {
    int fd;
    SSL_CTX *ctx;
};

static void *tls_server_thread(void *p) {
    struct server_arg *a = (struct server_arg *)p;
    SSL *ssl = SSL_new(a->ctx);
    if (ssl) {
        SSL_set_fd(ssl, a->fd);
        (void)SSL_accept(ssl);
        SSL_free(ssl);
    }
    close(a->fd);
    return NULL;
}

static SSL_CTX *make_server_ctx(const char *cert, const char *key) {
    SSL_CTX *ctx = SSL_CTX_new(TLS_server_method());
    if (!ctx)
        return NULL;
    if (SSL_CTX_use_certificate_chain_file(ctx, cert) != 1 ||
        SSL_CTX_use_PrivateKey_file(ctx, key, SSL_FILETYPE_PEM) != 1) {
        SSL_CTX_free(ctx);
        return NULL;
    }
    return ctx;
}

static OSStatus run_client(const char *cert, const char *key, bool break_on_auth,
                           bool cert_create_fails, bool trust_eval_ok) {
    int fds[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, fds) != 0)
        return -1;
    g_cert_create_fails = cert_create_fails;
    g_trust_eval_ok = trust_eval_ok;
    SSL_CTX *sctx = make_server_ctx(cert, key);
    if (!sctx) {
        close(fds[0]);
        close(fds[1]);
        return -2;
    }
    struct server_arg arg = {.fd = fds[1], .ctx = sctx};
    pthread_t tid;
    pthread_create(&tid, NULL, tls_server_thread, &arg);

    SSLContextRef c = SSLCreateContext(kCFAllocatorDefault, kSSLClientSide, kSSLStreamType);
    SSLSetIOFuncs(c, fd_read, fd_write);
    SSLSetConnection(c, (SSLConnectionRef)(intptr_t)fds[0]);
    SSLSetPeerDomainName(c, "localhost", 9);
    if (break_on_auth)
        SSLSetSessionOption(c, kSSLSessionOptionBreakOnServerAuth, true);
    OSStatus st = SSLHandshake(c);

    if (c)
        SSLDisposeContext(c);
    close(fds[0]);
    pthread_join(tid, NULL);
    SSL_CTX_free(sctx);
    return st;
}

int main(int argc, char **argv) {
    signal(SIGPIPE, SIG_IGN);
    if (argc < 3)
        return 2;
    const char *cert = argv[1], *key = argv[2];

    OSStatus st = run_client(cert, key, false, true, true);
    check("missing_peer_trust_rejected", st != errSSLWouldBlock && st != 0);
    check("missing_peer_trust_error_code", st == errSSLXCertChainInvalid);

    st = run_client(cert, key, true, true, true);
    check("break_on_server_auth_still_returns", st == errSSLPeerAuthCompleted);

    st = run_client(cert, key, false, false, true);
    check("valid_trust_still_connects", st == 0);

    st = run_client(cert, key, false, false, false);
    check("failed_trust_rejected", st == errSSLXCertChainInvalid);

    printf("sectransport_missing_trust_test fails=%d\n", g_fails);
    return g_fails ? 1 : 0;
}
