/*
 * D4BN.h - internal clean-room bignum for sprint-11 CommonCrypto asymmetric
 * crypto.  Ravyn-original: no corecrypto, OpenSSL or Apple source is used.
 * Sources: RFC 8017 (RSA), FIPS 186-5 (DSA/ECDSA), SEC 1, RFC 3526 (DH),
 * RFC 7748, and the public CommonCrypto SPI headers in the SDK.
 *
 * Fixed-capacity, sign-magnitude, base-2^32.  Montgomery multiplication is
 * CIOS (Koç, "Analyzing and Comparing Montgomery Multiplication Algorithms",
 * IEEE Micro 1996) with 32-bit digits.
 */
#ifndef D4BN_H
#define D4BN_H

#include <stddef.h>
#include <stdint.h>

#define D4BN_LIMBS 192              /* 6144 bits: RSA-4096, DH-1536, P-521 */
#define D4BN_BITS  (D4BN_LIMBS * 32)

typedef struct {
    uint32_t v[D4BN_LIMBS];
    int used;                        /* significant limbs, 0 == zero */
    int neg;                         /* sign-magnitude */
} d4bn;

void d4bn_zero(d4bn *a);
void d4bn_set_u32(d4bn *a, uint32_t n);
void d4bn_from_be(d4bn *a, const unsigned char *p, size_t n);
void d4bn_to_be(const d4bn *a, unsigned char *out, size_t len);
int  d4bn_is_zero(const d4bn *a);
int  d4bn_is_odd(const d4bn *a);
int  d4bn_cmp(const d4bn *a, const d4bn *b);   /* -1/0/1 */
int  d4bn_cmp_u32(const d4bn *a, uint32_t n);
int  d4bn_bitlen(const d4bn *a);
int  d4bn_bytelen(const d4bn *a);
int  d4bn_lsb_zero_count(const d4bn *a);

void d4bn_copy(d4bn *r, const d4bn *a);
void d4bn_neg(d4bn *a);
void d4bn_abs(d4bn *r, const d4bn *a);
void d4bn_add(d4bn *r, const d4bn *a, const d4bn *b);
void d4bn_sub(d4bn *r, const d4bn *a, const d4bn *b);
void d4bn_add_u32(d4bn *r, const d4bn *a, uint32_t n);
void d4bn_sub_u32(d4bn *r, const d4bn *a, uint32_t n);
void d4bn_mul(d4bn *r, const d4bn *a, const d4bn *b);
void d4bn_mul_u32(d4bn *r, const d4bn *a, uint32_t n);
void d4bn_shl(d4bn *r, const d4bn *a, unsigned bits);
void d4bn_shr(d4bn *r, const d4bn *a, unsigned bits);
void d4bn_divmod(const d4bn *a, const d4bn *b, d4bn *q, d4bn *rem);
void d4bn_mod(d4bn *r, const d4bn *a, const d4bn *m);
void d4bn_gcd(d4bn *r, const d4bn *a, const d4bn *b);
int  d4bn_inverse_mod(d4bn *r, const d4bn *a, const d4bn *m);
void d4bn_rand(d4bn *a, int bits, int top, int bottom);

/* Montgomery state for one odd modulus (all values < m, nn = m->used). */
typedef struct {
    d4bn m, r, r2;
    uint32_t mprime;                 /* -m[0]^-1 mod 2^32 */
    int nn;
} d4bn_mont;

void d4bn_mont_init(d4bn_mont *mt, const d4bn *m);
void d4bn_mont_mul(d4bn *r, const d4bn *a, const d4bn *b, const d4bn_mont *mt);
void d4bn_to_mont(d4bn *r, const d4bn *a, const d4bn_mont *mt);
void d4bn_from_mont(d4bn *r, const d4bn *a, const d4bn_mont *mt);
void d4bn_mont_pow(d4bn *r, const d4bn *a, const d4bn *e, const d4bn_mont *mt);
void d4bn_modexp(d4bn *r, const d4bn *a, const d4bn *e, const d4bn *m);

int  d4bn_is_prime(const d4bn *n, int rounds);
void d4bn_from_hex(d4bn *a, const char *s);
char *d4bn_to_hex(const d4bn *a);
void d4bn_from_dec(d4bn *a, const char *s);
char *d4bn_to_dec(const d4bn *a);

#endif
