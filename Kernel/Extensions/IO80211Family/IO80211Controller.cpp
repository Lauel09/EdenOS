/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * IO80211Controller.cpp -- Base 802.11 controller with BSD net80211 state machine,
 * scan/BSS cache, EAPOL TX/RX queues, key management, and SIOC*DRVSPEC ioctl dispatch.
 */

#include <IOKit/IOLib.h>
#include <IOKit/network/IOOutputQueue.h>
#include <IOKit/80211/IO80211Controller.h>
#include <IOKit/80211/IO80211Interface.h>
#include <sys/errno.h>
#include <sys/mbuf.h>
#include <sys/sockio.h>
#include <sys/systm.h>
#include <net/if.h>
#include <string.h>

#define super IOEthernetController
OSDefineMetaClassAndAbstractStructors(IO80211Controller, IOEthernetController)

static int default_ic_newstate(struct ieee80211com *ic, enum ieee80211_state nstate, int arg)
{
    (void)arg;
    if (ic)
        ic->ic_state = nstate;
    return 0;
}

bool IO80211Controller::init(OSDictionary *properties)
{
    if (!super::init(properties))
        return false;

    _wifiLock = IOLockAlloc();
    if (!_wifiLock)
        return false;

    _wifiIface = NULL;
    memset(&_ic, 0, sizeof(_ic));
    _ic.ic_softc = this;
    _ic.ic_state = IEEE80211_S_INIT;
    _ic.ic_power_on = 1;
    _ic.ic_port_authorized = 0;
    _ic.ic_newstate = default_ic_newstate;

    memset(_scanCache, 0, sizeof(_scanCache));
    _scanCount = 0;

    memset(_eapolRxQ, 0, sizeof(_eapolRxQ));
    _eapolRxHead = 0;
    _eapolRxTail = 0;
    _eapolRxCount = 0;

    _txFrames = 0;
    _rxFrames = 0;
    _txEapol = 0;
    _rxEapol = 0;
    _ccmpEncOk = 0;
    _ccmpDecOk = 0;

    strlcpy(_driverName, "IO80211Controller", sizeof(_driverName));
    strlcpy(_countryCode, "US", sizeof(_countryCode));
    return true;
}

void IO80211Controller::free()
{
    if (_wifiLock) {
        IOLockFree(_wifiLock);
        _wifiLock = NULL;
    }
    super::free();
}

bool IO80211Controller::start(IOService *provider)
{
    if (!super::start(provider))
        return false;

    IOEthernetAddress mac;
    memset(&mac, 0, sizeof(mac));
    if (getHardwareAddress(&mac) == kIOReturnSuccess) {
        memcpy(_ic.ic_myaddr, mac.bytes, IEEE80211_ADDR_LEN);
    }

    OSDictionary *mediumDict = OSDictionary::withCapacity(2);
    if (mediumDict) {
        IONetworkMedium *mAuto = IONetworkMedium::medium(kIOMediumEthernetAuto, 866000000ULL);
        if (mAuto) {
            IONetworkMedium::addMedium(mediumDict, mAuto);
            publishMediumDictionary(mediumDict);
            setSelectedMedium(mAuto);
            mAuto->release();
        }
        mediumDict->release();
    }

    IONetworkInterface *netif = NULL;
    if (!attachInterface(&netif, true)) {
        IOLog("IO80211Controller: attachInterface failed\n");
        return false;
    }
    _wifiIface = OSDynamicCast(IO80211Interface, netif);

    setProperty("IO80211DriverName", _driverName);
    setProperty("IO80211CountryCode", _countryCode);
    setProperty("IO80211Net80211ABI", (UInt64)1, 32);

    IOLog("IO80211Controller: started driver=%s mac=%02x:%02x:%02x:%02x:%02x:%02x\n",
          _driverName,
          _ic.ic_myaddr[0], _ic.ic_myaddr[1], _ic.ic_myaddr[2],
          _ic.ic_myaddr[3], _ic.ic_myaddr[4], _ic.ic_myaddr[5]);
    return true;
}

void IO80211Controller::stop(IOService *provider)
{
    if (_wifiIface) {
        detachInterface(_wifiIface, true);
        _wifiIface->release();
        _wifiIface = NULL;
    }
    super::stop(provider);
}

IONetworkInterface *IO80211Controller::createInterface()
{
    IO80211Interface *iface = new IO80211Interface;
    if (!iface)
        return NULL;
    if (!iface->init(this)) {
        iface->release();
        return NULL;
    }
    return iface;
}

IOReturn IO80211Controller::enable(IONetworkInterface *netif)
{
    (void)netif;
    IOLockLock(_wifiLock);
    onRefreshStateLocked();
    bool linked = (_ic.ic_power_on != 0 &&
                   _ic.ic_state == IEEE80211_S_RUN &&
                   _ic.ic_port_authorized != 0);
    IOLockUnlock(_wifiLock);
    publishLinkState(linked);
    return kIOReturnSuccess;
}

IOReturn IO80211Controller::disable(IONetworkInterface *netif)
{
    (void)netif;
    publishLinkState(false);
    return kIOReturnSuccess;
}

UInt32 IO80211Controller::outputPacket(mbuf_t m, void *param)
{
    (void)param;
    if (!m)
        return kIOReturnOutputDropped;

    IOLockLock(_wifiLock);
    bool ready = (_ic.ic_power_on != 0 &&
                  _ic.ic_state == IEEE80211_S_RUN &&
                  _ic.ic_port_authorized != 0);
    if (ready) {
        _txFrames++;
        if (_ic.ic_bss.ni_pairwise_key.k_valid &&
            _ic.ic_bss.ni_pairwise_key.k_cipher == IEEE80211_CIPHER_CCMP) {
            _ic.ic_bss.ni_pairwise_key.k_tsc++;
            _ccmpEncOk++;
        }
    }
    IOLockUnlock(_wifiLock);

    freePacket(m);
    return ready ? kIOReturnOutputSuccess : kIOReturnOutputDropped;
}

IOReturn IO80211Controller::getPacketFilters(const OSSymbol *group, UInt32 *filters) const
{
    if (group == gIONetworkFilterGroup) {
        *filters = kIOPacketFilterUnicast | kIOPacketFilterBroadcast |
                   kIOPacketFilterMulticast | kIOPacketFilterPromiscuous;
        return kIOReturnSuccess;
    }
    return super::getPacketFilters(group, filters);
}

IOReturn IO80211Controller::setPromiscuousMode(bool active)
{
    (void)active;
    return kIOReturnSuccess;
}

IOReturn IO80211Controller::setMulticastMode(bool active)
{
    (void)active;
    return kIOReturnSuccess;
}

IOReturn IO80211Controller::setMulticastList(IOEthernetAddress *addrs, UInt32 count)
{
    (void)addrs;
    (void)count;
    return kIOReturnSuccess;
}

/* --- Protected net80211 helpers --- */

void IO80211Controller::clearScanCacheLocked()
{
    memset(_scanCache, 0, sizeof(_scanCache));
    _scanCount = 0;
}

bool IO80211Controller::addScanResultLocked(const struct io80211_bss_info *bss)
{
    if (!bss)
        return false;
    for (uint32_t i = 0; i < _scanCount; i++) {
        if (memcmp(_scanCache[i].bssid, bss->bssid, IEEE80211_ADDR_LEN) == 0) {
            _scanCache[i] = *bss;
            return true;
        }
    }
    if (_scanCount >= IEEE80211_SCAN_MAX_BSS)
        return false;
    _scanCache[_scanCount++] = *bss;
    return true;
}

bool IO80211Controller::enqueueRxEapolLocked(const uint8_t *peerMac,
                                             const uint8_t *frame,
                                             uint16_t len)
{
    if (!peerMac || !frame || len == 0 || len > IEEE80211_EAPOL_MAX_LEN)
        return false;
    if (_eapolRxCount >= IEEE80211_EAPOL_Q_DEPTH) {
        /* Drop oldest to avoid deadlock */
        _eapolRxHead = (_eapolRxHead + 1) % IEEE80211_EAPOL_Q_DEPTH;
        _eapolRxCount--;
    }
    struct io80211_eapol_frame *slot = &_eapolRxQ[_eapolRxTail];
    memcpy(slot->peer_mac, peerMac, IEEE80211_ADDR_LEN);
    slot->length = len;
    memcpy(slot->data, frame, len);
    _eapolRxTail = (_eapolRxTail + 1) % IEEE80211_EAPOL_Q_DEPTH;
    _eapolRxCount++;
    _rxEapol++;
    return true;
}

void IO80211Controller::resetAssociationLocked()
{
    memset(&_ic.ic_bss, 0, sizeof(_ic.ic_bss));
    memset(_ic.ic_nw_keys, 0, sizeof(_ic.ic_nw_keys));
    _ic.ic_port_authorized = 0;
    _eapolRxHead = 0;
    _eapolRxTail = 0;
    _eapolRxCount = 0;
    transitionStateLocked(IEEE80211_S_INIT);
}

void IO80211Controller::transitionStateLocked(enum ieee80211_state newState)
{
    if (_ic.ic_newstate)
        _ic.ic_newstate(&_ic, newState, 0);
    else
        _ic.ic_state = newState;
}

void IO80211Controller::publishLinkState(bool up)
{
    UInt32 status = kIONetworkLinkValid | (up ? kIONetworkLinkActive : 0);
    setLinkStatus(status, up ? getSelectedMedium() : NULL, up ? 866000000ULL : 0);
}

/* --- Default virtual hooks (subclasses override for hardware or virtual radio) --- */

IOReturn IO80211Controller::onSetRadioPower(bool on)
{
    (void)on;
    return kIOReturnSuccess;
}

IOReturn IO80211Controller::onStartScan(const struct io80211_scan_req *req)
{
    (void)req;
    return kIOReturnSuccess;
}

IOReturn IO80211Controller::onRequestAssoc(const struct io80211_assoc_req *req,
                                           const struct io80211_bss_info *matchedBss)
{
    (void)req;
    (void)matchedBss;
    return kIOReturnSuccess;
}

IOReturn IO80211Controller::onRequestDisassoc()
{
    return kIOReturnSuccess;
}

IOReturn IO80211Controller::onTransmitEapol(const struct io80211_eapol_frame *frame)
{
    (void)frame;
    return kIOReturnSuccess;
}

IOReturn IO80211Controller::onInstallKey(const struct io80211_key_req *req)
{
    (void)req;
    return kIOReturnSuccess;
}

IOReturn IO80211Controller::onDeleteKey(uint32_t keyId, bool pairwise)
{
    (void)keyId;
    (void)pairwise;
    return kIOReturnSuccess;
}

IOReturn IO80211Controller::onDataLoopbackTest(struct io80211_data_loopback *req)
{
    (void)req;
    return kIOReturnUnsupported;
}

void IO80211Controller::onRefreshStateLocked()
{
    /* Virtual radio keeps its state in the base _ic directly. */
}

/* --- SIOCGDRVSPEC / SIOCSDRVSPEC ioctl handler --- */

SInt32 IO80211Controller::handle80211Ioctl(unsigned long cmd, void *ifdrvData, bool isSet)
{
    (void)cmd;
    if (!ifdrvData)
        return EINVAL;

    struct ifdrv64 *ifd = (struct ifdrv64 *)ifdrvData;
    uint64_t op = ifd->ifd_cmd;
    uint64_t ulen = ifd->ifd_len;
    user_addr_t uaddr = (user_addr_t)ifd->ifd_data;

    switch (op) {
    case IO80211_IOC_GET_CAPS: {
        if (ulen < sizeof(struct io80211_caps))
            return EINVAL;
        struct io80211_caps caps;
        memset(&caps, 0, sizeof(caps));
        IOLockLock(_wifiLock);
        strlcpy(caps.driver_name, _driverName, sizeof(caps.driver_name));
        strlcpy(caps.country_code, _countryCode, sizeof(caps.country_code));
        memcpy(caps.mac_addr, _ic.ic_myaddr, IEEE80211_ADDR_LEN);
        caps.caps = _ic.ic_caps;
        caps.max_scan_bss = IEEE80211_SCAN_MAX_BSS;
        IOLockUnlock(_wifiLock);
        return copyout(&caps, uaddr, sizeof(caps));
    }

    case IO80211_IOC_GET_POWER: {
        if (ulen < sizeof(struct io80211_power_req))
            return EINVAL;
        struct io80211_power_req p;
        IOLockLock(_wifiLock);
        p.power_on = _ic.ic_power_on;
        IOLockUnlock(_wifiLock);
        return copyout(&p, uaddr, sizeof(p));
    }

    case IO80211_IOC_SET_POWER: {
        if (!isSet || ulen < sizeof(struct io80211_power_req))
            return EINVAL;
        struct io80211_power_req p;
        int err = copyin(uaddr, &p, sizeof(p));
        if (err)
            return err;
        bool on = (p.power_on != 0);
        IOLockLock(_wifiLock);
        _ic.ic_power_on = on ? 1 : 0;
        if (!on) {
            onRequestDisassoc();
            resetAssociationLocked();
            clearScanCacheLocked();
        }
        IOReturn r = onSetRadioPower(on);
        IOLockUnlock(_wifiLock);
        if (!on)
            publishLinkState(false);
        return (r == kIOReturnSuccess) ? 0 : EIO;
    }

    case IO80211_IOC_SCAN_REQ: {
        if (!isSet || ulen < sizeof(struct io80211_scan_req))
            return EINVAL;
        struct io80211_scan_req req;
        int err = copyin(uaddr, &req, sizeof(req));
        if (err)
            return err;
        if (req.ssid_len > IEEE80211_NWID_LEN)
            return EINVAL;
        IOLockLock(_wifiLock);
        if (!_ic.ic_power_on) {
            IOLockUnlock(_wifiLock);
            return ENETDOWN;
        }
        enum ieee80211_state prevState = _ic.ic_state;
        if (prevState == IEEE80211_S_INIT)
            transitionStateLocked(IEEE80211_S_SCAN);
        IOReturn r = onStartScan(&req);
        if (prevState == IEEE80211_S_INIT)
            transitionStateLocked(IEEE80211_S_INIT);
        IOLockUnlock(_wifiLock);
        return (r == kIOReturnSuccess) ? 0 : EIO;
    }

    case IO80211_IOC_SCAN_RESULTS: {
        if (ulen < sizeof(struct io80211_scan_results))
            return EINVAL;
        struct io80211_scan_results *res =
            (struct io80211_scan_results *)IOMalloc(sizeof(struct io80211_scan_results));
        if (!res)
            return ENOMEM;
        memset(res, 0, sizeof(*res));
        IOLockLock(_wifiLock);
        res->count = _scanCount;
        if (_scanCount > 0) {
            memcpy(res->bss, _scanCache, _scanCount * sizeof(struct io80211_bss_info));
        }
        IOLockUnlock(_wifiLock);
        int err = copyout(res, uaddr, sizeof(*res));
        IOFree(res, sizeof(*res));
        return err;
    }

    case IO80211_IOC_ASSOC: {
        if (!isSet || ulen < sizeof(struct io80211_assoc_req))
            return EINVAL;
        struct io80211_assoc_req req;
        int err = copyin(uaddr, &req, sizeof(req));
        if (err)
            return err;
        if (req.ssid_len == 0 || req.ssid_len > IEEE80211_NWID_LEN ||
            req.rsn_ie_len > IEEE80211_RSN_IE_MAX)
            return EINVAL;

        IOLockLock(_wifiLock);
        if (!_ic.ic_power_on) {
            IOLockUnlock(_wifiLock);
            return ENETDOWN;
        }

        /* Find matching BSS in scan cache */
        const struct io80211_bss_info *matched = NULL;
        for (uint32_t i = 0; i < _scanCount; i++) {
            bool ssidMatch = (_scanCache[i].ssid_len == req.ssid_len &&
                              memcmp(_scanCache[i].ssid, req.ssid, req.ssid_len) == 0);
            bool bssidMatch = (!req.has_bssid ||
                               memcmp(_scanCache[i].bssid, req.bssid, IEEE80211_ADDR_LEN) == 0);
            if (ssidMatch && bssidMatch) {
                matched = &_scanCache[i];
                break;
            }
        }
        if (!matched) {
            IOLockUnlock(_wifiLock);
            return ENOENT;
        }

        resetAssociationLocked();
        transitionStateLocked(IEEE80211_S_AUTH);

        /* Populate ic_bss node from matched BSS */
        memcpy(_ic.ic_bss.ni_bssid, matched->bssid, IEEE80211_ADDR_LEN);
        memcpy(_ic.ic_bss.ni_macaddr, matched->bssid, IEEE80211_ADDR_LEN);
        memcpy(_ic.ic_bss.ni_essid, matched->ssid, matched->ssid_len);
        _ic.ic_bss.ni_esslen = matched->ssid_len;
        _ic.ic_bss.ni_chan = matched->channel;
        _ic.ic_bss.ni_band = matched->band;
        _ic.ic_bss.ni_width = matched->chan_width;
        _ic.ic_bss.ni_rssi = matched->rssi;
        _ic.ic_bss.ni_noise = matched->noise;
        _ic.ic_bss.ni_capinfo = matched->capinfo;
        _ic.ic_bss.ni_security = matched->security;
        _ic.ic_bss.ni_txrate = matched->tx_rate_mbps;
        _ic.ic_bss.ni_rsn_ie_len = matched->rsn_ie_len;
        memcpy(_ic.ic_bss.ni_rsn_ie, matched->rsn_ie, matched->rsn_ie_len);
        _ic.ic_bss.ni_associd = 1;

        IOReturn r = onRequestAssoc(&req, matched);
        if (r != kIOReturnSuccess) {
            resetAssociationLocked();
            IOLockUnlock(_wifiLock);
            publishLinkState(false);
            return EIO;
        }

        bool linkUp = false;
        bool kernelSupp = (_ic.ic_caps & IO80211_CAP_KERNEL_SUPPLICANT) != 0;
        if (!kernelSupp && matched->security == IO80211_SEC_NONE) {
            transitionStateLocked(IEEE80211_S_RUN);
            _ic.ic_port_authorized = 1;
            linkUp = true;
        } else {
            transitionStateLocked(IEEE80211_S_ASSOC);
            _ic.ic_port_authorized = 0;
        }
        IOLockUnlock(_wifiLock);
        publishLinkState(linkUp);
        return 0;
    }

    case IO80211_IOC_DISASSOC: {
        if (!isSet)
            return EINVAL;
        IOLockLock(_wifiLock);
        onRequestDisassoc();
        resetAssociationLocked();
        IOLockUnlock(_wifiLock);
        publishLinkState(false);
        return 0;
    }

    case IO80211_IOC_GET_STATE: {
        if (ulen < sizeof(struct io80211_state_info))
            return EINVAL;
        struct io80211_state_info st;
        memset(&st, 0, sizeof(st));
        IOLockLock(_wifiLock);
        onRefreshStateLocked();
        st.state = (uint32_t)_ic.ic_state;
        st.power_on = _ic.ic_power_on;
        st.associated = (_ic.ic_state == IEEE80211_S_ASSOC ||
                         _ic.ic_state == IEEE80211_S_RUN) ? 1 : 0;
        st.port_authorized = _ic.ic_port_authorized;
        memcpy(st.mac_addr, _ic.ic_myaddr, IEEE80211_ADDR_LEN);
        if (st.associated) {
            memcpy(st.bssid, _ic.ic_bss.ni_bssid, IEEE80211_ADDR_LEN);
            memcpy(st.ssid, _ic.ic_bss.ni_essid, _ic.ic_bss.ni_esslen);
            st.ssid_len = _ic.ic_bss.ni_esslen;
            st.channel = _ic.ic_bss.ni_chan;
            st.band = _ic.ic_bss.ni_band;
            st.chan_width = _ic.ic_bss.ni_width;
            st.rssi = _ic.ic_bss.ni_rssi;
            st.noise = _ic.ic_bss.ni_noise;
            st.security = _ic.ic_bss.ni_security;
            st.tx_rate_mbps = _ic.ic_bss.ni_txrate;
            st.rsn_ie_len = _ic.ic_bss.ni_rsn_ie_len;
            memcpy(st.rsn_ie, _ic.ic_bss.ni_rsn_ie, _ic.ic_bss.ni_rsn_ie_len);
        }
        st.tx_frames = _txFrames;
        st.rx_frames = _rxFrames;
        st.tx_eapol = _txEapol;
        st.rx_eapol = _rxEapol;
        st.ccmp_enc_ok = _ccmpEncOk;
        st.ccmp_dec_ok = _ccmpDecOk;
        IOLockUnlock(_wifiLock);
        return copyout(&st, uaddr, sizeof(st));
    }

    case IO80211_IOC_TX_EAPOL: {
        if (!isSet || ulen < sizeof(struct io80211_eapol_frame))
            return EINVAL;
        struct io80211_eapol_frame frame;
        int err = copyin(uaddr, &frame, sizeof(frame));
        if (err)
            return err;
        if (frame.length == 0 || frame.length > IEEE80211_EAPOL_MAX_LEN)
            return EINVAL;
        IOLockLock(_wifiLock);
        if (!_ic.ic_power_on || _ic.ic_state < IEEE80211_S_ASSOC) {
            IOLockUnlock(_wifiLock);
            return ENOTCONN;
        }
        _txEapol++;
        IOReturn r = onTransmitEapol(&frame);
        IOLockUnlock(_wifiLock);
        return (r == kIOReturnSuccess) ? 0 : EACCES;
    }

    case IO80211_IOC_RX_EAPOL: {
        if (ulen < sizeof(struct io80211_eapol_frame))
            return EINVAL;
        struct io80211_eapol_frame frame;
        memset(&frame, 0, sizeof(frame));
        IOLockLock(_wifiLock);
        if (_eapolRxCount == 0) {
            IOLockUnlock(_wifiLock);
            return EAGAIN;
        }
        frame = _eapolRxQ[_eapolRxHead];
        _eapolRxHead = (_eapolRxHead + 1) % IEEE80211_EAPOL_Q_DEPTH;
        _eapolRxCount--;
        IOLockUnlock(_wifiLock);
        return copyout(&frame, uaddr, sizeof(frame));
    }

    case IO80211_IOC_SET_KEY: {
        if (!isSet || ulen < sizeof(struct io80211_key_req))
            return EINVAL;
        struct io80211_key_req req;
        int err = copyin(uaddr, &req, sizeof(req));
        if (err)
            return err;
        if (req.key_len == 0 || req.key_len > IEEE80211_KEYBUF_SIZE || req.key_id >= 4)
            return EINVAL;

        IOLockLock(_wifiLock);
        if (!_ic.ic_power_on || _ic.ic_state < IEEE80211_S_ASSOC) {
            IOLockUnlock(_wifiLock);
            return ENOTCONN;
        }
        struct ieee80211_key *dst = (req.flags & IEEE80211_KEY_PAIRWISE)
            ? &_ic.ic_bss.ni_pairwise_key
            : &_ic.ic_nw_keys[req.key_id];
        memset(dst, 0, sizeof(*dst));
        dst->k_cipher = req.cipher;
        dst->k_flags = req.flags;
        dst->k_id = (uint8_t)req.key_id;
        dst->k_len = (uint8_t)req.key_len;
        dst->k_valid = 1;
        dst->k_rsc = req.rsc;
        memcpy(dst->k_key, req.key, req.key_len);

        if (_ic.ic_set_key)
            _ic.ic_set_key(&_ic, &_ic.ic_bss, dst);
        IOReturn r = onInstallKey(&req);
        bool linkUp = false;
        if (r == kIOReturnSuccess && req.authorize_port) {
            _ic.ic_port_authorized = 1;
            transitionStateLocked(IEEE80211_S_RUN);
            linkUp = true;
        }
        IOLockUnlock(_wifiLock);
        if (linkUp)
            publishLinkState(true);
        return (r == kIOReturnSuccess) ? 0 : EIO;
    }

    case IO80211_IOC_DEL_KEY: {
        if (!isSet || ulen < sizeof(struct io80211_key_req))
            return EINVAL;
        struct io80211_key_req req;
        int err = copyin(uaddr, &req, sizeof(req));
        if (err)
            return err;
        if (req.key_id >= 4)
            return EINVAL;
        IOLockLock(_wifiLock);
        bool pairwise = (req.flags & IEEE80211_KEY_PAIRWISE) != 0;
        struct ieee80211_key *dst = pairwise
            ? &_ic.ic_bss.ni_pairwise_key
            : &_ic.ic_nw_keys[req.key_id];
        if (_ic.ic_delete_key)
            _ic.ic_delete_key(&_ic, &_ic.ic_bss, dst);
        memset(dst, 0, sizeof(*dst));
        onDeleteKey(req.key_id, pairwise);
        if (pairwise) {
            _ic.ic_port_authorized = 0;
        }
        IOLockUnlock(_wifiLock);
        if (pairwise)
            publishLinkState(false);
        return 0;
    }

    case IO80211_IOC_DATA_LOOPBACK_TEST: {
        if (ulen < sizeof(struct io80211_data_loopback))
            return EINVAL;
        struct io80211_data_loopback req;
        int err = copyin(uaddr, &req, sizeof(req));
        if (err)
            return err;
        if (req.length == 0 || req.length > IEEE80211_DATA_LOOPBACK_MAX)
            return EINVAL;
        IOLockLock(_wifiLock);
        if (!_ic.ic_power_on || _ic.ic_state != IEEE80211_S_RUN || !_ic.ic_port_authorized) {
            IOLockUnlock(_wifiLock);
            return ENOTCONN;
        }
        IOReturn r = onDataLoopbackTest(&req);
        IOLockUnlock(_wifiLock);
        if (r != kIOReturnSuccess)
            return EIO;
        return copyout(&req, uaddr, sizeof(req));
    }

    default:
        return EOPNOTSUPP;
    }
}
