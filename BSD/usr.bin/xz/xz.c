/* SPDX-License-Identifier: MPL-2.0 */
/*
 * xz - compress or decompress files in the .xz and .lzma formats (EdenOS).
 * Built on liblzma (BSD/lib/liblzma).
 */

#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <lzma.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define IOCHUNK (64 * 1024)

static const char *progname = "xz";
static int opt_stdout;
static int opt_keep;
static int opt_force;
static int opt_quiet;
static int opt_test;
static int opt_list;
static int opt_decompress;
static uint32_t preset = 6;

static void
fail(const char *name, const char *what)
{
	fprintf(stderr, "%s: %s: %s\n", progname, name, what);
}

static void
usage(int code)
{
	fprintf(stderr,
	    "usage: %s [-cdtkfqv] [-0..-9] [FILE]...\n"
	    "  -z, --compress      compress (default)\n"
	    "  -d, --decompress    decompress\n"
	    "  -t, --test          test integrity\n"
	    "  -c, --stdout        write to standard output\n"
	    "  -k, --keep          keep input files\n"
	    "  -f, --force         overwrite output and process non-regular files\n"
	    "  -q, --quiet         suppress warnings\n",
	    progname);
	exit(code);
}

static int
convert(char *in_name, int from_fd, int to_fd, int decompress)
{
	lzma_stream strm = LZMA_STREAM_INIT;
	uint8_t *ibuf, *obuf;
	lzma_ret ret;
	lzma_action action = LZMA_RUN;
	int rc = 0;

	if (decompress) {
		ret = lzma_auto_decoder(&strm, UINT64_MAX, LZMA_CONCATENATED);
	} else {
		ret = lzma_easy_encoder(&strm, preset, LZMA_CHECK_CRC64);
	}
	if (ret != LZMA_OK) {
		fail(in_name, "cannot initialize liblzma");
		return 1;
	}

	ibuf = malloc(IOCHUNK);
	obuf = malloc(IOCHUNK);
	if (ibuf == NULL || obuf == NULL) {
		fail(in_name, "cannot allocate memory");
		lzma_end(&strm);
		free(ibuf);
		free(obuf);
		return 1;
	}

	strm.next_in = NULL;
	strm.avail_in = 0;
	for (;;) {
		if (strm.avail_in == 0 && action == LZMA_RUN) {
			ssize_t n = read(from_fd, ibuf, IOCHUNK);

			if (n < 0) {
				fail(in_name, strerror(errno));
				rc = 1;
				break;
			}
			if (n == 0) {
				action = LZMA_FINISH;
			} else {
				strm.next_in = ibuf;
				strm.avail_in = (size_t)n;
			}
		}
		strm.next_out = obuf;
		strm.avail_out = IOCHUNK;
		ret = lzma_code(&strm, action);
		if (ret != LZMA_OK && ret != LZMA_STREAM_END) {
			if (!(opt_quiet && ret == LZMA_DATA_ERROR))
				fail(in_name, ret == LZMA_DATA_ERROR ?
				    "corrupt data" : "compression error");
			rc = 1;
			break;
		}
		{
			size_t have = IOCHUNK - strm.avail_out;

			if (have > 0 && !opt_test) {
				ssize_t off = 0;

				while ((size_t)off < have) {
					ssize_t w = write(to_fd, obuf + off, have - (size_t)off);

					if (w < 0) {
						fail(in_name, strerror(errno));
						rc = 1;
						goto done;
					}
					off += w;
				}
			}
		}
		if (ret == LZMA_STREAM_END)
			break;
	}
done:
	lzma_end(&strm);
	free(ibuf);
	free(obuf);
	return rc;
}

static char *
suffix_name(const char *name, int decompress)
{
	static const char *xz_suffixes[] = { ".xz", ".txz", ".tlz", NULL };
	char *out;
	size_t i;

	if (decompress) {
		size_t len = strlen(name);

		for (i = 0; xz_suffixes[i] != NULL; i++) {
			size_t sl = strlen(xz_suffixes[i]);

			if (len > sl && strcmp(name + len - sl, xz_suffixes[i]) == 0) {
				const char *base = strcmp(xz_suffixes[i], ".xz") == 0 ?
				    name : (strcmp(xz_suffixes[i], ".txz") == 0 ?
				    ".tar" : ".tar");
				size_t bl = strcmp(xz_suffixes[i], ".xz") == 0 ? 0 : 4;

				out = strndup(name, len - sl);
				if (out != NULL && bl != 0) {
					char *t = realloc(out, strlen(out) + bl + 1);

					if (t != NULL) {
						out = t;
						strcpy(out + strlen(out), base);
					}
				}
				return out;
			}
		}
		if (len > 5 && strcmp(name + len - 5, ".lzma") == 0)
			return strndup(name, len - 5);
		return NULL;
	}
	if (strlen(name) >= 100) {
		return NULL;
	}
	out = malloc(strlen(name) + 4);
	if (out != NULL)
		sprintf(out, "%s.xz", name);
	return out;
}

static const char *
check_name(lzma_check check)
{
	switch (check) {
	case LZMA_CHECK_NONE: return "none";
	case LZMA_CHECK_CRC32: return "CRC32";
	case LZMA_CHECK_CRC64: return "CRC64";
	case LZMA_CHECK_SHA256: return "SHA256";
	default: return "unknown";
	}
}

static void
size_str(char *out, size_t cap, uint64_t v)
{
	char rev[40];
	int n = 0, i = 0;
	uint64_t x = v;

	do {
		rev[n++] = (char)('0' + x % 10);
		x /= 10;
		if (x > 0 && n % 4 == 3)
			rev[n++] = ',';
	} while (x > 0 && n < (int)sizeof(rev) - 1);
	while (n > 0 && i < (int)cap - 3)
		out[i++] = rev[--n];
	out[i] = '\0';
	strncat(out, " B", cap - strlen(out) - 1);
}

static int
list_file(const char *name)
{
	struct stat st;
	uint8_t *buf;
	ssize_t got;
	size_t off = 0;
	int fd;
	lzma_index *idx = NULL;
	uint64_t memlimit = UINT64_MAX;
	uint64_t blocks = 0, streams = 0, uncompressed = 0;
	const char *check = "unknown";
	char cb[40], ub[40], ratio[16];

	fd = open(name, O_RDONLY);
	if (fd < 0 || fstat(fd, &st) < 0) {
		fail(name, strerror(errno));
		if (fd >= 0)
			close(fd);
		return 1;
	}
	buf = malloc((size_t)st.st_size + 1);
	if (buf == NULL) {
		fail(name, "cannot allocate memory");
		close(fd);
		return 1;
	}
	while (off < (size_t)st.st_size) {
		got = read(fd, buf + off, (size_t)st.st_size - off);
		if (got <= 0)
			break;
		off += (size_t)got;
	}
	close(fd);
	if ((uint64_t)off != (uint64_t)st.st_size) {
		fail(name, "cannot read file");
		free(buf);
		return 1;
	}
	if (st.st_size >= 12 && buf[st.st_size - 2] == 'Y' && buf[st.st_size - 1] == 'Z') {
		uint32_t backward = (uint32_t)buf[st.st_size - 8] |
		    ((uint32_t)buf[st.st_size - 7] << 8) |
		    ((uint32_t)buf[st.st_size - 6] << 16) |
		    ((uint32_t)buf[st.st_size - 5] << 24);
		size_t index_size = ((size_t)backward + 1) * 4;

		if (index_size <= (size_t)st.st_size - 12) {
			size_t in_pos = (size_t)st.st_size - 12 - index_size;

			if (lzma_index_buffer_decode(&idx, &memlimit, NULL, buf,
			    &in_pos, (size_t)st.st_size) == LZMA_OK) {
				blocks = lzma_index_block_count(idx);
				streams = lzma_index_stream_count(idx);
				uncompressed = lzma_index_uncompressed_size(idx);
				lzma_index_end(idx, NULL);
			}
		}
	}
	if (st.st_size >= 8)
		check = check_name((lzma_check)buf[7]);
	size_str(cb, sizeof(cb), (uint64_t)st.st_size);
	size_str(ub, sizeof(ub), uncompressed);
	if (uncompressed == 0)
		snprintf(ratio, sizeof(ratio), "---");
	else
		snprintf(ratio, sizeof(ratio), "%.3f",
		    (double)st.st_size / (double)uncompressed);
	printf("%5llu %7llu %12s %12s %6s  %-6s  %s\n",
	    (unsigned long long)streams, (unsigned long long)blocks, cb, ub,
	    ratio, check, name);
	free(buf);
	return 0;
}

static int
process(const char *name)
{
	char *out_name = NULL;
	int in_fd, out_fd;
	int rc;
	int is_stdin = strcmp(name, "-") == 0;

	if (is_stdin) {
		in_fd = STDIN_FILENO;
		out_fd = STDOUT_FILENO;
		rc = convert((char *)"standard input", in_fd, out_fd, opt_decompress);
		return rc;
	}

	in_fd = open(name, O_RDONLY, 0);
	if (in_fd < 0) {
		fail(name, strerror(errno));
		return 1;
	}
	if (opt_test) {
		rc = convert((char *)name, in_fd, -1, 1);
		close(in_fd);
		return rc;
	}
	if (opt_stdout) {
		rc = convert((char *)name, in_fd, STDOUT_FILENO, opt_decompress);
		close(in_fd);
		return rc;
	}
	out_name = suffix_name(name, opt_decompress);
	if (out_name == NULL) {
		fail(name, "Filename has an unknown suffix, skipping");
		close(in_fd);
		return 1;
	}
	out_fd = open(out_name, O_WRONLY | O_CREAT | (opt_force ? O_TRUNC : O_EXCL), 0600);
	if (out_fd < 0) {
		int e = errno;

		if (e == EEXIST)
			fail(out_name, "File exists");
		else
			fail(out_name, strerror(e));
		close(in_fd);
		free(out_name);
		return 1;
	}
	rc = convert((char *)name, in_fd, out_fd, opt_decompress);
	close(in_fd);
	if (close(out_fd) < 0)
		rc = 1;
	if (rc == 0 && !opt_keep) {
		if (unlink(name) < 0) {
			fail(name, strerror(errno));
			rc = 1;
		}
	}
	if (rc != 0)
		unlink(out_name);
	free(out_name);
	return rc;
}

int
main(int argc, char *argv[])
{
	static const struct option longopts[] = {
		{ "compress", no_argument, NULL, 'z' },
		{ "decompress", no_argument, NULL, 'd' },
		{ "uncompress", no_argument, NULL, 'd' },
		{ "test", no_argument, NULL, 't' },
		{ "list", no_argument, NULL, 'l' },
		{ "stdout", no_argument, NULL, 'c' },
		{ "to-stdout", no_argument, NULL, 'c' },
		{ "keep", no_argument, NULL, 'k' },
		{ "force", no_argument, NULL, 'f' },
		{ "quiet", no_argument, NULL, 'q' },
		{ "verbose", no_argument, NULL, 'v' },
		{ "fast", no_argument, NULL, '1' },
		{ "best", no_argument, NULL, '9' },
		{ "threads", required_argument, NULL, 'T' },
		{ "help", no_argument, NULL, 'h' },
		{ "version", no_argument, NULL, 'V' },
		{ NULL, 0, NULL, 0 }
	};
	int ch, rc = 0, i;

	while ((ch = getopt_long(argc, argv, "zdctlkfqv0123456789eT:hV", longopts, NULL)) != -1) {
		switch (ch) {
		case 'z':
			opt_decompress = 0;
			break;
		case 'l':
			opt_list = 1;
			break;
		case 'd':
			opt_decompress = 1;
			break;
		case 't':
			opt_test = 1;
			opt_decompress = 1;
			break;
		case 'c':
			opt_stdout = 1;
			break;
		case 'k':
			opt_keep = 1;
			break;
		case 'f':
			opt_force = 1;
			break;
		case 'q':
			opt_quiet = 1;
			break;
		case 'v':
		case 'e':
			break;
		case 'T':
			break;
		case '0': case '1': case '2': case '3': case '4':
		case '5': case '6': case '7': case '8': case '9':
			preset = (uint32_t)(ch - '0');
			break;
		case 'h':
			usage(0);
			break;
		case 'V':
			printf("xz (EdenOS) 1.0\n");
			return 0;
		default:
			usage(1);
		}
	}
	argc -= optind;
	argv += optind;
	if (opt_list) {
		if (argc == 0) {
			fail("(stdin)", "Cannot list files from standard input");
			return 1;
		}
		printf("%5s %7s %12s %12s %6s  %-6s  %s\n", "Strms", "Blocks",
		    "Compressed", "Uncompressed", "Ratio", "Check", "Filename");
		for (i = 0; i < argc; i++)
			rc |= list_file(argv[i]);
		return rc;
	}
	if (argc == 0) {
		if (opt_test)
			return convert((char *)"standard input", STDIN_FILENO, -1, 1);
		return convert((char *)"standard input", STDIN_FILENO,
		    opt_stdout ? STDOUT_FILENO : STDOUT_FILENO, opt_decompress);
	}
	for (i = 0; i < argc; i++)
		rc |= process(argv[i]);
	return rc;
}
