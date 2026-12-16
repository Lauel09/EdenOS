/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C272: libsystem_info breadth 16 parity probe.
 *
 * Successor of C263 (resolver wire, legacy netdb, passwd/group iterators,
 * HOSTALIASES, getaddrinfo edges, gai_strerror, if bounds, netgroups).
 * Slices:
 *   E  ethers: ether_aton/ether_ntoa forms, ether_line parsing and the
 *      ether_hostton/ether_ntohost miss path.
 *   T  IPv6 extension headers: inet6_opt_* (init/append/finish/next/find/
 *      get_val/set_val and their error returns), inet6_rth_* (space, init,
 *      add, segments, getaddr, reverse), the inet6_rthdr_* cmsg aliases and
 *      the legacy inet6_option_* API.
 *   X  herror text edges: NULL, empty and prefixed argument, several
 *      h_errno values, hstrerror out-of-range.
 *   B  BIND name API: res_hnok/ownok/mailok/dnok, ns_name_pton/ntop/unpack/
 *      pack/compress/uncompress/skip/rollback, dn_comp/dn_skipname,
 *      ns_makecanon, ns_samename, ns_format_ttl/ns_parse_ttl.
 *   O  hostent iterator invariants and servent/protoent stayopen behavior.
 *   F  fsent invariants: set/get/end iteration structure, stable restarts,
 *      by-file/by-spec miss paths.
 *   V  rpc netdb invariants: rpcent iteration structure, stable restart,
 *      by-name/number miss paths.
 *   M  getaddrinfo/getnameinfo leftovers: NI_NAMEREQD on loopback,
 *      AF_UNIX family error, AI_CANONNAME on a numeric node, service-name
 *      socktype matrix.
 *   I  getifaddrs cross-entry invariants: family/sa_len, per-name flags,
 *      netmask family, second enumeration identical.
 *
 * Every risky case runs in its own child process.  Lines are "ID key=value";
 * --check compares them byte for byte with the host golden.
 */
#include <sys/types.h>
#define __APPLE_USE_RFC_3542 1
#include <sys/socket.h>
#include <sys/param.h>
#include <sys/time.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <arpa/nameser.h>
#include <arpa/nameser_compat.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <net/ethernet.h>
#include <ifaddrs.h>
#include <netdb.h>
#include <fstab.h>
#include <resolv.h>
#include <grp.h>
#include <pwd.h>
#include <membership.h>
#include <uuid/uuid.h>
#include <errno.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static char **lines;
static size_t nlines, alines;
static int child_mode;
static const char *only;

static int
want(char g)
{
	return only == NULL || strchr(only, g) != NULL;
}

static void
emit(const char *fmt, ...)
{
	va_list ap;
	char *s = NULL;

	if (child_mode) {
		va_start(ap, fmt);
		vprintf(fmt, ap);
		va_end(ap);
		putchar('\n');
		return;
	}
	va_start(ap, fmt);
	if (vasprintf(&s, fmt, ap) < 0) s = NULL;
	va_end(ap);
	if (s == NULL) {
		fprintf(stderr, "C272: out of memory\n");
		exit(2);
	}
	if (nlines == alines) {
		alines = alines ? alines * 2 : 128;
		lines = realloc(lines, alines * sizeof(*lines));
		if (lines == NULL) exit(2);
	}
	lines[nlines++] = s;
}

/* Printable one-token rendering of a NUL-terminated byte string. */
static const char *
tok(const char *s)
{
	static char bufs[8][512];
	static int idx;
	char *buf = bufs[idx++ & 7];
	size_t i, o = 0;

	if (s == NULL) return "-";
	for (i = 0; s[i] != '\0' && o + 4 < sizeof(bufs[0]); i++) {
		unsigned char c = (unsigned char)s[i];
		if (c > 0x20 && c < 0x7f && c != '\\') buf[o++] = (char)c;
		else o += snprintf(buf + o, sizeof(bufs[0]) - o, "\\x%02x", c);
	}
	buf[o] = '\0';
	return buf;
}

static const char *
hex(const void *p, size_t n)
{
	static char bufs[8][512];
	static int idx;
	char *b = bufs[idx++ & 7];
	const unsigned char *q = p;
	size_t i, o = 0;

	for (i = 0; i < n && o + 3 < sizeof(bufs[0]); i++)
		o += snprintf(b + o, sizeof(bufs[0]) - o, "%02x", q[i]);
	b[o] = '\0';
	return b;
}

/* Length of an uncompressed wire-format name, for display only. */
static int
wirelen(const u_char *p)
{
	int o = 0;

	while (o < 255) {
		unsigned c = p[o];

		if (c == 0) return o + 1;
		if (c > 63) return o;
		o += 1 + c;
	}
	return o;
}

static void
fork_run(const char *label, void (*fn)(void))
{
	int fds[2];
	pid_t pid;
	int status;
	FILE *f;
	char *line = NULL;
	size_t cap = 0;

	if (pipe(fds) != 0) {
		emit("%s PIPE-FAIL", label);
		return;
	}
	fflush(stdout);
	pid = fork();
	if (pid == 0) {
		close(fds[0]);
		dup2(fds[1], STDOUT_FILENO);
		dup2(fds[1], STDERR_FILENO);
		close(fds[1]);
		setvbuf(stdout, NULL, _IONBF, 0);
		child_mode = 1;
		alarm(30);
		fn();
		fflush(NULL);
		_exit(0);
	}
	close(fds[1]);
	f = fdopen(fds[0], "r");
	if (f == NULL) {
		close(fds[0]);
		waitpid(pid, &status, 0);
		emit("%s PIPE-FAIL", label);
		return;
	}
	while (getline(&line, &cap, f) >= 0) {
		size_t n = strlen(line);

		while (n && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = '\0';
		emit("%s", line);
	}
	free(line);
	fclose(f);
	waitpid(pid, &status, 0);
	if (WIFSIGNALED(status)) {
		if (WTERMSIG(status) == SIGALRM) emit("%s TIMEOUT", label);
		else emit("%s CRASH sig=%d", label, WTERMSIG(status));
	} else if (WIFEXITED(status) && WEXITSTATUS(status) != 0) {
		emit("%s EXIT status=%d", label, WEXITSTATUS(status));
	}
}

/*
 * E: ethers.
 */

static void
ether_one(void)
{
	static const char *forms[] = {
		"0:1:2:3:4:5", "aa:bb:cc:dd:ee:ff", "AA:BB:CC:DD:EE:FF",
		"1:2:3:4:5:6", "00:00:00:00:00:00", "ff:ff:ff:ff:ff:ff",
		"1:2:3:4:5", "1:2:3:4:5:6:7", "", ":", "1::2:3:4:5",
		"1:2:3:4:5:g", "1:2:3:4:5:6x", " 1:2:3:4:5:6",
		"123:2:3:4:5:6", "0x1:2:3:4:5:6",
	};
	static const char *elines[] = {
		"0:1:2:3:4:5 host1",
		"0:1:2:3:4:5\thost2",
		"0:1:2:3:4:5",
		"0:1:2:3:4:5 ",
		"#comment",
		"bad host",
		"",
		"aa:bb:cc:dd:ee:ff  long-name",
	};
	struct ether_addr ea;
	char host[64];
	size_t i;

	for (i = 0; i < sizeof(forms) / sizeof(forms[0]); i++) {
		struct ether_addr *a = ether_aton(forms[i]);

		emit("E0.%zu f=%s a=%s", i, tok(forms[i]),
		    a ? tok(ether_ntoa(a)) : "-");
	}
	memset(&ea, 0, sizeof(ea));
	emit("E1zero %s", tok(ether_ntoa(&ea)));
	memset(&ea, 0xff, sizeof(ea));
	emit("E1ff %s", tok(ether_ntoa(&ea)));

	for (i = 0; i < sizeof(elines) / sizeof(elines[0]); i++) {
		int rc;

		memset(&ea, 0x5a, sizeof(ea));
		memset(host, 0x5a, sizeof(host));
		host[0] = '\0';
		rc = ether_line(elines[i], &ea, host);
		emit("E2.%zu rc=%d a=%s h=%s", i, rc,
		    rc == 0 ? tok(ether_ntoa(&ea)) : "-",
		    rc == 0 ? tok(host) : "-");
	}
	{
		int rc;

		memset(&ea, 0, sizeof(ea));
		rc = ether_hostton("localhost", &ea);
		emit("E3hostton rc=%d", rc);
		memset(host, 0, sizeof(host));
		rc = ether_ntohost(host, &ea);
		emit("E4ntohost rc=%d h=%s", rc, rc == 0 ? tok(host) : "-");
	}
}

/*
 * T: IPv6 extension headers (RFC 3542 buffer API, cmsg API, legacy API).
 */

static void
inet6_one(void)
{
	char buf[64];
	int off, rc, len, i;
	uint8_t type;
	socklen_t olen;
	void *dp;
	uint32_t v;

	emit("T0null0 %d", inet6_opt_init(NULL, 0));
	emit("T0null7 %d", inet6_opt_init(NULL, 7));
	emit("T0null8 %d", inet6_opt_init(NULL, 8));
	emit("T1buf0 %d", inet6_opt_init(buf, 0));
	emit("T1buf8 %d", inet6_opt_init(buf, 8));
	emit("T1buf64 %d", inet6_opt_init(buf, sizeof(buf)));

	memset(buf, 0xaa, sizeof(buf));
	off = inet6_opt_init(buf, sizeof(buf));
	emit("T2init %d", off);
	v = htonl(0x01020304);
	dp = NULL;
	rc = inet6_opt_append(buf, sizeof(buf), off, IPV6_HOPLIMIT, 4, 4, &dp);
	emit("T4append %d dp=%d", rc, dp != NULL);
	if (dp) memcpy(dp, &v, 4);
	off = rc;
	v = htonl(0x0a0b0c0d);
	dp = NULL;
	rc = inet6_opt_append(buf, sizeof(buf), off, IPV6_TCLASS, 4, 4, &dp);
	emit("T5append %d dp=%d", rc, dp != NULL);
	if (dp) memcpy(dp, &v, 4);
	off = rc;
	dp = NULL;
	rc = inet6_opt_append(buf, sizeof(buf), off, 0x23, 5, 4, &dp);
	emit("T6append %d dp=%d", rc, dp != NULL);
	if (dp) memcpy(dp, "abcde", 5);
	if (rc >= 0) off = rc;
	len = inet6_opt_finish(buf, sizeof(buf), off);
	emit("T13finish %d", len);
	emit("T14finish-small %d", inet6_opt_finish(buf, 8, off));
	{
		char sbuf[64];
		void *sdp;

		memcpy(sbuf, buf, sizeof(sbuf));
		sdp = NULL;
		emit("T7full %d", inet6_opt_append(sbuf, 16, 2, 0x30, 8, 8, &sdp));
		sdp = NULL;
		emit("T8align %d", inet6_opt_append(sbuf, sizeof(sbuf), 2, 0x30, 4, 3, &sdp));
		sdp = NULL;
		emit("T9aligngtlen %d", inet6_opt_append(sbuf, sizeof(sbuf), 2, 0x30, 2, 4, &sdp));
		sdp = NULL;
		emit("T10len %d", inet6_opt_append(sbuf, sizeof(sbuf), 2, 0x30, 256, 4, &sdp));
		sdp = NULL;
		emit("T11type0 %d", inet6_opt_append(sbuf, sizeof(sbuf), 2, 0, 4, 4, &sdp));
		sdp = NULL;
		emit("T12type1 %d", inet6_opt_append(sbuf, sizeof(sbuf), 2, 1, 4, 4, &sdp));
	}

	off = 0;
	for (i = 0; i < 5; i++) {
		type = 0;
		olen = 0;
		dp = NULL;
		rc = inet6_opt_next(buf, len, off, &type, &olen, &dp);
		emit("T15next.%d rc=%d type=%d len=%d data=%s", i, rc,
		    (int)type, (int)olen, dp ? hex(dp, olen) : "-");
		if (rc < 0) break;
		off = rc;
	}
	olen = 0;
	dp = NULL;
	rc = inet6_opt_find(buf, len, 0, 0x23, &olen, &dp);
	emit("T16find %d len=%d data=%s", rc, (int)olen, dp ? hex(dp, olen) : "-");
	olen = 0;
	dp = NULL;
	rc = inet6_opt_find(buf, len, 0, 0x44, &olen, &dp);
	emit("T17find-miss %d dp=%d", rc, dp != NULL);
	olen = 0;
	dp = NULL;
	rc = inet6_opt_find(buf, len, 0, IPV6_HOPLIMIT, &olen, &dp);
	emit("T18find-hl %d len=%d", rc, (int)olen);
	if (dp != NULL) {
		uint32_t got = 0;

		rc = inet6_opt_get_val(dp, 0, &got, 4);
		emit("T19get %d %08x", rc, ntohl(got));
		v = htonl(0x55667788);
		rc = inet6_opt_set_val(dp, 0, &v, 4);
		emit("T20set %d", rc);
		rc = inet6_opt_get_val(dp, 0, &got, 4);
		emit("T21get2 %d %08x", rc, ntohl(got));
	}

	{
		struct in6_addr a[3];
		char rbuf[64], rbuf2[64];
		socklen_t sp;
		void *rp;
		int r1, r2, r3;

		inet_pton(AF_INET6, "2001:db8::1", &a[0]);
		inet_pton(AF_INET6, "2001:db8::2", &a[1]);
		inet_pton(AF_INET6, "2001:db8::3", &a[2]);

		sp = inet6_rth_space(IPV6_RTHDR_TYPE_0, 0);
		emit("T22sp0 %d", (int)sp);
		sp = inet6_rth_space(IPV6_RTHDR_TYPE_0, 2);
		emit("T22sp2 %d", (int)sp);
		sp = inet6_rth_space(IPV6_RTHDR_TYPE_0, 127);
		emit("T22sp127 %d", (int)sp);
		sp = inet6_rth_space(IPV6_RTHDR_TYPE_0, 128);
		emit("T22sp128 %d", (int)sp);
		sp = inet6_rth_space(99, 1);
		emit("T22sp99 %d", (int)sp);

		memset(rbuf, 0, sizeof(rbuf));
		rp = inet6_rth_init(rbuf, sizeof(rbuf), IPV6_RTHDR_TYPE_0, 2);
		emit("T23init %d seg=%d", rp != NULL, rp ? inet6_rth_segments(rp) : -1);
		r1 = inet6_rth_add(rp, &a[0]);
		r2 = inet6_rth_add(rp, &a[1]);
		r3 = inet6_rth_add(rp, &a[2]);
		emit("T24add %d,%d,%d", r1, r2, r3);
		emit("T25seg %d", inet6_rth_segments(rp));
		for (i = 0; i < 4; i++) {
			struct in6_addr *ap = inet6_rth_getaddr(rp, i);
			char s[64];

			emit("T26addr.%d %s", i,
			    ap ? inet_ntop(AF_INET6, ap, s, sizeof(s)) : "-");
		}
		memset(rbuf2, 0, sizeof(rbuf2));
		emit("T27reverse %d", inet6_rth_reverse(rbuf, rbuf2));
		for (i = 0; i < 3; i++) {
			struct in6_addr *ap = inet6_rth_getaddr(rbuf2, i);
			char s[64];

			emit("T28rev.%d %s", i,
			    ap ? inet_ntop(AF_INET6, ap, s, sizeof(s)) : "-");
		}
		emit("T29small %d", inet6_rth_init(rbuf, 8, IPV6_RTHDR_TYPE_0, 2) != NULL);
		emit("T30badtype %d", inet6_rth_init(rbuf, sizeof(rbuf), 99, 2) != NULL);
		emit("T31get-neg %d", inet6_rth_getaddr(rbuf, -1) != NULL);
	}

	{
		char cbuf[64];
		struct cmsghdr *cm;
		size_t ssp;
		struct in6_addr a;

		inet_pton(AF_INET6, "2001:db8::9", &a);
		ssp = inet6_rthdr_space(IPV6_RTHDR_TYPE_0, 2);
		emit("T32rthdr-space %d", (int)ssp);
		memset(cbuf, 0, sizeof(cbuf));
		cm = inet6_rthdr_init(cbuf, IPV6_RTHDR_TYPE_0);
		emit("T33rthdr-init %d", cm != NULL);
		rc = inet6_rthdr_add(cm, &a, IPV6_RTHDR_LOOSE);
		emit("T34add %d", rc);
		rc = inet6_rthdr_add(cm, &a, IPV6_RTHDR_STRICT);
		emit("T35add %d", rc);
		emit("T36seg %d", inet6_rthdr_segments(cm));
		rc = inet6_rthdr_getflags(cm, 0);
		emit("T37flags %d", rc);
		rc = inet6_rthdr_lasthop(cm, IPV6_RTHDR_STRICT);
		emit("T38last %d", rc);
		{
			struct in6_addr *ap = inet6_rthdr_getaddr(cm, 0);
			char s[64];

			emit("T39addr0 %s",
			    ap ? inet_ntop(AF_INET6, ap, s, sizeof(s)) : "-");
			ap = inet6_rthdr_getaddr(cm, 1);
			emit("T39addr1 %s",
			    ap ? inet_ntop(AF_INET6, ap, s, sizeof(s)) : "-");
		}
	}

	{
		char cbuf[128];
		struct cmsghdr *cm = NULL;
		uint8_t *dp2 = NULL;
		uint8_t opt1[6] = { 0x05, 0x02, 0x00, 0x00, 0x01, 0x02 };
		uint8_t opt2[2] = { 0x01, 0x04 };

		memset(cbuf, 0, sizeof(cbuf));
		emit("T40space %d,%d,%d", inet6_option_space(0),
		    inet6_option_space(2), inet6_option_space(9));
		rc = inet6_option_init(cbuf, &cm, IPV6_HOPOPTS);
		emit("T41init %d %d", rc, cm != NULL);
		rc = inet6_option_init(cbuf, &cm, IPV6_RTHDR);
		emit("T42badtype %d", rc);
		rc = inet6_option_init(cbuf, &cm, IPV6_HOPOPTS);
		emit("T43init2 %d", rc);
		rc = inet6_option_append(cm, opt1, 1, 4);
		emit("T44app %d len=%d", rc, (int)cm->cmsg_len);
		rc = inet6_option_append(cm, opt2, 1, 4);
		emit("T45app %d len=%d", rc, (int)cm->cmsg_len);
		dp2 = NULL;
		rc = inet6_option_next(cm, &dp2);
		emit("T46next %d type=%d data=%s", rc, dp2 ? dp2[0] : -1,
		    dp2 ? hex(dp2 + 2, dp2[1]) : "-");
		rc = inet6_option_next(cm, &dp2);
		emit("T47next %d type=%d", rc, dp2 ? dp2[0] : -1);
		dp2 = NULL;
		rc = inet6_option_next(cm, &dp2);
		emit("T47bnext-restart %d type=%d", rc, dp2 ? dp2[0] : -1);
		dp2 = NULL;
		rc = inet6_option_find(cm, &dp2, 0x05);
		emit("T48find %d data=%s", rc, dp2 ? hex(dp2, 2) : "-");
		dp2 = NULL;
		rc = inet6_option_find(cm, &dp2, 0x44);
		emit("T49find-miss %d", rc);
		rc = inet6_option_append(cm, opt1, 3, 4);
		emit("T50badalign %d", rc);
	}
}

/*
 * X: herror text edges.
 */

static void
herr_one(void)
{
	h_errno = 2;
	emit("X2before");
	herror(NULL);
	emit("X3after-null he=%d", h_errno);
	herror("");
	emit("X4after-empty");
	herror("pre");
	emit("X5after-pre");
	h_errno = 4;
	herror("x");
	emit("X6after-nodata");
	h_errno = 0;
	herror("y");
	emit("X7after-zero");
	h_errno = -1;
	herror("z");
	emit("X8after-neg");
	h_errno = 1000;
	herror("w");
	emit("X9after-big");
	emit("X10str-neg %s", tok(hstrerror(-5)));
	emit("X11str-big %s", tok(hstrerror(999)));
}

/*
 * B: BIND name API.
 */

static void
nsname_one(void)
{
	static const char *strs[] = {
		"example.com", "example", "-bad.com", "bad-.com", "a..b", "",
		"a_b.com", "trailing.dot.", "*", "a b", "123",
		"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
		"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
		"user@example.com", "user", "user@-bad",
	};
	u_char wire[300], wire2[300], pbuf[128];
	char out[300];
	size_t i;
	int rc;

	for (i = 0; i < sizeof(strs) / sizeof(strs[0]); i++)
		emit("B0.%zu s=%s hn=%d ow=%d ml=%d dn=%d", i, tok(strs[i]),
		    res_hnok(strs[i]), res_ownok(strs[i]), res_mailok(strs[i]),
		    res_dnok(strs[i]));

	memset(wire, 0, sizeof(wire));
	rc = ns_name_pton("example.com", wire, sizeof(wire));
	emit("B1pton %d %s", rc, hex(wire, wirelen(wire)));
	rc = ns_name_ntop(wire, out, sizeof(out));
	emit("B2ntop %d %s", rc, rc >= 0 ? tok(out) : "-");
	rc = ns_name_ntop(wire, out, 5);
	emit("B3ntop-small %d", rc);
	memset(wire, 0, sizeof(wire));
	rc = ns_name_pton(".", wire, sizeof(wire));
	emit("B4root %d %s", rc, hex(wire, wirelen(wire)));
	rc = ns_name_pton("", wire, sizeof(wire));
	emit("B5empty %d", rc);
	memset(wire, 0, sizeof(wire));
	rc = ns_name_pton("a\\.b.c", wire, sizeof(wire));
	emit("B6esc %d %s", rc, hex(wire, wirelen(wire)));
	rc = ns_name_pton("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
	    wire, sizeof(wire));
	emit("B7long %d", rc);
	rc = ns_name_ntop((const u_char *)"\xc0\x00", out, sizeof(out));
	emit("B8ptr-top %d", rc);

	{
		u_char msg[80];

		memset(msg, 0, sizeof(msg));
		msg[12] = 3; memcpy(msg + 13, "www", 3);
		msg[16] = 7; memcpy(msg + 17, "example", 7);
		msg[24] = 3; memcpy(msg + 25, "com", 3);
		msg[28] = 0;
		msg[29] = 0xc0; msg[30] = 12;
		msg[31] = 0xc0; msg[32] = 31;
		msg[33] = 0xc0; msg[34] = 40;
		msg[40] = 1; msg[41] = 'x'; msg[42] = 0;

		rc = ns_name_unpack(msg, msg + sizeof(msg), msg + 12, (u_char *)out, sizeof(out));
		emit("B9unpack %d %s", rc, rc >= 0 ? tok(out) : "-");
		rc = ns_name_unpack(msg, msg + sizeof(msg), msg + 29, (u_char *)out, sizeof(out));
		emit("B10ptr %d %s", rc, rc >= 0 ? tok(out) : "-");
		rc = ns_name_unpack(msg, msg + sizeof(msg), msg + 31, (u_char *)out, sizeof(out));
		emit("B11loop %d", rc);
		rc = ns_name_unpack(msg, msg + sizeof(msg), msg + 33, (u_char *)out, sizeof(out));
		emit("B12fwd %d %s", rc, rc >= 0 ? tok(out) : "-");
	}

	{
		u_char *dnptrs[20];

		memset(pbuf, 0, sizeof(pbuf));
		memset(dnptrs, 0, sizeof(dnptrs));
		dnptrs[0] = pbuf;
		rc = ns_name_pton("example.com", wire, sizeof(wire));
		rc = ns_name_pack(wire, pbuf, sizeof(pbuf), dnptrs, &dnptrs[19]);
		emit("B13pack %d %s", rc, rc > 0 ? hex(pbuf, rc) : "-");
		rc = ns_name_pton("www.example.com", wire2, sizeof(wire2));
		rc = ns_name_pack(wire2, pbuf + 32, sizeof(pbuf) - 32, dnptrs, &dnptrs[19]);
		emit("B14pack2 %d %s", rc, rc > 0 ? hex(pbuf + 32, rc) : "-");
		ns_name_rollback(pbuf + 32, (const u_char **)dnptrs, &dnptrs[19]);
		rc = ns_name_pton("ftp.example.com", wire2, sizeof(wire2));
		rc = ns_name_pack(wire2, pbuf + 64, sizeof(pbuf) - 64, dnptrs, &dnptrs[19]);
		emit("B15pack-rollback %d %s", rc, rc > 0 ? hex(pbuf + 64, rc) : "-");
	}

	{
		u_char *dnptrs[20];

		memset(pbuf, 0, sizeof(pbuf));
		memset(dnptrs, 0, sizeof(dnptrs));
		dnptrs[0] = pbuf;
		rc = ns_name_compress("example.com", pbuf, sizeof(pbuf), dnptrs, &dnptrs[19]);
		emit("B16compress %d %s", rc, rc > 0 ? hex(pbuf, rc) : "-");
		rc = ns_name_compress("www.example.com", pbuf + 32, sizeof(pbuf) - 32,
		    dnptrs, &dnptrs[19]);
		emit("B17compress2 %d %s", rc, rc > 0 ? hex(pbuf + 32, rc) : "-");
		rc = ns_name_uncompress(pbuf, pbuf + sizeof(pbuf), pbuf + 32,
		    (u_char *)out, sizeof(out));
		emit("B18uncompress %d %s", rc, rc > 0 ? tok(out) : "-");
		{
			u_char *cp = pbuf;

			rc = ns_name_skip(&cp, pbuf + sizeof(pbuf));
			emit("B19skip %d off=%d", rc, (int)(cp - pbuf));
			cp = pbuf + 32;
			rc = ns_name_skip(&cp, pbuf + sizeof(pbuf));
			emit("B20skip2 %d off=%d", rc, (int)(cp - pbuf));
		}
	}

	{
		u_char cbuf[128];
		u_char *dnptrs[20];

		memset(cbuf, 0, sizeof(cbuf));
		memset(dnptrs, 0, sizeof(dnptrs));
		dnptrs[0] = cbuf;
		rc = dn_comp("example.com", cbuf, sizeof(cbuf), dnptrs, &dnptrs[19]);
		emit("B21dncomp %d %s", rc, rc > 0 ? hex(cbuf, rc) : "-");
		rc = dn_comp("www.example.com", cbuf + 32, sizeof(cbuf) - 32,
		    dnptrs, &dnptrs[19]);
		emit("B22dncomp2 %d %s", rc, rc > 0 ? hex(cbuf + 32, rc) : "-");
		rc = dn_skipname(cbuf, cbuf + sizeof(cbuf));
		emit("B23dnskip %d", rc);
		rc = dn_comp("", cbuf + 64, sizeof(cbuf) - 64, NULL, NULL);
		emit("B24dncomp-empty %d", rc);
	}

	rc = ns_makecanon("example.com", out, sizeof(out));
	emit("B25canon %d %s", rc, rc == 0 ? tok(out) : "-");
	rc = ns_makecanon("example.com.", out, sizeof(out));
	emit("B26canon2 %d %s", rc, rc == 0 ? tok(out) : "-");
	rc = ns_makecanon("", out, sizeof(out));
	emit("B27canon3 %d %s", rc, rc == 0 ? tok(out) : "-");
	rc = ns_makecanon("a..b", out, sizeof(out));
	emit("B28canon4 %d", rc);
	{
		int s1, s2, s3, s4;

		s1 = ns_samename("example.com", "EXAMPLE.COM.");
		s2 = ns_samename("a.b", "a.b");
		s3 = ns_samename("a.b", "b.a");
		s4 = ns_samename(".", ".");
		emit("B29same %d,%d,%d,%d", s1, s2, s3, s4);
	}
	{
		u_long ttl = 0;

		rc = ns_format_ttl(0, out, sizeof(out));
		emit("B30ttl0 %d %s", rc, rc >= 0 ? tok(out) : "-");
		rc = ns_format_ttl(3600, out, sizeof(out));
		emit("B31ttl3600 %d %s", rc, rc >= 0 ? tok(out) : "-");
		rc = ns_format_ttl(3661, out, sizeof(out));
		emit("B32ttl3661 %d %s", rc, rc >= 0 ? tok(out) : "-");
		rc = ns_format_ttl(604861, out, sizeof(out));
		emit("B33ttl604861 %d %s", rc, rc >= 0 ? tok(out) : "-");
		rc = ns_format_ttl(INT_MAX, out, sizeof(out));
		emit("B34ttlmax %d %s", rc, rc >= 0 ? tok(out) : "-");
		rc = ns_format_ttl(3600, out, 2);
		emit("B35ttl-small %d", rc);
		ttl = 0;
		rc = ns_parse_ttl("1h30m", &ttl);
		emit("B36parse %d %lu", rc, ttl);
		ttl = 0;
		rc = ns_parse_ttl("1w2d3h4m5s", &ttl);
		emit("B37parse %d %lu", rc, ttl);
		ttl = 0;
		rc = ns_parse_ttl("bogus", &ttl);
		emit("B38parse %d %lu", rc, ttl);
		ttl = 0;
		rc = ns_parse_ttl("", &ttl);
		emit("B39parse %d %lu", rc, ttl);
	}
}

/*
 * O: hostent iterator invariants, servent/protoent stayopen behavior.
 */

static void
iter_one(void)
{
	struct hostent *h;
	int n = 0, bad = 0, i;
	char *names[128];

	sethostent(0);
	while ((h = gethostent()) != NULL && n < 128) {
		if (h->h_name == NULL || h->h_aliases == NULL ||
		    h->h_addr_list == NULL || h->h_addr_list[0] == NULL ||
		    (h->h_addrtype != AF_INET && h->h_addrtype != AF_INET6))
			bad++;
		else {
			int k;

			for (k = 0; h->h_aliases[k] != NULL && k < 64; k++) ;
			if (k == 64) bad++;
			else names[n++] = strdup(h->h_name);
		}
	}
	endhostent();
	emit("O0host npos=%d bad=%d", n > 0, bad);
	sethostent(0);
	h = gethostent();
	emit("O1stable %d", h != NULL && h->h_name != NULL &&
	    n > 0 && strcmp(h->h_name, names[0]) == 0);
	endhostent();
	for (i = 0; i < n; i++) free(names[i]);

	{
		struct servent *s;
		char *first = NULL, *stay = NULL, *plain = NULL, *rew = NULL;
		int lookup;

		setservent(1);
		s = getservent();
		if (s != NULL) first = strdup(s->s_name);
		lookup = getservbyname("ssh", "tcp") != NULL;
		s = getservent();
		if (s != NULL) stay = strdup(s->s_name);
		endservent();

		setservent(1);
		s = getservent();
		s = getservent();
		if (s != NULL) plain = strdup(s->s_name);
		endservent();

		setservent(0);
		s = getservent();
		getservbyname("ssh", "tcp");
		s = getservent();
		if (s != NULL) rew = strdup(s->s_name);
		endservent();

		emit("O2serv first=%d lookup=%d staycont=%d plaincont=%d same=%d",
		    first != NULL, lookup,
		    stay != NULL && first != NULL && strcmp(stay, first) != 0,
		    rew != NULL && first != NULL && strcmp(rew, first) != 0,
		    stay != NULL && rew != NULL && strcmp(stay, rew) == 0);
		free(first); free(stay); free(plain); free(rew);
	}
	{
		struct protoent *p;
		char *stay = NULL, *plain = NULL;

		setprotoent(1);
		p = getprotoent();
		getprotobyname("tcp");
		p = getprotoent();
		if (p != NULL) stay = strdup(p->p_name);
		endprotoent();

		setprotoent(1);
		p = getprotoent();
		p = getprotoent();
		if (p != NULL) plain = strdup(p->p_name);
		endprotoent();
		emit("O3proto stay=%d", stay != NULL && plain != NULL &&
		    strcmp(stay, plain) == 0);
		free(stay); free(plain);
	}
}

/*
 * F: fstab iterator invariants.
 */

static void
fsent_one(void)
{
	struct fstab *fs;
	int rc, bad = 0, stable;
	char *first1 = NULL, *first2 = NULL;

	errno = 0;
	rc = setfsent();
	emit("F0set rc=%d", rc);
	while ((fs = getfsent()) != NULL) {
		if (fs->fs_spec == NULL || fs->fs_file == NULL ||
		    fs->fs_vfstype == NULL || fs->fs_mntops == NULL ||
		    fs->fs_type == NULL || fs->fs_freq < 0 || fs->fs_passno < 0)
			bad++;
	}
	endfsent();
	emit("F1scan bad=%d", bad);

	setfsent();
	fs = getfsent();
	if (fs != NULL && fs->fs_spec != NULL) first1 = strdup(fs->fs_spec);
	endfsent();
	setfsent();
	fs = getfsent();
	if (fs != NULL && fs->fs_spec != NULL) first2 = strdup(fs->fs_spec);
	endfsent();
	stable = (first1 == NULL && first2 == NULL) ||
	    (first1 != NULL && first2 != NULL && strcmp(first1, first2) == 0);
	emit("F2stable %d", stable);
	free(first1);
	free(first2);

	emit("F3file %d", getfsfile("/no/such/file") != NULL);
	emit("F4spec %d", getfsspec("no-such-spec") != NULL);
}

/*
 * V: rpc netdb invariants.
 */

static void
rpc_one(void)
{
	struct rpcent *r;
	int bad = 0, stable, n = 0;
	char *first1 = NULL, *first2 = NULL;

	setrpcent(0);
	while ((r = getrpcent()) != NULL && n < 128) {
		if (r->r_name == NULL || r->r_aliases == NULL) {
			bad++;
			continue;
		}
		{
			int k;

			for (k = 0; r->r_aliases[k] != NULL && k < 32; k++) ;
			if (k == 32) bad++;
		}
		n++;
	}
	endrpcent();
	emit("V0rpc bad=%d", bad);
	setrpcent(1);
	r = getrpcent();
	if (r != NULL && r->r_name != NULL) first1 = strdup(r->r_name);
	endrpcent();
	setrpcent(1);
	r = getrpcent();
	if (r != NULL && r->r_name != NULL) first2 = strdup(r->r_name);
	endrpcent();
	stable = (first1 == NULL && first2 == NULL) ||
	    (first1 != NULL && first2 != NULL && strcmp(first1, first2) == 0);
	emit("V1stable %d", stable);
	free(first1);
	free(first2);
	emit("V2byname-miss %d", getrpcbyname("no-such-rpc-c267") != NULL);
	emit("V3bynum-miss %d", getrpcbynumber(-12345) != NULL);
}

/*
 * M: getaddrinfo/getnameinfo leftovers.
 */

static void
gai_leftovers(void)
{
	struct sockaddr_in sin;
	struct sockaddr_in6 sin6;
	struct sockaddr_un sun;
	char host[256];
	int rc;

	memset(&sin, 0, sizeof(sin));
	sin.sin_len = sizeof(sin);
	sin.sin_family = AF_INET;
	sin.sin_addr.s_addr = htonl(0x7f000001);
	rc = getnameinfo((struct sockaddr *)&sin, sizeof(sin), host, sizeof(host),
	    NULL, 0, NI_NAMEREQD);
	emit("M0v4 rc=%d host=%s", rc, rc == 0 ? tok(host) : "-");
	memset(&sin6, 0, sizeof(sin6));
	sin6.sin6_len = sizeof(sin6);
	sin6.sin6_family = AF_INET6;
	sin6.sin6_addr = in6addr_loopback;
	rc = getnameinfo((struct sockaddr *)&sin6, sizeof(sin6), host, sizeof(host),
	    NULL, 0, NI_NAMEREQD);
	emit("M1v6 rc=%d host=%s", rc, rc == 0 ? tok(host) : "-");
	memset(&sun, 0, sizeof(sun));
	sun.sun_len = sizeof(sun);
	sun.sun_family = AF_UNIX;
	rc = getnameinfo((struct sockaddr *)&sun, sizeof(sun), host, sizeof(host),
	    NULL, 0, 0);
	emit("M2unix rc=%d", rc);

	{
		struct addrinfo hints, *res = NULL, *p;
		const char *canon = "-";

		memset(&hints, 0, sizeof(hints));
		hints.ai_family = AF_INET;
		hints.ai_socktype = SOCK_STREAM;
		hints.ai_flags = AI_CANONNAME;
		rc = getaddrinfo("127.0.0.1", "80", &hints, &res);
		for (p = res; p != NULL; p = p->ai_next)
			if (p->ai_canonname != NULL) {
				canon = tok(p->ai_canonname);
				break;
			}
		emit("M3canon rc=%d canon=%s", rc, canon);
		if (rc == 0) freeaddrinfo(res);
	}
	{
		struct addrinfo hints, *res = NULL, *p;
		char list[512] = "";
		int n = 0;

		memset(&hints, 0, sizeof(hints));
		hints.ai_family = AF_INET;
		rc = getaddrinfo(NULL, "ssh", &hints, &res);
		for (p = res; p != NULL && n < 16; p = p->ai_next) {
			char one[48];
			int port = 0;

			if (p->ai_family == AF_INET && p->ai_addr != NULL)
				port = ntohs(((struct sockaddr_in *)p->ai_addr)->sin_port);
			snprintf(one, sizeof(one), "%s%d/%d/%d",
			    n ? "," : "", p->ai_family, p->ai_socktype, port);
			strlcat(list, one, sizeof(list));
			n++;
		}
		emit("M4serv-n=%d rc=%d", n, rc);
		emit("M5serv-list %s", tok(list));
		if (rc == 0) freeaddrinfo(res);
	}
}

/*
 * I: getifaddrs cross-entry invariants.
 */

static void
ifaddrs_cross(void)
{
	struct ifaddrs *ifa = NULL, *ifa2 = NULL, *p, *q;
	int rc, n = 0, n2 = 0;
	int badname = 0, badlen = 0, badfam = 0, badflags = 0, badmask = 0;
	int stable = 1;
	char *names[64];
	unsigned int flags[64];
	int nnames = 0, i;

	rc = getifaddrs(&ifa);
	emit("I0 rc=%d npos=%d", rc, ifa != NULL);
	for (p = ifa; p != NULL && n < 1024; p = p->ifa_next, n++) {
		int k, found = -1;
		int fam;

		if (p->ifa_name == NULL) {
			badname++;
			continue;
		}
		for (k = 0; k < nnames; k++)
			if (strcmp(names[k], p->ifa_name) == 0) {
				found = k;
				break;
			}
		if (found < 0) {
			if (nnames < 64) {
				names[nnames] = strdup(p->ifa_name);
				flags[nnames] = p->ifa_flags;
				nnames++;
			}
		} else if (flags[found] != p->ifa_flags)
			badflags++;
		if (p->ifa_addr == NULL) continue;
		fam = p->ifa_addr->sa_family;
		if (fam == AF_INET && p->ifa_addr->sa_len != sizeof(struct sockaddr_in))
			badlen++;
		else if (fam == AF_INET6 && p->ifa_addr->sa_len != sizeof(struct sockaddr_in6))
			badlen++;
		else if (fam == AF_LINK &&
		    p->ifa_addr->sa_len < offsetof(struct sockaddr_dl, sdl_data))
			badlen++;
		if (p->ifa_netmask != NULL) {
			if ((fam == AF_INET || fam == AF_INET6) &&
			    p->ifa_netmask->sa_family != fam)
				badmask++;
		}
		if (p->ifa_dstaddr != NULL && p->ifa_dstaddr->sa_len != 0 &&
		    (fam == AF_INET || fam == AF_INET6) &&
		    p->ifa_dstaddr->sa_family != fam)
			badfam++;
	}
	emit("I1 bad-name=%d bad-len=%d bad-dstfam=%d bad-flags=%d bad-mask=%d",
	    badname > 0, badlen > 0, badfam > 0, badflags > 0, badmask > 0);

	rc = getifaddrs(&ifa2);
	emit("I2 rc2=%d", rc);
	p = ifa;
	q = ifa2;
	while (p != NULL && q != NULL) {
		if (strcmp(p->ifa_name ? p->ifa_name : "-", q->ifa_name ? q->ifa_name : "-") != 0 ||
		    p->ifa_flags != q->ifa_flags ||
		    (p->ifa_addr == NULL) != (q->ifa_addr == NULL))
			stable = 0;
		if (p->ifa_addr != NULL && q->ifa_addr != NULL) {
			int fam = p->ifa_addr->sa_family;

			if (q->ifa_addr->sa_family != fam) stable = 0;
			else if (fam == AF_INET) {
				struct sockaddr_in *a = (struct sockaddr_in *)p->ifa_addr;
				struct sockaddr_in *b = (struct sockaddr_in *)q->ifa_addr;

				if (a->sin_addr.s_addr != b->sin_addr.s_addr) stable = 0;
			} else if (fam == AF_INET6) {
				struct sockaddr_in6 *a = (struct sockaddr_in6 *)p->ifa_addr;
				struct sockaddr_in6 *b = (struct sockaddr_in6 *)q->ifa_addr;

				if (memcmp(&a->sin6_addr, &b->sin6_addr, 16) != 0) stable = 0;
			}
		}
		p = p->ifa_next;
		q = q->ifa_next;
		n2++;
	}
	if (p != NULL || q != NULL) stable = 0;
	emit("I3 stable=%d n2eq1=%d", stable, n2 == n);
	if (ifa2 != NULL) freeifaddrs(ifa2);
	if (ifa != NULL) freeifaddrs(ifa);
	for (i = 0; i < nnames; i++) free(names[i]);
}

/*
 * A: gethostbyname and getaddrinfo flag matrices.
 */

static int
halist(char **l)
{
	int n = 0;

	if (l == NULL) return -1;
	while (l[n] != NULL) n++;
	return n;
}

static void
ghbn_one(const char *label, const char *name)
{
	struct hostent *h = gethostbyname(name);

	emit("%s name=%s rc=%d hn=%s fam=%d len=%d n=%d a0=%s", label, tok(name),
	    h != NULL, h ? tok(h->h_name) : "-", h ? h->h_addrtype : -1,
	    h ? h->h_length : -1, h ? halist(h->h_addr_list) : -1,
	    h && h->h_addr_list[0] ?
	    tok(inet_ntoa(*(struct in_addr *)h->h_addr_list[0])) : "-");
}

static void
gai_one(const char *label, const char *node, const char *serv, int family,
    int socktype, int protocol, int flags)
{
	struct addrinfo hints, *res = NULL, *p;
	int rc, n = 0, st = -1, fam = -1;
	char host[NI_MAXHOST] = "-", canon[NI_MAXHOST] = "-";

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = family;
	hints.ai_socktype = socktype;
	hints.ai_protocol = protocol;
	hints.ai_flags = flags;
	rc = getaddrinfo(node, serv, &hints, &res);
	if (rc == 0) {
		for (p = res; p != NULL; p = p->ai_next) {
			if (n == 0) {
				st = p->ai_socktype;
				fam = p->ai_family;
				getnameinfo(p->ai_addr, p->ai_addrlen, host,
				    sizeof(host), NULL, 0, NI_NUMERICHOST);
			}
			n++;
		}
		if (res->ai_canonname != NULL)
			snprintf(canon, sizeof(canon), "%s", res->ai_canonname);
	}
	emit("%s rc=%d n=%d fam=%d st=%d host=%s canon=%s", label, rc, n, fam,
	    st, tok(host), tok(canon));
	if (res != NULL) freeaddrinfo(res);
}

static void
gai_matrix(void)
{
	ghbn_one("A0localhost", "localhost");
	ghbn_one("A1numeric4", "127.0.0.1");
	ghbn_one("A2numeric6", "::1");
	ghbn_one("A3empty", "");
	ghbn_one("A4broadcast", "255.255.255.255");

	gai_one("A10pass4", NULL, NULL, AF_INET, 0, 0, AI_PASSIVE);
	gai_one("A11pass6", NULL, NULL, AF_INET6, 0, 0, AI_PASSIVE);
	gai_one("A12pass0", NULL, NULL, AF_UNSPEC, 0, 0, AI_PASSIVE);
	gai_one("A13pass-svc", NULL, "http", AF_INET, SOCK_STREAM, 0, AI_PASSIVE);
	gai_one("A14num", "127.0.0.1", "80", AF_INET, 0, 0,
	    AI_NUMERICHOST | AI_NUMERICSERV);
	gai_one("A15num-svcname", "127.0.0.1", "http", AF_INET, 0, 0,
	    AI_NUMERICSERV);
	gai_one("A16num-hostname", "localhost", "80", AF_INET, 0, 0,
	    AI_NUMERICHOST);
	gai_one("A17canon", "127.0.0.1", NULL, AF_INET, SOCK_STREAM, 0,
	    AI_CANONNAME);
	gai_one("A18v4mapped6", "::1", "80", AF_INET6, 0, 0, AI_V4MAPPED);
	gai_one("A19v4mapped0", "127.0.0.1", "80", AF_UNSPEC, 0, 0, AI_V4MAPPED);
	gai_one("A20all", "localhost", "80", AF_INET6, 0, 0, AI_ALL);
	gai_one("A21mapped-all", "localhost", "80", AF_INET6, 0, 0,
	    AI_V4MAPPED | AI_ALL);
	gai_one("A22proto", "localhost", "ssh", AF_INET, 0, IPPROTO_TCP, 0);
	gai_one("A23dgram-ssh", "localhost", "ssh", AF_INET, SOCK_DGRAM, 0, 0);
	gai_one("A24unix", "localhost", "80", AF_UNIX, 0, 0, 0);
	gai_one("A25serv0", "127.0.0.1", "0", AF_INET, 0, 0, 0);
	gai_one("A26serv-big", "127.0.0.1", "65536", AF_INET, 0, 0, 0);
	gai_one("A27serv-neg", "127.0.0.1", "-1", AF_INET, 0, 0, 0);
	gai_one("A28empty-node", "", "80", AF_INET, 0, 0, AI_PASSIVE);
	gai_one("A29badflags", "127.0.0.1", "80", AF_INET, 0, 0, 0x40000000);
}

/*
 * S: services and protocols edges plus round-trip invariants.
 */

static void
servproto_one(void)
{
	static const char *protos[] = { NULL, "tcp", "udp", "xyz", "" };
	struct servent *s;
	struct protoent *p;
	int i, rt = 0, nnull = 0;
	char *names[8], *sprotos[8];
	int ports[8], nserv = 0;

	for (i = 0; i < (int)(sizeof(protos) / sizeof(protos[0])); i++) {
		s = getservbyport(htons(22), protos[i]);
		emit("S0.%d p=%s rc=%d name=%s port=%d proto=%s", i,
		    tok(protos[i]), s != NULL, s ? tok(s->s_name) : "-",
		    s ? ntohs(s->s_port) : -1, s ? tok(s->s_proto) : "-");
	}
	s = getservbyport(htons(0), NULL);
	emit("S1port0 rc=%d", s != NULL);
	s = getservbyport(htons(-1), "tcp");
	emit("S2portneg rc=%d", s != NULL);
	s = getservbyname("ssh", NULL);
	emit("S3ssh rc=%d port=%d", s != NULL, s ? ntohs(s->s_port) : -1);
	s = getservbyname("ssh", "udp");
	emit("S4ssh-udp rc=%d", s != NULL);
	s = getservbyname("domain", "udp");
	emit("S5domain-udp rc=%d port=%d", s != NULL, s ? ntohs(s->s_port) : -1);
	s = getservbyname("no-such-service-xyz", "tcp");
	emit("S6miss rc=%d", s != NULL);

	setservent(1);
	for (i = 0; i < 8; i++) {
		s = getservent();
		if (s == NULL) break;
		names[nserv] = strdup(s->s_name);
		sprotos[nserv] = strdup(s->s_proto);
		ports[nserv] = ntohs(s->s_port);
		nserv++;
	}
	endservent();
	for (i = 0; i < nserv; i++) {
		s = getservbyport(htons(ports[i]), sprotos[i]);
		if (s == NULL) nnull++;
		else if (strcmp(s->s_name, names[i]) == 0) rt++;
		free(names[i]);
		free(sprotos[i]);
	}
	emit("S7roundtrip rt=%d n=%d nnull=%d", rt, nserv, nnull);

	p = getprotobyname("tcp");
	emit("S8tcp rc=%d num=%d", p != NULL, p ? p->p_proto : -1);
	p = getprotobyname("TCP");
	emit("S9TCP rc=%d num=%d", p != NULL, p ? p->p_proto : -1);
	p = getprotobyname("icmp");
	emit("S10icmp rc=%d num=%d", p != NULL, p ? p->p_proto : -1);
	p = getprotobyname("no-such-proto-xyz");
	emit("S11miss rc=%d", p != NULL);
	p = getprotobynumber(6);
	emit("S12num6 rc=%d name=%s", p != NULL, p ? tok(p->p_name) : "-");
	p = getprotobynumber(0);
	emit("S13num0 rc=%d name=%s", p != NULL, p ? tok(p->p_name) : "-");
	p = getprotobynumber(-1);
	emit("S14numneg rc=%d", p != NULL);
	p = getprotobynumber(255);
	emit("S15num255 rc=%d name=%s", p != NULL, p ? tok(p->p_name) : "-");

	setprotoent(1);
	p = getprotoent();
	emit("S16first stay1 %s/%d", p ? tok(p->p_name) : "-", p ? p->p_proto : -1);
	p = getprotoent();
	emit("S17second stay1 %s/%d", p ? tok(p->p_name) : "-", p ? p->p_proto : -1);
	p = getprotobynumber(6);
	emit("S18lookup-mid %s/%d", p ? tok(p->p_name) : "-", p ? p->p_proto : -1);
	p = getprotoent();
	emit("S19after-lookup %s/%d", p ? tok(p->p_name) : "-", p ? p->p_proto : -1);
	endprotoent();
	setprotoent(0);
	p = getprotoent();
	emit("S20first stay0 %s/%d", p ? tok(p->p_name) : "-", p ? p->p_proto : -1);
	p = getprotoent();
	emit("S21second stay0 %s/%d", p ? tok(p->p_name) : "-", p ? p->p_proto : -1);
	endprotoent();
}

/*
 * N: if_nameindex invariants and ordering.
 */

static void
nameindex_one(void)
{
	struct if_nameindex *a, *b, *p;
	char buf[IF_NAMESIZE + 8];
	int n = 0, i, j, asc = 1, uniq = 1, rt = 1, stable = 1, term = 0;

	a = if_nameindex();
	b = if_nameindex();
	emit("N0 rc=%d,%d", a != NULL, b != NULL);
	if (a != NULL && b != NULL) {
		for (p = a; p->if_index != 0 && p->if_name != NULL; p++) n++;
		term = a[n].if_index == 0 && a[n].if_name == NULL;
		emit("N1 term=%d first=%s/%u", term, tok(a[0].if_name),
		    a[0].if_index);
		for (i = 1; i < n; i++)
			if (a[i].if_index <= a[i - 1].if_index) asc = 0;
		for (i = 0; i < n; i++) {
			if (if_nametoindex(a[i].if_name) != a[i].if_index) rt = 0;
			for (j = 0; j < i; j++)
				if (a[j].if_index == a[i].if_index ||
				    strcmp(a[j].if_name, a[i].if_name) == 0) uniq = 0;
		}
		for (i = 0; i <= n; i++)
			if (a[i].if_index != b[i].if_index ||
			    (a[i].if_name == NULL) != (b[i].if_name == NULL) ||
			    (a[i].if_name != NULL &&
			    strcmp(a[i].if_name, b[i].if_name) != 0)) stable = 0;
		emit("N2 asc=%d uniq=%d rt=%d stable=%d", asc, uniq, rt, stable);
	}
	memset(buf, 0x5a, sizeof(buf));
	errno = 0;
	emit("N3 indexto0 %s errno=%d", tok(if_indextoname(0, buf)), errno);
	errno = 0;
	emit("N4 nametoidx-empty %u errno=%d", if_nametoindex(""), errno);
	if (a != NULL) if_freenameindex(a);
	if (b != NULL) if_freenameindex(b);
	if_freenameindex(NULL);
}

/*
 * H: hstrerror table and herror text for every h_errno value.
 */

static void
hstr_one(void)
{
	static const int vs[] = { -2, -1, 0, 1, 2, 3, 4, 5, 6, 7, 42, 999 };
	char b[64];
	int i;

	for (i = 0; i < (int)(sizeof(vs) / sizeof(vs[0])); i++)
		emit("H0.%d v=%d s=%s", i, vs[i], tok(hstrerror(vs[i])));
	for (i = 0; i <= 5; i++) {
		h_errno = i;
		snprintf(b, sizeof(b), "herror%d", i);
		herror(b);
		emit("H1.%d he=%d", i, h_errno);
	}
	h_errno = 7;
	herror(NULL);
	emit("H2null he=%d", h_errno);
	emit("H3const %d,%d,%d,%d,%d,%d", NETDB_SUCCESS, NETDB_INTERNAL,
	    HOST_NOT_FOUND, TRY_AGAIN, NO_RECOVERY, NO_DATA);
}

/*
 * P: netdb _r ERANGE paths and uuid-keyed passwd/group lookups.
 */

static void
netdb_r_one(void)
{
	struct passwd pw, *pwr;
	struct group gr, *grr;
	char buf[1024];
	uuid_t uu;
	int rc;

	rc = getpwnam_r("root", &pw, buf, 1, &pwr);
	emit("P0 pwnam-1 rc=%d res=%d", rc, pwr != NULL);
	rc = getpwnam_r("root", &pw, buf, 0, &pwr);
	emit("P1 pwnam-0 rc=%d res=%d", rc, pwr != NULL);
	rc = getpwuid_r(0, &pw, buf, 1, &pwr);
	emit("P2 pwuid-1 rc=%d res=%d", rc, pwr != NULL);
	rc = getpwnam_r("no-such-user-xyz", &pw, buf, sizeof(buf), &pwr);
	emit("P3 pwnam-miss rc=%d res=%d", rc, pwr != NULL);
	rc = getpwuid_r(0, &pw, buf, sizeof(buf), &pwr);
	emit("P4 pwuid-root rc=%d res=%d name=%s", rc, pwr != NULL,
	    pwr ? tok(pwr->pw_name) : "-");
	rc = getgrnam_r("wheel", &gr, buf, 1, &grr);
	emit("P5 grnam-1 rc=%d res=%d", rc, grr != NULL);
	rc = getgrgid_r(0, &gr, buf, 1, &grr);
	emit("P6 grgid-1 rc=%d res=%d", rc, grr != NULL);
	rc = getgrnam_r("no-such-group-xyz", &gr, buf, sizeof(buf), &grr);
	emit("P7 grnam-miss rc=%d res=%d", rc, grr != NULL);
	rc = getgrgid_r(0, &gr, buf, sizeof(buf), &grr);
	emit("P8 grgid-root rc=%d res=%d gid=%d", rc, grr != NULL,
	    grr ? grr->gr_gid : -1);

	memset(uu, 0, sizeof(uu));
	emit("P9 pwuuid-zero %d", getpwuuid(uu) != NULL);
	rc = getpwuuid_r(uu, &pw, buf, sizeof(buf), &pwr);
	emit("P10 pwuuid-zero_r rc=%d res=%d", rc, pwr != NULL);
	memset(uu, 0xff, sizeof(uu));
	emit("P11 pwuuid-ff %d", getpwuuid(uu) != NULL);
	rc = mbr_uid_to_uuid(0, uu);
	emit("P12 mbr-uid0 rc=%d", rc);
	if (rc == 0) {
		struct passwd *pw2 = getpwuuid(uu);

		emit("P13 pwuuid-root %d name=%s", pw2 != NULL,
		    pw2 ? tok(pw2->pw_name) : "-");
		rc = getpwuuid_r(uu, &pw, buf, 1, &pwr);
		emit("P14 pwuuid-root_r1 rc=%d res=%d", rc, pwr != NULL);
	}
	rc = mbr_gid_to_uuid(0, uu);
	emit("P15 mbr-gid0 rc=%d", rc);
	if (rc == 0) {
		struct group *gr2 = getgruuid(uu);

		emit("P16 gruuid-root %d gid=%d", gr2 != NULL,
		    gr2 ? gr2->gr_gid : -1);
		rc = getgruuid_r(uu, &gr, buf, 1, &grr);
		emit("P17 gruuid-root_r1 rc=%d res=%d", rc, grr != NULL);
	}
}

/*
 * U: ethers edges and uuid_t helpers.
 */

static void
ether_uuid_one(void)
{
	static const char *elines[] = {
		"  aa:bb:cc:dd:ee:ff host",
		"\taa:bb:cc:dd:ee:ff\thost2",
		"aa:bb:cc:dd:ee:ff host extra",
		"aa:bb:cc:dd:ee:ff\thost #comment",
		"aa:bb:cc:dd:ee:ff",
		"aa:bb:cc:dd:ee:ff ",
		"aa:bb:cc:dd:ee",
		"aa:bb:cc:dd:ee:ffg host",
	};
	struct ether_addr ea, eb, *p;
	char *q;
	char host[64];
	char out[64];
	uuid_t u1, u2;
	size_t i;

	p = ether_aton("11:22:33:44:55:66");
	q = p ? ether_ntoa(p) : NULL;
	memset(&eb, 0xff, sizeof(eb));
	emit("U0aton %s", p ? tok(q) : "-");
	{
		char firstcopy[32];
		const char *r1, *r2;

		r1 = ether_ntoa(p);
		snprintf(firstcopy, sizeof(firstcopy), "%s", r1);
		r2 = ether_ntoa(&eb);
		emit("U1reuse same=%d first=%s second=%s", r1 == r2,
		    tok(firstcopy), tok(r2));
	}
	for (i = 0; i < sizeof(elines) / sizeof(elines[0]); i++) {
		int rc;

		memset(&ea, 0x5a, sizeof(ea));
		memset(host, 0x5a, sizeof(host));
		host[0] = '\0';
		rc = ether_line(elines[i], &ea, host);
		emit("U2.%zu rc=%d a=%s h=%s", i, rc,
		    rc == 0 ? tok(ether_ntoa(&ea)) : "-", rc == 0 ? tok(host) : "-");
	}
	errno = 0;
	memset(&ea, 0, sizeof(ea));
	emit("U3hostton-empty rc=%d errno=%d", ether_hostton("", &ea), errno);
	errno = 0;
	memset(&ea, 0, sizeof(ea));
	memset(host, 0, sizeof(host));
	emit("U4ntohost-zero rc=%d errno=%d h=%s", ether_ntohost(host, &ea),
	    errno, tok(host));
	p = ether_aton("1:2:3:4:5:6:7:8:9:10:11:12:13:14:15:16:17:18:19:20:21:22:23:24:25:26:27:28:29:30");
	emit("U5long %s", p ? tok(ether_ntoa(p)) : "-");

	uuid_clear(u1);
	emit("U6clear %s", hex(u1, sizeof(u1)));
	emit("U7parse-ok %d", uuid_parse("00112233-4455-6677-8899-aabbccddeeff", u1));
	emit("U8parsed %s", hex(u1, sizeof(u1)));
	uuid_copy(u2, u1);
	emit("U9compare %d", uuid_compare(u1, u2));
	emit("U10parse-bad %d", uuid_parse("zz", u2));
	uuid_unparse(u1, out);
	emit("U11unparse %s", tok(out));
	uuid_unparse_lower(u1, out);
	emit("U12lower %s", tok(out));
	uuid_unparse_upper(u1, out);
	emit("U13upper %s", tok(out));
}

/*
 * R: resolver wire encoders and dn_expand edges (no network I/O).
 */

static void
res_wire_one(void)
{
	struct __res_state st;
	u_char buf[512], msg[80];
	int rc, off;

	memset(&st, 0, sizeof(st));
	rc = res_ninit(&st);
	emit("R0init %d", rc);
	if (rc != 0) return;

	st.options = RES_RECURSE;
	memset(buf, 0, sizeof(buf));
	rc = res_nmkquery(&st, QUERY, "example.com", C_IN, T_A, NULL, 0, NULL,
	    buf, sizeof(buf));
	if (rc > 0) buf[0] = buf[1] = 0;
	emit("R1a-rd %d %s", rc, rc > 0 ? hex(buf, rc) : "-");

	st.options = 0;
	memset(buf, 0, sizeof(buf));
	rc = res_nmkquery(&st, QUERY, "example.com", C_IN, T_A, NULL, 0, NULL,
	    buf, sizeof(buf));
	if (rc > 0) buf[0] = buf[1] = 0;
	emit("R2a-nord %d %s", rc, rc > 0 ? hex(buf, rc) : "-");

	st.options = RES_RECURSE;
	memset(buf, 0, sizeof(buf));
	rc = res_nmkquery(&st, QUERY, "4.3.2.1.in-addr.arpa", C_IN, T_PTR, NULL,
	    0, NULL, buf, sizeof(buf));
	if (rc > 0) buf[0] = buf[1] = 0;
	emit("R3ptr %d %s", rc, rc > 0 ? hex(buf, rc) : "-");

	{
		u_char mx[8];

		mx[0] = 0; mx[1] = 10;
		mx[2] = 2; mx[3] = 'm'; mx[4] = 'x';
		mx[5] = 3; mx[6] = 'c'; mx[7] = 0;
		memset(buf, 0, sizeof(buf));
		rc = res_nmkquery(&st, QUERY, "example.com", C_IN, T_MX, mx,
		    sizeof(mx), NULL, buf, sizeof(buf));
		if (rc > 0) buf[0] = buf[1] = 0;
		emit("R4mx %d %s", rc, rc > 0 ? hex(buf, rc) : "-");
	}

	memset(buf, 0, sizeof(buf));
	rc = res_nmkquery(&st, QUERY, "version.bind", C_CHAOS, T_TXT, NULL, 0,
	    NULL, buf, sizeof(buf));
	if (rc > 0) buf[0] = buf[1] = 0;
	emit("R5chaos %d %s", rc, rc > 0 ? hex(buf, rc) : "-");

	memset(buf, 0, sizeof(buf));
	off = res_nmkquery(&st, QUERY, "example.com", C_IN, T_A, NULL, 0, NULL,
	    buf, sizeof(buf));
	if (off > 0) {
		buf[0] = buf[1] = 0;
		rc = res_nopt(&st, off, buf, sizeof(buf), 1232);
		emit("R6opt %d %s", rc, rc > 0 ? hex(buf, rc) : "-");
	}
	rc = res_nopt(&st, 0, buf, 4, 512);
	emit("R7opt-small %d", rc);
	memset(buf, 0, sizeof(buf));
	rc = res_nopt(&st, 0, buf, sizeof(buf), 0);
	emit("R8opt-zero %d %s", rc, rc > 0 ? hex(buf, rc) : "-");

	memset(msg, 0, sizeof(msg));
	msg[12] = 3; memcpy(msg + 13, "www", 3);
	msg[16] = 7; memcpy(msg + 17, "example", 7);
	msg[24] = 3; memcpy(msg + 25, "com", 3);
	msg[28] = 0;
	rc = dn_expand(msg, msg + sizeof(msg), msg + 12, (char *)buf, sizeof(buf));
	emit("R9expand %d %s", rc, rc > 0 ? tok((char *)buf) : "-");
	rc = dn_expand(msg, msg + sizeof(msg), msg + 12, (char *)buf, 5);
	emit("R10expand-small %d", rc);
	msg[12] = 0xc0; msg[13] = 12;
	rc = dn_expand(msg, msg + sizeof(msg), msg + 12, (char *)buf, sizeof(buf));
	emit("R11loop %d", rc);
	msg[12] = 5; msg[13] = 'a'; msg[14] = 0;
	rc = dn_expand(msg, msg + 15, msg + 12, (char *)buf, sizeof(buf));
	emit("R12trunc %d", rc);
	msg[12] = 0;
	rc = dn_expand(msg, msg + sizeof(msg), msg + 12, (char *)buf, sizeof(buf));
	emit("R13root %d %s", rc, rc > 0 ? tok((char *)buf) : "-");
	res_nclose(&st);
}

/*
 * Comparison.
 */

int
main(int argc, char **argv)
{
	const char *golden = NULL;
	size_t i;

	if (argc > 2 && strcmp(argv[1], "--only") == 0) {
		only = argv[2];
		argc -= 2;
		argv += 2;
	}
	if (argc > 2 && strcmp(argv[1], "--check") == 0) golden = argv[2];

	if (want('E')) fork_run("E", ether_one);
	if (want('T')) fork_run("T", inet6_one);
	if (want('X')) fork_run("X", herr_one);
	if (want('B')) fork_run("B", nsname_one);
	if (want('O')) fork_run("O", iter_one);
	if (want('F')) fork_run("F", fsent_one);
	if (want('V')) fork_run("V", rpc_one);
	if (want('M')) fork_run("M", gai_leftovers);
	if (want('I')) fork_run("I", ifaddrs_cross);
	if (want('A')) fork_run("A", gai_matrix);
	if (want('S')) fork_run("S", servproto_one);
	if (want('N')) fork_run("N", nameindex_one);
	if (want('H')) fork_run("H", hstr_one);
	if (want('P')) fork_run("P", netdb_r_one);
	if (want('U')) fork_run("U", ether_uuid_one);
	if (want('R')) fork_run("R", res_wire_one);

	if (golden == NULL) {
		for (i = 0; i < nlines; i++) printf("%s\n", lines[i]);
		return 0;
	}

	{
		FILE *f = fopen(golden, "r");
		char *line = NULL;
		size_t cap = 0, n = 0;
		int bad = 0;

		if (f == NULL) {
			fprintf(stderr, "C272: cannot open %s\n", golden);
			return 2;
		}
		while (getline(&line, &cap, f) >= 0) {
			size_t len = strlen(line);

			if (len && line[len - 1] == '\n') line[len - 1] = '\0';
			if (n >= nlines) {
				fprintf(stderr, "C272-CHECK FAIL extra golden line %zu\n", n + 1);
				bad++;
				break;
			}
			if (strcmp(line, lines[n]) != 0) {
				if (bad < 20)
					fprintf(stderr, "C272-CHECK FAIL line %zu\n  golden: %s\n  guest:  %s\n",
					    n + 1, line, lines[n]);
				bad++;
			}
			n++;
		}
		free(line);
		fclose(f);
		if (bad == 0 && n != nlines) {
			fprintf(stderr, "C272-CHECK FAIL line count golden=%zu guest=%zu\n",
			    n, nlines);
			bad = 1;
		}
		if (bad) return 1;
		printf("C272-CHECK PASS %zu\n", n);
	}
	return 0;
}
