// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
#ifndef _HOST_IOKIT_IORETURN_H
#define _HOST_IOKIT_IORETURN_H

#include <stdint.h>

typedef int32_t kern_return_t;
typedef kern_return_t IOReturn;

#define KERN_SUCCESS 0

#ifndef err_system
#define err_system(x) (((uint32_t)(x) & 0x3fU) << 26)
#endif
#ifndef err_sub
#define err_sub(x) (((uint32_t)(x) & 0xfffU) << 14)
#endif
#define sys_iokit err_system(0x38)
#define sub_iokit_common err_sub(0)
#define sub_iokit_usb err_sub(1)
#define iokit_common_err(ret) ((IOReturn)(sys_iokit | sub_iokit_common | (uint32_t)(ret)))
#define iokit_usb_err(ret) ((IOReturn)(sys_iokit | sub_iokit_usb | (uint32_t)(ret)))
#define iokit_common_msg(msg) ((uint32_t)(sys_iokit | sub_iokit_common | (uint32_t)(msg)))

#define kIOReturnSuccess 0
#define kIOReturnError iokit_common_err(0x2bc)
#define kIOReturnNoMemory iokit_common_err(0x2bd)
#define kIOReturnNoResources iokit_common_err(0x2be)
#define kIOReturnBadArgument iokit_common_err(0x2c2)
#define kIOReturnExclusiveAccess iokit_common_err(0x2c5)
#define kIOReturnUnsupported iokit_common_err(0x2c7)
#define kIOReturnNotAttached iokit_common_err(0x2d9)
#define kIOReturnNotOpen iokit_common_err(0x2cd)
#define kIOReturnNotReady iokit_common_err(0x2d8)
#define kIOReturnAborted iokit_common_err(0x2eb)
#define kIOReturnTimeout iokit_common_err(0x2d6)
#define kIOReturnIOError iokit_common_err(0x2ca)
#define kIOReturnOverrun iokit_common_err(0x2ef)
#define kIOReturnUnderrun iokit_common_err(0x2f0)
#define kIOReturnNotPermitted iokit_common_err(0x2e2)
#define kIOReturnNoDevice iokit_common_err(0x2c0)
#define kIOReturnNoSpace iokit_common_err(0x2bf)
#define kIOReturnInternalError iokit_common_err(0x2c9)
#define kIOReturnBusy iokit_common_err(0x2d5)
#define kIOReturnOffline iokit_common_err(0x2d7)
#define kIOReturnNoBandwidth iokit_common_err(0x2ce)

#endif
