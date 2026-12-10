#!/bin/sh
# A7 os_log gate.  One multi-user boot proves the Z5 os_log_create crash is
# gone and that os_log/os_log_error messages land in system.log with Apple's
# shaped formatting.  Uses Z5-boot.sh for the shared bootslot + cleanup.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
OUT=${1:-out/A7-oslog}
cd "$ROOT" || exit 2

sh "$HERE/A7-build-tools.sh" > "$OUT-build.log" 2>&1 || {
    echo "A7-oslog: probe build failed (see $OUT-build.log)"; exit 2; }

sh "$HERE/Z5-boot.sh" "$OUT" --serial-expect 'login: ' \
    --serial-input "$HERE/A7-oslog.serial.txt" \
    --stop-on 'A7END-42' > "$OUT-run.log" 2>&1 || {
        echo "A7-oslog: boot failed (see $OUT-run.log)"; exit 1; }

python3 - "$OUT/serial.log" <<'PY'
import re, sys
s = open(sys.argv[1], encoding="utf-8", errors="replace").read()
s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)
lines = [l.strip() for l in s.splitlines()]

def has(pred): return any(pred(l) for l in lines)
def eq(t):    return has(lambda l: l == t)

stages = [eq("Z5STAGE-%d" % n) for n in range(1, 5)]
segv = has(lambda l: "z5oslog) killed by signal 11" in l)
nocf = eq("Missing CFStringCreateWithCString!")
rc   = eq("A7-OSLOG-RC=0")
gdef = eq("A7-GREP-DEFAULT-RC=0")
gerr = eq("A7-GREP-ERROR-RC=0")

# An Apple-shaped syslog line: "<Mon DD HH:MM:SS host tag[pid]: ...> [Level]
# subsystem/category: message".  Do not anchor at ^ (date prefix).
date  = r"[A-Z][a-z]{2}\s+\d+\s+\d\d:\d\d:\d\d\s+\S+.*"
shape = r"\[[A-Za-z]+\] [^ ]+/[^:]+: "
dline = has(lambda l: re.search(date + shape + r"Z5OSLOGPROBE42", l))
eline = has(lambda l: re.search(date + shape + r"Z5OSLOGERR43", l))

print("os_log_create returned, all stages      :", all(stages))
print("no SIGSEGV / no unresolved CFString     :", not segv and not nocf)
print("probe exit 0                            :", rc)
print("both messages in system.log             :", gdef and gerr)
print("Apple-shaped date + level/subsys/cat    :", dline and eline)
ok = all(stages) and not segv and not nocf and rc and gdef and gerr and dline and eline
print("A7-OSLOG-GATE:", "PASS" if ok else "FAIL")
sys.exit(0 if ok else 1)
PY
