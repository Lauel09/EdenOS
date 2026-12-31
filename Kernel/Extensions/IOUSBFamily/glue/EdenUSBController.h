/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * IOKit driver of one xHCI PCI function, run by the FreeBSD xhci_pci driver.
 */
#ifndef EDEN_USB_CONTROLLER_H
#define EDEN_USB_CONTROLLER_H

#include <IOKit/IOService.h>
#include <IOKit/IOInterruptEventSource.h>
#include <IOKit/IOWorkLoop.h>
#include <IOKit/pci/IOPCIDevice.h>

#include "eden_usb_stack.h"

class EdenUSBController : public IOService
{
    OSDeclareDefaultStructors(EdenUSBController);

public:
    virtual bool start(IOService *provider) override;
    virtual void stop(IOService *provider) override;

private:
    static uint32_t configRead(void *ctx, int reg, int width);
    static void configWrite(void *ctx, int reg, uint32_t val, int width);
    static int barMap(void *ctx, int reg, volatile uint8_t **base, size_t *size);
    static int irqSet(void *ctx, void (*handler)(void *), void *arg);
    static void interruptOccurred(OSObject *owner, IOInterruptEventSource *source, int count);

    void releaseResources(void);

    enum { kMaxBars = 2 };

    IOPCIDevice *fProvider;
    struct eden_usb_hw fHardware;
    IOMemoryMap *fMaps[kMaxBars];
    IOWorkLoop *fWorkLoop;
    IOInterruptEventSource *fInterruptSource;
    void (*fHandler)(void *);
    void *fHandlerArg;
    void *fController;
};

#endif /* EDEN_USB_CONTROLLER_H */
