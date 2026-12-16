#include "SecEden.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

unsigned char *CC_SHA1(const void *data, uint32_t len, unsigned char *md);
unsigned char *CC_SHA256(const void *data, uint32_t len, unsigned char *md);
unsigned char *CC_SHA384(const void *data, uint32_t len, unsigned char *md);
unsigned char *CC_SHA512(const void *data, uint32_t len, unsigned char *md);

CFArrayRef SecCertificateCopyDNSNames(SecCertificateRef cert);
CFArrayRef SecCertificateCopyRFC822Names(SecCertificateRef cert);
bool SecFrameworkIsDNSName(CFStringRef string);

#define HASH_SHA1 1
#define HASH_SHA256 2
#define HASH_SHA384 3
#define HASH_SHA512 4

typedef struct { const uint8_t *p; const uint8_t *end; } Cur;

static bool rd_tlv(Cur *c, int *tag, const uint8_t **content, CFIndex *clen, const uint8_t **whole, CFIndex *wlen) {
    if (c->p >= c->end) return false;
    const uint8_t *start = c->p;
    int t = *c->p++;
    uint32_t len = 0;
    if (c->p >= c->end) return false;
    uint8_t b = *c->p++;
    if (b & 0x80) {
        int n = b & 0x7f;
        if (n == 0 || n > 4 || c->p + n > c->end) return false;
        for (int i = 0; i < n; i++) len = (len << 8) | *c->p++;
    } else len = b;
    if (c->p + (CFIndex)len > c->end) return false;
    *tag = t;
    *content = c->p;
    *clen = (CFIndex)len;
    *whole = start;
    *wlen = (CFIndex)(c->p + len - start);
    c->p += len;
    return true;
}

static bool rd_expect(Cur *c, int want, const uint8_t **content, CFIndex *clen, const uint8_t **whole, CFIndex *wlen) {
    int t;
    if (!rd_tlv(c, &t, content, clen, whole, wlen)) return false;
    return t == want;
}

static bool oid_eq(const uint8_t *oid, CFIndex len, const uint8_t *want, CFIndex wlen) {
    return len == wlen && memcmp(oid, want, len) == 0;
}

static const uint8_t OID_RSA[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x01,0x01};
static const uint8_t OID_EC[] = {0x2a,0x86,0x48,0xce,0x3d,0x02,0x01};
static const uint8_t OID_SHA1RSA[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x01,0x05};
static const uint8_t OID_SHA256RSA[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x01,0x0b};
static const uint8_t OID_SHA384RSA[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x01,0x0c};
static const uint8_t OID_SHA512RSA[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x01,0x0d};
static const uint8_t OID_BC[] = {0x55,0x1d,0x13};
static const uint8_t OID_KU[] = {0x55,0x1d,0x0f};
static const uint8_t OID_EKU[] = {0x55,0x1d,0x25};
static const uint8_t OID_EKU_SERVER[] = {0x2b,0x06,0x01,0x05,0x05,0x07,0x03,0x01};
static const uint8_t OID_EKU_CLIENT[] = {0x2b,0x06,0x01,0x05,0x05,0x07,0x03,0x02};
static const uint8_t OID_EKU_CODE[] = {0x2b,0x06,0x01,0x05,0x05,0x07,0x03,0x03};
static const uint8_t OID_EKU_EMAIL[] = {0x2b,0x06,0x01,0x05,0x05,0x07,0x03,0x04};
static const uint8_t OID_EKU_TIME[] = {0x2b,0x06,0x01,0x05,0x05,0x07,0x03,0x08};
static const uint8_t OID_EKU_OCSP[] = {0x2b,0x06,0x01,0x05,0x05,0x07,0x03,0x09};
static const uint8_t OID_EKU_ANY[] = {0x55,0x1d,0x25,0x00};
static const uint8_t OID_EKU_SGC_MS[] = {0x2b,0x06,0x01,0x04,0x01,0x82,0x37,0x0a,0x03,0x03};
static const uint8_t OID_EKU_SGC_NS[] = {0x60,0x86,0x48,0x01,0x86,0xf8,0x42,0x04,0x01};
static const uint8_t OID_SAN[] = {0x55,0x1d,0x11};
static const uint8_t OID_CN[] = {0x55,0x04,0x03};
static const uint8_t OID_OU[] = {0x55,0x04,0x0b};
static const uint8_t OID_O[] = {0x55,0x04,0x0a};
static const uint8_t OID_DESC[] = {0x55,0x04,0x0d};
static const uint8_t OID_EMAIL[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x09,0x01};
static const uint8_t OID_ECDSA_SHA1[] = {0x2a,0x86,0x48,0xce,0x3d,0x04,0x01};
static const uint8_t OID_ECDSA_SHA256[] = {0x2a,0x86,0x48,0xce,0x3d,0x04,0x03,0x02};
static const uint8_t OID_ECDSA_SHA384[] = {0x2a,0x86,0x48,0xce,0x3d,0x04,0x03,0x03};
static const uint8_t OID_ECDSA_SHA512[] = {0x2a,0x86,0x48,0xce,0x3d,0x04,0x03,0x04};
static const uint8_t OID_RSA_PSS[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x01,0x0a};

static int sig_hash_for_oid(const uint8_t *oid, CFIndex len) {
    if (oid_eq(oid, len, OID_SHA1RSA, sizeof OID_SHA1RSA)) return HASH_SHA1;
    if (oid_eq(oid, len, OID_SHA256RSA, sizeof OID_SHA256RSA)) return HASH_SHA256;
    if (oid_eq(oid, len, OID_SHA384RSA, sizeof OID_SHA384RSA)) return HASH_SHA384;
    if (oid_eq(oid, len, OID_SHA512RSA, sizeof OID_SHA512RSA)) return HASH_SHA512;
    if (oid_eq(oid, len, OID_ECDSA_SHA1, sizeof OID_ECDSA_SHA1)) return SEC_HASH_ECDSA_SHA1;
    if (oid_eq(oid, len, OID_ECDSA_SHA256, sizeof OID_ECDSA_SHA256)) return SEC_HASH_ECDSA_SHA256;
    if (oid_eq(oid, len, OID_ECDSA_SHA384, sizeof OID_ECDSA_SHA384)) return SEC_HASH_ECDSA_SHA384;
    if (oid_eq(oid, len, OID_ECDSA_SHA512, sizeof OID_ECDSA_SHA512)) return SEC_HASH_ECDSA_SHA512;
    if (oid_eq(oid, len, OID_RSA_PSS, sizeof OID_RSA_PSS)) return 9;
    return 0;
}

static int64_t days_from_civil(int y, unsigned m, unsigned d) {
    y -= m <= 2;
    int era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return (int64_t)era * 146097 + (int64_t)doe - 719468;
}

static bool parse_time(const uint8_t *s, CFIndex len, int tag, int64_t *out) {
    char buf[32];
    if (len <= 0 || len >= (CFIndex)sizeof buf) return false;
    memcpy(buf, s, len);
    buf[len] = 0;
    int year, mon = 1, day = 1, hh = 0, mm = 0, ss = 0;
    const char *p = buf;
    if (tag == 0x17) {
        if (len < 10) return false;
        int yy = atoi((char[]){p[0],p[1],0});
        year = yy < 50 ? 2000 + yy : 1900 + yy;
        mon = atoi((char[]){p[2],p[3],0}); day = atoi((char[]){p[4],p[5],0});
        hh = atoi((char[]){p[6],p[7],0}); mm = atoi((char[]){p[8],p[9],0});
        if (len >= 12 && p[10] >= '0' && p[10] <= '9') ss = atoi((char[]){p[10],p[11],0});
    } else if (tag == 0x18) {
        if (len < 14) return false;
        year = atoi((char[]){p[0],p[1],p[2],p[3],0});
        mon = atoi((char[]){p[4],p[5],0}); day = atoi((char[]){p[6],p[7],0});
        hh = atoi((char[]){p[8],p[9],0}); mm = atoi((char[]){p[10],p[11],0});
        if (len >= 14 && p[12] >= '0' && p[12] <= '9') ss = atoi((char[]){p[12],p[13],0});
    } else return false;
    if (mon < 1 || mon > 12 || day < 1 || day > 31) return false;
    *out = days_from_civil(year, mon, day) * 86400 + hh * 3600 + mm * 60 + ss;
    return true;
}

static uint8_t *dup_bytes(const uint8_t *p, CFIndex n) {
    uint8_t *r = malloc(n ? n : 1);
    if (r && n) memcpy(r, p, n);
    return r;
}

static char *extract_cn(const uint8_t *name, CFIndex len) {
    CFIndex i = 0;
    while (i + 2 < len) {
        if (name[i] == 0x06) {
            int ll = name[i+1];
            if (ll == 3 && i + 2 + 3 <= len && oid_eq(name + i + 2, 3, OID_CN, 3)) {
                CFIndex j = i + 5;
                if (j + 1 < len) {
                    int stag = name[j];
                    int sl = name[j+1];
                    if ((stag == 0x0c || stag == 0x13 || stag == 0x16 || stag == 0x14 || stag == 0x1e) && sl > 0 && j + 2 + sl <= len) {
                        char *r = malloc(sl + 1);
                        if (!r) return NULL;
                        memcpy(r, name + j + 2, sl);
                        r[sl] = 0;
                        return r;
                    }
                }
            }
            if (i + 2 + ll < len) { i += 2 + ll; continue; }
        }
        i++;
    }
    return NULL;
}

static void parse_extensions(SecCertificateRef cert, Cur *seq) {
    int tag; const uint8_t *ct; CFIndex cl; const uint8_t *wh; CFIndex wl;
    while (rd_tlv(seq, &tag, &ct, &cl, &wh, &wl)) {
        if (tag != 0x30) continue;
        Cur ec = { ct, ct + cl };
        const uint8_t *oid; CFIndex oidlen; const uint8_t *w2; CFIndex wl2;
        if (!rd_expect(&ec, 0x06, &oid, &oidlen, &w2, &wl2)) continue;
        const uint8_t *val = NULL; CFIndex vallen = 0;
        while (ec.p < ec.end) {
            int t2; const uint8_t *c2; CFIndex l2; const uint8_t *w3; CFIndex wl3;
            if (!rd_tlv(&ec, &t2, &c2, &l2, &w3, &wl3)) break;
            if (t2 == 0x04) { val = c2; vallen = l2; }
        }
        if (!val) continue;
        if (oid_eq(oid, oidlen, OID_BC, sizeof OID_BC)) {
            Cur bc = { val, val + vallen };
            const uint8_t *sct; CFIndex scl; const uint8_t *sw; CFIndex swl;
            cert->hasBC = true; cert->isCA = false; cert->bcPathLen = -1;
            if (rd_expect(&bc, 0x30, &sct, &scl, &sw, &swl)) {
                Cur ic = { sct, sct + scl };
                int t3; const uint8_t *c3; CFIndex l3; const uint8_t *w4; CFIndex wl4;
                while (rd_tlv(&ic, &t3, &c3, &l3, &w4, &wl4)) {
                    if (t3 == 0x01 && l3 >= 1 && c3[0]) cert->isCA = true;
                    if (t3 == 0x02 && l3 >= 1) {
                        long v = 0; for (CFIndex k = 0; k < l3; k++) v = (v << 8) | c3[k];
                        cert->bcPathLen = v;
                    }
                }
            }
        } else if (oid_eq(oid, oidlen, OID_KU, sizeof OID_KU)) {
            Cur ku = { val, val + vallen };
            const uint8_t *sct; CFIndex scl; const uint8_t *sw; CFIndex swl;
            if (rd_expect(&ku, 0x03, &sct, &scl, &sw, &swl) && scl >= 2) {
                cert->hasKU = true;
                cert->kuByte0 = sct[1];
            }
        } else if (oid_eq(oid, oidlen, OID_EKU, sizeof OID_EKU)) {
            Cur ek = { val, val + vallen };
            const uint8_t *sct; CFIndex scl; const uint8_t *sw; CFIndex swl;
            cert->hasEKU = true;
            if (rd_expect(&ek, 0x30, &sct, &scl, &sw, &swl)) {
                Cur ic = { sct, sct + scl };
                int t3; const uint8_t *c3; CFIndex l3; const uint8_t *w4; CFIndex wl4;
                while (rd_tlv(&ic, &t3, &c3, &l3, &w4, &wl4)) {
                    if (t3 != 0x06) continue;
                    if (oid_eq(c3, l3, OID_EKU_SERVER, sizeof OID_EKU_SERVER)) cert->ekuMask |= 1;
                    else if (oid_eq(c3, l3, OID_EKU_CLIENT, sizeof OID_EKU_CLIENT)) cert->ekuMask |= 2;
                    else if (oid_eq(c3, l3, OID_EKU_CODE, sizeof OID_EKU_CODE)) cert->ekuMask |= 4;
                    else if (oid_eq(c3, l3, OID_EKU_EMAIL, sizeof OID_EKU_EMAIL)) cert->ekuMask |= 8;
                    else if (oid_eq(c3, l3, OID_EKU_TIME, sizeof OID_EKU_TIME)) cert->ekuMask |= 16;
                    else if (oid_eq(c3, l3, OID_EKU_OCSP, sizeof OID_EKU_OCSP)) cert->ekuMask |= 32;
                    else if (oid_eq(c3, l3, OID_EKU_ANY, sizeof OID_EKU_ANY)) cert->ekuMask |= 64;
                    else if (oid_eq(c3, l3, OID_EKU_SGC_MS, sizeof OID_EKU_SGC_MS)) cert->ekuMask |= 128;
                    else if (oid_eq(c3, l3, OID_EKU_SGC_NS, sizeof OID_EKU_SGC_NS)) cert->ekuMask |= 256;
                }
            }
        } else if (oid_eq(oid, oidlen, OID_SAN, sizeof OID_SAN)) {
            Cur san = { val, val + vallen };
            const uint8_t *sct; CFIndex scl; const uint8_t *sw; CFIndex swl;
            if (rd_expect(&san, 0x30, &sct, &scl, &sw, &swl)) {
                Cur ic = { sct, sct + scl };
                int t3; const uint8_t *c3; CFIndex l3; const uint8_t *w4; CFIndex wl4;
                while (rd_tlv(&ic, &t3, &c3, &l3, &w4, &wl4)) {
                    if (t3 == 0x81 && l3 > 0) {
                        char *em = malloc(l3 + 1);
                        if (em) {
                            memcpy(em, c3, l3); em[l3] = 0;
                            char **nl = realloc(cert->sanEmails, sizeof(char*) * (cert->sanEmailCount + 1));
                            if (nl) { cert->sanEmails = nl; cert->sanEmails[cert->sanEmailCount++] = em; }
                            else free(em);
                        }
                        continue;
                    }
                    char *s = NULL;
                    if (t3 == 0x82 && l3 > 0) {
                        s = malloc(l3 + 1);
                        if (s) { memcpy(s, c3, l3); s[l3] = 0; }
                    } else if (t3 == 0x87 && l3 == 4) {
                        s = malloc(16);
                        if (s) snprintf(s, 16, "%u.%u.%u.%u", c3[0], c3[1], c3[2], c3[3]);
                    } else if (t3 == 0x87 && l3 == 16) {
                        s = malloc(48);
                        if (s) {
                            char *w = s;
                            for (int k = 0; k < 8; k++)
                                w += sprintf(w, "%s%04X", k ? ":" : "",
                                    (unsigned)((c3[2 * k] << 8) | c3[2 * k + 1]));
                        }
                    }
                    if (!s) continue;
                    if (t3 == 0x87) {
                        char **nl = realloc(cert->sanIps, sizeof(char*) * (cert->sanIpCount + 1));
                        if (!nl) { free(s); continue; }
                        cert->sanIps = nl;
                        cert->sanIps[cert->sanIpCount++] = s;
                    } else {
                        char **nl = realloc(cert->sanDns, sizeof(char*) * (cert->sanCount + 1));
                        if (!nl) { free(s); continue; }
                        cert->sanDns = nl;
                        cert->sanDns[cert->sanCount++] = s;
                    }
                }
            }
        }
    }
}

static bool parse_spki(SecCertificateRef cert, Cur *seq) {
    const uint8_t *spkiStart = seq->p;
    const uint8_t *ct; CFIndex cl; const uint8_t *wh; CFIndex wl;
    if (!rd_expect(seq, 0x30, &ct, &cl, &wh, &wl)) return false;
    cert->spkiDer = dup_bytes(spkiStart, (CFIndex)(seq->p - spkiStart));
    cert->spkiDerLen = cert->spkiDer ? (CFIndex)(seq->p - spkiStart) : 0;
    Cur inner = { ct, ct + cl };
    const uint8_t *act; CFIndex acl; const uint8_t *w2; CFIndex wl2;
    if (!rd_expect(&inner, 0x30, &act, &acl, &w2, &wl2)) return false;
    Cur alg = { act, act + acl };
    const uint8_t *oid; CFIndex oidlen;
    if (!rd_expect(&alg, 0x06, &oid, &oidlen, &w2, &wl2)) return false;
    const uint8_t *bs; CFIndex bslen;
    if (!rd_expect(&inner, 0x03, &bs, &bslen, &wh, &wl) || bslen < 1 || bs[0] != 0) return false;
    cert->psi = dup_bytes(bs, bslen);
    cert->psiLen = cert->psi ? bslen : 0;
    if (oid_eq(oid, oidlen, OID_RSA, sizeof OID_RSA)) {
        cert->spkiType = 1;
        Cur pk = { bs + 1, bs + bslen };
        const uint8_t *kct; CFIndex kcl;
        if (!rd_expect(&pk, 0x30, &kct, &kcl, &wh, &wl)) return false;
        Cur ints = { kct, kct + kcl };
        const uint8_t *nb; CFIndex nbl; const uint8_t *eb; CFIndex ebl;
        if (!rd_expect(&ints, 0x02, &nb, &nbl, &wh, &wl)) return false;
        if (!rd_expect(&ints, 0x02, &eb, &ebl, &wh, &wl)) return false;
        while (nbl > 1 && nb[0] == 0) { nb++; nbl--; }
        while (ebl > 1 && eb[0] == 0) { eb++; ebl--; }
        cert->rsaN = dup_bytes(nb, nbl); cert->rsaNLen = nbl;
        cert->rsaE = dup_bytes(eb, ebl); cert->rsaELen = ebl;
        return cert->rsaN && cert->rsaE;
    }
    if (oid_eq(oid, oidlen, OID_EC, sizeof OID_EC)) {
        cert->spkiType = 2;
        const uint8_t *coid; CFIndex coidlen;
        if (rd_expect(&alg, 0x06, &coid, &coidlen, &w2, &wl2)) {
            cert->ecCurve = sec_ec_curve_from_oid(coid, coidlen);
            CFIndex coord = sec_ec_coord_len(cert->ecCurve);
            if (cert->ecCurve && bslen == 1 + 1 + 2 * coord && bs[1] == 0x04) {
                cert->ecCoordLen = coord;
                cert->ecX = dup_bytes(bs + 2, coord);
                cert->ecY = dup_bytes(bs + 2 + coord, coord);
            }
        }
        return true;
    }
    cert->spkiType = 0;
    return true;
}

CFIndex sec_cert_der_length(const uint8_t *bytes, CFIndex len) {
    Cur top = { bytes, bytes + len };
    const uint8_t *ct; CFIndex cl; const uint8_t *wh; CFIndex wl;
    if (!rd_expect(&top, 0x30, &ct, &cl, &wh, &wl)) return len;
    return wl;
}

bool sec_parse_cert_into(SecCertificateRef cert, const uint8_t *bytes, CFIndex len) {
    Cur top = { bytes, bytes + len };
    const uint8_t *ct; CFIndex cl; const uint8_t *wh; CFIndex wl;
    if (!rd_expect(&top, 0x30, &ct, &cl, &wh, &wl)) return false;
    Cur certc = { ct, ct + cl };
    const uint8_t *tbsCt; CFIndex tbsLenFull; const uint8_t *tbsWhole; CFIndex tbsWholeLen;
    if (!rd_expect(&certc, 0x30, &tbsCt, &tbsLenFull, &tbsWhole, &tbsWholeLen)) return false;
    cert->tbs = tbsWhole; cert->tbsLen = tbsWholeLen;
    const uint8_t *algCt; CFIndex algLen;
    if (!rd_expect(&certc, 0x30, &algCt, &algLen, &wh, &wl)) return false;
    const uint8_t *sigBs; CFIndex sigBsLen;
    if (!rd_expect(&certc, 0x03, &sigBs, &sigBsLen, &wh, &wl) || sigBsLen < 1) return false;
    cert->sig = sigBs + 1;
    cert->sigLen = sigBsLen - 1;
    Cur tbsc = { tbsCt, tbsCt + tbsLenFull };
    int tag; const uint8_t *c2; CFIndex l2; const uint8_t *w2; CFIndex wl2;
    if (!rd_tlv(&tbsc, &tag, &c2, &l2, &w2, &wl2)) return false;
    if (tag == 0xa0) {
        if (!rd_tlv(&tbsc, &tag, &c2, &l2, &w2, &wl2)) return false;
    }
    if (tag != 0x02) return false;
    cert->serial = dup_bytes(c2, l2);
    cert->serialLen = cert->serial ? l2 : 0;
    if (!rd_expect(&tbsc, 0x30, &c2, &l2, &w2, &wl2)) return false;
    {
        Cur a = { c2, c2 + l2 };
        const uint8_t *soid; CFIndex soidlen;
        if (rd_expect(&a, 0x06, &soid, &soidlen, &w2, &wl2)) cert->sigHash = sig_hash_for_oid(soid, soidlen);
    }
    const uint8_t *issWhole; CFIndex issWholeLen;
    if (!rd_expect(&tbsc, 0x30, &w2, &l2, &issWhole, &issWholeLen)) return false;
    cert->issuer = dup_bytes(issWhole, issWholeLen); cert->issuerLen = issWholeLen;
    const uint8_t *valCt; CFIndex valLen;
    if (!rd_expect(&tbsc, 0x30, &valCt, &valLen, &w2, &wl2)) return false;
    {
        Cur v = { valCt, valCt + valLen };
        int tt; const uint8_t *tc; CFIndex tl; const uint8_t *tw; CFIndex twl;
        if (!rd_tlv(&v, &tt, &tc, &tl, &tw, &twl) || !parse_time(tc, tl, tt, &cert->notBefore)) return false;
        if (!rd_tlv(&v, &tt, &tc, &tl, &tw, &twl) || !parse_time(tc, tl, tt, &cert->notAfter)) return false;
    }
    const uint8_t *subWhole; CFIndex subWholeLen;
    if (!rd_expect(&tbsc, 0x30, &w2, &l2, &subWhole, &subWholeLen)) return false;
    cert->subject = dup_bytes(subWhole, subWholeLen); cert->subjectLen = subWholeLen;
    cert->cn = extract_cn(cert->subject, cert->subjectLen);
    if (!parse_spki(cert, &tbsc)) return false;
    while (tbsc.p < tbsc.end) {
        int t3; const uint8_t *c3; CFIndex l3; const uint8_t *w3; CFIndex wl3;
        const uint8_t *save = tbsc.p;
        if (!rd_tlv(&tbsc, &t3, &c3, &l3, &w3, &wl3)) break;
        (void)save;
        if (t3 == 0xa3) {
            Cur extwrap = { c3, c3 + l3 };
            const uint8_t *ect; CFIndex ecl;
            if (rd_expect(&extwrap, 0x30, &ect, &ecl, &w2, &wl2)) {
                Cur exts = { ect, ect + ecl };
                parse_extensions(cert, &exts);
            }
        }
    }
    return cert->issuer && cert->subject;
}

static void oid_to_string(const uint8_t *oid, CFIndex len, char *out, size_t outsz) {
    if (len < 1 || outsz < 8) { if (outsz) out[0] = 0; return; }
    size_t pos = 0;
    unsigned first = oid[0];
    pos += (size_t)snprintf(out + pos, outsz - pos, "%u.%u", first / 40, first % 40);
    CFIndex i = 1;
    while (i < len) {
        uint64_t v = 0;
        while (i < len) {
            uint8_t b = oid[i++];
            v = (v << 7) | (b & 0x7f);
            if (!(b & 0x80)) break;
        }
        if (pos < outsz) pos += (size_t)snprintf(out + pos, outsz - pos, ".%llu", (unsigned long long)v);
    }
}

static CFStringRef dn_value_to_string(int tag, const uint8_t *data, CFIndex len) {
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
    if (tag == 0x0c) {
        return CFStringCreateWithBytes(kCFAllocatorDefault, data, len, kCFStringEncodingUTF8, false);
    }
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

static const char *dn_label_for_oid(const char *oidstr) {
    if (strcmp(oidstr, "2.5.4.3") == 0) return "CN";
    if (strcmp(oidstr, "2.5.4.6") == 0) return "C";
    if (strcmp(oidstr, "2.5.4.7") == 0) return "L";
    if (strcmp(oidstr, "2.5.4.8") == 0) return "ST";
    if (strcmp(oidstr, "2.5.4.10") == 0) return "O";
    if (strcmp(oidstr, "2.5.4.11") == 0) return "OU";
    if (strcmp(oidstr, "2.5.4.5") == 0) return "Serial Number";
    if (strcmp(oidstr, "1.2.840.113549.1.9.1") == 0) return "E";
    return oidstr;
}

static bool cv_key_wanted(CFArrayRef keys, const char *keystr) {
    if (!keys) return true;
    for (CFIndex ki = 0; ki < CFArrayGetCount(keys); ki++) {
        CFTypeRef kv = CFArrayGetValueAtIndex(keys, ki);
        if (kv && CFGetTypeID(kv) == CFStringGetTypeID()) {
            char kb[128];
            if (CFStringGetCString((CFStringRef)kv, kb, sizeof kb, kCFStringEncodingUTF8) && !strcmp(kb, keystr)) return true;
        }
    }
    return false;
}

static void cv_add_entry(CFMutableDictionaryRef result, CFArrayRef keys, const char *keystr, const char *label, CFStringRef type, CFTypeRef value) {
    if (!result || !value || !cv_key_wanted(keys, keystr)) return;
    CFStringRef lab = CFStringCreateWithCString(kCFAllocatorDefault, label, kCFStringEncodingUTF8);
    CFStringRef kstr = CFStringCreateWithCString(kCFAllocatorDefault, keystr, kCFStringEncodingUTF8);
    CFMutableDictionaryRef entry = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (entry && lab && kstr) {
        CFDictionarySetValue(entry, kSecPropertyKeyLabel, lab);
        CFDictionarySetValue(entry, kSecPropertyKeyLocalizedLabel, lab);
        CFDictionarySetValue(entry, kSecPropertyKeyType, type);
        CFDictionarySetValue(entry, kSecPropertyKeyValue, value);
        CFDictionarySetValue(result, kstr, entry);
    }
    if (entry) CFRelease(entry);
    if (lab) CFRelease(lab);
    if (kstr) CFRelease(kstr);
}

static void cv_add_entry_novalue(CFMutableDictionaryRef result, CFArrayRef keys, const char *keystr, const char *label, CFStringRef type) {
    if (!result || !cv_key_wanted(keys, keystr)) return;
    CFStringRef lab = CFStringCreateWithCString(kCFAllocatorDefault, label, kCFStringEncodingUTF8);
    CFStringRef kstr = CFStringCreateWithCString(kCFAllocatorDefault, keystr, kCFStringEncodingUTF8);
    CFMutableDictionaryRef entry = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (entry && lab && kstr) {
        CFDictionarySetValue(entry, kSecPropertyKeyLabel, lab);
        CFDictionarySetValue(entry, kSecPropertyKeyLocalizedLabel, lab);
        CFDictionarySetValue(entry, kSecPropertyKeyType, type);
        CFDictionarySetValue(result, kstr, entry);
    }
    if (entry) CFRelease(entry);
    if (lab) CFRelease(lab);
    if (kstr) CFRelease(kstr);
}

static CFMutableDictionaryRef cv_sub_entry(const char *label, CFStringRef type, CFTypeRef value) {
    if (!value) return NULL;
    CFStringRef lab = CFStringCreateWithCString(kCFAllocatorDefault, label, kCFStringEncodingUTF8);
    CFMutableDictionaryRef entry = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (entry && lab) {
        CFDictionarySetValue(entry, kSecPropertyKeyLabel, lab);
        CFDictionarySetValue(entry, kSecPropertyKeyLocalizedLabel, lab);
        CFDictionarySetValue(entry, kSecPropertyKeyType, type);
        CFDictionarySetValue(entry, kSecPropertyKeyValue, value);
    }
    if (lab) CFRelease(lab);
    return entry;
}

static void cv_add_sub(CFMutableArrayRef arr, const char *label, CFStringRef type, CFTypeRef value) {
    CFMutableDictionaryRef e = cv_sub_entry(label, type, value);
    if (e) { CFArrayAppendValue(arr, e); CFRelease(e); }
}

static void cv_add_str_sub(CFMutableArrayRef arr, const char *label, const char *val) {
    CFStringRef v = CFStringCreateWithCString(kCFAllocatorDefault, val, kCFStringEncodingUTF8);
    if (v) { cv_add_sub(arr, label, kSecPropertyTypeString, v); CFRelease(v); }
}

static CFMutableArrayRef cv_make_dn_array(const uint8_t *name, CFIndex nameLen) {
    CFMutableArrayRef arr = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!arr || !name || !nameLen) return arr;
    Cur top = { name, name + nameLen };
    const uint8_t *nct; CFIndex ncl; const uint8_t *wh; CFIndex wl;
    if (rd_expect(&top, 0x30, &nct, &ncl, &wh, &wl)) {
        Cur rdns = { nct, nct + ncl };
        int tag; const uint8_t *ct; CFIndex cl;
        while (rd_tlv(&rdns, &tag, &ct, &cl, &wh, &wl)) {
            if (tag != 0x31) continue;
            Cur setc = { ct, ct + cl };
            int t2; const uint8_t *c2; CFIndex l2;
            while (rd_tlv(&setc, &t2, &c2, &l2, &wh, &wl)) {
                if (t2 != 0x30) continue;
                Cur ava = { c2, c2 + l2 };
                const uint8_t *oidb; CFIndex oidl;
                if (!rd_expect(&ava, 0x06, &oidb, &oidl, &wh, &wl)) continue;
                int vtag; const uint8_t *vb; CFIndex vbl;
                if (!rd_tlv(&ava, &vtag, &vb, &vbl, &wh, &wl)) continue;
                char oidstr[64];
                oid_to_string(oidb, oidl, oidstr, sizeof oidstr);
                CFStringRef vstr = dn_value_to_string(vtag, vb, vbl);
                if (vstr) { cv_add_sub(arr, oidstr, kSecPropertyTypeString, vstr); CFRelease(vstr); }
            }
        }
    }
    return arr;
}

static void cv_add_dn_section(CFMutableDictionaryRef result, CFArrayRef keys, const char *keystr, const char *label, const uint8_t *name, CFIndex nameLen) {
    if (!cv_key_wanted(keys, keystr) || !name) return;
    CFMutableArrayRef arr = cv_make_dn_array(name, nameLen);
    if (!arr) return;
    cv_add_entry(result, keys, keystr, label, kSecPropertyTypeSection, arr);
    CFRelease(arr);
}

static void cv_add_url_sub(CFMutableArrayRef arr, const uint8_t *bytes, CFIndex len) {
    CFURLRef u = CFURLCreateWithBytes(kCFAllocatorDefault, bytes, len, kCFStringEncodingUTF8, NULL);
    if (u) { cv_add_sub(arr, "URI", kSecPropertyTypeURL, u); CFRelease(u); }
}

/* One GeneralName entry; ipUnparsed renders 8-byte IP (address+mask) constraints raw. */
static void cv_add_general_name(CFMutableArrayRef arr, int gt, const uint8_t *gb, CFIndex gbl, bool ipUnparsed) {
    char ipbuf[64];
    CFStringRef vstr = NULL;
    const char *lab = NULL;
    if (gt == 0x82) { lab = "DNS Name"; vstr = CFStringCreateWithBytes(kCFAllocatorDefault, gb, gbl, kCFStringEncodingUTF8, false); }
    else if (gt == 0x81) { lab = "Email Address"; vstr = CFStringCreateWithBytes(kCFAllocatorDefault, gb, gbl, kCFStringEncodingUTF8, false); }
    else if (gt == 0x86) { cv_add_url_sub(arr, gb, gbl); return; }
    else if (gt == 0x88) {
        char oidstr[96];
        oid_to_string(gb, gbl, oidstr, sizeof oidstr);
        lab = "Registered ID";
        vstr = CFStringCreateWithCString(kCFAllocatorDefault, oidstr, kCFStringEncodingUTF8);
    } else if (gt == 0xa4) {
        CFMutableArrayRef dn = cv_make_dn_array(gb, gbl);
        if (dn) { cv_add_sub(arr, "Directory Name", kSecPropertyTypeSection, dn); CFRelease(dn); }
        return;
    } else if (gt == 0xa0) {
        Cur oc = { gb, gb + gbl };
        const uint8_t *ob; CFIndex obl; const uint8_t *wh; CFIndex wl;
        if (rd_expect(&oc, 0x06, &ob, &obl, &wh, &wl)) {
            const uint8_t *vb; CFIndex vbl;
            if (rd_expect(&oc, 0xa0, &vb, &vbl, &wh, &wl)) {
                Cur vc2 = { vb, vb + vbl };
                int vt; const uint8_t *ib; CFIndex ibl;
                if (rd_tlv(&vc2, &vt, &ib, &ibl, &wh, &wl)) {
                    char oidstr[96];
                    oid_to_string(ob, obl, oidstr, sizeof oidstr);
                    CFStringRef vs = dn_value_to_string(vt, ib, ibl);
                    if (vs) { cv_add_sub(arr, oidstr, kSecPropertyTypeString, vs); CFRelease(vs); }
                }
            }
        }
        return;
    } else if (gt == 0x87) {
        if (ipUnparsed && gbl != 4 && gbl != 16) {
            CFDataRef d = CFDataCreate(kCFAllocatorDefault, gb, gbl);
            if (d) { cv_add_sub(arr, "Unparsed IP Address", kSecPropertyTypeData, d); CFRelease(d); }
            return;
        }
        lab = "IP Address";
        if (gbl == 4) snprintf(ipbuf, sizeof ipbuf, "%u.%u.%u.%u", gb[0], gb[1], gb[2], gb[3]);
        else if (gbl == 16) {
            size_t pos = 0;
            ipbuf[0] = 0;
            for (int g = 0; g < 8; g++) pos += (size_t)snprintf(ipbuf + pos, sizeof ipbuf - pos, "%s%04X", g ? ":" : "", (gb[2 * g] << 8) | gb[2 * g + 1]);
        } else return;
        vstr = CFStringCreateWithCString(kCFAllocatorDefault, ipbuf, kCFStringEncodingUTF8);
    } else return;
    if (vstr) { cv_add_sub(arr, lab, kSecPropertyTypeString, vstr); CFRelease(vstr); }
}

static void cv_add_general_names(CFMutableArrayRef arr, const uint8_t *val, CFIndex vallen, bool ipUnparsed) {
    Cur vc = { val, val + vallen };
    const uint8_t *sct; CFIndex scl; const uint8_t *wh; CFIndex wl;
    if (!rd_expect(&vc, 0x30, &sct, &scl, &wh, &wl)) return;
    Cur gns = { sct, sct + scl };
    int gt; const uint8_t *gb; CFIndex gbl;
    while (rd_tlv(&gns, &gt, &gb, &gbl, &wh, &wl)) cv_add_general_name(arr, gt, gb, gbl, ipUnparsed);
}

static bool cv_is_dns_name(CFStringRef string) {
    enum { kInit, kAfterDot, kAfterAlpha, kAfterDigit, kAfterDash } state = kInit;
    CFIndex length = CFStringGetLength(string);
    if (length > 255) return false;
    CFIndex labelLength = 0;
    bool labelHasAlpha = false;
    for (CFIndex ix = 0; ix < length; ix++) {
        UniChar ch = CFStringGetCharacterAtIndex(string, ix);
        labelLength++;
        if (ch == '.') {
            if (!(labelLength <= 64 && (state == kAfterAlpha || state == kAfterDigit))) return false;
            state = kAfterDot;
            labelHasAlpha = false;
            labelLength = 0;
        } else if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || ch == '*') {
            state = kAfterAlpha;
            labelHasAlpha = true;
        } else if (ch >= '0' && ch <= '9') {
            state = kAfterDigit;
        } else if (ch == '-') {
            if (!(state == kAfterAlpha || state == kAfterDigit || state == kAfterDash)) return false;
            state = kAfterDash;
        } else return false;
    }
    if (!(labelLength <= 63 && (state == kAfterAlpha || state == kAfterDigit))) return false;
    return labelHasAlpha;
}

static CFStringRef cv_der_int_string(const uint8_t *b, CFIndex len) {
    long v = 0;
    for (CFIndex i = 0; i < len; i++) v = (v << 8) | b[i];
    char buf[32];
    snprintf(buf, sizeof buf, "%ld", v);
    return CFStringCreateWithCString(kCFAllocatorDefault, buf, kCFStringEncodingUTF8);
}

static CFStringRef cv_hex_spaced_string(const uint8_t *b, CFIndex len) {
    if (len > 1 && b[0] == 0) { b++; len--; }
    char *sb = malloc((size_t)len * 3 + 1);
    if (!sb) return NULL;
    size_t pos = 0;
    for (CFIndex i = 0; i < len; i++) pos += (size_t)snprintf(sb + pos, 4, "%s%02X", i ? " " : "", b[i]);
    CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, sb, kCFStringEncodingUTF8);
    free(sb);
    return s;
}

static void cv_add_alg_section(CFMutableDictionaryRef result, CFArrayRef keys, const char *keystr, const char *label, const uint8_t *algContent, CFIndex algLen) {
    if (!cv_key_wanted(keys, keystr) || !algContent) return;
    Cur alg = { algContent, algContent + algLen };
    const uint8_t *wh; CFIndex wl;
    const uint8_t *oidb; CFIndex oidl;
    if (!rd_expect(&alg, 0x06, &oidb, &oidl, &wh, &wl)) return;
    char oidstr[96];
    oid_to_string(oidb, oidl, oidstr, sizeof oidstr);
    CFMutableArrayRef arr = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!arr) return;
    cv_add_str_sub(arr, "Algorithm", oidstr);
    int ptag; const uint8_t *pb; CFIndex pbl; const uint8_t *pwhole; CFIndex pwlen;
    if (rd_tlv(&alg, &ptag, &pb, &pbl, &pwhole, &pwlen)) {
        if (ptag == 0x05) {
            cv_add_str_sub(arr, "Parameters", "none");
        } else {
            CFDataRef pd = CFDataCreate(kCFAllocatorDefault, pwhole, pwlen);
            if (pd) { cv_add_sub(arr, "Unparsed Parameters", kSecPropertyTypeData, pd); CFRelease(pd); }
        }
    }
    cv_add_entry(result, keys, keystr, label, kSecPropertyTypeSection, arr);
    CFRelease(arr);
}

static void cv_add_dn_entries(CFMutableDictionaryRef result, CFArrayRef keys, const uint8_t *name, CFIndex nameLen) {
    if (!name || !nameLen) return;
    Cur top = { name, name + nameLen };
    const uint8_t *nct; CFIndex ncl; const uint8_t *wh; CFIndex wl;
    if (!rd_expect(&top, 0x30, &nct, &ncl, &wh, &wl)) return;
    Cur rdns = { nct, nct + ncl };
    int tag; const uint8_t *ct; CFIndex cl;
    while (rd_tlv(&rdns, &tag, &ct, &cl, &wh, &wl)) {
        if (tag != 0x31 && tag != 0x30) continue;
        Cur setc = { ct, ct + cl };
        int t2; const uint8_t *c2; CFIndex l2;
        while (rd_tlv(&setc, &t2, &c2, &l2, &wh, &wl)) {
            if (t2 != 0x30) continue;
            Cur ava = { c2, c2 + l2 };
            const uint8_t *oidb; CFIndex oidl;
            if (!rd_expect(&ava, 0x06, &oidb, &oidl, &wh, &wl)) continue;
            int vtag; const uint8_t *vb; CFIndex vbl;
            if (!rd_tlv(&ava, &vtag, &vb, &vbl, &wh, &wl)) continue;
            char oidstr[64];
            oid_to_string(oidb, oidl, oidstr, sizeof oidstr);
            if (strcmp(oidstr, "2.5.4.3")) continue;
            if (!cv_key_wanted(keys, oidstr)) continue;
            CFStringRef vstr = dn_value_to_string(vtag, vb, vbl);
            if (!vstr) continue;
            CFStringRef kstr = CFStringCreateWithCString(kCFAllocatorDefault, oidstr, kCFStringEncodingUTF8);
            CFDictionaryRef existing = kstr ? (CFDictionaryRef)CFDictionaryGetValue(result, kstr) : NULL;
            CFMutableArrayRef vals = NULL;
            if (existing) {
                CFTypeRef ev = CFDictionaryGetValue(existing, kSecPropertyKeyValue);
                if (ev && CFGetTypeID(ev) == CFArrayGetTypeID()) vals = CFArrayCreateMutableCopy(kCFAllocatorDefault, 0, ev);
            }
            if (!vals) vals = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
            if (vals) CFArrayAppendValue(vals, vstr);
            CFRelease(vstr);
            if (vals) {
                cv_add_entry(result, keys, oidstr, dn_label_for_oid(oidstr), kSecPropertyTypeArray, vals);
                CFRelease(vals);
            }
            if (kstr) CFRelease(kstr);
        }
    }
}

struct cv_ext { char oidstr[64]; bool critical; const uint8_t *val; CFIndex vallen; };

CFDictionaryRef SecCertificateCopyValues(SecCertificateRef cert, CFArrayRef keys, CFErrorRef *error) {
    if (error) *error = NULL;
    if (!cert || !cert->der || !cert->subject) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, -67690, NULL);
        return NULL;
    }
    if (keys && CFGetTypeID(keys) == CFArrayGetTypeID()) {
        for (CFIndex ki = 0; ki < CFArrayGetCount(keys); ki++) {
            CFTypeRef kv = CFArrayGetValueAtIndex(keys, ki);
            if (!kv || CFGetTypeID(kv) != CFStringGetTypeID()) return NULL;
        }
    }
    CFMutableDictionaryRef result = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!result) return NULL;
    const uint8_t *der = CFDataGetBytePtr(cert->der);
    CFIndex derLen = CFDataGetLength(cert->der);
    const uint8_t *wh; CFIndex wl;
    Cur top = { der, der + derLen };
    const uint8_t *topCt; CFIndex topLen;
    const uint8_t *tbsCt = NULL; CFIndex tbsLen = 0;
    const uint8_t *sigAlgCt = NULL; CFIndex sigAlgLen = 0;
    const uint8_t *sigBytes = NULL; CFIndex sigLen = 0;
    const uint8_t *spkiWhole = NULL; CFIndex spkiWholeLen = 0;
    const uint8_t *spkiAlgCt = NULL; CFIndex spkiAlgLen = 0;
    long version = 1;
    struct cv_ext exts[32];
    int nexts = 0;
    if (rd_expect(&top, 0x30, &topCt, &topLen, &wh, &wl)) {
        Cur certc = { topCt, topCt + topLen };
        if (rd_expect(&certc, 0x30, &tbsCt, &tbsLen, &wh, &wl)) {
            if (rd_expect(&certc, 0x30, &sigAlgCt, &sigAlgLen, &wh, &wl)) {
                int stag; const uint8_t *sct; CFIndex scl;
                if (rd_tlv(&certc, &stag, &sct, &scl, &wh, &wl) && stag == 0x03 && scl >= 1) {
                    sigBytes = sct + 1;
                    sigLen = scl - 1;
                }
            }
        }
    }
    if (tbsCt) {
        Cur tbsc = { tbsCt, tbsCt + tbsLen };
        int tag; const uint8_t *ct; CFIndex cl;
        if (rd_tlv(&tbsc, &tag, &ct, &cl, &wh, &wl) && tag == 0xa0) {
            Cur vc = { ct, ct + cl };
            int vt; const uint8_t *vb; CFIndex vbl;
            if (rd_tlv(&vc, &vt, &vb, &vbl, &wh, &wl) && vt == 0x02 && vbl >= 1) {
                long v = 0;
                for (CFIndex i = 0; i < vbl; i++) v = (v << 8) | vb[i];
                version = v + 1;
            }
        } else if (tag == 0x02) {
            tbsc.p -= (wl - cl);
        }
        int t2; const uint8_t *c2; CFIndex l2;
        if (rd_tlv(&tbsc, &t2, &c2, &l2, &wh, &wl) && t2 == 0x02) {
            if (!rd_expect(&tbsc, 0x30, &c2, &l2, &wh, &wl)) goto tbsdone;
            if (!rd_expect(&tbsc, 0x30, &c2, &l2, &wh, &wl)) goto tbsdone;
            if (!rd_expect(&tbsc, 0x30, &c2, &l2, &wh, &wl)) goto tbsdone;
            if (!rd_expect(&tbsc, 0x30, &c2, &l2, &wh, &wl)) goto tbsdone;
            {
                const uint8_t *whole; CFIndex wholeLen;
                const uint8_t *sct; CFIndex scl;
                if (!rd_expect(&tbsc, 0x30, &sct, &scl, &whole, &wholeLen)) goto tbsdone;
                spkiWhole = whole;
                spkiWholeLen = wholeLen;
                Cur spki = { sct, sct + scl };
                rd_expect(&spki, 0x30, &spkiAlgCt, &spkiAlgLen, &wh, &wl);
            }
            while (tbsc.p < tbsc.end) {
                const uint8_t *save = tbsc.p;
                int t3; const uint8_t *c3; CFIndex l3;
                if (!rd_tlv(&tbsc, &t3, &c3, &l3, &wh, &wl)) break;
                if (t3 != 0xa3) continue;
                (void)save;
                Cur extwrap = { c3, c3 + l3 };
                const uint8_t *ect; CFIndex ecl;
                if (!rd_expect(&extwrap, 0x30, &ect, &ecl, &wh, &wl)) continue;
                Cur extsCur = { ect, ect + ecl };
                int et; const uint8_t *ec; CFIndex el;
                while (rd_tlv(&extsCur, &et, &ec, &el, &wh, &wl) && nexts < 32) {
                    if (et != 0x30) continue;
                    Cur extc = { ec, ec + el };
                    const uint8_t *eoid; CFIndex eoidl;
                    if (!rd_expect(&extc, 0x06, &eoid, &eoidl, &wh, &wl)) continue;
                    struct cv_ext *e = &exts[nexts];
                    oid_to_string(eoid, eoidl, e->oidstr, sizeof e->oidstr);
                    e->critical = false;
                    e->val = NULL;
                    e->vallen = 0;
                    int vt; const uint8_t *vb; CFIndex vbl;
                    if (!rd_tlv(&extc, &vt, &vb, &vbl, &wh, &wl)) continue;
                    if (vt == 0x01) {
                        e->critical = vbl > 0 && vb[0] != 0;
                        if (!rd_tlv(&extc, &vt, &vb, &vbl, &wh, &wl)) continue;
                    }
                    if (vt == 0x04) { e->val = vb; e->vallen = vbl; nexts++; }
                }
            }
        }
    }
tbsdone:
    (void)spkiWhole;
    (void)spkiWholeLen;
    cv_add_dn_entries(result, keys, cert->subject, cert->subjectLen);
    {
        CFMutableArrayRef dnsArr = NULL;
        if (cert->sanCount > 0 && cert->sanDns) {
            dnsArr = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
            if (dnsArr) {
                for (int i = 0; i < cert->sanCount; i++) {
                    CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, cert->sanDns[i], kCFStringEncodingUTF8);
                    if (s) { CFArrayAppendValue(dnsArr, s); CFRelease(s); }
                }
                if (CFArrayGetCount(dnsArr) == 0) { CFRelease(dnsArr); dnsArr = NULL; }
            }
        }
        if (!dnsArr && cert->subject && cert->subjectLen > 0) {
            CFArrayRef cnArr = sec_dn_copy_values(cert->subject, cert->subjectLen, OID_CN, sizeof OID_CN);
            if (cnArr) {
                dnsArr = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
                if (dnsArr) {
                    for (CFIndex ci = 0; ci < CFArrayGetCount(cnArr); ci++) {
                        CFTypeRef cvv = CFArrayGetValueAtIndex(cnArr, ci);
                        if (cvv && CFGetTypeID(cvv) == CFStringGetTypeID() && cv_is_dns_name((CFStringRef)cvv)) CFArrayAppendValue(dnsArr, cvv);
                    }
                    if (CFArrayGetCount(dnsArr) == 0) { CFRelease(dnsArr); dnsArr = NULL; }
                }
                CFRelease(cnArr);
            }
        }
        if (dnsArr) cv_add_entry(result, keys, "DNSNAMES", "DNS", kSecPropertyTypeArray, dnsArr);
        if (cert->sanIpCount > 0 && dnsArr)
            cv_add_entry(result, keys, "IPADDRESSES", "IP", kSecPropertyTypeArray, dnsArr);
        if (cert->subject && cert->subjectLen > 0) {
            CFArrayRef subjEmail = sec_dn_copy_values(cert->subject, cert->subjectLen, OID_EMAIL, sizeof OID_EMAIL);
            bool hasEmail = subjEmail && CFArrayGetCount(subjEmail) > 0;
            if (subjEmail) CFRelease(subjEmail);
            if (hasEmail && dnsArr)
                cv_add_entry(result, keys, "1.2.840.113549.1.9.1", "DNS", kSecPropertyTypeArray, dnsArr);
        }
        if (dnsArr) CFRelease(dnsArr);
    }
    {
        double nb = (double)cert->notBefore - kCFAbsoluteTimeIntervalSince1970;
        CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberDoubleType, &nb);
        if (n) { cv_add_entry(result, keys, "2.16.840.1.113741.2.1.1.1.6", "Not Valid Before", kSecPropertyTypeNumber, n); CFRelease(n); }
        double na = (double)cert->notAfter - kCFAbsoluteTimeIntervalSince1970;
        n = CFNumberCreate(kCFAllocatorDefault, kCFNumberDoubleType, &na);
        if (n) { cv_add_entry(result, keys, "2.16.840.1.113741.2.1.1.1.7", "Not Valid After", kSecPropertyTypeNumber, n); CFRelease(n); }
    }
    const uint8_t *kuVal = NULL;
    CFIndex kuValLen = 0;
    for (int i = 0; i < nexts; i++) {
        if (!strcmp(exts[i].oidstr, "2.5.29.15")) { kuVal = exts[i].val; kuValLen = exts[i].vallen; break; }
    }
    {
        long long ku = 0;
        if (kuVal) {
            Cur vc = { kuVal, kuVal + kuValLen };
            int vt; const uint8_t *vb; CFIndex vbl;
            uint32_t mask = 0;
            if (rd_tlv(&vc, &vt, &vb, &vbl, &wh, &wl) && vt == 0x03 && vbl >= 2) {
                for (int bit = 0; bit < 9; bit++) {
                    CFIndex byteIx = 1 + bit / 8;
                    if (byteIx >= vbl) break;
                    if (vb[byteIx] & (0x80 >> (bit % 8))) mask |= (1u << bit);
                }
            }
            ku = (long long)(int32_t)(0x80000000u | mask);
        } else if (cert->hasKU) {
            uint8_t b = cert->kuByte0;
            uint32_t mask = 0;
            for (int bit = 0; bit < 8; bit++) if (b & (0x80 >> bit)) mask |= (1u << bit);
            ku = (long long)(int32_t)(0x80000000u | mask);
        }
        CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &ku);
        if (n) { cv_add_entry(result, keys, "2.5.29.15", "Key Usage", kSecPropertyTypeNumber, n); CFRelease(n); }
    }
    for (int i = 0; i < nexts; i++) {
        struct cv_ext *e = &exts[i];
        if (strcmp(e->oidstr, "2.5.29.37") || !e->val) continue;
        if (cv_key_wanted(keys, e->oidstr) && e->val) {
            CFMutableArrayRef arr = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
            Cur vc = { e->val, e->val + e->vallen };
            const uint8_t *sct; CFIndex scl;
            if (arr && rd_expect(&vc, 0x30, &sct, &scl, &wh, &wl)) {
                Cur oids = { sct, sct + scl };
                int ot; const uint8_t *ob; CFIndex obl;
                while (rd_tlv(&oids, &ot, &ob, &obl, &wh, &wl)) {
                    if (ot != 0x06) continue;
                    CFDataRef d = CFDataCreate(kCFAllocatorDefault, ob, obl);
                    if (d) { CFArrayAppendValue(arr, d); CFRelease(d); }
                }
            }
            if (arr) { cv_add_entry(result, keys, e->oidstr, "Extended Key Usage", kSecPropertyTypeArray, arr); CFRelease(arr); }
        }
        break;
    }
    cv_add_dn_section(result, keys, "2.16.840.1.113741.2.1.1.1.8", "Subject Name", cert->subject, cert->subjectLen);
    cv_add_dn_section(result, keys, "2.16.840.1.113741.2.1.1.1.5", "Issuer Name", cert->issuer, cert->issuerLen);
    {
        char vb2[32];
        snprintf(vb2, sizeof vb2, "%ld", version);
        CFStringRef v = CFStringCreateWithCString(kCFAllocatorDefault, vb2, kCFStringEncodingUTF8);
        if (v) { cv_add_entry(result, keys, "2.16.840.1.113741.2.1.1.1.2", "Version", kSecPropertyTypeString, v); CFRelease(v); }
    }
    if (cert->serial && cert->serialLen > 0 && cv_key_wanted(keys, "2.16.840.1.113741.2.1.1.1.3")) {
        char *sb = malloc((size_t)cert->serialLen * 3 + 1);
        if (sb) {
            size_t pos = 0;
            for (CFIndex i = 0; i < cert->serialLen; i++) pos += (size_t)snprintf(sb + pos, 4, "%s%02X", i ? " " : "", cert->serial[i]);
            CFStringRef v = CFStringCreateWithCString(kCFAllocatorDefault, sb, kCFStringEncodingUTF8);
            if (v) { cv_add_entry(result, keys, "2.16.840.1.113741.2.1.1.1.3", "Serial Number", kSecPropertyTypeString, v); CFRelease(v); }
            free(sb);
        }
    }
    cv_add_alg_section(result, keys, "2.16.840.1.113741.2.1.3.2.1", "Signature Algorithm", sigAlgCt, sigAlgLen);
    cv_add_alg_section(result, keys, "2.16.840.1.113741.2.1.1.1.9", "Public Key Algorithm", spkiAlgCt, spkiAlgLen);
    if (cert->psi && cert->psiLen > 1 && cv_key_wanted(keys, "2.16.840.1.113741.2.1.1.1.10")) {
        CFDataRef d = CFDataCreate(kCFAllocatorDefault, cert->psi + 1, cert->psiLen - 1);
        if (d) { cv_add_entry(result, keys, "2.16.840.1.113741.2.1.1.1.10", "Public Key Data", kSecPropertyTypeData, d); CFRelease(d); }
    }
    if (sigBytes && cv_key_wanted(keys, "2.16.840.1.113741.2.1.3.2.2")) {
        CFDataRef d = CFDataCreate(kCFAllocatorDefault, sigBytes, sigLen);
        if (d) { cv_add_entry(result, keys, "2.16.840.1.113741.2.1.3.2.2", "Signature", kSecPropertyTypeData, d); CFRelease(d); }
    }
    for (int i = 0; i < nexts; i++) {
        struct cv_ext *e = &exts[i];
        if (!strcmp(e->oidstr, "2.5.29.15")) { kuVal = e->val; kuValLen = e->vallen; continue; }
        if (!strcmp(e->oidstr, "2.5.29.24")) continue;
        if (!strcmp(e->oidstr, "2.5.29.37")) continue;
        if (!cv_key_wanted(keys, e->oidstr)) continue;
        CFMutableArrayRef arr = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        if (!arr) continue;
        cv_add_str_sub(arr, "Critical", e->critical ? "Yes" : "No");
        if (!strcmp(e->oidstr, "2.5.29.14")) {
            Cur vc = { e->val, e->val + e->vallen };
            int vt; const uint8_t *vb; CFIndex vbl;
            if (rd_tlv(&vc, &vt, &vb, &vbl, &wh, &wl) && vt == 0x04) {
                CFDataRef d = CFDataCreate(kCFAllocatorDefault, vb, vbl);
                if (d) { cv_add_sub(arr, "Key Identifier", kSecPropertyTypeData, d); CFRelease(d); }
            }
        } else if (!strcmp(e->oidstr, "2.5.29.19")) {
            bool ca = false;
            long pathLen = -1;
            Cur vc = { e->val, e->val + e->vallen };
            const uint8_t *sct; CFIndex scl;
            if (rd_expect(&vc, 0x30, &sct, &scl, &wh, &wl)) {
                Cur bc = { sct, sct + scl };
                int bt; const uint8_t *bb; CFIndex bbl;
                if (rd_tlv(&bc, &bt, &bb, &bbl, &wh, &wl)) {
                    const uint8_t *save = bc.p;
                    if (bt == 0x01) {
                        ca = bbl > 0 && bb[0] != 0;
                        if (rd_tlv(&bc, &bt, &bb, &bbl, &wh, &wl) && bt == 0x02) {
                            long v = 0;
                            for (CFIndex k = 0; k < bbl; k++) v = (v << 8) | bb[k];
                            pathLen = v;
                        }
                    } else if (bt == 0x02) {
                        long v = 0;
                        for (CFIndex k = 0; k < bbl; k++) v = (v << 8) | bb[k];
                        pathLen = v;
                    }
                    (void)save;
                }
            }
            cv_add_str_sub(arr, "Certificate Authority", ca ? "Yes" : "No");
            if (pathLen >= 0) {
                char pb[32];
                snprintf(pb, sizeof pb, "%ld", pathLen);
                cv_add_str_sub(arr, "Path Length Constraint", pb);
            }
        } else if (!strcmp(e->oidstr, "2.5.29.35")) {
            Cur vc = { e->val, e->val + e->vallen };
            const uint8_t *sct; CFIndex scl;
            if (rd_expect(&vc, 0x30, &sct, &scl, &wh, &wl)) {
                const uint8_t *kid = NULL; CFIndex kidLen = 0;
                const uint8_t *iss = NULL; CFIndex issLen = 0;
                const uint8_t *ser = NULL; CFIndex serLen = 0;
                Cur ak = { sct, sct + scl };
                int at; const uint8_t *ab; CFIndex abl;
                while (rd_tlv(&ak, &at, &ab, &abl, &wh, &wl)) {
                    if (at == 0x80) { kid = ab; kidLen = abl; }
                    else if (at == 0xa1) { iss = ab; issLen = abl; }
                    else if (at == 0x82) { ser = ab; serLen = abl; }
                }
                if (kid) {
                    CFDataRef d = CFDataCreate(kCFAllocatorDefault, kid, kidLen);
                    if (d) { cv_add_sub(arr, "Key Identifier", kSecPropertyTypeData, d); CFRelease(d); }
                } else {
                    if (iss) {
                        Cur gns = { iss, iss + issLen };
                        int gt; const uint8_t *gb; CFIndex gbl;
                        if (rd_tlv(&gns, &gt, &gb, &gbl, &wh, &wl)) cv_add_general_name(arr, gt, gb, gbl, false);
                    }
                    if (ser) {
                        CFStringRef hs = cv_hex_spaced_string(ser, serLen);
                        if (hs) { cv_add_sub(arr, "Authority Certificate Serial Number", kSecPropertyTypeString, hs); CFRelease(hs); }
                    }
                }
            }
        } else if ((!strcmp(e->oidstr, "2.5.29.17") || !strcmp(e->oidstr, "2.5.29.18")) && e->val) {
            cv_add_general_names(arr, e->val, e->vallen, false);
        } else if (!strcmp(e->oidstr, "1.3.6.1.5.5.7.1.1") && e->val) {
            Cur vc = { e->val, e->val + e->vallen };
            const uint8_t *sct; CFIndex scl;
            if (rd_expect(&vc, 0x30, &sct, &scl, &wh, &wl)) {
                Cur ads = { sct, sct + scl };
                int at; const uint8_t *ab; CFIndex abl;
                while (rd_tlv(&ads, &at, &ab, &abl, &wh, &wl)) {
                    if (at != 0x30) continue;
                    Cur ad = { ab, ab + abl };
                    const uint8_t *mct; CFIndex mcl;
                    if (!rd_expect(&ad, 0x06, &mct, &mcl, &wh, &wl)) continue;
                    char oidstr[96];
                    oid_to_string(mct, mcl, oidstr, sizeof oidstr);
                    cv_add_str_sub(arr, "Access Method", oidstr);
                    int gt; const uint8_t *gb; CFIndex gbl;
                    if (rd_tlv(&ad, &gt, &gb, &gbl, &wh, &wl)) cv_add_general_name(arr, gt, gb, gbl, false);
                }
            }
        } else if (!strcmp(e->oidstr, "2.5.29.31") && e->val) {
            Cur vc = { e->val, e->val + e->vallen };
            const uint8_t *sct; CFIndex scl;
            if (rd_expect(&vc, 0x30, &sct, &scl, &wh, &wl)) {
                Cur dps = { sct, sct + scl };
                int dt; const uint8_t *db; CFIndex dbl;
                while (rd_tlv(&dps, &dt, &db, &dbl, &wh, &wl)) {
                    if (dt != 0x30) continue;
                    Cur dp = { db, db + dbl };
                    int pt; const uint8_t *pb; CFIndex pbl;
                    while (rd_tlv(&dp, &pt, &pb, &pbl, &wh, &wl)) {
                        if (pt != 0xa0) continue;
                        Cur fn = { pb, pb + pbl };
                        int ft; const uint8_t *fb; CFIndex fbl;
                        while (rd_tlv(&fn, &ft, &fb, &fbl, &wh, &wl)) {
                            if (ft == 0xa0) {
                                Cur gns = { fb, fb + fbl };
                                int gt; const uint8_t *gb; CFIndex gbl;
                                while (rd_tlv(&gns, &gt, &gb, &gbl, &wh, &wl)) cv_add_general_name(arr, gt, gb, gbl, false);
                            }
                        }
                    }
                }
            }
        } else if (!strcmp(e->oidstr, "2.5.29.32") && e->val) {
            Cur vc = { e->val, e->val + e->vallen };
            const uint8_t *sct; CFIndex scl;
            if (rd_expect(&vc, 0x30, &sct, &scl, &wh, &wl)) {
                Cur pols = { sct, sct + scl };
                int pt; const uint8_t *pb; CFIndex pbl;
                int n = 0, qn = 0;
                while (rd_tlv(&pols, &pt, &pb, &pbl, &wh, &wl)) {
                    if (pt != 0x30) continue;
                    Cur pi = { pb, pb + pbl };
                    const uint8_t *oct; CFIndex ocl;
                    if (!rd_expect(&pi, 0x06, &oct, &ocl, &wh, &wl)) continue;
                    char oidstr[96];
                    oid_to_string(oct, ocl, oidstr, sizeof oidstr);
                    char lab[64];
                    snprintf(lab, sizeof lab, "Policy Identifier #%d", ++n);
                    cv_add_str_sub(arr, lab, oidstr);
                    const uint8_t *qct; CFIndex qcl;
                    if (!rd_expect(&pi, 0x30, &qct, &qcl, &wh, &wl)) continue;
                    Cur quals = { qct, qct + qcl };
                    int qt; const uint8_t *qb; CFIndex qbl;
                    while (rd_tlv(&quals, &qt, &qb, &qbl, &wh, &wl)) {
                        if (qt != 0x30) continue;
                        Cur qi = { qb, qb + qbl };
                        const uint8_t *qot; CFIndex qol;
                        if (!rd_expect(&qi, 0x06, &qot, &qol, &wh, &wl)) continue;
                        char qoid[96];
                        oid_to_string(qot, qol, qoid, sizeof qoid);
                        snprintf(lab, sizeof lab, "Policy Qualifier #%d", ++qn);
                        cv_add_str_sub(arr, lab, qoid);
                        int vt; const uint8_t *vb; CFIndex vbl;
                        if (!rd_tlv(&qi, &vt, &vb, &vbl, &wh, &wl)) continue;
                        if (!strcmp(qoid, "1.3.6.1.5.5.7.2.1")) {
                            CFURLRef u = CFURLCreateWithBytes(kCFAllocatorDefault, vb, vbl, kCFStringEncodingUTF8, NULL);
                            if (u) { cv_add_sub(arr, "CPS URI", kSecPropertyTypeURL, u); CFRelease(u); }
                        } else if (!strcmp(qoid, "1.3.6.1.5.5.7.2.2") && vt == 0x30) {
                            Cur un = { vb, vb + vbl };
                            int ut; const uint8_t *ub; CFIndex ubl;
                            while (rd_tlv(&un, &ut, &ub, &ubl, &wh, &wl)) {
                                if (ut == 0x30) {
                                    Cur nr = { ub, ub + ubl };
                                    int nt; const uint8_t *nb; CFIndex nbl;
                                    bool firstNum = true;
                                    char numbuf[256];
                                    numbuf[0] = 0;
                                    while (rd_tlv(&nr, &nt, &nb, &nbl, &wh, &wl)) {
                                        if (nt == 0x30) {
                                            int it; const uint8_t *ib; CFIndex ibl;
                                            Cur nums = { nb, nb + nbl };
                                            while (rd_tlv(&nums, &it, &ib, &ibl, &wh, &wl)) {
                                                if (it != 0x02) continue;
                                                CFStringRef ns = cv_der_int_string(ib, ibl);
                                                char tmp[32] = {0};
                                                if (ns) CFStringGetCString(ns, tmp, sizeof tmp, kCFStringEncodingUTF8);
                                                if (ns) CFRelease(ns);
                                                if (!firstNum) strncat(numbuf, ", ", sizeof numbuf - strlen(numbuf) - 1);
                                                strncat(numbuf, tmp, sizeof numbuf - strlen(numbuf) - 1);
                                                firstNum = false;
                                            }
                                            if (numbuf[0]) cv_add_str_sub(arr, "Notice Numbers", numbuf);
                                        } else {
                                            CFStringRef vs = dn_value_to_string(nt, nb, nbl);
                                            if (vs) { cv_add_sub(arr, "Organization", kSecPropertyTypeString, vs); CFRelease(vs); }
                                        }
                                    }
                                } else {
                                    CFStringRef vs = dn_value_to_string(ut, ub, ubl);
                                    if (vs) { cv_add_sub(arr, "Explicit Text", kSecPropertyTypeString, vs); CFRelease(vs); }
                                }
                            }
                        }
                    }
                }
            }
        } else if (!strcmp(e->oidstr, "2.5.29.36") && e->val) {
            Cur vc = { e->val, e->val + e->vallen };
            const uint8_t *sct; CFIndex scl;
            if (rd_expect(&vc, 0x30, &sct, &scl, &wh, &wl)) {
                Cur pc = { sct, sct + scl };
                int pt; const uint8_t *pb; CFIndex pbl;
                while (rd_tlv(&pc, &pt, &pb, &pbl, &wh, &wl)) {
                    const char *lab = pt == 0x80 ? "Require Explicit Policy" : pt == 0x81 ? "Inhibit Policy Mapping" : NULL;
                    if (!lab) continue;
                    CFStringRef ns = cv_der_int_string(pb, pbl);
                    if (ns) { cv_add_sub(arr, lab, kSecPropertyTypeString, ns); CFRelease(ns); }
                }
            }
        } else if (!strcmp(e->oidstr, "2.5.29.30") && e->val) {
            Cur vc = { e->val, e->val + e->vallen };
            const uint8_t *sct; CFIndex scl;
            if (rd_expect(&vc, 0x30, &sct, &scl, &wh, &wl)) {
                Cur nc = { sct, sct + scl };
                int nt; const uint8_t *nb; CFIndex nbl;
                while (rd_tlv(&nc, &nt, &nb, &nbl, &wh, &wl)) {
                    const char *lab = nt == 0xa0 ? "Permitted Subtree General Name" : nt == 0xa1 ? "Excluded Subtree General Name" : NULL;
                    if (!lab) continue;
                    Cur subs = { nb, nb + nbl };
                    int st; const uint8_t *sb; CFIndex sbl;
                    while (rd_tlv(&subs, &st, &sb, &sbl, &wh, &wl)) {
                        if (st != 0x30) continue;
                        CFMutableArrayRef sub = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
                        if (!sub) continue;
                        Cur gst = { sb, sb + sbl };
                        int gt; const uint8_t *gb; CFIndex gbl;
                        if (rd_tlv(&gst, &gt, &gb, &gbl, &wh, &wl)) cv_add_general_name(sub, gt, gb, gbl, true);
                        cv_add_sub(arr, lab, kSecPropertyTypeSection, sub);
                        CFRelease(sub);
                    }
                }
            }
        } else if (e->val) {
            CFDataRef d = CFDataCreate(kCFAllocatorDefault, e->val, e->vallen);
            if (d) { cv_add_sub(arr, "Unparsed Data", kSecPropertyTypeData, d); CFRelease(d); }
        }
        cv_add_entry(result, keys, e->oidstr, e->oidstr, kSecPropertyTypeSection, arr);
        CFRelease(arr);
    }
    if (cv_key_wanted(keys, "Fingerprints")) {
        CFMutableArrayRef arr = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        if (arr) {
            uint8_t md[32];
            if (CC_SHA256(der, (uint32_t)derLen, md) != NULL) {
                CFDataRef d = CFDataCreate(kCFAllocatorDefault, md, 32);
                if (d) { cv_add_sub(arr, "SHA-256", kSecPropertyTypeData, d); CFRelease(d); }
            }
            if (CC_SHA1(der, (uint32_t)derLen, md) != NULL) {
                CFDataRef d = CFDataCreate(kCFAllocatorDefault, md, 20);
                if (d) { cv_add_sub(arr, "SHA-1", kSecPropertyTypeData, d); CFRelease(d); }
            }
            cv_add_entry(result, keys, "Fingerprints", "Fingerprints", kSecPropertyTypeSection, arr);
            CFRelease(arr);
        }
    }
    if (cv_key_wanted(keys, "2.5.29.24")) {
        int64_t now = (int64_t)(CFAbsoluteTimeGetCurrent() + kCFAbsoluteTimeIntervalSince1970);
        const char *keystr = "2.5.29.24";
        const char *label = "Expires";
        int64_t when = cert->notAfter;
        if (cert->notAfter < now) { keystr = "Expired"; label = "Expired"; }
        else if (cert->notBefore > now) { keystr = "Valid from"; label = "Valid from"; when = cert->notBefore; }
        CFDateRef d = CFDateCreate(kCFAllocatorDefault, (CFAbsoluteTime)when - kCFAbsoluteTimeIntervalSince1970);
        if (d) { cv_add_entry(result, NULL, keystr, label, kSecPropertyTypeDate, d); CFRelease(d); }
    }
    return result;
}


static const uint8_t OID_SKID[] = {0x55,0x1d,0x0e};
static const uint8_t OID_SCT[] = {0x2b,0x06,0x01,0x04,0x01,0xd6,0x79,0x02,0x04,0x02};

static CFIndex der_len_encode(uint8_t *out, CFIndex len) {
    if (len < 0x80) { out[0] = (uint8_t)len; return 1; }
    uint8_t tmp[8];
    int n = 0;
    CFIndex v = len;
    while (v) { tmp[n++] = (uint8_t)(v & 0xff); v >>= 8; }
    out[0] = (uint8_t)(0x80 | n);
    for (int i = 0; i < n; i++) out[1 + i] = tmp[n - 1 - i];
    return 1 + n;
}

static void append_tlv(CFMutableDataRef out, int tag, const uint8_t *content, CFIndex clen) {
    uint8_t hdr[10];
    CFIndex hl = 0;
    hdr[hl++] = (uint8_t)tag;
    hl += der_len_encode(hdr + hl, clen);
    CFDataAppendBytes(out, hdr, hl);
    if (clen) CFDataAppendBytes(out, content, clen);
}

static CFIndex normalize_printable(uint8_t *buf, const uint8_t *src, CFIndex len) {
    CFIndex o = 0;
    bool lastBlank = false;
    for (CFIndex i = 0; i < len; i++) {
        uint8_t ch = src[i];
        if (ch == ' ' || ch == '\t') {
            if (lastBlank || o == 0) continue;
            buf[o++] = ' ';
            lastBlank = true;
        } else {
            lastBlank = false;
            buf[o++] = (ch >= 'a' && ch <= 'z') ? (uint8_t)(ch - 'a' + 'A') : ch;
        }
    }
    if (o > 0 && buf[o - 1] == ' ') o--;
    return o;
}

CFDataRef sec_name_normalized_content(const uint8_t *name, CFIndex len) {
    Cur top = { name, name + len };
    int tag; const uint8_t *ct; CFIndex cl; const uint8_t *wh; CFIndex wl;
    if (!rd_expect(&top, 0x30, &ct, &cl, &wh, &wl)) return NULL;
    CFMutableDataRef out = CFDataCreateMutable(kCFAllocatorDefault, 0);
    if (!out) return NULL;
    Cur rdns = { ct, ct + cl };
    while (rd_tlv(&rdns, &tag, &ct, &cl, &wh, &wl)) {
        if (tag != 0x31) { CFRelease(out); return NULL; }
        CFMutableDataRef setc = CFDataCreateMutable(kCFAllocatorDefault, 0);
        Cur avas = { ct, ct + cl };
        int at; const uint8_t *ac; CFIndex al; const uint8_t *aw; CFIndex awl;
        while (rd_tlv(&avas, &at, &ac, &al, &aw, &awl)) {
            if (at != 0x30) { CFRelease(setc); CFRelease(out); return NULL; }
            Cur ava = { ac, ac + al };
            const uint8_t *oid; CFIndex oidl; const uint8_t *ow; CFIndex owl;
            if (!rd_expect(&ava, 0x06, &oid, &oidl, &ow, &owl)) { CFRelease(setc); CFRelease(out); return NULL; }
            int vt; const uint8_t *vc; CFIndex vl; const uint8_t *vw; CFIndex vwl;
            if (!rd_tlv(&ava, &vt, &vc, &vl, &vw, &vwl)) { CFRelease(setc); CFRelease(out); return NULL; }
            CFMutableDataRef avac = CFDataCreateMutable(kCFAllocatorDefault, 0);
            append_tlv(avac, 0x06, oid, oidl);
            if (vt == 0x13) {
                uint8_t *nb = malloc((size_t)vl + 1);
                if (!nb) { CFRelease(avac); CFRelease(setc); CFRelease(out); return NULL; }
                CFIndex nl = normalize_printable(nb, vc, vl);
                append_tlv(avac, vt, nb, nl);
                free(nb);
            } else {
                append_tlv(avac, vt, vc, vl);
            }
            append_tlv(setc, 0x30, CFDataGetBytePtr(avac), CFDataGetLength(avac));
            CFRelease(avac);
        }
        append_tlv(out, 0x31, CFDataGetBytePtr(setc), CFDataGetLength(setc));
        CFRelease(setc);
    }
    return out;
}

CFDataRef sec_name_normalized_sequence(const uint8_t *name, CFIndex len) {
    CFDataRef content = sec_name_normalized_content(name, len);
    if (!content) return NULL;
    CFMutableDataRef out = CFDataCreateMutable(kCFAllocatorDefault, 0);
    if (out) {
        append_tlv(out, 0x30, CFDataGetBytePtr(content), CFDataGetLength(content));
    }
    CFRelease(content);
    return out;
}

CFArrayRef sec_dn_copy_values(const uint8_t *name, CFIndex len, const uint8_t *oid, CFIndex oidlen) {
    CFMutableArrayRef arr = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!arr) return NULL;
    Cur top = { name, name + len };
    int tag; const uint8_t *ct; CFIndex cl; const uint8_t *wh; CFIndex wl;
    if (!rd_expect(&top, 0x30, &ct, &cl, &wh, &wl)) return arr;
    Cur rdns = { ct, ct + cl };
    while (rd_tlv(&rdns, &tag, &ct, &cl, &wh, &wl)) {
        if (tag != 0x31) continue;
        Cur avas = { ct, ct + cl };
        int at; const uint8_t *ac; CFIndex al; const uint8_t *aw; CFIndex awl;
        while (rd_tlv(&avas, &at, &ac, &al, &aw, &awl)) {
            if (at != 0x30) continue;
            Cur ava = { ac, ac + al };
            const uint8_t *ao; CFIndex aol;
            if (!rd_expect(&ava, 0x06, &ao, &aol, &wh, &wl)) continue;
            if (!oid_eq(ao, aol, oid, oidlen)) continue;
            int vt; const uint8_t *vc; CFIndex vl; const uint8_t *vw; CFIndex vwl;
            if (!rd_tlv(&ava, &vt, &vc, &vl, &vw, &vwl)) continue;
            CFStringRef s = dn_value_to_string(vt, vc, vl);
            if (s) { CFArrayAppendValue(arr, s); CFRelease(s); }
        }
    }
    return arr;
}

typedef void (*dn_ava_cb)(void *ctx, const uint8_t *oid, CFIndex oidlen,
    int tag, const uint8_t *val, CFIndex vallen);

static void sec_dn_walk(const uint8_t *name, CFIndex len, void *ctx, dn_ava_cb cb) {
    if (!name) return;
    Cur top = { name, name + len };
    int tag; const uint8_t *ct; CFIndex cl; const uint8_t *wh; CFIndex wl;
    if (!rd_expect(&top, 0x30, &ct, &cl, &wh, &wl)) return;
    Cur rdns = { ct, ct + cl };
    while (rd_tlv(&rdns, &tag, &ct, &cl, &wh, &wl)) {
        if (tag != 0x31) continue;
        Cur avas = { ct, ct + cl };
        int at; const uint8_t *ac; CFIndex al; const uint8_t *aw; CFIndex awl;
        while (rd_tlv(&avas, &at, &ac, &al, &aw, &awl)) {
            if (at != 0x30) continue;
            Cur ava = { ac, ac + al };
            const uint8_t *ao; CFIndex aol;
            if (!rd_expect(&ava, 0x06, &ao, &aol, &wh, &wl)) continue;
            int vt; const uint8_t *vc; CFIndex vl; const uint8_t *vw; CFIndex vwl;
            if (!rd_tlv(&ava, &vt, &vc, &vl, &vw, &vwl)) continue;
            cb(ctx, ao, aol, vt, vc, vl);
        }
    }
}

enum { SUM_NONE, SUM_PRINTABLE, SUM_ORG, SUM_OU, SUM_CN };

typedef struct {
    int type;
    CFStringRef summary;
    CFStringRef description;
} dn_summary;

static void dn_summary_ava(void *ctx, const uint8_t *oid, CFIndex oidlen,
    int tag, const uint8_t *val, CFIndex vallen) {
    dn_summary *s = ctx;
    int stype = SUM_PRINTABLE;
    CFStringRef str = NULL;
    if (oid_eq(oid, oidlen, OID_CN, sizeof OID_CN)) stype = SUM_CN;
    else if (oid_eq(oid, oidlen, OID_OU, sizeof OID_OU)) stype = SUM_OU;
    else if (oid_eq(oid, oidlen, OID_O, sizeof OID_O)) stype = SUM_ORG;
    else if (oid_eq(oid, oidlen, OID_DESC, sizeof OID_DESC)) {
        str = dn_value_to_string(tag, val, vallen);
        if (str) {
            if (s->description) {
                CFStringRef nd = CFStringCreateWithFormat(kCFAllocatorDefault, NULL,
                    CFSTR("%@, %@"), str, s->description);
                CFRelease(s->description);
                s->description = nd;
            } else {
                s->description = CFRetain(str);
            }
            stype = SUM_PRINTABLE;
        }
    }
    if (s->type <= stype) {
        if (!str) str = dn_value_to_string(tag, val, vallen);
        if (str) {
            if (s->type == stype && s->summary) {
                CFStringRef ns = CFStringCreateWithFormat(kCFAllocatorDefault, NULL,
                    CFSTR("%@, %@"), str, s->summary);
                CFRelease(s->summary);
                s->summary = ns;
                CFRelease(str);
            } else {
                if (s->summary) CFRelease(s->summary);
                s->summary = str;
                s->type = stype;
            }
        }
    }
}

CFStringRef SecCertificateCopySubjectSummary(SecCertificateRef cert) {
    if (!cert || !cert->subject) return NULL;
    dn_summary s = { SUM_NONE, NULL, NULL };
    sec_dn_walk(cert->subject, cert->subjectLen, &s, dn_summary_ava);
    CFStringRef result = s.summary;
    if (s.description) {
        if (s.type == SUM_CN && result) {
            CFStringRef ns = CFStringCreateWithFormat(kCFAllocatorDefault, NULL,
                CFSTR("%@ (%@)"), result, s.description);
            CFRelease(result);
            result = ns;
        }
        CFRelease(s.description);
    }
    if (!result) {
        CFArrayRef names = SecCertificateCopyRFC822Names(cert);
        if (!names) names = SecCertificateCopyDNSNames(cert);
        if (names) {
            if (CFArrayGetCount(names) > 0) {
                result = (CFStringRef)CFArrayGetValueAtIndex(names, 0);
                if (result) CFRetain(result);
            }
            CFRelease(names);
        }
    }
    return result;
}

static bool ext_oid_matches(const uint8_t *oid, CFIndex oidlen, CFTypeRef want) {
    if (!want) return false;
    if (CFGetTypeID(want) == CFDataGetTypeID()) {
        CFDataRef d = (CFDataRef)want;
        return CFDataGetLength(d) == oidlen && memcmp(CFDataGetBytePtr(d), oid, oidlen) == 0;
    }
    if (CFGetTypeID(want) == CFStringGetTypeID()) {
        char buf[128];
        if (!CFStringGetCString((CFStringRef)want, buf, sizeof buf, kCFStringEncodingUTF8)) return false;
        char ostr[128];
        oid_to_string(oid, oidlen, ostr, sizeof ostr);
        return strcmp(buf, ostr) == 0;
    }
    return false;
}

CFDataRef sec_cert_copy_extension(SecCertificateRef cert, CFTypeRef oid, bool *isCritical) {
    if (isCritical) *isCritical = false;
    if (!cert || !cert->tbs) return NULL;
    Cur top = { cert->tbs, cert->tbs + cert->tbsLen };
    const uint8_t *ct; CFIndex cl; const uint8_t *wh; CFIndex wl;
    if (!rd_expect(&top, 0x30, &ct, &cl, &wh, &wl)) return NULL;
    Cur tbs = { ct, ct + cl };
    int tag; const uint8_t *c; CFIndex l; const uint8_t *w; CFIndex twl;
    const uint8_t *exts = NULL; CFIndex extsLen = 0;
    while (rd_tlv(&tbs, &tag, &c, &l, &w, &twl)) {
        if (tag == 0xa3) { exts = c; extsLen = l; break; }
    }
    if (!exts) return NULL;
    Cur ew = { exts, exts + extsLen };
    const uint8_t *ect; CFIndex ecl;
    if (!rd_expect(&ew, 0x30, &ect, &ecl, &wh, &wl)) return NULL;
    Cur extsSeq = { ect, ect + ecl };
    while (rd_tlv(&extsSeq, &tag, &c, &l, &w, &twl)) {
        if (tag != 0x30) continue;
        Cur ext = { c, c + l };
        const uint8_t *eo; CFIndex eol;
        if (!rd_expect(&ext, 0x06, &eo, &eol, &wh, &wl)) continue;
        bool crit = false;
        const uint8_t *val = NULL; CFIndex vlen = 0;
        while (ext.p < ext.end) {
            int t2; const uint8_t *c2; CFIndex l2; const uint8_t *w2; CFIndex wl2;
            if (!rd_tlv(&ext, &t2, &c2, &l2, &w2, &wl2)) break;
            if (t2 == 0x01 && l2 >= 1) crit = c2[0] != 0;
            if (t2 == 0x04) { val = c2; vlen = l2; }
        }
        if (val && ext_oid_matches(eo, eol, oid)) {
            if (isCritical) *isCritical = crit;
            return CFDataCreate(kCFAllocatorDefault, val, vlen);
        }
    }
    return NULL;
}

CFDataRef sec_cert_copy_skid(SecCertificateRef cert) {
    CFDataRef oid = CFDataCreate(kCFAllocatorDefault, OID_SKID, sizeof OID_SKID);
    CFDataRef ext = sec_cert_copy_extension(cert, oid, NULL);
    if (oid) CFRelease(oid);
    if (!ext) return NULL;
    Cur v = { CFDataGetBytePtr(ext), CFDataGetBytePtr(ext) + CFDataGetLength(ext) };
    int tag; const uint8_t *c; CFIndex l; const uint8_t *w; CFIndex wl;
    CFDataRef out = NULL;
    if (rd_tlv(&v, &tag, &c, &l, &w, &wl) && tag == 0x04) out = CFDataCreate(kCFAllocatorDefault, c, l);
    else out = CFDataCreateCopy(kCFAllocatorDefault, ext);
    CFRelease(ext);
    return out;
}

CFDataRef sec_cert_copy_precert_tbs(SecCertificateRef cert) {
    if (!cert || !cert->tbs) return NULL;
    CFDataRef oid = CFDataCreate(kCFAllocatorDefault, OID_SCT, sizeof OID_SCT);
    CFDataRef sct = sec_cert_copy_extension(cert, oid, NULL);
    if (oid) CFRelease(oid);
    if (sct) {
        CFRelease(sct);
        sec_unimpl_once("SecCertificateCopyPrecertTBS SCT removal");
        return NULL;
    }
    return CFDataCreate(kCFAllocatorDefault, cert->tbs, cert->tbsLen);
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

CFArrayRef SecCertificateCopyDNSNames(SecCertificateRef cert) {
    if (!cert) return NULL;
    CFArrayRef san = string_array(cert->sanDns, cert->sanCount);
    if (san && CFArrayGetCount(san) > 0) return san;
    if (san) CFRelease(san);
    CFArrayRef cns = sec_dn_copy_values(cert->subject, cert->subjectLen, OID_CN, sizeof OID_CN);
    if (!cns) return NULL;
    CFMutableArrayRef a = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (a) {
        for (CFIndex i = 0; i < CFArrayGetCount(cns); i++) {
            CFStringRef s = (CFStringRef)CFArrayGetValueAtIndex(cns, i);
            if (SecFrameworkIsDNSName(s)) CFArrayAppendValue(a, s);
        }
    }
    CFRelease(cns);
    if (a && CFArrayGetCount(a) == 0) { CFRelease(a); a = NULL; }
    return a;
}

CFArrayRef SecCertificateCopyIPAddresses(SecCertificateRef cert) {
    if (!cert) return NULL;
    return string_array(cert->sanIps, cert->sanIpCount);
}

CFArrayRef SecCertificateCopyRFC822Names(SecCertificateRef cert) {
    if (!cert) return NULL;
    CFMutableArrayRef a = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!a) return NULL;
    for (int i = 0; i < cert->sanEmailCount; i++) {
        CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, cert->sanEmails[i], kCFStringEncodingUTF8);
        if (s) { CFArrayAppendValue(a, s); CFRelease(s); }
    }
    CFArrayRef subj = sec_dn_copy_values(cert->subject, cert->subjectLen, OID_EMAIL, sizeof OID_EMAIL);
    if (subj) {
        for (CFIndex i = 0; i < CFArrayGetCount(subj); i++)
            CFArrayAppendValue(a, CFArrayGetValueAtIndex(subj, i));
        CFRelease(subj);
    }
    if (CFArrayGetCount(a) == 0) { CFRelease(a); return NULL; }
    return a;
}

CFArrayRef SecCertificateCopyCommonNames(SecCertificateRef cert) {
    static const uint8_t oid[] = {0x55,0x04,0x03};
    if (!cert || !cert->subject) return NULL;
    CFArrayRef a = sec_dn_copy_values(cert->subject, cert->subjectLen, oid, sizeof oid);
    if (a && CFArrayGetCount(a) == 0) { CFRelease(a); return NULL; }
    return a;
}

CFArrayRef SecCertificateCopyOrganization(SecCertificateRef cert) {
    static const uint8_t oid[] = {0x55,0x04,0x0a};
    if (!cert || !cert->subject) return NULL;
    CFArrayRef a = sec_dn_copy_values(cert->subject, cert->subjectLen, oid, sizeof oid);
    if (a && CFArrayGetCount(a) == 0) { CFRelease(a); return NULL; }
    return a;
}

CFArrayRef SecCertificateCopyOrganizationalUnit(SecCertificateRef cert) {
    static const uint8_t oid[] = {0x55,0x04,0x0b};
    if (!cert || !cert->subject) return NULL;
    CFArrayRef a = sec_dn_copy_values(cert->subject, cert->subjectLen, oid, sizeof oid);
    if (a && CFArrayGetCount(a) == 0) { CFRelease(a); return NULL; }
    return a;
}

CFDataRef SecCertificateGetSHA1Digest(SecCertificateRef cert) {
    if (!cert || !cert->der) return NULL;
    if (!cert->sha1Digest) {
        uint8_t md[20];
        CC_SHA1(CFDataGetBytePtr(cert->der), (uint32_t)CFDataGetLength(cert->der), md);
        cert->sha1Digest = CFDataCreate(kCFAllocatorDefault, md, 20);
    }
    return cert->sha1Digest;
}

CFDataRef SecCertificateCopySHA256Digest(SecCertificateRef cert) {
    if (!cert || !cert->der) return NULL;
    uint8_t md[32];
    CC_SHA256(CFDataGetBytePtr(cert->der), (uint32_t)CFDataGetLength(cert->der), md);
    return CFDataCreate(kCFAllocatorDefault, md, 32);
}

CFDataRef SecCertificateCopyExtensionValue(SecCertificateRef cert, CFTypeRef extensionOID, bool *isCritical) {
    return sec_cert_copy_extension(cert, extensionOID, isCritical);
}

CFDataRef SecCertificateCopyPrecertTBS(SecCertificateRef cert) {
    return sec_cert_copy_precert_tbs(cert);
}

CFDataRef SecCertificateGetSubjectKeyID(SecCertificateRef cert) {
    return sec_cert_copy_skid(cert);
}

/* B35: SecCertificate keychain/preference accessors. */
extern OSStatus SecItemAdd(CFDictionaryRef attributes, CFTypeRef *result);

OSStatus SecCertificateAddToKeychain(SecCertificateRef certificate, SecKeychainRef keychain) {
    if (!certificate) return -50;
    CFMutableDictionaryRef q = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!q) return -50;
    CFDictionarySetValue(q, kSecClass, kSecClassCertificate);
    CFDictionarySetValue(q, kSecValueRef, certificate);
    if (keychain) CFDictionarySetValue(q, kSecUseKeychain, keychain);
    OSStatus st = SecItemAdd(q, NULL);
    CFRelease(q);
    return st;
}

static CFMutableDictionaryRef cert_pref_store(bool legacy) {
    static CFMutableDictionaryRef legacyStore = NULL;
    static CFMutableDictionaryRef preferredStore = NULL;
    if (legacy) {
        if (!legacyStore) legacyStore = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        return legacyStore;
    }
    if (!preferredStore) preferredStore = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    return preferredStore;
}

OSStatus SecCertificateCopyPreference(CFStringRef name, uint32_t keyUsage, SecCertificateRef *certificate) {
    if (!certificate) return 4;
    if (!name) return 4;
    CFStringRef key = CFStringCreateWithFormat(kCFAllocatorDefault, NULL, CFSTR("%@#%u"), name, (unsigned)keyUsage);
    CFMutableDictionaryRef store = cert_pref_store(true);
    CFTypeRef v = key && store ? CFDictionaryGetValue(store, key) : NULL;
    if (key) CFRelease(key);
    if (!v) return -25300;
    *certificate = (SecCertificateRef)CFRetain(v);
    return 0;
}

SecCertificateRef SecCertificateCopyPreferred(CFStringRef name, CFArrayRef keyUsage) {
    (void)keyUsage;
    if (!name) return NULL;
    CFMutableDictionaryRef store = cert_pref_store(false);
    CFTypeRef v = store ? CFDictionaryGetValue(store, name) : NULL;
    return v ? (SecCertificateRef)CFRetain(v) : NULL;
}

OSStatus SecCertificateSetPreference(SecCertificateRef certificate, CFStringRef name, uint32_t keyUsage, CFDateRef date) {
    (void)date;
    if (!name) return -50;
    CFStringRef key = CFStringCreateWithFormat(kCFAllocatorDefault, NULL, CFSTR("%@#%u"), name, (unsigned)keyUsage);
    CFMutableDictionaryRef store = key ? cert_pref_store(true) : NULL;
    OSStatus st = store ? 0 : -50;
    if (store) {
        if (!certificate) CFDictionaryRemoveValue(store, key);
        else CFDictionarySetValue(store, key, certificate);
    }
    if (key) CFRelease(key);
    return st;
}

OSStatus SecCertificateSetPreferred(SecCertificateRef certificate, CFStringRef name, CFArrayRef keyUsage) {
    (void)keyUsage;
    if (!name) return -50;
    CFMutableDictionaryRef store = cert_pref_store(false);
    if (!store) return -50;
    if (!certificate) CFDictionaryRemoveValue(store, name);
    else CFDictionarySetValue(store, name, certificate);
    return 0;
}
