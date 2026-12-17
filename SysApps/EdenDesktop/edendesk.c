/*
 * EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
 * EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
 * Licensed under this file's existing license terms.
 */

/*
 * edendesk - minimal desktop shell for ravynOS (lane A13).
 *
 * Draws directly to /dev/fb (FBIOGTYPE/FBIO_GETLINEWIDTH + mmap, the
 * same interface WindowServer's BSDFramebuffer uses on x86_64):
 * desktop background, menu bar with a Terminal item, and a button
 * with persistent click feedback.  The Terminal item opens a window
 * running an embedded terminal emulator on a pty (posix_openpt) with
 * /bin/zsh (fallback /bin/sh) as the shell.
 *
 * Input comes from /dev/input/event0|1 (evdev): keyboard codes map
 * to ASCII for the pty, absolute pointer events (virtio tablet) are
 * scaled by the queried framebuffer geometry, relative motion is
 * accumulated when no absolute source has been seen (i8042 case).
 * No geometry, address or device is hardcoded: the framebuffer size
 * and stride come from ioctls at runtime on any machine.
 *
 * Host probe: RAVYNDESK_FB_DEV=<file> RAVYNDESK_FB_W/H=<n>
 * RAVYNDESK_ONCE=1 draws one frame into the file and exits 0.
 *
 * Markers on /dev/console (and stderr): DESK-READY, DESK-CLICK <n>,
 * TERM-OPEN, TERM>> <line> (pty output mirrored for gate checks).
 */
#define _DEFAULT_SOURCE 1
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>
#if defined(__has_include)
# if __has_include(<sys/fbio.h>)
#  include <sys/fbio.h>
#  define RAVYNDESK_HAVE_FBIO_H 1
# endif
#endif
#ifndef RAVYNDESK_HAVE_FBIO_H
struct fbtype {
	int32_t fb_type, fb_width, fb_height, fb_depth, fb_cmsize, fb_size,
	    fb_widthbytes;
};
#define FBIOGTYPE _IOWR('f', 1, struct fbtype)
#define FBIO_GETLINEWIDTH _IOWR('f', 2, int)
#endif

/* evdev ABI (Kernel/xnu/bsd/sys/evdev.h; no SDK header ships it). */
struct ravyn_evdev_event {
	struct timeval time;
	uint16_t type;
	uint16_t code;
	int32_t value;
};
_Static_assert(sizeof(struct ravyn_evdev_event) == 24,
    "evdev_event is 24 bytes on 64-bit (timeval 16 + type/code/value)");
#define REV_SYN 0x00
#define REV_KEY 0x01
#define REV_REL 0x02
#define REV_ABS 0x03
#define REV_SYN_REPORT 0x00
#define REV_REL_X 0x00
#define REV_REL_Y 0x01
#define REV_ABS_X 0x00
#define REV_ABS_Y 0x01
#define REV_BTN_LEFT 0x110

/* Colors (RGB).  Pixels are stored B,G,R,0xFF: the byte order the
 * kernel publishes (v_pixelFormat "BBBB....RRRR", pe_init.c) and
 * EDK2 ramfb GOP reports.  The A13 gate verifies order via PPM. */
#define COL(r, g, b) (((r) << 16) | ((g) << 8) | (b))
#define COL_BG_DESKTOP COL(26, 41, 66)	/* WindowServer default fill */
#define COL_MENUBAR COL(192, 192, 192)
#define COL_BUTTON COL(176, 48, 48)
#define COL_BUTTON_CLICKED COL(46, 139, 46)
#define COL_BUTTON_BORDER COL(240, 240, 240)
#define COL_TEXT_DARK COL(20, 20, 20)
#define COL_TEXT_LIGHT COL(224, 224, 224)
#define COL_TERM_BG COL(16, 16, 16)
#define COL_TERM_TITLE COL(120, 120, 120)
#define COL_CURSOR COL(255, 255, 255)

/* 8x8 bitmap font, glyphs for ASCII 32..126, '#' = on pixel. */
static const char *const font8x8[95][8] = {
{ "        ","        ","        ","        ","        ","        ","        ","        "}, /* space */
{ "   #    ","   #    ","   #    ","   #    ","   #    ","        ","   #    ","        "}, /* ! */
{ " #   #  "," #   #  "," #   #  ","        ","        ","        ","        ","        "}, /* " */
{ " #   #  "," #   #  ","########"," #   #  "," #   #  ","########"," #   #  "," #   #  "}, /* # */
{ "   #    ","  ####  "," #    # "," #      ","  ####  ","     # #"," #    # ","   #    "}, /* $ */
{ " ##  #  ","#  # #  ","    #   ","   #    ","  #  ## "," #  #  #","#  ##  #","       "}, /* % */
{ "  ##    "," #  #   ","#    #  "," # ##   ","# # #   ","#   #   "," #  # # ","  ##  # "}, /* & */
{ " #      "," #      ","        ","        ","        ","        ","        ","        "}, /* ' */
{ "   ##   ","  #     "," #      "," #      "," #      "," #      ","  #     ","   ##   "}, /* ( */
{ "   ##   ","    #   ","    #   ","    #   ","    #   ","    #   ","    #   ","   ##   "}, /* ) */
{ "        ","  #  #  ","   ##   ","########","   ##   ","  #  #  ","        ","        "}, /* * */
{ "        ","   #    ","   #    ","  ####  ","  ####  ","   #    ","   #    ","        "}, /* + */
{ "        ","        ","        ","        ","        ","   #    ","   #    ","  #     "}, /* , */
{ "        ","        ","        ","  ####  ","  ####  ","        ","        ","        "}, /* - */
{ "        ","        ","        ","        ","        ","        ","   ##   ","   ##   "}, /* . */
{ "      # ","      # ","     #  ","    #   ","   #    ","  #     "," #      ","#       "}, /* / */
{ "  ####  "," #    # "," #   ## "," #  # # "," # #  # "," ##   # "," #    # ","  ####  "}, /* 0 */
{ "   #    ","  ##    "," # #    ","   #    ","   #    ","   #    ","   #    ","  ####  "}, /* 1 */
{ "  ####  "," #    # ","      # ","     #  ","    #   ","   #    ","  #     "," ###### "}, /* 2 */
{ "  ####  "," #    # ","      # ","  ##### ","      # ","      # "," #    # ","  ####  "}, /* 3 */
{ "   ##   ","  # #   "," #  #   ","#  #    ","########","    #   ","    #   ","    #   "}, /* 4 */
{ " ###### ","#       ","#       "," #####  ","      # ","      # ","#    # "," #####  "}, /* 5 */
{ "  ####  "," #    # ","#       ","# ##### ","# #   # ","#     # "," #    # ","  ####  "}, /* 6 */
{ " ###### ","      # ","     #  ","    #   ","   #    ","   #    ","   #    ","   #    "}, /* 7 */
{ "  ####  "," #    # "," #    # ","  ####  "," #    # "," #    # "," #    # ","  ####  "}, /* 8 */
{ "  ####  "," #    # "," #    # ","  ######","      # ","     #  "," #  #   ","  ####  "}, /* 9 */
{ "        ","        ","   #    ","        ","        ","   #    ","        ","        "}, /* : */
{ "        ","        ","   #    ","        ","        ","   #    ","        ","  #     "}, /* ; */
{ "        ","   #    ","  #     "," #      "," #      ","  #     ","   #    ","        "}, /* < */
{ "        ","        ","  ####  ","        ","  ####  ","        ","        ","        "}, /* = */
{ "        ","   #    ","    #   ","     #  ","     #  ","    #   ","   #    ","        "}, /* > */
{ "  ####  "," #    # ","      # ","     ## ","    #   ","        ","   #    ","        "}, /* ? */
{ "  ####  "," #    # ","#  ## # ","# #  # #","# #  # #","#    #  "," ####   ","#  #### "}, /* @ */
{ "   ##   ","  #  #  "," #    # "," #    # "," ########"," #    # "," #    # "," #    # "}, /* A */
{ " #####  "," #    # "," #    # "," #####  "," #    # "," #    # "," #    # "," #####  "}, /* B */
{ "  ####  "," #    # "," #      "," #      "," #      "," #      "," #    # ","  ####  "}, /* C */
{ " #####  "," #    # "," #    # "," #    # "," #    # "," #    # "," #    # "," #####  "}, /* D */
{ " ###### "," #      "," #      "," #####  "," #      "," #      "," #      "," ###### "}, /* E */
{ " ###### "," #      "," #      "," #####  "," #      "," #      "," #      "," #      "}, /* F */
{ "  ####  "," #    # "," #      "," #  ### "," #    # "," #    # "," #    # ","  ####  "}, /* G */
{ " #    # "," #    # "," #    # "," ########"," #    # "," #    # "," #    # "," #    # "}, /* H */
{ "  ####  ","   #    ","   #    ","   #    ","   #    ","   #    ","   #    ","  ####  "}, /* I */
{ "    ####","      # ","      # ","      # ","      # ","      # ","#     # "," ####   "}, /* J */
{ " #    # "," #   #  "," #  #   "," #####  "," #  #   "," #   #  "," #    # "," #    # "}, /* K */
{ " #      "," #      "," #      "," #      "," #      "," #      "," #      "," ###### "}, /* L */
{ " #    # "," ##  ## "," # ## # "," # ## # "," #    # "," #    # "," #    # "," #    # "}, /* M */
{ " #    # "," ##   # "," # #  # "," #  # # "," #   ## "," #    # "," #    # "," #    # "}, /* N */
{ "  ####  "," #    # "," #    # "," #    # "," #    # "," #    # "," #    # ","  ####  "}, /* O */
{ " #####  "," #    # "," #    # "," #####  "," #      "," #      "," #      "," #      "}, /* P */
{ "  ####  "," #    # "," #    # "," #    # "," #    # "," #  # # "," #   ## ","  ##### "}, /* Q */
{ " #####  "," #    # "," #    # "," #####  "," #  #   "," #   #  "," #    # "," #    # "}, /* R */
{ "  ##### "," #      "," #      ","  ####  ","      # ","      # "," #    # "," ####   "}, /* S */
{ "########","   #    ","   #    ","   #    ","   #    ","   #    ","   #    ","   #    "}, /* T */
{ " #    # "," #    # "," #    # "," #    # "," #    # "," #    # "," #    # ","  ####  "}, /* U */
{ " #    # "," #    # "," #    # "," #    # "," #    # ","  #  #  ","  #  #  ","   ##   "}, /* V */
{ " #    # "," #    # "," #    # "," #    # "," # ## # "," # ## # "," #    # "," #    # "}, /* W */
{ " #    # "," #    # ","  #  #  ","   ##   ","   ##   ","  #  #  "," #    # "," #    # "}, /* X */
{ " #    # "," #    # ","  #  #  ","   ##   ","   #    ","   #    ","   #    ","   #    "}, /* Y */
{ " ###### ","      # ","     #  ","    #   ","   #    ","  #     "," #      "," ###### "}, /* Z */
{ "  ####  ","  #     ","  #     ","  #     ","  #     ","  #     ","  #     ","  ####  "}, /* [ */
{ "#       "," #      ","  #     ","   #    ","    #   ","     #  ","      # ","      # "}, /* backslash */
{ " ####   ","    #   ","    #   ","    #   ","    #   ","    #   ","    #   "," ####   "}, /* ] */
{ "   #    ","  # #   "," #   #  ","        ","        ","        ","        ","        "}, /* ^ */
{ "        ","        ","        ","        ","        ","        ","        ","  ####  "}, /* _ */
{ " #      ","  #     ","        ","        ","        ","        ","        ","        "}, /* ` */
{ "        ","        ","  ####  ","     #  ","  ##### "," #    # "," #    # ","  ##### "}, /* a */
{ " #      "," #      "," #####  "," #   #  "," #   #  "," #   #  "," #####  ","        "}, /* b */
{ "        ","        ","  ####  "," #      "," #      "," #      "," #    # ","  ####  "}, /* c */
{ "     #  ","     #  ","  ####  "," #   #  "," #   #  "," #   #  ","  ####  ","     #  "}, /* d */
{ "        ","        ","  ####  "," #    # "," ###### "," #      "," #      ","  ####  "}, /* e */
{ "   ##   ","  # #   "," #      "," #####  "," #      "," #      "," #      "," #      "}, /* f */
{ "        ","        ","  ####  "," #    # "," #    # ","  ##### ","     #  ","  ####  "}, /* g */
{ " #      "," #      "," #  ##  "," #   #  "," #   #  "," #   #  "," #   #  "," #    # "}, /* h */
{ "  #     ","        ","  ##    ","  #     ","  #     ","  #     ","  #     ","  ###   "}, /* i */
{ "     #  ","        ","     #  ","     #  ","     #  ","     #  ","#    #  "," ##     "}, /* j */
{ " #      "," #      "," #  #   "," # #    "," ##     "," # #    "," #  #   "," #   #  "}, /* k */
{ "  #     ","  #     ","  ##    ","  #     ","  #     ","  #     ","  #     ","  ###   "}, /* l */
{ "        ","        "," ## # ##"," #  #  #"," #  #  #"," #  #  #"," #  #  #"," #  #  #"}, /* m */
{ "        ","        "," #  ##  "," #   #  "," #   #  "," #   #  "," #   #  "," #   #  "}, /* n */
{ "        ","        ","  ####  "," #    # "," #    # "," #    # "," #    # ","  ####  "}, /* o */
{ "        ","        "," #####  "," #   #  "," #   #  "," #####  "," #      "," #      "}, /* p */
{ "        ","        ","  ####  "," #   #  "," #   #  ","  ##### ","     #  ","    ##  "}, /* q */
{ "        ","        "," #  ##  "," #   #  "," #      "," #      "," #      "," #      "}, /* r */
{ "        ","        ","  ####  "," #      ","  ####  ","     #  "," #    # "," ####   "}, /* s */
{ "  #     ","  #     ","  ###   ","  #     ","  #     ","  #     ","  #  #  ","   ##   "}, /* t */
{ "        ","        "," #    # "," #    # "," #    # "," #    # "," #  # # ","  ####  "}, /* u */
{ "        ","        "," #    # "," #    # "," #    # ","  #  #  ","  #  #  ","   ##   "}, /* v */
{ "        ","        "," #    # "," #    # "," # ## # "," # ## # "," #    # "," #    # "}, /* w */
{ "        ","        "," #    # ","  #  #  ","   ##   ","  #  #  "," #    # "," #    # "}, /* x */
{ "        ","        "," #    # "," #    # ","  ####  ","     #  ","     #  ","  ###   "}, /* y */
{ "        ","        "," ###### ","     #  ","    #   ","   #    ","  #     "," ###### "}, /* z */
{ "   ##   ","  #     ","  #     "," ##     ","  #     ","  #     ","  #     ","   ##   "}, /* { */
{ "   #    ","   #    ","   #    ","   #    ","   #    ","   #    ","   #    ","   #    "}, /* | */
{ "   ##   ","    #   ","    #   ","  ##    ","    #   ","    #   ","    #   ","   ##   "}, /* } */
{ "        ","        ","        "," ##  ## ","#  ##  #","        ","        ","        "}, /* ~ */
};

static int logfd = -1;

static void
desk_log(const char *fmt, ...)
{
	char buf[1024];
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	if (n < 0)
		return;
	if (logfd >= 0) {
		ssize_t ignored = write(logfd, buf, (size_t)n);
		(void)ignored;
	}
	fprintf(stderr, "%s", buf);
	fflush(stderr);
}

/* Framebuffer state. */
static int fb_fd = -1;
static int fb_is_file;
static volatile uint8_t *fb_mem;	/* mmap (device) */
static uint8_t *back;			/* malloc'd backbuffer */
static int fb_w, fb_h, fb_stride;	/* stride in bytes */
static size_t fb_size;

static void
px(int x, int y, uint32_t rgb)
{
	uint8_t *p;

	if (x < 0 || y < 0 || x >= fb_w || y >= fb_h)
		return;
	p = back + (size_t)y * (size_t)fb_stride + (size_t)x * 4;
	p[0] = (uint8_t)(rgb & 0xff);		/* B */
	p[1] = (uint8_t)((rgb >> 8) & 0xff);	/* G */
	p[2] = (uint8_t)((rgb >> 16) & 0xff);	/* R */
	p[3] = 0xff;
}

static void
fill_rect(int x, int y, int w, int h, uint32_t rgb)
{
	int xx, yy;

	for (yy = y; yy < y + h; yy++)
		for (xx = x; xx < x + w; xx++)
			px(xx, yy, rgb);
}

static void
draw_glyph(int x, int y, int scale, unsigned char c, uint32_t rgb)
{
	int gx, gy, sx, sy;
	const char *const *glyph;

	if (c < 32 || c > 126)
		c = '?';
	glyph = font8x8[c - 32];
	for (gy = 0; gy < 8; gy++)
		for (gx = 0; gx < 8; gx++) {
			if (glyph[gy][gx] != '#')
				continue;
			for (sy = 0; sy < scale; sy++)
				for (sx = 0; sx < scale; sx++)
					px(x + gx * scale + sx,
					    y + gy * scale + sy, rgb);
		}
}

static int
text_width(const char *s, int scale)
{
	return (int)strlen(s) * 8 * scale;
}

static void
draw_text(int x, int y, const char *s, int scale, uint32_t rgb)
{
	int cx = x;

	while (*s) {
		draw_glyph(cx, y, scale, (unsigned char)*s, rgb);
		cx += 8 * scale;
		s++;
	}
}

static void
present(void)
{
	if (fb_is_file) {
		if (lseek(fb_fd, 0, SEEK_SET) < 0)
			return;
		ssize_t ignored = write(fb_fd, back, fb_size);
		(void)ignored;
	} else {
		memcpy((void *)fb_mem, back, fb_size);
	}
}

/* Layout in fractions of the queried geometry (resolution-free). */
static int menu_h(void) { return fb_h * 35 / 1000; }
static int term_menu_x0(void) { return fb_w * 100 / 1000; }
static int term_menu_x1(void) { return fb_w * 210 / 1000; }
static void button_rect(int *x, int *y, int *w, int *h)
{
	*w = fb_w * 180 / 1000;
	*h = fb_h * 90 / 1000;
	if (*w < 120)
		*w = 120;
	if (*h < 36)
		*h = 36;
	*x = (fb_w - *w) / 2;
	*y = fb_h * 55 / 100 - *h / 2;
}
static void term_rect(int *x, int *y, int *w, int *h)
{
	*x = fb_w * 150 / 1000;
	*y = fb_h * 150 / 1000;
	*w = fb_w * 700 / 1000;
	*h = fb_h * 700 / 1000;
}

static int button_clicks;
static int pointer_x, pointer_y;
static int pointer_abs_seen;
static int abs_xval, abs_yval;

/* Terminal state. */
static int term_open;
static int pty_master = -1;
static pid_t term_pid = -1;
static int term_cols, term_rows, term_cx, term_cy;
static char *term_grid;		/* rows*cols, ' ' filled */
static char mirror_line[512];
static int mirror_len;
static int term_esc_state;	/* 0 normal, 1 esc, 2 csi */
static char csi_params[32];
static int csi_len;

static void
term_scroll(void)
{
	size_t rowlen = (size_t)term_cols;

	if (term_rows <= 0 || term_cols <= 0)
		return;
	memmove(term_grid, term_grid + rowlen,
	    (size_t)(term_rows - 1) * rowlen);
	memset(term_grid + (size_t)(term_rows - 1) * rowlen, ' ', rowlen);
	if (term_cy > 0)
		term_cy--;
}

static void
term_putc(char c)
{
	if (term_cx >= term_cols) {
		term_cx = 0;
		term_cy++;
	}
	if (term_cy >= term_rows)
		term_scroll();
	if (term_cy >= term_rows)
		term_cy = term_rows - 1;
	if (term_cy >= 0 && term_cx >= 0)
		term_grid[(size_t)term_cy * (size_t)term_cols + term_cx] = c;
	term_cx++;
}

static int
csi_param(int idx, int dflt)
{
	int n = 0, cur = -1, have = 0;
	int i;

	for (i = 0; i <= csi_len; i++) {
		char c = (i < csi_len) ? csi_params[i] : ';';

		if (c >= '0' && c <= '9') {
			if (cur < 0)
				cur = 0;
			cur = cur * 10 + (c - '0');
			have = 1;
		} else if (c == ';') {
			if (n == idx)
				return have ? cur : dflt;
			n++;
			cur = -1;
			have = 0;
		}
	}
	return dflt;
}

static void
term_csi(char final)
{
	int n1 = csi_param(0, 1);
	int i;

	switch (final) {
	case 'A':
		term_cy -= n1 < 0 ? 0 : n1;
		if (term_cy < 0)
			term_cy = 0;
		break;
	case 'B':
		term_cy += n1;
		if (term_cy >= term_rows)
			term_cy = term_rows - 1;
		break;
	case 'C':
		term_cx += n1;
		if (term_cx >= term_cols)
			term_cx = term_cols - 1;
		break;
	case 'D':
		term_cx -= n1;
		if (term_cx < 0)
			term_cx = 0;
		break;
	case 'G':
		term_cx = n1 - 1;
		if (term_cx < 0)
			term_cx = 0;
		if (term_cx >= term_cols)
			term_cx = term_cols - 1;
		break;
	case 'H':
	case 'f': {
		int r = csi_param(0, 1), c = csi_param(1, 1);

		term_cy = r - 1;
		term_cx = c - 1;
		if (term_cy < 0)
			term_cy = 0;
		if (term_cx < 0)
			term_cx = 0;
		if (term_cy >= term_rows)
			term_cy = term_rows - 1;
		if (term_cx >= term_cols)
			term_cx = term_cols - 1;
		break;
	}
	case 'J':
		if (n1 == 2 && csi_len > 0 && csi_params[0] == '2')
			memset(term_grid, ' ', (size_t)term_rows *
			    (size_t)term_cols);
		else if (csi_len == 0 || (csi_len == 1 && csi_params[0] == '0')) {
			for (i = term_cy; i < term_rows; i++) {
				int from = (i == term_cy) ? term_cx : 0;
				int j;

				for (j = from; j < term_cols; j++)
					term_grid[(size_t)i *
					    (size_t)term_cols + j] = ' ';
			}
		}
		break;
	case 'K': {
		int mode = (csi_len == 0) ? 0 : (csi_params[0] - '0');
		int from = 0, to = term_cols - 1, j;

		if (mode == 0)
			from = term_cx;
		else if (mode == 1)
			to = term_cx;
		else if (mode == 2) {
			from = 0;
			to = term_cols - 1;
		}
		for (j = from; j <= to && j < term_cols; j++)
			if (j >= 0)
				term_grid[(size_t)term_cy *
				    (size_t)term_cols + j] = ' ';
		break;
	}
	default:
		break;
	}
}

static void
mirror_putc_visible(char c)
{
	if (mirror_len < (int)sizeof(mirror_line) - 2) {
		mirror_line[mirror_len++] = c;
		mirror_line[mirror_len] = '\0';
	}
}

static void
term_feed(const char *buf, ssize_t len)
{
	ssize_t i;

	for (i = 0; i < len; i++) {
		unsigned char c = (unsigned char)buf[i];

		if (term_esc_state == 1) {
			if (c == '[') {
				term_esc_state = 2;
				csi_len = 0;
			} else
				term_esc_state = 0;
			continue;
		}
		if (term_esc_state == 2) {
			if (c >= 0x40 && c <= 0x7e) {
				csi_params[csi_len] = '\0';
				term_csi((char)c);
				term_esc_state = 0;
			} else if (csi_len < (int)sizeof(csi_params) - 1)
				csi_params[csi_len++] = (char)c;
			/* mirror skips escape sequences entirely */
			continue;
		}
		if (c == 0x1b) {
			term_esc_state = 1;
			continue;
		}
		if (c == '\n') {
			term_cy++;
			term_cx = 0;
			if (term_cy >= term_rows)
				term_scroll();
			if (mirror_len > 0 &&
			    mirror_line[mirror_len - 1] == '\r')
				mirror_line[--mirror_len] = '\0';
			if (mirror_len > 0)
				desk_log("TERM>> %s\n", mirror_line);
			mirror_len = 0;
			mirror_line[0] = '\0';
		} else if (c == '\r') {
			term_cx = 0;
			mirror_putc_visible('\r');
		} else if (c == '\b' || c == 0x7f) {
			if (term_cx > 0)
				term_cx--;
		} else if (c == '\t') {
			term_cx = (term_cx / 8 + 1) * 8;
			if (term_cx >= term_cols)
				term_cx = term_cols - 1;
			mirror_putc_visible('\t');
		} else if (c >= 0x20 && c < 0x7f) {
			term_putc((char)c);
			mirror_putc_visible((char)c);
		}
		/* other control chars: dropped from grid and mirror */
	}
}

static void
render(void)
{
	int x, y, w, h, mh, bx, by, bw, bh;
	int scale = 2;
	char label[64];

	fill_rect(0, 0, fb_w, fb_h, COL_BG_DESKTOP);

	/* Menu bar */
	mh = menu_h();
	fill_rect(0, 0, fb_w, mh, COL_MENUBAR);
	draw_text(8, (mh - 16) / 2, "Ravyn", scale, COL_TEXT_DARK);
	draw_text(term_menu_x0() + 4, (mh - 16) / 2, "Terminal", scale,
	    COL_TEXT_DARK);
	draw_text(term_menu_x1() + 16, (mh - 16) / 2, "Desktop", scale,
	    COL_TEXT_DARK);

	/* Button */
	button_rect(&bx, &by, &bw, &bh);
	fill_rect(bx, by, bw, bh,
	    button_clicks > 0 ? COL_BUTTON_CLICKED : COL_BUTTON);
	fill_rect(bx, by, bw, 3, COL_BUTTON_BORDER);
	fill_rect(bx, by + bh - 3, bw, 3, COL_BUTTON_BORDER);
	fill_rect(bx, by, 3, bh, COL_BUTTON_BORDER);
	fill_rect(bx + bw - 3, by, 3, bh, COL_BUTTON_BORDER);
	if (button_clicks > 0)
		snprintf(label, sizeof(label), "Clicked x%d", button_clicks);
	else
		snprintf(label, sizeof(label), "Click Me");
	draw_text(bx + (bw - text_width(label, scale)) / 2,
	    by + (bh - 16) / 2, label, scale, COL_TEXT_LIGHT);

	/* Terminal window */
	if (term_open) {
		term_rect(&x, &y, &w, &h);
		fill_rect(x, y, w, h, COL_TERM_BG);
		fill_rect(x, y, w, 32, COL_TERM_TITLE);
		fill_rect(x, y, w, 3, COL_BUTTON_BORDER);
		draw_text(x + 8, y + 8, "Terminal - zsh", scale,
		    COL_TEXT_DARK);
		fill_rect(x, y, 3, h, COL_BUTTON_BORDER);
		fill_rect(x + w - 3, y, 3, h, COL_BUTTON_BORDER);
		fill_rect(x, y + h - 3, w, 3, COL_BUTTON_BORDER);
		if (term_grid != NULL) {
			int r, c;

			for (r = 0; r < term_rows; r++)
				for (c = 0; c < term_cols; c++) {
					char ch = term_grid[(size_t)r *
					    (size_t)term_cols + c];

					if (ch != ' ')
						draw_glyph(x + 8 + c * 16,
						    y + 40 + r * 16, scale,
						    (unsigned char)ch,
						    COL_TEXT_LIGHT);
				}
			/* blocks cursor */
			fill_rect(x + 8 + term_cx * 16, y + 40 + term_cy * 16,
			    16, 16, COL(80, 80, 80));
		}
	}

	/* Cursor arrow (drawn last, like WindowServer). */
	{
		int cx = pointer_x, cy = pointer_y;
		int i;

		for (i = 0; i < 14; i++) {
			px(cx + i, cy + i / 2, COL_CURSOR);
			if (i > 0)
				px(cx + i / 2, cy + i, COL_CURSOR);
		}
		px(cx, cy, COL_CURSOR);
		px(cx + 1, cy, COL_CURSOR);
		px(cx, cy + 1, COL_CURSOR);
	}
}

static void
update_pointer_pos(void)
{
	if (pointer_abs_seen) {
		pointer_x = abs_xval * fb_w / 32768;
		pointer_y = abs_yval * fb_h / 32768;
	}
	if (pointer_x < 0)
		pointer_x = 0;
	if (pointer_y < 0)
		pointer_y = 0;
	if (pointer_x >= fb_w)
		pointer_x = fb_w - 1;
	if (pointer_y >= fb_h)
		pointer_y = fb_h - 1;
}

/* evdev key code (Linux codes; E0-style values from ps2.c also
 * accepted) -> bytes for the pty.  Returns byte count, 0 = none. */
static int
key_to_bytes(uint16_t code, int shift, char *out)
{
	static const char digits_lo[] = "1234567890";
	static const char digits_hi[] = "!@#$%^&*()";
	static const char row_q[] = "qwertyuiop";
	static const char row_a[] = "asdfghjkl";
	static const char row_z[] = "zxcvbnm";
	char c = 0;

	if (code >= 0x02 && code <= 0x0b) {
		c = shift ? digits_hi[code - 0x02] : digits_lo[code - 0x02];
	} else if (code >= 0x10 && code <= 0x19) {
		c = row_q[code - 0x10];
		if (shift)
			c = (char)(c - 'a' + 'A');
	} else if (code >= 0x1e && code <= 0x26) {
		c = row_a[code - 0x1e];
		if (shift)
			c = (char)(c - 'a' + 'A');
	} else if (code >= 0x2c && code <= 0x32) {
		c = row_z[code - 0x2c];
		if (shift)
			c = (char)(c - 'a' + 'A');
	} else {
		switch (code) {
		case 0x0c: c = shift ? '_' : '-'; break;
		case 0x0d: c = shift ? '+' : '='; break;
		case 0x1a: c = shift ? '{' : '['; break;
		case 0x1b: c = shift ? '}' : ']'; break;
		case 0x27: c = shift ? ':' : ';'; break;
		case 0x28: c = shift ? '"' : '\''; break;
		case 0x29: c = shift ? '~' : '`'; break;
		case 0x2b: c = shift ? '|' : '\\'; break;
		case 0x33: c = shift ? '<' : ','; break;
		case 0x34: c = shift ? '>' : '.'; break;
		case 0x35: c = shift ? '?' : '/'; break;
		case 0x39: c = ' '; break;
		case 0x0e: c = 0x7f; break;
		case 0x0f: c = '\t'; break;
		case 0x1c: c = '\r'; break;
		case 0x01: c = 0x1b; break;
		/* arrows: Linux (virtio) and E0-style (ps2) codes */
		case 0x67: case 0xc8: memcpy(out, "\033[A", 3); return 3;
		case 0x6c: case 0xd0: memcpy(out, "\033[B", 3); return 3;
		case 0x69: case 0xcb: memcpy(out, "\033[D", 3); return 3;
		case 0x6a: case 0xcd: memcpy(out, "\033[C", 3); return 3;
		default: return 0;
		}
	}
	out[0] = c;
	return 1;
}

static int shift_left_down, shift_right_down;
static int open_terminal(void);

static void
handle_click(int x, int y)
{
	int bx, by, bw, bh;

	button_rect(&bx, &by, &bw, &bh);
	if (x >= bx && x < bx + bw && y >= by && y < by + bh) {
		button_clicks++;
		desk_log("DESK-CLICK %d\n", button_clicks);
		return;
	}
	if (x >= term_menu_x0() && x < term_menu_x1() && y < menu_h()) {
		if (!term_open && open_terminal() == 0) {
			term_open = 1;
			desk_log("TERM-OPEN\n");
		} else if (!term_open) {
			desk_log("TERM-FAIL %s\n", strerror(errno));
		}
	}
}

static void
handle_evdev(const struct ravyn_evdev_event *ev)
{
	char bytes[4];
	int n, shift;

	if (ev->type == REV_ABS) {
		if (ev->code == REV_ABS_X) {
			abs_xval = ev->value < 0 ? 0 :
			    (ev->value > 32767 ? 32767 : ev->value);
			pointer_abs_seen = 1;
		} else if (ev->code == REV_ABS_Y) {
			abs_yval = ev->value < 0 ? 0 :
			    (ev->value > 32767 ? 32767 : ev->value);
			pointer_abs_seen = 1;
		}
		update_pointer_pos();
		return;
	}
	if (ev->type == REV_REL) {
		if (!pointer_abs_seen) {
			if (ev->code == REV_REL_X)
				pointer_x += ev->value * 4;
			else if (ev->code == REV_REL_Y)
				pointer_y += ev->value * 4;
			update_pointer_pos();
		}
		return;
	}
	if (ev->type != REV_KEY)
		return;
	if (ev->code == 0x2a)	/* LEFTSHIFT */
		shift_left_down = ev->value != 0;
	else if (ev->code == 0x36)	/* RIGHTSHIFT */
		shift_right_down = ev->value != 0;

	if (ev->code >= REV_BTN_LEFT) {
		if (ev->code == REV_BTN_LEFT && ev->value == 1) {
			update_pointer_pos();
			handle_click(pointer_x, pointer_y);
		}
		return;
	}
	if (ev->value == 0)
		return;		/* key-up: nothing to send */
	shift = shift_left_down || shift_right_down;
	n = key_to_bytes(ev->code, shift, bytes);
	if (n > 0 && term_open && pty_master >= 0) {
		ssize_t ignored = write(pty_master, bytes, (size_t)n);
		(void)ignored;
	}
}

static int
setup_fb(void)
{
	const char *path = getenv("RAVYNDESK_FB_DEV");
	struct fbtype fb;
	int stride = 0;

	if (path == NULL)
		path = "/dev/fb";
	if (strcmp(path, "/dev/fb") != 0) {
		const char *ws = getenv("RAVYNDESK_FB_W");
		const char *hs = getenv("RAVYNDESK_FB_H");

		fb_w = ws ? atoi(ws) : 1280;
		fb_h = hs ? atoi(hs) : 800;
		fb_stride = fb_w * 4;
		fb_size = (size_t)fb_stride * (size_t)fb_h;
		fb_fd = open(path, O_RDWR | O_CREAT, 0644);
		if (fb_fd < 0) {
			desk_log("DESK-FAIL fb file %s: %s\n", path,
			    strerror(errno));
			return -1;
		}
		fb_is_file = 1;
	} else {
		fb_fd = open(path, O_RDWR);
		if (fb_fd < 0) {
			desk_log("DESK-FAIL fb open %s errno=%d (%s); "
			    "ENXIO means no GOP handoff (boot_args.Video zero)\n",
			    path, errno, strerror(errno));
			return -1;
		}
		if (ioctl(fb_fd, FBIOGTYPE, &fb) < 0) {
			desk_log("DESK-FAIL FBIOGTYPE errno=%d (%s)\n", errno,
			    strerror(errno));
			return -1;
		}
		if (ioctl(fb_fd, FBIO_GETLINEWIDTH, &stride) < 0 ||
		    stride <= 0) {
			desk_log("DESK-FAIL FBIO_GETLINEWIDTH errno=%d (%s)\n",
			    errno, strerror(errno));
			return -1;
		}
		fb_w = fb.fb_width;
		fb_h = fb.fb_height;
		fb_stride = stride;
		if (fb.fb_depth != 32) {
			desk_log("DESK-FAIL depth %d (want 32)\n", fb.fb_depth);
			return -1;
		}
		fb_size = (size_t)fb_stride * (size_t)fb_h;
		fb_mem = mmap(NULL, fb_size, PROT_READ | PROT_WRITE,
		    MAP_SHARED, fb_fd, 0);
		if (fb_mem == MAP_FAILED) {
			desk_log("DESK-FAIL fb mmap errno=%d (%s)\n", errno,
			    strerror(errno));
			return -1;
		}
		fb_is_file = 0;
	}
	back = malloc(fb_size);
	if (back == NULL) {
		desk_log("DESK-FAIL backbuffer malloc\n");
		return -1;
	}
	memset(back, 0, fb_size);
	return 0;
}

static void
spawn_shell(int master, const char *slave_name)
{
	int slave;

	/* In the child after fork: become session leader on the slave. */
	setsid();
	slave = open(slave_name, O_RDWR);
	if (slave < 0)
		_exit(127);
	(void)ioctl(slave, TIOCSCTTY, 1);
	if (dup2(slave, 0) < 0 || dup2(slave, 1) < 0 || dup2(slave, 2) < 0)
		_exit(127);
	if (slave > 2)
		close(slave);
	close(master);
	setenv("TERM", "xterm", 1);
	execl("/bin/zsh", "zsh", "-i", (char *)NULL);
	execl("/bin/sh", "sh", (char *)NULL);
	_exit(127);
}

/* Forks the shell on a fresh pty; child branch in spawn_shell(). */
static int
open_terminal(void)
{
	int x, y, w, h;
	int inner_w, inner_h;
	const char *slave_name;
	struct winsize ws;
	pid_t pid;
	int flags;

	if (term_open)
		return 0;
	term_rect(&x, &y, &w, &h);
	inner_w = w - 16;
	inner_h = h - 48;
	term_cols = inner_w / 16;
	term_rows = inner_h / 16;
	if (term_cols < 20)
		term_cols = 20;
	if (term_rows < 5)
		term_rows = 5;
	free(term_grid);
	term_grid = malloc((size_t)term_cols * (size_t)term_rows);
	if (term_grid == NULL)
		return -1;
	memset(term_grid, ' ', (size_t)term_cols * (size_t)term_rows);
	term_cx = term_cy = 0;
	mirror_len = 0;
	mirror_line[0] = '\0';
	term_esc_state = 0;

	pty_master = posix_openpt(O_RDWR | O_NOCTTY);
	if (pty_master < 0)
		return -1;
	if (grantpt(pty_master) != 0 || unlockpt(pty_master) != 0) {
		close(pty_master);
		pty_master = -1;
		return -1;
	}
	slave_name = ptsname(pty_master);
	if (slave_name == NULL) {
		close(pty_master);
		pty_master = -1;
		return -1;
	}
	memset(&ws, 0, sizeof(ws));
	ws.ws_col = (unsigned short)term_cols;
	ws.ws_row = (unsigned short)term_rows;
	(void)ioctl(pty_master, TIOCSWINSZ, &ws);

	/* Copy slave name: ptsname storage is reused by later calls. */
	{
		char name_copy[128];

		snprintf(name_copy, sizeof(name_copy), "%s", slave_name);
		pid = fork();
		if (pid == 0)
			spawn_shell(pty_master, name_copy);
	}
	if (pid < 0) {
		close(pty_master);
		pty_master = -1;
		return -1;
	}
	term_pid = pid;
	flags = fcntl(pty_master, F_GETFL);
	if (flags >= 0)
		(void)fcntl(pty_master, F_SETFL, flags | O_NONBLOCK);
	return 0;
}

int
main(void)
{
	static struct ravyn_evdev_event evbuf[64];
	int ev0 = -1, ev1 = -1;
	int once = getenv("RAVYNDESK_ONCE") != NULL;
	int ready_logged = 0;

	signal(SIGPIPE, SIG_IGN);
	logfd = open("/dev/console", O_WRONLY);
	if (logfd < 0)
		logfd = STDERR_FILENO;

	if (setup_fb() != 0)
		return 2;
	desk_log("DESK-FB %dx%d stride %d file=%d\n", fb_w, fb_h,
	    fb_stride, fb_is_file);
	pointer_x = fb_w / 2;
	pointer_y = fb_h / 2;

	ev0 = open("/dev/input/event0", O_RDONLY | O_NONBLOCK);
	ev1 = open("/dev/input/event1", O_RDONLY | O_NONBLOCK);
	if (ev0 < 0 && ev1 < 0)
		desk_log("DESK-NOINPUT evdev open failed (no producer)\n");
	else
		desk_log("DESK-INPUT event0=%d event1=%d\n", ev0, ev1);

	render();
	present();
	desk_log("DESK-READY\n");
	ready_logged = 1;
	(void)ready_logged;
	if (once) {
		desk_log("HOST-PROBE-OK\n");
		return 0;
	}

	for (;;) {
		struct pollfd pfds[3];
		nfds_t nfds = 0;
		int i, pr;

		if (ev0 >= 0) {
			pfds[nfds].fd = ev0;
			pfds[nfds].events = POLLIN;
			nfds++;
		}
		if (ev1 >= 0) {
			pfds[nfds].fd = ev1;
			pfds[nfds].events = POLLIN;
			nfds++;
		}
		if (term_open && pty_master >= 0) {
			pfds[nfds].fd = pty_master;
			pfds[nfds].events = POLLIN;
			nfds++;
		}
		pr = poll(pfds, nfds, 50);
		if (pr < 0) {
			if (errno == EINTR)
				continue;
			break;
		}
		for (i = 0; i < (int)nfds; i++) {
			ssize_t got;

			if (!(pfds[i].revents & POLLIN))
				continue;
			if (term_open && pfds[i].fd == pty_master) {
				char buf[1024];

				got = read(pty_master, buf, sizeof(buf));
				if (got > 0)
					term_feed(buf, got);
				else if (got == 0 || (got < 0 && errno != EAGAIN &&
				    errno != EWOULDBLOCK)) {
					int status;

					(void)waitpid(term_pid, &status, WNOHANG);
					close(pty_master);
					pty_master = -1;
					term_open = 0;
					term_pid = -1;
					desk_log("TERM-EXIT\n");
				}
				continue;
			}
			/* evdev fd: drain whole records. */
			for (;;) {
				ssize_t j, nrec;

				got = read(pfds[i].fd, evbuf, sizeof(evbuf));
				if (got <= 0)
					break;
				nrec = got / (ssize_t)sizeof(evbuf[0]);
				for (j = 0; j < nrec; j++)
					handle_evdev(&evbuf[j]);
				if (got < (ssize_t)sizeof(evbuf))
					break;
			}
		}
		render();
		present();
	}
	return 0;
}
