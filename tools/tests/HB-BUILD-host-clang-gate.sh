#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# HB-BUILD-host-clang-gate.sh -- The toolchain compiler must be native on Apple silicon.
# Checks tools/fleet/host-clang.sh on a throwaway build folder, then the real ../build.
# No x86_64 program is started, so this cannot hang when Rosetta does.
set -eu
[ "$(uname -s)" = Darwin ] && [ "$(sysctl -n hw.optional.arm64 2>/dev/null || echo 0)" = 1 ] || {
    echo "SKIP: not an Apple silicon host"; exit 0; }

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
FIX="$ROOT/tools/fleet/host-clang.sh"
REL=Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
T=$(mktemp -d "${TMPDIR:-/tmp}/host-clang.XXXXXX")
trap 'rm -rf "${T:?}"' EXIT
FAILS=0
check() { # NAME EXPECTED ACTUAL
    if [ "$2" = "$3" ]; then echo "CHECK $1: PASS"; else echo "CHECK $1: FAIL (want '$2', got '$3')"; FAILS=$((FAILS + 1)); fi
}
arch_of() { /usr/bin/lipo -archs "$1" 2>/dev/null | tr -d ' '; }

mkdir -p "$T/b/$REL" "$T/b/llvm-x86_64/bin" "$T/b/llvm-arm64/bin"
echo 'int main(void) { return 0; }' > "$T/m.c"
for a in x86_64 arm64; do /usr/bin/clang -arch $a "$T/m.c" -o "$T/b/llvm-$a/bin/clang-17"; done
ln -s ../../../../../../../../llvm-x86_64/bin/clang-17 "$T/b/$REL/clang-17"
ln -s clang-17 "$T/b/$REL/clang"
check starts-x86_64 x86_64 "$(arch_of "$T/b/$REL/clang")"
sh "$FIX" "$T/b" > /dev/null
check switched-to-arm64 arm64 "$(arch_of "$T/b/$REL/clang")"
check default-target-kept "--target=x86_64-apple-darwin" "$(cat "$T/b/llvm-arm64/bin/clang.cfg")"
check second-run-silent "" "$(sh "$FIX" "$T/b" 2>&1)"
rm "$T/b/llvm-arm64/bin/"*.cfg
sh "$FIX" "$T/b" > /dev/null
check native-without-target-repaired 3 "$(cat "$T/b/llvm-arm64/bin/"*.cfg 2>/dev/null | grep -cx -- '--target=x86_64-apple-darwin')"
rm "$T/b/$REL/clang-17" "$T/b/llvm-arm64/bin/clang-17"
ln -s ../../../../../../../../llvm-x86_64/bin/clang-17 "$T/b/$REL/clang-17"
if sh "$FIX" "$T/b" 2> /dev/null; then rc=0; else rc=$?; fi
check no-native-build-reported 1 "$rc"
check no-native-build-link-kept x86_64 "$(arch_of "$T/b/$REL/clang")"

REAL="$ROOT/../build/$REL/clang"
if [ -e "$REAL" ]; then
    case "$(arch_of "$REAL")" in x86_64) got=x86_64 ;; *) got=native ;; esac
    check real-toolchain native "$got"
    if [ "$got" = native ]; then
        "$REAL" -c "$T/m.c" -o "$T/m.o"
        check real-default-target x86_64 "$(arch_of "$T/m.o")"
    fi
fi
[ "$FAILS" = 0 ] || { echo "HB-BUILD-host-clang: FAIL ($FAILS)"; exit 1; }
echo "HB-BUILD-host-clang: PASS"
