/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C112 misc probe: crypt/encrypt DES vectors, getbsize BLOCKSIZE parsing,
 * fmtmsg MM_PRINT output and return codes, psignal text, sys_signame,
 * rand/rand_r/random/initstate/setstate sequences, basename_r/dirname_r,
 * tempnam/tmpnam shape, getwd, getopt_long_only with optreset, ulimit and
 * getloadavg consistency, memset_s, endian helpers, and no-ctty
 * getpass/readpassphrase plus crypt(NULL salt) in forked children.
 * Random suffixes and machine load values are pinned by shape/relation.
 */
#include "C112-probe.h"

#include <errno.h>
#include <fcntl.h>
#include <fmtmsg.h>
#include <getopt.h>
#include <libgen.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/endian.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <ulimit.h>
#include <unistd.h>
#include <readpassphrase.h>

static void
bits64(const char *name, const unsigned char *b)
{
	char tmp[65];
	int i;

	for (i = 0; i < 64; i++)
		tmp[i] = (b[i] & 1) ? '1' : '0';
	tmp[64] = 0;
	line(name, "%s", tmp);
}

static void
child_case(const char *tag, int which)
{
	int pfd[2], st;
	pid_t pid;
	char buf[512];

	if (pipe(pfd) != 0)
		return;
	pid = fork();
	if (pid == 0) {
		int fd;

		close(pfd[0]);
		alarm(3);
		if (which == 0) {
			char *r = crypt("hello", NULL);
			dprintf(pfd[1], "ret=%d", r != NULL);
		} else if (which == 3) {
			char *r = crypt(NULL, "ab");
			dprintf(pfd[1], "ret=%d", r != NULL);
		} else {
			setsid();
			fd = open("/dev/null", O_RDWR);
			dup2(fd, 0);
			dup2(fd, 1);
			dup2(fd, 2);
			if (which == 1) {
				char *r = getpass("pw: ");
				dprintf(pfd[1], "ret=%d errno=%d",
				    r != NULL, errno);
			} else {
				char rb[64];
				char *r = readpassphrase("pw: ", rb,
				    sizeof rb, RPP_ECHO_OFF);
				dprintf(pfd[1], "ret=%d errno=%d",
				    r != NULL, errno);
			}
		}
		_exit(0);
	}
	close(pfd[1]);
	buf[0] = 0;
	{
		ssize_t n = read(pfd[0], buf, sizeof buf - 1);
		if (n > 0)
			buf[n] = 0;
	}
	close(pfd[0]);
	waitpid(pid, &st, 0);
	line(tag, "sig=%d exit=%d %s",
	    WIFSIGNALED(st) ? WTERMSIG(st) : 0,
	    WIFEXITED(st) ? WEXITSTATUS(st) : -1, buf);
}

static int cap_fd_file;

static void
psignal_case(void)
{
	char path[] = "/tmp/C112-psigXXXXXX";
	int fd = mkstemp(path);
	pid_t pid;
	int st;
	char buf[1024];
	ssize_t n;

	if (fd < 0)
		return;
	pid = fork();
	if (pid == 0) {
		close(cap_fd_file);
		dup2(fd, 2);
		alarm(3);
		psignal(SIGTERM, "my message");
		psignal(9999, "bad sig");
		psignal(SIGINT, NULL);
		_exit(0);
	}
	waitpid(pid, &st, 0);
	memset(buf, 0, sizeof buf);
	lseek(fd, 0, SEEK_SET);
	n = read(fd, buf, sizeof buf - 1);
	if (n < 0)
		n = 0;
	buf[n] = 0;
	/* escape newlines so the golden stays one line per check */
	{
		char *p;
		for (p = buf; *p; p++)
			if (*p == '\n')
				*p = '|';
	}
	line("psignal.text", "%s", buf);
	close(fd);
	unlink(path);
}

static void
fmtmsg_case(void)
{
	char path[] = "/tmp/C112-fmtXXXXXX";
	int fd = mkstemp(path);
	pid_t pid;
	int st;
	char buf[2048];
	ssize_t n;
	int r1[4];

	if (fd < 0)
		return;
	pid = fork();
	if (pid == 0) {
		dup2(fd, 2);
		alarm(3);
		r1[0] = fmtmsg(MM_PRINT, "C112LBL", MM_INFO, "hello text",
		    MM_NULLACT, MM_NULLTAG);
		r1[1] = fmtmsg(MM_PRINT, NULL, MM_INFO, "x",
		    MM_NULLACT, MM_NULLTAG);
		r1[2] = fmtmsg(MM_PRINT, "L", 9999, "x",
		    MM_NULLACT, MM_NULLTAG);
		r1[3] = fmtmsg(MM_PRINT, "LBL2", MM_ERROR, "oops",
		    "fix it", "tag1");
		dprintf(fd, "rc=%d,%d,%d,%d", r1[0], r1[1], r1[2], r1[3]);
		_exit(0);
	}
	waitpid(pid, &st, 0);
	memset(buf, 0, sizeof buf);
	lseek(fd, 0, SEEK_SET);
	n = read(fd, buf, sizeof buf - 1);
	if (n < 0)
		n = 0;
	buf[n] = 0;
	{
		char *p;
		for (p = buf; *p; p++)
			if (*p == '\n')
				*p = '|';
	}
	line("fmtmsg.capture", "%s", buf);
	close(fd);
	unlink(path);
}

int
main(int argc, char **argv)
{
	char *cr;
	int i;

	/* crypt(3) DES: first two setting chars are the salt */
	line_str("crypt.ab", crypt("hello world", "ab"));
	line_str("crypt.ab_repeat", crypt("hello world", "ab"));
	line_str("crypt.empty_aa", crypt("", "aa"));
	line("crypt.longkey_trunc", "%d",
	    strcmp(crypt("abcdefghXYZ", "ab"), crypt("abcdefgh", "ab")) == 0);
	line_str("crypt.badsalt", crypt("hello", "a!"));
	line_str("crypt.dollarsalt", crypt("hello", "$2b$12$abcdefghijklmnopqrstuu"));
	line_str("crypt.salt12", crypt("hello", "12"));
	line_str("crypt.longpw", crypt("a very long password indeed", "xy"));
	line_str("crypt.ext_12345678", crypt("hello", "_12345678"));
	line_str("crypt.ext_a", crypt("hello world", "_aaaaaaaa"));

	{
		/* setkey/encrypt take 64-byte arrays of numeric 0/1 */
		unsigned char key[64], block[64], orig[64];
		int j;

		for (j = 0; j < 64; j++) {
			key[j] = (unsigned char)(j & 1);
			block[j] = (unsigned char)((j * 7 + 3) & 1);
		}
		memcpy(orig, block, sizeof block);
		setkey((char *)key);
		encrypt((char *)block, 0);
		bits64("encrypt.enc_alt", block);
		encrypt((char *)block, 1);
		bits64("encrypt.dec_alt", block);
		line("encrypt.roundtrip", "%d",
		    memcmp(orig, block, sizeof block) == 0);
		memset(key, 0, sizeof key);
		memset(block, 0, sizeof block);
		setkey((char *)key);
		encrypt((char *)block, 0);
		bits64("encrypt.zero_enc", block);
		encrypt((char *)block, 1);
		{
			int allzero = 1;
			for (j = 0; j < 64; j++)
				if (block[j] != 0)
					allzero = 0;
			line("encrypt.zero_roundtrip", "%d", allzero);
		}
	}

	/* getbsize reads BLOCKSIZE */
	{
		static const char *vals[] = {
			"512", "1k", "1K", "1m", "1g", "1t", "2k", "0", "-1",
			"abc", "1.5k", "1048576", "2048k", "9999999999", NULL
		};
		for (i = 0; vals[i]; i++) {
			int hl = -9;
			long bv = -9;
			char *res;
			setenv("BLOCKSIZE", vals[i], 1);
			errno = 0;
			res = getbsize(&hl, &bv);
			line_l("getbsize.%s", vals[i], "res=[%s] hl=%d bv=%ld errno=%d",
			    res ? res : "null", hl, bv, errno);
		}
		unsetenv("BLOCKSIZE");
		{
			int hl = -9;
			long bv = -9;
			char *res = getbsize(&hl, &bv);
			line("getbsize.unset", "res=[%s] hl=%d bv=%ld",
			    res ? res : "null", hl, bv);
		}
	}

	fmtmsg_case();
	psignal_case();

	line("signame.0", "%s", sys_signame[0]);
	for (i = 1; i < NSIG; i++)
		line_n("signame.%d", i, "%s", sys_signame[i] ? sys_signame[i] : "null");

	/* rand family */
	{
		unsigned seed = 1;
		srand(1);
		line("rand.seq", "%d %d %d", rand(), rand(), rand());
		seed = 1;
		line("rand_r.seq", "%d %d %d seed=%u",
		    rand_r(&seed), rand_r(&seed), rand_r(&seed), seed);
		srand(0);
		line("rand.seed0", "%d %d", rand(), rand());
	}
	{
		static char stbuf[256], stbuf2[256];
		char *prev;
		initstate(1, stbuf, sizeof stbuf);
		line("random.seq", "%ld %ld %ld",
		    random(), random(), random());
		prev = setstate(stbuf);
		line("random.setstate_nonnull", "%d", prev != NULL);
		(void)prev;
		initstate(1, stbuf2, sizeof stbuf2);
		line("random.reseed", "%ld %ld", random(), random());
		initstate(42, stbuf, sizeof stbuf);
		line("random.seed42", "%ld %ld", random(), random());
		srandom(1);
		line("srandom.seq", "%ld %ld", random(), random());
	}

	/* basename_r / dirname_r: two-argument Darwin forms */
	{
		char b1[PATH_MAX], b2[PATH_MAX], b3[PATH_MAX], b4[PATH_MAX];
		char d1[PATH_MAX], d2[PATH_MAX], d3[PATH_MAX], d4[PATH_MAX];
		char *r1, *r2, *r3, *r4, *s1, *s2, *s3, *s4;
		r1 = basename_r("/a/b/c.txt", b1);
		r2 = basename_r("/a/b/", b2);
		r3 = basename_r("", b3);
		r4 = basename_r("/", b4);
		line("basename_r.file", "[%s] self=%d", r1 ? r1 : "null", r1 == b1);
		line("basename_r.trailing", "[%s] self=%d", r2 ? r2 : "null", r2 == b2);
		line("basename_r.empty", "[%s]", r3 ? r3 : "null");
		line("basename_r.root", "[%s]", r4 ? r4 : "null");
		s1 = dirname_r("/a/b/c.txt", d1);
		s2 = dirname_r("file", d2);
		s3 = dirname_r("", d3);
		s4 = dirname_r("/a/b/", d4);
		line("dirname_r.path", "[%s] self=%d", s1 ? s1 : "null", s1 == d1);
		line("dirname_r.file", "[%s]", s2 ? s2 : "null");
		line("dirname_r.empty", "[%s]", s3 ? s3 : "null");
		line("dirname_r.trailing", "[%s]", s4 ? s4 : "null");
	}

	/* tempnam/tmpnam shape (suffix is random) */
	{
		char tb[64];
		char *tn = tempnam(NULL, "c112");
		line("tempnam.prefix_arg", "%d",
		    tn != NULL && strstr(tn, "c112") != NULL);
		line("tempnam.dir_tmp", "%d",
		    tn != NULL && (strncmp(tn, "/tmp/", 5) == 0 ||
		    strncmp(tn, "/var/tmp/", 9) == 0));
		if (tn)
			free(tn);
		memset(tb, 0, sizeof tb);
		line("tmpnam.buf_nonnull", "%d", tmpnam(tb) != NULL);
		line("tmpnam.dir_tmp", "%d",
		    strncmp(tb, "/tmp/", 5) == 0 ||
		    strncmp(tb, "/var/tmp/", 9) == 0);
		line("tmpnam.static_len_pos", "%d",
		    tmpnam(NULL) != NULL && strlen(tmpnam(NULL)) > 8);
	}

	/* getwd */
	{
		char wb[PATH_MAX];
		char *r;
		setenv("PWD", "/nonexistent-c112", 1);
		errno = 0;
		r = getwd(wb);
		line("getwd.nonnull", "%d", r == wb);
		line("getwd.abs", "%d", wb[0] == '/');
		line("getwd.no_env_leak", "%d",
		    strcmp(wb, "/nonexistent-c112") != 0);
	}

	/* getopt_long_only + optreset */
	{
		static char *av[] = { "prog", "--alpha", "val", "-beta",
		    "--al", "x", "rest", NULL };
		static struct option lopts[] = {
			{ "alpha", required_argument, NULL, 'a' },
			{ "beta", no_argument, NULL, 'b' },
			{ NULL, 0, NULL, 0 }
		};
		int c, oi = -1, count = 0;
		char acc[256] = "";
		optreset = 1;
		optind = 1;
		opterr = 0;
		while ((c = getopt_long_only(7, av, "b", lopts, &oi)) != -1) {
			char item[32];
			snprintf(item, sizeof item, "%c:%s;",
			    c, optarg ? optarg : "-");
			strlcat(acc, item, sizeof acc);
			count++;
			if (count > 10)
				break;
		}
		line("getopt_long_only.seq", "[%s] optind=%d optopt=%d",
		    acc, optind, optopt);
		optreset = 1;
		optind = 1;
		c = getopt_long_only(7, av, "b", lopts, &oi);
		line("getopt_long_only.reset", "c=%c optarg=[%s]",
		    c > 0 ? c : '?', optarg ? optarg : "null");
	}

	/* ulimit(2) FSIZE: get/set-own-value consistency */
	{
		long cur = ulimit(UL_GETFSIZE, 0);
		long prev;
		line("ulimit.getfsize_pos", "%d", cur > 0);
		prev = ulimit(UL_SETFSIZE, cur);
		line("ulimit.set_own_prev", "%d", prev == cur);
		line("ulimit.badcmd", "%ld", ulimit(9999, 0));
	}

	/* getloadavg shape */
	{
		double la[3] = { -1, -1, -1 };
		int n = getloadavg(la, 3);
		line("getloadavg.n_ge1_le3", "%d", n >= 1 && n <= 3);
		line("getloadavg.all_nonneg", "%d",
		    la[0] >= 0 && la[1] >= 0 && la[2] >= 0);
		line("getloadavg.zero", "%d", getloadavg(la, 0));
	}

	/* memset_s (Annex K) */
	{
		unsigned char mb[8];
		errno_t er;
		memset(mb, 0x5a, sizeof mb);
		er = memset_s(mb, sizeof mb, 0xa5, 3);
		line("memset_s.ok.rc", "%d", (int)er);
		line("memset_s.ok.bytes", "%02x%02x%02x%02x",
		    mb[0], mb[1], mb[2], mb[3]);
		memset(mb, 0x5a, sizeof mb);
		er = memset_s(mb, sizeof mb, 0xa5, 99);
		line("memset_s.overflow.rc_nonzero", "%d", er != 0);
		line("memset_s.overflow.first", "%02x", mb[0]);
	}

	/* endian helpers (byte-order conversions) */
	{
		unsigned char bb[8];
		uint16_t v16 = htobe16(0x1234);
		uint32_t v32 = htobe32(0x12345678);
		uint64_t v64 = htobe64(0x0123456789abcdefULL);
		memcpy(bb, &v16, 2);
		line("endian.htobe16", "%02x%02x", bb[0], bb[1]);
		memcpy(bb, &v32, 4);
		line("endian.htobe32", "%02x%02x%02x%02x",
		    bb[0], bb[1], bb[2], bb[3]);
		memcpy(bb, &v64, 8);
		line("endian.htobe64", "%02x%02x%02x%02x%02x%02x%02x%02x",
		    bb[0], bb[1], bb[2], bb[3], bb[4], bb[5], bb[6], bb[7]);
		line("endian.be16toh", "%04x", be16toh(v16));
		line("endian.le32toh", "%08x", le32toh(htole32(0xdeadbeef)));
		line("endian.bswap32", "%08x", bswap32(0x12345678));
		line("endian.htonl", "%08x", (unsigned)htonl(0x12345678));
		line("endian.ntohl_rt", "%08x", (unsigned)ntohl(htonl(0x89abcdef)));
	}

	child_case("crypt.nullsalt", 0);
	child_case("crypt.nullkey", 3);
	child_case("getpass.noctty", 1);
	child_case("readpass.noctty", 2);

	(void)cr;
	return c112_finish(argc, argv, "C112-C");
}
