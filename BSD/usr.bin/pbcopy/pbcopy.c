/* SPDX-License-Identifier: MPL-2.0 */
/*
 * pbcopy - copy standard input onto a pasteboard (EdenOS).
 * Speaks the /usr/libexec/pboard Mach protocol (com.apple.pasteboard.1).
 */

#include "../../../CoreServices/pboard/pboard_proto.h"

#include <err.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const char *
pboard_name(const char *arg)
{
	if (strcmp(arg, "general") == 0)
		return "com.apple.pasteboard.clipboard";
	if (strcmp(arg, "ruler") == 0)
		return "com.apple.pasteboard.ruler";
	if (strcmp(arg, "find") == 0)
		return "com.apple.pasteboard.find";
	if (strcmp(arg, "font") == 0)
		return "com.apple.pasteboard.font";
	return arg;
}

static const char *
preferred_uti(const char *arg)
{
	if (strcmp(arg, "txt") == 0)
		return "public.utf8-plain-text";
	if (strcmp(arg, "rtf") == 0)
		return "public.rtf";
	if (strcmp(arg, "ps") == 0)
		return "com.adobe.postscript";
	return arg;
}

static int
read_all(uint8_t **out, size_t *out_len)
{
	size_t cap = 8192, len = 0;
	uint8_t *buf = malloc(cap);

	if (buf == NULL)
		return -1;
	for (;;) {
		ssize_t n;

		if (len == cap) {
			uint8_t *nbuf;

			cap *= 2;
			nbuf = realloc(buf, cap);
			if (nbuf == NULL) {
				free(buf);
				return -1;
			}
			buf = nbuf;
		}
		n = read(STDIN_FILENO, buf + len, cap - len);
		if (n < 0) {
			free(buf);
			return -1;
		}
		if (n == 0)
			break;
		len += (size_t)n;
	}
	*out = buf;
	*out_len = len;
	return 0;
}

int
main(int argc, char *argv[])
{
	const char *pboard = "com.apple.pasteboard.clipboard";
	const char *uti = "public.utf8-plain-text";
	mach_port_t svc = MACH_PORT_NULL;
	uint8_t *data = NULL;
	size_t data_len = 0;
	pb_status_t st;
	int i;

	/* Apple ignores unknown options and operands; so do we. */
	for (i = 1; i < argc; i++) {
		if (strcmp(argv[i], "-pboard") == 0 && i + 1 < argc)
			pboard = pboard_name(argv[++i]);
		else if (strcmp(argv[i], "-Prefer") == 0 && i + 1 < argc)
			uti = preferred_uti(argv[++i]);
	}
	if (read_all(&data, &data_len) != 0)
		err(1, "cannot read standard input");

	st = pboard_client_connect(&svc);
	if (st != PB_OK)
		errx(1, "cannot connect to pasteboard server (%d)", (int)st);
	st = pboard_client_open(svc, pboard, NULL, 0, NULL);
	if (st != PB_OK)
		errx(1, "cannot open pasteboard %s (%d)", pboard, (int)st);
	(void)pboard_client_clear(svc, pboard, NULL);
	st = pboard_client_put_flavor(svc, pboard, 0, uti, data, data_len, 0);
	if (st != PB_OK)
		errx(1, "cannot write pasteboard flavor %s (%d)", uti, (int)st);
	free(data);
	return 0;
}
