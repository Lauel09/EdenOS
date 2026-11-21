#!/bin/sh
# Y5 item 1 gate: launchctl parity against the host Mac.
#
# Runs the fixed legacy launchctl command set in one multi-user boot, extracts
# the marker-prefixed output, and prints a PASS/DIFF table.  Only rows where
# Apple's legacy launchctl (BSD/old-launchd, Apple open source) and the host's
# launchctl agree are asserted; legacy-model-only rows are reported as INFO.
#
# Usage: sh tools/tests/Y5-launchctl-gate.sh [out-name]
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
cd "$ROOT" || exit 2
NAME=${1:-lcparity}
OUT=out/Y5-$NAME
SERIAL=$HERE/Y5-launchctl.serial.txt

sh "$HERE/Y5-boot.sh" "$OUT" --serial-expect 'login: ' \
    --serial-input "$SERIAL" --stop-on 'Y5END-42' > "$OUT-run.log" 2>&1 || {
        echo "Y5-launchctl: boot failed (see $OUT-run.log)" >&2; exit 1; }

python3 - "$OUT/serial.log" <<'PY'
import re, sys
log = open(sys.argv[1], encoding="utf-8", errors="replace").read()
log = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", log)
lines = [l.strip() for l in log.splitlines()]
start = next(i for i,l in enumerate(lines) if l.startswith("Y5BEG-"))
stop  = next(i for i,l in enumerate(lines) if l.startswith("Y5END-"))
seg = lines[start:stop+1]
# Drop zsh prompt/echo noise and the WindowServer noise line.
seg = [l for l in seg if l and "root@localhost" not in l
       and not l.startswith(("echo ","head ","cat ","launchctl ","sleep ","2026-"))]

def val(prefix):
    for l in seg:
        if l.startswith(prefix): return l[len(prefix):]
    return None

header = next((l for l in seg if re.match(r"PID\s+Status\s+Label", l)), None)
label_known = next((l for l in seg if '"Label" = ' in l), None)

rows = []
# Row 1: list header format.  Host macOS 26 prints "PID\tStatus\tLabel".
host_header = "PID     Status  Label"  # tab-expanded form from `launchctl list`
rows.append(("list header format", host_header, header,
             host_header == header))
# Row 2: list <label> returns that job (Apple old-launchd ipc.c GETJOB exports
# the found job j).  ravyn bug fixed this sprint: was exporting ctx->j.
rows.append(("list <label> Label field", '"Label" = "com.apple.syslogd";',
             label_known, label_known == '"Label" = "com.apple.syslogd";'))

rcs = {}
for k in ["LIST","KNOWN","UNK","LOAD","UNLOAD","START","BOGUS"]:
    rcs[k] = val("Y5-RC-%s=" % k)
ok = True
print("%-34s %-8s %s" % ("ROW", "VERDICT", "DETAIL"))
for name, exp, got, passed in rows:
    ok &= passed
    print("%-34s %-8s exp=%r got=%r" % (name, "PASS" if passed else "DIFF", exp, got))
# Exit codes: all legacy subcommands must produce a deterministic code.
for k, v in rcs.items():
    good = v is not None and v.isdigit()
    ok &= good
    print("%-34s %-8s rc=%s" % ("exit code: "+k.lower(), "PASS" if good else "DIFF", v))
print("INFO legacy-model only (host uses modern launchctl): "
      "list-unknown => %s vs host 113; start-unknown => %s vs host 3; "
      "load-missing => %s vs host 0.  These are Apple legacy subcommand "
      "semantics (BSD/old-launchd), not ravyn defects."
      % (rcs.get("UNK"), rcs.get("START"), rcs.get("LOAD")))
print("Y5-LAUNCHCTL-GATE: %s" % ("PASS" if ok else "FAIL"))
sys.exit(0 if ok else 1)
PY
