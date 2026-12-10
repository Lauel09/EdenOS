/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * strings -- print printable character sequences from a file.
 * Clean-room implementation matching Apple's strings(1) observable output for
 * regular files and stdin.  Apple: cctools/misc/strings.c (ofile-based Mach-O
 * handling is not needed for plain files); host probe macOS 26.0:
 *   default minimum run length is 4; "-n N" changes it; "-t x|d|o" prefixes
 *   the byte offset; printable characters are isprint() in the C locale.
 */
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

static int minlen = 4;
static char tformat = 0;	/* 0 = no offsets, 'x', 'd', 'o' */

static void
usage(const char *p)
{
	fprintf(stderr, "Usage: %s [-] [-a] [-o] [-t format] [-number] "
	    "[-n number] [[-arch <arch_flag>] ...] [--] [file ...]\n", p);
	exit(2);
}

static void
emit(unsigned long long start, const unsigned char *runbuf, size_t runlen)
{
	if (runlen < (size_t)minlen)
		return;
	if (tformat) {
		switch (tformat) {
		case 'x': printf("%llx ", start); break;
		case 'd': printf("%llu ", start); break;
		case 'o': printf("%llo ", start); break;
		}
	}
	fwrite(runbuf, 1, runlen, stdout);
	printf("\n");
}

static void
scan(const char *name, int fd)
{
	unsigned char buf[8192], runbuf[8192];
	unsigned long long off = 0, runstart = 0;
	size_t runlen = 0;
	ssize_t n;

	while ((n = read(fd, buf, sizeof(buf))) > 0) {
		ssize_t i;
		for (i = 0; i < n; i++) {
			unsigned char c = buf[i];
			if (isprint(c)) {
				if (runlen == 0)
					runstart = off + (unsigned long long)i;
				if (runlen < sizeof(runbuf))
					runbuf[runlen] = c;
				runlen++;
			} else {
				emit(runstart, runbuf, runlen);
				runlen = 0;
			}
		}
		off += (unsigned long long)n;
	}
	if (runlen > 0)
		emit(runstart, runbuf, runlen);
	(void)name;
}

int
main(int argc, char **argv)
{
	int i, any = 0, dashdash = 0;
	const char *p = strrchr(argv[0], '/');
	p = p ? p + 1 : argv[0];

	for (i = 1; i < argc; i++) {
		const char *a = argv[i];
		if (dashdash || a[0] != '-' || a[1] == '\0') {
			int fd = open(a, O_RDONLY);
			if (fd < 0) {
				fprintf(stderr, "%s: %s: %s\n", p, a,
				    strerror(errno));
				exit(1);
			}
			scan(a, fd);
			close(fd);
			any = 1;
			continue;
		}
		if (strcmp(a, "--") == 0) { dashdash = 1; continue; }
		if (strcmp(a, "-a") == 0 || strcmp(a, "-arch") == 0)
			continue;
		if (strcmp(a, "-o") == 0) { tformat = 'o'; continue; }
		if (strcmp(a, "-t") == 0 && i + 1 < argc) {
			const char *f = argv[++i];
			if (f[0] == 'x' || f[0] == 'd' || f[0] == 'o')
				tformat = f[0];
			else
				usage(p);
			continue;
		}
		if (strcmp(a, "-n") == 0 && i + 1 < argc) {
			minlen = atoi(argv[++i]);
			continue;
		}
		if (isdigit((unsigned char)a[1])) {
			minlen = atoi(a + 1);
			continue;
		}
		if (strcmp(a, "-") == 0) {
			scan("-", STDIN_FILENO);
			any = 1;
			continue;
		}
		usage(p);
	}
	if (!any)
		scan("-", STDIN_FILENO);
	return (0);
}
