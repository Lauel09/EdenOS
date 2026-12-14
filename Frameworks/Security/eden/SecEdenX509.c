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
static const uint8_t OID_EKU[] = {0x55,0x1d,0x25};
static const uint8_t OID_EKU_SERVER[] = {0x2b,0x06,0x01,0x05,0x05,0x07,0x03,0x01};
static const uint8_t OID_EKU_CLIENT[] = {0x2b,0x06,0x01,0x05,0x05,0x07,0x03,0x02};
static const uint8_t OID_EKU_CODE[] = {0x2b,0x06,0x01,0x05,0x05,0x07,0x03,0x03};
static const uint8_t OID_EKU_EMAIL[] = {0x2b,0x06,0x01,0x05,0x05,0x07,0x03,0x04};
static const uint8_t OID_EKU_TIME[] = {0x2b,0x06,0x01,0x05,0x05,0x07,0x03,0x08};
static const uint8_t OID_EKU_OCSP[] = {0x2b,0x06,0x01,0x05,0x05,0x07,0x03,0x09};
static const uint8_t OID_EKU_ANY[] = {0x55,0x1d,0x25,0x00};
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
                            uint16_t g[8];
                            for (int k = 0; k < 8; k++) g[k] = (uint16_t)((c3[2 * k] << 8) | c3[2 * k + 1]);
                            int best = -1, blen = 0, cur = -1, clen2 = 0;
                            for (int k = 0; k < 8; k++) {
                                if (g[k] == 0) { if (cur < 0) { cur = k; clen2 = 1; } else clen2++; if (clen2 > blen) { blen = clen2; best = cur; } }
                                else cur = -1;
                            }
                            if (blen < 2) best = -1;
                            char *w = s;
                            for (int k = 0; k < 8;) {
                                if (k == best) { *w++ = ':'; if (k == 0) *w++ = ':'; k += blen; if (k >= 8) break; continue; }
                                if (w != s && w[-1] != ':') *w++ = ':';
                                w += sprintf(w, "%x", g[k]);
                                k++;
                            }
                            if (best >= 0 && best + blen == 8 && (w == s + 1 || w[-1] != ':')) *w++ = ':';
                            *w = 0;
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

CFDictionaryRef SecCertificateCopyValues(SecCertificateRef cert, CFArrayRef keys, CFErrorRef *error) {
    if (error) *error = NULL;
    if (!cert || !cert->subject || !cert->subjectLen) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, -50, NULL);
        return NULL;
    }
    CFMutableDictionaryRef result = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!result) return NULL;
    Cur top = { cert->subject, cert->subject + cert->subjectLen };
    const uint8_t *sct; CFIndex scl; const uint8_t *wh; CFIndex wl;
    if (!rd_expect(&top, 0x30, &sct, &scl, &wh, &wl)) return result;
    Cur rdns = { sct, sct + scl };
    while (1) {
        int tag; const uint8_t *ct; CFIndex cl;
        if (!rd_tlv(&rdns, &tag, &ct, &cl, &wh, &wl)) break;
        if (tag != 0x31 && tag != 0x30) continue;
        Cur setc = { ct, ct + cl };
        while (1) {
            int t2; const uint8_t *c2; CFIndex l2;
            if (!rd_tlv(&setc, &t2, &c2, &l2, &wh, &wl)) break;
            if (t2 != 0x30) continue;
            Cur ava = { c2, c2 + l2 };
            const uint8_t *oidb; CFIndex oidl;
            if (!rd_expect(&ava, 0x06, &oidb, &oidl, &wh, &wl)) continue;
            int vtag; const uint8_t *vb; CFIndex vbl;
            if (!rd_tlv(&ava, &vtag, &vb, &vbl, &wh, &wl)) continue;
            char oidstr[64];
            oid_to_string(oidb, oidl, oidstr, sizeof oidstr);
            if (keys) {
                bool wanted = false;
                for (CFIndex ki = 0; ki < CFArrayGetCount(keys); ki++) {
                    CFTypeRef kv = CFArrayGetValueAtIndex(keys, ki);
                    if (kv && CFGetTypeID(kv) == CFStringGetTypeID()) {
                        char kb[64];
                        if (CFStringGetCString(kv, kb, sizeof kb, kCFStringEncodingUTF8) && strcmp(kb, oidstr) == 0) wanted = true;
                    }
                }
                if (!wanted) continue;
            }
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
            CFArrayAppendValue(vals, vstr);
            CFRelease(vstr);
            const char *label = dn_label_for_oid(oidstr);
            CFStringRef lab = CFStringCreateWithCString(kCFAllocatorDefault, label, kCFStringEncodingUTF8);
            CFMutableDictionaryRef entry = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            if (entry && lab) {
                CFDictionarySetValue(entry, kSecPropertyKeyValue, vals);
                CFDictionarySetValue(entry, kSecPropertyKeyLabel, lab);
                CFDictionarySetValue(entry, kSecPropertyKeyLocalizedLabel, lab);
                CFDictionarySetValue(entry, kSecPropertyKeyType, kSecPropertyTypeArray);
                if (kstr) CFDictionarySetValue(result, kstr, entry);
            }
            if (entry) CFRelease(entry);
            if (lab) CFRelease(lab);
            CFRelease(vals);
            if (kstr) CFRelease(kstr);
        }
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
    return string_array(cert->sanDns, cert->sanCount);
}

CFArrayRef SecCertificateCopyIPAddresses(SecCertificateRef cert) {
    if (!cert) return NULL;
    return string_array(cert->sanIps, cert->sanIpCount);
}

CFArrayRef SecCertificateCopyRFC822Names(SecCertificateRef cert) {
    if (!cert) return NULL;
    return string_array(cert->sanEmails, cert->sanEmailCount);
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

OSStatus SecCertificateCopyPreference(CFStringRef name, uint32_t keyUsage, SecCertificateRef *certificate) {
    (void)name; (void)keyUsage;
    if (certificate) *certificate = NULL;
    sec_unimpl_once("SecCertificateCopyPreference");
    return -25300;
}

SecCertificateRef SecCertificateCopyPreferred(CFStringRef name, CFArrayRef keyUsage) {
    SecCertificateRef c = NULL;
    if (SecCertificateCopyPreference(name, 0, &c) != 0) return NULL;
    (void)keyUsage;
    return c;
}

OSStatus SecCertificateSetPreference(SecCertificateRef certificate, CFStringRef name, uint32_t keyUsage, CFDateRef date) {
    (void)certificate; (void)name; (void)keyUsage; (void)date;
    sec_unimpl_once("SecCertificateSetPreference");
    return -4;
}

OSStatus SecCertificateSetPreferred(SecCertificateRef certificate, CFStringRef name, CFArrayRef keyUsage) {
    (void)keyUsage;
    return SecCertificateSetPreference(certificate, name, 0, NULL);
}
