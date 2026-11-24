/* ravyn-side SHA-1 implementation for the CommonCrypto digest entry points
 * that Apple's libarchive uses for XAR TOC/entry checksums.  ravynOS libsystem
 * does not ship CommonCrypto (and corecrypto is review-only licensed), so this
 * is an original, self-contained implementation of the published SHA-1
 * algorithm (FIPS 180-4), not ported Apple code.  Only the three functions
 * libarchive/ archive_digest.c calls are provided; full CommonCrypto remains
 * out of scope.
 */
#include <stdint.h>
#include <string.h>
#include <CommonCrypto/CommonDigest.h>

#define ROL32(x, n) (((x) << (n)) | ((x) >> (32 - (n))))

static void
sha1_block(CC_SHA1_CTX *c, const unsigned char *p)
{
	uint32_t w[80], a, b, cc, d, e, t;
	int i;

	for (i = 0; i < 16; i++)
		w[i] = ((uint32_t)p[4*i] << 24) | ((uint32_t)p[4*i+1] << 16) |
		       ((uint32_t)p[4*i+2] << 8) | (uint32_t)p[4*i+3];
	for (i = 16; i < 80; i++)
		w[i] = ROL32(w[i-3] ^ w[i-8] ^ w[i-14] ^ w[i-16], 1);

	a = c->h0; b = c->h1; cc = c->h2; d = c->h3; e = c->h4;
	for (i = 0; i < 80; i++) {
		if (i < 20)
			t = ((b & cc) | ((~b) & d)) + 0x5a827999U;
		else if (i < 40)
			t = (b ^ cc ^ d) + 0x6ed9eba1U;
		else if (i < 60)
			t = ((b & cc) | (b & d) | (cc & d)) + 0x8f1bbcdcU;
		else
			t = (b ^ cc ^ d) + 0xca62c1d6U;
		t += ROL32(a, 5) + e + w[i];
		e = d; d = cc; cc = ROL32(b, 30); b = a; a = t;
	}
	c->h0 += a; c->h1 += b; c->h2 += cc; c->h3 += d; c->h4 += e;
}

int
CC_SHA1_Init(CC_SHA1_CTX *c)
{
	memset(c, 0, sizeof(*c));
	c->h0 = 0x67452301U;
	c->h1 = 0xefcdab89U;
	c->h2 = 0x98badcfeU;
	c->h3 = 0x10325476U;
	c->h4 = 0xc3d2e1f0U;
	c->num = 0;
	return 1;
}

int
CC_SHA1_Update(CC_SHA1_CTX *c, const void *data, CC_LONG len)
{
	const unsigned char *p = (const unsigned char *)data;
	unsigned char *buf = (unsigned char *)c->data;
	CC_LONG bits = len << 3;
	size_t i, n;

	c->Nl += bits;
	if (c->Nl < bits)
		c->Nh++;
	c->Nh += len >> 29;

	if (c->num != 0) {
		n = 64 - (size_t)c->num;
		if (n > (size_t)len)
			n = (size_t)len;
		memcpy(buf + c->num, p, n);
		c->num += (int)n; p += n; len -= (CC_LONG)n;
		if (c->num == 64) {
			sha1_block(c, buf);
			c->num = 0;
		}
	}
	while (len >= 64) {
		sha1_block(c, p);
		p += 64; len -= 64;
	}
	if (len > 0) {
		memcpy(buf, p, (size_t)len);
		c->num = (int)len;
	}
	(void)i;
	return 1;
}

int
CC_SHA1_Final(unsigned char *md, CC_SHA1_CTX *c)
{
	unsigned char tail[128], *buf = (unsigned char *)c->data;
	size_t n, i;
	uint64_t bits;

	n = (size_t)c->num;
	memcpy(tail, buf, n);
	tail[n++] = 0x80;
	while (n % 64 != 56)
		tail[n++] = 0;
	bits = ((uint64_t)c->Nh << 32) | c->Nl;
	for (i = 0; i < 8; i++)
		tail[n++] = (unsigned char)(bits >> (56 - 8*i));
	for (i = 0; i < n; i += 64)
		sha1_block(c, tail + i);
	for (i = 0; i < 5; i++) {
		uint32_t h = (i == 0) ? c->h0 : (i == 1) ? c->h1 :
		    (i == 2) ? c->h2 : (i == 3) ? c->h3 : c->h4;
		md[4*i]   = (unsigned char)(h >> 24);
		md[4*i+1] = (unsigned char)(h >> 16);
		md[4*i+2] = (unsigned char)(h >> 8);
		md[4*i+3] = (unsigned char)h;
	}
	memset(c, 0, sizeof(*c));
	return 1;
}
