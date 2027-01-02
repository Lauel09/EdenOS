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
#include <IOKit/IOTimerEventSource.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <IOKit/usb/IOUSBControllerV2.h>

#include "eden_usb_stack.h"

class EdenUSBController : public IOService
{
    OSDeclareDefaultStructors(EdenUSBController);

public:
    virtual bool start(IOService *provider) override;
    virtual void stop(IOService *provider) override;
    virtual void free() override;

    IOUSBController *usbBus(void) const { return fBus; }

private:
    static uint32_t configRead(void *ctx, int reg, int width);
    static void configWrite(void *ctx, int reg, uint32_t val, int width);
    static int barMap(void *ctx, int reg, volatile uint8_t **base, size_t *size);
    static int physMap(void *ctx, uint64_t pa, size_t size, volatile uint8_t **base);
    static int bridgeWindow(void *ctx, uint64_t *base, uint64_t *size);
    static void pollTimer(OSObject *owner, IOTimerEventSource *source);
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
    IOTimerEventSource *fPollSource;
    uint32_t fSeenDoorbells;
    uint64_t fBusyUntil;
    void *fController;
    IOUSBControllerV2 *fBus;
};

#endif /* EDEN_USB_CONTROLLER_H */
