#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE" && git rev-parse --show-toplevel)
WORK="$ROOT/out/D9/probe"
BIN="$WORK/bin"
FIX="$WORK/fixtures"
PYTHON=${PYTHON:-python3}
DENIM=${DENIM:-denim}
PY_DISK="$ROOT/tools/image/disk.py"
PY_HFS="$ROOT/tools/image/hfs.py"
mkdir -p "$BIN" "$WORK"

needs_build() {
    pkg=$1
    out=$2
    [ -x "$out" ] || return 0
    for f in "$ROOT/tools/image/$pkg/src/"*.den "$ROOT/tools/image/$pkg/package.toml"; do
        [ "$f" -nt "$out" ] && return 0
    done
    return 1
}

if needs_build disk "$BIN/disk"; then
    "$DENIM" build "$ROOT/tools/image/disk" -o "$BIN/disk" > "$WORK/build-disk.log" 2>&1 || {
        echo "FAIL build disk ($WORK/build-disk.log)"; exit 1; }
fi
if needs_build hfs "$BIN/hfs"; then
    "$DENIM" build "$ROOT/tools/image/hfs" -o "$BIN/hfs" > "$WORK/build-hfs.log" 2>&1 || {
        echo "FAIL build hfs ($WORK/build-hfs.log)"; exit 1; }
fi

stale=0
[ -f "$FIX/disk.img" ] || stale=1
for f in "$PY_DISK" "$PY_HFS" "$ROOT/tools/tests/test_disk.py" \
        "$ROOT/tools/image/fat.py"; do
    [ "$f" -nt "$FIX/disk.img" ] && stale=1
done
if [ "$stale" = 1 ]; then
    rm -rf "$FIX"
    mkdir -p "$FIX"
    "$PYTHON" - "$ROOT" "$FIX" <<'EOF' || exit 1
import os, sys
root, fix = sys.argv[1], sys.argv[2]
sys.path.insert(0, os.path.join(root, "tools", "tests"))
sys.path.insert(0, os.path.join(root, "tools", "image"))
import test_disk
test_disk.make_volume_pair(__import__("pathlib").Path(fix))
EOF
    "$PYTHON" "$PY_DISK" build --esp "$FIX/esp.img" --hfs "$FIX/root.hfs" \
        -o "$FIX/disk.img" > /dev/null || { echo "FAIL fixture disk"; exit 1; }
fi

fail=0
start_ms=$(perl -MTime::HiRes=time -e 'printf "%d", time*1000')

py_disk() { "$PYTHON" "$PY_DISK" "$@"; }
py_hfs() { "$PYTHON" "$PY_HFS" "$@"; }

run_pair() {
    label=$1
    ref=$2
    new=$3
    shift 3
    "$ref" "$@" > "$WORK/ref.out" 2> "$WORK/ref.err"
    rrc=$?
    "$new" "$@" > "$WORK/new.out" 2> "$WORK/new.err"
    nrc=$?
    sed 's/^optional arguments:$/options:/' "$WORK/ref.out" > "$WORK/ref.norm.out"
    sed 's/^optional arguments:$/options:/' "$WORK/ref.err" > "$WORK/ref.norm.err"
    if [ "$rrc" = "$nrc" ] && cmp -s "$WORK/ref.norm.out" "$WORK/new.out" \
            && cmp -s "$WORK/ref.norm.err" "$WORK/new.err"; then
        echo "PASS $label"
    else
        echo "FAIL $label (rc ref=$rrc new=$nrc)"
        fail=1
    fi
}

run_pair "disk verify text" py_disk "$BIN/disk" verify "$FIX/disk.img"
run_pair "disk verify json" py_disk "$BIN/disk" verify --json "$FIX/disk.img"
run_pair "hfs verify" py_hfs "$BIN/hfs" verify "$FIX/root.hfs"
run_pair "disk no args" py_disk "$BIN/disk"
run_pair "disk bogus" py_disk "$BIN/disk" --bogus
run_pair "hfs build missing -o" py_hfs "$BIN/hfs" build

"$PYTHON" "$PY_HFS" build -o "$FIX/ref.hfs" --root "$FIX/root" --partition none \
    --free-mb 1 > /dev/null 2>&1 || { echo "FAIL hfs ref build"; fail=1; }
"$BIN/hfs" build -o "$FIX/new.hfs" --root "$FIX/root" --partition none \
    --free-mb 1 > /dev/null 2>&1 || { echo "FAIL hfs denim build"; fail=1; }
if cmp -s "$FIX/ref.hfs" "$FIX/new.hfs"; then
    echo "PASS hfs build image identical"
else
    echo "FAIL hfs build image identical"
    fail=1
fi

"$BIN/disk" build --esp "$FIX/esp.img" --hfs "$FIX/root.hfs" -o "$FIX/newdisk.img" \
    > /dev/null || { echo "FAIL disk denim build"; fail=1; }
if cmp -s "$FIX/disk.img" "$FIX/newdisk.img"; then
    echo "PASS disk build image identical"
else
    echo "FAIL disk build image identical"
    fail=1
fi

end_ms=$(perl -MTime::HiRes=time -e 'printf "%d", time*1000')
elapsed=$((end_ms - start_ms))
times > "$WORK/times.txt"
cpu_ms=$(awk '{for(i=1;i<=NF;i++){split($i,a,"m"); s+=a[1]*60000+a[2]*1000}}
    END{printf "%d", s}' "$WORK/times.txt")
echo "elapsed ${elapsed}ms wall, ${cpu_ms}ms cpu"
if [ "$cpu_ms" -ge 2000 ]; then
    echo "FAIL cpu ${cpu_ms}ms >= 2000ms"
    fail=1
fi

if [ "$fail" = 0 ]; then
    echo "D9-PROBE PASS"
    exit 0
fi
echo "D9-PROBE FAIL"
exit 1
