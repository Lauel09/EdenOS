// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
#ifndef _HOST_IOKIT_IOCOMMANDGATE_H
#define _HOST_IOKIT_IOCOMMANDGATE_H
#include <IOKit/IOWorkLoop.h>
class IOCommandGate : public IOEventSource {
  OSDeclareDefaultStructors(IOCommandGate) public
      : typedef IOReturn (*Action)(OSObject *owner, void *arg0, void *arg1, void *arg2, void *arg3);
    static IOCommandGate *commandGate(OSObject *inOwner, Action action = NULL) {
        IOCommandGate *g = new IOCommandGate();
        g->owner = inOwner;
        g->fAction = action;
        return g;
    }
    IOReturn runAction(Action action, void *arg0 = NULL, void *arg1 = NULL, void *arg2 = NULL,
                       void *arg3 = NULL) {
        if (workLoop)
            workLoop->closeGate();
        IOReturn r = action ? action(owner, arg0, arg1, arg2, arg3) : kIOReturnBadArgument;
        if (workLoop)
            workLoop->openGate();
        return r;
    }

  private:
    Action fAction;
};
#endif
