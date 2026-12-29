/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "SUIWiFiPopover.h"

#include <HarmonyShellUI/HSUICanvas.h>
#include <HarmonyShellUI/HSUIControls.h>
#include <HarmonyShellUI/HSUITheme.h>
#include <eden/HarmonyMetrics.h>

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <math.h>
#include <net/if.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

#if !defined(HSUI_HOST_TEST)
#import <CoreWLAN/CoreWLAN.h>
#import <Foundation/Foundation.h>
#include "../SUIAppState.h"
#endif

#define SUI_WIFI_MAX_ITEMS 24u
#define SUI_WIFI_MAX_PASSWORD_BYTES 128u

static void sui_wifi_secure_zero(void *ptr, size_t len) {
    if (!ptr || len == 0) {
        return;
    }
    volatile unsigned char *p = (volatile unsigned char *)ptr;
    while (len--) {
        *p++ = 0;
    }
}

struct SUIWiFiPopover {
    pthread_mutex_t mu;
    SUIWiFiBackendOps backend;
    bool hasCustomBackend;

    dispatch_queue_t scanQueue;
    bool ownsScanQueue;

    SUIPopoverHost *host;
    bool isOpen;
    uint64_t openGeneration;

    SUIWiFiSnapshot snapshot;
    SUIWiFiNetworkEntry networks[SUI_WIFI_MAX_NETWORKS];
    size_t networkCount;
    bool hasCompletedScan;
    bool scanning;
    bool connecting;
    char connectingSsid[64];

    /* Inline password prompt for secured networks (zero-wiped on close/submit/cancel). */
    bool promptActive;
    char promptSsid[64];
    char promptBssid[24];
    char promptTitle[96];
    char errorMsg[96];
    HSUITextFieldState passwordField;

    /* Scratch formatted strings kept valid for HSUIControlsDraw & input handling. */
    char statusLabel[96];
    char statusSecondary[48];
    char ethLabel[96];
    char ethSecondary[64];
    char netLabels[SUI_WIFI_MAX_NETWORKS][80];
    bool netSecuredFlags[SUI_WIFI_MAX_ITEMS];

    HSUIPopoverItem items[SUI_WIFI_MAX_ITEMS];
    size_t itemCount;
    HSUILayoutResult layout;
    HSUIControlsState controlsState;
    HSUITheme cachedTheme;
    bool hasCachedTheme;

#if !defined(HSUI_HOST_TEST)
    /* Retained CWNetwork objects from the last scan (accessed ONLY on scanQueue). */
    NSMutableArray *scannedCWNetworks;
#endif
};

/* ==========================================================================
 * Symbol & Sorting Helpers
 * ========================================================================== */

static const char *sui_wifi_signal_symbol(int rssi, bool powerOn, bool hasHardware) {
    (void)rssi;
    if (!hasHardware || !powerOn) {
        return "wifi.slash";
    }
    return "wifi";
}

static size_t sui_wifi_dedup_and_sort(const SUIWiFiNetworkEntry *raw, size_t rawCount,
                                      const char *connectedSsid, SUIWiFiNetworkEntry *out,
                                      size_t maxOut) {
    if (!raw || rawCount == 0 || !out || maxOut == 0) {
        return 0;
    }

    size_t count = 0;
    for (size_t i = 0; i < rawCount; i++) {
        if (raw[i].ssid[0] == '\0') {
            continue;
        }
        if (connectedSsid && connectedSsid[0] != '\0' && strcmp(raw[i].ssid, connectedSsid) == 0) {
            continue;
        }

        bool merged = false;
        for (size_t j = 0; j < count; j++) {
            if (strcmp(out[j].ssid, raw[i].ssid) == 0) {
                if (raw[i].rssi > out[j].rssi) {
                    out[j] = raw[i];
                    out[j].connected = false;
                }
                merged = true;
                break;
            }
        }
        if (!merged) {
            if (count < maxOut) {
                out[count] = raw[i];
                out[count].connected = false;
                count++;
            } else {
                /* Replace the weakest entry if the newcomer has a stronger signal. */
                size_t weakest = 0;
                for (size_t j = 1; j < count; j++) {
                    if (out[j].rssi < out[weakest].rssi) {
                        weakest = j;
                    }
                }
                if (raw[i].rssi > out[weakest].rssi) {
                    out[weakest] = raw[i];
                    out[weakest].connected = false;
                }
            }
        }
    }

    /* Simple insertion sort: descending by RSSI, tie-breaking alphabetically by SSID. */
    for (size_t i = 1; i < count; i++) {
        SUIWiFiNetworkEntry key = out[i];
        size_t j = i;
        while (j > 0) {
            bool better = (key.rssi > out[j - 1].rssi) ||
                          (key.rssi == out[j - 1].rssi && strcmp(key.ssid, out[j - 1].ssid) < 0);
            if (!better) {
                break;
            }
            out[j] = out[j - 1];
            j--;
        }
        out[j] = key;
    }

    return count;
}

/* ==========================================================================
 * Default Live CoreWLAN & Ethernet Backend (Runs Strictly on scanQueue)
 * ========================================================================== */

#if !defined(HSUI_HOST_TEST)
static void sui_wifi_query_ethernet_live(const char *wifiIfName, SUIWiFiEthernetInfo *outEth,
                                         char *outWifiIp, size_t wifiIpSz) {
    if (!outEth) {
        return;
    }
    memset(outEth, 0, sizeof(*outEth));
    snprintf(outEth->ifName, sizeof(outEth->ifName), "en0");
    snprintf(outEth->ipv4, sizeof(outEth->ipv4), "No IP");
    snprintf(outEth->dns, sizeof(outEth->dns), "none");

    int bestPrio = 0;
    struct ifaddrs *ifap = NULL;
    if (getifaddrs(&ifap) == 0 && ifap != NULL) {
        for (struct ifaddrs *ifa = ifap; ifa != NULL; ifa = ifa->ifa_next) {
            if (!ifa->ifa_name) {
                continue;
            }
            if ((ifa->ifa_flags & IFF_LOOPBACK) != 0 || strncmp(ifa->ifa_name, "lo", 2) == 0) {
                continue;
            }
            bool isWifiIf =
                (wifiIfName && wifiIfName[0] != '\0' && strcmp(ifa->ifa_name, wifiIfName) == 0);
            bool isEn = (strncmp(ifa->ifa_name, "en", 2) == 0);
            bool isUp = ((ifa->ifa_flags & IFF_UP) != 0);
            bool isRunning = ((ifa->ifa_flags & IFF_RUNNING) != 0);

            if (!isWifiIf && isEn && isUp && isRunning && bestPrio == 0) {
                snprintf(outEth->ifName, sizeof(outEth->ifName), "%s", ifa->ifa_name);
            }
            if (ifa->ifa_addr && ifa->ifa_addr->sa_family == AF_INET) {
                struct sockaddr_in *sin = (struct sockaddr_in *)ifa->ifa_addr;
                uint32_t addrH = ntohl(sin->sin_addr.s_addr);
                if (addrH == 0u || (addrH >> 24) == 127u) {
                    continue;
                }
                char abuf[INET_ADDRSTRLEN] = "";
                if (inet_ntop(AF_INET, &sin->sin_addr, abuf, sizeof(abuf)) == NULL) {
                    continue;
                }
                if (isWifiIf) {
                    if (outWifiIp && wifiIpSz > 0) {
                        snprintf(outWifiIp, wifiIpSz, "%s", abuf);
                    }
                    continue;
                }
                bool isLinkLocal = ((addrH >> 16) == 0xA9FEu);
                int prio = 0;
                if (isEn && isUp && isRunning && !isLinkLocal) {
                    prio = 5;
                } else if (isEn && isUp && !isLinkLocal) {
                    prio = 4;
                } else if (!isEn && isUp && isRunning && !isLinkLocal) {
                    prio = 3;
                } else if (isUp && !isLinkLocal) {
                    prio = 2;
                } else if (isEn && isUp) {
                    prio = 1;
                }
                if (prio > bestPrio) {
                    bestPrio = prio;
                    outEth->active = true;
                    snprintf(outEth->ifName, sizeof(outEth->ifName), "%s", ifa->ifa_name);
                    snprintf(outEth->ipv4, sizeof(outEth->ipv4), "%s", abuf);
                }
            }
        }
        freeifaddrs(ifap);
    }

    if (bestPrio == 0) {
        int sfd = socket(AF_INET, SOCK_DGRAM, 0);
        if (sfd >= 0) {
            static const char *const kIfNames[] = {"en0", "en1", NULL};
            for (int i = 0; kIfNames[i] != NULL; i++) {
                if (wifiIfName && wifiIfName[0] != '\0' && strcmp(kIfNames[i], wifiIfName) == 0) {
                    continue;
                }
                struct ifreq ifr;
                memset(&ifr, 0, sizeof(ifr));
                snprintf(ifr.ifr_name, sizeof(ifr.ifr_name), "%s", kIfNames[i]);
                if (ioctl(sfd, SIOCGIFFLAGS, &ifr) != 0) {
                    continue;
                }
                if ((ifr.ifr_flags & IFF_UP) == 0 || (ifr.ifr_flags & IFF_LOOPBACK) != 0) {
                    continue;
                }
                memset(&ifr, 0, sizeof(ifr));
                snprintf(ifr.ifr_name, sizeof(ifr.ifr_name), "%s", kIfNames[i]);
                if (ioctl(sfd, SIOCGIFADDR, &ifr) == 0 && ifr.ifr_addr.sa_family == AF_INET) {
                    struct sockaddr_in *sin = (struct sockaddr_in *)&ifr.ifr_addr;
                    uint32_t addrH = ntohl(sin->sin_addr.s_addr);
                    if (addrH != 0u && (addrH >> 24) != 127u) {
                        char abuf[INET_ADDRSTRLEN] = "";
                        if (inet_ntop(AF_INET, &sin->sin_addr, abuf, sizeof(abuf)) != NULL) {
                            outEth->active = true;
                            snprintf(outEth->ifName, sizeof(outEth->ifName), "%s", kIfNames[i]);
                            snprintf(outEth->ipv4, sizeof(outEth->ipv4), "%s", abuf);
                            break;
                        }
                    }
                }
            }
            close(sfd);
        }
    }

    sui_read_dns_servers(outEth->dns, sizeof(outEth->dns));
}

static bool sui_wifi_live_query_snapshot(SUIWiFiPopover *p, SUIWiFiSnapshot *outSnap) {
    (void)p;
    if (!outSnap) {
        return false;
    }
    memset(outSnap, 0, sizeof(*outSnap));

    char wifiIfName[32] = "";
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    CWWiFiClient *wc = [CWWiFiClient sharedWiFiClient];
    CWInterface *iface = wc ? [wc interface] : nil;
    if (iface != nil) {
        outSnap->hasHardware = true;
        outSnap->powerOn = ([iface powerOn] != NO);
        NSString *ifn = [iface interfaceName];
        if (ifn != nil && [ifn length] > 0) {
            snprintf(wifiIfName, sizeof(wifiIfName), "%s", [ifn UTF8String]);
        }
        if (outSnap->powerOn) {
            NSString *ssid = [iface ssid];
            if (ssid != nil && [ssid length] > 0) {
                outSnap->connected = true;
                snprintf(outSnap->connectedSsid, sizeof(outSnap->connectedSsid), "%s",
                         [ssid UTF8String]);
                outSnap->connectedRssi = (int)[iface rssiValue];
                CWSecurity sec = [iface security];
                outSnap->connectedSecured = (sec != kCWSecurityNone);
            }
        }
    }
    [pool release];

    sui_wifi_query_ethernet_live(wifiIfName, &outSnap->ethernet, outSnap->wifiIpv4,
                                 sizeof(outSnap->wifiIpv4));
    return true;
}

static size_t sui_wifi_live_scan_networks(SUIWiFiPopover *p, SUIWiFiNetworkEntry *outNetworks,
                                          size_t maxNetworks) {
    if (!p || !outNetworks || maxNetworks == 0) {
        return 0;
    }
    size_t count = 0;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    CWWiFiClient *wc = [CWWiFiClient sharedWiFiClient];
    CWInterface *iface = wc ? [wc interface] : nil;
    if (p->scannedCWNetworks == nil) {
        p->scannedCWNetworks = [[NSMutableArray alloc] init];
    } else {
        [p->scannedCWNetworks removeAllObjects];
    }
    if (iface != nil && [iface powerOn]) {
        NSError *err = nil;
        NSSet *nets = [iface scanForNetworksWithSSID:nil error:&err];
        if (nets != nil) {
            for (CWNetwork *net in nets) {
                NSString *nsSsid = [net ssid];
                if (nsSsid == nil || [nsSsid length] == 0) {
                    continue;
                }
                [p->scannedCWNetworks addObject:net];
                if (count < maxNetworks) {
                    SUIWiFiNetworkEntry *dst = &outNetworks[count];
                    memset(dst, 0, sizeof(*dst));
                    snprintf(dst->ssid, sizeof(dst->ssid), "%s", [nsSsid UTF8String]);
                    NSString *nsBssid = [net bssid];
                    if (nsBssid != nil && [nsBssid length] > 0) {
                        snprintf(dst->bssid, sizeof(dst->bssid), "%s", [nsBssid UTF8String]);
                    }
                    dst->rssi = (int)[net rssiValue];
                    bool isOpen = ([net supportsSecurity:kCWSecurityNone] != NO);
                    dst->secured = !isOpen;
                    dst->security = isOpen ? (int)kCWSecurityNone : (int)kCWSecurityWPA2Personal;
                    count++;
                }
            }
        }
    }
    [pool release];
    return count;
}

static bool sui_wifi_live_set_power(SUIWiFiPopover *p, bool powerOn) {
    (void)p;
    bool ok = false;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    CWWiFiClient *wc = [CWWiFiClient sharedWiFiClient];
    CWInterface *iface = wc ? [wc interface] : nil;
    if (iface != nil) {
        NSError *err = nil;
        ok = ([iface setPower:(powerOn ? YES : NO) error:&err] != NO);
    }
    [pool release];
    return ok;
}

static bool sui_wifi_live_associate(SUIWiFiPopover *p, const char *ssid, const char *bssid,
                                    const char *password, char *outErrBuf, size_t errBufSz) {
    if (!p || !ssid || ssid[0] == '\0') {
        if (outErrBuf && errBufSz > 0) {
            snprintf(outErrBuf, errBufSz, "Invalid network");
        }
        return false;
    }
    bool ok = false;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    CWWiFiClient *wc = [CWWiFiClient sharedWiFiClient];
    CWInterface *iface = wc ? [wc interface] : nil;
    if (iface != nil && p->scannedCWNetworks != nil) {
        CWNetwork *target = nil;
        for (CWNetwork *net in p->scannedCWNetworks) {
            NSString *nSsid = [net ssid];
            if (nSsid == nil || strcmp([nSsid UTF8String], ssid) != 0) {
                continue;
            }
            if (bssid && bssid[0] != '\0') {
                NSString *nBssid = [net bssid];
                if (nBssid != nil && strcmp([nBssid UTF8String], bssid) == 0) {
                    target = net;
                    break;
                }
            }
            if (target == nil) {
                target = net;
            }
        }
        if (target != nil) {
            NSString *nsPass =
                (password && password[0] != '\0') ? [NSString stringWithUTF8String:password] : nil;
            NSError *err = nil;
            ok = ([iface associateToNetwork:target password:nsPass error:&err] != NO);
            if (!ok && outErrBuf && errBufSz > 0) {
                snprintf(outErrBuf, errBufSz,
                         (password && password[0] != '\0') ? "Incorrect password"
                                                           : "Could not join network");
            }
        } else if (outErrBuf && errBufSz > 0) {
            snprintf(outErrBuf, errBufSz, "Network no longer in range");
        }
    } else if (outErrBuf && errBufSz > 0) {
        snprintf(outErrBuf, errBufSz, "Wi-Fi adapter unavailable");
    }
    [pool release];
    return ok;
}

static bool sui_wifi_live_disassociate(SUIWiFiPopover *p) {
    (void)p;
    bool ok = false;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    CWWiFiClient *wc = [CWWiFiClient sharedWiFiClient];
    CWInterface *iface = wc ? [wc interface] : nil;
    if (iface != nil) {
        [iface disassociate];
        ok = true;
    }
    [pool release];
    return ok;
}

static void sui_wifi_live_open_settings(SUIWiFiPopover *p) {
    (void)p;
    (void)sui_open_system_settings_page("network");
}
#endif

static bool sui_wifi_be_query_snapshot(SUIWiFiPopover *p, SUIWiFiSnapshot *outSnap) {
    if (p->hasCustomBackend && p->backend.querySnapshot) {
        return p->backend.querySnapshot(p->backend.ctx, outSnap);
    }
#if !defined(HSUI_HOST_TEST)
    return sui_wifi_live_query_snapshot(p, outSnap);
#else
    if (outSnap) {
        memset(outSnap, 0, sizeof(*outSnap));
        snprintf(outSnap->ethernet.ifName, sizeof(outSnap->ethernet.ifName), "en0");
        snprintf(outSnap->ethernet.ipv4, sizeof(outSnap->ethernet.ipv4), "No IP");
        snprintf(outSnap->ethernet.dns, sizeof(outSnap->ethernet.dns), "none");
    }
    return true;
#endif
}

static size_t sui_wifi_be_scan_networks(SUIWiFiPopover *p, SUIWiFiNetworkEntry *outNets,
                                        size_t maxNets) {
    if (p->hasCustomBackend && p->backend.scanNetworks) {
        return p->backend.scanNetworks(p->backend.ctx, outNets, maxNets);
    }
#if !defined(HSUI_HOST_TEST)
    return sui_wifi_live_scan_networks(p, outNets, maxNets);
#else
    (void)outNets;
    (void)maxNets;
    return 0;
#endif
}

static bool sui_wifi_be_set_power(SUIWiFiPopover *p, bool powerOn) {
    if (p->hasCustomBackend && p->backend.setPower) {
        return p->backend.setPower(p->backend.ctx, powerOn);
    }
#if !defined(HSUI_HOST_TEST)
    return sui_wifi_live_set_power(p, powerOn);
#else
    (void)powerOn;
    return false;
#endif
}

static bool sui_wifi_be_associate(SUIWiFiPopover *p, const char *ssid, const char *bssid,
                                  const char *password, char *outErrBuf, size_t errBufSz) {
    if (p->hasCustomBackend && p->backend.associate) {
        return p->backend.associate(p->backend.ctx, ssid, bssid, password, outErrBuf, errBufSz);
    }
#if !defined(HSUI_HOST_TEST)
    return sui_wifi_live_associate(p, ssid, bssid, password, outErrBuf, errBufSz);
#else
    (void)ssid;
    (void)bssid;
    (void)password;
    if (outErrBuf && errBufSz > 0) {
        snprintf(outErrBuf, errBufSz, "Unsupported in host test");
    }
    return false;
#endif
}

static bool sui_wifi_be_disassociate(SUIWiFiPopover *p) {
    if (p->hasCustomBackend && p->backend.disassociate) {
        return p->backend.disassociate(p->backend.ctx);
    }
#if !defined(HSUI_HOST_TEST)
    return sui_wifi_live_disassociate(p);
#else
    return false;
#endif
}

static void sui_wifi_be_open_settings(SUIWiFiPopover *p) {
    if (p->hasCustomBackend && p->backend.openWiFiSettings) {
        p->backend.openWiFiSettings(p->backend.ctx);
        return;
    }
#if !defined(HSUI_HOST_TEST)
    sui_wifi_live_open_settings(p);
#endif
}

static void sui_wifi_be_notify_state(SUIWiFiPopover *p, const SUIWiFiSnapshot *snap) {
    if (p->hasCustomBackend && p->backend.onStateChanged && snap) {
        p->backend.onStateChanged(p->backend.ctx, snap);
    }
}

/* ==========================================================================
 * Layout & Item Construction (Single Source of Truth for Draw + Hit-Test)
 * ========================================================================== */

static void sui_wifi_clear_prompt_locked(SUIWiFiPopover *p) {
    p->promptActive = false;
    sui_wifi_secure_zero(p->promptSsid, sizeof(p->promptSsid));
    sui_wifi_secure_zero(p->promptBssid, sizeof(p->promptBssid));
    p->promptTitle[0] = '\0';
    p->errorMsg[0] = '\0';
    HSUITextFieldClear(&p->passwordField);
}

static void sui_wifi_append_ethernet_section_locked(SUIWiFiPopover *p, size_t *idxPtr) {
    size_t idx = *idxPtr;
    if (idx + 3u >= SUI_WIFI_MAX_ITEMS) {
        return;
    }

    p->items[idx].kind = HSUIControlKindSeparator;
    p->items[idx].itemId = 0;
    idx++;

    p->items[idx].kind = HSUIControlKindHeader;
    p->items[idx].itemId = SUI_WIFI_ITEM_ETHERNET_HEADER;
    p->items[idx].enabled = true;
    p->items[idx].label = "Ethernet";
    p->items[idx].secondaryText = p->snapshot.ethernet.active ? "Connected" : "Inactive";
    p->items[idx].symbolName = "network";
    idx++;

    if (p->snapshot.ethernet.active) {
        const char *ifn = p->snapshot.ethernet.ifName[0] ? p->snapshot.ethernet.ifName : "en0";
        const char *ip = p->snapshot.ethernet.ipv4[0] ? p->snapshot.ethernet.ipv4 : "No IP";
        snprintf(p->ethLabel, sizeof(p->ethLabel), "%s  %s", ifn, ip);
        if (p->snapshot.ethernet.dns[0] && strcmp(p->snapshot.ethernet.dns, "none") != 0) {
            snprintf(p->ethSecondary, sizeof(p->ethSecondary), "DNS %s", p->snapshot.ethernet.dns);
        } else {
            p->ethSecondary[0] = '\0';
        }
    } else {
        snprintf(p->ethLabel, sizeof(p->ethLabel), "No active Ethernet link");
        p->ethSecondary[0] = '\0';
    }

    if (p->snapshot.ethernet.active) {
        p->items[idx].kind = HSUIControlKindHeader;
        p->items[idx].itemId = SUI_WIFI_ITEM_ETHERNET_INFO;
        p->items[idx].enabled = true;
        p->items[idx].label = p->ethLabel;
        p->items[idx].secondaryText = p->ethSecondary[0] ? p->ethSecondary : NULL;
        p->items[idx].symbolName = "cable.connector";
    } else {
        p->items[idx].kind = HSUIControlKindMenuRow;
        p->items[idx].itemId = SUI_WIFI_ITEM_ETHERNET_INFO;
        p->items[idx].enabled = false;
        p->items[idx].label = p->ethLabel;
        p->items[idx].secondaryText = NULL;
        p->items[idx].symbolName = NULL;
    }
    idx++;

    *idxPtr = idx;
}

static void sui_wifi_build_items_locked(SUIWiFiPopover *p) {
    memset(p->items, 0, sizeof(p->items));
    memset(p->netSecuredFlags, 0, sizeof(p->netSecuredFlags));
    size_t idx = 0;

    /* Row 0: Wi-Fi power switch (covers WIFI_LABELS Box 1 local y=[14..32]). */
    p->items[idx].kind = HSUIControlKindSwitch;
    p->items[idx].itemId = SUI_WIFI_ITEM_POWER_SWITCH;
    p->items[idx].enabled = p->snapshot.hasHardware;
    p->items[idx].checked = (p->snapshot.hasHardware && p->snapshot.powerOn);
    p->items[idx].label = "Wi-Fi";
    p->items[idx].symbolName =
        sui_wifi_signal_symbol(p->snapshot.connected ? p->snapshot.connectedRssi : -55,
                               p->snapshot.powerOn, p->snapshot.hasHardware);
    idx++;

    /* Row 1: Divider */
    p->items[idx].kind = HSUIControlKindSeparator;
    p->items[idx].itemId = 0;
    idx++;

    /* Row 2: Active Wi-Fi status / Connected SSID (covers WIFI_LABELS Box 2 local y=[60..84]). */
    if (!p->snapshot.hasHardware) {
        p->items[idx].kind = HSUIControlKindHeader;
        p->items[idx].itemId = SUI_WIFI_ITEM_STATUS;
        p->items[idx].enabled = false;
        p->items[idx].label = "No wireless adapter";
        p->items[idx].symbolName = "wifi.slash";
        idx++;

        /* Clearly separated Ethernet section (Row 5 covers WIFI_LABELS Box 3 local y=[130..160]). */
        sui_wifi_append_ethernet_section_locked(p, &idx);
    } else if (!p->snapshot.powerOn) {
        p->items[idx].kind = HSUIControlKindHeader;
        p->items[idx].itemId = SUI_WIFI_ITEM_STATUS;
        p->items[idx].enabled = false;
        p->items[idx].label = "Wi-Fi is Off";
        p->items[idx].symbolName = "wifi.slash";
        idx++;

        sui_wifi_append_ethernet_section_locked(p, &idx);
    } else {
        /* Wi-Fi hardware present and powered on. */
        if (p->connecting && p->connectingSsid[0] != '\0') {
            snprintf(p->statusLabel, sizeof(p->statusLabel), "Joining %s...", p->connectingSsid);
            p->items[idx].kind = HSUIControlKindHeader;
            p->items[idx].itemId = SUI_WIFI_ITEM_STATUS;
            p->items[idx].enabled = true;
            p->items[idx].label = p->statusLabel;
            p->items[idx].symbolName = "wifi";
            idx++;
        } else if (p->snapshot.connected && p->snapshot.connectedSsid[0] != '\0') {
            snprintf(p->statusLabel, sizeof(p->statusLabel), "%s", p->snapshot.connectedSsid);
            if (p->snapshot.connectedRssi != 0) {
                snprintf(p->statusSecondary, sizeof(p->statusSecondary), "Disconnect");
            } else {
                snprintf(p->statusSecondary, sizeof(p->statusSecondary), "Disconnect");
            }
            p->items[idx].kind = HSUIControlKindMenuRow;
            p->items[idx].itemId = SUI_WIFI_ITEM_STATUS;
            p->items[idx].enabled = true;
            p->items[idx].checked = true;
            p->items[idx].label = p->statusLabel;
            p->items[idx].secondaryText = p->statusSecondary;
            p->netSecuredFlags[idx] = p->snapshot.connectedSecured;
            idx++;
        } else if (p->scanning) {
            p->items[idx].kind = HSUIControlKindHeader;
            p->items[idx].itemId = SUI_WIFI_ITEM_STATUS;
            p->items[idx].enabled = true;
            p->items[idx].label = "Searching...";
            p->items[idx].symbolName = "wifi";
            idx++;
        } else {
            p->items[idx].kind = HSUIControlKindHeader;
            p->items[idx].itemId = SUI_WIFI_ITEM_STATUS;
            p->items[idx].enabled = false;
            p->items[idx].label = "Not Connected";
            p->items[idx].symbolName = "wifi.exclamationmark";
            idx++;
        }

        /* Divider before either the inline password sheet or the scanned networks list. */
        p->items[idx].kind = HSUIControlKindSeparator;
        p->items[idx].itemId = 0;
        idx++;

        if (p->promptActive) {
            snprintf(p->promptTitle, sizeof(p->promptTitle), "Password for %s", p->promptSsid);
            p->items[idx].kind = HSUIControlKindTextField;
            p->items[idx].itemId = SUI_WIFI_ITEM_PASSWORD_FIELD;
            p->items[idx].enabled = !p->connecting;
            p->items[idx].label = p->promptTitle;
            p->items[idx].placeholder = "Enter password";
            p->items[idx].symbolName = "lock.fill";
            p->items[idx].textField = &p->passwordField;
            idx++;

            if (p->errorMsg[0] != '\0') {
                p->items[idx].kind = HSUIControlKindHeader;
                p->items[idx].itemId = SUI_WIFI_ITEM_PASSWORD_ERROR;
                p->items[idx].enabled = false;
                p->items[idx].label = p->errorMsg;
                idx++;
            }

            p->items[idx].kind = HSUIControlKindMenuRow;
            p->items[idx].itemId = SUI_WIFI_ITEM_PASSWORD_JOIN;
            p->items[idx].enabled = !p->connecting;
            p->items[idx].label = p->connecting ? "Joining..." : "Join";
            p->items[idx].symbolName = "checkmark";
            idx++;

            p->items[idx].kind = HSUIControlKindMenuRow;
            p->items[idx].itemId = SUI_WIFI_ITEM_PASSWORD_CANCEL;
            p->items[idx].enabled = true;
            p->items[idx].label = "Cancel";
            idx++;
        } else {
            p->items[idx].kind = HSUIControlKindHeader;
            p->items[idx].itemId = SUI_WIFI_ITEM_NETWORKS_HEADER;
            p->items[idx].enabled = true;
            p->items[idx].label = "Other Networks";
            p->items[idx].secondaryText = p->scanning ? "Scanning..." : NULL;
            idx++;

            if (p->errorMsg[0] != '\0' && idx + 4u < SUI_WIFI_MAX_ITEMS) {
                p->items[idx].kind = HSUIControlKindHeader;
                p->items[idx].itemId = SUI_WIFI_ITEM_JOIN_ERROR;
                p->items[idx].enabled = false;
                p->items[idx].label = p->errorMsg;
                p->items[idx].symbolName = "wifi.exclamationmark";
                idx++;
            }

            if (p->networkCount > 0) {
                for (size_t i = 0; i < p->networkCount && i < SUI_WIFI_MAX_NETWORKS &&
                                   idx + 4u < SUI_WIFI_MAX_ITEMS;
                     i++) {
                    const SUIWiFiNetworkEntry *ne = &p->networks[i];
                    snprintf(p->netLabels[i], sizeof(p->netLabels[i]), "%s", ne->ssid);
                    p->items[idx].kind = HSUIControlKindMenuRow;
                    p->items[idx].itemId = (int32_t)(SUI_WIFI_ITEM_NETWORK_BASE + i);
                    p->items[idx].enabled = !p->connecting;
                    p->items[idx].label = p->netLabels[i];
                    p->items[idx].symbolName = sui_wifi_signal_symbol(ne->rssi, true, true);
                    /* Reserve trailing secondary slot for lock badge only when secured. */
                    p->items[idx].secondaryText = ne->secured ? "   " : NULL;
                    p->netSecuredFlags[idx] = ne->secured;
                    idx++;
                }
            } else {
                p->items[idx].kind = HSUIControlKindMenuRow;
                p->items[idx].itemId = SUI_WIFI_ITEM_RESCAN;
                p->items[idx].enabled = !p->scanning;
                p->items[idx].label =
                    p->scanning ? "Searching for networks..." : "No Networks Found";
                p->items[idx].symbolName = "arrow.clockwise";
                idx++;
            }

            if (p->networkCount > 0 && idx + 4u < SUI_WIFI_MAX_ITEMS) {
                p->items[idx].kind = HSUIControlKindMenuRow;
                p->items[idx].itemId = SUI_WIFI_ITEM_RESCAN;
                p->items[idx].enabled = !p->scanning;
                p->items[idx].label = p->scanning ? "Scanning..." : "Rescan";
                p->items[idx].symbolName = "arrow.clockwise";
                idx++;
            }

            if (p->snapshot.ethernet.active) {
                sui_wifi_append_ethernet_section_locked(p, &idx);
            }
        }
    }

    /* Footer: Divider + Wi-Fi Settings... */
    if (idx + 2u <= SUI_WIFI_MAX_ITEMS) {
        p->items[idx].kind = HSUIControlKindSeparator;
        p->items[idx].itemId = 0;
        idx++;

        p->items[idx].kind = HSUIControlKindMenuRow;
        p->items[idx].itemId = SUI_WIFI_ITEM_SETTINGS;
        p->items[idx].enabled = true;
        p->items[idx].label = "Wi-Fi Settings...";
        p->items[idx].symbolName = "gearshape";
        idx++;
    }

    p->itemCount = idx;
}

static bool sui_wifi_recompute_layout_locked(SUIWiFiPopover *p, const HSUITheme *theme) {
    const HSUITheme *t =
        (theme && theme->valid) ? theme : (p->hasCachedTheme ? &p->cachedTheme : NULL);
    if (!t || !t->valid) {
        return false;
    }
    if (theme && theme->valid) {
        p->cachedTheme = *theme;
        p->hasCachedTheme = true;
    }
    sui_wifi_build_items_locked(p);
    bool ok = HSUIPopoverLayoutCompute(t, HM_SHELL_SURFACE_POPOVER, SUI_WIFI_POPOVER_WIDTH_PT,
                                       p->items, p->itemCount, &p->layout);
    if (ok && p->promptActive) {
        /* Keep keyboard focus pinned on the secure password text field while prompt is active. */
        int32_t tfIdx = -1;
        for (size_t i = 0; i < p->itemCount; i++) {
            if (p->items[i].itemId == SUI_WIFI_ITEM_PASSWORD_FIELD) {
                tfIdx = (int32_t)i;
                break;
            }
        }
        if (tfIdx >= 0 && p->controlsState.focusedIndex < 0) {
            p->controlsState.focusedIndex = tfIdx;
        }
    }
    return ok;
}

/* ==========================================================================
 * Asynchronous Background Operations (Strictly on scanQueue)
 * ========================================================================== */

static void sui_wifi_dispatch_refresh(SUIWiFiPopover *p, bool includeScan) {
    if (!p || !p->scanQueue) {
        return;
    }

    uint64_t gen = 0;
    pthread_mutex_lock(&p->mu);
    gen = p->openGeneration;
    bool openNow = p->isOpen;
    if (includeScan && openNow) {
        p->scanning = true;
    }
    pthread_mutex_unlock(&p->mu);

    dispatch_async(p->scanQueue, ^{
        SUIWiFiSnapshot snap;
        memset(&snap, 0, sizeof(snap));
        bool gotSnap = sui_wifi_be_query_snapshot(p, &snap);

        SUIWiFiNetworkEntry rawNets[32];
        size_t rawCount = 0;
        bool didScan = false;
        if (includeScan && gotSnap && snap.hasHardware && snap.powerOn) {
            /* Check if still open for the same generation before running expensive scan. */
            pthread_mutex_lock(&p->mu);
            bool stillOpen = (p->isOpen && p->openGeneration == gen);
            pthread_mutex_unlock(&p->mu);
            if (stillOpen) {
                rawCount = sui_wifi_be_scan_networks(p, rawNets, 32u);
                didScan = true;
            }
        }

        SUIPopoverHost *hostToRedraw = NULL;
        SUIWiFiSnapshot notifySnap;
        bool shouldNotify = false;
        pthread_mutex_lock(&p->mu);
        if (gotSnap) {
            p->snapshot = snap;
            notifySnap = snap;
            shouldNotify = true;
            if (!snap.hasHardware || !snap.powerOn) {
                p->networkCount = 0;
                p->hasCompletedScan = false;
                sui_wifi_clear_prompt_locked(p);
            }
        }
        if (didScan) {
            if (p->isOpen && p->openGeneration == gen) {
                p->networkCount = sui_wifi_dedup_and_sort(
                    rawNets, rawCount, snap.connected ? snap.connectedSsid : NULL, p->networks,
                    SUI_WIFI_MAX_NETWORKS);
                p->hasCompletedScan = true;
            }
        }
        if (p->openGeneration == gen) {
            p->scanning = false;
        }
        if (p->isOpen && p->host != NULL) {
            hostToRedraw = p->host;
        }
        pthread_mutex_unlock(&p->mu);

        if (shouldNotify) {
            sui_wifi_be_notify_state(p, &notifySnap);
        }
        if (hostToRedraw != NULL) {
            SUIPopoverHostRequestRedrawAsync(hostToRedraw);
        }
    });
}

static void sui_wifi_dispatch_set_power(SUIWiFiPopover *p, bool powerOn) {
    if (!p || !p->scanQueue) {
        return;
    }

    uint64_t gen = 0;
    pthread_mutex_lock(&p->mu);
    gen = p->openGeneration;
    p->snapshot.powerOn = powerOn;
    if (!powerOn) {
        p->snapshot.connected = false;
        p->snapshot.connectedSsid[0] = '\0';
        p->networkCount = 0;
        p->scanning = false;
        p->hasCompletedScan = false;
        sui_wifi_clear_prompt_locked(p);
    } else {
        p->errorMsg[0] = '\0';
        p->scanning = true;
    }
    SUIPopoverHost *hostNow = p->isOpen ? p->host : NULL;
    pthread_mutex_unlock(&p->mu);

    if (hostNow != NULL) {
        SUIPopoverHostRequestRedrawAsync(hostNow);
    }

    dispatch_async(p->scanQueue, ^{
        (void)sui_wifi_be_set_power(p, powerOn);

        SUIWiFiSnapshot snap;
        memset(&snap, 0, sizeof(snap));
        bool gotSnap = sui_wifi_be_query_snapshot(p, &snap);

        SUIWiFiNetworkEntry rawNets[32];
        size_t rawCount = 0;
        bool didScan = false;
        if (powerOn && gotSnap && snap.hasHardware && snap.powerOn) {
            pthread_mutex_lock(&p->mu);
            bool stillOpen = (p->isOpen && p->openGeneration == gen);
            pthread_mutex_unlock(&p->mu);
            if (stillOpen) {
                rawCount = sui_wifi_be_scan_networks(p, rawNets, 32u);
                didScan = true;
            }
        }

        SUIPopoverHost *hostToRedraw = NULL;
        pthread_mutex_lock(&p->mu);
        if (gotSnap) {
            p->snapshot = snap;
        }
        if (didScan && p->isOpen && p->openGeneration == gen) {
            p->networkCount = sui_wifi_dedup_and_sort(rawNets, rawCount,
                                                      snap.connected ? snap.connectedSsid : NULL,
                                                      p->networks, SUI_WIFI_MAX_NETWORKS);
            p->hasCompletedScan = true;
        } else if (!powerOn) {
            p->networkCount = 0;
        }
        p->scanning = false;
        if (p->isOpen && p->host != NULL) {
            hostToRedraw = p->host;
        }
        pthread_mutex_unlock(&p->mu);

        if (gotSnap) {
            sui_wifi_be_notify_state(p, &snap);
        }
        if (hostToRedraw != NULL) {
            SUIPopoverHostRequestRedrawAsync(hostToRedraw);
        }
    });
}

static void sui_wifi_dispatch_disassociate(SUIWiFiPopover *p) {
    if (!p || !p->scanQueue) {
        return;
    }
    uint64_t gen = 0;
    pthread_mutex_lock(&p->mu);
    gen = p->openGeneration;
    p->snapshot.connected = false;
    p->snapshot.connectedSsid[0] = '\0';
    p->snapshot.connectedRssi = 0;
    p->snapshot.connectedSecured = false;
    p->errorMsg[0] = '\0';
    SUIPopoverHost *hostNow = p->isOpen ? p->host : NULL;
    pthread_mutex_unlock(&p->mu);

    if (hostNow != NULL) {
        SUIPopoverHostRequestRedrawAsync(hostNow);
    }

    dispatch_async(p->scanQueue, ^{
        (void)sui_wifi_be_disassociate(p);
        SUIWiFiSnapshot snap;
        memset(&snap, 0, sizeof(snap));
        bool gotSnap = sui_wifi_be_query_snapshot(p, &snap);

        SUIWiFiNetworkEntry rawNets[32];
        size_t rawCount = 0;
        bool didScan = false;
        if (gotSnap && snap.hasHardware && snap.powerOn) {
            pthread_mutex_lock(&p->mu);
            bool stillOpen = (p->isOpen && p->openGeneration == gen);
            pthread_mutex_unlock(&p->mu);
            if (stillOpen) {
                rawCount = sui_wifi_be_scan_networks(p, rawNets, 32u);
                didScan = true;
            }
        }

        SUIPopoverHost *hostToRedraw = NULL;
        pthread_mutex_lock(&p->mu);
        if (gotSnap) {
            p->snapshot = snap;
        }
        if (didScan && p->isOpen && p->openGeneration == gen) {
            p->networkCount = sui_wifi_dedup_and_sort(rawNets, rawCount,
                                                      snap.connected ? snap.connectedSsid : NULL,
                                                      p->networks, SUI_WIFI_MAX_NETWORKS);
        }
        if (p->isOpen && p->host != NULL) {
            hostToRedraw = p->host;
        }
        pthread_mutex_unlock(&p->mu);

        if (gotSnap) {
            sui_wifi_be_notify_state(p, &snap);
        }
        if (hostToRedraw != NULL) {
            SUIPopoverHostRequestRedrawAsync(hostToRedraw);
        }
    });
}

static void sui_wifi_dispatch_associate(SUIWiFiPopover *p, const char *ssid, const char *bssid,
                                        const char *passwordPlain) {
    if (!p || !p->scanQueue || !ssid || ssid[0] == '\0') {
        return;
    }

    char *ssidCopy = strdup(ssid);
    char *bssidCopy = (bssid && bssid[0] != '\0') ? strdup(bssid) : NULL;
    size_t passLen = passwordPlain ? strlen(passwordPlain) : 0;
    char *passCopy = NULL;
    if (passLen > 0) {
        passCopy = (char *)malloc(passLen + 1u);
        if (!passCopy) {
            free(ssidCopy);
            free(bssidCopy);
            return;
        }
        memcpy(passCopy, passwordPlain, passLen + 1u);
    }

    uint64_t gen = 0;
    pthread_mutex_lock(&p->mu);
    gen = p->openGeneration;
    p->connecting = true;
    snprintf(p->connectingSsid, sizeof(p->connectingSsid), "%s", ssid);
    p->errorMsg[0] = '\0';
    /* Wipe the UI text field immediately after copying into the transient worker buffer. */
    HSUITextFieldClear(&p->passwordField);
    SUIPopoverHost *hostNow = p->isOpen ? p->host : NULL;
    pthread_mutex_unlock(&p->mu);

    if (hostNow != NULL) {
        SUIPopoverHostRequestRedrawAsync(hostNow);
    }

    dispatch_async(p->scanQueue, ^{
        char errBuf[96] = "";
        bool joined = sui_wifi_be_associate(p, ssidCopy ? ssidCopy : "", bssidCopy ? bssidCopy : "",
                                            passCopy, errBuf, sizeof(errBuf));
        /* Immediately zero-wipe transient password buffer before freeing (never logged). */
        if (passCopy) {
            sui_wifi_secure_zero(passCopy, passLen + 1u);
            free(passCopy);
        }
        free(ssidCopy);
        free(bssidCopy);

        SUIWiFiSnapshot snap;
        memset(&snap, 0, sizeof(snap));
        bool gotSnap = sui_wifi_be_query_snapshot(p, &snap);

        SUIWiFiNetworkEntry rawNets[32];
        size_t rawCount = 0;
        bool didScan = false;
        if (joined && gotSnap && snap.hasHardware && snap.powerOn) {
            pthread_mutex_lock(&p->mu);
            bool stillOpen = (p->isOpen && p->openGeneration == gen);
            pthread_mutex_unlock(&p->mu);
            if (stillOpen) {
                rawCount = sui_wifi_be_scan_networks(p, rawNets, 32u);
                didScan = true;
            }
        }

        SUIPopoverHost *hostToRedraw = NULL;
        pthread_mutex_lock(&p->mu);
        p->connecting = false;
        p->connectingSsid[0] = '\0';
        if (gotSnap) {
            p->snapshot = snap;
        }
        if (joined) {
            sui_wifi_clear_prompt_locked(p);
            if (didScan && p->isOpen && p->openGeneration == gen) {
                p->networkCount = sui_wifi_dedup_and_sort(
                    rawNets, rawCount, snap.connected ? snap.connectedSsid : NULL, p->networks,
                    SUI_WIFI_MAX_NETWORKS);
            }
        } else {
            snprintf(p->errorMsg, sizeof(p->errorMsg), "%s",
                     errBuf[0] ? errBuf : "Could not join network");
        }
        if (p->isOpen && p->host != NULL) {
            hostToRedraw = p->host;
        }
        pthread_mutex_unlock(&p->mu);

        if (gotSnap) {
            sui_wifi_be_notify_state(p, &snap);
        }
        if (hostToRedraw != NULL) {
            SUIPopoverHostRequestRedrawAsync(hostToRedraw);
        }
    });
}

/* ==========================================================================
 * Event Dispatch (Controls -> Actions)
 * ========================================================================== */

static bool sui_wifi_apply_control_event(SUIWiFiPopover *p, const HSUIControlEvent *ev) {
    if (!p || !ev || ev->kind == HSUIControlEventNone) {
        return false;
    }

    if (ev->kind == HSUIControlEventSwitchToggled && ev->itemId == SUI_WIFI_ITEM_POWER_SWITCH) {
        sui_wifi_dispatch_set_power(p, ev->boolValue);
        return true;
    }

    if (ev->kind == HSUIControlEventTextFieldSubmit && ev->itemId == SUI_WIFI_ITEM_PASSWORD_FIELD) {
        char ssid[64] = "";
        char bssid[24] = "";
        char passStack[SUI_WIFI_MAX_PASSWORD_BYTES + 1u];
        bool hasPass = false;
        bool active = false;
        pthread_mutex_lock(&p->mu);
        active = p->promptActive && !p->connecting;
        if (active) {
            const char *txt = HSUITextFieldGetText(&p->passwordField);
            if (txt && txt[0] != '\0') {
                snprintf(ssid, sizeof(ssid), "%s", p->promptSsid);
                snprintf(bssid, sizeof(bssid), "%s", p->promptBssid);
                snprintf(passStack, sizeof(passStack), "%s", txt);
                hasPass = true;
            } else {
                snprintf(p->errorMsg, sizeof(p->errorMsg), "Enter a password");
            }
        }
        pthread_mutex_unlock(&p->mu);
        if (hasPass) {
            sui_wifi_dispatch_associate(p, ssid, bssid, passStack);
            sui_wifi_secure_zero(passStack, sizeof(passStack));
        } else if (active) {
            sui_wifi_secure_zero(passStack, sizeof(passStack));
            if (p->host) {
                (void)SUIPopoverHostRedraw(p->host);
            }
        }
        return true;
    }

    if (ev->kind == HSUIControlEventTextFieldCancel && ev->itemId == SUI_WIFI_ITEM_PASSWORD_FIELD) {
        pthread_mutex_lock(&p->mu);
        sui_wifi_clear_prompt_locked(p);
        p->controlsState.focusedIndex = -1;
        pthread_mutex_unlock(&p->mu);
        if (p->host) {
            (void)SUIPopoverHostRedraw(p->host);
        }
        return true;
    }

    if (ev->kind == HSUIControlEventTextFieldChanged || ev->kind == HSUIControlEventFocusChanged) {
        if (p->host) {
            (void)SUIPopoverHostRedraw(p->host);
        }
        return true;
    }

    if (ev->kind == HSUIControlEventMenuRowActivated) {
        if (ev->itemId == SUI_WIFI_ITEM_STATUS) {
            sui_wifi_dispatch_disassociate(p);
            return true;
        }
        if (ev->itemId == SUI_WIFI_ITEM_RESCAN) {
            pthread_mutex_lock(&p->mu);
            p->errorMsg[0] = '\0';
            pthread_mutex_unlock(&p->mu);
            sui_wifi_dispatch_refresh(p, true);
            return true;
        }
        if (ev->itemId == SUI_WIFI_ITEM_PASSWORD_JOIN) {
            HSUIControlEvent submitEv;
            memset(&submitEv, 0, sizeof(submitEv));
            submitEv.kind = HSUIControlEventTextFieldSubmit;
            submitEv.itemId = SUI_WIFI_ITEM_PASSWORD_FIELD;
            return sui_wifi_apply_control_event(p, &submitEv);
        }
        if (ev->itemId == SUI_WIFI_ITEM_PASSWORD_CANCEL) {
            pthread_mutex_lock(&p->mu);
            sui_wifi_clear_prompt_locked(p);
            p->controlsState.focusedIndex = -1;
            pthread_mutex_unlock(&p->mu);
            if (p->host) {
                (void)SUIPopoverHostRedraw(p->host);
            }
            return true;
        }
        if (ev->itemId == SUI_WIFI_ITEM_SETTINGS) {
            SUIPopoverHost *hostToClose = p->host;
            dispatch_async(p->scanQueue, ^{
                sui_wifi_be_open_settings(p);
            });
            if (hostToClose) {
                SUIPopoverHostClose(hostToClose);
            }
            return true;
        }
        if (ev->itemId >= SUI_WIFI_ITEM_NETWORK_BASE &&
            ev->itemId < (int32_t)(SUI_WIFI_ITEM_NETWORK_BASE + SUI_WIFI_MAX_NETWORKS)) {
            size_t netIdx = (size_t)(ev->itemId - SUI_WIFI_ITEM_NETWORK_BASE);
            SUIWiFiNetworkEntry entry;
            bool found = false;
            pthread_mutex_lock(&p->mu);
            if (netIdx < p->networkCount) {
                entry = p->networks[netIdx];
                found = true;
                if (entry.secured) {
                    sui_wifi_clear_prompt_locked(p);
                    p->promptActive = true;
                    snprintf(p->promptSsid, sizeof(p->promptSsid), "%s", entry.ssid);
                    snprintf(p->promptBssid, sizeof(p->promptBssid), "%s", entry.bssid);
                    p->controlsState.focusedIndex = -1;
                    p->controlsState.hoveredIndex = -1;
                    (void)sui_wifi_recompute_layout_locked(p, NULL);
                }
            }
            pthread_mutex_unlock(&p->mu);

            if (found) {
                if (entry.secured) {
                    if (p->host) {
                        (void)SUIPopoverHostRedraw(p->host);
                    }
                } else {
                    sui_wifi_dispatch_associate(p, entry.ssid, entry.bssid, NULL);
                }
                return true;
            }
        }
    }

    return false;
}

/* ==========================================================================
 * SUIPopoverProvider Callbacks
 * ========================================================================== */

static void sui_wifi_on_open(void *ctx, SUIPopoverHost *host) {
    SUIWiFiPopover *p = (SUIWiFiPopover *)ctx;
    if (!p) {
        return;
    }

    pthread_mutex_lock(&p->mu);
    p->host = host;
    p->isOpen = true;
    p->openGeneration++;
    HSUIControlsStateInit(&p->controlsState);
    sui_wifi_clear_prompt_locked(p);
    pthread_mutex_unlock(&p->mu);

    /* Never scan or call CoreWLAN synchronously on the UI/HID thread! */
    sui_wifi_dispatch_refresh(p, true);
}

static void sui_wifi_on_close(void *ctx) {
    SUIWiFiPopover *p = (SUIWiFiPopover *)ctx;
    if (!p) {
        return;
    }
    pthread_mutex_lock(&p->mu);
    p->isOpen = false;
    p->openGeneration++;
    p->scanning = false;
    p->connecting = false;
    p->connectingSsid[0] = '\0';
    sui_wifi_clear_prompt_locked(p);
    HSUIControlsStateInit(&p->controlsState);
    pthread_mutex_unlock(&p->mu);
}

static void sui_wifi_measure(void *ctx, const HSUITheme *theme, int *outWidthPt, int *outHeightPt) {
    SUIWiFiPopover *p = (SUIWiFiPopover *)ctx;
    if (!p) {
        return;
    }
    pthread_mutex_lock(&p->mu);
    bool ok = sui_wifi_recompute_layout_locked(p, theme);
    int w = (int)llround(SUI_WIFI_POPOVER_WIDTH_PT);
    int h = ok ? (int)ceil(p->layout.totalHeightPt) : 205;
    pthread_mutex_unlock(&p->mu);

    if (outWidthPt) {
        *outWidthPt = w;
    }
    if (outHeightPt) {
        *outHeightPt = h;
    }
}

static void sui_wifi_draw(void *ctx, HSUICanvas *canvas, const HSUITheme *theme, int widthPt,
                          int heightPt) {
    SUIWiFiPopover *p = (SUIWiFiPopover *)ctx;
    if (!p || !canvas || !theme || !theme->valid) {
        return;
    }
    (void)widthPt;
    (void)heightPt;

    pthread_mutex_lock(&p->mu);
    if (sui_wifi_recompute_layout_locked(p, theme)) {
        (void)HSUIControlsDraw(canvas, theme, p->items, &p->layout, &p->controlsState);

        /* Draw crisp trailing lock.fill badge strictly for secured network rows. */
        double capPt = (theme->metrics.captionFontSize > 0.0) ? theme->metrics.captionFontSize
                                                              : HM_FONT_CAPTION_PT;
        for (size_t i = 0; i < p->layout.itemCount && i < SUI_WIFI_MAX_ITEMS; i++) {
            if (!p->netSecuredFlags[i]) {
                continue;
            }
            if (p->items[i].itemId < SUI_WIFI_ITEM_NETWORK_BASE) {
                continue;
            }
            const HSUILayoutItem *li = &p->layout.items[i];
            if (li->secondaryRectPt.width <= 0.0) {
                continue;
            }
            bool highlighted = ((int32_t)i == p->controlsState.hoveredIndex ||
                                (int32_t)i == p->controlsState.focusedIndex) &&
                               p->items[i].enabled;
            HSUIColor lockCol =
                highlighted
                    ? HSUIThemeContrastingInk(theme, theme->palette.selectedContentBackground)
                    : theme->palette.secondaryLabel;
            double lockCx = li->secondaryRectPt.x + li->secondaryRectPt.width - capPt * 0.6;
            double lockCy = li->secondaryRectPt.y + li->secondaryRectPt.height * 0.5;
            (void)HSUICanvasDrawSymbol(canvas, lockCx, lockCy, "lock.fill", capPt, lockCol);
        }
    }
    pthread_mutex_unlock(&p->mu);
}

static bool sui_wifi_pointer_down(void *ctx, double lx, double ly, bool *outCaptured) {
    SUIWiFiPopover *p = (SUIWiFiPopover *)ctx;
    if (!p) {
        return false;
    }
    if (outCaptured) {
        *outCaptured = false;
    }

    HSUIControlEvent ev;
    memset(&ev, 0, sizeof(ev));
    bool handled = false;
    bool captured = false;

    pthread_mutex_lock(&p->mu);
    if (p->layout.valid) {
        handled = HSUIControlsHandlePointerDown(&p->layout, p->items, &p->controlsState,
                                                (HSUIPointPt){lx, ly}, &ev);
        captured = (p->controlsState.capturedIndex >= 0);
    }
    pthread_mutex_unlock(&p->mu);

    if (outCaptured) {
        *outCaptured = captured;
    }
    if (ev.kind != HSUIControlEventNone) {
        (void)sui_wifi_apply_control_event(p, &ev);
    } else if (handled && p->host) {
        (void)SUIPopoverHostRedraw(p->host);
    }
    return handled;
}

static bool sui_wifi_pointer_move(void *ctx, double lx, double ly, bool dragging) {
    SUIWiFiPopover *p = (SUIWiFiPopover *)ctx;
    if (!p) {
        return false;
    }
    (void)dragging;

    HSUIControlEvent ev;
    memset(&ev, 0, sizeof(ev));
    bool changed = false;

    pthread_mutex_lock(&p->mu);
    if (p->layout.valid) {
        int32_t prevHover = p->controlsState.hoveredIndex;
        changed = HSUIControlsHandlePointerMove(&p->layout, p->items, &p->controlsState,
                                                (HSUIPointPt){lx, ly}, &ev);
        if (p->controlsState.hoveredIndex != prevHover) {
            changed = true;
        }
    }
    pthread_mutex_unlock(&p->mu);

    if (ev.kind != HSUIControlEventNone) {
        (void)sui_wifi_apply_control_event(p, &ev);
        return true;
    }
    if (changed && p->host) {
        (void)SUIPopoverHostRedraw(p->host);
    }
    return changed;
}

static bool sui_wifi_pointer_up(void *ctx, double lx, double ly) {
    SUIWiFiPopover *p = (SUIWiFiPopover *)ctx;
    if (!p) {
        return false;
    }

    HSUIControlEvent ev;
    memset(&ev, 0, sizeof(ev));
    bool handled = false;

    pthread_mutex_lock(&p->mu);
    if (p->layout.valid) {
        handled = HSUIControlsHandlePointerUp(&p->layout, p->items, &p->controlsState,
                                              (HSUIPointPt){lx, ly}, &ev);
    }
    pthread_mutex_unlock(&p->mu);

    if (ev.kind != HSUIControlEventNone) {
        (void)sui_wifi_apply_control_event(p, &ev);
        return true;
    }
    if (handled && p->host) {
        (void)SUIPopoverHostRedraw(p->host);
    }
    return handled;
}

static HSUIKeyCode sui_wifi_map_hid_key(uint32_t hidUsage) {
    switch (hidUsage) {
    case 0x28: /* Return */
    case 0x58: /* Keypad Enter */
        return HSUIKeyReturn;
    case 0x29: /* Escape */
        return HSUIKeyEscape;
    case 0x2A: /* Backspace */
        return HSUIKeyBackspace;
    case 0x2B: /* Tab */
        return HSUIKeyTab;
    case 0x2C: /* Space */
        return HSUIKeySpace;
    case 0x4A: /* Home */
        return HSUIKeyHome;
    case 0x4C: /* Forward Delete */
        return HSUIKeyDelete;
    case 0x4D: /* End */
        return HSUIKeyEnd;
    case 0x4F: /* Right */
        return HSUIKeyRight;
    case 0x50: /* Left */
        return HSUIKeyLeft;
    case 0x51: /* Down */
        return HSUIKeyDown;
    case 0x52: /* Up */
        return HSUIKeyUp;
    default:
        return HSUIKeyNone;
    }
}

static bool sui_wifi_key_down(void *ctx, uint32_t hidUsage, uint32_t modifiers) {
    SUIWiFiPopover *p = (SUIWiFiPopover *)ctx;
    if (!p) {
        return false;
    }
    (void)modifiers;

    HSUIKeyCode key = sui_wifi_map_hid_key(hidUsage);
    if (key == HSUIKeyNone) {
        return false;
    }

    HSUIControlEvent ev;
    memset(&ev, 0, sizeof(ev));
    bool handled = false;
    bool promptWasActive = false;

    pthread_mutex_lock(&p->mu);
    promptWasActive = p->promptActive;
    if (p->layout.valid) {
        if (p->promptActive && p->controlsState.focusedIndex < 0) {
            for (size_t i = 0; i < p->itemCount; i++) {
                if (p->items[i].itemId == SUI_WIFI_ITEM_PASSWORD_FIELD) {
                    p->controlsState.focusedIndex = (int32_t)i;
                    break;
                }
            }
        }
        handled = HSUIControlsHandleKeyDown(&p->layout, p->items, &p->controlsState, key, &ev);
    }
    pthread_mutex_unlock(&p->mu);

    if (ev.kind == HSUIControlEventDismissRequested) {
        if (promptWasActive) {
            HSUIControlEvent cancelEv;
            memset(&cancelEv, 0, sizeof(cancelEv));
            cancelEv.kind = HSUIControlEventTextFieldCancel;
            cancelEv.itemId = SUI_WIFI_ITEM_PASSWORD_FIELD;
            return sui_wifi_apply_control_event(p, &cancelEv);
        }
        return false; /* Let SUIPopoverHost / SystemUIServer dismiss the popover on Esc. */
    }

    if (ev.kind != HSUIControlEventNone) {
        return sui_wifi_apply_control_event(p, &ev);
    }
    if (handled && p->host) {
        (void)SUIPopoverHostRedraw(p->host);
    }
    return handled;
}

static bool sui_wifi_text_input(void *ctx, const char *utf8) {
    SUIWiFiPopover *p = (SUIWiFiPopover *)ctx;
    if (!p || !utf8 || utf8[0] == '\0') {
        return false;
    }

    HSUIControlEvent ev;
    memset(&ev, 0, sizeof(ev));
    bool handled = false;

    pthread_mutex_lock(&p->mu);
    if (p->promptActive && p->layout.valid) {
        if (p->controlsState.focusedIndex < 0) {
            for (size_t i = 0; i < p->itemCount; i++) {
                if (p->items[i].itemId == SUI_WIFI_ITEM_PASSWORD_FIELD) {
                    p->controlsState.focusedIndex = (int32_t)i;
                    break;
                }
            }
        }
        handled = HSUIControlsHandleTextInput(&p->layout, p->items, &p->controlsState, utf8,
                                              strlen(utf8), &ev);
    }
    pthread_mutex_unlock(&p->mu);

    if (ev.kind != HSUIControlEventNone) {
        (void)sui_wifi_apply_control_event(p, &ev);
    } else if (handled && p->host) {
        (void)SUIPopoverHostRedraw(p->host);
    }
    return handled;
}

static void sui_wifi_theme_changed(void *ctx, const HSUITheme *theme) {
    SUIWiFiPopover *p = (SUIWiFiPopover *)ctx;
    if (!p || !theme || !theme->valid) {
        return;
    }
    pthread_mutex_lock(&p->mu);
    p->cachedTheme = *theme;
    p->hasCachedTheme = true;
    (void)sui_wifi_recompute_layout_locked(p, theme);
    pthread_mutex_unlock(&p->mu);
}

/* ==========================================================================
 * Public Lifecycle & Inspection API
 * ========================================================================== */

SUIWiFiPopover *SUIWiFiPopoverCreate(const SUIWiFiPopoverConfig *config) {
    SUIWiFiPopover *p = (SUIWiFiPopover *)calloc(1, sizeof(*p));
    if (!p) {
        return NULL;
    }
    pthread_mutex_init(&p->mu, NULL);
    HSUIControlsStateInit(&p->controlsState);

    if (config && config->backend) {
        p->backend = *config->backend;
        p->hasCustomBackend = true;
    }
    if (config && config->scanQueue) {
        p->scanQueue = config->scanQueue;
        dispatch_retain(p->scanQueue);
        p->ownsScanQueue = false;
    } else {
        p->scanQueue = dispatch_queue_create("com.edenos.sui.wifi-scan", DISPATCH_QUEUE_SERIAL);
        p->ownsScanQueue = true;
    }

    if (!HSUITextFieldInit(&p->passwordField, true, SUI_WIFI_MAX_PASSWORD_BYTES,
                           config ? config->textFieldAllocator : NULL)) {
        if (p->scanQueue) {
            dispatch_release(p->scanQueue);
        }
        pthread_mutex_destroy(&p->mu);
        free(p);
        return NULL;
    }

    if (config && config->initialSnapshot) {
        p->snapshot = *config->initialSnapshot;
    } else {
        snprintf(p->snapshot.ethernet.ifName, sizeof(p->snapshot.ethernet.ifName), "en0");
        snprintf(p->snapshot.ethernet.ipv4, sizeof(p->snapshot.ethernet.ipv4), "No IP");
        snprintf(p->snapshot.ethernet.dns, sizeof(p->snapshot.ethernet.dns), "none");
    }

    return p;
}

void SUIWiFiPopoverDestroy(SUIWiFiPopover *popover) {
    if (!popover) {
        return;
    }
    pthread_mutex_lock(&popover->mu);
    popover->isOpen = false;
    popover->host = NULL;
    popover->openGeneration++;
    pthread_mutex_unlock(&popover->mu);

    SUIWiFiPopoverDrainAsyncWork(popover);

#if !defined(HSUI_HOST_TEST)
    if (popover->scannedCWNetworks != nil) {
        [popover->scannedCWNetworks release];
        popover->scannedCWNetworks = nil;
    }
#endif

    pthread_mutex_lock(&popover->mu);
    sui_wifi_clear_prompt_locked(popover);
    HSUITextFieldDestroy(&popover->passwordField);
    pthread_mutex_unlock(&popover->mu);

    if (popover->scanQueue) {
        dispatch_release(popover->scanQueue);
        popover->scanQueue = NULL;
    }
    pthread_mutex_destroy(&popover->mu);
    free(popover);
}

SUIPopoverProvider SUIWiFiPopoverMakeProvider(SUIWiFiPopover *popover) {
    SUIPopoverProvider prov;
    memset(&prov, 0, sizeof(prov));
    prov.ctx = popover;
    prov.onOpen = sui_wifi_on_open;
    prov.onClose = sui_wifi_on_close;
    prov.measure = sui_wifi_measure;
    prov.draw = sui_wifi_draw;
    prov.pointerDown = sui_wifi_pointer_down;
    prov.pointerMove = sui_wifi_pointer_move;
    prov.pointerUp = sui_wifi_pointer_up;
    prov.keyDown = sui_wifi_key_down;
    prov.textInput = sui_wifi_text_input;
    prov.themeChanged = sui_wifi_theme_changed;
    return prov;
}

void SUIWiFiPopoverTriggerRefreshAsync(SUIWiFiPopover *popover, bool includeScan) {
    sui_wifi_dispatch_refresh(popover, includeScan);
}

void SUIWiFiPopoverDrainAsyncWork(SUIWiFiPopover *popover) {
    if (!popover || !popover->scanQueue) {
        return;
    }
    dispatch_sync(popover->scanQueue, ^{
                  });
}

bool SUIWiFiPopoverGetSnapshot(const SUIWiFiPopover *popover, SUIWiFiSnapshot *outSnapshot) {
    if (!popover || !outSnapshot) {
        return false;
    }
    SUIWiFiPopover *p = (SUIWiFiPopover *)popover;
    pthread_mutex_lock(&p->mu);
    *outSnapshot = p->snapshot;
    pthread_mutex_unlock(&p->mu);
    return true;
}

bool SUIWiFiPopoverIsScanning(const SUIWiFiPopover *popover) {
    if (!popover) {
        return false;
    }
    SUIWiFiPopover *p = (SUIWiFiPopover *)popover;
    pthread_mutex_lock(&p->mu);
    bool v = p->scanning;
    pthread_mutex_unlock(&p->mu);
    return v;
}

bool SUIWiFiPopoverIsConnecting(const SUIWiFiPopover *popover) {
    if (!popover) {
        return false;
    }
    SUIWiFiPopover *p = (SUIWiFiPopover *)popover;
    pthread_mutex_lock(&p->mu);
    bool v = p->connecting;
    pthread_mutex_unlock(&p->mu);
    return v;
}

bool SUIWiFiPopoverIsPasswordPromptOpen(const SUIWiFiPopover *popover, char *outSsid,
                                        size_t ssidSz) {
    if (!popover) {
        return false;
    }
    SUIWiFiPopover *p = (SUIWiFiPopover *)popover;
    pthread_mutex_lock(&p->mu);
    bool open = p->promptActive;
    if (open && outSsid && ssidSz > 0) {
        snprintf(outSsid, ssidSz, "%s", p->promptSsid);
    }
    pthread_mutex_unlock(&p->mu);
    return open;
}

bool SUIWiFiPopoverGetErrorMessage(const SUIWiFiPopover *popover, char *outBuf, size_t bufSz) {
    if (!popover) {
        return false;
    }
    SUIWiFiPopover *p = (SUIWiFiPopover *)popover;
    pthread_mutex_lock(&p->mu);
    bool hasErr = (p->errorMsg[0] != '\0');
    if (outBuf && bufSz > 0) {
        snprintf(outBuf, bufSz, "%s", hasErr ? p->errorMsg : "");
    }
    pthread_mutex_unlock(&p->mu);
    return hasErr;
}

size_t SUIWiFiPopoverGetNetworkCount(const SUIWiFiPopover *popover) {
    if (!popover) {
        return 0;
    }
    SUIWiFiPopover *p = (SUIWiFiPopover *)popover;
    pthread_mutex_lock(&p->mu);
    size_t n = p->networkCount;
    pthread_mutex_unlock(&p->mu);
    return n;
}

bool SUIWiFiPopoverGetNetwork(const SUIWiFiPopover *popover, size_t index,
                              SUIWiFiNetworkEntry *outEntry) {
    if (!popover || !outEntry) {
        return false;
    }
    SUIWiFiPopover *p = (SUIWiFiPopover *)popover;
    pthread_mutex_lock(&p->mu);
    bool ok = (index < p->networkCount);
    if (ok) {
        *outEntry = p->networks[index];
    }
    pthread_mutex_unlock(&p->mu);
    return ok;
}

bool SUIWiFiPopoverGetLastLayout(const SUIWiFiPopover *popover, HSUILayoutResult *outLayout) {
    if (!popover || !outLayout) {
        return false;
    }
    SUIWiFiPopover *p = (SUIWiFiPopover *)popover;
    pthread_mutex_lock(&p->mu);
    bool ok = p->layout.valid;
    if (ok) {
        *outLayout = p->layout;
    }
    pthread_mutex_unlock(&p->mu);
    return ok;
}
