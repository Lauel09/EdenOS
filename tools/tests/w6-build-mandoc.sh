#!/bin/sh
# W6: mandoc builds when TARGET_ARCH leaks in via MAKEFLAGS.
#
# Regression probe: BSD/usr.bin/mandoc drives B3-build-mandoc.sh,
# whose GNU make COMPILE.c appends $(TARGET_ARCH). bmake passes
# TARGET_ARCH=x86_64 on the command line and through MAKEFLAGS to
# sub-makes; GNU make re-imports it from MAKEFLAGS even when the
# shell variable is unset, producing "clang: error: no such file
# or directory: 'x86_64'". B3 now clears MAKEFLAGS and overrides
# TARGET_ARCH empty.
#
# Simulates that environment (TARGET_ARCH set + MAKEFLAGS carrying
# it), deletes the installed mandoc, reruns B3, and asserts the
# rebuilt binary. Exit: 0 = pass, 1 = fail, 2 = missing prereqs.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYS=$BUILD/sysroot
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain

[ -x "$TC/usr/bin/clang" ] || { echo "SKIP: no built toolchain at $TC (run tools/macbuild.sh --stage Developer)"; exit 2; }
[ -d "$SDK/usr/include" ] || { echo "SKIP: no built SDK at $SDK (run tools/macbuild.sh --stage Developer)"; exit 2; }

rm -f "$SYS/usr/bin/mandoc"
if ! env TARGET_ARCH=x86_64 MAKEFLAGS="TARGET_ARCH=x86_64" \
        sh "$ROOT/tools/tests/B3-build-mandoc.sh" >"$BUILD/w6-mandoc-b3.log" 2>&1; then
    echo "FAIL: B3-build-mandoc.sh failed under TARGET_ARCH/MAKEFLAGS leak (log: $BUILD/w6-mandoc-b3.log)"
    tail -n 20 "$BUILD/w6-mandoc-b3.log"
    exit 1
fi

FAILS=0
if [ -f "$SYS/usr/bin/mandoc" ]; then
    echo "PASS: $SYS/usr/bin/mandoc exists"
else
    echo "FAIL: $SYS/usr/bin/mandoc missing"; FAILS=$((FAILS+1))
fi
case "$(file "$SYS/usr/bin/mandoc" 2>/dev/null)" in
    *x86_64*) echo "PASS: mandoc is Mach-O x86_64" ;;
    *) echo "FAIL: mandoc has unexpected file type: $(file "$SYS/usr/bin/mandoc" 2>/dev/null)"; FAILS=$((FAILS+1)) ;;
esac
if grep -q "no such file or directory: 'x86_64'" "$BUILD/w6-mandoc-b3.log"; then
    echo "FAIL: B3 log still contains bare-x86_64 clang errors"; FAILS=$((FAILS+1))
else
    echo "PASS: no bare-x86_64 clang errors in B3 log"
fi

if [ "$FAILS" -eq 0 ]; then echo "w6-build-mandoc: PASS"; exit 0; fi
echo "w6-build-mandoc: FAIL ($FAILS checks)"
exit 1
