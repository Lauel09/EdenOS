/*
 * Copyright 2014-2015 iXsystems, Inc.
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
#include <time.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/bsm/audit.h>
#include <bsm/libbsm.h>
#ifdef __MACH__
#include <mach/mach.h>
#endif
#include "xpc/xpc.h"
#include "xpc_internal.h"

char *strdup(const char *);

struct _xpc_type_s {
};

typedef const struct _xpc_type_s xt;
xt _xpc_type_array;
xt _xpc_type_bool;
xt _xpc_type_connection;
xt _xpc_type_data;
xt _xpc_type_date;
xt _xpc_type_dictionary;
xt _xpc_type_endpoint;
xt _xpc_type_null;
xt _xpc_type_error;
xt _xpc_type_fd;
xt _xpc_type_int64;
xt _xpc_type_uint64;
xt _xpc_type_shmem;
xt _xpc_type_string;
xt _xpc_type_uuid;
xt _xpc_type_double;
xt _xpc_type_pointer;
xt _xpc_type_mach_send;
xt _xpc_type_mach_send_once;
xt _xpc_type_mach_recv;
xt _xpc_type_activity;
xt _xpc_type_bundle;
xt _xpc_type_file_transfer;
xt _xpc_type_pipe;
xt _xpc_type_rich_error;
xt _xpc_type_serializer;
xt _xpc_type_service;
xt _xpc_type_service_instance;
xt _xpc_type_session;
xt _xpc_type_string_cache;
xt _xpc_type_peer_requirement;
xt _xpc_type_listener;
xt _xpc_type_base;


struct _xpc_bool_s {
};

typedef const struct _xpc_bool_s xb;

/* _xpc_bool_true/_false: see xpc_globals.c */

struct _xpc_dictionary_s {
};

typedef const struct _xpc_dictionary_s xs;

/* _xpc_error_connection_*: see xpc_globals.c */

static size_t xpc_data_hash(const uint8_t *data, size_t length);

static xpc_type_t xpc_typemap[] = {
	NULL,
	XPC_TYPE_DICTIONARY,
	XPC_TYPE_ARRAY,
	XPC_TYPE_BOOL,
	XPC_TYPE_CONNECTION,
	XPC_TYPE_ENDPOINT,
	XPC_TYPE_NULL,
	NULL,
	XPC_TYPE_INT64,
	XPC_TYPE_UINT64,
	XPC_TYPE_DATE,
	XPC_TYPE_DATA,
	XPC_TYPE_STRING,
	XPC_TYPE_UUID,
	XPC_TYPE_FD,
	XPC_TYPE_SHMEM,
	XPC_TYPE_ERROR,
	XPC_TYPE_DOUBLE,
	XPC_TYPE_POINTER,
	XPC_TYPE_MACH_SEND,
	&_xpc_type_mach_send_once,
	&_xpc_type_mach_recv,
	&_xpc_type_activity,
	&_xpc_type_bundle,
	&_xpc_type_file_transfer,
	&_xpc_type_pipe,
	&_xpc_type_rich_error,
	&_xpc_type_serializer,
	&_xpc_type_service,
	&_xpc_type_service_instance,
	&_xpc_type_session,
	&_xpc_type_string_cache,
	&_xpc_type_peer_requirement,
	&_xpc_type_listener,
	&_xpc_type_base
};

static const char *xpc_typestr[] = {
	"invalid",
	"dictionary",
	"array",
	"bool",
	"connection",
	"endpoint",
	"null",
	"invalid",
	"int64",
	"uint64",
	"date",
	"data",
	"string",
	"uuid",
	"fd",
	"shmem",
	"error",
	"double",
	"pointer",
	"mach send right",
	"mach send once right",
	"mach receive right",
	"activity",
	"bundle",
	"file transfer",
	"pipe",
	"rich error",
	"serializer",
	"service",
	"service instance",
	"<unknown>",
	"string cache",
	"<unknown>",
	"<unknown>",
	"base"
};

__private_extern__ struct xpc_object *
_xpc_prim_create(int type, xpc_u value, size_t size)
{

	return (_xpc_prim_create_flags(type, value, size, 0));
}

__private_extern__ struct xpc_object *
_xpc_prim_create_flags(int type, xpc_u value, size_t size, uint16_t flags)
{
	struct xpc_object *xo;

	if ((xo = malloc(sizeof(*xo))) == NULL)
		return (NULL);

	xo->isa = _xpc_class_for_type(type);
	xo->xo_size = size;
	xo->xo_xpc_type = type;
	xo->xo_flags = flags;
	xo->xo_u = value;
	xo->xo_refcnt = 1;
	xo->xo_wire_id = 0;
	xo->xo_remote_conn = NULL;
	xo->xo_reply_port = NULL;
	xo->xo_reply_local = NULL;
#if MACH
	xo->xo_audit_token = NULL;
#endif

	if (type == _XPC_TYPE_DICTIONARY)
		TAILQ_INIT(&xo->xo_dict);

	return (xo);
}

xpc_object_t
xpc_null_create(void)
{
	xpc_u val;
	memset(&val, 0, sizeof(val));
	return _xpc_prim_create(_XPC_TYPE_NULL, val, 0);
}

xpc_object_t
xpc_bool_create(bool value)
{
	xpc_u val;

	memset(&val, 0, sizeof(val));
	val.b = value;
	return _xpc_prim_create(_XPC_TYPE_BOOL, val, 1);
}

bool
xpc_bool_get_value(xpc_object_t xbool)
{
	struct xpc_object *xo;

	xo = xbool;
	if (xo == NULL)
		return (0);

	if (xo->xo_xpc_type == _XPC_TYPE_BOOL)
		return (xo->xo_bool);

	return (false);
}

xpc_object_t
xpc_int64_create(int64_t value)
{
	xpc_u val;

	val.i = value;
	return _xpc_prim_create(_XPC_TYPE_INT64, val, 1);
}

int64_t
xpc_int64_get_value(xpc_object_t xint)
{
	struct xpc_object *xo;

	xo = xint;
	if (xo == NULL)
		return (0);

	if (xo->xo_xpc_type == _XPC_TYPE_INT64)
		return (xo->xo_int);

	return (0);	
}

xpc_object_t
xpc_uint64_create(uint64_t value)
{
	xpc_u val;

	val.ui = value;
	return _xpc_prim_create(_XPC_TYPE_UINT64, val, 1);
}

uint64_t
xpc_uint64_get_value(xpc_object_t xuint)
{
	struct xpc_object *xo;

	xo = xuint;
	if (xo == NULL)
		return (0);

	if (xo->xo_xpc_type == _XPC_TYPE_UINT64)
		return (xo->xo_uint);

	return (0);
}

xpc_object_t
xpc_double_create(double value)
{
	xpc_u val;

	val.d = value;
	return _xpc_prim_create(_XPC_TYPE_DOUBLE, val, 1);
}

double
xpc_double_get_value(xpc_object_t xdouble)
{
	struct xpc_object *xo = xdouble;

	if (xo == NULL)
		return (0);
	if (xo->xo_xpc_type == _XPC_TYPE_DOUBLE)
		return (xo->xo_d);

	return (0);	
}

xpc_object_t
xpc_date_create(int64_t interval)
{
	xpc_u val;

	val.i = interval;
	return _xpc_prim_create(_XPC_TYPE_DATE, val, 1);
}

xpc_object_t
xpc_date_create_from_current(void)
{
	xpc_u val;
	struct timespec tp;

	/* xpc dates are int64 nanoseconds since the epoch (xpc/xpc.h:
	 * negative values are before the epoch). */
	clock_gettime(CLOCK_REALTIME, &tp);
	val.i = (int64_t)tp.tv_sec * 1000000000LL + tp.tv_nsec;
	return _xpc_prim_create(_XPC_TYPE_DATE, val, 1);
}

int64_t
xpc_date_get_value(xpc_object_t xdate)
{
	struct xpc_object *xo = xdate;

	if (xo == NULL)
		return (0);

	if (xo->xo_xpc_type == _XPC_TYPE_DATE)
		return (xo->xo_int);

	return (0);	
}

xpc_object_t
xpc_data_create(const void *bytes, size_t length)
{
	xpc_u val;
	void *copy = NULL;

	/* SDK xpc/xpc.h: the buffer is copied into internal storage, so
	 * callers may dispose of it and wire buffers may be freed. */
	if (bytes != NULL && length > 0) {
		copy = malloc(length);
		if (copy == NULL)
			return (NULL);
		memcpy(copy, bytes, length);
	}
	val.ptr = (uintptr_t)copy;
	return (_xpc_prim_create_flags(_XPC_TYPE_DATA, val, length,
	    _XPC_OWNS_BYTES));
}

#ifdef MACH
xpc_object_t
xpc_data_create_with_dispatch_data(dispatch_data_t ddata)
{
	const void *bytes = NULL;
	size_t length = 0;
	dispatch_data_t mapped;
	xpc_object_t result;
	xpc_u val;

	if (ddata == NULL)
		return (NULL);
	mapped = dispatch_data_create_map(ddata, &bytes, &length);
	if (mapped == NULL)
		return (NULL);
	val.ptr = (uintptr_t)bytes;
	result = _xpc_prim_create_flags(_XPC_TYPE_DATA, val, length,
	    _XPC_OWNS_DISPATCH);
	if (result == NULL) {
		dispatch_release(mapped);
		return (NULL);
	}
	/* SDK xpc/xpc.h: the data object refers to the buffer returned by
	 * dispatch_data_create_map() and keeps it alive. */
	((struct xpc_object *)result)->xo_remote_conn = mapped;
	return (result);
}
#endif

size_t
xpc_data_get_length(xpc_object_t xdata)
{
	struct xpc_object *xo = xdata;

	if (xo == NULL)
		return (0);

	if (xo->xo_xpc_type == _XPC_TYPE_DATA)
		return (xo->xo_size);

	return (0);	
}

const void *
xpc_data_get_bytes_ptr(xpc_object_t xdata)
{
	struct xpc_object *xo = xdata;

	if (xo == NULL)
		return (NULL);

	if (xo->xo_xpc_type == _XPC_TYPE_DATA)
		return ((const void *)xo->xo_ptr);

	return (0);	
}

size_t
xpc_data_get_bytes(xpc_object_t xdata, void *buffer, size_t off, size_t length)
{
	struct xpc_object *xo = xdata;
	size_t n;

	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_DATA)
		return (0);
	if (off >= xo->xo_size)
		return (0);
	n = xo->xo_size - off;
	if (n > length)
		n = length;
	memcpy(buffer, (const char *)xo->xo_ptr + off, n);
	return (n);
}

xpc_object_t
xpc_fd_create(int fd)
{
	xpc_u val;
	int dupfd;

	/* SDK xpc_fd_create: "performs the equivalent of a dup(2)" and returns
	 * NULL for an invalid descriptor; the host still boxes -1 as an
	 * invalid descriptor object (xpc_fd_dup on it returns -1). */
	if (fd >= 0) {
		dupfd = dup(fd);
		if (dupfd < 0)
			return (NULL);
		(void)fcntl(dupfd, F_SETFD, FD_CLOEXEC);
		fd = dupfd;
	}
	val.fd = fd;
	return _xpc_prim_create(_XPC_TYPE_FD, val, 1);
}

int
xpc_fd_dup(xpc_object_t xfd)
{
	struct xpc_object *xo;
	int fd;

	xo = xfd;
	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_FD || xo->xo_fd < 0)
		return -1;

	fd = dup(xo->xo_fd);
	if (fd >= 0)
		(void)fcntl(fd, F_SETFD, FD_CLOEXEC);
	return (fd);
}

xpc_object_t
xpc_string_create(const char *string)
{
	xpc_u val;
	char *copy;
	size_t len;

	if (string == NULL)
		return (NULL);
	len = strlen(string);
	copy = malloc(len + 1);
	if (copy == NULL)
		return (NULL);
	memcpy(copy, string, len + 1);
	val.str = copy;
	return _xpc_prim_create_flags(_XPC_TYPE_STRING, val, len,
	    _XPC_OWNS_BYTES);
}

xpc_object_t
xpc_string_create_with_format(const char *fmt, ...)
{
	va_list ap;
	xpc_u val;
	int n;

	va_start(ap, fmt);
	n = vasprintf(&val.str, fmt, ap);
	va_end(ap);
	if (n < 0)
		return (NULL);
	return _xpc_prim_create_flags(_XPC_TYPE_STRING, val,
	    (size_t)n, _XPC_OWNS_BYTES);
}

xpc_object_t
xpc_string_create_with_format_and_arguments(const char *fmt, va_list ap)
{
	xpc_u val;
	int n;

	n = vasprintf(&val.str, fmt, ap);
	if (n < 0)
		return (NULL);
	return _xpc_prim_create_flags(_XPC_TYPE_STRING, val,
	    (size_t)n, _XPC_OWNS_BYTES);
}

size_t
xpc_string_get_length(xpc_object_t xstring)
{
	struct xpc_object *xo = xstring;

	if (xo == NULL)
		return (0);

	if (xo->xo_xpc_type == _XPC_TYPE_STRING)
		return (xo->xo_size);

	return (0);
}

const char *
xpc_string_get_string_ptr(xpc_object_t xstring)
{
	struct xpc_object *xo = xstring;

	if (xo == NULL)
		return (NULL);

	if (xo->xo_xpc_type == _XPC_TYPE_STRING)
		return (xo->xo_str);

	return (NULL);
}

xpc_object_t
xpc_uuid_create(const uuid_t uuid)
{
	xpc_u val;

	memcpy(val.uuid, uuid, sizeof(uuid_t));
	return _xpc_prim_create(_XPC_TYPE_UUID, val, 1);
}

const uint8_t *
xpc_uuid_get_bytes(xpc_object_t xuuid)
{
	struct xpc_object *xo;

	xo = xuuid;
	if (xo == NULL)
		return (NULL);

	if (xo->xo_xpc_type == _XPC_TYPE_UUID)
		return ((uint8_t*)&xo->xo_uuid);

	return (NULL);
}

xpc_type_t
xpc_get_type(xpc_object_t obj)
{
	struct xpc_object *xo;

	xo = obj;
	if (xo == NULL)
		return (NULL);
	return (xpc_typemap[xo->xo_xpc_type]);
}

/* A7: public XPC API (SDK: xpc/xpc.h:447).  The type pointers are the
 * _xpc_type_* sentinels; xpc_typemap/xpc_typestr already pair each with its
 * Apple name (host probe: xpc_type_get_name(XPC_TYPE_STRING) == "string"). */
const char *
xpc_type_get_name(xpc_type_t type)
{
	size_t i;

	/* Host probe C162: xpc_type_get_name(xpc_get_type(NULL)) is
	 * "<unknown>". */
	if (type == NULL)
		return ("<unknown>");
	for (i = 0; i < sizeof(xpc_typemap) / sizeof(xpc_typemap[0]); i++)
		if (xpc_typemap[i] == type)
			return (xpc_typestr[i]);
	/* Host probe C150: an unknown type pointer names as "<unknown>". */
	return ("<unknown>");
}

bool
xpc_equal(xpc_object_t x1, xpc_object_t x2)
{
	struct xpc_object *xo1, *xo2;

	xo1 = x1;
	xo2 = x2;
	/* Host probe C231: equal(NULL, NULL) traps; one NULL only returns
	 * false. No pointer-identity shortcut: the host compares by value,
	 * so a NaN is not equal to itself, even inside a container (host
	 * probe C140). */
	if (xo1 == NULL && xo2 == NULL)
		__builtin_trap();
	if (xo1 == NULL || xo2 == NULL)
		return (false);
	if (xo1->xo_xpc_type != xo2->xo_xpc_type)
		return (false);

	switch (xo1->xo_xpc_type) {
	case _XPC_TYPE_NULL:
		return (true);
	case _XPC_TYPE_BOOL:
		return (xo1->xo_bool == xo2->xo_bool);
	case _XPC_TYPE_INT64:
	case _XPC_TYPE_DATE:
		return (xo1->xo_int == xo2->xo_int);
	case _XPC_TYPE_UINT64:
		return (xo1->xo_uint == xo2->xo_uint);
	case _XPC_TYPE_DOUBLE:
		return (xo1->xo_d == xo2->xo_d);
	case _XPC_TYPE_STRING:
		return (strcmp(xpc_string_get_string_ptr(x1),
		    xpc_string_get_string_ptr(x2)) == 0);
	case _XPC_TYPE_DATA:
		return (xpc_data_get_length(x1) == xpc_data_get_length(x2) &&
		    memcmp(xpc_data_get_bytes_ptr(x1),
		    xpc_data_get_bytes_ptr(x2), xpc_data_get_length(x1)) == 0);
	case _XPC_TYPE_UUID:
		return (memcmp(xo1->xo_uuid, xo2->xo_uuid,
		    sizeof(uuid_t)) == 0);
	case _XPC_TYPE_ARRAY: {
		size_t i, count = xpc_array_get_count(x1);
		if (count != xpc_array_get_count(x2))
			return (false);
		for (i = 0; i < count; i++)
			if (!xpc_equal(xpc_array_get_value(x1, i),
			    xpc_array_get_value(x2, i)))
				return (false);
		return (true);
	}
	case _XPC_TYPE_DICTIONARY: {
		__block bool equal = true;
		if (xpc_dictionary_get_count(x1) !=
		    xpc_dictionary_get_count(x2))
			return (false);
		xpc_dictionary_apply(x1, ^(const char *k, xpc_object_t v) {
			if (!xpc_equal(v, xpc_dictionary_get_value(x2, k)))
				equal = false;
			return equal;
		});
		return (equal);
	}
	case _XPC_TYPE_ENDPOINT:
		return (xo1->xo_port == xo2->xo_port);
	case _XPC_TYPE_CONNECTION:
		/* Host probe C174 conn_equal: two distinct connections to the
		 * same endpoint are not equal; a connection equals itself and
		 * its copy (which is the same object, retained). */
		return (xo1 == xo2);
	case _XPC_TYPE_FD:
		/* SDK xpc_fd_create: pointer equality is the only valid test
		 * between file descriptor objects (host probe C136/C140). */
		return (xo1 == xo2);
	default:
		return (xo1->xo_u.ui == xo2->xo_u.ui);
	}
}

xpc_object_t
xpc_copy(xpc_object_t obj)
{
	struct xpc_object *xo, *xotmp;
	size_t i;

	/* Host probe C302 null-type/copy-sent: copying a type sentinel never
	 * dereferences it; the sentinel comes back unchanged, except the
	 * endpoint/fd/shmem sentinels, which the host copies to NULL. */
	for (i = 0; i < sizeof(xpc_typemap) / sizeof(xpc_typemap[0]); i++)
		if (obj == (xpc_object_t)xpc_typemap[i] && obj != NULL) {
			if (obj == (xpc_object_t)XPC_TYPE_ENDPOINT ||
			    obj == (xpc_object_t)XPC_TYPE_FD ||
			    obj == (xpc_object_t)XPC_TYPE_SHMEM)
				return (NULL);
			return (obj);
		}
	xo = obj;
	/* Host probe C231: copying NULL traps. */
	if (xo == NULL)
		__builtin_trap();
	switch (xo->xo_xpc_type) {
		/* Host probe C111 copy_semantics/copy_exotic: immutable
		 * value types (and endpoints) copy by retaining the same
		 * object; only containers are deep-copied. */
		case _XPC_TYPE_BOOL:
		case _XPC_TYPE_INT64:
		case _XPC_TYPE_UINT64:
		case _XPC_TYPE_DATE:
		case _XPC_TYPE_DOUBLE:
		case _XPC_TYPE_NULL:
		case _XPC_TYPE_UUID:
		case _XPC_TYPE_STRING:
		case _XPC_TYPE_DATA:
		case _XPC_TYPE_ENDPOINT:
		case _XPC_TYPE_POINTER:
			return (xpc_retain(obj));

		case _XPC_TYPE_FD:
			/* SDK xpc_fd_create: a copy is not equal to the
			 * original; the copy owns a dup of the descriptor. */
			return (xpc_fd_create(xo->xo_fd));

		case _XPC_TYPE_MACH_SEND:
		case _XPC_TYPE_MACH_SEND_ONCE:
		case _XPC_TYPE_MACH_RECV:
			/* Host probe C136: xpc_copy(mach_send) is the same
			 * object (retained). */
			return (xpc_retain(obj));

		case _XPC_TYPE_SHMEM: {
			/* Host probe C150: copying a shmem object yields a new
			 * shmem object over the same memory (not equal to the
			 * original, maps the same bytes). */
			struct xpc_shmem_state *sh =
			    (struct xpc_shmem_state *)(uintptr_t)xo->xo_u.ptr;
			struct xpc_shmem_state *nsh = calloc(1, sizeof(*nsh));
			xpc_u nval;

			if (nsh == NULL)
				return (NULL);
			if (sh != NULL) {
				nsh->region = sh->region;
				nsh->length = sh->length;
#ifdef __MACH__
				nsh->port = sh->port;
				if (nsh->port != MACH_PORT_NULL)
					mach_port_mod_refs(mach_task_self(),
					    nsh->port, MACH_PORT_RIGHT_SEND, 1);
#endif
			}
			nval.ptr = (uintptr_t)nsh;
			return (_xpc_prim_create(_XPC_TYPE_SHMEM, nval,
			    sizeof(*nsh)));
		}

		case _XPC_TYPE_RICH_ERROR: {
			/* Host probe C113: copying a rich error creates a
			 * new object with the same description/retry. */
			struct xpc_rich_error_state *st =
			    (struct xpc_rich_error_state *)(uintptr_t)xo->xo_u.ptr;
			return (_xpc_rich_error_create(st ? st->desc : "",
			    st ? st->can_retry : false));
		}

		case _XPC_TYPE_DICTIONARY:
		case _XPC_TYPE_ERROR:
			/* Host probe C136: copying an error yields a plain
			 * dictionary with the same XPCErrorDescription. */
			xotmp = xpc_dictionary_create(NULL, NULL, 0);
			xpc_dictionary_apply(obj, ^(const char *k, xpc_object_t v) {
			    xpc_object_t cv = xpc_copy(v);
			    if (cv != NULL) {
				    xpc_dictionary_set_value(xotmp, k, cv);
				    xpc_release(cv);
			    }
			    return (bool)true;
			});
			return (xotmp);

		case _XPC_TYPE_ARRAY:
			xotmp = xpc_array_create(NULL, 0);
			xpc_array_apply(obj, ^(size_t idx, xpc_object_t v) {
			    (void)idx;
			    xpc_object_t cv = xpc_copy(v);
			    if (cv != NULL) {
				    xpc_array_append_value(xotmp, cv);
				    xpc_release(cv);
			    }
			    return ((bool)true);
			});
			return (xotmp);
	}

	return (0);
}

/* Host-pinned (C111 hashprobe): djb2 forward over the bytes, stopping
 * at the first NUL byte; a NULL buffer hashes to 0. Both supported
 * arches are little-endian, matching the host byte order. */
static size_t
xpc_data_hash(const uint8_t *data, size_t length)
{
	size_t hash = 5381;
	size_t i;

	if (data == NULL)
		return (0);
	for (i = 0; i < length; i++) {
		if (data[i] == 0)
			break;
		hash = hash * 33 + data[i];
	}
	return (hash);
}

size_t
xpc_hash(xpc_object_t obj)
{
	struct xpc_object *xo;
	__block size_t hash = 0;

	xo = obj;
	/* Host probe C231: hashing NULL traps. */
	if (xo == NULL)
		__builtin_trap();
	switch (xo->xo_xpc_type) {
	case _XPC_TYPE_BOOL:
		/* Host probe C182: BOOL hashes are the host's singleton
		 * constants, not the INT64 byte hash (which would make true
		 * and 1 collide). */
		return (xo->xo_bool ? 0xB001 : 0x100B);

	case _XPC_TYPE_INT64:
	case _XPC_TYPE_DATE:
		return (xpc_data_hash((const uint8_t *)&xo->xo_int,
		    sizeof(xo->xo_int)));

	case _XPC_TYPE_UINT64:
		return (xpc_data_hash((const uint8_t *)&xo->xo_uint,
		    sizeof(xo->xo_uint)));

	case _XPC_TYPE_DOUBLE:
		return (xpc_data_hash((const uint8_t *)&xo->xo_d,
		    sizeof(xo->xo_d)));

	case _XPC_TYPE_UUID:
		return (xpc_data_hash((const uint8_t *)xo->xo_uuid,
		    sizeof(xo->xo_uuid)));

	case _XPC_TYPE_ENDPOINT:
		return ((size_t)xo->xo_u.ui);

	case _XPC_TYPE_SHMEM: {
		/* Host probe C231: two shmem objects over one region hash
		 * equal (a copy shares the region), objects over different
		 * regions do not. Hash the region identity, not contents;
		 * xpc_data_hash stops at a zero byte and regions are
		 * page-aligned, so mix the pointer bytes here instead. */
		struct xpc_shmem_state *sh =
		    (struct xpc_shmem_state *)(uintptr_t)xo->xo_u.ptr;
		uintptr_t r;
		size_t i;

		if (sh == NULL)
			return (0);
		r = (uintptr_t)sh->region;
		hash = 5381;
		for (i = 0; i < sizeof(r); i++)
			hash = hash * 33 + (uint8_t)(r >> (i * 8));
		return (hash ^ sh->length);
	}

	case _XPC_TYPE_STRING:
		return (xpc_data_hash(
		    (const uint8_t *)xpc_string_get_string_ptr(obj),
		    xpc_string_get_length(obj)));

	case _XPC_TYPE_DATA:
		return (xpc_data_hash(
		    xpc_data_get_bytes_ptr(obj),
		    xpc_data_get_length(obj)));

	case _XPC_TYPE_ERROR:
	case _XPC_TYPE_DICTIONARY:
		/* Host probe C167: the hash is the sum of the value hashes;
		 * keys do not contribute (dict {a:1} == array [1]).
		 * Host probe C217: error globals hash like their dictionary
		 * contents (a copy hashes equal to the global). */
		xpc_dictionary_apply(obj, ^(const char *k, xpc_object_t v) {
			(void)k;
			hash += xpc_hash(v);
			return ((bool)true);
		});
		return (hash);

	case _XPC_TYPE_ARRAY:
		xpc_array_apply(obj, ^(size_t idx, xpc_object_t v) {
			(void)idx;
			hash += xpc_hash(v);
			return ((bool)true);
		});
		return (hash);
	}

	return (0);
}

__private_extern__ const char *
_xpc_get_type_name(xpc_object_t obj)
{
	struct xpc_object *xo;

	xo = obj;
	return (xpc_typestr[xo->xo_xpc_type]);	
}
