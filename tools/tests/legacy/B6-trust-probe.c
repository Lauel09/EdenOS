#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <Security/Security.h>
#include "sec_test_isolate.h"
#include <CoreFoundation/CoreFoundation.h>
#include "B2-sectrust-certs.h"

static int b64val(int c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

static SecCertificateRef *pem_load(const char *path, int *count_out) {
    FILE *f = fopen(path, "rb");
    if (!f) { printf("pem.open=0 path=%s\n", path); return NULL; }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *pem = malloc(sz + 1);
    if (!pem || fread(pem, 1, sz, f) != (size_t)sz) { fclose(f); return NULL; }
    pem[sz] = 0;
    fclose(f);
    SecCertificateRef *arr = NULL;
    int n = 0;
    const char *p = pem;
    while ((p = strstr(p, "-----BEGIN CERTIFICATE-----")) != NULL) {
        p += strlen("-----BEGIN CERTIFICATE-----");
        const char *e = strstr(p, "-----END CERTIFICATE-----");
        if (!e) break;
        size_t cap = 8192, dn = 0;
        uint8_t *der = malloc(cap);
        int acc = 0, nacc = 0;
        for (const char *q = p; q < e && der; q++) {
            int v = b64val((unsigned char)*q);
            if (v < 0) continue;
            acc = (acc << 6) | v;
            nacc += 6;
            if (nacc >= 8) {
                nacc -= 8;
                if (dn >= cap) { cap *= 2; der = realloc(der, cap); if (!der) break; }
                der[dn++] = (uint8_t)(acc >> nacc);
            }
        }
        if (der && dn) {
            CFDataRef d = CFDataCreate(kCFAllocatorDefault, der, dn);
            SecCertificateRef c = SecCertificateCreateWithData(kCFAllocatorDefault, d);
            CFRelease(d);
            if (c) {
                SecCertificateRef *na = realloc(arr, sizeof(SecCertificateRef) * (n + 1));
                if (na) { arr = na; arr[n++] = c; }
                else CFRelease(c);
            }
        }
        free(der);
        p = e + strlen("-----END CERTIFICATE-----");
    }
    free(pem);
    if (count_out) *count_out = n;
    return arr;
}

static void eval_default(const char *label, SecCertificateRef cert) {
    SecPolicyRef pol = SecPolicyCreateBasicX509();
    SecTrustRef trust = NULL;
    OSStatus st = SecTrustCreateWithCertificates(cert, pol, &trust);
    long ok = -1, res = -1, errcode = 0;
    if (st == 0 && trust) {
        CFErrorRef err = NULL;
        ok = SecTrustEvaluateWithError(trust, &err) ? 1 : 0;
        SecTrustResultType rt = (SecTrustResultType)-1;
        SecTrustGetTrustResult(trust, &rt);
        res = (long)rt;
        if (err) { errcode = (long)CFErrorGetCode(err); CFRelease(err); }
    }
    printf("%s ok=%ld result=%ld errcode=%ld\n", label, ok, res, errcode);
    if (trust) CFRelease(trust);
    CFRelease(pol);
}

static void eval_unknown(void) {
    CFDataRef d = CFDataCreate(kCFAllocatorDefault, b2cert_root, b2cert_root_len);
    SecCertificateRef c = SecCertificateCreateWithData(kCFAllocatorDefault, d);
    CFRelease(d);
    if (!c) { printf("unknown ok=-1 result=-1 errcode=-1\n"); return; }
    eval_default("unknown", c);
    CFRelease(c);
}

int main(int argc, char **argv) { sec_test_disable_ui();
    const char *path = "/etc/ssl/cert.pem";
    int want = -1;
    bool unknown = false;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--pem") == 0 && i + 1 < argc) path = argv[++i];
        else if (strcmp(argv[i], "--index") == 0 && i + 1 < argc) want = atoi(argv[++i]);
        else if (strcmp(argv[i], "--unknown") == 0) unknown = true;
        else { printf("usage: %s [--pem PATH] [--index N | --unknown]\n", argv[0]); return 2; }
    }
    int n = 0;
    SecCertificateRef *certs = pem_load(path, &n);
    if (want >= 0) {
        char label[64];
        snprintf(label, sizeof label, "pem[%d]", want);
        if (!certs || want >= n) printf("%s ok=-1 result=-1 errcode=-1\n", label);
        else eval_default(label, certs[want]);
    } else if (unknown) {
        eval_unknown();
    } else {
        static const int idxs[] = { 0, 16, 32, 64, 80, 96, 112 };
        printf("pem.count=%d\n", n);
        for (size_t i = 0; i < sizeof(idxs) / sizeof(idxs[0]); i++) {
            char label[64];
            snprintf(label, sizeof label, "pem[%d]", idxs[i]);
            if (!certs || idxs[i] >= n) { printf("%s ok=-1 result=-1 errcode=-1\n", label); continue; }
            eval_default(label, certs[idxs[i]]);
        }
        eval_unknown();
        printf("done\n");
    }
    for (int i = 0; i < n; i++) CFRelease(certs[i]);
    free(certs);
    return 0;
}
