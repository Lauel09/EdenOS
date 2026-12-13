#include <errno.h>
#include <fcntl.h>
#include <libgen.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct { uint32_t h[8]; uint64_t len; uint8_t buf[64]; size_t n; } sha256_ctx;

static const uint32_t k256[64] = {
	0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
	0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
	0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
	0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
	0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
	0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
	0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
	0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
};

static uint32_t ror32(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

static void sha256_block(sha256_ctx *c, const uint8_t *p)
{
	uint32_t w[64], a, b, d, e, f, g, h, cc, t1, t2;
	int i;
	for (i = 0; i < 16; i++)
		w[i] = (uint32_t)p[i*4] << 24 | (uint32_t)p[i*4+1] << 16 | (uint32_t)p[i*4+2] << 8 | p[i*4+3];
	for (i = 16; i < 64; i++) {
		uint32_t s0 = ror32(w[i-15], 7) ^ ror32(w[i-15], 18) ^ (w[i-15] >> 3);
		uint32_t s1 = ror32(w[i-2], 17) ^ ror32(w[i-2], 19) ^ (w[i-2] >> 10);
		w[i] = w[i-16] + s0 + w[i-7] + s1;
	}
	a = c->h[0]; b = c->h[1]; cc = c->h[2]; d = c->h[3];
	e = c->h[4]; f = c->h[5]; g = c->h[6]; h = c->h[7];
	for (i = 0; i < 64; i++) {
		t1 = h + (ror32(e, 6) ^ ror32(e, 11) ^ ror32(e, 25)) + ((e & f) ^ (~e & g)) + k256[i] + w[i];
		t2 = (ror32(a, 2) ^ ror32(a, 13) ^ ror32(a, 22)) + ((a & b) ^ (a & cc) ^ (b & cc));
		h = g; g = f; f = e; e = d + t1; d = cc; cc = b; b = a; a = t1 + t2;
	}
	c->h[0] += a; c->h[1] += b; c->h[2] += cc; c->h[3] += d;
	c->h[4] += e; c->h[5] += f; c->h[6] += g; c->h[7] += h;
}

static void sha256_init(sha256_ctx *c)
{
	c->h[0] = 0x6a09e667; c->h[1] = 0xbb67ae85; c->h[2] = 0x3c6ef372; c->h[3] = 0xa54ff53a;
	c->h[4] = 0x510e527f; c->h[5] = 0x9b05688c; c->h[6] = 0x1f83d9ab; c->h[7] = 0x5be0cd19;
	c->len = 0; c->n = 0;
}

static void sha256_update(sha256_ctx *c, const void *data, size_t len)
{
	const uint8_t *p = data;
	c->len += len;
	while (len) {
		size_t k = 64 - c->n;
		if (k > len) k = len;
		memcpy(c->buf + c->n, p, k);
		c->n += k; p += k; len -= k;
		if (c->n == 64) { sha256_block(c, c->buf); c->n = 0; }
	}
}

static void sha256_final(sha256_ctx *c, uint8_t out[32])
{
	uint64_t bits = c->len * 8;
	uint8_t pad = 0x80;
	int i;
	sha256_update(c, &pad, 1);
	pad = 0;
	while (c->n != 56) sha256_update(c, &pad, 1);
	{
		uint8_t lenbuf[8];
		for (i = 0; i < 8; i++) lenbuf[i] = (uint8_t)(bits >> (56 - 8*i));
		sha256_update(c, lenbuf, 8);
	}
	for (i = 0; i < 8; i++) {
		out[i*4]   = (uint8_t)(c->h[i] >> 24);
		out[i*4+1] = (uint8_t)(c->h[i] >> 16);
		out[i*4+2] = (uint8_t)(c->h[i] >> 8);
		out[i*4+3] = (uint8_t)c->h[i];
	}
}

static void sha256(const void *data, size_t len, uint8_t out[32])
{
	sha256_ctx c;
	sha256_init(&c);
	sha256_update(&c, data, len);
	sha256_final(&c, out);
}

static void be32(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static void be64(uint8_t *p, uint64_t v) { be32(p, (uint32_t)(v >> 32)); be32(p + 4, (uint32_t)v); }
static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static uint64_t rd64(const uint8_t *p) { return (uint64_t)rd32(p) << 32 | rd32(p + 4); }
static uint32_t le32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint64_t le64(const uint8_t *p) { return le32(p) | (uint64_t)le32(p + 4) << 32; }
static void le32w(uint8_t *p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }

#define MH_MAGIC_64 0xfeedfacf
#define LC_SEGMENT_64 0x19
#define LC_UUID 0x1b
#define LC_CODE_SIGNATURE 0x1d
#define CPU_TYPE_ARM64 0x0100000c
#define CPU_TYPE_ARM64_32 0x0200000c
#define CPU_TYPE_ARM64E 0x0100000c

#define CSMAGIC_EMBEDDED_SIGNATURE 0xfade0cc0
#define CSMAGIC_CODEDIRECTORY 0xfade0c02
#define CSMAGIC_REQUIREMENTS 0xfade0c01
#define CSMAGIC_BLOBWRAPPER 0xfade0b01
#define CSSLOT_CODEDIRECTORY 0
#define CSSLOT_REQUIREMENTS 2
#define CSSLOT_SIGNATURESLOT 0x10000

#define CD_VERSION 0x20400
#define CD_FLAGS_ADHOC 0x2
#define CD_HASH_SHA256 2
#define CD_PAGE_SHIFT 14
#define CD_HDR_LEN 88

struct macho {
	uint8_t *base;
	size_t size;
	uint32_t filetype;
	uint32_t cputype;
	uint8_t uuid[16];
	int has_uuid;
	uint64_t text_vmsize;
	int has_text;
	uint32_t sig_off;
	uint32_t sig_size;
	uint8_t *sig_cmd;
};

static int parse_macho(struct macho *m, uint8_t *buf, size_t size)
{
	uint32_t ncmds, i, off;
	memset(m, 0, sizeof(*m));
	m->base = buf;
	m->size = size;
	if (size < 32 || le32(buf) != MH_MAGIC_64) return -1;
	m->cputype = le32(buf + 4);
	m->filetype = le32(buf + 12);
	ncmds = le32(buf + 16);
	off = 32;
	for (i = 0; i < ncmds; i++) {
		uint32_t cmd, cmdsize;
		if (off + 8 > size) return -1;
		cmd = le32(buf + off);
		cmdsize = le32(buf + off + 4);
		if (cmdsize < 8 || off + cmdsize > size) return -1;
		if (cmd == LC_UUID && cmdsize >= 24) {
			memcpy(m->uuid, buf + off + 8, 16);
			m->has_uuid = 1;
		} else if (cmd == LC_CODE_SIGNATURE && cmdsize >= 16) {
			m->sig_off = le32(buf + off + 8);
			m->sig_size = le32(buf + off + 12);
			m->sig_cmd = buf + off;
		} else if (cmd == LC_SEGMENT_64 && cmdsize >= 72) {
			char segname[17];
			memcpy(segname, buf + off + 8, 16);
			segname[16] = 0;
			if (strcmp(segname, "__TEXT") == 0) {
				m->text_vmsize = le64(buf + off + 32);
				m->has_text = 1;
			}
		}
		off += cmdsize;
	}
	return 0;
}

struct sigblob {
	uint8_t *cd;
	size_t cdlen;
	uint8_t *req;
	size_t reqlen;
	uint8_t *cms;
	size_t cmslen;
	uint8_t *blob;
	size_t bloblen;
};

static void hexuuid(char *out, const uint8_t uuid[16])
{
	static const char hexd[] = "0123456789abcdef";
	int i;
	memcpy(out, "55554944", 8);
	for (i = 0; i < 16; i++) {
		out[8 + 2*i] = hexd[uuid[i] >> 4];
		out[9 + 2*i] = hexd[uuid[i] & 15];
	}
	out[40] = 0;
}

static int build_signature(struct macho *m, const char *path, struct sigblob *s)
{
	char ident[512];
	char *base = strdup(path);
	char *bn = basename(base);
	char uuidhex[41];
	size_t identlen;
	uint32_t ncode, hashoff, cdlen, i, bloblen;
	uint8_t req[12] = { 0xfa, 0xde, 0x0c, 0x01, 0, 0, 0, 12, 0, 0, 0, 0 };
	uint8_t cms[8] = { 0xfa, 0xde, 0x0b, 0x01, 0, 0, 0, 8 };

	memset(s, 0, sizeof(*s));
	if (!m->has_uuid) { fprintf(stderr, "%s: no LC_UUID\n", path); free(base); return -1; }
	if (!m->has_text) { fprintf(stderr, "%s: no __TEXT segment\n", path); free(base); return -1; }
	if (m->sig_off == 0) { fprintf(stderr, "%s: no existing LC_CODE_SIGNATURE (not supported)\n", path); free(base); return -1; }
	hexuuid(uuidhex, m->uuid);
	snprintf(ident, sizeof(ident), "%s-%s", bn, uuidhex);
	identlen = strlen(ident);

	ncode = (m->sig_off + (1u << CD_PAGE_SHIFT) - 1) >> CD_PAGE_SHIFT;
	hashoff = CD_HDR_LEN + identlen + 1 + 2 * 32u;
	cdlen = hashoff + ncode * 32u;
	bloblen = 12 + 3 * 8 + cdlen + sizeof(req) + sizeof(cms);
	le32w(m->sig_cmd + 12, bloblen);

	s->cd = calloc(1, cdlen);
	s->cdlen = cdlen;
	be32(s->cd, CSMAGIC_CODEDIRECTORY);
	be32(s->cd + 4, cdlen);
	be32(s->cd + 8, CD_VERSION);
	be32(s->cd + 12, CD_FLAGS_ADHOC);
	be32(s->cd + 16, hashoff);
	be32(s->cd + 20, CD_HDR_LEN);
	be32(s->cd + 24, 2);
	be32(s->cd + 28, ncode);
	be32(s->cd + 32, m->sig_off);
	s->cd[36] = 32;
	s->cd[37] = CD_HASH_SHA256;
	s->cd[38] = 0;
	s->cd[39] = CD_PAGE_SHIFT;
	memcpy(s->cd + CD_HDR_LEN, ident, identlen);
	sha256(req, sizeof(req), s->cd + hashoff - 64);
	memset(s->cd + hashoff - 32, 0, 32);
	for (i = 0; i < ncode; i++) {
		size_t start = (size_t)i << CD_PAGE_SHIFT;
		size_t len = m->sig_off - start;
		if (len > (1u << CD_PAGE_SHIFT)) len = 1u << CD_PAGE_SHIFT;
		sha256(m->base + start, len, s->cd + hashoff + i * 32u);
	}
	be32(s->cd + 40, 0);
	be32(s->cd + 44, 0);
	be32(s->cd + 48, 0);
	be32(s->cd + 52, 0);
	be64(s->cd + 56, 0);
	be64(s->cd + 64, 0);
	be64(s->cd + 72, m->text_vmsize);
	be64(s->cd + 80, (m->filetype == 2) ? 1 : 0);

	s->req = malloc(sizeof(req)); memcpy(s->req, req, sizeof(req)); s->reqlen = sizeof(req);
	s->cms = malloc(sizeof(cms)); memcpy(s->cms, cms, sizeof(cms)); s->cmslen = sizeof(cms);
	s->bloblen = bloblen;
	s->blob = calloc(1, s->bloblen);
	be32(s->blob, CSMAGIC_EMBEDDED_SIGNATURE);
	be32(s->blob + 4, (uint32_t)s->bloblen);
	be32(s->blob + 8, 3);
	be32(s->blob + 12, CSSLOT_CODEDIRECTORY);
	be32(s->blob + 16, 12 + 3 * 8);
	be32(s->blob + 20, CSSLOT_REQUIREMENTS);
	be32(s->blob + 24, 12 + 3 * 8 + cdlen);
	be32(s->blob + 28, CSSLOT_SIGNATURESLOT);
	be32(s->blob + 32, 12 + 3 * 8 + cdlen + s->reqlen);
	memcpy(s->blob + 36, s->cd, cdlen);
	memcpy(s->blob + 36 + cdlen, s->req, s->reqlen);
	memcpy(s->blob + 36 + cdlen + s->reqlen, s->cms, s->cmslen);
	free(base);
	return 0;
}

static int do_sign(const char *path)
{
	int fd = open(path, O_RDWR);
	struct stat st;
	uint8_t *buf;
	struct macho m;
	struct sigblob s;
	int rc = 0;

	if (fd < 0) { fprintf(stderr, "%s: %s\n", path, strerror(errno)); return 1; }
	if (fstat(fd, &st) != 0) { close(fd); return 1; }
	buf = mmap(NULL, (size_t)st.st_size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (buf == MAP_FAILED) { close(fd); return 1; }
	if (parse_macho(&m, buf, (size_t)st.st_size) != 0) {
		fprintf(stderr, "%s: not a supported Mach-O\n", path); munmap(buf, (size_t)st.st_size); close(fd); return 1;
	}
	if (m.sig_off == 0) {
		fprintf(stderr, "%s: no existing LC_CODE_SIGNATURE (not supported)\n", path);
		munmap(buf, (size_t)st.st_size); close(fd); return 1;
	}
	if (m.sig_size)
		fprintf(stderr, "%s: replacing existing signature\n", path);
	if (build_signature(&m, path, &s) != 0) {
		munmap(buf, (size_t)st.st_size); close(fd); return 1;
	}
	if ((size_t)m.sig_off + s.bloblen > (size_t)st.st_size) {
		fprintf(stderr, "%s: signature does not fit\n", path);
		rc = 1;
	} else {
		memcpy(buf + m.sig_off, s.blob, s.bloblen);
		msync(buf, (size_t)st.st_size, MS_SYNC);
	}
	free(s.cd); free(s.req); free(s.cms); free(s.blob);
	munmap(buf, (size_t)st.st_size);
	close(fd);
	return rc;
}

static int do_verify(const char *path, int display)
{
	int fd = open(path, O_RDONLY);
	struct stat st;
	uint8_t *buf;
	struct macho m;
	const uint8_t *sb, *cd;
	uint32_t sbcount, i, nspecial, ncode, hashoff, identoff, codelimit, page;
	uint8_t hsize;

	if (fd < 0) { fprintf(stderr, "%s: %s\n", path, strerror(errno)); return 1; }
	if (fstat(fd, &st) != 0) { close(fd); return 1; }
	buf = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
	if (buf == MAP_FAILED) { close(fd); return 1; }
	if (parse_macho(&m, buf, (size_t)st.st_size) != 0 || m.sig_off == 0) {
		fprintf(stderr, "%s: code object is not signed at all\n", path);
		munmap(buf, (size_t)st.st_size); close(fd); return 1;
	}
	sb = buf + m.sig_off;
	if (rd32(sb) != CSMAGIC_EMBEDDED_SIGNATURE || m.sig_off + rd32(sb + 4) > st.st_size) {
		fprintf(stderr, "%s: invalid signature\n", path);
		munmap(buf, (size_t)st.st_size); close(fd); return 1;
	}
	sbcount = rd32(sb + 8);
	cd = NULL;
	for (i = 0; i < sbcount; i++) {
		uint32_t typ = rd32(sb + 12 + 8*i);
		uint32_t off = rd32(sb + 16 + 8*i);
		if (typ == CSSLOT_CODEDIRECTORY) cd = sb + off;
	}
	if (!cd || rd32(cd) != CSMAGIC_CODEDIRECTORY) {
		fprintf(stderr, "%s: invalid signature\n", path);
		munmap(buf, (size_t)st.st_size); close(fd); return 1;
	}
	hashoff = rd32(cd + 16);
	identoff = rd32(cd + 20);
	nspecial = rd32(cd + 24);
	ncode = rd32(cd + 28);
	codelimit = rd32(cd + 32);
	hsize = cd[36];
	page = cd[39];
	if (codelimit != m.sig_off || hsize != 32 || page > 30) {
		fprintf(stderr, "%s: invalid signature\n", path);
		munmap(buf, (size_t)st.st_size); close(fd); return 1;
	}
	for (i = 0; i < ncode; i++) {
		size_t start = (size_t)i << page;
		size_t len = codelimit - start;
		uint8_t h[32];
		if (len > (1u << page)) len = 1u << page;
		sha256(buf + start, len, h);
		if (memcmp(h, cd + hashoff + i * 32u, 32) != 0) {
			fprintf(stderr, "%s: invalid signature (code or signature have been modified)\n", path);
			munmap(buf, (size_t)st.st_size); close(fd); return 1;
		}
	}
	if (nspecial > 0) {
		uint8_t h[32];
		uint32_t reqoff = 0, reqlen = 0;
		for (i = 0; i < sbcount; i++) {
			if (rd32(sb + 12 + 8*i) == CSSLOT_REQUIREMENTS) {
				reqoff = rd32(sb + 16 + 8*i);
				reqlen = rd32(sb + reqoff + 4);
			}
		}
		sha256(sb + reqoff, reqlen, h);
		if (memcmp(h, cd + hashoff - 64u, 32) != 0) {
			fprintf(stderr, "%s: invalid signature\n", path);
			munmap(buf, (size_t)st.st_size); close(fd); return 1;
		}
	}
	if (display) {
		char ident[512];
		size_t il = 0;
		while (cd[identoff + il] && il < sizeof(ident) - 1) { ident[il] = cd[identoff + il]; il++; }
		ident[il] = 0;
		fprintf(stderr, "Executable=%s\n", path);
		fprintf(stderr, "Identifier=%s\n", ident);
		fprintf(stderr, "Format=Mach-O thin (%s)\n",
			m.cputype == CPU_TYPE_ARM64 ? "arm64" : "unknown");
		fprintf(stderr, "CodeDirectory v=%x size=%u flags=0x%x(adhoc) hashes=%u+%u location=embedded\n",
			rd32(cd + 8), rd32(cd + 4), rd32(cd + 12), ncode, nspecial);
		fprintf(stderr, "Signature=adhoc\n");
		fprintf(stderr, "TeamIdentifier=not set\n");
	}
	munmap(buf, (size_t)st.st_size);
	close(fd);
	return 0;
}

int main(int argc, char **argv)
{
	int sign = 0, verify = 0, display = 0, force = 0, ch;
	const char *ident = NULL;
	const char *path = NULL;
	while ((ch = getopt(argc, argv, "s:fvd")) != -1) {
		switch (ch) {
		case 's': sign = 1; ident = optarg; break;
		case 'v': verify = 1; break;
		case 'd': display = 1; break;
		case 'f': force = 1; break;
		default: return 2;
		}
	}
	(void)force;
	if (optind < argc) path = argv[optind];
	if (!path) { fprintf(stderr, "usage: codesign -s - | -v | -dv path\n"); return 2; }
	if (sign) {
		if (!ident || strcmp(ident, "-") != 0) {
			fprintf(stderr, "codesign: only ad-hoc signing (-s -) is supported\n");
			return 1;
		}
		return do_sign(path);
	}
	if (verify || display)
		return do_verify(path, display);
	fprintf(stderr, "codesign: nothing to do\n");
	return 2;
}
