/*-
 * X1 port note: Apple's wc (text_cmds) uses libxo text-style output, but the
 * ravynOS SDK has no libxo.  This header declares the small subset the tool
 * uses; xo.c implements text-style formatting identically to libxo's XO_STYLE_TEXT.
 */
#ifndef _X1_LIBXO_XO_H_
#define _X1_LIBXO_XO_H_

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>

typedef struct xo_handle xo_handle_t;

#define XO_STYLE_TEXT 0

int xo_parse_args(int argc, char **argv);
xo_handle_t *xo_create_to_file(FILE *fp, int style, int flags);
void xo_open_container(const char *name);
void xo_close_container(const char *name);
void xo_open_list(const char *name);
void xo_close_list(const char *name);
void xo_open_instance(const char *name);
void xo_close_instance(const char *name);
void xo_emit_h(xo_handle_t *h, const char *fmt, ...);
int xo_finish(void);
void xo_error(const char *fmt, ...);
void xo_warn(const char *fmt, ...);
void xo_warnx(const char *fmt, ...);
void xo_err(int code, const char *fmt, ...);
void xo_errx(int code, const char *fmt, ...);

#endif
