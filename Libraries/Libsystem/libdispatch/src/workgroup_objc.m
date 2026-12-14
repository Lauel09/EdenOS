// SPDX-License-Identifier: MPL-2.0
// The OS_os_workgroup class family. os_workgroup objects are allocated as
// instances of these classes (see workgroup_internal.h) so that
// object_getClass() of a workgroup matches the class the host returns.

#define OS_OBJECT_USE_OBJC 1
#define OS_OBJECT_SWIFT3 1
#import <os/object.h>
#import <objc/runtime.h>
#include <stdlib.h>
#include "workgroup_internal.h"

@protocol OS_os_workgroup_interval
@end
@protocol OS_os_workgroup_parallel
@end

__attribute__((visibility("default"))) @interface OS_os_workgroup : OS_object <OS_os_workgroup_interval>
@end
__attribute__((visibility("default"))) @interface OS_os_workgroup_interval : OS_os_workgroup <OS_os_workgroup_interval>
@end
__attribute__((visibility("default"))) @interface OS_os_workgroup_parallel : OS_os_workgroup <OS_os_workgroup_parallel>
@end

void *
_os_workgroup_objc_alloc(int kind, size_t size)
{
	Class cls = [OS_os_workgroup class];
	if (kind == _os_workgroup_kind_parallel) {
		cls = [OS_os_workgroup_parallel class];
	} else if (kind == _os_workgroup_kind_interval) {
		cls = [OS_os_workgroup_interval class];
	}
	return class_createInstance(cls, size - sizeof(void *));
}

@implementation OS_os_workgroup

- (instancetype)init
{
	return [super init];
}

- (id)retain
{
	__sync_add_and_fetch(&((struct os_workgroup_s *)self)->refcnt, 1);
	return self;
}

- (oneway void)release
{
	struct os_workgroup_s *wg = (struct os_workgroup_s *)self;

	if (__sync_sub_and_fetch(&wg->refcnt, 1) == 0) {
		[self dealloc];
	}
}

- (void)dealloc
{
	struct os_workgroup_s *wg = (struct os_workgroup_s *)self;

	free(wg->name);
	[super dealloc];
}

@end

@implementation OS_os_workgroup_interval
@end

@implementation OS_os_workgroup_parallel
@end
