/*
 * Copyright 2014-2015 iXsystems, Inc.
 * Copyright 2026 Zoe Knox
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

#include <sys/types.h>
#include <string.h>
#include <math.h>
#ifdef __MACH__
#include <mach/mach.h>
#include <mach/message.h>
#include <sys/fileport.h>
#endif
#include "../eden_unimpl.h"
#include "xpc/xpc.h"
#include "xpc_internal.h"
#include "mpack.h"

char *strdup(const char *);

int
xpc_resource_list_add(struct xpc_resource_list *list, int type, int disp,
    mach_port_t port, int fd)
{
	struct xpc_resource *res;

	if (list->count == list->cap) {
		size_t ncap = list->cap ? list->cap * 2 : 4;
		struct xpc_resource *nitems = realloc(list->items,
		    ncap * sizeof(*nitems));
		if (nitems == NULL)
			return (-1);
		list->items = nitems;
		list->cap = ncap;
	}
	res = &list->items[list->count];
	memset(res, 0, sizeof(*res));
	res->xr_type = type;
	res->xr_disp = disp;
	if (type == XPC_RESOURCE_PORT) {
#ifdef __MACH__
		res->xr_port = port;
#else
		(void)port;
#endif
	} else {
		res->xr_fd = fd;
	}
	return ((int)list->count++);
}

/* Resource placeholder payloads are uint64 indices in traversal order,
 * matching the order the transport receives/sends descriptors. */
static int
xpc_ext_resource_index(int8_t type, const char *data, size_t len,
    struct xpc_resource *res, size_t nres, size_t *next)
{
	uint64_t idx;

	(void)type;
	if (len != sizeof(idx) || next == NULL)
		return (-1);
	memcpy(&idx, data, sizeof(idx));
	if (idx != *next || idx >= nres)
		return (-1);
	(*next)++;
	return ((int)idx);
}

static struct xpc_object *
mpack2xpc_extension(int8_t type, const char *data, size_t len)
{
	int64_t v;

	switch (type) {
	case XPC_MPACK_EXT_INT64:
		if (len != sizeof(v))
			return (NULL);
		memcpy(&v, data, sizeof(v));
		return (xpc_int64_create(v));
	case XPC_MPACK_EXT_DATE:
		if (len != sizeof(v))
			return (NULL);
		memcpy(&v, data, sizeof(v));
		return (xpc_date_create(v));
	case XPC_MPACK_EXT_UUID:
		if (len != sizeof(uuid_t))
			return (NULL);
		return (xpc_uuid_create((const unsigned char *)data));
	}
	return (NULL);
}

static struct xpc_object *
mpack2xpc_extension_r(int8_t type, const char *data, size_t len,
    struct xpc_resource *res, size_t nres, size_t *next)
{
	struct xpc_object *xo = mpack2xpc_extension(type, data, len);
	int idx;
	xpc_u val;

	if (xo != NULL)
		return (xo);
	if (type == XPC_MPACK_EXT_SHMEM) {
		struct { uint64_t idx; uint64_t length; } sh_wire;
		if (len != sizeof(sh_wire))
			return (NULL);
		memcpy(&sh_wire, data, sizeof(sh_wire));
		if (next == NULL || sh_wire.idx != *next || sh_wire.idx >= nres)
			return (NULL);
		(*next)++;
		struct xpc_shmem_state *sh = calloc(1, sizeof(*sh));
		if (sh == NULL)
			return (NULL);
		sh->length = (size_t)sh_wire.length;
#ifdef __MACH__
		sh->port = res[sh_wire.idx].xr_port;
#endif
		val.ptr = (uintptr_t)sh;
		return (_xpc_prim_create(_XPC_TYPE_SHMEM, val, sizeof(*sh)));
	}
	switch (type) {
	case XPC_MPACK_EXT_ENDPOINT:
	case XPC_MPACK_EXT_MACH_SEND:
	case XPC_MPACK_EXT_MACH_SEND_ONCE:
	case XPC_MPACK_EXT_MACH_RECV:
	case XPC_MPACK_EXT_FD:
		break;
	default:
		return (NULL);
	}
	idx = xpc_ext_resource_index(type, data, len, res, nres, next);
	memset(&val, 0, sizeof(val));
	if (idx < 0) {
		EDEN_UNIMPL_LOG("libxpc", xpc_mpack_resource_missing);
	} else if (type == XPC_MPACK_EXT_FD) {
		if (res[idx].xr_type == XPC_RESOURCE_FD) {
			val.fd = res[idx].xr_fd;
		} else {
#ifdef __MACH__
			val.fd = fileport_makefd(res[idx].xr_port);
			if (res[idx].xr_port != MACH_PORT_NULL)
				mach_port_deallocate(mach_task_self(), res[idx].xr_port);
#endif
		}
	} else {
#ifdef __MACH__
		val.port = res[idx].xr_port;
#endif
	}
	switch (type) {
	case XPC_MPACK_EXT_ENDPOINT:
		return (_xpc_prim_create_flags(_XPC_TYPE_ENDPOINT, val, 0,
		    _XPC_ENDPOINT_OWNS_PORT));
	case XPC_MPACK_EXT_MACH_SEND:
	case XPC_MPACK_EXT_MACH_SEND_ONCE:
	case XPC_MPACK_EXT_MACH_RECV: {
		/* The received right is owned by the object. */
		xpc_object_t xo;
		int xt = type == XPC_MPACK_EXT_MACH_SEND ? _XPC_TYPE_MACH_SEND :
		    type == XPC_MPACK_EXT_MACH_SEND_ONCE ? _XPC_TYPE_MACH_SEND_ONCE :
		    _XPC_TYPE_MACH_RECV;
		xo = _xpc_prim_create(xt, val, 0);
		if (xo != NULL)
			((struct xpc_object *)xo)->xo_flags |= _XPC_PORT_OWNS;
		return xo;
	}
	case XPC_MPACK_EXT_FD:
		return (_xpc_prim_create(_XPC_TYPE_FD, val, 0));
	}
	return (NULL);
}

struct xpc_object *
mpack2xpc_r(const mpack_node_t node, struct xpc_resource *res, size_t nres,
    size_t *next)
{
	xpc_object_t xotmp;
	size_t i;
	xpc_u val;

	switch (mpack_node_type(node)) {
	case mpack_type_nil:
		xotmp = xpc_null_create();
		break;

	case mpack_type_int:
		val.i = mpack_node_i64(node);
		xotmp = xpc_int64_create(val.i);
		break;

	case mpack_type_uint:
		val.ui = mpack_node_u64(node);
		xotmp = xpc_uint64_create(val.ui);
		break;

	case mpack_type_bool:
		val.b = mpack_node_bool(node);
		xotmp = xpc_bool_create(val.b);
		break;

	case mpack_type_double:
		val.d = mpack_node_double(node);
		xotmp = xpc_double_create(val.d);
		break;

	case mpack_type_str:
		/* Host probe C111: strings and keys well past the old
		 * fixed caps (64K string, 1K key) arrive intact. */
		val.str = mpack_node_cstr_alloc(node, (size_t)-1);
		xotmp = xpc_string_create(val.str);
		free(val.str);
		break;

	case mpack_type_bin:
		xotmp = xpc_data_create(mpack_node_data(node),
		    mpack_node_data_len(node));
		break;

	case mpack_type_array:
		xotmp = xpc_array_create(NULL, 0);
		for (i = 0; i < mpack_node_array_length(node); i++) {
			xpc_object_t item = mpack2xpc_r(
			    mpack_node_array_at(node, i), res, nres, next);
			if (item != NULL) {
				xpc_array_append_value(xotmp, item);
				xpc_release(item);
			}
		}
		break;

	case mpack_type_map:
		xotmp = xpc_dictionary_create(NULL, NULL, 0);
		for (i = 0; i < mpack_node_map_count(node); i++) {
			char *key = mpack_node_cstr_alloc(
			    mpack_node_map_key_at(node, i), (size_t)-1);
			xpc_object_t value = mpack2xpc_r(
			    mpack_node_map_value_at(node, i), res, nres, next);
			if (key != NULL) {
				xpc_dictionary_set_value(xotmp, key, value);
				free(key);
			}
			if (value != NULL)
				xpc_release(value);
		}
		break;

	case mpack_type_ext:
		xotmp = mpack2xpc_extension_r(mpack_node_exttype(node),
		    mpack_node_data(node), mpack_node_data_len(node), res,
		    nres, next);
		break;

	default:
		xotmp = NULL;
		break;
	}

	return (xotmp);
}

struct xpc_object *
mpack2xpc(const mpack_node_t node)
{
	return (mpack2xpc_r(node, NULL, 0, NULL));
}

static void
xpc2mpack_resource(mpack_writer_t *writer, int ext, int rtype, int disp,
    mach_port_t port, int fd, struct xpc_resource_list *list)
{
	uint64_t idx = 0;

	if (list != NULL) {
		int i = xpc_resource_list_add(list, rtype, disp, port, fd);
		if (i >= 0)
			idx = (uint64_t)i;
	}
	mpack_write_ext(writer, ext, (const char *)&idx, sizeof(idx));
}

void
xpc2mpack_r(mpack_writer_t *writer, xpc_object_t obj,
    struct xpc_resource_list *list)
{
	struct xpc_object *xotmp = obj;

	/* Host probe C221: wire-sending an error value traps in the
	 * serializer (local error containers are fine). */
	if (list != NULL && xotmp->xo_xpc_type == _XPC_TYPE_ERROR)
		__builtin_trap();

	switch (xotmp->xo_xpc_type) {
	case _XPC_TYPE_DICTIONARY:
		mpack_start_map(writer, xpc_dictionary_get_count(obj));
		xpc_dictionary_apply(obj, ^(const char *k, xpc_object_t v) {
		    mpack_write_cstr(writer, k);
		    xpc2mpack_r(writer, v, list);
		    return ((bool)true);
		});
		mpack_finish_map(writer);
		break;

	case _XPC_TYPE_ARRAY:
		mpack_start_array(writer, xpc_array_get_count(obj));
		xpc_array_apply(obj, ^(size_t index __unused, xpc_object_t v) {
		    xpc2mpack_r(writer, v, list);
		    return ((bool)true);
		});
		mpack_finish_array(writer);
		break;

	case _XPC_TYPE_ENDPOINT:
		/* Send right to the endpoint's listener port; the sender
		 * keeps its own rights (SDK: set_mach_send disposition
		 * is COPY_SEND, endpoint transfer likewise). */
		xpc2mpack_resource(writer, XPC_MPACK_EXT_ENDPOINT,
		    XPC_RESOURCE_PORT, MACH_MSG_TYPE_COPY_SEND,
		    xotmp->xo_port, 0, list);
		break;

	case _XPC_TYPE_CONNECTION:
		/* Legacy values stored by old set_connection: travel as
		 * an endpoint over the connection's listener port. */
		xpc2mpack_resource(writer, XPC_MPACK_EXT_ENDPOINT,
		    XPC_RESOURCE_PORT, MACH_MSG_TYPE_COPY_SEND,
		    (mach_port_t)(uintptr_t)((struct xpc_connection *)obj)->xc_local_port,
		    0, list);
		break;

	case _XPC_TYPE_MACH_SEND:
		xpc2mpack_resource(writer, XPC_MPACK_EXT_MACH_SEND,
		    XPC_RESOURCE_PORT, MACH_MSG_TYPE_COPY_SEND,
		    xotmp->xo_port, 0, list);
		break;

	case _XPC_TYPE_MACH_SEND_ONCE:
		xpc2mpack_resource(writer, XPC_MPACK_EXT_MACH_SEND_ONCE,
		    XPC_RESOURCE_PORT, MACH_MSG_TYPE_MOVE_SEND_ONCE,
		    xotmp->xo_port, 0, list);
		break;

	case _XPC_TYPE_MACH_RECV:
		xpc2mpack_resource(writer, XPC_MPACK_EXT_MACH_RECV,
		    XPC_RESOURCE_PORT, MACH_MSG_TYPE_MOVE_RECEIVE,
		    xotmp->xo_port, 0, list);
		break;

	case _XPC_TYPE_FD:
		xpc2mpack_resource(writer, XPC_MPACK_EXT_FD,
		    XPC_RESOURCE_FD, 0, 0, xotmp->xo_fd, list);
		break;

	case _XPC_TYPE_SHMEM: {
		struct xpc_shmem_state *sh = (struct xpc_shmem_state *)xotmp->xo_u.ptr;
#ifdef __MACH__
		if (sh != NULL && sh->port != MACH_PORT_NULL) {
			struct { uint64_t idx; uint64_t length; } sh_wire = { 0, (uint64_t)sh->length };
			if (list != NULL) {
				int ri = xpc_resource_list_add(list, XPC_RESOURCE_PORT,
				    MACH_MSG_TYPE_COPY_SEND, sh->port, 0);
				if (ri >= 0)
					sh_wire.idx = (uint64_t)ri;
			}
			mpack_write_ext(writer, XPC_MPACK_EXT_SHMEM,
			    (const char *)&sh_wire, sizeof(sh_wire));
			break;
		}
#endif
		mpack_write_nil(writer);
		break;
	}

	case _XPC_TYPE_NULL:
		mpack_write_nil(writer);
		break;

	case _XPC_TYPE_BOOL:
		mpack_write_bool(writer, xpc_bool_get_value(obj));
		break;

	case _XPC_TYPE_INT64: {
		/* msgpack writes non-negative ints in unsigned form; XPC keeps
		 * int64 and uint64 distinct, so int64 travels as an extension. */
		int64_t v = xpc_int64_get_value(obj);
		mpack_write_ext(writer, XPC_MPACK_EXT_INT64, (const char *)&v, sizeof(v));
		break;
	}

	case _XPC_TYPE_DATE: {
		int64_t v = xpc_date_get_value(obj);
		mpack_write_ext(writer, XPC_MPACK_EXT_DATE, (const char *)&v, sizeof(v));
		break;
	}

	case _XPC_TYPE_DATA:
		mpack_write_bin(writer, xpc_data_get_bytes_ptr(obj),
		    (uint32_t)xpc_data_get_length(obj));
		break;

	case _XPC_TYPE_DOUBLE:
		mpack_write_double(writer, xpc_double_get_value(obj));
		break;

	case _XPC_TYPE_UINT64:
		mpack_write_u64(writer, xpc_uint64_get_value(obj));
		break;

	case _XPC_TYPE_STRING:
		mpack_write_cstr(writer, xpc_string_get_string_ptr(obj));
		break;

	case _XPC_TYPE_UUID:
		mpack_write_ext(writer, XPC_MPACK_EXT_UUID,
		    (const char *)xpc_uuid_get_bytes(obj), sizeof(uuid_t));
		break;

	default:
		/* Unknown/unhandled type: write nil so the map stays
		 * well-formed instead of silently corrupting framing. */
		EDEN_UNIMPL_LOG("libxpc", xpc2mpack_unhandled_type);
		mpack_write_nil(writer);
		break;
	}
}

void
xpc2mpack(mpack_writer_t *writer, xpc_object_t obj)
{
	xpc2mpack_r(writer, obj, NULL);
}

xpc_object_t
xpc_dictionary_create(const char * const *keys, const xpc_object_t *values,
    size_t count)
{
	struct xpc_object *xo;
	size_t i;
	xpc_u val;

	/* The size counts live entries; set_value maintains it (the
	 * count argument is the initializer length, not the size). */
	xo = _xpc_prim_create(_XPC_TYPE_DICTIONARY, val, 0);
	
	for (i = 0; i < count; i++)
		xpc_dictionary_set_value(xo, keys[i], values[i]);
	
	return (xo);
}

/* A7: public XPC API (SDK: xpc/xpc.h:1956).  Apple's empty-dictionary factory
 * is the zero-count form of xpc_dictionary_create. */
xpc_object_t
xpc_dictionary_create_empty(void)
{
	return (xpc_dictionary_create(NULL, NULL, 0));
}

/* A7: public XPC API (SDK: xpc/xpc.h:2444, 2189).
 * Host probe C111 scalar_wrongtype: unlike the other primitive getters,
 * the dictionary double getter does not type-check or convert - a
 * non-double value reads back as its raw bits reinterpreted. */
double
xpc_dictionary_get_double(xpc_object_t xdict, const char *key)
{
	xpc_object_t xo = xpc_dictionary_get_value(xdict, key);

	/* Host probe C140: any value that is not a double, including a
	 * missing key, reads back as NaN (never 0 or raw bits). */
	if (xo == NULL || ((struct xpc_object *)xo)->xo_xpc_type != _XPC_TYPE_DOUBLE)
		return (NAN);
	return (xpc_double_get_value(xo));
}

void
xpc_dictionary_set_double(xpc_object_t xdict, const char *key, double value)
{
	xpc_object_t xotmp = xpc_double_create(value);
	xpc_dictionary_set_value(xdict, key, xotmp);
	xpc_release(xotmp);
}

/* A7: public XPC API (SDK: xpc/xpc.h:2537, 2282). */
const uint8_t *
xpc_dictionary_get_uuid(xpc_object_t xdict, const char *key)
{
	return (xpc_uuid_get_bytes(xpc_dictionary_get_value(xdict, key)));
}

void
xpc_dictionary_set_uuid(xpc_object_t xdict, const char *key, const uuid_t uuid)
{
	xpc_object_t xotmp = xpc_uuid_create(uuid);
	xpc_dictionary_set_value(xdict, key, xotmp);
	if (xotmp != NULL)
		xpc_release(xotmp);
}

xpc_connection_t
xpc_dictionary_get_remote_connection(xpc_object_t xdict)
{
	struct xpc_object *xo = xdict;

	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_DICTIONARY)
		return (NULL);
	return ((xpc_connection_t)xo->xo_remote_conn);
}

xpc_object_t
xpc_dictionary_create_reply(xpc_object_t original)
{
	struct xpc_object *xo_orig;

	struct xpc_object *reply;

	xo_orig = original;
	/* Host: a reply can only be made for a message sent with a reply
	 * handler; a one-way message has no reply port. */
	if ((xo_orig->xo_flags & _XPC_EXPECTS_REPLY) == 0)
		return (NULL);

	/* The reply travels under the request's sequence id, which is how the
	 * sender's xpc_connection_send_message_with_reply() matches it.
	 * SDK (xpc/xpc.h xpc_dictionary_create_reply): a second call on the
	 * same dictionary returns NULL, and the reply dictionary itself
	 * reports the remote connection (host probe C111 reply_once). */
	xo_orig->xo_flags &= ~_XPC_EXPECTS_REPLY;
	reply = xpc_dictionary_create(NULL, NULL, 0);
	if (reply != NULL) {
		reply->xo_flags |= _XPC_IS_REPLY;
		reply->xo_wire_id = xo_orig->xo_wire_id;
		reply->xo_reply_port = xo_orig->xo_reply_port;
		reply->xo_reply_local = xo_orig->xo_reply_local;
		xo_orig->xo_reply_port = NULL;
		if (xo_orig->xo_remote_conn != NULL)
			reply->xo_remote_conn = xpc_retain(
			    (xpc_object_t)xo_orig->xo_remote_conn);
	}
	return (reply);
}

#ifdef MACH
void
xpc_dictionary_get_audit_token(xpc_object_t xdict, audit_token_t *token)
{
	struct xpc_object *xo;

	xo = xdict;
	/* Host probe C221: a non-dictionary traps; a local dictionary
	 * reports an all-0xFFFFFFFF token with the pid field zero. */
	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_DICTIONARY)
		__builtin_trap();
	if (token == NULL)
		return;
	if (xo->xo_audit_token != NULL) {
		memcpy(token, xo->xo_audit_token, sizeof(*token));
	} else {
		for (int i = 0; i < 8; i++)
			token->val[i] = 0xFFFFFFFFu;
		token->val[5] = 0;
	}
}

void
xpc_dictionary_set_mach_recv(xpc_object_t xdict, const char *key,
    mach_port_t port)
{
	struct xpc_object *xotmp;

	/* The receive right is moved into the object (host probe C136). */
	xotmp = (struct xpc_object *)xpc_mach_recv_create(port);
	if (xotmp != NULL) {
		xpc_dictionary_set_value(xdict, key, xotmp);
		xpc_release(xotmp);
	}
}

void
xpc_dictionary_set_mach_send(xpc_object_t xdict, const char *key,
    mach_port_t port)
{
	struct xpc_object *xotmp;

	/* A send right is copied into the object (host probe C136). */
	xotmp = (struct xpc_object *)xpc_mach_send_create(port);
	if (xotmp != NULL) {
		xpc_dictionary_set_value(xdict, key, xotmp);
		xpc_release(xotmp);
	}
}

mach_port_t
xpc_dictionary_copy_mach_send(xpc_object_t xdict, const char *key)
{
	struct xpc_object *xotmp;
	mach_port_t port;
	mach_port_right_t right_type;
	kern_return_t kr;

	xotmp = xpc_dictionary_get_value(xdict, key);
	if (xotmp == NULL)
		return (MACH_PORT_NULL);
	if (xotmp->xo_xpc_type == _XPC_TYPE_MACH_SEND_ONCE)
		right_type = MACH_PORT_RIGHT_SEND_ONCE;
	else if (xotmp->xo_xpc_type == _XPC_TYPE_MACH_SEND)
		right_type = MACH_PORT_RIGHT_SEND;
	else
		return (MACH_PORT_NULL);
	port = xotmp->xo_port;
	if (port == MACH_PORT_NULL)
		return (port);
	/* SDK: the runtime copies the send right (mach_port_mod_refs)
	 * before returning it. */
	kr = mach_port_mod_refs(mach_task_self(), port, right_type, 1);
	return (kr == KERN_SUCCESS ? port : MACH_PORT_NULL);
}

mach_port_t
_xpc_dictionary_extract_mach_send(xpc_object_t xdict, const char *key)
{
	return (xpc_dictionary_copy_mach_send(xdict, key));
}

mach_port_t
_xpc_dictionary_extract_reply_port(xpc_object_t xdict)
{
	struct xpc_object *xo = xdict;
	mach_port_t port;

	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_DICTIONARY)
		return (MACH_PORT_NULL);
	port = (mach_port_t)(uintptr_t)xo->xo_reply_port;
	xo->xo_reply_port = NULL;
	return (port);
}

mach_port_t
xpc_dictionary_copy_mach_recv(xpc_object_t xdict, const char *key)
{
	struct xpc_object *xotmp;

	xotmp = xpc_dictionary_get_value(xdict, key);
	if (xotmp == NULL || xotmp->xo_xpc_type != _XPC_TYPE_MACH_RECV)
		return (MACH_PORT_NULL);
	return (xotmp->xo_port);
}
#endif

void
xpc_dictionary_set_value(xpc_object_t xdict, const char *key,
        xpc_object_t value)
{
	struct xpc_object *xo;
	struct xpc_dict_head *head;
	struct xpc_dict_pair *pair;

	xo = xdict;
	/* Host probe C244: setting on a non-dictionary traps (Apple assert). */
	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_DICTIONARY)
		__builtin_trap();
	head = &xo->xo_dict;

	TAILQ_FOREACH(pair, head, xo_link) {
		if (!strcmp(pair->key, key)) {
			if (value == NULL) {
				/* Host: setting NULL removes the key. */
				TAILQ_REMOVE(head, pair, xo_link);
				xo->xo_size--;
				free(pair->key);
				xpc_release(pair->value);
				free(pair);
				return;
			}
			xpc_retain(value);
			xpc_release(pair->value);
			pair->value = value;
			return;
		}
	}

	if (value == NULL)
		return;

	xo->xo_size++;
	pair = malloc(sizeof(struct xpc_dict_pair));
	pair->key = strdup(key);
	pair->value = value;
	TAILQ_INSERT_TAIL(&xo->xo_dict, pair, xo_link);
	xpc_retain(value);
}

xpc_object_t
xpc_dictionary_get_value(xpc_object_t xdict, const char *key)
{
	struct xpc_object *xo;
	struct xpc_dict_head *head;
	struct xpc_dict_pair *pair;

	xo = xdict;
	/* Host probe C159: a non-dictionary has no entries; only dictionary
	 * and error objects (a one-pair dictionary on both) may be read. */
	if (xo == NULL || (xo->xo_xpc_type != _XPC_TYPE_DICTIONARY &&
	    xo->xo_xpc_type != _XPC_TYPE_ERROR))
		return (NULL);
	head = &xo->xo_dict;

	TAILQ_FOREACH(pair, head, xo_link) {
		if (!strcmp(pair->key, key))
			return (pair->value);
	}

	return (NULL);
}

size_t
xpc_dictionary_get_count(xpc_object_t xdict)
{
	struct xpc_object *xo;

	xo = xdict;
	/* SDK xpc/xpc.h: 0 if the object is not a dictionary; an error
	 * object reports its one entry (host probe C159). */
	if (xo == NULL || (xo->xo_xpc_type != _XPC_TYPE_DICTIONARY &&
	    xo->xo_xpc_type != _XPC_TYPE_ERROR))
		return (0);
	return (xo->xo_size);
}

void
xpc_dictionary_set_bool(xpc_object_t xdict, const char *key, bool value)
{;
	struct xpc_object *xo, *xotmp;

	xo = xdict;
	xotmp = xpc_bool_create(value);
	xpc_dictionary_set_value(xdict, key, xotmp);
	xpc_release(xotmp);
}

void
xpc_dictionary_set_int64(xpc_object_t xdict, const char *key, int64_t value)
{
	struct xpc_object *xo, *xotmp;

	xo = xdict;
	xotmp = xpc_int64_create(value);
	xpc_dictionary_set_value(xdict, key, xotmp);
	xpc_release(xotmp);
}

void
xpc_dictionary_set_uint64(xpc_object_t xdict, const char *key, uint64_t value)
{
	struct xpc_object *xo, *xotmp;

	xo = xdict;
	xotmp = xpc_uint64_create(value);
	xpc_dictionary_set_value(xdict, key, xotmp);
	xpc_release(xotmp);
}

void
xpc_dictionary_set_string(xpc_object_t xdict, const char *key,
    const char *value)
{
	struct xpc_object *xo, *xotmp;

	xo = xdict;
	xotmp = xpc_string_create(value);
	xpc_dictionary_set_value(xdict, key, xotmp);
	if (xotmp != NULL)
		xpc_release(xotmp);
}

/*
 * Z7: Apple's public XPC raw-data accessors (libxpc xpc.h:2100,2329).
 * Implemented over the existing xpc_data_* primitives and the dictionary's
 * value map, like the string/bool/int accessors above.  Host /bin + /usr/bin
 * import both (5 calls each in Y7-libsystem-audit.py).
 */
void
xpc_dictionary_set_data(xpc_object_t xdict, const char *key,
    const void *bytes, size_t length)
{
	xpc_object_t xotmp = xpc_data_create(bytes, length);

	xpc_dictionary_set_value(xdict, key, xotmp);
	xpc_release(xotmp);
}

const void *
xpc_dictionary_get_data(xpc_object_t xdict, const char *key, size_t *length)
{
	xpc_object_t xo = xpc_dictionary_get_value(xdict, key);

	if (length != NULL)
		*length = xpc_data_get_length(xo);
	return (xpc_data_get_bytes_ptr(xo));
}

bool
xpc_dictionary_get_bool(xpc_object_t xdict, const char *key)
{
	xpc_object_t xo;

	xo = xpc_dictionary_get_value(xdict, key);
	return (xpc_bool_get_value(xo));
}

int64_t
xpc_dictionary_get_int64(xpc_object_t xdict, const char *key)
{
	xpc_object_t xo;

	xo = xpc_dictionary_get_value(xdict, key);
	return (xpc_int64_get_value(xo));
}

uint64_t
xpc_dictionary_get_uint64(xpc_object_t xdict, const char *key)
{
	xpc_object_t xo;

	xo = xpc_dictionary_get_value(xdict, key);
	return (xpc_uint64_get_value(xo));
}

const char *
xpc_dictionary_get_string(xpc_object_t xdict, const char *key)
{
	xpc_object_t xo;

	xo = xpc_dictionary_get_value(xdict, key);
	return (xpc_string_get_string_ptr(xo));
}

xpc_object_t
xpc_dictionary_get_dictionary(xpc_object_t xdict, const char *key)
{
    xpc_object_t xo;
    xo = xpc_dictionary_get_value(xdict, key); // FIXME: does this need to be unpacked? (see `mpack`)
    if(xo) {
        if(xpc_get_type(xo) == XPC_TYPE_DICTIONARY)
            xpc_retain(xo);
        else
            xo = NULL;
    }
    return xo;
}

xpc_object_t
xpc_dictionary_get_array(xpc_object_t xdict, const char *key)
{
    xpc_object_t xo;
    xo = xpc_dictionary_get_value(xdict, key); // FIXME: does this need to be unpacked? (see `mpack`)
    if(xo) {
        if(xpc_get_type(xo) == XPC_TYPE_ARRAY)
            xpc_retain(xo);
        else
            xo = NULL;
    }
    return xo;
}

bool
xpc_dictionary_apply(xpc_object_t xdict, xpc_dictionary_applier_t applier)
{
	struct xpc_object *xo, *xotmp;
	struct xpc_dict_head *head;
	struct xpc_dict_pair *pair;

	xo = xdict;
	/* Host probe C240: applying to a non-dictionary traps (Apple assert);
	 * error objects share the dictionary layout and are accepted. */
	if (xo == NULL || (xo->xo_xpc_type != _XPC_TYPE_DICTIONARY &&
	    xo->xo_xpc_type != _XPC_TYPE_ERROR))
		__builtin_trap();
	head = &xo->xo_dict;

	TAILQ_FOREACH(pair, head, xo_link) {
		if (!applier(pair->key, pair->value))
			return (false);
	}

	return (true);
}

int
xpc_dictionary_dup_fd(xpc_object_t dictionary, const char *key)
{
    xpc_object_t obj = xpc_dictionary_get_value(dictionary, key);
    if (obj == NULL) // not found or empty value
        return -1;
    return xpc_fd_dup(obj);
}

