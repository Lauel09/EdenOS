#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
OUT=${D5_OUT:-$ROOT/out/D5/probe}
BIN=$OUT/symaudit
DENIM=${DENIM:-$(command -v denim || true)}
[ -n "$DENIM" ] || DENIM=$HOME/.local/bin/denim
mkdir -p "$OUT"
stale=0
[ -x "$BIN" ] || stale=1
for f in "$ROOT"/tools/symaudit/src/*.den "$ROOT"/tools/symaudit/package.toml; do
    [ "$f" -nt "$BIN" ] && stale=1
done
if [ "$stale" = 1 ]; then
    "$DENIM" build "$ROOT/tools/symaudit" -o "$BIN" > "$OUT/build.log" 2>&1 || {
        echo FAIL build
        tail -5 "$OUT/build.log"
        exit 1
    }
fi
fails=0
check() {
    name=$1
    shift
    "$BIN" "$@" > "$OUT/$name.denim" 2>&1
    drc=$?
    python3 -I "$ROOT/tools/symaudit.py" "$@" > "$OUT/$name.py" 2>&1
    prc=$?
    if [ "$drc" = "$prc" ] && cmp -s "$OUT/$name.denim" "$OUT/$name.py"; then
        echo "PASS $name rc=$drc"
    else
        echo "FAIL $name rc=$drc/$prc"
        diff "$OUT/$name.py" "$OUT/$name.denim" | head -5
        fails=1
    fi
}
check true / /usr/bin/true
check otool / /usr/bin/otool
check usr-true /usr /usr/bin/true
if [ "$fails" = 0 ]; then
    echo PASS
else
    echo FAIL
fi
exit "$fails"
