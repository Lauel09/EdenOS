/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-P8-NET-1-probe.c -- Verification probe for P8-NET-1:
 *   1. Encrypted securityd Keychain (AES-256-GCM + PBKDF2-SHA256 600k, WAL, 0600,
 *      zero plaintext on disk, zero .pw file, restart persistence, FREEDOM unlock,
 *      concurrent multi-process writes).
 *   2. X.509 & SecTrust (OpenSSL 3.5 X509_STORE, SAN + wildcard + IDNA punycode +
 *      IPv6 SAN, expired / wrong-host / untrusted self-signed / bad BasicConstraints
 *      rejection, SecTrustSettingsSetTrustSettings acceptance, /etc/ssl/cert.pem).
 *   3. Asymmetric Crypto & TLS 1.3 (RSA-2048, ECDSA P-256/P-384, Ed25519, X25519,
 *      SecKeyWrapSymmetric/UnwrapSymmetric, SecKeyCopyPersistentRef,
 *      SecKeyGeneratePairAsync on deliveryQueue, SSLContext TLS 1.3 + X25519 +
 *      ChaCha20-Poly1305 + ALPN).
 *   4. Upstream Shared Dylibs (dlopen + dlsym verification for OpenSSL 3.5,
 *      nghttp2, ngtcp2, ngtcp2_crypto_ossl, nghttp3, c-ares).
 */
#include <Security/Security.h>
#include <CoreFoundation/CoreFoundation.h>
#include <dispatch/dispatch.h>

#include <openssl/evp.h>
#include <openssl/x509.h>
#include <openssl/x509v3.h>
#include <openssl/ssl.h>
#include <openssl/err.h>
#include <openssl/bn.h>
#include <openssl/rsa.h>
#include <openssl/ec.h>
#include <openssl/pem.h>

#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern OSStatus SSLSetTrustedRoots(SSLContextRef context, CFArrayRef trustedRoots, Boolean replaceExisting);

static int g_fails = 0;

static void pass(const char *name) {
    printf("PASS: %s\n", name);
    fflush(stdout);
}

static void fail(const char *name, const char *detail) {
    printf("FAIL: %s (%s)\n", name, detail ? detail : "failed");
    fflush(stdout);
    g_fails++;
}

/* =========================================================================
 * Helper: file contains substring (binary safe)
 * ========================================================================= */
static int file_contains_bytes(const char *path, const char *needle) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    if (sz <= 0) { fclose(f); return 0; }
    fseek(f, 0, SEEK_SET);
    unsigned char *buf = malloc((size_t)sz);
    if (!buf) { fclose(f); return 0; }
    size_t n = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    size_t nlen = strlen(needle);
    int found = 0;
    for (size_t i = 0; i + nlen <= n; i++) {
        if (memcmp(buf + i, needle, nlen) == 0) { found = 1; break; }
    }
    free(buf);
    return found;
}

/* =========================================================================
 * Part 1: Keychain Encryption, Persistence, Update/Delete & Concurrency
 * ========================================================================= */
static const char *kSentinel1 = "EDEN_P8_NET_1_SENTINEL_SECRET_9f8e7d6c5b4a";
static const char *kSentinel2 = "EDEN_P8_NET_1_UPDATED_SECRET_1a2b3c4d5e6f";

static int kc_add_generic(const char *svc, const char *acct, const char *secret) {
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFStringRef sSvc = CFStringCreateWithCString(kCFAllocatorDefault, svc, kCFStringEncodingUTF8);
    CFStringRef sAcct = CFStringCreateWithCString(kCFAllocatorDefault, acct, kCFStringEncodingUTF8);
    CFDataRef sData = CFDataCreate(kCFAllocatorDefault, (const UInt8 *)secret, (CFIndex)strlen(secret));
    CFDictionarySetValue(d, kSecClass, kSecClassGenericPassword);
    CFDictionarySetValue(d, kSecAttrService, sSvc);
    CFDictionarySetValue(d, kSecAttrAccount, sAcct);
    CFDictionarySetValue(d, kSecValueData, sData);
    OSStatus st = SecItemAdd(d, NULL);
    CFRelease(sSvc); CFRelease(sAcct); CFRelease(sData); CFRelease(d);
    return (int)st;
}

static int kc_get_generic(const char *svc, const char *acct, char *out, size_t outsz) {
    CFMutableDictionaryRef q = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFStringRef sSvc = CFStringCreateWithCString(kCFAllocatorDefault, svc, kCFStringEncodingUTF8);
    CFStringRef sAcct = CFStringCreateWithCString(kCFAllocatorDefault, acct, kCFStringEncodingUTF8);
    CFDictionarySetValue(q, kSecClass, kSecClassGenericPassword);
    CFDictionarySetValue(q, kSecAttrService, sSvc);
    CFDictionarySetValue(q, kSecAttrAccount, sAcct);
    CFDictionarySetValue(q, kSecReturnData, kCFBooleanTrue);
    CFTypeRef res = NULL;
    OSStatus st = SecItemCopyMatching(q, &res);
    CFRelease(sSvc); CFRelease(sAcct); CFRelease(q);
    if (st != 0 || !res) return (int)(st ? st : -1);
    if (CFGetTypeID(res) == CFDataGetTypeID()) {
        CFIndex len = CFDataGetLength((CFDataRef)res);
        if ((size_t)len >= outsz) len = (CFIndex)(outsz - 1);
        memcpy(out, CFDataGetBytePtr((CFDataRef)res), (size_t)len);
        out[len] = 0;
    } else {
        out[0] = 0;
    }
    CFRelease(res);
    return 0;
}

static int phase_kc_write(void) {
    int st = kc_add_generic("eden.p8.service", "eden.p8.user", kSentinel1);
    if (st != 0) {
        char msg[64]; snprintf(msg, sizeof(msg), "SecItemAdd=%d", st);
        fail("keychain.add_sentinel", msg);
        return 1;
    }
    pass("keychain.add_sentinel");

    const char *home = getenv("HOME");
    char dbpath[512], walpath[512], pwpath[512];
    snprintf(dbpath, sizeof(dbpath), "%s/Library/Keychains/login.keychain-db", home);
    snprintf(walpath, sizeof(walpath), "%s/Library/Keychains/login.keychain-db-wal", home);
    snprintf(pwpath, sizeof(pwpath), "%s/Library/Keychains/login.keychain-db.pw", home);

    struct stat sb;
    if (stat(dbpath, &sb) != 0) {
        fail("keychain.db_exists", "login.keychain-db missing");
    } else {
        pass("keychain.db_exists");
        if ((sb.st_mode & 0777) == 0600) pass("keychain.db_mode_0600");
        else fail("keychain.db_mode_0600", "expected 0600");
    }

    if (stat(pwpath, &sb) == 0) fail("keychain.no_pw_file", ".pw file unexpectedly created");
    else pass("keychain.no_pw_file");

    if (file_contains_bytes(dbpath, kSentinel1) || file_contains_bytes(walpath, kSentinel1)) {
        fail("keychain.no_plaintext_on_disk", "sentinel found in raw db/wal bytes!");
    } else {
        pass("keychain.no_plaintext_on_disk");
    }
    return g_fails ? 1 : 0;
}

static int phase_kc_verify_after_restart(const char *self_exe) {
    char buf[256] = {0};
    int st = kc_get_generic("eden.p8.service", "eden.p8.user", buf, sizeof(buf));
    if (st == 0 && strcmp(buf, kSentinel1) == 0) {
        pass("keychain.persist_after_securityd_restart");
    } else {
        char msg[128]; snprintf(msg, sizeof(msg), "st=%d got='%s'", st, buf);
        fail("keychain.persist_after_securityd_restart", msg);
    }

    /* Update */
    CFMutableDictionaryRef q = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(q, kSecClass, kSecClassGenericPassword);
    CFDictionarySetValue(q, kSecAttrService, CFSTR("eden.p8.service"));
    CFDictionarySetValue(q, kSecAttrAccount, CFSTR("eden.p8.user"));

    CFMutableDictionaryRef upd = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDataRef d2 = CFDataCreate(kCFAllocatorDefault, (const UInt8 *)kSentinel2, (CFIndex)strlen(kSentinel2));
    CFDictionarySetValue(upd, kSecValueData, d2);
    OSStatus ust = SecItemUpdate(q, upd);
    CFRelease(d2); CFRelease(upd);

    memset(buf, 0, sizeof(buf));
    int gst = kc_get_generic("eden.p8.service", "eden.p8.user", buf, sizeof(buf));
    if (ust == 0 && gst == 0 && strcmp(buf, kSentinel2) == 0) {
        pass("keychain.update");
    } else {
        char msg[128]; snprintf(msg, sizeof(msg), "ust=%d gst=%d got='%s'", (int)ust, gst, buf);
        fail("keychain.update", msg);
    }

    /* Check updated sentinel is also encrypted on disk */
    const char *home = getenv("HOME");
    char dbpath[512], walpath[512];
    snprintf(dbpath, sizeof(dbpath), "%s/Library/Keychains/login.keychain-db", home);
    snprintf(walpath, sizeof(walpath), "%s/Library/Keychains/login.keychain-db-wal", home);
    if (file_contains_bytes(dbpath, kSentinel2) || file_contains_bytes(walpath, kSentinel2)) {
        fail("keychain.updated_no_plaintext", "updated sentinel found in raw db/wal!");
    } else {
        pass("keychain.updated_no_plaintext");
    }

    /* Delete */
    OSStatus dst = SecItemDelete(q);
    CFRelease(q);
    int after = kc_get_generic("eden.p8.service", "eden.p8.user", buf, sizeof(buf));
    if (dst == 0 && after != 0) {
        pass("keychain.delete");
    } else {
        char msg[64]; snprintf(msg, sizeof(msg), "dst=%d after=%d", (int)dst, after);
        fail("keychain.delete", msg);
    }

    /* Concurrent multi-process writes: 8 child processes x 5 items = 40 items */
    const int nprocs = 8;
    const int nitems = 5;
    pid_t pids[8];
    for (int i = 0; i < nprocs; i++) {
        pid_t p = fork();
        if (p == 0) {
            char idbuf[16];
            snprintf(idbuf, sizeof(idbuf), "%d", i);
            execl(self_exe, self_exe, "--kc-worker", idbuf, NULL);
            _exit(127);
        }
        pids[i] = p;
    }
    int child_errs = 0;
    for (int i = 0; i < nprocs; i++) {
        int status = 0;
        if (waitpid(pids[i], &status, 0) < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
            child_errs++;
        }
    }
    int missing = 0;
    for (int i = 0; i < nprocs; i++) {
        for (int j = 0; j < nitems; j++) {
            char acct[64], exp[64], got[64];
            snprintf(acct, sizeof(acct), "worker_%d_item_%d", i, j);
            snprintf(exp, sizeof(exp), "CONCURRENT_SECRET_%d_%d_XYZ", i, j);
            memset(got, 0, sizeof(got));
            if (kc_get_generic("eden.p8.concurrent", acct, got, sizeof(got)) != 0 || strcmp(got, exp) != 0) {
                missing++;
            }
        }
    }
    if (child_errs == 0 && missing == 0) {
        pass("keychain.concurrent_multiprocess_writes");
    } else {
        char msg[96]; snprintf(msg, sizeof(msg), "child_errs=%d missing=%d/40", child_errs, missing);
        fail("keychain.concurrent_multiprocess_writes", msg);
    }
    return g_fails ? 1 : 0;
}

static int phase_kc_worker(int wid) {
    for (int j = 0; j < 5; j++) {
        char acct[64], sec[64];
        snprintf(acct, sizeof(acct), "worker_%d_item_%d", wid, j);
        snprintf(sec, sizeof(sec), "CONCURRENT_SECRET_%d_%d_XYZ", wid, j);
        if (kc_add_generic("eden.p8.concurrent", acct, sec) != 0) return 1;
    }
    return 0;
}

/* =========================================================================
 * Helper: X.509 cert generation via OpenSSL 3.5
 * ========================================================================= */
static EVP_PKEY *gen_ec_p256(void) {
    return EVP_EC_gen("prime256v1");
}

static void add_ext(X509 *cert, X509 *issuer, int nid, const char *val) {
    X509V3_CTX ctx;
    X509V3_set_ctx_nodb(&ctx);
    X509V3_set_ctx(&ctx, issuer ? issuer : cert, cert, NULL, NULL, 0);
    X509_EXTENSION *ext = X509V3_EXT_conf_nid(NULL, &ctx, nid, (char *)val);
    if (ext) {
        X509_add_ext(cert, ext, -1);
        X509_EXTENSION_free(ext);
    }
}

static X509 *make_cert(const char *cn, EVP_PKEY *subjKey, X509 *issuerCert, EVP_PKEY *issuerKey,
                       long notBeforeOffset, long notAfterOffset, int isCA, const char *san, long serial) {
    X509 *x = X509_new();
    X509_set_version(x, 2); /* v3 */
    ASN1_INTEGER_set(X509_get_serialNumber(x), serial);
    X509_gmtime_adj(X509_getm_notBefore(x), notBeforeOffset);
    X509_gmtime_adj(X509_getm_notAfter(x), notAfterOffset);
    X509_set_pubkey(x, subjKey);
    X509_NAME *name = X509_get_subject_name(x);
    X509_NAME_add_entry_by_txt(name, "CN", MBSTRING_ASC, (const unsigned char *)cn, -1, -1, 0);
    X509_set_issuer_name(x, issuerCert ? X509_get_subject_name(issuerCert) : name);
    add_ext(x, issuerCert, NID_basic_constraints, isCA ? "critical,CA:TRUE" : "critical,CA:FALSE");
    if (isCA) {
        add_ext(x, issuerCert, NID_key_usage, "critical,keyCertSign,cRLSign");
    } else {
        add_ext(x, issuerCert, NID_key_usage, "critical,digitalSignature,keyEncipherment");
        add_ext(x, issuerCert, NID_ext_key_usage, "serverAuth,clientAuth");
    }
    if (san && san[0]) add_ext(x, issuerCert, NID_subject_alt_name, san);
    X509_sign(x, issuerKey, EVP_sha256());
    return x;
}

static SecCertificateRef x509_to_seccert(X509 *x) {
    unsigned char *der = NULL;
    int len = i2d_X509(x, &der);
    if (len <= 0 || !der) return NULL;
    CFDataRef d = CFDataCreate(kCFAllocatorDefault, der, len);
    OPENSSL_free(der);
    SecCertificateRef sc = SecCertificateCreateWithData(kCFAllocatorDefault, d);
    CFRelease(d);
    return sc;
}

static bool eval_trust(SecCertificateRef leaf, SecCertificateRef inter, SecCertificateRef anchor,
                       const char *hostname, bool anchorsOnly) {
    CFMutableArrayRef certs = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    CFArrayAppendValue(certs, leaf);
    if (inter) CFArrayAppendValue(certs, inter);
    CFStringRef h = hostname ? CFStringCreateWithCString(kCFAllocatorDefault, hostname, kCFStringEncodingUTF8) : NULL;
    SecPolicyRef pol = SecPolicyCreateSSL(true, h);
    if (h) CFRelease(h);
    SecTrustRef trust = NULL;
    OSStatus st = SecTrustCreateWithCertificates(certs, pol, &trust);
    CFRelease(certs);
    CFRelease(pol);
    if (st != 0 || !trust) return false;
    if (anchor) {
        CFArrayRef anc = CFArrayCreate(kCFAllocatorDefault, (const void **)&anchor, 1, &kCFTypeArrayCallBacks);
        SecTrustSetAnchorCertificates(trust, anc);
        SecTrustSetAnchorCertificatesOnly(trust, anchorsOnly);
        CFRelease(anc);
    }
    CFErrorRef err = NULL;
    bool ok = SecTrustEvaluateWithError(trust, &err);
    if (err) CFRelease(err);
    CFRelease(trust);
    return ok;
}

/* =========================================================================
 * Part 2: Trust & Bad-Cert Rejection + SecTrustSettings + CA Bundle
 * ========================================================================= */
static void test_trust_and_certs(const char *sysroot) {
    /* 2a. CA bundle files & symlinks */
    char p1[512], p2[512], p3[512];
    snprintf(p1, sizeof(p1), "%s/etc/ssl/cert.pem", sysroot);
    snprintf(p2, sizeof(p2), "%s/System/Library/OpenSSL/cert.pem", sysroot);
    snprintf(p3, sizeof(p3), "%s/etc/ssl/certs/ca-certificates.crt", sysroot);
    struct stat s1, s2, s3;
    if (stat(p1, &s1) == 0 && s1.st_size > 100000 &&
        stat(p2, &s2) == 0 && stat(p3, &s3) == 0) {
        X509_STORE *store = X509_STORE_new();
        if (store && X509_STORE_load_file(store, p1) == 1) {
            pass("trust.mozilla_ca_bundle_and_symlinks");
        } else {
            fail("trust.mozilla_ca_bundle_and_symlinks", "X509_STORE_load_file failed");
        }
        X509_STORE_free(store);
    } else {
        fail("trust.mozilla_ca_bundle_and_symlinks", "missing cert.pem or symlinks");
    }

    /* 2b. Generate test CA + valid/bad leaves */
    EVP_PKEY *caKey = gen_ec_p256();
    EVP_PKEY *leafKey = gen_ec_p256();
    EVP_PKEY *badCaKey = gen_ec_p256();
    EVP_PKEY *selfKey = gen_ec_p256();

    X509 *caX = make_cert("EdenTestRootCA", caKey, NULL, caKey, -3600, 86400 * 30, 1, NULL, 100);
    X509 *validLeafX = make_cert("api.edenos.test", leafKey, caX, caKey, -3600, 86400 * 7, 0,
                                 "DNS:api.edenos.test,DNS:*.apps.edenos.test,DNS:xn--mnchen-3ya.de,IP:2001:db8::1", 101);
    X509 *expiredLeafX = make_cert("api.edenos.test", leafKey, caX, caKey, -86400 * 10, -3600, 0,
                                   "DNS:api.edenos.test", 102);
    X509 *wrongHostX = make_cert("other.example.net", leafKey, caX, caKey, -3600, 86400 * 7, 0,
                                 "DNS:other.example.net", 103);
    X509 *selfRootX = make_cert("EdenSelfRootCA", selfKey, NULL, selfKey, -3600, 86400 * 7, 1, NULL, 104);
    X509 *selfLeafX = make_cert("self.edenos.test", leafKey, selfRootX, selfKey, -3600, 86400 * 7, 0,
                                "DNS:self.edenos.test", 107);
    /* Non-CA issuer (CA:FALSE) signing a leaf */
    X509 *nonCaInterX = make_cert("NotACA", badCaKey, caX, caKey, -3600, 86400 * 7, 0, NULL, 105);
    X509 *badBcLeafX = make_cert("badbc.edenos.test", leafKey, nonCaInterX, badCaKey, -3600, 86400 * 7, 0,
                                 "DNS:badbc.edenos.test", 106);

    SecCertificateRef caCert = x509_to_seccert(caX);
    SecCertificateRef validLeaf = x509_to_seccert(validLeafX);
    SecCertificateRef expiredLeaf = x509_to_seccert(expiredLeafX);
    SecCertificateRef wrongHost = x509_to_seccert(wrongHostX);
    SecCertificateRef selfRoot = x509_to_seccert(selfRootX);
    SecCertificateRef selfLeaf = x509_to_seccert(selfLeafX);
    SecCertificateRef nonCaInter = x509_to_seccert(nonCaInterX);
    SecCertificateRef badBcLeaf = x509_to_seccert(badBcLeafX);

    if (eval_trust(validLeaf, NULL, caCert, "api.edenos.test", true))
        pass("trust.valid_san_exact");
    else fail("trust.valid_san_exact", "rejected valid exact SAN");

    if (eval_trust(validLeaf, NULL, caCert, "mail.apps.edenos.test", true))
        pass("trust.valid_san_wildcard");
    else fail("trust.valid_san_wildcard", "rejected valid wildcard SAN");

    if (eval_trust(validLeaf, NULL, caCert, "m\xc3\xbcnchen.de", true) &&
        eval_trust(validLeaf, NULL, caCert, "xn--mnchen-3ya.de", true))
        pass("trust.valid_san_idna_punycode");
    else fail("trust.valid_san_idna_punycode", "rejected valid IDNA/punycode SAN");

    if (eval_trust(validLeaf, NULL, caCert, "2001:db8::1", true))
        pass("trust.valid_san_ipv6");
    else fail("trust.valid_san_ipv6", "rejected valid IPv6 SAN");

    if (!eval_trust(expiredLeaf, NULL, caCert, "api.edenos.test", true))
        pass("trust.reject_expired");
    else fail("trust.reject_expired", "accepted expired cert!");

    if (!eval_trust(wrongHost, NULL, caCert, "api.edenos.test", true))
        pass("trust.reject_wrong_hostname");
    else fail("trust.reject_wrong_hostname", "accepted wrong hostname!");

    if (!eval_trust(selfLeaf, selfRoot, NULL, "self.edenos.test", false))
        pass("trust.reject_untrusted_self_signed");
    else fail("trust.reject_untrusted_self_signed", "accepted untrusted self-signed cert!");

    if (!eval_trust(badBcLeaf, nonCaInter, caCert, "badbc.edenos.test", true))
        pass("trust.reject_bad_basic_constraints");
    else fail("trust.reject_bad_basic_constraints", "accepted cert signed by CA:FALSE!");

    /* 2c. Add self-signed root via SecTrustSettingsSetTrustSettings -> must now succeed! */
    OSStatus ts = SecTrustSettingsSetTrustSettings(selfRoot, kSecTrustSettingsDomainUser, NULL);
    if (ts == 0 && eval_trust(selfLeaf, selfRoot, NULL, "self.edenos.test", false)) {
        pass("trust.user_trust_settings_override");
    } else {
        char msg[64]; snprintf(msg, sizeof(msg), "ts=%d", (int)ts);
        fail("trust.user_trust_settings_override", msg);
    }

    CFRelease(caCert); CFRelease(validLeaf); CFRelease(expiredLeaf);
    CFRelease(wrongHost); CFRelease(selfRoot); CFRelease(selfLeaf); CFRelease(nonCaInter); CFRelease(badBcLeaf);
    X509_free(caX); X509_free(validLeafX); X509_free(expiredLeafX);
    X509_free(wrongHostX); X509_free(selfRootX); X509_free(selfLeafX); X509_free(nonCaInterX); X509_free(badBcLeafX);
    EVP_PKEY_free(caKey); EVP_PKEY_free(leafKey); EVP_PKEY_free(badCaKey); EVP_PKEY_free(selfKey);
}

/* =========================================================================
 * Part 3: Asymmetric Crypto (RSA-2048, ECDSA P-256/P-384, Ed25519, X25519,
 *         Wrap/Unwrap, PersistentRef, Async KeyGen) & TLS 1.3 Handshake
 * ========================================================================= */
static SecKeyRef gen_seckey(CFStringRef keyType, int bits) {
    CFMutableDictionaryRef p = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &bits);
    CFDictionarySetValue(p, kSecAttrKeyType, keyType);
    CFDictionarySetValue(p, kSecAttrKeySizeInBits, n);
    CFErrorRef err = NULL;
    SecKeyRef k = SecKeyCreateRandomKey(p, &err);
    if (err) CFRelease(err);
    CFRelease(n); CFRelease(p);
    return k;
}

static void test_sign_verify(const char *label, CFStringRef keyType, int bits, SecKeyAlgorithm alg) {
    SecKeyRef priv = gen_seckey(keyType, bits);
    if (!priv) { fail(label, "SecKeyCreateRandomKey failed"); return; }
    SecKeyRef pub = SecKeyCopyPublicKey(priv);
    if (!pub) { CFRelease(priv); fail(label, "SecKeyCopyPublicKey failed"); return; }
    const char *msg = "EdenOS P8-NET-1 signature test payload";
    CFDataRef data = CFDataCreate(kCFAllocatorDefault, (const UInt8 *)msg, (CFIndex)strlen(msg));
    CFErrorRef err = NULL;
    CFDataRef sig = SecKeyCreateSignature(priv, alg, data, &err);
    if (!sig) {
        if (err) CFRelease(err);
        CFRelease(data); CFRelease(pub); CFRelease(priv);
        fail(label, "SecKeyCreateSignature failed");
        return;
    }
    bool ok = SecKeyVerifySignature(pub, alg, data, sig, &err);
    if (err) { CFRelease(err); err = NULL; }
    /* Tampered data must fail verification */
    const char *bad = "EdenOS P8-NET-1 TAMPERED test payload";
    CFDataRef badData = CFDataCreate(kCFAllocatorDefault, (const UInt8 *)bad, (CFIndex)strlen(bad));
    bool badOk = SecKeyVerifySignature(pub, alg, badData, sig, &err);
    if (err) CFRelease(err);

    CFRelease(badData); CFRelease(sig); CFRelease(data); CFRelease(pub); CFRelease(priv);
    if (ok && !badOk) pass(label);
    else fail(label, ok ? "accepted tampered signature" : "verification failed");
}

/* Socketpair I/O callbacks for SecureTransport */
static OSStatus sock_read(SSLConnectionRef conn, void *data, size_t *dataLength) {
    int fd = (int)(intptr_t)conn;
    size_t want = *dataLength;
    size_t got = 0;
    while (got < want) {
        ssize_t r = read(fd, (uint8_t *)data + got, want - got);
        if (r > 0) {
            got += (size_t)r;
            break; /* return available bytes promptly for TLS records */
        }
        if (r == 0) { *dataLength = got; return got ? 0 : errSSLClosedGraceful; }
        if (errno == EINTR) continue;
        *dataLength = got;
        return errSSLClosedAbort;
    }
    *dataLength = got;
    return 0;
}

static OSStatus sock_write(SSLConnectionRef conn, const void *data, size_t *dataLength) {
    int fd = (int)(intptr_t)conn;
    size_t want = *dataLength;
    size_t sent = 0;
    while (sent < want) {
        ssize_t w = write(fd, (const uint8_t *)data + sent, want - sent);
        if (w > 0) { sent += (size_t)w; continue; }
        if (w < 0 && errno == EINTR) continue;
        *dataLength = sent;
        return errSSLClosedAbort;
    }
    *dataLength = sent;
    return 0;
}

typedef struct {
    int fd;
    X509 *cert;
    EVP_PKEY *key;
    int ok;
} TlsServerArg;

static int test_alpn_cb(SSL *ssl, const unsigned char **out, unsigned char *outlen,
                        const unsigned char *in, unsigned int inlen, void *arg) {
    (void)ssl; (void)arg;
    static const unsigned char h2[] = { 2, 'h', '2' };
    unsigned char *sel = NULL;
    unsigned char slen = 0;
    if (SSL_select_next_proto(&sel, &slen, h2, sizeof(h2), in, inlen) == OPENSSL_NPN_NEGOTIATED) {
        *out = sel;
        *outlen = slen;
        return SSL_TLSEXT_ERR_OK;
    }
    return SSL_TLSEXT_ERR_NOACK;
}

static void *tls13_server_thread(void *arg) {
    TlsServerArg *sa = (TlsServerArg *)arg;
    SSL_CTX *ctx = SSL_CTX_new(TLS_server_method());
    SSL_CTX_set_min_proto_version(ctx, TLS1_3_VERSION);
    SSL_CTX_set_max_proto_version(ctx, TLS1_3_VERSION);
    SSL_CTX_set1_groups_list(ctx, "X25519");
    SSL_CTX_set_ciphersuites(ctx, "TLS_CHACHA20_POLY1305_SHA256");
    SSL_CTX_set_alpn_select_cb(ctx, test_alpn_cb, NULL);
    SSL_CTX_use_certificate(ctx, sa->cert);
    SSL_CTX_use_PrivateKey(ctx, sa->key);

    SSL *ssl = SSL_new(ctx);
    SSL_set_fd(ssl, sa->fd);
    if (SSL_accept(ssl) == 1) {
        char buf[64] = {0};
        int n = SSL_read(ssl, buf, sizeof(buf) - 1);
        if (n > 0 && strcmp(buf, "PING_TLS13") == 0) {
            SSL_write(ssl, "PONG_TLS13", 10);
            sa->ok = 1;
        }
        SSL_shutdown(ssl);
    }
    SSL_free(ssl);
    SSL_CTX_free(ctx);
    close(sa->fd);
    return NULL;
}

static void test_crypto_and_tls(void) {
    test_sign_verify("crypto.rsa2048_sign_verify", kSecAttrKeyTypeRSA, 2048,
                     kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256);
    test_sign_verify("crypto.ecdsa_p256_sign_verify", kSecAttrKeyTypeECSECPrimeRandom, 256,
                     kSecKeyAlgorithmECDSASignatureMessageX962SHA256);
    test_sign_verify("crypto.ecdsa_p384_sign_verify", kSecAttrKeyTypeECSECPrimeRandom, 384,
                     kSecKeyAlgorithmECDSASignatureMessageX962SHA384);
    test_sign_verify("crypto.ed25519_sign_verify", kSecAttrKeyTypeEd25519, 256,
                     kSecKeyAlgorithmEdDSASignatureMessage);

    /* X25519 key agreement */
    SecKeyRef xa = gen_seckey(kSecAttrKeyTypeX25519, 256);
    SecKeyRef xb = gen_seckey(kSecAttrKeyTypeX25519, 256);
    if (xa && xb) {
        SecKeyRef pubA = SecKeyCopyPublicKey(xa);
        SecKeyRef pubB = SecKeyCopyPublicKey(xb);
        CFDataRef secA = SecKeyCopyKeyExchangeResult(xa, kSecKeyAlgorithmECDHKeyExchangeStandard, pubB, NULL, NULL);
        CFDataRef secB = SecKeyCopyKeyExchangeResult(xb, kSecKeyAlgorithmECDHKeyExchangeStandard, pubA, NULL, NULL);
        if (secA && secB && CFDataGetLength(secA) == 32 &&
            CFDataGetLength(secB) == 32 &&
            memcmp(CFDataGetBytePtr(secA), CFDataGetBytePtr(secB), 32) == 0) {
            pass("crypto.x25519_key_agreement");
        } else {
            fail("crypto.x25519_key_agreement", "shared secret mismatch");
        }
        if (secA) CFRelease(secA);
        if (secB) CFRelease(secB);
        if (pubA) CFRelease(pubA);
        if (pubB) CFRelease(pubB);
    } else {
        fail("crypto.x25519_key_agreement", "keygen failed");
    }
    if (xa) CFRelease(xa);
    if (xb) CFRelease(xb);

    /* SecKeyWrapSymmetric / SecKeyUnwrapSymmetric + SecKeyCopyPersistentRef */
    {
        SecKeyRef ecKey = gen_seckey(kSecAttrKeyTypeECSECPrimeRandom, 256);
        CFDataRef pref = NULL;
        OSStatus pst = ecKey ? SecKeyCopyPersistentRef(ecKey, &pref) : -1;
        if (pst == 0 && pref && CFDataGetLength(pref) > 0) pass("crypto.seckey_persistent_ref");
        else fail("crypto.seckey_persistent_ref", "empty persistent ref");
        if (pref) CFRelease(pref);
        if (ecKey) CFRelease(ecKey);

        CFMutableDictionaryRef sp = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        int sbits = 256;
        CFNumberRef sn = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &sbits);
        CFDictionarySetValue(sp, kSecAttrKeyType, kSecAttrKeyTypeAES);
        CFDictionarySetValue(sp, kSecAttrKeySizeInBits, sn);
        CFErrorRef err = NULL;
        SecKeyRef kek = SecKeyGenerateSymmetric(sp, &err);
        SecKeyRef dek = SecKeyGenerateSymmetric(sp, &err);
        CFRelease(sn); CFRelease(sp);
        if (kek && dek) {
            CFDataRef wrapped = SecKeyWrapSymmetric(dek, kek, NULL, &err);
            SecKeyRef unwrapped = wrapped ? SecKeyUnwrapSymmetric(&wrapped, kek, NULL, &err) : NULL;
            if (wrapped && CFDataGetLength(wrapped) > 0 && unwrapped && CFEqual(dek, unwrapped)) {
                pass("crypto.seckey_wrap_unwrap_symmetric");
            } else {
                fail("crypto.seckey_wrap_unwrap_symmetric", "wrap/unwrap round-trip failed");
            }
            if (wrapped) CFRelease(wrapped);
            if (unwrapped) CFRelease(unwrapped);
        } else {
            fail("crypto.seckey_wrap_unwrap_symmetric", "SecKeyGenerateSymmetric failed");
        }
        if (kek) CFRelease(kek);
        if (dek) CFRelease(dek);
        if (err) CFRelease(err);
    }

    /* SecKeyGeneratePairAsync on deliveryQueue */
    {
        dispatch_queue_t dq = dispatch_queue_create("eden.p8.keygen.delivery", DISPATCH_QUEUE_SERIAL);
        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        __block int async_ok = 0;
        CFMutableDictionaryRef p = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        int bits = 256;
        CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &bits);
        CFDictionarySetValue(p, kSecAttrKeyType, kSecAttrKeyTypeECSECPrimeRandom);
        CFDictionarySetValue(p, kSecAttrKeySizeInBits, n);
        SecKeyGeneratePairAsync(p, dq, ^(SecKeyRef pub, SecKeyRef priv, CFErrorRef err) {
            if (!err && pub && priv) async_ok = 1;
            dispatch_semaphore_signal(sem);
        });
        long waited = dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 10LL * NSEC_PER_SEC));
        if (waited == 0 && async_ok) pass("crypto.seckey_generate_pair_async");
        else fail("crypto.seckey_generate_pair_async", waited ? "timed out" : "callback failed");
        CFRelease(n); CFRelease(p);
        dispatch_release(sem);
        dispatch_release(dq);
    }

    /* SSLContext TLS 1.3 + X25519 + ChaCha20-Poly1305 + ALPN ("h2") */
    {
        EVP_PKEY *caKey = gen_ec_p256();
        EVP_PKEY *srvKey = gen_ec_p256();
        X509 *caX = make_cert("EdenTLSRoot", caKey, NULL, caKey, -3600, 86400, 1, NULL, 200);
        X509 *srvX = make_cert("tls13.edenos.test", srvKey, caX, caKey, -3600, 86400, 0,
                               "DNS:tls13.edenos.test", 201);
        SecCertificateRef caCert = x509_to_seccert(caX);

        int fds[2];
        if (socketpair(AF_UNIX, SOCK_STREAM, 0, fds) == 0) {
            TlsServerArg sa = { .fd = fds[1], .cert = srvX, .key = srvKey, .ok = 0 };
            pthread_t th;
            pthread_create(&th, NULL, tls13_server_thread, &sa);

            SSLContextRef ctx = SSLCreateContext(kCFAllocatorDefault, kSSLClientSide, kSSLStreamType);
            SSLSetIOFuncs(ctx, sock_read, sock_write);
            SSLSetConnection(ctx, (SSLConnectionRef)(intptr_t)fds[0]);
            SSLSetProtocolVersionMin(ctx, kTLSProtocol13);
            SSLSetProtocolVersionMax(ctx, kTLSProtocol13);
            SSLCipherSuite csuite = 0x1303; /* TLS_CHACHA20_POLY1305_SHA256 */
            SSLSetEnabledCiphers(ctx, &csuite, 1);
            SSLSetPeerDomainName(ctx, "tls13.edenos.test", strlen("tls13.edenos.test"));
            CFStringRef alpnStr = CFSTR("h2");
            CFArrayRef alpnArr = CFArrayCreate(kCFAllocatorDefault, (const void **)&alpnStr, 1, &kCFTypeArrayCallBacks);
            SSLSetALPNProtocols(ctx, alpnArr);
            CFRelease(alpnArr);
            CFArrayRef roots = CFArrayCreate(kCFAllocatorDefault, (const void **)&caCert, 1, &kCFTypeArrayCallBacks);
            SSLSetTrustedRoots(ctx, roots, true);
            CFRelease(roots);

            OSStatus hs = SSLHandshake(ctx);
            SSLProtocol negVer = kSSLProtocolUnknown;
            SSLCipherSuite negCip = 0;
            CFArrayRef negAlpn = NULL;
            char alpnGot[32] = {0};
            char reply[32] = {0};
            size_t processed = 0;

            if (hs == 0) {
                SSLGetNegotiatedProtocolVersion(ctx, &negVer);
                SSLGetNegotiatedCipher(ctx, &negCip);
                if (SSLCopyALPNProtocols(ctx, &negAlpn) == 0 && negAlpn && CFArrayGetCount(negAlpn) > 0) {
                    CFStringGetCString((CFStringRef)CFArrayGetValueAtIndex(negAlpn, 0),
                                       alpnGot, sizeof(alpnGot), kCFStringEncodingUTF8);
                }
                SSLWrite(ctx, "PING_TLS13", 10, &processed);
                SSLRead(ctx, reply, sizeof(reply) - 1, &processed);
                SSLClose(ctx);
            }
            if (negAlpn) CFRelease(negAlpn);
            CFRelease(ctx);
            close(fds[0]);
            pthread_join(th, NULL);

            if (hs == 0 && negVer == kTLSProtocol13 && negCip == 0x1303 &&
                strcmp(alpnGot, "h2") == 0 && strcmp(reply, "PONG_TLS13") == 0 && sa.ok) {
                pass("tls.tls13_x25519_chacha20_alpn_handshake");
            } else {
                char msg[160];
                snprintf(msg, sizeof(msg), "hs=%d ver=%d cip=0x%04x alpn='%s' reply='%s' srv=%d",
                         (int)hs, (int)negVer, (unsigned)negCip, alpnGot, reply, sa.ok);
                fail("tls.tls13_x25519_chacha20_alpn_handshake", msg);
            }
        } else {
            fail("tls.tls13_x25519_chacha20_alpn_handshake", "socketpair failed");
        }

        CFRelease(caCert);
        X509_free(caX); X509_free(srvX);
        EVP_PKEY_free(caKey); EVP_PKEY_free(srvKey);
    }
}

/* =========================================================================
 * Part 4: Upstream Shared Dylibs dlopen + symbol verification
 * ========================================================================= */
static void test_upstream_dylibs(const char *sysroot) {
    struct { const char *lib; const char *sym; const char *name; } libs[] = {
        { "libcrypto.3.dylib", "OpenSSL_version", "dylib.libcrypto_3" },
        { "libssl.3.dylib", "TLS_client_method", "dylib.libssl_3" },
        { "libnghttp2.14.dylib", "nghttp2_version", "dylib.libnghttp2" },
        { "libngtcp2.16.dylib", "ngtcp2_version", "dylib.libngtcp2" },
        { "libngtcp2_crypto_ossl.0.dylib", "ngtcp2_crypto_ossl_init", "dylib.libngtcp2_crypto_ossl" },
        { "libnghttp3.9.dylib", "nghttp3_version", "dylib.libnghttp3" },
        { "libcares.2.dylib", "ares_version", "dylib.libcares" },
    };
    for (size_t i = 0; i < sizeof(libs) / sizeof(libs[0]); i++) {
        char path[512];
        snprintf(path, sizeof(path), "%s/usr/lib/%s", sysroot, libs[i].lib);
        void *h = dlopen(path, RTLD_NOW | RTLD_LOCAL);
        if (!h) {
            fail(libs[i].name, dlerror());
            continue;
        }
        void *s = dlsym(h, libs[i].sym);
        if (!s) fail(libs[i].name, "missing expected symbol");
        else pass(libs[i].name);
        dlclose(h);
    }
}

int main(int argc, char **argv) {
    if (argc >= 3 && strcmp(argv[1], "--kc-worker") == 0) {
        return phase_kc_worker(atoi(argv[2]));
    }
    if (argc >= 2 && strcmp(argv[1], "--kc-write") == 0) {
        return phase_kc_write();
    }
    if (argc >= 2 && strcmp(argv[1], "--kc-verify") == 0) {
        return phase_kc_verify_after_restart(argv[0]);
    }
    if (argc >= 3 && strcmp(argv[1], "--crypto-trust-dylibs") == 0) {
        test_trust_and_certs(argv[2]);
        test_crypto_and_tls();
        test_upstream_dylibs(argv[2]);
        return g_fails ? 1 : 0;
    }
    fprintf(stderr, "Usage: %s [--kc-write | --kc-verify | --kc-worker N | --crypto-trust-dylibs <sysroot>]\n", argv[0]);
    return 2;
}
