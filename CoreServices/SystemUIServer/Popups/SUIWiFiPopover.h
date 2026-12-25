/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef SUI_WIFI_POPOVER_H
#define SUI_WIFI_POPOVER_H

#include "SUIPopoverHost.h"

#include <HarmonyShellUI/HSUIControls.h>
#include <dispatch/dispatch.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SUI_WIFI_POPOVER_WIDTH_PT 268.0
#define SUI_WIFI_MAX_NETWORKS 8u

typedef enum SUIWiFiItemId {
    SUI_WIFI_ITEM_POWER_SWITCH = 1,
    SUI_WIFI_ITEM_STATUS = 2,
    SUI_WIFI_ITEM_NETWORKS_HEADER = 3,
    SUI_WIFI_ITEM_RESCAN = 4,
    SUI_WIFI_ITEM_NETWORK_BASE = 100,
    SUI_WIFI_ITEM_PASSWORD_FIELD = 200,
    SUI_WIFI_ITEM_PASSWORD_JOIN = 201,
    SUI_WIFI_ITEM_PASSWORD_CANCEL = 202,
    SUI_WIFI_ITEM_PASSWORD_ERROR = 203,
    SUI_WIFI_ITEM_JOIN_ERROR = 204,
    SUI_WIFI_ITEM_ETHERNET_HEADER = 300,
    SUI_WIFI_ITEM_ETHERNET_INFO = 301,
    SUI_WIFI_ITEM_SETTINGS = 400
} SUIWiFiItemId;

typedef struct SUIWiFiNetworkEntry {
    char ssid[64];
    char bssid[24];
    int rssi;
    int security; /* 0 == kCWSecurityNone */
    bool secured;
    bool connected;
} SUIWiFiNetworkEntry;

typedef struct SUIWiFiEthernetInfo {
    bool active;
    char ifName[16];
    char ipv4[32];
    char dns[64];
} SUIWiFiEthernetInfo;

typedef struct SUIWiFiSnapshot {
    bool hasHardware;
    bool powerOn;
    bool connected;
    char connectedSsid[64];
    int connectedRssi;
    bool connectedSecured;
    char wifiIpv4[32];
    SUIWiFiEthernetInfo ethernet;
} SUIWiFiSnapshot;

/*
 * Injectable Wi-Fi / network backend vtable. NULL fields fall back to the live
 * CoreWLAN (CWWiFiClient / CWInterface / CWNetwork) and POSIX getifaddrs
 * implementation on EdenOS. Every backend function is invoked strictly on
 * SUIWiFiPopover's background scanQueue -- NEVER on the UI or HID thread.
 */
typedef struct SUIWiFiBackendOps {
    void *ctx;
    bool (*querySnapshot)(void *ctx, SUIWiFiSnapshot *outSnapshot);
    size_t (*scanNetworks)(void *ctx, SUIWiFiNetworkEntry *outNetworks, size_t maxNetworks);
    bool (*setPower)(void *ctx, bool powerOn);
    bool (*associate)(void *ctx, const char *ssid, const char *bssid, const char *password,
                      char *outErrBuf, size_t errBufSz);
    bool (*disassociate)(void *ctx);
    void (*openWiFiSettings)(void *ctx);
    void (*onStateChanged)(void *ctx, const SUIWiFiSnapshot *snapshot);
} SUIWiFiBackendOps;

typedef struct SUIWiFiPopoverConfig {
    const SUIWiFiBackendOps *backend;                 /* NULL = live CoreWLAN backend */
    dispatch_queue_t scanQueue;                       /* NULL = private serial queue */
    const HSUITextFieldAllocator *textFieldAllocator; /* NULL = standard allocator */
    const SUIWiFiSnapshot *initialSnapshot;           /* Optional initial cached state */
} SUIWiFiPopoverConfig;

typedef struct SUIWiFiPopover SUIWiFiPopover;

SUIWiFiPopover *SUIWiFiPopoverCreate(const SUIWiFiPopoverConfig *config);
void SUIWiFiPopoverDestroy(SUIWiFiPopover *popover);

/* Build the SUIPopoverProvider struct for SUIPopoverHostRegister(). */
SUIPopoverProvider SUIWiFiPopoverMakeProvider(SUIWiFiPopover *popover);

/*
 * Trigger an asynchronous status refresh (and optional Wi-Fi scan when open) on
 * the background queue. Never blocks the calling thread.
 */
void SUIWiFiPopoverTriggerRefreshAsync(SUIWiFiPopover *popover, bool includeScan);

/* Wait for all queued background CoreWLAN/network work to finish (shutdown & tests). */
void SUIWiFiPopoverDrainAsyncWork(SUIWiFiPopover *popover);

/* State & layout inspection (for host unit tests and offscreen render harness). */
bool SUIWiFiPopoverGetSnapshot(const SUIWiFiPopover *popover, SUIWiFiSnapshot *outSnapshot);
bool SUIWiFiPopoverIsScanning(const SUIWiFiPopover *popover);
bool SUIWiFiPopoverIsConnecting(const SUIWiFiPopover *popover);
bool SUIWiFiPopoverIsPasswordPromptOpen(const SUIWiFiPopover *popover, char *outSsid,
                                        size_t ssidSz);
bool SUIWiFiPopoverGetErrorMessage(const SUIWiFiPopover *popover, char *outBuf, size_t bufSz);
size_t SUIWiFiPopoverGetNetworkCount(const SUIWiFiPopover *popover);
bool SUIWiFiPopoverGetNetwork(const SUIWiFiPopover *popover, size_t index,
                              SUIWiFiNetworkEntry *outEntry);
bool SUIWiFiPopoverGetLastLayout(const SUIWiFiPopover *popover, HSUILayoutResult *outLayout);

#ifdef __cplusplus
}
#endif

#endif /* SUI_WIFI_POPOVER_H */
