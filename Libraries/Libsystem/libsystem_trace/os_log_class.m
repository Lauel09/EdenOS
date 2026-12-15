/* SPDX-License-Identifier: MPL-2.0 */
/*
 * OS_os_log.  Host libsystem_trace exports it as an OS_object subclass
 * (8 bytes, one dealloc method, no protocols; host-probed).  OS_object is
 * owned by libdispatch, which already implements it in the guest; declaring
 * it here (without an implementation) binds OS_os_log's superclass to that
 * class instead of registering a duplicate.
 */
#include <objc/runtime.h>
#import <objc/NSObject.h>

@interface OS_object : NSObject
@end

__attribute__((visibility("default")))
@interface OS_os_log : OS_object
@end

@implementation OS_os_log

- (void)dealloc
{
	[super dealloc];
}

@end
