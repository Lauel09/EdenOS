/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C116 fprobe: rune I/O (fgetrune/fputrune/fungetrune), putwchar and
 * putwchar_l return values, vdprintf/vdprintf_l to a tmpfile. C locale.
 */
#define _DARWIN_C_SOURCE 1
#include <errno.h>
#include <fcntl.h>
#include <rune.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wchar.h>
#include <xlocale.h>

#include "C116-probe.h"

static int
wrap_vdprintf(int fd, const char *fmt, ...)
{
	va_list ap;
	int r;

	va_start(ap, fmt);
	r = vdprintf(fd, fmt, ap);
	va_end(ap);
	return r;
}

static int
wrap_vdprintf_l(int fd, locale_t loc, const char *fmt, ...)
{
	va_list ap;
	int r;

	va_start(ap, fmt);
	r = vdprintf_l(fd, loc, fmt, ap);
	va_end(ap);
	return r;
}

static void
test_rune_read(void)
{
	FILE *f = tmpfile();
	const unsigned char bytes[] = { 'A', 0xC3, 0xA9, 'Z', 0xFF, 'B' };
	int i;

	if (!f) {
		line("rune.tmpfile", "null");
		return;
	}
	fwrite(bytes, 1, sizeof(bytes), f);
	rewind(f);
	for (i = 0; i < 6; i++) {
		errno = 0;
		line_n("rune.fgetrune%d", i, "%lld/%d/%d",
		    (long long)fgetrune(f), errno, feof(f));
	}
	line("rune.fgetrune_eof", "%lld/%d/%d",
	    (long long)fgetrune(f), errno, feof(f));
	fclose(f);
}

static void
test_rune_write(void)
{
	FILE *f = tmpfile();
	unsigned char buf[16] = { 0 };
	size_t n;
	int a, b, c, ur;
	rune_t r1, r2, r3;

	if (!f) {
		line("runew.tmpfile", "null");
		return;
	}
	a = fputrune(L'A', f);
	b = fputrune(0xE9, f);
	c = fputrune(L'Z', f);
	line("runew.fputrune", "%d/%d/%d", a, b, c);
	fflush(f);
	rewind(f);
	n = fread(buf, 1, sizeof(buf), f);
	line_hex("runew.bytes", buf, n);
	rewind(f);
	r1 = fgetrune(f);
	r2 = fgetrune(f);
	ur = fungetrune(r1, f);
	r3 = fgetrune(f);
	line("runew.ungetrune", "%lld/%lld/%d/%lld",
	    (long long)r1, (long long)r2, ur, (long long)r3);
	fclose(f);
}

static void
test_putwchar(void)
{
	int saved, fd;
	locale_t loc;
	wint_t r1, r2;
	int e1, e2;

	fflush(stdout);
	saved = dup(STDOUT_FILENO);
	fd = open("/dev/null", O_WRONLY);
	if (saved < 0 || fd < 0) {
		line("pw.dup", "fail");
		return;
	}
	dup2(fd, STDOUT_FILENO);
	close(fd);
	clearerr(stdout);
	errno = 0;
	r1 = putwchar(L'A');
	e1 = errno;
	loc = duplocale((locale_t)0);
	errno = 0;
	r2 = putwchar_l(L'B', loc);
	e2 = errno;
	fflush(stdout);
	dup2(saved, STDOUT_FILENO);
	close(saved);
	line("pw.putwchar", "%lld/%d", (long long)r1, e1);
	line("pw.putwchar_l", "%lld/%d", (long long)r2, e2);
	freelocale(loc);
}

static void
test_vdprintf(void)
{
	FILE *f = tmpfile();
	locale_t loc;
	char buf[64] = { 0 };
	ssize_t n;
	int r, fd;

	if (!f) {
		line("vd.tmpfile", "null");
		return;
	}
	fd = fileno(f);
	r = wrap_vdprintf(fd, "n=%d %s %.2f", 42, "hi", 3.5);
	line("vd.vdprintf", "%d", r);
	fflush(f);
	rewind(f);
	n = read(fd, buf, sizeof(buf) - 1);
	if (n < 0)
		n = 0;
	line_str("vd.vdprintf_content", buf);
	loc = duplocale((locale_t)0);
	r = wrap_vdprintf_l(fd, loc, "|%05d|", 7);
	line("vd.vdprintf_l", "%d", r);
	fflush(f);
	n = read(fd, buf, sizeof(buf) - 1);
	if (n < 0)
		n = 0;
	buf[n] = 0;
	line_str("vd.vdprintf_l_content", buf);
	freelocale(loc);
	fclose(f);
	/* dprintf to read-only fd: EBADF shape */
	r = wrap_vdprintf(-1, "x");
	line("vd.badfd", "%d/%d", r, errno);
}

int
main(int argc, char **argv)
{
	test_rune_read();
	test_rune_write();
	test_putwchar();
	test_vdprintf();
	return c116_finish(argc, argv, "C116FP");
}
