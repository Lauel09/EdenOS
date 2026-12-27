/*
 * Copyright (c) 2026 ravynOS.  All rights reserved.
 *
 * dirhelper(3) provider for confstr(_CS_DARWIN_USER_{DIR,TEMP_DIR,CACHE_DIR}).
 *
 * Apple: libsystem_coreservices/dirhelper.c and Libc/gen/confstr.c; launchd
 * creates the same per-user /var/folders tree.  The layout and the mode are
 * taken from the Apple host probe and from A5's eden-userdirs helper:
 *
 *   /var/folders/<hash[0:2]>/<hash>/{0,T,C}/
 *
 * where <hash> is the 20 hex chars of SHA1("ravyn-user-<uid>") (a stand-in
 * for Apple's user-GUID hash: ravynOS has no Directory Services GUID).  A5's
 * /usr/libexec/eden-userdirs uses the very same seed, so confstr() and the
 * TMPDIR exported by the login profiles agree.
 */

#include <sys/types.h>
#include <sys/stat.h>

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* Hash source (A5's eden-userdirs), kept in sync with BSD/libexec/eden-userdirs. */
#define DIRHELPER_SEED "ravyn-user-%u"

/* ---------------- SHA-1 (FIPS 180-1, public-domain implementation) ------- */
typedef struct {
	uint32_t h[5];
	uint64_t total;
	unsigned char block[64];
	size_t used;
} sha1_ctx;

#define ROL(x, n) (((x) << (n)) | ((x) >> (32 - (n))))

static uint32_t
be32(const unsigned char *p)
{
	return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
	    ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static void
put32(unsigned char *p, uint32_t v)
{
	p[0] = (unsigned char)(v >> 24); p[1] = (unsigned char)(v >> 16);
	p[2] = (unsigned char)(v >> 8);  p[3] = (unsigned char)v;
}

static void
sha1_block(sha1_ctx *c, const unsigned char *buf)
{
	uint32_t w[80], rol, a, b, cc, d, e, t;
	int i;

	for (i = 0; i < 16; i++)
		w[i] = be32(buf + 4*i);
	for (i = 16; i < 80; i++) {
		rol = w[i-3] ^ w[i-8] ^ w[i-14] ^ w[i-16];
		w[i] = ROL(rol, 1);
	}
	a = c->h[0]; b = c->h[1]; cc = c->h[2]; d = c->h[3]; e = c->h[4];
	for (i = 0; i < 80; i++) {
		uint32_t f, k;
		if (i < 20)      { f = (b & cc) | ((~b) & d); k = 0x5a827999U; }
		else if (i < 40) { f = b ^ cc ^ d;            k = 0x6ed9eba1U; }
		else if (i < 60) { f = (b & cc) | (b & d) | (cc & d); k = 0x8f1bbcdcU; }
		else             { f = b ^ cc ^ d;            k = 0xca62c1d6U; }
		t = ROL(a, 5) + f + e + k + w[i];
		e = d; d = cc; cc = ROL(b, 30); b = a; a = t;
	}
	c->h[0] += a; c->h[1] += b; c->h[2] += cc; c->h[3] += d; c->h[4] += e;
}

static void
sha1_init(sha1_ctx *c)
{
	c->h[0] = 0x67452301U; c->h[1] = 0xefcdab89U; c->h[2] = 0x98badcfeU;
	c->h[3] = 0x10325476U; c->h[4] = 0xc3d2e1f0U;
	c->total = 0; c->used = 0;
}

static void
sha1_update(sha1_ctx *c, const unsigned char *p, size_t n)
{
	c->total += n;
	while (n) {
		size_t room = 64 - c->used;
		size_t take = n < room ? n : room;
		memcpy(c->block + c->used, p, take);
		c->used += take; p += take; n -= take;
		if (c->used == 64) { sha1_block(c, c->block); c->used = 0; }
	}
}

static void
sha1_final(sha1_ctx *c, unsigned char out[20])
{
	uint64_t bits = c->total * 8;
	unsigned char pad[72];
	size_t npad = (c->used < 56) ? (56 - c->used) : (120 - c->used);
	int i;

	memset(pad, 0, sizeof(pad));
	pad[0] = 0x80;
	for (i = 0; i < 8; i++)
		pad[npad + i] = (unsigned char)(bits >> (56 - 8*i));
	sha1_update(c, pad, npad + 8);
	for (i = 0; i < 5; i++)
		put32(out + 4*i, c->h[i]);
}

/* ---------------- Apple-shaped directory helper ------------------------- */

static char built_path[1024];

/*
 * Create or validate one directory.  The predictable /var/folders buckets are
 * world-writable (1777), so an existing entry must be a real directory (lstat,
 * never stat: a planted symlink must not be followed) owned by the caller.
 * Shared ancestors (/var/folders and the two-character buckets) are root-owned
 * in the image and may only be root-owned or caller-owned here.  A foreign
 * directory or a symlink fails instead of being adopted or chmod'ed.
 */
static int
ensure_dir(const char *path, mode_t mode, int shared)
{
	struct stat st;

	if (mkdir(path, mode) == 0) {
		if (chmod(path, mode) != 0)
			return -1;
		if (lstat(path, &st) != 0)
			return -1;
		if (!S_ISDIR(st.st_mode) || st.st_uid != geteuid()) {
			errno = EACCES;
			return -1;
		}
		return 0;
	}
	if (errno != EEXIST)
		return -1;
	if (lstat(path, &st) != 0)
		return -1;
	if (!S_ISDIR(st.st_mode)) {
		errno = EEXIST;
		return -1;
	}
	if (shared) {
		if (st.st_uid != 0 && st.st_uid != geteuid()) {
			errno = EACCES;
			return -1;
		}
	} else if (st.st_uid != geteuid()) {
		errno = EACCES;
		return -1;
	}
	if (st.st_uid == geteuid() && (st.st_mode & 07777) != mode)
		(void)chmod(path, mode);
	return 0;
}

/*
 * _dirhelper(which, path, pathlen) -- fill path with the requested per-user
 * directory and create it lazily with mode 0700, as Apple's dirhelper does.
 * Returns path on success, NULL (errno set) on failure.
 */
char *
_dirhelper(int which, char *path, size_t pathlen)
{
	sha1_ctx ctx;
	unsigned char digest[20];
	char seed[64], hash[41];
	static const char suffix[3] = { '0', 'T', 'C' };
	const char *base;
	size_t n;
	int i, sub[2];

	if (which < 0 || which > 2) {
		errno = EINVAL;
		return NULL;
	}
	if (path == NULL || pathlen == 0) {
		errno = EINVAL;
		return NULL;
	}

	snprintf(seed, sizeof(seed), DIRHELPER_SEED, (unsigned)getuid());
	sha1_init(&ctx);
	sha1_update(&ctx, (const unsigned char *)seed, strlen(seed));
	sha1_final(&ctx, digest);

	static const char hex[] = "0123456789abcdef";
	/* A5's eden-userdirs uses `shasum | cut -c1-20`: the first 20 hex
	 * characters.  Use the same slice so confstr() and the TMPDIR exported
	 * by the login profiles agree. */
	for (i = 0; i < 10; i++) {
		hash[2*i]     = hex[digest[i] >> 4];
		hash[2*i + 1] = hex[digest[i] & 0xf];
	}
	hash[20] = '\0';
	sub[0] = hash[0]; sub[1] = hash[1];

	base = "/var/folders";
	n = snprintf(path, pathlen, "%s/%c%c/%s/%c/", base, sub[0], sub[1],
	    hash, suffix[which]);
	if (n >= pathlen) {
		errno = ENOMEM;
		return NULL;
	}

	/*
	 * Create the tree lazily: /var/folders is root-owned 0755, the 2-char
	 * shared buckets are root-owned sticky 01777 (macOS relies on a root
	 * dirhelper service to create each 0700 user subtree; EdenOS has no
	 * privileged dirhelper, so the shared bucket lets each user create
	 * only its own hash subtree), and the user's hash/leaf dirs are 0700.
	 */
	if (ensure_dir(base, 0755, 1) != 0)
		return NULL;
	n = snprintf(built_path, sizeof(built_path), "%s/%c%c", base, sub[0], sub[1]);
	if (n >= sizeof(built_path)) { errno = ENAMETOOLONG; return NULL; }
	if (ensure_dir(built_path, 01777, 1) != 0)
		return NULL;
	n = snprintf(built_path, sizeof(built_path), "%s/%c%c/%s", base,
	    sub[0], sub[1], hash);
	if (n >= sizeof(built_path)) { errno = ENAMETOOLONG; return NULL; }
	if (ensure_dir(built_path, 0700, 0) != 0)
		return NULL;
	for (i = 0; i < 3; i++) {
		n = snprintf(built_path, sizeof(built_path), "%s/%c%c/%s/%c",
		    base, sub[0], sub[1], hash, suffix[i]);
		if (n >= sizeof(built_path)) { errno = ENAMETOOLONG; return NULL; }
		if (ensure_dir(built_path, 0700, 0) != 0)
			return NULL;
	}

	return path;
}
