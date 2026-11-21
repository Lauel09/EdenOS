#!/bin/sh
# Y9-build-lua.sh -- build the real third-party tool lua 5.4.6 from source
# with Apple's SDK/toolchain for x86_64 (M5 item 4).  The source archive is
# vendored next to this script (official lua.org tarball, SHA-256 verified by
# Y9-m5.sh) so the scoreboard is reproducible without network access.
#
# The resulting interpreter is copied into the guest UNCHANGED.
set -eu

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
BIN="$HERE/Y9-bin"
SRC="$HERE/Y9-lua-5.4.6"
TAR="$HERE/Y9-lua-5.4.6.tar.gz"
SDK=${Y9_SDK:-/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk}
CFLAGS="-arch x86_64 -isysroot $SDK -mmacos-version-min=10.15 -O2 -std=gnu99 -w"

want=7d5ea1b9cb6aa0b59ca3dde1c6adcb57ef83a1ba8e5432c0ecd06bf439b3ad88
got=$(shasum -a 256 "$TAR" | awk '{print $1}')
[ "$got" = "$want" ] || { echo "Y9-build-lua: bad tarball sha256 $got" >&2; exit 1; }

if [ ! -f "$SRC/src/lua.c" ]; then
    rm -rf "$SRC"
    tar xzf "$TAR" -C "$HERE"
    [ -d "$HERE/lua-5.4.6" ] && mv "$HERE/lua-5.4.6" "$SRC"
fi
mkdir -p "$BIN"
cd "$SRC/src"

clang $CFLAGS -o "$BIN/y9lua" \
    lapi.c lcode.c lctype.c ldebug.c ldo.c ldump.c lfunc.c lgc.c llex.c \
    lmem.c lobject.c lopcodes.c lparser.c lstate.c lstring.c ltable.c \
    ltm.c lundump.c lvm.c lzio.c lauxlib.c lbaselib.c lcorolib.c ldblib.c \
    liolib.c lmathlib.c loadlib.c loslib.c lstrlib.c ltablib.c lutf8lib.c \
    linit.c lua.c -lm || { echo "Y9-build-lua: clang failed" >&2; exit 1; }

cat > "$BIN/y9lua.script" <<'EOF'
-- Fixed script: host and guest must print identical Y9L: lines.
print("Y9L:hello", 6 * 7)
local t = { 3, 1, 2 }; table.sort(t)
print("Y9L:sort", table.concat(t, ","))
print("Y9L:string", string.upper("ravynos"))
print("Y9L:io", io.open and "yes" or "no")
print("Y9L:ver", _VERSION)
EOF

"$BIN/y9lua" "$BIN/y9lua.script" > "$BIN/y9lua.host.out" 2>&1 || true
echo "Y9-build-lua: built y9lua ($(file -b "$BIN/y9lua"))"
echo "Y9-build-lua: PASS"
