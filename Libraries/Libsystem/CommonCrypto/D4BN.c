/*
 * D4BN.c - clean-room bignum (sprint 11 D4).  Ravyn-original implementation;
 * no corecrypto / OpenSSL / Apple code is read, copied, compiled or linked.
 * Standards: FIPS 186-5 (Miller-Rabin), RFC 8017, SEC 1, RFC 3526.
 * Montgomery CIOS: Koec, IEEE Micro 16(6), 1996.
 */
#include "D4BN.h"
#include <stdlib.h>
#include <string.h>

extern int CCRandomGenerateBytes(void *bytes, size_t count);

static void norm(d4bn *a) {
    while (a->used > 0 && a->v[a->used - 1] == 0) a->used--;
    if (a->used == 0) a->neg = 0;
}

void d4bn_zero(d4bn *a) { memset(a, 0, sizeof *a); }
void d4bn_set_u32(d4bn *a, uint32_t n) {
    d4bn_zero(a); a->v[0] = n; a->used = n ? 1 : 0;
}
void d4bn_copy(d4bn *r, const d4bn *a) {
    if (r != a) memcpy(r, a, sizeof *a);
}
void d4bn_abs(d4bn *r, const d4bn *a) { d4bn_copy(r, a); r->neg = 0; }
void d4bn_neg(d4bn *a) { if (a->used) a->neg = !a->neg; }

void d4bn_from_be(d4bn *a, const unsigned char *p, size_t n) {
    d4bn_zero(a);
    while (n && !*p) { p++; n--; }
    a->used = (int)((n + 3) / 4);
    if (a->used > D4BN_LIMBS) a->used = D4BN_LIMBS;
    for (size_t i = 0; i < n; i++) {
        size_t pos = n - 1 - i;
        if (pos / 4 < (size_t)D4BN_LIMBS)
            a->v[pos / 4] |= (uint32_t)p[i] << (8 * (pos % 4));
    }
    norm(a);
}
void d4bn_to_be(const d4bn *a, unsigned char *out, size_t len) {
    memset(out, 0, len);
    for (int i = 0; i < a->used; i++) {
        uint32_t w = a->v[i];
        for (int j = 0; j < 4; j++) {
            size_t pos = (size_t)i * 4 + j;
            if (pos >= len) break;
            out[len - 1 - pos] = (unsigned char)(w >> (8 * j));
        }
    }
}
int d4bn_is_zero(const d4bn *a) { return a->used == 0; }
int d4bn_is_odd(const d4bn *a) { return a->used ? (a->v[0] & 1) : 0; }
int d4bn_cmp(const d4bn *a, const d4bn *b) {
    if (a->neg != b->neg) return a->neg ? -1 : 1;
    if (a->used != b->used) return a->used < b->used ? -1 : 1;
    for (int i = a->used - 1; i >= 0; i--)
        if (a->v[i] != b->v[i]) return a->v[i] < b->v[i] ? -1 : 1;
    return 0;
}
int d4bn_cmp_u32(const d4bn *a, uint32_t n) {
    d4bn t; d4bn_set_u32(&t, n); return d4bn_cmp(a, &t);
}
int d4bn_bitlen(const d4bn *a) {
    if (!a->used) return 0;
    uint32_t t = a->v[a->used - 1];
    int b = 0;
    while (t) { b++; t >>= 1; }
    return (a->used - 1) * 32 + b;
}
int d4bn_bytelen(const d4bn *a) { return (d4bn_bitlen(a) + 7) / 8; }
int d4bn_lsb_zero_count(const d4bn *a) {
    if (!a->used) return 0;
    int c = 0;
    for (int i = 0; i < a->used; i++) {
        uint32_t w = a->v[i];
        if (!w) { c += 32; continue; }
        while (!(w & 1)) { c++; w >>= 1; }
        return c;
    }
    return c;                        /* zero */
}

/* |a| + |b| and |a| - |b| (assumes |a| >= |b|).  Inputs are copied first:
 * callers alias r with a (e.g. the shift-subtract in d4bn_divmod). */
static void uadd(d4bn *r, const d4bn *a, const d4bn *b) {
    uint32_t av[D4BN_LIMBS], bv[D4BN_LIMBS];
    int an = a->used, bn = b->used;
    memcpy(av, a->v, (size_t)an * 4);
    memcpy(bv, b->v, (size_t)bn * 4);
    uint64_t carry = 0;
    int n = an > bn ? an : bn;
    memset(r->v, 0, sizeof r->v);
    for (int i = 0; i < n; i++) {
        uint64_t s = (uint64_t)(i < an ? av[i] : 0)
                   + (i < bn ? bv[i] : 0) + carry;
        r->v[i] = (uint32_t)s; carry = s >> 32;
    }
    r->used = n;
    if (carry && r->used < D4BN_LIMBS) r->v[r->used++] = (uint32_t)carry;
    norm(r);
}
static void usub(d4bn *r, const d4bn *a, const d4bn *b) {
    uint32_t av[D4BN_LIMBS], bv[D4BN_LIMBS];
    int an = a->used, bn = b->used;
    memcpy(av, a->v, (size_t)an * 4);
    memcpy(bv, b->v, (size_t)bn * 4);
    uint64_t borrow = 0;
    for (int i = 0; i < an; i++) {
        uint64_t s = (uint64_t)(i < bn ? bv[i] : 0) + borrow;
        uint64_t x = av[i];
        r->v[i] = (uint32_t)(x - s);
        borrow = x < s;
    }
    for (int i = an; i < D4BN_LIMBS; i++) r->v[i] = 0;
    r->used = an;
    r->neg = 0;
    norm(r);
}
void d4bn_add(d4bn *r, const d4bn *a, const d4bn *b) {
    if (a->neg == b->neg) {
        d4bn t; uadd(&t, a, b); t.neg = a->neg;
        d4bn_copy(r, &t);
    } else {
        d4bn aa, bb; d4bn_abs(&aa, a); d4bn_abs(&bb, b);
        int k = 0;
        for (int i = aa.used - 1; i >= 0; i--) if (aa.v[i] != bb.v[i]) { k = aa.v[i] < bb.v[i] ? -1 : 1; break; }
        if (aa.used != bb.used) k = aa.used < bb.used ? -1 : 1;
        d4bn t;
        if (k >= 0) { usub(&t, &aa, &bb); t.neg = a->neg; }
        else { usub(&t, &bb, &aa); t.neg = b->neg; }
        d4bn_copy(r, &t);
    }
}
void d4bn_sub(d4bn *r, const d4bn *a, const d4bn *b) {
    d4bn nb; d4bn_copy(&nb, b); d4bn_neg(&nb); d4bn_add(r, a, &nb);
}
void d4bn_add_u32(d4bn *r, const d4bn *a, uint32_t n) {
    d4bn t; d4bn_set_u32(&t, n); d4bn_add(r, a, &t);
}
void d4bn_sub_u32(d4bn *r, const d4bn *a, uint32_t n) {
    d4bn t; d4bn_set_u32(&t, n); d4bn_sub(r, a, &t);
}
void d4bn_mul(d4bn *r, const d4bn *a, const d4bn *b) {
    d4bn aa, bb;
    if (r == a) { d4bn_copy(&aa, a); a = &aa; }
    if (r == b) { d4bn_copy(&bb, b); b = &bb; }
    memset(r->v, 0, sizeof r->v);
    r->used = 0; r->neg = 0;
    if (!a->used || !b->used) return;
    for (int i = 0; i < a->used; i++) {
        uint64_t carry = 0;
        for (int j = 0; j < b->used && i + j < D4BN_LIMBS; j++) {
            uint64_t cur = (uint64_t)a->v[i] * b->v[j] + r->v[i + j] + carry;
            r->v[i + j] = (uint32_t)cur; carry = cur >> 32;
        }
        int k = i + b->used;
        while (carry && k < D4BN_LIMBS) {
            uint64_t cur = (uint64_t)r->v[k] + carry;
            r->v[k++] = (uint32_t)cur; carry = cur >> 32;
        }
    }
    r->used = a->used + b->used;
    if (r->used > D4BN_LIMBS) r->used = D4BN_LIMBS;
    norm(r);
    r->neg = a->neg ^ b->neg;
    if (!r->used) r->neg = 0;
}
void d4bn_mul_u32(d4bn *r, const d4bn *a, uint32_t n) {
    d4bn t; d4bn_set_u32(&t, n); d4bn_mul(r, a, &t);
}
void d4bn_shl(d4bn *r, const d4bn *a, unsigned bits) {
    d4bn_copy(r, a);
    if (!bits || !r->used) return;
    unsigned q = bits / 32, s = bits % 32;
    if (q) {
        for (int i = r->used - 1; i >= 0; i--) {
            if (i + q >= D4BN_LIMBS) { r->used = D4BN_LIMBS; break; }
            r->v[i + q] = r->v[i];
        }
        for (unsigned i = 0; i < q && i < (unsigned)D4BN_LIMBS; i++) r->v[i] = 0;
        r->used += (int)q;
        if (r->used > D4BN_LIMBS) r->used = D4BN_LIMBS;
    }
    if (s) {
        uint32_t carry = 0;
        for (int i = 0; i < r->used; i++) {
            uint32_t next = r->v[i] >> (32 - s);
            r->v[i] = (r->v[i] << s) | carry;
            carry = next;
        }
        if (carry && r->used < D4BN_LIMBS) r->v[r->used++] = carry;
    }
    norm(r);
}
void d4bn_shr(d4bn *r, const d4bn *a, unsigned bits) {
    d4bn_copy(r, a);
    if (!bits || !r->used) return;
    unsigned q = bits / 32, s = bits % 32;
    if (q >= (unsigned)r->used) { d4bn_zero(r); return; }
    if (q) {
        for (int i = 0; i < r->used; i++) r->v[i] = r->v[i + q];
        r->used -= (int)q;
    }
    if (s) {
        for (int i = 0; i < r->used; i++) {
            r->v[i] >>= s;
            if (i + 1 < r->used) r->v[i] |= r->v[i + 1] << (32 - s);
        }
    }
    norm(r);
}

/* Bit-at-a-time long division.  Used for setup and inverse, never per
 * modular exponentiation (that path uses Montgomery below). */
void d4bn_divmod(const d4bn *a, const d4bn *b, d4bn *q, d4bn *rem) {
    d4bn Q, R, B;
    d4bn_zero(&Q); d4bn_zero(&R);
    d4bn_abs(&B, b);
    int n = d4bn_bitlen(a);
    for (int i = n - 1; i >= 0; i--) {
        d4bn_shl(&R, &R, 1);
        if (i / 32 < a->used && (a->v[i / 32] >> (i % 32)) & 1)
            if (R.used < D4BN_LIMBS) { if (!R.used) R.used = 1; R.v[0] |= 1; }
        if (d4bn_cmp(&R, &B) >= 0) {
            usub(&R, &R, &B);
            if (i / 32 < D4BN_LIMBS) Q.v[i / 32] |= (uint32_t)1 << (i % 32);
        }
    }
    Q.used = (n + 31) / 32; if (Q.used > D4BN_LIMBS) Q.used = D4BN_LIMBS; norm(&Q);
    Q.neg = a->neg ^ b->neg; if (!Q.used) Q.neg = 0;
    if (q) d4bn_copy(q, &Q);
    if (rem) { d4bn_copy(rem, &R); rem->neg = a->neg && R.used ? 1 : 0; }
}
void d4bn_mod(d4bn *r, const d4bn *a, const d4bn *m) {
    d4bn rem; d4bn_divmod(a, m, NULL, &rem); d4bn_copy(r, &rem);
}
void d4bn_gcd(d4bn *r, const d4bn *a, const d4bn *b) {
    d4bn x, y, t;
    d4bn_abs(&x, a); d4bn_abs(&y, b);
    while (!d4bn_is_zero(&y)) {
        d4bn_mod(&t, &x, &y);
        d4bn_copy(&x, &y); d4bn_copy(&y, &t);
    }
    d4bn_copy(r, &x);
}
/* r = a^-1 mod m, using extended Euclid.  Returns 0 on success. */
int d4bn_inverse_mod(d4bn *r, const d4bn *a, const d4bn *m) {
    d4bn old_r, r_, old_s, s_, tmp, q, t1, t2;
    d4bn_mod(&old_r, a, m);
    d4bn_copy(&r_, m);
    d4bn_set_u32(&old_s, 1); d4bn_zero(&s_);
    while (!d4bn_is_zero(&r_)) {
        d4bn_divmod(&old_r, &r_, &q, &tmp);
        d4bn_mul(&t1, &q, &s_); d4bn_sub(&t2, &old_s, &t1);
        d4bn_copy(&old_s, &s_); d4bn_copy(&s_, &t2);
        d4bn_copy(&old_r, &r_); d4bn_copy(&r_, &tmp);
    }
    if (d4bn_cmp_u32(&old_r, 1)) return -1;
    d4bn_mod(r, &old_s, m);
    if (r->neg) { d4bn_add(r, r, m); }   /* normalise to [0,m) */
    return 0;
}

/* ---------------------------- Montgomery -------------------------------- */
void d4bn_mont_init(d4bn_mont *mt, const d4bn *m) {
    d4bn_copy(&mt->m, m);
    mt->nn = m->used;
    uint32_t inv = 1;
    for (int i = 0; i < 5; i++) inv *= 2u - m->v[0] * inv;   /* Newton mod 2^32 */
    mt->mprime = (uint32_t)(0u - inv);
    /* R = 2^(32*nn) mod m */
    d4bn_set_u32(&mt->r, 1);
    for (int i = 0; i < 32 * mt->nn; i++) {
        d4bn_shl(&mt->r, &mt->r, 1);
        if (d4bn_cmp(&mt->r, m) >= 0) {
            d4bn t; usub(&t, &mt->r, m); d4bn_copy(&mt->r, &t);
        }
    }
    d4bn t; d4bn_mul(&t, &mt->r, &mt->r);
    d4bn_mod(&mt->r2, &t, m);
}
void d4bn_mont_mul(d4bn *r, const d4bn *a, const d4bn *b, const d4bn_mont *mt) {
    int n = mt->nn;
    uint32_t t[D4BN_LIMBS + 2];
    memset(t, 0, sizeof t);
    for (int i = 0; i < n; i++) {
        uint64_t carry = 0;
        for (int j = 0; j < n; j++) {
            uint64_t s = (uint64_t)a->v[j] * b->v[i] + t[j] + carry;
            t[j] = (uint32_t)s; carry = s >> 32;
        }
        uint64_t s = (uint64_t)t[n] + carry;
        t[n] = (uint32_t)s; t[n + 1] += (uint32_t)(s >> 32);
        uint32_t mm = (uint32_t)((uint64_t)t[0] * mt->mprime);
        carry = 0;
        s = (uint64_t)t[0] + (uint64_t)mm * mt->m.v[0];
        t[0] = (uint32_t)s; carry = s >> 32;
        for (int j = 1; j < n; j++) {
            s = (uint64_t)t[j] + (uint64_t)mm * mt->m.v[j] + carry;
            t[j] = (uint32_t)s; carry = s >> 32;
        }
        s = (uint64_t)t[n] + carry;
        t[n] = (uint32_t)s; t[n + 1] += (uint32_t)(s >> 32);
        for (int j = 0; j <= n; j++) t[j] = t[j + 1];
        t[n + 1] = 0;
    }
    d4bn_zero(r);
    r->used = n;
    memcpy(r->v, t, (size_t)n * 4);
    if (t[n]) { if (r->used < D4BN_LIMBS) r->v[r->used++] = t[n]; }
    norm(r);
    if (d4bn_cmp(r, &mt->m) >= 0) {
        d4bn x; usub(&x, r, &mt->m); d4bn_copy(r, &x);
    }
}
void d4bn_to_mont(d4bn *r, const d4bn *a, const d4bn_mont *mt) {
    d4bn x; d4bn_mod(&x, a, &mt->m); d4bn_mont_mul(r, &x, &mt->r2, mt);
}
void d4bn_from_mont(d4bn *r, const d4bn *a, const d4bn_mont *mt) {
    d4bn one; d4bn_set_u32(&one, 1); d4bn_mont_mul(r, a, &one, mt);
}
void d4bn_mont_pow(d4bn *r, const d4bn *a, const d4bn *e, const d4bn_mont *mt) {
    d4bn acc, base, t;
    d4bn_copy(&acc, &mt->r);
    d4bn_to_mont(&base, a, mt);
    for (int i = d4bn_bitlen(e) - 1; i >= 0; i--) {
        d4bn_mont_mul(&t, &acc, &acc, mt); d4bn_copy(&acc, &t);
        if ((e->v[i / 32] >> (i % 32)) & 1) {
            d4bn_mont_mul(&t, &acc, &base, mt); d4bn_copy(&acc, &t);
        }
    }
    d4bn_from_mont(r, &acc, mt);
}
void d4bn_modexp(d4bn *r, const d4bn *a, const d4bn *e, const d4bn *m) {
    if (!m->used) { d4bn_zero(r); return; }
    if (!e->used) { d4bn one; d4bn_set_u32(&one, 1); d4bn_mod(r, &one, m); return; }
    d4bn x; d4bn_copy(&x, a); x.neg = 0; d4bn_mod(&x, &x, m);
    if ((m->v[0] & 1) == 0) {         /* even modulus: plain square-and-multiply */
        d4bn acc; d4bn_set_u32(&acc, 1);
        for (int i = d4bn_bitlen(e) - 1; i >= 0; i--) {
            d4bn t; d4bn_mul(&t, &acc, &acc); d4bn_mod(&acc, &t, m);
            if ((e->v[i / 32] >> (i % 32)) & 1) {
                d4bn_mul(&t, &acc, &x); d4bn_mod(&acc, &t, m);
            }
        }
        d4bn_copy(r, &acc); return;
    }
    d4bn_mont mt; d4bn_mont_init(&mt, m);
    d4bn t; d4bn_mont_pow(&t, &x, e, &mt); d4bn_copy(r, &t);
}

/* ------------------------- prime test / random --------------------------- */
void d4bn_rand(d4bn *a, int bits, int top, int bottom) {
    d4bn_zero(a);
    if (bits <= 0) return;
    size_t nbytes = (size_t)((bits + 7) / 8);
    unsigned char buf[D4BN_LIMBS * 4];
    if (nbytes > sizeof buf) nbytes = sizeof buf;
    if (CCRandomGenerateBytes(buf, nbytes) != 0) { d4bn_zero(a); return; }
    d4bn_from_be(a, buf, nbytes);
    unsigned extra = (unsigned)(8 * nbytes - bits);
    if (extra) d4bn_shr(a, a, extra);
    if (top) a->v[(bits - 1) / 32] |= (uint32_t)1 << ((bits - 1) % 32);
    if (bottom) a->v[0] |= 1;
    norm(a);
}
int d4bn_is_prime(const d4bn *n, int rounds) {
    if (!n->used || n->neg) return 0;
    static const uint32_t small[] = {2,3,5,7,11,13,17,19,23,29,31,37,41,43,47};
    for (size_t i = 0; i < sizeof small / sizeof small[0]; i++) {
        if (d4bn_cmp_u32(n, small[i]) == 0) return 1;
        if (d4bn_cmp_u32(n, small[i]) < 0) return 0;
    }
    d4bn nm1, d, a, x, t, q, r;
    d4bn_sub_u32(&nm1, n, 1);
    d4bn_copy(&d, &nm1);
    int s = 0;
    while (d4bn_is_odd(&d) == 0) { d4bn_shr(&q, &d, 1); d4bn_copy(&d, &q); s++; }
    d4bn_mont mt; d4bn_mont_init(&mt, n);
    for (int k = 0; k < rounds; k++) {
        d4bn_set_u32(&a, small[k % (sizeof small / sizeof small[0])]);
        d4bn_mont_pow(&x, &a, &d, &mt);
        if (d4bn_cmp_u32(&x, 1) == 0 || d4bn_cmp(&x, &nm1) == 0) continue;
        int ok = 0;
        for (int j = 1; j < s; j++) {
            d4bn_mont_mul(&t, &x, &x, &mt); d4bn_copy(&x, &t);
            if (d4bn_cmp(&x, &nm1) == 0) { ok = 1; break; }
        }
        if (!ok) return 0;
    }
    (void)q; (void)r;
    return 1;
}

/* ------------------------------- text ----------------------------------- */
static int hexval(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
void d4bn_from_hex(d4bn *a, const char *s) {
    d4bn_zero(a);
    if (!s) return;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    size_t n = strlen(s);
    if (!n) return;
    unsigned char *buf = malloc((n + 2) / 2 + 1);
    if (!buf) return;
    size_t j = 0, i = 0;
    if (n % 2) {                       /* leading single nibble */
        int v = hexval(s[0]);
        if (v < 0) { free(buf); return; }
        buf[j++] = (unsigned char)v; i = 1;
    }
    for (; i + 1 < n; i += 2) {
        int hi = hexval(s[i]), lo = hexval(s[i + 1]);
        if (hi < 0 || lo < 0) { free(buf); return; }
        buf[j++] = (unsigned char)((hi << 4) | lo);
    }
    d4bn_from_be(a, buf, j);
    free(buf);
}
char *d4bn_to_hex(const d4bn *a) {
    int n = d4bn_bitlen(a);
    char *s = malloc((size_t)(n + 8));
    if (!s) return NULL;
    if (!a->used) { s[0] = '0'; s[1] = 0; return s; }
    unsigned char *buf = malloc((size_t)(n / 8 + 2));
    if (!buf) { free(s); return NULL; }
    d4bn_to_be(a, buf, (size_t)(n / 8 + 1));
    static const char hx[] = "0123456789ABCDEF";
    int first = 0;
    while (first <= n / 8 && !buf[first]) first++;
    size_t o = 0;
    if (a->neg) s[o++] = '-';
    if (first > n / 8) { s[0] = '0'; s[1] = 0; free(buf); return s; }
    int digits = 0;
    for (int i = first; i <= n / 8; i++) {
        unsigned char byte = buf[i];
        if (digits || (byte >> 4)) { s[o++] = hx[byte >> 4]; digits = 1; }   /* minimal, upper */
        s[o++] = hx[byte & 15];
        digits = 1;
    }
    s[o] = 0;
    free(buf);
    return s;
}
void d4bn_from_dec(d4bn *a, const char *s) {
    d4bn_zero(a);
    if (!s) return;
    d4bn ten; d4bn_set_u32(&ten, 10);
    for (; *s; s++) {
        if (*s < '0' || *s > '9') return;
        d4bn t1, t2;
        d4bn_mul_u32(&t1, a, 10);
        d4bn_set_u32(&t2, (uint32_t)(*s - '0'));
        d4bn_add(&t2, &t1, &t2);
        d4bn_copy(a, &t2);
    }
}
char *d4bn_to_dec(const d4bn *a) {
    if (!a->used) { char *s = malloc(2); s[0] = '0'; s[1] = 0; return s; }
    d4bn x, q, r, ten;
    d4bn_copy(&x, a); x.neg = 0; d4bn_set_u32(&ten, 10);
    /* build digits LSB-first then reverse */
    char tmp[D4BN_BITS / 3 + 4];
    size_t n = 0;
    while (x.used) {
        d4bn_divmod(&x, &ten, &q, &r);
        tmp[n++] = (char)('0' + r.v[0]);
        d4bn_copy(&x, &q);
    }
    char *s = malloc(n + 2);
    if (!s) return NULL;
    for (size_t i = 0; i < n; i++) s[i] = tmp[n - 1 - i];
    s[n] = 0;
    return s;
}
