/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * EdenIntelIwx.cpp -- IOKit and IO80211Controller glue for the OpenBSD
 * if_iwx(4) port (Intel Wi-Fi 6 AX201/AX200/AX210 family).
 */

#include <IOKit/IOLib.h>
#include <IOKit/IOWorkLoop.h>
#include <IOKit/80211/IO80211Controller.h>
#include <IOKit/80211/IO80211Interface.h>
#include <IOKit/network/IOOutputQueue.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <sys/kpi_mbuf.h>
#include <sys/time.h>
#include <sys/errno.h>
#include <string.h>

extern "C" {
#include "compat/eden_iwx_compat.h"
bus_dma_tag_t eden_iwx_iokit_register(IOPCIDevice *pci, IOWorkLoop *loop);
void eden_iwx_iokit_unregister(IOPCIDevice *pci);
bool eden_iwx_wait_for_root(unsigned int seconds);
}

class EdenIntelIwx : public IO80211Controller {
    OSDeclareDefaultStructors(EdenIntelIwx)

public:
    virtual bool init(OSDictionary *properties = NULL) APPLE_KEXT_OVERRIDE;
    virtual bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual void stop(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual void free() APPLE_KEXT_OVERRIDE;

    virtual IOReturn getHardwareAddress(IOEthernetAddress *addrP) APPLE_KEXT_OVERRIDE;
    virtual IOReturn enable(IONetworkInterface *netif) APPLE_KEXT_OVERRIDE;
    virtual IOReturn disable(IONetworkInterface *netif) APPLE_KEXT_OVERRIDE;
    virtual UInt32 outputPacket(mbuf_t m, void *param) APPLE_KEXT_OVERRIDE;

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
    virtual void onRefreshStateLocked() APPLE_KEXT_OVERRIDE;

private:
    static void inputThunk(void *owner, void *mbuf, size_t len);
    static void linkThunk(void *owner, int up);
    void handleInput(mbuf_t m, UInt32 len);
    void handleLink(bool up);

    IOPCIDevice    *fPCI;
    IOWorkLoop     *fLoop;
    struct device  *fDev;
    bool            fAttached;
    bool            fCallbacks;
    volatile bool   fLinkUp;
    uint32_t        fLastBaseState;
};

#define super IO80211Controller
OSDefineMetaClassAndStructors(EdenIntelIwx, IO80211Controller)

bool EdenIntelIwx::init(OSDictionary *properties)
{
    if (!super::init(properties))
        return false;
    fPCI = NULL;
    fLoop = NULL;
    fDev = NULL;
    fAttached = false;
    fCallbacks = false;
    fLinkUp = false;
    fLastBaseState = IEEE80211_S_INIT;

    strlcpy(_driverName, "EdenIntelIwx", sizeof(_driverName));
    strlcpy(_countryCode, "US", sizeof(_countryCode));
    _ic.ic_caps = IO80211_CAP_2GHZ | IO80211_CAP_5GHZ |
                  IO80211_CAP_WPA2_PSK | IO80211_CAP_CCMP |
                  IO80211_CAP_KERNEL_SUPPLICANT;
    return true;
}

void EdenIntelIwx::inputThunk(void *owner, void *mbuf, size_t len)
{
    EdenIntelIwx *self = (EdenIntelIwx *)owner;

    if (self != NULL)
        self->handleInput((mbuf_t)mbuf, (UInt32)len);
    else if (mbuf != NULL)
        mbuf_freem((mbuf_t)mbuf);
}

void EdenIntelIwx::linkThunk(void *owner, int up)
{
    EdenIntelIwx *self = (EdenIntelIwx *)owner;

    if (self != NULL)
        self->handleLink(up != 0);
}

void EdenIntelIwx::handleInput(mbuf_t m, UInt32 len)
{
    if (m == NULL)
        return;
    _rxFrames++;
    if (_wifiIface != NULL) {
        (void)_wifiIface->inputPacket(m, len, 0, 0);
    } else {
        mbuf_freem(m);
    }
}

void EdenIntelIwx::handleLink(bool up)
{
    fLinkUp = up;
    /* Called under the net80211 lock; never take _wifiLock here. */
    if (_wifiIface != NULL)
        publishLinkState(up);
}

bool EdenIntelIwx::start(IOService *provider)
{
    struct pci_attach_args pa;
    bus_dma_tag_t dmat = NULL;
    IOEthernetAddress mac;

    fPCI = OSDynamicCast(IOPCIDevice, provider);
    if (fPCI == NULL) {
        IOLog("EdenIntelIwx: provider is not an IOPCIDevice\n");
        return false;
    }
    if (!fPCI->open(this)) {
        IOLog("EdenIntelIwx: cannot open the PCI device\n");
        return false;
    }

    fLoop = IOWorkLoop::workLoop();
    if (fLoop == NULL) {
        IOLog("EdenIntelIwx: cannot create interrupt work loop\n");
        goto fail;
    }

    eden_iwx_init_runtime();
    dmat = eden_iwx_iokit_register(fPCI, fLoop);
    if (dmat == NULL) {
        IOLog("EdenIntelIwx: cannot register IOKit DMA/interrupt state\n");
        goto fail;
    }

    memset(&pa, 0, sizeof(pa));
    pa.pa_pc = fPCI;
    pa.pa_tag = fPCI;
    pa.pa_dmat = dmat;
    pa.pa_id = fPCI->configRead32(kIOPCIConfigVendorID);
    IOLog("EdenIntelIwx: PCI %04x:%04x\n",
          (unsigned)(pa.pa_id & 0xffff), (unsigned)(pa.pa_id >> 16));

    fDev = eden_iwx_alloc("iwx0");
    if (fDev == NULL || !eden_iwx_match(&pa) ||
        eden_iwx_attach(fDev, &pa) != 0) {
        IOLog("EdenIntelIwx: if_iwx PCI attach failed\n");
        goto fail;
    }
    fAttached = true;

    eden_iwx_set_callbacks(fDev, this, inputThunk, linkThunk);
    fCallbacks = true;

    if (!eden_iwx_wait_for_root(90) || eden_iwx_attach_hook(fDev) != 0) {
        IOLog("EdenIntelIwx: firmware did not come up (see %s)\n",
              EDEN_IWX_FIRMWARE_DIR);
        goto fail;
    }

    /* Hardware must be probed before super::start(), which calls
     * getHardwareAddress() while publishing the network interface. */
    if (!super::start(provider)) {
        IOLog("EdenIntelIwx: IO80211Controller start failed\n");
        goto fail;
    }
    registerService();

    memset(&mac, 0, sizeof(mac));
    (void)getHardwareAddress(&mac);
    IOLog("EdenIntelIwx: ready mac=%02x:%02x:%02x:%02x:%02x:%02x\n",
          mac.bytes[0], mac.bytes[1], mac.bytes[2],
          mac.bytes[3], mac.bytes[4], mac.bytes[5]);
    return true;

fail:
    if (fCallbacks && fDev != NULL)
        eden_iwx_clear_callbacks(fDev);
    fCallbacks = false;
    if (fAttached && fDev != NULL) {
        eden_iwx_detach(fDev);
        fAttached = false;
    }
    if (fPCI != NULL) {
        eden_iwx_iokit_unregister(fPCI);
        fPCI->close(this);
        fPCI = NULL;
    }
    if (fDev != NULL) {
        eden_iwx_free(fDev);
        fDev = NULL;
    }
    OSSafeReleaseNULL(fLoop);
    return false;
}

void EdenIntelIwx::stop(IOService *provider)
{
    if (fDev != NULL) {
        if (fCallbacks) {
            eden_iwx_clear_callbacks(fDev);
            fCallbacks = false;
        }
        if (fAttached) {
            eden_iwx_detach(fDev);
            fAttached = false;
        }
    }
    if (fPCI != NULL) {
        eden_iwx_iokit_unregister(fPCI);
        fPCI->close(this);
        fPCI = NULL;
    }
    super::stop(provider);
    if (fDev != NULL) {
        eden_iwx_free(fDev);
        fDev = NULL;
    }
    OSSafeReleaseNULL(fLoop);
}

void EdenIntelIwx::free()
{
    super::free();
}

IOReturn EdenIntelIwx::getHardwareAddress(IOEthernetAddress *addrP)
{
    uint8_t mac[6];
    bool any = false;

    if (addrP == NULL)
        return kIOReturnBadArgument;
    memset(mac, 0, sizeof(mac));
    if (fDev != NULL)
        (void)eden_iwx_get_mac(fDev, mac);
    for (int i = 0; i < 6; i++)
        any |= mac[i] != 0;
    if (!any)
        return kIOReturnNotReady;
    memcpy(addrP->bytes, mac, sizeof(mac));
    return kIOReturnSuccess;
}

IOReturn EdenIntelIwx::enable(IONetworkInterface *netif)
{
    return super::enable(netif);
}

IOReturn EdenIntelIwx::disable(IONetworkInterface *netif)
{
    return super::disable(netif);
}

UInt32 EdenIntelIwx::outputPacket(mbuf_t m, void *param)
{
    (void)param;
    if (m == NULL)
        return kIOReturnOutputDropped;
    if (fDev == NULL) {
        freePacket(m);
        return kIOReturnOutputDropped;
    }
    /* eden_iwx_output always consumes m (success or error). */
    if (eden_iwx_output(fDev, m) == 0) {
        _txFrames++;
        return kIOReturnOutputSuccess;
    }
    return kIOReturnOutputDropped;
}

IOReturn EdenIntelIwx::onSetRadioPower(bool on)
{
    if (fDev == NULL)
        return kIOReturnNotReady;
    if (on) {
        if (eden_iwx_bringup(fDev) != 0)
            return kIOReturnError;
    } else {
        (void)eden_iwx_powerdown(fDev);
        fLinkUp = false;
    }
    return kIOReturnSuccess;
}

IOReturn EdenIntelIwx::onStartScan(const struct io80211_scan_req *req)
{
    if (fDev == NULL)
        return kIOReturnNotReady;
    if (eden_iwx_scan_and_wait(fDev, 12000) != 0)
        return kIOReturnError;

    clearScanCacheLocked();
    struct eden_iwx_bss_info *raw = (struct eden_iwx_bss_info *)IOMalloc(
        sizeof(*raw) * IEEE80211_SCAN_MAX_BSS);
    if (raw == NULL)
        return kIOReturnNoMemory;
    int n = eden_iwx_scan_dump(fDev, raw, IEEE80211_SCAN_MAX_BSS);
    for (int i = 0; i < n; i++) {
        if (req != NULL && req->ssid_len > 0 &&
            (raw[i].ssid_len != req->ssid_len ||
             memcmp(raw[i].ssid, req->ssid, req->ssid_len) != 0))
            continue;
        struct io80211_bss_info bss;
        memset(&bss, 0, sizeof(bss));
        memcpy(bss.bssid, raw[i].bssid, sizeof(bss.bssid));
        bss.beacon_interval = raw[i].beacon_interval;
        bss.ssid_len = raw[i].ssid_len;
        memcpy(bss.ssid, raw[i].ssid, raw[i].ssid_len);
        bss.channel = raw[i].channel;
        bss.band = raw[i].band;
        bss.chan_width = raw[i].chan_width;
        bss.rssi = raw[i].rssi;
        bss.noise = raw[i].noise;
        bss.capinfo = raw[i].capinfo;
        bss.security = raw[i].security;
        bss.tx_rate_mbps = raw[i].tx_rate_mbps;
        bss.rsn_ie_len = raw[i].rsn_ie_len;
        memcpy(bss.rsn_ie, raw[i].rsn_ie, raw[i].rsn_ie_len);
        bss.last_seen_ms = raw[i].last_seen_ms;
        addScanResultLocked(&bss);
    }
    IOFree(raw, sizeof(*raw) * IEEE80211_SCAN_MAX_BSS);
    return kIOReturnSuccess;
}

IOReturn EdenIntelIwx::onRequestAssoc(const struct io80211_assoc_req *req,
                                      const struct io80211_bss_info *matchedBss)
{
    uint8_t pmk[32];
    uint32_t security;
    int pmk_set = 0, err;

    if (fDev == NULL || req == NULL)
        return kIOReturnBadArgument;
    security = matchedBss != NULL ? matchedBss->security : req->security;
    memset(pmk, 0, sizeof(pmk));
    if (security == IO80211_SEC_WPA2_PERSONAL && req->pmk_set) {
        memcpy(pmk, req->pmk, sizeof(pmk));
        pmk_set = 1;
    }
    fLinkUp = false;
    err = eden_iwx_assoc(fDev, req->ssid, req->ssid_len,
                         req->bssid, req->has_bssid != 0,
                         security, pmk, pmk_set);
    for (size_t i = 0; i < sizeof(pmk); i++)
        ((volatile uint8_t *)pmk)[i] = 0;
    if (err == EOPNOTSUPP)
        return kIOReturnUnsupported;
    if (err == EINVAL)
        return kIOReturnBadArgument;
    return err == 0 ? kIOReturnSuccess : kIOReturnError;
}

IOReturn EdenIntelIwx::onRequestDisassoc()
{
    fLinkUp = false;
    if (fDev != NULL)
        (void)eden_iwx_disassoc(fDev);
    return kIOReturnSuccess;
}

IOReturn EdenIntelIwx::onTransmitEapol(const struct io80211_eapol_frame *frame)
{
    (void)frame;
    /* WPA2 4-way handshake runs in net80211 on hardware. */
    return kIOReturnUnsupported;
}

IOReturn EdenIntelIwx::onInstallKey(const struct io80211_key_req *req)
{
    (void)req;
    return kIOReturnUnsupported;
}

IOReturn EdenIntelIwx::onDeleteKey(uint32_t keyId, bool pairwise)
{
    (void)keyId;
    (void)pairwise;
    return kIOReturnSuccess;
}

IOReturn EdenIntelIwx::onDataLoopbackTest(struct io80211_data_loopback *req)
{
    (void)req;
    return kIOReturnUnsupported;
}

void EdenIntelIwx::onRefreshStateLocked()
{
    struct eden_iwx_state_info st;

    if (fDev == NULL || eden_iwx_get_state(fDev, &st) != 0)
        return;

    if (st.state <= (uint32_t)IEEE80211_S_RUN)
        _ic.ic_state = (enum ieee80211_state)st.state;
    _ic.ic_port_authorized = st.port_authorized;

    if (st.ssid_len > 0) {
        memset(&_ic.ic_bss, 0, sizeof(_ic.ic_bss));
        memcpy(_ic.ic_bss.ni_bssid, st.bssid, IEEE80211_ADDR_LEN);
        memcpy(_ic.ic_bss.ni_macaddr, st.bssid, IEEE80211_ADDR_LEN);
        _ic.ic_bss.ni_esslen = st.ssid_len > IEEE80211_NWID_LEN ?
            IEEE80211_NWID_LEN : st.ssid_len;
        memcpy(_ic.ic_bss.ni_essid, st.ssid, _ic.ic_bss.ni_esslen);
        _ic.ic_bss.ni_chan = st.channel;
        _ic.ic_bss.ni_band = st.band;
        _ic.ic_bss.ni_width = st.chan_width;
        _ic.ic_bss.ni_rssi = st.rssi;
        _ic.ic_bss.ni_noise = st.noise;
        _ic.ic_bss.ni_security = st.security;
        _ic.ic_bss.ni_txrate = st.tx_rate_mbps;
        _ic.ic_bss.ni_rsn_ie_len = st.rsn_ie_len > IEEE80211_RSN_IE_MAX ?
            IEEE80211_RSN_IE_MAX : st.rsn_ie_len;
        memcpy(_ic.ic_bss.ni_rsn_ie, st.rsn_ie, _ic.ic_bss.ni_rsn_ie_len);
    }
    if (st.tx_frames > _txFrames)
        _txFrames = st.tx_frames;
    if (st.rx_frames > _rxFrames)
        _rxFrames = st.rx_frames;

    bool up = (st.state == (uint32_t)IEEE80211_S_RUN &&
               st.port_authorized != 0);
    if (up != fLinkUp) {
        fLinkUp = up;
        publishLinkState(up);
    }
}
