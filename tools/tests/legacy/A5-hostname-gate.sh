#!/bin/sh
# A5 item 1 gate: hostname / uname -n / kern.hostname / kern.osversion /
# kern.osproductversion must be non-empty and Apple-formatted in the guest.
# One multi-user boot proves the whole item.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
cd "$ROOT" || exit 2
OUT=${1:-out/A5-hostname}
sh "$HERE/Y5-boot.sh" "$OUT" --serial-expect 'login: ' \
    --serial-input "$HERE/A5-hostname.serial.txt" \
    --stop-on 'A5END-42' > "$OUT-run.log" 2>&1 || {
        echo "A5-hostname: boot failed (see $OUT-run.log)" >&2; exit 1; }

python3 - "$OUT/serial.log" <<'PY'
import re, sys
s = open(sys.argv[1], encoding="utf-8", errors="replace").read()
s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)
lines = [l.strip() for l in s.splitlines()]
start = next((i for i,l in enumerate(lines) if l.startswith("A5BEG-")), None)
stop  = next((i for i,l in enumerate(lines) if l.startswith("A5END-")), None)
if start is None or stop is None:
    print("A5-hostname: markers missing (start=%s stop=%s)" % (start, stop))
    sys.exit(1)
seg = lines[start:stop+1]

def value(prefix):
    return next((l[len(prefix):] for l in seg if l.startswith(prefix)), None)

hn = value("A5-HN=")
un = value("A5-UN=")
khn = value("A5-KHN=")
kov = value("A5-KOV=")
kop = value("A5-KOP=")

hostname_ok = bool(hn) and re.match(r"^[A-Za-z0-9][A-Za-z0-9.-]*$", hn) is not None
consistent  = hostname_ok and hn == un == khn
# Apple's kern.osversion is a build string (letters+digits); osproductversion
# is a dotted version such as 26.0 / 0.7.1.
osver_ok    = bool(kov) and re.match(r"^[A-Za-z0-9][A-Za-z0-9._-]*$", kov) is not None
osprod_ok   = bool(kop) and re.match(r"^[0-9]+(\.[0-9]+)+$", kop) is not None

print("hostname          :", repr(hn), "|", "PASS" if hostname_ok else "FAIL")
print("uname -n          :", repr(un), "|", "PASS" if un == hn else "FAIL")
print("kern.hostname     :", repr(khn), "|", "PASS" if khn == hn else "FAIL")
print("kern.osversion    :", repr(kov), "|", "PASS" if osver_ok else "FAIL")
print("kern.osproductversion:", repr(kop), "|", "PASS" if osprod_ok else "FAIL")
ok = hostname_ok and consistent and osver_ok and osprod_ok
print("A5-HOSTNAME-GATE:", "PASS" if ok else "FAIL")
sys.exit(0 if ok else 1)
PY
