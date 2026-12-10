#!/bin/sh
# W6: Frameworks build in world order (before BSD) and install CFPriv.h.
#
# Regression probe for stage ordering: top-level SUBDIR listed BSD
# before Frameworks, and bsd.subdir.mk chains all_subdir_* nodes in
# SUBDIR order, so all_subdir_Frameworks waited for BSD -- despite
# world depending on Frameworks before BSD. BSD then failed:
# launchctl.c includes <CoreFoundation/CFPriv.h>, which only the
# Frameworks/CoreFoundation build installs (PrivateHeaders).
# SUBDIR is now ... Libraries Frameworks BSD, matching world.
#
# Builds the Frameworks target from the top level and asserts the
# CoreFoundation private header lands in the SDK + sysroot bundles
# and that launchctl.c compiles against the SDK. Removing the SDK
# copies first makes the install step rerun.
# Exit: 0 = pass, 1 = fail, 2 = missing prerequisites.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
LOG=$BUILD/build-frameworks-probe.log

[ -d "$SDK/usr/include" ] || { echo "SKIP: no built SDK at $SDK (run tools/macbuild.sh --stage Developer)"; exit 2; }

CFPRIV_SDK=$SDK/System/Library/Frameworks/CoreFoundation.framework/Versions/A/PrivateHeaders/CFPriv.h
rm -f "$CFPRIV_SDK" "$BUILD/sysroot/System/Library/Frameworks/CoreFoundation.framework/Versions/A/PrivateHeaders/CFPriv.h"

if ! bmake -C "$ROOT" TARGET_ARCH=x86_64 Frameworks >"$LOG" 2>&1; then
    echo "FAIL: Frameworks build failed (log: $LOG)"
    grep -n "Error code\|fatal error:" "$LOG" | grep -v "has no symbols" | head -n 20
    exit 1
fi
echo "Frameworks build: PASS"

FAILS=0
check_file() {
    if [ -f "$1" ]; then echo "PASS: $1 exists"; else echo "FAIL: $1 missing"; FAILS=$((FAILS+1)); fi
}
check_file "$CFPRIV_SDK"
check_file "$BUILD/sysroot/System/Library/Frameworks/CoreFoundation.framework/Versions/A/PrivateHeaders/CFPriv.h"
check_file "$SDK/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation"
check_file "$BUILD/sysroot/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation"

CLANG=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin/clang
cat >"$BUILD/w6-launchctl-probe.c" <<'EOF'
#include <CoreFoundation/CFPriv.h>
int main(void) { return 0; }
EOF
if "$CLANG" --sysroot="$SDK" -mmacos-version-min=10.15 \
    -F"$SDK/System/Library/Frameworks" \
    -I"$SDK/System/Library/Frameworks/System.framework/PrivateHeaders" \
    -c "$BUILD/w6-launchctl-probe.c" -o "$BUILD/w6-launchctl-probe.o" 2>"$BUILD/w6-launchctl-probe.err"; then
    echo "PASS: <CoreFoundation/CFPriv.h> compiles with launchctl-style flags"
else
    echo "FAIL: CFPriv.h compile probe failed: $(head -n 2 "$BUILD/w6-launchctl-probe.err")"
    FAILS=$((FAILS+1))
fi

if [ "$FAILS" -eq 0 ]; then echo "w6-build-frameworks: PASS"; exit 0; fi
echo "w6-build-frameworks: FAIL ($FAILS checks)"
exit 1
