#!/bin/sh
# Z1 host gate: ravynOS's Apple-derived keyboard constants must equal the
# values measured on the host Mac.  No guest boot needed.
#   - key repeat delay / interval come from NXKeyRepeatThreshold() and
#     NXKeyRepeatInterval() (Apple IOKit hidsystem; host probe ground truth).
#   - modifier flag bit values come from the host SDK's NSEvent.h.
# Usage: sh tools/tests/Z1-kbddefaults.sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT

cat > "$T/probe.m" <<'EOF'
#include <stdio.h>
#include <IOKit/hidsystem/event_status_driver.h>
#include <AppKit/NSEvent.h>
int main(void) {
    NXEventHandle h = NXOpenEventStatus();
    if (h == NULL) { printf("NXOPEN-FAIL\n"); return 1; }
    printf("Z1HOST delay=%.6f interval=%.6f\n",
           NXKeyRepeatThreshold(h), NXKeyRepeatInterval(h));
    NXCloseEventStatus(h);
    printf("Z1HOST shift=0x%llx ctrl=0x%llx alt=0x%llx cmd=0x%llx "
           "caps=0x%llx numpad=0x%llx mask=0x%llx\n",
        (unsigned long long)NSEventModifierFlagShift,
        (unsigned long long)NSEventModifierFlagControl,
        (unsigned long long)NSEventModifierFlagOption,
        (unsigned long long)NSEventModifierFlagCommand,
        (unsigned long long)NSEventModifierFlagCapsLock,
        (unsigned long long)NSEventModifierFlagNumericPad,
        (unsigned long long)NSEventModifierFlagDeviceIndependentFlagsMask);
    return 0;
}
EOF
clang -w -x objective-c -fobjc-arc -framework IOKit -framework AppKit -o "$T/probe" "$T/probe.m"
host=$("$T/probe")
echo "Z1-kbddefaults: $host"

# ravyn constants under test.
delay=$(sed -n 's/^#define Z1_INITIAL_REPEAT_DELAY \([0-9.]*\).*/\1/p' \
        "$ROOT/CoreServices/WindowServer/WSInput.m")
interval=$(sed -n 's/^#define Z1_KEY_REPEAT_INTERVAL  *(1.0 \/ \([0-9]*\).*/\1/p' \
        "$ROOT/CoreServices/WindowServer/WSInput.m")
[ -n "$delay" ] && [ -n "$interval" ] || {
    echo "Z1-kbddefaults: FAIL could not read ravyn repeat constants"; exit 1; }
echo "Z1-kbddefaults: ravyn delay=$delay interval=1/$interval"

python3 - "$host" "$delay" "$interval" "$ROOT" <<'PY'
import os, re, sys
host, delay, interval = sys.argv[1], float(sys.argv[2]), 1.0 / float(sys.argv[3])
root = sys.argv[4]
m = re.search(r"delay=([0-9.]+) interval=([0-9.]+)", host)
if not m: sys.exit("Z1-kbddefaults: FAIL no host timing probe line")
hd, hi = float(m.group(1)), float(m.group(2))
if abs(delay - hd) > 0.001:
    sys.exit("Z1-kbddefaults: FAIL delay %.6f != host %.6f" % (delay, hd))
if abs(interval - hi) > 0.001:
    sys.exit("Z1-kbddefaults: FAIL interval %.6f != host %.6f" % (interval, hi))
want = {"shift":0x20000,"ctrl":0x40000,"alt":0x80000,"cmd":0x100000,
        "caps":0x10000,"numpad":0x200000,"mask":0xffff0000}
line = [l for l in host.splitlines() if "shift=0x" in l][0]
for k, v in want.items():
    m = re.search(k + r"=0x([0-9a-fA-F]+)", line)
    if not m or int(m.group(1), 16) != v:
        sys.exit("Z1-kbddefaults: FAIL %s host != 0x%x" % (k, v))
# The ravyn definitions must use the same bit numbers.
hdr = open(os.path.join(root, "Frameworks/AppKit/NSEvent.subproj/NSEvent.h")).read()
for name, bit in (("NSAlphaShiftKeyMask",16),("NSShiftKeyMask",17),
                  ("NSControlKeyMask",18),("NSAlternateKeyMask",19),
                  ("NSCommandKeyMask",20),("NSNumericPadKeyMask",21)):
    if not re.search(r"\b%s\s*=\s*1\s*<<\s*%d\b" % (name, bit), hdr):
        sys.exit("Z1-kbddefaults: FAIL ravyn %s != 1<<%d" % (name, bit))
print("Z1-kbddefaults: PASS (repeat %.3fs/%.4fs, modifier bits match host SDK)"
      % (hd, hi))
PY
