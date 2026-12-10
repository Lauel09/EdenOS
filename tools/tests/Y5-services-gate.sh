#!/bin/sh
# Y5 combined gate for items 2 (LaunchAgent), 3 (syslog/logger), 4 (notifyd).
# One multi-user boot proves all three.  The LaunchAgent plist is pre-created
# at boot by the Y5-agentsetup test job; the login profile loads it.
# Z5: the agent now loads into the user's per-user launchd domain (modern
# gui/<uid>; legacy `launchctl asuser 0`), not the system domain, matching
# Apple launchd(8) FILES.  The serial probe uses `asuser 0 launchctl list`.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
cd "$ROOT" || exit 2
OUT=${1:-out/Y5-services}
sh "$HERE/Y5-boot.sh" "$OUT" --serial-expect 'login: ' \
    --test-job "$HERE/Y5-agentsetup.plist" \
    --serial-input "$HERE/Y5-services.serial.txt" \
    --stop-on 'Y5ALLEND-42' > "$OUT-run.log" 2>&1 || {
        echo "Y5-services: boot failed (see $OUT-run.log)" >&2; exit 1; }

cp "$OUT/serial.log" /tmp/y5-services-last-serial.log 2>/dev/null || true
python3 - "$OUT/serial.log" <<'PY'
import re, sys
s = open(sys.argv[1], encoding="utf-8", errors="replace").read()
s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)
lines = [l.strip() for l in s.splitlines()]

def first(pred):
    return next((l for l in lines if pred(l)), None)

item2_agent = first(lambda l: l == "Y5AGENTOK")
item2_label = first(lambda l: '"Label" = "org.ravyn.y5agent";' in l)
item2_rc    = first(lambda l: l.startswith("Y5ALLLISTR="))
item3_line  = next((l for l in lines if re.match(
                    r"^[A-Z][a-z]{2}\s+\d+\s+\d\d:\d\d:\d\d\s+\S+.*Y5LOGGERPROBE42", l)), None)
item3_rc    = first(lambda l: l.startswith("Y5ALLLOGRE="))
item4_wait = first(lambda l: l == "org.ravyn.y5wait")

i2 = item2_agent is not None and item2_label is not None and item2_rc == "Y5ALLLISTR=0"
i3 = item3_line is not None and item3_rc == "Y5ALLLOGRE=0"
i4 = item4_wait is not None

print("item2 agent marker   :", item2_agent, "| list label:", bool(item2_label), "| rc:", item2_rc, "|", "PASS" if i2 else "FAIL")
print("item3 system.log line:", item3_line, "| grep rc:", item3_rc, "|", "PASS" if i3 else "FAIL")
print("item4 notify wait    :", item4_wait, "|", "PASS" if i4 else "FAIL")
print("Y5-SERVICES-GATE:", "PASS" if (i2 and i3 and i4) else "FAIL")
sys.exit(0 if (i2 and i3 and i4) else 1)
PY
