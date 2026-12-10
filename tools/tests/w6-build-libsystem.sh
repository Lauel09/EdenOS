#!/bin/sh
# W6: Libsystem umbrella objects cannot compile before config.h exists.
#
# Regression probe for the generated-header parallel races (umbrella
# config header, and libsystem_asl's mig-generated asl_ipc.h): the dependency
# edges used ${.OBJDIR}/init.o-style names while bsd.lib.mk builds bare
# init.o targets, and the ${OBJS} edge sat before bsd.lib.mk defined
# OBJS (empty no-op). Under -j the compiles ran while
# linker_arguments.sh was still generating config.x86_64.normal.h and
# died with "config.x86_64.normal.h file not found".
#
# Deletes the config header and umbrella objects, runs the real
# Libraries stage (the only faithful invocation; standalone subdir
# builds resolve the wrong mk/objdir), then asserts Libsystem-level
# outcomes. A later-stage failure (next component) does not fail this
# probe; the stage exit code is reported separately.
# Exit: 0 = Libsystem asserts pass, 1 = an assert failed, 2 = missing prereqs.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
OBJ=$BUILD$ROOT/Libraries/Libsystem
LOG=$BUILD/build-libraries-libsysprobe.log

[ -d "$SDK/usr/include" ] || { echo "SKIP: no built SDK at $SDK (run tools/macbuild.sh --stage Developer)"; exit 2; }
[ -d "$OBJ" ] || { echo "SKIP: no Libsystem objdir at $OBJ (run a Libraries build first)"; exit 2; }

ASL_OBJ=$OBJ/libsystem_asl
rm -f "$OBJ/config.x86_64.normal.h" "$OBJ/init.o" "$OBJ/CompatibilityHacks.o" \
      "$OBJ/stubs.o" "$OBJ/corecrypto_stubs.o" "$OBJ/libSystem.B.dylib" \
      "$ASL_OBJ/asl_ipc.h" "$ASL_OBJ/asl_ipcUser.c" \
      "$ASL_OBJ/asl.o" "$ASL_OBJ/asl_client.o"

"$ROOT/tools/macbuild.sh" --stage Libraries --log "$LOG" >"$OBJ/w6-libsys-run.out" 2>&1
STAGE_RC=$?
echo "Libraries stage exit: $STAGE_RC (later-component failures do not fail this probe)"

FAILS=0
check_file() {
    if [ -f "$1" ]; then echo "PASS: $1 exists"; else echo "FAIL: $1 missing"; FAILS=$((FAILS+1)); fi
}
check_file "$OBJ/config.x86_64.normal.h"
for o in init.o CompatibilityHacks.o stubs.o corecrypto_stubs.o libSystem.B.dylib; do
    check_file "$OBJ/$o"
done
check_file "$SDK/usr/lib/libSystem.B.dylib"
if grep -q "config.x86_64.normal.h' file not found" "$LOG"; then
    echo "FAIL: stage log still contains config-header-not-found errors"; FAILS=$((FAILS+1))
else
    echo "PASS: no config-header-not-found errors in stage log"
fi
check_file "$ASL_OBJ/asl_ipc.h"
check_file "$ASL_OBJ/asl.o"
check_file "$ASL_OBJ/asl_client.o"
if grep -q "asl_ipc.h' file not found" "$LOG"; then
    echo "FAIL: stage log still contains asl_ipc.h-not-found errors"; FAILS=$((FAILS+1))
else
    echo "PASS: no asl_ipc.h-not-found errors in stage log"
fi
if [ -e "$ROOT/Libraries/Libsystem/config.x86_64.normal.h" ] || [ -e "$ROOT/Libraries/Libsystem/init.o" ]; then
    echo "FAIL: build products leaked into the Libsystem source tree"; FAILS=$((FAILS+1))
else
    echo "PASS: Libsystem source tree clean"
fi

if [ "$FAILS" -eq 0 ]; then echo "w6-build-libsystem: PASS"; exit 0; fi
echo "w6-build-libsystem: FAIL ($FAILS checks)"
exit 1
