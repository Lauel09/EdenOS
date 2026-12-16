/*
 * libxpc's exported global objects: XPC_BOOL_TRUE/FALSE and the
 * XPC_ERROR_CONNECTION_* dictionaries.  They used to be zero-size
 * placeholders, so xpc_release() wrote into constant memory and a handler
 * reading XPC_ERROR_KEY_DESCRIPTION read garbage.  Here they are real,
 * immortal xpc objects (retain/release ignore _XPC_IMMORTAL), as on macOS.
 */

/* Rename the public declarations so this file can define the same symbols
 * with libxpc's real object layout (via asm labels below). */
#define _xpc_bool_true			_xpc_bool_true_decl
#define _xpc_bool_false			_xpc_bool_false_decl
#define _xpc_error_connection_interrupted	_xpc_error_connection_interrupted_decl
#define _xpc_error_connection_invalid	_xpc_error_connection_invalid_decl
#define _xpc_error_termination_imminent	_xpc_error_termination_imminent_decl
#define _xpc_error_key_description	_xpc_error_key_description_decl
#define _xpc_event_key_name		_xpc_event_key_name_decl
#include <xpc/xpc.h>
#include "xpc_internal.h"
#undef _xpc_bool_true
#undef _xpc_bool_false
#undef _xpc_error_connection_interrupted
#undef _xpc_error_connection_invalid
#undef _xpc_error_termination_imminent
#undef _xpc_error_key_description
#undef _xpc_event_key_name

const char *const xpc_error_key_description_value
    __asm__("__xpc_error_key_description") = "XPCErrorDescription";
const char *const xpc_event_key_name_value
    __asm__("__xpc_event_key_name") = "XPCEventName";

/*
 * Everything is initialized statically: libxpc must not have a static
 * initializer (dyld refuses one in an image that does not link libSystem,
 * which a libSystem member cannot), and Apple's libxpc has none either.
 * Errors are XPC_TYPE_ERROR objects with dictionary storage (the dictionary
 * getters work on them, as on macOS).  Each holds one pair, XPCErrorDescription -> string, with
 * its TAILQ links spelled out.
 */
extern void *OBJC_CLASS_$_OS_xpc_object __asm__("_OBJC_CLASS_$_OS_xpc_object");

#define IMMORTAL_HDR(type, size) \
	.isa = &OBJC_CLASS_$_OS_xpc_object, \
	.xo_xpc_type = (type), .xo_flags = _XPC_IMMORTAL, .xo_refcnt = 1, \
	.xo_size = (size)

struct xpc_object xpc_bool_true_obj __asm__("__xpc_bool_true") = {
	IMMORTAL_HDR(_XPC_TYPE_BOOL, 1), .xo_u.b = true,
};
struct xpc_object xpc_bool_false_obj __asm__("__xpc_bool_false") = {
	IMMORTAL_HDR(_XPC_TYPE_BOOL, 1), .xo_u.b = false,
};

#define XPC_ERROR_OBJECT(var, sym, text)					\
	extern struct xpc_object var __asm__(sym);				\
	static struct xpc_object var##_desc = {					\
		IMMORTAL_HDR(_XPC_TYPE_STRING, sizeof(text) - 1),		\
		.xo_u.str = (char *)(text),					\
	};								\
	static struct xpc_dict_pair var##_pair = {				\
		.key = "XPCErrorDescription",					\
		.value = &var##_desc,						\
		.xo_link = { .tqe_next = NULL,					\
		    .tqe_prev = &var.xo_u.dict.tqh_first },			\
	};								\
	struct xpc_object var = {						\
		IMMORTAL_HDR(_XPC_TYPE_ERROR, 1),				\
		.xo_u.dict = { .tqh_first = &var##_pair,			\
		    .tqh_last = &var##_pair.xo_link.tqe_next },			\
	}

XPC_ERROR_OBJECT(xpc_err_interrupted_obj, "__xpc_error_connection_interrupted",
    "Connection interrupted");
XPC_ERROR_OBJECT(xpc_err_invalid_obj, "__xpc_error_connection_invalid",
    "Connection invalid");
XPC_ERROR_OBJECT(xpc_err_imminent_obj, "__xpc_error_termination_imminent",
    "Termination imminent");
