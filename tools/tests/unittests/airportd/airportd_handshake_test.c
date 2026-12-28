/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

/* Issues #211/#212: airportd WPA3 placeholder PMK and nonce failure handling. */

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#define AIRPORTD_UNIT_TEST 1
#define main airportd_daemon_main
#include "../../../../CoreServices/airportd/main.c"
#undef main

eden_os_log_t os_log_create(const char *subsystem, const char *category) {
    (void)subsystem;
    (void)category;
    return NULL;
}
void _os_log_internal(void *dso, eden_os_log_t log, uint8_t type, const char *fmt, ...) {
    (void)dso;
    (void)log;
    (void)type;
    (void)fmt;
}
void _os_log_info(void *dso, eden_os_log_t log, const char *fmt, ...) {
    (void)dso;
    (void)log;
    (void)fmt;
}
void _os_log_error(void *dso, eden_os_log_t log, const char *fmt, ...) {
    (void)dso;
    (void)log;
    (void)fmt;
}

static int g_fails = 0;
static void check(const char *name, int cond) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

static struct io80211_state_info g_st;
static uint8_t g_expected_pmk[32];
static uint8_t g_anonce[32];
static uint8_t g_ptk[48];
static uint8_t g_m1[99];
static uint8_t g_m3[99];
static bool g_m1_delivered;
static bool g_m3_ready;
static bool g_peer_verified;
static int g_m2_seen;
static int g_m4_seen;
static int g_key_seen;
static bool g_random_fail;

static void reset_peer(void) {
    memset(&g_st, 0, sizeof(g_st));
    memset(g_expected_pmk, 0, sizeof(g_expected_pmk));
    memset(g_anonce, 0, sizeof(g_anonce));
    memset(g_ptk, 0, sizeof(g_ptk));
    memset(g_m1, 0, sizeof(g_m1));
    memset(g_m3, 0, sizeof(g_m3));
    g_m1_delivered = false;
    g_m3_ready = false;
    g_peer_verified = false;
    g_m2_seen = 0;
    g_m4_seen = 0;
    g_key_seen = 0;
    g_random_fail = false;
    for (int i = 0; i < 32; i++)
        g_anonce[i] = (uint8_t)(0x31 + i);
    g_m1[0] = 0x02;
    g_m1[1] = 0x03;
    g_m1[4] = 0x02;
    g_m1[9] = 0x01;
    memcpy(g_m1 + 17, g_anonce, 32);
}

static int fake_random(uint8_t *buf, size_t len) {
    if (g_random_fail)
        return -1;
    for (size_t i = 0; i < len; i++)
        buf[i] = (uint8_t)(0xA0 + i);
    return 0;
}

static int verify_mic_with_ptk(const uint8_t *frame_data, size_t len, const uint8_t ptk[48]) {
    uint8_t copy[IEEE80211_EAPOL_MAX_LEN];
    if (len > sizeof(copy) || len < 99)
        return -1;
    memcpy(copy, frame_data, len);
    uint8_t rxmic[16];
    memcpy(rxmic, copy + 81, 16);
    memset(copy + 81, 0, 16);
    uint8_t calc[16];
    wpa2_compute_mic(ptk, copy, len, calc);
    return wpa_ct_memcmp(rxmic, calc, 16) == 0 ? 0 : -1;
}

static int fake_get(const char *ifname, uint64_t cmd, void *buf, size_t len) {
    (void)ifname;
    if (cmd == IO80211_IOC_RX_EAPOL) {
        if (len < sizeof(struct io80211_eapol_frame))
            return EINVAL;
        struct io80211_eapol_frame *f = (struct io80211_eapol_frame *)buf;
        memset(f, 0, sizeof(*f));
        if (!g_m1_delivered) {
            g_m1_delivered = true;
            f->length = sizeof(g_m1);
            memcpy(f->data, g_m1, sizeof(g_m1));
            return 0;
        }
        if (g_m3_ready) {
            g_m3_ready = false;
            f->length = sizeof(g_m3);
            memcpy(f->data, g_m3, sizeof(g_m3));
            return 0;
        }
        return EAGAIN;
    }
    if (cmd == IO80211_IOC_DATA_LOOPBACK_TEST) {
        struct io80211_data_loopback *lb = (struct io80211_data_loopback *)buf;
        lb->verified_ccmp = 1;
        return 0;
    }
    return 0;
}

static int fake_set(const char *ifname, uint64_t cmd, void *buf, size_t len) {
    (void)ifname;
    (void)len;
    if (cmd != IO80211_IOC_TX_EAPOL) {
        if (cmd == IO80211_IOC_SET_KEY) {
            struct io80211_key_req *req = (struct io80211_key_req *)buf;
            if ((req->flags & IEEE80211_KEY_PAIRWISE) && req->key_len == 16) {
                if (memcmp(req->key, g_ptk + 32, 16) != 0)
                    return EACCES;
                g_key_seen++;
            }
            return 0;
        }
        return 0;
    }
    struct io80211_eapol_frame *f = (struct io80211_eapol_frame *)buf;
    if (!g_m2_seen) {
        uint8_t snonce[32];
        memcpy(snonce, f->data + 17, 32);
        wpa2_derive_ptk(g_expected_pmk, g_st.bssid, g_st.mac_addr, g_anonce, snonce, g_ptk);
        if (verify_mic_with_ptk(f->data, f->length, g_ptk) != 0)
            return EACCES;
        g_m2_seen++;
        memset(g_m3, 0, sizeof(g_m3));
        g_m3[0] = 0x02;
        g_m3[1] = 0x03;
        g_m3[4] = 0x02;
        g_m3[5] = 0x13;
        g_m3[6] = 0xCA;
        g_m3[8] = 16;
        g_m3[9] = 0x02;
        memcpy(g_m3 + 17, g_anonce, 32);
        uint8_t mic[16];
        wpa2_compute_mic(g_ptk, g_m3, sizeof(g_m3), mic);
        memcpy(g_m3 + 81, mic, 16);
        g_m3_ready = true;
        g_peer_verified = true;
        return 0;
    }
    if (verify_mic_with_ptk(f->data, f->length, g_ptk) != 0)
        return EACCES;
    g_m4_seen++;
    return 0;
}

static void set_test_ops(void) {
    airportd_test_io_ops_t ops = {
        .get = fake_get,
        .set = fake_set,
        .random = fake_random,
    };
    airportd_test_set_io_ops(&ops);
}

static void setup_wpa3_state(void) {
    reset_peer();
    const char *ssid = "EdenOS-Lab-WPA3";
    const char *pass = "EdenSAE2026!";
    const uint8_t bssid[6] = {0x02, 0xed, 0xe0, 0x80, 0x21, 0x13};
    const uint8_t mac[6] = {0x02, 0xed, 0xe0, 0x80, 0x21, 0x01};
    g_st.security = IO80211_SEC_WPA3_PERSONAL;
    g_st.ssid_len = (uint32_t)strlen(ssid);
    memcpy(g_st.ssid, ssid, g_st.ssid_len);
    memcpy(g_st.bssid, bssid, 6);
    memcpy(g_st.mac_addr, mac, 6);
    uint8_t pmkid[16];
    wpa3_sae_derive_pmk(pass, g_st.ssid, g_st.ssid_len, bssid, mac, g_expected_pmk, pmkid);
}

static void setup_wpa2_state(void) {
    reset_peer();
    const char *ssid = "EdenOS-Lab-WPA2";
    const char *pass = "EdenWiFi2026!";
    const uint8_t bssid[6] = {0x02, 0xed, 0xe0, 0x80, 0x21, 0x11};
    const uint8_t mac[6] = {0x02, 0xed, 0xe0, 0x80, 0x21, 0x01};
    g_st.security = IO80211_SEC_WPA2_PERSONAL;
    g_st.ssid_len = (uint32_t)strlen(ssid);
    memcpy(g_st.ssid, ssid, g_st.ssid_len);
    memcpy(g_st.bssid, bssid, 6);
    memcpy(g_st.mac_addr, mac, 6);
    wpa2_derive_pmk(pass, g_st.ssid, g_st.ssid_len, g_expected_pmk);
}

static void test_random_failure_aborts(void) {
    setup_wpa2_state();
    g_random_fail = true;
    set_test_ops();
    int rc = run_4way_handshake("en0", &g_st, "EdenWiFi2026!");
    check("random_failure_aborts_handshake", rc == EIO && g_m2_seen == 0);
    airportd_test_set_io_ops(NULL);
}

static void test_wpa3_uses_placeholder_pmk(void) {
    setup_wpa3_state();
    uint8_t wpa2_pmk[32];
    wpa2_derive_pmk("EdenSAE2026!", g_st.ssid, g_st.ssid_len, wpa2_pmk);
    check("wpa3_pmk_differs_from_wpa2", memcmp(g_expected_pmk, wpa2_pmk, 32) != 0);

    set_test_ops();
    int rc = run_4way_handshake("en0", &g_st, "EdenSAE2026!");
    check("wpa3_four_way_uses_placeholder_pmk",
          rc == 0 && g_peer_verified && g_m2_seen == 1 && g_m4_seen == 1 && g_key_seen >= 1);
    airportd_test_set_io_ops(NULL);
}

int main(void) {
    test_wpa3_uses_placeholder_pmk();
    test_random_failure_aborts();
    printf("airportd_handshake_test fails=%d\n", g_fails);
    return g_fails ? 1 : 0;
}
