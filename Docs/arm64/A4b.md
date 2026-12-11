# A4b — arm64 end-to-end gate ladder

Lane A4b wires the A2 loader into the image pipeline, adds one-boot ladder
gate `tools/tests/A64-ladder.sh`, makes `tools/bootlog.py` arch-neutral, and
classifies/ports the harness-only gates from `A4-gates.md`. Sources: this
file's contract is `BOOT-CONTRACT.md` §1 (loader location/layout); marker
strings below are from the A2 loader (`uefi_stub_arm64.c`) and the x86_64
harness it mirrors (`tools/xnu-boot.sh`, `tools/bootcheck.sh`).

## 1. Loader wiring (goal 1)

Canonical location (both sides, `BOOT-CONTRACT.md` §1):
`tools/bootloader/BOOTAA64.EFI`, built by `tools/bootloader/build-arm64.sh`
from `uefi_stub_arm64.c` + `xnu_handoff_arm64.S`. Staleness rule everywhere:
missing, or older than any of those three inputs.

* `tools/mkimage.sh`: `ensure_arm64_loader()` (callers hold
  `coord/buildlock`) builds the canonical loader when missing/stale, then
  `stage_real_esp` stages it at `EFI/BOOT/BOOTAA64.EFI`. A loader already
  staged in the root still wins (stub/test roots untouched). ESP also
  verifies the staged PE is AArch64 for `--arch arm64` (x86_64 PE checked
  symmetrically), and arm64 kext fallback reads `sysroot-arm64`, never the
  x86_64 sysroot.
* `tools/xnu-boot.sh` (`--arch arm64`, the default): same missing/stale
  rebuild of the canonical loader; a custom `--loader PATH` is reused
  exactly as found; `--no-build` reuses as found.
* `tools/tests/A64-ladder.sh`: same `ensure_loader` rule before imaging.

Verified (`out/arm64-ladder/mkimage-autobuild.log`): canonical present →
reuse, no build line, `VERIFY OK`; canonical moved aside → auto-build line,
image + manifest `arch arm64`, PE check OK; x86_64 `--format img` regression
still exits 0 with `arch x86_64` in the manifest. Known wart (A2b-owned):
`build-arm64.sh` leaves `uefi_stub_arm64.o` in `tools/bootloader/`.

## 2. Ladder gate (goal 2)

`tools/tests/A64-ladder.sh [--out-prefix DIR]` (default `out/arm64-ladder`).
Builds the arm64 image from whatever exists in `../build/sysroot-arm64`
(real ESP+HFS via `mkimage --arch arm64 --format real` when a Mach-O kernel
artifact is present; loader-only raw ESP otherwise), boots **once** under
HVF (`qemu-system-aarch64 -M virt,gic-version=3,highmem=on -accel hvf
-cpu host -m 2G`, `edk2-aarch64-code.fd`, virtio-blk ESP (+root in real
mode)), builds under `coord/buildlock`, boots under a bounded `coord`
bootslot, and reports each rung PASS/FAIL/NOT-YET in order:

| Rung | Marker (serial, PL011) | NOT-YET when |
|---|---|---|
| R1 loader OK64 | `RAVYNOS-LOADER-OK64` | never (FAIL if absent) |
| R2 loader.log on ESP | `\ravyn\loader.log` extracted from ESP ≥1 B | never (FAIL if absent) |
| R3 kernel handoff | `RAVYNOS-KERNEL-LOAD64` | no `System/Library/Kernels/kernel` |
| R4 XNU first kprintf | `Darwin Kernel Version` / `kernel_bootstrap:` | no kernel |
| R5 interrupts/timer | `pe_arm_map_interrupt_controller: found interrupt-controller` | no kernel |
| R6 kexts loaded | `corecrypto loaded` / `Starting pthread kext` | no kernel or 0 kexts |
| R7 root mounted | `^BSD root: ` + `hfs: mounted` | no kernel/kexts |
| R8 launchd started | `launchd[1] has started up` | no `sbin/launchd` |
| R9 login: | `^login:( |$)` | kernel/launchd/getty+login absent |

Exit 0 iff no artifact-present rung FAILs; prints `highest rung reached`.
Fast-fail: panic/Debugger/Kernel-trap/kxld-failed signatures, ≥3×
`Still waiting for root device` with no BSD root, serial silence
(`LADDER_SILENCE_S`, default 15 s; loader-only mode stops as soon as OK64 +
blackbox-flushed lines land), QEMU exit, hard deadline
(`LADDER_TIMEOUT_S`, default 120 s). First run (`ladder1.log`, 2026-12-10):
R1 PASS, R2 PASS (349 B loader.log), R3–R9 NOT-YET (no kernel/launchd in
sysroot-arm64; 12 kexts present), highest=R2, boot elapsed 5 s, exit 0.

## 3. bootlog.py (goal 3)

Arch-neutral verdicts: loader layer/milestone also match
`BOOTAA64`/`RAVYNOS-LOADER-OK64`/`RAVYNOS-KERNEL-LOAD64`; getty layer matches
`Darwin/\S+ ` (was `Darwin/x86 `); the after-firmware hint names both ESP
loaders. Self-test gained synthetic arm64-ok and arm64-stall-after-loader
cases (8 PASS; saved-run cases SKIP when absent):
`out/arm64-ladder/bootlog-selftest.log`.

## 4. Gate ports (goal 4)

Universe: the 102 `needs-arm64-port` gates in `A4-gates.md`
(`out/arm64-ladder/gates-audit.tsv` + `gates-evidence.tsv`, regenerated from
gate contents; audit flags = guest-probe/test-job/serial-typing needs and
hardcoded-x86-sysroot staging). Criteria for **ported (harness-only)**: no
bespoke guest probe binary or staged probe job; boots only through the
shared harness (`xnu-boot.sh` now `--arch arm64` by default, `--stop-on`
anchors intact — e.g. `C8-boot.sh:91`, `C7-boot.sh:45`, `Y5-boot.sh:50`,
`Z5-boot.sh:50`) to boot/login/shell markers, or is a host-side checker of
boot-log/image artifacts. Typed base-shell commands and `/bin/sh` echo/sleep
jobs (`org.ravyn.cn.plist`, `org.ravyn.mu.plist`) count as harness-only but
still need base userland at runtime: code-ported ≠ PASS until the ladder
reaches R9. The one concrete code port was `w5-symaudit.sh`: default sysroot
is now `sysroot-arm64` when present (explicit arg still wins; x86_64 sysroot
is the fallback) and an empty audit set exits 0 with a note instead of
crashing on `${AUDIT[@]}` under `set -u` (bash 3.2 empty-array expansion).

### Ported — harness-only (23)

runboot/boot wrappers + login boots: `A1-runboot.sh B1-runboot.sh
C1-runboot.sh D6-runboot.sh w1-runboot.sh Y9-boot.sh C7-boot.sh C8-boot.sh
Y5-boot.sh Z5-boot.sh` · mu-shell/login-marker boots: `A3-mulogin.sh
X1-mulogin.sh Y8-flake.sh X4-boottime.sh B4-qcow-gate.sh w5-cleanboot.sh
C8-stage-gate.sh` · host-side log/image checkers: `A4-phase-gate.sh
B4-phase-gate.sh A4-sleep-gate.sh Z8-boottime-gate.sh C7-default-gate.sh
w5-symaudit.sh`. (`Z8-boottime-gate.sh`'s audit `OVMF` flag is text-only: it
reads saved host.logs.) All 26 incl. arm64-native gates pass `sh -n`;
runtime acceptance is the ladder (R1–R9), not per-gate runs yet.

### Already arm64 (2, not needs-port work)

`A2-loader64-boot.sh A4-arm64-harness.sh`

### Left listed — userland/probe gates (77)

Bespoke guest-probe binary, staged (25+2):
`A3-array-probe.sh A3-cgs-probe.sh A3-image-roundtrip.sh C10-gate.sh
D1-gate3.sh D3-extra-gate.sh D3-hmac-gate.sh D3-modes-gate.sh D3-rsa-gate.sh
D3-spi-gate.sh D4-bnbn-gate.sh D4-dh-gate.sh D4-ec-gate.sh D4-rsa-gate.sh
D7-probe-gate.sh E7-kat.sh X2-display-probe.sh X4-ccgate.sh X4-netgate.sh
Y2-cgfloat-probe.sh Y2-region-probe.sh Y2-spaces-probe.sh Y2-title-probe.sh
Z2-draw-parity.sh Z7-crypto-gate.sh Z7-xpc-gate.sh w4-windowinfo-probe.sh`
(27 incl. the two test-job groups `D1-gate3.sh`, `A3-cgs-probe.sh`).
Typed-shell probe runs (24): `A6-boot.sh A8-cf-gate.sh C4-probe-gate.sh
C6-gate.sh E2-klog-gate.sh E8-base64-gate.sh E8-cf-gate.sh E8-json-gate.sh
IMPL1-qtn-gate.sh X3-ioctlprobe.sh X3-liprobe.sh X5-parity.sh Y3-parity.sh
Y6-boot.sh Y7-applebinge.sh Y7-libgate.sh Z3-http.sh Z3-keyed.sh
Z3-parity.sh Z3-prefs.sh Z9-tools.sh evdevtest.sh w2-stressgate.sh
w5-run-probe-boot.sh`. Hardcoded x86-sysroot staging + guest userland tools
(14): `A9-bsdtar-gate.sh B3-bsdtar-gate.sh C2-build-libiconv.sh C2-gate.sh
C3-bz2-gate.sh C3-lzma-gate.sh C3-shims-gate.sh D1-gate1.sh D1-gate2.sh
D3-aeszip-gate.sh D5-md5-gate.sh E4-load-gate.sh Z6-build-hfs.sh
w4-build-skylight.sh`. Audit-clean but dynamically staged probes / guest
userland / kernel-kext self-test (12): `A9-man-gate.sh D4-hfsmode.sh
D4-privfw.sh D5-digest-gate.sh D6-i18n-gate.sh D6-man-gate.sh D7-parity-gate.sh
D7-zsh-gate.sh E4-survey.sh E7-kern-kat.sh Y9-stage.sh w3-cmdparity.sh`.

Counts reconcile: 23 ported + 2 already-arm64 + 77 listed = 102.

## 5. Final verification (2026-12-10, `out/arm64-ladder/verify2.log` + `verify3.log`)

`sh -n` OK for all 23 ported + 2 arm64-native gates + `mkimage.sh` +
`xnu-boot.sh` (28/28); `w5-symaudit.sh` default run RC=0 (0 roots under
sysroot-arm64 userland, empty-guard note); `bootlog.py --self-test` all
passed (6 synthetic PASS incl. 2 arm64, 2 saved-run SKIP). A4 harness
regression 6/6 PASS (bootcheck PASS 11 s, panic fast-fail 8 s, mkimage real
verify, xnu-boot stop-on 7 s). Final ladder run: R1/R2 PASS, R3–R9 NOT-YET
(kernel/launchd absent; 13 kexts present), highest=R2, elapsed 6 s, exit 0.
Note: two background launch attempts failed host-side (`timeout`/`perl`
alarm idioms absent/broken on macOS, plus a python `-c` argv slip); the
recorded runs above are from the corrected python-subprocess deadline
wrapper in `out/arm64-ladder/verify3.sh`.
