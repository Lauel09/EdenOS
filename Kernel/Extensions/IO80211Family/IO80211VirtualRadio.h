/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * IO80211VirtualRadio.h -- In-kernel simulated 802.11 radio and WPA2-PSK/WPA3 placeholder AP peer.
 *
 * Attaches to IOResources so the full IO80211Family -> airportd -> CoreWLAN stack
 * (scan -> 802.11 auth/assoc -> real 4-way EAPOL handshake -> AES-CCMP data frame)
 * is cold-boot testable in QEMU without physical RF hardware.
 */

#ifndef _IOKIT_80211_IO80211VIRTUALRADIO_H
#define _IOKIT_80211_IO80211VIRTUALRADIO_H

#include <IOKit/80211/IO80211Controller.h>

class IO80211VirtualRadio : public IO80211Controller {
    OSDeclareDefaultStructors(IO80211VirtualRadio)

private:
    /* Simulated AP peer state for active association */
    uint8_t  _apBssid[IEEE80211_ADDR_LEN];
    char     _apSsid[IEEE80211_NWID_LEN + 1];
    char     _apPassphrase[64];
    uint32_t _apSecurity;
    uint8_t  _apRsnIe[IEEE80211_RSN_IE_MAX];
    uint32_t _apRsnIeLen;

    /* 4-way EAPOL handshake authenticator state */
    uint8_t  _anonce[32];
    uint8_t  _snonce[32];
    uint8_t  _pmk[32];
    uint8_t  _ptk[48]; /* KCK[16] || KEK[16] || TK[16] */
    uint8_t  _gtk[16];
    uint64_t _replayCounter;
    uint32_t _hsStage; /* 0=idle, 1=sent_m1, 2=sent_m3, 3=complete */
    bool     _apKeyInstalled;
    uint64_t _apPn;

    void populateSimulatedBssLocked(const struct io80211_scan_req *req);
    void sendEapolM1Locked();
    bool handleEapolM2Locked(const uint8_t *frame, uint16_t len);
    bool handleEapolM4Locked(const uint8_t *frame, uint16_t len);

protected:
    virtual IOReturn onSetRadioPower(bool on) APPLE_KEXT_OVERRIDE;
    virtual IOReturn onStartScan(const struct io80211_scan_req *req) APPLE_KEXT_OVERRIDE;
    virtual IOReturn onRequestAssoc(const struct io80211_assoc_req *req,
                                    const struct io80211_bss_info *matchedBss) APPLE_KEXT_OVERRIDE;
    virtual IOReturn onRequestDisassoc() APPLE_KEXT_OVERRIDE;
    virtual IOReturn onTransmitEapol(const struct io80211_eapol_frame *frame) APPLE_KEXT_OVERRIDE;
    virtual IOReturn onInstallKey(const struct io80211_key_req *req) APPLE_KEXT_OVERRIDE;
    virtual IOReturn onDeleteKey(uint32_t keyId, bool pairwise) APPLE_KEXT_OVERRIDE;
    virtual IOReturn onDataLoopbackTest(struct io80211_data_loopback *req) APPLE_KEXT_OVERRIDE;

public:
    virtual bool init(OSDictionary *properties = NULL) APPLE_KEXT_OVERRIDE;
    virtual bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual IOReturn getHardwareAddress(IOEthernetAddress *addrP) APPLE_KEXT_OVERRIDE;
};

#endif /* _IOKIT_80211_IO80211VIRTUALRADIO_H */
