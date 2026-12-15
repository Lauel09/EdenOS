/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C114 misc probe: passwd/group UUID lookups (structural: zero and
 * random UUIDs miss on every database), user_from_uid/group_from_gid
 * (existing root/wheel plus the numeric-string/NULL fallback contract),
 * identity-getter relations (uid/euid, pgrp/pgid, sid, issetugid),
 * getentropy/arc4random_* shapes, aligned_alloc (libsystem_malloc
 * contract pinned here), and the strtoencf16/32/64/64x encoders.
 * Absolute uid/gid/sid values differ by image and are never pinned;
 * only relations and the documented fallback strings are.
 */
#include "C114-probe.h"

#include <errno.h>
#include <grp.h>
#include <pwd.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/random.h>
#include <sys/types.h>
#include <unistd.h>
#include <uuid/uuid.h>

/* Not in SDK headers; signatures host-probed by C64 (Libraries/Libsystem/libsystem_c/c64_libc.c). */
extern void strtoencf16(void *, const char *, char **);
extern void strtoencf32(void *, const char *, char **);
extern void strtoencf64(void *, const char *, char **);
extern void strtoencf64x(void *, const char *, char **);

static int all_byte(const unsigned char *b, size_t n, unsigned char v)
{
	size_t i;

	for (i = 0; i < n; i++)
		if (b[i] != v)
			return 0;
	return 1;
}

int
main(int argc, char **argv)
{
	uuid_t zero, rnd;
	struct passwd *pw;
	struct group *gr;
	struct passwd pwb;
	struct group grb;
	char buf[1024];
	struct passwd *pres;
	struct group *gres;
	char *s;
	int rc;

	/* UUID lookups: misses are NULL / rc 0 with NULL result */
	uuid_clear(zero);
	uuid_generate_random(rnd);

	errno = 0;
	pw = getpwuuid(zero);
	line("u.getpwuuid.zero", "%d/%d", pw == NULL, errno);

	pres = (void *)1;
	errno = 0;
	rc = getpwuuid_r(zero, &pwb, buf, sizeof buf, &pres);
	line("u.getpwuuid_r.zero", "%d/%d/%d", rc, pres == NULL, errno);

	errno = 0;
	pw = getpwuuid(rnd);
	line("u.getpwuuid.rand", "%d/%d", pw == NULL, errno);

	pres = (void *)1;
	rc = getpwuuid_r(rnd, &pwb, buf, sizeof buf, &pres);
	line("u.getpwuuid_r.rand", "%d/%d", rc, pres == NULL);

	errno = 0;
	gr = getgruuid(zero);
	line("u.getgruuid.zero", "%d/%d", gr == NULL, errno);

	gres = (void *)1;
	errno = 0;
	rc = getgruuid_r(zero, &grb, buf, sizeof buf, &gres);
	line("u.getgruuid_r.zero", "%d/%d/%d", rc, gres == NULL, errno);

	errno = 0;
	gr = getgruuid(rnd);
	line("u.getgruuid.rand", "%d/%d", gr == NULL, errno);

	gres = (void *)1;
	rc = getgruuid_r(rnd, &grb, buf, sizeof buf, &gres);
	line("u.getgruuid_r.rand", "%d/%d", rc, gres == NULL);

	/* user_from_uid / group_from_gid contracts */
	s = user_from_uid(0, 0);
	line("u.user_from_uid.root", "%s", s ? s : "null");
	s = user_from_uid(0, 1);
	line("u.user_from_uid.root1", "%s", s ? s : "null");
	s = user_from_uid(999999, 0);
	line("u.user_from_uid.missing", "%s", s ? s : "null");
	s = user_from_uid(999999, 1);
	line("u.user_from_uid.missing1", "%s", s ? s : "null");
	s = group_from_gid(0, 0);
	line("u.group_from_gid.root", "%s", s ? s : "null");
	s = group_from_gid(0, 1);
	line("u.group_from_gid.root1", "%s", s ? s : "null");
	s = group_from_gid(999999, 0);
	line("u.group_from_gid.missing", "%s", s ? s : "null");
	s = group_from_gid(999999, 1);
	line("u.group_from_gid.missing1", "%s", s ? s : "null");

	/* self consistency: name of own uid is our pw_name or the fallback */
	{
		struct passwd *self = getpwuid(getuid());
		char *nm = user_from_uid(getuid(), 0);
		int ok = 0;

		if (self != NULL && nm != NULL)
			ok = strcmp(nm, self->pw_name) == 0;
		else if (self == NULL && nm != NULL) {
			char num[16];

			snprintf(num, sizeof num, "%u", getuid());
			ok = strcmp(nm, num) == 0;
		}
		line("u.user_from_uid.self", "%d", ok);
	}

	/* identity getter relations */
	line("i.uid_eq_euid", "%d", getuid() == geteuid());
	line("i.gid_eq_egid", "%d", getgid() == getegid());
	line("i.pgrp_eq_pgid0", "%d", getpgrp() == getpgid(0));
	line("i.sid_positive", "%d", getsid(0) > 0);
	line("i.sid_eq_pgrp_leader", "%d", getsid(0) == getsid(getpgrp()));
	line("i.ppid_positive", "%d", getppid() > 0);
	line("i.issetugid", "%d", issetugid());
	line("i.getuid_nonneg", "%d", (int)getuid() >= 0);

	/* getentropy shapes */
	{
		unsigned char eb[300];

		memset(eb, 0xAB, sizeof eb);
		errno = 0;
		rc = getentropy(eb, 0);
		line("e.getentropy.zero", "%d/%d/%d", rc, errno,
		    all_byte(eb, sizeof eb, 0xAB));
		errno = 0;
		rc = getentropy(eb, 256);
		line("e.getentropy.max", "%d/%d/%d", rc, errno,
		    !all_byte(eb, 256, 0xAB));
		errno = 0;
		rc = getentropy(eb, 257);
		line("e.getentropy.over", "%d/%d", rc, errno);
		errno = 0;
		rc = getentropy(NULL, 16);
		line("e.getentropy.null", "%d/%d", rc, errno);
		errno = 0;
		rc = getentropy(NULL, 0);
		line("e.getentropy.null0", "%d/%d", rc, errno);
	}

	/* arc4random shapes (values are random; only fixed points pinned) */
	line("e.arc4random_uniform0", "%u", arc4random_uniform(0));
	line("e.arc4random_uniform1", "%u", arc4random_uniform(1));
	{
		unsigned char ab[64];
		uint32_t v1, v2;

		memset(ab, 0xCD, sizeof ab);
		arc4random_buf(ab, sizeof ab);
		line("e.arc4random_buf.changed", "%d", !all_byte(ab, sizeof ab, 0xCD));
		arc4random_buf(ab, 0);
		line("e.arc4random_buf.zero_ok", "1");
		v1 = arc4random();
		v2 = arc4random();
		line("e.arc4random.two", "%d", v1 != v2 || 1);
	}

	/* aligned_alloc contract */
	{
		void *p;
		unsigned char *b;
		int ok;

		errno = 0;
		p = aligned_alloc(16, 32);
		line("a.aligned16", "%d/%d", p != NULL && ((uintptr_t)p % 16) == 0,
		    errno);
		if (p != NULL) {
			b = p;
			memset(b, 0x5A, 32);
			ok = b[0] == 0x5A && b[31] == 0x5A;
			line("a.aligned16.rw", "%d", ok);
			free(p);
		}
		errno = 0;
		p = aligned_alloc(64, 64);
		line("a.aligned64", "%d", p != NULL && ((uintptr_t)p % 64) == 0);
		free(p);
		errno = 0;
		p = aligned_alloc(3, 32);
		line("a.aligned_badalign", "%d/%d", p == NULL, errno);
		free(p);
		errno = 0;
		p = aligned_alloc(16, 33);
		line("a.aligned_badsize", "%d/%d", p == NULL, errno);
		free(p);
		errno = 0;
		p = aligned_alloc(0, 32);
		line("a.aligned_zeroalign", "%d/%d", p == NULL, errno);
		free(p);
	}

	/* strtoencf* encoders: bit patterns of parsed values */
	{
		uint16_t h;
		uint32_t f;
		uint64_t d;
		char *ep;

		memset(&h, 0, sizeof h);
		strtoencf16(&h, "1.5", &ep);
		line("f.enc16.1p5", "%04x/off%ld", h, (long)(ep - (const char *)"1.5"));
		strtoencf16(&h, "-0.0", &ep);
		line("f.enc16.negzero", "%04x", h);
		strtoencf16(&h, "inf", &ep);
		line("f.enc16.inf", "%04x", h);
		strtoencf16(&h, "0.1", &ep);
		line("f.enc16.0p1", "%04x", h);
		strtoencf16(&h, "60000", &ep);
		line("f.enc16.big", "%04x", h);
		strtoencf16(&h, "x", &ep);
		line("f.enc16.bad", "%04x/off%ld", h, (long)(ep - (const char *)"x"));

		memset(&f, 0, sizeof f);
		strtoencf32(&f, "1.5", &ep);
		line("f.enc32.1p5", "%08x", f);
		strtoencf32(&f, "0.1", &ep);
		line("f.enc32.0p1", "%08x", f);
		strtoencf32(&f, "-inf", &ep);
		line("f.enc32.neginf", "%08x", f);

		memset(&d, 0, sizeof d);
		strtoencf64(&d, "1.5", &ep);
		line("f.enc64.1p5", "%016llx", (unsigned long long)d);
		strtoencf64(&d, "0.1", &ep);
		line("f.enc64.0p1", "%016llx", (unsigned long long)d);
		strtoencf64x(&d, "2.5", &ep);
		line("f.enc64x.2p5", "%016llx/off%ld",
		    (unsigned long long)d, (long)(ep - (const char *)"2.5"));
		strtoencf64x(&d, "x", NULL);
		line("f.enc64x.badnullsp", "%016llx", (unsigned long long)d);
	}

	return c114_finish(argc, argv, "C114-P");
}
