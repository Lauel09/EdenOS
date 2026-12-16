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
#include <string.h>
#include <math.h>
#include <xpc/xpc.h>
#include "xpc_internal.h"

xpc_object_t
xpc_array_create(const xpc_object_t *objects, size_t count)
{
	struct xpc_object *xo;
	size_t i;
	xpc_u val = { 0 };

	xo = _xpc_prim_create(_XPC_TYPE_ARRAY, val, 0);

	for (i = 0; i < count; i++)
		xpc_array_append_value(xo, objects[i]);

	return (xo);
}

/* A7: public XPC API (SDK: xpc/xpc.h:1208). */
xpc_object_t
xpc_array_create_empty(void)
{
	return (xpc_array_create(NULL, 0));
}

void
xpc_array_set_value(xpc_object_t xarray, size_t index, xpc_object_t value)
{
	struct xpc_object *xo, *old;

	xo = xarray;
	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_ARRAY)
		return;

	if (index == XPC_ARRAY_APPEND)
		return xpc_array_append_value(xarray, value);

	/* Host probe C237: setting an index past the end traps. */
	if (index >= xo->xo_size)
		__builtin_trap();

	xpc_retain(value);
	old = xo->xo_array.items[index];
	xo->xo_array.items[index] = value;
	xpc_release(old);
}
	
void
xpc_array_append_value(xpc_object_t xarray, xpc_object_t value)
{
	struct xpc_object *xo;
	struct xpc_array_state *arr;
	struct xpc_object **items;
	size_t cap;

	xo = xarray;
	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_ARRAY)
		return;
	arr = &xo->xo_array;

	if (xo->xo_size == arr->capacity) {
		cap = arr->capacity == 0 ? 8 : arr->capacity * 2;
		items = realloc(arr->items, cap * sizeof(*items));
		if (items == NULL)
			return;
		arr->items = items;
		arr->capacity = cap;
	}
	arr->items[xo->xo_size] = value;
	xpc_retain(value);
	xo->xo_size++;
}


xpc_object_t
xpc_array_get_value(xpc_object_t xarray, size_t index)
{
	struct xpc_object *xo;

	xo = xarray;
	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_ARRAY)
		return (NULL);
	/* Host probe C240: an out-of-range index traps (Apple assert). */
	if (index >= xo->xo_size)
		__builtin_trap();
	return (xo->xo_array.items[index]);
}

size_t
xpc_array_get_count(xpc_object_t xarray)
{
	struct xpc_object *xo;

	xo = xarray;
	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_ARRAY)
		return (0);
	return (xo->xo_size);
}

void
xpc_array_set_bool(xpc_object_t xarray, size_t index, bool value)
{
	struct xpc_object *xo, *xotmp;

	xo = xarray;
	xotmp = xpc_bool_create(value);
	xpc_array_set_value(xarray, index, xotmp);
	xpc_release(xotmp);
	return (void)0;
}


void
xpc_array_set_int64(xpc_object_t xarray, size_t index, int64_t value)
{
	struct xpc_object *xo, *xotmp;

	xo = xarray;
	xotmp = xpc_int64_create(value);
	xpc_array_set_value(xarray, index, xotmp);
	xpc_release(xotmp);
	return (void)0;
}

void
xpc_array_set_uint64(xpc_object_t xarray, size_t index, uint64_t value)
{
	struct xpc_object *xo, *xotmp;

	xo = xarray;
	xotmp = xpc_uint64_create(value);
	xpc_array_set_value(xarray, index, xotmp);
	xpc_release(xotmp);
	return (void)0;
}

void
xpc_array_set_double(xpc_object_t xarray, size_t index, double value)
{
	struct xpc_object *xo, *xotmp;

	xo = xarray;
	xotmp = xpc_double_create(value);
	xpc_array_set_value(xarray, index, xotmp);
	xpc_release(xotmp);
	return (void)0;
}

void
xpc_array_set_date(xpc_object_t xarray, size_t index, int64_t value)
{
	struct xpc_object *xo, *xotmp;

	xo = xarray;
	xotmp = xpc_date_create(value);
	xpc_array_set_value(xarray, index, xotmp);
	xpc_release(xotmp);
	return (void)0;
}

void
xpc_array_set_data(xpc_object_t xarray, size_t index, const void *data,
    size_t length)
{
	struct xpc_object *xo, *xotmp;

	xo = xarray;
	xotmp = xpc_data_create(data, length);
	xpc_array_set_value(xarray, index, xotmp);
	xpc_release(xotmp);
	return (void)0;
}

void
xpc_array_set_string(xpc_object_t xarray, size_t index, const char *string)
{
	struct xpc_object *xo, *xotmp;

	xo = xarray;
	xotmp = xpc_string_create(string);
	xpc_array_set_value(xarray, index, xotmp);
	xpc_release(xotmp);
	return (void)0;
}

void
xpc_array_set_uuid(xpc_object_t xarray, size_t index, const uuid_t value)
{
	struct xpc_object *xo, *xotmp;

	xo = xarray;
	xotmp = xpc_uuid_create(value);
	xpc_array_set_value(xarray, index, xotmp);
	xpc_release(xotmp);
	return (void)0;
}

void
xpc_array_set_fd(xpc_object_t xarray, size_t index, int value)
{
	xpc_object_t xotmp = xpc_fd_create(value);

	if (xotmp != NULL) {
		xpc_array_set_value(xarray, index, xotmp);
		xpc_release(xotmp);
	}
}

void
xpc_array_set_connection(xpc_object_t xarray, size_t index,
    xpc_connection_t value)
{
	xpc_endpoint_t endpoint;

	if (xarray == NULL || value == NULL)
		return;
	endpoint = xpc_endpoint_create(value);
	if (endpoint != NULL) {
		xpc_array_set_value(xarray, index, (xpc_object_t)endpoint);
		xpc_release((xpc_object_t)endpoint);
	}
}

bool
xpc_array_get_bool(xpc_object_t xarray, size_t index)
{
	struct xpc_object *xotmp;

	xotmp = xpc_array_get_value(xarray, index);
	return (xpc_bool_get_value(xotmp));
}

int64_t
xpc_array_get_int64(xpc_object_t xarray, size_t index)
{
	struct xpc_object *xotmp;

	xotmp = xpc_array_get_value(xarray, index);
	return (xpc_int64_get_value(xotmp));
}

uint64_t
xpc_array_get_uint64(xpc_object_t xarray, size_t index)
{
	struct xpc_object *xotmp;

	xotmp = xpc_array_get_value(xarray, index);
	return (xpc_uint64_get_value(xotmp));
}

double
xpc_array_get_double(xpc_object_t xarray, size_t index)
{
	struct xpc_object *xotmp;

	xotmp = xpc_array_get_value(xarray, index);
	/* Host probe C140: like the dictionary getter, a non-double value
	 * reads back as NaN. */
	if (xotmp == NULL || xotmp->xo_xpc_type != _XPC_TYPE_DOUBLE)
		return (NAN);
	return (xotmp->xo_d);
}

int64_t
xpc_array_get_date(xpc_object_t xarray, size_t index)
{
	struct xpc_object *xotmp;

	xotmp = xpc_array_get_value(xarray, index);
	return (xpc_date_get_value(xotmp));
}

const void *
xpc_array_get_data(xpc_object_t xarray, size_t index, size_t *length)
{
	struct xpc_object *xotmp;

	xotmp = xpc_array_get_value(xarray, index);
	if (length != NULL)
		*length = xpc_data_get_length(xotmp);
	return (xpc_data_get_bytes_ptr(xotmp));
}

const uint8_t *
xpc_array_get_uuid(xpc_object_t xarray, size_t index)
{
	struct xpc_object *xotmp;

	xotmp = xpc_array_get_value(xarray, index);
	return (xpc_uuid_get_bytes(xotmp));
}

const char *
xpc_array_get_string(xpc_object_t xarray, size_t index)
{
	struct xpc_object *xotmp;

	xotmp = xpc_array_get_value(xarray, index);
	return (xpc_string_get_string_ptr(xotmp));
}

xpc_object_t
xpc_array_get_array(xpc_object_t xarray, size_t index)
{
	struct xpc_object *xotmp;

	xotmp = xpc_array_get_value(xarray, index);
	if (xotmp == NULL || xotmp->xo_xpc_type != _XPC_TYPE_ARRAY)
		return (NULL);
	return (xotmp);
}

xpc_object_t
xpc_array_get_dictionary(xpc_object_t xarray, size_t index)
{
	struct xpc_object *xotmp;

	xotmp = xpc_array_get_value(xarray, index);
	if (xotmp == NULL || xotmp->xo_xpc_type != _XPC_TYPE_DICTIONARY)
		return (NULL);
	return (xotmp);
}

int
xpc_array_dup_fd(xpc_object_t array, size_t index)
{
	xpc_object_t value = xpc_array_get_value(array, index);

	if (value == NULL || xpc_get_type(value) != XPC_TYPE_FD)
		return (-1);
	return (xpc_fd_dup(value));
}

bool
xpc_array_apply(xpc_object_t xarray, xpc_array_applier_t applier)
{
	struct xpc_object *xo;
	size_t i, count;

	xo = xarray;
	/* Host probe C240: applying to a non-array traps (Apple assert). */
	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_ARRAY)
		__builtin_trap();

	/* The count is fixed at entry: an applier that appends must not make
	 * the walk endless (host asserts on any mutation instead). */
	count = xo->xo_size;
	for (i = 0; i < count && i < xo->xo_size; i++) {
		if (!applier(i, xo->xo_array.items[i]))
			return (false);
	}

	return (true);
}
