/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * eden_iwx_glue.c -- C bridge between IOKit and the OpenBSD if_iwx softc.
 */

#include "pd80211_compat.h"
#include "eden_iwx_compat.h"

#include <net80211/ieee80211_var.h>
#include <net80211/ieee80211_radiotap.h>
#include <net80211/ieee80211_priv.h>

#include "if_iwxreg.h"
#include "if_iwxvar.h"

extern const struct cfattach iwx_ca;
int iwx_stop(struct ifnet *);
int iwx_ioctl(struct ifnet *, u_long, caddr_t);
extern void IOSleep(unsigned int);

/* Deferred attach hook: firmware lives on the root file system. */
struct eden_iwx_hook {
    struct device *dev;
    void (*fn)(struct device *);
};
static struct eden_iwx_hook eden_iwx_hooks[4];

void
eden_iwx_mountroot(struct device *dev, void (*fn)(struct device *))
{
    for (int i = 0; i < (int)nitems(eden_iwx_hooks); i++) {
        if (eden_iwx_hooks[i].dev == NULL || eden_iwx_hooks[i].dev == dev) {
            eden_iwx_hooks[i].dev = dev;
            eden_iwx_hooks[i].fn = fn;
            return;
        }
    }
    printf("%s: no room for the attach hook\n", dev->dv_xname);
}

static void (*eden_iwx_take_hook(struct device *dev))(struct device *)
{
    for (int i = 0; i < (int)nitems(eden_iwx_hooks); i++) {
        if (eden_iwx_hooks[i].dev == dev) {
            void (*fn)(struct device *) = eden_iwx_hooks[i].fn;
            eden_iwx_hooks[i].dev = NULL;
            eden_iwx_hooks[i].fn = NULL;
            return fn;
        }
    }
    return NULL;
}

struct device *
eden_iwx_alloc(const char *name)
{
    struct device *dev = malloc(iwx_ca.ca_devsize, M_DEVBUF, M_WAITOK | M_ZERO);

    if (dev == NULL)
        return NULL;
    strlcpy(dev->dv_xname, name, sizeof(dev->dv_xname));
    return dev;
}

void
eden_iwx_free(struct device *dev)
{
    if (dev == NULL)
        return;
    pd80211_purge(dev, iwx_ca.ca_devsize);
    free(dev, M_DEVBUF, iwx_ca.ca_devsize);
}

int
eden_iwx_match(struct pci_attach_args *pa)
{
    return iwx_ca.ca_match(NULL, NULL, pa);
}

int
eden_iwx_attach(struct device *dev, struct pci_attach_args *pa)
{
    pd80211_lock();
    iwx_ca.ca_attach(NULL, dev, pa);
    pd80211_unlock();

    for (int i = 0; i < (int)nitems(eden_iwx_hooks); i++) {
        if (eden_iwx_hooks[i].dev == dev)
            return 0;
    }
    return ENXIO;
}

int
eden_iwx_attach_hook(struct device *dev)
{
    void (*fn)(struct device *) = eden_iwx_take_hook(dev);
    struct iwx_softc *sc = (struct iwx_softc *)dev;

    if (fn == NULL)
        return ENXIO;
    pd80211_lock();
    fn(dev);
    pd80211_unlock();
    return sc->attached ? 0 : EIO;
}

void
eden_iwx_detach(struct device *dev)
{
    struct iwx_softc *sc = (struct iwx_softc *)dev;
    struct ifnet *ifp;

    if (sc == NULL)
        return;
    ifp = &sc->sc_ic.ic_if;
    pd80211_lock();
    ifp->if_flags &= ~IFF_UP;
    if (ifp->if_flags & IFF_RUNNING)
        (void)iwx_ioctl(ifp, SIOCSIFFLAGS, NULL);
    ieee80211_ifdetach(ifp);
    if_detach(ifp);
    pd80211_unlock();
}

struct ieee80211com *
eden_iwx_ic(struct device *dev)
{
    return &((struct iwx_softc *)dev)->sc_ic;
}

int
if_setlladdr(struct ifnet *ifp, const uint8_t *lladdr)
{
    memcpy(((struct arpcom *)ifp)->ac_enaddr, lladdr, ETHER_ADDR_LEN);
    return 0;
}

/* --- IO80211Controller bridge ------------------------------------------ */

#define EDEN_IWX_MAX_BRIDGES 4

struct eden_iwx_bridge {
    struct device *dev;
    void *owner;
    eden_iwx_input_cb input;
    eden_iwx_link_cb link;
    volatile unsigned int scan_done;
};

static struct eden_iwx_bridge eden_iwx_bridges[EDEN_IWX_MAX_BRIDGES];

static struct eden_iwx_bridge *
eden_iwx_bridge_for_dev(struct device *dev)
{
    for (int i = 0; i < EDEN_IWX_MAX_BRIDGES; i++) {
        if (eden_iwx_bridges[i].dev == dev)
            return &eden_iwx_bridges[i];
    }
    return NULL;
}

static struct eden_iwx_bridge *
eden_iwx_bridge_for_ifp(struct ifnet *ifp)
{
    struct iwx_softc *sc = ifp ? ifp->if_softc : NULL;

    if (sc == NULL)
        return NULL;
    return eden_iwx_bridge_for_dev(&sc->sc_dev);
}

static void
eden_iwx_input_dispatch(struct ifnet *ifp, struct mbuf *m)
{
    struct eden_iwx_bridge *b = eden_iwx_bridge_for_ifp(ifp);
    size_t len;

    if (b == NULL || b->input == NULL) {
        m_freem(m);
        return;
    }
    len = (M_FLAGS(m) & M_PKTHDR) ? (size_t)M_PKTLEN(m) : (size_t)M_LEN(m);
    b->input(b->owner, m, len);
}

static void
eden_iwx_link_dispatch(struct ifnet *ifp)
{
    struct eden_iwx_bridge *b = eden_iwx_bridge_for_ifp(ifp);

    if (b != NULL && b->link != NULL)
        b->link(b->owner, LINK_STATE_IS_UP(ifp->if_link_state));
}

void
eden_iwx_init_runtime(void)
{
    pd80211_init();
}

void
eden_iwx_set_callbacks(struct device *dev, void *owner,
    eden_iwx_input_cb input, eden_iwx_link_cb link)
{
    struct eden_iwx_bridge *b = eden_iwx_bridge_for_dev(dev);
    struct iwx_softc *sc = (struct iwx_softc *)dev;
    struct ifnet *ifp = &sc->sc_ic.ic_if;

    if (b == NULL) {
        for (int i = 0; i < EDEN_IWX_MAX_BRIDGES; i++) {
            if (eden_iwx_bridges[i].dev == NULL) {
                b = &eden_iwx_bridges[i];
                break;
            }
        }
    }
    if (b == NULL)
        return;
    b->dev = dev;
    b->owner = owner;
    b->input = input;
    b->link = link;
    ifp->if_pdinput = eden_iwx_input_dispatch;
    ifp->if_pdlinkchange = eden_iwx_link_dispatch;
}

void
eden_iwx_clear_callbacks(struct device *dev)
{
    struct eden_iwx_bridge *b = eden_iwx_bridge_for_dev(dev);
    struct iwx_softc *sc = (struct iwx_softc *)dev;
    struct ifnet *ifp = &sc->sc_ic.ic_if;

    ifp->if_pdinput = NULL;
    ifp->if_pdlinkchange = NULL;
    if (b != NULL) {
        b->dev = NULL;
        b->owner = NULL;
        b->input = NULL;
        b->link = NULL;
    }
}

static uint32_t
eden_iwx_security(const struct ieee80211_node *ni)
{
    if (ni == NULL || (ni->ni_capinfo & IEEE80211_CAPINFO_PRIVACY) == 0)
        return 0; /* IO80211_SEC_NONE */
    if (ni->ni_rsnprotos & IEEE80211_PROTO_RSN) {
        if (ni->ni_rsnakms & (IEEE80211_AKM_PSK | IEEE80211_AKM_SHA256_PSK))
            return 4; /* IO80211_SEC_WPA2_PERSONAL */
        if (ni->ni_rsnakms & IEEE80211_AKM_SAE)
            return 11; /* IO80211_SEC_WPA3_PERSONAL */
    }
    if (ni->ni_rsnprotos & IEEE80211_PROTO_WPA)
        return 2; /* IO80211_SEC_WPA_PERSONAL */
    return 2;
}

static uint32_t
eden_iwx_band(const struct ieee80211_channel *c)
{
    if (c == NULL || c == IEEE80211_CHAN_ANYC)
        return 0;
    if (IEEE80211_IS_CHAN_2GHZ(c))
        return 1;
    if (IEEE80211_IS_CHAN_5GHZ(c))
        return 2;
    return 0;
}

static uint32_t
eden_iwx_width(const struct ieee80211_channel *c)
{
    if (c == NULL || c == IEEE80211_CHAN_ANYC)
        return 0;
    if (IEEE80211_CHAN_160MHZ_ALLOWED(c))
        return 4;
    if (IEEE80211_CHAN_80MHZ_ALLOWED(c))
        return 3;
    if (IEEE80211_CHAN_40MHZ_ALLOWED(c))
        return 2;
    return 1;
}

static int32_t
eden_iwx_rssi_dbm(const struct ieee80211com *ic,
    const struct ieee80211_node *ni)
{
    uint8_t rssi;

    if (ic->ic_node_getrssi != NULL)
        rssi = ic->ic_node_getrssi((struct ieee80211com *)ic, ni);
    else
        rssi = ni->ni_rssi;
    if (ic->ic_max_rssi != 0)
        return -95 + ((int32_t)rssi * 65) / (int32_t)ic->ic_max_rssi;
    return rssi < 128 ? -(int32_t)rssi : (int32_t)(int8_t)rssi;
}

static uint32_t
eden_iwx_rate_mbps(const struct ieee80211_node *ni)
{
    uint32_t rate = 0;

    if (ni->ni_max_rxrate != 0)
        rate = ni->ni_max_rxrate;
    else if (ni->ni_rates.rs_nrates != 0 &&
        ni->ni_txrate < ni->ni_rates.rs_nrates) {
        uint8_t rv = ni->ni_rates.rs_rates[ni->ni_txrate] & IEEE80211_RATE_VAL;
        rate = rv / 2;
    }
    return rate;
}

static void
eden_iwx_copy_rsnie(uint8_t *dst, uint32_t *dstlen,
    const struct ieee80211_node *ni)
{
    size_t len;

    *dstlen = 0;
    if (ni == NULL || ni->ni_rsnie == NULL)
        return;
    len = 2 + ni->ni_rsnie[1];
    if (len > 64)
        len = 64;
    memcpy(dst, ni->ni_rsnie, len);
    *dstlen = (uint32_t)len;
}

int
eden_iwx_bringup(struct device *dev)
{
    struct iwx_softc *sc = (struct iwx_softc *)dev;
    struct ifnet *ifp = &sc->sc_ic.ic_if;
    int err;

    pd80211_lock();
    ifp->if_flags |= IFF_UP;
    err = iwx_ioctl(ifp, SIOCSIFFLAGS, NULL);
    pd80211_unlock();
    return err;
}

int
eden_iwx_powerdown(struct device *dev)
{
    struct iwx_softc *sc = (struct iwx_softc *)dev;
    struct ifnet *ifp = &sc->sc_ic.ic_if;
    struct ieee80211com *ic = &sc->sc_ic;
    int err = 0;

    pd80211_lock();
    if (ic->ic_state != IEEE80211_S_INIT)
        ieee80211_new_state(ic, IEEE80211_S_INIT, -1);
    ifp->if_flags &= ~IFF_UP;
    if (ifp->if_flags & IFF_RUNNING)
        err = iwx_ioctl(ifp, SIOCSIFFLAGS, NULL);
    pd80211_unlock();
    return err;
}

void
eden_iwx_note_scan_done(void *arg)
{
    struct eden_iwx_bridge *b = eden_iwx_bridge_for_dev(arg);

    if (b != NULL)
        __atomic_add_fetch(&b->scan_done, 1, __ATOMIC_RELEASE);
}

int
eden_iwx_scan_and_wait(struct device *dev, uint32_t timeout_ms)
{
    struct iwx_softc *sc = (struct iwx_softc *)dev;
    struct ieee80211com *ic = &sc->sc_ic;
    struct ifnet *ifp = &ic->ic_if;
    struct eden_iwx_bridge *b = eden_iwx_bridge_for_dev(dev);
    unsigned int start_done;
    uint32_t waited = 0;
    int err;

    err = eden_iwx_bringup(dev);
    if (err)
        return err;

    start_done = b != NULL ? __atomic_load_n(&b->scan_done, __ATOMIC_ACQUIRE) : 0;

    pd80211_lock();
    if (ic->ic_state == IEEE80211_S_RUN) {
        if (ic->ic_bgscan_start != NULL)
            (void)ic->ic_bgscan_start(ic);
    } else {
        ieee80211_begin_scan(ifp);
    }
    pd80211_unlock();

    /* Wait for iwx_endscan() to report one complete scan pass. */
    while (waited < timeout_ms) {
        if (b == NULL ||
            __atomic_load_n(&b->scan_done, __ATOMIC_ACQUIRE) != start_done)
            break;
        IOSleep(20);
        waited += 20;
    }
    return 0;
}

int
eden_iwx_scan_dump(struct device *dev, struct eden_iwx_bss_info *out, int max)
{
    struct iwx_softc *sc = (struct iwx_softc *)dev;
    struct ieee80211com *ic = &sc->sc_ic;
    struct ieee80211_node *ni;
    int n = 0;
    uint64_t now_ms = getnsecuptime() / 1000000ULL;

    if (out == NULL || max <= 0)
        return 0;
    pd80211_lock();
    RBT_FOREACH(ni, ieee80211_tree, &ic->ic_tree) {
        struct eden_iwx_bss_info *b;

        if (n >= max)
            break;
        if (ni->ni_esslen == 0 || ni->ni_chan == NULL ||
            ni->ni_chan == IEEE80211_CHAN_ANYC)
            continue;
        b = &out[n++];
        memset(b, 0, sizeof(*b));
        memcpy(b->bssid, ni->ni_bssid, sizeof(b->bssid));
        b->beacon_interval = ni->ni_intval;
        b->ssid_len = ni->ni_esslen > sizeof(b->ssid) ?
            sizeof(b->ssid) : ni->ni_esslen;
        memcpy(b->ssid, ni->ni_essid, b->ssid_len);
        b->channel = ieee80211_chan2ieee(ic, ni->ni_chan);
        b->band = eden_iwx_band(ni->ni_chan);
        b->chan_width = eden_iwx_width(ni->ni_chan);
        b->rssi = eden_iwx_rssi_dbm(ic, ni);
        b->noise = -95;
        b->capinfo = ni->ni_capinfo;
        b->security = eden_iwx_security(ni);
        b->tx_rate_mbps = eden_iwx_rate_mbps(ni);
        eden_iwx_copy_rsnie(b->rsn_ie, &b->rsn_ie_len, ni);
        b->last_seen_ms = now_ms;
    }
    pd80211_unlock();
    return n;
}

int
eden_iwx_assoc(struct device *dev, const uint8_t *ssid, uint32_t ssid_len,
    const uint8_t *bssid, int has_bssid, uint32_t security,
    const uint8_t *pmk, int pmk_set)
{
    struct iwx_softc *sc = (struct iwx_softc *)dev;
    struct ieee80211com *ic = &sc->sc_ic;
    struct ifnet *ifp = &ic->ic_if;
    int err;

    if (ssid == NULL || ssid_len == 0 || ssid_len > IEEE80211_NWID_LEN)
        return EINVAL;
    err = eden_iwx_bringup(dev);
    if (err)
        return err;

    pd80211_lock();
    ic = &sc->sc_ic;
    ifp = &ic->ic_if;

    /* Save the join parameters in net80211's station state. */
    memset(ic->ic_des_essid, 0, sizeof(ic->ic_des_essid));
    ic->ic_des_esslen = (int)ssid_len;
    memcpy(ic->ic_des_essid, ssid, ssid_len);
    if (has_bssid && bssid != NULL) {
        memcpy(ic->ic_des_bssid, bssid, IEEE80211_ADDR_LEN);
        ic->ic_flags |= IEEE80211_F_DESBSSID;
    } else {
        ic->ic_flags &= ~IEEE80211_F_DESBSSID;
    }
    ic->ic_des_chan = IEEE80211_CHAN_ANYC;

    /* Clear previous security configuration. */
    ic->ic_flags &= ~(IEEE80211_F_WEPON | IEEE80211_F_RSNON |
        IEEE80211_F_PSK | IEEE80211_F_MFPR);
    explicit_bzero(ic->ic_psk, sizeof(ic->ic_psk));
    ic->ic_rsnprotos = 0;
    ic->ic_rsnakms = 0;
    ic->ic_rsnciphers = 0;
    ic->ic_rsngroupcipher = 0;
    ic->ic_rsngroupmgmtcipher = 0;

    if (security == 4) { /* IO80211_SEC_WPA2_PERSONAL */
        if (!pmk_set || pmk == NULL) {
            pd80211_unlock();
            return EINVAL;
        }
        memcpy(ic->ic_psk, pmk, IEEE80211_PMK_LEN);
        ic->ic_flags |= IEEE80211_F_RSNON | IEEE80211_F_PSK;
        ic->ic_rsnprotos = IEEE80211_PROTO_RSN;
        ic->ic_rsnakms = IEEE80211_AKM_PSK;
        ic->ic_rsnciphers = IEEE80211_CIPHER_CCMP;
        ic->ic_rsngroupcipher = IEEE80211_CIPHER_CCMP;
    } else if (security != 0) { /* only WPA2-PSK and open on hardware */
        pd80211_unlock();
        return EOPNOTSUPP;
    }

    /* Kick the scan loop; end_scan() will join the matching node. */
    ieee80211_begin_scan(ifp);
    pd80211_unlock();
    return 0;
}

int
eden_iwx_disassoc(struct device *dev)
{
    struct iwx_softc *sc = (struct iwx_softc *)dev;
    struct ieee80211com *ic = &sc->sc_ic;
    struct ifnet *ifp = &ic->ic_if;

    pd80211_lock();
    ic = &sc->sc_ic;
    ifp = &ic->ic_if;
    memset(ic->ic_des_essid, 0, sizeof(ic->ic_des_essid));
    ic->ic_des_esslen = 0;
    ic->ic_flags &= ~IEEE80211_F_DESBSSID;
    if (ic->ic_state != IEEE80211_S_INIT)
        ieee80211_new_state(ic, IEEE80211_S_INIT, -1);
    ic->ic_flags &= ~(IEEE80211_F_WEPON | IEEE80211_F_RSNON |
        IEEE80211_F_PSK | IEEE80211_F_MFPR);
    explicit_bzero(ic->ic_psk, sizeof(ic->ic_psk));
    pd80211_unlock();
    return 0;
}

int
eden_iwx_output(struct device *dev, void *mbuf)
{
    struct iwx_softc *sc = (struct iwx_softc *)dev;
    struct ieee80211com *ic = &sc->sc_ic;
    struct ifnet *ifp = &ic->ic_if;
    struct mbuf *m = (struct mbuf *)mbuf;
    int err;

    pd80211_lock();
    ic = &sc->sc_ic;
    ifp = &ic->ic_if;
    if (!(ifp->if_flags & IFF_RUNNING) || ic->ic_state != IEEE80211_S_RUN ||
        ((ic->ic_flags & IEEE80211_F_RSNON) &&
        (ic->ic_bss == NULL || !ic->ic_bss->ni_port_valid))) {
        m_freem(m);
        pd80211_unlock();
        return ENETDOWN;
    }
    err = if_enqueue(ifp, m); /* frees m on failure */
    pd80211_unlock();
    return err;
}

int
eden_iwx_get_state(struct device *dev, struct eden_iwx_state_info *st)
{
    struct iwx_softc *sc = (struct iwx_softc *)dev;
    struct ieee80211com *ic = &sc->sc_ic;
    struct ieee80211_node *ni;
    struct ifnet *ifp = &ic->ic_if;

    if (st == NULL)
        return EINVAL;
    memset(st, 0, sizeof(*st));
    pd80211_lock();
    ic = &sc->sc_ic;
    ifp = &ic->ic_if;
    ni = ic->ic_bss;
    st->state = (uint32_t)ic->ic_state;
    st->associated = (ic->ic_state == IEEE80211_S_ASSOC ||
        ic->ic_state == IEEE80211_S_RUN) ? 1 : 0;
    st->port_authorized = (ic->ic_state == IEEE80211_S_RUN &&
        (ni != NULL) &&
        (!(ic->ic_flags & IEEE80211_F_RSNON) || ni->ni_port_valid)) ? 1 : 0;
    st->power_on = (ifp->if_flags & IFF_UP) ? 1 : 0;
    if (ni != NULL) {
        memcpy(st->bssid, ni->ni_bssid, sizeof(st->bssid));
        st->ssid_len = ni->ni_esslen > sizeof(st->ssid) ?
            sizeof(st->ssid) : ni->ni_esslen;
        memcpy(st->ssid, ni->ni_essid, st->ssid_len);
        if (ni->ni_chan != NULL && ni->ni_chan != IEEE80211_CHAN_ANYC) {
            st->channel = ieee80211_chan2ieee(ic, ni->ni_chan);
            st->band = eden_iwx_band(ni->ni_chan);
            st->chan_width = eden_iwx_width(ni->ni_chan);
        }
        st->rssi = eden_iwx_rssi_dbm(ic, ni);
        st->noise = -95;
        st->security = eden_iwx_security(ni);
        st->tx_rate_mbps = eden_iwx_rate_mbps(ni);
        eden_iwx_copy_rsnie(st->rsn_ie, &st->rsn_ie_len, ni);
    }
    st->tx_frames = ifp->if_opackets;
    st->rx_frames = ifp->if_ipackets;
    pd80211_unlock();
    return 0;
}

int
eden_iwx_get_mac(struct device *dev, uint8_t mac[6])
{
    struct iwx_softc *sc = (struct iwx_softc *)dev;

    if (mac == NULL)
        return EINVAL;
    pd80211_lock();
    memcpy(mac, sc->sc_ic.ic_myaddr, 6);
    pd80211_unlock();
    return 0;
}

int
eden_iwx_m_defrag(struct mbuf **mp, int how)
{
    struct mbuf *m = *mp, *n;
    int len = M_PKTLEN(m);

    if (M_NEXT(m) == NULL)
        return 0;
    if (len > MAXMCLBYTES)
        return ENOBUFS;
    n = m_gethdr(how, MT_DATA);
    if (n == NULL)
        return ENOBUFS;
    if (len > MHLEN && m_clget(n, how, len) == NULL) {
        m_freem(n);
        return ENOBUFS;
    }
    if (m_dup_pkthdr(n, m, how) != 0) {
        m_freem(n);
        return ENOBUFS;
    }
    m_copydata(m, 0, len, mtod(n, caddr_t));
    M_SETLEN(n, len);
    M_SETPKTLEN(n, len);
    m_setcookie(n, m_cookie(m));
    m_freem(m);
    *mp = n;
    return 0;
}

void
refcnt_init(struct refcnt *r)
{
    __atomic_store_n(&r->r_refs, 1, __ATOMIC_RELEASE);
}

void
refcnt_take(struct refcnt *r)
{
    __atomic_add_fetch(&r->r_refs, 1, __ATOMIC_ACQUIRE);
}

int
refcnt_rele(struct refcnt *r)
{
    return __atomic_sub_fetch(&r->r_refs, 1, __ATOMIC_RELEASE) == 0;
}

void
refcnt_rele_wake(struct refcnt *r)
{
    if (refcnt_rele(r))
        wakeup(r);
}

void
refcnt_finalize(struct refcnt *r, const char *wmesg)
{
    (void)refcnt_rele(r);
    while (__atomic_load_n(&r->r_refs, __ATOMIC_ACQUIRE) > 0)
        tsleep_nsec(r, 0, wmesg, MSEC_TO_NSEC(10));
}

/* net80211 helpers that normally come from ieee80211_ioctl.c. */
void
ieee80211_disable_wep(struct ieee80211com *ic)
{
    struct ieee80211_key *k;
    int i;

    for (i = 0; i < IEEE80211_WEP_NKID; i++) {
        k = &ic->ic_nw_keys[i];
        if (k->k_cipher != IEEE80211_CIPHER_NONE)
            (*ic->ic_delete_key)(ic, NULL, k);
        explicit_bzero(k, sizeof(*k));
    }
    ic->ic_flags &= ~IEEE80211_F_WEPON;
}

void
ieee80211_disable_rsn(struct ieee80211com *ic)
{
    ic->ic_flags &= ~(IEEE80211_F_PSK | IEEE80211_F_RSNON);
    ic->ic_flags &= ~IEEE80211_F_MFPR;
    explicit_bzero(ic->ic_psk, sizeof(ic->ic_psk));
    ic->ic_rsnprotos = 0;
    ic->ic_rsnakms = 0;
    ic->ic_rsngroupcipher = 0;
    ic->ic_rsnciphers = 0;
}

int
ieee80211_ioctl(struct ifnet *ifp, u_long cmd, caddr_t data)
{
    (void)ifp;
    (void)data;
    switch (cmd) {
    case SIOCSIFADDR:
    case SIOCADDMULTI:
    case SIOCDELMULTI:
        return 0;
    default:
        return ENOTTY;
    }
}

/*
 * OpenBSD if_iwx uses fls(); XNU has the helper but does not export it to
 * kexts, so provide the small kernel-local copy.
 */
int
fls(unsigned int mask)
{
    return mask ? 32 - __builtin_clz(mask) : 0;
}
