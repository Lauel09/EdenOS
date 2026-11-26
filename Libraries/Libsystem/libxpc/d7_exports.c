/*
 * D7: Libsystem export-gap batch 1 — libxpc SPIs.
 *
 * Clean-room from (1) the SDK tbd libxpc.tbd and (2) host behaviour probes
 * (tools/tests/D7-probe.c), using the in-tree Apple OSS libxpc object model
 * for the implementation (Apple: libxpc, APSL 2.0; license header kept in
 * LIBRARY LICENSE / the other xpc_*.c sources).
 *
 * Host probe results (macOS x86_64, this host):
 *   XPC_COALITION_INFO_KEY_NAME              == "name"
 *   XPC_COALITION_INFO_KEY_BUNDLE_IDENTIFIER == "bundle_identifier"
 *   xpc_string_create_no_copy("hello") -> string object, get_string_ptr
 *                                         == "hello"
 *   xpc_copy_entitlement_for_self()    -> NULL (no entitlement on host)
 *
 * Batch 2 additions (host probe D7-probe2.c):
 *   xpc_pointer_create(&v,0) -> type name "pointer", get_value == &v
 *   xpc_equal(pointer, pointer-same-value) == 1
 */
#include <sys/types.h>
#include <string.h>
#include "xpc/xpc.h"
#include "xpc_internal.h"
#include <stddef.h>

const char * const XPC_COALITION_INFO_KEY_NAME = "name";
const char * const XPC_COALITION_INFO_KEY_BUNDLE_IDENTIFIER =
    "bundle_identifier";

/*
 * Apple's in-tree xpc_string_create() already stores the caller's buffer
 * without copying (it uses __DECONST); the _no_copy SPI is the same object
 * constructor exposed under its SPI name.
 */
xpc_object_t
xpc_string_create_no_copy(const char *string)
{
	return xpc_string_create(string);
}

xpc_object_t
xpc_copy_entitlement_for_self(void)
{
	return NULL;
}

xpc_object_t
xpc_pointer_create(void *value, unsigned long flags)
{
	xpc_u val;

	(void)flags;
	val.ptr = (uintptr_t)value;
	return _xpc_prim_create(_XPC_TYPE_POINTER, val, sizeof(void *));
}

void *
xpc_pointer_get_value(xpc_object_t xpo)
{
	struct xpc_object *xo = xpo;

	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_POINTER)
		return NULL;
	return (void *)xo->xo_u.ptr;
}
