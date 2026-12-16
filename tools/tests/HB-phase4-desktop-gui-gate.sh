#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-phase4-desktop-gui-gate.sh -- Cold BULKTEST Interactive + Visual Gate
# for Phase 4 Desktop GUI Basics.
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
SYSROOT="$BUILD/sysroot-arm64"
LOCK="$COORD/buildlock"
OUT="${GATE_OUT:-$ROOT/../out/HB-phase4-desktop-gui}"

mkdir -p "$OUT"

if [ "${SKIP_BUILD:-0}" != "1" ]; then
    "$ROOT/tools/tests/HB-phase4-desktop-gui-build.sh"
fi

# Stage guest command script into sysroot under buildlock
mkdir -p "$COORD"
until mkdir "$LOCK" 2>/dev/null; do
    _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
    if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then
        rm -rf "$LOCK"
        continue
    fi
    sleep 2
done
printf 'HB-phase4-desktop-gui-gate %s %s\n' "$$" "$(date)" > "$LOCK/owner"
trap 'rm -rf "$LOCK"' EXIT

mkdir -p "$SYSROOT/usr/local/share"
cat > "$SYSROOT/usr/local/share/gate-cmds.sh" << 'GUEST'
#!/bin/sh
set -u
echo "DESKTOP-GUI-GATE: checking live daemons"
launchctl list | grep -E "WindowServer|hidd|loginwindow" || true
if [ ! -x /usr/local/bin/HB-phase4-desktop-gui-probe ]; then
    echo "DESKTOP-GUI-GATE-FAIL: missing probe"
    exit 1
fi
/usr/local/bin/HB-phase4-desktop-gui-probe
RC=$?
if [ "$RC" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "DESKTOP-GUI-GATE-FAIL rc=$RC"
exit "$RC"
GUEST
chmod 755 "$SYSROOT/usr/local/share/gate-cmds.sh"
rm -rf "$LOCK"
trap - EXIT

echo "HB-phase4-desktop-gui-gate: booting cold QEMU guest (ramfb + virtio-hid + QMP)"
GATE_MODE=serial \
GATE_OUT="$OUT" \
GATE_QMP_SCRIPT="$ROOT/tools/tests/HB-phase4-desktop-gui-qmp.py" \
GATE_EXTRA_QEMU="-device ramfb -device virtio-keyboard-pci,id=vkbd -device virtio-tablet-pci,id=vtab -device virtio-mouse-pci,id=vmouse -qmp unix:$OUT/qmp.sock,server,nowait" \
GATE_CMD_TIMEOUT_S=180 \
GATE_TIMEOUT_S=600 \
sh "$ROOT/tools/tests/A64-gate-boot.sh"

QMP_RC=$(cat "$OUT/qmp.exit" 2>/dev/null || echo "missing")
if [ "$QMP_RC" != "0" ]; then
    echo "HB-phase4-desktop-gui-gate: FAIL qmp.exit=$QMP_RC (see $OUT/qmp.log)" >&2
    cat "$OUT/qmp.log" >&2 || true
    exit 1
fi
for png in "$OUT/before.png" "$OUT/mid-drag.png" "$OUT/after.png"; do
    [ -s "$png" ] || { echo "HB-phase4-desktop-gui-gate: FAIL missing $png" >&2; exit 1; }
done
if ! grep -q "HB-PHASE4-DESKTOP-GUI-PASS" "$OUT/serial.log" 2>/dev/null; then
    echo "HB-phase4-desktop-gui-gate: FAIL missing HB-PHASE4-DESKTOP-GUI-PASS in $OUT/serial.log" >&2
    exit 1
fi

echo "HB-phase4-desktop-gui-gate: screenshots:"
echo "  before:   $OUT/before.png"
echo "  mid-drag: $OUT/mid-drag.png"
echo "  after:    $OUT/after.png"
echo "HB-PHASE4-DESKTOP-GUI-PASS"
