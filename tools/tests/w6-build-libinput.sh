#!/bin/sh
# W6: libinput.so links after its helper archives are built.
#
# Regression probe for the helper-archive parallel race: the
# dependency edge named only ${OBJS} (.o files), but the shared lib
# links SOBJS (.pico objects), so under -j the link ran before
# libinput-util.a/libquirks.a/libfilter.a existed
# ("ld: library not found for -linput-util").
#
# Deletes the helper archives and the shared lib, runs the real
# Libraries stage (the only faithful invocation), then asserts the
# archives and libinput.so.1.full exist and the stage log has no
# library-not-found error for the helpers. A later-component stage
# failure does not fail this probe; its exit code is reported.
# Exit: 0 = asserts pass, 1 = an assert failed, 2 = missing prereqs.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
OBJ=$BUILD$ROOT/CoreServices/WindowServer/libinput
LOG=$BUILD/build-libraries-libinputprobe.log

[ -d "$SDK/usr/include" ] || { echo "SKIP: no built SDK at $SDK (run tools/macbuild.sh --stage Developer)"; exit 2; }
[ -d "$OBJ" ] || { echo "SKIP: no libinput objdir at $OBJ (run a Libraries build first)"; exit 2; }

rm -f "$OBJ/libinput-util.a" "$OBJ/libquirks.a" "$OBJ/libfilter.a" \
      "$OBJ/libinput.so.1.full" "$OBJ/libinput.so.1"

"$ROOT/tools/macbuild.sh" --stage Libraries --log "$LOG" >"$OBJ/w6-libinput-run.out" 2>&1
STAGE_RC=$?
echo "Libraries stage exit: $STAGE_RC (later-component failures do not fail this probe)"

FAILS=0
check_file() {
    if [ -f "$1" ]; then echo "PASS: $1 exists"; else echo "FAIL: $1 missing"; FAILS=$((FAILS+1)); fi
}
check_file "$OBJ/libinput-util.a"
check_file "$OBJ/libquirks.a"
check_file "$OBJ/libfilter.a"
check_file "$OBJ/libinput.so.1.full"
if grep -q "library not found for -linput-util" "$LOG"; then
    echo "FAIL: stage log still contains -linput-util not-found error"; FAILS=$((FAILS+1))
else
    echo "PASS: no -linput-util not-found error in stage log"
fi
if [ -e "$ROOT/CoreServices/WindowServer/libinput/libinput-util.a" ]; then
    echo "FAIL: build products leaked into the libinput source tree"; FAILS=$((FAILS+1))
else
    echo "PASS: libinput source tree clean"
fi

if [ "$FAILS" -eq 0 ]; then echo "w6-build-libinput: PASS"; exit 0; fi
echo "w6-build-libinput: FAIL ($FAILS checks)"
exit 1
