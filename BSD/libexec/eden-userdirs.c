/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/*
 * eden-userdirs -- create the Apple-shaped per-user /var/folders tree and
 * print the user's temporary directory.  Also implements --prepare, which a
 * root boot job runs before users can log in to create root's and every
 * existing user's tree owned by that user.
 *
 * The predictable 1777 buckets are shared between users, so every component
 * is validated with lstat(): a planted symlink or a directory owned by
 * another user is rejected, never followed or adopted.
 */
#include <sys/stat.h>
#include <sys/types.h>

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define DIRHELPER_SEED "ravyn-user-%u"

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
		w[i] = be32(buf + 4 * i);
	for (i = 16; i < 80; i++) {
		rol = w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16];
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
		pad[npad + i] = (unsigned char)(bits >> (56 - 8 * i));
	sha1_update(c, pad, npad + 8);
	for (i = 0; i < 5; i++)
		put32(out + 4 * i, c->h[i]);
}

static void
user_hash(uid_t uid, char hash[21])
{
	sha1_ctx ctx;
	unsigned char digest[20];
	char seed[64];
	static const char hex[] = "0123456789abcdef";
	int i;

	snprintf(seed, sizeof(seed), DIRHELPER_SEED, (unsigned)uid);
	sha1_init(&ctx);
	sha1_update(&ctx, (const unsigned char *)seed, strlen(seed));
	sha1_final(&ctx, digest);
	for (i = 0; i < 10; i++) {
		hash[2 * i] = hex[digest[i] >> 4];
		hash[2 * i + 1] = hex[digest[i] & 0xf];
	}
	hash[20] = '\0';
}

/*
 * Validate or create a shared ancestor (/var/folders, /var/folders/xx).
 * It must be a real directory owned by root (or by us if we made it); a
 * symlink or foreign-owned directory fails.
 */
static int
ensure_shared(const char *path, mode_t mode)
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
	if (st.st_uid != 0 && st.st_uid != geteuid()) {
		errno = EACCES;
		return -1;
	}
	if (st.st_uid == geteuid() && (st.st_mode & 07777) != mode)
		(void)chmod(path, mode);
	return 0;
}

/*
 * Create or validate a per-user directory: a real directory (lstat) owned
 * by owner_uid.  chown_new is used by --prepare running as root; mkdir
 * creates it as root and immediately chowns it to the target user.
 */
static int
ensure_user_dir(const char *path, mode_t mode, uid_t owner_uid, gid_t owner_gid,
    int chown_new)
{
	struct stat st;

	if (mkdir(path, mode) == 0) {
		if (chown_new && chown(path, owner_uid, owner_gid) != 0)
			return -1;
		if (chmod(path, mode) != 0)
			return -1;
		if (lstat(path, &st) != 0)
			return -1;
		if (!S_ISDIR(st.st_mode) || st.st_uid != owner_uid) {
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
	if (st.st_uid != owner_uid) {
		errno = EACCES;
		return -1;
	}
	if ((st.st_mode & 07777) != mode)
		(void)chmod(path, mode);
	return 0;
}

static int
build_tree(uid_t uid, gid_t gid, int chown_new, char *out, size_t outlen)
{
	char hash[21], path[1024];
	char sub;

	user_hash(uid, hash);
	sub = hash[0];
	if (ensure_shared("/var/folders", 0755) != 0)
		return -1;
	snprintf(path, sizeof(path), "/var/folders/%c%c", hash[0], hash[1]);
	if (ensure_shared(path, 01777) != 0)
		return -1;
	snprintf(path, sizeof(path), "/var/folders/%c%c/%s", hash[0], hash[1], hash);
	if (ensure_user_dir(path, 0700, uid, gid, chown_new) != 0)
		return -1;
	if (out != NULL) {
		if (snprintf(out, outlen, "%s/T/", path) >= (int)outlen) {
			errno = ENOMEM;
			return -1;
		}
	}
	{
		static const char leaves[3] = { '0', 'T', 'C' };
		int i;
		for (i = 0; i < 3; i++) {
			snprintf(path, sizeof(path), "/var/folders/%c%c/%s/%c",
			    hash[0], hash[1], hash, leaves[i]);
			if (ensure_user_dir(path, 0700, uid, gid, chown_new) != 0)
				return -1;
		}
	}
	(void)sub;
	return 0;
}

static int
prepare_one(uid_t uid, gid_t gid)
{
	return build_tree(uid, gid, 1, NULL, 0);
}

static int
prepare_all(void)
{
	static const char *dbs[] = {
		"/etc/passwd", "/etc/master.passwd", "/etc/eden-passwd", NULL
	};
	uid_t seen[512];
	size_t nseen = 0;
	int failed = 0;

	if (prepare_one(0, 0) != 0)
		failed = 1;
	for (int d = 0; dbs[d] != NULL; d++) {
		FILE *f = fopen(dbs[d], "r");
		char line[1024];
		if (f == NULL)
			continue;
		while (fgets(line, sizeof(line), f) != NULL) {
			char *p, *fields[4] = { NULL, NULL, NULL, NULL };
			int nf = 0;
			long uid_l, gid_l;
			char *end;

			if (line[0] == '#' || line[0] == '\n')
				continue;
			p = strpbrk(line, "\r\n");
			if (p != NULL)
				*p = '\0';
			p = line;
			while (nf < 4) {
				fields[nf++] = p;
				p = strchr(p, ':');
				if (p == NULL)
					break;
				*p++ = '\0';
			}
			if (nf < 4 || fields[2] == NULL || fields[3] == NULL)
				continue;
			uid_l = strtol(fields[2], &end, 10);
			if (*fields[2] == '\0' || *end != '\0' || uid_l < 0)
				continue;
			gid_l = strtol(fields[3], &end, 10);
			if (*fields[3] == '\0' || *end != '\0' || gid_l < 0)
				gid_l = 0;
			if ((uid_t)uid_l == 0)
				continue;
			bool dup = false;
			for (size_t i = 0; i < nseen; i++) {
				if (seen[i] == (uid_t)uid_l) {
					dup = true;
					break;
				}
			}
			if (dup)
				continue;
			if (nseen < sizeof(seen) / sizeof(seen[0]))
				seen[nseen++] = (uid_t)uid_l;
			if (prepare_one((uid_t)uid_l, (gid_t)gid_l) != 0)
				failed = 1;
		}
		fclose(f);
	}
	return failed ? -1 : 0;
}

int
main(int argc, char **argv)
{
	char out[1024];

	if (argc > 1 && strcmp(argv[1], "--prepare") == 0) {
		if (geteuid() != 0) {
			fprintf(stderr, "eden-userdirs: --prepare requires root\n");
			return 1;
		}
		return prepare_all() == 0 ? 0 : 1;
	}
	if (build_tree(geteuid(), getegid(), 0, out, sizeof(out)) != 0)
		return 1;
	printf("%s\n", out);
	return 0;
}
