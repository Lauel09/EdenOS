/* SPDX-License-Identifier: MPL-2.0
 * XPC mpack round-trip check: nested dictionary of dictionaries, the shape
 * of launchd's list reply ("services" = label -> {pid, status}).
 */
#include <stdio.h>
#include <xpc/xpc.h>

#include "mpack.h"

extern void xpc2mpack_r(mpack_writer_t *, xpc_object_t, void *);
extern xpc_object_t mpack2xpc_r(mpack_node_t, void *, size_t, size_t *);

int
main(void)
{
	xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0);
	mpack_writer_t w;
	mpack_tree_t tree;
	xpc_object_t r;
	char *buf = NULL;
	size_t sz = 0, next = 0;
	int i;

	for (i = 0; i < 10; i++) {
		char k[16];
		xpc_object_t v = xpc_dictionary_create(NULL, NULL, 0);

		snprintf(k, sizeof(k), "svc%d", i);
		xpc_dictionary_set_int64(v, "pid", i);
		xpc_dictionary_set_int64(v, "status", 0);
		xpc_dictionary_set_value(d, k, v);
		xpc_release(v);
	}
	mpack_writer_init_growable(&w, &buf, &sz);
	xpc2mpack_r(&w, d, NULL);
	if (mpack_writer_destroy(&w) != mpack_ok) {
		printf("TRIP write-fail\n");
		return (1);
	}
	mpack_tree_init(&tree, buf, sz);
	r = mpack2xpc_r(mpack_tree_root(&tree), NULL, 0, &next);
	printf("TRIP bytes=%zu in=%zu out=%zu\n", sz,
	    xpc_dictionary_get_count(d),
	    r != NULL ? xpc_dictionary_get_count(r) : (size_t)-1);
	for (i = 0; i < 10; i++) {
		char k[16];
		xpc_object_t v;

		snprintf(k, sizeof(k), "svc%d", i);
		v = r != NULL ? xpc_dictionary_get_value(r, k) : NULL;
		printf("TRIP %s %s\n", k,
		    v != NULL && xpc_get_type(v) == XPC_TYPE_DICTIONARY ?
		    "dict" : v != NULL ? "other" : "missing");
	}
	return (0);
}
