// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
#ifndef _HOST_IOKIT_IOCOMMANDPOOL_H
#define _HOST_IOKIT_IOCOMMANDPOOL_H
#include <IOKit/IOCommand.h>
#include <IOKit/IOService.h>
#include <IOKit/IOWorkLoop.h>
class IOCommandPool : public OSObject {
  OSDeclareDefaultStructors(IOCommandPool) public
      : static IOCommandPool *withWorkLoop(IOWorkLoop *inWorkLoop) {
        (void)inWorkLoop;
        return new IOCommandPool();
    }
};
#endif
