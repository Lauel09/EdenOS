#!/bin/sh
# W6: bin/sh objects cannot compile before the mk* generated headers exist.
#
# Regression probe for the generated-header parallel race in
# BSD/bin/sh: nodes.h/syntax.h/token.h/builtins.h are generated in
# the objdir by mknodes/mksyntax/mktokens/mkbuiltins, but no object
# depended on them (clean builds have no .depend yet), so under -j
# compiles died with "nodes.h file not found". Objects now depend
# on the generated headers explicitly.
#
# Deletes the generated headers and sh objects, runs the real BSD
# stage, then asserts the headers, the sh binary in the sysroot,
# and a not-found-free log. A later-component stage failure does
# not fail this probe; the stage exit code is reported.
# Exit: 0 = asserts pass, 1 = an assert failed, 2 = missing prereqs.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
OBJ=$BUILD$ROOT/BSD/bin/sh
LOG=$BUILD/build-bsd-shprobe.log

[ -d "$SDK/usr/include" ] || { echo "SKIP: no built SDK at $SDK (run tools/macbuild.sh --stage Developer)"; exit 2; }
[ -d "$OBJ" ] || { echo "SKIP: no bin/sh objdir at $OBJ (run a BSD build first)"; exit 2; }

rm -f "$OBJ/nodes.h" "$OBJ/nodes.c" "$OBJ/syntax.h" "$OBJ/syntax.c" \
      "$OBJ/token.h" "$OBJ/builtins.h" "$OBJ/builtins.c" \
      "$OBJ"/*.pieo "$OBJ"/*.o "$OBJ/sh" "$OBJ/sh.full" \
      "$BUILD/sysroot/bin/sh"

"$ROOT/tools/macbuild.sh" --stage BSD --log "$LOG" >"$OBJ/w6-sh-run.out" 2>&1
STAGE_RC=$?
echo "BSD stage exit: $STAGE_RC (later-component failures do not fail this probe)"

FAILS=0
check_file() {
    if [ -f "$1" ]; then echo "PASS: $1 exists"; else echo "FAIL: $1 missing"; FAILS=$((FAILS+1)); fi
}
check_file "$OBJ/nodes.h"
check_file "$OBJ/syntax.h"
check_file "$OBJ/builtins.h"
check_file "$BUILD/sysroot/bin/sh"
if grep -q "nodes.h' file not found\|syntax.h' file not found" "$LOG"; then
    echo "FAIL: stage log still contains generated-header-not-found errors"; FAILS=$((FAILS+1))
else
    echo "PASS: no generated-header-not-found errors in stage log"
fi
if [ -e "$ROOT/BSD/bin/sh/nodes.h" ] || [ -e "$ROOT/BSD/bin/sh/sh" ]; then
    echo "FAIL: build products leaked into the bin/sh source tree"; FAILS=$((FAILS+1))
else
    echo "PASS: bin/sh source tree clean"
fi

if [ "$FAILS" -eq 0 ]; then echo "w6-build-sh: PASS"; exit 0; fi
echo "w6-build-sh: FAIL ($FAILS checks)"
exit 1
