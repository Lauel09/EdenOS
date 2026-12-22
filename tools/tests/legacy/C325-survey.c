/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C325: libsystem_c breadth 30.  Extends C318 with 15 families x 7 cases
 * from the exported surface the earlier corpus did not touch: ACLs, inet
 * address conversions, uuid, utmpx/wtmpx, mount/statvfs predicates, signal
 * sets and legacy signal APIs, wide-stdio and byte-stdio _l/unlocked
 * functions, *_l numeric/ctype conversions, mkpath/mkstemp _np variants,
 * pseudo-terminals, vis(3) encoders, strhash, allocation corners,
 * _b/parallel sort variants and printf_l.  The C318 corpus is included
 * unchanged (C325-build.sh renames its main) and registered first.
 * Usage as C230: no args prints c325.<case>=<value> lines for the libc it
 * is linked against; "--check <golden>" compares them.
 */
#include <sys/acl.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/statvfs.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <db.h>
#include <fcntl.h>
#include <langinfo.h>
#include <locale.h>
#include <malloc/malloc.h>
#include <search.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#include <util.h>
#include <utmpx.h>
#include <utmp.h>
#include <uuid/uuid.h>
#include <vis.h>
#include <wchar.h>
#include <wctype.h>
#include <xlocale.h>

#include "C318-survey-inc.c"

/* private libc API, declared in Libsystem/libsystem_c/include/strhash.h */
extern void *hash_create(int);
extern void *hash_search(void *, char *, void *, void (*)(void *));
extern void hash_traverse(void *, int (*)(char *, void *, void *), void *);
extern void hash_destroy(void *, char *, void (*)(char *, void *));
extern void hash_purge(void *, void (*)(char *, void *));

/* ---------------- shared helpers ---------------- */

static void
x325_touch(const char *name)
{
	int fd = open(name, O_CREAT | O_WRONLY, 0644);

	if (fd >= 0)
		close(fd);
}

static void
x325_mode(const char *tag, const char *path)
{
	struct stat st;

	if (stat(path, &st) != 0) {
		r("%s=err:%d ", tag, errno);
		return;
	}
	r("%s=%o%s ", tag, (unsigned)(st.st_mode & 07777),
	    S_ISDIR(st.st_mode) ? "d" : S_ISFIFO(st.st_mode) ? "p" :
	    S_ISREG(st.st_mode) ? "f" : S_ISLNK(st.st_mode) ? "l" : "?");
}

static void
x325_wstr(const wchar_t *w)
{
	int k;

	r("[");
	for (k = 0; w[k] && k < 12; k++)
		r("%x.", (unsigned)w[k]);
	r("] ");
}

static int
x325_rd(int fd, char *buf, int cap)
{
	int n = (int)read(fd, buf, (size_t)cap - 1);

	if (n < 0)
		n = 0;
	buf[n] = 0;
	return n;
}

/* ---------------- acl ---------------- */

static void
x325_acl_entries(acl_t a, const char *tag)
{
	acl_entry_t e;
	acl_tag_t t;
	acl_permset_mask_t m;
	int n, rc;

	r("%s[", tag);
	for (n = 0; n < 8; n++) {
		rc = acl_get_entry(a, n == 0 ? ACL_FIRST_ENTRY : ACL_NEXT_ENTRY,
		    &e);
		if (rc != 1) {
			r("%d:rc=%d]", n, rc);
			return;
		}
		t = 0;
		m = 0;
		acl_get_tag_type(e, &t);
		acl_get_permset_mask_np(e, &m);
		r("%d:t=%d,m=%llu ", n, (int)t,
		    (unsigned long long)m);
	}
	r("...]");
}

static void
x325_acl1(int i)
{
	acl_t a, b;
	char *t1, *t2;
	int rc;

	if (!mkcase())
		return;
	switch (i) {
	case 0:
		a = acl_init(4);
		r("init=%d ", a != NULL);
		if (!a)
			return;
		r("valid=%d size=%d ", acl_valid(a), (int)acl_size(a));
		x325_acl_entries(a, "e");
		t1 = acl_to_text(a, NULL);
		r(" text=[%s]", t1 ? esc(t1) : "(null)");
		acl_free(t1);
		acl_free(a);
		return;
	case 1:
		a = acl_from_text("user::rw-,group::r--,other::r--");
		r("from=%d ", a != NULL);
		if (!a)
			return;
		{
			ssize_t len = -1;

			t1 = acl_to_text(a, &len);
			r("len=%d slen=%d txt=[%s] ", (int)len,
			    t1 ? (int)strlen(t1) : -1, t1 ? esc(t1) : "(null)");
			acl_free(t1);
		}
		r("valid=%d size=%d ", acl_valid(a), (int)acl_size(a));
		x325_acl_entries(a, "e");
		acl_free(a);
		return;
	case 2:
		a = acl_from_text("user::rw-,group::r--,mask::r--,other::r--");
		r("from=%d ", a != NULL);
		if (!a)
			return;
		x325_acl_entries(a, "e");
		acl_free(a);
		return;
	case 3: {
		static const char *const bad[] = { "", "user::rwx", "mask::",
		    "bogus", "user::r-x,", "group::r--,other::r--,mask::rwx" };
		int k;

		for (k = 0; k < 6; k++) {
			errno = 0;
			a = acl_from_text(bad[k]);
			r("%d:%s,%d ", k, a ? "nonnull" : "null",
			    a ? 0 : errno);
			if (a)
				acl_free(a);
		}
		errno = 0;
		a = acl_from_text(NULL);
		r("null=%s,%d", a ? "nonnull" : "null", a ? 0 : errno);
		if (a)
			acl_free(a);
		return;
	}
	case 4: {
		ssize_t sz, n;
		void *ext;

		a = acl_from_text("user::rw-,group::r--,other::r--");
		if (!a) {
			r("from=null");
			return;
		}
		b = acl_dup(a);
		t1 = acl_to_text(a, NULL);
		t2 = b ? acl_to_text(b, NULL) : NULL;
		r("dup=%d eq=%d ", b != NULL,
		    t1 && t2 && strcmp(t1, t2) == 0);
		acl_free(t1);
		acl_free(t2);
		sz = acl_size(a);
		ext = calloc(1, (size_t)sz + 8);
		n = acl_copy_ext(ext, a, sz);
		r("ext=%d ", (int)n == (int)sz);
		acl_free(b);
		b = acl_copy_int(ext);
		t2 = b ? acl_to_text(b, NULL) : NULL;
		r("int=%d eq=%d ", b != NULL,
		    t2 && strcmp(t2, "user::rw-,group::r--,other::r--") == 0);
		acl_free(t2);
		acl_free(b);
		free(ext);
		acl_free(a);
		return;
	}
	case 5:
		x325_touch("f");
		errno = 0;
		a = acl_get_file("f", ACL_TYPE_EXTENDED);
		if (!a) {
			if (errno == ENOTSUP || errno == EOPNOTSUPP)
				r("SKIP acl unsupported err=%d", errno);
			else
				r("get=null err=%d", errno);
			return;
		}
		t1 = acl_to_text(a, NULL);
		r("get=[%s] valid=%d ", t1 ? esc(t1) : "(null)", acl_valid(a));
		acl_free(t1);
		b = acl_from_text("user::rw-,group::r--,other::r--");
		rc = b ? acl_set_file("f", ACL_TYPE_EXTENDED, b) : -1;
		r("set=%d ", rc);
		acl_free(b);
		acl_free(a);
		{
			acl_t c = acl_get_file("f", ACL_TYPE_EXTENDED);

			t1 = c ? acl_to_text(c, NULL) : NULL;
			r("get2=[%s] ", t1 ? esc(t1) : "(null)");
			acl_free(t1);
			acl_free(c);
		}
		errno = 0;
		a = acl_get_file("no-such", ACL_TYPE_EXTENDED);
		r("miss=%s,%d", a ? "nonnull" : "null", a ? 0 : errno);
		if (a)
			acl_free(a);
		return;
	case 6:
		a = acl_from_text("user::rw-,group::r--,mask::r--,other::r--");
		if (!a) {
			r("from=null");
			return;
		}
		{
			acl_entry_t e;
			acl_tag_t t;

			acl_get_entry(a, ACL_FIRST_ENTRY, &e);
			r("del=%d ", acl_delete_entry(a, e));
			r("create=%d ", acl_create_entry(&a, &e));
			if (e) {
				acl_set_tag_type(e, ACL_EXTENDED_ALLOW);
				acl_get_tag_type(e, &t);
				r("tag=%d ", (int)t);
			}
			x325_acl_entries(a, "e");
			r("valid=%d", acl_valid(a));
		}
		acl_free(a);
		return;
	}
}

/* ---------------- inet ---------------- */

static void
x325_inet4(const char *s)
{
	struct in_addr a;
	char buf[INET_ADDRSTRLEN];
	int rc;

	memset(&a, 0, sizeof a);
	rc = inet_pton(AF_INET, s, &a);
	r("[%s]rc=%d ", s, rc);
	if (rc == 1)
		r("(%s) ", inet_ntop(AF_INET, &a, buf, sizeof buf));
}

static void
x325_inet6(const char *s)
{
	struct in6_addr a;
	char buf[INET6_ADDRSTRLEN];
	int rc;

	memset(&a, 0, sizeof a);
	rc = inet_pton(AF_INET6, s, &a);
	r("[%s]rc=%d ", s, rc);
	if (rc == 1)
		r("(%s) ", inet_ntop(AF_INET6, &a, buf, sizeof buf));
}

static void
x325_inet1(int i)
{
	struct in_addr a;
	unsigned long u;
	char buf[INET6_ADDRSTRLEN];
	int rc;

	if (!mkcase())
		return;
	switch (i) {
	case 0:
		x325_inet4("127.0.0.1");
		x325_inet4("0");
		x325_inet4("255.255.255.255");
		x325_inet4("256.1.1.1");
		x325_inet4("1.2.3");
		x325_inet4("");
		x325_inet4("1.2.3.4 ");
		return;
	case 1:
		x325_inet6("::1");
		x325_inet6("::");
		x325_inet6("fe80::1");
		x325_inet6("1:2:3:4:5:6:7:8");
		x325_inet6("::ffff:1.2.3.4");
		x325_inet6("1:::2");
		x325_inet6("1:2:3:4:5:6:7:8:9");
		return;
	case 2: {
		const char *cp;

		memset(&a, 0, sizeof a);
		a.s_addr = htonl(0x7f000001);
		memset(buf, 'Z', sizeof buf);
		cp = inet_ntop(AF_INET, &a, buf, 8);
		r("ok=%d [%s] ", cp != NULL, cp ? buf : "");
		cp = inet_ntop(AF_INET, &a, buf, 2);
		r("tiny=%d,%d ", cp != NULL, cp ? 0 : errno);
		errno = 0;
		cp = inet_ntop(999, &a, buf, sizeof buf);
		r("bad=%d,%d", cp != NULL, cp ? 0 : errno);
		return;
	}
	case 3: {
		static const char *const t[] = { "1.2.3.4", "1.2.3",
		    "0x7f.1", "1.2.3.4.5", "", "127.1", "0300.0250.1" };
		int k;

		for (k = 0; k < 7; k++) {
			memset(&a, 0, sizeof a);
			rc = inet_aton(t[k], &a);
			r("[%s]rc=%d", t[k], rc);
			if (rc)
				r("(%08x) ", ntohl(a.s_addr));
			else
				r(" ");
		}
		return;
	}
	case 4:
		a.s_addr = htonl(0x0a000001);
		r("addr=%08x ", ntohl(inet_addr("10.0.0.1")));
		r("none=%08x ", ntohl(inet_addr("999.1.1.1")));
		u = inet_network("10.1.2.3");
		r("net=%08lx ", u);
		u = inet_network("0x0a.0102");
		r("nethex=%08lx", u);
		return;
	case 5: {
		struct { unsigned long net, host; } t[] = {
			{ 0x0a, 1 }, { 0x80c0, 0x0102 }, { 0xc0a801, 5 },
		};
		int k;

		for (k = 0; k < 3; k++) {
			a = inet_makeaddr(t[k].net, t[k].host);
			r("%d:%08x lna=%08x netof=%08x ", k,
			    ntohl(a.s_addr), inet_lnaof(a), inet_netof(a));
		}
		return;
	}
	case 6: {
		unsigned char nb[8];
		char *np;
		int bits;

		memset(nb, 0, sizeof nb);
		bits = inet_net_pton(AF_INET, "10/8", nb, 4);
		r("a=%d[%02x%02x%02x%02x] ", bits, nb[0], nb[1], nb[2], nb[3]);
		np = inet_net_ntop(AF_INET, nb, bits, buf, sizeof buf);
		r("b=%d[%s] ", np != NULL, np ? buf : "");
		bits = inet_net_pton(AF_INET, "192.168.1/24", nb, 4);
		r("c=%d ", bits);
		np = inet_net_ntop(AF_INET, nb, bits, buf, sizeof buf);
		r("d=%d[%s] ", np != NULL, np ? buf : "");
		np = inet_neta(0x0a000001, buf, sizeof buf);
		r("e=%d[%s]", np != NULL, np ? buf : "");
		return;
	}
	}
}

/* ---------------- uuid ---------------- */

static void
x325_uuid1(int i)
{
	uuid_t u, v;
	uuid_string_t s, t;
	int rc;

	if (!mkcase())
		return;
	switch (i) {
	case 0:
		memset(u, 0, sizeof u);
		rc = uuid_parse("00112233-4455-6677-8899-aabbccddeeff", u);
		r("parse=%d null=%d ", rc, uuid_is_null(u));
		uuid_unparse(u, s);
		uuid_unparse_lower(u, t);
		r("low=[%s] eq=%d ", s, strcmp(s, t) == 0);
		uuid_unparse_upper(u, t);
		r("up=[%s]", t);
		return;
	case 1: {
		static const char *const bad[] = { "", "00112233445566778899aabbccddeeff",
		    "00112233-4455-6677-8899-aabbccddee",
		    "00112233-4455-6677-8899-aabbccddeegg",
		    "{00112233-4455-6677-8899-aabbccddeeff}",
		    "00112233-4455-6677-8899-aabbccddeef " };
		int k;

		for (k = 0; k < 6; k++) {
			memset(u, 0xAA, sizeof u);
			rc = uuid_parse(bad[k], u);
			r("%d:rc=%d ", k, rc);
		}
		memset(u, 0, sizeof u);
		rc = uuid_parse("00112233-4455-6677-8899-AABBCCDDEEFF", u);
		uuid_unparse(u, s);
		r("upper=%d[%s]", rc, s);
		return;
	}
	case 2:
		memset(u, 0, sizeof u);
		r("null=%d ", uuid_is_null(u));
		uuid_clear(u);
		r("clear=%d ", uuid_is_null(u));
		uuid_parse("00112233-4455-6677-8899-aabbccddeeff", u);
		uuid_copy(v, u);
		uuid_unparse(v, s);
		r("copy=[%s] eq=%d ", s,
		    strcmp(s, "00112233-4455-6677-8899-aabbccddeeff") == 0);
		uuid_clear(v);
		r("diff=%d", uuid_is_null(v) != uuid_is_null(u));
		return;
	case 3:
		memset(u, 0, sizeof u);
		uuid_generate_random(u);
		uuid_unparse(u, s);
		r("null=%d len=%d hy=%d%d%d%d ", uuid_is_null(u),
		    (int)strlen(s), s[8] == '-', s[13] == '-', s[18] == '-',
		    s[23] == '-');
		r("ver=%x var=%x ", (unsigned)(u[6] >> 4),
		    (unsigned)((u[8] >> 6) & 3));
		memset(v, 0, sizeof v);
		r("back=%d eq=%d", uuid_parse(s, v), memcmp(u, v, 16) == 0);
		return;
	case 4:
		memset(u, 0, sizeof u);
		uuid_generate(u);
		uuid_unparse(u, s);
		r("null=%d len=%d back=%d eq=%d ", uuid_is_null(u),
		    (int)strlen(s), uuid_parse(s, v), memcmp(u, v, 16) == 0);
		memset(u, 0, sizeof u);
		uuid_generate_time(u);
		uuid_unparse(u, s);
		r("time:null=%d len=%d back=%d eq=%d", uuid_is_null(u),
		    (int)strlen(s), uuid_parse(s, v), memcmp(u, v, 16) == 0);
		return;
	case 5:
		memset(u, 0, sizeof u);
		uuid_parse("00112233-4455-6677-8899-aabbccddeeff", u);
		uuid_unparse(u, s);
		r("hy=%d up=%d nul=%d ", s[8] == '-' && s[13] == '-' &&
		    s[18] == '-' && s[23] == '-',
		    isupper((unsigned char)s[0]) != 0, s[36] == 0);
		return;
	case 6:
		memset(u, 0, sizeof u);
		memset(v, 0xff, sizeof v);
		uuid_unparse(u, s);
		uuid_unparse(v, t);
		r("zero=[%s] ", s);
		r("ff=[%s]", t);
		return;
	}
}

/* ---------------- utmpx ---------------- */

static void
x325_utx_fill(struct utmpx *u, short type, int pid, const char *line,
    const char *user)
{
	memset(u, 0, sizeof *u);
	u->ut_type = type;
	u->ut_pid = pid;
	strncpy(u->ut_line, line, sizeof u->ut_line - 1);
	strncpy(u->ut_user, user, sizeof u->ut_user - 1);
}

static int
x325_utx_count(const char *line)
{
	struct utmpx *p;
	int n = 0;

	setutxent();
	while ((p = getutxent()) != NULL) {
		if (line[0] == 0 || strcmp(p->ut_line, line) == 0)
			n++;
	}
	endutxent();
	return n;
}

static void
x325_utx1(int i)
{
	struct utmpx u, q, *p;
	struct utmp ou;
	int rc;

	if (!mkcase())
		return;
	switch (i) {
	case 0:
		r("name=%d ", utmpxname("utx"));
		x325_utx_fill(&u, USER_PROCESS, 4321, "ttyp9", "tester");
		p = pututxline(&u);
		r("put=%d ", p != NULL);
		memset(&q, 0, sizeof q);
		strncpy(q.ut_line, "ttyp9", sizeof q.ut_line - 1);
		setutxent();
		p = getutxline(&q);
		r("get=%d ", p != NULL);
		if (p)
			r("line=[%s] user=[%s] pid=%d type=%d ", p->ut_line,
			    p->ut_user, (int)p->ut_pid, (int)p->ut_type);
		endutxent();
		r("count=%d", x325_utx_count("ttyp9"));
		return;
	case 1:
		utmpxname("utx");
		x325_utx_fill(&u, USER_PROCESS, 111, "ttya", "aa");
		pututxline(&u);
		x325_utx_fill(&u, USER_PROCESS, 222, "ttyb", "bb");
		pututxline(&u);
		memset(&q, 0, sizeof q);
		q.ut_type = USER_PROCESS;
		q.ut_pid = 222;
		setutxent();
		p = getutxid(&q);
		r("bypid=%d ", p != NULL);
		if (p)
			r("line=[%s] pid=%d ", p->ut_line, (int)p->ut_pid);
		endutxent();
		memset(&q, 0, sizeof q);
		strncpy(q.ut_line, "ttya", sizeof q.ut_line - 1);
		setutxent();
		p = getutxid(&q);
		r("byline=%d ", p != NULL);
		if (p)
			r("line=[%s] pid=%d", p->ut_line, (int)p->ut_pid);
		endutxent();
		return;
	case 2:
		utmpxname("utx");
		x325_utx_fill(&u, USER_PROCESS, 1, "tty1", "u1");
		pututxline(&u);
		x325_utx_fill(&u, USER_PROCESS, 2, "tty2", "u2");
		pututxline(&u);
		x325_utx_fill(&u, USER_PROCESS, 3, "tty3", "u3");
		pututxline(&u);
		r("all=%d ", x325_utx_count(""));
		{
			char got[64];
			int n = 0;

			got[0] = 0;
			setutxent();
			while ((p = getutxent()) != NULL && n < 9)
				n += snprintf(got + n, sizeof got - (size_t)n,
				    "%s,", p->ut_line);
			endutxent();
			r("[%s]", got);
		}
		return;
	case 3:
		utmpxname("utx");
		x325_utx_fill(&u, USER_PROCESS, 10, "ttyr", "first");
		pututxline(&u);
		x325_utx_fill(&u, USER_PROCESS, 11, "ttyr", "second");
		pututxline(&u);
		r("count=%d ", x325_utx_count("ttyr"));
		memset(&q, 0, sizeof q);
		strncpy(q.ut_line, "ttyr", sizeof q.ut_line - 1);
		setutxent();
		p = getutxline(&q);
		r("user=[%s] pid=%d", p ? p->ut_user : "(null)",
		    p ? (int)p->ut_pid : -1);
		endutxent();
		return;
	case 4:
		r("name=%d ", utmpxname("nodir/utx"));
		x325_utx_fill(&u, USER_PROCESS, 1, "t", "u");
		errno = 0;
		p = pututxline(&u);
		r("put=%d,%d", p != NULL, p ? 0 : errno);
		return;
	case 5: {
		struct utmp ou2;

		x325_utx_fill(&u, USER_PROCESS, 77, "ttyz", "userz");
		memset(&ou, 0, sizeof ou);
		getutmp(&u, &ou);
		r("line=[%s] name=[%s] time=%ld ", ou.ut_line, ou.ut_name,
		    ou.ut_time);
		memset(&q, 0, sizeof q);
		memset(&ou2, 0, sizeof ou2);
		strncpy(ou2.ut_line, "ttyw", sizeof ou2.ut_line - 1);
		strncpy(ou2.ut_name, "usrw", sizeof ou2.ut_name - 1);
		ou2.ut_time = 12345;
		getutmpx(&ou2, &q);
		r("back=[%s] user=[%s] pid=%s type=%d", q.ut_line,
		    q.ut_user, q.ut_pid == getpid() ? "self" : "other",
		    (int)q.ut_type);
		return;
	}
	case 6:
		rc = wtmpxname("wtmpx");
		r("name=%d ", rc);
		logwtmp("ttyp8", "tester", "host");
		{
			int n = 0;

			setutxent_wtmp(0);
			while ((p = getutxent_wtmp()) != NULL)
				if (strcmp(p->ut_line, "ttyp8") == 0)
					n++;
			endutxent_wtmp();
			r("wtmp=%d", n);
		}
		return;
	}
}

/* ---------------- mount/statvfs predicates ---------------- */

static void
x325_mnt1(int i)
{
	struct statvfs sv, sv2;
	struct statfs *m;
	int n, fd;

	if (!mkcase())
		return;
	switch (i) {
	case 0:
		memset(&sv, 0, sizeof sv);
		r("rc=%d ", statvfs("/", &sv));
		r("bs=%d frs=%d blk=%d nm=%d ", sv.f_bsize > 0,
		    sv.f_frsize > 0, (long long)sv.f_blocks > 0,
		    (long)sv.f_namemax > 0);
		r("bfree=%d ", (long long)sv.f_bfree <= (long long)sv.f_blocks);
		return;
	case 1:
		fd = open(".", O_RDONLY);
		r("fd=%d ", fd >= 0);
		r("fst=%d ", fstatvfs(fd, &sv));
		r("st=%d ", statvfs(".", &sv2));
		r("same=%d ", sv.f_bsize == sv2.f_bsize &&
		    (long long)sv.f_blocks == (long long)sv2.f_blocks &&
		    sv.f_namemax == sv2.f_namemax);
		close(fd);
		x325_touch("f");
		fd = open("f", O_RDONLY);
		r("file=%d ", fstatvfs(fd, &sv));
		close(fd);
		r("fbs=%d ", sv.f_bsize > 0);
		return;
	case 2:
		errno = 0;
		r("rc=%d,%d ", statvfs("no-such-dir", &sv), errno);
		return;
	case 3:
		m = NULL;
		n = getmntinfo(&m, MNT_NOWAIT);
		r("n=%d ", n > 0);
		if (n <= 0)
			return;
		{
			int k, root = 0, types = 1, abs = 1;

			for (k = 0; k < n; k++) {
				if (strcmp(m[k].f_mntonname, "/") == 0)
					root++;
				if (m[k].f_fstypename[0] == 0)
					types = 0;
				if (m[k].f_mntonname[0] != '/')
					abs = 0;
			}
			r("root=%d types=%d abs=%d ", root == 1, types, abs);
			r("first=%d ", m[0].f_mntonname[0] == '/');
			r("bs=%d ios=%d ", m[0].f_bsize > 0,
			    m[0].f_iosize > 0);
		}
		return;
	case 4:
		n = getmntinfo(&m, MNT_NOWAIT);
		r("a=%d ", n > 0);
		{
			int n2 = getmntinfo(&m, MNT_WAIT);

			r("b=%d eq=%d ", n2 > 0, n2 == n);
		}
		return;
	case 5:
		n = getmntinfo(&m, MNT_NOWAIT);
		if (n <= 0) {
			r("no mounts");
			return;
		}
		{
			struct vfsconf vc;
			int rc = getvfsbyname(m[0].f_fstypename, &vc);

			r("rc=%d match=%d ", rc,
			    rc == 0 && strcmp(vc.vfc_name,
			    m[0].f_fstypename) == 0);
			errno = 0;
			rc = getvfsbyname("no-such-fs", &vc);
			r("miss=%d,%d", rc, rc ? errno : 0);
		}
		return;
	case 6:
		r("devnull=%d ", statvfs("/dev/null", &sv));
		r("bs=%d ", sv.f_bsize > 0);
		return;
	}
}

/* ---------------- signals ---------------- */

static void
x325_sig1(int i)
{
	if (!mkcase())
		return;
	switch (i) {
	case 0: {
		sigset_t s;
		int a, b, c, d, e, f;

		sigemptyset(&s);
		a = sigismember(&s, SIGINT);
		b = sigismember(&s, SIGTERM);
		sigfillset(&s);
		c = sigismember(&s, SIGINT);
		d = sigismember(&s, SIGKILL);
		e = sigismember(&s, SIGSTOP);
		sigemptyset(&s);
		sigaddset(&s, SIGUSR1);
		f = sigismember(&s, SIGUSR1);
		r("e=%d,%d f=%d,%d,%d add=%d ", a, b, c, d, e, f);
		r("del=%d ", sigdelset(&s, SIGUSR1));
		r("gone=%d ", sigismember(&s, SIGUSR1));
		errno = 0;
		a = sigaddset(&s, -1);
		b = errno;
		errno = 0;
		c = sigismember(&s, 999);
		r("bad=%d,%d bad2=%d,%d", a, b, c, errno);
		return;
	}
	case 1: {
		sigset_t set, old, cur;
		int a, b, c, d;

		sigemptyset(&set);
		sigaddset(&set, SIGUSR1);
		a = sigprocmask(SIG_BLOCK, &set, &old);
		sigprocmask(SIG_BLOCK, NULL, &cur);
		b = sigismember(&cur, SIGUSR1);
		c = sigprocmask(SIG_SETMASK, &old, NULL);
		sigprocmask(SIG_BLOCK, NULL, &cur);
		d = sigismember(&cur, SIGUSR1);
		r("blk=%d in=%d restore=%d out=%d", a, b, c, d);
		return;
	}
	case 2: {
		void (*h)(int);
		int a, b, c;

		h = bsd_signal(SIGUSR1, SIG_IGN);
		a = h == SIG_DFL ? 0 : h == SIG_IGN ? 1 : 2;
		h = bsd_signal(SIGUSR1, SIG_DFL);
		b = h == SIG_IGN ? 1 : h == SIG_DFL ? 0 : 2;
		h = signal(SIGUSR2, SIG_IGN);
		c = h == SIG_DFL ? 0 : h == SIG_IGN ? 1 : 2;
		signal(SIGUSR2, SIG_DFL);
		r("r1=%d r2=%d r3=%d", a, b, c);
		return;
	}
	case 3: {
		struct sigvec v, old, cur;
		int a, b, c, d;

		memset(&v, 0, sizeof v);
		v.sv_handler = SIG_IGN;
		a = sigvec(SIGUSR1, &v, &old);
		b = old.sv_handler == SIG_DFL ? 0 : old.sv_handler == SIG_IGN ? 1 : 2;
		c = sigvec(SIGUSR1, NULL, &cur);
		d = cur.sv_handler == SIG_IGN;
		r("set=%d old=%d get=%d cur=%d mask=%u flags=%d ", a, b, c, d,
		    (unsigned)cur.sv_mask, cur.sv_flags);
		v.sv_handler = SIG_DFL;
		sigvec(SIGUSR1, &v, NULL);
		return;
	}
	case 4: {
		stack_t ss, old, cur;
		int a, b, c;

		a = sigaltstack(NULL, &old);
		memset(&ss, 0, sizeof ss);
		ss.ss_sp = malloc(65536);
		ss.ss_size = 65536;
		ss.ss_flags = 0;
		b = sigaltstack(&ss, NULL);
		c = sigaltstack(NULL, &cur);
		r("get=%d oldflags=%d set=%d get2=%d flags=%d size=%d ", a,
		    old.ss_flags, b, c, cur.ss_flags, (int)cur.ss_size);
		sigaltstack(&old, NULL);
		free(ss.ss_sp);
		return;
	}
	case 5: {
		int a, b, c, d;

		a = sigsetmask(0);
		b = sigsetmask(1 << (SIGUSR1 - 1));
		c = sigsetmask(0);
		d = sigsetmask(a);
		r("old=%d prev=%d now=%d restore=%d", a, b, c, d);
		return;
	}
	case 6: {
		char buf[64];
		int rr;
		int a, b, c;

		a = strsignal(SIGINT) != NULL;
		b = strsignal(SIGKILL) != NULL;
		c = strsignal(12345) != NULL;
		memset(buf, 0, sizeof buf);
		rr = strsignal_r(SIGTERM, buf, sizeof buf);
		r("a=%d b=%d c=%d [%s] rp=%d ", a, b, c,
		    strsignal(SIGINT), rr);
		r("r=[%s] list=%d nerr=%d", buf, sys_siglist[SIGTERM] != NULL,
		    sys_nerr > 0);
		return;
	}
	}
}

/* ---------------- wide/byte stdio _l and unlocked ---------------- */

static void
x325_stdio_l1(int i)
{
	locale_t loc;
	FILE *f;
	int a, b, c;

	if (!mkcase())
		return;
	loc = newlocale(LC_ALL_MASK, "C", NULL);
	if (!loc) {
		r("SKIP newlocale failed");
		return;
	}
	switch (i) {
	case 0:
		f = tmpfile();
		if (!f) { r("SKIP tmpfile"); freelocale(loc); return; }
		a = (int)fputwc_l(L'a', f, loc);
		b = (int)fputwc_l(L'\n', f, loc);
		fflush(f);
		rewind(f);
		c = (int)fgetwc_l(f, loc);
		r("w=%d,%d read=%d ", a, b, c);
		r("r2=%d r3=%d eof=%d", (int)fgetwc_l(f, loc),
		    (int)fgetwc_l(f, loc), feof(f) != 0);
		fclose(f);
		break;
	case 1:
		f = tmpfile();
		if (!f) { r("SKIP tmpfile"); freelocale(loc); return; }
		fputwc_l(L'x', f, loc);
		fflush(f);
		rewind(f);
		a = (int)getwc_l(f, loc);
		b = (int)ungetwc_l((wint_t)a, f, loc);
		c = (int)getwc_l(f, loc);
		r("a=%d un=%d c=%d ", a, b, c);
		r("un2=%d ", (int)ungetwc_l(WEOF, f, loc));
		rewind(f);
		r("put=%d", (int)putwc_l(L'z', f, loc));
		fclose(f);
		break;
	case 2: {
		wchar_t wb[16];

		f = tmpfile();
		if (!f) { r("SKIP tmpfile"); freelocale(loc); return; }
		a = fputws_l(L"ab\ncd", f, loc);
		fflush(f);
		rewind(f);
		memset(wb, 0, sizeof wb);
		r("w=%d ", a);
		r("g1=%d ", fgetws_l(wb, 16, f, loc) != NULL);
		x325_wstr(wb);
		memset(wb, 0, sizeof wb);
		r("g2=%d ", fgetws_l(wb, 2, f, loc) != NULL);
		x325_wstr(wb);
		fclose(f);
		break;
	}
	case 3:
		f = tmpfile();
		if (!f) { r("SKIP tmpfile"); freelocale(loc); return; }
		r("q0=%d ", fwide(f, 0));
		r("set=%d ", fwide(f, 1));
		r("q1=%d ", fwide(f, 0));
		r("setb=%d ", fwide(f, -1));
		r("q2=%d", fwide(f, 0));
		fclose(f);
		break;
	case 4:
		f = tmpfile();
		if (!f) { r("SKIP tmpfile"); freelocale(loc); return; }
		fputs("abc", f);
		rewind(f);
		r("e0=%d f0=%d ", feof_unlocked(f), ferror_unlocked(f));
		r("c=%d,%d,%d,%d ", getc_unlocked(f), getc_unlocked(f),
		    getc_unlocked(f), getc_unlocked(f));
		r("e1=%d ", feof_unlocked(f) != 0);
		r("fn=%d ", fileno_unlocked(f) >= 0);
		clearerr_unlocked(f);
		r("e2=%d f2=%d", feof_unlocked(f), ferror_unlocked(f));
		fclose(f);
		break;
	case 5:
		f = tmpfile();
		if (!f) { r("SKIP tmpfile"); freelocale(loc); return; }
		fputs("abcdef", f);
		rewind(f);
		a = getc(f);
		b = fpurge(f);
		c = getc(f);
		r("g1=%d purge=%d g2=%d ", a, b, c);
		b = fpurge(f);
		c = fputs("xy", f);
		r("purge2=%d put=%d ", b, c);
		fflush(f);
		r("tell=%ld", (long)ftell(f));
		fclose(f);
		break;
	case 6: {
		wchar_t *ln;
		size_t len = 0;

		f = tmpfile();
		if (!f) { r("SKIP tmpfile"); freelocale(loc); return; }
		fputws_l(L"ab\ncd\n", f, loc);
		fflush(f);
		rewind(f);
		ln = fgetwln_l(f, &len, loc);
		r("n1=%d len=%d ", ln != NULL, (int)len);
		if (ln)
			x325_wstr(ln);
		ln = fgetwln_l(f, &len, loc);
		r("n2=%d len=%d", ln != NULL, (int)len);
		fclose(f);
		break;
	}
	}
	freelocale(loc);
}

/* ---------------- *_l conversions ---------------- */

static void
x325_conv_l1(int i)
{
	locale_t loc;

	if (!mkcase())
		return;
	loc = newlocale(LC_ALL_MASK, "C", NULL);
	if (!loc) {
		r("SKIP newlocale failed");
		return;
	}
	switch (i) {
	case 0: {
		char *e = NULL;

		r("a=%d b=%d ", atoi_l("42", loc), atoi_l("-7x", loc));
		r("c=%d d=%d ", atoi_l("  +13", loc), atoi_l("x", loc));
		r("f=%.3f g=%.3f h=%.3f ", atof_l("1.5", loc),
		    atof_l("1e2", loc), atof_l(".5x", loc));
		r("l=%ld ll=%lld ", atol_l("2147483648", loc),
		    atoll_l("9223372036854775808", loc));
		e = NULL;
		r("e=%d", strtol_l(" 12z", &e, 10, loc) == 12 &&
		    e != NULL && *e == 'z');
		return;
	}
	case 1: {
		char *e;
		const char *in;
		long long v;

		in = "0x1f";
		e = NULL;
		v = strtoll_l(in, &e, 0, loc);
		r("a=%lld,%d ", v, (int)(e - in));
		e = NULL;
		v = strtoll_l("-077", &e, 0, loc);
		r("b=%lld ", v);
		in = "zz";
		e = NULL;
		v = strtoll_l(in, &e, 36, loc);
		r("c=%lld,%d ", v, (int)(e - in));
		errno = 0;
		v = strtoll_l("9223372036854775808", &e, 10, loc);
		r("d=%lld,%d ", v, errno);
		errno = 0;
		v = strtoll_l("-9223372036854775809", &e, 10, loc);
		r("e=%lld,%d ", v, errno);
		errno = 0;
		r("f=%llu,%d", strtoull_l("-1", &e, 10, loc), errno);
		return;
	}
	case 2: {
		char *e;
		const char *in;
		intmax_t im;
		uintmax_t um;

		errno = 0;
		im = strtoimax_l("170141183460469231731687303715884105728",
		    &e, 10, loc);
		r("a=%lld,%d ", (long long)im, errno);
		errno = 0;
		um = strtoumax_l("-2", &e, 10, loc);
		r("b=%llu,%d ", (unsigned long long)um, errno);
		in = "0b101";
		im = strtoimax_l(in, &e, 2, loc);
		r("c=%lld,%d ", (long long)im, (int)(e - in));
		r("d=%lld", (long long)strtoimax_l("  -42", &e, 10, loc));
		return;
	}
	case 3: {
		char *e;
		const char *in;

		r("f=%.6g ", strtof_l("0x1.8p1", &e, loc));
		r("d=%.6g ", strtod_l("1e400", &e, loc));
		r("g=%.6g ", strtod_l("inf", &e, loc));
		r("h=%.6g ", strtod_l("-inf", &e, loc));
		r("n=%d ", strtod_l("nan", &e, loc) != strtod_l("nan", &e, loc));
		r("L=%.6Lg ", strtold_l("0x1p3", &e, loc));
		in = "  .5e-1x";
		r("p=%.6g,%d", strtod_l(in, &e, loc), (int)(e - in));
		return;
	}
	case 4: {
		static const unsigned char cs[] = { 0, 'a', 'A', '5', ' ',
		    '\t', 0x80, 0xff };
		int k;

		for (k = 0; k < 8; k++) {
			int c = cs[k];

			r("%02x:%d%d%d%d%d%d ", c, isalnum_l(c, loc) != 0,
			    isalpha_l(c, loc) != 0, isdigit_l(c, loc) != 0,
			    isspace_l(c, loc) != 0, isxdigit_l(c, loc) != 0,
			    isprint_l(c, loc) != 0);
		}
		r("eof=%d", isalnum_l(EOF, loc));
		return;
	}
	case 5: {
		wctrans_t wt;
		wctype_t wc;

		r("lo=%d,%d,%d,%d ", tolower_l('A', loc), tolower_l('a', loc),
		    tolower_l('0', loc), tolower_l(0x80, loc));
		r("up=%d,%d ", toupper_l('a', loc), toupper_l('A', loc));
		r("wlo=%x wup=%x ", (unsigned)towlower_l(L'A', loc),
		    (unsigned)towupper_l(L'a', loc));
		wc = wctype_l("alpha", loc);
		r("wc=%d,%d,%d ", wc != 0, iswctype_l(L'a', wc, loc) != 0,
		    iswctype_l(L'1', wc, loc) != 0);
		wt = wctrans_l("toupper", loc);
		r("wt=%d,%x", wt != 0, (unsigned)towctrans_l(L'a', wt, loc));
		return;
	}
	case 6: {
		wchar_t *e;
		const wchar_t *in = L"  .25x";

		r("a=%ld ", wcstol_l(L"42", &e, 10, loc));
		r("b=%lu ", wcstoul_l(L"-1", &e, 10, loc));
		r("c=%.6g ", wcstod_l(L"1.5", &e, loc));
		r("d=%.6Lg ", wcstold_l(L"0x1p3", &e, loc));
		r("e=%.6g,%d", wcstod_l(in, &e, loc), (int)(e - in));
		return;
	}
	}
	freelocale(loc);
}

/* ---------------- mkpath/mkstemp _np ---------------- */

static void
x325_mkpath1(int i)
{
	if (!mkcase())
		return;
	umask(0);
	switch (i) {
	case 0:
		r("mk=%d ", mkpath_np("a/b/cd", 0755));
		x325_mode("a", "a");
		x325_mode("b", "a/b");
		x325_mode("cd", "a/b/cd");
		r("again=%d ", mkpath_np("a/b/cd", 0755));
		return;
	case 1:
		errno = 0;
		r("empty=%d,%d ", mkpath_np("", 0755), errno);
		x325_touch("f");
		errno = 0;
		r("file=%d,%d ", mkpath_np("f/x", 0755), errno);
		errno = 0;
		r("dot=%d,%d", mkpath_np("a/../b", 0755), errno);
		return;
	case 2: {
		int dfd = open(".", O_RDONLY);

		r("mk=%d ", mkpathat_np(dfd, "d1/d2", 0700));
		x325_mode("d1", "d1");
		x325_mode("d2", "d1/d2");
		r("mk2=%d ", mkpathat_np(AT_FDCWD, "d1/d3", 0711));
		x325_mode("d3", "d1/d3");
		close(dfd);
		return;
	}
	case 3: {
		char tmpl[64] = "dtXXXXXX";
		char *res = mkdtempat_np(AT_FDCWD, tmpl);

		r("res=%d ", res != NULL);
		if (res) {
			r("prefix=%d ", strncmp(res, "dt", 2) == 0);
			{
				struct stat st;

				r("dir=%d ", stat(res, &st) == 0 &&
				    S_ISDIR(st.st_mode));
			}
		}
		return;
	}
	case 4: {
		char t1[64] = "sfXXXXXX.txt";
		char t2[64] = "saXXXXXX";
		int fd, fl;

		fd = mkstempsat_np(AT_FDCWD, t1, 4);
		r("fd=%d ", fd >= 0);
		r("suf=%d exists=%d ", fd >= 0 &&
		    strcmp(t1 + strlen(t1) - 4, ".txt") == 0,
		    fd >= 0 && access(t1, F_OK) == 0);
		if (fd >= 0)
			close(fd);
		fd = mkostempsat_np(AT_FDCWD, t2, 0, O_APPEND);
		r("fd2=%d ", fd >= 0);
		if (fd >= 0) {
			fl = fcntl(fd, F_GETFL);
			r("app=%d", (fl & O_APPEND) != 0);
			close(fd);
		}
		return;
	}
	case 5: {
		filesec_t fs = filesec_init();
		mode_t m = 0640;
		int got = 0;
		int fd;

		r("init=%d ", fs != NULL);
		if (!fs)
			return;
		r("prop=%d ", filesec_set_property(fs, FILESEC_MODE, &m));
		fd = openx_np("ox", O_CREAT | O_RDWR, fs);
		r("open=%d ", fd >= 0);
		x325_mode("mode", "ox");
		r("query=%d ", filesec_query_property(fs, FILESEC_MODE, &got));
		r("got=%o ", (unsigned)got);
		m = 0600;
		filesec_set_property(fs, FILESEC_MODE, &m);
		r("fchmod=%d ", fchmodx_np(fd, fs));
		x325_mode("mode2", "ox");
		close(fd);
		filesec_free(fs);
		return;
	}
	case 6: {
		filesec_t fs = filesec_init();
		mode_t m = 0750;
		int rc;

		filesec_set_property(fs, FILESEC_MODE, &m);
		rc = mkdirx_np("dx", fs);
		r("mkdir=%d ", rc);
		x325_mode("dx", "dx");
		rc = mkfifox_np("fx", fs);
		r("fifo=%d ", rc);
		x325_mode("fx", "fx");
		r("chmod=%d ", chmodx_np("dx", fs));
		x325_mode("dx2", "dx");
		filesec_free(fs);
		x325_touch("t");
		symlink("t", "sl");
		errno = 0;
		rc = lchmod("sl", 0600);
		r("lchmod=%d,%d ", rc, rc ? errno : 0);
		return;
	}
	}
}

/* ---------------- pty ---------------- */

static void
x325_pty1(int i)
{
	int m = -1, s = -1;
	char name[128];

	if (!mkcase())
		return;
	switch (i) {
	case 0: {
		struct termios tio;
		struct winsize ws = { 24, 80, 0, 0 };

		memset(&tio, 0, sizeof tio);
		memset(name, 0, sizeof name);
		r("open=%d ", openpty(&m, &s, name, &tio, &ws));
		if (m < 0 || s < 0) {
			r("SKIP openpty failed");
			return;
		}
		r("m=%d s=%d name=%d ", m >= 0, s >= 0, name[0] != 0);
		r("isatty=%d,%d ", isatty(m), isatty(s));
		r("ttyname=%d ", ttyname(s) != NULL);
		r("match=%d ", ttyname(s) && strstr(ttyname(s), name) != NULL);
		close(m);
		close(s);
		return;
	}
	case 1: {
		char *p1, *p2;

		if (openpty(&m, &s, name, NULL, NULL) != 0) {
			r("SKIP openpty failed");
			return;
		}
		p1 = ptsname(m);
		r("pts=%d ", p1 != NULL);
		r("eq=%d ", p1 && strstr(p1, name) != NULL);
		p1 = p1 ? strdup(p1) : NULL;
		r("grant=%d ", grantpt(m));
		r("unlock=%d ", unlockpt(m));
		p2 = ptsname(m);
		r("same=%d", p1 && p2 && strcmp(p1, p2) == 0);
		free(p1);
		close(m);
		close(s);
		return;
	}
	case 2: {
		struct termios t, t2;
		tcflag_t old;

		if (openpty(&m, &s, name, NULL, NULL) != 0) {
			r("SKIP openpty failed");
			return;
		}
		r("get=%d ", tcgetattr(s, &t));
		old = t.c_lflag;
		t.c_lflag &= ~ECHO;
		r("set=%d ", tcsetattr(s, TCSANOW, &t));
		r("get2=%d ", tcgetattr(s, &t2));
		r("echo=%d ", (t2.c_lflag & ECHO) != 0);
		t.c_lflag = old;
		tcsetattr(s, TCSANOW, &t);
		close(m);
		close(s);
		return;
	}
	case 3: {
		struct winsize w = { 33, 111, 0, 0 }, q;

		if (openpty(&m, &s, name, NULL, NULL) != 0) {
			r("SKIP openpty failed");
			return;
		}
		r("set=%d ", ioctl(s, TIOCSWINSZ, &w));
		memset(&q, 0, sizeof q);
		r("get=%d ", ioctl(m, TIOCGWINSZ, &q));
		r("%d,%d", q.ws_row, q.ws_col);
		close(m);
		close(s);
		return;
	}
	case 4: {
		char buf[32];
		int n;

		if (openpty(&m, &s, name, NULL, NULL) != 0) {
			r("SKIP openpty failed");
			return;
		}
		r("w=%d ", (int)write(m, "hi\n", 3));
		memset(buf, 0, sizeof buf);
		n = x325_rd(s, buf, sizeof buf);
		r("n=%d [%s]", n, esc(buf));
		close(m);
		close(s);
		return;
	}
	case 5: {
		char buf[32];
		int n;

		if (openpty(&m, &s, name, NULL, NULL) != 0) {
			r("SKIP openpty failed");
			return;
		}
		r("w=%d ", (int)write(s, "yo\n", 3));
		memset(buf, 0, sizeof buf);
		n = x325_rd(m, buf, sizeof buf);
		r("n=%d [%s] ", n, esc(buf));
		close(s);
		s = -1;
		errno = 0;
		n = (int)read(m, buf, sizeof buf);
		r("eof=%d,%d", n, n < 0 ? errno : 0);
		close(m);
		return;
	}
	case 6: {
		pid_t p;
		int st = 0;

		p = forkpty(&m, NULL, NULL, NULL);
		if (p == 0)
			_exit(isatty(0) && isatty(1) && isatty(2) ? 0 : 3);
		r("pid=%d ", p > 0);
		if (p > 0) {
			waitpid(p, &st, 0);
			r("exit=%d ", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
			close(m);
		}
		return;
	}
	}
}

/* ---------------- vis ---------------- */

static void
x325_vis_show(const char *tag, const char *buf, int rc)
{
	r("%s rc=%d [%s] ", tag, rc, rc >= 0 ? escb(buf, (size_t)rc) : "");
}

static void
x325_vis1(int i)
{
	char buf[256];
	char *ap = NULL;
	int rc;

	if (!mkcase())
		return;
	switch (i) {
	case 0:
		memset(buf, 0, sizeof buf);
		rc = strnvisx(buf, sizeof buf, "a\tb\nc\001d\\e", 12,
		    VIS_CSTYLE | VIS_TAB);
		x325_vis_show("a", buf, rc);
		return;
	case 1: {
		static const int fl[] = { VIS_OCTAL, VIS_CSTYLE, VIS_SAFE,
		    VIS_WHITE, VIS_GLOB, VIS_HTTPSTYLE, VIS_MIMESTYLE,
		    VIS_SHELL };
		int k;

		for (k = 0; k < 8; k++) {
			memset(buf, 0, sizeof buf);
			rc = strnvisx(buf, sizeof buf, "a b\t\n\"<>&?#[]*",
			    12, fl[k]);
			x325_vis_show("f", buf, rc);
		}
		return;
	}
	case 2:
		memset(buf, 0, sizeof buf);
		rc = strsvisx(buf, "xaybz\001", 7, VIS_CSTYLE, "xyz");
		x325_vis_show("a", buf, rc);
		return;
	case 3: {
		const char *in = "a\tb";
		int end = -1;

		memset(buf, 0, sizeof buf);
		rc = strsenvisx(buf, sizeof buf, in, 3, VIS_CSTYLE, "xy", &end);
		x325_vis_show("a", buf, rc);
		r("end=%d ", end);
		return;
	}
	case 4: {
		static const char *const t[] = { "\\n\\t\\040\\101",
		    "\\x41\\\\", "a\\qb", "\\n" };
		int k;

		for (k = 0; k < 4; k++) {
			memset(buf, 0, sizeof buf);
			rc = strnunvisx(buf, sizeof buf, t[k], 0);
			x325_vis_show("u", buf, rc);
			memset(buf, 0, sizeof buf);
			rc = strnunvisx(buf, sizeof buf, t[k], VIS_NOESCAPE);
			x325_vis_show("n", buf, rc);
		}
		return;
	}
	case 5:
		rc = stravis(&ap, "a\tb\nc", VIS_CSTYLE);
		r("rc=%d [%s] ", rc, ap ? esc(ap) : "(null)");
		free(ap);
		return;
	case 6: {
		char *vp;

		memset(buf, 0, sizeof buf);
		vp = nvis(buf, sizeof buf, ' ', VIS_CSTYLE, '<');
		x325_vis_show("n", buf, vp ? (int)strlen(buf) : -1);
		memset(buf, 0, sizeof buf);
		vp = svis(buf, 'x', VIS_CSTYLE, 'y', "xyz");
		x325_vis_show("s", buf, vp ? (int)strlen(buf) : -1);
		return;
	}
	}
}

/* ---------------- strhash + db ---------------- */

static int
x325_hash_count_cb(char *k, void *d, void *arg)
{
	(void)k;
	(void)d;
	(*(int *)arg)++;
	return 0;
}

static int
x325_hash_count(void *h)
{
	int n = 0;

	hash_traverse(h, x325_hash_count_cb, &n);
	return n;
}

static int
x325_hash_cb(char *k, void *d, void *arg)
{
	char *keys = arg;

	(void)d;
	if (strlen(keys) + strlen(k) + 2 < 120)
		strcat(keys, k), strcat(keys, ",");
	return 0;
}

static int x325_replace_calls;

static void
x325_replace_cb(void *d)
{
	(void)d;
	x325_replace_calls++;
}

static void
x325_nuke_cb(char *k, void *d)
{
	(void)k;
	(void)d;
	x325_replace_calls++;
}

static void
x325_hash1(int i)
{
	void *h;
	char keys[128];

	if (!mkcase())
		return;
	switch (i) {
	case 0:
		h = hash_create(8);
		r("create=%d ", h != NULL);
		if (!h)
			return;
		keys[0] = 0;
		hash_traverse(h, x325_hash_cb, keys);
		r("keys=[%s] ", keys);
		hash_search(h, "k1", "v1", NULL);
		keys[0] = 0;
		hash_traverse(h, x325_hash_cb, keys);
		r("keys2=[%s]", keys);
		return;
	case 1: {
		void *a, *b, *c;

		h = hash_create(8);
		if (!h) { r("create=null"); return; }
		a = hash_search(h, "k1", "v1", NULL);
		b = hash_search(h, "k1", NULL, NULL);
		c = hash_search(h, "k1", "v2", NULL);
		r("a=%d b=%d c=%d ", a != NULL, b == a, c == a);
		r("find=[%s]", (char *)hash_search(h, "k1", NULL, NULL));
		return;
	}
	case 2:
		h = hash_create(8);
		if (!h) { r("create=null"); return; }
		x325_replace_calls = 0;
		hash_search(h, "k1", "v1", NULL);
		hash_search(h, "k1", "v2", x325_replace_cb);
		r("calls=%d ", x325_replace_calls);
		r("val=[%s]", (char *)hash_search(h, "k1", NULL, NULL));
		return;
	case 3: {
		int k;
		char expect[64];

		h = hash_create(16);
		if (!h) { r("create=null"); return; }
		for (k = 0; k < 5; k++) {
			char key[8], val[8];

			snprintf(key, sizeof key, "k%d", k);
			snprintf(val, sizeof val, "v%d", k);
			hash_search(h, strdup(key), strdup(val), NULL);
		}
		keys[0] = 0;
		hash_traverse(h, x325_hash_cb, keys);
		strcpy(expect, keys);
		r("keys=[%s] ", keys);
		r("n=%d ", x325_hash_count(h));
		{
			char *sl[16];
			int n = 0, j;
			char *p, *q;

			for (p = expect; *p; ) {
				q = strchr(p, ',');
				if (!q) break;
				*q = 0;
				sl[n++] = p;
				p = q + 1;
			}
			qsort(sl, (size_t)n, sizeof sl[0], x318_cmp_str);
			r("sorted=[");
			for (j = 0; j < n; j++)
				r("%s%s", j ? "," : "", sl[j]);
			r("] n=%d", n);
		}
		return;
	}
	case 4:
		h = hash_create(8);
		if (!h) { r("create=null"); return; }
		x325_replace_calls = 0;
		hash_search(h, strdup("a"), strdup("1"), NULL);
		hash_search(h, strdup("b"), strdup("2"), NULL);
		hash_destroy(h, "a", x325_nuke_cb);
		r("nuke=%d ", x325_replace_calls);
		keys[0] = 0;
		hash_traverse(h, x325_hash_cb, keys);
		r("keys=[%s]", keys);
		return;
	case 5:
		h = hash_create(8);
		if (!h) { r("create=null"); return; }
		x325_replace_calls = 0;
		hash_search(h, strdup("a"), strdup("1"), NULL);
		hash_search(h, strdup("b"), strdup("2"), NULL);
		hash_purge(h, x325_nuke_cb);
		r("purge=%d ", x325_replace_calls);
		r("n=%d", x325_hash_count(h));
		return;
	case 6: {
		DB *db = dbopen(NULL, O_RDWR, 0, DB_HASH, NULL);
		DBT k, d;
		char kb[8], vb[8];
		int kk, rc;

		r("open=%d ", db != NULL);
		if (!db)
			return;
		for (kk = 0; kk < 5; kk++) {
			snprintf(kb, sizeof kb, "k%d", kk);
			snprintf(vb, sizeof vb, "v%d", kk);
			memset(&k, 0, sizeof k);
			memset(&d, 0, sizeof d);
			k.data = kb;
			k.size = (u_int)strlen(kb);
			d.data = vb;
			d.size = (u_int)strlen(vb);
			db->put(db, &k, &d, 0);
		}
		memset(&k, 0, sizeof k);
		strcpy(kb, "k3");
		k.data = kb;
		k.size = 2;
		rc = db->get(db, &k, &d, 0);
		r("get=%d [%.*s] ", rc, rc == 0 ? (int)d.size : 0,
		    rc == 0 ? (char *)d.data : "");
		keys[0] = 0;
		rc = db->seq(db, &k, &d, R_FIRST);
		while (rc == 0) {
			strncat(keys, (char *)k.data, k.size);
			strcat(keys, ",");
			rc = db->seq(db, &k, &d, R_NEXT);
		}
		r("seq=[%s] ", keys);
		memset(&k, 0, sizeof k);
		strcpy(kb, "k3");
		k.data = kb;
		k.size = 2;
		r("del=%d ", db->del(db, &k, 0));
		r("get2=%d ", db->get(db, &k, &d, 0));
		r("close=%d", db->close(db));
		return;
	}
	}
}

/* ---------------- allocation ---------------- */

static void
x325_alloc1(int i)
{
	void *p, *q;

	if (!mkcase())
		return;
	switch (i) {
	case 0:
		p = malloc(0);
		r("m0=%d ", p != NULL);
		free(p);
		free(NULL);
		p = malloc(100);
		r("size=%d ", (int)malloc_size(p) >= 100);
		r("good=%d ", (int)malloc_good_size(100) >= 100);
		free(p);
		return;
	case 1:
		errno = 0;
		p = calloc(SIZE_MAX / 2, 4);
		r("ov=%d,%d ", p == NULL, p ? 0 : errno);
		free(p);
		p = calloc(0, 0);
		r("z=%d ", p != NULL);
		free(p);
		p = calloc(16, 8);
		{
			int k, z = 1;
			const unsigned char *c = p;

			for (k = 0; k < 128; k++)
				if (c[k]) z = 0;
			r("zero=%d", z);
		}
		free(p);
		return;
	case 2:
		p = realloc(NULL, 16);
		r("rnull=%d ", p != NULL);
		if (!p)
			return;
		strcpy(p, "abc");
		q = realloc(p, 64);
		r("grow=%d ", q != NULL && strcmp(q, "abc") == 0);
		free(q);
		return;
	case 3: {
		void *m = NULL;
		int rc;

		rc = posix_memalign(&m, 3, 32);
		r("bad=%d ", rc);
		free(m);
		m = NULL;
		rc = posix_memalign(&m, 64, 100);
		r("a64=%d,%d ", rc, m && ((uintptr_t)m % 64) == 0);
		free(m);
		m = NULL;
		rc = posix_memalign(&m, 0, 32);
		r("a0=%d ", rc);
		free(m);
		m = aligned_alloc(64, 128);
		r("aa=%d,%d ", m != NULL, m && ((uintptr_t)m % 64) == 0);
		free(m);
		return;
	}
	case 4: {
		long ps = sysconf(_SC_PAGESIZE);

		p = valloc(100);
		r("ps=%ld ", ps);
		r("al=%d size=%d", p != NULL && (long)((uintptr_t)p % (uintptr_t)ps) == 0,
		    (int)malloc_size(p) >= 100);
		free(p);
		return;
	}
	case 5: {
		malloc_zone_t *z = malloc_default_zone();

		r("zone=%d ", z != NULL);
		p = malloc_zone_malloc(z, 128);
		r("p=%d size=%d", p != NULL,
		    p ? (int)malloc_size(p) >= 128 : 0);
		free(p);
		return;
	}
	case 6:
		p = malloc(8);
		strcpy(p, "abc");
		q = reallocf(p, 32);
		r("ok=%d eq=%d ", q != NULL, q && strcmp(q, "abc") == 0);
		free(q);
		return;
	}
}

/* ---------------- sort variants ---------------- */

struct x325_sk {
	int key;
	int idx;
};

static int
x325_cmp_int(const void *a, const void *b)
{
	int x = *(const int *)a, y = *(const int *)b;

	return x < y ? -1 : x > y ? 1 : 0;
}

static int
x325_cmp_sk(const void *a, const void *b)
{
	const struct x325_sk *x = a, *y = b;

	return x->key < y->key ? -1 : x->key > y->key ? 1 : 0;
}

static int
x325_cmp_r(void *thunk, const void *a, const void *b)
{
	int x = *(const int *)a, y = *(const int *)b;
	int *n = thunk;

	(*n)++;
	return x < y ? -1 : x > y ? 1 : 0;
}

static void
x325_sort1(int i)
{
	int a[64], b[64], k;

	for (k = 0; k < 64; k++)
		a[k] = (k * 37 + 11) % 64;
	switch (i) {
	case 0:
		memcpy(b, a, sizeof a);
		qsort_b(b, 64, sizeof b[0], ^int(const void *x, const void *y) {
			return *(const int *)x - *(const int *)y;
		});
		r("q=%d,%d,%d ", b[0], b[32], b[63]);
		{
			int ok = 1;

			for (k = 1; k < 64; k++)
				if (b[k - 1] > b[k])
					ok = 0;
			r("sorted=%d", ok);
		}
		return;
	case 1:
		memcpy(b, a, sizeof a);
		qsort(b, 64, sizeof b[0], x325_cmp_int);
		for (k = 0; k < 64; k++)
			a[k] = (k * 37 + 11) % 64;
		heapsort_b(a, 64, sizeof a[0], ^int(const void *x, const void *y) {
			return *(const int *)x - *(const int *)y;
		});
		r("h=%d ", memcmp(a, b, sizeof a) == 0);
		for (k = 0; k < 64; k++)
			a[k] = (k * 37 + 11) % 64;
		mergesort_b(a, 64, sizeof a[0], ^int(const void *x, const void *y) {
			return *(const int *)x - *(const int *)y;
		});
		r("m=%d", memcmp(a, b, sizeof a) == 0);
		return;
	case 2: {
		struct x325_sk s[8] = { { 2, 0 }, { 1, 1 }, { 2, 2 }, { 0, 3 },
		    { 1, 4 }, { 2, 5 }, { 0, 6 }, { 1, 7 } };

		mergesort(s, 8, sizeof s[0], x325_cmp_sk);
		r("k=[");
		for (k = 0; k < 8; k++)
			r("%d:%d ", s[k].key, s[k].idx);
		r("]");
		return;
	}
	case 3: {
		int n = 0;

		qsort_r(a, 64, sizeof a[0], &n, x325_cmp_r);
		r("calls=%d first=%d last=%d", n, a[0], a[63]);
		return;
	}
	case 4:
		a[0] = 99;
		qsort(a, 0, sizeof a[0], x325_cmp_int);
		qsort(a + 1, 1, sizeof a[0], x325_cmp_int);
		r("n0=%d n1=%d", a[0], a[1]);
		return;
	case 5: {
		int key = 42;
		int *hit = bsearch_b(&key, a, 64, sizeof a[0],
		    ^int(const void *x, const void *y) {
			return *(const int *)x - *(const int *)y;
		});
		r("hit=%d ", hit != NULL && *hit == key);
		key = 1000;
		hit = bsearch_b(&key, a, 64, sizeof a[0],
		    ^int(const void *x, const void *y) {
			return *(const int *)x - *(const int *)y;
		});
		r("miss=%d", hit == NULL);
		return;
	}
	case 6: {
		int c[100], d[100];
		int sum = 0;

		for (k = 0; k < 100; k++)
			c[k] = (k * 53 + 7) % 100;
		memcpy(d, c, sizeof c);
		psort(c, 100, sizeof c[0], x325_cmp_int);
		{
			int n = 0;

			psort_r(d, 100, sizeof d[0], &n, x325_cmp_r);
			for (k = 0; k < 100; k++)
				sum += c[k];
			r("ps=%d pr=%d sum=%d", memcmp(c, d, sizeof c) == 0,
			    n > 0, sum);
		}
		return;
	}
	}
}

/* ---------------- printf_l ---------------- */

static void
x325_vsn_l(char *buf, size_t n, locale_t loc, const char *fmt, ...)
{
	va_list ap;
	int rc;

	va_start(ap, fmt);
	rc = vsnprintf_l(buf, n, loc, fmt, ap);
	va_end(ap);
	r("rc=%d out=[%s] ", rc, esc(buf));
}

static void
x325_vdprintf_l(int fd, locale_t loc, const char *fmt, ...)
{
	va_list ap;
	int rc;

	va_start(ap, fmt);
	rc = vdprintf_l(fd, loc, fmt, ap);
	va_end(ap);
	r("rc=%d ", rc);
}

static void
x325_printf_l1(int i)
{
	locale_t loc;
	char buf[128];
	int fd, n;
	char rb[128];

	if (!mkcase())
		return;
	loc = newlocale(LC_ALL_MASK, "C", NULL);
	if (!loc) {
		r("SKIP newlocale failed");
		return;
	}
	switch (i) {
	case 0:
		memset(buf, 0, sizeof buf);
		n = snprintf_l(buf, sizeof buf, loc, "%d %s %.2f %5.3d",
		    42, "hi", 3.14159, 7);
		r("n=%d [%s]", n, esc(buf));
		break;
	case 1:
		{
			char *p = NULL;

			n = asprintf_l(&p, loc, "%s-%d", "ab", 7);
			r("n=%d [%s] ", n, p ? esc(p) : "(null)");
			free(p);
			x325_vsn_l(buf, sizeof buf, loc, "%04x:%s", 255, "q");
		}
		break;
	case 2:
		fd = open("pf", O_CREAT | O_TRUNC | O_RDWR, 0644);
		{
			FILE *f = fdopen(fd, "w");

			n = fprintf_l(f, loc, "a=%d b=%s\n", 5, "six");
			fflush(f);
			rewind(f);
			memset(rb, 0, sizeof rb);
			r("n=%d ", n);
			r("back=[%s] ", esc(fgets(rb, sizeof rb, f) ? rb : ""));
			fclose(f);
		}
		break;
	case 3:
		fd = open("pf", O_CREAT | O_TRUNC | O_RDWR, 0644);
		n = dprintf_l(fd, loc, "x=%c y=%ld\n", 'z', 123456L);
		lseek(fd, 0, SEEK_SET);
		memset(rb, 0, sizeof rb);
		{
			int m = (int)read(fd, rb, sizeof rb - 1);

			rb[m] = 0;
		}
		r("n=%d back=[%s]", n, esc(rb));
		close(fd);
		break;
	case 4:
		fd = open("pf", O_CREAT | O_TRUNC | O_RDWR, 0644);
		x325_vdprintf_l(fd, loc, "%s:%d\n", "vd", 9);
		lseek(fd, 0, SEEK_SET);
		memset(rb, 0, sizeof rb);
		{
			int m = (int)read(fd, rb, sizeof rb - 1);

			rb[m] = 0;
		}
		r("back=[%s] ", esc(rb));
		x325_vsn_l(buf, sizeof buf, loc, "%s %d %.1f", "vsn", -3, 2.5);
		close(fd);
		break;
	case 5:
		memset(buf, 0, sizeof buf);
		n = snprintf_l(buf, sizeof buf, loc, "%'d|%d%n", 1234567, 8, &fd);
		r("n=%d [%s] fd=%d", n, esc(buf), fd);
		break;
	case 6:
		memset(buf, 'Z', sizeof buf);
		n = snprintf_l(buf, 4, loc, "%s", "abcdef");
		r("n=%d [%s] tail=%d ", n, esc(buf), buf[4] == 'Z');
		memset(buf, 'Z', sizeof buf);
		n = snprintf_l(buf, 0, loc, "%s", "abcdef");
		r("n0=%d [%s]", n, buf[0] == 'Z' ? "" : buf);
		break;
	}
	freelocale(loc);
}

/* ---------------- registration ---------------- */

static void
c325_register(void)
{
	int i, before;

	c318_register();
	before = c183_ncases;
	for (i = 0; i < 7; i++)
		addf("acl325", i, x325_acl1);
	for (i = 0; i < 7; i++)
		addf("inet325", i, x325_inet1);
	for (i = 0; i < 7; i++)
		addf("uuid325", i, x325_uuid1);
	for (i = 0; i < 7; i++)
		addf("utx325", i, x325_utx1);
	for (i = 0; i < 7; i++)
		addf("mnt325", i, x325_mnt1);
	for (i = 0; i < 7; i++)
		addf("sig325", i, x325_sig1);
	for (i = 0; i < 7; i++)
		addf("stdio_l325", i, x325_stdio_l1);
	for (i = 0; i < 7; i++)
		addf("conv_l325", i, x325_conv_l1);
	for (i = 0; i < 7; i++)
		addf("mkpath325", i, x325_mkpath1);
	for (i = 0; i < 7; i++)
		addf("pty325", i, x325_pty1);
	for (i = 0; i < 7; i++)
		addf("vis325", i, x325_vis1);
	for (i = 0; i < 7; i++)
		addf("hash325", i, x325_hash1);
	for (i = 0; i < 7; i++)
		addf("alloc325", i, x325_alloc1);
	for (i = 0; i < 7; i++)
		addf("sort325", i, x325_sort1);
	for (i = 0; i < 7; i++)
		addf("printf_l325", i, x325_printf_l1);
	if (c183_ncases != before + 105) {
		fprintf(stderr, "C325: case table overflow (%d + 105 != %d)\n",
		    before, c183_ncases);
		exit(2);
	}
}

/* ---------------- main ---------------- */

int
main(int argc, char **argv)
{
	int i, check = argc >= 3 && strcmp(argv[1], "--check") == 0;
	int n = 0, matched = 0, diffs = 0, skipped = 0;

	if (argc >= 2 && argv[1][0] == '-' && argv[1][1] == '-' && !check)
		return c318_unused_main(argc, argv);
	self_path = argv[0];
	setlocale(LC_ALL, "C");
	unsetenv("LANG");
	unsetenv("LC_ALL");
	setenv("TZ", "UTC0", 1);
	tzset();
	setenv("HOME", "/c183home", 1);
	{ struct passwd *pw; struct group *gr;
	  setpwent(); pw = getpwent(); (void)pw; endpwent();
	  setgrent(); gr = getgrent(); (void)gr; endgrent(); }
	snprintf(c183_wd, sizeof(c183_wd), "/tmp/c325.XXXXXX");
	if (!mkdtemp(c183_wd)) {
		fprintf(stderr, "C325: cannot create work dir\n");
		return 2;
	}
	c325_register();

	if (!check) {
		const char *only = getenv("C325_ONLY");

		for (i = 0; i < c183_ncases; i++) {
			char out[MAXRES];

			if (only && !strstr(c183_cases[i].name, only))
				continue;
			run_case(&c183_cases[i], out, sizeof out);
			printf("c325.%s=%s\n", c183_cases[i].name, out);
		}
		rmrf(c183_wd);
		return 0;
	}
	{
		FILE *f = fopen(argv[2], "r");
		char line[8192];

		if (!f) {
			fprintf(stderr, "C325: cannot open golden %s\n",
			    argv[2]);
			rmrf(c183_wd);
			return 2;
		}
		while (fgets(line, sizeof line, f)) {
			char *eq = strchr(line, '=');
			const char *host;
			char out[MAXRES];
			int j, found = 0;

			line[strcspn(line, "\r\n")] = 0;
			if (line[0] == '#' || !eq)
				continue;
			*eq = 0;
			host = eq + 1;
			n++;
			for (j = 0; j < c183_ncases; j++) {
				char key[128];

				snprintf(key, sizeof key, "c325.%s",
				    c183_cases[j].name);
				if (strcmp(key, line) != 0)
					continue;
				found = 1;
				if (strncmp(host, "CRASH", 5) == 0) {
					skipped++;
					break;
				}
				run_case(&c183_cases[j], out, sizeof out);
				if (strncmp(out, "SKIP", 4) == 0) {
					skipped++;
					printf("C325-SKIP %s host=%s guest=%s\n",
					    c183_cases[j].name, host, out);
				} else if (strcmp(out, host) == 0)
					matched++;
				else {
					diffs++;
					printf("C325-DIFF %s host=%s guest=%s\n",
					    c183_cases[j].name, host, out);
				}
				break;
			}
			if (!found) {
				diffs++;
				printf("C325-DIFF %s host=%s guest=(missing)\n",
				    line, host);
			}
		}
		fclose(f);
	}
	n -= skipped;
	printf("C325-CHECK %s n=%d matched=%d diffs=%d skipped=%d\n",
	    diffs == 0 ? "PASS" : "FAIL", n, matched, diffs, skipped);
	rmrf(c183_wd);
	return diffs == 0 ? 0 : 1;
}
