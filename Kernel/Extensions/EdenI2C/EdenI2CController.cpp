/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
#include <IOKit/IODeviceTreeSupport.h>
#include <IOKit/IOLib.h>

#include "EdenI2CController.h"
#include "eden_i2c_os.h"

OSDefineMetaClassAndAbstractStructors(EdenI2CController, IOService);
OSDefineMetaClassAndStructors(EdenI2CDevice, IOService);

bool
EdenI2CController::start(IOService *provider)
{
    if (!IOService::start(provider)) {
        return false;
    }
    fBusLock = IOLockAlloc();
    fWorkLoop = IOWorkLoop::workLoop();
    fTag.ic_cookie = this;
    fTag.ic_acquire_bus = &EdenI2CController::acquireBus;
    fTag.ic_release_bus = &EdenI2CController::releaseBus;
    fTag.ic_exec = &EdenI2CController::exec;
    return fBusLock != NULL && fWorkLoop != NULL;
}

void
EdenI2CController::free(void)
{
    OSSafeReleaseNULL(fWorkLoop);
    if (fBusLock != NULL) {
        IOLockFree(fBusLock);
        fBusLock = NULL;
    }
    IOService::free();
}

IOWorkLoop *
EdenI2CController::getWorkLoop(void) const
{
    return fWorkLoop;
}

int
EdenI2CController::acquireBus(void *cookie, int)
{
    ((EdenI2CController *)cookie)->lockBus();
    return 0;
}

void
EdenI2CController::releaseBus(void *cookie, int)
{
    ((EdenI2CController *)cookie)->unlockBus();
}

int
EdenI2CController::exec(void *cookie, i2c_op_t op, i2c_addr_t addr, const void *cmd, size_t cmdlen,
                        void *buf, size_t len, int)
{
    if (!eden_i2c_args_ok(addr, cmd, cmdlen, buf, len)) {
        return (int)kIOReturnBadArgument;
    }
    return (int)((EdenI2CController *)cookie)->execute(op, (UInt8)addr, (const UInt8 *)cmd, cmdlen,
                                                       (UInt8 *)buf, len);
}

UInt32
EdenI2CController::publishDevices(OSArray *devices)
{
    UInt32 count = 0;

    for (unsigned i = 0; devices != NULL && i < devices->getCount(); i++) {
        OSDictionary *properties = OSDynamicCast(OSDictionary, devices->getObject(i));
        OSData *reg = properties != NULL ? OSDynamicCast(OSData, properties->getObject("reg")) : NULL;

        if (reg == NULL || reg->getLength() < sizeof(UInt32)) {
            continue;
        }
        UInt32 address = *(const UInt32 *)reg->getBytesNoCopy();
        if (address > 0x7f) {
            IOLog("EdenI2C: reg 0x%x is not a 7-bit address, skipped\n", address);
            continue;
        }
        EdenI2CDevice *device = EdenI2CDevice::withProperties(properties, (UInt8)address);
        if (device == NULL) {
            continue;
        }
        if (device->attach(this)) {
            device->registerService();
            count++;
        }
        device->release();
    }
    return count;
}

EdenI2CDevice *
EdenI2CDevice::withProperties(OSDictionary *properties, UInt8 address)
{
    EdenI2CDevice *device = OSTypeAlloc(EdenI2CDevice);
    OSDictionary *copy = OSDictionary::withDictionary(properties);
    char location[4];

    if (device == NULL || copy == NULL || !device->init(copy)) {
        OSSafeReleaseNULL(device);
        OSSafeReleaseNULL(copy);
        return NULL;
    }
    copy->release();
    device->fAddress = address;
    device->setName("hid");
    snprintf(location, sizeof(location), "%x", address);
    device->setLocation(location);
    return device;
}

bool
EdenI2CDevice::compareName(OSString *name, OSString **matched) const
{
    return IODTCompareNubName(this, name, matched) || IOService::compareName(name, matched);
}

i2c_tag_t
EdenI2CDevice::tag(void) const
{
    EdenI2CController *bus = OSDynamicCast(EdenI2CController, getProvider());
    return bus != NULL ? bus->tag() : NULL;
}
