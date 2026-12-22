// SPDX-License-Identifier: MPL-2.0
/*
 * C125-probe.c - host/guest differential probe for libxpc breadth 3
 * (CANON Phase 1): binary plist (bplist00) decoding in
 * xpc_create_from_plist.
 *
 * Each line is "CASE <name>: <dump>", where <dump> is a normalized view of
 * the decoded object (type and value, dict keys sorted, no pointers or
 * object addresses), or NULL / SIGNAL n / EXIT n. The last line is
 * "C125-END cases=<n>". The host output (Apple libxpc) is committed beside
 * this file as C125-probe.host.txt; the guest must reproduce it exactly.
 * Every case runs in a forked child so a crash or hang is one verdict line.
 */
#include <xpc/xpc.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>

extern xpc_object_t xpc_create_from_plist(uint8_t *buf, size_t length);
extern const char *xpc_type_get_name(xpc_type_t type);

#include "C125-bplists.h"

static void
dump_obj(xpc_object_t o, int depth)
{
	if (o == NULL) { printf("NULL"); return; }
	if (depth > 80) { printf("DEPTH"); return; }
	xpc_type_t t = xpc_get_type(o);
	if (t == XPC_TYPE_NULL) { printf("null"); return; }
	if (t == XPC_TYPE_BOOL) { printf("bool:%d", xpc_bool_get_value(o)); return; }
	if (t == XPC_TYPE_INT64) { printf("int64:%lld", (long long)xpc_int64_get_value(o)); return; }
	if (t == XPC_TYPE_UINT64) { printf("uint64:%llu", (unsigned long long)xpc_uint64_get_value(o)); return; }
	if (t == XPC_TYPE_DOUBLE) { printf("double:%.17g", xpc_double_get_value(o)); return; }
	if (t == XPC_TYPE_DATE) { printf("date:%lld", (long long)xpc_date_get_value(o)); return; }
	if (t == XPC_TYPE_STRING) {
		const char *s = xpc_string_get_string_ptr(o);
		size_t n = xpc_string_get_length(o);
		printf("string[%zu]:", n);
		for (size_t i = 0; i < n; i++) printf("%02x", (unsigned char)s[i]);
		return;
	}
	if (t == XPC_TYPE_DATA) {
		const uint8_t *p = xpc_data_get_bytes_ptr(o);
		size_t n = xpc_data_get_length(o);
		printf("data[%zu]:", n);
		for (size_t i = 0; i < n && i < 4096; i++) printf("%02x", p[i]);
		if (n > 4096) printf("...");
		return;
	}
	if (t == XPC_TYPE_UUID) {
		const uint8_t *p = xpc_uuid_get_bytes(o);
		printf("uuid:");
		for (int i = 0; i < 16; i++) printf("%02x", p[i]);
		return;
	}
	if (t == XPC_TYPE_ARRAY) {
		size_t n = xpc_array_get_count(o);
		printf("array[%zu]{", n);
		for (size_t i = 0; i < n; i++) {
			if (i) printf(",");
			dump_obj(xpc_array_get_value(o, i), depth + 1);
		}
		printf("}");
		return;
	}
	if (t == XPC_TYPE_DICTIONARY) {
		size_t n = xpc_dictionary_get_count(o);
		printf("dict[%zu]{", n);
		const char **keys = calloc(n ? n : 1, sizeof(*keys));
		__block size_t ki = 0;
		xpc_dictionary_apply(o, ^bool(const char *k, xpc_object_t v) {
			(void)v;
			if (ki < n) keys[ki++] = k;
			return true;
		});
		for (size_t i = 0; i < ki; i++)
			for (size_t j = i + 1; j < ki; j++)
				if (strcmp(keys[i], keys[j]) > 0) {
					const char *x = keys[i];
					keys[i] = keys[j];
					keys[j] = x;
				}
		for (size_t i = 0; i < ki; i++) {
			if (i) printf(",");
			printf("%s=", keys[i]);
			dump_obj(xpc_dictionary_get_value(o, keys[i]), depth + 1);
		}
		free(keys);
		printf("}");
		return;
	}
	printf("other:%s", xpc_type_get_name(t));
}

static void
run_case(const char *name, const uint8_t *bytes, unsigned long len)
{
	fflush(stdout);
	pid_t pid = fork();
	if (pid == 0) {
		alarm(5);
		xpc_object_t o = xpc_create_from_plist((uint8_t *)bytes, len);
		printf("CASE %s: ", name);
		dump_obj(o, 0);
		printf("\n");
		_exit(0);
	}
	int st;
	waitpid(pid, &st, 0);
	if (WIFSIGNALED(st))
		printf("CASE %s: SIGNAL %d\n", name, WTERMSIG(st));
	else if (WEXITSTATUS(st) != 0)
		printf("CASE %s: EXIT %d\n", name, WEXITSTATUS(st));
}

int
main(void)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	for (unsigned i = 0; i < BP_CASE_COUNT; i++)
		run_case(bp_cases[i].name, bp_cases[i].bytes, bp_cases[i].len);

	const struct { const char *n; const char *b; size_t l; } bad[] = {
		{"magic_only", "bplist00", 8},
		{"truncated", "bplist00\xd1", 9},
		{"empty", "", 0},
		{"xml_prefix", "<?xml version=\"1.0\"?><plist><dict/></plist>", 44},
		{"magic_bad_trailer", "bplist00AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA", 40},
	};
	for (size_t i = 0; i < sizeof(bad)/sizeof(bad[0]); i++)
		run_case(bad[i].n, (const uint8_t *)bad[i].b, bad[i].l);
	printf("C125-END cases=%u\n", BP_CASE_COUNT + 5);
	return 0;
}
