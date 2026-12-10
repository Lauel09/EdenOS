#!/bin/sh
# Z5 item 3 reproduction gate (diagnostic, not a passing feature gate).
#
# os_log from an unmodified-SDK binary must land in a readable log.  In ravyn
# it SIGSEGVs inside os_log_create: libsystem_trace allocates a raw struct and
# calls os_retain() on it, which faults at offset 0x20; _CFStringCreateWithCString
# is also unresolved in this binary.  This gate PASSes only when that exact
# defect is reproduced, so Z7 can use it as a regression check after the fix.
# The feature gate itself is BLOCKED pending that libsystem_trace fix.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
cd "$ROOT" || exit 2
OUT=${1:-out/Z5-oslog-repro}
sh "$HERE/Z5-boot.sh" "$OUT" --serial-expect 'login: ' \
    --serial-input "$HERE/Z5-probe.serial.txt" \
    --stop-on 'Z5END-42' > "$OUT-run.log" 2>&1 || {
        echo "Z5-oslog-repro: boot failed (see $OUT-run.log)" >&2; exit 1; }

python3 - "$OUT/serial.log" <<'PY'
import re, sys
s = open(sys.argv[1], encoding="utf-8", errors="replace").read()
s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)
lines = [l.strip() for l in s.splitlines()]
stage1 = any(l == "Z5STAGE-1" for l in lines)
stage2 = any(l == "Z5STAGE-2" for l in lines)
segv   = any("z5oslog) killed by signal 11 (SIGSEGV)" in l for l in lines)
nocf   = any(l == "Missing CFStringCreateWithCString!" for l in lines)
rc139  = any(l == "Z5-OSLOG-RC=139" for l in lines)
print("os_log_create reached (Z5STAGE-1) :", stage1)
print("os_log_create returned (Z5STAGE-2):", stage2)
print("SIGSEGV in z5oslog               :", segv)
print("unresolved CFStringCreateWithCString:", nocf)
print("exit code 139                    :", rc139)
repro = stage1 and not stage2 and segv and nocf and rc139
print("Z5-OSLOG-REPRO-GATE:", "PASS (defect reproduced)" if repro else "FAIL (state changed)")
sys.exit(0 if repro else 1)
PY
