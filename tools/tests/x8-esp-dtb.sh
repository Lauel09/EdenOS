#!/bin/sh
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
. "$ROOT/tools/lib/qemu.sh"
cd "$ROOT"
COORD="$ROOT/../coord"
P=${X8_OUT:-out/X8}
mkdir -p "$P"
FAILS=0
pass() { printf 'PASS: %s\n' "$1"; }
fail() { printf 'FAIL: %s\n' "$1"; FAILS=$((FAILS + 1)); }
tmo() { _s=$1; shift; "$@" & _p=$!; ( sleep "$_s"; kill "$_p" 2>/dev/null ) & _w=$!; wait "$_p" 2>/dev/null; _r=$?; kill "$_w" 2>/dev/null; wait "$_w" 2>/dev/null; return $_r; }
BL=0
release_lock() { [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }; }
trap release_lock EXIT INT TERM
_deadline=$(( $(date +%s) + 600 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_deadline" ] || { fail "buildlock busy >600s"; exit 1; }
    sleep 5
done
BL=1
printf 'X8 %s esp-dtb host probe\n' "$$" > "$COORD/buildlock/owner"
DTB=${X8_DTB:-$P/x8.dtb}
LOADER=tools/bootloader/BOOTAA64.EFI
if [ -n "${X8_DTB:-}" ]; then
    [ -f "$DTB" ] && pass "caller DTB present: $DTB" || fail "caller DTB missing: $DTB"
elif [ -f out/X7/virt-r3.dtb ]; then
    cp out/X7/virt-r3.dtb "$DTB" && pass "reused X7 dumpdtb DTB out/X7/virt-r3.dtb ($(wc -c < "$DTB" | tr -d ' ') bytes)"
elif command -v qemu-system-aarch64 >/dev/null 2>&1 || [ -n "${EDEN_QEMU_ARM64:-}${QEMU_AARCH64:-}" ]; then
    eden_qemu_select arm64
    rm -f "$DTB"
    tmo 60 "$EDEN_QEMU_BIN" -machine "virt,gic-version=3,highmem=on,dumpdtb=$ROOT/$DTB" \
        -display none -serial none -monitor none > "$P/dumpdtb.log" 2>&1
    if [ -s "$DTB" ]; then pass "dumpdtb produced DTB ($(wc -c < "$DTB" | tr -d ' ') bytes)"; else fail "dumpdtb produced no DTB (see $P/dumpdtb.log)"; fi
elif command -v dtc >/dev/null 2>&1; then
    printf '/ { compatible = "linux,dummy-virt"; model = "linux,dummy-virt"; };\n' > "$P/x8.dts"
    dtc -I dts -O dtb -o "$DTB" "$P/x8.dts" > "$P/dtc.log" 2>&1 && pass "dtc-built DTB ($(wc -c < "$DTB" | tr -d ' ') bytes)" || fail "dtc DTB build (see $P/dtc.log)"
else
    fail "X8_DTB unset, no cached dumpdtb, no qemu, no dtc"
fi
_magic=$(od -An -tx1 -N4 "$DTB" 2>/dev/null | tr -d ' \n')
[ "$_magic" = d00dfeed ] && pass "DTB magic d00dfeed" || fail "DTB magic $_magic != d00dfeed"
rm -rf "$P/stage"
mkdir -p "$P/stage/System/Library/Kernels" "$P/stage/System/Library/Extensions" "$P/stage/bin"
python3 - "$P/stage/System/Library/Kernels/kernel" <<'PY'
import struct, sys
hdr = struct.pack("<IIIIIIII", 0xFEEDFACF, 0x0100000C, 0, 2, 0, 0, 0, 0)
with open(sys.argv[1], "wb") as f:
    f.write(hdr + b"\0" * (1024 * 1024 - len(hdr)))
PY
[ -f "$LOADER" ] && pass "loader present: $LOADER" || fail "loader missing: $LOADER"
mk() {
    _out=$1; shift
    tmo 600 env EDEN_KCGEN=python sh tools/mkimage.sh --arch arm64 --root "$P/stage" --format real "$@" \
        -o "$P/$_out" --verify > "$P/mk-$_out.log" 2>&1
}
if mk probe-dtb.img --dtb "$DTB"; then pass "mkimage real --dtb"; else fail "mkimage real --dtb (see $P/mk-probe-dtb.img.log)"; fi
grep -q 'DTB staged as EFI/DTB' "$P/mk-probe-dtb.img.log" && pass "mkimage log: DTB staged" || fail "mkimage log missing DTB staged line"
if mdir -i "$P/probe-dtb.esp.img" ::/EFI 2>/dev/null | grep -q 'DTB'; then pass "ESP FAT listing has EFI/DTB"; else fail "ESP FAT listing missing EFI/DTB"; fi
rm -f "$P/extracted.dtb"
if mcopy -i "$P/probe-dtb.esp.img" ::/EFI/DTB "$P/extracted.dtb" 2>/dev/null && cmp -s "$DTB" "$P/extracted.dtb"; then
    pass "ESP EFI/DTB bytes identical to staged DTB"
else
    fail "ESP EFI/DTB bytes differ from staged DTB"
fi
if mk probe-plain.img; then pass "mkimage real without --dtb"; else fail "mkimage real without --dtb (see $P/mk-probe-plain.img.log)"; fi
if mdir -i "$P/probe-plain.esp.img" ::/EFI 2>/dev/null | grep -qw 'DTB'; then fail "no-DTB ESP unexpectedly has EFI/DTB"; else pass "no-DTB ESP has no EFI/DTB"; fi
if mk probe-plain2.img; then
    _a=$(shasum -a 256 "$P/probe-plain.esp.img" | cut -d' ' -f1)
    _b=$(shasum -a 256 "$P/probe-plain2.esp.img" | cut -d' ' -f1)
    [ "$_a" = "$_b" ] && pass "no-DTB ESP rebuild byte-identical ($_a)" || fail "no-DTB ESP rebuild differs $_a != $_b"
else
    fail "mkimage real without --dtb (rebuild)"
fi
printf 'garbage' > "$P/garbage.dtb"
if mk probe-garbage.img --dtb "$P/garbage.dtb" 2>/dev/null; then fail "garbage --dtb accepted"; else pass "garbage --dtb refused (FDT magic)"; fi
if tmo 60 sh tools/mkimage.sh --arch arm64 --root "$P/stage" --format img --dtb "$DTB" -o "$P/probe-img.img" > "$P/mk-noreal.log" 2>&1; then
    fail "--dtb with --format img accepted"
else
    grep -q 'only valid with --format real' "$P/mk-noreal.log" && pass "--dtb refused without --format real" || fail "--dtb without real refused for wrong reason (see $P/mk-noreal.log)"
fi
printf 'X8-PROBE %s\n' "$([ "$FAILS" = 0 ] && echo PASS || echo FAIL)"
exit "$FAILS"
