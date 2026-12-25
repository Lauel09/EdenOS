/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * IO80211Controller.h -- Base class for EdenOS 802.11 Wi-Fi drivers.
 *
 * Provides the BSD/ISC net80211 state machine, BSS scan cache, EAPOL TX/RX queues,
 * pairwise/group key management, and SIOCGDRVSPEC/SIOCSDRVSPEC ioctl dispatch so
 * hardware drivers (OpenBSD iwm/iwx/Realtek/Broadcom ports) and IO80211VirtualRadio
 * share one clean native macOS IO80211Family ABI.
 */

#ifndef _IOKIT_80211_IO80211CONTROLLER_H
#define _IOKIT_80211_IO80211CONTROLLER_H

#include <IOKit/IOLocks.h>
#include <IOKit/network/IOEthernetController.h>
#include <IOKit/network/IONetworkMedium.h>
#include <IOKit/80211/ieee80211_net80211.h>

class IO80211Interface;

class IO80211Controller : public IOEthernetController {
    OSDeclareAbstractStructors(IO80211Controller)

protected:
    IOLock              *_wifiLock;
    IO80211Interface    *_wifiIface;
    struct ieee80211com  _ic;

    /* BSS scan cache */
    struct io80211_bss_info _scanCache[IEEE80211_SCAN_MAX_BSS];
    uint32_t                _scanCount;

    /* EAPOL RX ring (AP -> supplicant airportd) */
    struct io80211_eapol_frame _eapolRxQ[IEEE80211_EAPOL_Q_DEPTH];
    uint32_t                   _eapolRxHead;
    uint32_t                   _eapolRxTail;
    uint32_t                   _eapolRxCount;

    /* Statistics */
    uint64_t _txFrames;
    uint64_t _rxFrames;
    uint64_t _txEapol;
    uint64_t _rxEapol;
    uint64_t _ccmpEncOk;
    uint64_t _ccmpDecOk;

    /* Driver identity */
    char     _driverName[32];
    char     _countryCode[4];

    /* Protected helpers for subclasses (iwm/iwx/virtual radio) */
    void clearScanCacheLocked();
    bool addScanResultLocked(const struct io80211_bss_info *bss);
    bool enqueueRxEapolLocked(const uint8_t *peerMac, const uint8_t *frame, uint16_t len);
    void resetAssociationLocked();
    void transitionStateLocked(enum ieee80211_state newState);
    void publishLinkState(bool up);

    /* Virtual hooks implemented by hardware drivers or IO80211VirtualRadio */
    virtual IOReturn onSetRadioPower(bool on);
    virtual IOReturn onStartScan(const struct io80211_scan_req *req);
    virtual IOReturn onRequestAssoc(const struct io80211_assoc_req *req,
                                    const struct io80211_bss_info *matchedBss);
    virtual IOReturn onRequestDisassoc();
    virtual IOReturn onTransmitEapol(const struct io80211_eapol_frame *frame);
    virtual IOReturn onInstallKey(const struct io80211_key_req *req);
    virtual IOReturn onDeleteKey(uint32_t keyId, bool pairwise);
    virtual IOReturn onDataLoopbackTest(struct io80211_data_loopback *req);
    /* Called with _wifiLock held so hardware drivers can mirror link state. */
    virtual void onRefreshStateLocked();

public:
    virtual bool init(OSDictionary *properties = NULL) APPLE_KEXT_OVERRIDE;
    virtual void free() APPLE_KEXT_OVERRIDE;
    virtual bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual void stop(IOService *provider) APPLE_KEXT_OVERRIDE;

    virtual IONetworkInterface *createInterface() APPLE_KEXT_OVERRIDE;
    virtual IOReturn enable(IONetworkInterface *netif) APPLE_KEXT_OVERRIDE;
    virtual IOReturn disable(IONetworkInterface *netif) APPLE_KEXT_OVERRIDE;
    virtual UInt32 outputPacket(mbuf_t m, void *param) APPLE_KEXT_OVERRIDE;
    virtual IOReturn getPacketFilters(const OSSymbol *group,
                                      UInt32 *filters) const APPLE_KEXT_OVERRIDE;
    virtual IOReturn setPromiscuousMode(bool active) APPLE_KEXT_OVERRIDE;
    virtual IOReturn setMulticastMode(bool active) APPLE_KEXT_OVERRIDE;
    virtual IOReturn setMulticastList(IOEthernetAddress *addrs,
                                      UInt32 count) APPLE_KEXT_OVERRIDE;

    /* net80211 accessors for BSD-ported drivers */
    struct ieee80211com *getIEEE80211Com() { return &_ic; }

    /* Socket ioctl dispatcher called by IO80211Interface::performCommand */
    SInt32 handle80211Ioctl(unsigned long cmd, void *ifdrvData, bool isSet);
};

#endif /* _IOKIT_80211_IO80211CONTROLLER_H */
