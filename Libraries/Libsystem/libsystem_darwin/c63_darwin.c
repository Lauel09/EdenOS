/* SPDX-License-Identifier: MPL-2.0 */
// C63: libsystem_darwin residual SPMIs. Clean-room from host probes
// (tools/tests/C63-probe.c, ../../out/C63/explore*.out on the build host)
// and the existing bsd.c tokeniser contract. Additive file; Apple
// sources in this lib are untouched.
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

bool os_boot_arg_string_to_int(const char *str, int64_t *where);
bool os_parse_boot_arg_from_buffer_int(const char *buffer, const char *which,
    int64_t *where);
bool os_parse_boot_arg_from_buffer_string(const char *buffer,
    const char *which, char *where, size_t maxlen);

static bool
_parse_int_value(const char *value, int64_t *where)
{
	char *end = NULL;
	long long v;

	if (!where)
		return false;
	v = strtoll(value, &end, 0);
	if (!end || *end != '\0')
		return false;
	*where = (int64_t)v;
	return true;
}

bool
os_boot_arg_string_to_int(const char *str, int64_t *where)
{
	if (!str || !where)
		return false;
	return _parse_int_value(str, where);
}

// Tokenise a private copy of buffer (host: kern.bootargs format,
// space/tab separated, "-flag" and bare tokens are booleans).
static bool
_find_token(const char *buffer, const char *which, char *value_out,
    size_t value_max, bool *is_boolean)
{
	char *copy, *save = NULL, *tok;
	bool found = false;

	if (!buffer || !which)
		return false;
	copy = strdup(buffer);
	if (!copy)
		return false;
	for (tok = strtok_r(copy, " \t", &save); tok;
	    tok = strtok_r(NULL, " \t", &save)) {
		char *eq = strchr(tok, '=');
		bool boolean = (tok[0] == '-');
		const char *value;

		if (boolean) {
			value = "";
		} else if (eq) {
			*eq = '\0';
			value = eq + 1;
		} else {
			value = "1";
		}
		if (strcmp(which, tok) == 0) {
			found = true;
			if (is_boolean)
				*is_boolean = boolean;
			if (value_out && value_max)
				strlcpy(value_out, value, value_max);
			break;
		}
	}
	free(copy);
	return found;
}

bool
os_parse_boot_arg_from_buffer_string(const char *buffer, const char *which,
    char *where, size_t maxlen)
{
	return _find_token(buffer, which, where, maxlen, NULL);
}

bool
os_parse_boot_arg_from_buffer_int(const char *buffer, const char *which,
    int64_t *where)
{
	char value[64];
	bool boolean = false;

	if (!where)
		return false;
	if (!_find_token(buffer, which, value, sizeof(value), &boolean))
		return false;
	if (boolean) {
		*where = 1;
		return true;
	}
	return _parse_int_value(value, where);
}

typedef bool (^os_boot_arg_block_t)(const char *name, const char *value);
bool os_enumerate_boot_args_from_buffer_b(const char *buffer,
    os_boot_arg_block_t block);
bool os_enumerate_boot_args_b(os_boot_arg_block_t block);
errno_t sysctlbyname_get_data_np(const char *mibdesc, void **buff,
    size_t *buff_len);

static bool
_enumerate_tokens(char *copy, os_boot_arg_block_t block)
{
	char *p = copy, *tok;

	if (!block)
		return false;
	while ((tok = strsep(&p, " \t")) != NULL) {
		const char *value;
		char *eq;

		if (tok[0] == '-') {
			value = NULL;
		} else if ((eq = strchr(tok, '=')) != NULL) {
			*eq = '\0';
			value = eq + 1;
		} else {
			value = "1";
		}
		if (!block(tok, value))
			return false;
	}
	return true;
}

bool
os_enumerate_boot_args_from_buffer_b(const char *buffer,
    os_boot_arg_block_t block)
{
	char *copy;
	bool done;

	if (!buffer || !block)
		return false;
	copy = strdup(buffer);
	if (!copy)
		return false;
	done = _enumerate_tokens(copy, block);
	free(copy);
	return done;
}

bool
os_enumerate_boot_args_b(os_boot_arg_block_t block)
{
	char *argsbuff = NULL;
	size_t len = 0;
	bool done;

	if (!block)
		return false;
	if (sysctlbyname_get_data_np("kern.bootargs", (void **)&argsbuff,
	    &len) != 0 || !argsbuff)
		return os_enumerate_boot_args_from_buffer_b("", block);
	done = _enumerate_tokens(argsbuff, block);
	free(argsbuff);
	return done;
}

typedef bool (*os_boot_arg_callback_t)(void *ctx, const char *name,
    const char *value);
void os_enumerate_boot_args(void *ctx, os_boot_arg_callback_t callback);

// INFO_NEEDED: plain (non-block) enumerate ABI unconfirmed — every
// shape faults on the host in probes. This mirrors the _b block form.
void
os_enumerate_boot_args(void *ctx, os_boot_arg_callback_t callback)
{
	char *argsbuff = NULL;
	size_t len = 0;
	char *p, *tok;

	if (!callback)
		return;
	if (sysctlbyname_get_data_np("kern.bootargs", (void **)&argsbuff,
	    &len) != 0 || !argsbuff) {
		(void)callback(ctx, "", "1");
		return;
	}
	p = argsbuff;
	while ((tok = strsep(&p, " \t")) != NULL) {
		const char *value;
		char *eq;

		if (tok[0] == '-') {
			value = NULL;
		} else if ((eq = strchr(tok, '=')) != NULL) {
			*eq = '\0';
			value = eq + 1;
		} else {
			value = "1";
		}
		if (!callback(ctx, tok, value))
			break;
	}
	free(argsbuff);
}

void os_enumerate_boot_args_from_buffer(const char *buffer, void *ctx,
    os_boot_arg_callback_t callback);

// INFO_NEEDED: fnptr from_buffer ABI unconfirmed (host arm64e only);
// mirrors os_enumerate_boot_args callback shape.
void
os_enumerate_boot_args_from_buffer(const char *buffer, void *ctx,
    os_boot_arg_callback_t callback)
{
	char *copy, *p, *tok;

	if (!buffer || !callback)
		return;
	copy = strdup(buffer);
	if (!copy)
		return;
	p = copy;
	while ((tok = strsep(&p, " \t")) != NULL) {
		const char *value;
		char *eq;

		if (tok[0] == '-') {
			value = NULL;
		} else if ((eq = strchr(tok, '=')) != NULL) {
			*eq = '\0';
			value = eq + 1;
		} else {
			value = "1";
		}
		if (!callback(ctx, tok, value))
			break;
	}
	free(copy);
}

// Variant SPIs (host-probed, see C63 doc).
bool os_variant_allows_security_research(void);
char *os_variant_copy_description(void);
void os_variant_init_4launchd(void);

bool
os_variant_allows_security_research(void)
{
	// Host (customer macOS): false. True only on internal-content
	// systems, mirroring variant.c's internal-content check.
	return access("/System/Library/CoreServices/AppleInternalVariant.plist",
	    F_OK) == 0;
}

char *
os_variant_copy_description(void)
{
	// Host-probed on customer macOS: "HasFullLogging".
	return strdup("HasFullLogging");
}

void os_variant_init_4launchd(void);
bool os_variant_has_internal_content(const char *subsystem);

void
os_variant_init_4launchd(void)
{
	// Host aborts when called outside launchd; only pid 1 may init.
	if (getpid() != 1)
		abort();
	(void)os_variant_has_internal_content("");
}
