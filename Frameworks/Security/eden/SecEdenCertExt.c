/* SPDX-License-Identifier: MPL-2.0 */
#include "SecEden.h"
#include "Security.h"
#include <string.h>
#include <stdlib.h>

unsigned char *CC_SHA1(const void *data, uint32_t len, unsigned char *md);
unsigned char *CC_SHA256(const void *data, uint32_t len, unsigned char *md);

typedef struct { const uint8_t *p; const uint8_t *end; } ECursor;

static bool e_tlv(ECursor *c, int *tag, const uint8_t **content, CFIndex *clen, const uint8_t **whole, CFIndex *wlen) {
    if (c->p >= c->end) return false;
    const uint8_t *start = c->p;
    int t = *c->p++;
    if (c->p >= c->end) return false;
    uint32_t len = 0;
    uint8_t b = *c->p++;
    if (b & 0x80) {
        int n = b & 0x7f;
        if (n == 0 || n > 4 || c->p + n > c->end) return false;
        for (int i = 0; i < n; i++) len = (len << 8) | *c->p++;
    } else len = b;
    if (c->p + (CFIndex)len > c->end) return false;
    if (tag) *tag = t;
    if (content) *content = c->p;
    if (clen) *clen = (CFIndex)len;
    if (whole) *whole = start;
    if (wlen) *wlen = (CFIndex)(c->p + len - start);
    c->p += len;
    return true;
}

static CFDataRef ext_oid(SecCertificateRef cert, const uint8_t *oid, CFIndex n, bool *crit) {
    if (crit) *crit = false;
    CFDataRef o = CFDataCreate(kCFAllocatorDefault, oid, n);
    if (!o) return NULL;
    CFDataRef v = sec_cert_copy_extension(cert, o, crit);
    CFRelease(o);
    return v;
}

static CFMutableStringRef append_oid_string(CFMutableStringRef s, const uint8_t *oid, CFIndex len) {
    if (len < 1) return s;
    unsigned first = oid[0];
    CFStringAppendFormat(s, NULL, CFSTR("%u.%u"), first / 40, first % 40);
    CFIndex i = 1;
    while (i < len) {
        uint64_t v = 0;
        while (i < len) {
            uint8_t b = oid[i++];
            v = (v << 7) | (b & 0x7f);
            if (!(b & 0x80)) break;
        }
        CFStringAppendFormat(s, NULL, CFSTR(".%llu"), (unsigned long long)v);
    }
    return s;
}

static CFStringRef der_value_string(int tag, const uint8_t *data, CFIndex len) {
    if (tag == 0x1e) {
        CFIndex n = len / 2;
        char *tmp = malloc((size_t)n * 3 + 1);
        if (!tmp) return NULL;
        size_t pos = 0;
        for (CFIndex i = 0; i < n; i++) {
            unsigned cp = (data[2*i] << 8) | data[2*i+1];
            if (cp < 0x80) tmp[pos++] = (char)cp;
            else if (cp < 0x800) { tmp[pos++] = (char)(0xc0 | (cp >> 6)); tmp[pos++] = (char)(0x80 | (cp & 0x3f)); }
            else { tmp[pos++] = (char)(0xe0 | (cp >> 12)); tmp[pos++] = (char)(0x80 | ((cp >> 6) & 0x3f)); tmp[pos++] = (char)(0x80 | (cp & 0x3f)); }
        }
        tmp[pos] = 0;
        CFStringRef r = CFStringCreateWithCString(kCFAllocatorDefault, tmp, kCFStringEncodingUTF8);
        free(tmp);
        return r;
    }
    if (tag == 0x0c) return CFStringCreateWithBytes(kCFAllocatorDefault, data, len, kCFStringEncodingUTF8, false);
    char *tmp = malloc((size_t)len * 2 + 1);
    if (!tmp) return NULL;
    size_t pos = 0;
    for (CFIndex i = 0; i < len; i++) {
        uint8_t b = data[i];
        if (b < 0x80) tmp[pos++] = (char)b;
        else { tmp[pos++] = (char)(0xc0 | (b >> 6)); tmp[pos++] = (char)(0x80 | (b & 0x3f)); }
    }
    tmp[pos] = 0;
    CFStringRef r = CFStringCreateWithCString(kCFAllocatorDefault, tmp, kCFStringEncodingUTF8);
    free(tmp);
    return r;
}

static void append_rfc2253_escaped(CFMutableStringRef out, CFStringRef raw) {
    CFIndex len = CFStringGetLength(raw);
    for (CFIndex i = 0; i < len; i++) {
        UniChar ch = CFStringGetCharacterAtIndex(raw, i);
        if (ch < 0x20) {
            CFStringAppendFormat(out, NULL, CFSTR("\\%02X"), ch);
        } else if (ch == ',' || ch == '+' || ch == '"' || ch == '\\' || ch == '<' || ch == '>' || ch == ';' ||
                   (ch == ' ' && (i == 0 || i == len - 1)) || (ch == '#' && i == 0)) {
            UniChar esc[2] = { '\\', ch };
            CFStringAppendCharacters(out, esc, 2);
        } else {
            CFStringAppendCharacters(out, &ch, 1);
        }
    }
}

CFIndex SecCertificateGetLength(SecCertificateRef certificate) {
    if (!certificate || !certificate->der) return 0;
    return CFDataGetLength(certificate->der);
}

const uint8_t *SecCertificateGetBytePtr(SecCertificateRef certificate) {
    if (!certificate || !certificate->der) return NULL;
    return CFDataGetBytePtr(certificate->der);
}

CFIndex SecCertificateVersion(SecCertificateRef certificate) {
    if (!certificate || !certificate->tbs) return 0;
    ECursor c = { certificate->tbs, certificate->tbs + certificate->tbsLen };
    int tag; const uint8_t *ct; CFIndex cl; const uint8_t *wh; CFIndex wl;
    if (!e_tlv(&c, &tag, &ct, &cl, &wh, &wl) || tag != 0x30) return 0;
    ECursor inner = { ct, ct + cl };
    if (!e_tlv(&inner, &tag, &ct, &cl, &wh, &wl)) return 0;
    if (tag == 0xa0) {
        ECursor v = { ct, ct + cl };
        if (!e_tlv(&v, &tag, &ct, &cl, &wh, &wl) || tag != 0x02 || cl < 1) return 0;
        CFIndex n = 0;
        for (CFIndex i = 0; i < cl; i++) n = (n << 8) | ct[i];
        return n + 1;
    }
    return 1;
}

SecCertificateRef SecCertificateCreateWithBytes(CFAllocatorRef allocator, const uint8_t *der_bytes, CFIndex der_length) {
    (void)allocator;
    if (!der_bytes || der_length <= 0) return NULL;
    return sec_cert_create_from_bytes(der_bytes, der_length);
}

CFStringRef SecCertificateCopySubjectString(SecCertificateRef certificate) {
    if (!certificate || !certificate->subject) return NULL;
    CFMutableStringRef out = CFStringCreateMutable(kCFAllocatorDefault, 0);
    if (!out) return NULL;
    ECursor c = { certificate->subject, certificate->subject + certificate->subjectLen };
    int tag; const uint8_t *ct; CFIndex cl; const uint8_t *wh; CFIndex wl;
    if (!e_tlv(&c, &tag, &ct, &cl, &wh, &wl) || tag != 0x30) { CFRelease(out); return NULL; }
    ECursor rdns = { ct, ct + cl };
    while (e_tlv(&rdns, &tag, &ct, &cl, &wh, &wl)) {
        if (tag != 0x31) continue;
        ECursor avas = { ct, ct + cl };
        CFIndex rdnIX = 0;
        while (e_tlv(&avas, &tag, &ct, &cl, &wh, &wl)) {
            if (tag != 0x30) continue;
            ECursor ava = { ct, ct + cl };
            const uint8_t *oid; CFIndex oidlen; const uint8_t *ow; CFIndex owl;
            if (!e_tlv(&ava, &tag, &oid, &oidlen, &ow, &owl) || tag != 0x06) continue;
            int vt; const uint8_t *vc; CFIndex vl; const uint8_t *vw; CFIndex vwl;
            if (!e_tlv(&ava, &vt, &vc, &vl, &vw, &vwl)) continue;
            if (rdnIX > 0) CFStringAppend(out, CFSTR("+"));
            else if (CFStringGetLength(out)) CFStringAppend(out, CFSTR(","));
            const char *label = NULL;
            if (oidlen == 3 && oid[0] == 0x55 && oid[1] == 0x04) {
                switch (oid[2]) {
                    case 3: label = "CN"; break;
                    case 7: label = "L"; break;
                    case 8: label = "ST"; break;
                    case 10: label = "O"; break;
                    case 11: label = "OU"; break;
                    case 6: label = "C"; break;
                }
            }
            if (label) CFStringAppendCString(out, label, kCFStringEncodingUTF8);
            else append_oid_string(out, oid, oidlen);
            CFStringAppend(out, CFSTR("="));
            /* Host: only the labelled attributes are decoded; any other OID
               (emailAddress, description, ...) prints #der-hex. */
            CFStringRef raw = label ? der_value_string(vt, vc, vl) : NULL;
            if (raw) { append_rfc2253_escaped(out, raw); CFRelease(raw); }
            else {
                CFStringAppend(out, CFSTR("#"));
                for (CFIndex i = 0; i < vwl; i++) CFStringAppendFormat(out, NULL, CFSTR("%02X"), vw[i]);
            }
            rdnIX++;
        }
    }
    if (CFStringGetLength(out) == 0) { CFRelease(out); return NULL; }
    return out;
}

CFArrayRef SecCertificateCopyCountry(SecCertificateRef certificate) {
    static const uint8_t oid[] = {0x55,0x04,0x06};
    if (!certificate || !certificate->subject) return NULL;
    CFArrayRef a = sec_dn_copy_values(certificate->subject, certificate->subjectLen, oid, sizeof oid);
    if (a && CFArrayGetCount(a) == 0) { CFRelease(a); return NULL; }
    return a;
}

CFStringRef SecCertificateCopyCompanyName(SecCertificateRef certificate) {
    static const uint8_t oid[] = {0x55,0x04,0x0a};
    if (!certificate || !certificate->subject) return NULL;
    CFArrayRef a = sec_dn_copy_values(certificate->subject, certificate->subjectLen, oid, sizeof oid);
    CFStringRef s = NULL;
    if (a && CFArrayGetCount(a) > 0) s = CFStringCreateCopy(kCFAllocatorDefault, (CFStringRef)CFArrayGetValueAtIndex(a, 0));
    if (a) CFRelease(a);
    return s;
}

static CFArrayRef string_array(char **list, int n) {
    if (n <= 0) return NULL;
    CFMutableArrayRef a = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!a) return NULL;
    for (int i = 0; i < n; i++) {
        CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, list[i], kCFStringEncodingUTF8);
        if (s) { CFArrayAppendValue(a, s); CFRelease(s); }
    }
    return a;
}

CFArrayRef SecCertificateCopyDNSNamesFromSAN(SecCertificateRef certificate) {
    if (!certificate) return NULL;
    return string_array(certificate->sanDns, certificate->sanCount);
}

CFArrayRef SecCertificateCopyRFC822NamesFromSAN(SecCertificateRef certificate) {
    if (!certificate) return NULL;
    return string_array(certificate->sanEmails, certificate->sanEmailCount);
}

CFArrayRef SecCertificateCopyRFC822NamesFromSubject(SecCertificateRef certificate) {
    static const uint8_t oid[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x09,0x01};
    if (!certificate || !certificate->subject) return NULL;
    CFArrayRef a = sec_dn_copy_values(certificate->subject, certificate->subjectLen, oid, sizeof oid);
    if (a && CFArrayGetCount(a) == 0) { CFRelease(a); return NULL; }
    return a;
}

CFArrayRef SecCertificateCopyExtendedKeyUsage(SecCertificateRef certificate) {
    static const uint8_t oid[] = {0x55,0x1d,0x25};
    if (!certificate) return NULL;
    CFDataRef ext = ext_oid(certificate, oid, sizeof oid, NULL);
    if (!ext) return NULL;
    ECursor c = { CFDataGetBytePtr(ext), CFDataGetBytePtr(ext) + CFDataGetLength(ext) };
    CFMutableArrayRef out = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    int tag; const uint8_t *ct; CFIndex cl; const uint8_t *wh; CFIndex wl;
    if (out && e_tlv(&c, &tag, &ct, &cl, &wh, &wl) && tag == 0x30) {
        ECursor seq = { ct, ct + cl };
        while (e_tlv(&seq, &tag, &ct, &cl, &wh, &wl)) {
            if (tag != 0x06) continue;
            CFDataRef d = CFDataCreate(kCFAllocatorDefault, ct, cl);
            if (d) { CFArrayAppendValue(out, d); CFRelease(d); }
        }
    }
    CFRelease(ext);
    if (out && CFArrayGetCount(out) == 0) { CFRelease(out); out = NULL; }
    return out;
}

SecKeyUsage SecCertificateGetKeyUsage(SecCertificateRef certificate) {
    if (!certificate || !certificate->hasKU) return kSecKeyUsageUnspecified;
    SecKeyUsage usage = 0;
    for (int n = 0; n < 8; n++)
        if (certificate->kuByte0 & (0x80 >> n)) usage |= (1u << n);
    static const uint8_t oid[] = {0x55,0x1d,0x0f};
    bool crit = false;
    CFDataRef ext = ext_oid(certificate, oid, sizeof oid, &crit);
    if (ext) CFRelease(ext);
    if (crit) usage |= kSecKeyUsageCritical;
    return usage;
}

CFDataRef SecCertificateGetAuthorityKeyID(SecCertificateRef certificate) {
    static const uint8_t oid[] = {0x55,0x1d,0x23};
    if (!certificate) return NULL;
    CFDataRef ext = ext_oid(certificate, oid, sizeof oid, NULL);
    if (!ext) return NULL;
    ECursor c = { CFDataGetBytePtr(ext), CFDataGetBytePtr(ext) + CFDataGetLength(ext) };
    int tag; const uint8_t *ct; CFIndex cl; const uint8_t *wh; CFIndex wl;
    CFDataRef out = NULL;
    if (e_tlv(&c, &tag, &ct, &cl, &wh, &wl) && tag == 0x30) {
        ECursor seq = { ct, ct + cl };
        while (e_tlv(&seq, &tag, &ct, &cl, &wh, &wl)) {
            if (tag != 0x80) continue;
            out = CFDataCreate(kCFAllocatorDefault, ct, cl);
            break;
        }
    }
    CFRelease(ext);
    return out;
}

CFDataRef SecCertificateCopyPublicKeySHA1Digest(SecCertificateRef certificate) {
    if (!certificate || !certificate->psi || certificate->psiLen <= 1) return NULL;
    uint8_t md[20];
    CC_SHA1(certificate->psi + 1, (uint32_t)(certificate->psiLen - 1), md);
    return CFDataCreate(kCFAllocatorDefault, md, 20);
}

CFDataRef SecCertificateCopySubjectPublicKeyInfoSHA1Digest(SecCertificateRef certificate) {
    if (!certificate || !certificate->spkiDer || certificate->spkiDerLen <= 0) return NULL;
    uint8_t md[20];
    CC_SHA1(certificate->spkiDer, (uint32_t)certificate->spkiDerLen, md);
    return CFDataCreate(kCFAllocatorDefault, md, 20);
}

CFDataRef SecCertificateCopySubjectPublicKeyInfoSHA256Digest(SecCertificateRef certificate) {
    if (!certificate || !certificate->spkiDer || certificate->spkiDerLen <= 0) return NULL;
    uint8_t md[32];
    CC_SHA256(certificate->spkiDer, (uint32_t)certificate->spkiDerLen, md);
    return CFDataCreate(kCFAllocatorDefault, md, 32);
}

CFDataRef SecCertificateCopyIssuerSHA1Digest(SecCertificateRef certificate) {
    if (!certificate || !certificate->issuer || certificate->issuerLen <= 0) return NULL;
    uint8_t md[20];
    CC_SHA1(certificate->issuer, (uint32_t)certificate->issuerLen, md);
    return CFDataCreate(kCFAllocatorDefault, md, 20);
}

bool SecCertificateIsOidString(CFStringRef oid) {
    if (!oid) return false;
    if (CFStringGetLength(oid) <= 2) return false;
    bool result = true;
    CFCharacterSetRef decimalOid = CFCharacterSetCreateWithCharactersInString(NULL, CFSTR("0123456789."));
    CFCharacterSetRef nonDecimalOid = CFCharacterSetCreateInvertedSet(NULL, decimalOid);
    if (CFStringFindCharacterFromSet(oid, nonDecimalOid, CFRangeMake(0, CFStringGetLength(oid)), kCFCompareForcedOrdering, NULL)) result = false;
    UniChar firstArc[2];
    CFRange firstTwo = {0, 2};
    CFStringGetCharacters(oid, firstTwo, firstArc);
    if (firstArc[1] != '.' || (firstArc[0] != '0' && firstArc[0] != '1' && firstArc[0] != '2')) result = false;
    CFRelease(decimalOid);
    CFRelease(nonDecimalOid);
    return result;
}

static bool decimal_value(CFStringRef s, uint32_t *out) {
    if (!s) return false;
    CFIndex n = CFStringGetLength(s);
    if (n <= 0) return false;
    uint64_t v = 0;
    for (CFIndex i = 0; i < n; i++) {
        UniChar ch = CFStringGetCharacterAtIndex(s, i);
        if (ch < '0' || ch > '9') return false;
        v = v * 10 + (ch - '0');
        if (v > 0xffffffffu) return false;
    }
    *out = (uint32_t)v;
    return true;
}

CFDataRef SecCertificateCreateOidDataFromString(CFAllocatorRef allocator, CFStringRef string) {
    if (!string || !SecCertificateIsOidString(string)) return NULL;
    CFArrayRef parts = CFStringCreateArrayBySeparatingStrings(allocator, string, CFSTR("."));
    if (!parts) return NULL;
    CFIndex count = CFArrayGetCount(parts);
    if (count == 0) { CFRelease(parts); return NULL; }
    CFMutableDataRef out = CFDataCreateMutable(allocator, 1 + (count > 2 ? (count - 2) * 5 : 0));
    uint32_t x = 0;
    if (!out || !decimal_value((CFStringRef)CFArrayGetValueAtIndex(parts, 0), &x) || x > 6) {
        if (out) CFRelease(out);
        CFRelease(parts);
        return NULL;
    }
    uint8_t firstByte = (uint8_t)(x * 40);
    if (count > 1) {
        if (!decimal_value((CFStringRef)CFArrayGetValueAtIndex(parts, 1), &x) || x > 39) {
            CFRelease(out);
            CFRelease(parts);
            return NULL;
        }
        firstByte = (uint8_t)(firstByte + x);
    }
    CFDataAppendBytes(out, &firstByte, 1);
    for (CFIndex i = 2; i < count; i++) {
        if (!decimal_value((CFStringRef)CFArrayGetValueAtIndex(parts, i), &x)) break;
        uint8_t b[5] = {0, 0, 0, 0, 0};
        b[4] = (uint8_t)(x & 0x7F);
        b[3] = (uint8_t)(0x80 | ((x >> 7) & 0x7F));
        b[2] = (uint8_t)(0x80 | ((x >> 14) & 0x7F));
        b[1] = (uint8_t)(0x80 | ((x >> 21) & 0x7F));
        b[0] = (uint8_t)(0x80 | ((x >> 28) & 0x7F));
        size_t skip = 0;
        while (b[skip] == 0x80) skip++;
        CFDataAppendBytes(out, b + skip, (CFIndex)(sizeof b - skip));
    }
    CFRelease(parts);
    return out;
}

bool SecCertificateHasSubject(SecCertificateRef certificate) {
    if (!certificate || !certificate->subject || certificate->subjectLen <= 0) return false;
    ECursor c = { certificate->subject, certificate->subject + certificate->subjectLen };
    int tag; const uint8_t *ct; CFIndex cl; const uint8_t *wh; CFIndex wl;
    /* Host: a present but empty Name sequence has no subject. */
    if (!e_tlv(&c, &tag, &ct, &cl, &wh, &wl) || tag != 0x30) return false;
    return cl > 0;
}

bool SecCertificateIsValid(SecCertificateRef certificate, CFAbsoluteTime verifyTime) {
    if (!certificate) return false;
    CFAbsoluteTime nb = (CFAbsoluteTime)certificate->notBefore - 978307200.0;
    CFAbsoluteTime na = (CFAbsoluteTime)certificate->notAfter - 978307200.0;
    return nb <= verifyTime && verifyTime <= na;
}

SecSignatureHashAlgorithm SecCertificateGetSignatureHashAlgorithm(SecCertificateRef certificate) {
    if (!certificate) return kSecSignatureHashAlgorithmUnknown;
    switch (certificate->sigHash) {
        case 1: return kSecSignatureHashAlgorithmSHA1;
        case 2: return kSecSignatureHashAlgorithmSHA256;
        case 3: return kSecSignatureHashAlgorithmSHA384;
        case 4: return kSecSignatureHashAlgorithmSHA512;
        case 5: return kSecSignatureHashAlgorithmSHA1;
        case 6: return kSecSignatureHashAlgorithmSHA256;
        case 7: return kSecSignatureHashAlgorithmSHA384;
        case 8: return kSecSignatureHashAlgorithmSHA512;
        default: return kSecSignatureHashAlgorithmUnknown;
    }
}

bool SecCertificateIsWeakHash(SecCertificateRef certificate) {
    if (!certificate) return true;
    SecSignatureHashAlgorithm alg = SecCertificateGetSignatureHashAlgorithm(certificate);
    return alg == kSecSignatureHashAlgorithmUnknown || alg == kSecSignatureHashAlgorithmMD2 ||
           alg == kSecSignatureHashAlgorithmMD4 || alg == kSecSignatureHashAlgorithmMD5 ||
           alg == kSecSignatureHashAlgorithmSHA1;
}

bool SecCertificateIsWeakKey(SecCertificateRef certificate) {
    if (!certificate) return true;
    if (certificate->spkiType == 1 && certificate->rsaNLen > 0) return certificate->rsaNLen < 128;
    if (certificate->spkiType == 2 && certificate->ecCoordLen > 0) return certificate->ecCoordLen < 20;
    return true;
}

bool SecCertificateIsStrongKey(SecCertificateRef certificate) {
    if (!certificate) return false;
    if (certificate->spkiType == 1 && certificate->rsaNLen > 0) return certificate->rsaNLen >= 256;
    if (certificate->spkiType == 2 && certificate->ecCoordLen > 0) return certificate->ecCoordLen >= 28;
    return false;
}

static int b64v(int c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

SecCertificateRef SecCertificateCreateWithPEM(CFAllocatorRef allocator, CFDataRef pem_certificate) {
    (void)allocator;
    if (!pem_certificate) return NULL;
    static const char begin_cert[] = "-----BEGIN CERTIFICATE-----";
    static const char end_cert[] = "-----END CERTIFICATE-----";
    const char *data = (const char *)CFDataGetBytePtr(pem_certificate);
    CFIndex length = CFDataGetLength(pem_certificate);
    const char *begin = NULL, *end = NULL;
    for (CFIndex i = 0; i + (CFIndex)sizeof(begin_cert) - 1 <= length; i++)
        if (memcmp(data + i, begin_cert, sizeof(begin_cert) - 1) == 0) { begin = data + i + sizeof(begin_cert) - 1; break; }
    if (!begin) return NULL;
    for (const char *p = begin; p + (CFIndex)sizeof(end_cert) - 1 <= data + length; p++)
        if (memcmp(p, end_cert, sizeof(end_cert) - 1) == 0) { end = p; break; }
    if (!end) return NULL;
    size_t cap = (size_t)(end - begin) * 3 / 4 + 4;
    uint8_t *buf = malloc(cap ? cap : 1);
    if (!buf) return NULL;
    size_t out = 0;
    int quad[4], qn = 0;
    for (const char *p = begin; p < end; p++) {
        int v = b64v((unsigned char)*p);
        if (v < 0) {
            if (*p == '=') break;
            continue;
        }
        quad[qn++] = v;
        if (qn == 4) {
            uint32_t w = (uint32_t)((quad[0] << 18) | (quad[1] << 12) | (quad[2] << 6) | quad[3]);
            if (out + 3 <= cap) { buf[out++] = (uint8_t)(w >> 16); buf[out++] = (uint8_t)(w >> 8); buf[out++] = (uint8_t)w; }
            qn = 0;
        }
    }
    if (qn == 2) {
        uint32_t w = (uint32_t)((quad[0] << 18) | (quad[1] << 12));
        if (out + 1 <= cap) buf[out++] = (uint8_t)(w >> 16);
    } else if (qn == 3) {
        uint32_t w = (uint32_t)((quad[0] << 18) | (quad[1] << 12) | (quad[2] << 6));
        if (out + 2 <= cap) { buf[out++] = (uint8_t)(w >> 16); buf[out++] = (uint8_t)(w >> 8); }
    }
    SecCertificateRef cert = sec_cert_create_from_bytes(buf, (CFIndex)out);
    free(buf);
    return cert;
}

bool SecCertificateHasCriticalSubjectAltName(SecCertificateRef certificate) {
    if (!certificate) return false;
    static const uint8_t oid[] = {0x55,0x1d,0x11};
    bool crit = false;
    CFDataRef ext = ext_oid(certificate, oid, sizeof oid, &crit);
    if (ext) CFRelease(ext);
    return crit;
}

const DERItem *SecCertificateGetSubjectAltName(SecCertificateRef certificate) {
    if (!certificate) return NULL;
    static const uint8_t oid[] = {0x55,0x1d,0x11};
    CFDataRef ext = ext_oid(certificate, oid, sizeof oid, NULL);
    if (!ext) return NULL;
    free(certificate->sanValue.data);
    certificate->sanValue.length = (size_t)CFDataGetLength(ext);
    certificate->sanValue.data = malloc(certificate->sanValue.length ? certificate->sanValue.length : 1);
    if (certificate->sanValue.data) memcpy(certificate->sanValue.data, CFDataGetBytePtr(ext), certificate->sanValue.length);
    CFRelease(ext);
    return certificate->sanValue.data ? &certificate->sanValue : NULL;
}

DERItem *SecCertificateGetExtensionValue(SecCertificateRef certificate, CFTypeRef oid) {
    if (!certificate || !oid) return NULL;
    CFDataRef ext = sec_cert_copy_extension(certificate, oid, NULL);
    if (!ext) return NULL;
    free(certificate->extValue.data);
    certificate->extValue.length = (size_t)CFDataGetLength(ext);
    certificate->extValue.data = malloc(certificate->extValue.length ? certificate->extValue.length : 1);
    if (certificate->extValue.data) memcpy(certificate->extValue.data, CFDataGetBytePtr(ext), certificate->extValue.length);
    CFRelease(ext);
    return certificate->extValue.data ? &certificate->extValue : NULL;
}

CFArrayRef SecCertificateCopyOrganizationFromX501NameContent(const DERItem *nameContent) {
    if (!nameContent || !nameContent->data || nameContent->length == 0) return NULL;
    static const uint8_t oid[] = {0x55,0x04,0x0a};
    /* Host: the argument is the content of a Name (a sequence of RDNs), not
       the Name SEQUENCE itself; a full Name yields NULL. */
    CFMutableArrayRef a = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!a) return NULL;
    ECursor rdns = { nameContent->data, nameContent->data + nameContent->length };
    int tag; const uint8_t *ct; CFIndex cl; const uint8_t *wh; CFIndex wl;
    while (e_tlv(&rdns, &tag, &ct, &cl, &wh, &wl)) {
        if (tag != 0x31) continue;
        ECursor avas = { ct, ct + cl };
        while (e_tlv(&avas, &tag, &ct, &cl, &wh, &wl)) {
            if (tag != 0x30) continue;
            ECursor ava = { ct, ct + cl };
            const uint8_t *ao; CFIndex aol;
            if (!e_tlv(&ava, &tag, &ao, &aol, &wh, &wl) || tag != 0x06) continue;
            if (aol != (CFIndex)sizeof oid || memcmp(ao, oid, sizeof oid) != 0) continue;
            int vt; const uint8_t *vc; CFIndex vl; const uint8_t *vw; CFIndex vwl;
            if (!e_tlv(&ava, &vt, &vc, &vl, &vw, &vwl)) continue;
            CFStringRef s = der_value_string(vt, vc, vl);
            if (s) { CFArrayAppendValue(a, s); CFRelease(s); }
        }
    }
    if (CFArrayGetCount(a) == 0) { CFRelease(a); return NULL; }
    return a;
}
