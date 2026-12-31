// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
#ifndef _HOST_IOKIT_IOINTERRUPTEVENTSOURCE_H
#define _HOST_IOKIT_IOINTERRUPTEVENTSOURCE_H

#include <IOKit/IOWorkLoop.h>
#include <IOKit/IOService.h>

class IOInterruptEventSource : public IOEventSource {
  OSDeclareDefaultStructors(IOInterruptEventSource) public
      : typedef void (*Action)(OSObject *owner, IOInterruptEventSource *sender, int count);

  private:
    Action fAction;
    IOService *fProvider;
    int fIntIndex;

  public:
    static IOInterruptEventSource *interruptEventSource(OSObject *owner, Action action,
                                                        IOService *provider = NULL,
                                                        int intIndex = 0);

    int intIndex() const {
        return fIntIndex;
    }

    void fireInterrupt(int count = 1) {
        if (enabled && fAction) {
            fAction(owner, this, count);
        }
    }

    virtual void free() override;
};

#endif
