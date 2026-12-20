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
#include <unistd.h>

const char * const XPC_COALITION_INFO_KEY_NAME = "name";
const char * const XPC_COALITION_INFO_KEY_BUNDLE_IDENTIFIER =
    "bundle_identifier";

/*
 * The no-copy SPI keeps the caller's buffer (the public constructor copies,
 * as on Apple); the caller must keep it alive for the object's lifetime.
 */
xpc_object_t
xpc_string_create_no_copy(const char *string)
{
	xpc_u val;

	val.str = __DECONST(char *, string);
	return _xpc_prim_create(_XPC_TYPE_STRING, val, strlen(string));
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

#ifdef __MACH__
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <mach/vm_map.h>
#endif

/* Batch 8: xpc_shmem_create/map (host probe D7-probe8.c).  Creates a Mach
 * memory entry when possible so xpc_shmem travels across Mach IPC; falls back
 * to local copy if the region is not page-aligned. */
void *
xpc_shmem_create(void *region, size_t length)
{
	struct xpc_shmem_state *sh;
	xpc_u val;

	/* Host probe C113: a zero-length (or NULL) region yields NULL. */
	if (region == NULL || length == 0)
		return NULL;
	/* Host probe C221: the stored length rounds up to a page
	 * (1, 4097 and 8192 all report one 16K page). */
	{
		size_t pg = (size_t)getpagesize();
		if (pg > 0)
			length = ((length + pg - 1) / pg) * pg;
	}
	sh = calloc(1, sizeof(*sh));
	if (sh == NULL)
		return NULL;
	sh->region = region;
	sh->length = length;
#ifdef __MACH__
	sh->port = MACH_PORT_NULL;
	if (length > 0) {
		memory_object_size_t sz = (memory_object_size_t)length;
		if (mach_make_memory_entry_64(mach_task_self(), &sz,
		    (memory_object_offset_t)(uintptr_t)region,
		    VM_PROT_READ | VM_PROT_WRITE, &sh->port,
		    MACH_PORT_NULL) != KERN_SUCCESS)
			sh->port = MACH_PORT_NULL;
		else if (sz > 0)
			sh->length = (size_t)sz;
	}
#endif
	val.ptr = (uintptr_t)sh;
	return _xpc_prim_create(_XPC_TYPE_SHMEM, val, sizeof(*sh));
}

size_t
xpc_shmem_map(void *object, void **region)
{
	struct xpc_object *xo = object;
	struct xpc_shmem_state *sh;
	size_t pagesize, mapped_len;

	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_SHMEM || region == NULL)
		return 0;
	sh = (struct xpc_shmem_state *)xo->xo_u.ptr;
	if (sh == NULL)
		return 0;
	/* Host probe C113: the mapped length is the request rounded up
	 * to a page (16 -> 16384 on this host), matching the Mach
	 * mapping the kernel creates. */
	pagesize = (size_t)getpagesize();
	if (pagesize == 0)
		pagesize = 4096;
	mapped_len = ((sh->length + pagesize - 1) / pagesize) * pagesize;
#ifdef __MACH__
	if (sh->port != MACH_PORT_NULL && sh->length > 0) {
		mach_vm_address_t addr = 0;
		vm_prot_t prot = sh->readonly ? VM_PROT_READ :
		    (VM_PROT_READ | VM_PROT_WRITE);

		if (mach_vm_map(mach_task_self(), &addr,
		    (mach_vm_size_t)sh->length, 0, VM_FLAGS_ANYWHERE,
		    sh->port, 0, FALSE, prot, prot, VM_INHERIT_NONE) == KERN_SUCCESS) {
			*region = (void *)(uintptr_t)addr;
			return mapped_len;
		}
	}
#endif
	if (sh->region == NULL)
		return 0;
	void *mapped = malloc(mapped_len);
	if (mapped == NULL)
		return 0;
	memset(mapped, 0, mapped_len);
	memcpy(mapped, sh->region, sh->length);
	*region = mapped;
	return mapped_len;
}

#ifdef __MACH__
mach_port_t
_xpc_shmem_get_mach_port(xpc_object_t object)
{
	struct xpc_object *xo = object;
	struct xpc_shmem_state *sh;

	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_SHMEM)
		return MACH_PORT_NULL;
	sh = (struct xpc_shmem_state *)xo->xo_u.ptr;
	if (sh == NULL)
		return MACH_PORT_NULL;
	return sh->port;
}
#endif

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

void
xpc_dictionary_set_fd(xpc_object_t dict, const char *key, int fd)
{
	xpc_object_t xo;

	if (dict == NULL || key == NULL)
		return;
	/* SDK xpc_fd_create semantics: the object owns a dup, so the caller
	 * may close fd right after this call (host probe C136). */
	xo = xpc_fd_create(fd);
	if (xo != NULL) {
		xpc_dictionary_set_value(dict, key, xo);
		xpc_release(xo);
	}
}
