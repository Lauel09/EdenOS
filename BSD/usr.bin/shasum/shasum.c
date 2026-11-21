/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * shasum(1) -- Apple shell_cmds compatible SHA checksum tool.
 *
 * Apple's /usr/bin/shasum is a Perl front-end over Digest::SHA.  This C
 * implementation reproduces its observable output format (host probe
 * 2026-11-21) using Apple CommonCrypto:
 *   shasum [-a N] [-b|-t] file ...  -> "<hex>  <file>"   (text, default)
 *                                      "<hex> *<file>"   (-b, binary)
 *   shasum [-a N] < stdin           -> "<hex>  -"
 * N is 1 (default), 224, 256, 384 or 512, matching Digest::SHA.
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

enum hashtype { H_SHA1, H_SHA224, H_SHA256, H_SHA384, H_SHA512 };

static enum hashtype alg = H_SHA1;
static int binary_mode;

static void
usage(void)
{
	fprintf(stderr, "usage: shasum [-a 1|224|256|384|512] [-b|-t] [file ...]\n");
	exit(1);
}

static size_t
digest_len(void)
{
	switch (alg) {
	case H_SHA1:   return CC_SHA1_DIGEST_LENGTH;
	case H_SHA224: return CC_SHA224_DIGEST_LENGTH;
	case H_SHA256: return CC_SHA256_DIGEST_LENGTH;
	case H_SHA384: return CC_SHA384_DIGEST_LENGTH;
	case H_SHA512: return CC_SHA512_DIGEST_LENGTH;
	}
	return 0;
}

/* Streaming digest; returns 0 on success, -1 on read error. */
static int
digest_fd(int fd, unsigned char *digest)
{
	unsigned char buf[64 * 1024];
	ssize_t n;

	switch (alg) {
	case H_SHA1: {
		CC_SHA1_CTX c; CC_SHA1_Init(&c);
		while ((n = read(fd, buf, sizeof(buf))) > 0)
			CC_SHA1_Update(&c, buf, (CC_LONG)n);
		if (n < 0) return (-1);
		CC_SHA1_Final(digest, &c); break;
	}
	case H_SHA224: {
		CC_SHA256_CTX c; CC_SHA224_Init(&c);
		while ((n = read(fd, buf, sizeof(buf))) > 0)
			CC_SHA224_Update(&c, buf, (CC_LONG)n);
		if (n < 0) return (-1);
		CC_SHA224_Final(digest, &c); break;
	}
	case H_SHA256: {
		CC_SHA256_CTX c; CC_SHA256_Init(&c);
		while ((n = read(fd, buf, sizeof(buf))) > 0)
			CC_SHA256_Update(&c, buf, (CC_LONG)n);
		if (n < 0) return (-1);
		CC_SHA256_Final(digest, &c); break;
	}
	case H_SHA384: {
		CC_SHA512_CTX c; CC_SHA384_Init(&c);
		while ((n = read(fd, buf, sizeof(buf))) > 0)
			CC_SHA384_Update(&c, buf, (CC_LONG)n);
		if (n < 0) return (-1);
		CC_SHA384_Final(digest, &c); break;
	}
	case H_SHA512: {
		CC_SHA512_CTX c; CC_SHA512_Init(&c);
		while ((n = read(fd, buf, sizeof(buf))) > 0)
			CC_SHA512_Update(&c, buf, (CC_LONG)n);
		if (n < 0) return (-1);
		CC_SHA512_Final(digest, &c); break;
	}
	}
	return (0);
}

static void
printline(const unsigned char *digest, const char *name)
{
	size_t i, len = digest_len();

	for (i = 0; i < len; i++)
		printf("%02x", digest[i]);
	printf(binary_mode ? " *%s\n" : "  %s\n", name);
}

int
main(int argc, char *argv[])
{
	unsigned char digest[CC_SHA512_DIGEST_LENGTH];
	int ch, exitval, fd;

	while ((ch = getopt(argc, argv, "a:bt")) != -1)
		switch (ch) {
		case 'a':
			if (strcmp(optarg, "1") == 0) alg = H_SHA1;
			else if (strcmp(optarg, "224") == 0) alg = H_SHA224;
			else if (strcmp(optarg, "256") == 0) alg = H_SHA256;
			else if (strcmp(optarg, "384") == 0) alg = H_SHA384;
			else if (strcmp(optarg, "512") == 0) alg = H_SHA512;
			else usage();
			break;
		case 'b': binary_mode = 1; break;
		case 't': binary_mode = 0; break;
		default: usage();
		}
	argc -= optind;
	argv += optind;

	if (argc == 0) {
		if (digest_fd(STDIN_FILENO, digest) != 0)
			err(1, "stdin");
		printline(digest, "-");
		return (0);
	}

	exitval = 0;
	for (; *argv != NULL; argv++) {
		if (strcmp(*argv, "-") == 0) {
			fd = STDIN_FILENO;
		} else {
			fd = open(*argv, O_RDONLY);
			if (fd < 0) {
				warn("%s", *argv);
				exitval = 1;
				continue;
			}
		}
		if (digest_fd(fd, digest) != 0) {
			warn("%s", *argv);
			exitval = 1;
		} else {
			printline(digest, *argv);
		}
		if (fd != STDIN_FILENO)
			close(fd);
	}
	return (exitval);
}
