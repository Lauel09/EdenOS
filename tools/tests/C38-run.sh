#!/bin/sh
# C38 probe runner: host builds+runs the probe, guest extracts its serial
# output from a gate log and compares it per check with the host golden.
# usage: C38-run.sh host|golden|guest <serial-log>
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
if [ -d "$ROOT/../../out" ]; then
    OUT="$ROOT/../../out/C38"
else
    OUT="$ROOT/out/C38"
fi
MODE=${1:-host}
mkdir -p "$OUT"
case "$MODE" in
host)
    mkdir -p "$OUT/host"
    clang -arch arm64 -fblocks -o "$OUT/host/C38probe" "$HERE/C38-probe.c" \
        -framework CoreFoundation || exit 1
    "$OUT/host/C38probe" > "$OUT/host/C38probe.txt" 2>&1
    rc=$?
    echo "C38-RUN host rc=$rc lines=$(wc -l < "$OUT/host/C38probe.txt" | tr -d ' ')"
    exit $rc
    ;;
golden)
    cp "$OUT/host/C38probe.txt" "$HERE/C38-probe.host.txt"
    echo "C38-GOLDEN $(shasum -a 256 "$HERE/C38-probe.host.txt" | cut -d' ' -f1)"
    ;;
guest)
    [ $# -ge 2 ] || { echo "usage: C38-run.sh guest <serial-log>" >&2; exit 2; }
    tr -d '\r' < "$2" | sed -n '/C38-BEGIN/,/C38-END/p' > "$OUT/guest.txt"
    python3 "$HERE/C38-compare.py" "$HERE/C38-probe.host.txt" "$OUT/guest.txt"
    ;;
*)
    echo "usage: C38-run.sh host|golden|guest <serial-log>" >&2
    exit 2
    ;;
esac
