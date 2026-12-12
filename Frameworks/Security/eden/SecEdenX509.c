#include "SecEden.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

unsigned char *CC_SHA1(const void *data, uint32_t len, unsigned char *md);
unsigned char *CC_SHA256(const void *data, uint32_t len, unsigned char *md);
unsigned char *CC_SHA384(const void *data, uint32_t len, unsigned char *md);
unsigned char *CC_SHA512(const void *data, uint32_t len, unsigned char *md);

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
static const uint8_t OID_SAN[] = {0x55,0x1d,0x11};
static const uint8_t OID_CN[] = {0x55,0x04,0x03};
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
        } else if (oid_eq(oid, oidlen, OID_SAN, sizeof OID_SAN)) {
            Cur san = { val, val + vallen };
            const uint8_t *sct; CFIndex scl; const uint8_t *sw; CFIndex swl;
            if (rd_expect(&san, 0x30, &sct, &scl, &sw, &swl)) {
                Cur ic = { sct, sct + scl };
                int t3; const uint8_t *c3; CFIndex l3; const uint8_t *w4; CFIndex wl4;
                while (rd_tlv(&ic, &t3, &c3, &l3, &w4, &wl4)) {
                    if (t3 != 0x82 || l3 == 0) continue;
                    char *s = malloc(l3 + 1);
                    if (!s) continue;
                    memcpy(s, c3, l3); s[l3] = 0;
                    char **nl = realloc(cert->sanDns, sizeof(char*) * (cert->sanCount + 1));
                    if (!nl) { free(s); continue; }
                    cert->sanDns = nl;
                    cert->sanDns[cert->sanCount++] = s;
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
