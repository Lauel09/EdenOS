<!-- SPDX-License-Identifier: MPL-2.0 -->
# Wireless (Wi-Fi WPA3-SAE), Bluetooth (`IOBluetooth`/`CoreBluetooth`/A2DP), & Camera/USB Peripherals (`UVC`/`CoreMediaIO`/`AVCaptureDevice`) Architecture for EdenOS (Dual-Arch `arm64` + `amd64`)

**Track:** Research Track #18 (Read-Only Engineering Blueprint)
**Status:** Architecture & Dependency Sign-Off Ready (`P8-PERIPH-1` .. `P8-PERIPH-5`)
**Target Architectures:** Dual-Arch `arm64` (HVF / bare-metal Apple/ARM64 UEFI) + `amd64` (TCG / KVM / bare-metal x86_64 UEFI)
**License Policy:** 100% Strictly Permissive (`MIT` / `BSD-2-Clause` / `BSD-3-Clause` / `Apache-2.0` / `ISC` / `MPL-2.0` / `0BSD`) — **ZERO GPL/AGPL**, **ZERO non-commercial-only licenses**, **ZERO duplicate vendoring** of `Libraries/` or `contrib/`.

---

## Executive Summary

For EdenOS to operate as a real daily-driver macOS-compatible operating system on bare-metal laptops and desktops — supporting WPA3-SAE Wi-Fi networks, Bluetooth keyboards/mice/headphones (BLE + Classic + A2DP/HFP/LE Audio), USB webcams (`UVC 1.1/1.5`), USB DACs/microphones (`UAC2`), and video conferencing in unmodified WebKit/Electron/Chromium WebRTC apps — three coupled peripheral subsystems must be upgraded from their current Layer 6 bring-up scaffolding to production, upstream-first architectures:

1. **Modern Wi-Fi (`IO80211Family` + `wpa_supplicant 2.12` + `airportd` + `CoreWLAN`):** Today's `IO80211Family` drops all TX data frames (`IO80211Controller.cpp:150-171`), is omitted from `Kernel/Extensions/Makefile`, simulates WPA3-SAE using `PBKDF2-SHA1` (`IO80211VirtualRadio.cpp:481-484`), and stores profiles in plaintext `/var/db/airportd-profiles.conf` (`airportd/main.c:121-128`). We replace the hand-rolled supplicant with **`wpa_supplicant 2.12`** (`BSD-3-Clause`) linked directly against EdenOS's existing **OpenSSL 3.5 LTS** (`P8-NET-1`, zero duplicate crypto), wire `airportd` to `configd` (`P8-NET-2`) + `securityd` Keychain (`P8-NET-1`), port **OpenBSD `iwx`/`iwm`/`qwx`** (`ISC`) behind `IO80211Controller` for bare-metal Intel/Qualcomm PCIe Wi-Fi, and upgrade `IO80211VirtualRadio` into a dual-peer `hwsim`-style virtual AP for real WPA3-SAE Dragonfly + CCMP/GCMP + IPv4 CI verification.
2. **Bluetooth Classic + BLE + Audio (`EdenBTUSB` + `bluetoothd` + `NimBLE 1.10.0` + `CoreBluetooth`/`IOBluetooth` + `AudioServerPlugIn`):** EdenOS currently has **zero** Bluetooth kernel, daemon, or framework code. We hard-reject `BlueZ` (`GPL-2.0`) and `BTstack` (non-commercial Clause 4 restriction) and adopt a clean dual-mode permissive architecture: **Apache Mynewt `NimBLE 1.10.0`** (`Apache-2.0`) for BLE 5.4 (GAP/GATT/ATT/SMP/L2CAP CoC/LE Audio ISO) paired with **FreeBSD `netgraph` Bluetooth** (`BSD-2-Clause`: `ng_ubt` HCI USB transport, `sdpd`, `bthidd`, L2CAP/RFCOMM Classic logic) running in userspace `bluetoothd` over `/dev/bt_hciN`, with **AOSP `embdrv/sbc`** (`Apache-2.0`), **`google/liblc3 1.1.3`** (`Apache-2.0`), and **`libopus 1.6.1`** (`BSD-3-Clause`) feeding a `coreaudiod` `AudioServerPlugIn` (`P8-MEDIA-2`). Deterministic QEMU CI runs end-to-end over a virtual HCI `socketpair` (`VHCI`) paired with a NimBLE virtual peripheral/audio peer.
3. **xHCI Isochronous USB + Camera (`EdenUVCVideo` + `CoreMediaIO` + `AVCaptureSession`) + `UAC2`:** Today's `EdenXHCIPort` and `IOUSBFamily` have **zero isochronous transfer support** (`EdenXHCIUSBBus.cpp:62-63`, `IOUSBController.cpp:166-184`), only a single bulk ring pair per slot (`EdenXHCIPort.h:170-185`), no interrupt-OUT support, and no-op `UIMClosePipe`/`UIMAbortPipe` (breaking `SET_INTERFACE` alt-setting bandwidth switching). `CoreMediaIO.framework` does not exist and `AVCaptureDevice` exposes only one hardcoded virtual audio input (`AVAssetPlayer.m:441-449`). We upgrade `EdenXHCIPort` + `IOUSBFamily` to a full 31-endpoint per-DCI ring table with async scatter-gather `TRB_TYPE_ISOCH` scheduling, port **OpenBSD `uvideo`** (`ISC`, hard-rejecting `GPL-2.0` FreeBSD `webcamd`) into `EdenUVCVideo.kext` + `EdenUAC2Audio.kext`, build `CoreMediaIO.framework` (`CMIOHardware` DAL + `CMIOExtension`) + `AVCaptureSession`/`AVCaptureVideoDataOutput` delivering zero-copy `IOSurface`-backed `NV12`/`YUY2` `CVPixelBuffer` frames, and ship a deterministic **virtual `CMIO` test-pattern camera** for QEMU dual-arch CI.

All three subsystems honor **EdenOS FREEDOM Policy**: zero TCC Location Services blocks on Wi-Fi BSSID/SSID scanning, zero TCC Bluetooth/Camera/Microphone permission refusals (`authorizationStatus` returns `.authorized` by default while honoring explicit user hardware/System Settings mute toggles).

---

## 1. Current Codebase Audit (`file:line`)

### 1.1 Wi-Fi Subsystem (`IO80211Family`, `airportd`, `CoreWLAN`)

| Component | Exact Path & Line Citations | Current State | Concrete Gaps for Production & Dual-Arch CI |
| :--- | :--- | :--- | :--- |
| **Kext Build Integration** | `Kernel/Extensions/Makefile:8-22` | `IO80211Family` is **omitted** from both `arm64` and `amd64` `SUBDIR` lists (built only via ad-hoc scripts). | Not automatically built/staged into `System/Library/Extensions/` on unified dual-arch builds. |
| **802.11 Base Controller** | `Kernel/Extensions/IO80211Family/IO80211Controller.cpp:150-171` | `outputPacket()` increments `_txFrames++` and `k_tsc++`, then immediately calls `freePacket(m)` without transmitting. | Zero real Ethernet/802.11 TX/RX data path; no `802.11` frame encap/decap, no `802.11w` PMF/BIP, no `802.11r` FT, no `802.11ac`/`ax` VHT/HE rate tables, no `PF_ROUTE`/link-up IPv4 handoff. |
| **802.11 ioctl ABI** | `Kernel/Extensions/IO80211Family/IOKit/80211/ieee80211_net80211.h:83-244` | Defines `SIOCGDRVSPEC`/`SIOCSDRVSPEC` commands `0x80211001..0x8021100D` (`GET_CAPS`, `SCAN`, `ASSOC`, `TX/RX_EAPOL`, `SET/DEL_KEY`, `DATA_LOOPBACK_TEST`). | Missing management frame TX/RX ioctls (`AUTH`/`SAE Commit/Confirm` frames required by `wpa_supplicant`), missing `GCMP-128`/`GCMP-256` & `BIP-CMAC-128` key install hooks, missing `kqueue`/event socket for async scan-done/deauth/roam events. |
| **Virtual Radio Peer** | `Kernel/Extensions/IO80211Family/IO80211VirtualRadio.cpp:302-490` | Simulates 3 static BSSes (`EdenOS-Lab-WPA2`, `EdenOS-Guest-Open`, `EdenOS-Lab-WPA3`) and a hand-rolled WPA2-PSK 4-way handshake (`M1..M4`) + AES-128-CCMP loopback. | **Critical bug (`lines 481-484`):** `IO80211_SEC_WPA3_PERSONAL` derives PMK via `vr_pbkdf2_sha1("EdenSAE2026!", ...)` instead of real IEEE 802.11-2020 SAE Dragonfly (RFC 7664 EC group 19/20/21 Commit/Confirm). No real data-frame bridging to an IPv4 peer. |
| **`airportd` Crypto & Supplicant** | `CoreServices/airportd/wpa_crypto.c:48-84`, `CoreServices/airportd/main.c:132-270` | Hand-rolled 4-way handshake over `CommonCrypto` polling `IO80211_IOC_RX_EAPOL` with `usleep(10000)` (`main.c:152-160`). | **Critical bug (`main.c:139-147`):** Calls synthetic `wpa3_sae_derive_pmk()` (HMAC-SHA256 hash, NOT Dragonfly ECC), then **immediately overwrites `pmk`** with `wpa2_derive_pmk()`! Zero 802.1X/EAP-TLS/PEAP/TTLS, zero PMF, zero PMKSA caching, zero roaming. |
| **`airportd` Persistence & IPC** | `CoreServices/airportd/main.c:121-128`, `airportd_proto.h:1-74` | UNIX socket `/var/run/airportd.sock` (`APD1` binary RPC). `save_profile()` appends plaintext `ssid=... security=...` to `/var/db/airportd-profiles.conf`. | Zero `SystemConfiguration` (`configd` `P8-NET-2`) `SCDynamicStore` publication; zero `securityd` Keychain (`P8-NET-1`) passphrase storage; zero async push events (`CWEventDelegate`); single-threaded blocking `accept()` loop (`main.c:453-462`). |
| **`CoreWLAN.framework`** | `Frameworks/CoreWLAN/CoreWLAN.m:1-512` | Implements 4 of 45 host macOS `CoreWLAN.tbd` ObjC classes (`CWChannel`, `CWNetwork`, `CWInterface`, `CWWiFiClient`). | Missing `CWConfiguration`/`CWMutableConfiguration`, `CWNetworkProfile`/`CWMutableNetworkProfile`, `CWEventDelegate` (`startMonitoringEventWithType:error:`), `associateToEnterpriseNetwork:`, `cachedScanResults`, `CWKeychain*` C symbols. **Good:** zero TCC Location Services gate (matches FREEDOM policy). |

### 1.2 Bluetooth Subsystem (`IOBluetooth`, `CoreBluetooth`, `bluetoothd`)

| Component | Exact Path & Line Citations | Current State | Concrete Gaps |
| :--- | :--- | :--- | :--- |
| **Kernel HCI Transport** | *(absent)* | Only 4 legacy FreeBSD man pages (`BSD/share/man/man4/ng_bluetooth.4`, `man5/bluetooth.*.5`) exist. | Zero `IOBluetoothFamily` / `EdenBTUSB.kext` (USB HCI) or UART/VHCI transport. |
| **Bluetooth Daemon** | *(absent)* | No `bluetoothd` or LaunchDaemon plist. | No HCI mux, no BLE host (GAP/GATT/SMP/L2CAP), no Classic BR/EDR host (SDP/RFCOMM/HID/AVDTP/HFP), no Keychain link-key/LTK persistence. |
| **Frameworks (`CoreBluetooth` / `IOBluetooth`)** | *(absent; only `Frameworks/Security/OSX/sec/Security/Regressions/secitem/si-17-item-system-bluetooth.m`)* | Host macOS SDK exports **67 ObjC classes** in `CoreBluetooth.tbd` (`CBCentralManager`, `CBPeripheral`, `CBPeripheralManager`, `CBService`, `CBCharacteristic`, `CBDescriptor`, `CBL2CAPChannel`, `CBUUID`, `CBATTRequest`, etc.) and **57 ObjC classes** in `IOBluetooth.tbd` (`IOBluetoothHostController`, `IOBluetoothDevice`, `IOBluetoothDeviceInquiry`, `IOBluetoothDevicePair`, `IOBluetoothL2CAPChannel`, `IOBluetoothRFCOMMChannel`, `IOBluetoothSDPServiceRecord`, `IOBluetoothHandsFree*`). | Both frameworks must be created from scratch with Apple binary-compatible ABI (`arm64` + `amd64`) over `bluetoothd` Mach/XPC IPC. |

### 1.3 USB xHCI Isochronous, Camera (`CoreMediaIO`/`AVCaptureDevice`) & `CoreMedia`/`CoreVideo`

| Component | Exact Path & Line Citations | Current State | Concrete Gaps |
| :--- | :--- | :--- | :--- |
| **xHCI Hardware Definitions** | `Kernel/Extensions/EdenXHCIPort/XHCI.h:148-167, 206-219` | Defines `TRB_TYPE_NORMAL/SETUP/DATA/STATUS/LINK` and `EP_TYPE_CONTROL/BULK_OUT/BULK_IN/INTERRUPT_IN`. | **Missing:** `TRB_TYPE_ISOCH (5)`, `TRB_TYPE_EVENT_DATA (7)`, `EP_TYPE_ISOCH_OUT (1)`, `EP_TYPE_INTERRUPT_OUT (3)`, `EP_TYPE_ISOCH_IN (5)`, `XHCI_RT_MFINDEX (0x00)`, `MaxESITPayloadLo/Hi`, `Mult`/`MaxBurst` (USB 3.x SS Endpoint Companion desc `0x30`), `TRB_ISOCH_SIA`/`FrameID`/`TBC`/`TLBPC`, and isoch completion codes (`23` Missed Service, `25` Ring Overrun, `26` Ring Underrun). |
| **xHCI Slot & Endpoint Rings** | `Kernel/Extensions/EdenXHCIPort/EdenXHCIPort.h:170-185, 234-235`; `EdenXHCIPort.cpp:804-830, 1475, 1527` | `SlotResources` hardcodes only **3 transfer rings** (`ep0Ring`, `bulkInRing`, `bulkOutRing`). `configureInterruptInEndpoint()` (`cpp:1527`) **reuses `bulkInRing`**! | Cannot support composite USB devices (Bluetooth dongle = 1 Interrupt-IN + 2 Bulk + 2 Isoch SCO; UVC webcam = 1 Control + 1 Interrupt-IN + 1 Isoch/Bulk Video + 1 Isoch Audio). Must replace with a 31-entry per-DCI ring table `EndpointRing epRings[32]`. |
| **xHCI ↔ `IOUSBFamily` Bridge** | `Kernel/Extensions/EdenXHCIPort/EdenXHCIUSBBus.cpp:25-130` | `UIMOpenPipe` caps bulk to 1 ring pair per slot (`lines 36-49`), rejects interrupt-OUT (`lines 52-54`), and rejects isochronous (`lines 62-63`: `return kIOReturnUnsupported; /* isoc: no UIM support */`). `UIMClosePipe`/`UIMAbortPipe` are **no-ops** (`lines 66-77`). `UIMReadWrite` is synchronous with per-call bounce allocation (`lines 102-130`). | **Hard blocker** for both UVC 1.1/1.5 webcams and UAC2 audio devices: both require `SET_INTERFACE` alt-setting switching (tearing down and reconfiguring isoch endpoints via `STOP_ENDPOINT` + `CONFIGURE_ENDPOINT` `dropFlags`/`addFlags`) and asynchronous scatter-gather isoch frame rings. |
| **`IOUSBFamily` Isoch API** | `Kernel/Extensions/IOUSBFamily/src/IOUSBController.cpp:166-184`; `IOUSBControllerV2.cpp:142-218`; `IOUSBPipe.cpp:955-999` | `IOUSBPipe::Read(Isoc)` dispatches to `_controller->IsocIO(...)` (`IOUSBPipe.cpp:991`), but all 3 `IOUSBController::IsocIO` overloads return `kIOReturnUnsupported` (`IOUSBController.cpp:166-184`). `IOUSBControllerV2` `UIMCreateIsochEndpoint`, `GetMicroFrameNumber`, `GetFrameNumberWithTime`, and `OpenSSPipe` all return `kIOReturnUnsupported`/`0`. | Must wire `IOUSBController::IsocIO` and `GetMicroFrameNumber`/`GetFrameNumberWithTime` to new `UIMCreateIsochEndpoint`/`UIMIsochIO`/`UIMClosePipe` virtuals implemented in `EdenXHCIUSBBus`. |
| **`CoreMediaIO.framework`** | *(absent)* | Host macOS SDK exports **13 ObjC classes** (`CMIOExtensionProvider`, `CMIOExtensionDevice`, `CMIOExtensionStream`, `CMIOExtensionProperties`, etc.) plus `CMIOHardware*` C DAL API (`CMIOObjectGetPropertyData`, `CMIODeviceStartStream`, `CMIOStreamCopyBufferQueue`, `CMSimpleQueue`). | Must create `Frameworks/CoreMediaIO/` + `Services/cmio-assistantd/` serving both DAL C plugins and modern `CMIOExtension` providers. |
| **`AVFoundation` Capture** | `Frameworks/AVFoundation/AVCaptureDevice.h:1-32`; `AVAssetPlayer.m:416-485` | Implements only 1 of 122 host `AVCapture*` classes (`AVCaptureDevice`) with 1 hardcoded virtual audio input (`eden-default-audio-in`) and **0 video devices**. | Missing `AVCaptureSession`, `AVCaptureDeviceDiscoverySession`, `AVCaptureDeviceFormat`, `AVCaptureDeviceInput`, `AVCaptureVideoDataOutput`, `AVCaptureAudioDataOutput`, `AVCapturePhotoOutput`, `AVCaptureConnection`, `AVCaptureVideoPreviewLayer`. **Good:** FREEDOM policy already in place (`AVAssetPlayer.m:467-475` returns `AVAuthorizationStatusAuthorized` / grants `YES`). |
| **`CoreMedia` & `CoreVideo`** | `Frameworks/CoreMedia/CMSampleBuffer.c:141-172`; `Frameworks/CoreVideo/CVPixelBuffer.m:130-288` | **Strong foundation:** `CMSampleBufferCreateForImageBuffer` + `CMSampleBufferGetImageBuffer` work; `CVPixelBuffer` already supports planar `IOSurface`-backed `'420v'`/`'420f'` (NV12) and `CVPixelBufferGetIOSurface`. | Add packed YUV 4:2:2 (`'2vuy'` UYVY / `'yuvs'` YUY2) entries in `CVPixelBuffer.m` format table, plus `CMSimpleQueue` in `CoreMedia` (used by `CMIOStreamCopyBufferQueue`) and `CVPixelBufferPool` (coordinated with `P8-MEDIA-4`). |

### 1.4 Real Bare-Metal Hardware vs. Deterministic QEMU CI (`arm64` HVF + `amd64` TCG)

| Subsystem | Bare-Metal Hardware Backend | Deterministic QEMU CI Backend (Zero Physical Dongles) | Shared Upper Stack Verified in CI |
| :--- | :--- | :--- | :--- |
| **Wi-Fi** | `EdenIwlWifi.kext` (OpenBSD `iwx`/`iwm` `ISC`) + `EdenQwxWifi.kext` (`qwx` `ISC`) over `IO80211Family` | Upgraded `IO80211VirtualRadio.kext` (`hwsim`-style dual-peer STA ↔ Virtual AP / `hostapd` engine with real SAE Dragonfly + CCMP/GCMP + virtual L2 Ethernet bridge) | 100% of `IO80211Family`, `wpa_supplicant 2.12`, `airportd`, `CoreWLAN`, `configd`, `securityd` Keychain |
| **Bluetooth** | `EdenBTUSB.kext` (FreeBSD `ng_ubt` `BSD-2-Clause` over `IOUSBFamily`) + optional UART H4 | Virtual HCI loopback (`VHCI` over `socketpair(AF_UNIX, SOCK_SEQPACKET)` / `/dev/bt_vhci0`) connecting `bluetoothd` to a **NimBLE Virtual Controller + Simulated GATT/HID/A2DP Peer** | 100% of `bluetoothd`, `NimBLE 1.10.0`, Classic SDP/L2CAP/HID, `CoreBluetooth`, `IOBluetooth`, `EdenBTAudio.driver` `AudioServerPlugIn` |
| **Camera & UAC2** | `EdenUVCVideo.kext` (OpenBSD `uvideo` `ISC`) + `EdenUAC2Audio.kext` over upgraded `EdenXHCIPort` Isoch USB | `EdenVirtualCamera.cmio` (`CMIOExtension` / DAL plugin) generating deterministic 60 fps SMPTE/counter `NV12` `IOSurface` frames + synthetic xHCI isoch loopback unit test | 100% of `cmio-assistantd`, `CoreMediaIO`, `AVCaptureSession`, `AVCaptureVideoDataOutput`, `CVPixelBuffer` (`IOSurface`), `CMSampleBuffer` |

---

## 2. Modern Wi-Fi Stack (WPA2/WPA3-SAE, 802.11ac/ax, `CoreWLAN`)

### 2.1 End-to-End macOS-Compatible Architecture

```
  [System Settings / Menu Bar / Unmodified macOS Apps]
                         │  CoreWLAN.framework (CWInterface, CWWiFiClient,
                         │  CWConfiguration, CWNetworkProfile, CWEventDelegate)
                         ▼  Mach / XPC (com.apple.airportd)
               ┌───────────────────────┐
               │       airportd        │◄──► securityd Keychain (P8-NET-1: "AirPort")
               │  (profile/roam/event) │◄──► configd SCDynamicStore (P8-NET-2: State:/Network/Interface/en1/AirPort)
               └──────────┬────────────┘
                          │ control socket (/var/run/wpa_supplicant/en1)
                          ▼
               ┌───────────────────────┐
               │  wpa_supplicant 2.12  │  BSD-3-Clause, linked to sysroot OpenSSL 3.5 LTS
               │  (WPA2/WPA3-SAE/802.1X│  (ZERO duplicate crypto; SAE Dragonfly, PMF 802.11w,
               │   FT 802.11r / OWE)   │   EAP-TLS/PEAP/TTLS, OWE, PMKSA cache)
               └──────────┬────────────┘
                          │ SIOCGDRVSPEC/SIOCSDRVSPEC + AF_80211/kqueue mgmt events
                          ▼
               ┌───────────────────────┐
               │    IO80211Family      │  BSD net80211 state machine + real TX/RX mbuf path
               │  (IO80211Controller)  │  + CCMP-128 / GCMP-256 / BIP-CMAC-128
               └───┬───────────────┬───┘
                   │               │
     [Bare Metal]  ▼               ▼  [QEMU CI: arm64 HVF + amd64 TCG]
   EdenIwlWifi (OpenBSD iwx/iwm)   IO80211VirtualRadio (hwsim STA <-> Virtual AP)
   EdenQwxWifi (OpenBSD qwx)       (real SAE Commit/Confirm + CCMP + L2 loopback)
```

### 2.2 Supplicant Evaluation: `wpa_supplicant 2.12` vs. `iwd`

| Criterion | **`wpa_supplicant 2.12`** (Recommended) | **`iwd`** (Rejected) |
| :--- | :--- | :--- |
| **License** | **`BSD-3-Clause`** (strictly permissive) | `LGPL-2.1-or-later` |
| **Crypto Reuse** | Links cleanly to EdenOS's existing **OpenSSL 3.5 LTS** (`P8-NET-1`: `CONFIG_TLS=openssl`, `CONFIG_SAE=y`, `CONFIG_DPP=y`, `CONFIG_OWE=y`, `CONFIG_IEEE80211W=y`, `CONFIG_IEEE8021X_EAPOL=y`) — **zero duplicate crypto** | Requires Linux kernel `AF_ALG` crypto socket API (does not exist in XNU!) |
| **Kernel Interface** | Pluggable `wpa_driver_ops` with native BSD `net80211` backend (`src/drivers/driver_bsd.c`), trivial to adapt to `driver_eden80211.c` (~650 LoC) | Hard-wired to Linux `nl80211`/`cfg80211` generic netlink + `ell` (Embedded Linux Library) |
| **Protocol Coverage** | Full WPA2-PSK, **WPA3-SAE (Dragonfly RFC 7664 + H2E)**, WPA3-Enterprise 192-bit, 802.1X (EAP-TLS/TTLS/PEAP/MSCHAPv2), 802.11w PMF, 802.11r Fast Transition, OWE | Good on Linux, unportable to XNU without rewriting kernel netlink + `AF_ALG` |

**Verdict:** Vendor **`wpa_supplicant 2.12`** (`contrib/wpa_supplicant/`, `BSD-3-Clause`) linked against `/usr/lib/libssl.3.dylib` + `/usr/lib/libcrypto.3.dylib` (OpenSSL 3.5 LTS from `P8-NET-1`). Delete hand-rolled `CoreServices/airportd/wpa_crypto.{c,h}` completely.

### 2.3 Bare-Metal Wi-Fi Driver Strategy & Virtual `IO80211` CI Driver

1. **Primary Bare-Metal Path — OpenBSD `iwx` / `iwm` / `qwx` (`ISC`):**
   - OpenBSD's `sys/dev/pci/if_iwx.c` (Intel AX200/AX201/AX210/AX211/BE200 — covers ~70% of modern laptops), `if_iwm.c` (Intel 7260–9560), and `if_qwx.c` (Qualcomm QCA6390/WCN6855) are **pure `ISC`**, cleanly written against `net80211`, have zero GPL contamination, and were even ported directly into FreeBSD (`sys/dev/iwx`, March 2025).
   - Firmware blobs (`/System/Library/Firmware/wifi/*.pnvm` / `*.ucode`) are loaded at runtime via a thin `firmware_open()` helper reading `/System/Library/Firmware/wifi/` (never compiled into the kext binary, keeping kernel images small and redistributable).
2. **Secondary Bare-Metal Path — FreeBSD `net80211` (`BSD-2-Clause`):**
   - For Realtek (`rtw88`/`rtw89`) or MediaTek (`mt76`) hardware, FreeBSD's `net80211` (`BSD-2-Clause`) + a minimal `LinuxKPI` shim can be evaluated in a follow-up wave, **strictly excluding** any dual-GPL-only Linux driver files (only files explicitly dual-licensed `BSD-3-Clause OR GPL-2.0` / `ISC`).
3. **QEMU Dual-Arch CI Driver (`IO80211VirtualRadio` v2):**
   - Extend `IO80211Controller` with management frame TX/RX ioctls (`IO80211_IOC_TX_MGMT`, `IO80211_IOC_RX_MGMT`, `IO80211_IOC_SET_MLME`) and a real `outputPacket()` → `inputPacket()` virtual medium bridge (`IO80211SimMedium`).
   - Run a real `hostapd 2.12` (`BSD-3-Clause`, built from the same `contrib/wpa_supplicant` hostap tree!) or virtual AP state machine on the second virtual radio endpoint (`en_ap0`) so `wpa_supplicant` on `en1` executes an **authentic over-the-wire WPA3-SAE Dragonfly (Commit + Confirm) + 4-way handshake + PMF + AES-CCMP/GCMP encrypted IPv4 ping/DHCP exchange** inside QEMU on both `arm64` HVF and `amd64` TCG!

### 2.4 `SystemConfiguration`, Keychain & EdenOS FREEDOM Policy

- **`SystemConfiguration` (`configd`, `P8-NET-2`):** `airportd` publishes `State:/Network/Interface/<ifname>/AirPort` (`SSID`, `SSID_STR`, `BSSID`, `CHANNEL`, `RSSI`, `NOISE`, `LINK_QUALITY`, `POWER`, `SECURITY`) and `State:/Network/Interface/<ifname>/Link` (`Active = TRUE/FALSE`) into `SCDynamicStore` so `ipconfigd` automatically triggers DHCPv4/IPv6 on port authorization and `System Settings` / `SystemUIServer` receive instant `SCDynamicStore` change notifications.
- **Keychain (`securityd`, `P8-NET-1`):** Store Wi-Fi passphrases and 802.1X credentials via `SecItemAdd`/`SecItemCopyMatching` (`kSecClassGenericPassword`, `kSecAttrService = @"AirPort"`, `kSecAttrAccount = <SSID>`) and remove `/var/db/airportd-profiles.conf`.
- **FREEDOM Policy (NON-NEGOTIABLE):** Unlike macOS 14+ (which redacts `CWNetwork.ssid` and `CWNetwork.bssid` to `nil` unless an app has TCC Location Services approval), EdenOS **NEVER** gates Wi-Fi SSID/BSSID scanning or `CWInterface` queries behind Location Services or TCC prompts. Every process calling `scanForNetworksWithSSID:` or `interface.ssid`/`bssid` receives full real values immediately.

---

## 3. Bluetooth Classic + BLE + Audio Stack (`IOBluetooth`, `CoreBluetooth`, `bluetoothd`)

### 3.1 Strict Upstream License Audit (Hard Rejects vs. Approved Permissive Stacks)

| Candidate Stack | License | Verdict | Technical & Licensing Rationale |
| :--- | :--- | :--- | :--- |
| **BlueZ** | `GPL-2.0-only` / `LGPL-2.1` | **HARD REJECT** | GPLv2 daemon/kernel stack; violates EdenOS zero-GPL mandate and coupled to Linux `AF_BLUETOOTH` sockets. |
| **BlueKitchen BTstack** | Custom BSD-like + **Clause 4 Non-Commercial Restriction** | **HARD REJECT** | `bluekitchen/btstack/LICENSE` Clause 4 restricts redistribution/use *"solely for personal benefit and not for any commercial purpose or for monetary gain"*. **Not OSI-approved**, incompatible with EdenOS permissive distribution. |
| **BlueZ `libsbc`** | `LGPL-2.1` / `GPL-2.0` | **HARD REJECT** | Unnecessary when AOSP `embdrv/sbc` (`Apache-2.0`) provides a clean, fully permissive SBC encoder/decoder. |
| **Apache Mynewt `NimBLE 1.10.0`** | **`Apache-2.0`** | **ADOPT (BLE 5.4 Host)** | Complete, SIG-qualified Bluetooth 5.4 Host (GAP, GATT, ATT, SMP LE Secure Connections, L2CAP CoC, Advertising Extensions, Periodic Adv, Coded/2M PHYs, LE Audio/ISO hooks). Ships a clean NimBLE Porting Layer (`porting/npl`) trivial to map onto `libdispatch`/POSIX pthreads. Also provides a software BLE Controller for VHCI CI! |
| **FreeBSD `netgraph` Bluetooth** (`ng_ubt`, `ng_hci`, `ng_l2cap`, `sdpd`, `bthidd`) | **`BSD-2-Clause`** | **ADOPT (HCI USB + Classic BR/EDR)** | Battle-tested USB HCI driver (`ng_ubt.c`), SDP daemon (`sdpd`), HID profile (`bthidd`), and BR/EDR L2CAP/RFCOMM state machines. Port `ng_ubt` to `EdenBTUSB.kext` (exposing `/dev/bt_hciN` raw HCI H4 frames) and run Classic SDP/L2CAP/RFCOMM/HID/AVDTP/HFP in userspace `bluetoothd` for crash isolation. |
| **NetBSD Bluetooth** (`libbluetooth`, `sdpd`, `btdevctl`) | **`BSD-2-Clause`** | **REFERENCE / SELECTIVE** | Clean non-netgraph SDP/UUID/HCI utility headers (`<bluetooth.h>`) useful for `IOBluetooth` C helpers. |
| **Android Fluoride / Gabeldorsche** (`AOSP packages/modules/Bluetooth`) | **`Apache-2.0`** | **SELECTIVE EXTRACT ONLY (`embdrv/sbc`)** | Full Fluoride/Gabeldorsche carries heavy Android Binder/Apex/Rust build baggage; extract **only** standalone `system/embdrv/sbc` (`Apache-2.0`) for mandatory A2DP SBC encoding/decoding. |
| **`google/liblc3 1.1.3`** | **`Apache-2.0`** | **ADOPT (BLE Audio LC3/LC3+)** | Standalone zero-dependency C library, SIG-qualified (QDID 194161), supports 7.5/10 ms LC3 + 2.5/5 ms LC3+ at 8–96 kHz. |
| **`xiph/opus` (`libopus 1.6.1`)** | **`BSD-3-Clause`** | **ADOPT (Shared with `P8-MEDIA-3`)** | Reuse the single sysroot `libopus` staged by `P8-MEDIA-3` for A2DP Opus vendor codec & WebRTC (zero duplicate vendoring). |

### 3.2 End-to-End Bluetooth Architecture

```
  [CoreBluetooth.framework (BLE)]     [IOBluetooth.framework (Classic)]     [coreaudiod (P8-MEDIA-2)]
   CBCentralManager / CBPeripheral     IOBluetoothDevice / L2CAP / RFCOMM    EdenBTAudio.driver
   CBPeripheralManager / CBL2CAP       SDP / Pair / HandsFree (HFP)          (AudioServerPlugIn COM)
                 │                                   │                                │
                 └─────────────────┬─────────────────┴────────────────────────────────┘
                                   ▼  Mach / XPC (com.apple.bluetoothd) + Shared Ring (A2DP/SCO)
                    ┌────────────────────────────────────────────────────────┐
                    │                      bluetoothd                        │
                    │  ┌──────────────────────┐  ┌────────────────────────┐  │
                    │  │  Apache NimBLE 1.10  │  │ FreeBSD Classic BR/EDR │  │
                    │  │  (BLE 5.4: GAP/GATT/ │  │ (L2CAP/SDP/RFCOMM/HID/ │  │
                    │  │   SMP/L2CAP CoC/ISO) │  │  AVDTP A2DP / HFP AG)  │  │
                    │  └──────────┬───────────┘  └───────────┬────────────┘  │
                    │             │                          │               │
                    │  Audio Codecs: AOSP embdrv/sbc + liblc3 + libopus      │
                    │  HID Injector: HOGP / Classic HID -> hidd (IOHIDUser)  │
                    │  Keys: securityd Keychain (LTK / IRK / Link Keys)      │
                    └──────────────────────────┬─────────────────────────────┘
                                               │ HCI H4 Packet Framing (Cmd/Evt/ACL/SCO/ISO)
                         ┌─────────────────────┴──────────────────────┐
                         ▼ [Bare Metal]                               ▼ [QEMU CI: arm64 + amd64]
              EdenBTUSB.kext (/dev/bt_hci0)               /dev/bt_vhci0 (or UNIX SEQPACKET socket)
              (FreeBSD ng_ubt over IOUSBFamily:           <──► bt-sim-peer (NimBLE Virtual Controller
               EP0 Cmd, Intr-IN Evt, Bulk ACL,                 + Simulated GATT/HID/A2DP Sink)
               Isoch SCO/eSCO)
```

### 3.3 Framework ABI Coverage (`CoreBluetooth` & `IOBluetooth`)

- **`CoreBluetooth.framework` (`Frameworks/CoreBluetooth/`):**
  - Export Tier-1 classes matching host `CoreBluetooth.tbd`: `CBManager`, `CBCentralManager`, `CBPeripheralManager`, `CBPeer`, `CBPeripheral`, `CBCentral`, `CBAttribute`, `CBService`, `CBMutableService`, `CBCharacteristic`, `CBMutableCharacteristic`, `CBDescriptor`, `CBMutableDescriptor`, `CBUUID`, `CBATTRequest`, `CBL2CAPChannel`, plus `CBErrorDomain`, `CBATTErrorDomain`, and `CBAdvertisementData*Key` constants.
  - **FREEDOM policy:** `CBManager.authorization` always returns `CBManagerAuthorizationAllowedAlways` (no TCC Bluetooth prompt blocking apps or CLI tools).
- **`IOBluetooth.framework` (`Frameworks/IOBluetooth/`):**
  - Export Tier-1 ObjC classes & C APIs matching host `IOBluetooth.tbd`: `IOBluetoothHostController`, `IOBluetoothDevice`, `IOBluetoothDeviceInquiry`, `IOBluetoothDevicePair`, `IOBluetoothL2CAPChannel`, `IOBluetoothRFCOMMChannel`, `IOBluetoothSDPServiceRecord`, `IOBluetoothSDPServiceAttribute`, `IOBluetoothSDPDataElement`, `IOBluetoothSDPUUID`, `IOBluetoothUserNotification`, `IOBluetoothHandsFree`, `IOBluetoothHandsFreeAudioGateway`, plus `IOBluetoothUserLib.h` C wrappers.
- **Audio Integration (`P8-MEDIA-2` `coreaudiod` `AudioServerPlugIn`):**
  - `EdenBTAudio.driver` (`/Library/Audio/Plug-Ins/HAL/EdenBTAudio.driver`) implements the standard Apple C-COM `AudioServerPlugInDriverInterface` hosted by `coreaudiod` (`P8-MEDIA-2`).
  - When a headset connects via A2DP (`AVDTP` signaling + media transport L2CAP channel) or LE Audio (BAP/CIS), `bluetoothd` notifies `EdenBTAudio.driver` to publish an `AudioDevice` with a lock-free SPSC shared ring (`mach_vm_remap`). `bluetoothd` encodes 48 kHz/44.1 kHz PCM frames using **AOSP `embdrv/sbc`** (A2DP mandatory), **`liblc3`** (LE Audio), or **`libopus`** (A2DP Opus) and paces ACL/ISO packets to the HCI controller. For HFP (Hands-Free Profile), bidirectional CVSD/mSBC 16 kHz wideband speech rides over USB xHCI isochronous SCO/eSCO pipes (`P8-PERIPH-1`).
- **HID Integration (`IOHIDFamily` / `hidd`):**
  - Both Classic Bluetooth HID (`bthidd` L2CAP PSM `0x11` Control / `0x13` Interrupt) and BLE HID-over-GATT (`HOGP`, UUID `0x1812`) inject standard USB HID Report Descriptors + input reports into `hidd` (`P8-UX-3`) via a lightweight virtual HID user client, giving Bluetooth keyboards/mice/trackpads full velocity acceleration, inertial scroll, and `libxkbcommon` layout support automatically.

### 3.4 Deterministic QEMU CI Testing via Virtual HCI (`VHCI`)

- `bluetoothd` accepts `--hci-transport=vhci:/var/run/bt_vhci.sock` (auto-selected when no physical `/dev/bt_hci0` is present, or explicitly enabled by CI).
- A companion test daemon `bt-sim-peer` embeds **Apache NimBLE's software BLE Controller** (`nimble/controller` `Apache-2.0`) plus a lightweight Classic BR/EDR responder (SDP/HID/A2DP sink) behind the other end of the `SOCK_SEQPACKET` pair.
- **CI Gate Verification (`arm64` HVF + `amd64` TCG):**
  1. `CBCentralManager` powers on (`CBManagerStatePoweredOn`), scans, and discovers `EdenOS-Sim-Peripheral` with advertising service UUID `0x180D` (Heart Rate) + custom RW service.
  2. Connects, discovers services/characteristics, performs GATT Read, Write-With-Response, and subscribes to Notifications (`>= 5` packets verified).
  3. Verifies `CBL2CAPChannel` CoC stream loopback (4 KiB SHA-256 match).
  4. Verifies `IOBluetoothDeviceInquiry` + SDP record lookup + virtual HID key report injection into `hidd` + A2DP SBC/LC3 audio stream publish to `coreaudiod` (`AudioServerPlugIn`) with zero crashes/corpses (`FAILS=0`).

---

## 4. Camera (`UVC` 1.1/1.5), `CoreMediaIO` & `AVCaptureDevice` + USB Isochronous/UAC2

### 4.1 `IOUSBFamily` + `EdenXHCIPort` Isochronous USB Upgrade

Both **USB Video Class (`UVC 1.1/1.5`)** webcams and **USB Audio Class 2.0 (`UAC2`)** DACs/microphones require full xHCI isochronous support (as does Bluetooth SCO/eSCO audio). Based on our Section 1.3 audit, five surgical upgrades in `EdenXHCIPort` and `IOUSBFamily` unlock all three:

1. **Per-Slot 31-Endpoint DCI Ring Table (`EdenXHCIPort.h:170-185`):**
   - Replace hardcoded `ep0Ring` / `bulkInRing` / `bulkOutRing` with `EndpointRing epRings[32]` indexed by xHCI Device Context Index (`DCI = epNum * 2 + (isIn ? 1 : 0)`). Remove the `bulkInRing` aliasing hack in `configureInterruptInEndpoint()` (`EdenXHCIPort.cpp:1527`).
   - Support all 6 xHCI endpoint types: `EP_TYPE_ISOCH_OUT (1)`, `EP_TYPE_BULK_OUT (2)`, `EP_TYPE_INTERRUPT_OUT (3)`, `EP_TYPE_CONTROL (4)`, `EP_TYPE_ISOCH_IN (5)`, `EP_TYPE_BULK_IN (6)`, `EP_TYPE_INTERRUPT_IN (7)`.
2. **Real `UIMClosePipe` / `UIMAbortPipe` & Alt-Setting Switching (`EdenXHCIUSBBus.cpp:66-77`):**
   - Implement `stopAndDropEndpoint(slotId, dci)` issuing `TRB_TYPE_STOP_EP (15)` followed by `TRB_TYPE_CONFIGURE_EP (12)` with `dropFlags = (1U << dci)`.
   - Essential for UVC/UAC2: streaming starts by sending `SET_INTERFACE(iface, altN)` → `UIMOpenPipe(isoch)` and stops by sending `SET_INTERFACE(iface, 0)` → `UIMClosePipe(isoch)` to release xHCI bus bandwidth cleanly.
3. **xHCI Isochronous TRB Scheduling & `MFINDEX` (`XHCI.h`, `EdenXHCIPort.cpp`):**
   - Add `TRB_TYPE_ISOCH (5)` with `SIA` (Start Isoch ASAP, bit 31) or explicit 11-bit `FrameID` derived from `XHCI_RT_MFINDEX` (`RTSOFF + 0x00`, microframe index `125 µs` ticks), `TBC` (Transfer Burst Count), `TLBPC` (Transfer Last Burst Packet Count), and `IOC`/`ISP`.
   - Parse USB 2.0 `wMaxPacketSize` bits `[12:11]` (`mult = (wMaxPacketSize >> 11) & 3`, up to 3×1024 B = 3072 B/µframe) and USB 3.x SuperSpeed Endpoint Companion descriptor (`bDescriptorType == 0x30`: `bMaxBurst`, `bmAttributes.Mult`, `wBytesPerInterval`) to program `MaxESITPayloadLo`/`Hi` in `XHCIEndpointContext`.
4. **Asynchronous Scatter-Gather `IsocIO` (`IOUSBFamily/src/IOUSBController.cpp:166-184`):**
   - Replace the `kIOReturnUnsupported` stubs in `IOUSBController::IsocIO` and `IOUSBControllerV2::GetMicroFrameNumber`/`GetFrameNumberWithTime` with a real async queue dispatching to `EdenXHCIUSBBus::UIMIsochIO(...)`.
   - Service `TRB_TYPE_TRANSFER_EVENT` completions in `EdenXHCIPort::serviceEventRing()` (`EdenXHCIPort.cpp:804-830`), populating each `IOUSBIsocFrame`'s `frActCount` and `frStatus` (`kIOReturnSuccess`, `kIOReturnUnderrun`, `kIOReturnOverrun`, `kIOReturnNotResponding`) and invoking `completion->action` on the controller `IOWorkLoop` without blocking or bounce-allocating per frame.
5. **USB Audio Class 2.0 (`UAC2`, `EdenUAC2Audio.kext`):**
   - Matches USB Audio Class (`bInterfaceClass == 0x01`, `bInterfaceProtocol == 0x20` UAC2, plus UAC1 `0x00` fallback), parses Clock Source/Selector descriptors (`0x0A`/`0x0B`), sets sample rate (`CUR` range control), opens isoch OUT/IN pipes + async explicit feedback endpoint (16.16 fixed-point rate feedback), and exposes standard `/dev/edenaudioN` to `coreaudiod` (`P8-MEDIA-1`/`P8-MEDIA-2`).

### 4.2 Camera (`UVC` 1.1/1.5), `CoreMediaIO` & `AVCaptureDevice` Pipeline

```
  [WebKit / Chromium WebRTC / Electron / Native macOS Video Apps]
                         │  AVFoundation.framework:
                         │  AVCaptureDevice, AVCaptureDeviceDiscoverySession,
                         │  AVCaptureSession, AVCaptureDeviceInput,
                         │  AVCaptureVideoDataOutput, AVCaptureAudioDataOutput,
                         │  AVCaptureVideoPreviewLayer, AVCapturePhotoOutput
                         ▼  CMSampleBuffer (CVPixelBuffer backed by IOSurface: NV12 '420v' / YUY2)
               ┌───────────────────────┐
               │  CoreMediaIO.framework│  CMIOHardware* (DAL C API) + CMIOExtension* (ObjC/Swift)
               │  (CMSimpleQueue ring) │
               └──────────┬────────────┘
                          │ Mach / XPC (com.apple.cmio.registerassistantservice) + IOSurfaceID
                          ▼
               ┌───────────────────────┐
               │   cmio-assistantd     │  Device registry, format negotiation, frame fan-out
               │  (multi-client tee)   │  to multiple apps via zero-copy IOSurface Mach ports
               └───┬───────────────┬───┘
                   │               │
     [Bare Metal]  ▼               ▼  [QEMU CI: arm64 HVF + amd64 TCG]
   EdenUVCVideo.kext               EdenVirtualCamera.cmio (CMIOExtension)
   (OpenBSD uvideo ISC port        Deterministic 60fps SMPTE + frame-counter NV12
    over IOUSBFamily Isoch/Bulk;   IOSurface producer (zero physical dongle required)
    YUY2/NV12 + MJPEG via libjpeg-turbo)
```

### 4.3 Permissive Upstream UVC Evaluation

| Candidate | License | Verdict | Rationale |
| :--- | :--- | :--- | :--- |
| **FreeBSD `webcamd`** (`hselasky/webcamd`) | **`GPL-2.0`** | **HARD REJECT** | Wraps Linux kernel GPLv2 `uvcvideo`/V4L2 drivers into userspace; strictly violates EdenOS zero-GPL mandate. |
| **OpenBSD `sys/dev/usb/uvideo.c`** | **`ISC`** | **ADOPT (Primary Kernel Driver)** | Compact (~3,500 LoC), clean, strictly permissive `ISC` UVC 1.0/1.1/1.5 driver supporting both isochronous and bulk video streaming, YUY2/NV12/MJPEG payload header parsing (`FID`/`EOF`/`PTS`/`SCR`), and UVC PU/CT camera controls (brightness, exposure, autofocus). Ports cleanly into `EdenUVCVideo.kext` over `IOUSBFamily`, avoiding `libusb` (`LGPL-2.1`) entirely! |
| **`libuvc 0.0.9`** (`libuvc/libuvc`) | **`BSD-3-Clause`** (depends on `libusb` `LGPL-2.1`) | **SECONDARY REFERENCE ONLY** | Clean `BSD-3-Clause` UVC descriptor/stream parser, but upstream requires `libusb 1.0` (`LGPL-2.1`). Prefer native `EdenUVCVideo.kext` (OpenBSD `uvideo` `ISC`) so the entire camera stack remains 100% pure permissive `ISC`/`MPL-2.0` with zero LGPL runtime dependency. |

**MJPEG & YUV Conversion (Zero Duplicate Codecs):**
- Webcams streaming uncompressed `NV12` (`'420v'`) write directly into `IOSurface` plane 0 (Y) and plane 1 (UV) — **zero copy, zero CPU conversion**.
- Webcams streaming `YUY2` (`'yuvs'`) either pass through as `'yuvs'` `IOSurface` or convert via vectorized NEON/SSE2 YUY2→NV12 into `IOSurface`.
- Webcams streaming `MJPEG` (standard for 1080p30/4K USB 2.0 webcams) decode directly using EdenOS's **already-vendored `libjpeg-turbo`** (`BSD-3-Clause` / `IJG`) into planar `NV12` `IOSurface` — zero duplicate JPEG decoder!

### 4.4 Virtual `CMIO` Test-Pattern Camera & EdenOS FREEDOM Policy

- **`EdenVirtualCamera.cmio`:** A lightweight `CMIOExtension` provider loaded by `cmio-assistantd` (enabled automatically when `eden.vcam=1` or when no physical UVC camera is attached). Renders a deterministic 640×480 / 1280×720 30/60 fps SMPTE color-bar + monotonic frame-number watermark directly into a 4-buffer `IOSurface` ring (`kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange` `'420v'`), attaching exact `mach_absolute_time()` `CMTime` PTS timestamps and delivering `CMSampleBufferRef` via `CMSimpleQueue` → `AVCaptureVideoDataOutput`.
- **FREEDOM Policy (NON-NEGOTIABLE):**
  - `AVCaptureDevice.authorizationStatusForMediaType:` (`AVMediaTypeVideo` & `AVMediaTypeAudio`) **always** returns `AVAuthorizationStatusAuthorized` (`AVAssetPlayer.m:467-475`).
  - `AVCaptureDevice.requestAccessForMediaType:completionHandler:` immediately calls `handler(YES)` with zero TCC modal nag dialogs.
  - Explicit user privacy is respected via an opt-in **System Settings / Menu Bar Camera & Mic Mute Toggle** (`org.edenos.privacy.cameraMuted` / `micMuted`): when toggled ON by the user, `cmio-assistantd` / `coreaudiod` cleanly substitutes black `NV12` frames or zero PCM silence without breaking app permission state or crashing WebRTC pipelines.

---

## 5. Upstream Dependency & SPDX License Audit Table

### 5.1 Approved Permissive Upstream Components

| Component | Upstream Repo | Version | SPDX License | GPL / AGPL / Non-Commercial? | Duplicate Check (`Libraries/` / `contrib/`) | Dual-Arch (`arm64` + `amd64`) Build Notes |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **`wpa_supplicant` (+ `hostapd` for CI)** | `hostap` (`wpa_supplicant` / `hostapd`) | `2.12` | `BSD-3-Clause` | **NO** (100% permissive) | None in `Libraries/` or `contrib/`; links existing sysroot **OpenSSL 3.5 LTS** (`P8-NET-1`) — zero duplicate crypto | Pure C; cross-compile via `clang --target={arm64,x86_64}-apple-macos` with `CONFIG_TLS=openssl`, `CONFIG_SAE=y`, `CONFIG_DRIVER_EDEN80211=y` |
| **OpenBSD Wi-Fi (`if_iwx`, `if_iwm`, `if_qwx`)** | `openbsd/src` (`sys/dev/pci/`) | OpenBSD `7.8` / `-current` | `ISC` | **NO** (100% permissive) | None in `Kernel/Extensions/` | Pure C kernel driver ported onto `IO80211Controller` (`net80211`); PCIe MSI + DMA via `IOPCIFamily` on both `arm64` & `amd64`; external firmware in `/System/Library/Firmware/wifi/` |
| **Apache Mynewt `NimBLE`** | `apache/mynewt-nimble` | `1.10.0` (2026-07-21) | `Apache-2.0` | **NO** (100% permissive) | None in `Libraries/` or `contrib/` | Pure C99; build `nimble/host` + `porting/npl/posix` (or GCD NPL) for `bluetoothd`, plus `nimble/controller` for `bt-sim-peer` CI; zero arch-specific asm required |
| **FreeBSD Bluetooth (`ng_ubt`, `sdpd`, `bthidd`, L2CAP/RFCOMM)** | `freebsd/freebsd-src` (`sys/netgraph/bluetooth/`, `usr.sbin/bluetooth/`) | FreeBSD `15.0` / `-current` | `BSD-2-Clause` | **NO** (100% permissive) | Only 4 legacy man pages in `BSD/share/man/`; zero source code | `ng_ubt` → `EdenBTUSB.kext` (C++/IOKit over `IOUSBFamily`); `sdpd`/L2CAP/RFCOMM/`bthidd` compiled as userspace C inside `bluetoothd` dual-arch |
| **AOSP `embdrv/sbc`** | `AOSP platform/packages/modules/Bluetooth` (`system/embdrv/sbc`) | Android 15 / `main` | `Apache-2.0` | **NO** (100% permissive) | None in `Libraries/` or `contrib/` | Standalone pure-C fixed-point SBC encoder/decoder (~15 files, zero Android deps); compiles cleanly with `-O2` on both `arm64` & `amd64` |
| **`google/liblc3`** | `google/liblc3` | `1.1.3` | `Apache-2.0` | **NO** (100% permissive) | None in `Libraries/` or `contrib/` | Standalone zero-dep C99 library (Meson/Makefile); builds `/usr/lib/liblc3.dylib` cleanly on `arm64` & `amd64` |
| **`libopus`** | `xiph/opus` | `1.6.1` (2026-01-14) | `BSD-3-Clause` | **NO** (100% permissive) | **Shared with `P8-MEDIA-3`** (staged once in sysroot `/usr/lib/libopus.dylib`; **do not** re-vendor) | Built with `--disable-asm` or NEON (`arm64`) / SSE2 (`amd64`, `-mno-avx -mno-avx2` for TCG safety) |
| **OpenBSD `uvideo` (UVC 1.1/1.5)** | `openbsd/src` (`sys/dev/usb/uvideo.c`) | OpenBSD `7.8` / `-current` | `ISC` | **NO** (100% permissive) | None in `Kernel/Extensions/`; MJPEG reuses existing sysroot `libjpeg-turbo` | Ported into `EdenUVCVideo.kext` over `IOUSBFamily` async `IsocIO`; zero `libusb` dependency; clean dual-arch `arm64` + `amd64` |
| **EdenOS Glue (`IO80211Family`, `airportd`, `bluetoothd`, `cmio-assistantd`, `CoreWLAN`, `CoreBluetooth`, `IOBluetooth`, `CoreMediaIO`, `AVCapture*`)** | In-tree EdenOS | — | `MPL-2.0` | **NO** (100% permissive) | In-tree | Dual-arch ObjC/C/C++ Mach-O frameworks & LaunchDaemons |

### 5.2 Explicitly Rejected Upstreams (DO NOT IMPORT)

| Rejected Project | License | Reason for Hard Rejection |
| :--- | :--- | :--- |
| **`BlueZ`** | `GPL-2.0-only` | Copyleft GPLv2; violates EdenOS zero-GPL mandate; Linux `AF_BLUETOOTH` coupling. |
| **`BlueKitchen BTstack`** | Non-commercial custom license (Clause 4) | Explicitly forbids commercial/monetary use; fails OSI OSD #6 and EdenOS permissive policy. |
| **FreeBSD `webcamd`** | `GPL-2.0-only` | Userspace wrapper around Linux GPLv2 `uvcvideo`/V4L2 kernel drivers. |
| **`iwd` (Intel Wireless Daemon)** | `LGPL-2.1-or-later` | Deeply coupled to Linux `nl80211` netlink + `AF_ALG` kernel crypto sockets (absent on XNU). |
| **BlueZ `libsbc`** | `LGPL-2.1` / `GPL-2.0` | Replaced cleanly by `Apache-2.0` AOSP `embdrv/sbc`. |

---

## 6. Phased, File-Disjoint Rollout Plan (`P8-PERIPH-1` .. `P8-PERIPH-5`)

### 6.1 Path Disjointness & Coordination with Existing `P8-*` Tracks

- **Zero overlap** with `P8-GPU`, `P8-SUI`, `P8-MEDIA-1..4`, `P8-WEB`, `P8-UX`, `P8-NET-1..4`, `P8-FS`, `P8-DEV`, `P8-DSK`, `P8-HARM`, `P8-HW-1/2/4/5`, `P8-IMG`, `P8-APP`, `P8-SEC`, `P8-VIRT`, and `P8-APPS`.
- **Explicit Scope Split with `P8-HW-3`:** In `Docs/fleet/ROADMAP.md`, `P8-HW-3` (not yet started) originally bundled ACPI/I2C-HID (`IOACPIFamily`/`uacpi` + `EdenI2CHID`) together with Wi-Fi and Bluetooth. Under this blueprint, **`P8-PERIPH-2` and `P8-PERIPH-3` own all Wi-Fi and Bluetooth paths** (`IO80211Family`, `EdenIwlWifi`, `airportd`, `CoreWLAN`, `contrib/wpa_supplicant`, `IOBluetoothFamily`, `bluetoothd`, `IOBluetooth`, `CoreBluetooth`, `contrib/nimble`), narrowing `P8-HW-3` cleanly to `IOACPIFamily`/`contrib/uacpi` + `EdenI2CHID` with **zero path overlap**.
- **Coordinate with `P8-HW-2` on `EdenXHCIPort`:** `P8-HW-2` handles USB Hubs / `RouteString` / UAS; `P8-PERIPH-1` runs after `P8-HW-2` (or owns disjoint isoch/DCI ring files) to add multi-endpoint DCI rings and async `IsocIO`.
- **Coordinate with `P8-MEDIA-2` / `P8-MEDIA-3`:** `P8-PERIPH-4` plugs into `P8-MEDIA-2`'s `AudioServerPlugIn` host and links `P8-MEDIA-3`'s sysroot `libopus.dylib`.
- **Coordinate with `P8-NET-1` / `P8-NET-2`:** `P8-PERIPH-2` links `P8-NET-1`'s sysroot OpenSSL 3.5 LTS + `securityd` Keychain and publishes into `P8-NET-2`'s `configd` `SCDynamicStore`.

### 6.2 Five-Phase Execution Schedule

| Phase | Owned Paths (Strictly Disjoint) | Dependencies | Key Deliverables | Dual-Arch (`arm64` HVF + `amd64` TCG) Deterministic QEMU CI Gate |
| :--- | :--- | :--- | :--- | :--- |
| **`P8-PERIPH-1`**<br>xHCI Multi-EP, Isoch USB & `UAC2` | `Kernel/Extensions/EdenXHCIPort/{XHCI.h,EdenXHCIPort.h,EdenXHCIPort.cpp,EdenXHCIUSBBus.cpp}`, `Kernel/Extensions/IOUSBFamily/src/{IOUSBController.cpp,IOUSBControllerV2.cpp}`, `Kernel/Extensions/EdenUAC2Audio/**`, `tools/tests/HB-P8-PERIPH-1-xhci-isoch-gate.sh` | `P8-HW-2`, `P8-MEDIA-1` | 31-entry per-DCI ring table; `TRB_TYPE_ISOCH` + `MFINDEX` + SS Companion `MaxESITPayload`; real `UIMClosePipe`/`UIMAbortPipe` (`STOP_EP` + `dropFlags`) for alt-setting switches; async scatter-gather `IOUSBController::IsocIO`; `EdenUAC2Audio.kext` (`UAC2` + `UAC1` fallback). | `HB-P8-PERIPH-1-xhci-isoch-gate.sh --arch both`: boots `arm64` HVF + `amd64` TCG with QEMU `qemu-xhci` + `usb-audio` + `usb-kbd` + `usb-storage` simultaneously; verifies multi-EP composite enumeration, `SET_INTERFACE` Alt 0↔1 switch, `>= 50` isoch frames completed (`0` ring overruns/panics/corpses), `FAILS=0`. |
| **`P8-PERIPH-2`**<br>Modern Wi-Fi (`WPA3-SAE` / `802.1X` / `CoreWLAN` / `iwx`) | `contrib/wpa_supplicant/**`, `Kernel/Extensions/IO80211Family/**`, `Kernel/Extensions/EdenIwlWifi/**`, `CoreServices/airportd/**`, `Frameworks/CoreWLAN/**`, `tools/build-wpa-supplicant.sh`, `tools/tests/HB-P8-PERIPH-2-wifi-wpa3-gate.sh` | `P8-NET-1` (OpenSSL 3.5 + Keychain), `P8-NET-2` (`configd`) | Stage `IO80211Family` in `Kernel/Extensions/Makefile`; add mgmt TX/RX + real `outputPacket` L2 bridge; cross-build `wpa_supplicant 2.12` + `hostapd` (`BSD-3-Clause`, linked to OpenSSL 3.5); delete `wpa_crypto.c`; wire `airportd` to `configd` + `securityd` Keychain; complete `CoreWLAN` (`CWConfiguration`, `CWNetworkProfile`, `CWEventDelegate`, FREEDOM no-TCC scan); port OpenBSD `if_iwx`/`if_iwm` (`ISC`) into `EdenIwlWifi.kext`; upgrade `IO80211VirtualRadio` to `hwsim` dual-peer. | `HB-P8-PERIPH-2-wifi-wpa3-gate.sh --arch both`: runs real `wpa_supplicant 2.12` ↔ `hostapd 2.12` over `IO80211VirtualRadio` `hwsim` medium; verifies **real WPA3-SAE Dragonfly Commit/Confirm**, PMF (802.11w), AES-CCMP encrypted IPv4 echo roundtrip, `CoreWLAN` scan/join/event delegate without TCC, Keychain persistence (zero plaintext `.conf`), and `SCDynamicStore` link publish (`FAILS=0`, `0` corpses). |
| **`P8-PERIPH-3`**<br>Bluetooth Core (`NimBLE` + Classic + `CoreBluetooth` / `IOBluetooth`) | `contrib/nimble/**`, `Kernel/Extensions/EdenBTUSB/**`, `Services/bluetoothd/**`, `Frameworks/CoreBluetooth/**`, `Frameworks/IOBluetooth/**`, `tools/build-nimble.sh`, `tools/tests/HB-P8-PERIPH-3-bluetooth-core-gate.sh` | `P8-PERIPH-1`, `P8-NET-1`, `P8-UX-3` (`hidd`) | Build `EdenBTUSB.kext` (FreeBSD `ng_ubt` `BSD-2-Clause` over `IOUSBFamily`); cross-build `Apache NimBLE 1.10.0` (`Apache-2.0`); build `bluetoothd` (NimBLE BLE 5.4 host + FreeBSD Classic SDP/L2CAP/RFCOMM/`bthidd` + Keychain LTK/LinkKey + VHCI loopback); implement `CoreBluetooth.framework` & `IOBluetooth.framework` (FREEDOM `AllowedAlways`). | `HB-P8-PERIPH-3-bluetooth-core-gate.sh --arch both`: launches `bluetoothd --hci-transport=vhci` ↔ `bt-sim-peer` (NimBLE software controller + Classic responder); verifies `CBCentralManager` scan → connect → GATT read/write/notify (`>= 5` packets), `CBL2CAPChannel` 4 KiB SHA-256 loopback, `IOBluetoothDeviceInquiry` + SDP lookup, and HOGP/Classic HID key injection into `hidd` (`FAILS=0`, `0` corpses). |
| **`P8-PERIPH-4`**<br>Bluetooth Audio (`A2DP` / `HFP` / `LE Audio` `AudioServerPlugIn`) | `contrib/aosp-sbc/**`, `contrib/liblc3/**`, `Services/bluetoothd/audio/**`, `Services/EdenBTAudioDriver/**`, `tools/build-bt-audio-codecs.sh`, `tools/tests/HB-P8-PERIPH-4-bt-audio-gate.sh` | `P8-PERIPH-3`, `P8-MEDIA-2` (`coreaudiod`), `P8-MEDIA-3` (`libopus`) | Cross-build AOSP `embdrv/sbc` (`Apache-2.0`) + `google/liblc3 1.1.3` (`Apache-2.0`) and link sysroot `libopus 1.6.1`; implement AVDTP/A2DP + HFP + LE Audio BAP in `bluetoothd/audio/`; build `/Library/Audio/Plug-Ins/HAL/EdenBTAudio.driver` (`AudioServerPlugIn` C-COM over `mach_vm_remap` SPSC ring). | `HB-P8-PERIPH-4-bt-audio-gate.sh --arch both`: connects simulated A2DP/LC3 headset over VHCI; verifies `CoreAudio` discovers `EdenOS Sim Headphones`, streams 48 kHz 1 kHz sine tone via `AudioQueue` → `coreaudiod` → `EdenBTAudio.driver` → `bluetoothd` SBC & LC3 encode → `bt-sim-peer` decode with SNR `> 30 dB` and `0` xruns (`FAILS=0`). |
| **`P8-PERIPH-5`**<br>Camera (`UVC` + `CoreMediaIO` + `AVCaptureSession` + Virtual `CMIO`) | `Kernel/Extensions/EdenUVCVideo/**`, `Services/cmio-assistantd/**`, `Services/EdenVirtualCamera/**`, `Frameworks/CoreMediaIO/**`, `Frameworks/AVFoundation/{AVCaptureSession*,AVCaptureInput*,AVCaptureOutput*,AVCaptureDevice*,AVCaptureVideoPreviewLayer*}`, `Frameworks/CoreMedia/CMSimpleQueue.{h,c}`, `Frameworks/CoreVideo/CVPixelBuffer.m` (YUY2 entry), `tools/tests/HB-P8-PERIPH-5-camera-cmio-gate.sh` | `P8-PERIPH-1`, `P8-MEDIA-4` (`CVPixelBufferPool`) | Port OpenBSD `uvideo` (`ISC`) into `EdenUVCVideo.kext` (isoch/bulk + MJPEG via sysroot `libjpeg-turbo`); build `cmio-assistantd` + `CoreMediaIO.framework` (`CMIOHardware` DAL + `CMIOExtension`) + `CMSimpleQueue`; implement `AVCaptureSession` / `AVCaptureDeviceDiscoverySession` / `AVCaptureVideoDataOutput` / `AVCaptureAudioDataOutput` / `AVCaptureVideoPreviewLayer` (FREEDOM authorized + user mute toggle); build `EdenVirtualCamera.cmio` 60 fps NV12 test-pattern provider. | `HB-P8-PERIPH-5-camera-cmio-gate.sh --arch both`: enumerates `EdenVirtualCamera` via `AVCaptureDeviceDiscoverySession` & `CMIOObjectGetPropertyData`; runs `AVCaptureSession` with `AVCaptureVideoDataOutput`; verifies `>= 30` zero-copy `IOSurface`-backed `'420v'` (`NV12`) frames with monotonic PTS, pixel checksum match on SMPTE pattern, user mute toggle -> black frames without auth denial, and clean session teardown (`FAILS=0`, `0` corpses). |

### 6.3 Bare-Metal Hardware Readiness Checklist (Post-CI Hardware Matrix)
Once `P8-PERIPH-1..5` pass deterministic QEMU dual-arch CI (`arm64` HVF + `amd64` TCG):
- **Wi-Fi:** Intel AX200/AX210 PCIe (`EdenIwlWifi.kext`) real WPA3-SAE router join + HTTPS transfer (`100 MiB`) + sleep/wake reconnect.
- **Bluetooth:** Intel AX210 / Realtek RTL8761B USB HCI dongle (`EdenBTUSB.kext`) pairing with real BLE keyboard/mouse + A2DP headphones (`SBC`/`LC3`).
- **Camera & UAC2:** Standard Logitech C920 / C270 UVC 1.1 webcam (`EdenUVCVideo.kext`, 1080p30 MJPEG & 720p30 YUY2) + USB-C UAC2 DAC (`EdenUAC2Audio.kext`, 48 kHz/96 kHz stereo) verified live inside `AVCaptureSession` and WebRTC `getUserMedia()`.
