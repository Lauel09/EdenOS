/* SPDX-License-Identifier: MPL-2.0 */
/*
 * file - identify file types (EdenOS).
 * Compact built-in magic table for Mach-O/fat binaries, scripts, archives
 * and the common image formats; output strings follow Apple file(1).
 */

#include <arpa/inet.h>
#include <fcntl.h>
#include <mach-o/fat.h>
#include <mach-o/loader.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define BUFSZ (64 * 1024)

static const char *progname = "file";
static int opt_brief;

static void
describe(const char *path, const unsigned char *b, size_t n);

static const char *
cpu_name(cpu_type_t cpu)
{
	switch (cpu) {
	case CPU_TYPE_ARM64: return "arm64";
	case CPU_TYPE_X86_64: return "x86_64";
	case CPU_TYPE_X86: return "i386";
	case CPU_TYPE_ARM: return "arm";
	case CPU_TYPE_POWERPC: return "ppc";
	case CPU_TYPE_POWERPC64: return "ppc64";
	default: return NULL;
	}
}

static const char *
macho_type(uint32_t filetype)
{
	switch (filetype) {
	case MH_OBJECT: return "object";
	case MH_EXECUTE: return "executable";
	case MH_FVMLIB: return "fixed virtual memory shared library";
	case MH_CORE: return "core";
	case MH_PRELOAD: return "preloaded executable";
	case MH_DYLIB: return "dynamically linked shared library";
	case MH_DYLINKER: return "dynamic linker";
	case MH_BUNDLE: return "bundle";
	case MH_DYLIB_STUB: return "shared library stub";
	case MH_DSYM: return "companion file with debug information";
	case MH_KEXT_BUNDLE: return "kext bundle";
	default: return "Mach-O";
	}
}

static int
describe_macho(const unsigned char *b, size_t n, int bits, char *out, size_t cap)
{
	struct mach_header_64 mh;
	const char *cpu, *type;

	if (n < sizeof(mh))
		return 0;
	memcpy(&mh, b, sizeof(mh));
	cpu = cpu_name((cpu_type_t)mh.cputype);
	type = macho_type(mh.filetype);
	if (cpu == NULL)
		return 0;
	snprintf(out, cap, "Mach-O %d-bit %s %s", bits, type, cpu);
	return 1;
}

static int
describe_fat(const char *path, const unsigned char *b, size_t n)
{
	struct fat_header fh;
	struct fat_arch fa;
	size_t hdr = sizeof(fh);
	uint32_t i, narch;
	int printed;

	if (n < sizeof(fh))
		return 0;
	memcpy(&fh, b, sizeof(fh));
	narch = ntohl(fh.nfat_arch);
	if (narch == 0 || narch > 32 || n < hdr + narch * sizeof(fa))
		return 0;
	printed = printf("Mach-O universal binary with %u architectures:", narch);
	for (i = 0; i < narch; i++) {
		const char *cpu;

		memcpy(&fa, b + hdr + i * sizeof(fa), sizeof(fa));
		cpu = cpu_name((cpu_type_t)ntohl(fa.cputype));
		printed += printf(" [%s]", cpu != NULL ? cpu : "unknown");
	}
	(void)printed;
	printf("\n");
	for (i = 0; i < narch; i++) {
		const char *cpu;
		char slice[512];
		uint32_t off;

		memcpy(&fa, b + hdr + i * sizeof(fa), sizeof(fa));
		cpu = cpu_name((cpu_type_t)ntohl(fa.cputype));
		off = ntohl(fa.offset);
		slice[0] = '\0';
		if (off < n) {
			if (!describe_macho(b + off, n - off, 64, slice, sizeof(slice)))
				snprintf(slice, sizeof(slice), "data");
		} else {
			snprintf(slice, sizeof(slice), "data");
		}
		printf("%s (for architecture %s):\t%s\n", path,
		    cpu != NULL ? cpu : "unknown", slice);
	}
	return 1;
}

static int
is_ascii(const unsigned char *b, size_t n)
{
	size_t i;

	for (i = 0; i < n; i++) {
		if ((b[i] < 0x20 && b[i] != '\n' && b[i] != '\r' && b[i] != '\t' &&
		    b[i] != '\f' && b[i] != '\v' && b[i] != '\b') || b[i] > 0x7e)
			return 0;
	}
	return 1;
}

static void
describe_script(const unsigned char *b, size_t n, char *out, size_t cap)
{
	char line[128], interp[128];
	size_t i, len = 0;

	for (i = 2; i < n && b[i] != '\n' && len < sizeof(line) - 1; i++)
		line[len++] = (char)b[i];
	line[len] = '\0';
	{
		char *sp = strchr(line, ' ');
		if (sp != NULL)
			*sp = '\0';
	}
	snprintf(interp, sizeof(interp), "%s", line);
	{
		const char *base = strrchr(interp, '/');
		base = base != NULL ? base + 1 : interp;
		if (strcmp(base, "sh") == 0 || strcmp(base, "bash") == 0 ||
		    strcmp(base, "zsh") == 0 || strcmp(base, "ksh") == 0) {
			snprintf(out, cap, "POSIX shell script text executable%s",
			    is_ascii(b, n) ? ", ASCII text" : "");
			return;
		}
		snprintf(out, cap, "a %s script text executable%s", interp,
		    is_ascii(b, n) ? ", ASCII text" : "");
	}
}

static void
describe(const char *path, const unsigned char *b, size_t n)
{
	char out[512];

	(void)path;
	out[0] = '\0';
	if (n == 0) {
		printf("empty\n");
		return;
	}
	if (n >= sizeof(struct mach_header_64) &&
	    b[0] == 0xcf && b[1] == 0xfa && b[2] == 0xed && b[3] == 0xfe) {
		if (describe_macho(b, n, 64, out, sizeof(out)))
			goto print;
	}
	if (n >= sizeof(struct mach_header) &&
	    b[0] == 0xce && b[1] == 0xfa && b[2] == 0xed && b[3] == 0xfe) {
		struct mach_header mh;
		const char *cpu;

		memcpy(&mh, b, sizeof(mh));
		cpu = cpu_name((cpu_type_t)mh.cputype);
		if (cpu != NULL) {
			snprintf(out, sizeof(out), "Mach-O %s %s", macho_type(mh.filetype), cpu);
			goto print;
		}
	}
	if (n >= 4 && b[0] == 0xca && b[1] == 0xfe && b[2] == 0xba && b[3] == 0xbe) {
		if (describe_fat(path, b, n))
			return;
	}
	if (n >= 2 && b[0] == 0x1f && b[1] == 0x8b) {
		snprintf(out, sizeof(out), "gzip compressed data, from Unix%s",
		    n < 64 ? ", truncated" : "");
		goto print;
	}
	if (n >= 3 && b[0] == 'B' && b[1] == 'Z' && b[2] == 'h' && n >= 4 &&
	    b[3] >= '1' && b[3] <= '9') {
		snprintf(out, sizeof(out), "bzip2 compressed data, block size = %c00k", b[3]);
		goto print;
	}
	if (n >= 12 && b[0] == 0xfd && b[1] == '7' && b[2] == 'z' && b[3] == 'X' &&
	    b[4] == 'Z' && b[5] == 0x00) {
		static const char *checks[] = { "none", "CRC32", "unknown", "unknown",
		    "CRC64", "unknown", "unknown", "unknown", "unknown", "unknown",
	    "SHA256" };
		unsigned check = b[7];

		snprintf(out, sizeof(out), "XZ compressed data%s",
		    check < 11 && check != 2 && check != 3 ? ", checksum " : "",
		    "");
		if (check < 11 && check != 2 && check != 3 && check != 0) {
			snprintf(out, sizeof(out), "XZ compressed data, checksum %s",
			    checks[check]);
		}
		goto print;
	}
	if (n >= 8 && b[0] == 'P' && b[1] == 'K' &&
	    ((b[2] == 3 && b[3] == 4) || (b[2] == 5 && b[3] == 6))) {
		unsigned version = 0, method = 0;

		if (b[2] == 3) {
			version = (unsigned)b[4] | ((unsigned)b[5] << 8);
			method = (unsigned)b[8] | ((unsigned)b[9] << 8);
		}
		snprintf(out, sizeof(out), "Zip archive data, at least v%u.%u to extract%s",
		    version / 10, version % 10,
		    method == 0 ? ", compression method=store" :
		    method == 8 ? ", compression method=deflate" : "");
		goto print;
	}
	if (n >= 265 && memcmp(b + 257, "ustar", 5) == 0) {
		snprintf(out, sizeof(out), "POSIX tar archive");
		goto print;
	}
	if (n >= 29 && b[0] == 0x89 && b[1] == 'P' && b[2] == 'N' && b[3] == 'G') {
		unsigned w = ((unsigned)b[16] << 24) | ((unsigned)b[17] << 16) |
		    ((unsigned)b[18] << 8) | b[19];
		unsigned h = ((unsigned)b[20] << 24) | ((unsigned)b[21] << 16) |
		    ((unsigned)b[22] << 8) | b[23];
		unsigned depth = b[24], ctype = b[25];
		const char *color = ctype == 0 ? "grayscale" : ctype == 2 ? "RGB" :
		    ctype == 3 ? "colormap" : ctype == 4 ? "grayscale+alpha" :
		    ctype == 6 ? "RGBA" : "unknown";

		snprintf(out, sizeof(out), "PNG image data, %u x %u, %u-bit/color %s, %s",
		    w, h, depth, color, b[28] == 0 ? "non-interlaced" : "interlaced");
		goto print;
	}
	if (n >= 10 && memcmp(b, "GIF8", 4) == 0) {
		unsigned w = (unsigned)b[6] | ((unsigned)b[7] << 8);
		unsigned h = (unsigned)b[8] | ((unsigned)b[9] << 8);

		snprintf(out, sizeof(out), "GIF image data, version %c%c%c, %u x %u",
		    b[3], b[4], b[5], w, h);
		goto print;
	}
	if (n >= 6 && b[0] == 0xff && b[1] == 0xd8 && b[2] == 0xff) {
		if (n >= 20 && b[3] == 0xe0 && memcmp(b + 6, "JFIF", 4) == 0) {
			unsigned seg = ((unsigned)b[4] << 8) | b[5];
			unsigned units = b[13];
			unsigned dx = ((unsigned)b[14] << 8) | b[15];
			unsigned dy = ((unsigned)b[16] << 8) | b[17];
			const char *unit = units == 0 ? "aspect ratio" :
			    units == 1 ? "dpi" : "dpcm";

			snprintf(out, sizeof(out),
			    "JPEG image data, JFIF standard %u.%02u, %s, density %ux%u, segment length %u",
			    b[11], b[12], unit, dx, dy, seg);
		} else {
			snprintf(out, sizeof(out), "JPEG image data");
		}
		goto print;
	}
	if (n >= 5 && memcmp(b, "%PDF-", 5) == 0) {
		size_t i = 5;
		char ver[16];
		size_t vl = 0;

		while (i < n && vl < sizeof(ver) - 1 &&
		    ((b[i] >= '0' && b[i] <= '9') || b[i] == '.'))
			ver[vl++] = (char)b[i++];
		ver[vl] = '\0';
		snprintf(out, sizeof(out), "PDF document, version %s", ver);
		goto print;
	}
	if (n >= 2 && b[0] == '#' && b[1] == '!') {
		describe_script(b, n, out, sizeof(out));
		goto print;
	}
	if (is_ascii(b, n)) {
		snprintf(out, sizeof(out), "ASCII text");
		goto print;
	}
	snprintf(out, sizeof(out), "data");
print:
	printf("%s\n", out);
}

int
main(int argc, char *argv[])
{
	int ch, i, rc = 0;
	int opt_stdin = 0;
	int maxlen = 0;

	while ((ch = getopt(argc, argv, "b")) != -1) {
		switch (ch) {
		case 'b':
			opt_brief = 1;
			break;
		default:
			fprintf(stderr, "usage: file [-b] file ...\n");
			return 1;
		}
	}
	argc -= optind;
	argv += optind;
	(void)progname;
	(void)opt_brief;
	if (argc == 0) {
		opt_stdin = 1;
		argc = 1;
		argv[0] = (char *)"-";
	}
	for (i = 0; i < argc; i++) {
		int l = (int)strlen(argv[i]);

		if (l > maxlen)
			maxlen = l;
	}
	for (i = 0; i < argc; i++) {
		unsigned char *buf = malloc(BUFSZ);
		struct stat st;
		ssize_t n;
		int fd;

		if (buf == NULL)
			return 1;
		fd = opt_stdin || strcmp(argv[i], "-") == 0 ? STDIN_FILENO :
		    open(argv[i], O_RDONLY);
		if (fd < 0 || fstat(fd, &st) < 0) {
			perror(argv[i]);
			free(buf);
			rc = 1;
			continue;
		}
		if (S_ISDIR(st.st_mode)) {
			printf("%s:%*sdirectory\n", argv[i],
			    maxlen - (int)strlen(argv[i]) + 1, "");
			free(buf);
			continue;
		}
		n = read(fd, buf, BUFSZ);
		if (fd != STDIN_FILENO)
			close(fd);
		if (n < 0) {
			perror(argv[i]);
			free(buf);
			rc = 1;
			continue;
		}
		if (opt_brief || opt_stdin || strcmp(argv[i], "-") == 0) {
			describe(argv[i], buf, (size_t)n);
		} else {
			printf("%s:%*s", argv[i],
			    maxlen - (int)strlen(argv[i]) + 1, "");
			describe(argv[i], buf, (size_t)n);
		}
		free(buf);
	}
	return rc;
}
