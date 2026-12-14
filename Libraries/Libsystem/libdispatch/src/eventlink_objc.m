// SPDX-License-Identifier: MPL-2.0
// OS_os_eventlink class. The os_eventlink SPI is not implemented yet
// (spi_shims.c logs and returns NULL); this class exists so the libdispatch
// export surface matches the host's.

#define OS_OBJECT_USE_OBJC 1
#define OS_OBJECT_SWIFT3 1
#import <os/object.h>

__attribute__((visibility("default")))
@interface OS_os_eventlink : OS_object
@end

@implementation OS_os_eventlink

- (instancetype)init
{
	return [super init];
}

- (void)dealloc
{
	[super dealloc];
}

@end
