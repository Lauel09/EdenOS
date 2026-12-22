/*
 * C3 / P8-FND-4a: OS_xpc_object and concrete OS_xpc_* ObjC bridged subclasses.
 *
 * Host macOS runtime hierarchy (probed via objc_getClass / class_getSuperclass):
 *   OS_object -> OS_xpc_object -> OS_xpc_<type>
 *
 * Plain ObjC on libobjc only (libxpc does not link Foundation). NSString is
 * looked up dynamically via objc_lookUpClass("NSString") for description /
 * debugDescription, falling back to [super description] when Foundation is
 * not loaded. No +load or static initializers (libSystem member rule).
 */
#include <objc/message.h>
#include <objc/runtime.h>
#import <objc/NSObject.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include "xpc/xpc.h"
#include "xpc_internal.h"

@interface OS_object : NSObject
@end

@protocol OS_xpc_object
@end

@interface OS_xpc_object : OS_object <OS_xpc_object>
@end

#define XPC_DEFINE_SUBCLASS(cls)                                               \
	@interface cls : OS_xpc_object                                         \
	@end                                                                   \
	@implementation cls                                                    \
	@end

XPC_DEFINE_SUBCLASS(OS_xpc_dictionary)
XPC_DEFINE_SUBCLASS(OS_xpc_array)
XPC_DEFINE_SUBCLASS(OS_xpc_connection)
XPC_DEFINE_SUBCLASS(OS_xpc_endpoint)
XPC_DEFINE_SUBCLASS(OS_xpc_data)
XPC_DEFINE_SUBCLASS(OS_xpc_string)
XPC_DEFINE_SUBCLASS(OS_xpc_fd)
XPC_DEFINE_SUBCLASS(OS_xpc_shmem)
XPC_DEFINE_SUBCLASS(OS_xpc_error)
XPC_DEFINE_SUBCLASS(OS_xpc_null)
XPC_DEFINE_SUBCLASS(OS_xpc_bool)
XPC_DEFINE_SUBCLASS(OS_xpc_int64)
XPC_DEFINE_SUBCLASS(OS_xpc_uint64)
XPC_DEFINE_SUBCLASS(OS_xpc_double)
XPC_DEFINE_SUBCLASS(OS_xpc_date)
XPC_DEFINE_SUBCLASS(OS_xpc_uuid)
XPC_DEFINE_SUBCLASS(OS_xpc_mach_send)
XPC_DEFINE_SUBCLASS(OS_xpc_pipe)
XPC_DEFINE_SUBCLASS(OS_xpc_pointer)
XPC_DEFINE_SUBCLASS(OS_xpc_mach_recv)
XPC_DEFINE_SUBCLASS(OS_xpc_activity)
XPC_DEFINE_SUBCLASS(OS_xpc_bundle)
XPC_DEFINE_SUBCLASS(OS_xpc_service)
XPC_DEFINE_SUBCLASS(OS_xpc_rich_error)

#undef XPC_DEFINE_SUBCLASS

static const char c3_xpc_object_key;

@implementation OS_xpc_object

- (id)init
{
	return [super init];
}

- (id)retain
{
	struct xpc_object *xo = (struct xpc_object *)self;
	if (xo->xo_xpc_type != 0)
		return (id)xpc_retain((xpc_object_t)self);
	return [super retain];
}

- (oneway void)release
{
	struct xpc_object *xo = (struct xpc_object *)self;
	if (xo->xo_xpc_type != 0) {
		xpc_release((xpc_object_t)self);
		return;
	}
	[super release];
}

- (id)autorelease
{
	struct xpc_object *xo = (struct xpc_object *)self;
	if (xo->xo_xpc_type != 0 && (xo->xo_flags & _XPC_IMMORTAL))
		return self;
	return [super autorelease];
}

- (NSUInteger)retainCount
{
	struct xpc_object *xo = (struct xpc_object *)self;
	if (xo->xo_xpc_type != 0)
		return (NSUInteger)xo->xo_refcnt;
	return [super retainCount];
}

- (BOOL)isEqual:(id)other
{
	if (self == other)
		return YES;
	if (other == nil)
		return NO;
	if (![other isKindOfClass:[OS_xpc_object class]])
		return NO;
	struct xpc_object *xo1 = (struct xpc_object *)self;
	struct xpc_object *xo2 = (struct xpc_object *)other;
	if (xo1->xo_xpc_type != 0 && xo2->xo_xpc_type != 0)
		return xpc_equal((xpc_object_t)self, (xpc_object_t)other) ? YES
									  : NO;
	return [super isEqual:other];
}

- (NSUInteger)hash
{
	struct xpc_object *xo = (struct xpc_object *)self;
	if (xo->xo_xpc_type != 0)
		return (NSUInteger)xpc_hash((xpc_object_t)self);
	return [super hash];
}

- (void)dealloc
{
	id obj = objc_getAssociatedObject(self, &c3_xpc_object_key);
	if (obj != nil) {
		objc_setAssociatedObject(self, &c3_xpc_object_key, nil,
		    OBJC_ASSOCIATION_ASSIGN);
		xpc_release((xpc_object_t)obj);
	}
	[super dealloc];
}

- (id)description
{
	struct xpc_object *xo = (struct xpc_object *)self;
	if (xo->xo_xpc_type != 0) {
		Class nsstr = objc_lookUpClass("NSString");
		if (nsstr != Nil) {
			char *raw = xpc_copy_description((xpc_object_t)self);
			if (raw != NULL) {
				const char *cname =
				    class_getName(object_getClass(self));
				char *formatted = NULL;
				int n = asprintf(&formatted, "<%s: %s>",
				    cname != NULL ? cname : "OS_xpc_object",
				    raw);
				free(raw);
				if (n >= 0 && formatted != NULL) {
					typedef id (*str_utf8_fn)(
					    Class, SEL, const char *);
					id result =
					    ((str_utf8_fn)objc_msgSend)(nsstr,
						sel_registerName(
						    "stringWithUTF8String:"),
						formatted);
					free(formatted);
					if (result != nil)
						return result;
				} else {
					free(formatted);
				}
			}
		}
	}
	return [super description];
}

- (id)debugDescription
{
	return [self description];
}

@end

extern void *OBJC_CLASS_$_OS_xpc_object __asm__("_OBJC_CLASS_$_OS_xpc_object");
extern void *OBJC_CLASS_$_OS_xpc_dictionary
    __asm__("_OBJC_CLASS_$_OS_xpc_dictionary");
extern void *OBJC_CLASS_$_OS_xpc_array __asm__("_OBJC_CLASS_$_OS_xpc_array");
extern void *OBJC_CLASS_$_OS_xpc_connection
    __asm__("_OBJC_CLASS_$_OS_xpc_connection");
extern void *OBJC_CLASS_$_OS_xpc_endpoint
    __asm__("_OBJC_CLASS_$_OS_xpc_endpoint");
extern void *OBJC_CLASS_$_OS_xpc_data __asm__("_OBJC_CLASS_$_OS_xpc_data");
extern void *OBJC_CLASS_$_OS_xpc_string __asm__("_OBJC_CLASS_$_OS_xpc_string");
extern void *OBJC_CLASS_$_OS_xpc_fd __asm__("_OBJC_CLASS_$_OS_xpc_fd");
extern void *OBJC_CLASS_$_OS_xpc_shmem __asm__("_OBJC_CLASS_$_OS_xpc_shmem");
extern void *OBJC_CLASS_$_OS_xpc_error __asm__("_OBJC_CLASS_$_OS_xpc_error");
extern void *OBJC_CLASS_$_OS_xpc_null __asm__("_OBJC_CLASS_$_OS_xpc_null");
extern void *OBJC_CLASS_$_OS_xpc_bool __asm__("_OBJC_CLASS_$_OS_xpc_bool");
extern void *OBJC_CLASS_$_OS_xpc_int64 __asm__("_OBJC_CLASS_$_OS_xpc_int64");
extern void *OBJC_CLASS_$_OS_xpc_uint64 __asm__("_OBJC_CLASS_$_OS_xpc_uint64");
extern void *OBJC_CLASS_$_OS_xpc_double __asm__("_OBJC_CLASS_$_OS_xpc_double");
extern void *OBJC_CLASS_$_OS_xpc_date __asm__("_OBJC_CLASS_$_OS_xpc_date");
extern void *OBJC_CLASS_$_OS_xpc_uuid __asm__("_OBJC_CLASS_$_OS_xpc_uuid");
extern void *OBJC_CLASS_$_OS_xpc_mach_send
    __asm__("_OBJC_CLASS_$_OS_xpc_mach_send");
extern void *OBJC_CLASS_$_OS_xpc_pipe __asm__("_OBJC_CLASS_$_OS_xpc_pipe");
extern void *OBJC_CLASS_$_OS_xpc_pointer
    __asm__("_OBJC_CLASS_$_OS_xpc_pointer");
extern void *OBJC_CLASS_$_OS_xpc_mach_recv
    __asm__("_OBJC_CLASS_$_OS_xpc_mach_recv");
extern void *OBJC_CLASS_$_OS_xpc_activity
    __asm__("_OBJC_CLASS_$_OS_xpc_activity");
extern void *OBJC_CLASS_$_OS_xpc_bundle __asm__("_OBJC_CLASS_$_OS_xpc_bundle");
extern void *OBJC_CLASS_$_OS_xpc_service
    __asm__("_OBJC_CLASS_$_OS_xpc_service");
extern void *OBJC_CLASS_$_OS_xpc_rich_error
    __asm__("_OBJC_CLASS_$_OS_xpc_rich_error");

extern struct xpc_object xpc_immortal_bool_true __asm__("__xpc_bool_true");
extern struct xpc_object xpc_immortal_bool_false __asm__("__xpc_bool_false");
extern struct xpc_object xpc_immortal_err_interrupted
    __asm__("__xpc_error_connection_interrupted");
extern struct xpc_object xpc_immortal_err_invalid
    __asm__("__xpc_error_connection_invalid");
extern struct xpc_object xpc_immortal_err_imminent
    __asm__("__xpc_error_termination_imminent");

static pthread_once_t s_immortal_isa_once = PTHREAD_ONCE_INIT;
static _Atomic(int) s_immortal_isa_done = 0;

static void
xpc_patch_immortal_isas(void)
{
	xpc_immortal_bool_true.isa = &OBJC_CLASS_$_OS_xpc_bool;
	xpc_immortal_bool_false.isa = &OBJC_CLASS_$_OS_xpc_bool;
	xpc_immortal_err_interrupted.isa = &OBJC_CLASS_$_OS_xpc_error;
	xpc_immortal_err_invalid.isa = &OBJC_CLASS_$_OS_xpc_error;
	xpc_immortal_err_imminent.isa = &OBJC_CLASS_$_OS_xpc_error;
	atomic_store_explicit(&s_immortal_isa_done, 1, memory_order_release);
}

__private_extern__ void
_xpc_init_immortal_isa(void)
{
	if (atomic_load_explicit(&s_immortal_isa_done, memory_order_acquire) !=
	    0)
		return;
	(void)pthread_once(&s_immortal_isa_once, xpc_patch_immortal_isas);
}

__private_extern__ void *
_xpc_class_for_type(int type)
{
	_xpc_init_immortal_isa();
	switch (type) {
	case _XPC_TYPE_DICTIONARY:
		return &OBJC_CLASS_$_OS_xpc_dictionary;
	case _XPC_TYPE_ARRAY:
		return &OBJC_CLASS_$_OS_xpc_array;
	case _XPC_TYPE_CONNECTION:
		return &OBJC_CLASS_$_OS_xpc_connection;
	case _XPC_TYPE_ENDPOINT:
		return &OBJC_CLASS_$_OS_xpc_endpoint;
	case _XPC_TYPE_DATA:
		return &OBJC_CLASS_$_OS_xpc_data;
	case _XPC_TYPE_STRING:
		return &OBJC_CLASS_$_OS_xpc_string;
	case _XPC_TYPE_FD:
		return &OBJC_CLASS_$_OS_xpc_fd;
	case _XPC_TYPE_SHMEM:
		return &OBJC_CLASS_$_OS_xpc_shmem;
	case _XPC_TYPE_ERROR:
		return &OBJC_CLASS_$_OS_xpc_error;
	case _XPC_TYPE_NULL:
		return &OBJC_CLASS_$_OS_xpc_null;
	case _XPC_TYPE_BOOL:
		return &OBJC_CLASS_$_OS_xpc_bool;
	case _XPC_TYPE_INT64:
		return &OBJC_CLASS_$_OS_xpc_int64;
	case _XPC_TYPE_UINT64:
		return &OBJC_CLASS_$_OS_xpc_uint64;
	case _XPC_TYPE_DOUBLE:
		return &OBJC_CLASS_$_OS_xpc_double;
	case _XPC_TYPE_DATE:
		return &OBJC_CLASS_$_OS_xpc_date;
	case _XPC_TYPE_UUID:
		return &OBJC_CLASS_$_OS_xpc_uuid;
	case _XPC_TYPE_MACH_SEND:
		return &OBJC_CLASS_$_OS_xpc_mach_send;
	case _XPC_TYPE_PIPE:
		return &OBJC_CLASS_$_OS_xpc_pipe;
	case _XPC_TYPE_POINTER:
		return &OBJC_CLASS_$_OS_xpc_pointer;
	case _XPC_TYPE_MACH_RECV:
		return &OBJC_CLASS_$_OS_xpc_mach_recv;
	case _XPC_TYPE_ACTIVITY:
		return &OBJC_CLASS_$_OS_xpc_activity;
	case _XPC_TYPE_BUNDLE:
		return &OBJC_CLASS_$_OS_xpc_bundle;
	case _XPC_TYPE_SERVICE:
		return &OBJC_CLASS_$_OS_xpc_service;
	case _XPC_TYPE_RICH_ERROR:
		return &OBJC_CLASS_$_OS_xpc_rich_error;
	default:
		return &OBJC_CLASS_$_OS_xpc_object;
	}
}

Class
xpc_get_class4NSXPC(void)
{
	_xpc_init_immortal_isa();
	return [OS_xpc_object class];
}
