#!/bin/sh
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
OUT=${OUT:-$ROOT/out/C5}
"$HERE/C5-build-probes.sh"
for p in signals pthread kqueue process pipe-pty mmap limits; do
	"$OUT/bin/C5-$p" > "$OUT/host-$p.txt"
done
if [ $# -ge 1 ]; then
	exec python3 "$HERE/C5-parity-classify.py" "$1"
fi
echo "C5-probe-gate: host PASS"
