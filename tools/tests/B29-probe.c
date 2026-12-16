/* SPDX-License-Identifier: MPL-2.0 */
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#include "sec_test_isolate.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "B29-keys.h"

unsigned char *CC_SHA1(const void *, uint32_t, unsigned char *);
unsigned char *CC_SHA256(const void *, uint32_t, unsigned char *);
unsigned char *CC_SHA384(const void *, uint32_t, unsigned char *);
unsigned char *CC_SHA512(const void *, uint32_t, unsigned char *);

static unsigned char sha256buf[32];
static CFDataRef CData(const void *p, CFIndex n) { return CFDataCreate(NULL, p, n); }
static long errcode(CFErrorRef e) { return e ? (long)CFErrorGetCode(e) : 0; }
static void relerr(CFErrorRef *e) { if (*e) { CFRelease(*e); *e = NULL; } }
static SecKeyRef imp(const unsigned char *d, unsigned int n, CFStringRef t, CFStringRef c, CFErrorRef *err) {
    const void *ks[2] = {kSecAttrKeyType, kSecAttrKeyClass};
    const void *vs[2] = {t, c};
    CFDictionaryRef a = CFDictionaryCreate(NULL, ks, vs, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDataRef dd = CData(d, n);
    SecKeyRef k = SecKeyCreateWithData(dd, a, err);
    CFRelease(dd); CFRelease(a);
    return k;
}
static void hexline(const char *label, CFDataRef d) {
    printf("%s=", label);
    if (d) { const unsigned char *p = CFDataGetBytePtr(d); for (CFIndex i = 0; i < CFDataGetLength(d); i++) printf("%02x", p[i]); }
    else printf("(null)");
    printf("\n");
}
static CFDataRef g_msg, g_dig256, g_dig384, g_dig512;
static void sigline(const char *label, SecKeyRef priv, SecKeyRef pub, SecKeyAlgorithm alg, CFDataRef data) {
    CFErrorRef err = NULL;
    CFDataRef sig = priv ? SecKeyCreateSignature(priv, alg, data, &err) : NULL;
    long se = errcode(err); relerr(&err);
    int vok = -1; long ve = 0;
    if (sig && pub) { vok = SecKeyVerifySignature(pub, alg, data, sig, &err) ? 1 : 0; ve = errcode(err); relerr(&err); }
    long sl = sig ? (long)CFDataGetLength(sig) : -1L;
    if (sl >= 0 && sl < 200) sl = -2; /* ECDSA DER length varies run to run */
    printf("%s sign=%d len=%ld serr=%ld verify=%d verr=%ld\n", label, sig != NULL, sl, se, vok, ve);
    if (sig) CFRelease(sig);
}
static void encline(const char *label, SecKeyRef pub, SecKeyRef priv, SecKeyAlgorithm alg, CFDataRef pt) {
    CFErrorRef err = NULL;
    CFDataRef ct = pub ? SecKeyCreateEncryptedData(pub, alg, pt, &err) : NULL;
    long ee = errcode(err); relerr(&err);
    int dok = -1, eq = -1; long de = 0;
    if (ct && priv) {
        CFDataRef d = SecKeyCreateDecryptedData(priv, alg, ct, &err);
        de = errcode(err); relerr(&err);
        dok = d != NULL;
        eq = (d && CFDataGetLength(d) == CFDataGetLength(pt) && memcmp(CFDataGetBytePtr(d), CFDataGetBytePtr(pt), (size_t)CFDataGetLength(pt)) == 0) ? 1 : 0;
        if (d) CFRelease(d);
    }
    printf("%s enc=%d len=%ld eerr=%ld dec=%d eq=%d derr=%ld\n", label, ct != NULL, ct ? (long)CFDataGetLength(ct) : -1L, ee, dok, eq, de);
    if (ct) CFRelease(ct);
}
static void decline(const char *label, SecKeyRef priv, SecKeyAlgorithm alg, const unsigned char *ctb, unsigned int n, const char *expect) {
    CFErrorRef err = NULL;
    CFDataRef ct = CData(ctb, n);
    CFDataRef d = priv ? SecKeyCreateDecryptedData(priv, alg, ct, &err) : NULL;
    long de = errcode(err); relerr(&err);
    int eq = (d && expect && (long)strlen(expect) == (long)CFDataGetLength(d) && memcmp(CFDataGetBytePtr(d), expect, strlen(expect)) == 0) ? 1 : 0;
    printf("%s ok=%d len=%ld eq=%d err=%ld\n", label, d != NULL, d ? (long)CFDataGetLength(d) : -1L, eq, de);
    if (d) CFRelease(d);
    CFRelease(ct);
}

static SecKeyRef rsaPriv, rsaPub, rsaPubRaw, ec256Priv, ec256Pub, ecBPriv, ecBPub, ec384Priv, ec384Pub, ec521Priv, ec521Pub;

static void load_keys(void) {
    CFErrorRef err = NULL;
    rsaPriv = imp(b29rsa_priv, b29rsa_priv_len, kSecAttrKeyTypeRSA, kSecAttrKeyClassPrivate, &err);
    rsaPub = imp(b29rsa_pub, b29rsa_pub_len, kSecAttrKeyTypeRSA, kSecAttrKeyClassPublic, &err);
    rsaPubRaw = imp(b29rsa_pubraw, b29rsa_pubraw_len, kSecAttrKeyTypeRSA, kSecAttrKeyClassPublic, &err);
    ec256Priv = imp(b29ec256_priv, b29ec256_priv_len, kSecAttrKeyTypeEC, kSecAttrKeyClassPrivate, &err);
    ec256Pub = imp(b29ec256_pub, b29ec256_pub_len, kSecAttrKeyTypeEC, kSecAttrKeyClassPublic, &err);
    ecBPriv = imp(b29ecb_priv, b29ecb_priv_len, kSecAttrKeyTypeEC, kSecAttrKeyClassPrivate, &err);
    ecBPub = imp(b29ecb_pub, b29ecb_pub_len, kSecAttrKeyTypeEC, kSecAttrKeyClassPublic, &err);
    ec384Priv = imp(b29ec384_priv, b29ec384_priv_len, kSecAttrKeyTypeEC, kSecAttrKeyClassPrivate, &err);
    ec384Pub = imp(b29ec384_pub, b29ec384_pub_len, kSecAttrKeyTypeEC, kSecAttrKeyClassPublic, &err);
    ec521Priv = imp(b29ec521_priv, b29ec521_priv_len, kSecAttrKeyTypeEC, kSecAttrKeyClassPrivate, &err);
    ec521Pub = imp(b29ec521_pub, b29ec521_pub_len, kSecAttrKeyTypeEC, kSecAttrKeyClassPublic, &err);
    relerr(&err);
}

static void section_algstr(void) {
    struct { const char *n; CFStringRef v; } t[] = {
        {"RSASignatureRaw", kSecKeyAlgorithmRSASignatureRaw},
        {"RSASignatureDigestPKCS1v15Raw", kSecKeyAlgorithmRSASignatureDigestPKCS1v15Raw},
        {"RSASignatureDigestPSSSHA256", kSecKeyAlgorithmRSASignatureDigestPSSSHA256},
        {"RSASignatureMessagePSSSHA224", kSecKeyAlgorithmRSASignatureMessagePSSSHA224},
        {"RSASignatureMessagePKCS1v15SHA256", kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256},
        {"ECDSASignatureDigestX962", kSecKeyAlgorithmECDSASignatureDigestX962},
        {"ECDSASignatureDigestRFC4754", kSecKeyAlgorithmECDSASignatureDigestRFC4754},
        {"ECDSASignatureRFC4754", kSecKeyAlgorithmECDSASignatureRFC4754},
        {"ECDSASignatureMessageRFC4754SHA256", kSecKeyAlgorithmECDSASignatureMessageRFC4754SHA256},
        {"RSAEncryptionRaw", kSecKeyAlgorithmRSAEncryptionRaw},
        {"RSAEncryptionOAEPSHA256AESGCM", kSecKeyAlgorithmRSAEncryptionOAEPSHA256AESGCM},
        {"ECIESVar256", kSecKeyAlgorithmECIESEncryptionStandardVariableIVX963SHA256AESGCM},
        {"ECIESLeg256", kSecKeyAlgorithmECIESEncryptionStandardX963SHA256AESGCM},
        {"ECIESVar512", kSecKeyAlgorithmECIESEncryptionStandardVariableIVX963SHA512AESGCM},
        {"ECDHStd", kSecKeyAlgorithmECDHKeyExchangeStandard},
        {"ECDHStd256", kSecKeyAlgorithmECDHKeyExchangeStandardX963SHA256},
        {"ECDHCof", kSecKeyAlgorithmECDHKeyExchangeCofactor},
        {"ECDHCof512", kSecKeyAlgorithmECDHKeyExchangeCofactorX963SHA512},
        {"kxParamSize", (CFStringRef)kSecKeyKeyExchangeParameterRequestedSize},
        {"kxParamSharedInfo", (CFStringRef)kSecKeyKeyExchangeParameterSharedInfo},
    };
    for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++) {
        char b[256] = {0};
        if (t[i].v) CFStringGetCString(t[i].v, b, sizeof b, kCFStringEncodingUTF8);
        printf("algstr.%s=%s\n", t[i].n, b);
    }
}

static void section_import(void) {
    printf("imp.rsa=%d%d%d rsa256=%d%d%d%d\n", rsaPriv != NULL, rsaPub != NULL, rsaPubRaw != NULL,
           ec384Priv != NULL, ec384Pub != NULL, ec521Priv != NULL, ec521Pub != NULL);
    printf("block.rsa=%zu ec256=%zu ec384=%zu ec521=%zu\n",
           rsaPriv ? SecKeyGetBlockSize(rsaPriv) : 0, ec256Priv ? SecKeyGetBlockSize(ec256Priv) : 0,
           ec384Priv ? SecKeyGetBlockSize(ec384Priv) : 0, ec521Priv ? SecKeyGetBlockSize(ec521Priv) : 0);
    CFErrorRef err = NULL;
    CFDataRef e1 = rsaPriv ? SecKeyCopyExternalRepresentation(rsaPriv, &err) : NULL;
    CFDataRef e2 = rsaPub ? SecKeyCopyExternalRepresentation(rsaPub, &err) : NULL;
    CFDataRef e3 = ec256Priv ? SecKeyCopyExternalRepresentation(ec256Priv, &err) : NULL;
    CFDataRef e4 = ec256Pub ? SecKeyCopyExternalRepresentation(ec256Pub, &err) : NULL;
    printf("extlen.rsaPriv=%ld rsaPubSpkiImport=%ld ecPriv=%ld ecPub=%ld err=%ld\n",
           e1 ? (long)CFDataGetLength(e1) : -1L, e2 ? (long)CFDataGetLength(e2) : -1L,
           e3 ? (long)CFDataGetLength(e3) : -1L, e4 ? (long)CFDataGetLength(e4) : -1L, errcode(err));
    relerr(&err);
    if (e1) CFRelease(e1); if (e2) CFRelease(e2); if (e3) CFRelease(e3); if (e4) CFRelease(e4);
    CFDataRef junk = CData("junkjunk", 8);
    const void *jks[2] = {kSecAttrKeyType, kSecAttrKeyClass};
    const void *jvs[2] = {kSecAttrKeyTypeRSA, kSecAttrKeyClassPrivate};
    CFDictionaryRef ja = CFDictionaryCreate(NULL, jks, jvs, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    err = NULL;
    SecKeyRef bad = SecKeyCreateWithData(junk, ja, &err);
    CFRelease(ja);
    printf("imp.junk=%d err=%ld\n", bad != NULL, errcode(err));
    relerr(&err); if (bad) CFRelease(bad); CFRelease(junk);
    err = NULL;
    SecKeyRef pk = rsaPriv ? SecKeyCopyPublicKey(rsaPriv) : NULL;
    printf("copypub.rsa=%d block=%zu\n", pk != NULL, pk ? SecKeyGetBlockSize(pk) : 0);
    if (pk) CFRelease(pk);
}

static void section_sig(void) {
    sigline("sig.pkcs1msg.sha1", rsaPriv, rsaPub, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA1, g_msg);
    sigline("sig.pkcs1msg.sha224", rsaPriv, rsaPub, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA224, g_msg);
    sigline("sig.pkcs1msg.sha256", rsaPriv, rsaPub, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256, g_msg);
    sigline("sig.pkcs1msg.sha384", rsaPriv, rsaPub, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA384, g_msg);
    sigline("sig.pkcs1msg.sha512", rsaPriv, rsaPub, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA512, g_msg);
    sigline("sig.pkcs1dig.sha256", rsaPriv, rsaPub, kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA256, g_dig256);
    sigline("sig.pkcs1dig.wronglen", rsaPriv, rsaPub, kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA256, g_msg);
    sigline("sig.pssmsg.sha256", rsaPriv, rsaPub, kSecKeyAlgorithmRSASignatureMessagePSSSHA256, g_msg);
    sigline("sig.pssmsg.sha384", rsaPriv, rsaPub, kSecKeyAlgorithmRSASignatureMessagePSSSHA384, g_msg);
    sigline("sig.pssdig.sha256", rsaPriv, rsaPub, kSecKeyAlgorithmRSASignatureDigestPSSSHA256, g_dig256);
    sigline("sig.pssdig384.short", rsaPriv, rsaPub, kSecKeyAlgorithmRSASignatureDigestPSSSHA384, g_dig256);
    sigline("sig.pssdig256.long64", rsaPriv, rsaPub, kSecKeyAlgorithmRSASignatureDigestPSSSHA256, g_dig512);
    /* deterministic PKCS1 signature pin */
    { CFErrorRef err = NULL; CFDataRef s = rsaPriv ? SecKeyCreateSignature(rsaPriv, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256, g_msg, &err) : NULL;
      unsigned char h[32]; if (s) CC_SHA256(CFDataGetBytePtr(s), (uint32_t)CFDataGetLength(s), h);
      char hex[65] = {0}; if (s) for (int i = 0; i < 32; i++) sprintf(hex + i * 2, "%02x", h[i]);
      printf("sig.pkcs1.sha256.sigsha256=%s\n", s ? hex : "(null)");
      if (s) CFRelease(s); relerr(&err); }
    /* raw */
    sigline("sig.raw.short", rsaPriv, rsaPub, kSecKeyAlgorithmRSASignatureRaw, g_msg);
    { unsigned char blk[256]; memset(blk, 0, 256); memcpy(blk + 256 - 19, "B29 message to sign", 19);
      CFDataRef blkD = CData(blk, 256);
      sigline("sig.raw.block", rsaPriv, rsaPub, kSecKeyAlgorithmRSASignatureRaw, blkD);
      CFErrorRef err = NULL; CFDataRef s1 = rsaPriv ? SecKeyCreateSignature(rsaPriv, kSecKeyAlgorithmRSASignatureRaw, g_msg, &err) : NULL; relerr(&err);
      err = NULL; CFDataRef s2 = rsaPriv ? SecKeyCreateSignature(rsaPriv, kSecKeyAlgorithmRSASignatureRaw, blkD, &err) : NULL; relerr(&err);
      int eq = (s1 && s2 && CFDataGetLength(s1) == CFDataGetLength(s2) && memcmp(CFDataGetBytePtr(s1), CFDataGetBytePtr(s2), (size_t)CFDataGetLength(s1)) == 0) ? 1 : 0;
      printf("sig.raw.shortEqBlock=%d\n", eq);
      if (s1) CFRelease(s1); if (s2) CFRelease(s2); CFRelease(blkD);
      unsigned char h[32]; if (s1) {}
      CFDataRef s3 = NULL;
      err = NULL; s3 = rsaPriv ? SecKeyCreateSignature(rsaPriv, kSecKeyAlgorithmRSASignatureRaw, g_msg, &err) : NULL; relerr(&err);
      if (s3) { CC_SHA256(CFDataGetBytePtr(s3), (uint32_t)CFDataGetLength(s3), h); char hex[65] = {0}; for (int i = 0; i < 32; i++) sprintf(hex + i * 2, "%02x", h[i]); printf("sig.raw.sigsha256=%s\n", hex); CFRelease(s3); }
    }
    /* digest raw (full DigestInfo) */
    { static const unsigned char pfx[19] = {0x30,0x31,0x30,0x0d,0x06,0x09,0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x01,0x05,0x00,0x04,0x20};
      unsigned char di[51]; memcpy(di, pfx, 19); memcpy(di + 19, sha256buf, 32);
      CFDataRef diD = CData(di, 51);
      sigline("sig.digraw.digestinfo", rsaPriv, rsaPub, kSecKeyAlgorithmRSASignatureDigestPKCS1v15Raw, diD);
      sigline("sig.digraw.plaindigest", rsaPriv, rsaPub, kSecKeyAlgorithmRSASignatureDigestPKCS1v15Raw, g_dig256);
      CFErrorRef err = NULL; CFDataRef s = rsaPriv ? SecKeyCreateSignature(rsaPriv, kSecKeyAlgorithmRSASignatureDigestPKCS1v15Raw, diD, &err) : NULL; relerr(&err);
      err = NULL; int cross = s ? (SecKeyVerifySignature(rsaPub, kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA256, g_dig256, s, &err) ? 1 : 0) : -1; relerr(&err);
      printf("sig.digraw.crossDigest256=%d\n", cross);
      if (s) CFRelease(s); CFRelease(diD); }
    /* errors */
    sigline("sig.withpub", rsaPub, rsaPub, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256, g_msg);
    sigline("sig.badalg", rsaPriv, rsaPub, CFSTR("bogus-alg"), g_msg);
    { CFErrorRef err = NULL; CFDataRef s = rsaPriv ? SecKeyCreateSignature(rsaPriv, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256, g_msg, &err) : NULL; relerr(&err);
      if (s) { unsigned char *t = malloc((size_t)CFDataGetLength(s)); memcpy(t, CFDataGetBytePtr(s), (size_t)CFDataGetLength(s)); t[10] ^= 1;
        CFDataRef bad = CData(t, CFDataGetLength(s)); free(t);
        err = NULL; int ok = SecKeyVerifySignature(rsaPub, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256, g_msg, bad, &err) ? 1 : 0;
        printf("sig.verifytampered ok=%d err=%ld\n", ok, errcode(err)); relerr(&err); CFRelease(bad); CFRelease(s); } }
}

static void section_ecdsa(void) {
    sigline("ec.msgx962.sha256", ec256Priv, ec256Pub, kSecKeyAlgorithmECDSASignatureMessageX962SHA256, g_msg);
    sigline("ec.msgx962.sha384", ec256Priv, ec256Pub, kSecKeyAlgorithmECDSASignatureMessageX962SHA384, g_msg);
    sigline("ec.msgx962.sha512", ec256Priv, ec256Pub, kSecKeyAlgorithmECDSASignatureMessageX962SHA512, g_msg);
    sigline("ec.digx962.sha256", ec256Priv, ec256Pub, kSecKeyAlgorithmECDSASignatureDigestX962SHA256, g_dig256);
    sigline("ec.digx962.nohash32", ec256Priv, ec256Pub, kSecKeyAlgorithmECDSASignatureDigestX962, g_dig256);
    sigline("ec.digx962.nohash64", ec256Priv, ec256Pub, kSecKeyAlgorithmECDSASignatureDigestX962, g_dig512);
    sigline("ec.digx962.wronglen", ec256Priv, ec256Pub, kSecKeyAlgorithmECDSASignatureDigestX962SHA256, g_msg);
    sigline("ec.rfc4754msg.sha256", ec256Priv, ec256Pub, kSecKeyAlgorithmECDSASignatureMessageRFC4754SHA256, g_msg);
    sigline("ec.rfc4754dig.sha256", ec256Priv, ec256Pub, kSecKeyAlgorithmECDSASignatureDigestRFC4754SHA256, g_dig256);
    sigline("ec.rfc4754dig.nohash", ec256Priv, ec256Pub, kSecKeyAlgorithmECDSASignatureDigestRFC4754, g_dig256);
    /* host-generated signature vectors over g_msg */
    { CFDataRef s1 = CData(b29host_x962sig, b29host_x962sig_len);
      CFDataRef s2 = CData(b29host_rfc4754sig, b29host_rfc4754sig_len);
      CFErrorRef err = NULL;
      int v1 = ec256Pub ? (SecKeyVerifySignature(ec256Pub, kSecKeyAlgorithmECDSASignatureMessageX962SHA256, g_msg, s1, &err) ? 1 : 0) : -1;
      printf("ec.hostx962sig.verify=%d err=%ld\n", v1, errcode(err)); relerr(&err);
      int v2 = ec256Pub ? (SecKeyVerifySignature(ec256Pub, kSecKeyAlgorithmECDSASignatureMessageRFC4754SHA256, g_msg, s2, &err) ? 1 : 0) : -1;
      printf("ec.hostrfc4754sig.verify=%d err=%ld len=%ld\n", v2, errcode(err), (long)b29host_rfc4754sig_len); relerr(&err);
      CFRelease(s1); CFRelease(s2); }
    sigline("ec.withpub", ec256Pub, ec256Pub, kSecKeyAlgorithmECDSASignatureMessageX962SHA256, g_msg);
    sigline("ec384.msgx962.sha384", ec384Priv, ec384Pub, kSecKeyAlgorithmECDSASignatureMessageX962SHA384, g_msg);
    sigline("ec521.msgx962.sha512", ec521Priv, ec521Pub, kSecKeyAlgorithmECDSASignatureMessageX962SHA512, g_msg);
    sigline("ec521.rfc4754msg.sha512", ec521Priv, ec521Pub, kSecKeyAlgorithmECDSASignatureMessageRFC4754SHA512, g_msg);
}

static void section_enc(void) {
    CFDataRef pt = CData("hello B29", 9);
    encline("enc.pkcs1", rsaPub, rsaPriv, kSecKeyAlgorithmRSAEncryptionPKCS1, pt);
    encline("enc.oaep.sha1", rsaPub, rsaPriv, kSecKeyAlgorithmRSAEncryptionOAEPSHA1, pt);
    encline("enc.oaep.sha256", rsaPub, rsaPriv, kSecKeyAlgorithmRSAEncryptionOAEPSHA256, pt);
    encline("enc.oaep.sha512", rsaPub, rsaPriv, kSecKeyAlgorithmRSAEncryptionOAEPSHA512, pt);
    encline("enc.raw9", rsaPub, rsaPriv, kSecKeyAlgorithmRSAEncryptionRaw, pt);
    { unsigned char big[300]; memset(big, 'A', 300); CFDataRef bigD = CData(big, 300);
      encline("enc.pkcs1-toolong", rsaPub, rsaPriv, kSecKeyAlgorithmRSAEncryptionPKCS1, bigD);
      encline("enc.oaepgcm.sha256-big300", rsaPub, rsaPriv, kSecKeyAlgorithmRSAEncryptionOAEPSHA256AESGCM, bigD);
      CFRelease(bigD); }
    encline("enc.oaepgcm.sha256", rsaPub, rsaPriv, kSecKeyAlgorithmRSAEncryptionOAEPSHA256AESGCM, pt);
    encline("enc.oaepgcm.sha384", rsaPub, rsaPriv, kSecKeyAlgorithmRSAEncryptionOAEPSHA384AESGCM, pt);
    decline("enc.hostoaepgcm.dec", rsaPriv, kSecKeyAlgorithmRSAEncryptionOAEPSHA256AESGCM, b29host_oaepgcm, b29host_oaepgcm_len, "B29 cross vector");
    { CFErrorRef err = NULL; CFDataRef ct = rsaPub ? SecKeyCreateEncryptedData(rsaPriv, kSecKeyAlgorithmRSAEncryptionPKCS1, pt, &err) : NULL;
      printf("enc.withpriv ct=%d err=%ld\n", ct != NULL, errcode(err)); relerr(&err); if (ct) CFRelease(ct); }
    { unsigned char g[256]; for (int i = 0; i < 256; i++) g[i] = (unsigned char)(i * 37 + 11);
      CFErrorRef err = NULL;
      CFDataRef gd = CData(g, 256); err = NULL;
      CFDataRef d = rsaPriv ? SecKeyCreateDecryptedData(rsaPriv, kSecKeyAlgorithmRSAEncryptionOAEPSHA256, gd, &err) : NULL;
      printf("enc.oaepgarbage256 ok=%d err=%ld\n", d != NULL, errcode(err)); relerr(&err); if (d) CFRelease(d); CFRelease(gd); }
    CFRelease(pt);
}

static CFDictionaryRef kxparams(long req, const char *si) {
    CFNumberRef rn = CFNumberCreate(NULL, kCFNumberLongType, &req);
    if (si) {
        CFDataRef sd = CData(si, (CFIndex)strlen(si));
        const void *ks[2] = {kSecKeyKeyExchangeParameterRequestedSize, kSecKeyKeyExchangeParameterSharedInfo};
        const void *vs[2] = {rn, sd};
        CFDictionaryRef p = CFDictionaryCreate(NULL, ks, vs, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFRelease(sd); CFRelease(rn);
        return p;
    }
    const void *ks[1] = {kSecKeyKeyExchangeParameterRequestedSize};
    const void *vs[1] = {rn};
    CFDictionaryRef p = CFDictionaryCreate(NULL, ks, vs, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFRelease(rn);
    return p;
}
static void kxline(const char *label, SecKeyRef priv, SecKeyRef peerPub, SecKeyRef priv2, SecKeyRef peerPub2, SecKeyAlgorithm alg, CFDictionaryRef params) {
    CFErrorRef err = NULL;
    CFDataRef z = (priv && peerPub) ? SecKeyCopyKeyExchangeResult(priv, alg, peerPub, params, &err) : NULL;
    long ze = errcode(err); relerr(&err);
    err = NULL;
    CFDataRef z2 = (priv2 && peerPub2) ? SecKeyCopyKeyExchangeResult(priv2, alg, peerPub2, params, &err) : NULL;
    relerr(&err);
    int sym = (z && z2 && CFDataGetLength(z) == CFDataGetLength(z2) && memcmp(CFDataGetBytePtr(z), CFDataGetBytePtr(z2), (size_t)CFDataGetLength(z)) == 0) ? 1 : 0;
    printf("%s len=%ld err=%ld sym=%d\n", label, z ? (long)CFDataGetLength(z) : -1L, ze, sym);
    if (z) CFRelease(z); if (z2) CFRelease(z2);
}
static void section_kx(void) {
    CFDictionaryRef empty = CFDictionaryCreate(NULL, NULL, NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    kxline("kx.std", ec256Priv, ecBPub, ecBPriv, ec256Pub, kSecKeyAlgorithmECDHKeyExchangeStandard, NULL);
    kxline("kx.cof", ec256Priv, ecBPub, ecBPriv, ec256Pub, kSecKeyAlgorithmECDHKeyExchangeCofactor, NULL);
    { CFErrorRef err = NULL; CFDataRef z = (ec256Priv && ecBPub) ? SecKeyCopyKeyExchangeResult(ec256Priv, kSecKeyAlgorithmECDHKeyExchangeStandard, ecBPub, NULL, &err) : NULL; relerr(&err);
      hexline("kx.std.hex", z); if (z) CFRelease(z); }
    kxline("kx.std256.noreq", ec256Priv, ecBPub, ecBPriv, ec256Pub, kSecKeyAlgorithmECDHKeyExchangeStandardX963SHA256, empty);
    { CFDictionaryRef p = kxparams(32, NULL);
      kxline("kx.std256.req32", ec256Priv, ecBPub, ecBPriv, ec256Pub, kSecKeyAlgorithmECDHKeyExchangeStandardX963SHA256, p);
      CFErrorRef err = NULL; CFDataRef z = SecKeyCopyKeyExchangeResult(ec256Priv, kSecKeyAlgorithmECDHKeyExchangeStandardX963SHA256, ecBPub, p, &err); relerr(&err);
      hexline("kx.std256.req32.hex", z); if (z) CFRelease(z); CFRelease(p); }
    { CFDictionaryRef p = kxparams(16, "B29shared");
      kxline("kx.std256.req16si", ec256Priv, ecBPub, ecBPriv, ec256Pub, kSecKeyAlgorithmECDHKeyExchangeStandardX963SHA256, p);
      CFErrorRef err = NULL; CFDataRef z = SecKeyCopyKeyExchangeResult(ec256Priv, kSecKeyAlgorithmECDHKeyExchangeStandardX963SHA256, ecBPub, p, &err); relerr(&err);
      hexline("kx.std256.req16si.hex", z); if (z) CFRelease(z); CFRelease(p); }
    { CFDictionaryRef p = kxparams(48, NULL);
      kxline("kx.std512.req48", ec256Priv, ecBPub, ecBPriv, ec256Pub, kSecKeyAlgorithmECDHKeyExchangeStandardX963SHA512, p);
      CFRelease(p); }
    { CFDictionaryRef p = kxparams(20, NULL);
      kxline("kx.std1.req20", ec256Priv, ecBPub, ecBPriv, ec256Pub, kSecKeyAlgorithmECDHKeyExchangeStandardX963SHA1, p);
      CFRelease(p); }
    kxline("kx.rawwithparams", ec256Priv, ecBPub, ecBPriv, ec256Pub, kSecKeyAlgorithmECDHKeyExchangeStandard, empty);
    { CFErrorRef err = NULL; CFDataRef z = (ec256Pub && ecBPub) ? SecKeyCopyKeyExchangeResult(ec256Pub, kSecKeyAlgorithmECDHKeyExchangeStandard, ecBPub, NULL, &err) : NULL;
      printf("kx.pubaspriv ok=%d err=%ld\n", z != NULL, errcode(err)); relerr(&err); if (z) CFRelease(z); }
    { CFErrorRef err = NULL; CFDataRef z = (ec256Priv && rsaPub) ? SecKeyCopyKeyExchangeResult(ec256Priv, kSecKeyAlgorithmECDHKeyExchangeStandard, rsaPub, NULL, &err) : NULL;
      printf("kx.rsaaspeer ok=%d err=%ld\n", z != NULL, errcode(err)); relerr(&err); if (z) CFRelease(z); }
    CFRelease(empty);
}

static void section_ecies(void) {
    CFDataRef pt = CData("hello B29", 9);
    encline("ecies.var256", ec256Pub, ec256Priv, kSecKeyAlgorithmECIESEncryptionStandardVariableIVX963SHA256AESGCM, pt);
    encline("ecies.leg256", ec256Pub, ec256Priv, kSecKeyAlgorithmECIESEncryptionStandardX963SHA256AESGCM, pt);
    encline("ecies.cofvar256", ec256Pub, ec256Priv, kSecKeyAlgorithmECIESEncryptionCofactorVariableIVX963SHA256AESGCM, pt);
    encline("ecies.var512", ec256Pub, ec256Priv, kSecKeyAlgorithmECIESEncryptionStandardVariableIVX963SHA512AESGCM, pt);
    encline("ecies.var384p384", ec384Pub, ec384Priv, kSecKeyAlgorithmECIESEncryptionStandardVariableIVX963SHA384AESGCM, pt);
    decline("ecies.hostvar256.dec", ec256Priv, kSecKeyAlgorithmECIESEncryptionStandardVariableIVX963SHA256AESGCM, b29host_ecies_var, b29host_ecies_var_len, "B29 cross vector");
    decline("ecies.hostleg256.dec", ec256Priv, kSecKeyAlgorithmECIESEncryptionStandardX963SHA256AESGCM, b29host_ecies_leg, b29host_ecies_leg_len, "B29 cross vector");
    decline("ecies.hostvar512.dec", ec256Priv, kSecKeyAlgorithmECIESEncryptionStandardVariableIVX963SHA512AESGCM, b29host_ecies_var512, b29host_ecies_var512_len, "B29 cross vector");
    { CFErrorRef err = NULL; CFDataRef ct = ec256Priv ? SecKeyCreateEncryptedData(ec256Priv, kSecKeyAlgorithmECIESEncryptionStandardVariableIVX963SHA256AESGCM, pt, &err) : NULL;
      printf("ecies.encwithpriv ct=%d err=%ld\n", ct != NULL, errcode(err)); relerr(&err); if (ct) CFRelease(ct); }
    { CFErrorRef err = NULL; CFDataRef ct = ec256Pub ? SecKeyCreateEncryptedData(ec256Pub, kSecKeyAlgorithmECIESEncryptionStandardVariableIVX963SHA256AESGCM, pt, &err) : NULL; relerr(&err);
      if (ct) { unsigned char *t = malloc((size_t)CFDataGetLength(ct)); memcpy(t, CFDataGetBytePtr(ct), (size_t)CFDataGetLength(ct)); t[CFDataGetLength(ct) - 1] ^= 1;
        CFDataRef bad = CData(t, CFDataGetLength(ct)); free(t);
        err = NULL; CFDataRef d = SecKeyCreateDecryptedData(ec256Priv, kSecKeyAlgorithmECIESEncryptionStandardVariableIVX963SHA256AESGCM, bad, &err);
        printf("ecies.decTampered ok=%d err=%ld\n", d != NULL, errcode(err)); relerr(&err); if (d) CFRelease(d); CFRelease(bad); CFRelease(ct); } }
    CFRelease(pt);
}

static void sup(const char *label, SecKeyRef k, SecKeyOperationType op, SecKeyAlgorithm alg) {
    printf("sup.%s=%d\n", label, k ? (SecKeyIsAlgorithmSupported(k, op, alg) ? 1 : 0) : -1);
}
static void section_sup(void) {
    sup("rsaPriv.signPkcs1Msg", rsaPriv, kSecKeyOperationTypeSign, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256);
    sup("rsaPriv.signPssMsg", rsaPriv, kSecKeyOperationTypeSign, kSecKeyAlgorithmRSASignatureMessagePSSSHA256);
    sup("rsaPriv.signPssDig", rsaPriv, kSecKeyOperationTypeSign, kSecKeyAlgorithmRSASignatureDigestPSSSHA256);
    sup("rsaPriv.signRaw", rsaPriv, kSecKeyOperationTypeSign, kSecKeyAlgorithmRSASignatureRaw);
    sup("rsaPriv.signDigRaw", rsaPriv, kSecKeyOperationTypeSign, kSecKeyAlgorithmRSASignatureDigestPKCS1v15Raw);
    sup("rsaPriv.verifyPss", rsaPriv, kSecKeyOperationTypeVerify, kSecKeyAlgorithmRSASignatureMessagePSSSHA256);
    sup("rsaPriv.encPkcs1", rsaPriv, kSecKeyOperationTypeEncrypt, kSecKeyAlgorithmRSAEncryptionPKCS1);
    sup("rsaPriv.decPkcs1", rsaPriv, kSecKeyOperationTypeDecrypt, kSecKeyAlgorithmRSAEncryptionPKCS1);
    sup("rsaPriv.kx", rsaPriv, kSecKeyOperationTypeKeyExchange, kSecKeyAlgorithmECDHKeyExchangeStandard);
    sup("rsaPub.signPkcs1Msg", rsaPub, kSecKeyOperationTypeSign, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256);
    sup("rsaPub.verifyRaw", rsaPub, kSecKeyOperationTypeVerify, kSecKeyAlgorithmRSASignatureRaw);
    sup("rsaPub.encPkcs1", rsaPub, kSecKeyOperationTypeEncrypt, kSecKeyAlgorithmRSAEncryptionPKCS1);
    sup("rsaPub.encOaepGcm", rsaPub, kSecKeyOperationTypeEncrypt, kSecKeyAlgorithmRSAEncryptionOAEPSHA256AESGCM);
    sup("rsaPub.encRaw", rsaPub, kSecKeyOperationTypeEncrypt, kSecKeyAlgorithmRSAEncryptionRaw);
    sup("rsaPub.decRaw", rsaPub, kSecKeyOperationTypeDecrypt, kSecKeyAlgorithmRSAEncryptionRaw);
    sup("ecPriv.signX962", ec256Priv, kSecKeyOperationTypeSign, kSecKeyAlgorithmECDSASignatureMessageX962SHA256);
    sup("ecPriv.signNoHash", ec256Priv, kSecKeyOperationTypeSign, kSecKeyAlgorithmECDSASignatureDigestX962);
    sup("ecPriv.signRfcMsg", ec256Priv, kSecKeyOperationTypeSign, kSecKeyAlgorithmECDSASignatureMessageRFC4754SHA256);
    sup("ecPriv.verifyX962", ec256Priv, kSecKeyOperationTypeVerify, kSecKeyAlgorithmECDSASignatureMessageX962SHA256);
    sup("ecPriv.encEciesVar", ec256Priv, kSecKeyOperationTypeEncrypt, kSecKeyAlgorithmECIESEncryptionStandardVariableIVX963SHA256AESGCM);
    sup("ecPriv.decEciesVar", ec256Priv, kSecKeyOperationTypeDecrypt, kSecKeyAlgorithmECIESEncryptionStandardVariableIVX963SHA256AESGCM);
    sup("ecPriv.kxStd", ec256Priv, kSecKeyOperationTypeKeyExchange, kSecKeyAlgorithmECDHKeyExchangeStandard);
    sup("ecPriv.kx256", ec256Priv, kSecKeyOperationTypeKeyExchange, kSecKeyAlgorithmECDHKeyExchangeStandardX963SHA256);
    sup("ecPub.signX962", ec256Pub, kSecKeyOperationTypeSign, kSecKeyAlgorithmECDSASignatureMessageX962SHA256);
    sup("ecPub.verifyX962", ec256Pub, kSecKeyOperationTypeVerify, kSecKeyAlgorithmECDSASignatureMessageX962SHA256);
    sup("ecPub.encEciesVar", ec256Pub, kSecKeyOperationTypeEncrypt, kSecKeyAlgorithmECIESEncryptionStandardVariableIVX963SHA256AESGCM);
    sup("ecPub.encEciesLeg", ec256Pub, kSecKeyOperationTypeEncrypt, kSecKeyAlgorithmECIESEncryptionStandardX963SHA256AESGCM);
    sup("ecPub.decEciesVar", ec256Pub, kSecKeyOperationTypeDecrypt, kSecKeyAlgorithmECIESEncryptionStandardVariableIVX963SHA256AESGCM);
    sup("ecPub.kxStd", ec256Pub, kSecKeyOperationTypeKeyExchange, kSecKeyAlgorithmECDHKeyExchangeStandard);
    sup("ecPriv.signRsa", ec256Priv, kSecKeyOperationTypeSign, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256);
    sup("rsaPriv.signEc", rsaPriv, kSecKeyOperationTypeSign, kSecKeyAlgorithmECDSASignatureMessageX962SHA256);
    sup("badalg", rsaPriv, kSecKeyOperationTypeSign, CFSTR("bogus-alg"));
}

static void section_gen(void) {
    { int bits = 2048; CFNumberRef nb = CFNumberCreate(NULL, kCFNumberIntType, &bits);
      const void *ks[3] = {kSecAttrKeyType, kSecAttrKeySizeInBits, kSecAttrIsPermanent};
      const void *vs[3] = {kSecAttrKeyTypeRSA, nb, kCFBooleanFalse};
      CFDictionaryRef p = CFDictionaryCreate(NULL, ks, vs, 3, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
      CFErrorRef err = NULL; SecKeyRef k = SecKeyCreateRandomKey(p, &err);
      printf("gen.rsa2048 ok=%d err=%ld block=%zu\n", k != NULL, errcode(err), k ? SecKeyGetBlockSize(k) : 0);
      relerr(&err);
      if (k) { SecKeyRef pub = SecKeyCopyPublicKey(k); sigline("gen.rsa2048.signverify", k, pub, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256, g_msg); if (pub) CFRelease(pub); CFRelease(k); }
      CFRelease(p); CFRelease(nb); }
    { int bits = 256; CFNumberRef nb = CFNumberCreate(NULL, kCFNumberIntType, &bits);
      const void *ks[3] = {kSecAttrKeyType, kSecAttrKeySizeInBits, kSecAttrIsPermanent};
      const void *vs[3] = {kSecAttrKeyTypeECSECPrimeRandom, nb, kCFBooleanFalse};
      CFDictionaryRef p = CFDictionaryCreate(NULL, ks, vs, 3, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
      CFErrorRef err = NULL; SecKeyRef k = SecKeyCreateRandomKey(p, &err);
      printf("gen.ec256 ok=%d err=%ld block=%zu\n", k != NULL, errcode(err), k ? SecKeyGetBlockSize(k) : 0);
      relerr(&err);
      if (k) { SecKeyRef pub = SecKeyCopyPublicKey(k); sigline("gen.ec256.signverify", k, pub, kSecKeyAlgorithmECDSASignatureMessageX962SHA256, g_msg); if (pub) CFRelease(pub); CFRelease(k); }
      CFRelease(p); CFRelease(nb); }
}

int main(int argc, char **argv) { sec_test_disable_ui();
    setvbuf(stdout, NULL, _IOLBF, 0);
    const char *sec = argc > 1 ? argv[1] : "all";
    unsigned char dig512[64];
    g_msg = CData("B29 message to sign", 19);
    CC_SHA256("B29 message to sign", 19, sha256buf);
    g_dig256 = CData(sha256buf, 32);
    { unsigned char d[48]; CC_SHA384("B29 message to sign", 19, d); g_dig384 = CData(d, 48); }
    CC_SHA512("B29 message to sign", 19, dig512);
    g_dig512 = CData(dig512, 64);
    load_keys();
    int all = strcmp(sec, "all") == 0;
    if (all || strcmp(sec, "algstr") == 0) section_algstr();
    if (all || strcmp(sec, "import") == 0) section_import();
    if (all || strcmp(sec, "sig") == 0) section_sig();
    if (all || strcmp(sec, "ecdsa") == 0) section_ecdsa();
    if (all || strcmp(sec, "enc") == 0) section_enc();
    if (all || strcmp(sec, "kx") == 0) section_kx();
    if (all || strcmp(sec, "ecies") == 0) section_ecies();
    if (all || strcmp(sec, "sup") == 0) section_sup();
    if (all || strcmp(sec, "gen") == 0) section_gen();
    return 0;
}
