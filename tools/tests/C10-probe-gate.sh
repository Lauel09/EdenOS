#!/bin/sh
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
OUT=${OUT:-$ROOT/out/C10}
mkdir -p "$OUT/bin"
xcrun --sdk macosx clang -arch arm64 -O1 -w -o "$OUT/bin/C10-vfork" "$HERE/C10-vfork.c"
"$OUT/bin/C10-vfork" > "$OUT/host-vfork.txt"
diff -u "$HERE/C10-vfork.host.txt" "$OUT/host-vfork.txt"
if [ $# -ge 1 ]; then
	guest=$1/C10-vfork.txt
	grep -v '^user_atfork_called=' "$HERE/C10-vfork.host.txt" > "$OUT/host-vfork-known.txt"
	grep -v '^user_atfork_called=' "$guest" > "$OUT/guest-vfork-known.txt"
	diff -u "$OUT/host-vfork-known.txt" "$OUT/guest-vfork-known.txt"
	echo "C10-probe-gate: KNOWN $(grep '^user_atfork_called=' "$guest") (host user_atfork_called=0; v1 _libc_functions has no handlers-only flag)"
fi
echo "C10-probe-gate: PASS"
