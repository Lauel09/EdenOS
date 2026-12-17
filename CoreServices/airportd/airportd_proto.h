/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * airportd_proto.h -- UNIX domain socket IPC protocol between CoreWLAN.framework and airportd.
 */

#ifndef _AIRPORTD_PROTO_H
#define _AIRPORTD_PROTO_H

#include <stdint.h>
#include <net/if.h>
#include <IOKit/80211/ieee80211_net80211.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AIRPORTD_SOCK_PATH      "/var/run/airportd.sock"
#define AIRPORTD_PROTO_MAGIC    0x41504431u /* "APD1" */
#define AIRPORTD_MAX_IFACES     8
#define AIRPORTD_MAX_PASS_LEN   64

enum airportd_op {
    AIRPORTD_OP_LIST_IFACES = 1,
    AIRPORTD_OP_GET_POWER   = 2,
    AIRPORTD_OP_SET_POWER   = 3,
    AIRPORTD_OP_SCAN        = 4,
    AIRPORTD_OP_ASSOCIATE   = 5,
    AIRPORTD_OP_DISASSOCIATE = 6,
    AIRPORTD_OP_GET_STATE   = 7,
    AIRPORTD_OP_GET_CAPS    = 8
};

struct airportd_req_hdr {
    uint32_t magic;
    uint32_t op;
    char     ifname[IFNAMSIZ];
    uint32_t payload_len;
};

struct airportd_resp_hdr {
    uint32_t magic;
    int32_t  status; /* 0 = OK, positive = errno */
    uint32_t payload_len;
};

struct airportd_iface_list {
    uint32_t count;
    char     names[AIRPORTD_MAX_IFACES][IFNAMSIZ];
};

struct airportd_power_msg {
    uint32_t power_on;
};

struct airportd_scan_req_msg {
    uint32_t ssid_len;
    uint8_t  ssid[IEEE80211_NWID_LEN];
};

struct airportd_assoc_req_msg {
    uint8_t  ssid[IEEE80211_NWID_LEN];
    uint32_t ssid_len;
    uint8_t  bssid[IEEE80211_ADDR_LEN];
    uint16_t has_bssid;
    uint32_t channel;
    uint32_t security;
    uint32_t pass_len;
    char     passphrase[AIRPORTD_MAX_PASS_LEN];
};

#ifdef __cplusplus
}
#endif

#endif /* _AIRPORTD_PROTO_H */
