/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C101 differential probe: libsystem_c stdio FILE variants
 * (fmemopen, open_memstream, open_wmemstream, funopen, fgetln/fgetwln,
 * fwide, getw/putw, ungetc, setvbuf, fpurge, fparseln, asprintf family,
 * tmpfile/freopen).  Same source runs on the macOS host and in the
 * ravynOS guest; every line is deterministic (no pointers, pids, times
 * or locale-dependent text).
 *   C101-probe                     emit all check lines
 *   C101-probe --check <golden> [variants]
 * Guest output must equal the committed host golden. <2s.
 */
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wchar.h>
#include <util.h>

#define MAXKV 4096
struct kv { char name[160]; char val[640]; };
static struct kv emitted[MAXKV];
static struct kv variants[MAXKV];
static int nemitted, nvariants;

static void
line(const char *name, const char *fmt, ...)
{
	char tmp[640];
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(tmp, sizeof(tmp), fmt, ap);
	va_end(ap);
	if (nemitted < MAXKV) {
		snprintf(emitted[nemitted].name, sizeof(emitted[nemitted].name),
		    "c101.%s", name);
		snprintf(emitted[nemitted].val, sizeof(emitted[nemitted].val),
		    "%s", tmp);
		nemitted++;
	}
}

/* Print up to 48 bytes as hex, always with the full length. */
static void
line_hex(const char *name, const void *p, size_t n)
{
	const unsigned char *b = p;
	char tmp[3 * 48 + 1];
	size_t i, cap = n < 48 ? n : 48;
	int off = 0;

	for (i = 0; i < cap; i++)
		off += snprintf(tmp + off, sizeof(tmp) - (size_t)off, "%02x", b[i]);
	tmp[off] = 0;
	line(name, "%zu:%s", n, tmp);
}

static void
line_hex_i(const char *name, int idx, const void *p, size_t n)
{
	char nm[64];

	snprintf(nm, sizeof nm, "%s%d", name, idx);
	line_hex(nm, p, n);
}

static void
load_variants(const char *path)
{
	FILE *f = fopen(path, "r");
	char buf[1024];

	if (!f)
		return;
	while (fgets(buf, sizeof(buf), f)) {
		char *tab, *eq;
		buf[strcspn(buf, "\r\n")] = 0;
		if (buf[0] == '#' || buf[0] == 0)
			continue;
		tab = strchr(buf, '\t');
		if (tab)
			*tab = 0;
		eq = strchr(buf, '=');
		if (!eq || nvariants >= MAXKV)
			continue;
		*eq = 0;
		snprintf(variants[nvariants].name, sizeof(variants[nvariants].name),
		    "%s", buf);
		snprintf(variants[nvariants].val, sizeof(variants[nvariants].val),
		    "%s", eq + 1);
		nvariants++;
	}
	fclose(f);
}

/* ---------------- fmemopen ---------------- */

static void
fmemopen_section(void)
{
	char buf[64], dst[64];
	FILE *f;
	size_t n;
	int r;

	memset(buf, 'Z', sizeof buf);
	memcpy(buf, "abcdefgh\0ijklmnop", 17);
	memset(dst, 0, sizeof dst);

	f = fmemopen(buf, 16, "r");
	line("fmem.r.open", "%d", f != NULL);
	if (f) {
		n = fread(dst, 1, 20, f);
		line("fmem.r.read20", "%zu", n);
		line_hex("fmem.r.read20.hex", dst, n);
		line("fmem.r.ftell", "%ld", ftell(f));
		line("fmem.r.feof", "%d", feof(f));
		n = fread(dst, 1, 4, f);
		line("fmem.r.read.after.eof", "%zu", n);
		line("fmem.r.feof2", "%d", feof(f));
		line("fmem.r.fseek.end", "%d", fseek(f, 0, SEEK_END));
		line("fmem.r.ftell.end", "%ld", ftell(f));
		r = fwrite("q", 1, 1, f);
		line("fmem.r.write", "%zu/%d", (size_t)r, ferror(f));
		line("fmem.r.fclose", "%d", fclose(f));
	}
	line_hex("fmem.r.buf.after", buf, 17);

	memset(buf, 'Z', sizeof buf);
	f = fmemopen(buf, 16, "w");
	line("fmem.w.open", "%d", f != NULL);
	if (f) {
		line("fmem.w.ftell0", "%ld", ftell(f));
		n = fwrite("0123456789", 1, 10, f);
		line("fmem.w.write10", "%zu", n);
		line("fmem.w.ftell10", "%ld", ftell(f));
		line("fmem.w.fflush", "%d", fflush(f));
		line_hex("fmem.w.buf10", buf, 16);
		n = fwrite("ABCDEFGHIJ", 1, 10, f);
		line("fmem.w.write10b", "%zu", n);
		line("fmem.w.ftell20", "%ld", ftell(f));
		line("fmem.w.fflush2", "%d", fflush(f));
		line_hex("fmem.w.buf20", buf, 16);
		line("fmem.w.fseek0", "%d", fseek(f, 0, SEEK_SET));
		line("fmem.w.ftell.seek0", "%ld", ftell(f));
		n = fwrite("xy", 1, 2, f);
		line("fmem.w.write2", "%zu", n);
		line("fmem.w.fflush3", "%d", fflush(f));
		line_hex("fmem.w.buf.seek", buf, 16);
		line("fmem.w.fclose", "%d", fclose(f));
	}
	line_hex("fmem.w.buf.after", buf, 16);

	memset(buf, 'Z', sizeof buf);
	memcpy(buf, "abc\0XYZ", 7);
	f = fmemopen(buf, 16, "a");
	line("fmem.a.open", "%d", f != NULL);
	if (f) {
		line("fmem.a.ftell0", "%ld", ftell(f));
		n = fwrite("de", 1, 2, f);
		line("fmem.a.write2", "%zu", n);
		line("fmem.a.fflush", "%d", fflush(f));
		line_hex("fmem.a.buf", buf, 16);
		line("fmem.a.fseek0", "%d", fseek(f, 0, SEEK_SET));
		line("fmem.a.ftell.seek0", "%ld", ftell(f));
		n = fwrite("Q", 1, 1, f);
		line("fmem.a.write.seek", "%zu", n);
		line("fmem.a.ftell.after", "%ld", ftell(f));
		line("fmem.a.fflush2", "%d", fflush(f));
		line_hex("fmem.a.buf2", buf, 16);
		line("fmem.a.fclose", "%d", fclose(f));
	}
	line_hex("fmem.a.buf.after", buf, 16);

	memset(buf, 0, sizeof buf);
	f = fmemopen(buf, 16, "w+");
	line("fmem.wp.open", "%d", f != NULL);
	if (f) {
		n = fwrite("hello", 1, 5, f);
		line("fmem.wp.write", "%zu", n);
		line("fmem.wp.fseek0", "%d", fseek(f, 0, SEEK_SET));
		n = fread(dst, 1, 8, f);
		line("fmem.wp.read8", "%zu", n);
		line_hex("fmem.wp.read8.hex", dst, n);
		line("fmem.wp.feof", "%d", feof(f));
		line("fmem.wp.fseek.off12", "%d", fseek(f, 12, SEEK_SET));
		n = fwrite("EF", 1, 2, f);
		line("fmem.wp.write.off12", "%zu", n);
		line("fmem.wp.fflush", "%d", fflush(f));
		line_hex("fmem.wp.buf", buf, 16);
		line("fmem.wp.ftell", "%ld", ftell(f));
		line("fmem.wp.fclose", "%d", fclose(f));
	}
	line_hex("fmem.wp.buf.after", buf, 16);

	memset(buf, 'Z', sizeof buf);
	memcpy(buf, "abc\0XYZ", 7);
	f = fmemopen(buf, 16, "a+");
	line("fmem.ap.open", "%d", f != NULL);
	if (f) {
		line("fmem.ap.ftell0", "%ld", ftell(f));
		n = fread(dst, 1, 2, f);
		line("fmem.ap.read2", "%zu", n);
		line_hex("fmem.ap.read2.hex", dst, n);
		line("fmem.ap.ftell.read", "%ld", ftell(f));
		n = fwrite("de", 1, 2, f);
		line("fmem.ap.write2", "%zu", n);
		line("fmem.ap.ftell.write", "%ld", ftell(f));
		line("fmem.ap.fflush", "%d", fflush(f));
		line_hex("fmem.ap.buf", buf, 16);
		line("fmem.ap.fclose", "%d", fclose(f));
	}

	f = fmemopen(NULL, 8, "w+");
	line("fmem.null.wp.open", "%d", f != NULL);
	if (f) {
		n = fwrite("xyz", 1, 3, f);
		line("fmem.null.wp.write", "%zu", n);
		line("fmem.null.wp.fseek0", "%d", fseek(f, 0, SEEK_SET));
		memset(dst, 0, sizeof dst);
		n = fread(dst, 1, 8, f);
		line("fmem.null.wp.read8", "%zu", n);
		line_hex("fmem.null.wp.read8.hex", dst, n);
		line("fmem.null.wp.fclose", "%d", fclose(f));
	}

	errno = 0;
	f = fmemopen(buf, 0, "r");
	line("fmem.zero.r.open", "%d", f != NULL);
	line("fmem.zero.r.errno", "%d", errno);
	if (f) {
		n = fread(dst, 1, 4, f);
		line("fmem.zero.r.read", "%zu/%d", n, feof(f));
		fclose(f);
	}
	errno = 0;
	f = fmemopen(buf, 0, "w");
	line("fmem.zero.w.open", "%d", f != NULL);
	line("fmem.zero.w.errno", "%d", errno);
	if (f) {
		n = fwrite("a", 1, 1, f);
		line("fmem.zero.w.write", "%zu", n);
		fclose(f);
	}
}

/* ---------------- open_memstream / open_wmemstream ---------------- */

static void
memstream_section(void)
{
	static char sentinel_buf[8];
	char *sentinel = sentinel_buf;
	char *p;
	size_t sz;
	FILE *f;
	size_t n;
	int i;

	p = sentinel;
	sz = (size_t)999;
	f = open_memstream(&p, &sz);
	line("ms.open", "%d", f != NULL);
	line("ms.open.ptr.kept", "%d", p == sentinel);
	line("ms.open.size.kept", "%d", sz == (size_t)999);
	if (f) {
		n = fwrite("hello", 1, 5, f);
		line("ms.write5", "%zu", n);
		line("ms.ftell5", "%ld", ftell(f));
		line("ms.size.before.flush", "%d", sz == (size_t)999);
		line("ms.flush", "%d", fflush(f));
		line("ms.size.after.flush", "%zu", sz);
		line("ms.str.after.flush", "%s", p == sentinel ? "(sentinel)" : p);
		line("ms.nul", "%d", p != sentinel && p[sz] == 0);
		line("ms.fseek1", "%d", fseek(f, 1, SEEK_SET));
		n = fwrite("XY", 1, 2, f);
		line("ms.write2.at1", "%zu", n);
		line("ms.flush2", "%d", fflush(f));
		line("ms.size2", "%zu", sz);
		line("ms.str2", "%s", p == sentinel ? "(sentinel)" : p);
		line("ms.fseek10", "%d", fseek(f, 10, SEEK_SET));
		n = fwrite("Z", 1, 1, f);
		line("ms.write1.at10", "%zu", n);
		line("ms.ftell11", "%ld", ftell(f));
		line("ms.flush3", "%d", fflush(f));
		line("ms.size3", "%zu", sz);
		line_hex("ms.hex3", p == sentinel ? "" : p, sz);
		line("ms.fseek.neg", "%d", fseek(f, -1, SEEK_CUR));
		line("ms.fseek.past", "%d", fseek(f, 100, SEEK_SET));
		n = fwrite("Q", 1, 1, f);
		line("ms.write.past", "%zu", n);
		line("ms.flush4", "%d", fflush(f));
		line("ms.size4", "%zu", sz);
		line("ms.fclose", "%d", fclose(f));
		line("ms.size.final", "%zu", sz);
		line_hex("ms.hex.final", p == sentinel ? "" : p, sz);
		free(p);
	}

	p = sentinel;
	sz = (size_t)999;
	f = open_memstream(&p, &sz);
	line("ms.nul.open", "%d", f != NULL);
	if (f) {
		fwrite("ab\0cd", 1, 5, f);
		line("ms.nul.flush", "%d", fflush(f));
		line("ms.nul.size", "%zu", sz);
		line_hex("ms.nul.hex", p == sentinel ? "" : p, sz);
		line("ms.nul.fclose", "%d", fclose(f));
		free(p);
	}

	p = sentinel;
	sz = (size_t)999;
	f = open_memstream(&p, &sz);
	line("ms.big.open", "%d", f != NULL);
	if (f) {
		char chunk[1000];
		memset(chunk, 'a', sizeof chunk);
		for (i = 0; i < 100; i++)
			fwrite(chunk, 1, sizeof chunk, f);
		line("ms.big.ftell", "%ld", ftell(f));
		line("ms.big.flush", "%d", fflush(f));
		line("ms.big.size", "%zu", sz);
		line("ms.big.first.last", "%c%c", p[0], p[99999]);
		line("ms.big.fclose", "%d", fclose(f));
		line("ms.big.size.final", "%zu", sz);
		free(p);
	}

	errno = 0;
	f = open_memstream(NULL, &sz);
	line("ms.null.open", "%d", f != NULL);
	line("ms.null.errno", "%d", errno);
	if (f)
		fclose(f);

	{
		wchar_t *wp;
		wchar_t wsent[4] = { 0x5a, 0x5a, 0x5a, 0 };
		size_t ws;

		wp = wsent;
		ws = (size_t)999;
		f = open_wmemstream(&wp, &ws);
		line("wms.open", "%d", f != NULL);
		line("wms.open.ptr.kept", "%d", wp == wsent);
		line("wms.open.size.kept", "%d", ws == (size_t)999);
		if (f) {
			line("wms.fwide", "%d", fwide(f, 0));
			n = fputws(L"hi", f);
			line("wms.putws", "%zu", n);
			line("wms.ftell", "%ld", ftell(f));
			line("wms.flush", "%d", fflush(f));
			line("wms.size", "%zu", ws);
			line("wms.w0", "%x", (unsigned)wp[0]);
			line("wms.w1", "%x", (unsigned)wp[1]);
			line("wms.w2", "%x", (unsigned)wp[2]);
			line("wms.nul", "%d", wp[ws] == 0);
			line("wms.putwc", "%d", fputwc(0x263a, f));
			line("wms.flush2", "%d", fflush(f));
			line("wms.size2", "%zu", ws);
			line("wms.w2b", "%x", (unsigned)wp[2]);
			line("wms.fseek", "%d", fseek(f, 0, SEEK_SET));
			line("wms.ftell.seek", "%ld", ftell(f));
			line("wms.getwc", "%x", (unsigned)fgetwc(f));
			line("wms.fclose", "%d", fclose(f));
			line("wms.size.final", "%zu", ws);
			free(wp);
		}
	}
}

/* ---------------- funopen ---------------- */

struct fcookie {
	unsigned char data[512];
	size_t len, pos;
	int rcount, wcount, scount, ccount;
	int rfail, wfail, sfail;
	int ceof;
	char log[512];
	int logn;
	int wpartial;
};

static void
fc_log(struct fcookie *c, char op, int n)
{
	int w;

	if (n >= 0)
		w = snprintf(c->log + c->logn, sizeof(c->log) - (size_t)c->logn,
		    "%c%d", op, n);
	else
		w = snprintf(c->log + c->logn, sizeof(c->log) - (size_t)c->logn,
		    "%c", op);
	if (w > 0)
		c->logn += w;
}

static int
fc_read(void *cookie, char *buf, int n)
{
	struct fcookie *c = cookie;

	c->rcount++;
	fc_log(c, 'r', n);
	if (c->rfail) {
		errno = EIO;
		return -1;
	}
	if (c->pos >= c->len)
		return 0;
	if ((size_t)n > c->len - c->pos)
		n = (int)(c->len - c->pos);
	memcpy(buf, c->data + c->pos, (size_t)n);
	c->pos += (size_t)n;
	return n;
}

static int
fc_write(void *cookie, const char *buf, int n)
{
	struct fcookie *c = cookie;

	c->wcount++;
	fc_log(c, 'w', n);
	if (c->wfail) {
		errno = ENOSPC;
		return -1;
	}
	if (c->wpartial > 0 && n > c->wpartial)
		n = c->wpartial;
	if (c->pos + (size_t)n > sizeof c->data)
		n = (int)(sizeof c->data - c->pos);
	memcpy(c->data + c->pos, buf, (size_t)n);
	c->pos += (size_t)n;
	if (c->pos > c->len)
		c->len = c->pos;
	return n;
}

static fpos_t
fc_seek(void *cookie, fpos_t off, int whence)
{
	struct fcookie *c = cookie;

	c->scount++;
	fc_log(c, 's', -1);
	if (c->sfail) {
		errno = ESPIPE;
		return (fpos_t)-1;
	}
	switch (whence) {
	case SEEK_SET: c->pos = (size_t)off; break;
	case SEEK_CUR: c->pos += (size_t)off; break;
	case SEEK_END: c->pos = c->len + (size_t)off; break;
	}
	return (fpos_t)c->pos;
}

static int
fc_close(void *cookie)
{
	struct fcookie *c = cookie;

	c->ccount++;
	fc_log(c, 'c', -1);
	return 0;
}

static void
funopen_section(void)
{
	struct fcookie c;
	FILE *f;
	char dst[64];
	size_t n;
	int i;

	memset(&c, 0, sizeof c);
	for (i = 0; i < 100; i++)
		c.data[i] = (unsigned char)('a' + i % 26);
	c.len = 100;

	f = funopen(&c, fc_read, NULL, fc_seek, fc_close);
	line("fo.ro.open", "%d", f != NULL);
	if (f) {
		line("fo.ro.fwide", "%d", fwide(f, 0));
		n = fread(dst, 1, 10, f);
		line("fo.ro.read10", "%zu", n);
		line_hex("fo.ro.read10.hex", dst, n);
		line("fo.ro.read.rcount", "%d", c.rcount);
		line("fo.ro.ftell", "%ld", ftell(f));
		n = fread(dst, 1, 10, f);
		line("fo.ro.read10b", "%zu", n);
		line("fo.ro.read.rcount2", "%d", c.rcount);
		line("fo.ro.fseek", "%d", fseek(f, 50, SEEK_SET));
		line("fo.ro.fseek.scount", "%d", c.scount);
		line("fo.ro.ftell2", "%ld", ftell(f));
		n = fread(dst, 1, 4, f);
		line("fo.ro.read4", "%zu", n);
		line_hex("fo.ro.read4.hex", dst, n);
		line("fo.ro.fseek.end", "%d", fseek(f, -5, SEEK_END));
		line("fo.ro.ftell.end", "%ld", ftell(f));
		n = fread(dst, 1, 10, f);
		line("fo.ro.read.end", "%zu/%d", n, feof(f));
		line("fo.ro.fclose", "%d", fclose(f));
		line("fo.ro.close.ccount", "%d", c.ccount);
		line("fo.ro.log", "%s", c.log);
	}

	memset(&c, 0, sizeof c);
	f = funopen(&c, NULL, fc_write, fc_seek, fc_close);
	line("fo.wo.open", "%d", f != NULL);
	if (f) {
		n = fwrite("0123456789", 1, 10, f);
		line("fo.wo.write10", "%zu", n);
		line("fo.wo.wcount.before.flush", "%d", c.wcount);
		line("fo.wo.ftell", "%ld", ftell(f));
		line("fo.wo.fflush", "%d", fflush(f));
		line("fo.wo.wcount.after.flush", "%d", c.wcount);
		line("fo.wo.fclose", "%d", fclose(f));
		line("fo.wo.wcount.final", "%d", c.wcount);
		line("fo.wo.len", "%zu", c.len);
		line_hex("fo.wo.data", c.data, 12);
		line("fo.wo.log", "%s", c.log);
	}

	memset(&c, 0, sizeof c);
	f = funopen(&c, fc_read, fc_write, fc_seek, fc_close);
	line("fo.rw.open", "%d", f != NULL);
	if (f) {
		line("fo.rw.setvbuf", "%d", setvbuf(f, NULL, _IONBF, 0));
		n = fwrite("WXYZ", 1, 4, f);
		line("fo.rw.write4.unbuf", "%zu/%d", n, c.wcount);
		line("fo.rw.fseek0", "%d", fseek(f, 0, SEEK_SET));
		n = fread(dst, 1, 4, f);
		line("fo.rw.read4", "%zu", n);
		line_hex("fo.rw.read4.hex", dst, n);
		line("fo.rw.rcount", "%d", c.rcount);
		line("fo.rw.fclose", "%d", fclose(f));
	}

	memset(&c, 0, sizeof c);
	c.len = 10;
	f = funopen(&c, fc_read, NULL, NULL, NULL);
	line("fo.noseek.open", "%d", f != NULL);
	if (f) {
		n = fread(dst, 1, 4, f);
		line("fo.noseek.read4", "%zu", n);
		line("fo.noseek.fseek", "%d", fseek(f, 0, SEEK_SET));
		line("fo.noseek.ftell", "%ld", ftell(f));
		line("fo.noseek.fclose", "%d", fclose(f));
	}

	memset(&c, 0, sizeof c);
	c.rfail = 1;
	f = funopen(&c, fc_read, NULL, NULL, NULL);
	line("fo.rfail.open", "%d", f != NULL);
	if (f) {
		errno = 0;
		n = fread(dst, 1, 4, f);
		line("fo.rfail.read", "%zu/%d/%d", n, ferror(f), errno);
		clearerr(f);
		line("fo.rfail.clearerr", "%d", ferror(f));
		c.rfail = 0;
		c.len = 4;
		n = fread(dst, 1, 4, f);
		line("fo.rfail.read.after", "%zu", n);
		fclose(f);
	}

	memset(&c, 0, sizeof c);
	f = funopen(&c, NULL, fc_write, NULL, NULL);
	line("fo.wfail.open", "%d", f != NULL);
	if (f) {
		c.wfail = 1;
		n = fwrite("abc", 1, 3, f);
		line("fo.wfail.write", "%zu/%d", n, ferror(f));
		errno = 0;
		line("fo.wfail.fflush", "%d/%d", fflush(f), errno);
		errno = 0;
		line("fo.wfail.fclose", "%d/%d", fclose(f), errno);
	}

	memset(&c, 0, sizeof c);
	f = funopen(&c, fc_read, NULL, fc_seek, NULL);
	line("fo.sfail.open", "%d", f != NULL);
	if (f) {
		c.sfail = 1;
		line("fo.sfail.fseek", "%d", fseek(f, 0, SEEK_SET));
		line("fo.sfail.ftell", "%ld", ftell(f));
		fclose(f);
	}

	memset(&c, 0, sizeof c);
	c.len = 100;
	f = funopen(&c, fc_read, NULL, NULL, NULL);
	line("fo.buf.open", "%d", f != NULL);
	if (f) {
		line("fo.buf.setvbuf", "%d", setvbuf(f, NULL, _IOFBF, 64));
		n = fread(dst, 1, 10, f);
		line("fo.buf.read10", "%zu/%d", n, c.rcount);
		n = fread(dst, 1, 10, f);
		line("fo.buf.read10b", "%zu/%d", n, c.rcount);
		fclose(f);
	}

	memset(&c, 0, sizeof c);
	f = funopen(&c, NULL, fc_write, NULL, NULL);
	line("fo.wp.open", "%d", f != NULL);
	if (f) {
		c.wpartial = 2;
		n = fwrite("abcdef", 1, 6, f);
		line("fo.wp.write6", "%zu/%d", n, c.wcount);
		line("fo.wp.fflush", "%d", fflush(f));
		line("fo.wp.wcount", "%d", c.wcount);
		line("fo.wp.log", "%s", c.log);
		line("fo.wp.len", "%zu", c.len);
		line_hex("fo.wp.data", c.data, 8);
		line("fo.wp.fclose", "%d", fclose(f));
	}
}

/* ---------------- fgetln / fgetwln ---------------- */

static void
fgetln_section(void)
{
	char buf[256];
	FILE *f;
	char *ln;
	size_t len;

	memset(buf, 0, sizeof buf);
	memcpy(buf, "one\ntwo\nthree", 13);
	f = fmemopen(buf, 13, "r");
	line("fgetln.open", "%d", f != NULL);
	if (f) {
		ln = fgetln(f, &len);
		line("fgetln.l1", "%d", ln != NULL);
		line_hex("fgetln.l1.hex", ln, len);
		ln = fgetln(f, &len);
		line("fgetln.l2", "%d", ln != NULL);
		line_hex("fgetln.l2.hex", ln, len);
		ln = fgetln(f, &len);
		line("fgetln.l3", "%d", ln != NULL);
		line_hex("fgetln.l3.hex", ln, len);
		ln = fgetln(f, &len);
		line("fgetln.l4", "%d", ln != NULL);
		line("fgetln.eof", "%d", feof(f));
		fclose(f);
	}

	memset(buf, 0, sizeof buf);
	memcpy(buf, "a\0b\nc", 5);
	f = fmemopen(buf, 5, "r");
	line("fgetln.nul.open", "%d", f != NULL);
	if (f) {
		ln = fgetln(f, &len);
		line_hex("fgetln.nul.l1", ln, len);
		ln = fgetln(f, &len);
		line_hex("fgetln.nul.l2", ln, len);
		ln = fgetln(f, &len);
		line("fgetln.nul.l3", "%d", ln != NULL);
		fclose(f);
	}

	{
		wchar_t wbuf[64];
		wchar_t *wln;
		size_t wlen;

		memset(wbuf, 0, sizeof wbuf);
		wcscpy(wbuf, L"one\ntwo\nthree");
		f = fmemopen(wbuf, 26, "r");
		line("fgetwln.open", "%d", f != NULL);
		if (f) {
			line("fgetwln.fwide", "%d", fwide(f, 1));
			wln = fgetwln(f, &wlen);
			line("fgetwln.l1", "%d", wln != NULL);
			line("fgetwln.l1.len", "%zu", wlen);
			line("fgetwln.l1.chars", "%x.%x.%x.%x",
			    (unsigned)wln[0], (unsigned)wln[1],
			    (unsigned)wln[2], (unsigned)wln[3]);
			wln = fgetwln(f, &wlen);
			line("fgetwln.l2.len", "%zu", wlen);
			line("fgetwln.l2.chars", "%x.%x.%x.%x",
			    (unsigned)wln[0], (unsigned)wln[1],
			    (unsigned)wln[2], (unsigned)wln[3]);
			wln = fgetwln(f, &wlen);
			line("fgetwln.l3.len", "%zu", wlen);
			wln = fgetwln(f, &wlen);
			line("fgetwln.l4", "%d", wln != NULL);
			fclose(f);
		}
	}
}

/* ---------------- fwide ---------------- */

static void
fwide_section(void)
{
	FILE *f;

	f = tmpfile();
	line("fwide.tmp.open", "%d", f != NULL);
	if (f) {
		line("fwide.before", "%d", fwide(f, 0));
		line("fwide.set1", "%d", fwide(f, 1));
		line("fwide.after1", "%d", fwide(f, 0));
		line("fwide.setneg", "%d", fwide(f, -1));
		line("fwide.putc", "%d", fputc('a', f));
		line("fwide.putwc", "%x", (unsigned)fputwc(L'b', f));
		line("fwide.fclose", "%d", fclose(f));
	}

	f = tmpfile();
	if (f) {
		line("fwide.byte.putc", "%d", fputc('a', f));
		line("fwide.byte.after", "%d", fwide(f, 0));
		line("fwide.byte.set1", "%d", fwide(f, 1));
		line("fwide.byte.putwc", "%x", (unsigned)fputwc(L'b', f));
		fclose(f);
	}
}

/* ---------------- getw / putw ---------------- */

static void
getw_section(void)
{
	unsigned char buf[16];
	FILE *f;
	int v;

	f = tmpfile();
	line("getw.open", "%d", f != NULL);
	if (f) {
		line("getw.put1", "%d", putw(0x12345678, f));
		line("getw.put2", "%d", putw(-2, f));
		line("getw.ftell", "%ld", ftell(f));
		line("getw.fflush", "%d", fflush(f));
		rewind(f);
		v = getw(f);
		line("getw.get1", "%x", (unsigned)v);
		v = getw(f);
		line("getw.get2", "%x", (unsigned)v);
		v = getw(f);
		line("getw.get3", "%x/%d", (unsigned)v, feof(f));
		line("getw.fclose", "%d", fclose(f));
	}

	f = tmpfile();
	if (f) {
		putw(0x01020304, f);
		fflush(f);
		rewind(f);
		memset(buf, 0, sizeof buf);
		fread(buf, 1, 4, f);
		line_hex("getw.bytes", buf, 4);
		fclose(f);
	}
}

/* ---------------- ungetc ---------------- */

static void
ungetc_section(void)
{
	char buf[64], dst[64];
	FILE *f;
	int i, ok = 0, ch;

	memset(buf, 0, sizeof buf);
	memcpy(buf, "abcdef", 6);
	f = fmemopen(buf, 6, "r");
	line("ungetc.open", "%d", f != NULL);
	if (f) {
		for (i = 0; i < 20; i++) {
			if (ungetc('A' + i, f) == EOF)
				break;
			ok++;
		}
		line("ungetc.push.count", "%d", ok);
		memset(dst, 0, sizeof dst);
		{
			size_t n = fread(dst, 1, (size_t)ok + 2, f);
			line("ungetc.read", "%zu", n);
			line_hex("ungetc.read.hex", dst, n);
		}
		line("ungetc.eof.arg", "%d", ungetc(EOF, f));
		ch = fgetc(f);
		line("ungetc.next", "%d", ch);
		fclose(f);
	}

	memset(buf, 0, sizeof buf);
	memcpy(buf, "xy", 2);
	f = fmemopen(buf, 2, "r");
	if (f) {
		ungetc('1', f);
		ungetc('2', f);
		line("ungetc.seek0", "%d", fseek(f, 0, SEEK_SET));
		ch = fgetc(f);
		line("ungetc.after.seek", "%c", ch);
		fclose(f);
	}
}

/* ---------------- setvbuf / setbuf / setbuffer ---------------- */

static void
setvbuf_section(void)
{
	struct fcookie c;
	FILE *f;
	int i;

	memset(&c, 0, sizeof c);
	f = funopen(&c, NULL, fc_write, NULL, NULL);
	line("sv.nbf.open", "%d", f != NULL);
	if (f) {
		line("sv.nbf.setvbuf", "%d", setvbuf(f, NULL, _IONBF, 0));
		for (i = 0; i < 5; i++)
			fwrite("x", 1, 1, f);
		line("sv.nbf.wcount", "%d", c.wcount);
		fclose(f);
	}

	memset(&c, 0, sizeof c);
	f = funopen(&c, NULL, fc_write, NULL, NULL);
	if (f) {
		line("sv.fbf.setvbuf", "%d", setvbuf(f, NULL, _IOFBF, 32));
		for (i = 0; i < 40; i++)
			fwrite("x", 1, 1, f);
		line("sv.fbf.wcount40", "%d", c.wcount);
		fflush(f);
		line("sv.fbf.wcount.flush", "%d", c.wcount);
		fclose(f);
	}

	memset(&c, 0, sizeof c);
	f = funopen(&c, NULL, fc_write, NULL, NULL);
	if (f) {
		line("sv.lbf.setvbuf", "%d", setvbuf(f, NULL, _IOLBF, 0));
		fwrite("abc", 1, 3, f);
		line("sv.lbf.wcount.abc", "%d", c.wcount);
		fwrite("\n", 1, 1, f);
		line("sv.lbf.wcount.nl", "%d", c.wcount);
		fwrite("de\nf", 1, 4, f);
		line("sv.lbf.wcount.more", "%d", c.wcount);
		fclose(f);
	}

	f = tmpfile();
	if (f) {
		line("sv.setbuf", "%d", ({ setbuf(f, NULL); 0; }));
		line("sv.setbuf.ftell", "%ld", ftell(f));
		fclose(f);
	}

	f = tmpfile();
	if (f) {
		line("sv.setvbuf.after.io", "%d", ({ fputc('a', f); setvbuf(f, NULL, _IOFBF, 16); }));
		fclose(f);
	}
}

/* ---------------- fpurge ---------------- */

static void
fpurge_section(void)
{
	char buf[64];
	FILE *f;
	int a, b;

	memset(buf, 0, sizeof buf);
	memcpy(buf, "0123456789", 10);
	f = fmemopen(buf, 10, "r");
	line("fpurge.open", "%d", f != NULL);
	if (f) {
		a = fgetc(f);
		line("fpurge.getc", "%c", a);
		line("fpurge.ftell.before", "%ld", ftell(f));
		line("fpurge.rc", "%d", fpurge(f));
		line("fpurge.ftell.after", "%ld", ftell(f));
		b = fgetc(f);
		line("fpurge.getc.after", "%c", b);
		fclose(f);
	}
}

/* ---------------- fparseln ---------------- */

static void
fparseln_section(void)
{
	char buf[128];
	FILE *f;
	char *ln;
	size_t len;
	size_t lineno;
	int i;

	memset(buf, 0, sizeof buf);
	memcpy(buf, "alpha\nbe\\\nta\ngamma\0delta\n", 25);
	f = fmemopen(buf, 25, "r");
	line("fparseln.open", "%d", f != NULL);
	if (f) {
		for (i = 0; i < 6; i++) {
			char nm[64];

			lineno = (size_t)-1;
			ln = fparseln(f, &len, &lineno, NULL, 0);
			if (ln == NULL) {
				snprintf(nm, sizeof nm, "fparseln.null%d", i);
				line(nm, "%d/%zu", i, lineno);
				break;
			}
			snprintf(nm, sizeof nm, "fparseln.line%d", i);
			line(nm, "%d:%zu:%zu", i, len, lineno);
			line_hex_i("fparseln.hex", i, ln, len);
			free(ln);
		}
		line("fparseln.eof", "%d", feof(f));
		fclose(f);
	}

	memset(buf, 0, sizeof buf);
	memcpy(buf, "a|b\\|c\nd\n", 9);
	f = fmemopen(buf, 9, "r");
	if (f) {
		lineno = (size_t)-1;
		ln = fparseln(f, &len, &lineno, "|", 0);
		line("fparseln.sep.null", "%d", ln == NULL);
		if (ln) {
			line_hex("fparseln.sep.hex", ln, len);
			free(ln);
		}
		ln = fparseln(f, &len, &lineno, "|", 0);
		line_hex("fparseln.sep2.hex", ln, len);
		free(ln);
		fclose(f);
	}
}

/* ---------------- asprintf family / snprintf ---------------- */

static void
printf_section(void)
{
	char *p;
	char buf[64];
	int r;
	size_t big = 100000;

	p = NULL;
	r = asprintf(&p, "%s-%d-%c", "abc", 42, 'Z');
	line("as.printf.rc", "%d", r);
	line("as.printf.str", "%s", p ? p : "(null)");
	line("as.printf.len", "%zu", p ? strlen(p) : 0);
	free(p);

	p = NULL;
	{
		char *bigstr = malloc(big + 1);
		memset(bigstr, 'q', big);
		bigstr[big] = 0;
		r = asprintf(&p, "%s", bigstr);
		line("as.big.rc", "%d", r);
		line("as.big.len", "%zu", p ? strlen(p) : 0);
		line("as.big.ends", "%c%c", p ? p[0] : '?', p ? p[big - 1] : '?');
		free(bigstr);
		free(p);
	}

	r = snprintf(NULL, 0, "%s", "abcdef");
	line("sn.null0", "%d", r);
	memset(buf, 'Z', sizeof buf);
	r = snprintf(buf, 5, "%s", "abcdef");
	line("sn.trunc.rc", "%d", r);
	line_hex("sn.trunc.hex", buf, 8);
	r = snprintf(buf, 1, "%s", "abcdef");
	line("sn.one.rc", "%d", r);
	line_hex("sn.one.hex", buf, 4);
	r = snprintf(buf, sizeof buf, "%s", (char *)NULL);
	line("sn.nullstr.rc", "%d", r);
	line("sn.nullstr.str", "%s", buf);
	r = snprintf(buf, sizeof buf, "%2$d-%1$d", 7, 9);
	line("sn.pos.rc", "%d", r);
	line("sn.pos.str", "%s", buf);
	r = snprintf(buf, sizeof buf, "%5.2f|%+05d|%-6s|", 3.14159, 42, "ab");
	line("sn.fmt.rc", "%d", r);
	line("sn.fmt.str", "%s", buf);
	r = snprintf(buf, sizeof buf, "%c", 0);
	line("sn.nulc.rc", "%d", r);
	line_hex("sn.nulc.hex", buf, 3);
	errno = EINVAL;
	r = snprintf(buf, sizeof buf, "%m");
	line("sn.percentm.rc", "%d", r);
	line("sn.percentm.str", "%s", buf);
	r = snprintf(buf, sizeof buf, "%n", &r);
	line("sn.percentn", "%d", r);
	r = snprintf(buf, sizeof buf, "%hhd|%hd|%ld|%lld|%jd|%zd", 300, 70000,
	    123456789L, 1234567890123LL, (intmax_t)-5, (size_t)-1);
	line("sn.intlen.rc", "%d", r);
	r = snprintf(buf, sizeof buf, "%ls|%lc", L"wide", (wint_t)0x41);
	line("sn.wide.rc", "%d", r);
	line("sn.wide.str", "%s", buf);
	r = snprintf(buf, sizeof buf, "%ls", L"\x263a");
	line("sn.wide.nonascii.rc", "%d", r);
	line_hex("sn.wide.nonascii.hex", buf, 6);
	r = swprintf((wchar_t *)buf, 16, L"%d-%ls", 7, L"x");
	line("sw.printf.rc", "%d", r);
	line("sw.printf.w0", "%x", (unsigned)((wchar_t *)buf)[0]);
	line("sw.printf.w2", "%x", (unsigned)((wchar_t *)buf)[2]);
}

/* ---------------- tmpfile / freopen ---------------- */

static void
tmpfile_section(void)
{
	FILE *f;
	char buf[32];
	char dst[32];
	size_t n;

	f = tmpfile();
	line("tmp.open", "%d", f != NULL);
	if (f) {
		n = fwrite("hello", 1, 5, f);
		line("tmp.write", "%zu", n);
		rewind(f);
		n = fread(dst, 1, sizeof dst, f);
		line("tmp.read", "%zu", n);
		line_hex("tmp.read.hex", dst, n);
		line("tmp.fileno", "%d", fileno(f) >= 0);
		line("tmp.fclose", "%d", fclose(f));
	}

	unlink("/tmp/C101-probe.tmp");
	f = fopen("/tmp/C101-probe.tmp", "w");
	line("freopen.fopen", "%d", f != NULL);
	if (f)
		f = freopen("/tmp/C101-probe.tmp", "w+", f);
	line("freopen.open", "%d", f != NULL);
	if (f) {
		fwrite("reopened", 1, 8, f);
		rewind(f);
		n = fread(dst, 1, sizeof dst, f);
		line("freopen.read", "%zu", n);
		line_hex("freopen.read.hex", dst, n);
		line("freopen.fclose", "%d", fclose(f));
	}
	unlink("/tmp/C101-probe.tmp");

	f = tmpfile();
	if (f) {
		int fd = fileno(f);
		memset(buf, 0, sizeof buf);
		fwrite("abc", 1, 3, f);
		fflush(f);
		lseek(fd, 0, SEEK_SET);
		n = read(fd, buf, 3);
		line("tmp.fd.read", "%zu", n);
		line_hex("tmp.fd.hex", buf, n);
		fclose(f);
	}
}

int
main(int argc, char **argv)
{
	int check = argc >= 3 && strcmp(argv[1], "--check") == 0;
	int n = 0, matched = 0, nvar = 0, diffs = 0, i;

	if (check)
		load_variants(argc >= 4 ? argv[3] : NULL);
	fmemopen_section();
	memstream_section();
	funopen_section();
	fgetln_section();
	fwide_section();
	getw_section();
	ungetc_section();
	setvbuf_section();
	fpurge_section();
	fparseln_section();
	printf_section();
	tmpfile_section();

	if (!check) {
		for (i = 0; i < nemitted; i++)
			printf("%s=%s\n", emitted[i].name, emitted[i].val);
		return 0;
	}
	{
		FILE *f = fopen(argv[2], "r");
		char buf[1024];

		if (!f) {
			fprintf(stderr, "C101: cannot open golden %s\n", argv[2]);
			return 2;
		}
		while (fgets(buf, sizeof(buf), f)) {
			char *eq;
			int j, found = 0;

			buf[strcspn(buf, "\r\n")] = 0;
			if (buf[0] == 0 || buf[0] == '#')
				continue;
			eq = strchr(buf, '=');
			if (!eq)
				continue;
			*eq = 0;
			n++;
			for (i = 0; i < nemitted; i++) {
				if (strcmp(emitted[i].name, buf) != 0)
					continue;
				found = 1;
				if (strcmp(emitted[i].val, eq + 1) == 0)
					matched++;
				else {
					for (j = 0; j < nvariants; j++) {
						if (strcmp(variants[j].name, buf) == 0 &&
						    strcmp(variants[j].val, emitted[i].val) == 0) {
							nvar++;
							break;
						}
					}
					if (j == nvariants) {
						diffs++;
						printf("C101-DIFF %s host=%s guest=%s\n",
						    buf, eq + 1, emitted[i].val);
					}
				}
				break;
			}
			if (!found) {
				diffs++;
				printf("C101-DIFF %s host=%s guest=(missing)\n",
				    buf, eq + 1);
			}
		}
		fclose(f);
	}
	printf("C101-CHECK %s n=%d matched=%d variants=%d diffs=%d\n",
	    diffs == 0 ? "PASS" : "FAIL", n, matched, nvar, diffs);
	return diffs == 0 ? 0 : 1;
}
