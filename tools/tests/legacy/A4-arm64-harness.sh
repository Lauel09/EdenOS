#!/bin/sh
# A4 arm64 harness gate: prove the arm64 image/boot pipeline end to end with
# stub artifacts (real A2 loader + kernel replace the stubs when they exist).
#
#   1. Build an AArch64 UEFI stub application (tools/tests/A4-arm64-stub.c).
#   2. mkimage --arch arm64 --format img (GPT FAT ESP with BOOTAA64.EFI).
#   3. bootcheck --arch arm64 --uefi boots it under HVF and PASSes fast.
#   4. A panic-printing stub FAILs fast via the fast-fail signature.
#   5. mkimage --arch arm64 --format real packs ESP+HFS with a stub Mach-O
#      kernel and verifies.
#   6. xnu-boot.sh --arch arm64 --no-root --stop-on boots the stub loader.
#
# Builds run under coord/buildlock; boots under a coord bootslot (bounded).
# Usage: tools/tests/A4-arm64-harness.sh [--out-prefix DIR]
# Prints PASS/FAIL per check; exit 0 only if every check passes.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT"
COORD="$ROOT/../coord"
P=out/arm64-test
[ "${1:-}" = --out-prefix ] && P=$2
mkdir -p "$P"
FAILS=0
note() { printf '%s\n' "$*"; }
pass() { note "PASS: $1"; }
fail() { note "FAIL: $1"; FAILS=$((FAILS + 1)); }

BL=0; SLOT=
release_locks() {
    [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=; }
}
trap release_locks EXIT INT TERM

acquire_buildlock() {
    _deadline=$(( $(date +%s) + 600 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || { note "FAIL: buildlock busy >600s"; exit 1; }
        sleep 5
    done
    BL=1
    printf 'A4 %s arm64 harness build\n' "$$" > "$COORD/buildlock/owner"
}
acquire_bootslot() {
    _deadline=$(( $(date +%s) + 600 ))
    until [ -n "$SLOT" ]; do
        for n in 1; do  # BULKTEST: bootslot.1 only, one guest at a time
            if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=$n; break; fi
        done
        [ -n "$SLOT" ] && break
        [ "$(date +%s)" -lt "$_deadline" ] || { note "FAIL: no bootslot in 600s"; exit 1; }
        sleep 5
    done
    printf 'A4 %s arm64 harness boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
    note "A4: took bootslot.$SLOT"
}

command -v zig >/dev/null 2>&1 || { note "FAIL: zig missing (needed for the stub EFI build)"; exit 1; }
command -v qemu-system-aarch64 >/dev/null 2>&1 || { note "FAIL: qemu-system-aarch64 missing"; exit 1; }

# --- 1. stub EFI applications ---------------------------------------------
acquire_buildlock
rm -rf "$P/stage" "$P/stage-panic"
mkdir -p "$P/stage/EFI/BOOT" "$P/stage-panic/EFI/BOOT"
build_stub() {  # OUT EXTRA_DEFS...
    _out=$1; shift
    zig cc -target aarch64-windows -ffreestanding -fno-stack-protector \
        -fno-builtin -fshort-wchar -O2 -Wall "$@" \
        -c -o "$P/stub.o" tools/tests/A4-arm64-stub.c &&
    zig cc -target aarch64-windows -nostdlib \
        -Wl,/subsystem:efi_application -o "$_out" "$P/stub.o"
    rm -f "${P}/BOOTAA64.pdb" "$P/stub.o"
}
if build_stub "$P/stage/EFI/BOOT/BOOTAA64.EFI" &&
   build_stub "$P/stage-panic/EFI/BOOT/BOOTAA64.EFI" -DRA4_PANIC &&
   python3 tools/image/pe.py "$P/stage/EFI/BOOT/BOOTAA64.EFI" --require-subsystem 10 -q; then
    pass "arm64 stub EFI app builds (PE machine aarch64)"
else
    fail "arm64 stub EFI build"
fi

# --- 2. mkimage --arch arm64 --format img ----------------------------------
if tools/mkimage.sh --arch arm64 --root "$P/stage" --format img \
        -o "$P/stub.img" --verify > "$P/mkimage-img.log" 2>&1 &&
   grep -q '^arch arm64$' "$P/stub.manifest.txt"; then
    pass "mkimage --arch arm64 --format img + verify (arch in manifest)"
else
    fail "mkimage --arch arm64 --format img (see $P/mkimage-img.log)"
fi
rm -rf "$COORD/buildlock"; BL=0

# --- 3. bootcheck arm64 PASS (fast) ----------------------------------------
acquire_bootslot
_t0=$(date +%s)
tools/bootcheck.sh --arch arm64 --uefi "$P/stub.img" \
    --expect RAVYNOS-ARM64-STUB-OK --timeout 60 \
    --outdir "$P/boot-pass" --json "$P/boot-pass.json" > "$P/boot-pass.log" 2>&1
_rc=$?; _dt=$(( $(date +%s) - _t0 ))
if [ "$_rc" = 0 ] && grep -q 'RAVYNOS-ARM64-STUB-OK' "$P/boot-pass/serial.log" &&
   [ "$_dt" -lt 60 ]; then
    pass "bootcheck --arch arm64 PASS in ${_dt}s (marker on PL011 serial)"
else
    fail "bootcheck --arch arm64 PASS (rc=$_rc dt=${_dt}s; see $P/boot-pass.log)"
fi

# --- 4. fast-fail on panic( -------------------------------------------------
acquire_buildlock
tools/mkimage.sh --arch arm64 --root "$P/stage-panic" --format img \
    -o "$P/panic.img" > "$P/mkimage-panic.log" 2>&1
rm -rf "$COORD/buildlock"; BL=0
_t0=$(date +%s)
tools/bootcheck.sh --arch arm64 --uefi "$P/panic.img" \
    --expect RAVYNOS-ARM64-STUB-OK --timeout 120 \
    --outdir "$P/boot-panic" > "$P/boot-panic.log" 2>&1
_rc=$?; _dt=$(( $(date +%s) - _t0 ))
if [ "$_rc" = 1 ] && grep -q 'BOOTCHECK FAIL.*fast-fail' "$P/boot-panic.log" &&
   [ "$_dt" -lt 60 ]; then
    pass "bootcheck fast-fail on panic( in ${_dt}s (timeout was 120s)"
else
    fail "bootcheck fast-fail (rc=$_rc dt=${_dt}s; see $P/boot-panic.log)"
fi
release_locks

# --- 5. mkimage --arch arm64 --format real with stub Mach-O kernel ---------
acquire_buildlock
rm -rf "$P/stage-real"
mkdir -p "$P/stage-real/EFI/BOOT" "$P/stage-real/System/Library/Kernels" \
         "$P/stage-real/System/Library/Extensions" "$P/stage-real/bin"
python3 - "$P/stage-real/System/Library/Kernels/kernel" <<'PY'
import struct, sys
# Minimal Mach-O 64-bit (MH_MAGIC_64 little-endian) stub kernel: header only.
# mkimage checks the magic; nothing executes it.
hdr = struct.pack("<IIIIIIII", 0xFEEDFACF, 0x0100000C, 0, 2, 0, 0, 0, 0)
with open(sys.argv[1], "wb") as f:
    f.write(hdr + b"\0" * (1024 * 1024 - len(hdr)))
PY
cp "$P/stage/EFI/BOOT/BOOTAA64.EFI" "$P/stage-real/EFI/BOOT/BOOTAA64.EFI"
printf 'x\n' > "$P/stage-real/bin/hello.txt"
if tools/mkimage.sh --arch arm64 --root "$P/stage-real" --format real \
        -o "$P/real.img" --verify > "$P/mkimage-real.log" 2>&1 &&
   [ -f "$P/real.esp.img" ] && [ -f "$P/real.hfs.img" ]; then
    pass "mkimage --arch arm64 --format real (ESP+HFS two-drive bundle, verify)"
else
    fail "mkimage --arch arm64 --format real (see $P/mkimage-real.log)"
fi
rm -rf "$COORD/buildlock"; BL=0

# --- 6. xnu-boot --arch arm64 --no-root --stop-on ---------------------------
acquire_bootslot
printf 'stub kernel not executed by the stub loader\n' > "$P/stub-kernel"
_t0=$(date +%s)
tools/xnu-boot.sh --arch arm64 --no-build --no-root --loader "$P/stage/EFI/BOOT/BOOTAA64.EFI" \
    --kernel "$P/stub-kernel" --secs 60 --fast \
    --stop-on 'RAVYNOS-ARM64-STUB-OK' --out "$P/xnu-boot" \
    > "$P/xnu-boot.log" 2>&1
_rc=$?; _dt=$(( $(date +%s) - _t0 ))
if [ "$_rc" = 0 ] && grep -aq 'RAVYNOS-ARM64-STUB-OK' "$P/xnu-boot/serial.log" &&
   grep -q 'arm64 QEMU accel' "$P/xnu-boot/host.log" && [ "$_dt" -lt 60 ]; then
    pass "xnu-boot --arch arm64 boots stub loader, stop-on in ${_dt}s"
else
    fail "xnu-boot --arch arm64 (rc=$_rc dt=${_dt}s; see $P/xnu-boot.log)"
fi
release_locks

if [ "$FAILS" = 0 ]; then
    echo "A4-arm64-harness PASS: 6/6 checks ($P)"
    exit 0
fi
echo "A4-arm64-harness FAIL: $FAILS check(s) failed ($P)"
exit 1
