#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# HB-SKYLIGHT-fbdev-access-gate.sh -- normal-user check of /dev/fb access and
# display geometry while SkyLightServer is unreachable, to match macOS access
# rules.
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
# shellcheck source=lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"

gate_init "SKYLIGHT-fbdev-access" "$@"
case "$GATE_ARCH_MODE" in
    arm64|both) ;;
    *) gate_die "live check runs on arm64 only" ;;
esac

OUTDIR="$GATE_OUT"
mkdir -p "$OUTDIR"
PROBE_BIN="$OUTDIR/fbdev-access-probe"
HOST_SDK=$(xcrun --show-sdk-path)

xcrun clang -arch arm64 -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
    -O2 -Wall -Wextra -Werror \
    "$GATE_ROOT/tools/tests/HB-SKYLIGHT-fbdev-access-probe.c" \
    -framework CoreGraphics -o "$PROBE_BIN"
gate_verify_bin arm64 "$PROBE_BIN"

if [ "$GATE_HOST_ONLY" = "1" ]; then
    gate_info "probe build PASS"
    exit 0
fi

IMG="$OUTDIR/img"
rm -rf "$IMG"
gate_vm_image "$IMG" "$PROBE_BIN:/usr/local/bin/fbdev-access-probe"

/usr/bin/python3 - "$GATE_ROOT" "$IMG" "$OUTDIR" <<'PY'
import re
import sys
from pathlib import Path

root, img, out = Path(sys.argv[1]), sys.argv[2], Path(sys.argv[3])
sys.path.insert(0, str(root / "tools/tests/lib"))
from eden_vm import EdenVM

with EdenVM(img, str(out)) as vm:
    _, ps = vm.run("ps -axo pid,command | grep SkyLightServer | grep -v grep")
    match = re.search(r"(?m)^\s*(\d+)\s", ps)
    pid = match.group(1) if match else ""
    stopped = bool(pid) and vm.run(f"kill -STOP {pid}")[0] == 0
    rc, output = 1, ""
    try:
        if stopped:
            rc, output = vm.run("/usr/local/bin/fbdev-access-probe", 20)
    finally:
        if stopped:
            vm.run(f"kill -CONT {pid}", 5)
    line = next((l for l in output.splitlines() if l.startswith("FBDEV-ACCESS ")), "")
    vm.check("fbdev-access", stopped and rc == 0 and line.startswith("FBDEV-ACCESS PASS"),
             f"stopped={stopped} pid={pid} rc={rc} {line or output}")
    sys.exit(vm.finish())
PY
