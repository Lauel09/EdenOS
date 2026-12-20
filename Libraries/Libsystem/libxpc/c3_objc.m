/* C3: OS_xpc_object class. Host probe5 (dyld_info + ObjC runtime):
 * superclass OS_object, instanceSize 8 (no ivars), methods
 * init/dealloc/description/debugDescription, protocol OS_xpc_object.
 * The wrapped xpc_object_t is kept in an associated object. */
#include <objc/runtime.h>
#import <objc/NSObject.h>
#include "xpc/xpc.h"
#include "xpc_internal.h"

@interface OS_object : NSObject
@end

@protocol OS_xpc_object
@end

@interface OS_xpc_object : OS_object
@end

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
	return [super description];
}

- (id)debugDescription
{
	return [super description];
}

@end

Class
xpc_get_class4NSXPC(void)
{
	return [OS_xpc_object class];
}
