/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C115 stdio probe: unlocked stdio family, flockfile/ftrylockfile/
 * funlockfile, fseeko/ftello, setlinebuf, and the printf_l/scanf_l
 * completions left by C114 (printf_l/vprintf_l/vsprintf_l, plain
 * vprintf/vsprintf/vwprintf/vfwprintf wrappers, scanf_l/vscanf_l and
 * wide stdin EOF forms). stdin checks dup /dev/null onto fd 0 first
 * so the result does not depend on the harness.
 */
#include "C115-probe.h"

#include <errno.h>
#include <fcntl.h>
#include <locale.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wchar.h>
#include <xlocale.h>

static int saved_fd = -1;
static FILE *cap_file;

static void
cap_start(void)
{
	fflush(stdout);
	saved_fd = dup(STDOUT_FILENO);
	cap_file = tmpfile();
	if (saved_fd >= 0 && cap_file != NULL)
		dup2(fileno(cap_file), STDOUT_FILENO);
}

static size_t
cap_end(char *buf, size_t cap)
{
	size_t n = 0;

	fflush(stdout);
	if (saved_fd >= 0) {
		dup2(saved_fd, STDOUT_FILENO);
		close(saved_fd);
		saved_fd = -1;
	}
	if (cap_file != NULL) {
		lseek(fileno(cap_file), 0, SEEK_SET);
		n = fread(buf, 1, cap - 1, cap_file);
		buf[n] = 0;
		fclose(cap_file);
		cap_file = NULL;
	}
	return n;
}

static int
wrap_vprintf_l(locale_t loc, const char *fmt, ...)
{
	va_list ap;
	int r;

	va_start(ap, fmt);
	r = vprintf_l(loc, fmt, ap);
	va_end(ap);
	return r;
}

static int
wrap_vscanf_l(locale_t loc, const char *fmt, ...)
{
	va_list ap;
	int r;

	va_start(ap, fmt);
	r = vscanf_l(loc, fmt, ap);
	va_end(ap);
	return r;
}

static int
wrap_vsprintf(char *out, const char *fmt, ...)
{
	va_list ap;
	int r;

	va_start(ap, fmt);
	r = vsprintf(out, fmt, ap);
	va_end(ap);
	return r;
}

static int
wrap_vsprintf_l(char *out, locale_t loc, const char *fmt, ...)
{
	va_list ap;
	int r;

	va_start(ap, fmt);
	r = vsprintf_l(out, loc, fmt, ap);
	va_end(ap);
	return r;
}

static int
wrap_vprintf(const char *fmt, ...)
{
	va_list ap;
	int r;

	va_start(ap, fmt);
	r = vprintf(fmt, ap);
	va_end(ap);
	return r;
}

static int
wrap_vwprintf_l(locale_t loc, const wchar_t *fmt, ...)
{
	va_list ap;
	int r;

	va_start(ap, fmt);
	r = vwprintf_l(loc, fmt, ap);
	va_end(ap);
	return r;
}

static int
wrap_vwscanf(const wchar_t *fmt, ...)
{
	va_list ap;
	int r;

	va_start(ap, fmt);
	r = vwscanf(fmt, ap);
	va_end(ap);
	return r;
}

static int
wrap_vwprintf(const wchar_t *fmt, ...)
{
	va_list ap;
	int r;

	va_start(ap, fmt);
	r = vwprintf(fmt, ap);
	va_end(ap);
	return r;
}

int
main(int argc, char **argv)
{
	FILE *f;
	char buf[64];
	char cap[128];
	locale_t loc;
	int r, c, n;
	long pos;

	loc = newlocale(LC_ALL_MASK, "C", NULL);

	/* unlocked stdio on a tmpfile */
	f = tmpfile();
	r = fputs("hello\nworld", f);
	fflush(f);
	rewind(f);
	line("u.fputs", "%d", r);
	c = getc_unlocked(f);
	line("u.getc_unlocked", "%c/%d", c, c == 'h');
	r = ungetc('h', f);
	line("u.ungetc", "%c/%d", r, r == 'h');
	c = getc_unlocked(f);
	line("u.getc_unlocked2", "%c", c);
	if (fgets(buf, sizeof buf, f) != NULL)
		line_str("u.fgets", buf);
	r = putc_unlocked('X', f);
	line("u.putc_unlocked", "%c/%d", r, r == 'X');
	r = feof_unlocked(f);
	line("u.feof_unlocked0", "%d/%d", r, ferror_unlocked(f));
	r = fileno_unlocked(f);
	line("u.fileno_unlocked", "%d", r >= 0);
	while (getc_unlocked(f) != EOF)
		;
	r = feof_unlocked(f);
	c = ferror_unlocked(f);
	line("u.feof_unlocked_eof", "%d/%d", r, c);
	clearerr_unlocked(f);
	line("u.clearerr_unlocked", "%d/%d", feof_unlocked(f), ferror_unlocked(f));
	fclose(f);

	/* putchar_unlocked goes to the captured stdout */
	cap_start();
	r = putchar_unlocked('Y');
	cap_end(cap, sizeof cap);
	line("u.putchar_unlocked", "%d/%c/%s", r, r, cap);

	/* flockfile family (stdio lock is recursive per-thread) */
	f = tmpfile();
	flockfile(f);
	line("l.flockfile", "1");
	r = ftrylockfile(f);
	line("l.ftrylockfile_held", "%d", r);
	funlockfile(f);
	r = ftrylockfile(f);
	line("l.ftrylockfile_free", "%d", r);
	if (r == 0)
		funlockfile(f);
	fclose(f);

	/* fseeko/ftello/setlinebuf */
	f = tmpfile();
	fputs("0123456789", f);
	fflush(f);
	r = fseeko(f, 3, SEEK_SET);
	pos = (long)ftello(f);
	line("s.fseeko_set", "%d/%ld", r, pos);
	r = fseeko(f, -2, SEEK_CUR);
	pos = (long)ftello(f);
	line("s.fseeko_cur", "%d/%ld", r, pos);
	errno = 0;
	r = fseeko(f, 0, 99);
	line("s.fseeko_badwhence", "%d/%d", r, errno);
	r = setlinebuf(f);
	line("s.setlinebuf", "%d", r);
	fclose(f);

	/* printf_l direct and through vprintf_l (captured) */
	cap_start();
	r = printf_l(loc, "PL-%d-%s\n", 3, "ab");
	cap_end(cap, sizeof cap);
	line("p.printf_l", "%d/%s", r, esc(cap));
	cap_start();
	r = wrap_vprintf_l(loc, "VPL-%d\n", 4);
	cap_end(cap, sizeof cap);
	line("p.vprintf_l", "%d/%s", r, esc(cap));
	cap_start();
	r = wrap_vprintf("VP-%s\n", "xy");
	cap_end(cap, sizeof cap);
	line("p.vprintf_plain", "%d/%s", r, esc(cap));

	/* sprintf family into buffers */
	r = wrap_vsprintf(buf, "VS-%d", 8);
	line("p.vsprintf_plain", "%d/%s", r, buf);
	r = wrap_vsprintf_l(buf, loc, "VSL-%d", 9);
	line("p.vsprintf_l", "%d/%s", r, buf);

	/* wide printf to captured stdout, raw bytes */
	cap_start();
	r = wrap_vwprintf_l(loc, L"WL-%d\n", 6);
	n = (int)cap_end(cap, sizeof cap);
	line("p.vwprintf_l", "%d/%d", r, n);
	line_hex("p.vwprintf_l.bytes", cap, (size_t)n);
	cap_start();
	r = wrap_vwprintf(L"W-%d\n", 7);
	n = (int)cap_end(cap, sizeof cap);
	line("p.vwprintf_plain", "%d/%d", r, n);
	line_hex("p.vwprintf_plain.bytes", cap, (size_t)n);

	/* stdin EOF forms: scanf_l/vscanf_l/getwchar_l/vwscanf */
	{
		int fd = open("/dev/null", O_RDONLY);

		if (fd >= 0) {
			dup2(fd, STDIN_FILENO);
			close(fd);
		}
	}
	{
		int a = 55;
		char s[16] = "keep";

		r = scanf_l(loc, "%d %15s", &a, s);
		line("c.scanf_l_eof", "%d/%d/%s", r, a, s);
		r = wrap_vscanf_l(loc, "%d", &a);
		line("c.vscanf_l_eof", "%d/%d", r, a);
		r = scanf("%d", &a);
		line("c.scanf_eof", "%d/%d", r, a);
	}
	{
		wint_t wc = getwchar_l(loc);

		line("c.getwchar_l_eof", "%d", wc == WEOF);
	}
	{
		wint_t wc = getwchar();

		line("c.getwchar_eof", "%d", wc == WEOF);
	}
	{
		int a = 66;
		wchar_t ws[16] = L"keep";

		r = fwscanf_l(stdin, loc, L"%d %15ls", &a, ws);
		line("c.fwscanf_l_eof", "%d/%d", r, a);
		r = wrap_vwscanf(L"%d", &a);
		line("c.vwscanf_eof", "%d/%d", r, a);
	}

	return c115_finish(argc, argv, "C115-F");
}
