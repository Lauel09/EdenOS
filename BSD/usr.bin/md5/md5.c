/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * md5(1) -- Apple shell_cmds compatible message-digest tool.
 *
 * Output formats match Apple's /usr/bin/md5 on macOS (host probe 2026-11-21):
 *   md5 [-q] [-r] file ...   -> "MD5 (file) = <hex>"   (default)
 *                               "<hex>"                (-q)
 *                               "<hex> file"           (-r)
 *   md5 [-q] [-r] < stdin    -> "<hex>" (no file prefix)
 *   md5 -s string            -> "<hex>"
 * The digest is computed by CommonCrypto (Apple) via libSystem's re-export,
 * exactly as Apple's own md5 does.
 */
#include <sys/cdefs.h>

#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <CommonCrypto/CommonDigest.h>

static int	qflag, rflag;

static void
usage(void)
{
	fprintf(stderr, "usage: md5 [-q|-r] [file ...]\n"
	    "       md5 -s string\n");
	exit(1);
}

/* Print a digest in Apple's lower-case hex form. */
static void
printhex(const unsigned char digest[CC_MD5_DIGEST_LENGTH])
{
	int i;

	for (i = 0; i < CC_MD5_DIGEST_LENGTH; i++)
		printf("%02x", digest[i]);
}

/* Digest a stream.  Returns 0 on success, -1 on read error. */
static int
digest_fd(int fd, unsigned char digest[CC_MD5_DIGEST_LENGTH])
{
	CC_MD5_CTX ctx;
	unsigned char buf[64 * 1024];
	ssize_t n;

	CC_MD5_Init(&ctx);
	while ((n = read(fd, buf, sizeof(buf))) > 0)
		CC_MD5_Update(&ctx, buf, (CC_LONG)n);
	if (n < 0)
		return (-1);
	CC_MD5_Final(digest, &ctx);
	return (0);
}

static int
digest_file(const char *path, unsigned char digest[CC_MD5_DIGEST_LENGTH])
{
	int fd, rc;

	if (strcmp(path, "-") == 0)
		return (digest_fd(STDIN_FILENO, digest));
	fd = open(path, O_RDONLY);
	if (fd < 0)
		return (-1);
	rc = digest_fd(fd, digest);
	close(fd);
	return (rc);
}

int
main(int argc, char *argv[])
{
	unsigned char digest[CC_MD5_DIGEST_LENGTH];
	int ch, exitval;

	while ((ch = getopt(argc, argv, "qrs:")) != -1)
		switch (ch) {
		case 'q':
			qflag = 1;
			break;
		case 'r':
			rflag = 1;
			break;
		case 's':
			CC_MD5(optarg, (CC_LONG)strlen(optarg), digest);
			printhex(digest);
			putchar('\n');
			return (0);
		default:
			usage();
		}
	argc -= optind;
	argv += optind;

	if (qflag && rflag)
		usage();

	if (argc == 0) {
		if (digest_fd(STDIN_FILENO, digest) != 0)
			err(1, "stdin");
		printhex(digest);
		putchar('\n');
		return (0);
	}

	exitval = 0;
	for (; *argv != NULL; argv++) {
		if (digest_file(*argv, digest) != 0) {
			warn("%s", *argv);
			exitval = 1;
			continue;
		}
		if (qflag) {
			printhex(digest);
		} else if (rflag) {
			printhex(digest);
			putchar(' ');
			fputs(*argv, stdout);
		} else {
			printf("MD5 (%s) = ", *argv);
			printhex(digest);
		}
		putchar('\n');
	}
	return (exitval);
}
