#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# HB-CoreVideo-vblank-timing-gate.sh -- Host macOS + arm64 EdenOS differential
# gate for CVDisplayLink/CADisplayLink timing against the shared vblank page.
set -eu

. "$(dirname -- "$0")/lib/gate-common.sh"

GATE_OUT="${GATE_OUT:-/tmp/eden-gate-COREVIDEO-VBLANK-TIMING}"
gate_init "COREVIDEO-VBLANK-TIMING" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/corevideo/app_vblank_timing_test.m"
[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"
HOST_SDK=$(xcrun --show-sdk-path)
HOST_OUT="$GATE_OUT/host.out"

gate_info "Building and running host macOS reference"
xcrun clang -O2 -Wall -Wextra -Wno-deprecated-declarations -I "$GATE_ROOT/include" \
    -framework AppKit -framework CoreVideo -framework QuartzCore -framework CoreGraphics \
    -framework Foundation "$PROBE_SRC" -o "$GATE_OUT/host-probe"
"$GATE_OUT/host-probe" > "$HOST_OUT"
cat "$HOST_OUT"
grep -q '^FAILS=0$' "$HOST_OUT" || gate_die "Host probe reported failures"

if [ "$GATE_HOST_ONLY" = "1" ]; then
    gate_info "Host-only pass complete"
    exit 0
fi

build_guest() {
    _arch="$1"
    gate_arch_vars "$_arch"
    if [ "$_arch" = "arm64" ]; then
        _clang_arch="arm64"
        _target="arm64-apple-macos14.0"
        _extra=""
    else
        _clang_arch="x86_64"
        _target="x86_64-apple-macos14.0"
        _extra="-mno-avx -mno-avx2 -mno-fma"
    fi
    _out="$GATE_OUT/$_arch"
    mkdir -p "$_out"
    _probe="$_out/vblank-timing-probe"
    gate_info "[$_arch] Compiling vblank timing probe against EdenOS"
    # shellcheck disable=SC2086
    xcrun clang -arch "$_clang_arch" -target "$_target" -mmacosx-version-min=14.0 \
        -isysroot "$HOST_SDK" -O2 -Wall -Wextra -Wno-deprecated-declarations -DEDENOS \
        -I "$GATE_ROOT/include" $_extra \
        -framework AppKit -framework CoreVideo -framework QuartzCore -framework CoreGraphics \
        -framework Foundation "$PROBE_SRC" -o "$_probe"
    gate_verify_bin "$_arch" "$_probe"
    chmod 755 "$_probe"
}

for _a in $GATE_ARCHES; do
    build_guest "$_a"
done

case " $GATE_ARCHES " in
    *" arm64 "*) ;;
    *) gate_info "amd64 compile-only per arm64 HVF rule"; exit 0 ;;
esac

OUTDIR="$GATE_OUT/arm64"
gate_info "[arm64] Building image and running vblank timing probe"
gate_vm_image "$OUTDIR/img" "$OUTDIR/vblank-timing-probe:/usr/local/bin/vblank-timing-probe"
EDEN_OUT="$OUTDIR/eden.out"

/usr/bin/python3 - "$GATE_ROOT/tools/tests/lib" "$OUTDIR" "$EDEN_OUT" <<'PYEOF'
import sys
sys.path.insert(0, sys.argv[1])
from eden_vm import EdenVM

out_dir, eden_out = sys.argv[2], sys.argv[3]
lines = []
with EdenVM(f"{out_dir}/img", out_dir) as vm:
    rc, text = vm.run("/usr/local/bin/vblank-timing-probe", 60)
    for line in text.splitlines():
        if line.startswith(("CHECK ", "FAILS=")) or line.endswith("-PROBE-DONE"):
            lines.append(line)
            print(line, flush=True)
    with open(eden_out, "w") as f:
        f.write("\n".join(lines) + ("\n" if lines else ""))
    vm.check("probe_exit", rc == 0 and any(l == "FAILS=0" for l in lines), f"rc={rc}")
sys.exit(vm.finish())
PYEOF

gate_diff_compare "$HOST_OUT" "$EDEN_OUT" "COREVIDEO-VBLANK-TIMING-arm64"
gate_info "HB-CoreVideo-vblank-timing-PASS"
