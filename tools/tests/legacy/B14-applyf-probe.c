// SPDX-License-Identifier: MPL-2.0
// Host probe: does xpc_dictionary_apply_f honor the callback's bool return?
#include <xpc/xpc.h>
#include <dlfcn.h>
#include <stdio.h>

typedef bool (*applyf_t)(xpc_object_t, void *, bool (*)(const char *, xpc_object_t, void *));

static int n;

static bool
cb(const char *k, xpc_object_t v, void *ctx)
{
	(void)v; (void)ctx;
	n++;
	printf("CB %s n=%d\n", k, n);
	return (n < 2);
}

void probe_array(void);

int
main(void)
{
	void *h = dlopen("/usr/lib/system/libxpc.dylib", RTLD_NOW);
	applyf_t f = h ? (applyf_t)dlsym(h, "xpc_dictionary_apply_f") : NULL;
	xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0);
	bool r;

	if (f == NULL) { printf("no symbol\n"); return 1; }
	xpc_dictionary_set_int64(d, "a", 1);
	xpc_dictionary_set_int64(d, "b", 2);
	xpc_dictionary_set_int64(d, "c", 3);
	r = f(d, NULL, cb);
	printf("result=%d visited=%d\n", r, n);
	n = 0;
	r = f(d, NULL, cb);
	printf("second result=%d visited=%d\n", r, n);
	probe_array();
	return 0;
}

typedef bool (*aapplyf_t)(xpc_object_t, void *, bool (*)(size_t, xpc_object_t, void *));

static bool
acb(size_t i, xpc_object_t v, void *ctx)
{
	(void)v; (void)ctx;
	printf("ACB %zu\n", i);
	return (i < 1);
}

void
probe_array(void)
{
	void *h = dlopen("/usr/lib/system/libxpc.dylib", RTLD_NOW);
	aapplyf_t f = h ? (aapplyf_t)dlsym(h, "xpc_array_apply_f") : NULL;
	xpc_object_t a = xpc_array_create(NULL, 0);
	bool r;

	if (f == NULL) { printf("no array symbol\n"); return; }
	xpc_array_append_value(a, xpc_int64_create(1));
	xpc_array_append_value(a, xpc_int64_create(2));
	xpc_array_append_value(a, xpc_int64_create(3));
	r = f(a, NULL, acb);
	printf("array result=%d\n", r);
}
