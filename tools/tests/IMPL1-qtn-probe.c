/*
 * IMPL1-qtn-probe.c: host/guest parity probe for libquarantine.
 * Clean-room implementation from Docs/specs/libquarantine.md (interoperability,
 * Indian Copyright Act s52(1)(ab)); no Apple code.
 *
 * Every symbol is resolved with dlsym, so the same source builds against the
 * Apple host SDK and the ravynOS SDK.  Paths contain the pid but are never
 * printed, and wall-clock timestamps are masked, so the output is
 * byte-identical on both sides.  Only behaviour that does not depend on
 * privilege is printed (the guest probe runs as root, the host as a user).
 */
#define _DARWIN_C_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/xattr.h>
#include <time.h>
#include <unistd.h>

static const char *names[] = {
	"_qtn_error", "_qtn_file_alloc", "_qtn_file_apply_to_fd",
	"_qtn_file_apply_to_mount_point", "_qtn_file_apply_to_path",
	"_qtn_file_clone", "_qtn_file_free", "_qtn_file_get_flags",
	"_qtn_file_get_identifier", "_qtn_file_get_metadata",
	"_qtn_file_get_metadata_size", "_qtn_file_get_timestamp",
	"_qtn_file_init", "_qtn_file_init_with_data",
	"_qtn_file_init_with_disk_image_backing_store", "_qtn_file_init_with_fd",
	"_qtn_file_init_with_mount_point", "_qtn_file_init_with_path",
	"_qtn_file_set_flags", "_qtn_file_set_identifier",
	"_qtn_file_set_metadata", "_qtn_file_set_timestamp", "_qtn_file_to_data",
	"_qtn_label_name", "_qtn_proc_alloc", "_qtn_proc_apply_to_pid",
	"_qtn_proc_apply_to_self", "_qtn_proc_clone", "_qtn_proc_free",
	"_qtn_proc_get_flags", "_qtn_proc_get_identifier",
	"_qtn_proc_get_metadata", "_qtn_proc_get_metadata_size",
	"_qtn_proc_get_path_exclusion_pattern", "_qtn_proc_get_tracking_data",
	"_qtn_proc_get_tracking_size", "_qtn_proc_init",
	"_qtn_proc_init_with_data", "_qtn_proc_init_with_self",
	"_qtn_proc_set_flags", "_qtn_proc_set_identifier",
	"_qtn_proc_set_metadata", "_qtn_proc_set_path_exclusion_pattern",
	"_qtn_proc_set_tracking_data", "_qtn_proc_to_data", "_qtn_xattr_name",
	"qtn_proc_init_with_pid", "qtn_spawnattrs_get_tracking_data",
	"qtn_spawnattrs_set_tracking_data",
};

/* posix_spawnattr_t is an opaque pointer on Darwin; the ravynOS SDK's
 * <spawn.h> is not self-contained yet, so it is not included. */
typedef void *posix_spawnattr_t;
int posix_spawnattr_init(posix_spawnattr_t *);
int posix_spawnattr_destroy(posix_spawnattr_t *);

#define S(n) dlsym(RTLD_DEFAULT, n)
typedef void *obj;
static obj (*f_alloc)(void), (*f_clone)(obj);
static void (*f_free)(obj), (*f_init)(obj), (*f_sett)(obj, time_t);
static int (*f_initp)(obj, const char *), (*f_initfd)(obj, int);
static int (*f_initd)(obj, const void *, size_t), (*f_tod)(obj, void *, size_t *);
static int (*f_applyp)(obj, const char *), (*f_applyfd)(obj, int);
static int (*f_initmp)(obj, const char *), (*f_initdi)(obj, const char *);
static uint32_t (*f_getf)(obj);
static int (*f_setf)(obj, uint32_t), (*f_seti)(obj, const char *);
static const char *(*f_geti)(obj);
static time_t (*f_gett)(obj);
static const void *(*f_getm)(obj);
static size_t (*f_getms)(obj);
static int (*f_setm)(obj, const void *, size_t);
static const char *(*f_err)(int);

static obj (*p_alloc)(void), (*p_clone)(obj);
static void (*p_free)(obj), (*p_init)(obj);
static int (*p_initd)(obj, const void *, size_t), (*p_tod)(obj, void *, size_t *);
static int (*p_self)(obj);
static uint32_t (*p_getf)(obj);
static int (*p_setf)(obj, uint32_t), (*p_seti)(obj, const char *);
static const char *(*p_geti)(obj), *(*p_getpat)(obj);
static int (*p_setpat)(obj, const char *);
static const void *(*p_getm)(obj), *(*p_gettr)(obj);
static size_t (*p_getms)(obj), (*p_gettrs)(obj);
static int (*p_setm)(obj, const void *, size_t), (*p_settr)(obj, const void *, size_t);
static int (*sa_set)(posix_spawnattr_t *, const void *, uint32_t);
static int (*sa_get)(posix_spawnattr_t *, void **, uint32_t *);

static void
pbytes(const char *label, const void *p, size_t n)
{
	const unsigned char *b = p;
	printf("%s[%zu]=", label, n);
	for (size_t i = 0; i < n; i++) {
		if (b[i] >= 0x21 && b[i] < 0x7f && b[i] != '\\')
			putchar(b[i]);
		else
			printf("<%02x>", b[i]);
	}
	putchar('\n');
}

static void
pfile(const char *label, obj q)
{
	const char *id = f_geti(q);
	printf("%s flags=%04x ts=%llx id=", label, f_getf(q),
	    (unsigned long long)f_gett(q));
	pbytes("", id ? id : "(null)", id ? strlen(id) : 6);
	pbytes("  md", f_getm(q) ? f_getm(q) : "", f_getms(q));
}

static void
pfiledata(const char *label, obj q)
{
	char buf[4096];
	size_t len = sizeof(buf);
	int rc = f_tod(q, buf, &len);
	printf("%s tod=%d ", label, rc);
	pbytes("", buf, rc == 0 ? len : 0);
}

/* The kernel attaches its own tracking data to a live process (host: 11
 * bytes); ravynOS has none, so it is not compared for the self state. */
static int hide_tracking;

static void
pproc(const char *label, obj q)
{
	char buf[4096];
	size_t len = sizeof(buf);
	int rc = p_tod(q, buf, &len);
	const char *pat = p_getpat(q);
	printf("%s flags=%04x id=%s pat=%s ms=%zu ts=%zu m=%d t=%d tod=%d ",
	    label, p_getf(q), p_geti(q) ? p_geti(q) : "(null)",
	    pat ? pat : "(null)", p_getms(q), hide_tracking ? 0 : p_gettrs(q),
	    p_getm(q) != NULL,
	    p_gettr(q) != NULL, rc);
	pbytes("", buf, rc == 0 ? len : 0);
}

static char tmpd[128];
static int ntmp;

static const char *
mkfile(const char *xv, size_t xl)
{
	static char path[256];
	snprintf(path, sizeof(path), "%s/f%d", tmpd, ntmp++);
	int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
	if (fd >= 0) {
		write(fd, "x", 1);
		close(fd);
	}
	if (xv != NULL)
		setxattr(path, "com.apple.quarantine", xv, xl, 0, 0);
	return path;
}

/* Print the xattr with the timestamp field masked. */
static void
pxattr(const char *label, const char *path)
{
	char b[1024];
	ssize_t n = getxattr(path, "com.apple.quarantine", b, sizeof(b), 0, 0);
	if (n < 0) {
		printf("%s xattr=none errno=%d\n", label, errno);
		return;
	}
	char *s1 = memchr(b, ';', (size_t)n);
	char *s2 = s1 ? memchr(s1 + 1, ';', (size_t)(n - (s1 + 1 - b))) : NULL;
	if (s1 && s2 && s2 - s1 == 9)
		memset(s1 + 1, 'T', 8);
	pbytes(label, b, (size_t)n);
}

static void
xattrcase(const char *label, const char *val)
{
	const char *p = mkfile(val, strlen(val));
	obj q = f_alloc();
	int rc = f_initp(q, p);
	printf("%s initp=%d\n", label, rc);
	pfile(label, q);
	pfiledata(label, q);
	f_free(q);
}

static void
datacase(const char *label, const char *val, size_t len)
{
	obj q = f_alloc();
	int rc = f_initd(q, val, len);
	printf("%s initd=%d\n", label, rc);
	pfile(label, q);
	f_free(q);
}

static void
pdatacase(const char *label, const char *val, size_t len)
{
	obj q = p_alloc();
	int rc = p_initd(q, val, len);
	printf("%s pinitd=%d\n", label, rc);
	pproc(label, q);
	p_free(q);
}

int
main(void)
{
	int found = 0;
	for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
		if (S(names[i]) != NULL)
			found++;
		else
			printf("missing %s\n", names[i]);
	}
	printf("IMPL1-QTN-BEG\nsyms=%d/%zu\n", found, sizeof(names) / sizeof(names[0]));
	if (found != (int)(sizeof(names) / sizeof(names[0]))) {
		printf("IMPL1-QTN-END\n");
		return 1;
	}
	f_alloc = S("_qtn_file_alloc"); f_clone = S("_qtn_file_clone");
	f_free = S("_qtn_file_free"); f_init = S("_qtn_file_init");
	f_sett = S("_qtn_file_set_timestamp"); f_initp = S("_qtn_file_init_with_path");
	f_initfd = S("_qtn_file_init_with_fd"); f_initd = S("_qtn_file_init_with_data");
	f_tod = S("_qtn_file_to_data"); f_applyp = S("_qtn_file_apply_to_path");
	f_applyfd = S("_qtn_file_apply_to_fd");
	f_initmp = S("_qtn_file_init_with_mount_point");
	f_initdi = S("_qtn_file_init_with_disk_image_backing_store");
	f_getf = S("_qtn_file_get_flags"); f_setf = S("_qtn_file_set_flags");
	f_seti = S("_qtn_file_set_identifier"); f_geti = S("_qtn_file_get_identifier");
	f_gett = S("_qtn_file_get_timestamp"); f_getm = S("_qtn_file_get_metadata");
	f_getms = S("_qtn_file_get_metadata_size"); f_setm = S("_qtn_file_set_metadata");
	f_err = S("_qtn_error");
	p_alloc = S("_qtn_proc_alloc"); p_clone = S("_qtn_proc_clone");
	p_free = S("_qtn_proc_free"); p_init = S("_qtn_proc_init");
	p_initd = S("_qtn_proc_init_with_data"); p_tod = S("_qtn_proc_to_data");
	p_self = S("_qtn_proc_init_with_self");
	p_getf = S("_qtn_proc_get_flags"); p_setf = S("_qtn_proc_set_flags");
	p_seti = S("_qtn_proc_set_identifier"); p_geti = S("_qtn_proc_get_identifier");
	p_getpat = S("_qtn_proc_get_path_exclusion_pattern");
	p_setpat = S("_qtn_proc_set_path_exclusion_pattern");
	p_getm = S("_qtn_proc_get_metadata"); p_getms = S("_qtn_proc_get_metadata_size");
	p_setm = S("_qtn_proc_set_metadata"); p_gettr = S("_qtn_proc_get_tracking_data");
	p_gettrs = S("_qtn_proc_get_tracking_size"); p_settr = S("_qtn_proc_set_tracking_data");
	sa_set = S("qtn_spawnattrs_set_tracking_data");
	sa_get = S("qtn_spawnattrs_get_tracking_data");

	printf("xattr_name=%s label_name=%s\n", (const char *)S("_qtn_xattr_name"),
	    (const char *)S("_qtn_label_name"));
	int codes[] = { -1, -2, -3, -4, -12, 0, 1, 2, 9, 22, 34 };
	for (size_t i = 0; i < sizeof(codes) / sizeof(codes[0]); i++)
		printf("error(%d)=%s\n", codes[i], f_err(codes[i]));

	snprintf(tmpd, sizeof(tmpd), "/tmp/impl1qtn-%d", (int)getpid());
	mkdir(tmpd, 0700);

	/* Fresh objects and flag mask. */
	obj q = f_alloc();
	pfile("fresh", q);
	pfiledata("fresh", q);
	char small[8];
	size_t sl = sizeof(small);
	printf("small tod=%d len=%zu\n", f_tod(q, small, &sl), sl);
	unsigned fok = 0, pok = 0;
	obj pq = p_alloc();
	for (int b = 0; b < 32; b++) {
		int r1 = f_setf(q, 1u << b), r2 = p_setf(pq, 1u << b);
		if (r1 == 0) fok |= 1u << b;
		if (r2 == 0) pok |= 1u << b;
		if ((r1 != 0 && r1 != 22) || (r2 != 0 && r2 != 22))
			printf("bit %d rc=%d/%d\n", b, r1, r2);
	}
	printf("validbits file=%08x proc=%08x\n", fok, pok);
	f_setf(q, 0x81);
	printf("set_flags(0x400)=%d set_flags(0xffffffff)=%d after=%04x set0=%d\n",
	    f_setf(q, 0x400), f_setf(q, 0xffffffffu), f_getf(q), f_setf(q, 0));
	f_init(q);
	pfile("init", q);
	f_sett(q, (time_t)-1);
	printf("ts(-1)=%lld\n", (long long)f_gett(q));
	pfiledata("ts-1", q);

	/* Limits. */
	char big[300];
	memset(big, 'a', sizeof(big));
	big[255] = 0;
	printf("id255=%d ", f_seti(q, big));
	big[255] = 'a'; big[256] = 0;
	printf("id256=%d md64=%d md65=%d\n", f_seti(q, big), f_setm(q, big, 64),
	    f_setm(q, big, 65));
	printf("pid255=%d pmd64=%d pmd65=%d ptr64=%d ptr65=%d\n",
	    (big[255] = 0, p_seti(pq, big)), p_setm(pq, big, 64),
	    p_setm(pq, big, 65), p_settr(pq, big, 64), p_settr(pq, big, 65));
	big[255] = 'a';
	printf("pid256=%d\n", p_seti(pq, big));

	/* Escaping: every byte through identifier and metadata. */
	f_init(q);
	char idb[256];
	for (int i = 1; i < 256; i++)
		idb[i - 1] = (char)i;
	idb[255] = 0;
	for (int part = 0; part < 4; part++) {
		unsigned char md[64];
		for (int i = 0; i < 64; i++)
			md[i] = (unsigned char)(part * 64 + i);
		char ids[65];
		memcpy(ids, idb + part * 64, 64);
		ids[part == 3 ? 63 : 64] = 0;
		f_setf(q, 0x81);
		f_sett(q, 0x6a05cd79);
		printf("esc%d seti=%d setm=%d\n", part, f_seti(q, ids),
		    f_setm(q, md, 64));
		pfiledata("esc", q);
		/* round trip */
		char buf[4096];
		size_t len = sizeof(buf);
		f_tod(q, buf, &len);
		obj r = f_alloc();
		int rc = f_initd(r, buf, len);
		char buf2[4096];
		size_t len2 = sizeof(buf2);
		f_tod(r, buf2, &len2);
		printf("esc%d rt=%d same=%d mdsame=%d idsame=%d\n", part, rc,
		    len == len2 && memcmp(buf, buf2, len) == 0,
		    f_getms(r) == 64 && memcmp(f_getm(r), md, 64) == 0,
		    strcmp(f_geti(r), ids) == 0);
		obj c = f_clone(r);
		len2 = sizeof(buf2);
		f_tod(c, buf2, &len2);
		printf("clone same=%d\n", len == len2 && memcmp(buf, buf2, len) == 0);
		f_free(c);
		f_free(r);
	}

	/* init_with_data cases (3.3). */
	const char *dc[] = {
		"q/0081;6a05cd79;Safari;ABCD", "0081;6a05cd79;Safari;ABCD",
		"x/0081;6a05cd79;A;B", "", "q/0081", "q/0081;6a05cd79;Firefox",
		"q/0081;6a05cd79;Firefox;", "q/81;1;A;B", "q/00081;1;A;B",
		"q/0400;1;A;B", "q/abcd;1;A;B", "q/000A;6A05CD79;A;B",
		"q/03ff;6a05cd79;A;B", "q/0081;6a05cd79;A;B;C",
		"q/0081;6a05cd79;a\\x3Bb\\x3bc;\\x00\\xff", "q/0081;6a05cd79;raw space;m d",
		"q/0081;6a05cd79;;", "q/;;;", "q/0081;;A;B", "q/0081;6a05cd79;;\\x41",
	};
	for (size_t i = 0; i < sizeof(dc) / sizeof(dc[0]); i++) {
		char label[32];
		snprintf(label, sizeof(label), "d%zu", i);
		datacase(label, dc[i], strlen(dc[i]));
		snprintf(label, sizeof(label), "d%zuz", i);
		datacase(label, dc[i], strlen(dc[i]) + 1);
	}
	datacase("embnul", "q/0081;6a05cd79;A;B\0;junk", 26);
	{
		char md[200] = "q/0081;6a05cd79;A;";
		size_t l = strlen(md);
		memset(md + l, 'm', 64);
		datacase("md64", md, l + 64);
		memset(md + l, 'm', 65);
		datacase("md65", md, l + 65);
	}
	/* Reset-on-failure. */
	f_setf(q, 0x41);
	printf("fail initd=%d\n", f_initd(q, "garbage", 7));
	pfile("afterfail", q);

	/* On-disk xattr reading (3.2). */
	xattrcase("x0", "0081;6a05cd79;Safari;FFBEE7A4-B78E-49BF-AD4F-3D77F9E95A5B");
	xattrcase("x1", "0081;6a05cd79;Firefox;");
	xattrcase("x2", "garbage");
	xattrcase("x3", "q/0081;6a05cd79;A;B");
	xattrcase("x4", "0081;6a05cd79");
	xattrcase("x5", "0086;6a056032;Microsoft Word;");
	xattrcase("x6", "0081;6a05cd79;;");
	xattrcase("x7", "0081;6a05cd79;a\\x3bb;m\\x00d");
	{
		obj r = f_alloc();
		printf("noxattr initp=%d\n", f_initp(r, mkfile(NULL, 0)));
		char p2[256];
		snprintf(p2, sizeof(p2), "%s/does-not-exist", tmpd);
		printf("enoent initp=%d applyp=%d\n", f_initp(r, p2), f_applyp(r, p2));
		printf("badfd initfd=%d applyfd=%d\n", f_initfd(r, -1), f_applyfd(r, -1));
		printf("mp-enoent=%d di-enoent=%d\n", f_initmp(r, p2), f_initdi(r, p2));
		/* A failed load leaves the object unchanged. */
		f_setf(r, 0x41);
		f_seti(r, "Keep");
		printf("keep noxattr=%d ", f_initp(r, mkfile(NULL, 0)));
		printf("enoent=%d badfd=%d\n", f_initp(r, p2), f_initfd(r, -1));
		pfile("keep", r);
		int fd = open(mkfile("0006;6a05cd79;Fd;MD", 19), O_RDONLY);
		printf("fd initfd=%d\n", f_initfd(r, fd));
		pfile("fd", r);
		close(fd);
		f_free(r);
	}

	/* Apply: written value with the timestamp masked. */
	{
		unsigned fl[] = { 0, 1, 2, 4, 0x40, 0x41, 0x81, 0x100, 0x200,
		    0x3ff, 0x6, 0x9 };
		for (size_t i = 0; i < sizeof(fl) / sizeof(fl[0]); i++) {
			obj a = f_alloc();
			f_setf(a, fl[i]);
			f_sett(a, 0x12345678);
			f_seti(a, "Id");
			f_setm(a, "META;x", 6);
			const char *p = mkfile(NULL, 0);
			char label[32];
			snprintf(label, sizeof(label), "apply%04x rc=%d", fl[i],
			    f_applyp(a, p));
			pxattr(label, p);
			obj r = f_alloc();
			printf("  reread=%d flags=%04x\n", f_initp(r, p), f_getf(r));
			f_free(r);
			f_free(a);
		}
		obj a = f_alloc();
		f_setf(a, 0x41);
		const char *p = mkfile("0001;68000000;Pre;MD", 20);
		int fd = open(p, O_RDWR);
		char label[32];
		snprintf(label, sizeof(label), "applyfd rc=%d", f_applyfd(a, fd));
		close(fd);
		pxattr(label, p);
		f_free(a);
	}

	/* Process objects (3.4, 4.2). */
	pproc("pfresh", pq = p_alloc());
	{
		char sm[4];
		size_t l = sizeof(sm);
		printf("psmall tod=%d len=%zu\n", p_tod(pq, sm, &l), l);
	}
	p_setf(pq, 3);
	p_seti(pq, "com.example;id/x");
	p_setpat(pq, "/tmp/a b;c");
	p_setm(pq, "MD", 2);
	p_settr(pq, "TR", 2);
	pproc("pset", pq);
	obj pc = p_clone(pq);
	pproc("pclone", pc);
	p_init(pc);
	pproc("pinit", pc);
	{
		char buf[4096];
		size_t len = sizeof(buf);
		p_tod(pq, buf, &len);
		pdatacase("prt", buf, len - 1);
	}
	const char *pdc[] = { "q/0003;a;b;c", "q/0003;a;", "q/0003;a", "0003;a;b",
	    "q/0400;a;b", "q/3;a;b", "q/0003;\\x41\\x3b;p\\x3a" };
	for (size_t i = 0; i < sizeof(pdc) / sizeof(pdc[0]); i++) {
		char label[32];
		snprintf(label, sizeof(label), "pd%zu", i);
		pdatacase(label, pdc[i], strlen(pdc[i]));
	}

	/* Spawn attributes tracking data. */
	{
		posix_spawnattr_t sa;
		posix_spawnattr_init(&sa);
		void *d = NULL;
		uint32_t dl = 0;
		printf("sa get-unset=%d\n", sa_get(&sa, &d, &dl));
		printf("sa set=%d\n", sa_set(&sa, "TRACK", 5));
		int rc = sa_get(&sa, &d, &dl);
		printf("sa get=%d len=%u ", rc, dl);
		pbytes("data", d ? d : "", d ? dl : 0);
		printf("sa get-null=%d\n", sa_get(&sa, NULL, NULL));
		posix_spawnattr_destroy(&sa);
	}

	/* Self: read state, quarantine ourselves, read back. */
	{
		obj s = p_alloc();
		hide_tracking = 1;
		printf("self init=%d\n", p_self(s));
		pproc("self", s);
		obj a = p_alloc();
		p_setf(a, 3);
		p_seti(a, "Probe");
		int (*apply_self)(obj) = S("_qtn_proc_apply_to_self");
		printf("apply_self=%d\n", apply_self(a));
		printf("self init2=%d\n", p_self(s));
		pproc("self2", s);
	}

	char cmd[300];
	snprintf(cmd, sizeof(cmd), "rm -rf %s", tmpd);
	system(cmd);
	printf("IMPL1-QTN-END\n");
	return 0;
}
