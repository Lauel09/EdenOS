#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Host parity probe: Denim iso9660/kcgen vs the Python reference tools.
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${D10_OUT:-$ROOT/out/D10/probe}
BIN=$OUT/bin
DENIM=${DENIM:-denim}
PY=${PYTHON:-python3}
mkdir -p "$BIN"
command -v "$DENIM" >/dev/null || { echo "D10-probe: denim compiler not found" >&2; exit 2; }

stale() {
    [ -x "$1" ] || return 0
    for f in "$2"/src/*.den "$2"/package.toml; do
        [ "$f" -nt "$1" ] && return 0
    done
    return 1
}

for tool in iso9660 kcgen; do
    if stale "$BIN/$tool" "$ROOT/tools/image/$tool"; then
        "$DENIM" build "$ROOT/tools/image/$tool" -o "$BIN/$tool" >"$OUT/build-$tool.log" 2>&1
        rm -rf "$ROOT/tools/image/$tool/out"
    fi
done

T=$(mktemp -d "${TMPDIR:-/tmp}/d10probe.XXXXXX")
trap 'rm -rf "$T"' EXIT

# parity <name> <tool> <output-file-or-empty> <args...>
parity() {
    name=$1
    tool=$2
    outfile=$3
    shift 3
    for f in $outfile; do
        rm -f "$f" "$f.ref"
    done
    rcp=0
    "$PY" "$ROOT/tools/image/$tool.py" "$@" >"$T/$name.py.out" 2>"$T/$name.py.err" || rcp=$?
    for f in $outfile; do
        [ -e "$f" ] && mv "$f" "$f.ref"
    done
    rcd=0
    "$BIN/$tool" "$@" >"$T/$name.de.out" 2>"$T/$name.de.err" || rcd=$?
    bad=""
    [ "$rcp" = "$rcd" ] || bad="$bad rc=$rcp/$rcd"
    cmp -s "$T/$name.py.out" "$T/$name.de.out" || bad="$bad stdout"
    cmp -s "$T/$name.py.err" "$T/$name.de.err" || bad="$bad stderr"
    for f in $outfile; do
        if [ -e "$f.ref" ] || [ -e "$f" ]; then
            cmp -s "$f.ref" "$f" || bad="$bad file:$(basename "$f")"
        fi
    done
    if [ -z "$bad" ]; then
        echo "PASS $name" >"$T/res.$name"
    else
        echo "FAIL $name:$bad" >"$T/res.$name"
    fi
}

# --- iso9660: real directory tree, El Torito + EFI boot entries -------------
ST=$T/stage
mkdir -p "$ST/sub/deep" "$ST/emptydir"
printf 'hello\n' >"$ST/hello.txt"
printf 'x' >"$ST/sub/x.bin"
printf 'deep\n' >"$ST/sub/deep/d.txt"
: >"$ST/empty"
"$PY" -c 'import sys; sys.stdout.write("A" * 3000)' >"$ST/big.txt"
"$PY" -c 'import sys; sys.stdout.write("B" * 4096)' >"$ST/boot.img"
"$PY" -c 'import sys; sys.stdout.write("C" * 8192)' >"$ST/efi.img"
parity iso-plain iso9660 "$T/plain.iso" build "$ST" -o "$T/plain.iso" --timestamp 0 &
parity iso-manifest iso9660 "$T/man.iso $T/man.txt" build "$ST" -o "$T/man.iso" --volume-id PROBE --timestamp 1700000000 --print-manifest "$T/man.txt" &
parity iso-boot iso9660 "$T/boot.iso" build "$ST" -o "$T/boot.iso" --boot-image boot.img --boot-load-size 4 --efi-image efi.img --timestamp 0 &
parity iso-level1 iso9660 "$T/lev1.iso" build "$ST" -o "$T/lev1.iso" --level 1 --timestamp 0 &
parity iso-help iso9660 "" -h &
parity iso-err-src iso9660 "" build "$T/nope" -o "$T/x.iso" --timestamp 0 &

# --- kcgen: real kernelcache from synthetic kernel + kext bundles -----------
D10_ROOT=$ROOT "$PY" - "$T" <<'EOF'
import os
import sys
sys.path.insert(0, os.path.join(os.environ.get("D10_ROOT", ""), "tools", "tests"))
root = sys.argv[1]
import test_kcgen as fx
fx.make_kext(root, "com.example.dep", "dep", with_refs=False)
fx.make_kext(root, "com.example.main", "main")
fx.make_kernel(os.path.join(root, "kernel"))
fx.make_pseudo(root)
EOF
EXT=$T/Extensions
mkdir -p "$EXT"
cp -R "$T/main.kext" "$T/dep.kext" "$EXT/"
parity kc-coalesced kcgen "$T/kc.bin" --kernel "$T/kernel" --kext-dir "$EXT" --out "$T/kc.bin" --format coalesced &
parity kc-old kcgen "$T/kc-old.bin" --kernel "$T/kernel" --kext-dir "$EXT" --out "$T/kc-old.bin" --format old &
parity kc-check kcgen "" --kernel "$T/kernel" --kext-dir "$EXT" --check &
parity kc-help kcgen "" -h &
parity kc-err-noout kcgen "" --kernel "$T/kernel" --kext-dir "$EXT" &

wait
CASES="iso-plain iso-manifest iso-boot iso-level1 iso-help iso-err-src kc-coalesced kc-old kc-check kc-help kc-err-noout"
fail=0
for name in $CASES; do
    if [ -e "$T/res.$name" ]; then
        line=$(cat "$T/res.$name")
    else
        line="FAIL $name:no-result"
    fi
    echo "$line"
    case $line in FAIL*) fail=$((fail + 1)) ;; esac
done
pass=$(( $(echo $CASES | wc -w) - fail ))
echo "D10-probe: $pass passed, $fail failed"
[ "$fail" = 0 ]
