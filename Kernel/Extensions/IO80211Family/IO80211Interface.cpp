/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * IO80211Interface.cpp -- IO80211Family BSD/IOKit Wi-Fi network interface.
 */

#include <IOKit/IOLib.h>
#include <IOKit/80211/IO80211Interface.h>
#include <IOKit/80211/IO80211Controller.h>
#include <sys/errno.h>
#include <sys/sockio.h>
#include <net/if.h>

#ifndef IFNET_SUBFAMILY_WIFI
#define IFNET_SUBFAMILY_WIFI 1
#endif

#define super IOEthernetInterface
OSDefineMetaClassAndStructors(IO80211Interface, IOEthernetInterface)

bool IO80211Interface::init(IONetworkController *controller)
{
    if (!super::init(controller))
        return false;

    setInterfaceSubType(IFNET_SUBFAMILY_WIFI);
    setProperty("IO80211Interface", kOSBooleanTrue);
    setProperty("IOInterfaceSubType", (UInt64)IFNET_SUBFAMILY_WIFI, 32);
    return true;
}

void IO80211Interface::free()
{
    super::free();
}

IOReturn IO80211Interface::attachToDataLinkLayer(IOOptionBits options, void *parameter)
{
    setInterfaceSubType(IFNET_SUBFAMILY_WIFI);
    IOReturn ret = super::attachToDataLinkLayer(options, parameter);
    if (ret == kIOReturnSuccess) {
        IOLog("IO80211Interface: attached Wi-Fi interface to BSD data link layer (subfamily=WIFI)\n");
    }
    return ret;
}

SInt32 IO80211Interface::performCommand(IONetworkController *controller,
                                        unsigned long cmd,
                                        void *arg0,
                                        void *arg1)
{
    IO80211Controller *wifi = OSDynamicCast(IO80211Controller, controller);
    if (wifi != NULL) {
        switch (cmd) {
        case SIOCGDRVSPEC64:
            return wifi->handle80211Ioctl(cmd, arg1, false);
        case SIOCSDRVSPEC64:
            return wifi->handle80211Ioctl(cmd, arg1, true);
        default:
            break;
        }
    }
    return super::performCommand(controller, cmd, arg0, arg1);
}
