/* SPDX-License-Identifier: MPL-2.0 */
/* C128 differential probe: libcopyfile behavior pinned against the macOS
 * host.  Covers the six C123 variants: self-copy truncation, COPYFILE_CHECK
 * bitmask, COPYFILE_STATE_COPIED, COPYFILE_STATE_FORBID_CROSS_MOUNT and the
 * status callback stages.  Runs identically on the host and in the guest;
 * host output is the golden.  Values are normalized (booleans, counts),
 * never pids/inodes/times. */
#define _DARWIN_C_SOURCE 1
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/xattr.h>
#include <unistd.h>
#include <copyfile.h>

#ifndef COPYFILE_STATE_FORBID_CROSS_MOUNT
#define COPYFILE_STATE_FORBID_CROSS_MOUNT 14
#endif

#define P(...) do { printf(__VA_ARGS__); putchar('\n'); fflush(stdout); } while (0)

static char base[PATH_MAX];

static void rm_rf(const char *path)
{
	char cmd[PATH_MAX + 32];

	snprintf(cmd, sizeof(cmd), "rm -rf '%s'", path);
	if (system(cmd) != 0)
		{}
}

static void mkfile(const char *name, const char *data, mode_t mode)
{
	int fd = open(name, O_CREAT | O_WRONLY | O_TRUNC, mode);

	if (fd >= 0) {
		if (write(fd, data, strlen(data)) < 0)
			{}
		close(fd);
	}
}

static int file_eq(const char *name, const char *data)
{
	char buf[256];
	int fd = open(name, O_RDONLY);
	ssize_t n;

	if (fd < 0)
		return 0;
	n = read(fd, buf, sizeof(buf) - 1);
	close(fd);
	if (n < 0)
		return 0;
	buf[n] = 0;
	return strcmp(buf, data) == 0;
}

static mode_t mode_of(const char *name)
{
	struct stat st;

	if (stat(name, &st) != 0)
		return 0;
	return st.st_mode & 07777;
}

static void set_times(const char *name, time_t t)
{
	struct timespec ts[2];

	ts[0].tv_sec = t;
	ts[0].tv_nsec = 0;
	ts[1].tv_sec = t;
	ts[1].tv_nsec = 0;
	(void)utimensat(AT_FDCWD, name, ts, 0);
}

static long xattr_len(const char *name, const char *attr)
{
	char buf[64];
	ssize_t n = getxattr(name, attr, buf, sizeof(buf), 0, 0);

	return n < 0 ? -1 : (long)n;
}

/* ---------------- status callback recorder ---------------- */

static struct {
	int what;
	int stage;
} g_calls[128];
static int g_ncalls;
static int g_cb_what = -1;
static int g_cb_stage = -1;
static int g_cb_ret;

static int record_cb(int what, int stage, copyfile_state_t state,
    const char *src, const char *dst, void *ctx)
{
	(void)state; (void)src; (void)dst; (void)ctx;
	if (g_ncalls < (int)(sizeof(g_calls) / sizeof(g_calls[0]))) {
		g_calls[g_ncalls].what = what;
		g_calls[g_ncalls].stage = stage;
		g_ncalls++;
	}
	if (what == g_cb_what && stage == g_cb_stage)
		return g_cb_ret;
	return 0;
}

static const char *stage_name(int stage)
{
	switch (stage) {
	case COPYFILE_START: return "S";
	case COPYFILE_FINISH: return "F";
	case COPYFILE_ERR: return "E";
	case COPYFILE_PROGRESS: return "P";
	default: return "?";
	}
}

static void calls_seq(char *out, size_t outsz)
{
	size_t off = 0;
	int i;

	out[0] = 0;
	for (i = 0; i < g_ncalls && off + 4 < outsz; i++) {
		const char *w = g_calls[i].what == COPYFILE_COPY_DATA ? "d" :
		    g_calls[i].what == COPYFILE_COPY_XATTR ? "x" : "?";
		int n = snprintf(out + off, outsz - off, "%s%s%s",
		    i ? "," : "", w, stage_name(g_calls[i].stage));

		if (n < 0)
			break;
		off += (size_t)n;
	}
}

/* ---------------- checks ---------------- */

static void selfcopy_checks(void)
{
	mode_t m0;
	int rc;

	mkfile("self", "copy-data", 0642);
	setxattr("self", "user.c128", "zz", 2, 0, 0);
	m0 = mode_of("self");
	errno = 0;
	rc = copyfile("self", "self", NULL, COPYFILE_ALL);
	P("cfx.self_all rc=%d errno=%d content_eq=%d mode_eq=%d xattr_len=%ld",
	    rc, errno, file_eq("self", "copy-data"), mode_of("self") == m0,
	    xattr_len("self", "user.c128"));

	mkfile("self2", "copy-data", 0642);
	m0 = mode_of("self2");
	errno = 0;
	rc = copyfile("self2", "self2", NULL, COPYFILE_DATA);
	P("cfx.self_data rc=%d errno=%d content_eq=%d mode_eq=%d", rc, errno,
	    file_eq("self2", "copy-data"), mode_of("self2") == m0);

	mkfile("self3", "copy-data", 0642);
	errno = 0;
	rc = copyfile("self3", "self3", NULL, COPYFILE_EXCL);
	P("cfx.self_excl rc=%d errno=%d content_eq=%d", rc, errno,
	    file_eq("self3", "copy-data"));

	/* same inode through a hard link: also a no-op */
	mkfile("self4", "copy-data", 0642);
	unlink("self4link");
	if (link("self4", "self4link") != 0)
		{}
	m0 = mode_of("self4");
	errno = 0;
	rc = copyfile("self4", "self4link", NULL, COPYFILE_ALL);
	P("cfx.self_hardlink rc=%d errno=%d content_eq=%d mode_eq=%d", rc, errno,
	    file_eq("self4", "copy-data"), mode_of("self4") == m0);
}

static void print_bits(const char *tag, unsigned f)
{
	P("cfx.%s f=0x%x acl=%d stat=%d xattr=%d data=%d", tag, f,
	    (f & COPYFILE_ACL) != 0, (f & COPYFILE_STAT) != 0,
	    (f & COPYFILE_XATTR) != 0, (f & COPYFILE_DATA) != 0);
}

static void check_checks(void)
{
	unsigned f;
	char xb[16];

	mkfile("chk_src", "copy-data", 0642);
	setxattr("chk_src", "user.c128", "zz", 2, 0, 0);
	set_times("chk_src", 1000000000);

	f = (unsigned)copyfile("chk_src", "chk_src", NULL, COPYFILE_ALL | COPYFILE_CHECK);
	print_bits("check_same", f);

	mkfile("chk_content", "COPY-DATA", 0642);
	set_times("chk_content", 1000000000);
	f = (unsigned)copyfile("chk_src", "chk_content", NULL, COPYFILE_ALL | COPYFILE_CHECK);
	print_bits("check_content", f);

	mkfile("chk_size", "copy-data-longer", 0642);
	set_times("chk_size", 1000000000);
	f = (unsigned)copyfile("chk_src", "chk_size", NULL, COPYFILE_ALL | COPYFILE_CHECK);
	print_bits("check_size", f);

	mkfile("chk_mode", "copy-data", 0600);
	setxattr("chk_mode", "user.c128", "zz", 2, 0, 0);
	set_times("chk_mode", 1000000000);
	f = (unsigned)copyfile("chk_src", "chk_mode", NULL, COPYFILE_ALL | COPYFILE_CHECK);
	print_bits("check_mode", f);

	mkfile("chk_mtime", "copy-data", 0642);
	setxattr("chk_mtime", "user.c128", "zz", 2, 0, 0);
	set_times("chk_mtime", 1000000100);
	f = (unsigned)copyfile("chk_src", "chk_mtime", NULL, COPYFILE_ALL | COPYFILE_CHECK);
	print_bits("check_mtime", f);

	mkfile("chk_noxattr", "copy-data", 0642);
	set_times("chk_noxattr", 1000000000);
	f = (unsigned)copyfile("chk_src", "chk_noxattr", NULL, COPYFILE_ALL | COPYFILE_CHECK);
	print_bits("check_xattr_missing", f);

	mkfile("chk_extra", "copy-data", 0642);
	setxattr("chk_extra", "user.c128", "zz", 2, 0, 0);
	setxattr("chk_extra", "user.extra", "1", 1, 0, 0);
	set_times("chk_extra", 1000000000);
	f = (unsigned)copyfile("chk_src", "chk_extra", NULL, COPYFILE_ALL | COPYFILE_CHECK);
	print_bits("check_xattr_extra", f);

	f = (unsigned)copyfile("chk_src", "chk_nodst", NULL, COPYFILE_ALL | COPYFILE_CHECK);
	print_bits("check_nodst", f);

	/* DATA-only check: same-size different content vs different size */
	mkfile("chk_dcontent", "COPY-DATA", 0642);
	set_times("chk_dcontent", 1000000000);
	f = (unsigned)copyfile("chk_src", "chk_dcontent", NULL, COPYFILE_DATA | COPYFILE_CHECK);
	print_bits("check_data_content", f);

	mkfile("chk_dsize", "copy-data-longer", 0642);
	set_times("chk_dsize", 1000000000);
	f = (unsigned)copyfile("chk_src", "chk_dsize", NULL, COPYFILE_DATA | COPYFILE_CHECK);
	print_bits("check_data_size", f);

	/* xattr present in dst only, XATTR-only check */
	(void)xb;
}

static void copied_checks(void)
{
	copyfile_state_t st;
	off_t n;
	int rc, sfd, dfd;

	mkfile("copysrc", "copy-data", 0644);
	st = copyfile_state_alloc();

	sfd = open("copysrc", O_RDONLY);
	dfd = open("copydst", O_CREAT | O_WRONLY | O_TRUNC, 0644);
	n = -1;
	errno = 0;
	rc = fcopyfile(sfd, dfd, st, COPYFILE_DATA);
	copyfile_state_get(st, COPYFILE_STATE_COPIED, &n);
	P("cfx.copied_fcopy rc=%d errno=%d n=%lld", rc, errno, (long long)n);
	close(dfd);

	dfd = open("copydst2", O_CREAT | O_WRONLY | O_TRUNC, 0644);
	lseek(sfd, 0, SEEK_SET);
	n = -1;
	errno = 0;
	rc = fcopyfile(sfd, dfd, st, COPYFILE_DATA);
	copyfile_state_get(st, COPYFILE_STATE_COPIED, &n);
	P("cfx.copied_reuse rc=%d errno=%d n=%lld", rc, errno, (long long)n);
	close(sfd);
	close(dfd);
	copyfile_state_free(st);

	st = copyfile_state_alloc();
	n = -1;
	errno = 0;
	rc = copyfile("copysrc", "copydst3", st, COPYFILE_DATA);
	copyfile_state_get(st, COPYFILE_STATE_COPIED, &n);
	P("cfx.copied_copyfile rc=%d errno=%d n=%lld", rc, errno, (long long)n);
	copyfile_state_free(st);
}

static void forbid_checks(void)
{
	copyfile_state_t st = copyfile_state_alloc();
	int forb, got, r1, r2;
	unsigned char b[4];

	got = -1;
	r2 = copyfile_state_get(st, COPYFILE_STATE_FORBID_CROSS_MOUNT, &got);
	P("cfx.forbid_default r2=%d got=%d", r2, got);

	forb = 1;
	got = -1;
	r1 = copyfile_state_set(st, COPYFILE_STATE_FORBID_CROSS_MOUNT, &forb);
	r2 = copyfile_state_get(st, COPYFILE_STATE_FORBID_CROSS_MOUNT, &got);
	P("cfx.forbid_set1 r1=%d r2=%d got=%d", r1, r2, got);

	/* the host set only ever turns the flag on: 0 does not clear it */
	forb = 0;
	got = -1;
	r1 = copyfile_state_set(st, COPYFILE_STATE_FORBID_CROSS_MOUNT, &forb);
	r2 = copyfile_state_get(st, COPYFILE_STATE_FORBID_CROSS_MOUNT, &got);
	P("cfx.forbid_set0_after1 r1=%d r2=%d got=%d", r1, r2, got);

	copyfile_state_free(st);
	st = copyfile_state_alloc();
	forb = 0x100;
	(void)copyfile_state_set(st, COPYFILE_STATE_FORBID_CROSS_MOUNT, &forb);
	got = -1;
	r2 = copyfile_state_get(st, COPYFILE_STATE_FORBID_CROSS_MOUNT, &got);
	P("cfx.forbid_set100_lowbyte0 r2=%d got=%d", r2, got);

	forb = 1;
	(void)copyfile_state_set(st, COPYFILE_STATE_FORBID_CROSS_MOUNT, &forb);
	memset(b, 0x7f, sizeof(b));
	r2 = copyfile_state_get(st, COPYFILE_STATE_FORBID_CROSS_MOUNT, b);
	P("cfx.forbid_get_bytes r2=%d b=%02x%02x%02x%02x", r2, b[0], b[1], b[2],
	    b[3]);

	errno = 0;
	r1 = copyfile_state_set(st, COPYFILE_STATE_FORBID_CROSS_MOUNT, NULL);
	P("cfx.forbid_set_null r1=%d errno=%d", r1, errno);

	errno = 0;
	r2 = copyfile_state_get(st, COPYFILE_STATE_FORBID_CROSS_MOUNT, NULL);
	P("cfx.forbid_get_null r2=%d errno=%d", r2, errno);
	copyfile_state_free(st);
}

static void callback_checks(void)
{
	copyfile_state_t st;
	char seq[512];
	int rc;

	mkfile("cbsrc", "copy-data", 0644);
	setxattr("cbsrc", "user.c128", "zz", 2, 0, 0);

	st = copyfile_state_alloc();
	copyfile_state_set(st, COPYFILE_STATE_STATUS_CB, (const void *)record_cb);
	g_ncalls = 0;
	errno = 0;
	rc = copyfile("cbsrc", "cbdst", st, COPYFILE_DATA);
	calls_seq(seq, sizeof(seq));
	P("cfx.cb_data rc=%d errno=%d calls=%d seq=%s", rc, errno, g_ncalls, seq);
	copyfile_state_free(st);

	st = copyfile_state_alloc();
	copyfile_state_set(st, COPYFILE_STATE_STATUS_CB, (const void *)record_cb);
	g_ncalls = 0;
	errno = 0;
	rc = copyfile("cbsrc", "cbdst2", st, COPYFILE_ALL);
	calls_seq(seq, sizeof(seq));
	P("cfx.cb_all rc=%d errno=%d calls=%d seq=%s", rc, errno, g_ncalls, seq);
	copyfile_state_free(st);

	/* SKIP on the data START stage */
	st = copyfile_state_alloc();
	copyfile_state_set(st, COPYFILE_STATE_STATUS_CB, (const void *)record_cb);
	g_ncalls = 0;
	g_cb_what = COPYFILE_COPY_DATA;
	g_cb_stage = COPYFILE_START;
	g_cb_ret = COPYFILE_SKIP;
	errno = 0;
	rc = copyfile("cbsrc", "cbskip", st, COPYFILE_DATA);
	P("cfx.cb_skip rc=%d errno=%d dst_exists=%d content_eq=%d", rc, errno,
	    access("cbskip", F_OK) == 0, file_eq("cbskip", "copy-data"));
	g_cb_what = -1;
	g_cb_stage = -1;
	g_cb_ret = 0;
	copyfile_state_free(st);

	/* QUIT on the data PROGRESS stage */
	st = copyfile_state_alloc();
	copyfile_state_set(st, COPYFILE_STATE_STATUS_CB, (const void *)record_cb);
	g_ncalls = 0;
	g_cb_what = COPYFILE_COPY_DATA;
	g_cb_stage = COPYFILE_PROGRESS;
	g_cb_ret = COPYFILE_QUIT;
	errno = 0;
	rc = copyfile("cbsrc", "cbquit", st, COPYFILE_DATA);
	P("cfx.cb_quit rc=%d errno=%d dst_exists=%d", rc, errno,
	    access("cbquit", F_OK) == 0);
	g_cb_what = -1;
	g_cb_stage = -1;
	g_cb_ret = 0;
	copyfile_state_free(st);
}

/* ---------------- check mode ---------------- */

static char **read_lines(const char *path, int *count)
{
	FILE *f = fopen(path, "r");
	char **v = NULL;
	char buf[4096];
	int n = 0, cap = 0;

	*count = 0;
	if (f == NULL)
		return NULL;
	while (fgets(buf, sizeof(buf), f)) {
		size_t l = strlen(buf);

		while (l > 0 && (buf[l - 1] == '\n' || buf[l - 1] == '\r'))
			buf[--l] = 0;
		if (n == cap) {
			cap = cap ? cap * 2 : 128;
			v = realloc(v, (size_t)cap * sizeof(*v));
		}
		v[n++] = strdup(buf);
	}
	fclose(f);
	*count = n;
	return v;
}

static int run_check(const char *goldenfile)
{
	char tmpl[] = "/tmp/c128chk.XXXXXX";
	char outpath[PATH_MAX];
	int tfd, ofd, status = 0, gcount = 0, acount = 0, diffs = 0;
	char **golden, **actual;
	pid_t pid;

	golden = read_lines(goldenfile, &gcount);
	if (golden == NULL) {
		P("C128-CHECK FAIL reason=golden-unreadable");
		return 1;
	}
	tfd = mkstemp(tmpl);
	if (tfd < 0) {
		P("C128-CHECK FAIL reason=tmp");
		return 1;
	}
	close(tfd);
	snprintf(outpath, sizeof(outpath), "%s", tmpl);
	unlink(outpath);
	ofd = open(outpath, O_CREAT | O_WRONLY | O_TRUNC, 0600);
	if (ofd < 0) {
		P("C128-CHECK FAIL reason=out");
		return 1;
	}
	fflush(stdout);
	pid = fork();
	if (pid == 0) {
		char self[PATH_MAX];
		uint32_t sz = sizeof(self);

		dup2(ofd, 1);
		dup2(ofd, 2);
		if (_NSGetExecutablePath(self, &sz) != 0)
			_exit(127);
		execl(self, self, NULL);
		_exit(127);
	}
	close(ofd);
	waitpid(pid, &status, 0);
	actual = read_lines(outpath, &acount);
	unlink(outpath);
	if (actual == NULL) {
		P("C128-CHECK FAIL reason=no-output");
		return 1;
	}
	{
		int *used = calloc((size_t)acount, sizeof(int));

		for (int i = 0; i < gcount; i++) {
			int hit = -1;

			for (int j = 0; j < acount; j++)
				if (!used[j] && strcmp(golden[i], actual[j]) == 0) {
					hit = j;
					break;
				}
			if (hit >= 0) {
				used[hit] = 1;
				continue;
			}
			P("C128-DIFF missing: %s", golden[i]);
			diffs++;
		}
		for (int j = 0; j < acount; j++)
			if (!used[j]) {
				P("C128-DIFF guest-only: %s", actual[j]);
				diffs++;
			}
		free(used);
	}
	if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
		P("C128-DIFF child-status: %d", status);
		diffs++;
	}
	if (diffs == 0)
		P("C128-CHECK PASS n=%d", gcount);
	else
		P("C128-CHECK FAIL diffs=%d golden=%d guest=%d", diffs, gcount,
		    acount);
	return diffs == 0 ? 0 : 1;
}

int main(int argc, char **argv)
{
	if (argc > 2 && strcmp(argv[1], "--check") == 0)
		return run_check(argv[2]);

	for (int fd = 3; fd < 64; fd++)
		close(fd);
	umask(022);
	{
		const char *work = getenv("C128_WORKDIR");

		if (!work || !*work)
			work = "/tmp/c128work";
		rm_rf(work);
		if (mkdir(work, 0755) != 0 && errno != EEXIST) {
			printf("mkdir-fail errno=%d\n", errno);
			return 2;
		}
		if (chdir(work) != 0 || getcwd(base, sizeof(base)) == NULL) {
			printf("base-fail\n");
			return 2;
		}
	}

	P("C128-BEGIN");
	alarm(60);
	selfcopy_checks();
	check_checks();
	copied_checks();
	forbid_checks();
	callback_checks();
	P("C128-END rc=0");
	return 0;
}
