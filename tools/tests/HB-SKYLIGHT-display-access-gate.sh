#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# HB-SKYLIGHT-display-access-gate.sh -- normal-user check that /dev/fb is not
# accessible and that display queries fail cleanly when SkyLightServer is
# unreachable, matching macOS access rules.
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

gate_init "SKYLIGHT-display-access" "$@"
if [ "$GATE_ARCH_MODE" != "arm64" ] && [ "$GATE_HOST_ONLY" -eq 0 ]; then
    gate_die "live display access gate supports --arch arm64 only"
fi

PROBE_SRC="$GATE_ROOT/tools/tests/HB-SKYLIGHT-display-access-probe.c"
OUTDIR="$GATE_OUT"
mkdir -p "$OUTDIR"
PROBE_BIN="$OUTDIR/display-access-probe"
HOST_SDK=$(xcrun --show-sdk-path)

xcrun clang -arch arm64 -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
    -O2 -Wall -Wextra "$PROBE_SRC" -framework CoreGraphics -o "$PROBE_BIN"
gate_verify_bin arm64 "$PROBE_BIN"

if [ "$GATE_HOST_ONLY" = "1" ]; then
    gate_info "Host-only probe build PASS"
    exit 0
fi

IMG="$OUTDIR/img"
rm -rf "$IMG"
gate_vm_image "$IMG" "$PROBE_BIN:/usr/local/bin/display-access-probe"

gate_info "[arm64] Normal-user display access check"
/usr/bin/python3 - "$GATE_ROOT" "$IMG" "$OUTDIR" <<'PY'
import sys
from pathlib import Path

root, img, out = Path(sys.argv[1]), sys.argv[2], Path(sys.argv[3])
sys.path.insert(0, str(root / "tools/tests/lib"))
sys.path.insert(0, str(root / "tools/tests/desktop-e2e"))
from eden_vm import EdenVM

out.mkdir(parents=True, exist_ok=True)
with EdenVM(img, str(out)) as vm:
    _, text = vm.run("ps -axo pid,comm | awk '/SkyLightServer/ {print $1; exit}'")
    pid = text.strip().splitlines()[-1].strip() if text.strip() else ""
    stopped = bool(pid.isdigit()) and vm.run(f"kill -STOP {pid}")[0] == 0
    vm.check("server-stopped", stopped, f"pid={pid}")
    try:
        rc, output = vm.run("/usr/local/bin/display-access-probe", 15)
        results = 0
        for line in output.splitlines():
            if line.startswith("RESULT "):
                parts = line.split(" ", 3)
                key, verdict = parts[1], parts[2]
                detail = parts[3] if len(parts) > 3 else ""
                vm.check(key, verdict == "PASS", detail)
                results += 1
        if results == 0:
            vm.check("probe-ran", False, f"rc={rc} output={output}")
    finally:
        if stopped:
            vm.run(f"kill -CONT {pid}")
    sys.exit(vm.finish())
PY
