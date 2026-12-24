# Track: Boot EdenOS on amd64 hardware

Branch `track/amd64-boot`. Rules: `AGENTS.md`, section "Tracks". Tickets with a `P` number are described in `Docs/fleet/HARD-BLOCKERS.md`.

Brings EdenOS from a USB stick to the `login:` prompt on a physical amd64 laptop.

## Current defects
- EdenOS has no recorded boot on physical amd64 hardware. The last `L1-laptop` pass was in QEMU on 2026-11-27 and is older than the loader rewrite of 2026-12-20.
- The current USB image builds and passes its image checks, but it has not been started on a laptop.
- Touchpads connected over I2C have no driver on `main`.

## Work items
| # | Ticket | Problem | Required work | Status |
|---|---|---|---|---|
| 1 | `P1-HW-1`, step 2 | The USB image is untested on hardware | Boot the reference laptop (Intel Ice Lake, i5-1035G1) and collect `loader.log` and the last screen | WAITING (hardware test) |
| 2 | `P1-HW-1`, loader port | There is no fallback if the EdenOS loader fails on hardware | Review and integrate the x86_64 port of the PureDarwin loader (local branch `pd-import`), with a licence check of each file | READY FOR REVIEW |
| 3 | `P1-HW-1`, touchpad | No I2C touchpad support | Review and integrate the HID-over-I2C stack (local branch `pd-import`), with a licence check of each file | READY FOR REVIEW |
| 4 | `P1-HW-1`, step 3 | Failures found on hardware | Fix the first reported failure, add a check for it and repeat | WAITING (result of step 2) |
| 5 | `P1-HW-1`, follow-up | The desktop is untested on a UEFI framebuffer | Start the desktop on the framebuffer provided by the firmware | WAITING (`login:` reached) |

## Out of scope
- Wi-Fi, Ethernet, audio, Bluetooth and GPU drivers (separate pull requests)
- Installation to the internal disk. Tests must not write to it.

## Acceptance criteria
- The reference laptop reaches `login:` from the USB stick, with `loader.log` and a photo as evidence.
- The USB image is reproducible from a clean checkout and `HB-P1-HW-1-laptop-usb-build-gate.sh` passes.
- Imported files keep their licence headers. No GPL or AGPL code is added.

## Dependencies
Hardware tests need the reference laptop.

## Log
One entry for each ticket: commit, test log before the change, test log after it, review result, manual check.

- **2026-12-24 — Ticket #2 (`P1-HW-1`, loader port)**: Commit `721a9a8a1`. Integrated PureDarwin `xnu-loader` `x86_64` port from `pd-import` (`ae8e6b578..c65deffad`) with `--loader xnu-loader` wiring in `tools/xnu-boot.sh` and `tools/image/usbdisk.py`, `-mno-avx2 -mno-fma` and clean-clone LLVM toolchain discovery in `tools/bootloader/xnu-loader/build.sh`, provenance entry in `LICENSES.md`, and new `tier0` host gate `tools/tests/HB-P1-HW-1-xnu-loader-gate.sh`. File-by-file licence audit: 103 files under `tools/bootloader/xnu-loader/` (91 BSD-3-Clause, 1 `LicenseRef-TTYP0`, 4 upstream licence texts, 7 EdenOS MPL-2.0) + 3 EdenOS MPL-2.0 files (`booter_kext.h`, `booter_kext_test.c`, `HB-P1-HW-1-xnu-loader-gate.sh`); 0 GPL/AGPL/LGPL source files and 0 excluded `gnu-efi` directories. Before log: `/Users/ariya/eden-os/tracks/amd64-boot/build/evidence/p1-hw-1-loader-before.log` (FAIL, 0/5). After log: `/Users/ariya/eden-os/tracks/amd64-boot/build/evidence/p1-hw-1-loader-after.log` (PASS, 11/11, zero QEMU boots). Static/portability checks: `verify-code.sh` PASS, `check-format.sh` PASS, `macbuild-audit.py --host-portability` PASS (0 findings), default `HB-P1-HW-1-laptop-usb-build-gate.sh` PASS. Status: `READY FOR REVIEW`.
- **2026-12-24 — Ticket #3 (`P1-HW-1`, touchpad)**: Pending commit on `track/amd64-boot` (integrated from `pd-import` commit `da8a94579`, upstream `PureDarwin/PureDarwin` `37aa1bf7`). Integrated `PDI2CFamily`, `PDDesignWareI2C`, `PDI2CHID`, and `IOACPIFamily/PDACPII2C.cpp` into dual-arch `Kernel/Extensions/Makefile`, resolved `LICENSES.md` merge conflict with Ticket #2, and fixed review defects: integer-overflow-safe `setReport()` length check and `NULL` guards in `PDI2CHIDDevice` (`readInput`/`interruptAction`/`timerAction`), `txLen+rxLen`/timeout overflow and `NULL` buffer checks in `PDI2CController::transfer()` and `PDDesignWareI2C::transferLocked()`, non-DesignWare MMIO cleanup in `PDDesignWareI2C::start()`, and `NULL` guards in `PDACPII2C.cpp`. File-by-file licence audit (20 imported/modified files + 2 new EdenOS test files): 4 MIT (`PDI2CFamily/{PDI2CController.cpp,include/PDI2CController.h}`, `PDI2CHID/{PDI2CHIDDevice.cpp,PDI2CHIDDevice.h}`), 1 MPL-2.0 OR BSD-2-Clause (`PDDesignWareI2C/PDDesignWareI2C.h`), 2 PureDarwin MPL-2.0 (`PDDesignWareI2C/PDDesignWareI2C.cpp`, `IOACPIFamily/PDACPII2C.cpp`), 5 EdenOS MPL-2.0 (`{PDI2CFamily,PDDesignWareI2C,PDI2CHID}/Makefile`, `p1_hw1_i2c_hid_test.c`, `HB-P1-HW-1-i2c-hid-gate.sh`), 3 XML `Info.plist`, 2 licence texts (`LICENSES/MIT.txt`, `LICENSES/BSD-2-Clause.txt`), 5 existing EdenOS files updated (`ACPIPlatformExpert.cpp`, `IOACPIFamily/Makefile`, `Kernel/Extensions/Makefile`, `Kernel/_PROVENANCE`, `LICENSES.md`); 0 GPL/AGPL/LGPL. Before log: `/Users/ariya/eden-os/tracks/amd64-boot/build/evidence/p1-hw-1-i2c-hid-before.log` (FAIL, 1/13). After log: `/Users/ariya/eden-os/tracks/amd64-boot/build/evidence/p1-hw-1-i2c-hid-after.log` (PASS, 9/9, zero QEMU boots). Dual-arch `verify-bin.sh` PASS (0 leaks, 0 AVX on `amd64`), `verify-code.sh --asan` PASS, `macbuild-audit.py --host-portability` PASS, `HB-P1-HW-1-laptop-usb-build-gate.sh` PASS. Status: `READY FOR REVIEW`.
