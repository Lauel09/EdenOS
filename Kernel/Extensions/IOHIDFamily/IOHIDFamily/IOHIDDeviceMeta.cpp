/*
 * IOHIDDevice class metadata only.
 *
 * OSDynamicCast(IOHIDDevice, ...) (IOHIPointing.cpp, IOHIKeyboard.cpp)
 * needs IOHIDDevice::metaClass, normally emitted by the macro at
 * IOHIDDevice.cpp:233. That file is not part of this kext build (its
 * DriverKit tail and IOHIDElement dependencies do not compile here), and
 * the macro also emits IOHIDDevice's vtable, whose virtuals are undefined.
 * IOHIDDevice is abstract and never instantiated by this kext set, so only
 * the OSMetaClass identity is provided here, with the same real values the
 * macro would use.
 */

#include <IOHIDDevice.h>

IOHIDDevice::MetaClass IOHIDDevice::gMetaClass;
const OSMetaClass * const IOHIDDevice::metaClass = &IOHIDDevice::gMetaClass;
const OSMetaClass * const IOHIDDevice::superClass = &IOService::gMetaClass;

IOHIDDevice::MetaClass::MetaClass()
    : OSMetaClass("IOHIDDevice", IOHIDDevice::superClass, sizeof(IOHIDDevice))
{
}

OSObject * IOHIDDevice::MetaClass::alloc() const
{
    return NULL;
}
