// SPDX-License-Identifier: MPL-2.0
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <Security/Security.h>
#include "sec_test_isolate.h"
#include <CoreFoundation/CoreFoundation.h>

static void pstr(const char *label, CFStringRef s) {
    char buf[256];
    buf[0] = 0;
    if (s && CFGetTypeID(s) == CFStringGetTypeID()) CFStringGetCString(s, buf, sizeof buf, kCFStringEncodingUTF8);
    printf("%s=\"%s\"\n", label, s ? buf : "<null>");
}
static void pdata_str(const char *label, CFTypeRef r) {
    if (!r) { printf("%s=null\n", label); return; }
    if (CFGetTypeID(r) == CFDataGetTypeID()) {
        CFIndex l = CFDataGetLength(r);
        printf("%s=data:", label);
        if (l) fwrite(CFDataGetBytePtr(r), 1, (size_t)l, stdout);
        printf("\n");
    } else {
        printf("%s=type-not-data\n", label);
    }
}
static int b64val(int c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}
static SecCertificateRef first_cert(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *pem = malloc(sz + 1);
    if (!pem || fread(pem, 1, (size_t)sz, f) != (size_t)sz) { free(pem); fclose(f); return NULL; }
    pem[sz] = 0;
    fclose(f);
    char *b = strstr(pem, "-----BEGIN CERTIFICATE-----");
    char *e = b ? strstr(b, "-----END CERTIFICATE-----") : NULL;
    if (!b || !e) { free(pem); return NULL; }
    char *nl = strchr(b, '\n');
    if (nl) b = nl + 1;
    size_t cap = 8192, dn = 0;
    uint8_t *der = malloc(cap);
    int acc = 0, nacc = 0;
    for (const char *q = b; q < e && der; q++) {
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
    free(pem);
    if (!der) return NULL;
    CFDataRef d = CFDataCreate(kCFAllocatorDefault, der, (CFIndex)dn);
    free(der);
    SecCertificateRef c = d ? SecCertificateCreateWithData(kCFAllocatorDefault, d) : NULL;
    if (d) CFRelease(d);
    return c;
}
static CFMutableDictionaryRef mkdict(void) {
    return CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
}
static CFDataRef mkdata(const char *s) {
    return CFDataCreate(kCFAllocatorDefault, (const uint8_t *)s, (CFIndex)strlen(s));
}
static void dict_str(char *out, size_t outsz, CFDictionaryRef d, CFStringRef key) {
    out[0] = 0;
    CFTypeRef v = d ? CFDictionaryGetValue(d, key) : NULL;
    if (v && CFGetTypeID(v) == CFStringGetTypeID()) CFStringGetCString(v, out, outsz, kCFStringEncodingUTF8);
    else snprintf(out, outsz, "%s", v ? "<non-string>" : "<missing>");
}

int main(void) { sec_test_disable_ui();
    setvbuf(stdout, NULL, _IOLBF, 0);
    printf("== constants ==\n");
    pstr("kSecClass", kSecClass);
    pstr("kSecReturnRef", kSecReturnRef);
    pstr("kSecReturnData", kSecReturnData);
    pstr("kSecReturnAttributes", kSecReturnAttributes);
    pstr("kSecReturnPersistentRef", kSecReturnPersistentRef);
    pstr("kSecMatchLimit", kSecMatchLimit);
    pstr("kSecMatchLimitOne", kSecMatchLimitOne);
    pstr("kSecMatchLimitAll", kSecMatchLimitAll);
    pstr("kSecMatchItemList", kSecMatchItemList);
    pstr("kSecMatchSearchList", kSecMatchSearchList);
    pstr("kSecClassCertificate", kSecClassCertificate);
    pstr("kSecClassKey", kSecClassKey);
    pstr("kSecClassIdentity", kSecClassIdentity);
    pstr("kSecClassGenericPassword", kSecClassGenericPassword);
    pstr("kSecClassInternetPassword", kSecClassInternetPassword);
    pstr("kSecAttrAccount", kSecAttrAccount);
    pstr("kSecAttrService", kSecAttrService);
    pstr("kSecAttrLabel", kSecAttrLabel);
    pstr("kSecAttrServer", kSecAttrServer);
    pstr("kSecAttrProtocol", kSecAttrProtocol);
    pstr("kSecAttrPort", kSecAttrPort);
    pstr("kSecAttrPath", kSecAttrPath);
    pstr("kSecAttrSecurityDomain", kSecAttrSecurityDomain);
    pstr("kSecAttrAuthenticationType", kSecAttrAuthenticationType);
    pstr("kSecAttrAuthenticationTypeDefault", kSecAttrAuthenticationTypeDefault);
    pstr("kSecAttrAccessible", kSecAttrAccessible);
    pstr("kSecAttrSynchronizable", kSecAttrSynchronizable);
    pstr("kSecAttrSynchronizableAny", kSecAttrSynchronizableAny);
    pstr("kSecAttrCreationDate", kSecAttrCreationDate);
    pstr("kSecAttrModificationDate", kSecAttrModificationDate);
    pstr("kSecAttrDescription", kSecAttrDescription);
    pstr("kSecAttrComment", kSecAttrComment);
    pstr("kSecAttrType", kSecAttrType);
    pstr("kSecAttrIsInvisible", kSecAttrIsInvisible);
    pstr("kSecAttrIsNegative", kSecAttrIsNegative);
    pstr("kSecAttrGeneric", kSecAttrGeneric);
    pstr("kSecValueRef", kSecValueRef);
    pstr("kSecValueData", kSecValueData);
    pstr("kSecValuePersistentRef", kSecValuePersistentRef);
    pstr("kSecAttrApplicationLabel", kSecAttrApplicationLabel);
    pstr("kSecAttrPublicKeyHash", kSecAttrPublicKeyHash);
    pstr("kSecImportItemIdentity", kSecImportItemIdentity);
    pstr("kSecMatchPolicy", kSecMatchPolicy);
    pstr("kSecAttrKeyType", kSecAttrKeyType);
    pstr("kSecAttrKeyTypeRSA", kSecAttrKeyTypeRSA);
    pstr("kSecAttrKeyTypeEC", kSecAttrKeyTypeEC);
    pstr("kSecAttrKeyClass", kSecAttrKeyClass);
    pstr("kSecAttrKeyClassPublic", kSecAttrKeyClassPublic);
    pstr("kSecAttrKeyClassPrivate", kSecAttrKeyClassPrivate);
    pstr("kSecAttrKeyClassSymmetric", kSecAttrKeyClassSymmetric);
    pstr("kSecAttrKeySizeInBits", kSecAttrKeySizeInBits);
    pstr("kSecAttrIsPermanent", kSecAttrIsPermanent);
    pstr("kSecAttrApplicationTag", kSecAttrApplicationTag);
    pstr("kSecAttrCanSign", kSecAttrCanSign);
    pstr("kSecAttrCanVerify", kSecAttrCanVerify);
    pstr("kSecAttrCanEncrypt", kSecAttrCanEncrypt);
    pstr("kSecAttrCanDecrypt", kSecAttrCanDecrypt);
    pstr("kSecAttrSubject", kSecAttrSubject);
    pstr("kSecAttrIssuer", kSecAttrIssuer);
    pstr("kSecAttrSerialNumber", kSecAttrSerialNumber);
    pstr("kSecAttrSubjectKeyID", kSecAttrSubjectKeyID);
    pstr("kSecAttrCertificateType", kSecAttrCertificateType);
    pstr("kSecAttrCertificateEncoding", kSecAttrCertificateEncoding);
    pstr("kSecPropertyKeyValue", kSecPropertyKeyValue);
    pstr("kSecPropertyKeyLabel", kSecPropertyKeyLabel);
    pstr("kSecPropertyKeyLocalizedLabel", kSecPropertyKeyLocalizedLabel);
    pstr("kSecPropertyKeyType", kSecPropertyKeyType);
    pstr("kSecPropertyTypeString", kSecPropertyTypeString);
    pstr("kSecPropertyTypeData", kSecPropertyTypeData);
    pstr("kSecPropertyTypeNumber", kSecPropertyTypeNumber);
    pstr("kSecPropertyTypeArray", kSecPropertyTypeArray);
    pstr("kSecPropertyTypeDate", kSecPropertyTypeDate);
    pstr("kSecPolicyOid", kSecPolicyOid);
    pstr("kSecPolicyAppleSSL", kSecPolicyAppleSSL);
    pstr("kSecAttrProtocolHTTPS", kSecAttrProtocolHTTPS);
    pstr("kSecAttrProtocolHTTP", kSecAttrProtocolHTTP);
    pstr("kSecAttrProtocolFTP", kSecAttrProtocolFTP);
    pstr("kSecAttrProtocolFTPS", kSecAttrProtocolFTPS);
    pstr("kSecAttrProtocolLDAP", kSecAttrProtocolLDAP);
    pstr("kSecAttrProtocolLDAPS", kSecAttrProtocolLDAPS);
    pstr("kSecAttrProtocolSSH", kSecAttrProtocolSSH);
    pstr("kSecAttrAccessibleWhenUnlocked", kSecAttrAccessibleWhenUnlocked);
    pstr("kSecAttrAccessibleAfterFirstUnlock", kSecAttrAccessibleAfterFirstUnlock);
    pstr("kSecUseKeychain", kSecUseKeychain);
    pstr("kSecUseDataProtectionKeychain", kSecUseDataProtectionKeychain);
    pstr("kSecOIDCommonName", kSecOIDCommonName);
    pstr("kSecKeyAlgRSAMsgSHA256", kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256);
    pstr("kSecKeyAlgECMsgSHA256", kSecKeyAlgorithmECDSASignatureMessageX962SHA256);

    printf("== error strings ==\n");
    {
        static const int codes[] = {0, -50, -25300, -25299, -25308, -25294, -25301, -67843, -9806, -4, 9999, -25256, -25257, -25260, -26275, -9814, -67818, -4300};
        for (unsigned i = 0; i < sizeof(codes) / sizeof(codes[0]); i++) {
            CFStringRef s = SecCopyErrorMessageString(codes[i], NULL);
            char buf[256];
            buf[0] = 0;
            if (s) CFStringGetCString(s, buf, sizeof buf, kCFStringEncodingUTF8);
            printf("errcopy %d=\"%s\"\n", codes[i], buf);
            if (s) CFRelease(s);
        }
    }

    printf("== SecRandom ==\n");
    {
        unsigned char b1[32], b2[32];
        memset(b1, 0, sizeof b1);
        memset(b2, 0, sizeof b2);
        int nullbytes = (int)SecRandomCopyBytes(NULL, 8, NULL);
        int zeroNull = (int)SecRandomCopyBytes(NULL, 0, NULL);
        int ok1 = (int)SecRandomCopyBytes(NULL, 32, b1);
        int ok2 = (int)SecRandomCopyBytes(NULL, 32, b2);
        printf("random nullbytes=%d zeroNull=%d ok=%d/%d differ=%d\n", nullbytes, zeroNull, ok1, ok2, memcmp(b1, b2, 32) != 0);
    }

    printf("== cert/key/policy/trust ==\n");
    SecCertificateRef cert = first_cert("/etc/ssl/cert.pem");
    printf("cert.create=%d badNull=%d nullDataNull=%d\n", cert != NULL,
           SecCertificateCreateWithData(kCFAllocatorDefault, mkdata("junk")) == NULL,
           SecCertificateCreateWithData(kCFAllocatorDefault, NULL) == NULL);
    if (cert) {
        CFDataRef rt = SecCertificateCopyData(cert);
        CFDataRef orig = NULL;
        {
            SecCertificateRef again = cert;
            (void)again;
        }
        printf("cert.typeMatch=%d roundtripLenEq=%d\n", CFGetTypeID(cert) == SecCertificateGetTypeID(),
               (rt && CFDataGetLength(rt) > 0) ? 1 : 0);
        char cnbuf[256];
        cnbuf[0] = 0;
        CFStringRef cn = NULL;
        OSStatus cnst = SecCertificateCopyCommonName(cert, &cn);
        if (cn) CFStringGetCString(cn, cnbuf, sizeof cnbuf, kCFStringEncodingUTF8);
        printf("cert.commonName st=%d cn=\"%s\"\n", (int)cnst, cnbuf);
        CFStringRef summ = SecCertificateCopySubjectSummary(cert);
        char sbuf[256];
        sbuf[0] = 0;
        if (summ) CFStringGetCString(summ, sbuf, sizeof sbuf, kCFStringEncodingUTF8);
        printf("cert.summaryEqCN=%d\n", strcmp(sbuf, cnbuf) == 0);
        CFDataRef iss = SecCertificateCopyNormalizedIssuerSequence(cert);
        CFDataRef sub = SecCertificateCopyNormalizedSubjectSequence(cert);
        printf("cert.issuerSeqLen=%ld subjectSeqLen=%ld\n", iss ? (long)CFDataGetLength(iss) : -1L, sub ? (long)CFDataGetLength(sub) : -1L);
        CFErrorRef verr = NULL;
        CFDictionaryRef values = SecCertificateCopyValues(cert, NULL, &verr);
        CFStringRef cnkey = CFStringCreateWithCString(kCFAllocatorDefault, "2.5.4.3", kCFStringEncodingUTF8);
        CFDictionaryRef entry = values ? (CFDictionaryRef)CFDictionaryGetValue(values, cnkey) : NULL;
        char lab[64], typ[64], loc[64], firstv[256];
        lab[0] = typ[0] = loc[0] = firstv[0] = 0;
        long varrlen = -1;
        if (entry) {
            dict_str(lab, sizeof lab, entry, kSecPropertyKeyLabel);
            dict_str(typ, sizeof typ, entry, kSecPropertyKeyType);
            dict_str(loc, sizeof loc, entry, kSecPropertyKeyLocalizedLabel);
            CFTypeRef vv = CFDictionaryGetValue(entry, kSecPropertyKeyValue);
            if (vv && CFGetTypeID(vv) == CFArrayGetTypeID()) {
                varrlen = (long)CFArrayGetCount(vv);
                if (varrlen > 0) {
                    CFTypeRef f0 = CFArrayGetValueAtIndex(vv, 0);
                    if (f0 && CFGetTypeID(f0) == CFStringGetTypeID()) CFStringGetCString(f0, firstv, sizeof firstv, kCFStringEncodingUTF8);
                }
            }
        }
        printf("cert.values nonnull=%d cnEntry label=\"%s\" type=\"%s\" localized=\"%s\" arrlen=%ld firstEqCN=%d errnull=%d\n",
               values != NULL, lab, typ, loc, varrlen, strcmp(firstv, cnbuf) == 0, verr == NULL);
        {
            CFArrayRef keys = CFArrayCreate(kCFAllocatorDefault, (const void *[]){cnkey}, 1, &kCFTypeArrayCallBacks);
            CFDictionaryRef filt = SecCertificateCopyValues(cert, keys, NULL);
            printf("cert.valuesFiltered count=%ld\n", filt ? (long)CFDictionaryGetCount(filt) : -1L);
            if (filt) CFRelease(filt);
            CFRelease(keys);
        }
        {
            CFErrorRef nerr = NULL;
            CFDictionaryRef nv = SecCertificateCopyValues(NULL, NULL, &nerr);
            printf("cert.valuesNullCert null=%d errnonnull=%d\n", nv == NULL, nerr != NULL);
            if (nerr) CFRelease(nerr);
        }
        if (values) CFRelease(values);
        if (cnkey) CFRelease(cnkey);
        if (orig) CFRelease(orig);
        if (rt) CFRelease(rt);
        if (cn) CFRelease(cn);
        if (summ) CFRelease(summ);
        if (iss) CFRelease(iss);
        if (sub) CFRelease(sub);
    }

    SecPolicyRef polSSL = SecPolicyCreateSSL(true, CFSTR("example.com"));
    {
        CFDictionaryRef pp = polSSL ? SecPolicyCopyProperties(polSSL) : NULL;
        char oidb[128], nameb[128];
        oidb[0] = nameb[0] = 0;
        if (pp) {
            dict_str(oidb, sizeof oidb, pp, kSecPolicyOid);
            dict_str(nameb, sizeof nameb, pp, kSecPolicyName);
        }
        printf("policy.ssl typeMatch=%d propsOid=\"%s\" propsName=\"%s\" count=%ld nullPropsNull=%d\n",
               polSSL && CFGetTypeID(polSSL) == SecPolicyGetTypeID(), oidb, nameb, pp ? (long)CFDictionaryGetCount(pp) : -1L,
               SecPolicyCopyProperties(NULL) == NULL);
        if (pp) CFRelease(pp);
        SecPolicyRef polBasic = SecPolicyCreateBasicX509();
        CFDictionaryRef pb = polBasic ? SecPolicyCopyProperties(polBasic) : NULL;
        char boid[128];
        boid[0] = 0;
        if (pb) dict_str(boid, sizeof boid, pb, kSecPolicyOid);
        printf("policy.basic oid=\"%s\" count=%ld\n", boid, pb ? (long)CFDictionaryGetCount(pb) : -1L);
        if (pb) CFRelease(pb);
        if (polBasic) CFRelease(polBasic);
    }

    if (cert) {
        SecKeyRef pub = SecCertificateCopyKey(cert);
        CFErrorRef kerr = NULL;
        CFDataRef pubExt = pub ? SecKeyCopyExternalRepresentation(pub, &kerr) : NULL;
        printf("key.certPub nonnull=%d typeMatch=%d extlen=%ld extErrNull=%d\n", pub != NULL,
               pub && CFGetTypeID(pub) == SecKeyGetTypeID(), pubExt ? (long)CFDataGetLength(pubExt) : -1L, kerr == NULL);
        {
            CFMutableDictionaryRef attrs = mkdict();
            CFDictionarySetValue(attrs, kSecAttrKeyType, kSecAttrKeyTypeRSA);
            CFDictionarySetValue(attrs, kSecAttrKeyClass, kSecAttrKeyClassPublic);
            CFErrorRef e2 = NULL;
            SecKeyRef created = pubExt ? SecKeyCreateWithData(pubExt, attrs, &e2) : NULL;
            CFDataRef ext2 = created ? SecKeyCopyExternalRepresentation(created, NULL) : NULL;
            int eq = (ext2 && pubExt && CFDataGetLength(ext2) == CFDataGetLength(pubExt) &&
                      memcmp(CFDataGetBytePtr(ext2), CFDataGetBytePtr(pubExt), (size_t)CFDataGetLength(pubExt)) == 0);
            printf("key.createWithDataPub nonnull=%d extEq=%d errnull=%d\n", created != NULL, eq, e2 == NULL);
            if (ext2) CFRelease(ext2);
            if (created) CFRelease(created);
            if (e2) CFRelease(e2);
            CFRelease(attrs);
        }
        {
            CFErrorRef e3 = NULL;
            CFDictionaryRef ka = pub ? SecKeyCopyAttributes(pub) : NULL;
            char tb[32], kb[32];
            tb[0] = kb[0] = 0;
            long bsiz = -1, esiz = -1;
            if (ka) {
                dict_str(tb, sizeof tb, ka, kSecAttrKeyType);
                dict_str(kb, sizeof kb, ka, kSecAttrKeyClass);
                CFTypeRef bv = CFDictionaryGetValue(ka, kSecAttrKeySizeInBits);
                if (bv && CFGetTypeID(bv) == CFNumberGetTypeID()) { long long x = 0; CFNumberGetValue(bv, kCFNumberLongLongType, &x); bsiz = (long)x; }
                CFTypeRef ev = CFDictionaryGetValue(ka, kSecAttrEffectiveKeySize);
                if (ev && CFGetTypeID(ev) == CFNumberGetTypeID()) { long long x = 0; CFNumberGetValue(ev, kCFNumberLongLongType, &x); esiz = (long)x; }
            }
            printf("key.attrs type=\"%s\" kcls=\"%s\" bsiz=%ld esiz=%ld\n", tb, kb, bsiz, esiz);
            if (ka) CFRelease(ka);
            (void)e3;
        }
        {
            SecKeyRef cpub = pub ? SecKeyCopyPublicKey(pub) : NULL;
            CFDataRef cext = cpub ? SecKeyCopyExternalRepresentation(cpub, NULL) : NULL;
            int eq = (cext && pubExt && CFDataGetLength(cext) == CFDataGetLength(pubExt) &&
                      memcmp(CFDataGetBytePtr(cext), CFDataGetBytePtr(pubExt), (size_t)CFDataGetLength(pubExt)) == 0);
            printf("key.copyPublic nonnull=%d extEq=%d\n", cpub != NULL, eq);
            if (cext) CFRelease(cext);
            if (cpub) CFRelease(cpub);
        }
        {
            CFMutableDictionaryRef attrs = mkdict();
            CFDictionarySetValue(attrs, kSecAttrKeyType, kSecAttrKeyTypeRSA);
            CFDictionarySetValue(attrs, kSecAttrKeyClass, kSecAttrKeyClassPublic);
            CFErrorRef e4 = NULL;
            SecKeyRef bad = SecKeyCreateWithData(mkdata("junk"), attrs, &e4);
            printf("key.createBad null=%d errnonnull=%d\n", bad == NULL, e4 != NULL);
            if (bad) CFRelease(bad);
            if (e4) CFRelease(e4);
            CFRelease(attrs);
        }
        if (pubExt) CFRelease(pubExt);
        if (pub) CFRelease(pub);
    }

    printf("== random keys + sign/verify ==\n");
    {
        CFMutableDictionaryRef ea = mkdict();
        long bits256 = 256;
        CFNumberRef bn = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongType, &bits256);
        CFDictionarySetValue(ea, kSecAttrKeyType, kSecAttrKeyTypeEC);
        CFDictionarySetValue(ea, kSecAttrKeySizeInBits, bn);
        CFRelease(bn);
        CFErrorRef eerr = NULL;
        SecKeyRef ek = SecKeyCreateRandomKey(ea, &eerr);
        CFRelease(ea);
        SecKeyRef epub = ek ? SecKeyCopyPublicKey(ek) : NULL;
        CFDataRef epubExt = epub ? SecKeyCopyExternalRepresentation(epub, NULL) : NULL;
        CFDataRef eprivExt = ek ? SecKeyCopyExternalRepresentation(ek, NULL) : NULL;
        CFDataRef msg = mkdata("hello");
        CFErrorRef serr = NULL;
        CFDataRef sig = ek ? SecKeyCreateSignature(ek, kSecKeyAlgorithmECDSASignatureMessageX962SHA256, msg, &serr) : NULL;
        Boolean vok = false, vbad = false;
        if (sig && epub) {
            CFErrorRef verr2 = NULL;
            vok = SecKeyVerifySignature(epub, kSecKeyAlgorithmECDSASignatureMessageX962SHA256, msg, sig, &verr2);
            CFDataRef msg2 = mkdata("hellx");
            vbad = SecKeyVerifySignature(epub, kSecKeyAlgorithmECDSASignatureMessageX962SHA256, msg2, sig, &verr2);
            CFRelease(msg2);
            if (verr2) CFRelease(verr2);
        }
        printf("randEC256 nonnull=%d pubNonnull=%d pubExtLen=%ld privExtLen=%ld sigNonnull=%d verify=%d verifyBad=%d\n",
               ek != NULL, epub != NULL, epubExt ? (long)CFDataGetLength(epubExt) : -1L,
               eprivExt ? (long)CFDataGetLength(eprivExt) : -1L, sig != NULL, (int)vok, (int)vbad);
        if (sig) CFRelease(sig);
        if (msg) CFRelease(msg);
        if (eprivExt) CFRelease(eprivExt);
        if (epubExt) CFRelease(epubExt);
        if (epub) CFRelease(epub);
        if (ek) CFRelease(ek);
        if (serr) CFRelease(serr);
        if (eerr) CFRelease(eerr);
    }
    {
        CFMutableDictionaryRef ra = mkdict();
        long bits2048 = 2048;
        CFNumberRef bn = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongType, &bits2048);
        CFDictionarySetValue(ra, kSecAttrKeyType, kSecAttrKeyTypeRSA);
        CFDictionarySetValue(ra, kSecAttrKeySizeInBits, bn);
        CFRelease(bn);
        CFErrorRef rerr = NULL;
        SecKeyRef rk = SecKeyCreateRandomKey(ra, &rerr);
        CFRelease(ra);
        SecKeyRef rpub = rk ? SecKeyCopyPublicKey(rk) : NULL;
        CFDataRef rpubExt = rpub ? SecKeyCopyExternalRepresentation(rpub, NULL) : NULL;
        CFDataRef rprivExt = rk ? SecKeyCopyExternalRepresentation(rk, NULL) : NULL;
        CFDataRef msg = mkdata("hello");
        CFErrorRef serr = NULL;
        CFDataRef sig = rk ? SecKeyCreateSignature(rk, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256, msg, &serr) : NULL;
        Boolean vok = false, vbad = false;
        if (sig && rpub) {
            CFErrorRef verr2 = NULL;
            vok = SecKeyVerifySignature(rpub, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256, msg, sig, &verr2);
            CFDataRef msg2 = mkdata("hellx");
            vbad = SecKeyVerifySignature(rpub, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256, msg2, sig, &verr2);
            CFRelease(msg2);
            if (verr2) CFRelease(verr2);
        }
        int roundtrip = 0;
        if (rprivExt) {
            CFMutableDictionaryRef pa = mkdict();
            CFDictionarySetValue(pa, kSecAttrKeyType, kSecAttrKeyTypeRSA);
            CFDictionarySetValue(pa, kSecAttrKeyClass, kSecAttrKeyClassPrivate);
            CFErrorRef perr = NULL;
            SecKeyRef parsed = SecKeyCreateWithData(rprivExt, pa, &perr);
            if (parsed) {
                CFErrorRef perr2 = NULL;
                CFDataRef sig2 = SecKeyCreateSignature(parsed, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256, msg, &perr2);
                if (sig2 && rpub) {
                    CFErrorRef perr3 = NULL;
                    roundtrip = SecKeyVerifySignature(rpub, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256, msg, sig2, &perr3) ? 1 : 0;
                    if (perr3) CFRelease(perr3);
                }
                if (sig2) CFRelease(sig2);
                if (perr2) CFRelease(perr2);
                CFRelease(parsed);
            }
            if (perr) CFRelease(perr);
            CFRelease(pa);
        }
        printf("randRSA2048 nonnull=%d pubNonnull=%d pubExtLen=%ld privExtNonempty=%d sigNonnull=%d sigLen=%ld verify=%d verifyBad=%d privRoundtrip=%d\n",
               rk != NULL, rpub != NULL, rpubExt ? (long)CFDataGetLength(rpubExt) : -1L,
               rprivExt && CFDataGetLength(rprivExt) > 0, sig != NULL, sig ? (long)CFDataGetLength(sig) : -1L,
               (int)vok, (int)vbad, roundtrip);
        if (sig) CFRelease(sig);
        if (msg) CFRelease(msg);
        if (rprivExt) CFRelease(rprivExt);
        if (rpubExt) CFRelease(rpubExt);
        if (rpub) CFRelease(rpub);
        if (rk) CFRelease(rk);
        if (serr) CFRelease(serr);
        if (rerr) CFRelease(rerr);
    }

    printf("== trust extra ==\n");
    if (cert) {
        SecTrustRef trust = NULL;
        SecPolicyRef polBasic2 = SecPolicyCreateBasicX509();
        CFArrayRef certs = CFArrayCreate(kCFAllocatorDefault, (const void *[]){cert}, 1, &kCFTypeArrayCallBacks);
        CFArrayRef pols = CFArrayCreate(kCFAllocatorDefault, (const void *[]){polBasic2}, 1, &kCFTypeArrayCallBacks);
        OSStatus tst = SecTrustCreateWithCertificates(certs, pols, &trust);
        CFArrayRef chain0 = trust ? SecTrustCopyCertificateChain(trust) : NULL;
        long chain0len = chain0 ? (long)CFArrayGetCount(chain0) : -1L;
        if (chain0) CFRelease(chain0);
        CFErrorRef terr = NULL;
        Boolean tok = trust ? SecTrustEvaluateWithError(trust, &terr) : false;
        SecTrustResultType tres = 0;
        if (trust) SecTrustGetTrustResult(trust, &tres);
        CFArrayRef chain1 = trust ? SecTrustCopyCertificateChain(trust) : NULL;
        long chain1len = chain1 ? (long)CFArrayGetCount(chain1) : -1L;
        printf("trust create=%d typeMatch=%d count=%ld chainBefore=%ld chainAfter=%ld basicEval ok=%d result=%u errcode=%ld\n",
               (int)tst, trust && CFGetTypeID(trust) == SecTrustGetTypeID(),
               trust ? (long)SecTrustGetCertificateCount(trust) : -1L, chain0len, chain1len,
               (int)tok, (unsigned)tres, terr ? (long)CFErrorGetCode(terr) : 0L);
        CFMutableDictionaryRef empty = mkdict();
        int ocspEmpty = trust ? (int)SecTrustSetOCSPResponse(trust, empty) : -999;
        int ocspNull = trust ? (int)SecTrustSetOCSPResponse(trust, NULL) : -999;
        printf("trust.ocsp empty=%d nullResp=%d nullTrust=%d chainNullTrustNull=%d\n", ocspEmpty, ocspNull,
               (int)SecTrustSetOCSPResponse(NULL, empty), SecTrustCopyCertificateChain(NULL) == NULL);
        CFRelease(empty);
        if (chain1) CFRelease(chain1);
        if (terr) CFRelease(terr);
        if (trust) CFRelease(trust);
        if (polBasic2) CFRelease(polBasic2);
        CFRelease(certs);
        CFRelease(pols);
    }
    if (cert) {
        CFArrayRef tsOut = NULL;
        int tsUser = (int)SecTrustSettingsCopyTrustSettings(cert, 0, &tsOut);
        int tsUserNull = tsOut == NULL;
        if (tsOut) CFRelease(tsOut);
        tsOut = NULL;
        int tsAdmin = (int)SecTrustSettingsCopyTrustSettings(cert, 1, &tsOut);
        if (tsOut) CFRelease(tsOut);
        tsOut = NULL;
        int tsSystem = (int)SecTrustSettingsCopyTrustSettings(cert, 2, &tsOut);
        int tsSystemNonnull = tsOut != NULL;
        if (tsOut) CFRelease(tsOut);
        tsOut = NULL;
        int tsNullCert = (int)SecTrustSettingsCopyTrustSettings(NULL, 0, &tsOut);
        CFArrayRef tcOut = NULL;
        int tcUser = (int)SecTrustSettingsCopyCertificates(0, &tcOut);
        int tcUserNull = tcOut == NULL;
        if (tcOut) CFRelease(tcOut);
        tcOut = NULL;
        int tcSystem = (int)SecTrustSettingsCopyCertificates(2, &tcOut);
        printf("trustSettings copyUser=%d null=%d copyAdmin=%d copySystem=%d systemNonnull=%d copyNullCert=%d certsUser=%d null=%d certsSystem=%d nonempty=%d\n",
               tsUser, tsUserNull, tsAdmin, tsSystem, tsSystemNonnull, tsNullCert, tcUser, tcUserNull, tcSystem,
               tcOut && CFArrayGetCount(tcOut) > 0);
        if (tcOut) CFRelease(tcOut);
    }
    if (polSSL) CFRelease(polSSL);

    printf("== SecItem generic ==\n");
    {
        char kcpath[512]; SecKeychainRef kc = NULL;
        sec_test_create_temp_keychain(kcpath, sizeof kcpath, "B12", "b12test", &kc);
        CFArrayRef ksl = sec_test_make_search_list(kc);
        CFMutableDictionaryRef q = mkdict();
        CFDictionarySetValue(q, kSecClass, kSecClassGenericPassword);
        CFDictionarySetValue(q, kSecAttrAccount, CFSTR("b12final-acct"));
        CFDictionarySetValue(q, kSecAttrService, CFSTR("b12final-svce"));
        if (ksl) CFDictionarySetValue(q, kSecMatchSearchList, ksl);
        SecItemDelete(q);
        CFMutableDictionaryRef add = CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, q);
        CFDictionaryRemoveValue(add, kSecMatchSearchList);
        if (kc) CFDictionarySetValue(add, kSecUseKeychain, kc);
        CFDataRef secret = mkdata("secret1");
        CFDictionarySetValue(add, kSecValueData, secret);
        CFRelease(secret);
        CFTypeRef addres = NULL;
        OSStatus ast = SecItemAdd(add, &addres);
        int addIsItem = addres && CFGetTypeID(addres) == SecKeychainItemGetTypeID();
        if (addres) CFRelease(addres);
        int dup = (int)SecItemAdd(add, NULL);
        printf("gen.add=%d addResIsItem=%d dup=%d\n", (int)ast, addIsItem, dup);

        CFMutableDictionaryRef qd = CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, q);
        CFDictionarySetValue(qd, kSecReturnData, kCFBooleanTrue);
        CFDictionarySetValue(qd, kSecMatchLimit, kSecMatchLimitOne);
        CFTypeRef res = NULL;
        OSStatus cst = SecItemCopyMatching(qd, &res);
        printf("gen.copyData st=%d ", (int)cst);
        pdata_str("data", res);
        if (res) CFRelease(res);

        CFMutableDictionaryRef qa = CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, q);
        CFDictionarySetValue(qa, kSecReturnAttributes, kCFBooleanTrue);
        CFDictionarySetValue(qa, kSecMatchLimit, kSecMatchLimitAll);
        res = NULL;
        cst = SecItemCopyMatching(qa, &res);
        long acount = -1;
        char av_class[32], av_acct[64], av_svce[64], av_labl[64];
        int hasCdat = 0, hasMdat = 0, isDateC = 0;
        av_class[0] = av_acct[0] = av_svce[0] = av_labl[0] = 0;
        if (res && CFGetTypeID(res) == CFArrayGetTypeID() && CFArrayGetCount(res) > 0) {
            CFDictionaryRef item = (CFDictionaryRef)CFArrayGetValueAtIndex(res, 0);
            dict_str(av_class, sizeof av_class, item, kSecClass);
            dict_str(av_acct, sizeof av_acct, item, kSecAttrAccount);
            dict_str(av_svce, sizeof av_svce, item, kSecAttrService);
            dict_str(av_labl, sizeof av_labl, item, kSecAttrLabel);
            acount = (long)CFDictionaryGetCount(item);
            CFTypeRef cd = CFDictionaryGetValue(item, kSecAttrCreationDate);
            CFTypeRef md = CFDictionaryGetValue(item, kSecAttrModificationDate);
            hasCdat = cd != NULL;
            hasMdat = md != NULL;
            isDateC = cd && CFGetTypeID(cd) == CFDateGetTypeID();
        }
        printf("gen.copyAttrsAll st=%d arrlen=%ld count=%ld class=\"%s\" acct=\"%s\" svce=\"%s\" labl=\"%s\" hasCdat=%d hasMdat=%d cdatIsDate=%d\n",
               (int)cst, res && CFGetTypeID(res) == CFArrayGetTypeID() ? (long)CFArrayGetCount(res) : -1L,
               acount, av_class, av_acct, av_svce, av_labl, hasCdat, hasMdat, isDateC);
        if (res) CFRelease(res);

        CFMutableDictionaryRef qr = CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, q);
        CFDictionarySetValue(qr, kSecReturnRef, kCFBooleanTrue);
        res = NULL;
        cst = SecItemCopyMatching(qr, &res);
        printf("gen.copyRef st=%d isItem=%d isDict=%d\n", (int)cst,
               res && CFGetTypeID(res) == SecKeychainItemGetTypeID(),
               res && CFGetTypeID(res) == CFDictionaryGetTypeID());
        if (res) CFRelease(res);

        res = NULL;
        cst = SecItemCopyMatching(q, &res);
        printf("gen.copyNone st=%d isItem=%d\n", (int)cst, res && CFGetTypeID(res) == SecKeychainItemGetTypeID());
        if (res) CFRelease(res);

        int nullRes = (int)SecItemCopyMatching(q, NULL);

        CFMutableDictionaryRef upd = mkdict();
        CFDataRef s2 = mkdata("secret2");
        CFDictionarySetValue(upd, kSecValueData, s2);
        CFRelease(s2);
        int updst = (int)SecItemUpdate(q, upd);
        res = NULL;
        cst = SecItemCopyMatching(qd, &res);
        printf("gen.update=%d nullResultExists=%d copyAfter st=%d ", updst, nullRes, (int)cst);
        pdata_str("data", res);
        if (res) CFRelease(res);

        CFMutableDictionaryRef upd2 = mkdict();
        CFDictionarySetValue(upd2, kSecAttrLabel, CFSTR("newlabel"));
        int updLab = (int)SecItemUpdate(q, upd2);
        CFMutableDictionaryRef ql2 = CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, q);
        CFDictionarySetValue(ql2, kSecReturnAttributes, kCFBooleanTrue);
        res = NULL;
        cst = SecItemCopyMatching(ql2, &res);
        char labv[64];
        labv[0] = 0;
        if (res && CFGetTypeID(res) == CFDictionaryGetTypeID()) dict_str(labv, sizeof labv, res, kSecAttrLabel);
        printf("gen.updateLabel=%d label=\"%s\"\n", updLab, labv);
        if (res) CFRelease(res);
        CFRelease(ql2);
        CFRelease(upd2);

        CFMutableDictionaryRef qbad = CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, q);
        CFDictionarySetValue(qbad, kSecAttrAccount, CFSTR("nope-acct"));
        res = NULL;
        int missCopy = (int)SecItemCopyMatching(qbad, &res);
        int missResNull = res == NULL;
        int missUpd = (int)SecItemUpdate(qbad, upd);
        printf("gen.missing copy=%d resnull=%d update=%d\n", missCopy, missResNull, missUpd);
        CFRelease(qbad);

        int del1 = (int)SecItemDelete(q);
        res = NULL;
        int afterDel = (int)SecItemCopyMatching(qd, &res);
        if (res) CFRelease(res);
        int del2 = (int)SecItemDelete(q);
        printf("gen.delete=%d copyAfterDel=%d deleteAgain=%d\n", del1, afterDel, del2);
        CFRelease(upd);
        CFRelease(qd);
        CFRelease(qa);
        CFRelease(qr);
        CFRelease(add);
        CFRelease(q);
            if (ksl) CFRelease(ksl); sec_test_cleanup_temp_keychain(&kc, kcpath);
    }

    printf("== SecItem internet ==\n");
    {
        CFMutableDictionaryRef iq = mkdict();
        CFDictionarySetValue(iq, kSecClass, kSecClassInternetPassword);
        CFDictionarySetValue(iq, kSecAttrAccount, CFSTR("b12final-acct"));
        CFDictionarySetValue(iq, kSecAttrServer, CFSTR("example.com"));
        CFDictionarySetValue(iq, kSecAttrProtocol, kSecAttrProtocolHTTPS);
        int portv = 443;
        CFNumberRef portn = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &portv);
        CFDictionarySetValue(iq, kSecAttrPort, portn);
        CFRelease(portn);
        CFDictionarySetValue(iq, kSecAttrPath, CFSTR("/b12"));
        SecItemDelete(iq);
        CFMutableDictionaryRef iadd = CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, iq);
        CFDataRef pw = mkdata("pw123");
        CFDictionarySetValue(iadd, kSecValueData, pw);
        CFRelease(pw);
        CFDictionarySetValue(iadd, kSecAttrAuthenticationType, kSecAttrAuthenticationTypeDefault);
        int iaddst = (int)SecItemAdd(iadd, NULL);
        int idup = (int)SecItemAdd(iadd, NULL);
        printf("inet.add=%d dup=%d\n", iaddst, idup);

        CFMutableDictionaryRef iq2 = CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, iq);
        CFDictionarySetValue(iq2, kSecReturnData, kCFBooleanTrue);
        CFDictionarySetValue(iq2, kSecMatchLimit, kSecMatchLimitOne);
        CFTypeRef res = NULL;
        OSStatus cst = SecItemCopyMatching(iq2, &res);
        printf("inet.copyData st=%d ", (int)cst);
        pdata_str("data", res);
        if (res) CFRelease(res);

        CFMutableDictionaryRef iq3 = CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, iq);
        CFDictionarySetValue(iq3, kSecReturnAttributes, kCFBooleanTrue);
        res = NULL;
        cst = SecItemCopyMatching(iq3, &res);
        long icount = -1, iport = -1;
        char srvrb[64], ptclb[32], pathb[64], atypb[32], llabl[64];
        srvrb[0] = ptclb[0] = pathb[0] = atypb[0] = llabl[0] = 0;
        int ihasDates = 0;
        if (res && CFGetTypeID(res) == CFDictionaryGetTypeID()) {
            icount = (long)CFDictionaryGetCount(res);
            dict_str(srvrb, sizeof srvrb, res, kSecAttrServer);
            dict_str(ptclb, sizeof ptclb, res, kSecAttrProtocol);
            dict_str(pathb, sizeof pathb, res, kSecAttrPath);
            dict_str(atypb, sizeof atypb, res, kSecAttrAuthenticationType);
            dict_str(llabl, sizeof llabl, res, kSecAttrLabel);
            CFTypeRef pv = CFDictionaryGetValue(res, kSecAttrPort);
            if (pv && CFGetTypeID(pv) == CFNumberGetTypeID()) { long long x = 0; CFNumberGetValue(pv, kCFNumberLongLongType, &x); iport = (long)x; }
            ihasDates = CFDictionaryGetValue(res, kSecAttrCreationDate) && CFDictionaryGetValue(res, kSecAttrModificationDate);
        }
        printf("inet.attrs st=%d count=%ld srvr=\"%s\" ptcl=\"%s\" port=%ld path=\"%s\" atyp=\"%s\" labl=\"%s\" hasDates=%d\n",
               (int)cst, icount, srvrb, ptclb, iport, pathb, atypb, llabl, ihasDates);
        if (res) CFRelease(res);

        CFMutableDictionaryRef upd = mkdict();
        CFDataRef pw2 = mkdata("pw999");
        CFDictionarySetValue(upd, kSecValueData, pw2);
        CFRelease(pw2);
        int iupd = (int)SecItemUpdate(iq, upd);
        res = NULL;
        cst = SecItemCopyMatching(iq2, &res);
        printf("inet.update=%d copyAfter st=%d ", iupd, (int)cst);
        pdata_str("data", res);
        if (res) CFRelease(res);
        int idel = (int)SecItemDelete(iq);
        res = NULL;
        int iafter = (int)SecItemCopyMatching(iq2, &res);
        if (res) CFRelease(res);
        printf("inet.delete=%d copyAfterDel=%d\n", idel, iafter);
        CFRelease(upd);
        CFRelease(iq3);
        CFRelease(iq2);
        CFRelease(iadd);
        CFRelease(iq);
    }

    printf("== SecItem edge + import + misc ==\n");
    {
        CFMutableDictionaryRef qnc = mkdict();
        CFDictionarySetValue(qnc, kSecAttrAccount, CFSTR("b12final-acct"));
        CFTypeRef res = NULL;
        int copyNoClass = (int)SecItemCopyMatching(qnc, &res);
        CFMutableDictionaryRef addnc = mkdict();
        CFDictionarySetValue(addnc, kSecAttrAccount, CFSTR("b12final-acct"));
        CFDataRef vv = mkdata("v");
        CFDictionarySetValue(addnc, kSecValueData, vv);
        CFRelease(vv);
        int addNoClass = (int)SecItemAdd(addnc, NULL);
        int copyNullQ = (int)SecItemCopyMatching(NULL, &res);
        int addNull = (int)SecItemAdd(NULL, NULL);
        int delNull = (int)SecItemDelete(NULL);
        CFMutableDictionaryRef anyd = mkdict();
        int updNullQ = (int)SecItemUpdate(NULL, anyd);
        int updNullC = (int)SecItemUpdate(qnc, NULL);
        printf("edge copyNoClass=%d addNoClass=%d copyNullQuery=%d addNULL=%d delNULL=%d updNULLQuery=%d updNULLChanges=%d\n",
               copyNoClass, addNoClass, copyNullQ, addNull, delNull, updNullQ, updNullC);
        CFRelease(anyd);
        CFRelease(addnc);
        CFRelease(qnc);

        CFDataRef junk = mkdata("junkdata");
        uint32_t fmt12 = 12;
        CFArrayRef outItems = NULL;
        int impJunk = (int)SecItemImport(junk, NULL, &fmt12, NULL, 0, NULL, NULL, &outItems);
        uint32_t fmt0 = 0;
        int impFmt0 = (int)SecItemImport(junk, NULL, &fmt0, NULL, 0, NULL, NULL, &outItems);
        uint32_t fmt12b = 12;
        int impNull = (int)SecItemImport(NULL, NULL, &fmt12b, NULL, 0, NULL, NULL, &outItems);
        printf("import junkPKCS12=%d junkFmt0=%d nullData=%d outnull=%d\n", impJunk, impFmt0, impNull, outItems == NULL);
        if (junk) CFRelease(junk);

        SecIdentityRef pref = SecIdentityCopyPreferred(CFSTR("example.com"), NULL, NULL);
        SecIdentityRef prefNull = SecIdentityCopyPreferred(NULL, NULL, NULL);
        printf("identityPref null=%d nullNameNull=%d\n", pref == NULL, prefNull == NULL);
        if (pref) CFRelease(pref);
        if (prefNull) CFRelease(prefNull);

        SecTaskRef task = SecTaskCreateFromSelf(kCFAllocatorDefault);
        CFTypeRef ent = task ? SecTaskCopyValueForEntitlement(task, CFSTR("com.apple.security.application-groups"), NULL) : (CFTypeRef)1;
        CFErrorRef eerr = NULL;
        CFTypeRef ent2 = task ? SecTaskCopyValueForEntitlement(task, CFSTR("bogus.entitlement"), &eerr) : (CFTypeRef)1;
        printf("task nonnull=%d typeMatch=%d entitlementNull=%d bogusNull=%d bogusErrNull=%d\n",
               task != NULL, task && CFGetTypeID(task) == SecTaskGetTypeID(), ent == NULL, ent2 == NULL, eerr == NULL);
        if (eerr) CFRelease(eerr);
        if (task) CFRelease(task);
    }

    if (cert) CFRelease(cert);
    printf("done\n");
    return 0;
}
