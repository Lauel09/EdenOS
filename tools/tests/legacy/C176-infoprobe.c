/*
 * C176: libsystem_info XDR codec parity probe.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Slice: the XDR codec (rpc.subproj/xdr*.c), whose behavior has never been
 * probed (C126 only checked dlsym presence).  All of it is deterministic,
 * network-free and daemon-free:
 *   M  memory-stream scalars: encoded bytes, decoded values, stream position
 *   F  float/double bit patterns (0, -0, inf, NaN payloads, denormal)
 *   S  string/wrapstring/opaque/bytes/netobj: maxsize, truncation, NULL
 *   A  array/vector/reference/pointer/union arms and rejects
 *   Z  xdr_sizeof against the real encoded length
 *   R  record streams (xdrrec_create): framing bytes, skiprecord, eof
 *   T  stdio streams (xdrstdio_create): bytes on the FILE, decode back
 *   P  rpc_msg and pmap helpers: xdr_callmsg, xdr_replymsg, xdr_pmap,
 *      xdr_pmaplist (the last reply arm runs in a child: it can corrupt)
 *
 * Each line is "ID key=value ..."; --check compares them byte for byte with
 * the host golden.
 */
#include <sys/types.h>
#include <netinet/in.h>
#include <arpa/nameser.h>
#include <arpa/nameser_compat.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <resolv.h>
#include <rpc/rpc.h>
#include <rpc/pmap_prot.h>

extern bool_t xdr_int64_t(XDR *, int64_t *);
extern bool_t xdr_u_int64_t(XDR *, uint64_t *);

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
		fprintf(stderr, "C176: out of memory\n");
		exit(2);
	}
	if (nlines == alines) {
		alines = alines ? alines * 2 : 128;
		lines = realloc(lines, alines * sizeof(*lines));
		if (lines == NULL) exit(2);
	}
	lines[nlines++] = s;
}

static void
emit_forked(const char *id, void (*fn)(void))
{
	int fds[2];
	pid_t pid;
	char buf[512];
	ssize_t n;
	int status;

	if (pipe(fds) != 0) {
		emit("%s pipe-fail", id);
		return;
	}
	fflush(stdout);
	pid = fork();
	if (pid == 0) {
		close(fds[0]);
		dup2(fds[1], STDOUT_FILENO);
		close(fds[1]);
		fn();
		fflush(stdout);
		_exit(0);
	}
	close(fds[1]);
	n = read(fds[0], buf, sizeof(buf) - 1);
	close(fds[0]);
	if (n < 0) n = 0;
	buf[n] = '\0';
	while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) buf[--n] = '\0';
	waitpid(pid, &status, 0);
	if (WIFSIGNALED(status)) emit("%s crash sig=%d", id, WTERMSIG(status));
	else emit("%s %s", id, buf);
}

static void
hexemit(const char *id, const void *p, size_t n)
{
	const unsigned char *b = p;
	char out[2 * 400 + 1];
	size_t i;

	if (n > 400) n = 400;
	for (i = 0; i < n; i++) sprintf(out + 2 * i, "%02x", b[i]);
	out[2 * n] = '\0';
	emit("%s len=%zu hex=%s", id, n, out);
}

static unsigned char mbuf[1024];

static void
enc_init(XDR *x)
{
	memset(mbuf, 0xAA, sizeof(mbuf));
	xdrmem_create(x, (char *)mbuf, sizeof(mbuf), XDR_ENCODE);
}

static void
dec_init(XDR *x, u_int n)
{
	xdrmem_create(x, (char *)mbuf, n, XDR_DECODE);
}

static uint32_t
bits32(const void *p)
{
	uint32_t v;
	memcpy(&v, p, sizeof(v));
	return v;
}

static uint64_t
bits64(const void *p)
{
	uint64_t v;
	memcpy(&v, p, sizeof(v));
	return v;
}

static void
probe_mem_scalars(void)
{
	XDR x;
	int i = -123456;
	u_int ui = 0xdeadbeefU;
	int l = -123456789;
	unsigned int ul = 0xabcdef01U;
	short s = -3;
	u_short us = 65000;
	char c = 'A';
	u_char uc = 250;
	bool_t bo = 2;
	enum_t en = -2;
	int64_t i64 = -1234567890123LL;
	uint64_t u64 = 0xfedcba9876543210ULL;
	bool_t ok;
	u_int pos;

	enc_init(&x);
	ok = xdr_int(&x, &i) && xdr_u_int(&x, &ui) && xdr_long(&x, &l) &&
	    xdr_u_long(&x, &ul) && xdr_short(&x, &s) && xdr_u_short(&x, &us) &&
	    xdr_char(&x, &c) && xdr_u_char(&x, &uc) && xdr_bool(&x, &bo) &&
	    xdr_enum(&x, &en) && xdr_int64_t(&x, &i64) && xdr_u_int64_t(&x, &u64);
	pos = xdr_getpos(&x);
	emit("M1 enc ok=%d pos=%u", ok, pos);
	hexemit("M1", mbuf, pos);

	i = 0; ui = 0; l = 0; ul = 0; s = 0; us = 0; c = 0; uc = 0;
	bo = 7; en = 0; i64 = 0; u64 = 0;
	dec_init(&x, pos);
	ok = xdr_int(&x, &i) && xdr_u_int(&x, &ui) && xdr_long(&x, &l) &&
	    xdr_u_long(&x, &ul) && xdr_short(&x, &s) && xdr_u_short(&x, &us) &&
	    xdr_char(&x, &c) && xdr_u_char(&x, &uc) && xdr_bool(&x, &bo) &&
	    xdr_enum(&x, &en) && xdr_int64_t(&x, &i64) && xdr_u_int64_t(&x, &u64);
	emit("M2 dec ok=%d i=%d ui=%u l=%d ul=%u s=%d us=%u c=%d uc=%u bo=%d en=%d i64=%lld u64=%llu pos=%u",
	    ok, i, ui, l, ul, s, us, c, uc, bo, en, (long long)i64,
	    (unsigned long long)u64, xdr_getpos(&x));

	{
		int big = (int)0x80000000U;
		enc_init(&x);
		ok = xdr_long(&x, &big);
		pos = xdr_getpos(&x);
		emit("M3 long-min ok=%d pos=%u", ok, pos);
		hexemit("M3", mbuf, pos);
	}
	{
		unsigned int big = 0xffffffffU;
		enc_init(&x);
		ok = xdr_u_long(&x, &big);
		pos = xdr_getpos(&x);
		emit("M4 ulong-max ok=%d pos=%u", ok, pos);
		hexemit("M4", mbuf, pos);
	}
	{
		int raw = 0x00012345;
		short out = 7;
		enc_init(&x);
		xdr_int(&x, &raw);
		pos = xdr_getpos(&x);
		dec_init(&x, pos);
		ok = xdr_short(&x, &out);
		emit("M5 short-trunc ok=%d v=%d", ok, out);
	}
	{
		int raw = 0x41424344;
		char out = 0;
		enc_init(&x);
		xdr_int(&x, &raw);
		pos = xdr_getpos(&x);
		dec_init(&x, pos);
		ok = xdr_char(&x, &out);
		emit("M6 char-trunc ok=%d v=%d", ok, out);
	}
}

static void
probe_floats(void)
{
	static const uint32_t fv[] = {
		0x00000000U, 0x80000000U, 0x3f800000U, 0xbf800000U,
		0x7f800000U, 0xff800000U, 0x7fc00000U, 0x7f800001U,
		0x00000001U, 0x7f7fffffU,
	};
	static const uint64_t dv[] = {
		0x0000000000000000ULL, 0x8000000000000000ULL,
		0x3ff0000000000000ULL, 0xbff0000000000000ULL,
		0x7ff0000000000000ULL, 0xfff0000000000000ULL,
		0x7ff8000000000000ULL, 0x7ff0000000000001ULL,
		0x0000000000000001ULL, 0x7fefffffffffffffULL,
	};
	XDR x;
	u_int pos;
	size_t k;

	for (k = 0; k < sizeof(fv) / sizeof(fv[0]); k++) {
		float f, g = 0;
		bool_t ok;

		memcpy(&f, &fv[k], sizeof(f));
		enc_init(&x);
		ok = xdr_float(&x, &f);
		pos = xdr_getpos(&x);
		emit("F%zu enc ok=%d pos=%u in=%08x", k + 1, ok, pos,
		    (unsigned)bits32(&f));
		hexemit("F", mbuf, pos);
		if (ok) {
			dec_init(&x, pos);
			ok = xdr_float(&x, &g);
			emit("F%zu dec ok=%d out=%08x", k + 1, ok,
			    (unsigned)bits32(&g));
		}
	}
	for (k = 0; k < sizeof(dv) / sizeof(dv[0]); k++) {
		double d, e = 0;
		bool_t ok;

		memcpy(&d, &dv[k], sizeof(d));
		enc_init(&x);
		ok = xdr_double(&x, &d);
		pos = xdr_getpos(&x);
		emit("D%zu enc ok=%d pos=%u in=%016llx", k + 1, ok, pos,
		    (unsigned long long)bits64(&d));
		hexemit("D", mbuf, pos);
		if (ok) {
			dec_init(&x, pos);
			ok = xdr_double(&x, &e);
			emit("D%zu dec ok=%d out=%016llx", k + 1, ok,
			    (unsigned long long)bits64(&e));
		}
	}
}

static void
probe_strings(void)
{
	XDR x;
	char *sp, *out;
	u_int pos;
	bool_t ok;

	sp = "";
	enc_init(&x);
	ok = xdr_string(&x, &sp, 100);
	pos = xdr_getpos(&x);
	emit("S2 empty-enc ok=%d pos=%u", ok, pos);
	hexemit("S2", mbuf, pos);

	sp = "abc";
	enc_init(&x);
	ok = xdr_string(&x, &sp, 100);
	pos = xdr_getpos(&x);
	emit("S3 abc-enc ok=%d pos=%u", ok, pos);
	hexemit("S3", mbuf, pos);

	sp = "abcdef";
	enc_init(&x);
	ok = xdr_string(&x, &sp, 5);
	emit("S4 maxsize-enc ok=%d pos=%u", ok, xdr_getpos(&x));

	sp = "abcde";
	enc_init(&x);
	ok = xdr_string(&x, &sp, 100);
	pos = xdr_getpos(&x);
	out = NULL;
	dec_init(&x, pos);
	ok = xdr_string(&x, &out, 100);
	emit("S5 dec ok=%d s=%s pos=%u", ok, ok ? out : "-", xdr_getpos(&x));
	free(out);

	enc_init(&x);
	sp = "abcde";
	xdr_string(&x, &sp, 100);
	pos = xdr_getpos(&x);
	out = NULL;
	dec_init(&x, pos - 1);
	ok = xdr_string(&x, &out, 100);
	emit("S6 truncated ok=%d alloc=%d", ok, out != NULL);
	if (ok) free(out);

	out = NULL;
	dec_init(&x, pos);
	ok = xdr_string(&x, &out, 4);
	emit("S7 maxsize-dec ok=%d alloc=%d", ok, out != NULL);
	if (ok) free(out);

	sp = "xy";
	enc_init(&x);
	ok = xdr_wrapstring(&x, &sp);
	pos = xdr_getpos(&x);
	emit("S8 wrap-enc ok=%d pos=%u", ok, pos);
	out = NULL;
	dec_init(&x, pos);
	ok = xdr_wrapstring(&x, &out);
	emit("S9 wrap-dec ok=%d s=%s", ok, ok ? out : "-");
	free(out);

	{
		char ob[7] = { 0, 1, 2, 3, 4, 5, 6 };
		static const u_int cnts[] = { 0, 1, 3, 4, 7 };
		size_t k;

		for (k = 0; k < sizeof(cnts) / sizeof(cnts[0]); k++) {
			enc_init(&x);
			ok = xdr_opaque(&x, ob, cnts[k]);
			pos = xdr_getpos(&x);
			emit("S10 opaque%u ok=%d pos=%u", cnts[k], ok, pos);
			hexemit("S10", mbuf, pos);
		}
	}
	{
		char data[8] = { 0xde, 0xad, 0xbe, 0xef, 1, 2, 3, 4 };
		char *bp = data;
		u_int blen = 3;

		bp = data;
		blen = 3;
		enc_init(&x);
		ok = xdr_bytes(&x, &bp, &blen, 8);
		pos = xdr_getpos(&x);
		emit("S11 bytes-enc ok=%d n=%u pos=%u", ok, blen, pos);
		hexemit("S11", mbuf, pos);

		bp = NULL;
		blen = 0;
		dec_init(&x, pos);
		ok = xdr_bytes(&x, &bp, &blen, 8);
		emit("S14 bytes-dec ok=%d n=%u first=%02x", ok, blen,
		    ok && blen > 0 ? (unsigned char)bp[0] : 0);
		if (ok) free(bp);

		bp = NULL;
		blen = 0;
		dec_init(&x, pos);
		ok = xdr_bytes(&x, &bp, &blen, 2);
		emit("S15 bytes-dec-maxsize ok=%d alloc=%d", ok, bp != NULL);
		if (ok) free(bp);

		bp = data;
		blen = 4;
		enc_init(&x);
		ok = xdr_bytes(&x, &bp, &blen, 3);
		emit("S12 bytes-maxsize ok=%d pos=%u", ok, xdr_getpos(&x));
	}
	{
		struct netobj no;

		no.n_len = 5;
		no.n_bytes = "hello";
		enc_init(&x);
		ok = xdr_netobj(&x, &no);
		pos = xdr_getpos(&x);
		emit("S16 netobj-enc ok=%d pos=%u", ok, pos);
		hexemit("S16", mbuf, pos);

		no.n_len = 0;
		no.n_bytes = NULL;
		dec_init(&x, pos);
		ok = xdr_netobj(&x, &no);
		emit("S17 netobj-dec ok=%d n=%u b0=%02x b1=%02x", ok, no.n_len,
		    ok && no.n_len > 0 ? (unsigned char)no.n_bytes[0] : 0,
		    ok && no.n_len > 1 ? (unsigned char)no.n_bytes[1] : 0);
		if (ok) free(no.n_bytes);
	}
}

static void
probe_aggregates(void)
{
	XDR x;
	bool_t ok;
	u_int pos;

	{
		int ai[5] = { 1, -2, 3, -4, 5 };
		int *ap = ai;
		u_int ac = 5;

		enc_init(&x);
		ok = xdr_array(&x, (char **)&ap, &ac, 10, sizeof(int),
		    (xdrproc_t)xdr_int);
		pos = xdr_getpos(&x);
		emit("A1 array-enc ok=%d n=%u pos=%u", ok, ac, pos);
		hexemit("A1", mbuf, pos);

		ap = NULL;
		ac = 0;
		dec_init(&x, pos);
		ok = xdr_array(&x, (char **)&ap, &ac, 10, sizeof(int),
		    (xdrproc_t)xdr_int);
		emit("A2 array-dec ok=%d n=%u v0=%d v4=%d", ok, ac,
		    ok && ac > 0 ? ap[0] : 0, ok && ac > 4 ? ap[4] : 0);
		free(ap);

		ap = ai;
		ac = 11;
		enc_init(&x);
		ok = xdr_array(&x, (char **)&ap, &ac, 10, sizeof(int),
		    (xdrproc_t)xdr_int);
		emit("A3 array-maxsize ok=%d pos=%u", ok, xdr_getpos(&x));
	}
	{
		u_short vs[3] = { 1, 0x0203, 0xffff };
		u_short vd[3] = { 0, 0, 0 };

		enc_init(&x);
		ok = xdr_vector(&x, (char *)vs, 3, sizeof(u_short),
		    (xdrproc_t)xdr_u_short);
		pos = xdr_getpos(&x);
		emit("A4 vector-enc ok=%d pos=%u", ok, pos);
		hexemit("A4", mbuf, pos);

		dec_init(&x, pos);
		ok = xdr_vector(&x, (char *)vd, 3, sizeof(u_short),
		    (xdrproc_t)xdr_u_short);
		emit("A5 vector-dec ok=%d v=%u,%u,%u", ok, vd[0], vd[1], vd[2]);
	}
	{
		int *rp = NULL;
		int rv = 77;

		enc_init(&x);
		xdr_int(&x, &rv);
		pos = xdr_getpos(&x);
		rp = NULL;
		dec_init(&x, pos);
		ok = xdr_reference(&x, (char **)&rp, sizeof(int),
		    (xdrproc_t)xdr_int);
		emit("A7 ref-dec ok=%d v=%d", ok, rp ? *rp : 0);
		free(rp);
	}
	{
		int *pp = NULL;
		int pv = 88;
		int *pp2 = &pv;

		enc_init(&x);
		ok = xdr_pointer(&x, (char **)&pp, sizeof(int),
		    (xdrproc_t)xdr_int);
		pos = xdr_getpos(&x);
		emit("A8 ptr-null-enc ok=%d pos=%u", ok, pos);
		hexemit("A8", mbuf, pos);

		enc_init(&x);
		ok = xdr_pointer(&x, (char **)&pp2, sizeof(int),
		    (xdrproc_t)xdr_int);
		pos = xdr_getpos(&x);
		emit("A9 ptr-enc ok=%d pos=%u", ok, pos);
		hexemit("A9", mbuf, pos);
		pp = NULL;
		dec_init(&x, pos);
		ok = xdr_pointer(&x, (char **)&pp, sizeof(int),
		    (xdrproc_t)xdr_int);
		emit("A10 ptr-dec ok=%d v=%d", ok, pp ? *pp : 0);
		free(pp);
	}
	{
		struct xdr_discrim arms[3] = {
			{ 1, (xdrproc_t)xdr_int },
			{ 2, (xdrproc_t)xdr_wrapstring },
			{ __dontcare__, NULL },
		};
		enum_t dsc;
		int iv;
		char *sv;

		dsc = 1;
		iv = 42;
		enc_init(&x);
		ok = xdr_union(&x, &dsc, (char *)&iv, arms, NULL);
		pos = xdr_getpos(&x);
		emit("A11 union-int-enc ok=%d pos=%u", ok, pos);
		hexemit("A11", mbuf, pos);

		dsc = 2;
		sv = "union";
		enc_init(&x);
		ok = xdr_union(&x, &dsc, (char *)&sv, arms, NULL);
		pos = xdr_getpos(&x);
		emit("A12 union-str-enc ok=%d pos=%u", ok, pos);
		hexemit("A12", mbuf, pos);

		dsc = 9;
		iv = 1;
		enc_init(&x);
		ok = xdr_union(&x, &dsc, (char *)&iv, arms, NULL);
		emit("A13 union-default ok=%d", ok);

		dsc = 0;
		sv = NULL;
		dec_init(&x, pos);
		ok = xdr_union(&x, &dsc, (char *)&sv, arms, NULL);
		emit("A14 union-dec ok=%d dsc=%d s=%s", ok, dsc,
		    ok && sv ? sv : "-");
		free(sv);
	}
}

static void
probe_stdio(void)
{
	FILE *f = tmpfile();
	XDR x;
	int v = 99;
	char *s = "stdio", *out = NULL;
	bool_t ok;
	unsigned char cap[128];
	size_t n;

	if (f == NULL) {
		emit("T0 tmpfile failed errno=%d", errno);
		return;
	}
	xdrstdio_create(&x, f, XDR_ENCODE);
	ok = xdr_int(&x, &v) && xdr_string(&x, &s, 100);
	fflush(f);
	emit("T1 enc ok=%d ftell=%ld", ok, ftell(f));
	rewind(f);
	n = fread(cap, 1, sizeof(cap), f);
	hexemit("T2", cap, n);
	rewind(f);
	{
		XDR y;
		int v2 = 0;

		xdrstdio_create(&y, f, XDR_DECODE);
		ok = xdr_int(&y, &v2) && xdr_string(&y, &out, 100);
		emit("T3 dec ok=%d v=%d s=%s", ok, v2, out ? out : "-");
		free(out);
	}
	fclose(f);
}

static void
probe_rpc(void)
{
	XDR x;
	bool_t ok;
	u_int pos;

	{
		struct rpc_msg msg;

		memset(&msg, 0, sizeof(msg));
		msg.rm_xid = 0x12345678;
		msg.rm_direction = CALL;
		msg.rm_call.cb_rpcvers = 2;
		msg.rm_call.cb_prog = 100000;
		msg.rm_call.cb_vers = 3;
		msg.rm_call.cb_proc = 7;
		msg.rm_call.cb_cred.oa_flavor = AUTH_UNIX;
		msg.rm_call.cb_cred.oa_base = "cred";
		msg.rm_call.cb_cred.oa_length = 4;
		msg.rm_call.cb_verf.oa_flavor = AUTH_NONE;
		msg.rm_call.cb_verf.oa_base = NULL;
		msg.rm_call.cb_verf.oa_length = 0;

		enc_init(&x);
		ok = xdr_callmsg(&x, &msg);
		pos = xdr_getpos(&x);
		emit("P1 callmsg-enc ok=%d pos=%u", ok, pos);
		hexemit("P1", mbuf, pos);

		memset(&msg, 0, sizeof(msg));
		dec_init(&x, pos);
		ok = xdr_callmsg(&x, &msg);
		emit("P2 callmsg-dec ok=%d xid=%08x dir=%d vers=%u prog=%u ver=%u proc=%u cfl=%d clen=%u vfl=%d",
		    ok, msg.rm_xid, msg.rm_direction, msg.rm_call.cb_rpcvers,
		    msg.rm_call.cb_prog, msg.rm_call.cb_vers, msg.rm_call.cb_proc,
		    msg.rm_call.cb_cred.oa_flavor, msg.rm_call.cb_cred.oa_length,
		    msg.rm_call.cb_verf.oa_flavor);
	}
	{
		struct rpc_msg r;
		int res = 0x5a5a;
		int res2 = 0;

		memset(&r, 0, sizeof(r));
		r.rm_xid = 0x0badf00d;
		r.rm_direction = REPLY;
		r.rm_reply.rp_stat = MSG_ACCEPTED;
		r.acpted_rply.ar_verf.oa_flavor = AUTH_NONE;
		r.acpted_rply.ar_stat = SUCCESS;
		r.acpted_rply.ar_results.where = (caddr_t)&res;
		r.acpted_rply.ar_results.proc = (xdrproc_t)xdr_int;

		enc_init(&x);
		ok = xdr_replymsg(&x, &r);
		pos = xdr_getpos(&x);
		emit("P3 replymsg-enc ok=%d pos=%u", ok, pos);
		hexemit("P3", mbuf, pos);

		memset(&r, 0, sizeof(r));
		r.acpted_rply.ar_results.where = (caddr_t)&res2;
		r.acpted_rply.ar_results.proc = (xdrproc_t)xdr_int;
		dec_init(&x, pos);
		ok = xdr_replymsg(&x, &r);
		emit("P4 replymsg-dec ok=%d xid=%08x dir=%d stat=%d arstat=%d res=%d",
		    ok, r.rm_xid, r.rm_direction, r.rm_reply.rp_stat,
		    r.acpted_rply.ar_stat, res2);
	}
	{
		struct pmap pm;
		struct pmap po;

		memset(&pm, 0, sizeof(pm));
		pm.pm_prog = 100000;
		pm.pm_vers = 3;
		pm.pm_prot = IPPROTO_TCP;
		pm.pm_port = 111;

		enc_init(&x);
		ok = xdr_pmap(&x, &pm);
		pos = xdr_getpos(&x);
		emit("P5 pmap-enc ok=%d pos=%u", ok, pos);
		hexemit("P5", mbuf, pos);

		memset(&po, 0, sizeof(po));
		dec_init(&x, pos);
		ok = xdr_pmap(&x, &po);
		emit("P6 pmap-dec ok=%d prog=%u vers=%u prot=%u port=%u",
		    ok, po.pm_prog, po.pm_vers, po.pm_prot, po.pm_port);
	}
}

static void
child_mismatch(void)
{
	XDR x;
	struct rpc_msg r;
	bool_t ok;
	u_int pos;

	memset(&r, 0, sizeof(r));
	r.rm_xid = 1;
	r.rm_direction = REPLY;
	r.rm_reply.rp_stat = MSG_ACCEPTED;
	r.acpted_rply.ar_verf.oa_flavor = AUTH_NONE;
	r.acpted_rply.ar_stat = PROG_MISMATCH;
	r.acpted_rply.ar_vers.low = 2;
	r.acpted_rply.ar_vers.high = 4;

	enc_init(&x);
	ok = xdr_replymsg(&x, &r);
	pos = xdr_getpos(&x);
	printf("enc ok=%d pos=%u hex=", ok, pos);
	{
		u_int i;
		for (i = 0; i < pos && i < 64; i++) printf("%02x", mbuf[i]);
	}
}

/*
 * ---- C176: DNS name codec (N/O/X/C/E) and resolver config (R) ----
 */

static size_t name_seq;

static void
name_case(const char *nm)
{
	u_char comp[NS_MAXCDNAME + 80];
	u_char wire[NS_MAXCDNAME];
	u_char low[NS_MAXCDNAME];
	char txt[NS_MAXDNAME];
	size_t id = name_seq++;
	int c, e, s, p, t, l, u, wl;

	errno = 0;
	memset(comp, 0xAA, sizeof comp);
	c = dn_comp(nm, comp, sizeof comp, NULL, NULL);
	emit("N%02zu comp ret=%d errno=%d", id, c, errno);
	if (c > 0) hexemit("N%02zu comp", comp, (size_t)c);

	errno = 0;
	memset(txt, 0, sizeof txt);
	e = (c > 0) ? dn_expand(comp, comp + c, comp, txt, sizeof txt) : -2;
	emit("N%02zu expand ret=%d errno=%d txt=%s", id, e, errno,
	    e > 0 ? txt : "-");

	errno = 0;
	s = (c > 0) ? dn_skipname(comp, comp + c) : -2;
	emit("N%02zu skip ret=%d errno=%d", id, s, errno);

	errno = 0;
	memset(wire, 0, sizeof wire);
	p = ns_name_pton(nm, wire, sizeof wire);
	emit("N%02zu pton ret=%d errno=%d", id, p, errno);
	wl = (p >= 0) ? dn_skipname(wire, wire + sizeof wire) : -1;
	if (wl > 0) hexemit("N%02zu pton", wire, (size_t)wl);

	errno = 0;
	memset(txt, 0, sizeof txt);
	t = (p >= 0) ? ns_name_ntop(wire, txt, sizeof txt) : -2;
	emit("N%02zu ntop ret=%d errno=%d txt=%s", id, t, errno,
	    t > 0 ? txt : "-");

	errno = 0;
	memset(low, 0, sizeof low);
	l = (p >= 0) ? ns_name_ntol(wire, low, sizeof low) : -2;
	emit("N%02zu ntol ret=%d errno=%d", id, l, errno);
	if (l > 0) hexemit("N%02zu ntol", low, (size_t)l);

	errno = 0;
	memset(txt, 0, sizeof txt);
	u = (c > 0) ? ns_name_uncompress(comp, comp + c, comp, txt, sizeof txt) : -2;
	emit("N%02zu uncompress ret=%d errno=%d txt=%s", id, u, errno,
	    u > 0 ? txt : "-");

	emit("N%02zu labels n=%d", id, dn_count_labels(nm));
}

static void
build_long_name(char *dst, const int *lens, int n)
{
	int i, j, o = 0;

	for (i = 0; i < n; i++) {
		for (j = 0; j < lens[i]; j++)
			dst[o++] = (char)('a' + (i % 26));
		dst[o++] = '.';
	}
	dst[o] = '\0';
}

static void
probe_names(void)
{
	static const char *const names[] = {
		"www.example.com",
		"www.example.com.",
		"a",
		"a.",
		".",
		"",
		"a.b.c.d.e.f",
		"UPPER.Case.MiXeD",
		"a\\.b.c",
		"a\\065b.c",
		"a\\255b.c",
		"a\\000b.c",
		"\\064",
		"a..b",
		"a\\",
		"\\999",
		"\\1",
		"\\12",
		"\\123",
		"\\[x1/4].c",
		"\\[x1].c",
		"\\[xzz].c",
		"\\[x1/4.c",
		"*._tcp.example.com",
		"x.y",
		"123456789012345678901234567890123456789012345678901234567890123",
		"1234567890123456789012345678901234567890123456789012345678901234.example",
	};
	static const int len254[] = { 63, 63, 63, 60 };
	static const int len255[] = { 63, 63, 63, 61 };
	static const int len256[] = { 63, 63, 63, 62 };
	char longname[400];
	size_t i;

	for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
		name_case(names[i]);
	build_long_name(longname, len254, 4);
	name_case(longname);
	build_long_name(longname, len255, 4);
	name_case(longname);
	build_long_name(longname, len256, 4);
	name_case(longname);
}

static void
probe_compression(void)
{
	static const char *const seq[] = {
		"www.example.com", "ftp.example.com", "www.example.com",
		"WWW.EXAMPLE.COM", "example.com",
	};
	u_char msg[512];
	u_char *dnptrs[16];
	u_char **lastdnptr = &dnptrs[16];
	char txt[NS_MAXDNAME];
	int n[8], i, cnt, off, total;

	memset(msg, 0xAA, sizeof msg);
	dnptrs[0] = msg;
	dnptrs[1] = NULL;
	off = 12;
	total = 0;
	for (i = 0; i < 5; i++) {
		n[i] = dn_comp(seq[i], msg + off, 400, dnptrs, lastdnptr);
		emit("C1 %d ret=%d", i, n[i]);
		if (n[i] > 0) {
			off += n[i];
			total += n[i];
		}
	}
	hexemit("C1", msg + 12, (size_t)total);
	for (cnt = 1; dnptrs[cnt] != NULL; cnt++)
		;
	emit("C1 ptrs count=%d", cnt);
	for (i = 1; i < cnt; i++)
		emit("C1 ptr%d off=%d", i, (int)(dnptrs[i] - msg));
	for (i = 1; i < cnt; i++) {
		int x;

		errno = 0;
		memset(txt, 0, sizeof txt);
		x = dn_expand(msg, msg + 12 + total, dnptrs[i], txt, sizeof txt);
		emit("C1 exp%d ret=%d errno=%d txt=%s", i, x, errno,
		    txt[0] ? txt : "-");
	}

	{
		u_char one[64];
		u_char *ptrs[4];
		int r;

		memset(one, 0, sizeof one);
		ptrs[0] = one;
		ptrs[1] = NULL;
		r = dn_comp("a.example.com", one + 4, 60, ptrs, &ptrs[4]);
		emit("C2 first ret=%d ptrs=%d", r,
		    (ptrs[2] != NULL) ? 2 : 1);
		if (r > 0) {
			ns_name_rollback(one + 4 + r, (const u_char **)ptrs,
			    (const u_char **)&ptrs[4]);
			emit("C2 rolled ptrs=%d", (ptrs[1] != NULL) ? 2 : 1);
		}
	}

	{
		u_char b[64];
		static const int siz[] = { 1, 2, 5, 16, 17 };
		size_t i;

		for (i = 0; i < sizeof(siz) / sizeof(siz[0]); i++) {
			int x;

			errno = 0;
			memset(b, 0xAA, sizeof b);
			x = dn_comp("www.example.com.", b, siz[i], NULL, NULL);
			emit("C3 size=%d ret=%d errno=%d", siz[i], x, errno);
		}
		{
			int x;

			errno = 0;
			x = dn_comp("ok.test", b, sizeof b, NULL, NULL);
			emit("C3 dnptr-null ret=%d errno=%d", x, errno);
		}
	}
}

static struct edgecase {
	const u_char *msg;
	size_t mlen;
	size_t off;
	int dstsiz;
} ec;

static void
child_expand(void)
{
	char txt[64];
	int r;

	memset(txt, 0, sizeof txt);
	errno = 0;
	r = dn_expand(ec.msg, ec.msg + ec.mlen, ec.msg + ec.off, txt, ec.dstsiz);
	printf("ret=%d errno=%d txt=%s", r, errno, r > 0 ? txt : "-");
	fflush(stdout);
}

static void
child_skipname(void)
{
	int r;

	errno = 0;
	r = dn_skipname(ec.msg + ec.off, ec.msg + ec.mlen);
	printf("ret=%d errno=%d", r, errno);
	fflush(stdout);
}

static void
child_uncompress(void)
{
	char txt[64];
	int r;

	memset(txt, 0, sizeof txt);
	errno = 0;
	r = ns_name_uncompress(ec.msg, ec.msg + ec.mlen, ec.msg + ec.off,
	    txt, ec.dstsiz);
	printf("ret=%d errno=%d txt=%s", r, errno, r > 0 ? txt : "-");
	fflush(stdout);
}

static void
probe_expand_edges(void)
{
	static const u_char m_valid[] = { 3, 'w', 'w', 'w', 0 };
	static const u_char m_root[] = { 0 };
	static const u_char m_self[] = { 0xc0, 0x00 };
	static const u_char m_loop2[] = { 0xc0, 0x02, 0xc0, 0x00 };
	static const u_char m_labloop[] = { 1, 'a', 0xc0, 0x00 };
	static const u_char m_farptr[] = { 0xc0, 0x20 };
	static const u_char m_ptr2[] = { 0xc0, 0x02, 0x00 };
	static const u_char m_trunc[] = { 5, 'a', 'b' };
	static const u_char m_elt[] = { 0x40, 'a', 0 };
	static const u_char m_bits[] = { 0x41, 0x04, 0xf0, 0 };
	static const u_char m_chain[] = { 0xc0, 0x02, 0xc0, 0x04, 0, 0 };
	static const u_char m_resv[] = { 0x80, 0 };
	struct {
		const u_char *m;
		size_t len, off;
		int dst;
	} cases[] = {
		{ m_valid, sizeof m_valid, 0, 64 },
		{ m_root, sizeof m_root, 0, 64 },
		{ m_self, sizeof m_self, 0, 64 },
		{ m_loop2, sizeof m_loop2, 0, 64 },
		{ m_labloop, sizeof m_labloop, 0, 64 },
		{ m_farptr, sizeof m_farptr, 0, 64 },
		{ m_ptr2, sizeof m_ptr2, 0, 64 },
		{ m_trunc, sizeof m_trunc, 0, 64 },
		{ m_elt, sizeof m_elt, 0, 64 },
		{ m_bits, sizeof m_bits, 0, 64 },
		{ m_chain, sizeof m_chain, 0, 64 },
		{ m_resv, sizeof m_resv, 0, 64 },
		{ m_valid, sizeof m_valid, sizeof m_valid, 64 },
		{ m_valid, 0, 0, 64 },
		{ m_valid, sizeof m_valid, 0, 2 },
		{ m_valid, sizeof m_valid, 0, 0 },
	};
	size_t i;

	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		char id[32];

		ec.msg = cases[i].m;
		ec.mlen = cases[i].len;
		ec.off = cases[i].off;
		ec.dstsiz = cases[i].dst;
		snprintf(id, sizeof id, "E%02zu expand", i);
		emit_forked(id, child_expand);
		snprintf(id, sizeof id, "E%02zu skipname", i);
		emit_forked(id, child_skipname);
		snprintf(id, sizeof id, "E%02zu uncompress", i);
		emit_forked(id, child_uncompress);
	}
}

static void
probe_ntop_sweep(void)
{
	u_char nm[4];
	char txt[16];
	int b, r;

	for (b = 0; b < 256; b++) {
		nm[0] = 1;
		nm[1] = (u_char)b;
		nm[2] = 0;
		errno = 0;
		r = ns_name_ntop(nm, txt, sizeof txt);
		emit("X%03x ret=%d errno=%d txt=%s", b, r, errno,
		    r > 0 ? txt : "-");
	}

	{
		u_char bin[5] = { 3, 'a', '.', 0xff, 0 };
		static const size_t siz[] = { 0, 1, 2, 3, 4, 5, 9, 10 };
		size_t i;

		for (i = 0; i < sizeof(siz) / sizeof(siz[0]); i++) {
			errno = 0;
			memset(txt, 0, sizeof txt);
			r = ns_name_ntop(bin, txt, siz[i]);
			emit("Y%d ret=%d errno=%d txt=%s", (int)siz[i], r,
			    errno, r > 0 ? txt : "-");
		}
	}
}

static void
probe_more_names(void)
{
	static const u_char msg[] = { 3, 'w', 'w', 'w', 0, 0xc0, 0x00 };
	static const u_char ptrname[] = { 0xc0, 0x00 };
	static const u_char up[] = { 3, 'A', 'B', 'C', 0 };
	u_char b[64];
	char txt[64];
	const u_char *pp;
	size_t l;
	int r;

	l = 12345;
	errno = 0;
	r = ns_name_pton2("bad..name", b, sizeof b, &l);
	emit("Q1 pton2-bad ret=%d errno=%d len=%zu", r, errno, l);

	l = 12345;
	errno = 0;
	r = ns_name_pton2("a\\.b.example", b, sizeof b, &l);
	emit("Q2 pton2-ret ret=%d errno=%d len=%zu", r, errno, l);
	if (r >= 0) hexemit("Q2", b, l);

	l = 12345;
	errno = 0;
	r = ns_name_unpack2(msg, msg + sizeof msg, msg + 4, b, sizeof b, &l);
	emit("Q3 unpack2-ptr ret=%d errno=%d len=%zu", r, errno, l);
	if (r >= 0) hexemit("Q3", b, l);

	l = 12345;
	errno = 0;
	r = ns_name_unpack2(msg, msg + 2, msg, b, sizeof b, &l);
	emit("Q4 unpack2-trunc ret=%d errno=%d len=%zu", r, errno, l);

	pp = msg + 5;
	errno = 0;
	r = ns_name_skip(&pp, msg + sizeof msg);
	emit("Q5 skip-ptr ret=%d errno=%d off=%d", r, errno, (int)(pp - msg));

	pp = msg;
	errno = 0;
	r = ns_name_skip(&pp, msg + sizeof msg);
	emit("Q6 skip-lab ret=%d errno=%d off=%d", r, errno, (int)(pp - msg));

	errno = 0;
	memset(txt, 0, sizeof txt);
	r = ns_name_ntop(ptrname, txt, sizeof txt);
	emit("Q7 ntop-ptr ret=%d errno=%d txt=%s", r, errno, r > 0 ? txt : "-");

	errno = 0;
	memset(b, 0xAA, sizeof b);
	r = ns_name_ntol(up, b, 4);
	emit("Q8 ntol-small ret=%d errno=%d b0=%02x b1=%02x b2=%02x", r, errno,
	    b[0], b[1], b[2]);
}

static void
probe_oknames(void)
{
	static const char *const names[] = {
		"", ".", "a", "a.", "a..b", "-a", "a-", "a_b", "_a", "a_b.c",
		"a b", "*.example.com", "*", "*.", "a@b", "a$b", "a(b)", "a;b",
		"a\"b", "a\\\\b", "a\\032b", "\\065", "\\", "a.b.", "..", "...",
		"123456789012345678901234567890123456789012345678901234567890123",
		"1234567890123456789012345678901234567890123456789012345678901234",
		"caf\\303\\251.example", "a\tb", "\xc3\xa9.example",
	};
	size_t i;

	for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
		emit("O%02zu hnok=%d dnok=%d mailok=%d ownok=%d name=%s", i,
		    res_hnok(names[i]), res_dnok(names[i]),
		    res_mailok(names[i]), res_ownok(names[i]), names[i]);
}

static void
probe_samedomain(void)
{
	static const char *const pairs[][2] = {
		{ "example.com", "example.com" },
		{ "example.com", "EXAMPLE.COM" },
		{ "www.example.com", "example.com" },
		{ "example.com", "www.example.com" },
		{ "example.com.", "example.com" },
		{ "", "" },
		{ "a", "" },
		{ ".", "." },
		{ "a.b", "b" },
		{ "a.b.", "b." },
		{ "a\\.b.c", "b.c" },
	};
	size_t i;

	for (i = 0; i < sizeof(pairs) / sizeof(pairs[0]); i++)
		emit("S%02zu samename=%d samedomain=%d subdomain=%d a=%s b=%s",
		    i, ns_samename(pairs[i][0], pairs[i][1]),
		    ns_samedomain(pairs[i][0], pairs[i][1]),
		    ns_subdomain(pairs[i][0], pairs[i][1]),
		    pairs[i][0], pairs[i][1]);
}

/*
 * Force the flat-file resolver path on both sides: res_init.c looks this up
 * with dlsym(RTLD_DEFAULT) and the main executable wins over the dylib.
 */
void *
dns_configuration_copy(void)
{
	return NULL;
}

static void
silent_res_ninit(struct __res_state *st)
{
	int save, nul;

	save = dup(STDOUT_FILENO);
	nul = open("/dev/null", O_WRONLY);
	if (nul >= 0) {
		(void)dup2(nul, STDOUT_FILENO);
		close(nul);
	}
	res_ninit(st);
	fflush(stdout);
	if (save >= 0) {
		(void)dup2(save, STDOUT_FILENO);
		close(save);
	}
}

static void
probe_res_config(void)
{
	static const char *const opts[] = {
		"ndots:3", "ndots:0", "ndots:99", "ndots:-1", "ndots:abc",
		"attempts:4", "attempts:99", "debug", "rotate", "no_tld_query",
		"no-tld-query", "inet6", "no-check-names", "edns0", "dnssec",
		"a6", "dname", "nibble:ip6.int", "nibble2:ip6.arpa",
		"bitstring:x", "v6revmode:single", "v6revmode:both",
		"unknown-option", "ndots:5 attempts:1 rotate edns0", "",
		"a6x", "dnamex", "rotation", "debugx", "edns0x", "inet6x",
		"ndots:3x", "ndots:", "attempts:", "timeout:0",
	};
	static const char *const domains[] = {
		"example.com", "a.b.c", "one.example two.example",
		"trailing.dot.", "x y z", "a..b", ".",
		"example.com.", "one.example. two.example", "a\tb",
		"012345678901234567890123456789012345678901234567890123456789"
		"012345678901234567890123456789012345678901234567890123456789"
		"012345678901234567890123456789012345678901234567890123456789"
		"012345678901234567890123456789012345678901234567890123456789",
	};
	struct __res_state base, st;
	u_long base_opts;
	size_t i;

	unsetenv("RES_OPTIONS");
	unsetenv("LOCALDOMAIN");
	memset(&base, 0, sizeof base);
	silent_res_ninit(&base);
	base_opts = base.options;
	emit("R00 base ndots=%d retry=%d opts=%08x", base.ndots, base.retry,
	    (unsigned)(base_opts & ~(RES_USEVC | RES_INIT)));
	res_ndestroy(&base);

	for (i = 0; i < sizeof(opts) / sizeof(opts[0]); i++) {
		setenv("RES_OPTIONS", opts[i], 1);
		memset(&st, 0, sizeof st);
		silent_res_ninit(&st);
		emit("R%02zu ndots=%d retry=%d dmask=%08x opt=%s", i + 1,
		    st.ndots, st.retry, (unsigned)(st.options ^ base_opts),
		    opts[i]);
		res_ndestroy(&st);
	}
	unsetenv("RES_OPTIONS");

	for (i = 0; i < sizeof(domains) / sizeof(domains[0]); i++) {
		char search[300];
		int j, o = 0;

		setenv("LOCALDOMAIN", domains[i], 1);
		memset(&st, 0, sizeof st);
		silent_res_ninit(&st);
		search[0] = '\0';
		for (j = 0; j < MAXDNSRCH && st.dnsrch[j] != NULL; j++)
			o += snprintf(search + o, sizeof(search) - (size_t)o,
			    "%s%s", j ? "|" : "", st.dnsrch[j]);
		emit("R%02zu local defdname=%s dnsrch=%s", i + 1 + 40,
		    st.defdname, search);
		res_ndestroy(&st);
	}
	unsetenv("LOCALDOMAIN");
}

int
main(int argc, char **argv)
{
	const char *golden = NULL;
	size_t i;

	if (argc > 2 && strcmp(argv[1], "--check") == 0) golden = argv[2];

	probe_mem_scalars();
	probe_floats();
	probe_strings();
	probe_aggregates();
	probe_stdio();
	probe_rpc();
	emit_forked("P7 mismatch-reply", child_mismatch);
	probe_names();
	probe_compression();
	probe_expand_edges();
	probe_ntop_sweep();
	probe_more_names();
	probe_oknames();
	probe_samedomain();
	probe_res_config();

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
			fprintf(stderr, "C176: cannot open %s\n", golden);
			return 2;
		}
		while (getline(&line, &cap, f) >= 0) {
			size_t len = strlen(line);
			if (len && line[len - 1] == '\n') line[len - 1] = '\0';
			if (n >= nlines) { bad++; break; }
			if (strcmp(line, lines[n]) != 0) {
				if (bad < 20)
					fprintf(stderr, "C176-CHECK FAIL line %zu\n  golden: %s\n  guest:  %s\n",
					    n + 1, line, lines[n]);
				bad++;
			}
			n++;
		}
		free(line);
		fclose(f);
		if (!bad && n != nlines) {
			fprintf(stderr, "C176-CHECK FAIL line count golden=%zu guest=%zu\n", n, nlines);
			bad = 1;
		}
		if (bad) return 1;
		printf("C176-CHECK PASS %zu\n", n);
	}
	return 0;
}
