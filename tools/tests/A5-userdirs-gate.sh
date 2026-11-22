#!/bin/sh
# A5 item 2 gate: the guest confstr(_CS_DARWIN_USER_TEMP_DIR) must have the
# Apple shape /var/folders/<2-char>/<hash>/T/, the directory must exist, and
# TMPDIR must point at it.  One multi-user boot proves the whole item.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
cd "$ROOT" || exit 2
sh "$HERE/A5-build-userdirs.sh" > /dev/null || exit 2
OUT=${1:-out/A5-userdirs}
sh "$HERE/Y5-boot.sh" "$OUT" --serial-expect 'login: ' \
    --serial-input "$HERE/A5-userdirs.serial.txt" \
    --stop-on 'A5END-42' > "$OUT-run.log" 2>&1 || {
        echo "A5-userdirs: boot failed (see $OUT-run.log)" >&2; exit 1; }

python3 - "$OUT/serial.log" <<'PY'
import re, sys
s = open(sys.argv[1], encoding="utf-8", errors="replace").read()
s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)
lines = [l.strip() for l in s.splitlines()]
start = next((i for i,l in enumerate(lines) if l.startswith("A5BEG-")), None)
stop  = next((i for i,l in enumerate(lines) if l.startswith("A5END-")), None)
if start is None or stop is None:
    print("A5-userdirs: markers missing (start=%s stop=%s)" % (start, stop))
    sys.exit(1)
seg = lines[start:stop+1]

def value(prefix):
    return next((l[len(prefix):] for l in seg if l.startswith(prefix)), None)

temp = value("A5-CS-TEMP=")
dircs = value("A5-CS-DIR=")
cache = value("A5-CS-CACHE=")
tmpdir = value("A5-TMPDIR=")
p = value("A5-PATH=")
stat = value("A5-STAT=")

shape_ok = bool(p) and re.match(r"^/var/folders/[A-Za-z0-9]{2}/[A-Za-z0-9]+/T/$", p) is not None
env_ok    = bool(tmpdir) and tmpdir == p
exists_ok = bool(stat) and "drwx------" in stat

print("confstr TEMP dir   :", repr(p), "|", "PASS" if shape_ok else "FAIL")
# DIR/CACHE need libsystem_coreservices' dirhelper, which ravyn lacks; they
# are informational here (the TMPDIR contract is what A8's Foundation uses).
print("confstr USER dir   :", repr(dircs), "| INFO")
print("confstr CACHE dir  :", repr(cache), "| INFO")
print("TMPDIR             :", repr(tmpdir), "|", "PASS" if env_ok else "FAIL")
print("directory 0700     :", repr(stat), "|", "PASS" if exists_ok else "FAIL")
ok = shape_ok and env_ok and exists_ok
print("A5-USERDIRS-GATE:", "PASS" if ok else "FAIL")
sys.exit(0 if ok else 1)
PY
