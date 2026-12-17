/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C326: libsystem_info breadth 25 parity probe.
 *
 * Successor of C321 (families A-M are covered there and not repeated).
 * New families, all host-pinned:
 *   N  RPC client status strings, create-error text and auth handles.
 *   O  XDR encoder corners: primitive widths, strings/bytes/arrays limits,
 *      pointers, unions, vectors, memory stream bounds, record stream
 *      framing and stdio round trips.
 *   P  _si_ module SPI: module lookup by name, item validity and retain,
 *      list iteration/reset/retain, file-module lookups and host errors.
 *   Q  mbr SID/string conversions and UUID string helpers (pure, no DS).
 *   R  getifaddrs deep invariants: sockaddr_dl index/name, ifa_data,
 *      contiguous netmasks, broadcast/pointopoint pairing, lo0 addresses,
 *      if_nameindex cross-agreement.
 *   S  errno/h_errno preservation semantics, resolver byte helpers and
 *      _gai_serv_to_port numeric/service conversion.
 *
 * Every risky case runs in its own child process.  Lines are "ID key=value";
 * --check compares them byte for byte with the host golden.
 */
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/param.h>
#include <sys/wait.h>
#include <sys/ioctl.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <ifaddrs.h>
#include <netdb.h>
#include <grp.h>
#include <pwd.h>
#include <uuid/uuid.h>
#include <membership.h>
#include <stdio.h>
#include <rpc/rpc.h>
#include <rpc/auth.h>
#include <rpc/auth_unix.h>
#include <rpc/clnt.h>
#include <rpc/xdr.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* Private SPI probed through dlsym-able libsystem_info exports. */
typedef struct si_mod_s si_mod_t;
typedef struct si_item_s si_item_t;
typedef struct si_list_s si_list_t;
extern si_mod_t *si_module_with_name(const char *name);
extern void si_module_release(si_mod_t *si);
extern const char *si_module_name(si_mod_t *si);
extern int si_module_vers(si_mod_t *si);
extern si_mod_t *si_search(void);
extern int si_item_is_valid(si_item_t *item);
extern si_item_t *si_item_retain(si_item_t *item);
extern void si_item_release(si_item_t *item);
extern si_item_t *si_user_byname(si_mod_t *si, const char *name);
extern si_item_t *si_group_byname(si_mod_t *si, const char *name);
extern si_list_t *si_user_all(si_mod_t *si);
extern si_item_t *si_list_next(si_list_t *list);
extern void si_list_reset(si_list_t *list);
extern si_list_t *si_list_retain(si_list_t *list);
extern void si_list_release(si_list_t *list);
extern si_item_t *si_host_byname(si_mod_t *si, const char *name, int af,
    const char *interface, uint32_t *err);
extern int si_in_netgroup(si_mod_t *si, const char *name, const char *host,
    const char *user, const char *domain);

/* Private resolver helpers, exported by libsystem_info. */
extern u_int16_t _getshort(const unsigned char *msgp);
extern u_int32_t _getlong(const unsigned char *msgp);
extern int _gai_serv_to_port(const char *serv, uint32_t proto, uint16_t *port);

/* Deprecated private membership helpers (not in the public SDK header). */
extern int mbr_uuid_to_string(const uuid_t uu, char *string);
extern int mbr_string_to_uuid(const char *string, uuid_t uu);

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
		fprintf(stderr, "C326: out of memory\n");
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
	static char bufs[8][1024];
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
	char *buf = bufs[idx++ & 7];
	const unsigned char *c = p;
	size_t i;

	if (n > 255) n = 255;
	for (i = 0; i < n; i++) snprintf(buf + 2 * i, 3, "%02x", c[i]);
	buf[2 * n] = '\0';
	return buf;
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
		alarm(60);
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
 * N: RPC client status strings, create-error text and auth handles.
 */

static void
rpc_strings(void)
{
	int i;
	AUTH *an, *au;
	int gids[2] = { 0, 20 };
	char b[256];
	XDR x;
	struct authunix_parms aup;
	bool_t r;

	for (i = 0; i <= 25; i++)
		emit("N0sperrno e=%d s=%s", i, tok(clnt_sperrno((enum clnt_stat)i)));
	emit("N1sperrno unknown=%s", tok(clnt_sperrno((enum clnt_stat)99)));

	rpc_createerr.cf_stat = RPC_SUCCESS;
	rpc_createerr.cf_error.re_errno = 0;
	emit("N2spcreate stat0=%s", tok(clnt_spcreateerror("probehost")));
	rpc_createerr.cf_stat = RPC_PROGNOTREGISTERED;
	rpc_createerr.cf_error.re_errno = ENOENT;
	emit("N3spcreate notreg=%s", tok(clnt_spcreateerror("probehost")));
	rpc_createerr.cf_stat = RPC_SUCCESS;
	rpc_createerr.cf_error.re_errno = 0;

	an = authnone_create();
	au = authunix_create("mach", 0, 0, 2, gids);
	emit("N4auth none=%d unix=%d", an != NULL, au != NULL);

	memset(&aup, 0, sizeof(aup));
	aup.aup_time = 0x11223344;
	aup.aup_machname = "mach";
	aup.aup_uid = 0;
	aup.aup_gid = 0;
	aup.aup_len = 2;
	aup.aup_gids = gids;
	memset(b, 0, sizeof(b));
	xdrmem_create(&x, b, sizeof(b), XDR_ENCODE);
	r = xdr_authunix_parms(&x, &aup);
	emit("N5authunix r=%d pos=%u hex=%s", r, xdr_getpos(&x),
	    hex(b, xdr_getpos(&x)));
}

/*
 * O: XDR encoder corners.
 */

static XDR xd;
static char xb[512];

static void
xreset(void)
{
	memset(xb, 0, sizeof(xb));
	xdrmem_create(&xd, xb, (unsigned int)sizeof(xb), XDR_ENCODE);
}

static void
xdump(const char *id, bool_t r)
{
	emit("%s r=%d pos=%u hex=%s", id, r, xdr_getpos(&xd),
	    hex(xb, xdr_getpos(&xd)));
}

struct membuf {
	unsigned char data[1024];
	size_t len;
	size_t pos;
};

static int
mb_write(void *h, void *buf, int len)
{
	struct membuf *m = h;

	if (m->len + (size_t)len > sizeof(m->data)) return -1;
	memcpy(m->data + m->len, buf, (size_t)len);
	m->len += (size_t)len;
	return len;
}

static int
mb_read(void *h, void *buf, int len)
{
	struct membuf *m = h;
	size_t avail = m->len - m->pos;

	if ((size_t)len > avail) len = (int)avail;
	memcpy(buf, m->data + m->pos, (size_t)len);
	m->pos += (size_t)len;
	return len;
}

static void
xdr_corners(void)
{
	bool_t r;
	int ival;
	short sval;
	unsigned short usval;
	quad_t qval;
	u_quad_t uqval;
	bool_t bval;
	enum_t eval;
	char cval;
	u_char ucval;
	float fval;
	double dval;
	char opq[5] = { 'a', 'b', 'c', 'd', 'e' };
	char *strp;
	char *bp;
	int arr3[3] = { 1, 2, 3 };
	char *ap;
	u_int acnt;
	struct netobj nobj;
	char *pp;
	struct xdr_discrim arms[3];
	char *svalp;
	short vec[2] = { 7, -8 };
	FILE *f;
	XDR xs, xsd;
	int dv;
	char *ds;

	xreset();
	r = xdr_void();
	xdump("O0void", r);

	xreset();
	ival = -1;
	r = xdr_int(&xd, &ival);
	xdump("O1int", r);

	xreset();
	{
		u_int uv = 0x12345678;

		r = xdr_u_int(&xd, &uv);
	}
	xdump("O2uint", r);

	xreset();
	sval = -2;
	usval = 0xfffe;
	r = xdr_short(&xd, &sval) && xdr_u_short(&xd, &usval);
	xdump("O3short", r);

	xreset();
	{
		int lv = -3;
		unsigned int ulv = 3;

		r = xdr_long(&xd, &lv) && xdr_u_long(&xd, &ulv);
	}
	xdump("O4long", r);

	xreset();
	qval = (quad_t)0x1122334455667788LL;
	uqval = (u_quad_t)0xfedcba9876543210ULL;
	r = xdr_hyper(&xd, &qval) && xdr_u_hyper(&xd, &uqval);
	xdump("O5hyper", r);

	xreset();
	{
		long long llv = -1;
		unsigned long long ullv = 0x8000000000000001ULL;

		r = xdr_longlong_t(&xd, (quad_t *)&llv) &&
		    xdr_u_longlong_t(&xd, (u_quad_t *)&ullv);
	}
	xdump("O6llong", r);

	xreset();
	bval = TRUE;
	r = xdr_bool(&xd, &bval);
	bval = FALSE;
	r = r && xdr_bool(&xd, &bval);
	xdump("O7bool", r);

	xreset();
	eval = 0x7f;
	cval = 'A';
	ucval = 0xff;
	r = xdr_enum(&xd, &eval) && xdr_char(&xd, &cval) && xdr_u_char(&xd, &ucval);
	xdump("O8enum-char", r);

	xreset();
	fval = 1.5f;
	dval = 1.5;
	r = xdr_float(&xd, &fval) && xdr_double(&xd, &dval);
	xdump("O9float", r);

	xreset();
	r = xdr_opaque(&xd, opq, 5) && xdr_opaque(&xd, opq, 0);
	xdump("O10opaque", r);

	xreset();
	bp = "ab";
	acnt = 2;
	r = xdr_bytes(&xd, &bp, &acnt, 2);
	xdump("O11bytes", r);

	xreset();
	bp = "ab";
	acnt = 2;
	r = xdr_bytes(&xd, &bp, &acnt, 1);
	xdump("O12bytes-max", r);

	xreset();
	ap = (char *)arr3;
	acnt = 3;
	r = xdr_array(&xd, &ap, &acnt, 3, sizeof(int), (xdrproc_t)xdr_int);
	xdump("O13array", r);

	xreset();
	ap = (char *)arr3;
	acnt = 3;
	r = xdr_array(&xd, &ap, &acnt, 2, sizeof(int), (xdrproc_t)xdr_int);
	xdump("O14array-max", r);

	xreset();
	strp = "abc";
	r = xdr_string(&xd, &strp, 4);
	strp = "";
	r = r && xdr_string(&xd, &strp, 0);
	xdump("O15string", r);

	xreset();
	strp = "abc";
	r = xdr_string(&xd, &strp, 2);
	xdump("O16string-max", r);

	xreset();
	strp = "hi";
	r = xdr_wrapstring(&xd, &strp);
	xdump("O18wrap", r);

	xreset();
	nobj.n_len = 3;
	nobj.n_bytes = "abc";
	r = xdr_netobj(&xd, &nobj);
	xdump("O19netobj", r);

	xreset();
	pp = NULL;
	r = xdr_pointer(&xd, &pp, sizeof(int), (xdrproc_t)xdr_int);
	xdump("O20ptr-null", r);

	xreset();
	ival = 7;
	pp = (char *)&ival;
	r = xdr_pointer(&xd, &pp, sizeof(int), (xdrproc_t)xdr_int);
	xdump("O21ptr-val", r);

	xreset();
	ival = 9;
	pp = (char *)&ival;
	r = xdr_reference(&xd, &pp, sizeof(int), (xdrproc_t)xdr_int);
	xdump("O22ref", r);

	arms[0].value = 0;
	arms[0].proc = (xdrproc_t)xdr_int;
	arms[1].value = 1;
	arms[1].proc = (xdrproc_t)xdr_wrapstring;
	arms[2].value = __dontcare__;
	arms[2].proc = (xdrproc_t)xdr_void;
	xreset();
	eval = 0;
	ival = 5;
	r = xdr_union(&xd, &eval, (char *)&ival, arms, (xdrproc_t)xdr_void);
	xdump("O23union-int", r);

	xreset();
	eval = 1;
	svalp = "hi";
	r = xdr_union(&xd, &eval, (char *)&svalp, arms, (xdrproc_t)xdr_void);
	xdump("O24union-str", r);

	xreset();
	eval = 7;
	r = xdr_union(&xd, &eval, NULL, arms, (xdrproc_t)xdr_void);
	xdump("O25union-default", r);

	xreset();
	r = xdr_vector(&xd, (char *)vec, 2, sizeof(short), (xdrproc_t)xdr_short);
	xdump("O26vector", r);

	xreset();
	ival = 1;
	r = xdr_int(&xd, &ival);
	{
		XDR xdec;
		int d1 = 0, d2 = 0;
		bool_t r2;

		ival = 2;
		r = r && xdr_int(&xd, &ival);
		xdrmem_create(&xdec, xb, (unsigned int)sizeof(xb), XDR_DECODE);
		r2 = xdr_int(&xdec, &d1) && xdr_int(&xdec, &d2);
		emit("O27roundtrip enc=%d dec=%d v=%d,%d", r, r2, d1, d2);
	}

	{
		char small[2];
		XDR xsmall;
		int sv = 1;

		memset(small, 0, sizeof(small));
		xdrmem_create(&xsmall, small, (unsigned int)sizeof(small), XDR_ENCODE);
		r = xdr_int(&xsmall, &sv);
		emit("O28mem-short r=%d pos=%u", r, xdr_getpos(&xsmall));
	}

	{
		struct membuf mb;
		XDR xr, xr2;
		int v1 = 0x11223344, v2 = -5;
		int d1 = 0, d2 = 0;
		bool_t re, rd, eof;

		memset(&mb, 0, sizeof(mb));
		xdrrec_create(&xr, 0, 0, &mb, mb_read, mb_write);
		xr.x_op = XDR_ENCODE;
		re = xdr_int(&xr, &v1) && xdr_int(&xr, &v2);
		re = xdrrec_endofrecord(&xr, TRUE) && re;
		emit("O29rec-enc r=%d len=%zu hex=%s", re, mb.len,
		    hex(mb.data, mb.len));
		xdrrec_create(&xr2, 0, 0, &mb, mb_read, mb_write);
		xr2.x_op = XDR_DECODE;
		rd = xdrrec_skiprecord(&xr2);
		rd = xdr_int(&xr2, &d1) && xdr_int(&xr2, &d2) && rd;
		eof = xdrrec_eof(&xr2);
		emit("O30rec-dec r=%d v=%d,%d eof=%d", rd, d1, d2, eof);
	}

	f = tmpfile();
	if (f == NULL) {
		emit("O31stdio TMPFILE-FAIL");
		return;
	}
	xdrstdio_create(&xs, f, XDR_ENCODE);
	ival = 42;
	strp = "hi";
	r = xdr_int(&xs, &ival) && xdr_wrapstring(&xs, &strp);
	fflush(f);
	rewind(f);
	xdrstdio_create(&xsd, f, XDR_DECODE);
	dv = 0;
	ds = NULL;
	r = r && xdr_int(&xsd, &dv) && xdr_wrapstring(&xsd, &ds);
	emit("O31stdio r=%d v=%d s=%s", r, dv, tok(ds));
	free(ds);
	fclose(f);
}

/*
 * P: _si_ module SPI.
 */

static void
si_spi(void)
{
	si_mod_t *file = si_module_with_name("file");
	si_mod_t *search = si_module_with_name("search");
	si_mod_t *none = si_module_with_name("nosuch4242");
	si_mod_t *se = si_search();
	si_item_t *u, *ur, *miss, *g, *h, *hb;
	si_list_t *all, *ret;
	si_item_t *first, *again, *it, *after;
	uint32_t err;
	int n;

	emit("P0mod file=%d search=%d none_null=%d name=%s vers_gt0=%d",
	    file != NULL, search != NULL, none == NULL,
	    tok(file ? si_module_name(file) : NULL),
	    file != NULL && si_module_vers(file) > 0);
	emit("P1search se=%d name=%s same_name=%d", se != NULL,
	    tok(se ? si_module_name(se) : NULL),
	    se != NULL && search != NULL &&
	    strcmp(si_module_name(se), si_module_name(search)) == 0);
	if (file == NULL) return;

	u = si_user_byname(file, "root");
	ur = u ? si_item_retain(u) : NULL;
	emit("P2user root=%d valid=%d retain_same=%d", u != NULL,
	    u ? si_item_is_valid(u) : -1, ur == u);
	if (ur) si_item_release(ur);
	if (u) si_item_release(u);

	miss = si_user_byname(file, "nosuchuser4242");
	emit("P3user-miss null=%d", miss == NULL);

	all = si_user_all(file);
	first = all ? si_list_next(all) : NULL;
	si_list_reset(all);
	again = all ? si_list_next(all) : NULL;
	n = 0;
	while ((it = all ? si_list_next(all) : NULL) != NULL && n < 100000) n++;
	after = all ? si_list_next(all) : NULL;
	ret = all ? si_list_retain(all) : NULL;
	emit("P4list all=%d first=%d reset_same=%d end_null=%d retain_same=%d",
	    all != NULL, first != NULL, first == again, after == NULL, ret == all);
	if (ret) si_list_release(ret);
	if (all) si_list_release(all);

	g = si_group_byname(file, "wheel");
	emit("P5group wheel=%d valid=%d", g != NULL, g ? si_item_is_valid(g) : -1);
	if (g) si_item_release(g);

	err = 12345;
	h = si_host_byname(file, "localhost", AF_INET, NULL, &err);
	emit("P6host localhost=%d err=%u", h != NULL, err);
	if (h) si_item_release(h);

	err = 12345;
	hb = si_host_byname(file, "nosuchhost4242", AF_INET, NULL, &err);
	emit("P7host-miss null=%d err=%u", hb == NULL, err);

	emit("P8netgroup none=%d", si_in_netgroup(file, "nosuch4242", "h", "u", "d"));

	si_module_release(file);
	si_module_release(search);
}

/*
 * Q: mbr SID/string conversions and UUID string helpers.
 */

static void
mbr_strings(void)
{
	uuid_t ru, uu;
	char str[256], str2[256];
	nt_sid_t sid, sid2;
	int rc, rc2, rc3;
	int kind, count;
	uuid_t g0;

	mbr_uid_to_uuid(0, ru);
	rc = mbr_uuid_to_string(ru, str);
	rc2 = mbr_string_to_uuid(str, uu);
	emit("Q0uuid-str rc=%d s=%s back_rc=%d eq=%d", rc, tok(str), rc2,
	    uuid_compare(ru, uu) == 0);
	rc = mbr_string_to_uuid("not-a-uuid", uu);
	emit("Q1uuid-bad rc=%d", rc);

	rc = mbr_string_to_sid("S-1-5-18", &sid);
	kind = sid.sid_kind;
	count = sid.sid_authcount;
	rc2 = mbr_sid_to_string(&sid, str);
	emit("Q2sid-root rc=%d kind=%d count=%d rt_rc=%d s=%s", rc, kind,
	    count, rc2, tok(str));

	rc = mbr_string_to_sid("S-1-5-21-1-2-3-500", &sid2);
	rc2 = mbr_sid_to_string(&sid2, str2);
	emit("Q3sid-dom rc=%d rt=%d s=%s", rc, rc2, tok(str2));

	rc = mbr_string_to_sid("junk", &sid);
	rc2 = mbr_string_to_sid("", &sid);
	rc3 = mbr_string_to_sid("S-", &sid);
	emit("Q4sid-bad junk=%d empty=%d dash=%d", rc, rc2, rc3);

	memset(&sid, 0, sizeof(sid));
	sid.sid_kind = 5;
	sid.sid_authcount = 2;
	sid.sid_authority[5] = 5;
	sid.sid_authorities[0] = 18;
	sid.sid_authorities[1] = 544;
	rc = mbr_sid_to_string(&sid, str);
	emit("Q5sid-crafted rc=%d s=%s", rc, tok(str));

	sid.sid_authcount = NTSID_MAX_AUTHORITIES + 1;
	rc = mbr_sid_to_string(&sid, str);
	emit("Q6sid-over rc=%d", rc);

	mbr_gid_to_uuid(0, g0);
	rc = mbr_identifier_to_uuid(ID_TYPE_UID, &(uid_t){ 0 }, sizeof(uid_t), uu);
	rc2 = mbr_identifier_to_uuid(ID_TYPE_GID, &(gid_t){ 0 }, sizeof(gid_t), uu);
	emit("Q7ident uid_rc=%d gid_rc=%d", rc, rc2);
}

/*
 * R: getifaddrs deep invariants.
 */

static int
mask_prefix(const unsigned char *p, size_t n)
{
	size_t i;
	int bit, zero = 0;

	for (i = 0; i < n; i++) {
		for (bit = 7; bit >= 0; bit--) {
			if ((p[i] >> bit) & 1) {
				if (zero) return 0;
			} else {
				zero = 1;
			}
		}
	}
	return 1;
}

static void
if_deep(void)
{
	struct ifaddrs *ifs = NULL, *ifa;
	struct if_nameindex *ni;
	char names[128][IFNAMSIZ];
	int nn = 0, n = 0, i, j;
	int rc = getifaddrs(&ifs);
	int name_bad = 0, link_bad = 0, data_bad = 0, mask_bad = 0;
	int mask_fam_bad = 0, pair_bad = 0, lo_seen = 0;
	int lo4 = 0, lo4m = 0, lo6 = 0;
	uint32_t lo4addr = 0, lo4mask = 0;
	int ni_bad = 0, ni_count = 0;

	for (ifa = ifs; ifa != NULL; ifa = ifa->ifa_next) {
		struct sockaddr *sa = ifa->ifa_addr, *nm = ifa->ifa_netmask;
		int fam = sa ? sa->sa_family : -1;
		int found = 0;

		n++;
		if (ifa->ifa_name == NULL || ifa->ifa_name[0] == '\0') name_bad = 1;
		if (ifa->ifa_name != NULL) {
			for (i = 0; i < nn; i++)
				if (strcmp(names[i], ifa->ifa_name) == 0) found = 1;
			if (!found && nn < 128)
				snprintf(names[nn++], IFNAMSIZ, "%s", ifa->ifa_name);
		}
		if (fam == AF_LINK && sa != NULL) {
			struct sockaddr_dl *dl = (struct sockaddr_dl *)(void *)sa;

			if (dl->sdl_index != if_nametoindex(ifa->ifa_name)) link_bad = 1;
			if (dl->sdl_nlen != strlen(ifa->ifa_name)) link_bad = 1;
			else if (strncmp(dl->sdl_data, ifa->ifa_name, dl->sdl_nlen) != 0)
				link_bad = 1;
			if (ifa->ifa_data == NULL) data_bad = 1;
		}
		if (nm != NULL && fam != -1 && nm->sa_family != fam) mask_fam_bad = 1;
		if (fam == AF_INET && nm != NULL && nm->sa_family == AF_INET &&
		    !mask_prefix((unsigned char *)&((struct sockaddr_in *)(void *)nm)->sin_addr, 4))
			mask_bad = 1;
		if (fam == AF_INET6 && nm != NULL && nm->sa_family == AF_INET6 &&
		    !mask_prefix((unsigned char *)&((struct sockaddr_in6 *)(void *)nm)->sin6_addr, 16))
			mask_bad = 1;
		if (fam == AF_INET) {
			struct sockaddr_in *s4 = (struct sockaddr_in *)(void *)sa;

			if (s4->sin_family != AF_INET || s4->sin_port != 0) pair_bad = 1;
		}
		if (fam == AF_INET6) {
			struct sockaddr_in6 *s6 = (struct sockaddr_in6 *)(void *)sa;

			if (s6->sin6_family != AF_INET6 || s6->sin6_port != 0) pair_bad = 1;
		}
		if (strcmp(ifa->ifa_name, "lo0") == 0) {
			lo_seen = 1;
			if (fam == AF_INET) {
				struct sockaddr_in *s4 = (struct sockaddr_in *)(void *)sa;

				lo4 = 1;
				lo4addr = ntohl(s4->sin_addr.s_addr);
				if (nm != NULL && nm->sa_family == AF_INET) {
					lo4mask = ntohl(((struct sockaddr_in *)(void *)nm)->sin_addr.s_addr);
					if (lo4mask == 0xff000000) lo4m = 1;
				}
			}
			if (fam == AF_INET6) {
				struct sockaddr_in6 *s6 = (struct sockaddr_in6 *)(void *)sa;

				if (IN6_IS_ADDR_LOOPBACK(&s6->sin6_addr)) lo6 = 1;
			}
		}
	}

	ni = if_nameindex();
	if (ni != NULL) {
		char buf[IFNAMSIZ];
		for (i = 0; ni[i].if_index != 0 || ni[i].if_name != NULL; i++) {
			int found = 0;

			ni_count++;
			if (ni[i].if_name == NULL || i > 1000) {
				ni_bad = 1;
				break;
			}
			if (if_nametoindex(ni[i].if_name) != ni[i].if_index) ni_bad = 1;
			if (if_indextoname(ni[i].if_index, buf) == NULL ||
			    strcmp(buf, ni[i].if_name) != 0) ni_bad = 1;
			for (j = 0; j < nn; j++)
				if (strcmp(names[j], ni[i].if_name) == 0) found = 1;
			if (!found) ni_bad = 1;
		}
		if_freenameindex(ni);
	} else {
		ni_bad = 1;
	}
	freeifaddrs(ifs);
	emit("R0if rc=%d n_gt0=%d lo=%d", rc, n > 0, lo_seen);
	emit("R1if-name nonempty=%d", name_bad == 0);
	emit("R2if-link index_name=%d", link_bad == 0);
	emit("R3if-data present=%d", data_bad == 0);
	emit("R4if-mask prefix=%d family=%d", mask_bad == 0, mask_fam_bad == 0);
	emit("R5if-pair family_port=%d", pair_bad == 0);
	emit("R6if-lo v4=%d v4mask=%d addr=%08x mask=%08x v6=%d", lo4, lo4m,
	    lo4addr, lo4mask, lo6);
	emit("R7if-nameindex consistent=%d n_gt0=%d", ni_bad == 0, ni_count > 0);
}

/*
 * S: errno/h_errno semantics and resolver helpers.
 */

static void
errno_semantics(void)
{
	struct passwd *p;
	struct servent *s;
	struct hostent *h;
	struct addrinfo hints, *ai = NULL;
	struct in_addr ia;
	struct in6_addr ia6;
	int rc, e, he;

	errno = 1234;
	h_errno = 999;
	p = getpwnam("root");
	e = errno;
	he = h_errno;
	emit("S0pw-ok ok=%d errno=%d herrno=%d", p != NULL, e, he);

	errno = 1234;
	s = getservbyname("nosuchservice4242", NULL);
	e = errno;
	emit("S1serv-miss null=%d errno=%d", s == NULL, e);

	errno = 1234;
	s = getservbyname("http", "tcp");
	e = errno;
	emit("S2serv-ok ok=%d errno=%d", s != NULL, e);

	errno = 1234;
	h_errno = 999;
	h = gethostbyname("localhost");
	e = errno;
	he = h_errno;
	emit("S3host-ok ok=%d errno=%d herrno=%d", h != NULL, e, he);

	errno = 1234;
	rc = getaddrinfo("127.0.0.1", "80", NULL, &ai);
	e = errno;
	emit("S4gai-ok rc=%d errno=%d", rc, e);
	if (ai != NULL) freeaddrinfo(ai);

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_INET;
	hints.ai_flags = AI_NUMERICHOST;
	ai = NULL;
	errno = 1234;
	rc = getaddrinfo("256.1.1.1", "80", &hints, &ai);
	e = errno;
	emit("S5gai-bad rc=%d errno=%d null=%d", rc, e, ai == NULL);

	errno = 1234;
	rc = inet_pton(AF_INET, "999.1.1.1", &ia);
	e = errno;
	emit("S6pton4 rc=%d errno=%d", rc, e);

	errno = 1234;
	rc = inet_pton(AF_INET6, "::zz", &ia6);
	e = errno;
	emit("S7pton6 rc=%d errno=%d", rc, e);

	{
		unsigned char m1[2] = { 0x12, 0x34 };
		unsigned char m2[4] = { 0x12, 0x34, 0x56, 0x78 };

		emit("S8res short=%04x long=%08x", (unsigned)_getshort(m1),
		    (unsigned)_getlong(m2));
	}

	{
		uint16_t port;
		int r1, r2, r3, p1, p2, p3;

		port = 0;
		r1 = _gai_serv_to_port("80", 0, &port);
		p1 = port;
		port = 0;
		r2 = _gai_serv_to_port("http", IPPROTO_TCP, &port);
		p2 = port;
		port = 0;
		r3 = _gai_serv_to_port("domain", IPPROTO_UDP, &port);
		p3 = port;
		emit("S9gaiserv r=%d,%d,%d port=%d,%d,%d", r1, r2, r3, p1, p2, p3);
	}
}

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

	if (want('N')) fork_run("N0", rpc_strings);
	if (want('O')) fork_run("O0", xdr_corners);
	if (want('P')) fork_run("P0", si_spi);
	if (want('Q')) fork_run("Q0", mbr_strings);
	if (want('R')) fork_run("R0", if_deep);
	if (want('S')) fork_run("S0", errno_semantics);

	if (golden == NULL) {
		for (i = 0; i < nlines; i++) printf("%s\n", lines[i]);
		return 0;
	}

	{
		FILE *f = fopen(golden, "r");
		char *line = NULL;
		size_t cap = 0, n = 0;
		int bad = 0;
		char ids[512] = "";

		if (f == NULL) {
			fprintf(stderr, "C326: cannot open %s\n", golden);
			return 2;
		}
		while (getline(&line, &cap, f) >= 0) {
			size_t len = strlen(line);

			if (len && line[len - 1] == '\n') line[len - 1] = '\0';
			if (n >= nlines) {
				fprintf(stderr, "C326-CHECK FAIL extra golden line %zu\n", n + 1);
				strlcat(ids, bad ? ",extra" : "extra", sizeof(ids));
				bad++;
				break;
			}
			if (strcmp(line, lines[n]) != 0) {
				char id[48];
				size_t k = 0;

				while (line[k] != '\0' && line[k] != ' ' && k + 1 < sizeof(id)) {
					id[k] = line[k];
					k++;
				}
				id[k] = '\0';
				if (bad < 20)
					fprintf(stderr, "C326-CHECK FAIL line %zu\n  golden: %s\n  guest:  %s\n",
					    n + 1, line, lines[n]);
				if (strlen(ids) + strlen(id) + 2 < sizeof(ids)) {
					if (ids[0] != '\0') strlcat(ids, ",", sizeof(ids));
					strlcat(ids, id, sizeof(ids));
				}
				bad++;
			}
			n++;
		}
		free(line);
		fclose(f);
		if (bad == 0 && n != nlines) {
			fprintf(stderr, "C326-CHECK FAIL line count golden=%zu guest=%zu\n",
			    n, nlines);
			strlcat(ids, bad ? ",count" : "count", sizeof(ids));
			bad = 1;
		}
		if (bad) {
			printf("C326-CHECK FAIL n=%d ids=%s\n", bad, ids);
			return 1;
		}
		printf("C326-CHECK PASS %zu\n", n);
	}
	return 0;
}
