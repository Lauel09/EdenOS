#!/bin/sh
# W6: libiconv build produces libcharset.1.dylib and libiconv.2.dylib.
#
# Regression probe: C2-build-libiconv.sh copied libcharset.1.dylib
# from the sysroot, assuming a leftover from an earlier BSD-stage
# build. On a clean build nothing builds it, so the Libraries stage
# died at that cp. C2 now builds libcharset from the vendored
# Libraries/libiconv/libcharset source (versions/exports per host
# probe: dyld_info -load_commands /usr/lib/libcharset.1.dylib and
# SDK libcharset.1.tbd) and installs it to sysroot + SDK before
# linking libiconv.2.dylib (which LC_REEXPORTs it).
#
# Deletes any existing libcharset/libiconv dylibs, runs C2, then
# asserts the installed artifacts, the reexport load command, and
# the exported symbols. Exit: 0 = pass, 1 = fail, 2 = missing prereqs.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYS=$BUILD/sysroot
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain

[ -x "$TC/usr/bin/clang" ] || { echo "SKIP: no built toolchain at $TC (run tools/macbuild.sh --stage Developer)"; exit 2; }
[ -d "$SDK/usr/include" ] || { echo "SKIP: no built SDK at $SDK (run tools/macbuild.sh --stage Developer)"; exit 2; }

rm -f "$SYS/usr/lib/libcharset.1.dylib" "$SDK/usr/lib/libcharset.1.dylib" \
      "$SYS/usr/lib/libiconv.2.dylib" "$SDK/usr/lib/libiconv.2.dylib"
if ! sh "$ROOT/tools/tests/C2-build-libiconv.sh" >"$BUILD/w6-libiconv-c2.log" 2>&1; then
    echo "FAIL: C2-build-libiconv.sh failed (log: $BUILD/w6-libiconv-c2.log)"
    tail -n 20 "$BUILD/w6-libiconv-c2.log"
    exit 1
fi
echo "C2-build-libiconv: PASS"

FAILS=0
check_file() {
    if [ -f "$1" ]; then echo "PASS: $1 exists"; else echo "FAIL: $1 missing"; FAILS=$((FAILS+1)); fi
}
check_file "$SYS/usr/lib/libcharset.1.dylib"
check_file "$SDK/usr/lib/libcharset.1.dylib"
check_file "$SYS/usr/lib/libiconv.2.dylib"
check_file "$SDK/usr/lib/libiconv.2.dylib"
for sym in locale_charset libcharset_set_relocation_prefix; do
    if nm -gU "$SYS/usr/lib/libcharset.1.dylib" 2>/dev/null | grep -q "_$sym"; then
        echo "PASS: libcharset exports _$sym"
    else
        echo "FAIL: libcharset does not export _$sym"; FAILS=$((FAILS+1))
    fi
done
if otool -L "$SYS/usr/lib/libiconv.2.dylib" 2>/dev/null | grep -q "libcharset.1.dylib"; then
    echo "PASS: libiconv.2.dylib reexports libcharset.1.dylib"
else
    echo "FAIL: libiconv.2.dylib lacks libcharset reexport"; FAILS=$((FAILS+1))
fi
if otool -l "$SYS/usr/lib/libcharset.1.dylib" 2>/dev/null | grep -A6 LC_ID_DYLIB | grep -q "compatibility version 1.0.0"; then
    echo "PASS: libcharset compat version 1.0"
else
    echo "FAIL: libcharset compat version is not 1.0"; FAILS=$((FAILS+1))
fi

if [ "$FAILS" -eq 0 ]; then echo "w6-build-libiconv: PASS"; exit 0; fi
echo "w6-build-libiconv: FAIL ($FAILS checks)"
exit 1
