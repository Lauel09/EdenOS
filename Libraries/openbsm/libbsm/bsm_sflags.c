// SPDX-License-Identifier: MPL-2.0
#include <stdint.h>
#include <stddef.h>
#include <string.h>

static const struct {
	uint64_t bit;
	const char *name;
} flag_names[] = {
	{ 0x0001, "is_initial" },
	{ 0x0010, "has_graphic_access" },
	{ 0x0020, "has_tty" },
	{ 0x1000, "is_remote" },
	{ 0x2000, "has_console_access" },
	{ 0x4000, "has_authenticated" },
};

ssize_t
au_sflagstostr(uint64_t flags, size_t maxsize, char *buf)
{
	char joined[128];
	size_t len = 0;
	int first = 1;

	if (buf == NULL || maxsize == 0)
		return -1;
	joined[0] = '\0';
	for (size_t i = 0; i < sizeof(flag_names) / sizeof(flag_names[0]); i++) {
		const char *name;
		size_t nlen;
		if ((flags & flag_names[i].bit) == 0)
			continue;
		name = flag_names[i].name;
		nlen = strlen(name);
		if (!first) {
			joined[len++] = ',';
			joined[len] = '\0';
		}
		memcpy(joined + len, name, nlen + 1);
		len += nlen;
		first = 0;
	}
	if (len >= maxsize) {
		memcpy(buf, joined, maxsize - 1);
		buf[maxsize - 1] = '\0';
		return -1;
	}
	memcpy(buf, joined, len + 1);
	return (ssize_t)len;
}
