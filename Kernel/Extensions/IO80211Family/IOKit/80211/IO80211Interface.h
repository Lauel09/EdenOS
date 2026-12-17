/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * IO80211Interface.h -- IO80211Family BSD/IOKit Wi-Fi network interface.
 */

#ifndef _IOKIT_80211_IO80211INTERFACE_H
#define _IOKIT_80211_IO80211INTERFACE_H

#include <IOKit/network/IOEthernetInterface.h>

class IO80211Controller;

class IO80211Interface : public IOEthernetInterface {
    OSDeclareDefaultStructors(IO80211Interface)

public:
    virtual bool init(IONetworkController *controller) APPLE_KEXT_OVERRIDE;
    virtual void free() APPLE_KEXT_OVERRIDE;
    virtual IOReturn attachToDataLinkLayer(IOOptionBits options,
                                           void *parameter) APPLE_KEXT_OVERRIDE;
    virtual SInt32 performCommand(IONetworkController *controller,
                                  unsigned long cmd,
                                  void *arg0,
                                  void *arg1) APPLE_KEXT_OVERRIDE;
};

#endif /* _IOKIT_80211_IO80211INTERFACE_H */
