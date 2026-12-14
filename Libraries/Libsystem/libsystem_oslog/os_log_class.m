/* SPDX-License-Identifier: MPL-2.0 */
/*
 * OS_os_log class. Host macOS exports it from libsystem_trace as an
 * OS_object subclass (8 bytes, one dealloc method, no protocols). Eden
 * defines it here so the class is exported without restaging the
 * boot-critical libsystem_trace; libSystem.B reexports this dylib.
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
