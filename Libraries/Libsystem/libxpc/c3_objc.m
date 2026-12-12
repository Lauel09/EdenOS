/* C3: OS_xpc_object class. Host probe5 (dyld_info + ObjC runtime):
 * superclass OS_object, instanceSize 8 (no ivars), methods
 * init/dealloc/description/debugDescription, protocol OS_xpc_object.
 * The wrapped xpc_object_t is kept in an associated object. */
#include <objc/runtime.h>
#import <objc/NSObject.h>
#include "xpc/xpc.h"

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
