/*
 * IOUSBCompositeDriver.cpp - Generic composite USB device driver.
 * Matches IOUSBDevice nubs with bDeviceClass == 0 (interface-defined class)
 * and selects configuration 0 so IOUSBDevice::SetConfiguration() publishes
 * all IOUSBInterface nubs for class drivers (HID, Mass Storage, etc.).
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#include <IOKit/usb/IOUSBCompositeDriver.h>
#include <IOKit/IOLib.h>

#define super IOService

OSDefineMetaClassAndStructors(IOUSBCompositeDriver, IOService)

OSMetaClassDefineReservedUsed(IOUSBCompositeDriver, 0)
OSMetaClassDefineReservedUnused(IOUSBCompositeDriver, 1)
OSMetaClassDefineReservedUnused(IOUSBCompositeDriver, 2)
OSMetaClassDefineReservedUnused(IOUSBCompositeDriver, 3)
OSMetaClassDefineReservedUnused(IOUSBCompositeDriver, 4)
OSMetaClassDefineReservedUnused(IOUSBCompositeDriver, 5)
OSMetaClassDefineReservedUnused(IOUSBCompositeDriver, 6)
OSMetaClassDefineReservedUnused(IOUSBCompositeDriver, 7)
OSMetaClassDefineReservedUnused(IOUSBCompositeDriver, 8)
OSMetaClassDefineReservedUnused(IOUSBCompositeDriver, 9)
OSMetaClassDefineReservedUnused(IOUSBCompositeDriver, 10)
OSMetaClassDefineReservedUnused(IOUSBCompositeDriver, 11)
OSMetaClassDefineReservedUnused(IOUSBCompositeDriver, 12)
OSMetaClassDefineReservedUnused(IOUSBCompositeDriver, 13)
OSMetaClassDefineReservedUnused(IOUSBCompositeDriver, 14)
OSMetaClassDefineReservedUnused(IOUSBCompositeDriver, 15)
OSMetaClassDefineReservedUnused(IOUSBCompositeDriver, 16)
OSMetaClassDefineReservedUnused(IOUSBCompositeDriver, 17)
OSMetaClassDefineReservedUnused(IOUSBCompositeDriver, 18)
OSMetaClassDefineReservedUnused(IOUSBCompositeDriver, 19)

bool IOUSBCompositeDriver::init(OSDictionary *propTable)
{
    if (!super::init(propTable))
        return false;

    fDevice = NULL;
    fNotifier = NULL;
    fExpectingClose = false;
    fConfigValue = 0;
    fConfigbmAttributes = 0;
    fIOUSBCompositeExpansionData = (IOUSBCompositeDriverExpansionData *)
        IOMalloc(sizeof(IOUSBCompositeDriverExpansionData));
    if (!fIOUSBCompositeExpansionData)
        return false;
    bzero(fIOUSBCompositeExpansionData, sizeof(IOUSBCompositeDriverExpansionData));
    return true;
}

void IOUSBCompositeDriver::free()
{
    if (fNotifier) {
        fNotifier->remove();
        fNotifier = NULL;
    }
    if (fIOUSBCompositeExpansionData) {
        IOFree(fIOUSBCompositeExpansionData, sizeof(IOUSBCompositeDriverExpansionData));
        fIOUSBCompositeExpansionData = NULL;
    }
    super::free();
}

IOReturn IOUSBCompositeDriver::CompositeDriverInterestHandler(
    void *target, void *refCon, UInt32 messageType,
    IOService *provider, void *messageArgument, vm_size_t argSize)
{
    return kIOReturnSuccess;
}

bool IOUSBCompositeDriver::start(IOService *provider)
{
    if (!super::start(provider))
        return false;

    fDevice = OSDynamicCast(IOUSBDevice, provider);
    if (!fDevice)
        return false;

    if (!fDevice->open(this)) {
        IOLog("IOUSBCompositeDriver: failed to open IOUSBDevice vid=%04x pid=%04x\n",
              fDevice->GetVendorID(), fDevice->GetProductID());
        return false;
    }

    ConfigureDevicePowerManagement(provider);

    if (!ConfigureDevice()) {
        fDevice->close(this);
        fDevice = NULL;
        return false;
    }

    registerService();
    return true;
}

bool IOUSBCompositeDriver::ConfigureDevice()
{
    if (!fDevice)
        return false;

    const IOUSBConfigurationDescriptor *cd = fDevice->GetFullConfigurationDescriptor(0);
    if (!cd) {
        IOLog("IOUSBCompositeDriver: no configuration descriptor 0 for vid=%04x pid=%04x\n",
              fDevice->GetVendorID(), fDevice->GetProductID());
        return false;
    }

    fConfigValue = cd->bConfigurationValue;
    fConfigbmAttributes = cd->bmAttributes;

    IOReturn ret = SetConfiguration(fConfigValue, true);
    if (ret != kIOReturnSuccess) {
        IOLog("IOUSBCompositeDriver: SetConfiguration(%u) failed (0x%x) for vid=%04x pid=%04x\n",
              fConfigValue, (unsigned)ret, fDevice->GetVendorID(), fDevice->GetProductID());
        return false;
    }

    IOLog("IOUSBCompositeDriver: configured vid=%04x pid=%04x cfg=%u\n",
          fDevice->GetVendorID(), fDevice->GetProductID(), fConfigValue);
    return true;
}

IOReturn IOUSBCompositeDriver::ReConfigureDevice()
{
    if (!fDevice || !fConfigValue)
        return kIOReturnNoDevice;
    return SetConfiguration(fConfigValue, true);
}

IOReturn IOUSBCompositeDriver::SetConfiguration(UInt8 configValue, bool startInterfaceMatching)
{
    if (!fDevice)
        return kIOReturnNoDevice;
    return fDevice->SetConfiguration(this, configValue, startInterfaceMatching);
}

IOReturn IOUSBCompositeDriver::ConfigureDevicePowerManagement(IOService *provider)
{
    return kIOReturnSuccess;
}

IOReturn IOUSBCompositeDriver::message(UInt32 type, IOService *provider, void *argument)
{
    if (type == kIOMessageServiceIsTerminated && fDevice && fDevice->isOpen(this)) {
        fExpectingClose = true;
        fDevice->close(this);
    }
    return super::message(type, provider, argument);
}

bool IOUSBCompositeDriver::willTerminate(IOService *provider, IOOptionBits options)
{
    if (fDevice && fDevice->isOpen(this)) {
        fExpectingClose = true;
        fDevice->close(this);
    }
    return super::willTerminate(provider, options);
}

bool IOUSBCompositeDriver::didTerminate(IOService *provider, IOOptionBits options, bool *defer)
{
    fDevice = NULL;
    return super::didTerminate(provider, options, defer);
}
