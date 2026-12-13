// SPDX-License-Identifier: MPL-2.0
#include <stdint.h>
#include <string.h>
#include <syslog.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdarg.h>
#include <unistd.h>
#include <xpc/xpc.h>
#include <xpc/launchd.h>
#include "launch.h"
#include "core.h"
#include "log.h"

static void
b14_console_log(const char *fmt, ...)
{
	static int fd = -2;
	char buf[1024];
	va_list ap;
	int n;

	if (fd == -2)
		fd = open("/dev/console", O_WRONLY);
	if (fd < 0)
		return;
	va_start(ap, fmt);
	n = vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	if (n > 0) {
		if ((size_t)n >= sizeof(buf))
			n = sizeof(buf) - 1;
		(void)write(fd, buf, n);
	}
}

static launch_data_t
b14_xpc_to_ld(xpc_object_t obj)
{
	if (obj == NULL)
		return NULL;
	xpc_type_t type = xpc_get_type(obj);
	if (type == XPC_TYPE_DICTIONARY) {
		launch_data_t dict = launch_data_alloc(LAUNCH_DATA_DICTIONARY);
		if (dict == NULL)
			return NULL;
		xpc_dictionary_apply(obj, ^bool(const char *key, xpc_object_t value) {
			launch_data_t child = b14_xpc_to_ld(value);
			if (child != NULL) {
				launch_data_dict_insert(dict, child, key);
			}
			return true;
		});
		return dict;
	} else if (type == XPC_TYPE_ARRAY) {
		launch_data_t array = launch_data_alloc(LAUNCH_DATA_ARRAY);
		if (array == NULL)
			return NULL;
		size_t count = xpc_array_get_count(obj);
		for (size_t i = 0; i < count; i++) {
			launch_data_t child = b14_xpc_to_ld(xpc_array_get_value(obj, i));
			if (child != NULL) {
				launch_data_array_set_index(array, child, i);
			}
		}
		return array;
	} else if (type == XPC_TYPE_STRING) {
		return launch_data_new_string(xpc_string_get_string_ptr(obj));
	} else if (type == XPC_TYPE_INT64) {
		return launch_data_new_integer(xpc_int64_get_value(obj));
	} else if (type == XPC_TYPE_UINT64) {
		return launch_data_new_integer((int64_t)xpc_uint64_get_value(obj));
	} else if (type == XPC_TYPE_BOOL) {
		return launch_data_new_bool(xpc_bool_get_value(obj));
	} else if (type == XPC_TYPE_DATA) {
		return launch_data_new_opaque(xpc_data_get_bytes_ptr(obj), xpc_data_get_length(obj));
	} else if (type == XPC_TYPE_DOUBLE) {
		return launch_data_new_integer((int64_t)xpc_double_get_value(obj));
	}
	return NULL;
}

static void
b14_log_obj(xpc_object_t obj, int depth, const char *key)
{
	char indent[16];
	int n = depth * 2 < 15 ? depth * 2 : 15;

	memset(indent, ' ', sizeof(indent));
	indent[n] = '\0';
	if (obj == NULL) {
		b14_console_log( "B14PIPE %s%s=NULL\n", indent, key ? key : "");
		return;
	}
	xpc_type_t type = xpc_get_type(obj);
	if (type == XPC_TYPE_DICTIONARY) {
		b14_console_log( "B14PIPE %s%s DICT\n", indent, key ? key : "");
		xpc_dictionary_apply(obj, ^bool(const char *k, xpc_object_t v) {
			b14_log_obj(v, depth + 1, k);
			return true;
		});
	} else if (type == XPC_TYPE_ARRAY) {
		b14_console_log( "B14PIPE %s%s ARRAY[%zu]\n", indent, key ? key : "", xpc_array_get_count(obj));
		xpc_array_apply(obj, ^bool(size_t i, xpc_object_t v) {
			b14_log_obj(v, depth + 1, "");
			return true;
		});
	} else if (type == XPC_TYPE_STRING) {
		b14_console_log( "B14PIPE %s%s STR=%s\n", indent, key ? key : "", xpc_string_get_string_ptr(obj));
	} else if (type == XPC_TYPE_INT64) {
		b14_console_log( "B14PIPE %s%s I64=%lld\n", indent, key ? key : "", (long long)xpc_int64_get_value(obj));
	} else if (type == XPC_TYPE_UINT64) {
		b14_console_log( "B14PIPE %s%s U64=%llu\n", indent, key ? key : "", (unsigned long long)xpc_uint64_get_value(obj));
	} else if (type == XPC_TYPE_BOOL) {
		b14_console_log( "B14PIPE %s%s BOOL=%d\n", indent, key ? key : "", xpc_bool_get_value(obj));
	} else if (type == XPC_TYPE_DATA) {
		b14_console_log( "B14PIPE %s%s DATA len=%zu\n", indent, key ? key : "", xpc_data_get_length(obj));
	} else {
		b14_console_log( "B14PIPE %s%s TYPE=%p\n", indent, key ? key : "", (void *)type);
	}
}

bool
eden_launchd_pipe_demux(mach_port_t port, xpc_object_t request, xpc_object_t *reply)
{
	(void)port;
	audit_token_t token;
	memset(&token, 0, sizeof(token));
	xpc_dictionary_get_audit_token(request, &token);
	b14_console_log( "B14PIPE client pid=%u uid=%u gid=%u msg:\n", token.val[5], token.val[1], token.val[2]);
	b14_log_obj(request, 1, NULL);
	xpc_object_t r = xpc_dictionary_create_reply(request);
	if (r != NULL) {
		xpc_dictionary_set_int64(r, "error", 22);
		*reply = r;
	}
	return true;
}
