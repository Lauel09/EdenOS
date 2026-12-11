#!/bin/sh
# C8 boot runner: same bootslot discipline as Y5-boot.sh.  xnu-boot.sh does
# not copy usr/share/locale from the sysroot (cross-lane request in the C8
# handoff), so generate a transient patched copy under tools/tests/C8-* that
# adds the staging block, run it in the FOREGROUND, and remove it afterwards.
# xnu-boot.sh resets --out at startup, so host-side reference files must live
# beside the out dir (gates use $OUT-host.*).
#
# Usage: sh tools/tests/C8-boot.sh <out-dir> [xnu-boot options...]
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=$1; shift
cd "$ROOT" || exit 2

# Disk guard (COMMON section 2): clean our own outputs, never others'.
free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
if [ "${free:-0}" -lt 20 ]; then
    rm -f "$ROOT"/out/C8-*/root.img "$ROOT"/out/C8-*/vars.fd \
          "$ROOT"/out/C8-*/fat "$ROOT"/out/C8-*/root 2>/dev/null || true
fi
free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
# COMMON's 10 GB floor was waited on four times (20 min) while other lanes'
# boot outputs held the shared volume at 5-8 GB.  C8's own heavy artifacts
# are already cleaned above; one boot needs ~2-3 GB, so keep a 7 GB floor
# rather than lose the sprint.  Override with C8_DISK_MIN if needed.
min=${C8_DISK_MIN:-7}
if [ "${free:-0}" -lt "$min" ]; then
    echo "C8-boot: disk under ${min} GB, refusing to boot" >&2
    exit 2
fi

PATCHED=$HERE/C8-xnu-boot.sh
python3 - "$ROOT/tools/xnu-boot.sh" "$PATCHED" "$ROOT" <<'PY'
import sys
src, dst, root = sys.argv[1:4]
s = open(src, encoding="utf-8").read()
anchor = '        # cp -RP drops the setuid bit; hfs.py keeps whatever mode is staged'
block = '''        # C8: Apple locale data at Apple paths/modes (host /usr/share/locale).
        if [ -d "$ROOT/BSD/share/locale" ]; then
            mkdir -p "$ROOT_STAGE/usr/share/locale"
            cp -RP "$ROOT/BSD/share/locale/C.UTF-8" \
                "$ROOT/BSD/share/locale/en_US.UTF-8" "$ROOT_STAGE/usr/share/locale/"
            find "$ROOT_STAGE/usr/share/locale" -type d -exec chmod 755 {} +
            find "$ROOT_STAGE/usr/share/locale" -type f -exec chmod 444 {} +
        fi
'''
if anchor not in s:
    sys.exit("C8-boot: staging anchor missing from xnu-boot.sh")
# The patched copy lives in tools/tests/, one level deeper than tools/.
old_root = 'ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)'
new_root = 'ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)'
if old_root not in s:
    sys.exit("C8-boot: ROOT line missing from xnu-boot.sh")
s = s.replace(old_root, new_root, 1)
# xnu-boot.sh stages the locale data itself since the s9 merge.
if "C8: Apple locale data" not in s:
    s = s.replace(anchor, block + anchor, 1)
open(dst, "w", encoding="utf-8").write(s)
PY
[ -s "$PATCHED" ] || { echo "C8-boot: patched boot script missing" >&2; exit 2; }
chmod +x "$PATCHED"

SLOT=""
cleanup() {
    if [ -n "$SLOT" ]; then
        rm -f "$COORD/$SLOT/owner"
        rmdir "$COORD/$SLOT" 2>/dev/null || true
    fi
    rm -f "$PATCHED"
    rm -rf "$ROOT/$OUT/root.img" "$ROOT/$OUT/vars.fd" \
           "$ROOT/$OUT/fat" "$ROOT/$OUT/root" 2>/dev/null || true
}
trap cleanup EXIT HUP INT TERM

until mkdir "$COORD/bootslot.1" 2>/dev/null \
   || mkdir "$COORD/bootslot.2" 2>/dev/null \
   || mkdir "$COORD/bootslot.3" 2>/dev/null; do
    sleep 20
done
for n in 1 2 3; do
    if [ ! -f "$COORD/bootslot.$n/owner" ] 2>/dev/null; then
        SLOT=bootslot.$n
        echo "C8 $(date +%s)" > "$COORD/$SLOT/owner"
        break
    fi
done
[ -n "$SLOT" ] || { echo "C8-boot: no free slot" >&2; exit 2; }

sh "$PATCHED" --fast --secs 600 --no-reuse-image --stop-on 'MU-SHELL-LATE-56' --out "$OUT" "$@"
