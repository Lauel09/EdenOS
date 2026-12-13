// SPDX-License-Identifier: MPL-2.0
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "md4.h"
#include "md5.h"
#include "sha.h"
#include "sha224.h"
#include "sha256.h"
#include "sha384.h"
#include "sha512.h"

static uint32_t
md4_load32(const unsigned char *p)
{
	return ((uint32_t)p[0] | ((uint32_t)p[1] << 8) |
	    ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24));
}

static void
md4_store32(unsigned char *p, uint32_t v)
{
	p[0] = (unsigned char)v;
	p[1] = (unsigned char)(v >> 8);
	p[2] = (unsigned char)(v >> 16);
	p[3] = (unsigned char)(v >> 24);
}

#define MD4_ROTL(x, n) (((x) << (n)) | ((x) >> (32 - (n))))
#define MD4_F(x, y, z) (((x) & (y)) | (~(x) & (z)))
#define MD4_G(x, y, z) (((x) & (y)) | ((x) & (z)) | ((y) & (z)))
#define MD4_H(x, y, z) ((x) ^ (y) ^ (z))
#define MD4_R1(a, b, c, d, k, s) \
	do { (a) += MD4_F((b), (c), (d)) + (k); (a) = MD4_ROTL((a), (s)); } while (0)
#define MD4_R2(a, b, c, d, k, s) \
	do { (a) += MD4_G((b), (c), (d)) + (k) + 0x5a827999U; (a) = MD4_ROTL((a), (s)); } while (0)
#define MD4_R3(a, b, c, d, k, s) \
	do { (a) += MD4_H((b), (c), (d)) + (k) + 0x6ed9eba1U; (a) = MD4_ROTL((a), (s)); } while (0)

static void
md4_transform(CC_MD4_CTX *ctx, const unsigned char *block)
{
	uint32_t x[16], a = ctx->A, b = ctx->B, c = ctx->C, d = ctx->D;
	int i;

	for (i = 0; i < 16; i++)
		x[i] = md4_load32(block + i * 4);
	MD4_R1(a, b, c, d, x[0], 3); MD4_R1(d, a, b, c, x[1], 7);
	MD4_R1(c, d, a, b, x[2], 11); MD4_R1(b, c, d, a, x[3], 19);
	MD4_R1(a, b, c, d, x[4], 3); MD4_R1(d, a, b, c, x[5], 7);
	MD4_R1(c, d, a, b, x[6], 11); MD4_R1(b, c, d, a, x[7], 19);
	MD4_R1(a, b, c, d, x[8], 3); MD4_R1(d, a, b, c, x[9], 7);
	MD4_R1(c, d, a, b, x[10], 11); MD4_R1(b, c, d, a, x[11], 19);
	MD4_R1(a, b, c, d, x[12], 3); MD4_R1(d, a, b, c, x[13], 7);
	MD4_R1(c, d, a, b, x[14], 11); MD4_R1(b, c, d, a, x[15], 19);
	MD4_R2(a, b, c, d, x[0], 3); MD4_R2(d, a, b, c, x[4], 5);
	MD4_R2(c, d, a, b, x[8], 9); MD4_R2(b, c, d, a, x[12], 13);
	MD4_R2(a, b, c, d, x[1], 3); MD4_R2(d, a, b, c, x[5], 5);
	MD4_R2(c, d, a, b, x[9], 9); MD4_R2(b, c, d, a, x[13], 13);
	MD4_R2(a, b, c, d, x[2], 3); MD4_R2(d, a, b, c, x[6], 5);
	MD4_R2(c, d, a, b, x[10], 9); MD4_R2(b, c, d, a, x[14], 13);
	MD4_R2(a, b, c, d, x[3], 3); MD4_R2(d, a, b, c, x[7], 5);
	MD4_R2(c, d, a, b, x[11], 9); MD4_R2(b, c, d, a, x[15], 13);
	MD4_R3(a, b, c, d, x[0], 3); MD4_R3(d, a, b, c, x[8], 9);
	MD4_R3(c, d, a, b, x[4], 11); MD4_R3(b, c, d, a, x[12], 15);
	MD4_R3(a, b, c, d, x[2], 3); MD4_R3(d, a, b, c, x[10], 9);
	MD4_R3(c, d, a, b, x[6], 11); MD4_R3(b, c, d, a, x[14], 15);
	MD4_R3(a, b, c, d, x[1], 3); MD4_R3(d, a, b, c, x[9], 9);
	MD4_R3(c, d, a, b, x[5], 11); MD4_R3(b, c, d, a, x[13], 15);
	MD4_R3(a, b, c, d, x[3], 3); MD4_R3(d, a, b, c, x[11], 9);
	MD4_R3(c, d, a, b, x[7], 11); MD4_R3(b, c, d, a, x[15], 15);
	ctx->A += a;
	ctx->B += b;
	ctx->C += c;
	ctx->D += d;
}

static int
c22_md4_init(CC_MD4_CTX *ctx)
{
	ctx->A = 0x67452301U;
	ctx->B = 0xefcdab89U;
	ctx->C = 0x98badcfeU;
	ctx->D = 0x10325476U;
	ctx->Nl = 0;
	ctx->Nh = 0;
	ctx->num = 0;
	return (1);
}

static int
c22_md4_update(CC_MD4_CTX *ctx, const void *data, CC_LONG len)
{
	const unsigned char *p = data;
	uint64_t bits;
	unsigned int idx;

	bits = ((uint64_t)ctx->Nh << 32) | ctx->Nl;
	bits += (uint64_t)(uint32_t)len << 3;
	ctx->Nl = (uint32_t)bits;
	ctx->Nh = (uint32_t)(bits >> 32);
	idx = ctx->num;
	if (idx != 0) {
		unsigned int part = 64 - idx;
		if ((CC_LONG)part > len)
			part = (unsigned int)len;
		memcpy((unsigned char *)ctx->data + idx, p, part);
		p += part;
		len -= (CC_LONG)part;
		idx += part;
		if (idx == 64) {
			md4_transform(ctx, (const unsigned char *)ctx->data);
			idx = 0;
		}
	}
	while (len >= 64) {
		md4_transform(ctx, p);
		p += 64;
		len -= 64;
	}
	if (len > 0)
		memcpy((unsigned char *)ctx->data + idx, p, (size_t)len);
	ctx->num = idx + (unsigned int)len;
	return (1);
}

static int
c22_md4_final(unsigned char *md, CC_MD4_CTX *ctx)
{
	unsigned char lenbuf[8], padbyte = 0x80, zerobyte = 0;
	uint64_t bits;
	unsigned int idx = ctx->num;

	bits = ((uint64_t)ctx->Nh << 32) | ctx->Nl;
	md4_store32(lenbuf, (uint32_t)bits);
	md4_store32(lenbuf + 4, (uint32_t)(bits >> 32));
	c22_md4_update(ctx, &padbyte, 1);
	while (ctx->num != 56)
		c22_md4_update(ctx, &zerobyte, 1);
	c22_md4_update(ctx, lenbuf, 8);
	md4_store32(md, ctx->A);
	md4_store32(md + 4, ctx->B);
	md4_store32(md + 8, ctx->C);
	md4_store32(md + 12, ctx->D);
	(void)idx;
	return (1);
}

#define LIBMD_HELPERS(PREFIX, NAMEPFX, CTXTYPE, DIGESTLEN, INITFN, UPDATEFN, FINALFN) \
char *NAMEPFX##End(CTXTYPE *ctx, char *buf) \
{ \
	unsigned char digest[DIGESTLEN]; \
	static const char hex[] = "0123456789abcdef"; \
	int i; \
	FINALFN(digest, ctx); \
	if (buf == NULL) { \
		buf = malloc(2 * DIGESTLEN + 1); \
		if (buf == NULL) \
			return (NULL); \
	} \
	for (i = 0; i < DIGESTLEN; i++) { \
		buf[i + i] = hex[digest[i] >> 4]; \
		buf[i + i + 1] = hex[digest[i] & 0x0f]; \
	} \
	buf[i + i] = '\0'; \
	return (buf); \
} \
char *NAMEPFX##FdChunk(int fd, char *buf, off_t ofs, off_t len) \
{ \
	CTXTYPE ctx; \
	unsigned char buffer[16 * 1024]; \
	off_t remain, saved; \
	ssize_t nread; \
	int seekable; \
	saved = lseek(fd, 0, SEEK_CUR); \
	seekable = saved != (off_t)-1; \
	if (seekable && (ofs != 0 || len != 0) && \
	    lseek(fd, ofs, SEEK_SET) == (off_t)-1) \
		return (NULL); \
	INITFN(&ctx); \
	remain = len; \
	while (len == 0 || remain > 0) { \
		size_t want = sizeof(buffer); \
		if (len != 0 && remain < (off_t)sizeof(buffer)) \
			want = (size_t)remain; \
		nread = read(fd, buffer, want); \
		if (nread < 0) { \
			if (errno == EINTR) \
				continue; \
			if (seekable && (ofs != 0 || len != 0)) \
				(void)lseek(fd, saved, SEEK_SET); \
			return (NULL); \
		} \
		if (nread == 0) \
			break; \
		UPDATEFN(&ctx, buffer, (CC_LONG)nread); \
		if (len != 0) \
			remain -= nread; \
	} \
	if (seekable && (ofs != 0 || len != 0)) \
		(void)lseek(fd, saved, SEEK_SET); \
	return (NAMEPFX##End(&ctx, buf)); \
} \
char *NAMEPFX##Fd(int fd, char *buf) \
{ \
	return (NAMEPFX##FdChunk(fd, buf, 0, 0)); \
} \
char *NAMEPFX##FileChunk(const char *path, char *buf, off_t ofs, off_t len) \
{ \
	char *result; \
	int fd; \
	fd = open(path, O_RDONLY); \
	if (fd < 0) \
		return (NULL); \
	result = NAMEPFX##FdChunk(fd, buf, ofs, len); \
	(void)close(fd); \
	return (result); \
} \
char *NAMEPFX##File(const char *path, char *buf) \
{ \
	return (NAMEPFX##FileChunk(path, buf, 0, 0)); \
} \
char *NAMEPFX##Data(const void *data, unsigned int len, char *buf) \
{ \
	CTXTYPE ctx; \
	INITFN(&ctx); \
	UPDATEFN(&ctx, data, (CC_LONG)len); \
	return (NAMEPFX##End(&ctx, buf)); \
}

LIBMD_HELPERS(MD4, MD4, MD4_CTX, 16, c22_md4_init, c22_md4_update, c22_md4_final)
LIBMD_HELPERS(MD5, MD5, MD5_CTX, 16, CC_MD5_Init, CC_MD5_Update, CC_MD5_Final)
LIBMD_HELPERS(SHA, SHA_, SHA_CTX, 20, SHA_Init, SHA_Update, SHA_Final)
LIBMD_HELPERS(SHA1, SHA1_, SHA1_CTX, 20, CC_SHA1_Init, CC_SHA1_Update, CC_SHA1_Final)
LIBMD_HELPERS(SHA224, SHA224_, SHA224_CTX, 28, CC_SHA224_Init, CC_SHA224_Update,
    CC_SHA224_Final)
LIBMD_HELPERS(SHA256, SHA256_, SHA256_CTX, 32, CC_SHA256_Init, CC_SHA256_Update,
    CC_SHA256_Final)
LIBMD_HELPERS(SHA384, SHA384_, SHA384_CTX, 48, CC_SHA384_Init, CC_SHA384_Update,
    CC_SHA384_Final)
LIBMD_HELPERS(SHA512, SHA512_, SHA512_CTX, 64, CC_SHA512_Init, CC_SHA512_Update,
    CC_SHA512_Final)
