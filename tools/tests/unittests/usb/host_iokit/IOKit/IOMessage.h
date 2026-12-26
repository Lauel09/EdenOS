// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
#ifndef _HOST_IOKIT_IOMESSAGE_H
#define _HOST_IOKIT_IOMESSAGE_H
#include <IOKit/IOReturn.h>
#define kIOMessageServiceIsTerminated iokit_common_msg(0x010)
#define kIOMessageServiceIsSuspended iokit_common_msg(0x020)
#define kIOMessageServiceIsResumed iokit_common_msg(0x030)
#define kIOMessageServiceIsRequestingClose iokit_common_msg(0x100)
#define kIOMessageServiceWasClosed iokit_common_msg(0x110)
#define kIOMessageServicePropertyChange iokit_common_msg(0x130)
#endif
