#!/bin/sh
# W6: launchd objects cannot compile before the mig-generated headers exist.
#
# Regression probe for the generated-header parallel race in
# BSD/sbin/launchd: helper.h/job.h/jobServer.h/internal.h and friends
# are generated in the objdir by mig, core.c/runtime.c/log.c include
# them, and no object depended on them (clean builds have no .depend
# yet), so under -j compiles died with "internal.h file not found".
# Objects now depend on the generated headers explicitly.
#
# Deletes the generated headers and launchd objects, runs the real
# BSD stage, then asserts the headers, the binary in the sysroot,
# and a not-found-free log. A later-component stage failure does
# not fail this probe; the stage exit code is reported.
# Exit: 0 = asserts pass, 1 = an assert failed, 2 = missing prereqs.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
OBJ=$BUILD$ROOT/BSD/sbin/launchd
LOG=$BUILD/build-bsd-launchdprobe.log

[ -d "$SDK/usr/include" ] || { echo "SKIP: no built SDK at $SDK (run tools/macbuild.sh --stage Developer)"; exit 2; }
[ -d "$OBJ" ] || { echo "SKIP: no launchd objdir at $OBJ (run a BSD build first)"; exit 2; }

rm -f "$OBJ/helper.h" "$OBJ/job.h" "$OBJ/jobServer.h" "$OBJ/job_reply.h" \
      "$OBJ/job_replyServer.h" "$OBJ/job_forward.h" "$OBJ/mach_excServer.h" \
      "$OBJ/internal.h" "$OBJ/internalServer.h" \
      "$OBJ"/*.o "$OBJ/launchd" "$OBJ/launchd.full" \
      "$BUILD/sysroot/sbin/launchd"

"$ROOT/tools/macbuild.sh" --stage BSD --log "$LOG" >"$OBJ/w6-launchd-run.out" 2>&1
STAGE_RC=$?
echo "BSD stage exit: $STAGE_RC (later-component failures do not fail this probe)"

FAILS=0
check_file() {
    if [ -f "$1" ]; then echo "PASS: $1 exists"; else echo "FAIL: $1 missing"; FAILS=$((FAILS+1)); fi
}
for h in helper.h job.h internal.h internalServer.h mach_excServer.h; do
    check_file "$OBJ/$h"
done
check_file "$BUILD/sysroot/sbin/launchd"
if grep -q "internal.h' file not found\|helper.h' file not found" "$LOG"; then
    echo "FAIL: stage log still contains generated-header-not-found errors"; FAILS=$((FAILS+1))
else
    echo "PASS: no generated-header-not-found errors in stage log"
fi
if grep -q "au_evname_map_t\|undeclared identifier 'RB_POWEROFF'\|undeclared identifier 'RB_PAUSE'" "$LOG"; then
    echo "FAIL: stage log still contains au_evname_map_t/RB_* errors"; FAILS=$((FAILS+1))
else
    echo "PASS: no au_evname_map_t/RB_* errors in stage log"
fi
if [ -e "$ROOT/BSD/sbin/launchd/internal.h" ] || [ -e "$ROOT/BSD/sbin/launchd/launchd" ]; then
    echo "FAIL: build products leaked into the launchd source tree"; FAILS=$((FAILS+1))
else
    echo "PASS: launchd source tree clean"
fi

if [ "$FAILS" -eq 0 ]; then echo "w6-build-launchd: PASS"; exit 0; fi
echo "w6-build-launchd: FAIL ($FAILS checks)"
exit 1
