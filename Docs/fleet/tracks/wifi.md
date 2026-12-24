# Track: Wi-Fi driver

Branch `track/wifi`. Rules: `AGENTS.md`, section "Tracks". Tickets with a `P` number are described in `Docs/fleet/HARD-BLOCKERS.md`.

Adds a hardware driver for Intel Wi-Fi 6/6E/7 devices through the OpenBSD
`if_iwx` port in `Kernel/Extensions/EdenIntelIwx.kext`, layered on
`IO80211Family` and `airportd`. It matches all 18 OpenBSD `iwx_devices[]`
PCI IDs (Qu/QuZ, TY/SO, MA and BZ families) and stages their full firmware
and PNVM set, not just the AX201.

## Current defects
- EdenOS has no driver for physical Wi-Fi hardware. `IO80211Family` contains only a simulated radio. The hardware join and speed run remain untested until the reference laptop is available.

## Work items
| # | Ticket | Problem | Required work | Status |
|---|---|---|---|---|
| 1 | `P2-HW-4`, step 1 | It is not defined how the driver connects to `IO80211Family` and `airportd` | Write a design of at most two pages, including the required parts of `net80211` | READY FOR REVIEW |
| 2 | `P2-HW-4`, licences | The current firmware licence has not been read | Read `LICENCE.iwlwifi_firmware` and check the header of every file to be imported | READY FOR REVIEW |
| 3 | `P2-HW-4`, step 2 | No driver | Port OpenBSD `if_iwx`, load the firmware, scan, join a WPA2 network and obtain an address | READY FOR REVIEW; hardware join/address check pending on reference laptop |
| 4 | `P2-HW-4`, step 3 | Speed is unknown | Measure with `iperf3` and compare with a Mac mini on the same network | WAITING (hardware test) |

## Out of scope
- WPA3 on hardware
- Code from Linux `mac80211` or `itlwm` (GPL-2.0)

## Acceptance criteria
- The reference laptop joins a WPA2 network and obtains an address.
- Median `iperf3` speed is at least 90% of the Mac mini in both directions. If not, the driver is replaced with a port of `iwlwifi` (BSD-3-Clause).
- The firmware is unmodified, stored separately and accompanied by its licence.

## Dependencies
Hardware tests need "Boot EdenOS on amd64 hardware".

## Log

### Ticket 1 — design (READY FOR REVIEW)
- Commit: `dd55f9fc2`.
- Deliverable: `Docs/design/wifi-iwx.md` (100 lines, 683 words, <= 2 pages). It lists the OpenBSD `if_iwx` files, the required `net80211`/crypto subset, the `IO80211Controller` bridge, the `IO80211_CAP_KERNEL_SUPPLICANT` / PMK association ABI, scan/link/state hooks, the full 18-ID Intel device scope, the firmware directory and the PureDarwin LinuxKPI evaluation. Updated in `293dab106`.
- Tests: `sh tools/tests/HB-L6-wifi-driver-gate.sh` before the change failed (`../evidence/wifi-driver-gate-before.log`: `6 PASS`, `27 FAIL`, `HB-L6-WIFI-DRIVER-GATE FAIL`); after the change passes all design/licence/ABI checks (`../evidence/wifi-driver-gate-after.log`: `HB-L6-WIFI-DRIVER-GATE ALL-PASS`).
- Review: pending independent review.

### Ticket 2 — licences (READY FOR REVIEW)
- Commits: `dd55f9fc2`, `293dab106`.
- `LICENCE.iwlwifi_firmware` fetched from linux-firmware `LICENSES/LICENCE.iwlwifi-firmware` (SHA256 `16d5040c7cf851fc693b7542e20870935b99802533ea1bfd231c377a2305e5c5`): Copyright (c) 2006-2021 Intel Corporation, unmodified binary redistribution with notice/disclaimer, no reverse engineering, limited patent licence.
- Per-file audit in `Docs/design/wifi-iwx-licences.md`; `LICENSES.md` has the kext and firmware rows. Every imported file keeps its original header. Three OpenBSD `if_iwx` files are dual BSD-3-Clause/GPLv2 and the BSD-3-Clause side is selected; no GPL-only, `mac80211` or `itlwm` code is compiled. PureDarwin's `PDFBSDiwlwifi` was evaluated (LinuxKPI/Linux `iwlwifi`); no PureDarwin Wi-Fi source is imported because EdenOS has no LinuxKPI layer.
- Firmware: 22 unmodified files in `SystemLibrary/Firmware/non-oss/intel-wifi/` (Qu/QuZ/TY/SO/MA/BZ `.ucode` and `.pnvm`, from linux-firmware tag `20251021`, matching OpenBSD `iwx-firmware-20251021p0`), with `LICENCE.iwlwifi_firmware` (SHA256 `16d5040c7cf851fc693b7542e20870935b99802533ea1bfd231c377a2305e5c5`) and `README`; all 22 SHA256/size pairs are checked by the host gate; `SystemLibrary/Makefile` stages the folder into the sysroot and installer image root.
- Tests: before/after logs above (firmware/licence checks failed before and pass after).
- Review: pending independent review.

### Ticket 3 — port (READY FOR REVIEW; hardware join/address check pending)
- Commits: `dd55f9fc2`, `293dab106`; merged `origin/main` at `24bd7eadc` (no conflicts).
- New kext `Kernel/Extensions/EdenIntelIwx` with OpenBSD `if_iwx` 1.230 (`if_iwx.c`, `if_iwxreg.h`, `if_iwxvar.h`), OpenBSD net80211 + crypto subset, PureDarwin-compatible runtime, OpenBSD `fls` shim, and IOKit PCI/BAR/64-bit DMA/MSI-or-legacy interrupt/VFS firmware glue.
- Other Intel laptops: `Info.plist` now matches all 18 OpenBSD `iwx_devices[]` IDs (AX200/AX201/9560 Qu/QuZ, AX210/AX211/AX411 TY/SO, MA and BZ BE200-class) and the installer stages all 22 firmware/PNVM images referenced by `if_iwxvar.h` (the never-published `ma-a0-fm-a0` AX231 image is the only absent macro). OpenBSD net80211 lacks 6 GHz channel numbers, so 6 GHz is not advertised. PureDarwin's LinuxKPI `iwlwifi` port was evaluated for pre-iwx Intel chips; it needs a LinuxKPI layer EdenOS lacks and remains a future BSD-3-Clause fallback, not an import.
- Hardware-path review fixes: `m_clget` fails cleanly when cluster allocation leaves `M_EXT` clear; `refcnt_finalize` releases its caller reference before waiting; DMA maps cap segments at 32 and reject oversized maps; scan wait raised to 12 s; `stop()`/failure paths unregister interrupts before freeing the softc; base `ASSOC` no longer fakes RUN/link-up for kernel-supplicant open networks. The host gate grew from 50 to 75 checks with these contracts, all firmware hashes and all 18 PCI IDs (pre-fix `../evidence/wifi-driver-gate-prefix.log`: 7 FAIL; post-fix `../evidence/wifi-driver-gate-after.log`: 75 PASS, `HB-L6-WIFI-DRIVER-GATE ALL-PASS`).
- `IO80211Family`: `IO80211_CAP_KERNEL_SUPPLICANT`, extended `io80211_assoc_req` (flags/pmk_set/pmk), `onRefreshStateLocked()` hook. `airportd` derives the WPA2 PMK with `wpa2_derive_pmk` for kernel-supplicant controllers, passes it in ASSOC and polls `GET_STATE` for RUN + port authorized; the virtual-radio userspace handshake path is unchanged.
- OpenBSD `if_iwx` changes: local includes, `m_cookie(m)` for XNU mbufs, `eden_iwx_note_scan_done()` hook in `iwx_endscan()`, `static const` device-config tables; `eden_iwx_glue.c` adds `ieee80211_ifdetach`/`if_detach` teardown and a local `fls()` needed by kernelcache linking.
- Builds: `EdenIntelIwx.kext` compiled for `arm64` and `amd64`; `IO80211Family.kext` and `airportd` rebuilt for both; `EdenIntelIwx` resolves in the arm64 kernelcache (`org.edenos.driver.EdenIntelIwx`, 0 unresolved symbols); firmware staged.
- Tests: host contract gate pre-fix FAIL -> post-fix ALL-PASS (above, 75 checks); arm64 QEMU `HB-L6-wifi-gate.sh --arch arm64` PASS after the final changes (virtual-radio CoreWLAN probe, all Intel firmware staging, 0 panics; log `../gate-arm64.log`); `amd64` build-only check `../evidence/wifi-amd64-build.log` PASS (no amd64 VM boot); `verify-bin.sh` PASS for both `x86_64` and `arm64` `EdenIntelIwx`, `IO80211Family` and `airportd` (0 host leaks, 0 AVX).
- Supporting build/test fixes: `IO80211Family/Makefile` now passes the explicit `x86_64` target for `amd64` builds; `rvn.kext.mk` orders `Info.plist` after the kext folder so parallel kext builds cannot race; `HB-L6-wifi-gate.sh` starts the lazy `com.apple.airportd` launchd job before waiting for its socket, checks firmware staging, requires `EdenIntelIwx` in the arm64 kernelcache manifest, and supports `--build-only` for the `amd64` build check.
- Not testable here: real firmware load, scan, WPA2 4-way join and DHCP address require the `amd64` reference laptop; other Intel device families are covered statically by the 18-ID/firmware contract checks only. No PHY/link evidence yet; keep this ticket open until the user's laptop check.
- Review: pending independent review.

### Ticket 4 — speed test (WAITING, hardware test)
- No hardware run yet. Required measurement: 3 `iperf3` runs each direction on the laptop and the Mac mini on the same router/band/spot, record PHY mode and link rate for both, compare medians; pass mark laptop median >= 90% of Mac mini in both directions. If missed, replace with BSD-3-Clause `iwlwifi` port (never Linux `mac80211` or `itlwm`).
