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
| 2 | `P1-HW-1`, loader port | There is no fallback if the EdenOS loader fails on hardware | Review and integrate the x86_64 port of the PureDarwin loader (local branch `pd-import`), with a licence check of each file | REVIEW FAILED (AVX gate misses AVX mnemonics outside its whitelist — see Log) |
| 3 | `P1-HW-1`, touchpad | No I2C touchpad support | Review and integrate the HID-over-I2C stack (local branch `pd-import`), with a licence check of each file | READY FOR REVIEW |
| 4 | `P1-HW-1`, step 3 | Failures found on hardware | Fix the first reported failure, add a check for it and repeat | WAITING (result of step 2) |
| 5 | `P1-HW-1`, follow-up | The desktop is untested on a UEFI framebuffer | Start the desktop on the framebuffer provided by the firmware | WAITING (`login:` reached) |
| 6 | `AMD64-BUILD-1` | The amd64 build uses the arm64 SDK, and the architecture check accepts it | See "Build repair" below. **Do this first** | OPEN |
| 7 | `AMD64-BUILD-2` | The amd64 kernel and drivers are not part of the `sysroot` target, so a successful build keeps an old kernel | See "Build repair" below. After ticket `AMD64-BUILD-1` | OPEN |
| 8 | `AMD64-BUILD-3` | The amd64 `Foundation` links to itself and its build stops | See "Build repair" below. After ticket `AMD64-BUILD-1` | OPEN |
| 9 | `AMD64-BUILD-4` | No run builds amd64 from scratch, and two prebuilt packages are missing | See "Build repair" below. Last | OPEN |
| 10 | `P1-HW-6` | The I2C touchpad code stops `IOACPIFamily` from loading, and the kernel panics | See "Boot failures" below. Before the touchpad code is merged or put in an image | FIXED IN QEMU, AWAITING LAPTOP CHECK |
| 11 | `P1-HW-7` | The kernel does not turn on `EFER.NXE` on the boot CPU | See "Boot failures" below | FIXED IN QEMU, AWAITING LAPTOP CHECK |
| 12 | `P1-HW-8` | An early kernel panic is not visible without a serial port | See "Boot failures" below | FIXED IN QEMU, AWAITING LAPTOP CHECK |
| 13 | `P1-HW-9` | An image with the PureDarwin loader hangs at the kernel handoff | See "Boot failures" below | FIXED IN QEMU, AWAITING LAPTOP CHECK |

## Build repair (`AMD64-BUILD-1` to `AMD64-BUILD-4`, before items 1, 4 and 5)
Found on 2026-12-24 while building the laptop image from merged sources. One ticket at a time, each with a check that fails before the change.

1. **`AMD64-BUILD-1`, SDK.** `cmake/toolchains/eden-x86_64.cmake:18` and `tools/cold-build-gate.sh` use `EdenOS.sdk`, which is a link to `ravynOS-arm64.sdk` in every build folder. `ravynOS-amd64.sdk` has 9 files and no headers. `tools/kbuild-amd64.sh:11-17` falls back to the arm64 SDK and line 53 copies it into `out/amd64-sdk` only once. In this track that copy holds 109 arm64 libraries.
   - Give amd64 its own `EdenOS-amd64.sdk`, a real folder that the build fills. Use it in CMake, the Makefiles, `kbuild-amd64.sh` and the gates. Remove the arm64 fallback and stop with a clear message if the SDK is missing.
   - `cold-build-gate.sh` picks the forbidden architecture from the resolved folder name, so a link to the arm64 SDK passes on amd64. Use the `--arch` argument instead.
   - Proof: the corrected check fails on the present folder. After a build, no library in the amd64 SDK is arm64 only, and `AppKit` links. Evidence of the failure: `/Users/ariya/eden-os/build/evidence/p2-live-65-build-amd64.log` ("building for macOS-x86_64 but attempting to link with file built for macOS-arm64").
2. **`AMD64-BUILD-2`, kernel.** `CMakeLists.txt:86` adds the kernel to `sysroot` only for arm64. Add `kbuild-amd64.sh` and the amd64 drivers in the same way, with source dependencies so that a changed kernel source causes a rebuild. Proof: change a kernel source, build `sysroot`, and the staged kernel is new.
3. **`AMD64-BUILD-3`, Foundation.** The link reports "Foundation is linking with itself" and the check in `Frameworks/Foundation/Makefile` (from `track/apps`, `9ad8589c2`) stops with "self-referential LC_LOAD_DYLIB". The cause is not known. Compare the arm64 link, and check the automatic link entries of the embedded Swift objects and the loop with `CFNetwork`. Do not remove or weaken the check. `Foundation` is also in use on `track/apps`: change only the link settings.
4. **`AMD64-BUILD-4`, clean build.** Run `tools/cold-build-gate.sh --arch amd64` to the end in a track folder, then add it to the nightly run. `swift-core-6.2.0-amd64-e36fd1b7cc6e` and `cups-2.4.21-amd64-c1f97fb56fb3` return 404 from the `prebuilt-deps` release. Until they are uploaded, copy `/Users/ariya/eden-os/build/prebuilt-cache` into this track's `../build`. Uploading needs approval.

No amd64 result counts as done until its build passes the check of `AMD64-BUILD-1`.

## Boot failures (`P1-HW-6` to `P1-HW-9`)
Found on 2026-12-24, after an image built from merged sources stopped on the reference laptop. The last loader line was `memmap: 87 descriptors`, followed by two green rectangles: loader marks 0 (boot services ended) and 10 (kernel copied, jump next). The four failures were reproduced in QEMU (TCG, 8 GiB, 4 CPUs, USB stick on xHCI). Evidence and scripts: `../build/evidence/p1-hw-boot-20261224/`.

1. **`P1-HW-6`, touchpad code.** `Kernel/Extensions/IOACPIFamily/PDACPII2C.cpp:155` calls `new IOPlatformDevice`. The kernel does not export that constructor (`__ZN16IOPlatformDeviceC1Ev`), so `IOACPIFamily` fails to link at boot and the kernel panics with `Unable to find driver for this platform: "ACPI"`. The build reports no error. In QEMU the panic leaves the same two green rectangles on the screen as on the laptop. The same sources without the I2C code reach `login:`.
   - Create the device in a way that the exported symbols allow.
   - Add a build check that every symbol a driver needs is exported by the kernel or by a driver it depends on.
   - Proof: the check fails on `55eca6b92`; after the fix the image reaches `login:` in QEMU.
2. **`P1-HW-7`, no-execute bit.** `Kernel/xnu/osfmk/x86_64/start.s` skips `SWITCH_TO_64BIT_MODE` for the boot CPU, which is where `EFER.NXE` was set. `physmap_init()` then uses page table entries with the no-execute bit. The kernel works only if the firmware has already set `EFER.NXE`; OVMF does. With the bit cleared at `vstart` in QEMU, the kernel stops with a triple fault. This is not known to affect the reference laptop: it froze, and a triple fault normally restarts a machine.
   - Set `EFER.NXE` on the boot CPU before the first page table that uses the no-execute bit.
   - Proof: `ab.py cleared` stops before the fix and boots after it.
3. **`P1-HW-8`, hidden panic.** With `-v` on the command line and no serial port, a panic before the console takes over the screen shows nothing. The panic of `P1-HW-6` was readable only on the serial port.
   - Show panic text on the firmware framebuffer from the point where it is mapped (`PE_create_console`).
   - Proof: an image with the `P1-HW-6` defect shows the panic text on a QEMU screen without a serial port.
4. **`P1-HW-9`, PureDarwin loader.** An image built with `--loader xnu-loader`, without the I2C code, printed `[EBS] firmware sp` as its last line and had no kernel output after 400 seconds. The same sources with the EdenOS loader reached `login:` in 39 seconds. The cause is not known. `tools/tests/HB-P1-HW-1-xnu-loader-gate.sh` is a host test and does not boot the image.
   - Find the cause and add a QEMU boot to `login:` to the loader's gate.

### Fixes
Evidence: `../build/evidence/p1-hw-fix-20261224/`. All results are from QEMU (TCG). None has been confirmed on the reference laptop.

- **`P1-HW-6`:** the I2C nub is a subclass of `IOPlatformDevice` that overrides the two methods the kernel does not export. `tools/tests/HB-P1-HW-6-kext-symbols-gate.sh` fails on the old source and passes on the new one. The image reaches `login:`. The gate is not yet in `regress-manifest.txt`.
- **`P1-HW-7`:** `start.s` sets `EFER.NXE`, `CR4.PAE` and `CR0.WP` on the boot CPU. With NXE cleared at the kernel entry and the framebuffer at `0x4000000000`, the kernel reaches `login:`.
- **`P1-HW-8`:** the loader and `PE_create_console` select text mode for `-v`. A panic before the console starts takes over the firmware framebuffer. Coloured bars from PureDarwin show each step from `vstart`. The panic of `P1-HW-6` is readable without a serial port.
- **`P1-HW-9`:** `eficompiler.h` defined `__attribute__` as empty for the Windows target, which removed `sysv_abi` from the stack switch and the kernel jump. The image with this loader reaches `login:` in 39 seconds. The QEMU boot in the loader's gate is still open.
- **Also ported from PureDarwin:** x2APIC handling, INIT-SIPI-SIPI timing, TSC synchronization, a boot that continues without a CPU that does not start, and protection of Intel graphics stolen memory. On CPUs without CPUID leaf `0x15` the TSC is now measured.

An image must reach `login:` in QEMU before it is given out for a hardware test.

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
- **2026-12-24 — Ticket #2 review (`P1-HW-1`, loader port)**: `REVIEW FAILED` (review `1224-233350-code-b6ebee6a4`, one finding verified narrowed on the host). Finding (fake pass, narrowed): `tools/tests/HB-P1-HW-1-xnu-loader-gate.sh:97` — the second grep's mnemonic whitelist `\b(vmov|vadd|vsub|vmul|vdiv|vxor|vor|vand|vpxor|vpadd|vpsub|vfmadd|vfmsub|vfnmadd|vfnmsub|vzeroupper|vzeroall|vbroadcast|vperm|vpshuf|vpinsr|vpextr|ymm[0-9]+|zmm[0-9]+)` has a leading `\b` only and no trailing anchor, so whitelist-prefixed mnemonics ARE caught as prefixes (`vmovaps`, `vaddps`, `vpshufd` — the reviewer's central claim that xmm-only VEX-128 passes undetected does NOT hold and was disproven on the host). The real residue: the whitelist is incomplete, so real AVX mnemonics outside it pass as "0 AVX/AVX2/FMA instructions" — verified on the host: `vaesenc %xmm0, %xmm1`, `vpclmulqdq $0x01, %xmm0, %xmm1`, `vpslld $3, %xmm0, %xmm1`, `vblendvps %xmm3, %xmm0, %xmm1`, `vrcpps %xmm0, %xmm1` all yield 0 hits (likewise `vround*`, `vgather*`/`vpgather*`, `vscatter*`, `vmaskmov*`, `vpermil*`, `vextract*`/`vinsert*`, `vtest*`, `vshufps`). Failure case: a loader binary containing such VEX instructions (for example an inline-asm `vaesenc` crypto helper or an accidental `-mavx`) passes the gate while every VEX instruction would fault `#UD` at firmware handoff (XCR0 AVX state not enabled) and the fallback loader would hang on the machine it exists to rescue. Exit check: the gate flags all of `vaesenc`, `vpclmulqdq`, `vpslld`, `vblendvps`, `vrcpps` and `vmovaps %xmm0, %xmm1` alike (probe lines built the same way as objdump output), while the real unmodified loader still reports 0 hits; keep the leading-`\b` prefix behavior only if the whitelist is replaced by a check that flags every AVX mnemonic (all AVX mnemonics start with `v`; exclude only non-AVX `verr`/`verw`). No code change made in this review; the gate fix belongs to the ticket owner.
- **2026-12-24 — Ticket #3 (`P1-HW-1`, touchpad)**: Commit `55eca6b92` on `track/amd64-boot` (integrated from `pd-import` commit `da8a94579`, upstream `PureDarwin/PureDarwin` `37aa1bf7`). Integrated `PDI2CFamily`, `PDDesignWareI2C`, `PDI2CHID`, and `IOACPIFamily/PDACPII2C.cpp` into dual-arch `Kernel/Extensions/Makefile`, resolved `LICENSES.md` merge conflict with Ticket #2, and fixed review defects: integer-overflow-safe `setReport()` length check and `NULL` guards in `PDI2CHIDDevice` (`readInput`/`interruptAction`/`timerAction`), `txLen+rxLen`/timeout overflow and `NULL` buffer checks in `PDI2CController::transfer()` and `PDDesignWareI2C::transferLocked()`, non-DesignWare MMIO cleanup in `PDDesignWareI2C::start()`, and `NULL` guards in `PDACPII2C.cpp`. File-by-file licence audit (20 imported/modified files + 2 new EdenOS test files): 4 MIT (`PDI2CFamily/{PDI2CController.cpp,include/PDI2CController.h}`, `PDI2CHID/{PDI2CHIDDevice.cpp,PDI2CHIDDevice.h}`), 1 MPL-2.0 OR BSD-2-Clause (`PDDesignWareI2C/PDDesignWareI2C.h`), 2 PureDarwin MPL-2.0 (`PDDesignWareI2C/PDDesignWareI2C.cpp`, `IOACPIFamily/PDACPII2C.cpp`), 5 EdenOS MPL-2.0 (`{PDI2CFamily,PDDesignWareI2C,PDI2CHID}/Makefile`, `p1_hw1_i2c_hid_test.c`, `HB-P1-HW-1-i2c-hid-gate.sh`), 3 XML `Info.plist`, 2 licence texts (`LICENSES/MIT.txt`, `LICENSES/BSD-2-Clause.txt`), 5 existing EdenOS files updated (`ACPIPlatformExpert.cpp`, `IOACPIFamily/Makefile`, `Kernel/Extensions/Makefile`, `Kernel/_PROVENANCE`, `LICENSES.md`); 0 GPL/AGPL/LGPL. Before log: `/Users/ariya/eden-os/tracks/amd64-boot/build/evidence/p1-hw-1-i2c-hid-before.log` (FAIL, 1/13). After log: `/Users/ariya/eden-os/tracks/amd64-boot/build/evidence/p1-hw-1-i2c-hid-after.log` (PASS, 9/9, zero QEMU boots). Dual-arch `verify-bin.sh` PASS (0 leaks, 0 AVX on `amd64`), `verify-code.sh --asan` PASS, `macbuild-audit.py --host-portability` PASS, `HB-P1-HW-1-laptop-usb-build-gate.sh` PASS. Status: `READY FOR REVIEW`.
- **2026-12-24 — Ticket #6 (`AMD64-BUILD-1`, SDK)**: Uncommitted WIP on `track/amd64-boot` (`cmake/toolchains/eden-x86_64.cmake`, `tools/cold-build-gate.sh`, `tools/kbuild-amd64.sh`, `tools/tests/HB-BUILD-amd64-sdk-arch-gate.sh`, `tools/tests/regress-manifest.txt`). Switched x86_64 toolchain, kernel build, and cold-build gate to real directory `EdenOS-amd64.sdk` (rejecting symlinks and removing arm64 SDK fallback), derived forbidden arch in `cold-build-gate.sh` from `--arch` instead of resolved folder name, and added `tier1` host gate `HB-BUILD-amd64-sdk-arch-gate.sh`. Before log: `/Users/ariya/eden-os/tracks/amd64-boot/build/evidence/amd64-build-1/before-check.log` (FAIL on `EdenOS.sdk -> ravynOS-arm64.sdk`). Build resume log: `/Users/ariya/eden-os/tracks/amd64-boot/build/evidence/amd64-build-1/x86_64-build-resume.log` (`eden-libraries`, `CoreFoundation`, `OpenGL`, `Foundation`, `ApplicationServices`, `FSEvents`, `CoreServices`, and `AppKit` linked as Mach-O x86_64). After log: `/Users/ariya/eden-os/tracks/amd64-boot/build/evidence/amd64-build-1/after-check.log` (PASS, 13/13: 0 arm64-only libraries in `EdenOS-amd64.sdk`, 159 x86_64 Mach-O/archive files, `AppKit` Mach-O x86_64, zero QEMU boots). `verify-bin.sh` PASS (0 leaks, 0 AVX on staged amd64 + arm64 binaries), `verify-code.sh` PASS, `sh -n` PASS. Status: `READY FOR REVIEW`.
