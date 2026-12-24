/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * ieee80211_net80211.h -- EdenOS IO80211Family BSD/ISC net80211 ABI & ioctl contract.
 *
 * Modeled after OpenBSD net80211 semantics (ic_newstate, ic_set_key, ic_delete_key,
 * ic_bgscan_start, ieee80211_node, ieee80211_channel, ieee80211_key) so real
 * OpenBSD iwm/iwx (Intel) and BSD Realtek/Broadcom PCIe Wi-Fi drivers plug directly
 * into IO80211Controller alongside IO80211VirtualRadio.
 */

#ifndef _IOKIT_80211_IEEE80211_NET80211_H
#define _IOKIT_80211_IEEE80211_NET80211_H

#include <stdint.h>
#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

#define IEEE80211_ADDR_LEN          6
#define IEEE80211_NWID_LEN          32
#define IEEE80211_RSN_IE_MAX        64
#define IEEE80211_KEYBUF_SIZE       32
#define IEEE80211_EAPOL_MAX_LEN     512
#define IEEE80211_SCAN_MAX_BSS      32
#define IEEE80211_EAPOL_Q_DEPTH     8
#define IEEE80211_DATA_LOOPBACK_MAX 256

/* 802.11 protocol state machine (BSD net80211 ieee80211_state) */
enum ieee80211_state {
    IEEE80211_S_INIT  = 0,
    IEEE80211_S_SCAN  = 1,
    IEEE80211_S_AUTH  = 2,
    IEEE80211_S_ASSOC = 3,
    IEEE80211_S_RUN   = 4
};

/* Channel bands & widths */
enum ieee80211_band {
    IEEE80211_BAND_UNKNOWN = 0,
    IEEE80211_BAND_2GHZ    = 1,
    IEEE80211_BAND_5GHZ    = 2,
    IEEE80211_BAND_6GHZ    = 3
};

enum ieee80211_chan_width {
    IEEE80211_WIDTH_UNKNOWN = 0,
    IEEE80211_WIDTH_20MHZ   = 1,
    IEEE80211_WIDTH_40MHZ   = 2,
    IEEE80211_WIDTH_80MHZ   = 3,
    IEEE80211_WIDTH_160MHZ  = 4
};

/* Cipher suites (IEEE 802.11i / net80211) */
enum ieee80211_cipher {
    IEEE80211_CIPHER_NONE     = 0,
    IEEE80211_CIPHER_WEP40    = 1,
    IEEE80211_CIPHER_TKIP     = 2,
    IEEE80211_CIPHER_CCMP     = 4,
    IEEE80211_CIPHER_WEP104   = 5,
    IEEE80211_CIPHER_BIP      = 6,
    IEEE80211_CIPHER_GCMP     = 8
};

/* Security mode (aligned with CoreWLAN CWSecurity values) */
enum io80211_security_type {
    IO80211_SEC_NONE            = 0,
    IO80211_SEC_WEP             = 1,
    IO80211_SEC_WPA_PERSONAL    = 2,
    IO80211_SEC_WPA2_PERSONAL   = 4,
    IO80211_SEC_WPA3_PERSONAL   = 11
};

/* Key flags */
#define IEEE80211_KEY_PAIRWISE      0x0001
#define IEEE80211_KEY_GROUP         0x0002
#define IEEE80211_KEY_TX            0x0004
#define IEEE80211_KEY_RX            0x0008

/* Capability flags */
#define IO80211_CAP_2GHZ            (1u << 0)
#define IO80211_CAP_5GHZ            (1u << 1)
#define IO80211_CAP_6GHZ            (1u << 2)
#define IO80211_CAP_WPA2_PSK        (1u << 3)
#define IO80211_CAP_WPA3_SAE        (1u << 4)
#define IO80211_CAP_CCMP            (1u << 5)
#define IO80211_CAP_KERNEL_SUPPLICANT (1u << 6)
#define IO80211_CAP_VIRTUAL_RADIO   (1u << 16)

/*
 * SIOCGDRVSPEC / SIOCSDRVSPEC command numbers (struct ifdrv / ifdrv64 ifd_cmd)
 * Dispatched by IO80211Interface::performCommand() -> IO80211Controller.
 */
#define IO80211_IOC_GET_CAPS            0x80211001UL
#define IO80211_IOC_GET_POWER           0x80211002UL
#define IO80211_IOC_SET_POWER           0x80211003UL
#define IO80211_IOC_SCAN_REQ            0x80211004UL
#define IO80211_IOC_SCAN_RESULTS        0x80211005UL
#define IO80211_IOC_ASSOC               0x80211006UL
#define IO80211_IOC_DISASSOC            0x80211007UL
#define IO80211_IOC_GET_STATE           0x80211008UL
#define IO80211_IOC_TX_EAPOL            0x80211009UL
#define IO80211_IOC_RX_EAPOL            0x8021100AUL
#define IO80211_IOC_SET_KEY             0x8021100BUL
#define IO80211_IOC_DEL_KEY             0x8021100CUL
#define IO80211_IOC_DATA_LOOPBACK_TEST  0x8021100DUL

/* --- Userspace <-> Kernel ioctl payload structures --- */

struct io80211_caps {
    char     driver_name[32];
    char     country_code[4];
    uint8_t  mac_addr[IEEE80211_ADDR_LEN];
    uint16_t reserved;
    uint32_t caps;
    uint32_t max_scan_bss;
};

struct io80211_power_req {
    uint32_t power_on;
};

struct io80211_scan_req {
    uint32_t flags;
    uint32_t ssid_len;
    uint8_t  ssid[IEEE80211_NWID_LEN];
};

struct io80211_bss_info {
    uint8_t  bssid[IEEE80211_ADDR_LEN];
    uint16_t beacon_interval;
    uint8_t  ssid[IEEE80211_NWID_LEN];
    uint32_t ssid_len;
    uint32_t channel;
    uint32_t band;          /* enum ieee80211_band */
    uint32_t chan_width;    /* enum ieee80211_chan_width */
    int32_t  rssi;          /* dBm, e.g. -42 */
    int32_t  noise;         /* dBm, e.g. -95 */
    uint32_t capinfo;
    uint32_t security;      /* enum io80211_security_type */
    uint32_t tx_rate_mbps;
    uint32_t rsn_ie_len;
    uint8_t  rsn_ie[IEEE80211_RSN_IE_MAX];
    uint64_t last_seen_ms;
};

struct io80211_scan_results {
    uint32_t count;
    uint32_t reserved;
    struct io80211_bss_info bss[IEEE80211_SCAN_MAX_BSS];
};

/* io80211_assoc_req flags */
#define IO80211_ASSOC_FLAG_KERNEL_SUPPLICANT 0x00000001u

struct io80211_assoc_req {
    uint8_t  ssid[IEEE80211_NWID_LEN];
    uint32_t ssid_len;
    uint8_t  bssid[IEEE80211_ADDR_LEN];
    uint16_t has_bssid;
    uint32_t channel;
    uint32_t security;
    uint32_t rsn_ie_len;
    uint8_t  rsn_ie[IEEE80211_RSN_IE_MAX];
    /* Hardware drivers with IO80211_CAP_KERNEL_SUPPLICANT receive the PMK
     * before association and run the WPA2 4-way handshake in net80211. */
    uint32_t flags;
    uint32_t pmk_set;
    uint8_t  pmk[32];
};

struct io80211_state_info {
    uint32_t state;             /* enum ieee80211_state */
    uint32_t power_on;
    uint32_t associated;
    uint32_t port_authorized;
    uint8_t  mac_addr[IEEE80211_ADDR_LEN];
    uint8_t  bssid[IEEE80211_ADDR_LEN];
    uint8_t  ssid[IEEE80211_NWID_LEN];
    uint32_t ssid_len;
    uint32_t channel;
    uint32_t band;
    uint32_t chan_width;
    int32_t  rssi;
    int32_t  noise;
    uint32_t security;
    uint32_t tx_rate_mbps;
    uint32_t rsn_ie_len;
    uint8_t  rsn_ie[IEEE80211_RSN_IE_MAX];
    uint64_t tx_frames;
    uint64_t rx_frames;
    uint64_t tx_eapol;
    uint64_t rx_eapol;
    uint64_t ccmp_enc_ok;
    uint64_t ccmp_dec_ok;
};

struct io80211_eapol_frame {
    uint8_t  peer_mac[IEEE80211_ADDR_LEN];
    uint16_t length;
    uint8_t  data[IEEE80211_EAPOL_MAX_LEN];
};

struct io80211_key_req {
    uint32_t cipher;        /* enum ieee80211_cipher */
    uint32_t flags;         /* IEEE80211_KEY_* */
    uint32_t key_id;
    uint32_t key_len;
    uint8_t  peer_mac[IEEE80211_ADDR_LEN];
    uint16_t authorize_port;
    uint8_t  key[IEEE80211_KEYBUF_SIZE];
    uint64_t rsc;
};

struct io80211_data_loopback {
    uint32_t length;
    uint32_t verified_ccmp;
    uint8_t  payload[IEEE80211_DATA_LOOPBACK_MAX];
};

/*
 * Kernel-side BSD net80211 driver interface structs.
 * Real OpenBSD iwm/iwx/Realtek/Broadcom drivers bind to struct ieee80211com.
 */
#ifdef KERNEL

struct ieee80211_channel {
    uint16_t ic_freq;
    uint16_t ic_flags;
    uint8_t  ic_ieee;
    uint8_t  ic_band;
    uint8_t  ic_width;
    uint8_t  ic_maxpower;
};

struct ieee80211_key {
    uint32_t k_cipher;
    uint32_t k_flags;
    uint8_t  k_id;
    uint8_t  k_len;
    uint8_t  k_valid;
    uint8_t  k_reserved;
    uint8_t  k_key[IEEE80211_KEYBUF_SIZE];
    uint64_t k_tsc;
    uint64_t k_rsc;
};

struct ieee80211_node {
    uint8_t  ni_macaddr[IEEE80211_ADDR_LEN];
    uint8_t  ni_bssid[IEEE80211_ADDR_LEN];
    uint8_t  ni_essid[IEEE80211_NWID_LEN];
    uint32_t ni_esslen;
    uint32_t ni_chan;
    uint32_t ni_band;
    uint32_t ni_width;
    int32_t  ni_rssi;
    int32_t  ni_noise;
    uint32_t ni_capinfo;
    uint32_t ni_security;
    uint32_t ni_txrate;
    uint32_t ni_rsn_ie_len;
    uint8_t  ni_rsn_ie[IEEE80211_RSN_IE_MAX];
    uint16_t ni_associd;
    uint16_t ni_inact;
    struct ieee80211_key ni_pairwise_key;
};

struct ieee80211com {
    void     *ic_softc;
    uint8_t   ic_myaddr[IEEE80211_ADDR_LEN];
    uint16_t  ic_pad;
    uint32_t  ic_caps;
    enum ieee80211_state ic_state;
    uint32_t  ic_power_on;
    uint32_t  ic_port_authorized;
    struct ieee80211_node ic_bss;
    struct ieee80211_key  ic_nw_keys[4];

    /* OpenBSD net80211-compatible driver callbacks */
    int (*ic_newstate)(struct ieee80211com *ic, enum ieee80211_state nstate, int arg);
    int (*ic_set_key)(struct ieee80211com *ic, struct ieee80211_node *ni,
                      struct ieee80211_key *k);
    void (*ic_delete_key)(struct ieee80211com *ic, struct ieee80211_node *ni,
                          struct ieee80211_key *k);
    int (*ic_bgscan_start)(struct ieee80211com *ic);
    int (*ic_set_channel)(struct ieee80211com *ic, uint32_t chan);
    int (*ic_tx_eapol)(struct ieee80211com *ic, const uint8_t *peer,
                       const uint8_t *buf, uint16_t len);
};

#endif /* KERNEL */

#ifdef __cplusplus
}
#endif

#endif /* _IOKIT_80211_IEEE80211_NET80211_H */
