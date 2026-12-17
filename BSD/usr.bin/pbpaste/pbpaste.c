/* SPDX-License-Identifier: MPL-2.0 */
/*
 * pbpaste - write a pasteboard flavor to standard output (EdenOS).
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
write_all(const uint8_t *buf, size_t len)
{
	while (len > 0) {
		ssize_t n = write(STDOUT_FILENO, buf, len);

		if (n < 0)
			return -1;
		buf += n;
		len -= (size_t)n;
	}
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
	uint32_t count = 0, flags = 0;
	uint64_t item_id = 0;
	pb_status_t st;
	int i, rc = 0;

	/* Apple ignores unknown options and operands; so do we. */
	for (i = 1; i < argc; i++) {
		if (strcmp(argv[i], "-pboard") == 0 && i + 1 < argc)
			pboard = pboard_name(argv[++i]);
		else if (strcmp(argv[i], "-Prefer") == 0 && i + 1 < argc)
			uti = preferred_uti(argv[++i]);
	}

	st = pboard_client_connect(&svc);
	if (st != PB_OK)
		errx(1, "cannot connect to pasteboard server (%d)", (int)st);
	st = pboard_client_open(svc, pboard, NULL, 0, NULL);
	if (st != PB_OK)
		errx(1, "cannot open pasteboard %s (%d)", pboard, (int)st);
	st = pboard_client_get_item_count(svc, pboard, &count);
	if (st != PB_OK)
		errx(1, "cannot read pasteboard %s (%d)", pboard, (int)st);
	if (count == 0)
		return 0;
	st = pboard_client_get_item_id(svc, pboard, 0, &item_id);
	if (st != PB_OK)
		errx(1, "cannot read pasteboard item (%d)", (int)st);
	st = pboard_client_get_flavor_data(svc, pboard, item_id, uti,
	    &data, &data_len, &flags);
	/* Apple falls back to plain text when the preferred flavor is absent. */
	if (st == PB_ERR_NOT_FOUND && strcmp(uti, "public.utf8-plain-text") != 0) {
		uti = "public.utf8-plain-text";
		st = pboard_client_get_flavor_data(svc, pboard, item_id, uti,
		    &data, &data_len, &flags);
	}
	if (st == PB_ERR_NOT_FOUND) {
		warnx("no %s data on pasteboard", uti);
		return 1;
	}
	if (st != PB_OK)
		errx(1, "cannot read pasteboard flavor %s (%d)", uti, (int)st);
	if (write_all(data, data_len) != 0)
		rc = 1;
	free(data);
	return rc;
}
