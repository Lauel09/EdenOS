#!/bin/sh
set -u
cd "$(dirname "$0")"
T=host-trace.txt
H=host-hello.log
fail=0
check() {
    if grep -q "$2" "$T"; then echo "PASS $1"; else echo "FAIL $1 (missing: $2)"; fail=1; fi
}
checklc() {
    if grep -q "$2" "$H"; then echo "PASS $1"; else echo "FAIL $1 (missing in hello log: $2)"; fail=1; fi
}
check bootstrap-carender "BOOTSTRAP_LOOKUP com.apple.CARenderServer kr=0"
check mig-40202 "MACHMSG id=40202"
check mig-40254 "MACHMSG id=40254"
check mig-40273 "MACHMSG id=40273"
check newconnection "CALL CGSNewConnection"
check eventport "CALL CGSGetEventPort"
check region "CALL CGSNewRegionWithRect"
check releasewindow "CALL CGSReleaseWindow"
check newwindow-opaque "CALL CGSNewWindowWithOpaqueShape"
check maincid "CALL SLSMainConnectionID"
checklc hello-clicked "HELLO-CLICKED"
checklc hello-window "HELLO window ordered"
checklc hello-newsconn "HELLO SLSNewConnection kr=0"
if [ "$fail" -eq 0 ]; then echo "SKYLIGHT-PROBE-PASS"; else echo "SKYLIGHT-PROBE-FAIL"; fi
exit "$fail"
