/*
 * a14trace.h — A14 temporary WindowServer bring-up trace.
 *
 * Writes one line to stderr (console) and to /tmp/a14ws.log so the wsdraw
 * gate can read the last stage reached even when console routing hides a
 * daemon's stderr.  Remove once WindowServer draws on arm64.
 */
#ifndef A14TRACE_H
#define A14TRACE_H

#include <stdarg.h>
#include <stdio.h>

static inline void a14ws_trace(const char *fmt, ...)
{
	va_list ap;
	FILE *f;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fputc('\n', stderr);
	fflush(stderr);

	f = fopen("/tmp/a14ws.log", "a");
	if (f != NULL) {
		va_start(ap, fmt);
		vfprintf(f, fmt, ap);
		va_end(ap);
		fputc('\n', f);
		fclose(f);
	}
}

#define A14TRACE(...) a14ws_trace(__VA_ARGS__)

#endif /* A14TRACE_H */
