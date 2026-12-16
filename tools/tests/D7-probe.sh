#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${D7_OUT:-$ROOT/out/D7}
BIN=$OUT/bin
DENIM=${DENIM:-denim}
PY=${PYTHON:-python3}
mkdir -p "$BIN"
export SOURCE_DATE_EPOCH=123456789
command -v "$DENIM" >/dev/null || { echo "D7-probe: denim compiler not found" >&2; exit 2; }

stale() {
    [ -x "$1" ] || return 0
    for f in "$2"/src/*.den "$2"/package.toml; do
        [ "$f" -nt "$1" ] && return 0
    done
    return 1
}

if stale "$BIN/bootstub" "$ROOT/tools/image/bootstub"; then
    "$DENIM" build "$ROOT/tools/image/bootstub" -o "$BIN/bootstub" >/dev/null
fi
if stale "$BIN/fat" "$ROOT/tools/image/fat"; then
    "$DENIM" build "$ROOT/tools/image/fat" -o "$BIN/fat" >/dev/null
fi

T=$(mktemp -d "${TMPDIR:-/tmp}/d7probe.XXXXXX")
trap 'rm -rf "$T"' EXIT
pass=0
fail=0

parity() {
    name=$1
    tool=$2
    outs=$3
    shift 3
    for o in $outs; do
        rm -f "$o" "$o.ref"
    done
    rcp=0
    "$PY" "$ROOT/tools/image/$tool.py" "$@" >"$T/$name.py.out" 2>"$T/$name.py.err" || rcp=$?
    for o in $outs; do
        if [ -e "$o" ]; then mv "$o" "$o.ref"; fi
    done
    rcd=0
    "$BIN/$tool" "$@" >"$T/$name.de.out" 2>"$T/$name.de.err" || rcd=$?
    bad=""
    [ "$rcp" = "$rcd" ] || bad="$bad rc=$rcp/$rcd"
    if [ -n "$outs" ] && [ "$rcp" != 0 ]; then bad="$bad unexpected-rc"; fi
    cmp -s "$T/$name.py.out" "$T/$name.de.out" || bad="$bad stdout"
    cmp -s "$T/$name.py.err" "$T/$name.de.err" || bad="$bad stderr"
    for o in $outs; do
        if [ -e "$o.ref" ] || [ -e "$o" ]; then
            cmp -s "$o.ref" "$o" || bad="$bad file:$(basename "$o")"
        fi
    done
    if [ -z "$bad" ]; then
        pass=$((pass + 1))
        echo "PASS $name"
    else
        fail=$((fail + 1))
        echo "FAIL $name:$bad"
    fi
}

ST=$T/stage
mkdir -p "$ST/sub/deep" "$ST/emptydir"
printf 'hello\n' >"$ST/hello.txt"
printf 'x' >"$ST/sub/x.bin"
"$PY" -c 'import sys; sys.stdout.write("A" * 5000)' >"$ST/big.txt"
: >"$ST/empty"
printf 'deep\n' >"$ST/sub/deep/d.txt"

parity fat-nogpt fat "$T/f2.img" build "$ST" -o "$T/f2.img" --no-gpt --size-mb 3 --timestamp 0
parity fat-manifest fat "$T/f6.img $T/f6.txt" build "$ST" -o "$T/f6.img" --print-manifest "$T/f6.txt" --size-mb 4 --timestamp 0
"$PY" "$ROOT/tools/image/fat.py" build "$ST" -o "$T/bare.img" --no-gpt --size-mb 3 --timestamp 0 >/dev/null
parity fat-wrap fat "$T/w1.img" wrap --fat "$T/bare.img" -o "$T/w1.img"
parity fat-err-src fat "" build "$T/nope" -o "$T/x1.img"
parity fat-err-noout fat "" build "$ST"
mkdir -p "$T/uni"
printf 'u\n' >"$T/uni/café.txt"
parity fat-err-unicode fat "" build "$T/uni" -o "$T/xu.img" --timestamp 0
parity fat-help fat "" -h
parity fat-help-build fat "" build -h
parity fat-help-wrap fat "" wrap -h

parity bs-markers bootstub "$T/bs2.bin" -o "$T/bs2.bin" --marker AAA --marker "" --marker "hello world" --marker "a	b"
parity bs-hex bootstub "" -o "$T/bs6.bin" --print-hex
parity bs-delay0 bootstub "$T/bs3.bin" -o "$T/bs3.bin" --delay-loops 0
parity bs-err-emoji bootstub "" -o "$T/bs10.bin" --marker "x😀"
parity bs-err-noout bootstub "" --marker X
parity bs-help bootstub "" -h

echo "D7-probe: $pass passed, $fail failed"
[ "$fail" = 0 ]
