# Intel Wi-Fi driver design (EdenIntelIwx)

Scope: physical Intel Wi-Fi devices supported by OpenBSD `if_iwx(4)`: the
Qu/QuZ (9560/AX200/AX201), TY/SO (AX210/AX211/AX411), MA and BZ (BE200-class)
families, all 18 PCI IDs in OpenBSD `iwx_devices[]` and
`EdenIntelIwx/Info.plist`, WPA2-PSK and open networks. OpenBSD net80211 has no
6 GHz channel numbers yet, so the driver advertises 2.4/5 GHz only. WPA3 on
hardware is out of scope for this slice.

## Pieces

`Kernel/Extensions/EdenIntelIwx.kext` is a separate kext layered on the
existing `IO80211Family` controller. It contains:

1. **OpenBSD `if_iwx(4)`** (`driver/if_iwx.c` 1.230, `if_iwxreg.h` 1.75,
   `if_iwxvar.h` 1.50): PCI attach, firmware load, firmware host commands,
   scan, authentication/association TX/RX, TX aggregation, RX, hardware
   CCMP and key installation.
2. **The net80211 subset `if_iwx` needs** (`net80211/`): core state machine
   (`ieee80211.c`, `ieee80211_proto.c`, `ieee80211_node.c`), input/output
   (`ieee80211_input.c`, `ieee80211_output.c`), station crypto and RSN
   supplicant (`ieee80211_crypto*.c`, `ieee80211_pae_input.c`,
   `ieee80211_pae_output.c`), rate control (`ieee80211_amrr.c`,
   `ieee80211_ra.c`, `ieee80211_ra_vht.c`, `ieee80211_rssadapt.c`), and
   regulatory tables. `ieee80211_ioctl.c` and hostap-only code are not
   imported.
3. **Crypto helpers** (`crypto/`): OpenBSD AES, ARC4, CMAC, HMAC, key wrap
   and Michael, with the small wrappers needed by net80211.
4. **Compatibility runtime** (`compat/`): OpenBSD `if_media` and tree
   helpers, a recursive net80211 lock, a single kernel worker for OpenBSD
   timeouts/tasks, mbuf conversions over the XNU KPI, and the `ifnet`
   input/link hooks. PCI config, BAR mapping, 64-bit DMA through
   `IODMACommand`, MSI/legacy interrupts through an `IOWorkLoop`, and
   firmware reads through the XNU VFS live in `EdenIntelIwxIokit.cpp`.
5. **Glue** (`EdenIntelIwx.cpp`, `compat/eden_iwx_glue.c`): binds the
   OpenBSD driver to `IO80211Controller` and exposes plain-C calls so the
   C++ side never includes OpenBSD headers.

The existing `IO80211VirtualRadio` remains unchanged as the QEMU test radio.

## How it plugs into IO80211Family

`EdenIntelIwx` subclasses `IO80211Controller`. `start()` opens the
`IOPCIDevice`, registers the IOKit DMA/interrupt context, attaches the
OpenBSD softc, waits for the root file system, runs the deferred firmware
hook, and only then calls `IO80211Controller::start()` so the published
interface gets the MAC address. The base class keeps its small userspace
ABI (`struct io80211com`); the OpenBSD `struct ieee80211com` lives inside
the softc. `onRefreshStateLocked()` mirrors state, BSSID, SSID, channel,
RSSI, rate, RSN IE and counters into the base view before ioctl reads.

* **Scan.** `IO80211_IOC_SCAN_REQ` calls `onStartScan()`. The glue brings
  the interface up, starts an OpenBSD scan, waits for the new
  `eden_iwx_note_scan_done()` hook in `iwx_endscan()`, then copies nodes
  from `ic_tree` into `_scanCache` as `io80211_bss_info` records.
* **Association and WPA2.** `IO80211_IOC_GET_CAPS` advertises
  `IO80211_CAP_KERNEL_SUPPLICANT`. `airportd` computes the PMK from the
  passphrase and passes it in the extended `io80211_assoc_req`
  (`pmk[32]`, `pmk_set`, `IO80211_ASSOC_FLAG_KERNEL_SUPPLICANT`).
  `onRequestAssoc()` sets the desired SSID/BSSID and RSN parameters in
  the OpenBSD `ic`, then kicks scan/join. OpenBSD net80211 performs
  open-system auth, association, the WPA2-PSK 4-way handshake and
  hardware key installation itself. `airportd` polls `GET_STATE` until
  the port is authorized; the virtual-radio userspace handshake path is
  kept for callers without the capability.
* **Data path.** TX: `IO80211Controller::outputPacket()` is overridden;
  `eden_iwx_output()` checks link/port state and enqueues into the
  OpenBSD `if_snd`, where `iwx_start()` calls `ieee80211_encap()` and
  `iwx_tx()`. RX: firmware -> `iwx_intr` -> `ieee80211_inputm()` ->
  `if_pdinput` -> `EdenIntelIwx::handleInput()` ->
  `IO80211Interface::inputPacket()`. EAPOL frames are consumed by
  net80211's kernel supplicant and are not exposed to the network stack.
* **Radio and lifecycle.** `onSetRadioPower()` brings the firmware
  interface up or stops it. `stop()` detaches net80211/ifnet, clears
  callbacks and frees the softc after purging worker items. Link changes
  arrive through `if_pdlinkchange` and publish IOKit link state without
  taking the base `_wifiLock` (avoiding lock inversion with the net80211
  lock).

## Other Intel laptops

OpenBSD `if_iwx` covers the modern Intel families above without LinuxKPI;
all 18 product IDs are matched and every driver firmware macro has its
unmodified image staged. PureDarwin's `PDFBSDiwlwifi` shows a broader
LinuxKPI/Linux `iwlwifi` path (including pre-iwx chips); EdenOS has no
LinuxKPI layer and this PR does not import GPL `mac80211` or LinuxKPI, so
that remains the BSD-3-Clause fallback option if the 90% speed target is
missed.

## Firmware

Intel's binaries are stored unmodified under
`/System/Library/Firmware/non-oss/intel-wifi` with
`LICENCE.iwlwifi_firmware` and a README: linux-firmware tag `20251021`
matching OpenBSD `iwx-firmware-20251021p0`, covering every firmware and
PNVM name referenced by `if_iwxvar.h` for the Qu/QuZ, TY/SO, MA and BZ
families. `loadfirmware()` first looks for the OpenBSD name and then maps
`iwx-<name>` to the upstream `iwlwifi-<name>.ucode` or `.pnvm`, so the
shipped files keep their original names and bytes. The build stages the
folder into the sysroot/installer.
