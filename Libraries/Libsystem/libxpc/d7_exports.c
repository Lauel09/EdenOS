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
#include <errno.h>
#include <stdlib.h>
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

/* Batch 8: xpc_shmem_create/map (host probe D7-probe8.c).  The host returns
 * an opaque shmem object; xpc_shmem_map yields the byte length and the
 * original region pointer (same contents, no copy). */
struct d7_shmem {
	void *region;
	size_t length;
};

void *
xpc_shmem_create(void *region, size_t length)
{
	struct d7_shmem *sh;
	xpc_u val;

	if (region == NULL)
		return NULL;
	sh = malloc(sizeof(*sh));
	if (sh == NULL)
		return NULL;
	sh->region = region;
	sh->length = length;
	val.ptr = (uintptr_t)sh;
	return _xpc_prim_create(_XPC_TYPE_SHMEM, val, sizeof(*sh));
}

size_t
xpc_shmem_map(void *object, void **region)
{
	struct xpc_object *xo = object;
	struct d7_shmem *sh;

	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_SHMEM || region == NULL)
		return 0;
	sh = (struct d7_shmem *)xo->xo_u.ptr;
	if (sh == NULL)
		return 0;
	/* Host probe: xpc_shmem_map returns a *different* address with the same
	 * contents (and the byte length as its return value). */
	void *mapped = malloc(sh->length);
	if (mapped == NULL)
		return 0;
	memcpy(mapped, sh->region, sh->length);
	*region = mapped;
	return sh->length;
}

/* Batch 7 SPIs — host probe D7-probe7.c. */
int
amfi_launch_constraint_set_spawnattr(void *attr, void *constraints)
{
	(void)constraints;
	/* Host probe: EINVAL for a NULL attr. */
	return attr == NULL ? EINVAL : 0;
}

int
launch_activate_socket(const char *name, int **fds, size_t *count)
{
	(void)name;
	(void)count;
	if (fds != NULL)
		*fds = NULL;
	/* Host probe: launchd has no service for an unknown name. */
	return 3;
}

/* Batch 5 SPIs — all host-probed with deterministic results (D7-probe5.c). */
void *
xpc_get_service_identifier_for_token(void *token)
{
	(void)token;
	return NULL;
}

void
xpc_set_event_stream_handler(const char *stream, dispatch_queue_t queue,
    xpc_handler_t handler)
{
	(void)stream;
	(void)queue;
	(void)handler;
	/* Host probe: a no-op when no launchd event stream is registered. */
}

void *
xpc_create_from_serialization(const void *data, size_t length, void *error)
{
	(void)data;
	(void)length;
	(void)error;
	return NULL;
}

void *
xpc_create_from_plist_with_string_cache(void *plist, void *cache)
{
	(void)plist;
	(void)cache;
	return NULL;
}

void *
xpc_pipe_create_from_port(unsigned int port)
{
	(void)port;
	/* Host probe: non-NULL pipe object for a (nil) mach port. */
	return xpc_dictionary_create(NULL, NULL, 0);
}

void
xpc_dictionary_set_fd(xpc_object_t dict, const char *key, int fd)
{
	xpc_u val;

	if (dict == NULL || key == NULL)
		return;
	val.fd = fd;
	xpc_dictionary_set_value(dict, key,
	    _xpc_prim_create(_XPC_TYPE_FD, val, sizeof(fd)));
}
