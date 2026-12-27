/* SPDX-License-Identifier: MPL-2.0 */
/*
 * libsandbox.c -- Clean-room /usr/lib/libsandbox.1.dylib implementation.
 *
 * Semantics verified against host macOS /usr/lib/libsandbox.1.dylib probes:
 * - sandbox_create_params / sandbox_set_param / sandbox_free_params manage
 *   a mutable key-value parameter dictionary (NULL key/value -> -1, EINVAL;
 *   duplicate keys overwrite in place; empty keys/values allowed).
 * - sandbox_compile_string validates SBPL syntax and presence of a leading
 *   (version N) form, returning an allocated sandbox_profile_t with
 *   builtin=NULL and a non-empty metadata buffer (leaving *errorbuf untouched
 *   on success, or populating a heap-allocated diagnostic string on failure).
 * - sandbox_apply and sandbox_apply_container validate that profile is
 *   non-NULL and non-empty (returning -1 / EINVAL otherwise) and return 0
 *   under EdenOS FREEDOM policy without restricting owner file or process
 *   access.
 * - sandbox_free_params(NULL) and sandbox_free_profile(NULL) are safe no-ops.
 */

#include "libsandbox.h"

#include <ctype.h>
#include <errno.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct sandbox_param_entry {
	char *key;
	char *value;
};

struct sandbox_params {
	struct sandbox_param_entry *entries;
	size_t count;
	size_t capacity;
};

struct sb_blob_header {
	char magic[4];
	uint32_t format_version;
	uint32_t source_len;
	uint32_t param_count;
};

/* Process-wide answer for libsystem_sandbox: sandbox_check(self, NULL, 0). */
static _Atomic int sb_applied;

int
eden_sandbox_is_applied(void)
{
	return atomic_load_explicit(&sb_applied, memory_order_acquire);
}

static void
sb_set_error(char **errorbuf, const char *msg)
{
	if (errorbuf != NULL) {
		*errorbuf = strdup(msg);
	}
}

static const char *
sb_skip_ws_and_comments(const char *p)
{
	while (*p != '\0') {
		if (isspace((unsigned char)*p)) {
			p++;
		} else if (*p == ';') {
			while (*p != '\0' && *p != '\n') {
				p++;
			}
		} else {
			break;
		}
	}
	return p;
}

static int
sb_has_leading_version(const char *data)
{
	const char *p = sb_skip_ws_and_comments(data);
	const char *tok;
	size_t tok_len;

	if (*p != '(') {
		return 0;
	}
	p = sb_skip_ws_and_comments(p + 1);
	tok = p;
	while (*p != '\0' && !isspace((unsigned char)*p) && *p != '(' &&
	    *p != ')' && *p != ';') {
		p++;
	}
	tok_len = (size_t)(p - tok);
	if (tok_len != 7 || memcmp(tok, "version", 7) != 0) {
		return 0;
	}
	p = sb_skip_ws_and_comments(p);
	if (!isdigit((unsigned char)*p)) {
		return 0;
	}
	while (isdigit((unsigned char)*p)) {
		p++;
	}
	p = sb_skip_ws_and_comments(p);
	return *p == ')';
}

static int
sb_validate_sbpl(const char *data, char **errorbuf)
{
	const char *p;
	int depth = 0;
	int in_string = 0;
	int escaped = 0;

	if (data == NULL) {
		sb_set_error(errorbuf, "no version specified\n");
		return -1;
	}

	p = sb_skip_ws_and_comments(data);
	if (*p == '\0') {
		sb_set_error(errorbuf, "no version specified\n");
		return -1;
	}

	for (const char *c = p; *c != '\0'; c++) {
		if (in_string) {
			if (escaped) {
				escaped = 0;
			} else if (*c == '\\') {
				escaped = 1;
			} else if (*c == '"') {
				in_string = 0;
			}
			continue;
		}
		if (*c == ';') {
			while (c[1] != '\0' && c[1] != '\n') {
				c++;
			}
			continue;
		}
		if (*c == '"') {
			in_string = 1;
		} else if (*c == '(') {
			depth++;
		} else if (*c == ')') {
			depth--;
			if (depth < 0) {
				sb_set_error(errorbuf,
				    "syntax error: unexpected ')'\n");
				return -1;
			}
		}
	}

	if (in_string) {
		sb_set_error(errorbuf, "syntax error: unterminated string\n");
		return -1;
	}
	if (depth != 0) {
		sb_set_error(errorbuf, "syntax error: expecting ')'\n");
		return -1;
	}
	if (!sb_has_leading_version(data)) {
		sb_set_error(errorbuf, "no version specified\n");
		return -1;
	}
	return 0;
}

sandbox_params_t *
sandbox_create_params(void)
{
	return calloc(1, sizeof(struct sandbox_params));
}

int
sandbox_set_param(sandbox_params_t *params, const char *key, const char *value)
{
	char *kdup;
	char *vdup;

	if (params == NULL || key == NULL || value == NULL) {
		errno = EINVAL;
		return -1;
	}

	for (size_t i = 0; i < params->count; i++) {
		if (strcmp(params->entries[i].key, key) == 0) {
			vdup = strdup(value);
			if (vdup == NULL) {
				errno = ENOMEM;
				return -1;
			}
			free(params->entries[i].value);
			params->entries[i].value = vdup;
			return 0;
		}
	}

	if (params->count == params->capacity) {
		size_t new_cap = params->capacity == 0 ? 8 : params->capacity * 2;
		struct sandbox_param_entry *grown;

		if (new_cap < params->capacity ||
		    new_cap > SIZE_MAX / sizeof(*grown)) {
			errno = ENOMEM;
			return -1;
		}
		grown = realloc(params->entries, new_cap * sizeof(*grown));
		if (grown == NULL) {
			errno = ENOMEM;
			return -1;
		}
		params->entries = grown;
		params->capacity = new_cap;
	}

	kdup = strdup(key);
	if (kdup == NULL) {
		errno = ENOMEM;
		return -1;
	}
	vdup = strdup(value);
	if (vdup == NULL) {
		free(kdup);
		errno = ENOMEM;
		return -1;
	}

	params->entries[params->count].key = kdup;
	params->entries[params->count].value = vdup;
	params->count++;
	return 0;
}

void
sandbox_free_params(sandbox_params_t *params)
{
	if (params == NULL) {
		return;
	}
	for (size_t i = 0; i < params->count; i++) {
		free(params->entries[i].key);
		free(params->entries[i].value);
	}
	free(params->entries);
	free(params);
}

sandbox_profile_t *
sandbox_compile_string(const char *data, sandbox_params_t *params,
    char **errorbuf)
{
	sandbox_profile_t *profile;
	struct sb_blob_header hdr;
	size_t src_len;
	size_t total_size;
	uint8_t *buf;
	size_t off;
	size_t pcount;

	if (sb_validate_sbpl(data, errorbuf) != 0) {
		return NULL;
	}

	src_len = strlen(data);
	pcount = params != NULL ? params->count : 0;
	total_size = sizeof(hdr) + src_len + 1;

	for (size_t i = 0; i < pcount; i++) {
		size_t klen = strlen(params->entries[i].key) + 1;
		size_t vlen = strlen(params->entries[i].value) + 1;
		if (total_size > SIZE_MAX - klen - vlen) {
			sb_set_error(errorbuf, "profile too large\n");
			errno = ENOMEM;
			return NULL;
		}
		total_size += klen + vlen;
	}

	profile = calloc(1, sizeof(*profile));
	if (profile == NULL) {
		sb_set_error(errorbuf, "out of memory\n");
		errno = ENOMEM;
		return NULL;
	}

	buf = malloc(total_size);
	if (buf == NULL) {
		free(profile);
		sb_set_error(errorbuf, "out of memory\n");
		errno = ENOMEM;
		return NULL;
	}

	memcpy(hdr.magic, "EDSB", 4);
	hdr.format_version = 1;
	hdr.source_len = (uint32_t)src_len;
	hdr.param_count = (uint32_t)pcount;

	off = 0;
	memcpy(buf + off, &hdr, sizeof(hdr));
	off += sizeof(hdr);
	memcpy(buf + off, data, src_len + 1);
	off += src_len + 1;

	for (size_t i = 0; i < pcount; i++) {
		size_t klen = strlen(params->entries[i].key) + 1;
		size_t vlen = strlen(params->entries[i].value) + 1;
		memcpy(buf + off, params->entries[i].key, klen);
		off += klen;
		memcpy(buf + off, params->entries[i].value, vlen);
		off += vlen;
	}

	profile->builtin = NULL;
	profile->data = buf;
	profile->size = off;
	return profile;
}

int
sandbox_apply_container(sandbox_profile_t *profile, const char *container)
{
	(void)container;
	if (profile == NULL ||
	    (profile->builtin == NULL &&
		(profile->data == NULL || profile->size == 0))) {
		errno = EINVAL;
		return -1;
	}
	/* EdenOS FREEDOM policy: never lock down owner file/process access. */
	atomic_store_explicit(&sb_applied, 1, memory_order_release);
	return 0;
}

int
sandbox_apply(sandbox_profile_t *profile)
{
	return sandbox_apply_container(profile, NULL);
}

void
sandbox_free_profile(sandbox_profile_t *profile)
{
	if (profile == NULL) {
		return;
	}
	free(profile->builtin);
	free(profile->data);
	free(profile);
}
