#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT="$ROOT/out/D6/probe"
FX="$OUT/fx"
PY=${PYTHON:-python3}
DENIM=${DENIM:-}
if [ -z "$DENIM" ]; then
    DENIM=$(command -v denim 2>/dev/null || true)
fi
if [ -z "$DENIM" ]; then
    DENIM="$HOME/.local/bin/denim"
fi
if [ ! -x "$DENIM" ]; then
    echo "FAIL denim compiler not found (set DENIM)"
    exit 1
fi
mkdir -p "$OUT/bin" "$FX"
fails=0
cases=0

pass() { cases=$((cases + 1)); echo "PASS $1"; }
fail() { cases=$((cases + 1)); fails=$((fails + 1)); echo "FAIL $1"; }

build_tool() {
    name=$1
    pkg="$ROOT/tools/image/$name"
    bin="$OUT/bin/$name"
    stale=0
    [ -x "$bin" ] || stale=1
    if [ "$stale" = 0 ]; then
        [ "$pkg/package.toml" -nt "$bin" ] && stale=1
        for s in "$pkg"/src/*.den; do
            [ "$s" -nt "$bin" ] && stale=1
        done
    fi
    if [ "$stale" = 1 ]; then
        "$DENIM" build "$pkg" -o "$bin" >"$OUT/build-$name.log" 2>&1 || return 1
        rm -rf "$pkg/out"
    fi
    return 0
}

check() {
    tool=$1
    label=$2
    shift 2
    "$PY" "$ROOT/tools/image/$tool.py" "$@" >"$OUT/py.out" 2>"$OUT/py.err"
    prc=$?
    "$OUT/bin/$tool" "$@" >"$OUT/dn.out" 2>"$OUT/dn.err"
    drc=$?
    if [ "$prc" -eq "$drc" ] && cmp -s "$OUT/py.out" "$OUT/dn.out" \
        && cmp -s "$OUT/py.err" "$OUT/dn.err"; then
        pass "$label"
    else
        fail "$label (rc $prc vs $drc)"
    fi
}

check_json() {
    tool=$1
    label=$2
    shift 2
    rm -f "$OUT/py.json" "$OUT/dn.json"
    "$PY" "$ROOT/tools/image/$tool.py" --json "$OUT/py.json" "$@" \
        >"$OUT/py.out" 2>"$OUT/py.err"
    prc=$?
    "$OUT/bin/$tool" --json "$OUT/dn.json" "$@" >"$OUT/dn.out" 2>"$OUT/dn.err"
    drc=$?
    if [ "$prc" -eq "$drc" ] && cmp -s "$OUT/py.out" "$OUT/dn.out" \
        && cmp -s "$OUT/py.err" "$OUT/dn.err" \
        && cmp -s "$OUT/py.json" "$OUT/dn.json"; then
        pass "$label"
    else
        fail "$label (rc $prc vs $drc)"
    fi
}

for t in pe elf stamp; do
    build_tool "$t" || {
        fail "build $t"
        echo "D6-PROBE FAIL $fails of $cases"
        exit 1
    }
done

if [ ! -s "$FX/memprof.exe" ] || [ ! -s "$FX/hello64.obj" ]; then
    git -C "$ROOT" cat-file blob HEAD:Developer/Default.xctoolchain/llvm/clang/test/CodeGen/Inputs/memprof.exe \
        >"$FX/memprof.exe" 2>/dev/null || true
    git -C "$ROOT" cat-file blob HEAD:Developer/Default.xctoolchain/llvm/lld/test/COFF/Inputs/hello64.obj \
        >"$FX/hello64.obj" 2>/dev/null || true
fi

if [ ! -f "$FX/valid.elf" ] || [ ! -f "$FX/valid.efi" ]; then
"$PY" - "$FX" <<'EOF'
import struct
import sys
fx = sys.argv[1]


def sec(name, vsize, vaddr, rawsize, rawptr, chars):
    return name[:8].ljust(8, b"\0") + struct.pack(
        "<IIIIIIHHI", vsize, vaddr, rawsize, rawptr, 0, 0, 0, 0, chars)


dos = bytearray(0x80)
dos[0:2] = b"MZ"
struct.pack_into("<I", dos, 0x3C, 0x80)
coff = struct.pack("<HHIIIHH", 0xAA64, 2, 0, 0, 0, 240, 0x22)
opt = bytearray(240)
struct.pack_into("<H", opt, 0, 0x20B)
struct.pack_into("<I", opt, 16, 0x1000)
struct.pack_into("<Q", opt, 24, 0x400000)
struct.pack_into("<I", opt, 32, 0x1000)
struct.pack_into("<I", opt, 36, 0x200)
struct.pack_into("<I", opt, 56, 0x3000)
struct.pack_into("<I", opt, 60, 0x200)
struct.pack_into("<H", opt, 68, 10)
struct.pack_into("<I", opt, 108, 16)
pe = bytes(dos) + b"PE\0\0" + coff + bytes(opt)
pe += sec(b".text", 0x100, 0x1000, 0x200, 0x200, 0x20000000)
pe += sec(b".data", 0x80, 0x2000, 0x200, 0x200, 0x40000040)
pe += b"\0" * (0x400 - len(pe))
open(fx + "/valid.efi", "wb").write(pe)
open(fx + "/trunc.efi", "wb").write(pe[:0x180])

ph = struct.pack("<IIQQQQQQ", 1, 5, 0x1000, 0x100000, 0, 0x100, 0x200, 0x1000)
h = b"\x7fELF" + bytes([2, 1, 1, 0]) + b"\0" * 8
h += struct.pack("<HHIQQQIHHHHHH", 2, 0x3E, 1, 0x100080, 64, 0, 0, 64, 56, 1,
                 64, 0, 0)
elf = h + ph
elf += b"\0" * (0x2000 - len(elf))
open(fx + "/valid.elf", "wb").write(elf)
open(fx + "/bad.elf", "wb").write(b"XXXX" + elf[4:])
EOF
fi

rm -f "$FX/job.plist"
printf '<plist/>\n' >"$FX/job.plist"

SR="$FX/sroot"
SB="$FX/sbuild"
if [ ! -e "$OUT/.stamp-fixture" ]; then
rm -rf "$SR" "$SB"
mkdir -p "$SR/BSD/etc" "$SR/tools/image" "$SR/BSD/usr.bin/man/pages" \
    "$SR/BSD/share/locale/en_US" "$SB/sysroot"
for f in BSD/etc/master.passwd BSD/etc/passwd BSD/etc/group BSD/etc/hosts \
    BSD/etc/shells BSD/etc/profile BSD/etc/zprofile BSD/etc/zshrc \
    tools/xnu-boot.sh tools/image/hfs.py tools/symaudit.py; do
    [ -f "$ROOT/$f" ] && cp "$ROOT/$f" "$SR/$f"
done
[ -f "$ROOT/BSD/usr.bin/man/pages/ls.1" ] &&
    cp "$ROOT/BSD/usr.bin/man/pages/ls.1" "$SR/BSD/usr.bin/man/pages/ls.1"
printf 'loc\n' >"$SR/BSD/share/locale/en_US/LC_MESSAGES"
S="$SB/sysroot"
mkdir -p "$S/bin/sub" "$S/bin/emptydir" "$S/usr/bin" "$S/usr/lib" \
    "$S/private/etc" "$S/sbin" \
    "$S/System/Library/CoreServices/WindowServer.app/Contents/MacOS" \
    "$S/System/Library/Frameworks" "$S/System/Library/Colors"
cp /bin/sh "$S/bin/sh" 2>/dev/null || printf '#!/bin/sh\n' >"$S/bin/sh"
chmod 755 "$S/bin/sh"
printf 'z' >"$S/bin/zfile"
printf 'A' >"$S/bin/Afile"
printf 'd' >"$S/bin/sub/deep"
chmod 600 "$S/bin/sub/deep"
chmod 751 "$S/bin/emptydir"
printf -- '-' >"$S/bin/-dash"
printf 'n' >"$S/bin/with
nl"
printf 'p' >"$S/bin/with|pipe"
printf 's' >"$S/bin/sp ace"
printf 'u' >"$S/bin/éfile"
mkdir -p "$S/bin/Édir"
printf '0' >"$S/bin/nopermfile"
chmod 000 "$S/bin/nopermfile"
ln -s sh "$S/bin/linkfile"
ln -s sub "$S/bin/linkdir"
ln -s nope "$S/bin/broken"
ln -s ../bin "$S/bin/loop"
mkfifo "$S/bin/fifo"
printf 's' >"$S/bin/setuid"
chmod 4755 "$S/bin/setuid"
printf 't' >"$S/usr/bin/tool"
chmod 755 "$S/usr/bin/tool"
printf '\317\372' >"$S/usr/lib/libx.dylib"
printf '127.0.0.1\n' >"$S/private/etc/hosts"
printf '<plist/>\n' >"$S/System/Library/CoreServices/SystemVersion.plist"
printf 'ws' >"$S/System/Library/CoreServices/WindowServer.app/Contents/MacOS/WindowServer"
chmod 777 "$S/sbin"
printf 'o' >"$S/bin/old"
touch -t 196912312359.59 "$S/bin/old"
printf 'f' >"$S/bin/future"
touch -t 203001010000.00 "$S/bin/future"
printf 'e' >"$S/bin/epochns"
touch -t 197001010000.01 "$S/bin/epochns"
for p in "$S/bin/with
nl" "$S/bin/with|pipe" "$S/bin/sp ace" "$S/bin/éfile"; do
    chmod 644 "$p"
done
chmod 644 "$FX/job.plist"
find "$FX" -exec touch -h -t 202401020304.05 {} + 2>/dev/null
chmod 000 "$S/bin/nopermfile"
touch "$OUT/.stamp-fixture"
fi

check pe valid.efi "$FX/valid.efi"
check pe truncated "$FX/trunc.efi"
if [ -s "$FX/hello64.obj" ]; then
    check pe real-coff "$FX/hello64.obj"
fi

check elf generated "$FX/valid.elf" --require-load --min-vaddr 0x100000 \
    --max-end 0x100000000
if [ -s "$FX/memprof.exe" ]; then
    check elf real-plain "$FX/memprof.exe"
    check_json elf json-real "$FX/memprof.exe"
fi

check stamp fixture "$SR" "$SB"
if [ -d "$ROOT/../build/sysroot-arm64" ]; then
    check stamp real-sysroot "$ROOT" "$ROOT/../build" --sysroot sysroot-arm64
fi

if [ "$fails" -eq 0 ]; then
    echo "D6-PROBE PASS $cases cases"
    exit 0
fi
echo "D6-PROBE FAIL $fails of $cases cases"
exit 1
