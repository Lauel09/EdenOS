#!/bin/sh
# E9-window-pixels gate: compare the d5appkit window content from the guest
# framebuffer with the host screencapture of the same window.  Usage:
#   sh tools/tests/E9-window-pixels.sh [guest-out] [hostcap-out] [python-args...]
# Converts the host PNG to the sRGB profile first (its embedded profile is the
# host display's ROMM RGB); sips is a host tool, never staged into the guest.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
GUEST=${1:-out/E9-window-stage-3}
HOST=${2:-out/E9-hostcap-1}
shift 2 || true
[ -f "$GUEST/app.ppm" ] || { echo "E9-window-pixels: no guest PPM at $GUEST" >&2; exit 1; }
[ -f "$HOST/window.png" ] || { echo "E9-window-pixels: no host PNG at $HOST" >&2; exit 1; }
if [ ! -f "$HOST/window-srgb.png" ]; then
    sips -s format png --matchTo '/System/Library/ColorSync/Profiles/sRGB Profile.icc' \
        "$HOST/window.png" --out "$HOST/window-srgb.png" >/dev/null
fi
rc=0
python3 "$ROOT/tools/tests/E9-window-pixels.py" \
    "$GUEST/app.ppm" "$HOST/window-srgb.png" "$@" > "$GUEST/pixels.stats.txt" || rc=$?
cat "$GUEST/pixels.stats.txt"
exit "$rc"
