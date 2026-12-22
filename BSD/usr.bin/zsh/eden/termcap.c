/*
 * EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
 * EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
 * Licensed under this file's existing license terms.
 */

/*
 * termcap.c - minimal built-in termcap library for the ravynOS zsh build.
 *
 * The ravynOS sysroot has no curses/termcap library and no terminfo or
 * /etc/termcap database (libedit only carries no-op stubs).  zsh's ZLE needs
 * a working tgetent()/tgetstr()/tgetnum()/tgetflag()/tgoto()/tputs(), so this
 * provides them over a small table of built-in entries (the terminals seen on
 * a serial console, QEMU and common terminal emulators).  An entry named by
 * $TERMCAP (when it starts with ':') is not supported; unknown names fall
 * back to "dumb" and tgetent returns 0 only for unknown names, like termcap.
 * Linked as libtermcap.a so zsh's configure finds it via --with-term-lib.
 */
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

char PC;
char *UP, *BC;
short ospeed;

static const struct {
	const char *names;	/* |-separated */
	const char *caps;
} tctab[] = {
	{ "vt100|vt100-am|dec vt100",
	  "co#80:li#24:am:xn:bs:cl=\\E[H\\E[J:cm=\\E[%i%d;%dH:ho=\\E[H:"
	  "ce=\\E[K:cd=\\E[J:le=^H:nd=\\E[C:up=\\E[A:do=^J:cr=^M:"
	  "so=\\E[7m:se=\\E[m:us=\\E[4m:ue=\\E[m:md=\\E[1m:mr=\\E[7m:"
	  "mb=\\E[5m:me=\\E[m:sc=\\E7:rc=\\E8:ks=\\E[?1h\\E=:ke=\\E[?1l\\E>:"
	  "ku=\\EOA:kd=\\EOB:kr=\\EOC:kl=\\EOD:kh=\\E[H:"
	  "LE=\\E[%dD:RI=\\E[%dC:UP=\\E[%dA:DO=\\E[%dB:" },
	{ "ansi|ansi-generic|ansi/pc-term compatible",
	  "co#80:li#25:am:bs:cl=\\E[H\\E[J:cm=\\E[%i%d;%dH:ho=\\E[H:"
	  "ce=\\E[K:cd=\\E[J:le=^H:nd=\\E[C:up=\\E[A:do=\\E[B:cr=^M:"
	  "so=\\E[7m:se=\\E[m:us=\\E[4m:ue=\\E[m:md=\\E[1m:me=\\E[m:"
	  "ku=\\E[A:kd=\\E[B:kr=\\E[C:kl=\\E[D:kh=\\E[H:"
	  "LE=\\E[%dD:RI=\\E[%dC:UP=\\E[%dA:DO=\\E[%dB:" },
	{ "xterm|xterm-color|xterm-256color|xterm-vt220|vt220|screen|"
	  "screen-256color|tmux|tmux-256color|linux|cons25|cons25w|"
	  "xterm-new|rxvt|rxvt-unicode|ansi80x25|alacritty|alacritty-direct",
	  "co#80:li#24:am:xn:bs:km:mi:ms:cl=\\E[H\\E[2J:"
	  "cm=\\E[%i%d;%dH:ho=\\E[H:ce=\\E[K:cd=\\E[J:le=^H:nd=\\E[C:"
	  "up=\\E[A:do=^J:cr=^M:so=\\E[7m:se=\\E[27m:us=\\E[4m:ue=\\E[24m:"
	  "md=\\E[1m:mr=\\E[7m:mb=\\E[5m:me=\\E[m:sc=\\E7:rc=\\E8:"
	  "ks=\\E[?1h\\E=:ke=\\E[?1l\\E>:"
	  "ku=\\EOA:kd=\\EOB:kr=\\EOC:kl=\\EOD:kh=\\EOH:@7=\\EOF:"
	  "kD=\\E[3~:kI=\\E[2~:kP=\\E[5~:kN=\\E[6~:"
	  "dc=\\E[P:dl=\\E[M:al=\\E[L:ic=\\E[@:"
	  "LE=\\E[%dD:RI=\\E[%dC:UP=\\E[%dA:DO=\\E[%dB:"
	  "AF=\\E[3%dm:AB=\\E[4%dm:op=\\E[39;49m:Co#8:" },
	{ "dumb|unknown|su",
	  "co#80:am:cr=^M:do=^J:le=^H:bl=^G:" },
	{ 0, 0 }
};

static const char *curcaps;

static int
nameeq(const char *list, const char *name)
{
	size_t n = strlen(name);
	while (*list) {
		const char *e = strchr(list, '|');
		size_t l = e ? (size_t)(e - list) : strlen(list);
		if (l == n && !strncmp(list, name, n))
			return 1;
		if (!e)
			break;
		list = e + 1;
	}
	return 0;
}

int
tgetent(char *bp, const char *name)
{
	int i;

	(void)bp;
	curcaps = 0;
	if (!name || !*name)
		return 0;
	for (i = 0; tctab[i].names; i++)
		if (nameeq(tctab[i].names, name)) {
			curcaps = tctab[i].caps;
			return 1;
		}
	return 0;
}

/* Find capability id (2 chars) in the current entry; return pointer after the
 * 2-char id (at '=', '#' or ':'), or NULL. */
static const char *
findcap(const char *id)
{
	const char *p = curcaps;

	if (!p || !id || !id[0] || !id[1])
		return 0;
	while (*p) {
		if (p[0] == id[0] && p[1] == id[1] &&
		    (p[2] == ':' || p[2] == '=' || p[2] == '#' || !p[2]))
			return p + 2;
		while (*p && *p != ':') {
			if (*p == '\\' && p[1])
				p++;
			p++;
		}
		if (*p == ':')
			p++;
	}
	return 0;
}

int
tgetflag(char *id)
{
	const char *p = findcap(id);
	return p && (*p == ':' || !*p);
}

int
tgetnum(char *id)
{
	const char *p = findcap(id);
	if (!p || *p != '#')
		return -1;
	return atoi(p + 1);
}

char *
tgetstr(char *id, char **area)
{
	const char *p = findcap(id);
	char *out, *o;

	if (!p || *p != '=' || !area || !*area)
		return 0;
	out = o = *area;
	for (p++; *p && *p != ':'; p++) {
		if (*p == '\\' && p[1]) {
			p++;
			switch (*p) {
			case 'E': case 'e': *o++ = 033; break;
			case 'n': *o++ = '\n'; break;
			case 'r': *o++ = '\r'; break;
			case 't': *o++ = '\t'; break;
			case 'b': *o++ = '\b'; break;
			case 'f': *o++ = '\f'; break;
			case '0': case '1': case '2': case '3':
			case '4': case '5': case '6': case '7': {
				int v = 0, k;
				for (k = 0; k < 3 && *p >= '0' && *p <= '7'; k++, p++)
					v = v * 8 + (*p - '0');
				p--;
				*o++ = (char)(v ? v : 0200);
				break;
			}
			default: *o++ = *p; break;
			}
		} else if (*p == '^' && p[1]) {
			p++;
			*o++ = (*p == '?') ? 0177 : (*p & 037);
		} else
			*o++ = *p;
	}
	*o++ = 0;
	*area = o;
	return out;
}

/* Write v in decimal (zero padded to width w when w > 0); returns length. */
static int
sprintf_num(char *o, int v, int w)
{
	char tmp[16];
	int n = 0, len = 0;

	if (v < 0)
		v = 0;
	do {
		tmp[n++] = '0' + v % 10;
		v /= 10;
	} while (v && n < 15);
	while (n < w && n < 15)
		tmp[n++] = '0';
	while (n)
		o[len++] = tmp[--n];
	return len;
}

/* Expand cm/RI/LE-style parameterized strings: %d %2 %3 %. %+x %i %r %% */
char *
tgoto(const char *cap, int col, int row)
{
	static char buf[128];
	char *o = buf, *end = buf + sizeof(buf) - 8;
	int args[2], ai = 0;

	if (!cap)
		return (char *)"OOPS";
	args[0] = row;
	args[1] = col;
	for (; *cap && o < end; cap++) {
		int v;
		if (*cap != '%') {
			*o++ = *cap;
			continue;
		}
		switch (*++cap) {
		case '%': *o++ = '%'; break;
		case 'i': args[0]++; args[1]++; break;
		case 'r': v = args[0]; args[0] = args[1]; args[1] = v; break;
		case 'd': case '2': case '3':
			v = args[ai++ & 1];
			if (*cap == 'd')
				o += sprintf_num(o, v, 0);
			else
				o += sprintf_num(o, v, *cap - '0');
			break;
		case '.': *o++ = (char)args[ai++ & 1]; break;
		case '+': v = args[ai++ & 1]; *o++ = (char)(v + *++cap); break;
		default: *o++ = '%'; if (*cap) *o++ = *cap; else cap--; break;
		}
	}
	*o = 0;
	return buf;
}

int
tputs(const char *str, int affcnt, int (*outc)(int))
{
	(void)affcnt;
	if (!str)
		return 0;
	/* skip leading padding digits (e.g. "5*" or "2.5") */
	while (isdigit((unsigned char)*str) || *str == '.')
		str++;
	if (*str == '*')
		str++;
	while (*str)
		outc((unsigned char)*str++);
	return 0;
}
