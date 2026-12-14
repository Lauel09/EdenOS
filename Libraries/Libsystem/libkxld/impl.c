/* SPDX-License-Identifier: MPL-2.0 */
/* libkxld: SDK tbd exports (no version). Host probe: effective page size
 * defaults to the host page size, kxld_set_cross_link_page_size overrides
 * it verbatim, round_page_cross_safe rounds up to it (0 stays 0),
 * validate_copyright_string returns 0 for every probed non-NULL string,
 * kaslr_offsets/count/index are NULL/0/0. Link/context entry points need
 * a kxld context whose layout is INFO_NEEDED; homed with EDEN_UNIMPL_LOG. */
#include <stddef.h>
#include <unistd.h>
#include "../eden_unimpl.h"

void *kaslr_offsets = NULL;
int kaslr_offsets_count = 0;
int kaslr_offsets_index = 0;

static unsigned long kx_page_size;

void kxld_set_cross_link_page_size(unsigned long size)
{
	kx_page_size = size;
}

unsigned long kxld_get_effective_page_size(void *ctx)
{
	(void)ctx;
	if (kx_page_size)
		return kx_page_size;
	return (unsigned long)sysconf(_SC_PAGESIZE);
}

unsigned long kxld_round_page_cross_safe(unsigned long size)
{
	unsigned long ps = kxld_get_effective_page_size(NULL);
	if (size == 0 || ps == 0)
		return size;
	return ((size + ps - 1) / ps) * ps;
}

int kxld_validate_copyright_string(const char *str)
{
	(void)str;
	return 0;
}

int isOldInterface(void *ctx)
{
	EDEN_UNIMPL_LOG("libkxld", isOldInterface);
	(void)ctx;
	return 0;
}

int isSplitKext(void *ctx)
{
	EDEN_UNIMPL_LOG("libkxld", isSplitKext);
	(void)ctx;
	return 0;
}

void *kxld_create_context(void *arg)
{
	EDEN_UNIMPL_LOG("libkxld", kxld_create_context);
	(void)arg;
	return NULL;
}

void kxld_destroy_context(void *ctx)
{
	EDEN_UNIMPL_LOG("libkxld", kxld_destroy_context);
	(void)ctx;
}

long kxld_link_file(void)
{
	EDEN_UNIMPL_LOG("libkxld", kxld_link_file);
	return 0;
}

long kxld_link_split_file(void)
{
	EDEN_UNIMPL_LOG("libkxld", kxld_link_split_file);
	return 0;
}
