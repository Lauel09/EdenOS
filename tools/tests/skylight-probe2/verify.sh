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
check mig-40208 "MACHMSG id=40208"
check reply-40202 "MACHREPLY id=40302"
check newwin-ptrdump "PTRDUMP newwin-x2"
check newwin-opaque "CALL CGSNewWindowWithOpaqueShape"
check menu-phase "MARK menu-end"
checklc geteventport-direct "HELLO2 SLSGetEventPort kr=0"
checklc hello-clicked "HELLO-CLICKED"
checklc hello-windowA "HELLO2 windowA wid="
checklc hello-windowB "HELLO2 windowB wid="
checklc setmb-sls "HELLO2 SLSSetMenuBars(cid,&wid,1) child status="
checklc setmb-cgs "HELLO2 CGSSetMenuBars(cid,&wid,1) child status="
if [ "$fail" -eq 0 ]; then echo "SKYLIGHT-PROBE2-PASS"; else echo "SKYLIGHT-PROBE2-FAIL"; fi
exit "$fail"
