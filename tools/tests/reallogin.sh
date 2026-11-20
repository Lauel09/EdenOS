#!/bin/sh
# reallogin.sh -- W3 gate 4: boot the *mkimage-produced* real image (not
# xnu-boot's staged root) with the real kernel + kexts, to both the -s shell
# and the multi-user `login:` prompt, using bootcheck --profile real.
#
# Builds the two-drive real-image bundle fresh with mkimage.sh --format real,
# then runs two OVMF boots under the shared bootslot lock via w3-realboot.sh:
#   * single-user: image built with --boot-args '-s'; expect the root shell.
#   * multi-user:  default boot-args; expect getty's `login:` and the
#                  MU-LOGIN-OK marker typed by tools/tests/mu-login-serial.txt.
# Each boot's verdict.json and logs are kept in out/W3-real-<mode>/.
#
# Apple sources: bootcheck real profile mirrors tools/xnu-boot.sh's OVMF
# kernel+kext layout; the ESP \boot-args file mirrors nvram boot-args.
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
SYSROOT="$ROOT/../build/sysroot"
[ -d "$SYSROOT" ] || { printf 'reallogin: no sysroot: %s\n' "$SYSROOT" >&2; exit 2; }
[ -f "$ROOT/tools/bootloader/BOOTX64.EFI" ] || {
    printf 'reallogin: no loader (build tools/bootloader/BOOTX64.EFI)\n' >&2; exit 2; }

FAIL=0
note() { printf 'reallogin: %s\n' "$*"; }

check_verdict() {
    d=$1
    if [ -f "$ROOT/out/$d/verdict.json" ] &&
       grep -q '"verdict"[[:space:]]*:[[:space:]]*"pass"' "$ROOT/out/$d/verdict.json"; then
        note "PASS $d (verdict.json verdict=pass)"
    else
        printf 'reallogin: FAIL %s (no passing verdict.json)\n' "$d" >&2
        FAIL=1
    fi
}

# --- single-user (-s) -----------------------------------------------------
note "building real image with --boot-args '-s'"
sh "$ROOT/tools/mkimage.sh" --root "$SYSROOT" --format real \
    --boot-args '-s' -o "$ROOT/out/W3-reallogin-su/real" \
    > "$ROOT/out/W3-reallogin-su-build.log" 2>&1 || {
        printf 'reallogin: single-user image build failed\n' >&2; exit 1; }
note "booting single-user image"
sh "$ROOT/tools/tests/w3-realboot.sh" reallogin-su \
    out/W3-reallogin-su/real.img \
    --expect RAVYNOS-LOADER-OK --expect SINGLE-USER-OK \
    --send "$ROOT/tools/tests/w3-su-serial.txt" \
    --serial-expect 'Singleuser boot' --send-delay 15 \
    --timeout 420 || FAIL=1
check_verdict W3-reallogin-su

# --- multi-user login -----------------------------------------------------
note "building real image (default boot-args)"
sh "$ROOT/tools/mkimage.sh" --root "$SYSROOT" --format real \
    -o "$ROOT/out/W3-reallogin-mu/real" \
    > "$ROOT/out/W3-reallogin-mu-build.log" 2>&1 || {
        printf 'reallogin: multi-user image build failed\n' >&2; exit 1; }
note "booting multi-user image"
sh "$ROOT/tools/tests/w3-realboot.sh" reallogin-mu \
    out/W3-reallogin-mu/real.img \
    --expect RAVYNOS-LOADER-OK --expect MU-LOGIN-OK \
    --send "$ROOT/tools/tests/mu-login-serial.txt" --serial-expect 'login: ' \
    --timeout 600 || FAIL=1
check_verdict W3-reallogin-mu

# Keep logs/verdicts; drop bulky image sidecars (disk is tight).
rm -f "$ROOT"/out/W3-reallogin-{su,mu}/real.img \
      "$ROOT"/out/W3-reallogin-{su,mu}/real.hfs.img \
      "$ROOT"/out/W3-reallogin-{su,mu}/real.esp.img \
      "$ROOT"/out/W3-reallogin-{su,mu}/*.sha256 2>/dev/null || true

note "out dirs: out/W3-reallogin-su out/W3-reallogin-mu"
[ "$FAIL" = 0 ] || { printf 'reallogin: FAILED\n' >&2; exit 1; }
note "PASS: reallogin (both -s shell and multi-user login)"
