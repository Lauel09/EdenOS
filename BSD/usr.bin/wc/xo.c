/*-
 * X1 port note: minimal libxo text-style backend for Apple's wc.  Only the
 * calls made by text_cmds/wc are implemented.  libxo's XO_STYLE_TEXT renders
 * an xo_emit field "{:name/printf-format/encoding}" as the printf-format of
 * the following argument; literal text is copied verbatim.  This is the
 * behaviour the Apple tool relies on for its %7ju-aligned columns.
 * Apple: text_cmds/wc; SDK: no libxo/xo.h.
 */

#include <err.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "libxo/xo.h"

struct xo_handle {
	FILE *fp;
};

static struct xo_handle xo_stdout = { NULL };

int
xo_parse_args(int argc, char **argv)
{
	(void)argv;
	return (argc);
}

xo_handle_t *
xo_create_to_file(FILE *fp, int style, int flags)
{
	(void)style;
	(void)flags;
	xo_stdout.fp = fp;
	return (&xo_stdout);
}

void xo_open_container(const char *n) { (void)n; }
void xo_close_container(const char *n) { (void)n; }
void xo_open_list(const char *n) { (void)n; }
void xo_close_list(const char *n) { (void)n; }
void xo_open_instance(const char *n) { (void)n; }
void xo_close_instance(const char *n) { (void)n; }

void
xo_emit_h(xo_handle_t *h, const char *fmt, ...)
{
	FILE *fp = (h && h->fp) ? h->fp : stdout;
	va_list ap;
	const char *p = fmt;
	char lit[256];
	size_t litlen = 0;

	va_start(ap, fmt);
	while (*p) {
		if (p[0] == '{' && p[1] == ':') {
			const char *s1 = strchr(p + 2, '/');
			const char *end = s1 ? strchr(s1 + 1, '}') : NULL;
			const char *s2 = s1 ? strchr(s1 + 1, '/') : NULL;
			const char *fend;
			char pf[64];
			int n;
			if (!end) {
				lit[litlen++] = *p++;
				continue;
			}
			if (litlen) {
				fwrite(lit, 1, litlen, fp);
				litlen = 0;
			}
			if (s2 && s2 < end)
				fend = s2;
			else
				fend = end;
			n = (int)(fend - s1 - 1);
			if (n < 0 || n >= (int)sizeof(pf) - 1)
				n = 0;
			memcpy(pf, s1 + 1, (size_t)n);
			pf[n] = '\0';
			if (strchr(pf, 's')) {
				const char *v = va_arg(ap, const char *);
				fprintf(fp, pf, v ? v : "");
			} else if (strchr(pf, 'u') || strchr(pf, 'x') ||
			    strchr(pf, 'o')) {
				uintmax_t v = va_arg(ap, uintmax_t);
				fprintf(fp, pf, v);
			} else if (strchr(pf, 'd') || strchr(pf, 'i')) {
				intmax_t v = va_arg(ap, intmax_t);
				fprintf(fp, pf, v);
			} else {
				int v = va_arg(ap, int);
				fprintf(fp, pf, v);
			}
			p = end + 1;
		} else {
			if (litlen + 1 < sizeof(lit))
				lit[litlen++] = *p;
			p++;
		}
	}
	if (litlen)
		fwrite(lit, 1, litlen, fp);
	va_end(ap);
}

int
xo_finish(void)
{
	return (0);
}

void
xo_error(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

void
xo_warn(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	vwarn(fmt, ap);
	va_end(ap);
}

void
xo_warnx(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	vwarnx(fmt, ap);
	va_end(ap);
}

void
xo_err(int code, const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	verr(code, fmt, ap);
	va_end(ap);
}

void
xo_errx(int code, const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	verrx(code, fmt, ap);
	va_end(ap);
}
