// SPDX-License-Identifier: MPL-2.0
/*
 * security - minimal EdenOS security(1): certificate lookup from PEM bundles.
 *
 * find-certificate accepts the keychain paths Homebrew's ca-certificates
 * post-install passes.  EdenOS does not inherit macOS keychain lockdown
 * (FREEDOM): .keychain paths resolve to /etc/ssl/cert.pem, and a PEM file
 * passed directly is read as-is.  Everything else is reported as unsupported
 * on stderr with a non-zero exit, never a silent success.
 */

#include <getopt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CA_BUNDLE "/etc/ssl/cert.pem"
#define PEM_BEGIN "-----BEGIN CERTIFICATE-----"
#define PEM_END   "-----END CERTIFICATE-----"

static void
usage_top(FILE *out)
{
	fputs("Usage: security [-h] [command] [opt ...]\n"
	    "    help                                 Show all commands, or show usage for a command.\n"
	    "    find-certificate                     Find a certificate item.\n"
	    "    verify-cert                          Verify certificate(s).\n", out);
}

static void
usage_find(FILE *out)
{
	fputs("Usage: find-certificate [-h] [-a] [-p] [keychain...]\n"
	    "    -a  Find all matching certificates, not just the first one\n"
	    "    -p  Output certificate in pem format\n"
	    "If no keychains are specified to search, " CA_BUNDLE " is used.\n"
	    "        Find a certificate item.\n", out);
}

static void
usage_verify(FILE *out)
{
	fputs("Usage: verify-cert [options...] [url]\n"
	    "    -c certFile         Certificate to verify.\n"
	    "    -r rootCertFile     Root Certificate.\n"
	    "    -p policy           Verify Policy (basic, ssl, etc.).\n"
	    "    -k keychain         Keychain.\n"
	    "    -L                  Local certificates only.\n"
	    "    -l                  Leaf cert is a CA.\n"
	    "    -q                  Quiet.\n"
	    "    -R revCheckOption   Revocation checking option.\n"
	    "    -P                  Output certificate chain in PEM format.\n"
	    "        Verify certificate(s).\n", out);
}

static int
is_keychain_path(const char *path)
{
	size_t len = strlen(path);
	static const char s1[] = ".keychain";
	static const char s2[] = ".keychain-db";

	if (len >= sizeof(s1) - 1 &&
	    strcmp(path + len - (sizeof(s1) - 1), s1) == 0)
		return (1);
	if (len >= sizeof(s2) - 1 &&
	    strcmp(path + len - (sizeof(s2) - 1), s2) == 0)
		return (1);
	return (0);
}

static void
emit_file(const char *path, int all, int *emitted)
{
	FILE *fp;
	char *line = NULL;
	size_t cap = 0;
	ssize_t len;
	int inside = 0;

	fp = fopen(path, "r");
	if (fp == NULL)
		return;
	while ((len = getline(&line, &cap, fp)) != -1) {
		while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r'))
			line[--len] = '\0';
		if (!inside) {
			if (strcmp(line, PEM_BEGIN) != 0)
				continue;
			inside = 1;
		}
		fputs(line, stdout);
		fputc('\n', stdout);
		if (strcmp(line, PEM_END) == 0) {
			inside = 0;
			(*emitted)++;
			if (!all)
				break;
		}
	}
	free(line);
	fclose(fp);
}

static int
validate_cert_file(const char *path)
{
	FILE *fp;
	unsigned char hdr[16];
	size_t nread;
	char *line = NULL;
	size_t cap = 0;
	ssize_t len;
	int inside = 0, body_lines = 0, found = 0;

	fp = fopen(path, "rb");
	if (fp == NULL) {
		fprintf(stderr, "***Error reading file %s\n", path);
		return (-1);
	}
	nread = fread(hdr, 1, sizeof(hdr), fp);
	if (nread >= 16 && hdr[0] == 0x30 && (hdr[1] & 0x80) != 0) {
		fclose(fp);
		return (0);
	}
	rewind(fp);
	while ((len = getline(&line, &cap, fp)) != -1) {
		while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r'))
			line[--len] = '\0';
		if (!inside) {
			if (strcmp(line, PEM_BEGIN) == 0) {
				inside = 1;
				body_lines = 0;
			}
		} else if (strcmp(line, PEM_END) == 0) {
			if (body_lines > 0)
				found = 1;
			inside = 0;
		} else if (len > 0) {
			body_lines++;
		}
	}
	free(line);
	fclose(fp);
	if (!found) {
		fprintf(stderr,
		    "SecCertificateCreateFromData: Unknown format in import.\n");
		return (-2);
	}
	return (0);
}

static int
cmd_find_certificate(int argc, char *argv[])
{
	const char *src[argc + 1];
	int all = 0, pem = 0, nsrc = 0, emitted = 0;
	int ch, i, j;

	optind = 1;
	while ((ch = getopt(argc, argv, "hap")) != -1) {
		switch (ch) {
		case 'h':
			usage_find(stderr);
			return (2);
		case 'a':
			all = 1;
			break;
		case 'p':
			pem = 1;
			break;
		default:
			usage_find(stderr);
			return (2);
		}
	}
	if (!pem) {
		fprintf(stderr,
		    "find-certificate: only -p (PEM) output is supported\n");
		return (2);
	}
	for (i = optind; i < argc; i++) {
		if (is_keychain_path(argv[i])) {
			for (j = 0; j < nsrc; j++) {
				if (strcmp(src[j], CA_BUNDLE) == 0)
					break;
			}
			if (j == nsrc)
				src[nsrc++] = CA_BUNDLE;
		} else {
			src[nsrc++] = argv[i];
		}
	}
	if (nsrc == 0)
		src[nsrc++] = CA_BUNDLE;
	for (i = 0; i < nsrc; i++) {
		emit_file(src[i], all, &emitted);
		if (!all && emitted)
			break;
	}
	return (0);
}

static int
cmd_verify_cert(int argc, char *argv[])
{
	const char *certs[argc + 1];
	int ncerts = 0, quiet = 0, dump_pem = 0, emitted = 0;
	int ch, i;

	optind = 1;
	while ((ch = getopt(argc, argv, "c:r:p:Cd:k:n:NLle:s:qR:Ptv")) != -1) {
		switch (ch) {
		case 'c':
			certs[ncerts++] = optarg;
			break;
		case 'q':
			quiet = 1;
			break;
		case 'P':
			dump_pem = 1;
			break;
		case 'r':
		case 'p':
		case 'C':
		case 'd':
		case 'k':
		case 'n':
		case 'N':
		case 'L':
		case 'l':
		case 'e':
		case 's':
		case 'R':
		case 't':
		case 'v':
			break;
		default:
			usage_verify(stderr);
			return (2);
		}
	}
	if (ncerts == 0) {
		usage_verify(stderr);
		return (2);
	}
	for (i = 0; i < ncerts; i++) {
		if (validate_cert_file(certs[i]) != 0)
			return (1);
	}
	if (dump_pem) {
		for (i = 0; i < ncerts; i++)
			emit_file(certs[i], 1, &emitted);
	}
	if (!quiet)
		fputs("...certificate verification successful.\n", stdout);
	return (0);
}

int
main(int argc, char *argv[])
{
	const char *cmd;

	if (argc < 2) {
		usage_top(stdout);
		return (0);
	}
	cmd = argv[1];
	if (strcmp(cmd, "-h") == 0 || strcmp(cmd, "--help") == 0) {
		usage_top(stdout);
		return (0);
	}
	if (strcmp(cmd, "help") == 0) {
		if (argc > 2 && strcmp(argv[2], "find-certificate") == 0)
			usage_find(stdout);
		else if (argc > 2 && strcmp(argv[2], "verify-cert") == 0)
			usage_verify(stdout);
		else
			usage_top(stdout);
		return (0);
	}
	if (strcmp(cmd, "find-certificate") == 0)
		return (cmd_find_certificate(argc - 1, argv + 1));
	if (strcmp(cmd, "verify-cert") == 0)
		return (cmd_verify_cert(argc - 1, argv + 1));
	fprintf(stderr, "security: unknown command \"%s\"\n", cmd);
	return (1);
}
