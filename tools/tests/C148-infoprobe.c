/*
 * C148: libsystem_info breadth 7 parity probe.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Slice: pure helper functions of libsystem_info that depend on no data
 * file, no network and no machine state, so host and guest must agree byte
 * for byte:
 *   G  gai_strerror over every EAI_* code (plus 0 and unknown values)
 *   H  hstrerror over h_errno values; herror's stderr text (captured)
 *   E  ether_aton / ether_ntoa / ether_line edge matrix
 *   O  RFC 2292 IPv6 option API: space/init/append/alloc/next/find
 *   D  RFC 3542 IPv6 option API: init/append/set_val/finish/next/find/get_val
 *   R  RFC 2292 IPv6 routing header API
 *   S  RFC 3542 IPv6 routing header API
 *
 * Each line is "ID key=value ..."; --check compares them byte for byte with
 * the host golden.
 */
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/param.h>
#include <netinet/in.h>
#include <netinet/ip6.h>
#include <arpa/inet.h>
#include <net/ethernet.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <errno.h>
#include <netdb.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static char **lines;
static size_t nlines, alines;

static void
emit(const char *fmt, ...)
{
	va_list ap;
	char *s = NULL;

	va_start(ap, fmt);
	if (vasprintf(&s, fmt, ap) < 0) s = NULL;
	va_end(ap);
	if (s == NULL) {
		fprintf(stderr, "C148: out of memory\n");
		exit(2);
	}
	if (nlines == alines) {
		alines = alines ? alines * 2 : 128;
		lines = realloc(lines, alines * sizeof(*lines));
		if (lines == NULL) exit(2);
	}
	lines[nlines++] = s;
}

/* Printable, one-token rendering of arbitrary bytes.  Ring of buffers so
 * several calls can appear in one emit() argument list. */
static const char *
tok(const char *s)
{
	static char bufs[8][600];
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

/* Hex rendering of a byte range, fixed 600-byte ring slot each call. */
static const char *
hex(const unsigned char *p, int n)
{
	static char bufs[4][600];
	static int idx;
	char *buf = bufs[idx++ & 3];
	int i, o = 0;

	if (p == NULL) return "-";
	for (i = 0; i < n && o + 3 < (int)sizeof(bufs[0]); i++)
		o += snprintf(buf + o, sizeof(bufs[0]) - o, "%02x", p[i]);
	buf[o] = '\0';
	return buf;
}

static const char *
addr_label(const struct in6_addr *a,
    const struct in6_addr *a1, const struct in6_addr *a2,
    const struct in6_addr *a3)
{
	if (a == NULL) return "NULL";
	if (a1 && memcmp(a, a1, sizeof(*a)) == 0) return "a1";
	if (a2 && memcmp(a, a2, sizeof(*a)) == 0) return "a2";
	if (a3 && memcmp(a, a3, sizeof(*a)) == 0) return "a3";
	return "other";
}

/*
 * G: gai_strerror strings.
 */

static void
probe_gai(void)
{
	static const struct { const char *name; int val; } tab[] = {
#ifdef EAI_ADDRFAMILY
		{ "ADDRFAMILY", EAI_ADDRFAMILY },
#endif
#ifdef EAI_AGAIN
		{ "AGAIN", EAI_AGAIN },
#endif
#ifdef EAI_BADFLAGS
		{ "BADFLAGS", EAI_BADFLAGS },
#endif
#ifdef EAI_FAIL
		{ "FAIL", EAI_FAIL },
#endif
#ifdef EAI_FAMILY
		{ "FAMILY", EAI_FAMILY },
#endif
#ifdef EAI_MEMORY
		{ "MEMORY", EAI_MEMORY },
#endif
#ifdef EAI_NODATA
		{ "NODATA", EAI_NODATA },
#endif
#ifdef EAI_NONAME
		{ "NONAME", EAI_NONAME },
#endif
#ifdef EAI_SERVICE
		{ "SERVICE", EAI_SERVICE },
#endif
#ifdef EAI_SOCKTYPE
		{ "SOCKTYPE", EAI_SOCKTYPE },
#endif
#ifdef EAI_SYSTEM
		{ "SYSTEM", EAI_SYSTEM },
#endif
#ifdef EAI_BADHINTS
		{ "BADHINTS", EAI_BADHINTS },
#endif
#ifdef EAI_PROTOCOL
		{ "PROTOCOL", EAI_PROTOCOL },
#endif
#ifdef EAI_OVERFLOW
		{ "OVERFLOW", EAI_OVERFLOW },
#endif
	};
	size_t i;

	for (i = 0; i < sizeof(tab) / sizeof(tab[0]); i++)
		emit("G %s val=%d msg=%s", tab[i].name, tab[i].val,
		    gai_strerror(tab[i].val));
	emit("G zero msg=%s", gai_strerror(0));
	emit("G unknown msg=%s", gai_strerror(9999));
	emit("G negative msg=%s", gai_strerror(-9999));
}

/*
 * H: hstrerror and herror.
 */

static void
capture_herror(const char *ctx, int hv)
{
	int fds[2], saved;
	char buf[256];
	ssize_t n;
	size_t total = 0;

	if (pipe(fds) != 0) {
		emit("H pipe failed errno=%d", errno);
		return;
	}
	saved = dup(STDERR_FILENO);
	fflush(stderr);
	h_errno = hv;
	dup2(fds[1], STDERR_FILENO);
	close(fds[1]);
	herror(ctx);
	fflush(stderr);
	dup2(saved, STDERR_FILENO);
	close(saved);
	while (total + 1 < sizeof(buf) &&
	    (n = read(fds[0], buf + total, sizeof(buf) - 1 - total)) > 0)
		total += (size_t)n;
	close(fds[0]);
	buf[total] = '\0';
	emit("H herror ctx=%s h_errno=%d out=%s",
	    ctx == NULL ? "(null)" : (ctx[0] ? ctx : "(empty)"), hv, tok(buf));
}

static void
probe_hstrerror(void)
{
	static const int vals[] = { -2, -1, 0, 1, 2, 3, 4, 5, 6, 16, 255 };
	size_t i;

	for (i = 0; i < sizeof(vals) / sizeof(vals[0]); i++)
		emit("H hstrerror %d msg=%s", vals[i], hstrerror(vals[i]));

	capture_herror("prog", 1);
	capture_herror("", 2);
	capture_herror(NULL, 0);
	capture_herror("x", 3);
	capture_herror("x", 4);
	capture_herror("x", 5);
	capture_herror("x", 6);
}

/*
 * E: ethernet address helpers.
 */

static void
probe_ether(void)
{
	static const char *cases[] = {
		"0:1:2:3:4:5",
		"ff:ff:ff:ff:ff:ff",
		"8:0:20:1:17:c8",
		"08:00:2b:01:02:03",
		" 1:2:3:4:5:6",
		"1:2:3:4:5:6:7",
		"1:2:3:4:5",
		"",
		"zz:1:2:3:4:5",
		"1:2:3:4:5:1ff",
		"0x1:0x2:0x3:0x4:0x5:0x6",
		"1::2:3:4:5",
		"1:2:3:4:5:6x",
	};
	struct ether_addr ea;
	char host[64];
	size_t i;
	int r;

	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		struct ether_addr *p = ether_aton(cases[i]);
		emit("E aton %s => %s", tok(cases[i]),
		    p ? ether_ntoa(p) : "NULL");
	}

	{
		static const unsigned char pats[4][6] = {
			{ 0, 0, 0, 0, 0, 0 },
			{ 0xff, 0xff, 0xff, 0xff, 0xff, 0xff },
			{ 0, 1, 2, 0xab, 0xcd, 0xef },
			{ 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f },
		};
		int k;
		for (k = 0; k < 4; k++) {
			memcpy(ea.ether_addr_octet, pats[k], 6);
			emit("E ntoa pat%d => %s", k, ether_ntoa(&ea));
		}
	}

	{
		static const char *lines[] = {
			"8:0:20:1:17:c8 krypton",
			"1:2:3:4:5:6 host extra",
			"1:2:3:4:5:6",
			"bad line here",
			"",
			"1:2:3:4:5:6 ",
		};
		for (i = 0; i < sizeof(lines) / sizeof(lines[0]); i++) {
			memset(&ea, 0, sizeof(ea));
			memset(host, 0, sizeof(host));
			r = ether_line(lines[i], &ea, host);
			emit("E line %s r=%d addr=%s host=%s", tok(lines[i]), r,
			    hex(ea.ether_addr_octet, 6), tok(host));
		}
	}
}

/*
 * O: RFC 2292 IPv6 option API.
 */

static void
option2292_run(const char *tag, int otype)
{
	unsigned char buf[256];
	struct cmsghdr *cmsg = NULL;
	uint8_t *tp;
	int r, i;
	static const uint8_t pad1[1] = { IP6OPT_PAD1 };
	static const uint8_t padn[2] = { IP6OPT_PADN, 0 };
	static const uint8_t ra[4] = { IP6OPT_ROUTER_ALERT, 2, 0xaa, 0xbb };
	static const uint8_t jumbo[6] = { IP6OPT_JUMBO, 4, 0, 0, 1, 0 };

	memset(buf, 0, sizeof(buf));
	r = inet6_option_init(buf, &cmsg, otype);
	emit("O %s init type=%d r=%d nonnull=%d len=%u level=%d", tag, otype, r,
	    cmsg != NULL, cmsg ? (unsigned)cmsg->cmsg_len : 0,
	    cmsg ? cmsg->cmsg_level : -1);
	if (r != 0 || cmsg == NULL) return;
	emit("O %s cmsgtype=%d", tag, cmsg->cmsg_type);

	r = inet6_option_append(cmsg, pad1, 1, 0);
	emit("O %s append pad1 r=%d len=%u", tag, r, (unsigned)cmsg->cmsg_len);
	r = inet6_option_append(cmsg, padn, 1, 0);
	emit("O %s append padn r=%d len=%u", tag, r, (unsigned)cmsg->cmsg_len);
	r = inet6_option_append(cmsg, ra, 2, 0);
	emit("O %s append ra r=%d len=%u", tag, r, (unsigned)cmsg->cmsg_len);
	r = inet6_option_append(cmsg, jumbo, 4, 0);
	emit("O %s append jumbo r=%d len=%u", tag, r, (unsigned)cmsg->cmsg_len);
	r = inet6_option_append(cmsg, jumbo, 3, 0);
	emit("O %s append multx3 r=%d len=%u", tag, r, (unsigned)cmsg->cmsg_len);
	r = inet6_option_append(cmsg, jumbo, 4, 9);
	emit("O %s append plusy9 r=%d len=%u", tag, r, (unsigned)cmsg->cmsg_len);

	tp = inet6_option_alloc(cmsg, 4, 4, 2);
	emit("O %s alloc nonnull=%d len=%u", tag, tp != NULL,
	    (unsigned)cmsg->cmsg_len);
	if (tp != NULL) {
		tp[0] = 0x63;
		tp[1] = 2;
		tp[2] = 0x12;
		tp[3] = 0x34;
	}
	emit("O %s hdrlen=%u data=%s", tag,
	    (unsigned)((uint8_t *)CMSG_DATA(cmsg))[1],
	    hex((uint8_t *)CMSG_DATA(cmsg), 40));

	tp = NULL;
	for (i = 0; i < 16; i++) {
		r = inet6_option_next(cmsg, &tp);
		if (r != 0) {
			emit("O %s next %d r=%d null=%d", tag, i, r, tp == NULL);
			break;
		}
		emit("O %s next %d type=%u len=%u", tag, i, tp[0],
		    tp[0] == IP6OPT_PAD1 ? 0u : tp[1]);
	}

	tp = NULL;
	r = inet6_option_find(cmsg, &tp, IP6OPT_JUMBO);
	emit("O %s find jumbo r=%d type=%u", tag, r, tp ? tp[0] : 0);
	tp = NULL;
	r = inet6_option_find(cmsg, &tp, 0x63);
	emit("O %s find 0x63 r=%d type=%u", tag, r, tp ? tp[0] : 0);
	tp = NULL;
	r = inet6_option_find(cmsg, &tp, 0x99);
	emit("O %s find none r=%d null=%d", tag, r, tp == NULL);
}

static void
probe_option2292(void)
{
	unsigned char buf[64];
	struct cmsghdr *cmsg;
	int r;

	emit("O0 space n0=%d n1=%d n5=%d n8=%d n9=%d n16=%d n40=%d",
	    inet6_option_space(0), inet6_option_space(1), inet6_option_space(5),
	    inet6_option_space(8), inet6_option_space(9), inet6_option_space(16),
	    inet6_option_space(40));

	memset(buf, 0, sizeof(buf));
	cmsg = NULL;
	r = inet6_option_init(buf, &cmsg, IPV6_DSTOPTS);
	emit("O1 init dst r=%d cmsgtype=%d", r, cmsg ? cmsg->cmsg_type : -1);
	memset(buf, 0, sizeof(buf));
	cmsg = NULL;
	r = inet6_option_init(buf, &cmsg, IPV6_2292HOPOPTS);
	emit("O1 init hop2292 r=%d cmsgtype=%d", r,
	    cmsg ? cmsg->cmsg_type : -1);
	memset(buf, 0, sizeof(buf));
	cmsg = NULL;
	r = inet6_option_init(buf, &cmsg, 0);
	emit("O1 init type0 r=%d nonnull=%d", r, cmsg != NULL);

	option2292_run("hop", IPV6_HOPOPTS);

	memset(buf, 0, sizeof(buf));
	cmsg = NULL;
	r = inet6_option_init(buf, &cmsg, IPV6_2292HOPOPTS);
	if (r == 0 && cmsg != NULL) {
		cmsg->cmsg_type = 0;
		{
			uint8_t *tp = NULL;
			r = inet6_option_next(cmsg, &tp);
			emit("O7 badtype next r=%d", r);
			r = inet6_option_find(cmsg, &tp, IP6OPT_JUMBO);
			emit("O7 badtype find r=%d", r);
		}
	} else {
		emit("O7 badtype skipped init=%d", r);
	}
}

/*
 * D: RFC 3542 IPv6 option API.
 */

static void
probe_option3542(void)
{
	unsigned char buf[128];
	int off, fin, r, n, i;
	uint8_t type;
	socklen_t len;
	void *db;
	uint32_t v;
	static const uint8_t data3[3] = { 0xde, 0xad, 0xbe };

	memset(buf, 0, sizeof(buf));
	emit("D0 init len0=%d len7=%d", inet6_opt_init(buf, 0),
	    inet6_opt_init(buf, 7));
	r = inet6_opt_init(buf, 40);
	emit("D0 init len40 r=%d hdrlen=%u", r, (unsigned)buf[1]);

	off = 2;
	db = NULL;
	off = inet6_opt_append(buf, 40, off, IP6OPT_JUMBO, 4, 4, &db);
	emit("D1 append jumbo off=%d nonnull=%d", off, db != NULL);
	if (db != NULL) {
		v = 0x01000000;
		n = inet6_opt_set_val(db, 0, &v, 4);
		emit("D1 setval n=%d", n);
	}
	db = NULL;
	off = inet6_opt_append(buf, 40, off, 0x63, 3, 1, &db);
	emit("D2 append 0x63 off=%d nonnull=%d", off, db != NULL);
	if (db != NULL) inet6_opt_set_val(db, 0, (void *)data3, 3);

	emit("D3 append type1=%d len256=%d align3=%d align8len4=%d",
	    inet6_opt_append(buf, 40, off, 1, 2, 1, &db),
	    inet6_opt_append(buf, 40, off, 5, 256, 1, &db),
	    inet6_opt_append(buf, 40, off, 5, 2, 3, &db),
	    inet6_opt_append(buf, 40, off, 5, 4, 8, &db));

	fin = inet6_opt_finish(buf, 40, off);
	emit("D4 finish=%d data=%s", fin, hex(buf, 40));

	off = 0;
	i = 0;
	while (i < 16) {
		r = inet6_opt_next(buf, 40, off, &type, &len, &db);
		if (r == -1) {
			emit("D5 next %d end", i);
			break;
		}
		emit("D5 next %d off=%d type=%u len=%u", i, r, type,
		    (unsigned)len);
		off = r;
		i++;
	}

	off = inet6_opt_find(buf, 40, 0, IP6OPT_JUMBO, &len, &db);
	emit("D6 find jumbo off=%d len=%u nonnull=%d", off, (unsigned)len,
	    db != NULL);
	if (db != NULL) {
		v = 0;
		n = inet6_opt_get_val(db, 0, &v, 4);
		emit("D7 getval n=%d v=%08x", n, v);
	}
	off = inet6_opt_find(buf, 40, 0, 0x63, &len, &db);
	emit("D6 find 0x63 off=%d len=%u nonnull=%d data=%s", off,
	    (unsigned)len, db != NULL, db ? hex(db, (int)len) : "-");
	off = inet6_opt_find(buf, 40, 0, 0x99, &len, &db);
	emit("D6 find none off=%d null=%d", off, db == NULL);

	memset(buf, 0, sizeof(buf));
	r = inet6_opt_init(buf, 16);
	off = inet6_opt_append(buf, 16, 2, 0x63, 20, 1, &db);
	emit("D8 init16=%d append_toobig=%d", r, off);
}

/*
 * R: RFC 2292 IPv6 routing header API.
 */

static void
probe_rthdr2292(void)
{
	unsigned char buf[512];
	struct cmsghdr *ch;
	struct in6_addr a1, a2, a3, *gp;
	int r, i, ok;

	inet_pton(AF_INET6, "2001:db8::1", &a1);
	inet_pton(AF_INET6, "2001:db8::2", &a2);
	inet_pton(AF_INET6, "2001:db8::3", &a3);

	emit("R0 space seg0=%u seg1=%u seg2=%u seg5=%u seg23=%u seg24=%u",
	    (unsigned)inet6_rthdr_space(IPV6_RTHDR_TYPE_0, 0),
	    (unsigned)inet6_rthdr_space(IPV6_RTHDR_TYPE_0, 1),
	    (unsigned)inet6_rthdr_space(IPV6_RTHDR_TYPE_0, 2),
	    (unsigned)inet6_rthdr_space(IPV6_RTHDR_TYPE_0, 5),
	    (unsigned)inet6_rthdr_space(IPV6_RTHDR_TYPE_0, 23),
	    (unsigned)inet6_rthdr_space(IPV6_RTHDR_TYPE_0, 24));
	emit("R0 space type99=%u",
	    (unsigned)inet6_rthdr_space(99, 2));

	memset(buf, 0, sizeof(buf));
	ch = inet6_rthdr_init(buf, IPV6_RTHDR_TYPE_0);
	emit("R1 init nonnull=%d len=%u level=%d type=%d", ch != NULL,
	    ch ? (unsigned)ch->cmsg_len : 0,
	    ch ? ch->cmsg_level : -1, ch ? ch->cmsg_type : -1);
	emit("R1 hdr nxt=%u len=%u type=%u segleft=%u",
	    ((uint8_t *)CMSG_DATA(ch))[0], ((uint8_t *)CMSG_DATA(ch))[1],
	    ((uint8_t *)CMSG_DATA(ch))[2], ((uint8_t *)CMSG_DATA(ch))[3]);

	r = inet6_rthdr_add(ch, &a1, IPV6_RTHDR_LOOSE);
	emit("R2 add a1 r=%d len=%u segments=%d", r, (unsigned)ch->cmsg_len,
	    inet6_rthdr_segments(ch));
	r = inet6_rthdr_add(ch, &a2, IPV6_RTHDR_LOOSE);
	emit("R2 add a2 r=%d len=%u segments=%d", r, (unsigned)ch->cmsg_len,
	    inet6_rthdr_segments(ch));
	r = inet6_rthdr_add(ch, &a3, IPV6_RTHDR_LOOSE);
	emit("R2 add a3 r=%d len=%u segments=%d", r, (unsigned)ch->cmsg_len,
	    inet6_rthdr_segments(ch));
	r = inet6_rthdr_add(ch, &a1, IPV6_RTHDR_STRICT);
	emit("R3 add strict r=%d len=%u", r, (unsigned)ch->cmsg_len);
	r = inet6_rthdr_add(ch, &a1, 7);
	emit("R3 add flags7 r=%d", r);

	for (i = -1; i <= 3; i++) {
		gp = inet6_rthdr_getaddr(ch, i);
		emit("R4 getaddr %d %s", i, addr_label(gp, &a1, &a2, &a3));
	}
	for (i = -1; i <= 3; i++)
		emit("R5 getflags %d = %d", i, inet6_rthdr_getflags(ch, i));

	r = inet6_rthdr_lasthop(ch, IPV6_RTHDR_LOOSE);
	emit("R6 lasthop loose r=%d", r);
	emit("R6 getflags seg0=%d seg2=%d",
	    inet6_rthdr_getflags(ch, 0), inet6_rthdr_getflags(ch, 2));
	r = inet6_rthdr_lasthop(ch, IPV6_RTHDR_STRICT);
	emit("R6 lasthop strict r=%d", r);

	ok = 0;
	for (i = 0; i < 30; i++)
		if (inet6_rthdr_add(ch, &a1, IPV6_RTHDR_LOOSE) == 0) ok++;
	emit("R7 add_more ok=%d segleft=%u segments=%d getaddr24=%s", ok,
	    ((uint8_t *)CMSG_DATA(ch))[3], inet6_rthdr_segments(ch),
	    addr_label(inet6_rthdr_getaddr(ch, 24), &a1, &a2, &a3));

	memset(buf, 0, sizeof(buf));
	ch = inet6_rthdr_init(buf, 99);
	emit("R8 init type99 nonnull=%d", ch != NULL);
}

/*
 * S: RFC 3542 IPv6 routing header API.
 */

static void
probe_rth3542(void)
{
	unsigned char buf[256], out[256];
	struct in6_addr a1, a2, a3;
	void *bp;
	int r, i;

	inet_pton(AF_INET6, "fe80::1", &a1);
	inet_pton(AF_INET6, "fe80::2", &a2);
	inet_pton(AF_INET6, "fe80::3", &a3);

	emit("S0 space seg-1=%u seg0=%u seg1=%u seg2=%u seg5=%u seg127=%u "
	    "seg128=%u type99=%u",
	    (unsigned)inet6_rth_space(IPV6_RTHDR_TYPE_0, -1),
	    (unsigned)inet6_rth_space(IPV6_RTHDR_TYPE_0, 0),
	    (unsigned)inet6_rth_space(IPV6_RTHDR_TYPE_0, 1),
	    (unsigned)inet6_rth_space(IPV6_RTHDR_TYPE_0, 2),
	    (unsigned)inet6_rth_space(IPV6_RTHDR_TYPE_0, 5),
	    (unsigned)inet6_rth_space(IPV6_RTHDR_TYPE_0, 127),
	    (unsigned)inet6_rth_space(IPV6_RTHDR_TYPE_0, 128),
	    (unsigned)inet6_rth_space(99, 2));

	memset(buf, 0, sizeof(buf));
	bp = inet6_rth_init(buf, inet6_rth_space(IPV6_RTHDR_TYPE_0, 3),
	    IPV6_RTHDR_TYPE_0, 3);
	emit("S1 init nonnull=%d nxt=%u len=%u type=%u segleft=%u",
	    bp != NULL, buf[0], buf[1], buf[2], buf[3]);
	emit("S1 init short=%d segneg=%d type99=%d",
	    inet6_rth_init(buf, 1, IPV6_RTHDR_TYPE_0, 3) != NULL,
	    inet6_rth_init(buf, 8, IPV6_RTHDR_TYPE_0, -1) != NULL,
	    inet6_rth_init(buf, sizeof(buf), 99, 2) != NULL);
	bp = inet6_rth_init(buf, inet6_rth_space(IPV6_RTHDR_TYPE_0, 3),
	    IPV6_RTHDR_TYPE_0, 3);

	r = inet6_rth_add(bp, &a1);
	emit("S2 add a1 r=%d segleft=%u", r, buf[3]);
	r = inet6_rth_add(bp, &a2);
	r = inet6_rth_add(bp, &a3);
	emit("S2 add a2a3 r=%d segleft=%u segments=%d", r, buf[3],
	    inet6_rth_segments(bp));
	r = inet6_rth_add(bp, &a1);
	emit("S3 add overflow r=%d segleft=%u", r, buf[3]);
	for (i = -1; i <= 4; i++)
		emit("S4 getaddr %d %s", i,
		    addr_label(inet6_rth_getaddr(bp, i), &a1, &a2, &a3));

	memset(out, 0, sizeof(out));
	r = inet6_rth_reverse(buf, out);
	emit("S5 reverse r=%d segleft=%u", r, out[3]);
	for (i = 0; i < 3; i++)
		emit("S5 rev addr %d %s", i,
		    addr_label(inet6_rth_getaddr(out, i), &a1, &a2, &a3));
	r = inet6_rth_reverse(buf, buf);
	emit("S6 inplace r=%d segleft=%u first=%s", r, buf[3],
	    addr_label(inet6_rth_getaddr(buf, 0), &a1, &a2, &a3));

	emit("S7 segments empty=%d", inet6_rth_segments(out));
}

int
main(int argc, char **argv)
{
	const char *golden = NULL;
	size_t i;

	if (argc > 2 && strcmp(argv[1], "--check") == 0) golden = argv[2];

	probe_gai();
	probe_hstrerror();
	probe_ether();
	probe_option2292();
	probe_option3542();
	probe_rthdr2292();
	probe_rth3542();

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
			fprintf(stderr, "C148: cannot open %s\n", golden);
			return 2;
		}
		while (getline(&line, &cap, f) >= 0) {
			size_t len = strlen(line);
			if (len && line[len - 1] == '\n') line[len - 1] = '\0';
			if (n >= nlines) { bad = 1; break; }
			if (strcmp(line, lines[n]) != 0) {
				fprintf(stderr, "C148-CHECK FAIL line %zu\n  golden: %s\n  guest:  %s\n",
				    n + 1, line, lines[n]);
				bad = 1;
				break;
			}
			n++;
		}
		free(line);
		fclose(f);
		if (!bad && n != nlines) {
			fprintf(stderr, "C148-CHECK FAIL line count golden=%zu guest=%zu\n", n, nlines);
			bad = 1;
		}
		if (bad) return 1;
		printf("C148-CHECK PASS %zu\n", n);
	}
	return 0;
}
