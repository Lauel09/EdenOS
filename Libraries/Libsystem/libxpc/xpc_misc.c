/*
 * Original code Copyright 2014-2015 iXsystems, Inc.
 * Port to ravynOS Copyright 2026 Zoe Knox
 * All rights reserved
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted providing that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY
 * DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
 * STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING
 * IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 *
 */

#include <string.h>
#include <sys/types.h>
#include <errno.h>
#include <sbuf.h>
#include <stdatomic.h>
#include <assert.h>
#include <syslog.h>
#include <pthread.h>
#include <fcntl.h>
#include <unistd.h>
#include <time.h>
#ifdef __MACH__
#include <mach/mach.h>
#endif
#include "xpc/xpc.h"
#include "xpc/launchd.h"
#include "xpc_internal.h"
#include <Block.h>

#define RECV_BUFFER_SIZE	65536

extern size_t xpc_string_cache_get_count(xpc_object_t);
extern const char *xpc_string_cache_get_name(xpc_object_t, size_t);

static void xpc_copy_description_level(xpc_object_t obj, struct sbuf *sbuf,
    int level);

extern struct xpc_transport unix_transport __attribute__((weak));
extern struct xpc_transport mach_transport __attribute__((weak));
extern char *xpc_activity_copy_identifier(xpc_activity_t);
static struct xpc_transport *selected_transport = NULL;

char *strerror(int);
char *strdup(const char *);

struct xpc_transport *
xpc_get_transport()
{
	return &mach_transport;
}

static void
xpc_dictionary_destroy(struct xpc_object *dict)
{
	struct xpc_dict_head *head;
	struct xpc_dict_pair *p, *ptmp;

	head = &dict->xo_dict;

	TAILQ_FOREACH_SAFE(p, head, xo_link, ptmp) {
		TAILQ_REMOVE(head, p, xo_link);
		xpc_release(p->value);
		free(p->key);
		free(p);
	}
}

static void
xpc_array_destroy(struct xpc_object *array)
{
	size_t i;

	for (i = 0; i < array->xo_size; i++)
		xpc_release(array->xo_array.items[i]);
	free(array->xo_array.items);
}

static int
xpc_pack(struct xpc_object *xo, void **buf, uint64_t id, size_t *size,
    struct xpc_resource_list *list)
{
	struct xpc_frame_header *header;
	mpack_writer_t writer;
	char *packed = NULL, *ret;
	size_t packed_size = 0;

	mpack_writer_init_growable(&writer, &packed, &packed_size);
	xpc2mpack_r(&writer, xo, list);

	if (mpack_writer_destroy(&writer) != mpack_ok) {
		free(packed);
		return (-1);
	}

	ret = malloc(packed_size + sizeof(*header));
	memset(ret, 0, packed_size + sizeof(*header));

	header = (struct xpc_frame_header *)ret;
	header->length = packed_size;
	header->id = id;
	header->version = XPC_PROTOCOL_VERSION;
	if (xo->xo_flags & _XPC_EXPECTS_REPLY)
		header->spare[0] = 1;
	/* Internal wire bit (both ends are this library): marks a true
	 * reply so the receiver can tell it from a plain dictionary
	 * (host probe C111 reply_plain). */
	if (xo->xo_flags & _XPC_IS_REPLY)
		header->spare[0] |= 2;

	memcpy(ret + sizeof(*header), packed, packed_size);
	*buf = ret;
	*size = packed_size + sizeof(*header);

	free(packed);
	return (0);
}

struct xpc_object *
xpc_unpack(void *buf, size_t size, struct xpc_resource *res, size_t nres)
{
	mpack_tree_t tree;
	struct xpc_object *xo;
	size_t next = 0;

	mpack_tree_init(&tree, (const char *)buf, size);
	if (mpack_tree_error(&tree) != mpack_ok) {
		debugf("unpack failed: %d", mpack_tree_error(&tree))
		mpack_tree_destroy(&tree);
		return (NULL);
	}

	xo = mpack2xpc_r(mpack_tree_root(&tree), res, nres, &next);
	mpack_tree_destroy(&tree);
	return (xo);
}

void
xpc_object_destroy(struct xpc_object *xo)
{
	if (xo->xo_xpc_type == _XPC_TYPE_CONNECTION) {
		xpc_connection_destroy((struct xpc_connection *)xo);
		return;
	}

	if (xo->xo_xpc_type == _XPC_TYPE_DATA &&
	    (xo->xo_flags & _XPC_OWNS_DISPATCH)) {
		dispatch_release((dispatch_data_t)xo->xo_remote_conn);
		xo->xo_remote_conn = NULL;
	}

	if (xo->xo_remote_conn != NULL)
		xpc_release((xpc_object_t)xo->xo_remote_conn);

#ifdef __MACH__
	if (xo->xo_audit_token != NULL) {
		free(xo->xo_audit_token);
		xo->xo_audit_token = NULL;
	}
	if (xo->xo_reply_port != NULL) {
		mach_port_t rp = (mach_port_t)(uintptr_t)xo->xo_reply_port;
		xo->xo_reply_port = NULL;
		if (MACH_PORT_VALID(rp))
			(void)mach_port_deallocate(mach_task_self(), rp);
	}
#endif

	if (xo->xo_xpc_type == _XPC_TYPE_DICTIONARY)
		xpc_dictionary_destroy(xo);

	if (xo->xo_xpc_type == _XPC_TYPE_ARRAY)
		xpc_array_destroy(xo);

	if (xo->xo_xpc_type == _XPC_TYPE_DATA &&
	    (xo->xo_flags & _XPC_OWNS_BYTES))
		free((void *)xo->xo_ptr);

	if (xo->xo_xpc_type == _XPC_TYPE_STRING &&
	    (xo->xo_flags & _XPC_OWNS_BYTES))
		free((void *)xo->xo_str);

	if (xo->xo_xpc_type == _XPC_TYPE_FD && xo->xo_fd >= 0)
		close(xo->xo_fd);

#ifdef __MACH__
	/* Only a right this object acquired (minted or received) is
	 * released; extraction clears the port and the flag. */
	if ((xo->xo_flags & _XPC_PORT_OWNS) && xo->xo_port != MACH_PORT_NULL) {
		switch (xo->xo_xpc_type) {
		case _XPC_TYPE_MACH_SEND:
			mach_port_deallocate(mach_task_self(), xo->xo_port);
			break;
		case _XPC_TYPE_MACH_SEND_ONCE:
			mach_port_mod_refs(mach_task_self(), xo->xo_port,
			    MACH_PORT_RIGHT_SEND_ONCE, -1);
			break;
		case _XPC_TYPE_MACH_RECV:
			mach_port_mod_refs(mach_task_self(), xo->xo_port,
			    MACH_PORT_RIGHT_RECEIVE, -1);
			break;
		}
	}
#endif

	if (xo->xo_xpc_type == _XPC_TYPE_ENDPOINT) {
#ifdef __MACH__
		/* Deallocate only a send right this object actually
		 * acquired (xpc_endpoint_create may fail to acquire one
		 * from a dead listener port yet still vend an endpoint,
		 * as on the host). */
		if ((xo->xo_flags & _XPC_ENDPOINT_OWNS_PORT) &&
		    xo->xo_port != MACH_PORT_NULL)
			mach_port_deallocate(mach_task_self(), xo->xo_port);
#endif
	}

	if (xo->xo_xpc_type == _XPC_TYPE_SHMEM) {
		struct xpc_shmem_state *sh = (struct xpc_shmem_state *)xo->xo_u.ptr;
		if (sh != NULL) {
#ifdef __MACH__
			if (sh->port != MACH_PORT_NULL)
				mach_port_deallocate(mach_task_self(), sh->port);
#endif
			free(sh);
		}
	}

	if (xo->xo_xpc_type == _XPC_TYPE_RICH_ERROR) {
		struct xpc_rich_error_state *st =
		    (struct xpc_rich_error_state *)(uintptr_t)xo->xo_u.ptr;
		if (st != NULL) {
			free(st->desc);
			free(st);
		}
	}

	if (xo->xo_xpc_type == _XPC_TYPE_PEER_REQUIREMENT) {
		struct xpc_peer_requirement_state *pr =
		    (struct xpc_peer_requirement_state *)(uintptr_t)xo->xo_u.ptr;
		if (pr != NULL) {
			free(pr->str);
			if (pr->value != NULL)
				xpc_release(pr->value);
			if (pr->lwcr != NULL)
				xpc_release(pr->lwcr);
			free(pr);
		}
	}

	if (xo->xo_xpc_type == _XPC_TYPE_SESSION) {
		struct xpc_session_state *ss =
		    (struct xpc_session_state *)(uintptr_t)xo->xo_u.ptr;
		if (ss != NULL) {
			free(ss->name);
			if (ss->queue != NULL)
				dispatch_release(ss->queue);
			if (ss->conn != NULL) {
				if (ss->state == 1)
					xpc_connection_cancel(ss->conn);
				xpc_release(ss->conn);
			}
			if (ss->incoming_handler != NULL)
				_Block_release(ss->incoming_handler);
			if (ss->cancel_handler != NULL)
				_Block_release(ss->cancel_handler);
			if (ss->cancel_error != NULL)
				xpc_release(ss->cancel_error);
			if (ss->endpoint != NULL)
				xpc_release(ss->endpoint);
			free(ss);
		}
	}

	if (xo->xo_xpc_type == _XPC_TYPE_LISTENER) {
		struct xpc_listener_state *ls =
		    (struct xpc_listener_state *)(uintptr_t)xo->xo_u.ptr;
		if (ls != NULL) {
			free(ls->name);
			if (ls->queue != NULL)
				dispatch_release(ls->queue);
			if (ls->conn != NULL) {
				if (ls->state == 1)
					xpc_connection_cancel(ls->conn);
				xpc_release(ls->conn);
			}
			if (ls->incoming_handler != NULL)
				_Block_release(ls->incoming_handler);
			free(ls);
		}
	}

	free(xo);
}

xpc_object_t
xpc_retain(xpc_object_t obj)
{
	struct xpc_object *xo;

	xo = obj;
	if (xo == NULL || (xo->xo_flags & _XPC_IMMORTAL))
		return (obj);
	atomic_fetch_add(&xo->xo_refcnt, 1);
	return (obj);
}

void
xpc_release(xpc_object_t obj)
{
	struct xpc_object *xo;
	uint32_t old;

	xo = obj;
	if (xo == NULL || (xo->xo_flags & _XPC_IMMORTAL))
		return;
	old = atomic_fetch_add(&xo->xo_refcnt, -1);
	if (old > 1) {
		/* Only source-owned references may be left: cancel them
		 * so their cancel handlers drop the remaining refs. */
		if ((old == 2 || old == 3) &&
		    xo->xo_xpc_type == _XPC_TYPE_CONNECTION)
			xpc_connection_release_to_source(
			    (struct xpc_connection *)xo, old - 1);
		return;
	}

	xpc_object_destroy(xo);
}

const char *
xpc_strerror(int error)
{
	/* Host probe C269: launchd's own codes 107-164 have XPC texts that
	 * differ from libc's; everything else is plain strerror. */
	static const char *const launchd_errors[] = {
		[0] = "Malformed bundle",
		[1] = "Invalid path",
		[2] = "Invalid property list",
		[3] = "Invalid or missing service identifier",
		[4] = "Invalid or missing Program/ProgramArguments",
		[5] = "Could not find specified domain",
		[6] = "Could not find specified service",
		[7] = "The specified username does not exist",
		[8] = "The specified group does not exist",
		[9] = "Routine not yet implemented",
		[10] = "(n/a)",
		[11] = "Bad response from server",
		[12] = "Service is disabled",
		[13] = "Bad subsystem destination for request",
		[14] = "Path not searched for services",
		[15] = "Path had bad ownership/permissions",
		[16] = "Service stub created",
		[17] = "Domain is tearing down",
		[18] = "Domain does not support specified action",
		[19] = "Request type is no longer supported",
		[20] = "The specified service did not ship with the operating system",
		[21] = "The specified path is not a bundle",
		[22] = "The service was superseded by a later version",
		[23] = "The system encountered a condition where behavior was undefined",
		[24] = "Out of order requests",
		[25] = "Request for stale data",
		[26] = "Multiple errors were returned; see stderr",
		[27] = "Service cannot load in requested session",
		[28] = "Process is not managed",
		[29] = "Action not allowed on singleton service",
		[30] = "Service does not support the specified action",
		[31] = "Service cannot be loaded on this hardware",
		[32] = "Service cannot presently execute",
		[33] = "Service name is reserved or invalid",
		[34] = "Reentrancy avoided",
		[35] = "Operation only supported on development builds",
		[36] = "Requested entry was cached",
		[37] = "Requestor lacks required entitlement",
		[38] = "Endpoint is hidden",
		[39] = "Domain is in on-demand-only mode",
		[40] = "The specified service did not ship in the requestor's bundle",
		[41] = "The specified service path was not in the service cache",
		[42] = "Could not find a bundle of the given identifier through LaunchServices",
		[43] = "Operation not permitted while System Integrity Protection is engaged",
		[44] = "A complete hack",
		[45] = "Service cannot load in current boot environment",
		[46] = "Completely unexpected error",
		[47] = "Requestor is not a platform binary",
		[48] = "Refusing to execute/trust quarantined program/file",
		[49] = "Domain creation with that UID is not allowed anymore",
		[50] = "System service is not in system service allow list",
		[51] = "Service cannot be loaded on current os variant",
		[52] = "Sandbox restriction",
		[53] = "Service cannot be loaded with current boot-args",
		[54] = "Service cannot be launched because of BTM policy",
		[55] = "Codesigning issue",
		[56] = "Security policy issue",
		[57] = "Unknown error",
	};

	if (error >= 107 && error <= 164)
		return (launchd_errors[error - 107]);
	return (strerror(error));
}

char *
xpc_copy_description(xpc_object_t obj)
{
	char *result;
	struct sbuf *sbuf;

	sbuf = sbuf_new_auto();
	xpc_copy_description_level(obj, sbuf, 0);
	sbuf_finish(sbuf);
	result = strdup(sbuf_data(sbuf));
	sbuf_delete(sbuf);

	return (result);
}

static void
xpc_desc_indent(struct sbuf *sbuf, int level)
{
	int i;

	for (i = 0; i < level; i++)
		sbuf_printf(sbuf, "\t");
}

static void
xpc_copy_description_level(xpc_object_t obj, struct sbuf *sbuf, int level)
{
	struct xpc_object *xo = obj;

	if (obj == NULL) {
		sbuf_printf(sbuf, "<null value>");
		return;
	}

	switch (xo->xo_xpc_type) {
	case _XPC_TYPE_DICTIONARY:
	case _XPC_TYPE_ERROR:
		sbuf_printf(sbuf, "<dictionary: %p> { count = %zu, "
		    "transaction: %llu, voucher = %p, contents =\n", obj,
		    xpc_dictionary_get_count(obj),
		    (unsigned long long)((xo->xo_flags & _XPC_FROM_WIRE) ?
		    xo->xo_wire_id : 0), (void *)NULL);
		xpc_dictionary_apply(xo, ^(const char *k, xpc_object_t v) {
			xpc_desc_indent(sbuf, level + 1);
			sbuf_printf(sbuf, "\"%s\" => ", k);
			xpc_copy_description_level(v, sbuf, level + 1);
			sbuf_printf(sbuf, "\n");
			return ((bool)true);
		});
		xpc_desc_indent(sbuf, level);
		sbuf_printf(sbuf, "}");
		break;

	case _XPC_TYPE_ARRAY: {
		size_t count = xpc_array_get_count(obj);
		size_t capacity = 8;

		while (capacity < count)
			capacity *= 2;
		sbuf_printf(sbuf, "<array: %p> { count = %zu, "
		    "capacity = %zu, contents =\n", obj, count, capacity);
		xpc_array_apply(xo, ^(size_t idx, xpc_object_t v) {
			xpc_desc_indent(sbuf, level + 1);
			sbuf_printf(sbuf, "%zu: ", idx);
			xpc_copy_description_level(v, sbuf, level + 1);
			sbuf_printf(sbuf, "\n");
			return ((bool)true);
		});
		xpc_desc_indent(sbuf, level);
		sbuf_printf(sbuf, "}");
		break;
	}

	case _XPC_TYPE_BOOL:
		sbuf_printf(sbuf, "<bool: %p>: %s", obj,
		    xpc_bool_get_value(obj) ? "true" : "false");
		break;

	case _XPC_TYPE_STRING: {
		const char *str = xpc_string_get_string_ptr(obj);

		sbuf_printf(sbuf, "<string: %p> { string cache = %p, "
		    "length = %zu, contents = \"%s\" }", obj, (void *)NULL,
		    str ? strlen(str) : 0, str ? str : "");
		break;
	}

	case _XPC_TYPE_INT64:
		sbuf_printf(sbuf, "<int64: %p>: %lld", obj,
		    (long long)xpc_int64_get_value(obj));
		break;

	case _XPC_TYPE_UINT64:
		sbuf_printf(sbuf, "<uint64: %p>: %llu", obj,
		    (unsigned long long)xpc_uint64_get_value(obj));
		break;

	case _XPC_TYPE_DOUBLE:
		sbuf_printf(sbuf, "<double: %p>: %f", obj,
		    xpc_double_get_value(obj));
		break;

	case _XPC_TYPE_DATE: {
		/* Host probe C144: the ns value is divided as unsigned
		 * before localtime; a negative date renders in 2554. */
		time_t secs = (time_t)((uint64_t)xo->xo_int / 1000000000ULL);
		struct tm tm;
		char datebuf[64] = "";

		if (localtime_r(&secs, &tm) != NULL)
			strftime(datebuf, sizeof(datebuf),
			    "%a %b %d %H:%M:%S %Y %Z", &tm);
		sbuf_printf(sbuf, "<date: %p> %s (approx)", obj, datebuf);
		break;
	}

	case _XPC_TYPE_DATA: {
		const void *bytes = xpc_data_get_bytes_ptr(obj);
		size_t len = xpc_data_get_length(obj);
		size_t i;

		sbuf_printf(sbuf, "<data: %p>: { length = %zu bytes, "
		    "contents = 0x", obj, len);
		for (i = 0; i < len; i++)
			sbuf_printf(sbuf, "%02x",
			    ((const unsigned char *)bytes)[i]);
		sbuf_printf(sbuf, " }");
		break;
	}

	case _XPC_TYPE_UUID: {
		const uint8_t *u = xpc_uuid_get_bytes(obj);

		sbuf_printf(sbuf, "<uuid: %p> "
		    "%02X%02X%02X%02X-%02X%02X-%02X%02X-%02X%02X-"
		    "%02X%02X%02X%02X%02X%02X", obj,
		    u[0], u[1], u[2], u[3], u[4], u[5], u[6], u[7],
		    u[8], u[9], u[10], u[11], u[12], u[13], u[14], u[15]);
		break;
	}

	case _XPC_TYPE_FD: {
		char pathbuf[1024];
		const char *path = "(null)";

		if (fcntl(xo->xo_fd, F_GETPATH, pathbuf) == 0)
			path = pathbuf;
		sbuf_printf(sbuf, "<fd: %p> { type = "
		    "(invalid descriptor), path = %s }", obj, path);
		break;
	}

	case _XPC_TYPE_ENDPOINT:
		sbuf_printf(sbuf, "<endpoint>");
		break;

	case _XPC_TYPE_CONNECTION: {
		/* Host probe C282: name (anonymous when NULL), listener flag,
		 * and the peer credentials; a named client before connect
		 * reports pid 0 and euid/egid/asid -1. */
		const char *name = xpc_connection_get_name(obj);
		bool listener = (((struct xpc_connection *)xo)->xc_flags &
		    XPC_CONNECTION_MACH_SERVICE_LISTENER) != 0;

		sbuf_printf(sbuf, "<connection: %p> { name = %s, "
		    "listener = %s, pid = %d, euid = %u, egid = %u, "
		    "asid = %u }", obj, name ? name : "(anonymous)",
		    listener ? "true" : "false",
		    (int)xpc_connection_get_pid(obj),
		    (unsigned)xpc_connection_get_euid(obj),
		    (unsigned)xpc_connection_get_egid(obj),
		    (unsigned)xpc_connection_get_asid(obj));
		break;
	}

	case _XPC_TYPE_SHMEM: {
		/* Host probe C282: the page-rounded length and its page
		 * count ("1 page", "2 pages"). */
		struct xpc_shmem_state *sh = (void *)xo->xo_u.ptr;
		size_t len = sh ? sh->length : 0;
		size_t page = (size_t)getpagesize();
		size_t pages = page ? len / page : 0;

		sbuf_printf(sbuf, "<shmem: %p>: %zu bytes (%zu page%s)", obj,
		    len, pages, pages == 1 ? "" : "s");
		break;
	}

	case _XPC_TYPE_MACH_SEND: {
#ifdef __MACH__
		/* Host probe C282: the port name and its send urefs. */
		mach_port_urefs_t refs = 0;

		if (mach_port_get_refs(mach_task_self(), xo->xo_port,
		    MACH_PORT_RIGHT_SEND, &refs) != KERN_SUCCESS)
			refs = 0;
		sbuf_printf(sbuf, "<mach send right: %p> { name = %u, "
		    "right = send, urefs = %u }", obj, (unsigned)xo->xo_port,
		    (unsigned)refs);
#else
		sbuf_printf(sbuf, "<mach send right: %p>", obj);
#endif
		break;
	}

	case _XPC_TYPE_MACH_RECV:
		/* Host probe C332 desc 2: the port name, hex-prefixed. */
		sbuf_printf(sbuf, "<mach receive right: %p> { name = 0x%x, "
		    "right = receive }", obj, (unsigned)xo->xo_port);
		break;

	case _XPC_TYPE_POINTER:
		/* Host probe C332 desc 1: the wrapped pointer after the
		 * object address. */
		sbuf_printf(sbuf, "<pointer: %p>: %p", obj,
		    (void *)xo->xo_u.ptr);
		break;

	case _XPC_TYPE_STRING_CACHE: {
		/* Host probe C332 desc 8: a fresh cache prints mutgen 0 and
		 * count/peak_count 0; Eden does not model a mutation
		 * generation or a peak. */
		const char *name = xpc_string_cache_get_name(obj, 0);
		size_t count = xpc_string_cache_get_count(obj);

		sbuf_printf(sbuf, "<string cache: %p> { name = %s, "
		    "mutgen = %u, count = %zu, peak_count = %zu, }", obj,
		    name ? name : "(null)", 0u, count, count);
		break;
	}

	case _XPC_TYPE_RICH_ERROR: {
		/* Host probe C113: generic description of a rich error. */
		struct xpc_rich_error_state *st =
		    (struct xpc_rich_error_state *)(uintptr_t)xo->xo_u.ptr;
		sbuf_printf(sbuf, "Can Retry: %d. Description:\"%s\"",
		    st && st->can_retry ? 1 : 0, st && st->desc ? st->desc : "");
		break;
	}

	case _XPC_TYPE_NULL:
		sbuf_printf(sbuf, "<null: %p>: null-object", obj);
		break;

	case _XPC_TYPE_ACTIVITY: {
		/* Host probe C290: "<activity: ADDR>: <identifier>". */
		char *id = xpc_activity_copy_identifier(obj);

		sbuf_printf(sbuf, "<activity: %p>", obj);
		if (id != NULL) {
			sbuf_printf(sbuf, ": %s", id);
			free(id);
		}
		break;
	}

	default:
		sbuf_printf(sbuf, "<%s: %p>", _xpc_get_type_name(obj), obj);
		break;
	}
}

/* Host probe C156: clean prints scalars bare (no quotes, no type prefix),
 * container keys unquoted and null as NULL; short abbreviates only a
 * top-level array to its count. fd/shmem keep the full form. */
static void
xpc_copy_description_clean_level(xpc_object_t obj, struct sbuf *sbuf,
    int level)
{
	struct xpc_object *xo = obj;

	if (obj == NULL) {
		sbuf_printf(sbuf, "NULL");
		return;
	}

	switch (xo->xo_xpc_type) {
	case _XPC_TYPE_NULL:
		sbuf_printf(sbuf, "NULL");
		break;

	case _XPC_TYPE_BOOL:
		sbuf_printf(sbuf, "%s",
		    xpc_bool_get_value(obj) ? "true" : "false");
		break;

	case _XPC_TYPE_INT64:
		sbuf_printf(sbuf, "%lld", (long long)xpc_int64_get_value(obj));
		break;

	case _XPC_TYPE_UINT64:
		sbuf_printf(sbuf, "%llu",
		    (unsigned long long)xpc_uint64_get_value(obj));
		break;

	case _XPC_TYPE_DOUBLE:
		sbuf_printf(sbuf, "%f", xpc_double_get_value(obj));
		break;

	case _XPC_TYPE_STRING:
		sbuf_printf(sbuf, "%s", xpc_string_get_string_ptr(obj));
		break;

	case _XPC_TYPE_DATA: {
		const void *bytes = xpc_data_get_bytes_ptr(obj);
		size_t len = xpc_data_get_length(obj);
		size_t i;

		sbuf_printf(sbuf, "0x");
		for (i = 0; i < len; i++)
			sbuf_printf(sbuf, "%02x",
			    ((const unsigned char *)bytes)[i]);
		break;
	}

	case _XPC_TYPE_UUID: {
		const uint8_t *u = xpc_uuid_get_bytes(obj);

		sbuf_printf(sbuf, "%02X%02X%02X%02X-%02X%02X-%02X%02X-"
		    "%02X%02X-%02X%02X%02X%02X%02X%02X",
		    u[0], u[1], u[2], u[3], u[4], u[5], u[6], u[7],
		    u[8], u[9], u[10], u[11], u[12], u[13], u[14], u[15]);
		break;
	}

	case _XPC_TYPE_DATE: {
		time_t secs = (time_t)((uint64_t)xo->xo_int / 1000000000ULL);
		struct tm tm;
		char datebuf[64] = "";

		if (localtime_r(&secs, &tm) != NULL)
			strftime(datebuf, sizeof(datebuf),
			    "%a %b %d %H:%M:%S %Y %Z", &tm);
		sbuf_printf(sbuf, "%s", datebuf);
		break;
	}

	case _XPC_TYPE_ARRAY: {
		size_t count = xpc_array_get_count(obj);
		size_t capacity = 8;

		while (capacity < count)
			capacity *= 2;
		sbuf_printf(sbuf, "[<capacity = %zu>\n", capacity);
		xpc_array_apply(xo, ^(size_t idx, xpc_object_t v) {
			xpc_desc_indent(sbuf, level + 1);
			sbuf_printf(sbuf, "%zu: ", idx);
			xpc_copy_description_clean_level(v, sbuf, level + 1);
			sbuf_printf(sbuf, "\n");
			return ((bool)true);
		});
		xpc_desc_indent(sbuf, level);
		sbuf_printf(sbuf, "]");
		break;
	}

	case _XPC_TYPE_DICTIONARY:
	case _XPC_TYPE_ERROR:
		sbuf_printf(sbuf, "{\n");
		xpc_dictionary_apply(xo, ^(const char *k, xpc_object_t v) {
			xpc_desc_indent(sbuf, level + 1);
			sbuf_printf(sbuf, "%s => ", k);
			xpc_copy_description_clean_level(v, sbuf, level + 1);
			sbuf_printf(sbuf, "\n");
			return ((bool)true);
		});
		xpc_desc_indent(sbuf, level);
		sbuf_printf(sbuf, "}");
		break;

	default:
		xpc_copy_description_level(obj, sbuf, level);
		break;
	}
}

char *
xpc_copy_clean_description(xpc_object_t obj)
{
	char *result;
	struct sbuf *sbuf;

	sbuf = sbuf_new_auto();
	xpc_copy_description_clean_level(obj, sbuf, 0);
	sbuf_finish(sbuf);
	result = strdup(sbuf_data(sbuf));
	sbuf_delete(sbuf);

	return (result);
}

char *
xpc_copy_short_description(xpc_object_t obj)
{
	struct xpc_object *xo = obj;
	char *result;
	struct sbuf *sbuf;

	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_ARRAY)
		return (xpc_copy_clean_description(obj));
	sbuf = sbuf_new_auto();
	sbuf_printf(sbuf, "[<count = %zu>]", xpc_array_get_count(obj));
	sbuf_finish(sbuf);
	result = strdup(sbuf_data(sbuf));
	sbuf_delete(sbuf);

	return (result);
}

struct _launch_data {
	uint64_t type;
	union {
		struct {
			union {
				launch_data_t *_array;
				char *string;
				void *opaque;
				int64_t __junk;
			};
			union {
				uint64_t _array_cnt;
				uint64_t string_len;
				uint64_t opaque_size;
			};
		};
		int64_t fd;
		uint64_t  mp;
		uint64_t err;
		int64_t number;
		uint64_t boolean; /* We'd use 'bool' but this struct needs to be used under Rosetta, and sizeof(bool) is different between PowerPC and Intel */
		double float_num;
	};
};

static uint8_t ld_to_xpc_type[] = {
	_XPC_TYPE_INVALID,
	_XPC_TYPE_DICTIONARY,
	_XPC_TYPE_ARRAY,
	_XPC_TYPE_FD,
	_XPC_TYPE_UINT64,
	_XPC_TYPE_DOUBLE,
	_XPC_TYPE_BOOL,
	_XPC_TYPE_STRING,
	_XPC_TYPE_DATA,
	_XPC_TYPE_ERROR,
	_XPC_TYPE_ENDPOINT
};
	
xpc_object_t ld2xpc(launch_data_t);

static void
xpc_misc_ld_iter(launch_data_t v, const char *k, void *ctx)
{
	xpc_object_t d = ctx;
	xpc_object_t xv = ld2xpc(v);
	if (xv != NULL)
		xpc_dictionary_set_value(d, k, xv);
}

xpc_object_t
ld2xpc(launch_data_t ld)
{
	struct xpc_object *xo;
	xpc_u val;


	if (ld->type > LAUNCH_DATA_MACHPORT)
		return (NULL);
	if (ld->type == LAUNCH_DATA_STRING || ld->type == LAUNCH_DATA_OPAQUE) {
		val.str = malloc(ld->string_len);
		memcpy(__DECONST(void *, val.str), ld->string, ld->string_len);
		xo = _xpc_prim_create(ld_to_xpc_type[ld->type], val, ld->string_len);
	} else if (ld->type == LAUNCH_DATA_BOOL) {
		val.b = (bool)ld->boolean;
		xo = _xpc_prim_create(ld_to_xpc_type[ld->type], val, 0);
	} else if (ld->type == LAUNCH_DATA_DICTIONARY) {
		xo = xpc_dictionary_create(NULL, NULL, 0);
		if (xo != NULL)
			launch_data_dict_iterate(ld, xpc_misc_ld_iter, xo);
	} else if (ld->type == LAUNCH_DATA_ARRAY) {
		xo = xpc_array_create(NULL, 0);
		for (uint64_t i = 0; i < ld->_array_cnt; i++)
			xpc_array_append_value(xo, ld2xpc(ld->_array[i]));
	} else {
		val.ui = ld->mp;
		xo = _xpc_prim_create(ld_to_xpc_type[ld->type], val, ld->string_len);	
	}
	return (xo);
}

xpc_object_t
xpc_copy_entitlement_for_token(const char *key __unused, audit_token_t *token __unused)
{
	/* Host probe C269: NULL token and unsigned processes answer NULL;
	 * Eden records no entitlements, and nothing is enforced. */
	return (NULL);
}

int
xpc_pipe_send(xpc_object_t xobj, uint64_t id, xpc_port_t local, xpc_port_t remote)
{
	struct xpc_transport *transport = xpc_get_transport();
	struct xpc_resource_list list = { 0 };
	void *buf;
	size_t size;
	int err;

	assert(xpc_get_type(xobj) == &_xpc_type_dictionary);

	if (xpc_pack(xobj, &buf, id, &size, &list) != 0) {
		debugf("pack failed");
		free(list.items);
		return (-1);
	}

	err = transport->xt_send(local, remote, buf, size, list.items,
	    list.count);
	free(buf);
	free(list.items);
	if (err != 0) {
		debugf("transport send function failed: %s", strerror(errno));
		return (-1);
	}

	return (0);
}

int
xpc_pipe_receive(xpc_port_t local, xpc_port_t *remote, xpc_object_t *result,
    uint64_t *id, struct xpc_credentials *creds)
{
	struct xpc_transport *transport = xpc_get_transport();
	struct xpc_resource *resources;
	struct xpc_frame_header *header;
	void *buffer;
	size_t nresources, size;
	int ret;

	resources = NULL;
	nresources = 0;
	memset(creds, 0, sizeof(*creds));
	buffer = NULL;
	size = RECV_BUFFER_SIZE;

	ret = transport->xt_recv(local, remote, &buffer, &size,
	    &resources, &nresources, creds);
	if (ret < 0) {
		debugf("transport receive function failed: %s", strerror(errno));
		free(buffer);
		free(resources);
		return (-1);
	}

	if (ret == 0) {
		debugf("remote side closed connection, port=%s", transport->xt_port_to_string(local));
		free(buffer);
		free(resources);
		return (ret);
	}

	header = (struct xpc_frame_header *)buffer;
	if (size < sizeof(*header) || header->length > (size - sizeof(*header))) {
		debugf("invalid message length");
		free(buffer);
		free(resources);
		return (-1);
	}

	if (header->version != XPC_PROTOCOL_VERSION) {
		debugf("invalid protocol version")
		free(buffer);
		free(resources);
		return (-1);
	}

	*id = header->id;

	debugf("length=%ld", header->length);

	*result = xpc_unpack(buffer + sizeof(*header), header->length,
	    resources, nresources);
	/* Received rights are now owned by the unpacked prim objects. */
	free(resources);

	if (*result == NULL) {
		free(buffer);
		return (-1);
	}

	/* Remember where it came from: xpc_dictionary_create_reply() needs it. */
	((struct xpc_object *)*result)->xo_flags |= _XPC_FROM_WIRE;
	((struct xpc_object *)*result)->xo_wire_id = header->id;
	if (header->spare[0] & 1)
		((struct xpc_object *)*result)->xo_flags |= _XPC_EXPECTS_REPLY;
	if (header->spare[0] & 2)
		((struct xpc_object *)*result)->xo_flags |= _XPC_IS_REPLY;

	/* The sender's audit token travels with the message; callers such as
	 * launchctl verify the reply really came from launchd (PID 1). */
	if (creds != NULL && ((struct xpc_object *)*result)->xo_audit_token == NULL) {
		audit_token_t *tok = malloc(sizeof(*tok));

		if (tok != NULL) {
			*tok = creds->xc_audit_token;
			((struct xpc_object *)*result)->xo_audit_token = tok;
		}
	}

	free(buffer);
	return (ret);
}
